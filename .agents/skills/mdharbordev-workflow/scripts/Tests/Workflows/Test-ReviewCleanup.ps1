#Requires -Version 5.1
<#
 @file Test-ReviewCleanup.ps1
.SYNOPSIS
    Exercise review artifact cleanup in a disposable checkout without starting UE.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$verificationSource = Join-Path $PSScriptRoot '../../Verification'
$cleanupName = 'Remove-MDHarborReviewArtifacts.ps1'
$storageName = 'ReviewArtifactStorage.ps1'
$manifestName = '.mdharbor-review-artifacts.json'
$descriptor = 'Project/MDHarborSample.uproject'
$utf8 = [Text.UTF8Encoding]::new($false)

<# @brief Copy only the entry point, and its storage helper to an isolated checkout. #>
function New-ReviewCleanupCheckout {
    param([string] $Checkout)

    $verification = Join-Path $Checkout '.agents/skills/mdharbordev-workflow/scripts/Verification'
    [void][IO.Directory]::CreateDirectory($verification)
    foreach ($file in $cleanupName, $storageName) {
        Copy-Item -LiteralPath (Join-Path $verificationSource $file) -Destination $verification
    }
    Join-Path $verification $cleanupName
}

<# @brief Make a review-shaped directory with an independently checked project payload. #>
function New-ReviewCleanupFixture {
    param(
        [string] $Name = ('review-' + [Guid]::NewGuid().ToString('N').ToUpperInvariant()),
        [string] $State,
        [DateTime] $CompletedUtc,
        [switch] $WithProjectIgnore
    )

    $run = Join-Path $localFolder $Name
    [void][IO.Directory]::CreateDirectory($run)
    $lease = $null
    try {
        if ($State) {
            $lease = Open-ReviewArtifactLease -Root $checkout -Run $run -Create
        }
        [void][IO.Directory]::CreateDirectory((Join-Path $run 'Project'))
        [IO.File]::WriteAllText((Join-Path $run $descriptor), 'Review test project', $utf8)
        if ($WithProjectIgnore) {
            [IO.File]::WriteAllText((Join-Path $run 'Project/.gitignore'), "/Saved/`n", $utf8)
        }
        if ($State) {
            $recording = @{
                Root = $checkout; Run = $run; Lease = $lease; State = $State
                Kind = 'Review'; CompletedUtc = $CompletedUtc
            }
            [void](Save-ReviewArtifactManifest @recording)
        }
    } finally {
        if ($null -ne $lease) {
            $lease.Dispose()
        }
    }
    $run
}

<# @brief Reproduce the on-disk evidence left by the former runner without running Git or UE. #>
function New-ReviewCleanupLegacyFixture {
    param([switch] $Incomplete)

    $run = New-ReviewCleanupFixture
    $id = (Split-Path -Leaf $run).Substring('review-'.Length)
    $fixture = Join-Path $run "Project/MDHarborTests/$id"
    $output = Join-Path $run "Project/Saved/MDHarborWorkflow/$id"
    [void][IO.Directory]::CreateDirectory($fixture)
    [void][IO.Directory]::CreateDirectory($output)
    [IO.File]::WriteAllText((Join-Path $fixture '.fixture'), $id, $utf8)
    [IO.File]::WriteAllText((Join-Path $output 'Read.png'), 'Review test image', $utf8)
    $config = @'
[core]
    hooksPath = .git/disabled-hooks
[protocol]
    allow = never
[user]
    name = MDHarbor Review
    email = review@invalid
'@
    [IO.File]::WriteAllText((Join-Path $run '.gitconfig'), $config, $utf8)
    $result = if ($Incomplete) { 'Fail' } else { 'Success' }
    $test = 'Name={ReviewWorkflow} Path={MDHarbor.Slate.ReviewWorkflow}'
    $log = @(
        "LogAutomationController: Display: Test Started. $test"
        "LogAutomationController: Display: Test Completed. Result={$result} $test"
        'LogAutomationCommandLine: Display: ...Automation Test Queue Empty 1 tests performed.'
    )
    [IO.File]::WriteAllLines((Join-Path $run 'ReviewWorkflow.log'), $log, $utf8)
    foreach ($entry in Get-ChildItem -LiteralPath $run -Force -Recurse) {
        $entry.LastWriteTimeUtc = $old
    }
    [IO.Directory]::SetLastWriteTimeUtc($run, $old)
    $run
}

<# @brief Require a single reported decision for a particular synthetic review run. #>
function Assert-ReviewCleanupDecision {
    param([object[]] $Report, [string] $Run, [string] $Action)

    $rows = @($Report | Where-Object { $_.RunDirectory -eq $Run })
    if ($rows.Count -ne 1 -or $rows[0].Action -cne $Action) {
        $actions = ($rows | ForEach-Object { $_.Action }) -join ', '
        throw "Expected $Action for $(Split-Path -Leaf $Run). Reported: $actions."
    }
}

<# @brief Verify that a preserved run still contains its generated project payload. #>
function Assert-ReviewCleanupPreserved {
    param([string[]] $Runs)

    foreach ($run in $Runs) {
        $file = Join-Path $run $descriptor
        if (![IO.File]::Exists($file) -or [IO.File]::ReadAllText($file, $utf8) -cne 'Review test project') {
            throw "The review cleanup changed a protected fixture: $(Split-Path -Leaf $run)."
        }
    }
}

<# @brief Create a directory junction whose link and destination are both inside the test sandbox. #>
function New-ReviewCleanupJunction {
    param([string] $Path, [string] $Target)

    foreach ($entry in $Path, $Target) {
        if (![IO.Path]::GetFullPath($entry).StartsWith($sandbox + '\', [StringComparison]::OrdinalIgnoreCase)) {
            throw 'The review cleanup junction escaped its test root.'
        }
    }
    $links.Add($Path)
    [void](New-Item -Path $Path -ItemType Junction -Value $Target)
}

$parent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$fixtureName = 'mdh-review-cleanup-' + [Guid]::NewGuid().ToString('N')
$sandbox = Join-Path $parent $fixtureName
$links = [Collections.Generic.List[string]]::new()
$activeLease = $null
$locationPushed = $false
$reviewTestProcesses = @()

# Replace discovery only. The cleanup still operates on real directories, locks and junctions.
function Get-CimInstance {
    [CmdletBinding()]
    param([string] $ClassName, [string] $Filter)

    if ($ClassName -cne 'Win32_Process') {
        throw "Unexpected process inventory: $ClassName"
    }
    $reviewTestProcesses
}

[void](New-Item -Path $sandbox -ItemType Directory)
try {
    $checkout = Join-Path $sandbox 'Review Checkout'
    $localFolder = Join-Path $checkout '.local'
    $cleanup = New-ReviewCleanupCheckout $checkout
    Push-Location -LiteralPath $checkout
    $locationPushed = $true
    . (Join-Path (Split-Path -Parent $cleanup) $storageName)
    $now = [DateTime]::UtcNow
    $old = $now.AddDays(-7).AddHours(-1)
    $recent = $now.AddDays(-7).AddHours(1)

    # The two timestamps bracket the advertised default seven-day cutoff.
    $expired = New-ReviewCleanupFixture -State Showcase -CompletedUtc $old
    $fresh = New-ReviewCleanupFixture -State Failed -CompletedUtc $recent
    $kept = New-ReviewCleanupFixture -State Kept -CompletedUtc $old
    $busy = New-ReviewCleanupFixture -State Showcase -CompletedUtc $old
    $editorRun = New-ReviewCleanupFixture -State Showcase -CompletedUtc $old
    $tampered = New-ReviewCleanupFixture -State Showcase -CompletedUtc $old
    $edited = New-ReviewCleanupFixture -State Failed -CompletedUtc $old
    $innerLink = New-ReviewCleanupFixture -State Showcase -CompletedUtc $old
    $unrelated = New-ReviewCleanupFixture -Name 'review-notes'
    $invalid = New-ReviewCleanupFixture -Name ('review-' + ('Z' * 32))
    $unmarked = New-ReviewCleanupFixture
    $legacy = New-ReviewCleanupLegacyFixture
    $incomplete = New-ReviewCleanupLegacyFixture -Incomplete

    $modifiedManifest = Join-Path $tampered $manifestName
    $record = [IO.File]::ReadAllText($modifiedManifest, $utf8) | ConvertFrom-Json
    $record.FixtureId = [Guid]::NewGuid().ToString('N').ToUpperInvariant()
    [IO.File]::WriteAllText($modifiedManifest, ($record | ConvertTo-Json -Depth 8), $utf8)
    $before = [IO.File]::ReadAllText($modifiedManifest, $utf8)

    # Change the payload while preserving its length and timestamp.
    $editedProject = Join-Path $edited $descriptor
    $stamp = [IO.File]::GetLastWriteTimeUtc($editedProject)
    [IO.File]::WriteAllText($editedProject, 'Review edit project', $utf8)
    [IO.File]::SetLastWriteTimeUtc($editedProject, $stamp)

    $redirected = Join-Path $sandbox 'Outside the checkout'
    [void][IO.Directory]::CreateDirectory($redirected)
    $sentinel = Join-Path $redirected 'protected.txt'
    [IO.File]::WriteAllText($sentinel, 'Outside review checkout', $utf8)
    $linkedRun = Join-Path $localFolder ('review-' + [Guid]::NewGuid().ToString('N').ToUpperInvariant())
    New-ReviewCleanupJunction $linkedRun $redirected
    New-ReviewCleanupJunction (Join-Path $innerLink 'Project/Redirect') $redirected

    $activeLease = Open-ReviewArtifactLease -Root $checkout -Run $busy
    $project = Join-Path $editorRun $descriptor
    $reviewTestProcesses = @([pscustomobject]@{
        Name = 'UnrealEditor-Cmd.exe'
        ProcessId = 43210
        CommandLine = '"C:\Example Engine\UnrealEditor-Cmd.exe" "' + $project + '" -Unattended'
    })

    $protected = @(
        $fresh, $kept, $busy, $editorRun, $tampered, $innerLink,
        $unrelated, $invalid, $unmarked, $legacy, $incomplete
    )

    # A redirected .local must be refused even when it points to an expired, valid review run.
    $redirectedCheckout = Join-Path $sandbox 'Redirected Checkout'
    $redirectedCleanup = New-ReviewCleanupCheckout $redirectedCheckout
    New-ReviewCleanupJunction (Join-Path $redirectedCheckout '.local') $localFolder
    Push-Location -LiteralPath $redirectedCheckout
    try {
        $redirectedReport = @()
        try {
            $redirectedReport = @(& $redirectedCleanup -Apply)
        } catch {
            if ($_.Exception.Message -notmatch 'junction|reparse|redirect') { throw }
        }
        if (@($redirectedReport | Where-Object { $_.Action -cin 'Eligible', 'Removed' }).Count) {
            throw 'Cleanup followed a redirected .local directory.'
        }
        Assert-ReviewCleanupPreserved ($protected + $expired)
    } finally {
        Pop-Location
    }

    $preview = @(& $cleanup)
    Assert-ReviewCleanupDecision $preview $expired 'Eligible'
    foreach ($skipped in $fresh, $kept, $busy, $editorRun, $tampered, $edited, $linkedRun, $innerLink) {
        Assert-ReviewCleanupDecision $preview $skipped 'Skipped'
    }
    if (@($preview | Where-Object { $_.RunDirectory -in $unrelated, $invalid, $unmarked, $legacy, $incomplete }).Count) {
        throw 'Default preview reported unrelated or unmarked folders.'
    }
    if (@($preview | Where-Object { $_.Action -cin 'Eligible', 'Removed' }).Count -ne 1) {
        throw 'Default preview selected more than the single expired managed review.'
    }
    Assert-ReviewCleanupPreserved ($protected + $expired)

    $whatIf = @(& $cleanup -Apply -WhatIf)
    Assert-ReviewCleanupDecision $whatIf $expired 'Eligible'
    Assert-ReviewCleanupPreserved ($protected + $expired)

    $customAge = @(& $cleanup -OlderThanDays 6)
    Assert-ReviewCleanupDecision $customAge $fresh 'Eligible'
    Assert-ReviewCleanupPreserved $fresh

    $applied = @(& $cleanup -Apply -IncludeLegacy)
    Assert-ReviewCleanupDecision $applied $expired 'Removed'
    Assert-ReviewCleanupDecision $applied $legacy 'LegacyReview'
    Assert-ReviewCleanupDecision $applied $incomplete 'Skipped'
    if (@($applied | Where-Object { $_.RunDirectory -in $unrelated, $invalid }).Count) {
        throw 'Legacy discovery accepted an unrelated or invalid directory name.'
    }
    if ((Test-Path -LiteralPath $expired) -or @($applied | Where-Object { $_.Action -ceq 'Removed' }).Count -ne 1) {
        throw 'Apply did not remove exactly the one expired managed review.'
    }
    Assert-ReviewCleanupPreserved $protected
    if ([IO.File]::ReadAllText($modifiedManifest, $utf8) -cne $before -or
        [IO.File]::ReadAllText($editedProject, $utf8) -cne 'Review edit project' -or
        [IO.File]::ReadAllText($sentinel, $utf8) -cne 'Outside review checkout' -or
        !(Test-Path -LiteralPath $linkedRun -PathType Container) -or
        !(Test-Path -LiteralPath (Join-Path $innerLink 'Project/Redirect') -PathType Container)) {
        throw 'The cleanup changed a rejected marker, junction or its destination.'
    }

    # Confirm that a protected editor run is collectible after the editor exits.
    $reviewTestProcesses = @()
    $activeLease.Dispose()
    $activeLease = $null
    $released = @(& $cleanup -Apply)
    Assert-ReviewCleanupDecision $released $busy 'Removed'
    Assert-ReviewCleanupDecision $released $editorRun 'Removed'
    if ((Test-Path -LiteralPath $busy) -or (Test-Path -LiteralPath $editorRun)) {
        throw 'The released review runs were not removed.'
    }

    # The shorter ignore path used to be removed after the project descriptor.
    $sharedRun = New-ReviewCleanupFixture -State Showcase -CompletedUtc $old -WithProjectIgnore
    $sharedPath = Join-Path $sharedRun 'Project/.gitignore'
    $sharedFiles = @{}
    foreach ($relativePath in $descriptor, 'Project/.gitignore', $manifestName, '.mdharbor-review.lock') {
        $path = Join-Path $sharedRun $relativePath
        $sharedFiles[$path] = [IO.File]::ReadAllText($path, $utf8)
    }
    $reader = [IO.File]::Open($sharedPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        $blocked = @(& $cleanup -Apply)
        Assert-ReviewCleanupDecision $blocked $sharedRun 'Skipped'
        foreach ($path in $sharedFiles.Keys) {
            if (![IO.File]::Exists($path) -or [IO.File]::ReadAllText($path, $utf8) -cne $sharedFiles[$path]) {
                throw "A read-shared review was partially removed or changed: $(Split-Path -Leaf $path)."
            }
        }
    } finally {
        $reader.Dispose()
    }
    $retried = @(& $cleanup -Apply)
    Assert-ReviewCleanupDecision $retried $sharedRun 'Removed'
    if (Test-Path -LiteralPath $sharedRun) {
        throw 'The read-shared review remained after the reader was released.'
    }

    [pscustomobject]@{
        Passed = $true
        Cases = @(
            'Preview and apply'
            'Seven-day cutoff'
            'Explicit retention'
            'Live lease and editor process'
            'Read-shared file preserves the entire review for retry'
            'Unrelated, malformed and unmarked paths'
            'Payload changed after the manifest'
            'Run, nested and .local junctions'
            'Legacy reviews are preserved'
        )
    }
} finally {
    if ($null -ne $activeLease) {
        $activeLease.Dispose()
    }
    if ($locationPushed) {
        Pop-Location
    }
    $resolved = (Resolve-Path -LiteralPath $sandbox).ProviderPath
    if ($resolved -ine $sandbox -or [IO.Path]::GetDirectoryName($resolved) -ine $parent -or
        [IO.Path]::GetFileName($resolved) -cne $fixtureName -or
        ((Get-Item -LiteralPath $resolved -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected test fixture root. Test cleanup stopped.'
    }
    foreach ($link in $links) {
        $entry = Get-Item -LiteralPath $link -Force -ErrorAction SilentlyContinue
        if ($null -ne $entry) {
            if (!($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw 'A fixture junction was replaced. Test cleanup stopped.'
            }
            # Delete the junction itself without recursing into its destination.
            [IO.Directory]::Delete($link)
        }
    }
    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($resolved)
    while ($pending.Count) {
        foreach ($entry in Get-ChildItem -LiteralPath $pending.Pop() -Force) {
            if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw 'Unexpected junction. Test cleanup stopped.'
            }
            if ($entry -is [IO.DirectoryInfo]) {
                $pending.Push($entry.FullName)
            }
        }
    }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
