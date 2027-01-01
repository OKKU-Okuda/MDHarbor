#Requires -Version 5.1
<#
 @file New-SourceArchive.ps1
.SYNOPSIS
    Build and check a local, plugin-only ZIP from a reviewed Git checkout.
.DESCRIPTION
    Use a clean plugin directory in a standalone repository or a C++ host project.
    The archive is made from its committed subtree and contains no host commit ID.
    Existing packages are never overwritten. No remotes, tags or releases are created.
    Run this script from a trusted checkout, outside any nested build of the plugin.
.PARAMETER OutputDirectory
    Local directory outside the plugin. A missing directory is created on request.
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbordev-workflow/scripts/Distribution/New-SourceArchive.ps1 -OutputDirectory ../packages -WhatIf
#>
[CmdletBinding(SupportsShouldProcess)]
param([Parameter(Mandatory)][ValidateNotNullOrEmpty()][string] $OutputDirectory)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$plugin = [IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, '../../../../../Plugins/MDHarbor'))
$checker = [IO.Path]::Combine($PSScriptRoot, '../Tests/Distribution/Test-SourceArchive.ps1')
$descriptor = [IO.Path]::Combine($plugin, 'MDHarbor.uplugin')
$utf8 = [Text.UTF8Encoding]::new($false, $true)

# Work locally. Never place generated archives among the files being checked.
. (Join-Path $PSScriptRoot '../Tests/Distribution/Resolve-MDHarborReleasePath.ps1')
$destination = Resolve-MDHarborReleasePath $OutputDirectory -AllowNewDirectory
$separator = [IO.Path]::DirectorySeparatorChar
$inside = $destination.TrimEnd($separator) + $separator
if ($inside.StartsWith($plugin.TrimEnd($separator) + $separator, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose an output directory outside the plugin.'
}

# Git may be rooted at the plugin itself or above Plugins/MDHarbor.
$git = (Get-Command git -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$previous = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = $utf8
    $argsGit = @('--no-optional-locks', '-c', 'core.quotepath=false', '-C', $plugin)
    $tracked = & $git @argsGit ls-files --error-unmatch -- MDHarbor.uplugin
    if ($LASTEXITCODE -or $tracked -cne 'MDHarbor.uplugin') { throw 'Use a Git checkout of the plugin.' }
    $dirty = @(& $git @argsGit status --porcelain=v1 --untracked-files=normal -- .)
    if ($LASTEXITCODE -or $dirty.Count) { throw 'Review and commit changes inside the plugin before packaging.' }
    $repository = [string](& $git @argsGit rev-parse --show-toplevel)
    if ($LASTEXITCODE -or !$repository) { throw 'Cannot locate the Git working tree.' }
    $prefix = [string](& $git @argsGit rev-parse --show-prefix)
    if ($LASTEXITCODE) { throw 'Cannot locate the plugin subtree.' }
    $selector = if ($prefix) { 'HEAD:' + $prefix.TrimEnd('/') } else { 'HEAD^{tree}' }
    $tree = & $git @argsGit rev-parse --verify $selector
    if ($LASTEXITCODE -or $tree -cnotmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') { throw 'No committed plugin tree.' }
} finally {
    [Console]::OutputEncoding = $previous
}

$version = ($utf8.GetString([IO.File]::ReadAllBytes($descriptor)).TrimStart([char]0xFEFF) | ConvertFrom-Json).VersionName
if ($version -cnotmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Review the version in the plugin descriptor.' }
$name = "MDHarbor-$version-source.zip"
$zip = [IO.Path]::Combine($destination, $name)
$checksum = $zip + '.sha256'
if ((Test-Path -LiteralPath $zip) -or (Test-Path -LiteralPath $checksum)) { throw 'The ZIP or checksum already exists.' }
if (!$PSCmdlet.ShouldProcess($zip, 'Build and validate a local MDHarbor source package')) { return }

# Validate temporary outputs before making either of them available under a release filename.
[void][IO.Directory]::CreateDirectory($destination)
$stage = [IO.Path]::Combine($destination, '.mdh-package-' + [Guid]::NewGuid().ToString('N'))
$pendingZip = $stage + '.zip'
$pendingHash = $pendingZip + '.sha256'
try {
    # Starting the archive from the repository root avoids reapplying the host's subdirectory prefix.
    & $git --no-optional-locks -C $repository archive --format=zip --prefix=MDHarbor/ "--output=$pendingZip" $tree
    if ($LASTEXITCODE) { throw 'Could not archive the plugin subtree.' }
    $report = & $checker -ArchivePath $pendingZip -CompareWithSource
    if (!$report.passed -or !$report.sourceCompared -or $report.sha256 -cnotmatch '^[a-f0-9]{64}$') {
        throw 'The source verification did not complete.'
    }
    [IO.File]::WriteAllText($pendingHash, $report.sha256 + '  ' + $name + [char]10, $utf8)
    [IO.File]::Move($pendingZip, $zip)
    [IO.File]::Move($pendingHash, $checksum)
    [pscustomobject]@{
        archive = $zip
        checksum = $checksum
        version = $version
        files = $report.files
        sha256 = $report.sha256
    }
} finally {
    # Only discard the two unique intermediate files from this invocation.
    foreach ($tempFile in $pendingZip, $pendingHash) {
        if ([IO.File]::Exists($tempFile)) { [IO.File]::Delete($tempFile) }
    }
}
