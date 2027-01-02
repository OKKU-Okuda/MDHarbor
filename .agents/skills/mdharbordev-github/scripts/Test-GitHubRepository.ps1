#Requires -Version 5.1
<#
 @file Test-GitHubRepository.ps1
.SYNOPSIS
    Inspect the effective Git origin and the local tracking ref for published main.
.PARAMETER Online
    Also check the repository identity, main tip, and active branch rules via the public API.
#>
[CmdletBinding()]
param([switch] $Online)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'MDHarborGitHubReadOnly.ps1')
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))

$fetchUrls = @()
$pushUrls = @()
if ('origin' -cin @(& git --no-optional-locks -C $root remote)) {
    $fetchUrls = @(& git --no-optional-locks -C $root remote get-url --all origin)
    $pushUrls = @(& git --no-optional-locks -C $root remote get-url --all --push origin)
}

$fetchMatches = Get-MDHarborGitHubOriginMatch $fetchUrls
$pushMatches = Get-MDHarborGitHubOriginMatch $pushUrls
$head = Get-MDHarborGitCommit $root 'HEAD'
$headTree = if ($head) { Get-MDHarborGitCommit $root $head -Tree }
$tracking = Get-MDHarborGitCommit $root 'refs/remotes/origin/main'
$branch = & git --no-optional-locks -C $root branch --show-current
$upstream = if ($branch) {
    & git --no-optional-locks -C $root for-each-ref '--format=%(upstream)' -- "refs/heads/$branch"
}

$result = [ordered]@{
    passed = $fetchMatches -and $pushMatches -and [bool]$tracking
    online = $Online.IsPresent
    repository = 'OKKU-Okuda/MDHarbor'
    expectedOrigin = 'https://github.com/OKKU-Okuda/MDHarbor.git'
    fetchUrlMatches = $fetchMatches
    pushUrlMatches = $pushMatches
    currentBranch = $branch
    upstreamIsPublicMain = $upstream -ceq 'refs/remotes/origin/main'
    head = $head
    headTree = $headTree
    trackingCommit = $tracking
    headMatchesTracking = [bool]$tracking -and $head -ceq $tracking
}
if ($Online) {
    $repo = Get-MDHarborPublicRepository
    $main = Get-MDHarborGitHubResponse '/branches/main'
    $protection = Get-MDHarborMainProtection (Get-MDHarborGitHubResponse '/rules/branches/main')
    $publicCommit = $main.commit.sha
    $publicTree = $main.commit.commit.tree.sha
    if ($main.name -cne 'main' -or $publicCommit -cnotmatch '\A[0-9a-f]{40}\z' -or
        $publicTree -cnotmatch '\A[0-9a-f]{40}\z') {
        throw 'GitHub did not return a valid main branch.'
    }

    $result.repositoryId = $repo.id
    $result.defaultBranch = $repo.default_branch
    $result.publicMainCommit = $publicCommit
    $result.publicMainTree = $publicTree
    $result.trackingMatchesPublicMain = $tracking -ceq $publicCommit
    $result.headMatchesPublicMain = $head -ceq $publicCommit
    $result.headTreeMatchesPublicMain = $headTree -ceq $publicTree
    $result.mainProtected = $main.protected -is [bool] -and $main.protected
    $result.mainRules = $protection
    $result.passed = $result.passed -and $repo.default_branch -ceq 'main' -and
        $result.trackingMatchesPublicMain -and $result.mainProtected -and $protection.passed
}

[pscustomobject]$result
