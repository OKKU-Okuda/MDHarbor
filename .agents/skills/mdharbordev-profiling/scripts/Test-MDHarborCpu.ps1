#Requires -Version 5.1
<#
.SYNOPSIS
    Check profiling selection, timer statistics and cleanup without launching UE or Unreal Insights.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$measure = Join-Path $PSScriptRoot 'Measure-MDHarborCpu.ps1'
$checks = @{ passed = 0 }
$cpuProbe = @{
    folder = ''
    executable = ''
    starts = 0
    waits = 0
    disposals = 0
    rows = @()
    log = @('LogTraceServices: [CpuProfiler] Analysis completed (2 threads, 10 timers, 12 spec ids, 20 scopes, 100 bytes).')
}
$encoding = [Text.UTF8Encoding]::new($false)

function Assert-CpuCheck([bool] $Condition, [string] $Message) {
    if (!$Condition) { throw $Message }
    ++$checks.passed
}

function Assert-CpuRejection([scriptblock] $Action, [string] $Diagnostic, [type] $Cause) {
    try {
        $null = & $Action
    } catch {
        if (($Diagnostic -and $_.Exception.Message -like $Diagnostic) -or
            ($Cause -and ($Cause.IsInstanceOfType($_.Exception) -or $Cause.IsInstanceOfType($_.Exception.InnerException)))) {
            ++$checks.passed
            return
        }
        throw
    }
    throw "Expected a profiling error matching '$Diagnostic' or '$Cause'."
}

# Supply a synthetic statistics file through the same export boundary as Insights.
function Start-Process {
    param([string] $FilePath, [string] $WorkingDirectory, [string[]] $ArgumentList,
        [string] $WindowStyle, [switch] $PassThru)

    $captureArgument = '-OpenTraceFile="' + (Join-Path $cpuProbe.folder 'capture.utrace') + '"'
    $commandArgument = '-ExecOnAnalysisCompleteCmd="@=' + (Join-Path $cpuProbe.folder 'export.txt') + '"'
    if ($FilePath -cne $cpuProbe.executable -or $WorkingDirectory -cne $cpuProbe.folder -or
        $WindowStyle -cne 'Hidden' -or !$PassThru -or $captureArgument -cnotin $ArgumentList -or
        $commandArgument -cnotin $ArgumentList -or '-NoUI' -cnotin $ArgumentList) {
        throw 'The profiler did not request an isolated statistics export.'
    }
    $export = [IO.File]::ReadAllText((Join-Path $cpuProbe.folder 'export.txt'))
    $csv = Join-Path $cpuProbe.folder 'timers.csv'
    $exportCommand = 'TimingInsights.ExportTimerStatistics "' + $csv.Replace('\', '/') + '"'
    if ($export.TrimEnd() -cne $exportCommand) { throw 'Insights was given a different export destination.' }

    ++$cpuProbe.starts
    [IO.File]::WriteAllLines($csv, [string[]]$cpuProbe.rows, $encoding)
    [IO.File]::WriteAllLines((Join-Path $cpuProbe.folder 'analysis.log'), [string[]]$cpuProbe.log, $encoding)
    $process = [pscustomobject]@{ ExitCode = 0; state = $cpuProbe }
    $process | Add-Member -MemberType ScriptMethod -Name WaitForExit -Value {
        param([int] $Timeout)
        ++$this.state.waits
        return $Timeout -gt 0
    }
    $process | Add-Member -MemberType ScriptMethod -Name Dispose -Value { ++$this.state.disposals }
    $process
}

$default = . $measure -PlanOnly
Assert-CpuCheck ((Get-MDHarborMedian @(4, 100, 3)) -eq 4 -and (Get-MDHarborMedian @(10, 1, 2, 3)) -eq 2.5) 'Median calculation changed.'
Assert-CpuCheck (($default.expected -join ',') -ceq 'MDHarbor.Storage.Loading.LargeSheet' -and
    $default.processes -eq 1 -and !$default.play) 'The default profiling selection changed.'
$chosen = & $measure -PlanOnly -Tests MDHarbor.Slate.SpecSearch,MDHarbor.Storage.Loading.LargeSheet -Culture ja -Repeat 3
Assert-CpuCheck (($chosen.expected -join ',') -ceq 'MDHarbor.Slate.SpecSearch,MDHarbor.Storage.Loading.LargeSheet' -and
    $chosen.culture -ceq 'ja' -and $chosen.repeat -eq 3 -and $chosen.processes -eq 3 -and !$chosen.play -and
    !$cpuProbe.starts) 'An explicit plan did not preserve the selection, language or repetition.'
Assert-CpuRejection { & $measure -PlanOnly -Tests MDHarborSample.Gameplay.Counter } 'Select plugin tests*'
Assert-CpuRejection { & $measure -PlanOnly -Tests MDHarbor.Storage.NoRegisteredTimerFixture } 'No registered tests match*'
Assert-CpuRejection { & $measure -PlanOnly -Tests MDHarbor. } 'Choose focused tests*'

$valid = @{
    Name = 'MDHarbor::ReadSheet'
    Count = '2'
    Incl = '0.0045'
    Excl = '0.00125'
    'I.Max' = '0.0035'
    'I.Avg' = '0.00225'
}
foreach ($invalid in @(
    @{ Column = 'Count'; Value = '0'; Diagnostic = 'Unexpected CPU timer count.*' }
    @{ Column = 'Count'; Value = '2.5'; Cause = [FormatException] }
    @{ Column = 'Excl'; Value = '-0.0001'; Diagnostic = 'Invalid Excl*' }
    @{ Column = 'Incl'; Value = 'NaN'; Diagnostic = 'Invalid Incl*' }
    @{ Column = 'Incl'; Value = '1e307'; Diagnostic = 'Invalid Incl*' }
    @{ Column = 'I.Max'; Value = 'Infinity'; Diagnostic = 'Invalid I.Max*' }
    @{ Column = 'I.Avg'; Value = '0,001'; Cause = [FormatException] }
)) {
    $row = $valid.Clone()
    $row[$invalid.Column] = $invalid.Value
    Assert-CpuRejection { ConvertFrom-MDHarborTimer ([pscustomobject]$row) } $invalid['Diagnostic'] $invalid['Cause']
}
$other = [pscustomobject]@{ Name = 'Engine::ReadSheet'; Count = 'not a number' }
Assert-CpuCheck (@(ConvertFrom-MDHarborTimer $other).Count -eq 0) 'A non-plugin timer reached numeric parsing.'

$temp = [IO.DirectoryInfo]::new([IO.Path]::GetTempPath())
$name = 'MDHarbor-CPU-' + [guid]::NewGuid().ToString('N')
$run = Join-Path $temp.FullName $name
$id = [guid]::NewGuid().ToString('N')
$folder = Join-Path $run ".local/cpu-$id"
$neighbor = Join-Path $run ('.local/cpu-' + [guid]::NewGuid().ToString('N'))
if (Test-Path -LiteralPath $run) { throw 'A fresh CPU fixture directory is required.' }
$null = [IO.Directory]::CreateDirectory($folder)
try {
    $cpuProbe.folder = $folder
    $cpuProbe.executable = Join-Path $run 'UnrealInsights.fixture.exe'
    [IO.File]::WriteAllText($cpuProbe.executable, 'Fixture only.', $encoding)
    $capture = Join-Path $folder 'capture.utrace'
    [IO.File]::WriteAllText($capture, '', $encoding)
    Assert-CpuRejection { Read-MDHarborTimers $folder $cpuProbe.executable } 'The CPU capture is empty.*'
    Assert-CpuCheck (!$cpuProbe.starts) 'An empty capture attempted to start analysis.'
    [IO.File]::WriteAllText($capture, 'Synthetic capture.', $encoding)

    $cpuProbe.rows = @(
        'Name,Count,Incl,Excl,I.Max,I.Avg'
        '"Engine::Tick",invalid,invalid,invalid,invalid,invalid'
        '"mdharbor::WrongCase",invalid,invalid,invalid,invalid,invalid'
        '"MDHarbor::bad name",invalid,invalid,invalid,invalid,invalid'
        '"MDHarbor::ReadSheet",2,0.0045,0.00125,0.0035,0.00225'
        'MDHarbor::ReadSheet::Decode,2,0.00325,0.00325,0.0025,0.001625'
    )
    $timers = @(Read-MDHarborTimers $folder $cpuProbe.executable)
    Assert-CpuCheck ($timers.Count -eq 2 -and $timers[0].name -ceq 'MDHarbor::ReadSheet::Decode' -and
        $timers[0].inclusiveMs -eq 3.25 -and $timers[0].exclusiveMs -eq 3.25 -and
        $timers[1].name -ceq 'MDHarbor::ReadSheet' -and $timers[1].count -eq 2 -and
        $timers[1].inclusiveMs -eq 4.5 -and $timers[1].exclusiveMs -eq 1.25 -and
        $timers[1].maxMs -eq 3.5 -and $timers[1].averageMs -eq 2.25) `
        'Nested timers were combined, misconverted or sorted by the wrong duration.'

    $summary = @(Get-MDHarborTimerSummary @(
        [pscustomobject]@{ timers = $timers }
        [pscustomobject]@{ timers = @($timers[1]) }
    ))
    Assert-CpuCheck ($summary.Count -eq 1 -and $summary[0].name -ceq 'MDHarbor::ReadSheet' -and
        $summary[0].medianInclusiveMs -eq 4.5 -and $summary[0].medianMaxMs -eq 3.5) 'A missing timer biased the comparison.'

    $cpuProbe.rows = $cpuProbe.rows[0..2]
    Assert-CpuRejection { Read-MDHarborTimers $folder $cpuProbe.executable } 'No MDHarbor CPU scopes were recorded.*'
    Assert-CpuCheck ($cpuProbe.starts -eq 2 -and $cpuProbe.waits -eq 2 -and $cpuProbe.disposals -eq 2) `
        'The synthetic analysis process was not waited on and disposed on each export.'

    $cpuProbe.log = @('LogTraceServices: [CpuProfiler] Analysis started.')
    Assert-CpuRejection { Read-MDHarborTimers $folder $cpuProbe.executable } 'Unreal Insights did not finish*'
    $cpuProbe.log = @('LogTraceServices: Error: [CpuProfiler] Unexpected end of trace.')
    Assert-CpuRejection { Read-MDHarborTimers $folder $cpuProbe.executable } 'Unreal Insights reported an analysis error*'

    foreach ($file in 'capture.ucache', 'analysis.log') {
        [IO.File]::WriteAllText((Join-Path $folder $file), 'Known profiler output.', $encoding)
    }
    $null = [IO.Directory]::CreateDirectory($neighbor)
    $neighborCapture = Join-Path $neighbor 'capture.utrace'
    [IO.File]::WriteAllText($neighborCapture, 'Another capture.', $encoding)
    Assert-CpuRejection { Remove-MDHarborCpuCapture $neighbor $run $id } 'Unexpected CPU capture location.*'
    Assert-CpuCheck ([IO.File]::ReadAllText($neighborCapture) -ceq 'Another capture.') 'Cleanup changed another capture.'

    $unexpected = Join-Path $folder 'keep.txt'
    [IO.File]::WriteAllText($unexpected, 'Keep me.', $encoding)
    $before = @((Get-ChildItem -LiteralPath $folder -Force).Name | Sort-Object)
    Assert-CpuRejection { Remove-MDHarborCpuCapture $folder $run $id } 'Unexpected CPU capture output.*'
    Assert-CpuCheck (($before -join ',') -ceq (@((Get-ChildItem -LiteralPath $folder -Force).Name | Sort-Object) -join ',') -and
        [IO.File]::ReadAllText($unexpected) -ceq 'Keep me.') 'Cleanup removed files before validating the entire capture directory.'
    [IO.File]::Delete($unexpected)

    # A directory with an approved filename is still foreign to the capture.
    $knownNameDirectory = Join-Path $folder 'analysis.log'
    [IO.File]::Delete($knownNameDirectory)
    $null = [IO.Directory]::CreateDirectory($knownNameDirectory)
    Assert-CpuRejection { Remove-MDHarborCpuCapture $folder $run $id } 'Unexpected CPU capture output.*'
    Assert-CpuCheck ([IO.File]::Exists($capture) -and [IO.Directory]::Exists($knownNameDirectory)) `
        'Cleanup followed an unexpected directory or removed earlier outputs.'
    [IO.Directory]::Delete($knownNameDirectory, $false)
    [IO.File]::WriteAllText($knownNameDirectory, 'Known profiler output.', $encoding)

    Remove-MDHarborCpuCapture $folder $run $id
    Assert-CpuCheck (![IO.Directory]::Exists($folder) -and [IO.File]::ReadAllText($neighborCapture) -ceq 'Another capture.') `
        'Cleanup left the completed capture or touched a neighboring capture.'
    [pscustomobject]@{ passed = $true; checks = $checks.passed }
} finally {
    $item = Get-Item -LiteralPath $run -Force
    if ($item.Name -cne $name -or $item.Parent.FullName.TrimEnd('\', '/') -ine $temp.FullName.TrimEnd('\', '/') -or
        $item.Attributes -band [IO.FileAttributes]::ReparsePoint -or
        @(Get-ChildItem -LiteralPath $run -Attributes ReparsePoint -Recurse -Force).Count) {
        throw 'Unexpected temporary directory. The CPU fixture has been left untouched.'
    }
    Remove-Item -LiteralPath $item.FullName -Recurse -Force
}
