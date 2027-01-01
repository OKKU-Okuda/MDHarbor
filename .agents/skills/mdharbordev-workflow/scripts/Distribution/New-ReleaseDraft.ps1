#Requires -Version 5.1
<#
.SYNOPSIS
    Review three ZIPs and their SHA-256 receipts. Only -Upload sends them to an existing GitHub tag.
.DESCRIPTION
    The default mode is offline. Publishing the draft requires a separate action in GitHub.
#>
[CmdletBinding(SupportsShouldProcess)]
param([Parameter(Mandatory)][string] $Directory, [switch] $Upload)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../..'))
$repo = 'OKKU-Okuda/MDHarbor'

# A short commit reference is ambiguous when a branch and a tag have the same name.
# Start at the exact tag ref, then resolve annotated tag objects without touching local Git refs.
function Get-MDHarborTagCommit([string] $Repository, [string] $TagName) {
    $reference = @(gh api "repos/$Repository/git/ref/tags/$TagName")
    if ($LASTEXITCODE -or !$reference.Count) { throw 'The release tag must already exist on GitHub.' }
    $ref = ($reference -join [char]10) | ConvertFrom-Json
    if ($ref.ref -cne "refs/tags/$TagName") { throw 'The returned reference is not the requested release tag.' }
    $object = $ref.object
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    while ($object.type -ceq 'tag') {
        $id = $object.sha
        if ($id -cnotmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$' -or !$seen.Add($id)) {
            throw 'Unexpected annotated release tag.'
        }
        $annotation = @(gh api "repos/$Repository/git/tags/$id")
        if ($LASTEXITCODE -or !$annotation.Count) { throw 'The annotated tag could not be verified.' }
        $resolved = ($annotation -join [char]10) | ConvertFrom-Json
        if ($resolved.sha -cne $id) { throw 'The annotated release tag changed during verification.' }
        $object = $resolved.object
    }
    if ($object.type -cne 'commit' -or $object.sha -cnotmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') {
        throw 'The release tag must refer to a commit.'
    }
    return $object.sha
}

$review = & (Join-Path $PSScriptRoot '../Tests/Distribution/Test-ReleaseArchives.ps1') -Directory $Directory
if (!$review.passed -or $review.assets.Count -ne 6) { throw 'The three matching release archives are required.' }
$v = $review.version
$tag = "v$v"
$files = $review.assets
[pscustomobject]@{
    repository = $repo
    tag = $tag
    assets = $files
    draft = $true
    verified = $true
    commit = $review.commit
    editorBuild = $review.editorBuild
}
if (!$Upload -or !$PSCmdlet.ShouldProcess("$repo $tag", 'Upload the six reviewed files to a new draft release')) { return }
$changes = @(git --no-optional-locks --no-replace-objects -C $root status --porcelain)
if ($LASTEXITCODE -or $changes.Count) { throw 'Use the clean checkout that produced the archives.' }
$head = git --no-replace-objects -C $root rev-parse --verify HEAD
if ($LASTEXITCODE -or $head -cne $review.commit) { throw 'The verified commit changed before upload.' }
$remote = Get-MDHarborTagCommit $repo $tag
if ($remote -cne $head) { throw 'The existing GitHub tag must identify this commit.' }
$notes = @"
## UE 5.9 / Win64
- MDHarbor-$v-UE5.9-Win64.zip - prebuilt editor plugin. Extract MDHarbor into the project Plugins directory.
- MDHarbor-$v-source.zip - plugin source for local builds.
- MDHarborSample-$v-UE5.9-source.zip - Skyloom Relay sample project and bilingual design library.

Verify each ZIP against its adjacent SHA-256 file. Install into a clean folder. For a different editor build ID, build from source.
Mermaid is optional and installed separately. The plugin and sample were generated with OpenAI Codex.

[Japanese guide](https://github.com/$repo/blob/$tag/README_ja.md) / [English guide](https://github.com/$repo/blob/$tag/README.md)
"@
# Recheck the exact six bytestrings after confirmation. Hold each Windows file open
# for reading only until the CLI finishes, including the adjacent checksum receipts.
$locks = @()
try {
    foreach ($path in $files) {
        $leaf = [IO.Path]::GetFileName($path)
        $file = [IO.File]::OpenRead($path)
        $locks += $file
        if ((Get-FileHash -InputStream $file -Algorithm SHA256).Hash.ToLowerInvariant() -cne $review.sha256[$leaf]) {
            throw 'The release files changed after verification.'
        }
    }
    gh release create $tag @files --repo $repo --draft --verify-tag --title "MDHarbor $v for Unreal Engine 5.9" --notes $notes
    if ($LASTEXITCODE) { throw 'Draft creation failed. Inspect GitHub before retrying.' }
} finally {
    foreach ($file in $locks) { $file.Dispose() }
}
