#Requires -Version 5.1
<#
 @file Test-GitHubWorkflow.ps1
.SYNOPSIS
    Test public GitHub verification with local Git metadata and offline API responses.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'MDHarborGitHubReadOnly.ps1')

$stats = @{ checks = 0 }
function Assert-GitHubWorkflow([bool] $Condition, [string] $Message) {
    if (!$Condition) { throw $Message }
    $stats.checks++
}

function Assert-GitHubWorkflowError([scriptblock] $Command, [string] $Message, [string] $ErrorId) {
    $caught = $false
    try {
        & $Command | Out-Null
    } catch {
        if ($ErrorId) {
            if ($_.FullyQualifiedErrorId -cne $ErrorId) { throw }
        } elseif ($_.Exception.Message -notlike "*$Message*") {
            throw
        }
        $caught = $true
    }

    Assert-GitHubWorkflow $caught "Expected this error: $Message$ErrorId"
}

# The fixture takes the place of the only HTTP transport, including in child scripts.
$requests = [Collections.Generic.List[string]]::new()
$responses = @{}
function Invoke-RestMethod {
    param($Uri, $Method, $Headers, $UserAgent, $UseBasicParsing, $MaximumRedirection, $TimeoutSec, $ErrorAction)

    $prefix = 'https://api.github.com/repos/OKKU-Okuda/MDHarbor'
    if (!$Uri.StartsWith($prefix, [StringComparison]::Ordinal) -or $Method -cne 'Get' -or
        $MaximumRedirection -ne 0 -or $Headers.ContainsKey('Authorization')) {
        throw 'Unexpected HTTP request from a GitHub checker.'
    }
    $endpoint = $Uri.Substring($prefix.Length)
    $requests.Add($endpoint)
    if (!$responses.ContainsKey($endpoint)) { throw "Unexpected fixture endpoint: $endpoint" }
    return ,$responses[$endpoint]
}

$repoScript = Join-Path $PSScriptRoot 'Test-GitHubRepository.ps1'
$checksScript = Join-Path $PSScriptRoot 'Test-GitHubChecks.ps1'
$releaseScript = Join-Path $PSScriptRoot 'Test-PublishedRelease.ps1'
$tag = 'v1.2.3'
$commit = 'a' * 40
$otherCommit = 'b' * 40
$repoReport = & $repoScript
$offline = & $checksScript -Commit $commit
Assert-GitHubWorkflow (!$repoReport.online -and !$offline.online -and $requests.Count -eq 0) 'A default verifier used HTTP.'
Assert-GitHubWorkflow (!$offline.passed -and $offline.state -ceq 'notChecked') 'An offline result claimed the checks passed.'
Assert-GitHubWorkflowError { & $checksScript -Commit 'abcdef1' -Online } -ErrorId 'ParameterArgumentValidationError,Test-GitHubChecks.ps1'
Assert-GitHubWorkflowError { Get-MDHarborGitHubResponse 'https://example.invalid/' } -ErrorId 'ParameterArgumentValidationError,Get-MDHarborGitHubResponse'
Assert-GitHubWorkflowError { & $releaseScript -Commit $otherCommit -Tag $tag -Directory '.' } 'reviewed release commit'
Assert-GitHubWorkflow (Get-MDHarborGitHubOriginMatch @('https://github.com/OKKU-Okuda/MDHarbor.git')) 'The public origin did not match.'
Assert-GitHubWorkflow (!(Get-MDHarborGitHubOriginMatch @('https://github.com/other/MDHarbor.git'))) 'A different origin matched.'
Assert-GitHubWorkflow (!(Get-MDHarborGitHubOriginMatch @())) 'A missing origin matched.'
Assert-GitHubWorkflow (!(Get-MDHarborGitHubOriginMatch @('https://github.com/OKKU-Okuda/MDHarbor.git', 'https://example.invalid/MDHarbor.git'))) 'A second push destination matched.'

$responses[''] = [pscustomobject]@{ id = 1519155829; full_name = 'OKKU-Okuda/MDHarbor'; private = $false; default_branch = 'main' }
$rules = @(
    [pscustomobject]@{ type = 'deletion' }
    [pscustomobject]@{ type = 'non_fast_forward' }
    [pscustomobject]@{ type = 'pull_request' }
    [pscustomobject]@{ type = 'required_status_checks'; parameters = [pscustomobject]@{
        required_status_checks = @([pscustomobject]@{ context = 'Project files and offline tests'; integration_id = 15368 })
    } }
)
$mainCommit = if ($repoReport.trackingCommit) { $repoReport.trackingCommit } else { $commit }
$responses['/branches/main'] = [pscustomobject]@{
    name = 'main'
    protected = $true
    commit = [pscustomobject]@{ sha = $mainCommit; commit = [pscustomobject]@{ tree = [pscustomobject]@{ sha = $otherCommit } } }
}
$responses['/rules/branches/main'] = $rules
$public = & $repoScript -Online
Assert-GitHubWorkflow ($public.online -and $public.publicMainCommit -ceq $mainCommit -and $public.mainRules.passed) 'The protected main fixture did not match.'
Assert-GitHubWorkflow ($public.trackingMatchesPublicMain -eq [bool]$repoReport.trackingCommit) 'Tracking ref comparison did not match.'
$responses['/branches/main'].commit.sha = if ($mainCommit -ceq $commit) { $otherCommit } else { $commit }
$public = & $repoScript -Online
Assert-GitHubWorkflow (!$public.passed -and !$public.trackingMatchesPublicMain) 'A stale tracking ref was accepted.'
$rules[3].parameters.required_status_checks[0].integration_id = 42
Assert-GitHubWorkflow (!(Get-MDHarborMainProtection $rules).passed) 'The required context accepted another app.'
$responses[''].id = 1
Assert-GitHubWorkflowError { Get-MDHarborPublicRepository } 'does not match'
$responses[''].id = 1519155829

$names = @('Project files and offline tests', 'Analyze (actions)', 'Analyze (c-cpp)', 'Analyze (csharp)')
$runs = @(for ($i = 0; $i -lt $names.Count; $i++) {
    [pscustomobject]@{ id = ($i + 1); name = $names[$i]; head_sha = $commit; app = [pscustomobject]@{ id = 15368 }; status = 'completed'; conclusion = 'success' }
})
$checksPath = "/commits/$commit/check-runs?filter=latest&per_page=100"
$responses[$checksPath] = [pscustomobject]@{ total_count = $runs.Count; check_runs = $runs }
$checks = & $checksScript -Commit $commit -Online
Assert-GitHubWorkflow ($checks.passed -and $checks.checks.Count -eq 4) 'The four successful checks did not pass.'

$runs[1].head_sha = $otherCommit
$runs[2].app.id = 42
$runs[3].status = 'in_progress'
$runs[3].conclusion = $null
$checks = & $checksScript -Commit $commit -Online
Assert-GitHubWorkflow ($checks.state -ceq 'pending' -and !$checks.passed -and
    (@($checks.checks | Where-Object status -CEQ 'missing').Count -eq 2)) 'A foreign or unfinished check was accepted.'
$rerun = [pscustomobject]@{ id = 20; name = $names[0]; head_sha = $commit; app = [pscustomobject]@{ id = 15368 }; status = 'completed'; conclusion = 'failure' }
$responses[$checksPath].check_runs += $rerun
$responses[$checksPath].total_count++
$checks = & $checksScript -Commit $commit -Online
Assert-GitHubWorkflow ($checks.state -ceq 'failed' -and $checks.checks[0].conclusion -ceq 'failure') 'The earlier successful run masked a rerun failure.'
$responses[$checksPath].total_count++
Assert-GitHubWorkflowError { & $checksScript -Commit $commit -Online } 'check response is incomplete'

$reference = [pscustomobject]@{ ref = "refs/tags/$tag"; object = [pscustomobject]@{ type = 'commit'; sha = $commit } }
$responses["/git/ref/tags/$tag"] = $reference
Assert-GitHubWorkflow ((Get-MDHarborPublishedTagCommit $tag) -ceq $commit) 'The lightweight tag did not resolve.'
$annotation = [pscustomobject]@{ sha = $otherCommit; object = $reference.object }
$responses["/git/tags/$otherCommit"] = $annotation
$reference.object = [pscustomobject]@{ type = 'tag'; sha = $otherCommit }
Assert-GitHubWorkflow ((Get-MDHarborPublishedTagCommit $tag) -ceq $commit) 'The annotated tag did not resolve.'
$annotation.object = $reference.object
Assert-GitHubWorkflowError { Get-MDHarborPublishedTagCommit $tag } 'Unexpected annotated release tag chain'
$reference.ref = "refs/heads/$tag"
Assert-GitHubWorkflowError { Get-MDHarborPublishedTagCommit $tag } 'different release tag'

$zipNames = @('MDHarbor-1.2.3-source.zip', 'MDHarborSample-1.2.3-UE5.9-source.zip', 'MDHarbor-1.2.3-UE5.9-Win64.zip')
$files = @(foreach ($zip in $zipNames) {
    [pscustomobject]@{ name = $zip; size = 2048; digest = 'sha256:' + ('a' * 64) }
    [pscustomobject]@{ name = "$zip.sha256"; size = 95; digest = 'sha256:' + ('b' * 64) }
})
$release = [pscustomobject]@{
    tag_name = $tag
    draft = $false
    published_at = '2000-01-01T00:00:00Z'
    assets = @(foreach ($file in $files) {
        [pscustomobject]@{ name = $file.name; size = $file.size; digest = $file.digest; state = 'uploaded' }
    })
}
Assert-GitHubWorkflow (Compare-MDHarborPublishedRelease $files $release $tag $commit $commit).passed 'The six matching assets did not pass.'
Assert-GitHubWorkflow (!(Compare-MDHarborPublishedRelease $files $release $tag $commit $otherCommit).passed) 'A release at a different commit passed.'
$release.assets += $release.assets[0]
Assert-GitHubWorkflow (!(Compare-MDHarborPublishedRelease $files $release $tag $commit $commit).passed) 'An extra duplicate asset passed.'
$release.assets = $release.assets[0..5]
$release.assets[0].size++
$release.assets[1].digest = 'sha256:' + ('c' * 64)
$release.assets[2].name = $release.assets[2].name.ToLowerInvariant()
$release.assets[3].PSObject.Properties.Remove('digest')
$release.assets[4].state = 'starter'
$comparison = Compare-MDHarborPublishedRelease $files $release $tag $commit $commit
Assert-GitHubWorkflow (!$comparison.passed -and (@($comparison.assets | Where-Object matchesPublished).Count -eq 1)) 'A name, digest, upload state or size mismatch passed.'
$release.draft = $true
Assert-GitHubWorkflowError { Compare-MDHarborPublishedRelease $files $release $tag $commit $commit } 'requested published release'

[pscustomobject]@{ passed = $true; checks = $stats.checks; network = $false }
