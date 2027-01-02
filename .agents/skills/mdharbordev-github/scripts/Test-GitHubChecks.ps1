#Requires -Version 5.1
<#
 @file Test-GitHubChecks.ps1
.SYNOPSIS
    Check the project job and three CodeQL languages for one exact GitHub commit.
.PARAMETER Online
    Read the public API. Without this switch, return notChecked.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [ValidatePattern('\A[0-9a-f]{40}\z')] [string] $Commit,
    [switch] $Online
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'MDHarborGitHubReadOnly.ps1')

$Commit = $Commit.ToLowerInvariant()
$checks = @()
$state = 'notChecked'
if ($Online) {
    Get-MDHarborPublicRepository | Out-Null
    $response = Get-MDHarborGitHubResponse "/commits/$Commit/check-runs?filter=latest&per_page=100"
    $checks = @(Get-MDHarborRequiredChecks $Commit $response)
    $state = if ('failed' -in $checks.state) {
        'failed'
    } elseif ('pending' -in $checks.state) {
        'pending'
    } else {
        'passed'
    }
}

[pscustomobject]@{
    passed = $state -ceq 'passed'
    online = $Online.IsPresent
    commit = $Commit
    state = $state
    checks = $checks
}
