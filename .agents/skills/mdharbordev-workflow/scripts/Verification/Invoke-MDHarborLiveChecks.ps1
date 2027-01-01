#requires -Version 5.1
<#
.SYNOPSIS
    Run selected hidden MDHarbor checks sequentially on the already open sample editor.
.DESCRIPTION
    Reuse one verified transport. Each test creates and releases its own disposable session.
    Both runs the editor fixtures in two languages. Language-independent checks run once.
    This script never starts, closes or activates an editor and never changes its UI language.
.PARAMETER PlanOnly
    List the checks without opening a connection or reading the project library.
.PARAMETER StandardPacing
    Use ordinary editor pacing between fixtures and the standard Windows PID query for comparison.
.EXAMPLE
    .\Invoke-MDHarborLiveChecks.ps1 -ExpectedProcessId 1234 -Suite Quick -Language ja
.EXAMPLE
    .\Invoke-MDHarborLiveChecks.ps1 -ExpectedProcessId 1234 -Suite Full -Language Both
#>
[CmdletBinding()]
param(
    [ValidateRange(0, 2147483647)] [int] $ExpectedProcessId = 0,
    [ValidateSet('Full','Quick','Editor','Editing','Tables','Mermaid','Library','Structure','Workflow')]
    [string] $Suite = 'Full',
    [ValidateSet('en','ja','Both')] [string] $Language = 'Both',
    [ValidateRange(1,20)] [int] $Repeat = 1,
    [switch] $StandardPacing,
    [switch] $PlanOnly
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$clock = [Diagnostics.Stopwatch]::StartNew()
$stages = [Collections.Generic.List[object]]::new()
if ($Suite -in 'Full','Quick','Editor','Editing','Tables','Mermaid') {
    $editorSuite = if ($Suite -eq 'Editor') { 'Full' } else { $Suite }
    $languages = if ($Language -eq 'Both') { @('ja','en') } else { @($Language) }
    foreach ($label in $languages) {
        $stages.Add([pscustomobject]@{
            name = "Editor.$editorSuite.$label"; file = 'Invoke-MDHarborChecks.ps1'
            options = @{ Suite = $editorSuite; Language = $label }
        })
    }
}
if ($Suite -in 'Full','Library') {
    $stages.Add([pscustomobject]@{
        name = 'Library'; file = 'Invoke-MDHarborLibraryChecks.ps1'
        options = @{ AdditionalTargets = @(
            'ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse',
            'ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius'
        ) }
    })
}
if ($Suite -in 'Full','Structure') {
    $stages.Add([pscustomobject]@{name = 'Structure'; file = 'Invoke-MDHarborStructureChecks.ps1'; options = @{}})
}
if ($Suite -in 'Full','Workflow') {
    $stages.Add([pscustomobject]@{
        name = 'Workflow'; file = '../Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1'; options = @{}
    })
}
if (!$stages.Count) { throw 'No live checks were selected.' }
if ($PlanOnly) {
    return [pscustomobject]@{ suite = $Suite; stages = @($stages.ToArray().name); repeat = $Repeat }
}

Import-Module (Join-Path $PSScriptRoot '../../../mdharbor-mcp/scripts/MDHarbor.Mcp.psm1') -Force -ErrorAction Stop
. (Join-Path $PSScriptRoot 'MDHarborCheckPacing.ps1')
$project = Join-Path $PSScriptRoot '../../../../../MDHarborSample.uproject'
$client = Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId $ExpectedProcessId -RepeatedChecks:(!$StandardPacing)
$connectMs = $clock.ElapsedMilliseconds
$results = [Collections.Generic.List[object]]::new()
for ($index = 1; $index -le $Repeat; $index++) {
    foreach ($stage in $stages) {
        $options = $stage.options
        $file = Join-Path $PSScriptRoot $stage.file
        $started = $clock.ElapsedMilliseconds
        $pacing = $null
        if ($stage.file -in 'Invoke-MDHarborChecks.ps1','Invoke-MDHarborStructureChecks.ps1') {
            # Editor fixtures and one-shot structure scenarios both return to an idle editor between calls.
            $pacing = New-MDHarborCheckPacing -Client $client -StandardPacing:$StandardPacing
            $options.CheckPacing = $pacing
        }

        try {
            $result = & $file -ExpectedProcessId $client.EditorProcessId -SharedClient $client @options
        }
        finally {
            Stop-MDHarborCheckPacing -Pacing $pacing
        }

        $duration = $clock.ElapsedMilliseconds - $started
        if (!$result.passed -or ($result.PSObject.Properties['released'] -and !$result.released)) {
            throw "Live check $($stage.name) did not complete."
        }
        Write-Host "Run $index/$Repeat $($stage.name) $duration ms, $($result.requests) direct requests, $($result.slowTaskWaits) slow-task waits."
        $results.Add([pscustomobject]@{
            iteration = $index; name = $stage.name; elapsedMs = $duration; result = $result
            pacingCalls = if ($pacing) { $pacing.Calls } else { 0 }
            pacingRequests = if ($pacing) { $pacing.Requests } else { 0 }
            pacingConfirmed = if ($pacing) { $pacing.Confirmed } else { 0 }
        })
    }
}
[pscustomobject]@{
    passed = $true; suite = $Suite; editorProcessId = $client.EditorProcessId; repeat = $Repeat
    connectMs = $connectMs; totalMs = $clock.ElapsedMilliseconds; stages = $results.ToArray()
}
