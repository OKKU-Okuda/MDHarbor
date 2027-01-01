#Requires -Version 5.1
<#
 @file Measure-MDHarborCpu.ps1
.SYNOPSIS
    Profile a focused offscreen MDHarbor automation run with local Unreal Insights.
.DESCRIPTION
    Build once, start a fresh test process per sample and read only MDHarbor CPU timers.
    Existing sessions and the trace store are never selected. All durations are milliseconds.
.PARAMETER Tests
    Exact plugin test names or dot-terminated groups supported by Test-Skyloom.
.PARAMETER PlanOnly
    Validate the selection without building, creating files, starting UE or opening a trace.
.PARAMETER KeepArtifacts
    Keep the local capture and Insights output for manual timeline analysis.
.EXAMPLE
    ./Measure-MDHarborCpu.ps1 -Tests MDHarbor.Storage.Loading.LargeSheet -Repeat 3
#>
[CmdletBinding()]
param(
    [ValidateNotNullOrEmpty()] [string[]] $Tests = @('MDHarbor.Storage.Loading.LargeSheet'),
    [ValidateSet('en', 'ja')] [string] $Culture = 'en',
    [ValidateRange(1, 20)] [int] $Repeat = 1,
    [string] $EngineRoot,
    [switch] $SkipBuild,
    [switch] $KeepArtifacts,
    [switch] $PlanOnly
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

<#
 @brief Parse the UE 5.9 statistics table without interpreting locale-specific decimal separators.
#>
function ConvertFrom-MDHarborTimer {
    param([Parameter(Mandatory)] $Row)
    if ($Row.Name -cnotmatch '\AMDHarbor::[A-Za-z0-9_:]+\z') { return }
    $cultureInfo = [Globalization.CultureInfo]::InvariantCulture
    $count = [long]::Parse($Row.Count, [Globalization.NumberStyles]::None, $cultureInfo)
    if ($count -lt 1) { throw 'Unexpected CPU timer count.' }
    $ms = @{}
    foreach ($column in 'Incl', 'Excl', 'I.Max', 'I.Avg') {
        $seconds = [double]::Parse($Row.$column, [Globalization.NumberStyles]::Float, $cultureInfo)
        if ($seconds -lt 0 -or [double]::IsInfinity(1000.0 * $seconds) -or [double]::IsNaN($seconds)) {
            throw "Invalid $column for $($Row.Name)."
        }
        $ms[$column] = [Math]::Round(1000.0 * $seconds, 4)
    }
    [pscustomobject]@{
        name = $Row.Name; count = $count; exclusiveMs = $ms.Excl; inclusiveMs = $ms.Incl
        maxMs = $ms.'I.Max'; averageMs = $ms.'I.Avg'
    }
}

<#
 @brief Analyze just this recording in a hidden process. Never connect to the interactive Insights UI.
#>
function Read-MDHarborTimers([string] $Folder, [string] $Insights) {
    $capture = Join-Path $Folder 'capture.utrace'
    if ((Get-Item -LiteralPath $capture).Length -le 0) { throw 'The CPU capture is empty.' }
    $log = Join-Path $Folder 'analysis.log'
    $csv = Join-Path $Folder 'timers.csv'
    $commands = Join-Path $Folder 'export.txt'
    $export = 'TimingInsights.ExportTimerStatistics "' + $csv.Replace('\', '/') + '"'
    [IO.File]::WriteAllText($commands, $export + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))

    $arguments = @('-NoUI', '-AutoQuit', '-DisableAnalysisCache', '-Unattended', '-NoAnalytics', '-NoSplash', '-NoCrashDialog',
        ('-OpenTraceFile="' + $capture + '"'), ('-ExecOnAnalysisCompleteCmd="@=' + $commands + '"'),
        ('-ABSLOG="' + $log + '"'))
    $analysis = Start-Process -FilePath $Insights -WorkingDirectory $Folder -ArgumentList $arguments -WindowStyle Hidden -PassThru
    try {
        if (!$analysis.WaitForExit(180000)) {
            $script:analysisActive = $true
            throw "Insights process $($analysis.Id) has not exited. Its files are still in use."
        }
        if ($analysis.ExitCode -ne 0 -or !(Test-Path -LiteralPath $csv -PathType Leaf)) {
            throw "Unreal Insights did not export CPU statistics. Exit code $($analysis.ExitCode)."
        }
    } finally {
        $analysis.Dispose()
    }

    # Check the CPU analysis independently of UE 5.9's memory tag diagnostics on CPU-only recordings.
    $complete = $false
    $invalidTags = 0
    # Close the short log before throwing on any line. PowerShell can leave a ReadLines iterator open on throw.
    foreach ($line in [IO.File]::ReadAllLines($log)) {
        if ($line -cmatch 'LogTraceServices: \[CpuProfiler\] Analysis completed \(.+ [1-9][0-9]* scopes,') {
            $complete = $true
        } elseif ($line -cmatch 'LogTraceServices: Error: \[MemAlloc\] Invalid Tag on Thread [0-9]+ \(Tracker=[0-9]+\)!$') {
            ++$invalidTags
        } elseif ($line -cmatch 'LogTraceServices: Error: \[MemAlloc\] TagTracker errors: ([0-9]+)$') {
            $invalidTags = [Math]::Max($invalidTags, [int]$Matches[1])
        } elseif ($line -match ': (?:Error|Fatal):') {
            throw 'Unreal Insights reported an analysis error. Use -KeepArtifacts to inspect analysis.log.'
        }
    }
    if (!$complete) { throw 'Unreal Insights did not finish analyzing CPU scopes.' }
    if ($invalidTags) { Write-Warning "Insights reported $invalidTags memory tag errors. CPU analysis completed. Do not use this trace for memory statistics." }

    # Read the exported table once. Skip unrelated engine timers before CSV parsing.
    $records = [Collections.Generic.List[string]]::new()
    $reader = [IO.File]::OpenText($csv)
    try {
        while ($null -ne ($line = $reader.ReadLine())) {
            if (!$records.Count -or $line -cmatch '^"?MDHarbor::') { $records.Add($line) }
        }
    } finally {
        $reader.Dispose()
    }
    $timers = @($records | ConvertFrom-Csv | ForEach-Object { ConvertFrom-MDHarborTimer $_ })
    if (!$timers.Count) { throw 'No MDHarbor CPU scopes were recorded. Check the selection, build and trace channel.' }
    if (@($timers | Group-Object name -CaseSensitive | Where-Object Count -gt 1).Count) {
        throw 'Duplicate MDHarbor CPU timers. Check that scope names identify a single operation.'
    }
    $timers | Sort-Object exclusiveMs -Descending
}

<#
 @brief Remove only known profiler outputs from this call. Leave changed or linked directories intact.
#>
function Remove-MDHarborCpuCapture([string] $Folder, [string] $Root, [string] $Id) {
    if ($Id -cnotmatch '\A[a-f0-9]{32}\z' -or
        [IO.Path]::GetFullPath($Folder) -cne [IO.Path]::GetFullPath((Join-Path $Root ".local/cpu-$Id"))) {
        throw 'Unexpected CPU capture location.'
    }
    $null = Resolve-MDHarborReleasePath $Folder
    $files = @(Get-ChildItem -LiteralPath $Folder -Force)
    foreach ($file in $files) {
        if ($file -isnot [IO.FileInfo] -or $file.IsReadOnly -or $file.LinkType -or
            ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            $file.Name -cnotin 'capture.utrace', 'capture.ucache', 'timers.csv', 'analysis.log', 'export.txt') {
            throw "Unexpected CPU capture output. Inspect $Folder."
        }
    }
    foreach ($file in $files) {
        $stream = [IO.File]::Open($file.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
        $stream.Dispose()
    }
    foreach ($file in $files) { [IO.File]::Delete($file.FullName) }
    [IO.Directory]::Delete($Folder, $false)
}

<# @brief Return the median across independent runs, never across individual calls within a run. #>
function Get-MDHarborMedian([double[]] $Values) {
    if (!$Values.Count) { throw 'A median requires a sample.' }
    [Array]::Sort($Values)
    $middle = $Values.Count -shr 1
    if ($Values.Count % 2) { return $Values[$middle] }
    return ($Values[$middle - 1] + $Values[$middle]) / 2
}

<# @brief Compare runs only for scopes present exactly once in each statistics table. #>
function Get-MDHarborTimerSummary([object[]] $Runs) {
    $groups = @($Runs | ForEach-Object { $_.timers } | Group-Object name -CaseSensitive)
    foreach ($group in $groups) {
        if ($group.Count -ne $Runs.Count) { continue }
        [pscustomobject]@{
            name = $group.Name; samples = $Runs.Count
            medianExclusiveMs = Get-MDHarborMedian $group.Group.exclusiveMs
            medianInclusiveMs = Get-MDHarborMedian $group.Group.inclusiveMs
            medianMaxMs = Get-MDHarborMedian $group.Group.maxMs
        }
    }
}

$workflow = Join-Path $PSScriptRoot '../../mdharbordev-workflow/scripts'
. (Join-Path $workflow 'Tests/Distribution/Resolve-MDHarborReleasePath.ps1')
$runner = Join-Path $workflow 'Test-Skyloom.ps1'
if (@($Tests -cnotlike 'MDHarbor.*').Count) { throw 'Select plugin tests for CPU profiling.' }
# Validate the exact workload before allocating a capture directory.
$selection = & $runner -Tests $Tests -Culture $Culture -Repeat $Repeat -PlanOnly
if ($selection.withoutFixture.Count) { throw 'Choose focused tests with active fixtures for profiling.' }
if ($PlanOnly) { return $selection }

$launch = & (Join-Path $workflow 'Start-Skyloom.ps1') -Mode Build -EngineRoot $EngineRoot -SkipBuild:$SkipBuild
$insights = Join-Path ([IO.Path]::GetDirectoryName($launch.Editor)) 'UnrealInsights.exe'
if (!(Test-Path -LiteralPath $insights -PathType Leaf)) { throw 'Unreal Insights is missing from the selected engine.' }
$samples = [Collections.Generic.List[object]]::new()
for ($iteration = 1; $iteration -le $Repeat; ++$iteration) {
    $id = [guid]::NewGuid().ToString('N')
    $folder = Join-Path $launch.Root ".local/cpu-$id"
    $null = Resolve-MDHarborReleasePath $folder -AllowNewDirectory
    $null = New-Item -ItemType Directory -Path $folder -ErrorAction Stop
    $script:analysisActive = $false
    $finished = $false
    try {
        $check = & $runner -Tests $Tests -Culture $Culture -EngineRoot $EngineRoot -SkipBuild -CpuTraceId $id
        if (!$check.passed -or $check.tests -ne $selection.expected.Count) { throw 'Incomplete profiling workload.' }
        $finished = $true
        $timers = @(Read-MDHarborTimers $folder $insights)
        if ('MDHarbor.Storage.Loading.LargeSheet' -cin $selection.expected -and
            ('MDHarbor::ReadSheet' -cnotin $timers.name -or 'MDHarbor::Parse' -cnotin $timers.name)) {
            throw 'The capture missed the sheet workload. Check the trace flush and editor build.'
        }
        $sample = $check.runs[0].automation
        $samples.Add([pscustomobject]@{
            iteration = $iteration; tests = $check.tests; startupMs = $sample.startupMs
            executionMs = $sample.executionMs; shutdownMs = $sample.shutdownMs; timers = $timers
            artifacts = if ($KeepArtifacts) { $folder } else { $null }
        })
    } finally {
        # A test may fail after its worker exits. Confirm the writer is gone before reclaiming a partial recording.
        if (!$finished -and !$KeepArtifacts) {
            try {
                $workers = @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Cmd.exe'" -ErrorAction Stop)
                $finished = !@($workers | Where-Object { !$_.CommandLine -or $_.CommandLine -like "*$id*" }).Count
            } catch {
                $finished = $false
            }
        }
        if ($KeepArtifacts -or !$finished -or $script:analysisActive) {
            Write-Host "Local CPU capture directory: $folder"
        } else {
            try { Remove-MDHarborCpuCapture $folder $launch.Root $id }
            catch { Write-Warning "CPU capture cleanup incomplete for $folder. $($_.Exception.Message)" }
        }
    }
}
[pscustomobject]@{
    passed = $true; tests = $selection.expected; culture = $Culture; runs = $samples.ToArray()
    summary = @(Get-MDHarborTimerSummary $samples.ToArray() | Sort-Object medianExclusiveMs -Descending)
}
