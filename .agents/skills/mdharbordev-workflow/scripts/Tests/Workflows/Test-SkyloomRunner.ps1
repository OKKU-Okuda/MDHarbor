#requires -Version 5.1
<#
.SYNOPSIS
    Verify test selection and log classification in memory without compiling, launching UE or opening a listener.
#>
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$runner = Join-Path $PSScriptRoot '../../Test-Skyloom.ps1'
$clock = [Diagnostics.Stopwatch]::StartNew()

<#
 @brief Match the intended failure so unrelated exceptions do not satisfy a negative test.
#>
function Assert-SkyloomRefusal {
    param([scriptblock] $Action, [string] $Reason)
    try { $null = & $Action } catch {
        if ($_.Exception.Message -like $Reason) { return }
        throw
    }
    throw "Expected the runner to reject input with $Reason."
}

<#
 @brief Read synthetic UE output through the same code as a live process.
#>
function Test-SkyloomOutput {
    param([string[]] $Lines, $Choice, [switch] $Game)
    $stream = [IO.StringReader]::new(($Lines -join [Environment]::NewLine))
    try {
        Read-SkyloomLog $stream ([bool]$Game) $Choice ([Diagnostics.Stopwatch]::StartNew()) 3>$null 6>$null
    } finally {
        $stream.Dispose()
    }
}

# Dot-source the plan so the in-memory cases can exercise the production stream reader.
$default = . $runner -PlanOnly
$quick = & $runner -PlanOnly -Suite Quick -Repeat 2
$full = & $runner -PlanOnly -Suite Full
$legacy = & $runner -PlanOnly -IncludePlugin -Capture -CaptureSheets
# Keep provider-only tests opt-in. A stated line ending must never turn into an offline pass.
$perforce = Join-Path $PSScriptRoot '../../../../mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1'
$offlinePlan = & $perforce -PlanOnly
$oneDepot = & $perforce -PlanOnly -LineEnd unix -SkipBuild
$twoDepots = & $perforce -PlanOnly -Suite Depot
$releasePlan = & $perforce -PlanOnly -Suite Full
if ($offlinePlan.QuickTests.Count -ne 8 -or $offlinePlan.Processes -ne 1 -or $offlinePlan.DepotTests.Count -or
    $oneDepot.Suite -ne 'Depot' -or $oneDepot.Processes -ne 1 -or $oneDepot.Build -or $oneDepot.LineEnds[0] -cne 'unix' -or
    $twoDepots.QuickTests.Count -or $twoDepots.Processes -ne 2 -or ($twoDepots.LineEnds -join ',') -cne 'win,unix' -or
    $releasePlan.Processes -ne 3 -or !$releasePlan.Build -or $releasePlan.DepotTests[0] -cne 'MDHarborPerforce.OpenSheet' -or
    $releasePlan.DepotTests[0] -cin $full.expected -or (Compare-Object $offlinePlan.QuickTests $releasePlan.QuickTests)) {
    throw 'Perforce tests must keep the offline and dedicated depot plans separate.'
}
Assert-SkyloomRefusal { & $perforce -Suite Quick -LineEnd win -PlanOnly } 'LineEnd requires Depot or Full*'
# Reject stale binaries, reused completion messages and any sync other than the two pinned requests.
$depotChecker = Join-Path (Split-Path -Parent $perforce) 'Test-MDHarborDepotResult.ps1'
$fixtureKey = [guid]::NewGuid().ToString('N').ToUpperInvariant()
$p4Sheet = 'C:/Work tree/Sheets/Check.en.md'
$testStart = 'LogAutomationController: Display: Test Started. Name={OpenSheet} Path={MDHarborPerforce.OpenSheet}'
$recovered = "LogMDHarborTests: Display: MDHarbor Perforce recovery passed $fixtureKey"
$testEnd = 'LogAutomationController: Display: Test Completed. Result={Success} Name={OpenSheet} Path={MDHarborPerforce.OpenSheet}'
$queueEnd = 'LogAutomationCommandLine: Display: ...Automation Test Queue Empty 1 tests performed.'
$proof = @($testStart, $recovered, $testEnd, $queueEnd)
$prefix = " mdh_$fixtureKey@mdh_read_$fixtureKey 127.0.0.1 "
$initialSync = $prefix + "[p4/test] 'user-sync //depot/fixture/...#1'"
$sheetSync = $prefix + "[UE/test] 'user-sync `"$p4Sheet#2`"'"
$syncs = @($initialSync, $sheetSync)
$report = & $depotChecker $fixtureKey $p4Sheet $proof $syncs
if (!$report.RecoveryVerified -or $report.SyncRequests -ne 2) { throw 'Expected a complete Perforce test.' }
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet @($testStart,$testEnd,$queueEnd) $syncs } 'Missing Perforce recovery*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet @($testStart,$recovered,$recovered,$testEnd,$queueEnd) $syncs } 'Unexpected Perforce recovery*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet @($recovered,$testStart,$testEnd,$queueEnd) $syncs } 'Unexpected Perforce recovery*'
Assert-SkyloomRefusal { & $depotChecker ('B' * 32) $p4Sheet $proof $syncs } 'Unexpected Perforce recovery*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet ($proof + 'Ensure condition failed: false') $syncs } 'UE reported an error*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet $proof ($syncs + $sheetSync) } 'Unexpected Perforce sync*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet $proof @($initialSync,$sheetSync.Replace('sync ','sync -f ')) } 'Unexpected Perforce sync*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet $proof @($initialSync,$sheetSync.Replace('#2','#head')) } 'Unexpected Perforce sync*'
Assert-SkyloomRefusal { & $depotChecker $fixtureKey $p4Sheet $proof @($initialSync) } 'Could not verify both sync requests*'


if (!$default.play -or $default.expected.Count -lt 16 -or $default.processes -ne 2 -or
    $quick.play -or $quick.captureSheets -or $quick.processes -ne 2 -or $quick.expected.Count -lt 24 -or
    !$full.play -or !$full.captureSheets -or !$full.capture -or $full.processes -ne 2 -or
    $full.keepSheets -or $full.keepViewport -or !$legacy.keepSheets -or !$legacy.keepViewport -or
    $full.filter -cne $legacy.filter -or ($full.expected -join ',') -cne ($legacy.expected -join ',')) {
    throw 'Default, quick, repeated or legacy full selection changed.'
}
$one = 'MDHarborSample.Gameplay.Counter'
$custom = & $runner -PlanOnly -Tests $one -Culture ja
$group = & $runner -PlanOnly -Tests 'MDHarborSample.Gameplay.',$one
$gameplay = & $runner -PlanOnly -Suite Gameplay
$mixed = & $runner -PlanOnly -Tests $one,'MDHarborSample.UI.'
if (!$gameplay.nullRhi -or !$custom.nullRhi -or !$group.nullRhi -or $mixed.nullRhi -or
    $full.nullRhi -or $quick.nullRhi -or $default.nullRhi -or
    ($group.expected -join ',') -cne ($gameplay.expected -join ',')) {
    throw 'Gameplay should stay headless until a rendering check joins the selection.'
}
$cpuOnly = & $runner -PlanOnly -Tests 'MDHarbor.Storage.Loading.LargeSheet','MDHarbor.Tables.Tsv'
$withWidgets = & $runner -PlanOnly -Tests 'MDHarbor.Storage.Loading.LargeSheet','MDHarbor.Slate.Writing'
$traceArgs = @(Get-SkyloomAutomationArguments $cpuOnly -ProfileCpu)
if (!$cpuOnly.nullRhi -or $withWidgets.nullRhi -or '-NullRHI' -cnotin $traceArgs -or
    $traceArgs -clike '-TestExit=*' -or !($traceArgs -clike '*;SoftQuit"')) {
    throw 'CPU-only captures must flush on normal exit and mixed UI selections must render.'
}
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests $one -CpuTraceId ('a' * 32) -Repeat 2 } 'A CPU capture requires*'
if ($custom.filter -cne ('^' + $one + '$') -or $custom.play -or $custom.expected.Count -ne 1 -or
    $group.expected.Count -ne ($group.expected | Sort-Object -Unique).Count -or
    $group.expected.Count -lt 10 -or $one -cnotin $group.expected) { throw 'Exact or prefix selection failed.' }
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests 'MDHarbor.UnknownTest' } 'No registered tests*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests 'MDHarbor.;Quit' } 'Use an exact*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Suite Quick -Capture } 'Viewport capture needs*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Suite Play -CaptureSheets } 'Sheet capture needs*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Suite Plugin -Tests $one } 'Select Tests or Suite*'

# Fixture-dependent entries must never pass silently when a tester requests them by name.
$sheetTest = 'MDHarbor.Slate.PublishedSheets'
$reviewTest = 'MDHarbor.Slate.ReviewWorkflow'
$sheets = & $runner -PlanOnly -Tests $sheetTest
$sheetsMixed = & $runner -PlanOnly -Tests $one,$sheetTest -CaptureSheets
$slate = & $runner -PlanOnly -Tests 'MDHarbor.Slate.'
if (!$sheets.captureSheets -or $sheets.withoutFixture.Count -or $sheets.expected.Count -ne 1 -or
    $sheets.expected[0] -cne $sheetTest -or $sheets.play -or $sheets.nullRhi -or $sheets.processes -ne 1 -or
    !$sheetsMixed.captureSheets -or $sheetsMixed.expected.Count -ne 2 -or $sheetsMixed.nullRhi -or
    $sheetsMixed.withoutFixture.Count -or ($full.withoutFixture -join ',') -cne $reviewTest -or
    $slate.captureSheets -or $slate.withoutFixture.Count -ne 2 -or $sheetTest -cnotin $slate.withoutFixture -or
    $reviewTest -cnotin $slate.withoutFixture -or $quick.withoutFixture.Count) {
    throw 'The plan must distinguish staged checks from counted tests lacking their fixtures.'
}
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests $reviewTest } '*Verification/Test-MDHarborReviewWorkflow.ps1*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests $sheetTest,$reviewTest } '*Verification/Test-MDHarborReviewWorkflow.ps1*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests $one -CaptureSheets } 'Sheet capture needs*'

if ([IO.Path]::DirectorySeparatorChar -eq [char]92) {
    $checkout = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../..'))
    $sampleRoot = Join-Path $checkout 'Project with spaces'
    $offlineProcess = [Diagnostics.ProcessStartInfo]::new()
    $offlineProcess.EnvironmentVariables['P4CONFIG'] = 'personal.ini'
    $offlineProcess.EnvironmentVariables['P4IGNORE'] = '.p4ignore.local'
    $offlineProcess.EnvironmentVariables['P4CLIENT'] = 'existing-client'
    Set-SkyloomOfflineEnvironment $offlineProcess $sampleRoot
    if ($offlineProcess.EnvironmentVariables['P4CONFIG'] -cnotmatch '^\.mdharbor-[a-f0-9]{32}$' -or
        $offlineProcess.EnvironmentVariables['P4IGNORE'] -cne 'p4ignore.txt' -or
        $offlineProcess.EnvironmentVariables.ContainsKey('P4CLIENT') -or
        !$offlineProcess.EnvironmentVariables['P4ENVIRO'].StartsWith($sampleRoot)) {
        throw 'The offline UE editor inherited custom P4 settings.'
    }
    $firstRun = @(Get-SkyloomProcessArguments $sampleRoot 'ja')
    $secondRun = @(Get-SkyloomProcessArguments $sampleRoot 'en')
    $settings = @($firstRun -clike '-GameUserSettingsIni=*')
    $private = '^-GameUserSettingsIni="' + [regex]::Escape($sampleRoot) + '\\Intermediate\\MDHarborTests\\[a-f0-9]{32}\\GameUserSettings\.ini"$'
    if ('-NoWrite' -cnotin $firstRun -or '-NoWrite' -cnotin $secondRun -or $settings.Count -ne 1 -or
        $settings[0] -cnotmatch $private -or $settings[0] -cin $secondRun -or
        '-LogCmds="LogAutomationTest Log"' -cnotin $firstRun -or '-LogCmds="LogAutomationTest Log"' -cin $secondRun) {
        throw 'Test processes must isolate preferences and keep diagnostic switches local.'
    }
    Assert-SkyloomRefusal { Assert-SkyloomTestDirectory $runner } 'A Skyloom test directory*'
    & {
        # Simulate an intermediate junction. Do not create links or inspect the directory it points to.
        function Get-Item {
            [CmdletBinding()]
            param([string] $LiteralPath, [switch] $Force)
            if ($LiteralPath -match '\\Intermediate\\') { throw 'Traversed a redirected ancestor.' }
            $bits = [IO.FileAttributes]::Directory
            if ($LiteralPath.EndsWith('\Intermediate')) { $bits = $bits -bor [IO.FileAttributes]::ReparsePoint }
            return [pscustomobject]@{ Attributes = $bits }
        }
        Assert-SkyloomRefusal { Get-SkyloomProcessArguments $sampleRoot 'en' } 'A Skyloom test directory*'
    }

    & {
        # Resolve an in-memory engine and stop after the guard. Never build, open or close a project.
        $startScript = Join-Path $PSScriptRoot '../../Start-Skyloom.ps1'
        $projectPath = Join-Path $checkout 'MDHarborSample.uproject'
        $launch = @{ Mode = 'Build'; EngineRoot = $sampleRoot; SkipBuild = $true }
        function Test-Path { param($LiteralPath, $PathType) return $true }
        function Get-Item { param($LiteralPath) return [pscustomobject]@{ FullName = $LiteralPath } }
        function Get-Content { param($LiteralPath, [switch] $Raw, $Encoding) return '{"MajorVersion":5,"MinorVersion":9}' }
        function Get-CimInstance {
            param($ClassName, $Filter)
            if ($ClassName -ne 'Win32_Process' -or $Filter -notlike "*UnrealEditor%*") { throw 'Wrong editor process query.' }
            return $running
        }
        function Start-Process { throw 'A launch escaped the in-memory preflight.' }
        foreach ($editorName in 'UnrealEditor.exe','UnrealEditor-Cmd.exe','UnrealEditor-Win64-DebugGame.exe','UnrealEditor-Win64-Development-Cmd.exe') {
            $running = [pscustomobject]@{ Name = $editorName; CommandLine = $editorName + ' -project="' + $projectPath.Replace('\','/') + '" -NoSound' }
            Assert-SkyloomRefusal { & $startScript @launch } 'This checkout is already open*'
        }
        $running.CommandLine = 'UnrealEditor.exe "' + $projectPath + '"'
        Assert-SkyloomRefusal { & $startScript @launch } 'This checkout is already open*'
        foreach ($other in @((Join-Path $sampleRoot 'MDHarborSample.uproject'), ($projectPath + '.bak'))) {
            $running.CommandLine = 'UnrealEditor.exe "' + $other + '"'
            $otherPlan = & $startScript @launch
            if ($otherPlan.Project -ne $projectPath) { throw 'A different checkout interfered with this project.' }
        }
    }
}

$languageTest = 'MDHarbor.Slate.EditorLanguage'
$pie = & $runner -PlanOnly -Tests $languageTest -Culture ja -RealPIE
$pieArgs = @(Get-SkyloomAutomationArguments $pie)
$defaultArgs = @(Get-SkyloomAutomationArguments $full)
if (!$pie.realPIE -or $pie.play -or $pie.processes -ne 1 -or $pie.expected.Count -ne 1 -or
    $pie.expected[0] -cne $languageTest -or $pieArgs[0] -cne '/Game/Skyloom/Maps/L_SkyloomRelay' -or
    '-MDHarborTestGamePreview' -cnotin $pieArgs -or '-MDHarborTestRealPIE' -cnotin $pieArgs -or
    '-NullRHI' -cin $pieArgs -or '-MDHarborTestRealPIE' -cin $defaultArgs -or $defaultArgs[0] -cne '/Engine/Maps/Entry') {
    throw 'The explicit PIE route is missing or leaked into the regular suite.'
}
Assert-SkyloomRefusal { & $runner -PlanOnly -RealPIE } 'RealPIE requires*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Suite Full -RealPIE } 'RealPIE requires*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests 'MDHarbor.Slate.' -RealPIE } 'RealPIE requires*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests $languageTest,$one -RealPIE } 'RealPIE requires*'
Assert-SkyloomRefusal { & $runner -PlanOnly -Tests $languageTest,$languageTest -RealPIE } 'RealPIE requires*'

$mermaidSuite = & $runner -PlanOnly -Tests 'MDHarbor.Renderer.Mermaid.'
$protocol = & $runner -PlanOnly -Tests 'MDHarbor.Renderer.Mermaid.Protocol'
if (!$mermaidSuite.mermaid -or $mermaidSuite.optionalRenderer -or $mermaidSuite.expected.Count -lt 3 -or
    $protocol.expected.Count -ne 1 -or $protocol.optionalRenderer -or
    '-MDHarborTestMermaid' -cnotin @(Get-SkyloomAutomationArguments $protocol) -or
    '-MDHarborTestMermaid' -cin $defaultArgs -or !$full.optionalRenderer -or
    @($full.expected -clike 'MDHarbor.Renderer.Mermaid.*').Count) {
    throw 'Explicit renderer requirements changed or leaked into the ordinary suite.'
}

$begin = "[ 10]LogAutomationController: Display: Test Started. Name={Counter} Path={$one}"
$done = "[ 11]LogAutomationController: Display: Test Completed. Result={Success} Name={Counter} Path={$one}"
$empty = '[ 12]LogAutomationCommandLine: Display: ...Automation Test Queue Empty 1 tests performed.'
$valid = @($begin, $done, $empty)
$pieBegin = $begin.Replace($one, $languageTest).Replace('Name={Counter}', 'Name={EditorLanguage}')
$pieDone = $done.Replace($one, $languageTest).Replace('Name={Counter}', 'Name={EditorLanguage}')
$checkpoints = @('Initial editor','Game preview','After play','Playing in editor','Stopped PIE' | ForEach-Object {
    "[ 10]LogMDHarborTests: Display: MDHarbor language test $_ Editor=ja Resource=ja Preview=0 Auto=0"
})
$pieOutput = @($pieBegin) + $checkpoints + @($pieDone, $empty)
$pieResult = Test-SkyloomOutput $pieOutput $pie
if ($pieResult.pieStages -ne 5) { throw 'The real play checkpoints were not recorded.' }
Assert-SkyloomRefusal { Test-SkyloomOutput (@($pieBegin) + $checkpoints[0..2] + @($pieDone, $empty)) $pie } 'Missing PIE language checkpoint: Playing in editor*'
Assert-SkyloomRefusal { Test-SkyloomOutput (@($pieBegin) + $checkpoints[0..3] + @($pieDone, $empty)) $pie } 'Missing PIE language checkpoint: Stopped PIE*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($pieOutput -replace 'Editor=ja', 'Editor=en') $pie } 'Missing PIE language checkpoint: Initial editor*'
Assert-SkyloomRefusal { Test-SkyloomOutput (@($pieBegin) + $checkpoints[0,1,2,4,3] + @($pieDone, $empty)) $pie } 'Missing PIE language checkpoint: Stopped PIE*'
Assert-SkyloomRefusal { Test-SkyloomOutput @($empty) $mermaidSuite } 'Missing required tests*local Mermaid installation*'
$known = [ordered]@{
    FUnifiedErrorTest_CreateErrorMessage = 7
    FUnifiedErrorTest_CreateErrorMessageWithContext = 4
    FStructuredLogFormatTest = 6
}
$startup = @()
foreach ($testName in $known.Keys) {
    $startup += "[  0]LogAutomationTest: $($testName): Core smoke test (1.01ms)"
    $startup += @('[  0]LogAutomationTest: Error: Condition failed') * $known[$testName]
}
$accepted = Test-SkyloomOutput ($startup + $valid) $custom
if ($accepted.tests -ne 1 -or $accepted.testTimes.Count -ne 1 -or $accepted.testTimes[0].name -cne $one -or
    $accepted.testTimes[0].ms -lt 0) { throw 'The expected test completion and timing were lost.' }
Assert-SkyloomRefusal { Test-SkyloomOutput ($startup[0..($startup.Count - 2)] + $valid) $custom } 'Unexpected engine startup*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($valid + $startup) $custom } 'Verification failed*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($valid + 'LogSkyloomFixture: Error: unexpected') $custom } 'Verification failed*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($valid + 'Ensure condition failed: false') $custom } 'Verification failed*'
Assert-SkyloomRefusal {
    Read-SkyloomLog ([IO.StringReader]::new('')) $false $custom ([Diagnostics.Stopwatch]::StartNew()) 0 55
} 'UE worker 55 exceeded its time limit*'

Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $done, $done, $empty) $custom } 'Verification failed*'
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $done, '-TestExit="Automation Test Queue Empty"') $custom } 'Automation count mismatch*'
$failed = $done.Replace('Success','Fail')
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $failed, $empty) $custom } "Failed automation tests (1): $one (Fail)."
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $failed, 'LogAutomationController: Error: Expected A', $empty) $group } 'Failed automation tests*Missing required tests*Expected A*'
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, 'LogSkyloomFixture: Error: Unhandled exception') $custom } "Unfinished tests (1): $one.*Unhandled exception*"
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $done, $empty, 'LogSkyloomFixture: Error: Unhandled exception') $custom } 'Verification failed*Unhandled exception*'
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $done, $empty.Replace('1 tests','2 tests')) $custom } 'Automation count mismatch*'
Assert-SkyloomRefusal { Test-SkyloomOutput @($begin, $done, 'LogSkyloomFixture: Error: Shutdown failed') $custom } 'Automation count mismatch*Shutdown failed*'
Assert-SkyloomRefusal { Test-SkyloomOutput $valid $group } 'Missing required tests*'
Assert-SkyloomRefusal { Test-SkyloomOutput @($done, $empty) $custom } 'Missing required tests*'

$steps = @(0..19 | ForEach-Object { "Skyloom: passed step $_ at V() after 1.00s" })
$shots = 'Skyloom: shots 0123456789ABCDEF0123456789ABCDEF'
$pass = 'Skyloom: PASS. Route complete. Captures 0.'
$withImages = $pass.Replace('0.', '7.')
$null = Test-SkyloomOutput ($steps[0..12] + $pass) $default -Game
$null = Test-SkyloomOutput (@($shots) + $steps + $withImages) $full -Game
Assert-SkyloomRefusal { Test-SkyloomOutput ($steps[0..11] + $pass) $default -Game } 'Incomplete Skyloom route*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($steps[0..11] + 'LogSkyloomFixture: Error: Skyloom: dash failed') $default -Game } 'Incomplete Skyloom route*dash failed*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($steps + $withImages) $full -Game } 'Incomplete Skyloom route*'
Assert-SkyloomRefusal { Test-SkyloomOutput (@($shots) + $steps + $pass) $full -Game } 'Incomplete Skyloom route*'
Assert-SkyloomRefusal { Test-SkyloomOutput ($steps[0..11] + $steps[11] + $pass) $default -Game } 'Verification failed*'

# Check the live plan and pinned connection with simulated local ownership. Never connect to UE.
$live = Join-Path $PSScriptRoot '../../Verification/Invoke-MDHarborLiveChecks.ps1'
$both = & $live -PlanOnly -Suite Full -Language Both
$daily = & $live -PlanOnly -Suite Quick -Language ja
if (($both.stages -join ',') -cne 'Editor.Full.ja,Editor.Full.en,Library,Structure,Workflow' -or
    $daily.stages.Count -ne 1 -or $daily.stages[0] -cne 'Editor.Quick.ja') {
    throw 'Live checks changed languages or repeated a shared stage.'
}
function Get-MDHarborListenerOwner {
    return 4190
}
function Connect-MDHarborProject {
    param($ProjectFile, $ExpectedProcessId, $SlowTaskTimeoutSeconds)
    if ($ExpectedProcessId -ne 4190 -or [IO.Path]::GetFullPath($ProjectFile) -ne
        [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../../MDHarborSample.uproject'))) {
        throw 'A standalone check skipped the pinned project.'
    }
    if (!$PSBoundParameters.ContainsKey('SlowTaskTimeoutSeconds') -or $SlowTaskTimeoutSeconds -ne $policy) {
        throw 'The standalone check must apply its retry policy before discovery.'
    }
    return @{ EditorProcessId = 4190; ProjectName = 'MDHarborSample'; SlowTaskTimeoutSeconds = $SlowTaskTimeoutSeconds }
}
$clientScript = Join-Path $PSScriptRoot '../../Verification/Connect-MDHarborCheck.ps1'
foreach ($policy in 0,45,180) {
    $standalone = & $clientScript -ExpectedProcessId 4190 -SlowTaskTimeoutSeconds $policy
    if ($standalone.SlowTaskTimeoutSeconds -ne $policy) { throw 'The standalone retry policy was lost.' }
}
$shared = @{ EditorProcessId = 4190; ProjectName = 'MDHarborSample'; SlowTaskTimeoutSeconds = 45 }
$verified = & $clientScript -ExpectedProcessId 4190 -SharedClient $shared
if (![object]::ReferenceEquals($shared, $verified)) { throw 'The live runner did not reuse the verified transport.' }
Assert-SkyloomRefusal { & $clientScript -ExpectedProcessId 2 -SharedClient $shared } 'The verified MCP endpoint*'
Assert-SkyloomRefusal { & $clientScript -ExpectedProcessId 4190 -SharedClient $shared -SlowTaskTimeoutSeconds 0 } 'The verified MCP endpoint*'
$shared.ProjectName = 'Unexpected'
Assert-SkyloomRefusal { & $clientScript -ExpectedProcessId 4190 -SharedClient $shared } 'The verified MCP endpoint*'
[pscustomobject]@{
    passed = $true; quick = $quick.expected.Count; full = $full.expected.Count
    elapsedMs = $clock.ElapsedMilliseconds
}
