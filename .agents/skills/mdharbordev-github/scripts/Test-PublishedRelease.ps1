#Requires -Version 5.1
<#
 @file Test-PublishedRelease.ps1
.SYNOPSIS
    Check the three ZIPs and SHA-256 receipts against the release commit.
.PARAMETER RepositoryRoot
    Root of an existing Git checkout at the release commit. Defaults to this checkout.
.PARAMETER Commit
    Reviewed commit SHA. Defaults to the exact local release tag in the reference checkout.
.PARAMETER Online
    Also verify the public GitHub tag and the six uploaded names, sizes, and SHA-256 digests.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string] $Directory,
    [Parameter(Mandatory)] [ValidateScript({ $_ -cmatch '\Av[0-9]+\.[0-9]+\.[0-9]+\z' })] [string] $Tag,
    [ValidatePattern('\A[0-9a-f]{40}\z')] [string] $Commit,
    [string] $RepositoryRoot,
    [switch] $Online
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'MDHarborGitHubReadOnly.ps1')
$distribution = Join-Path $PSScriptRoot '../../mdharbordev-workflow/scripts/Tests/Distribution'
. (Join-Path $distribution 'Resolve-MDHarborReleasePath.ps1')

$root = if ($RepositoryRoot) {
    Resolve-MDHarborReleasePath $RepositoryRoot
} else {
    Resolve-MDHarborReleasePath (Join-Path $PSScriptRoot '../../../..')
}
$expected = if ($Commit) { $Commit.ToLowerInvariant() } else { Get-MDHarborGitCommit $root "refs/tags/$Tag" }
if (!$expected -or (Get-MDHarborGitCommit $root 'HEAD') -cne $expected) {
    throw 'Use an existing checkout at the reviewed release commit.'
}

$reviewArguments = @{ Directory = $Directory; ExpectedVersion = $Tag.Substring(1) }
if ($RepositoryRoot) {
    $reviewArguments.RepositoryRoot = $root
}
$review = & (Join-Path $distribution 'Test-ReleaseArchives.ps1') @reviewArguments
if (!$review.passed -or $review.commit -cne $expected -or $review.assets.Count -ne 6) {
    throw 'The archive review did not verify the six files against the release commit.'
}

$assets = @(foreach ($path in $review.assets) {
    $name = [IO.Path]::GetFileName($path)
    $file = [IO.File]::OpenRead((Resolve-MDHarborReleasePath $path -Kind File))
    try {
        $hash = (Get-FileHash -InputStream $file -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($hash -cne $review.sha256[$name]) {
            throw 'A release file changed after archive verification.'
        }
        [pscustomobject]@{ name = $name; size = $file.Length; digest = "sha256:$hash" }
    } finally {
        $file.Dispose()
    }
})

$result = [ordered]@{
    passed = $true
    online = $Online.IsPresent
    tag = $Tag
    commit = $expected
    editorBuild = $review.editorBuild
    assets = $assets
}
if ($Online) {
    Get-MDHarborPublicRepository | Out-Null
    $publishedCommit = Get-MDHarborPublishedTagCommit $Tag
    $release = Get-MDHarborGitHubResponse "/releases/tags/$Tag"
    $comparison = Compare-MDHarborPublishedRelease $assets $release $Tag $expected $publishedCommit
    $result.passed = $comparison.passed
    $result.publishedCommit = $comparison.publishedCommit
    $result.publishedAssetCount = $comparison.publishedAssetCount
    $result.assets = $comparison.assets
}

[pscustomobject]$result
