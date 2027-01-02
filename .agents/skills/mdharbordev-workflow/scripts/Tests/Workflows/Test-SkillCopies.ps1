#Requires -Version 5.1
<#
 @file Test-SkillCopies.ps1
.SYNOPSIS
    Exercise skill synchronization and fingerprint checks in a disposable Git checkout.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$skillRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))
$reviewScripts = Join-Path $skillRoot 'mdharbordev-release-review/scripts'
$sync = Join-Path $reviewScripts 'Sync-SkillCopies.ps1'
$releaseScripts = '.agents/skills/mdharbordev-release-review/scripts'
$temp = [IO.DirectoryInfo]::new([IO.Path]::GetTempPath())
$name = 'MDHarbor-SkillCopies-' + [Guid]::NewGuid().ToString('N')
$run = Join-Path $temp.FullName $name
$fixture = Join-Path $run 'Skill copies fixture'
$fingerprints = Join-Path $fixture "$releaseScripts/Get-SkillFingerprints.ps1"
$plugin = 'Plugins/MDHarbor'
$git = (Get-Command git -CommandType Application | Select-Object -First 1).Source
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$savedGitVariables = @{}
$payload = [ordered]@{}

<# @brief Write deterministic UTF-8 fixture bytes, including a BOM only when supplied. #>
function Write-SkillFixture([string] $Path, [string] $Content) {
    $full = Join-Path $fixture $Path
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($full))
    [IO.File]::WriteAllText($full, $Content, $utf8)
}

<# @brief Run setup and observation commands against the disposable checkout. #>
function Invoke-SkillFixtureGit([string[]] $Arguments) {
    $result = & $git -C $fixture @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Skill fixture git $($Arguments[0]) failed with exit code $LASTEXITCODE."
    }
    $result
}

<# @brief Send raw index records without PowerShell's native-pipeline CRLF conversion. #>
function Write-SkillFixtureIndex([string[]] $Records) {
    $bytes = $utf8.GetBytes(($Records -join [char]0) + [char]0)
    $start = [Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $git
    $start.WorkingDirectory = $fixture
    $start.Arguments = 'update-index -z --index-info'
    $start.UseShellExecute = $false
    $start.RedirectStandardInput = $true

    $process = [Diagnostics.Process]::Start($start)
    try {
        $process.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
        $process.StandardInput.Close()
        $process.WaitForExit()
        if ($process.ExitCode -ne 0) {
            throw "Skill fixture git update-index failed with exit code $($process.ExitCode)."
        }
    } finally {
        $process.Dispose()
    }
}

<# @brief Prepare one skill with valid front matter and agent metadata. #>
function Add-SkillFixture([string] $Id, [switch] $Development) {
    $markdown = "---`nname: $Id`n---`nFixture baseline.`n"
    $yaml = "interface:`n" + '  default_prompt: "Use $' + $Id + ' for this fixture."' + "`n"
    $payload[".agents/skills/$Id/SKILL.md"] = $markdown
    $payload[".agents/skills/$Id/agents/openai.yaml"] = $yaml
    if (!$Development) {
        $payload[".claude/skills/$Id/SKILL.md"] = $markdown
        $payload["$plugin/.agents/skills/$Id/SKILL.md"] = $markdown
        $payload["$plugin/.agents/skills/$Id/agents/openai.yaml"] = $yaml
        $payload["$plugin/.claude/skills/$Id/SKILL.md"] = $markdown
    }
}

<# @brief Capture raw payloads, timestamps, and Git entries to detect partial writes. #>
function Get-SkillFixtureState {
    foreach ($relative in $payload.Keys) {
        $path = Join-Path $fixture $relative
        if ([IO.File]::Exists($path)) {
            $bytes = [Convert]::ToBase64String([IO.File]::ReadAllBytes($path))
            "$relative $bytes $([IO.File]::GetLastWriteTimeUtc($path).Ticks)"
        } else {
            "$relative absent"
        }
    }
    Invoke-SkillFixtureGit @('ls-files', '--stage')
    Invoke-SkillFixtureGit @('rev-parse', 'HEAD')
}

<# @brief Require a specific refusal and preserve files and Git entries after the call. #>
function Assert-SkillFailure([scriptblock] $Action, [string] $Diagnostic, [string] $Scenario) {
    $before = @(Get-SkillFixtureState)

    $failure = ''
    try {
        $null = & $Action
    } catch {
        $failure = $_.Exception.Message
    }

    if ($failure -notmatch $Diagnostic) {
        throw "$Scenario expected an error matching '$Diagnostic'. Observed '$failure'."
    }
    if (Compare-Object $before @(Get-SkillFixtureState) -CaseSensitive) {
        throw "$Scenario changed fixture bytes, timestamps, HEAD or index entries after refusing the input."
    }
}

<# @brief Check the exact set of proposed or written destinations and their canonical sources. #>
function Assert-SkillUpdateReport([object[]] $Report, [string] $Action) {
    if ($Report.Count -ne $updates.Count -or (Compare-Object @($updates.Keys) @($Report.Path) -CaseSensitive)) {
        throw "Expected $Action for $($updates.Keys -join ', '). Observed $($Report | ForEach-Object { $_.Path })."
    }
    foreach ($row in $Report) {
        if ($row.Action -cne $Action -or $row.Source -cne $updates[$row.Path]) {
            throw "Unexpected $Action record for $($row.Path): '$($row.Action)' from '$($row.Source)'."
        }
    }
}

<# @brief Compute the expected digest directly from already normalized test text. #>
function Get-SkillFixtureDigest([string] $Content) {
    $hash = [Security.Cryptography.SHA256]::Create()
    try {
        [BitConverter]::ToString($hash.ComputeHash($utf8.GetBytes($Content))).Replace('-', '')
    } finally {
        $hash.Dispose()
    }
}

foreach ($variable in Get-ChildItem Env:GIT_*) {
    $savedGitVariables[$variable.Name] = $variable.Value
}
[void](New-Item -Path $run -ItemType Directory)
try {
    # Keep fixture Git away from the caller's index, configuration, filters and hooks.
    foreach ($variable in $savedGitVariables.Keys) {
        [Environment]::SetEnvironmentVariable($variable, $null, 'Process')
    }
    $env:GIT_CONFIG_NOSYSTEM = '1'
    $env:GIT_ATTR_NOSYSTEM = '1'
    $env:GIT_CONFIG_GLOBAL = Join-Path $run 'unused.gitconfig'

    $clientIds = 'mdharbor-export', 'mdharbor-import', 'mdharbor-mcp', 'mdharbor-references'
    foreach ($id in $clientIds) {
        Add-SkillFixture $id
    }
    foreach ($directory in Get-ChildItem -LiteralPath $skillRoot -Directory -Filter 'mdharbordev-*') {
        if (Test-Path -LiteralPath (Join-Path $directory.FullName 'SKILL.md') -PathType Leaf) {
            Add-SkillFixture $directory.Name -Development
        }
    }
    $helpers = @(
        '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
        '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1'
        '.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
        '.agents/skills/mdharbor-references/scripts/MDHarbor.SourceControl.psm1'
    )
    foreach ($path in $helpers) {
        $payload[$path] = "# Fixture baseline.`n"
        $payload["$plugin/$path"] = $payload[$path]
    }
    $payload['MDHarborSample.uproject'] = '{}'
    $payload['.gitattributes'] = "* -text`n"
    foreach ($path in $payload.Keys) {
        Write-SkillFixture $path $payload[$path]
    }
    $fixtureReleaseScripts = Join-Path $fixture $releaseScripts
    [void][IO.Directory]::CreateDirectory($fixtureReleaseScripts)
    foreach ($file in 'Get-SkillFingerprints.ps1', 'SkillCopies.ps1') {
        $target = Join-Path $fixtureReleaseScripts $file
        [IO.File]::Copy((Join-Path $reviewScripts $file), $target)
    }
    Invoke-SkillFixtureGit @('init', '--quiet', '--template=')
    Invoke-SkillFixtureGit @('config', '--local', 'core.autocrlf', 'false')
    Invoke-SkillFixtureGit @('add', '--all')
    Invoke-SkillFixtureGit @('-c', 'user.name=Skill Fixture', '-c', 'user.email=skills@localhost',
        'commit', '--quiet', '--no-gpg-sign', '--message', 'Skill fixture baseline')

    # Put CRLF in both an unchanged destination and a candidate that still matches HEAD after normalization.
    $skill = '.agents/skills/mdharbor-mcp/SKILL.md'
    $claude = '.claude/skills/mdharbor-mcp/SKILL.md'
    $unchanged = '.agents/skills/mdharbor-export/SKILL.md'
    $unchangedCrlf = $payload[$unchanged].Replace("`n", "`r`n")
    Write-SkillFixture $unchanged $unchangedCrlf
    Write-SkillFixture $claude ($payload[$claude].Replace("`n", "`r`n"))

    $initial = @(& $fingerprints)
    $preview = @(& $sync -RepositoryRoot $fixture)

    $expectedFingerprintPaths = @($payload.Keys | Where-Object { $_ -cmatch '^\.(agents|claude)/skills/mdharbor-' })
    if ($initial.Count -ne 16 -or (Compare-Object $expectedFingerprintPaths @($initial.Path) -CaseSensitive) -or
        $false -in $initial.MatchesProject -or $preview.Count) {
        throw 'CRLF-only differences must pass fingerprint review and produce an empty synchronization preview.'
    }

    # Change all three file types. The metadata differs from its destination by a BOM alone.
    $metadata = '.agents/skills/mdharbor-mcp/agents/openai.yaml'
    $helper = $helpers[1]
    $bom = [string][char]0xFEFF
    $line = 'Fixture edit ' + [char]0x65E5 + '.'
    $newSkill = $bom + $payload[$skill] + $line + "`r`n"
    $newMetadata = $bom + $payload[$metadata]
    Write-SkillFixture "$plugin/$skill" $newSkill
    Write-SkillFixture "$plugin/$metadata" $newMetadata
    Write-SkillFixture "$plugin/$helper" "# Updated fixture helper.`n"
    $updates = [ordered]@{}
    foreach ($destination in $skill, $claude, "$plugin/$claude") {
        $updates[$destination] = "$plugin/$skill"
    }
    $updates[$metadata] = "$plugin/$metadata"
    $updates[$helper] = "$plugin/$helper"
    $before = @(Get-SkillFixtureState)

    $preview = @(& $sync -RepositoryRoot $fixture)
    Assert-SkillFailure { & $fingerprints } 'skill differences|client instructions' 'Unsynchronized skills'

    Assert-SkillUpdateReport $preview 'Update'
    if (Compare-Object $before @(Get-SkillFixtureState) -CaseSensitive) {
        throw 'The default preview changed fixture bytes, timestamps, HEAD or index entries.'
    }

    # Keep other candidates available to prove the entire apply is refused before any update.
    $localEdit = $payload[$helper] + "# Uncommitted destination edit.`n"
    $blocked = 'Blocked skill copies:.*' + [regex]::Escape($helper)
    Write-SkillFixture $helper $localEdit

    Assert-SkillFailure { & $sync -RepositoryRoot $fixture } $blocked 'Preview with an unstaged destination edit'
    Assert-SkillFailure { & $sync -RepositoryRoot $fixture -Apply } $blocked 'Apply with an unstaged destination edit'

    # The working file matches HEAD while a different edit remains staged.
    Invoke-SkillFixtureGit @('add', '--', $helper)
    Write-SkillFixture $helper $payload[$helper]

    Assert-SkillFailure { & $sync -RepositoryRoot $fixture -Apply } $blocked 'Apply with a staged-only destination edit'

    Invoke-SkillFixtureGit @('rm', '--quiet', '--cached', '--force', '--', $helper)
    Assert-SkillFailure { & $sync -RepositoryRoot $fixture -Apply } $blocked 'Apply with a destination file removed from the index'

    Invoke-SkillFixtureGit @('add', '--', $helper)
    [IO.File]::Delete((Join-Path $fixture $helper))
    $missing = 'Missing skill file:.*' + [regex]::Escape($helper)

    Assert-SkillFailure { & $sync -RepositoryRoot $fixture -Apply } $missing 'Apply with a missing tracked destination'

    Write-SkillFixture $helper $payload[$helper]

    # Make the canonical file valid UTF-8 with two unresolved stages in the Git index.
    $conflictedSource = "$plugin/$skill"
    $baselineBlob = Invoke-SkillFixtureGit @('rev-parse', '--verify', "HEAD:$conflictedSource")
    $editedBlob = Invoke-SkillFixtureGit @('hash-object', '-w', '--', $conflictedSource)
    $zeroBlob = '0' * $baselineBlob.Length
    $conflictStages = @("100644 $baselineBlob 2`t$conflictedSource", "100644 $editedBlob 3`t$conflictedSource")
    Write-SkillFixtureIndex (@("0 $zeroBlob`t$conflictedSource") + $conflictStages)
    $unmergedStages = @(Invoke-SkillFixtureGit @('ls-files', '--unmerged', '--', $conflictedSource))
    if ($unmergedStages.Count -ne $conflictStages.Count -or (Compare-Object $conflictStages $unmergedStages -CaseSensitive)) {
        throw 'Expected two unmerged index stages for the canonical skill fixture.'
    }
    $unmerged = 'Unmerged skill source:.*' + [regex]::Escape($conflictedSource)

    Assert-SkillFailure { & $sync -RepositoryRoot $fixture } $unmerged 'Preview with an unmerged canonical skill'
    Assert-SkillFailure { & $sync -RepositoryRoot $fixture -Apply } $unmerged 'Apply with an unmerged canonical skill'

    Invoke-SkillFixtureGit @('reset', '--quiet', 'HEAD', '--', $conflictedSource)

    # Allow the preflight to read the last destination and deny replacement after preceding writes.
    $lockedTarget = $preview[-1].Path
    $readLock = [IO.File]::Open((Join-Path $fixture $lockedTarget), [IO.FileMode]::Open,
        [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        $replaceError = '"Replace"|sharing violation'
        Assert-SkillFailure { & $sync -RepositoryRoot $fixture -Apply } $replaceError "Apply with locked destination '$lockedTarget'"
        $leftovers = @(Get-ChildItem -LiteralPath $fixture -Recurse -Force -File -Filter '.skill-*')
        if ($leftovers.Count) {
            throw "Rollback left temporary files after the replacement failure: $($leftovers.Name -join ', ')."
        }
    } finally {
        $readLock.Dispose()
    }

    $beforeIndex = @(Invoke-SkillFixtureGit @('ls-files', '--stage'))
    $beforeHead = Invoke-SkillFixtureGit @('rev-parse', 'HEAD')

    $applied = @(& $sync -RepositoryRoot $fixture -Apply)
    $retried = @(& $sync -RepositoryRoot $fixture -Apply)
    $final = @(& $fingerprints)

    Assert-SkillUpdateReport $applied 'Updated'
    foreach ($destination in $updates.Keys) {
        $expected = [Convert]::ToBase64String([IO.File]::ReadAllBytes((Join-Path $fixture $updates[$destination])))
        $actual = [Convert]::ToBase64String([IO.File]::ReadAllBytes((Join-Path $fixture $destination)))
        if ($actual -cne $expected) {
            throw "Expected the canonical bytes at $destination after synchronization."
        }
    }
    if ($retried.Count -or $utf8.GetString([IO.File]::ReadAllBytes((Join-Path $fixture $unchanged))) -cne $unchangedCrlf -or
        (Compare-Object $beforeIndex @(Invoke-SkillFixtureGit @('ls-files', '--stage')) -CaseSensitive) -or
        (Invoke-SkillFixtureGit @('rev-parse', 'HEAD')) -cne $beforeHead) {
        throw 'Applying skill copies must leave equivalent CRLF content, HEAD and index entries intact and be idempotent.'
    }

    $expectedSkillDigest = Get-SkillFixtureDigest ($bom + $payload[$skill] + $line + "`n")
    $expectedMetadataDigest = Get-SkillFixtureDigest $newMetadata
    $skillDigests = @($final | Where-Object { $_.Path -cin $skill, $claude })
    $metadataDigest = $final | Where-Object { $_.Path -ceq $metadata }
    if ($final.Count -ne 16 -or $false -in $final.MatchesProject -or $skillDigests.Count -ne 2 -or
        @($skillDigests | Where-Object { $_.SHA256 -cne $expectedSkillDigest }).Count -or
        $metadataDigest.SHA256 -cne $expectedMetadataDigest) {
        throw 'Fingerprints after synchronization must match both clients and retain the BOM while normalizing CRLF.'
    }

    # Both Claude copies match each other but diverge from the canonical Codex instructions.
    Write-SkillFixture $claude $payload[$claude]
    Write-SkillFixture "$plugin/$claude" $payload[$claude]

    Assert-SkillFailure { & $fingerprints } 'client instructions.*mdharbor-mcp/SKILL\.md' 'Matching Claude copies with cross-client drift'

    [pscustomobject]@{ passed = $true; fingerprints = $final.Count; updates = $applied.Count }
} finally {
    foreach ($variable in 'GIT_CONFIG_NOSYSTEM', 'GIT_CONFIG_GLOBAL', 'GIT_ATTR_NOSYSTEM') {
        [Environment]::SetEnvironmentVariable($variable, $null, 'Process')
    }
    foreach ($entry in $savedGitVariables.GetEnumerator()) {
        [Environment]::SetEnvironmentVariable($entry.Key, $entry.Value, 'Process')
    }

    $item = Get-Item -LiteralPath $run -Force
    if ($item.Name -cne $name -or $item.Parent.FullName.TrimEnd('\', '/') -ine $temp.FullName.TrimEnd('\', '/') -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        @(Get-ChildItem -LiteralPath $item.FullName -Attributes ReparsePoint -Recurse -Force).Count) {
        throw 'Unexpected temporary directory. The skill fixture has been left untouched.'
    }
    Remove-Item -LiteralPath $item.FullName -Recurse -Force
}
