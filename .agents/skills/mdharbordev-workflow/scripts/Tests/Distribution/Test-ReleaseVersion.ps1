#Requires -Version 5.1
<#
 @file Test-ReleaseVersion.ps1
.SYNOPSIS
    Verify release version synchronization in an isolated checkout fixture.
#>
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$sync = Join-Path $PSScriptRoot '../../Distribution/Sync-ReleaseVersion.ps1'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../..'))
$fixture = Join-Path ([IO.Path]::GetTempPath()) ('MDHarbor-ReleaseVersion-' + [guid]::NewGuid().ToString('N'))
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$paths = @(
    'Plugins/MDHarbor/MDHarbor.uplugin'
    'Config/DefaultGame.ini'
    'Plugins/MDHarbor/CHANGELOG.md'
    'README.md'
    'README_ja.md'
    'Plugins/MDHarbor/README.md'
    'Plugins/MDHarbor/README_ja.md'
)

function Set-FixtureText([string] $RelativePath, [string] $Content) {
    [IO.File]::WriteAllText((Join-Path $fixture $RelativePath), $Content, $utf8)
}

function Get-FixtureText([string] $RelativePath) {
    return $utf8.GetString([IO.File]::ReadAllBytes((Join-Path $fixture $RelativePath)))
}

function Set-FixtureVersion([string] $Version, $PluginVersion) {
    $meta = @{ VersionName = $Version; Version = $PluginVersion }
    Set-FixtureText $paths[0] ($meta | ConvertTo-Json)
}

function Get-FixtureState {
    foreach ($relativePath in $paths) {
        $path = Join-Path $fixture $relativePath
        [Convert]::ToBase64String([IO.File]::ReadAllBytes($path)) + ' ' + [IO.File]::GetLastWriteTimeUtc($path).Ticks
    }
}

function Assert-ReleaseFailure([scriptblock] $Action, [string] $Message) {
    $before = @(Get-FixtureState)
    $failure = ''
    try {
        [void](& $Action)
    } catch {
        $failure = $_.Exception.Message
    }

    if (!$failure.Contains($Message)) {
        throw "Expected release synchronization failure '$Message'."
    }
    if (Compare-Object $before @(Get-FixtureState) -CaseSensitive) {
        throw 'Failed synchronization changed fixture contents or timestamps.'
    }
}

function Assert-ReleaseWriteConflicts {
    # Load the write functions without running the script so the edit can be placed after its snapshot.
    . (Join-Path $PSScriptRoot 'Resolve-MDHarborReleasePath.ps1')
    $tokens = $diagnostics = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile($sync, [ref]$tokens, [ref]$diagnostics)
    if ($diagnostics.Count) {
        throw 'Cannot parse the release version synchronizer.'
    }
    foreach ($name in 'Read-ReleaseText', 'Write-ReleaseDocuments') {
        $definition = $ast.Find({
            param($node)
            $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -ceq $name
        }, $false)
        if (!$definition) {
            throw "Missing release version function $name."
        }
        . ([scriptblock]::Create($definition.Extent.Text))
    }

    $relativePath = 'README.md'
    $original = Get-FixtureText $relativePath
    $body = $original.TrimStart([char]0xFEFF)
    $cases = @(
        @{ Snapshot = $body; Edited = [string][char]0xFEFF + $body }
        @{ Snapshot = $body + [char]0x00E9; Edited = $body + 'e' + [char]0x0301 }
    )
    try {
        foreach ($case in $cases) {
            $document = [pscustomobject]@{
                Name = $relativePath
                Path = Join-Path $fixture $relativePath
                Original = $case.Snapshot
                Updated = $case.Snapshot + "`nNew release metadata.`n"
            }
            Set-FixtureText $relativePath $case.Edited
            Assert-ReleaseFailure { Write-ReleaseDocuments @($document) } 'Release metadata changed during synchronization'
        }
    } finally {
        Set-FixtureText $relativePath $original
    }
}

[void][IO.Directory]::CreateDirectory($fixture)
try {
    foreach ($relativePath in $paths) {
        $destination = Join-Path $fixture $relativePath
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination))
        [IO.File]::Copy((Join-Path $root $relativePath), $destination)
        [IO.File]::SetAttributes($destination, [IO.FileAttributes]::Normal)
    }

    $original = & $sync -RepositoryRoot $fixture
    $version = if ($original.version -ceq '87.65.432') { '87.65.433' } else { '87.65.432' }
    $build = if ($original.editorBuild -ceq 'verified-build.42') { 'verified-build.43' } else { 'verified-build.42' }
    $history = (Get-FixtureText $paths[2]) -replace '\A[^\r\n]*', ''
    $oldLink = "https://github.com/OKKU-Okuda/MDHarbor/releases/download/v$($original.version)/MDHarbor-$($original.version)-source.zip"
    $oldGuide = "`r`n`r`n## 過去版`r`n`r`n[旧版]($oldLink)`r`n"
    $japanese = [string][char]0xFEFF + ((Get-FixtureText $paths[4]).TrimStart([char]0xFEFF) -replace '\r?\n', "`r`n")
    Set-FixtureText $paths[4] ($japanese + $oldGuide)
    $oldSetting = "`n[UnrelatedSettings]`nProjectVersion=$($original.version)`n"
    Set-FixtureText $paths[1] ((Get-FixtureText $paths[1]) + $oldSetting)

    Set-FixtureVersion $version 9001
    Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture } 'Release metadata differs'
    $applied = & $sync -RepositoryRoot $fixture -Apply
    if (!$applied.passed -or $applied.version -cne $version -or $applied.pluginVersion -ne 9001 -or
        $applied.editorBuild -cne $original.editorBuild -or $applied.changed.Count -ne 6) {
        throw 'Applying the new version returned unexpected release metadata.'
    }

    $expectedTitle = "# MDHarbor $version"
    if (![string]::Equals((Get-FixtureText $paths[2]).TrimStart([char]0xFEFF), ($expectedTitle + $history), [StringComparison]::Ordinal) -or
        !(Get-FixtureText $paths[1]).EndsWith($oldSetting, [StringComparison]::Ordinal)) {
        throw 'Version synchronization changed changelog history or unrelated project settings.'
    }
    $localized = Get-FixtureText $paths[4]
    if (!$localized.StartsWith([string][char]0xFEFF, [StringComparison]::Ordinal) -or
        $localized -match '(?<!\r)\n' -or !$localized.EndsWith($oldGuide, [StringComparison]::Ordinal)) {
        throw 'Version synchronization changed the guide encoding, line endings or historical link.'
    }
    foreach ($guidePath in $paths[3..6]) {
        $guide = Get-FixtureText $guidePath
        $zip = "MDHarbor-$version-UE5.9-Win64.zip"
        if (!$guide.Contains("https://github.com/OKKU-Okuda/MDHarbor/releases/download/v$version/$zip") -or
            !$guide.Contains("https://github.com/OKKU-Okuda/MDHarbor/releases/tag/v$version")) {
            throw 'A current package link or release tag was not synchronized.'
        }
    }

    Set-FixtureText $paths[6] ((Get-FixtureText $paths[6]).Replace($original.editorBuild, $build))
    Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -Apply } 'guide BuildIds disagree'
    Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -EditorBuild $build } 'Release metadata differs'
    $rebuild = & $sync -RepositoryRoot $fixture -EditorBuild $build -Apply
    if ($rebuild.editorBuild -cne $build -or $rebuild.changed.Count -ne 3) {
        throw 'The verified editor build ID did not update the three stale guides.'
    }

    $before = @(Get-FixtureState)
    $check = & $sync -RepositoryRoot $fixture
    $again = & $sync -RepositoryRoot $fixture -Apply
    if (!$check.passed -or $check.editorBuild -cne $build -or !$again.passed -or $again.changed.Count -or
        (Compare-Object $before @(Get-FixtureState) -CaseSensitive)) {
        throw 'Reapplying synchronized metadata changed a fixture file.'
    }

    Set-FixtureVersion '87.65.987' '9002'
    Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -Apply } 'nonnegative integer Version'
    Set-FixtureVersion '87.65.987' 9002
    $lastGuide = Get-FixtureText $paths[6]
    $zip = "MDHarbor-$version-source.zip"
    $link = '[`' + $zip + '`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v' + $version + '/' + $zip + ')'
    Set-FixtureText $paths[6] ($lastGuide.Replace($link, "$link $link"))
    Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -Apply } 'Expected one MDHarbor-source.zip release link'
    Set-FixtureText $paths[6] $lastGuide

    $config = Get-FixtureText $paths[1]
    $projectVersion = "ProjectVersion=$version"
    Set-FixtureText $paths[1] ($config.Replace($projectVersion, "$projectVersion`nprojectversion=invalid"))
    Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -Apply } 'Expected one ProjectVersion'
    Set-FixtureText $paths[1] $config

    $readOnlyFile = Join-Path $fixture $paths[6]
    [IO.File]::SetAttributes($readOnlyFile, [IO.FileAttributes]::ReadOnly)
    try {
        Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -Apply } 'Release metadata is read-only'
    } finally {
        [IO.File]::SetAttributes($readOnlyFile, [IO.FileAttributes]::Normal)
    }

    if ([IO.Path]::DirectorySeparatorChar -eq [char]92) {
        # The last document can still be read, but Windows will deny replacement.
        $lock = [IO.File]::OpenRead($readOnlyFile)
        try {
            Assert-ReleaseFailure { & $sync -RepositoryRoot $fixture -Apply } 'Replace'
        } finally {
            $lock.Dispose()
        }
    }
    Assert-ReleaseWriteConflicts
    if ([IO.Directory]::GetFiles($fixture, '.release-version-*', [IO.SearchOption]::AllDirectories).Length) {
        throw 'A synchronization left temporary or backup files.'
    }
} finally {
    $resolved = [IO.Path]::GetFullPath($fixture)
    $prefix = [IO.Path]::Combine([IO.Path]::GetTempPath(), 'MDHarbor-ReleaseVersion-')
    if ($resolved.StartsWith($prefix, [StringComparison]::Ordinal) -and [IO.Directory]::Exists($resolved)) {
        [IO.Directory]::Delete($resolved, $true)
    }
}

[pscustomobject]@{ passed = $true }
