#Requires -Version 5.1
<#
 @file MDHarborGitHubReadOnly.ps1
 @brief Share the public GitHub request and response checks used by the development scripts.
#>

# Only the public API for the published repository is available to these checkers.
function Get-MDHarborGitHubResponse {
    param(
        [Parameter(Mandatory)]
        [ValidatePattern('\A(?:|/branches/main|/rules/branches/main|/commits/[0-9a-f]{40}/check-runs\?filter=latest&per_page=100|/git/ref/tags/v[0-9]+\.[0-9]+\.[0-9]+|/git/tags/[0-9a-f]{40}|/releases/tags/v[0-9]+\.[0-9]+\.[0-9]+)\z')]
        [AllowEmptyString()]
        [string] $Endpoint
    )

    $request = @{
        Uri = 'https://api.github.com/repos/OKKU-Okuda/MDHarbor' + $Endpoint
        Method = 'Get'
        Headers = @{ Accept = 'application/vnd.github+json'; 'X-GitHub-Api-Version' = '2022-11-28' }
        UserAgent = 'MDHarbor-public-repository-verifier'
        UseBasicParsing = $true
        MaximumRedirection = 0
        TimeoutSec = 30
        ErrorAction = 'Stop'
    }
    Invoke-RestMethod @request
}

function Get-MDHarborPublicRepository {
    $repository = Get-MDHarborGitHubResponse ''
    if ($repository.id -ne 1519155829 -or $repository.full_name -cne 'OKKU-Okuda/MDHarbor' -or
        $repository.private -isnot [bool] -or $repository.private) {
        throw 'The GitHub repository does not match the published MDHarbor repository.'
    }

    return $repository
}

# Git's effective URLs include insteadOf and pushInsteadOf rewrites. Report only
# the expected public URL so an unexpected remote cannot expose credentials.
function Get-MDHarborGitHubOriginMatch([string[]] $Urls) {
    return $Urls.Count -eq 1 -and $Urls[0] -cmatch '\Ahttps://github\.com/OKKU-Okuda/MDHarbor(?:\.git)?\z'
}

function Get-MDHarborGitCommit([string] $Root, [string] $Ref, [switch] $Tree) {
    $kind = if ($Tree) { 'tree' } else { 'commit' }
    $revision = $Ref + '^{' + $kind + '}'
    $protocols = $env:GIT_ALLOW_PROTOCOL
    try {
        $env:GIT_ALLOW_PROTOCOL = 'none'
        $id = & git --no-optional-locks --no-replace-objects -C $Root rev-parse --verify --quiet $revision
    } finally {
        $env:GIT_ALLOW_PROTOCOL = $protocols
    }
    if (!$LASTEXITCODE -and $id -cmatch '\A[0-9a-f]{40}\z') {
        return $id
    }
}

function Get-MDHarborMainProtection([object[]] $Rules) {
    $requiredCheck = $false
    foreach ($rule in $Rules) {
        if ($rule.type -ceq 'required_status_checks') {
            foreach ($check in $rule.parameters.required_status_checks) {
                if ($check.context -ceq 'Project files and offline tests' -and
                    $null -ne $check.PSObject.Properties['integration_id'] -and $check.integration_id -eq 15368) {
                    $requiredCheck = $true
                }
            }
        }
    }

    $types = @($Rules | Where-Object { $null -ne $_ } | ForEach-Object { $_.type })
    $deletion = 'deletion' -cin $types
    $forcePush = 'non_fast_forward' -cin $types
    $pullRequest = 'pull_request' -cin $types
    [pscustomobject]@{
        passed = $deletion -and $forcePush -and $pullRequest -and $requiredCheck
        deletionBlocked = $deletion
        forcePushBlocked = $forcePush
        pullRequestRequired = $pullRequest
        requiredActionsCheck = $requiredCheck
    }
}

function Get-MDHarborRequiredChecks([string] $Commit, $Response) {
    $runs = @($Response.check_runs | Where-Object { $null -ne $_ })
    if ($null -eq $Response.total_count -or $runs.Count -ne $Response.total_count) {
        throw 'The GitHub check response is incomplete.'
    }
    $runs = @($runs | Where-Object { $_.head_sha -ceq $Commit -and $null -ne $_.app -and $_.app.id -eq 15368 })
    $expected = [ordered]@{
        'Project files and offline tests' = '\AProject files and offline tests\z'
        'CodeQL GitHub Actions' = '\AAnalyze \(actions\)\z'
        'CodeQL C/C++' = '\AAnalyze \((?:c-)?cpp\)\z'
        'CodeQL C#' = '\AAnalyze \(csharp\)\z'
    }

    foreach ($name in $expected.Keys) {
        $latest = $runs | Where-Object { $_.name -cmatch $expected[$name] } |
            Sort-Object -Property id -Descending | Select-Object -First 1
        $state = 'pending'
        $status = 'missing'
        $conclusion = $null
        if ($null -ne $latest) {
            $status = $latest.status
            $conclusion = $latest.conclusion
            if ($status -ceq 'completed') {
                $state = if ($conclusion -ceq 'success') { 'passed' } else { 'failed' }
            }
        }

        [pscustomobject]@{
            name = $name
            state = $state
            status = $status
            conclusion = $conclusion
        }
    }
}

# Resolve the exact ref, including an annotated tag's indirection, without
# requesting a branch with the same name or changing any local refs.
function Get-MDHarborPublishedTagCommit([string] $Tag) {
    $reference = Get-MDHarborGitHubResponse "/git/ref/tags/$Tag"
    if ($reference.ref -cne "refs/tags/$Tag") {
        throw 'GitHub returned a different release tag.'
    }
    $object = $reference.object
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    while ($object.type -ceq 'tag') {
        $id = $object.sha
        if ($id -cnotmatch '\A[0-9a-f]{40}\z' -or !$seen.Add($id) -or $seen.Count -gt 16) {
            throw 'Unexpected annotated release tag chain.'
        }
        $annotation = Get-MDHarborGitHubResponse "/git/tags/$id"
        if ($annotation.sha -cne $id) {
            throw 'GitHub returned a different annotated tag object.'
        }
        $object = $annotation.object
    }

    if ($object.type -cne 'commit' -or $object.sha -cnotmatch '\A[0-9a-f]{40}\z') {
        throw 'The release tag must refer to a commit.'
    }
    return $object.sha
}

function Compare-MDHarborPublishedRelease([object[]] $LocalAssets, $Release, [string] $Tag, [string] $Commit, [string] $PublishedCommit) {
    if ($Release.tag_name -cne $Tag -or $Release.draft -isnot [bool] -or $Release.draft -or !$Release.published_at) {
        throw 'GitHub did not return the requested published release.'
    }

    $assets = @(foreach ($file in $LocalAssets) {
        $matches = @($Release.assets | Where-Object { $_.name -ceq $file.name })
        $same = $matches.Count -eq 1 -and $matches[0].state -ceq 'uploaded' -and
            $matches[0].size -eq $file.size -and $null -ne $matches[0].PSObject.Properties['digest'] -and
            $matches[0].digest -ceq $file.digest
        [pscustomobject]@{
            name = $file.name
            size = $file.size
            digest = $file.digest
            matchesPublished = $same
        }
    })
    $count = @($Release.assets).Count
    [pscustomobject]@{
        passed = $PublishedCommit -ceq $Commit -and $count -eq $LocalAssets.Count -and
            $false -cnotin $assets.matchesPublished
        publishedCommit = $PublishedCommit
        publishedAssetCount = $count
        assets = $assets
    }
}
