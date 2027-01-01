#requires -Version 5.1
<#
.SYNOPSIS
    Build once, then run selected automation tests and/or a keyboard-driven Skyloom route.
.DESCRIPTION
    Invoke from a trusted checkout. No system keyboard injection or monitor capture.
    The default Sample suite retains the original sample automation and standalone playthrough.
    Quick runs sample automation and representative plugin checks in one editor. Full includes
    plugin automation, 52 public sheet renders and seven standalone viewport captures.
.PARAMETER Capture
    Retain the seven game captures for inspection. Full verifies them even when omitted.
.PARAMETER CaptureSheets
    Retain the rendered pages for inspection. Full and PublishedSheets verify them even when omitted.
.PARAMETER Tests
    Exact test names or dot-terminated prefixes. Select these instead of a named suite.
    Gameplay, raw table TSV and reviewed nonvisual sheet loading checks can use NullRHI.
    Explicit MDHarbor.Renderer.Mermaid tests require an enabled, verified local renderer.
    Selecting MDHarbor.Slate.PublishedSheets by name stages the public sheets automatically.
    For MDHarbor.Slate.ReviewWorkflow use Verification/Test-MDHarborReviewWorkflow.ps1 in a development checkout.
.PARAMETER RealPIE
    Start and stop PIE in the offscreen sample map. Requires -Tests MDHarbor.Slate.EditorLanguage alone.
.PARAMETER Changed
    Select checks from staged, unstaged and untracked changes. Excludes ignored files.
    Use instead of -Suite, -Tests, -Capture, -CaptureSheets or -RealPIE. -IncludePlugin adds plugin automation.
.PARAMETER BaseRef
    With -Changed, add changes from this Git ref to HEAD to the local changes.
.PARAMETER ChangedPaths
    With -Changed, use these repository-relative files instead of reading Git. Include both names for a rename.
.PARAMETER PlanOnly
    Inspect the expected test names, process count, capture settings and any impact analysis without launching UE.
.PARAMETER Repeat
    Repeat checks in fresh processes with one build. Timings are wall time at the runner.
.EXAMPLE
    .\.agents\skills\mdharbordev-workflow\scripts\Test-Skyloom.ps1 -Suite Quick -SkipBuild
.EXAMPLE
    .\.agents\skills\mdharbordev-workflow\scripts\Test-Skyloom.ps1 -Tests MDHarbor.Storage.,MDHarborSample.Gameplay.Counter -PlanOnly
.EXAMPLE
    .\.agents\skills\mdharbordev-workflow\scripts\Test-Skyloom.ps1 -Changed -PlanOnly
#>
[CmdletBinding()]
param(
    [string] $EngineRoot,
    [switch] $SkipBuild,
    [switch] $Capture,
    [switch] $IncludePlugin,
    [switch] $CaptureSheets,
    [ValidateSet('en','ja')] [string] $Culture = 'en',
    [ValidateSet('Sample','Quick','Gameplay','UI','Content','Plugin','Automation','Play','Full')] [string] $Suite = 'Sample',
    [ValidateNotNullOrEmpty()] [string[]] $Tests,
    [switch] $RealPIE,
    [ValidateRange(1,20)] [int] $Repeat = 1,
    [switch] $PlanOnly,
    [switch] $Changed,
    [ValidateNotNullOrEmpty()] [string] $BaseRef,
    [AllowEmptyCollection()] [string[]] $ChangedPaths,
    [Parameter(DontShow)] [ValidatePattern('\A[0-9a-f]{32}\z')] [string] $CpuTraceId
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

<#
 @brief Share one inventory format between exact test-file changes and the required-test check.
#>
function Get-SkyloomRegisteredNames([string] $File) {
    $pattern = '(?m)^\s*IMPLEMENT_SIMPLE_AUTOMATION_TEST\(\s*\w+\s*,\s*"((?:MDHarborSample|MDHarbor)\.[A-Za-z0-9_.]+)"'
    foreach ($test in [regex]::Matches([IO.File]::ReadAllText($File), $pattern)) {
        $test.Groups[1].Value
    }
}

<#
 @brief Select only registered local tests. Optional renderer tests may join an entire plugin run.
#>
function Get-SkyloomSelection {
    param([string] $ProjectRoot, $Impact)
    if ($RealPIE -and (!$Tests -or $Tests.Count -ne 1 -or $Tests[0] -cne 'MDHarbor.Slate.EditorLanguage')) {
        throw 'RealPIE requires -Tests MDHarbor.Slate.EditorLanguage alone.'
    }
    $sheetTest = 'MDHarbor.Slate.PublishedSheets'
    $reviewTest = 'MDHarbor.Slate.ReviewWorkflow'
    if ($reviewTest -cin $Tests) {
        throw 'MDHarbor.Slate.ReviewWorkflow requires a separate checkout. Use Verification/Test-MDHarborReviewWorkflow.ps1 in the development repository.'
    }
    $explicitSheets = ($sheetTest -cin $Tests) -or ($Impact -and $Impact.captureSheets)
    $play = if ($Impact) { $Impact.play } else { $Suite -in 'Sample','Play','Full' -and !$Tests }
    $sheets = $CaptureSheets -or $Suite -eq 'Full' -or $explicitSheets
    $images = $Capture -or $Suite -eq 'Full' -or ($Impact -and $Impact.capture)
    if ($images -and !$play) { throw 'Viewport capture needs Sample, Play or Full.' }
    if ($sheets -and !$explicitSheets -and ($Tests -or $Suite -notin 'Sample','Automation','Plugin','Full')) {
        throw 'Sheet capture needs Sample, Automation, Plugin, Full or the exact MDHarbor.Slate.PublishedSheets test.'
    }
    if ($IncludePlugin -and ($Tests -or $Suite -notin 'Sample','Automation','Plugin','Full')) {
        throw 'IncludePlugin extends Sample or Automation. Choose one selection.'
    }
    $selectors = [Collections.Generic.List[string]]::new()
    if ($Impact) {
        foreach ($selector in $Impact.selectors) { $selectors.Add($selector) }
    } elseif ($Tests) {
        foreach ($name in $Tests) {
            if ($name -cnotmatch '\A(?:MDHarborSample|MDHarbor)\.(?:[A-Za-z0-9_]+(?:\.[A-Za-z0-9_]+)*\.?)?\z') {
                throw 'Use an exact MDHarbor or MDHarborSample test name, or a dot-terminated prefix.'
            }
            $selectors.Add($name)
        }
    } else {
        if ($Suite -in 'Sample','Quick','Automation','Full') { $selectors.Add('MDHarborSample.') }
        if ($Suite -in 'Gameplay','UI','Content') {
            $group = @{'Gameplay'='Gameplay'; 'UI'='UI'; 'Content'='Content'}[$Suite]
            $selectors.Add("MDHarborSample.$group.")
        }
        if ($IncludePlugin -or $Suite -in 'Plugin','Full') { $selectors.Add('MDHarbor.') }
        elseif ($sheets) { $selectors.Add($sheetTest) }
        if ($Suite -eq 'Quick') {
            foreach ($smoke in 'Markdown.PreserveSource','Document.History','Storage.CommitAndConflict',
                'Extensions.ImportAndExport','References.ParameterLinks','Tables.Tsv','Slate.IndependentPreviews',
                'Mcp.VerificationPacing') {
                $selectors.Add("MDHarbor.$smoke")
            }
        }
    }
    $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $expected = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $filters = [Collections.Generic.List[string]]::new()
    $folders = @()
    if ($selectors -like 'MDHarborSample.*') {
        $folders += 'Source/MDHarborSampleTests/Private','Source/MDHarborSampleEditor/Private'
    }
    if ($selectors -like 'MDHarbor.*') {
        $folders += 'Plugins/MDHarbor/Source/MDHarborTests/Private','Plugins/MDHarbor/Source/MDHarborMcp/Private/Tests'
    }
    # The optional CEF module registers only after verification. Never install it or require it implicitly.
    $mermaid = $selectors.Contains('MDHarbor.Renderer.') -or @($selectors -clike 'MDHarbor.Renderer.Mermaid.*').Count -gt 0
    if ($mermaid) { $folders += 'Plugins/MDHarbor/Source/Mermaid/MDHarborMermaidTests/Private' }
    # A renamed/removed test cannot be hidden by a newly passing one or by an optional renderer.
    foreach ($folder in $folders) {
        foreach ($file in Get-ChildItem -LiteralPath (Join-Path $ProjectRoot $folder) -Recurse -File -Filter '*.cpp') {
            foreach ($name in Get-SkyloomRegisteredNames $file.FullName) {
                if (!$names.Add($name)) { throw "Duplicate registered test $name." }
            }
        }
    }
    foreach ($selector in $selectors) {
        $prefix = $selector.EndsWith('.')
        $matchesFound = 0
        foreach ($name in $names) {
            if ($name -ceq $selector -or ($prefix -and $name.StartsWith($selector, [StringComparison]::Ordinal))) {
                [void]$expected.Add($name)
                $matchesFound++
            }
        }
        if (!$matchesFound) { throw "No registered tests match $selector." }
        if ($prefix) { $filters.Add('^' + $selector) } else { $filters.Add('^' + $selector + '$') }
    }
    if ($selectors.Contains('MDHarborSample.') -and @($expected -like 'MDHarborSample.*').Count -lt 16) {
        throw 'Incomplete sample automation source inventory.'
    }
    if ($selectors.Contains('MDHarbor.') -and @($expected -like 'MDHarbor.*').Count -lt 223) {
        throw 'Incomplete plugin automation source inventory.'
    }
    $label = if ($Impact) { 'Changed' } elseif ($Tests) { 'Selected' } else { $Suite }
    # UE counts the entry points even when their isolated fixtures were not requested.
    $withoutFixture = @()
    if ($expected.Contains($reviewTest)) { $withoutFixture += $reviewTest }
    if (!$sheets -and $expected.Contains($sheetTest)) { $withoutFixture += $sheetTest }
    # Only reviewed CPU-only checks may opt out of rendering. A new or mixed UI case always keeps its GPU.
    $headless = '\A(?:MDHarborSample\.Gameplay\..+|MDHarbor\.Tables\.Tsv|MDHarbor\.Storage\.Loading\.(?:LatestOnly|DisplayIndex|Snapshot|AtomicReplacement|LargeSheet|Utf8Boundaries))\z'
    $selection = [pscustomobject]@{
        suite = $label; culture = $Culture; filter = $filters -join '+'; expected = @($expected | Sort-Object)
        withoutFixture = $withoutFixture
        optionalRenderer = $selectors.Contains('MDHarbor.') -and !$mermaid; mermaid = $mermaid
        realPIE = [bool]$RealPIE; play = $play; capture = $images; captureSheets = $sheets
        keepViewport = [bool]$Capture; keepSheets = [bool]$CaptureSheets
        nullRhi = $expected.Count -gt 0 -and @($expected -cnotmatch $headless).Count -eq 0
        repeat = $Repeat; processes = ($Repeat * ([int]($expected.Count -gt 0) + [int]$play))
    }
    if ($Impact) { $selection | Add-Member -NotePropertyName impact -NotePropertyValue $Impact }
    return $selection
}

<#
 @brief Select the map and test-only switches without touching a running editor or stored preferences.
#>
function Get-SkyloomAutomationArguments {
    param($Selection, [switch] $ProfileCpu)
    $map = if ($Selection.realPIE) { '/Game/Skyloom/Maps/L_SkyloomRelay' } else { '/Engine/Maps/Entry' }
    # UE 5.9's Now command skips the fixed worker discovery delay for this single local editor.
    $options = @($map, '-MDHarborTestGamePreview')
    if ($ProfileCpu) {
        # TestExit forces an immediate exit and drops buffered events from the last test.
        $options += '-ExecCmds="Automation Now;RunTests ' + $Selection.filter + ';SoftQuit"'
    } else {
        $options += @(('-ExecCmds="Automation Now;RunTests ' + $Selection.filter + '"'), '-TestExit="Automation Test Queue Empty"')
    }
    if ($Selection.realPIE) { $options += '-MDHarborTestRealPIE' }
    if ($Selection.mermaid) { $options += '-MDHarborTestMermaid' }
    # Mixed selections still need the full rendering path, even if the first test is gameplay.
    if ($Selection.nullRhi) { $options += '-NullRHI' }
    else {
        # Limit only the local offscreen worker's stable-frame interval. Keep UE's FPS target and timeout.
        $options += @('-MDHarborTestRendering', '-AllowCommandletRendering',
            '-ini:Engine:[/Script/Engine.AutomationTestSettings]:DefaultInteractiveFramerateDuration=0.5')
    }
    return $options
}

<#
 @brief Validate an isolated UE log. Track startup, the test queue or route, and final shutdown separately.
#>
function Read-SkyloomLog {
    param([IO.TextReader] $Reader, [bool] $Play, $Selection, [Diagnostics.Stopwatch] $Clock,
        [int] $DeadlineMs = 900000, [int] $WorkerId = 0)
    $known = [ordered]@{
        FUnifiedErrorTest_CreateErrorMessage = 7
        FUnifiedErrorTest_CreateErrorMessageWithContext = 4
        FStructuredLogFormatTest = 6
    }
    $seen = @{}
    $smoke = ''
    $started = @{}
    $completed = @{}
    $failedTests = [Collections.Generic.List[string]]::new()
    $firstError = ''
    $elapsed = [Collections.Generic.List[object]]::new()
    $failures = 0
    $first = -1.0
    $last = -1.0
    $queueCount = -1
    $step = 0
    $captureCount = -1
    $captureId = ''
    $pieStages = @('Initial editor','Game preview','After play','Playing in editor','Stopped PIE')
    $pieIndex = 0
    while ($true) {
        $remaining = $DeadlineMs - $Clock.ElapsedMilliseconds
        if ($remaining -le 0) { throw "UE worker $WorkerId exceeded its time limit. Inspect the test process." }
        $next = $Reader.ReadLineAsync()
        if (!$next.Wait([int]$remaining)) { throw "UE worker $WorkerId stopped producing output before the deadline." }
        $line = $next.GetAwaiter().GetResult()
        if ($null -eq $line) { break }
        # Consume the entire pipe, even after a failed test, so UE can exit normally.
        if ($line -notmatch 'LogAutomation|Skyloom: |: Error:|Fatal error:|Assertion failed:|Ensure condition failed:|MDHarbor language test ') { continue }
        # The native test can skip PIE safely in an interactive session. An explicit PIE request must reach it.
        if ($Selection.realPIE -and $line -cmatch 'LogMDHarborTests: Display: MDHarbor language test (.+?) Editor=([^ ]+) ') {
            if ($pieIndex -ge $pieStages.Count -or $Matches[1] -cne $pieStages[$pieIndex] -or
                $Matches[2].Split('-')[0] -ne $Selection.culture -or !$started.ContainsKey('MDHarbor.Slate.EditorLanguage') -or
                $completed.ContainsKey('MDHarbor.Slate.EditorLanguage')) {
                Write-Warning "Unexpected PIE language checkpoint: $line"
                $failures++
            } else {
                Write-Host $line
                $pieIndex++
            }
        }
        if ($Selection.culture -eq 'ja' -and $first -lt 0 -and $line -cmatch '\[\s*0\]LogAutomationTest: (.+)$') {
            $eventText = $Matches[1]
            if ($eventText -ceq 'Error: Condition failed' -and $smoke -cin $known.Keys) {
                $seen[$smoke] = 1 + [int]$seen[$smoke]
                continue
            }
            $smoke = ''
            if ($eventText -cmatch '^([a-zA-Z0-9_]+): .+ \([0-9.,]+ms\)$') { $smoke = $Matches[1] }
        }
        if ($line -match '(?:Log[A-Za-z0-9_]+|SourceControl): Error:|Fatal error:|Assertion failed:|Ensure condition failed:|Skyloom: .*failed') {
            if (!$firstError -and $line -notmatch 'Test Completed\.') {
                $firstError = $line.Substring(0, [Math]::Min(400, $line.Length))
            }
            Write-Warning $line
            $failures++
        }
        if ($line -match 'Skyloom: ') { Write-Host $line }
        if ($Play) {
            if ($line -match 'Skyloom: shots ([0-9A-F]{32})$') {
                $captureId = $Matches[1]
                $first = $Clock.Elapsed.TotalMilliseconds
            } elseif ($line -match 'Skyloom: passed step ([0-9]+) ') {
                if ([int]$Matches[1] -ne $step) { $failures++ }
                $step++
                if ($first -lt 0) { $first = $Clock.Elapsed.TotalMilliseconds }
            } elseif ($line -match 'Skyloom: PASS\..* Captures ([0-9]+)\.$') {
                if ($last -ge 0) { $failures++ }
                $captureCount = [int]$Matches[1]
                $last = $Clock.Elapsed.TotalMilliseconds
            }
            continue
        }
        if ($line -match 'LogAutomationController:.*Test Started\..*Path=\{([^}]+)\}') {
            $path = $Matches[1]
            if ($started.ContainsKey($path) -or $completed.ContainsKey($path)) {
                Write-Warning "Duplicate start for $path."
                $failures++
                continue
            }
            $started[$path] = $Clock.Elapsed.TotalMilliseconds
            if ($first -lt 0) { $first = $started[$path] }
        } elseif ($line -match 'LogAutomationController:.*Test Completed\..*Result=\{([^}]+)\}.*Path=\{([^}]+)\}') {
            $state, $path = $Matches[1], $Matches[2]
            $optional = $Selection.optionalRenderer -and $path.StartsWith('MDHarbor.Renderer.Mermaid.', [StringComparison]::Ordinal)
            if (!$started.ContainsKey($path) -or $completed.ContainsKey($path) -or
                (!$optional -and $path -cnotin $Selection.expected) -or $last -ge 0) {
                Write-Warning "Unexpected or duplicate completion for $path ($state)."
                $failures++
                continue
            }
            # A failed test still completed. Report its result separately from tests absent from the log.
            if ($state -cne 'Success') { $failedTests.Add("$path ($state)") }
            $duration = $Clock.Elapsed.TotalMilliseconds - $started[$path]
            $elapsed.Add([pscustomobject]@{name = $path; ms = [Math]::Round($duration, 2)})
            $completed[$path] = $true
        } elseif ($line -match 'LogAutomationCommandLine:.*Automation Test Queue Empty ([0-9]+) tests performed\.') {
            if ($last -ge 0) { $failures++ }
            $queueCount = [int]$Matches[1]
            $last = $Clock.Elapsed.TotalMilliseconds
        }
    }
    if ($seen.Count) {
        foreach ($name in $known.Keys) {
            Write-Warning "UE Japanese startup smoke test $name reported $([int]$seen[$name]) failed conditions."
            if ([int]$seen[$name] -ne $known[$name]) { throw 'Unexpected engine startup failures. Inspect the local output.' }
        }
    }
    if ($Play) {
        # Without a capture, the lateral dash check exits from step 13. With images, step 19 is the portrait.
        $expectedSteps = if ($Selection.capture) { 20 } else { 13 }
        $expectedImages = if ($Selection.capture) { 7 } else { 0 }
        if ($step -ne $expectedSteps -or $captureCount -ne $expectedImages -or [bool]$captureId -ne $Selection.capture) {
            throw "Incomplete Skyloom route. Completed steps $step, captures $captureCount. $firstError"
        }
    } else {
        $missing = @($Selection.expected | Where-Object { !$started.ContainsKey($_) })
        $incomplete = @($started.Keys | Where-Object { !$completed.ContainsKey($_) } | Sort-Object)
        $diagnostics = [Collections.Generic.List[string]]::new()
        if ($failedTests.Count) {
            $diagnostics.Add("Failed automation tests ($($failedTests.Count)): $(($failedTests | Select-Object -First 5) -join ', ').")
        }
        if ($incomplete.Count) { $diagnostics.Add("Unfinished tests ($($incomplete.Count)): $($incomplete[0]).") }
        if ($missing.Count) { $diagnostics.Add("Missing required tests ($($missing.Count)): $($missing[0]).") }
        if ($Selection.mermaid -and @($missing -clike 'MDHarbor.Renderer.Mermaid.*').Count) {
            $diagnostics.Add('Check the local Mermaid installation, extension preference and CEF availability.')
        }
        if ($Selection.realPIE -and $pieIndex -ne $pieStages.Count) {
            $diagnostics.Add("Missing PIE language checkpoint: $($pieStages[$pieIndex]).")
        }
        if ($diagnostics.Count) {
            if ($firstError) { $diagnostics.Add($firstError) }
            throw ($diagnostics -join ' ')
        }
        if ($queueCount -ne $completed.Count -or $started.Count -ne $completed.Count) {
            throw "Automation count mismatch. Started $($started.Count), completed $($completed.Count), queue $queueCount. $firstError"
        }
        $sample = @($completed.Keys -like 'MDHarborSample.*').Count
        Write-Host "Completed sample $sample, plugin $($completed.Count - $sample)."
    }
    if ($failures -or $first -lt 0 -or $last -lt $first) {
        throw "Verification failed. Errors $failures. Check the test markers and UE output. $firstError"
    }
    [pscustomobject]@{
        tests = $completed.Count; startupMs = [Math]::Round($first, 2); executionMs = [Math]::Round($last - $first, 2)
        shutdownMs = 0.0; totalMs = 0.0; testTimes = $elapsed.ToArray(); captureId = $captureId; pieStages = $pieIndex
    }
}

<#
 @brief Check existing ancestors from the drive down before staging or reading disposable test data.
#>
function Assert-SkyloomTestDirectory {
    param([string] $Path)
    $full = [IO.Path]::GetFullPath($Path)
    if ($full -notmatch '^[A-Za-z]:[\\/]') { throw 'Use an ordinary local directory for Skyloom tests.' }
    $cursor = [IO.Path]::GetPathRoot($full)
    if ([IO.DriveInfo]::new($cursor).DriveType -eq [IO.DriveType]::Network) {
        throw 'Use an ordinary local directory for Skyloom tests.'
    }
    foreach ($part in $full.Substring($cursor.Length).Split('\')) {
        $cursor = [IO.Path]::Combine($cursor, $part)
        try { $node = Get-Item -LiteralPath $cursor -Force -ErrorAction Stop }
        catch [Management.Automation.ItemNotFoundException] { break }
        if (($node.Attributes -band [IO.FileAttributes]::ReparsePoint) -or !($node.Attributes -band [IO.FileAttributes]::Directory)) {
            throw 'A Skyloom test directory is redirected or occupied by a file.'
        }
    }
}

<#
 @brief Use one private settings path per process. UE can delete outdated game settings before saving.
#>
function Get-SkyloomProcessArguments {
    param([string] $ProjectRoot, [string] $Language, [string] $Id = [guid]::NewGuid().ToString('N'))
    $directory = Join-Path $ProjectRoot "Intermediate/MDHarborTests/$id"
    Assert-SkyloomTestDirectory $directory
    if (Test-Path -LiteralPath $directory) { throw 'Expected a new game settings directory.' }
    $ini = Join-Path $directory 'GameUserSettings.ini'
    $options = @('-RenderOffscreen', '-Unattended', '-NoSplash', '-NoSound', '-NoLiveCoding', '-NoP4', '-NoAnalytics',
        '-NoWrite', ('-GameUserSettingsIni="' + $ini + '"'), '-NoPause', '-NoCrashDialog',
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        '-stdout', '-FullStdOutLogOutput', '-UTF8Output', "-culture=$Language")
    # Include the smoke test names in this process only, before classifying Japanese diagnostics.
    if ($Language -eq 'ja') { $options += '-LogCmds="LogAutomationTest Log"' }
    return $options
}

<#
 @brief Prevent the offline editor from picking up a real workspace's P4CONFIG or P4IGNORE.
#>
function Set-SkyloomOfflineEnvironment(
    [Diagnostics.ProcessStartInfo] $Info, [string] $ProjectRoot, [string] $Isolation = [guid]::NewGuid().ToString('N')
) {
    $variables = $Info.EnvironmentVariables
    foreach ($name in @($variables.Keys)) {
        if ($name -match '^P4') { $variables.Remove($name) }
    }
    $variables['P4ENVIRO'] = Join-Path $ProjectRoot "Intermediate/MDHarborTests/$isolation/enviro"
    $variables['P4CONFIG'] = ".mdharbor-$isolation"
    $variables['P4IGNORE'] = 'p4ignore.txt'
}

<#
 @brief Remove only known inputs for this worker. Never descend into an unknown or redirected folder.
#>
function Remove-SkyloomTestInputs {
    param([string] $ProjectRoot, [ValidatePattern('\A[a-fA-F0-9]{32}\z')] [string] $Id, [string[]] $Sheets)
    if (!$ProjectRoot -or !$Id) { throw 'Missing test input owner.' }
    $folder = [IO.Path]::GetFullPath((Join-Path $ProjectRoot "Intermediate/MDHarborTests/$Id"))
    Assert-SkyloomTestDirectory $folder
    if (![IO.Directory]::Exists($folder)) { return }

    $allowed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $directories = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $files = @('GameUserSettings.ini', 'enviro')
    if ($Sheets) {
        $files = @($Sheets) + @('.gitignore', 'p4ignore.txt', '.mdharbor_cache/specs.json',
            '.mdharbor_templates/Specs/GameFeature.json', '.mdharbor_templates/Sheets/ImplementationNotes.json')
        [void]$directories.Add('.mdharbor_drafts')
    }
    foreach ($file in $files) {
        [void]$allowed.Add($file)
        $parent = $file
        while ($parent.Contains('/')) {
            $parent = $parent.Substring(0, $parent.LastIndexOf('/'))
            [void]$directories.Add($parent)
        }
    }

    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($folder)
    $owned = [Collections.Generic.List[object]]::new()
    while ($pending.Count) {
        $current = $pending.Pop()
        Assert-SkyloomTestDirectory $current
        foreach ($item in Get-ChildItem -LiteralPath $current -Force) {
            $relative = $item.FullName.Substring($folder.Length + 1).Replace('\', '/')
            if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.LinkType -or
                ($item.PSIsContainer -and !$directories.Contains($relative)) -or
                (!$item.PSIsContainer -and !$allowed.Contains($relative))) {
                Write-Warning "Unexpected test input. Preserving $folder."
                return
            }
            $owned.Add($item)
            if ($item.PSIsContainer) { $pending.Push($item.FullName) }
        }
    }
    # Detect locked or read-only inputs before removing any siblings.
    try {
        foreach ($item in $owned) {
            if ($item.PSIsContainer) { continue }
            if ($item.IsReadOnly) { throw "Read-only input: $($item.Name)" }
            $stream = [IO.File]::Open($item.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
            $stream.Dispose()
        }

        # Children follow their parent. Non-recursive deletion preserves later additions.
        $owned.Reverse()
        foreach ($item in $owned) {
            Assert-SkyloomTestDirectory ([IO.Path]::GetDirectoryName($item.FullName))
            if ($item.PSIsContainer) { [IO.Directory]::Delete($item.FullName, $false) }
            else { [IO.File]::Delete($item.FullName) }
        }
        [IO.Directory]::Delete($folder, $false)
    } catch {
        Write-Warning "Test input cleanup incomplete for $folder. $($_.Exception.Message)"
    }
}

<#
 @brief Verify every requested PNG before deciding whether this run may discard its temporary copies.
#>
function Complete-SkyloomCaptures {
    param(
        [string] $ProjectRoot,
        [ValidateSet('MDHarborTests', 'SkyloomProof')] [string] $Collection,
        [ValidatePattern('\A[A-F0-9]{32}\z')] [string] $Id,
        [datetime] $StartedUtc,
        [int] $Pages = 0,
        [switch] $Keep
    )
    if (!$ProjectRoot -or !$Id -or !$Collection -or !$StartedUtc) { throw 'Missing capture owner.' }
    $folder = [IO.Path]::GetFullPath((Join-Path $ProjectRoot "Saved/$Collection/$Id"))
    Assert-SkyloomTestDirectory $folder
    if ((Get-Item -LiteralPath $folder -Force).CreationTimeUtc -lt $StartedUtc) {
        throw 'Capture directory predates this run.'
    }
    $names = if ($Collection -eq 'MDHarborTests') {
        if ($Pages -le 0) { throw 'Missing page count.' }
        for ($page = 1; $page -le $Pages; ++$page) { 'Page{0:D3}.png' -f $page }
    } else {
        'Broadcast.png', 'Approach.png', 'Grove.png', 'Gate.png', 'Finish.png', 'Islands.png', 'Courier.png'
    }

    $files = @(Get-ChildItem -LiteralPath $folder -Force)
    $images = @($files | Where-Object { $_.Name -cin $names })
    if (@($names).Count -ne $images.Count -or @($files | Where-Object Name -like '*.png').Count -ne $images.Count) {
        throw 'Unexpected capture names or count.'
    }

    # Both retained and temporary captures need a real header and a complete PNG end marker.
    $header = [byte[]]::new(16)
    $end = [byte[]]::new(12)
    foreach ($image in $images) {
        if ($image -isnot [IO.FileInfo] -or $image.LinkType -or ($image.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            $image.CreationTimeUtc -lt $StartedUtc -or $image.Length -lt 1024) {
            throw "Invalid capture file: $($image.Name)"
        }
        $stream = [IO.File]::OpenRead($image.FullName)
        try {
            if ($stream.Read($header, 0, $header.Length) -ne $header.Length -or
                [BitConverter]::ToString($header) -cne '89-50-4E-47-0D-0A-1A-0A-00-00-00-0D-49-48-44-52') {
                throw "Invalid PNG header: $($image.Name)"
            }
            $stream.Position = $stream.Length - $end.Length
            if ($stream.Read($end, 0, $end.Length) -ne $end.Length -or
                [BitConverter]::ToString($end) -cne '00-00-00-00-49-45-4E-44-AE-42-60-82') {
                throw "Incomplete PNG: $($image.Name)"
            }
        } finally {
            $stream.Dispose()
        }
    }

    if ($Keep) { return $false }
    if ($images.Count -ne $files.Count) {
        Write-Warning "Preserving additional capture files in $folder."
        return $false
    }
    try {
        Assert-SkyloomTestDirectory $folder
        foreach ($image in $images) {
            $current = Get-Item -LiteralPath $image.FullName -Force
            if ($current.IsReadOnly -or $current.LinkType -or ($current.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                $current.LastWriteTimeUtc -ne $image.LastWriteTimeUtc -or $current.Length -ne $image.Length) {
                throw 'A verified capture changed.'
            }
            $stream = [IO.File]::Open($current.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
            $stream.Dispose()
        }
        foreach ($image in $images) { [IO.File]::Delete($image.FullName) }
        [IO.Directory]::Delete($folder, $false)
        return $true
    } catch {
        Write-Warning "Capture cleanup incomplete for $folder. $($_.Exception.Message)"
        return $false
    }
}

<#
 @brief Run a single hidden process, requiring both complete output and a clean exit.
#>
function Invoke-SkyloomCheck {
    param([string[]] $Options, [bool] $Play, [hashtable] $Fixture)
    $settingsId = [guid]::NewGuid().ToString('N')
    $common = @(Get-SkyloomProcessArguments $plan.Root $selection.culture $settingsId)
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $plan.Editor
    $info.WorkingDirectory = $plan.Root
    $info.Arguments = '"' + $plan.Project + '" ' + (($Options + $common) -join ' ')
    $info.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = [Text.Encoding]::UTF8
    Set-SkyloomOfflineEnvironment $info $plan.Root $settingsId
    $deadlineMs = 900000
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $process = [Diagnostics.Process]::Start($info)
    if ($Fixture) { $Fixture.active = $true }

    try {
        $result = Read-SkyloomLog $process.StandardOutput $Play $selection $watch $deadlineMs $process.Id
        $remaining = $deadlineMs - $watch.ElapsedMilliseconds
        if ($remaining -le 0 -or !$process.WaitForExit([int]$remaining)) {
            throw "UE worker $($process.Id) did not exit by the deadline. No editor was forced to close."
        }
        $watch.Stop()
        if ($process.ExitCode -ne 0) { throw "UE failed with exit $($process.ExitCode)." }
    } finally {
        try {
            if ($process.HasExited) {
                if ($Fixture) { $Fixture.active = $false }
                Remove-SkyloomTestInputs $plan.Root $settingsId
            }
        } finally {
            $process.Dispose()
        }
    }
    $result.totalMs = [Math]::Round($watch.Elapsed.TotalMilliseconds, 2)
    $result.shutdownMs = [Math]::Max(0.0, [Math]::Round($result.totalMs - $result.startupMs - $result.executionMs, 2))
    $phase = if ($Play) { 'Play' } else { 'Automation' }
    Write-Host "$phase $($result.totalMs) ms (startup $($result.startupMs), checks $($result.executionMs), shutdown $($result.shutdownMs))."
    if (!$Play) {
        foreach ($slow in $result.testTimes | Sort-Object ms -Descending | Select-Object -First 5) {
            Write-Host "  $($slow.ms) ms $($slow.name)"
        }
    }
    return $result
}

<#
 @brief Copy the allowlisted public sheets only. Never send the working library or drafts to a capture fixture.
#>
function New-SkyloomSheetFixture {
    param([hashtable] $Fixture)
    $fixtureId = $Fixture.id
    $inputRoot = Join-Path $plan.Root "Intermediate/MDHarborTests/$fixtureId"
    $outputRoot = Join-Path $plan.Root "Saved/MDHarborTests/$fixtureId"
    Assert-SkyloomTestDirectory $inputRoot
    Assert-SkyloomTestDirectory $outputRoot
    if ((Test-Path -LiteralPath $inputRoot) -or (Test-Path -LiteralPath $outputRoot)) { throw 'Expected a new fixture.' }
    $null = New-Item -ItemType Directory -Path $inputRoot -ErrorAction Stop
    $Fixture.created = $true
    $sheetCount = 0
    foreach ($entry in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'Distribution/SamplePayload.txt') -Encoding UTF8) {
        if (!$entry.StartsWith('MDHarborDocs/')) { continue }
        if ($entry -cnotmatch '^MDHarborDocs/((?:Skyloom|SkyloomEngineering|Workshop)/(?:spec\.json|Sheets/[A-Za-z0-9_-]+\.(?:en|ja)\.md|Attachments/[A-Za-z0-9_-]+(?:\.(?:en|ja))?\.(?:png|mp4)))$') {
            throw 'Review the public document payload before capture.'
        }
        $relative = $Matches[1]
        $copy = Join-Path $inputRoot $relative
        $path = Join-Path $plan.Root $entry
        for ($node = Get-Item -LiteralPath $path -Force; $node -and $node.FullName -ne $plan.Root; ) {
            if ($node.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Use ordinary local fixture files.' }
            if ($node -is [IO.FileInfo]) { $node = $node.Directory } else { $node = $node.Parent }
        }
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($copy))
        $Fixture.paths.Add($relative)
        [IO.File]::Copy($path, $copy, $false)
        if ($entry.EndsWith('.md')) { $sheetCount++ }
    }
    if ($sheetCount -lt 52) { throw 'Incomplete documentation fixture.' }
    Write-Host "Public sheet fixture $fixtureId ($sheetCount pages)."
    $Fixture.pages = $sheetCount
    $Fixture.output = $outputRoot
}

if ($Tests -and $PSBoundParameters.ContainsKey('Suite')) { throw 'Select Tests or Suite, not both.' }
if ($CpuTraceId -and (!$Tests -or $Repeat -ne 1)) {
    throw 'A CPU capture requires one explicit automation selection. Repeat via the profiling script.'
}
$usesBase = $PSBoundParameters.ContainsKey('BaseRef')
$usesPaths = $PSBoundParameters.ContainsKey('ChangedPaths')
if (($usesBase -or $usesPaths) -and !$Changed) { throw 'BaseRef and ChangedPaths require -Changed.' }
if ($usesBase -and $usesPaths) { throw 'Select BaseRef or ChangedPaths, not both.' }
if ($Changed -and ($PSBoundParameters.ContainsKey('Suite') -or $Tests -or $Capture -or $CaptureSheets -or $RealPIE)) {
    throw 'Changed selects its own checks. Omit Suite, Tests, Capture, CaptureSheets and RealPIE.'
}
$total = [Diagnostics.Stopwatch]::StartNew()
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))
$impact = $null
if ($Changed) {
    . (Join-Path $PSScriptRoot 'Get-SkyloomImpact.ps1')
    $changeInput = @{ Root = $root; BaseRef = $BaseRef; IncludePlugin = $IncludePlugin }
    if ($usesPaths) { $changeInput.ChangedPaths = $ChangedPaths }
    $impact = Get-SkyloomImpact @changeInput
}
$selection = Get-SkyloomSelection $root $impact
if ($impact) {
    Write-Host "$($impact.source): $($impact.paths.Count) changed paths."
    foreach ($reason in $impact.reasons) {
        $path = ConvertTo-Json -InputObject $reason.path -Compress
        Write-Host "  $path $($reason.reason)"
    }
    foreach ($check in $impact.checks) { Write-Host "Separate check: $check" }
}
if ($PlanOnly) { return $selection }
if (!$selection.processes) {
    Write-Host 'No UE checks selected.'
    $total.Stop()
    return [pscustomobject]@{
        status = 'NoUESelected'; passed = $null; tests = 0; route = ''; capture = $false; suite = $selection.suite
        withoutFixture = @(); culture = $Culture; repeat = $Repeat; buildSkipped = $true; buildAndPreflightMs = 0
        totalMs = $total.ElapsedMilliseconds; runs = @(); impact = $impact
    }
}

Assert-SkyloomTestDirectory (Join-Path $root 'Intermediate/MDHarborTests')
Assert-SkyloomTestDirectory (Join-Path $root 'Saved')
if ($selection.capture) { Assert-SkyloomTestDirectory (Join-Path $root 'Saved/SkyloomProof') }
$start = Join-Path $PSScriptRoot 'Start-Skyloom.ps1'
$build = [Diagnostics.Stopwatch]::StartNew()
$plan = & $start -Mode Build -EngineRoot $EngineRoot -SkipBuild:$SkipBuild
$build.Stop()
Write-Host "$($selection.suite) $Culture, $($selection.expected.Count) required tests, $($selection.processes) UE launches. Launch checks/build $($build.ElapsedMilliseconds) ms."
if ($selection.withoutFixture.Count) {
    Write-Host "Counted by UE without running the fixture: $($selection.withoutFixture -join ', ')."
}
$runs = [Collections.Generic.List[object]]::new()
for ($index = 1; $index -le $Repeat; $index++) {
    $runClock = [Diagnostics.Stopwatch]::StartNew()
    $startedUtc = [datetime]::UtcNow
    $entry = [ordered]@{ iteration = $index; automation = $null; play = $null; sheets = 0; sheetId = ''; totalMs = 0.0 }
    if ($selection.filter) {
        $automation = @(Get-SkyloomAutomationArguments $selection -ProfileCpu:([bool]$CpuTraceId))
        if ($CpuTraceId) {
            # Only the profiler owns this fresh directory. Do not attach to a running editor or trace store.
            $traceRoot = Join-Path $root ".local/cpu-$CpuTraceId"
            Assert-SkyloomTestDirectory $traceRoot
            if (!(Test-Path -LiteralPath $traceRoot -PathType Container) -or
                @(Get-ChildItem -LiteralPath $traceRoot -Force).Count) {
                throw 'CPU capture needs an empty local profiler directory.'
            }
            $traceFile = Join-Path $traceRoot 'capture.utrace'
            $automation += @('-trace=cpu', ('-tracefile="' + $traceFile + '"'))
        }
        $fixture = $null
        try {
            if ($selection.captureSheets) {
                $fixture = @{
                    id = [guid]::NewGuid().ToString('N').ToUpperInvariant(); paths = [Collections.Generic.List[string]]::new()
                    created = $false; active = $false
                }
                New-SkyloomSheetFixture $fixture
                $automation += @("-MDHarborReviewFixture=$($fixture.id)", '-ResX=1600', '-ResY=1000', '-ForceRes')
            }
            $entry.automation = Invoke-SkyloomCheck -Options $automation -Play $false -Fixture $fixture
        } finally {
            if ($fixture -and $fixture.created -and !$fixture.active) {
                Remove-SkyloomTestInputs $plan.Root $fixture.id $fixture.paths.ToArray()
            }
        }
        if ($selection.captureSheets) {
            $entry.sheets = $fixture.pages
            if (!(Complete-SkyloomCaptures $plan.Root 'MDHarborTests' $fixture.id $startedUtc $fixture.pages -Keep:$selection.keepSheets)) {
                $entry.sheetId = $fixture.id
                Write-Host "Rendered $($fixture.pages) sheets in Saved/MDHarborTests/$($fixture.id)."
            } else {
                Write-Host "Verified $($fixture.pages) rendered sheets and removed the temporary captures."
            }
        }
        Write-Host "UE reported $($entry.automation.tests) successful tests, including $($selection.withoutFixture.Count) without their fixtures."
    }
    if ($selection.play) {
        $game = @('-game', '-windowed', '-ResX=1600', '-ResY=900', '-SkyloomProof', '-benchmark', '-fps=60', '-benchmarkseconds=68')
        if ($selection.capture) { $game += '-SkyloomCapture' }
        $entry.play = Invoke-SkyloomCheck -Options $game -Play $true
        if ($selection.capture -and
            (Complete-SkyloomCaptures $plan.Root 'SkyloomProof' $entry.play.captureId $startedUtc -Keep:$selection.keepViewport)) {
            $entry.play.captureId = ''
            Write-Host 'Verified the route and removed seven temporary captures.'
        }
    }
    $entry.totalMs = [Math]::Round($runClock.Elapsed.TotalMilliseconds, 2)
    $runs.Add([pscustomobject]$entry)
    Write-Host "Run $index/$Repeat took $($entry.totalMs) ms."
}
$total.Stop()
$count = if ($selection.filter) { $runs[0].automation.tests } else { 0 }
$route = if ($selection.play) { 'Skyloom Relay' } else { '' }
$result = [pscustomobject]@{
    passed = $true; tests = $count; route = $route; capture = $selection.capture; suite = $selection.suite
    withoutFixture = $selection.withoutFixture
    culture = $Culture; repeat = $Repeat; buildSkipped = [bool]$SkipBuild; buildAndPreflightMs = $build.ElapsedMilliseconds
    totalMs = $total.ElapsedMilliseconds; runs = $runs.ToArray()
}
if ($impact) { $result | Add-Member -NotePropertyName impact -NotePropertyValue $impact }
return $result
