#Requires -Version 5.1
<#
 @file Test-MDHarborPerforce.ps1
.SYNOPSIS
    Run focused MDHarbor source control tests and optional loopback Perforce workspaces.
.DESCRIPTION
    Quick runs eight offline tests in a single Japanese UE 5.9 process. Depot exercises
    the real provider in an isolated English editor for each selected line ending.
    Full builds once and runs both stages. No existing server or client can be selected.
.PARAMETER Suite
    Select Quick (default), Depot or Full. Supplying only LineEnd selects Depot.
.PARAMETER LineEnd
    Reader line endings for Depot and Full. Both selects win (CRLF), then unix (LF).
.PARAMETER PlanOnly
    Inspect test names and UE launch count from the source tree. No build, listener or files.
.PARAMETER EngineRoot
    UE 5.9 installation or its Engine directory. Uses the standard Skyloom discovery rules.
.PARAMETER SkipBuild
    Use current editor binaries. Keep launch and deployment checks enabled.
.PARAMETER KeepArtifacts
    Keep the temporary project, logs and depot after successful provider tests.
.EXAMPLE
    ./Test-MDHarborPerforce.ps1 -Suite Full -PlanOnly
.EXAMPLE
    ./Test-MDHarborPerforce.ps1
.EXAMPLE
    ./Test-MDHarborPerforce.ps1 -LineEnd unix -SkipBuild
#>
[CmdletBinding()]
param(
    [ValidateSet('Quick', 'Depot', 'Full')] [string] $Suite = 'Quick',
    [ValidateSet('win', 'unix', 'Both')] [string] $LineEnd = 'Both',
    [switch] $PlanOnly,
    [string] $EngineRoot,
    [switch] $SkipBuild,
    [switch] $KeepArtifacts
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$timer = [Diagnostics.Stopwatch]::StartNew()
$workflow = Join-Path $PSScriptRoot '../../mdharbordev-workflow/scripts'
$offline = Join-Path $workflow 'Test-Skyloom.ps1'
$start = Join-Path $workflow 'Start-Skyloom.ps1'
$fixture = Join-Path $PSScriptRoot 'Invoke-MDHarborDepotFixture.ps1'

if ($PSBoundParameters.ContainsKey('LineEnd')) {
    if (!$PSBoundParameters.ContainsKey('Suite')) { $Suite = 'Depot' }
    if ($Suite -eq 'Quick') { throw 'LineEnd requires Depot or Full. Quick does not start Perforce.' }
}
$names = @()
if ($Suite -ne 'Depot') {
    $names = @(
        'MDHarbor.Storage.SourceControl.LocalPerforceNames'
        'MDHarbor.Storage.SourceControl.IgnoreScope'
        'MDHarbor.Storage.SourceControl.MoveReservation'
        'MDHarbor.Storage.SourceControl.RevisionCache'
        'MDHarbor.Workspace.Updates.SingleFilePolicy'
        'MDHarbor.Workspace.Updates.SyncLifetime'
        'MDHarbor.Workspace.Updates.PendingNavigation'
        'MDHarbor.Workspace.Updates.DraftAndReload'
    )
    $selection = & $offline -Tests $names -Culture ja -PlanOnly
    if ($selection.processes -ne 1 -or $selection.withoutFixture.Count -or
        $selection.expected.Count -ne $names.Count -or (Compare-Object $names $selection.expected -CaseSensitive)) {
        throw 'The offline selection no longer matches the registered tests.'
    }
}
$endings = @()
if ($Suite -ne 'Quick') {
    $endings = @('win', 'unix')
    if ($LineEnd -ne 'Both') { $endings = @($LineEnd.ToLowerInvariant()) }
    if (!(Test-Path -LiteralPath $fixture -PathType Leaf)) { throw 'Missing private depot fixture.' }
    $source = Join-Path $PSScriptRoot '../../../../Plugins/MDHarbor/Source/MDHarborTests/Private/Workspace/MDHarborPerforceOpenSheetTests.cpp'
    $registered = 'IMPLEMENT_SIMPLE_AUTOMATION_TEST\(\s*FMDHarborPerforceOpenSheetTest,\s*"MDHarborPerforce\.OpenSheet"\s*,'
    if ([IO.File]::ReadAllText($source) -cnotmatch $registered -or
        [IO.File]::ReadAllText($fixture) -cnotmatch '(?m)^\$testName = ''MDHarborPerforce\.OpenSheet''\s*$' -or
        !(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Test-MDHarborDepotResult.ps1') -PathType Leaf)) {
        throw 'Missing MDHarborPerforce.OpenSheet registration, fixture selector or log checker.'
    }
}
$plan = [pscustomobject]@{
    Suite = $Suite
    QuickTests = $names
    DepotTests = @(if ($endings.Count) { 'MDHarborPerforce.OpenSheet' })
    LineEnds = $endings
    Processes = [int]($names.Count -gt 0) + $endings.Count
    Build = !$SkipBuild
    KeepArtifacts = [bool]$KeepArtifacts
}
if ($PlanOnly) { return $plan }

if ([IO.Path]::DirectorySeparatorChar -ne [char]92) { throw 'These tests require Windows.' }
if ($endings.Count) {
    $null = Get-Command git.exe -CommandType Application -ErrorAction Stop
    $null = Get-Command Get-NetTCPConnection -ErrorAction Stop
    foreach ($relative in 'Perforce/p4.exe', 'Perforce/Server/p4d.exe') {
        if (!(Test-Path -LiteralPath (Join-Path $env:ProgramFiles $relative) -PathType Leaf)) {
            throw "Missing $relative under Program Files. Use Quick for offline tests."
        }
    }
}
# Reuse one engine and build across stages. The common launcher guards an open checkout even with SkipBuild.
$launch = & $start -Mode Build -EngineRoot $EngineRoot -SkipBuild:$SkipBuild
$engine = [IO.Path]::GetFullPath((Join-Path (Split-Path -Parent $launch.Editor) '../..'))
$builtMs = $timer.ElapsedMilliseconds
$quickMs = 0
if ($names.Count) {
    $quick = & $offline -Tests $names -Culture ja -SkipBuild -EngineRoot $engine
    if (!$quick.passed -or $quick.tests -ne $names.Count -or $quick.withoutFixture.Count) {
        throw 'Offline source control checks incomplete.'
    }
    $quickMs = $quick.totalMs
}
$runs = [Collections.Generic.List[object]]::new()
foreach ($ending in $endings) {
    Write-Host "Testing a private Perforce depot with a $ending reader."
    $run = & $fixture -EngineRoot $engine -LineEnd $ending -KeepArtifacts:$KeepArtifacts
    if ($run.Test -cne $plan.DepotTests[0] -or $run.LineEnd -cne $ending -or
        $run.SyncRequests -ne 2 -or $run.EnglishHave -ne 2 -or $run.JapaneseHave -ne 1 -or
        $run.ManifestHave -ne 1 -or !$run.RecoveryVerified -or !$run.PrivateDraftIgnored -or !$run.ServerStopped -or
        $run.FixtureId -cnotmatch '^[0-9A-F]{32}$' -or $run.FixtureId -in @($runs | ForEach-Object { $_.FixtureId })) {
        throw "Incomplete or reused $ending depot fixture."
    }
    $runs.Add($run)
}
[pscustomobject]@{
    Passed = $true
    Suite = $plan.Suite
    QuickTests = $names.Count
    DepotRuns = $runs.ToArray()
    Processes = $plan.Processes
    BuildAndPreflightMs = $builtMs
    QuickMs = $quickMs
    TotalMs = $timer.ElapsedMilliseconds
}
