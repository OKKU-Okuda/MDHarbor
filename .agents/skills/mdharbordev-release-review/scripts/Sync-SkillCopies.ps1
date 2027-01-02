#Requires -Version 5.1
<#
 @file Sync-SkillCopies.ps1
.SYNOPSIS
    Preview updates from the plugin's .agents skills. Use -Apply to write the reviewed copies.
.DESCRIPTION
    Only replace existing, unmodified Git files in the development checkout.
    Review the installer fingerprints separately with Get-SkillFingerprints.ps1.
#>
[CmdletBinding()]
param(
    [ValidateNotNullOrEmpty()] [string] $RepositoryRoot,
    [switch] $Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'SkillCopies.ps1')
. (Join-Path $PSScriptRoot '../../mdharbordev-workflow/scripts/Tests/Distribution/Resolve-MDHarborReleasePath.ps1')
if (!$PSBoundParameters.ContainsKey('RepositoryRoot')) { $RepositoryRoot = Join-Path $PSScriptRoot '../../../..' }
$root = Resolve-MDHarborReleasePath $RepositoryRoot
$null = Resolve-MDHarborReleasePath (Join-Path $root 'MDHarborSample.uproject') -Kind File
$plugin = Resolve-MDHarborReleasePath (Join-Path $root 'Plugins/MDHarbor')
$utf8 = [Text.UTF8Encoding]::new($false, $true)

<# @brief Read the exact index and HEAD entries without invoking checkout filters. #>
function Invoke-SkillGit {
    $result = & git --no-replace-objects -C $root @args
    if ($LASTEXITCODE -ne 0) { throw 'Cannot verify the development Git checkout.' }
    return $result
}

<# @brief Check the entire canonical tree once per phase, including deleted conflicts. #>
function Assert-SkillSourcesMerged {
    $unmerged = @(Invoke-SkillGit ls-files --unmerged -- Plugins/MDHarbor/.agents/skills/)
    if ($unmerged.Count) { throw "Unmerged skill source: $($unmerged -join ', ')" }
}

<# @brief Check the reviewed text itself, including changes Git stat caches may miss. #>
function Test-SkillDestination([string] $Path, $Payload) {
    $head = @(Invoke-SkillGit ls-tree HEAD -- $Path)
    if ($Payload.ReadOnly -or $head.Count -ne 1 -or $head[0] -cnotmatch '^100644 blob ([a-f0-9]+)\t(.+)$') {
        return $false
    }
    $blob = $Matches[1]
    if ($Matches[2] -cne $Path) { return $false }

    $index = @(Invoke-SkillGit ls-files -v --stage -- $Path)
    if ($index.Count -ne 1 -or $index[0] -cne ("H 100644 $blob 0" + [char]9 + $Path)) {
        return $false
    }

    # Match a Git blob's header and bytes. Allow checkout CRLF with a normalized LF blob.
    $algorithm = if ($blob.Length -eq 40) { 'SHA1' } else { 'SHA256' }
    foreach ($text in $Payload.Text, $Payload.Text.Replace("`r`n", "`n")) {
        $length = $utf8.GetByteCount($text)
        $stream = [IO.MemoryStream]::new($utf8.GetBytes("blob $length" + [char]0 + $text), $false)
        try {
            if ((Get-FileHash -InputStream $stream -Algorithm $algorithm).Hash -eq $blob) { return $true }
        } finally {
            $stream.Dispose()
        }
    }
    return $false
}

<# @brief Keep edits that reached the destination between the rollback check and replace. #>
function Restore-SkillCopy($Write) {
    $displaced = "$($Write.Temporary).rollback"
    try {
        $current = Read-ReviewedPayload $root $Write.Change.Path
        if (!$current.Text.Equals($Write.Change.Expected.Text)) { throw 'Copy changed after replacement.' }

        [IO.File]::Replace($Write.Backup, $Write.Path, $displaced)
        if (!$utf8.GetString([IO.File]::ReadAllBytes($displaced)).Equals($Write.Change.Expected.Text)) {
            throw 'Copy changed during rollback.'
        }
        [IO.File]::Delete($displaced)
    } catch {
        foreach ($retained in $Write.Backup, $displaced) {
            if ([IO.File]::Exists($retained)) { Write-Warning "Review retained skill backup: $retained" }
        }
    }
}

<# @brief Revalidate both sides and retain recoverable originals if a replacement fails. #>
function Write-SkillCopies($Changes) {
    $writes = [Collections.Generic.List[object]]::new()
    try {
        foreach ($change in $Changes) {
            $path = Join-Path $root $change.Path
            $null = Resolve-MDHarborReleasePath $path -Kind File
            $temporary = Join-Path ([IO.Path]::GetDirectoryName($path)) ('.skill-' + [guid]::NewGuid().ToString('N'))
            $file = [IO.File]::Open($temporary, [IO.FileMode]::CreateNew)
            $writes.Add([pscustomobject]@{ Change=$change; Path=$path; Temporary=$temporary; Backup="$temporary.bak"; Replaced=$false })
            try {
                $bytes = $utf8.GetBytes($change.Expected.Text)
                $file.Write($bytes, 0, $bytes.Length)
            } finally {
                $file.Dispose()
            }
        }

        Assert-SkillSourcesMerged
        foreach ($write in $writes) {
            $change = $write.Change
            $source = Read-ReviewedPayload $root $change.Source
            $current = Read-ReviewedPayload $root $change.Path
            if (!$source.Text.Equals($change.Expected.Text) -or !$current.Text.Equals($change.Original.Text) -or
                !(Test-SkillDestination $change.Path $current)) {
                throw "Skill changed during synchronization: $($change.Path)"
            }

            [IO.File]::Replace($write.Temporary, $write.Path, $write.Backup)
            $write.Replaced = $true
            if (!$utf8.GetString([IO.File]::ReadAllBytes($write.Backup)).Equals($change.Original.Text) -or
                !(Read-ReviewedPayload $root $change.Path).Text.Equals($change.Expected.Text)) {
                throw "Skill changed during replacement: $($change.Path)"
            }
        }

        # An earlier copy or its source may have been saved during a later replacement.
        Assert-SkillSourcesMerged
        $verified = @{}
        foreach ($write in $writes) {
            $change = $write.Change
            if (!$verified.ContainsKey($change.Source)) {
                $verified[$change.Source] = Read-ReviewedPayload $root $change.Source
            }
            if (!$verified[$change.Source].Text.Equals($change.Expected.Text) -or
                !(Read-ReviewedPayload $root $change.Path).Text.Equals($change.Expected.Text)) {
                throw "Skill changed before completion: $($change.Path)"
            }
        }
    } catch {
        foreach ($write in $writes) {
            if ($write.Replaced) {
                Restore-SkillCopy $write
            } elseif ([IO.File]::Exists($write.Backup)) {
                Write-Warning "Review retained skill backup: $($write.Backup)"
            }
        }
        throw
    } finally {
        foreach ($write in $writes) {
            if (!$write.Replaced) { [IO.File]::Delete($write.Temporary) }
        }
    }

    foreach ($write in $writes) { [IO.File]::Delete($write.Backup) }
}

if ($env:GIT_DIR -or $env:GIT_WORK_TREE -or $env:GIT_INDEX_FILE -or
    (Invoke-SkillGit rev-parse --is-inside-work-tree) -cne 'true' -or (Invoke-SkillGit rev-parse --show-prefix)) {
    throw 'Expected the root of a development Git checkout.'
}

Assert-SkillSourcesMerged
$changes = [Collections.Generic.List[object]]::new()
$blocked = [Collections.Generic.List[string]]::new()
$sources = @{}
foreach ($relative in Get-ReviewedSkillPaths $plugin) {
    $source = 'Plugins/MDHarbor/' + ($relative -creplace '^\.claude/', '.agents/')
    if (!$sources.ContainsKey($source)) { $sources[$source] = Read-ReviewedPayload $root $source }

    $targets = @($relative)
    if ($relative.StartsWith('.claude/')) { $targets += "Plugins/MDHarbor/$relative" }
    foreach ($target in $targets) {
        $actual = Read-ReviewedPayload $root $target
        if ($actual.Hash -ceq $sources[$source].Hash) { continue }

        $action = 'Update'
        if (!(Test-SkillDestination $target $actual)) {
            $blocked.Add($target)
            $action = 'Blocked'
        }
        $changes.Add([pscustomobject]@{
            Path=$target; Source=$source; Action=$action; Expected=$sources[$source]; Original=$actual
        })
    }
}

if ($Apply -and $changes.Count -and !$blocked.Count) {
    Write-SkillCopies $changes
    foreach ($change in $changes) { $change.Action = 'Updated' }
}
$changes | Select-Object Path, Source, Action
if ($blocked.Count) { throw "Blocked skill copies: $($blocked -join ', ')" }
