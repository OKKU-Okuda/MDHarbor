#Requires -Version 5.1
<#
 @file Test-SkyloomCleanup.ps1
.SYNOPSIS
    Check Skyloom input cleanup and its lifecycle with isolated files and simulated workers.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$runner = Join-Path $PSScriptRoot '../../Test-Skyloom.ps1'
$tokens = $diagnostics = $null
$ast = [Management.Automation.Language.Parser]::ParseFile($runner, [ref]$tokens, [ref]$diagnostics)
if ($diagnostics.Count) { throw 'Cannot parse the Skyloom runner.' }
foreach ($name in 'Assert-SkyloomTestDirectory', 'Remove-SkyloomTestInputs', 'Complete-SkyloomCaptures') {
    $definition = $ast.Find({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -ceq $name
    }, $false)
    if (!$definition) { throw "Missing Skyloom cleanup function $name." }
    . ([scriptblock]::Create($definition.Extent.Text))
}

<# @brief Find the production lifecycle block without running the script's entry point. #>
function Get-SkyloomCleanupTry {
    param([string] $Command)

    $node = $ast.Find({
        param($candidate)
        $candidate -is [Management.Automation.Language.CommandAst] -and $candidate.GetCommandName() -ceq $Command
    }, $true)
    while ($node -and $node -isnot [Management.Automation.Language.TryStatementAst]) {
        $node = $node.Parent
    }
    if (!$node -or !$node.Finally) { throw "Missing Skyloom cleanup block for $Command." }
    $node
}

<# @brief Create only small text fixtures, with each file independently identifiable by its contents. #>
function New-SkyloomCleanupFiles {
    param([string] $Directory, [string[]] $Paths)

    foreach ($relative in $Paths) {
        $path = [IO.Path]::GetFullPath((Join-Path $Directory $relative))
        if (!$path.StartsWith($sandbox + '\', [StringComparison]::OrdinalIgnoreCase)) {
            throw 'Synthetic Skyloom input escaped its test root.'
        }
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
        [IO.File]::WriteAllText($path, $relative)
    }
}

<# @brief Check that every expected path still has the exact synthetic contents. #>
function Assert-SkyloomCleanupPreserved {
    param([string] $Directory, [string[]] $Paths)

    foreach ($relative in $Paths) {
        $path = Join-Path $Directory $relative
        if (![IO.File]::Exists($path) -or [IO.File]::ReadAllText($path) -cne $relative) {
            throw "Skyloom cleanup changed a protected file: $relative."
        }
    }
}

<# @brief Check the expected exception without accepting an unrelated failure. #>
function Assert-SkyloomCleanupFailure {
    param([scriptblock] $Action, [string] $Message)

    try { $null = & $Action } catch {
        if ($_.Exception.Message -ceq $Message) { return }
        throw
    }
    throw "Expected the Skyloom failure '$Message'."
}

$parent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$leaf = 'mdh-skyloom-cleanup-' + [Guid]::NewGuid().ToString('N')
$sandbox = Join-Path $parent $leaf
$project = Join-Path $sandbox 'Test Project'
$otherProject = Join-Path $sandbox 'Other Project'
$inputs = Join-Path $project 'Intermediate/MDHarborTests'
$id = 'a' * 32
$siblingId = 'b' * 32
$run = Join-Path $inputs $id
$sibling = Join-Path $inputs $siblingId
$another = Join-Path $otherProject "Intermediate/MDHarborTests/$id"
$output = Join-Path $project "Saved/MDHarborTests/$id"
$library = Join-Path $project 'MDHarborDocs'
$junction = Join-Path $run 'Skyloom'
$sheet = 'Skyloom/Sheets/Trial.en.md'
$settings = @('GameUserSettings.ini', 'enviro')
$sheetFiles = @($sheet, 'Skyloom/spec.json')
$metadata = @('.gitignore', 'p4ignore.txt', '.mdharbor_cache/specs.json',
    '.mdharbor_templates/Specs/GameFeature.json', '.mdharbor_templates/Sheets/ImplementationNotes.json')
$privateDraft = '.mdharbor_drafts/draft.md'

[void](New-Item -Path $sandbox -ItemType Directory)
try {
    New-SkyloomCleanupFiles $run ($sheetFiles + $metadata)
    [void][IO.Directory]::CreateDirectory((Join-Path $run '.mdharbor_drafts'))
    New-SkyloomCleanupFiles $sibling $settings
    New-SkyloomCleanupFiles $another $settings
    New-SkyloomCleanupFiles $output 'Page01.png'
    New-SkyloomCleanupFiles $library $privateDraft

    Remove-SkyloomTestInputs $project $id $sheetFiles
    Remove-SkyloomTestInputs $project $id $sheetFiles
    if (Test-Path -LiteralPath $run) { throw 'Completed sheet inputs were left behind.' }
    Assert-SkyloomCleanupPreserved $sibling $settings
    Assert-SkyloomCleanupPreserved $another $settings
    Assert-SkyloomCleanupPreserved $output 'Page01.png'
    Assert-SkyloomCleanupPreserved $library $privateDraft

    foreach ($unexpected in 'notes.md', $privateDraft, 'Skyloom/Sheets/Unrecorded.en.md') {
        New-SkyloomCleanupFiles $run ($sheetFiles + $unexpected)
        $reported = @(Remove-SkyloomTestInputs $project $id $sheetFiles 3>&1)
        if (!($reported | Where-Object { $_ -is [Management.Automation.WarningRecord] })) {
            throw "Skyloom cleanup did not report the unrecognized input $unexpected."
        }
        Assert-SkyloomCleanupPreserved $run ($sheetFiles + $unexpected)
        [IO.File]::Delete((Join-Path $run $unexpected))
    }

    $refused = $false
    try { Remove-SkyloomTestInputs $project "../$siblingId" } catch [Management.Automation.ParameterBindingException] {
        $refused = $true
    }
    if (!$refused) { throw 'A path was accepted in place of a test ID.' }
    Assert-SkyloomCleanupPreserved $sibling $settings

    # The root file is inventoried before nested inputs and used to be deleted after them.
    New-SkyloomCleanupFiles $run '.gitignore'
    $reader = [IO.File]::Open((Join-Path $run '.gitignore'), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        $blocked = @(Remove-SkyloomTestInputs $project $id $sheetFiles 3>&1)
        if (!($blocked | Where-Object { $_ -is [Management.Automation.WarningRecord] })) {
            throw 'Skyloom cleanup did not report the read-shared file.'
        }
        Assert-SkyloomCleanupPreserved $run ($sheetFiles + '.gitignore')
    } finally {
        $reader.Dispose()
    }
    Remove-SkyloomTestInputs $project $id $sheetFiles
    if (Test-Path -LiteralPath $run) { throw 'Released inputs were not removed on retry.' }

    # Exercise a recognized fixture directory redirected to an independent location in the sandbox.
    $target = Join-Path $sandbox 'Protected Link Target'
    New-SkyloomCleanupFiles $target 'Sheets/Trial.en.md'
    New-SkyloomCleanupFiles $run '.gitignore'
    [void](New-Item -Path $junction -ItemType Junction -Value $target)
    Remove-SkyloomTestInputs $project $id $sheetFiles 3>$null
    Assert-SkyloomCleanupPreserved $run '.gitignore'
    Assert-SkyloomCleanupPreserved $target 'Sheets/Trial.en.md'
    $link = Get-Item -LiteralPath $junction -Force
    if (!($link.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Skyloom cleanup modified a linked input directory.'
    }
    [IO.Directory]::Delete($junction)

    $fileLink = Join-Path $run 'p4ignore.txt'
    [void](New-Item -Path $fileLink -ItemType HardLink -Value (Join-Path $target 'Sheets/Trial.en.md'))
    Remove-SkyloomTestInputs $project $id $sheetFiles 3>$null
    Assert-SkyloomCleanupPreserved $run '.gitignore'
    Assert-SkyloomCleanupPreserved $target 'Sheets/Trial.en.md'
    if (![IO.File]::Exists($fileLink) -or [IO.File]::ReadAllText($fileLink) -cne 'Sheets/Trial.en.md') {
        throw 'Skyloom cleanup modified a linked input file.'
    }

    # Use actual cleanup and production lifecycle control flow with a synthetic copy and worker.
    $fixtureAttempt = [scriptblock]::Create((Get-SkyloomCleanupTry 'New-SkyloomSheetFixture').Extent.Text)
    $workerFinally = (Get-SkyloomCleanupTry 'Read-SkyloomLog').Finally.Extent.Text
    $finishWorker = [scriptblock]::Create($workerFinally.Substring(1, $workerFinally.Length - 2))
    $plan = @{ Root = $project }
    $selection = @{ captureSheets = $true }
    $entry = @{ automation = $null }
    $automation = @()
    $simulation = @{}

    function New-SkyloomSheetFixture([hashtable] $Fixture) {
        $simulation.Fixture = $Fixture
        $folder = Join-Path $inputs $Fixture.id
        New-SkyloomCleanupFiles $folder $sheet
        $Fixture.created = $true
        $Fixture.paths.Add($sheet)
        if ($simulation.Mode -ceq 'Copy failure') { throw $simulation.Mode }
    }

    function Invoke-SkyloomCheck([string[]] $Options, [bool] $Play, [hashtable] $Fixture) {
        if ($simulation.Mode -ceq 'Completed') { return 'Synthetic completion' }
        $Fixture.active = $simulation.Mode -ceq 'Active worker failure'
        throw $simulation.Mode
    }

    foreach ($mode in 'Completed', 'Copy failure', 'Worker failure', 'Active worker failure') {
        $simulation.Mode = $mode
        if ($mode -ceq 'Completed') {
            & $fixtureAttempt
        } else {
            Assert-SkyloomCleanupFailure $fixtureAttempt $mode
        }
        $folder = Join-Path $inputs $simulation.Fixture.id
        if ($mode -ceq 'Active worker failure') {
            Assert-SkyloomCleanupPreserved $folder $sheet
        } elseif (Test-Path -LiteralPath $folder) {
            throw "Skyloom left inactive inputs after $mode."
        }
    }

    $fixture = $simulation.Fixture
    $settingsId = $siblingId
    $process = [pscustomobject]@{ HasExited = $false; Disposed = $false }
    $process | Add-Member ScriptMethod Dispose { $this.Disposed = $true }
    & $finishWorker
    Assert-SkyloomCleanupPreserved $sibling $settings
    if (!$fixture.active -or !$process.Disposed) { throw 'An active worker was not released safely.' }
    $process.HasExited = $true
    $process.Disposed = $false
    & $finishWorker
    if ($fixture.active -or !$process.Disposed -or (Test-Path -LiteralPath $sibling)) {
        throw 'An exited worker left private settings or active state.'
    }

    # Pre-existing, changed and incomplete sets must never be mistaken for successful new captures.
    $started = [datetime]::UtcNow.AddSeconds(-1)
    $captureId = [guid]::NewGuid().ToString('N').ToUpperInvariant()
    $captures = Join-Path $project "Saved/MDHarborTests/$captureId"
    [void][IO.Directory]::CreateDirectory($captures)
    $bytes = [byte[]]::new(1024)
    ([byte[]]@(137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82)).CopyTo($bytes, 0)
    ([byte[]]@(0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130)).CopyTo($bytes, $bytes.Length - 12)
    $page = Join-Path $captures 'Page001.png'
    [IO.File]::WriteAllBytes($page, $bytes)
    Assert-SkyloomCleanupFailure { Complete-SkyloomCaptures $project MDHarborTests $captureId $started 2 } 'Unexpected capture names or count.'
    Assert-SkyloomCleanupFailure {
        Complete-SkyloomCaptures $project MDHarborTests $captureId ([datetime]::UtcNow.AddDays(1)) 1
    } 'Capture directory predates this run.'

    $second = Join-Path $captures 'Page002.png'
    [IO.File]::WriteAllBytes($second, [byte[]]::new(1024))
    foreach ($keep in $false,$true) {
        Assert-SkyloomCleanupFailure {
            Complete-SkyloomCaptures $project MDHarborTests $captureId $started 2 -Keep:$keep
        } 'Invalid PNG header: Page002.png'
    }
    [IO.File]::WriteAllBytes($second, $bytes + [byte]0)
    Assert-SkyloomCleanupFailure { Complete-SkyloomCaptures $project MDHarborTests $captureId $started 2 } 'Incomplete PNG: Page002.png'
    if (!(Test-Path -LiteralPath $page)) { throw 'A malformed image did not protect its sibling.' }

    [IO.File]::WriteAllBytes($second, $bytes)
    if (Complete-SkyloomCaptures $project MDHarborTests $captureId $started 2 -Keep) { throw 'Explicitly kept images were removed.' }
    if (!(Complete-SkyloomCaptures $project MDHarborTests $captureId $started 2) -or
        (Test-Path -LiteralPath $captures)) { throw 'A complete disposable capture set was retained.' }
    Assert-SkyloomCleanupPreserved $output 'Page01.png'

    [pscustomobject]@{
        Passed = $true
        Cases = @(
            'Completed sheets, private settings and retry'
            'Unrecognized files, partial inputs and drafts'
            'Different checkout, test ID and capture output'
            'Read-shared input preserves the fixture'
            'Linked inputs'
            'Staging and worker failures'
            'Active and exited worker cleanup'
            'Only new and complete temporary PNG sets are removed'
        )
    }
} finally {
    $resolved = (Resolve-Path -LiteralPath $sandbox).ProviderPath
    if ($resolved -ine $sandbox -or [IO.Path]::GetDirectoryName($resolved) -ine $parent -or
        [IO.Path]::GetFileName($resolved) -cne $leaf -or
        ((Get-Item -LiteralPath $resolved -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected Skyloom test root. Test cleanup stopped.'
    }
    $link = Get-Item -LiteralPath $junction -Force -ErrorAction SilentlyContinue
    if ($link -and ($link.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        [IO.Directory]::Delete($junction)
    }
    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($resolved)
    while ($pending.Count) {
        foreach ($item in Get-ChildItem -LiteralPath $pending.Pop() -Force) {
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Unexpected Skyloom fixture link.' }
            if ($item.PSIsContainer) { $pending.Push($item.FullName) }
        }
    }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
