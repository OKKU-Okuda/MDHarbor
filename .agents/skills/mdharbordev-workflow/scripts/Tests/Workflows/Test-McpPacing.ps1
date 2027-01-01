#Requires -Version 5.1
<#
 @file Test-McpPacing.ps1
.SYNOPSIS
    Verify MCP pacing requests, fallback and cleanup with a simulated transport and clock.
#>
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$WarningPreference = 'Continue'
. (Join-Path $PSScriptRoot '../../Verification/MDHarborCheckPacing.ps1')

<#
 @brief Create an isolated transport with one optional fault after a request applies.
#>
function New-PacingProbe {
    return @{
        Calls = [Collections.Generic.List[hashtable]]::new()
        Owner = $null
        NextReply = $null
        NextAttempts = 1
    }
}

<#
 @brief Advance the verification clock without depending on host scheduling.
#>
function New-PacingClock {
    $clock = [pscustomobject]@{ ElapsedMilliseconds = 0 }
    Add-Member -InputObject $clock -MemberType ScriptMethod -Name Restart -Value { $this.ElapsedMilliseconds = 0 }
    return $clock
}

<#
 @brief Record each request and simulate ownership on the server.
#>
function Invoke-MDHarborTool {
    param($Client, $Toolset, $Name, $Arguments)
    $probe.Calls.Add(@{ Client = $Client; Toolset = $Toolset; Name = $Name; Arguments = $Arguments })

    $attempts = $probe.NextAttempts
    $probe.NextAttempts = 1
    if ($attempts -eq 0) {
        throw "Unavailable MDHarbor toolset $Toolset."
    }
    # Two IDs simulate a slow-task refusal followed by one successful retry.
    $Client.Id += $attempts

    if ($null -ne $probe.Owner -and $probe.Owner -cne $Arguments.runId) {
        return @{ ok = $false; error = 'Another verification run owns pacing.' }
    }

    $probe.Owner = $null
    if ($Arguments.bEnable) {
        $probe.Owner = $Arguments.runId
    }

    if ($null -ne $probe.NextReply) {
        $reply = $probe.NextReply
        $probe.NextReply = $null
        return & $reply
    }
    return @{ ok = $true; enabled = $Arguments.bEnable }
}

<#
 @brief Assert the number of tool invocations made at a named step.
#>
function Assert-PacingCalls {
    param([string] $Step, [int] $Expected)
    if ($probe.Calls.Count -ne $Expected) {
        throw "$Step invoked the pacing tool $($probe.Calls.Count) times, expected $Expected."
    }
}

<#
 @brief Compare pacing telemetry against the tool calls and RPC attempts in the fixture.
#>
function Assert-PacingCounters {
    param([string] $Step, [hashtable] $Pacing, [int] $Calls, [int] $Requests)
    Assert-PacingCalls $Step $Calls
    if ($Pacing.Calls -ne $Calls -or $Pacing.Requests -ne $Requests) {
        throw "$Step reported $($Pacing.Calls) tool calls and $($Pacing.Requests) RPC attempts, expected $Calls and $Requests."
    }
}

<#
 @brief Verify the transport route, argument types and the identity of an existing owner.
#>
function Assert-PacingRequest {
    param([string] $Step, [hashtable] $Call, [hashtable] $Client, [bool] $Enable, [string] $RunId = '')
    if (![object]::ReferenceEquals($Call.Client, $Client) -or $Call.Toolset -cne 'Verification' -or
        $Call.Name -cne 'SetVerificationPacing') {
        throw "$Step used an unexpected client or tool."
    }
    if ($Call.Arguments -isnot [hashtable] -or $Call.Arguments.Count -ne 2 -or
        $Call.Arguments.bEnable -isnot [bool] -or $Call.Arguments.bEnable -ne $Enable -or
        $Call.Arguments.runId -isnot [string] -or $Call.Arguments.runId -notmatch '\A[0-9a-f]{32}\z' -or
        $Call.Arguments.runId -ceq ('0' * 32)) {
        throw "$Step must send a nonzero 32-digit GUID and bEnable=$Enable."
    }
    if ($RunId -and $Call.Arguments.runId -cne $RunId) {
        throw "$Step changed the run ID."
    }
}

<#
 @brief Ensure successful and skipped operations are silent and a fallback emits one warning.
#>
function Assert-PacingOutput {
    param([string] $Step, [object[]] $Output, [switch] $Warning)
    if ($Warning) {
        if ($Output.Count -ne 1 -or $Output[0] -isnot [Management.Automation.WarningRecord]) {
            throw "$Step must warn exactly once and continue without producing a result."
        }
        if ($Output[0].Message -like '*Synthetic transport failure*') {
            throw "$Step exposed the transport exception in its warning."
        }
        return
    }
    if ($Output.Count -ne 0) {
        throw "$Step produced unexpected output."
    }
}

$checks = 0
$client = @{ name = 'first fixture client'; Id = 7 }
$probe = New-PacingProbe
$pacing = New-MDHarborCheckPacing -Client $client
if ($pacing -isnot [hashtable]) {
    throw 'Creating pacing must return a single state object.'
}
Assert-PacingCalls 'Creating pacing' 0
$pacing.Timer = New-PacingClock
$pacing.Timer.ElapsedMilliseconds = 8000

try {
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Starting pacing' $output
    Assert-PacingCalls 'Starting pacing' 1
    Assert-PacingRequest 'Starting pacing' $probe.Calls[0] $client $true
    $runId = $probe.Calls[0].Arguments.runId

    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Updating just after starting' $output
    Assert-PacingCalls 'Updating just after starting' 1

    $pacing.Timer.ElapsedMilliseconds = 999
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Updating after 999 ms' $output
    Assert-PacingCalls 'Updating after 999 ms' 1

    $pacing.Timer.ElapsedMilliseconds = 1000
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Updating after 1000 ms' $output
    Assert-PacingCalls 'Updating after 1000 ms' 2
    Assert-PacingRequest 'Updating after 1000 ms' $probe.Calls[1] $client $true $runId

    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Updating just after renewal' $output
    Assert-PacingCalls 'Updating just after renewal' 2
} finally {
    $output = @(Stop-MDHarborCheckPacing -Pacing $pacing 3>&1)
}

Assert-PacingOutput 'Stopping pacing in finally' $output
Assert-PacingCalls 'Stopping pacing in finally' 3
Assert-PacingRequest 'Stopping pacing in finally' $probe.Calls[2] $client $false $runId
if ($null -ne $probe.Owner) {
    throw 'The simulated server still has an owner after release.'
}
$output = @(
    Stop-MDHarborCheckPacing -Pacing $pacing 3>&1
    Update-MDHarborCheckPacing -Pacing $pacing 3>&1
)
Assert-PacingOutput 'Stopping and updating a released run' $output
Assert-PacingCalls 'Stopping and updating a released run' 3
$checks++

$probe = New-PacingProbe
$otherClient = @{ name = 'second fixture client'; Id = 19 }
$pacing = New-MDHarborCheckPacing -Client $client
$other = New-MDHarborCheckPacing -Client $otherClient
$pacing.Timer = New-PacingClock
$other.Timer = New-PacingClock
$replacementOwner = [guid]::NewGuid().ToString('N')

try {
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Starting the first owner' $output
    Assert-PacingCalls 'Starting the first owner' 1
    Assert-PacingRequest 'Starting the first owner' $probe.Calls[0] $client $true
    $runId = $probe.Calls[0].Arguments.runId

    $output = @(Update-MDHarborCheckPacing -Pacing $other 3>&1)
    Assert-PacingOutput 'Starting the competing owner' $output -Warning
    Assert-PacingCalls 'Starting the competing owner' 2
    Assert-PacingRequest 'Starting the competing owner' $probe.Calls[1] $otherClient $true
    if ($probe.Calls[1].Arguments.runId -ieq $runId -or $probe.Owner -cne $runId) {
        throw 'The rejected run must use a distinct ID and preserve the first owner.'
    }

    $other.Timer.ElapsedMilliseconds = 1000
    $output = @(Update-MDHarborCheckPacing -Pacing $other 3>&1)
    Assert-PacingOutput 'Updating after a rejected start' $output
    Assert-PacingCalls 'Updating after a rejected start' 2

    # Simulate another run taking ownership after the first lease expires.
    $probe.Owner = $replacementOwner
    $pacing.Timer.ElapsedMilliseconds = 1000
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Updating after losing ownership' $output -Warning
    Assert-PacingCalls 'Updating after losing ownership' 3
    Assert-PacingRequest 'Updating after losing ownership' $probe.Calls[2] $client $true $runId

    $pacing.Timer.ElapsedMilliseconds = 1000
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Updating after a rejected update' $output
    Assert-PacingCalls 'Updating after a rejected update' 3
} finally {
    $output = @(
        Stop-MDHarborCheckPacing -Pacing $other 3>&1
        Stop-MDHarborCheckPacing -Pacing $pacing 3>&1
    )
}

Assert-PacingOutput 'Stopping explicitly rejected runs' $output
Assert-PacingCalls 'Stopping explicitly rejected runs' 3
if ($probe.Owner -cne $replacementOwner) {
    throw 'An explicitly rejected run altered the current owner.'
}
$checks++

$probe = New-PacingProbe
$standard = New-MDHarborCheckPacing -Client $client -StandardPacing
$unstarted = New-MDHarborCheckPacing -Client $client

$output = @(
    Update-MDHarborCheckPacing -Pacing $standard 3>&1
    Stop-MDHarborCheckPacing -Pacing $standard 3>&1
    Stop-MDHarborCheckPacing -Pacing $unstarted 3>&1
    Update-MDHarborCheckPacing -Pacing $null 3>&1
    Stop-MDHarborCheckPacing -Pacing $null 3>&1
)

Assert-PacingOutput 'Using standard, unstarted or null pacing' $output
Assert-PacingCalls 'Using standard, unstarted or null pacing' 0
$checks++

$probe = New-PacingProbe
$meteredClient = @{ name = 'counter fixture client'; Id = 41 }
$pacing = New-MDHarborCheckPacing -Client $meteredClient
$pacing.Timer = New-PacingClock
$probe.NextAttempts = 2

try {
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Starting after a slow-task retry' $output
    Assert-PacingCounters 'Starting after a slow-task retry' $pacing 1 2
    $runId = $probe.Calls[0].Arguments.runId

    $pacing.Timer.ElapsedMilliseconds = 1000
    $probe.NextAttempts = 0
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Refusing renewal before dispatch' $output -Warning
    Assert-PacingCounters 'Refusing renewal before dispatch' $pacing 2 2
    if ($probe.Owner -cne $runId) {
        throw 'A refusal before dispatch changed the existing owner.'
    }
} finally {
    $probe.NextAttempts = 2
    $output = @(Stop-MDHarborCheckPacing -Pacing $pacing 3>&1)
}

Assert-PacingOutput 'Releasing after a slow-task retry' $output
Assert-PacingCounters 'Releasing after a slow-task retry' $pacing 3 4
Assert-PacingRequest 'Releasing after a slow-task retry' $probe.Calls[2] $meteredClient $false $runId
if ($null -ne $probe.Owner) {
    throw 'The simulated server retained the previous owner after release.'
}
$checks++

$probe = New-PacingProbe
$pacing = New-MDHarborCheckPacing -Client $meteredClient
$probe.NextAttempts = 0

try {
    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
    Assert-PacingOutput 'Refusing start before dispatch' $output -Warning
    Assert-PacingCounters 'Refusing start before dispatch' $pacing 1 0
    if ($null -ne $probe.Owner) {
        throw 'The simulated server gained an owner despite the refusal before dispatch.'
    }
} finally {
    $output = @(Stop-MDHarborCheckPacing -Pacing $pacing 3>&1)
}

Assert-PacingOutput 'Stopping after a start refused before dispatch' $output
Assert-PacingCounters 'Stopping after a start refused before dispatch' $pacing 1 0
$checks++

$faults = [ordered]@{
    'transport exception' = { throw 'Synthetic transport failure.' }
    'empty reply' = { return $null }
    'non-Boolean success flag' = { return @{ ok = 'true'; enabled = $Arguments.bEnable } }
    'incorrect enabled flag' = { return @{ ok = $true; enabled = !$Arguments.bEnable } }
}
foreach ($phase in 'Start', 'Update', 'Stop') {
    foreach ($fault in $faults.Keys) {
        $step = "$phase with $fault"
        $probe = New-PacingProbe
        $pacing = New-MDHarborCheckPacing -Client $client
        $pacing.Timer = New-PacingClock
        $checkFailure = 'Simulated verification failure.'
        $WarningPreference = 'Continue'
        if ($fault -ceq 'transport exception') {
            # A caller's warning policy must neither abort the checks nor replace a check failure.
            $WarningPreference = 'Stop'
        }

        try {
            try {
                if ($phase -ceq 'Start') {
                    $probe.NextReply = $faults[$fault]
                }
                $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
                Assert-PacingOutput $step $output -Warning:($phase -ceq 'Start')
                Assert-PacingCalls $step 1
                Assert-PacingRequest $step $probe.Calls[0] $client $true
                $runId = $probe.Calls[0].Arguments.runId

                if ($phase -ceq 'Update') {
                    $probe.NextReply = $faults[$fault]
                    $pacing.Timer.ElapsedMilliseconds = 1000
                    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
                    Assert-PacingOutput $step $output -Warning
                    Assert-PacingCalls $step 2
                    Assert-PacingRequest $step $probe.Calls[1] $client $true $runId
                }
                $callsBeforeStop = $probe.Calls.Count

                if ($phase -ceq 'Stop') {
                    $probe.NextReply = $faults[$fault]
                } else {
                    $pacing.Timer.ElapsedMilliseconds = 1000
                    $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)
                    Assert-PacingOutput "$step fallback" $output
                    Assert-PacingCalls "$step fallback" $callsBeforeStop
                }

                throw $checkFailure
            } finally {
                $output = @(Stop-MDHarborCheckPacing -Pacing $pacing 3>&1)
            }
        } catch {
            if ($_.Exception.Message -cne $checkFailure) {
                throw
            }
        }

        Assert-PacingOutput "$step cleanup" $output -Warning:($phase -ceq 'Stop')
        Assert-PacingCalls "$step cleanup" ($callsBeforeStop + 1)
        Assert-PacingRequest "$step cleanup" $probe.Calls[$callsBeforeStop] $client $false $runId
        if ($null -ne $probe.Owner) {
            throw "$step left the simulated owner active after release."
        }

        $output = @(Stop-MDHarborCheckPacing -Pacing $pacing 3>&1)
        Assert-PacingOutput "$step repeated cleanup" $output
        Assert-PacingCalls "$step repeated cleanup" ($callsBeforeStop + 1)
        $checks++
    }
}

$inactiveError = 'No active verification run.'
$releaseCases = @(
    @{
        Step = 'Stopping after the lease expired'
        Reply = @{ ok = $false; inactive = $true; error = $inactiveError }
        Warn = $false
    }
    @{
        Step = 'Stopping with a string inactive flag'
        Reply = @{ ok = $false; inactive = ' true '; error = $inactiveError }
        Warn = $true
    }
    @{
        Step = 'Stopping with an unconfirmed inactive flag'
        Reply = @{ ok = $false; inactive = $false; error = $inactiveError }
        Warn = $true
    }
    @{
        Step = 'Stopping with an ordinary refusal'
        Reply = @{ ok = $false; error = 'Another verification run owns pacing.' }
        Warn = $true
    }
    @{
        Step = 'Stopping with an empty inactive diagnostic'
        Reply = @{ ok = $false; inactive = $true; error = '' }
        Warn = $true
    }
    @{
        Step = 'Stopping with a numeric inactive diagnostic'
        Reply = @{ ok = $false; inactive = $true; error = 1 }
        Warn = $true
    }
    @{
        Step = 'Stopping with a string success flag'
        Reply = @{ ok = 'false'; inactive = $true; error = $inactiveError }
        Warn = $true
    }
)
foreach ($releaseCase in $releaseCases) {
    $step = $releaseCase.Step
    $releaseClient = @{ name = 'release fixture client'; Id = 0 }
    $probe = New-PacingProbe
    $pacing = New-MDHarborCheckPacing -Client $releaseClient
    $pacing.Timer = New-PacingClock

    try {
        $output = @(Update-MDHarborCheckPacing -Pacing $pacing 3>&1)

        Assert-PacingOutput "$step start" $output
        Assert-PacingCounters "$step start" $pacing 1 1
        Assert-PacingRequest "$step start" $probe.Calls[0] $releaseClient $true
        $runId = $probe.Calls[0].Arguments.runId
        if ($probe.Owner -cne $runId) {
            throw "$step did not start with an active owner."
        }

        # Simulate the editor expiring the lease during a pause without waiting in real time.
        $pacing.Timer.ElapsedMilliseconds = 30000
        $probe.Owner = $null
        $probe.NextReply = { return $releaseCase.Reply }
    } finally {
        $output = @(Stop-MDHarborCheckPacing -Pacing $pacing 3>&1)
    }

    Assert-PacingOutput $step $output -Warning:$releaseCase.Warn
    Assert-PacingCounters $step $pacing 2 2
    Assert-PacingRequest $step $probe.Calls[1] $releaseClient $false $runId
    if ($null -ne $probe.Owner) {
        throw "$step reactivated the expired owner."
    }

    $output = @(
        Stop-MDHarborCheckPacing -Pacing $pacing 3>&1
        Update-MDHarborCheckPacing -Pacing $pacing 3>&1
    )

    Assert-PacingOutput "$step repeated cleanup and update" $output
    Assert-PacingCounters "$step repeated cleanup and update" $pacing 2 2
    $checks++
}

[pscustomobject]@{ passed = $true; checks = $checks; network = $false }
