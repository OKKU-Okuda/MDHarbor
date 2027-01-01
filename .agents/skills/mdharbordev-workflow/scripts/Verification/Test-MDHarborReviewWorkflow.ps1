#Requires -Version 5.1
<#
 @file Test-MDHarborReviewWorkflow.ps1
.SYNOPSIS
    Prepare a disposable bilingual review project and run MDHarbor.Slate.ReviewWorkflow.
.DESCRIPTION
    Windows PowerShell 5.1 or PowerShell 7 on Windows. Build the Development Editor target first.
    Each invocation creates a fresh .local directory with its own Git repository and two local
    branches. No remote, source checkout changes, editor automation server or desktop capture.
    Completed ordinary runs remove their isolated project after verification. Showcase runs and
    completed failures retain artifacts for seven days. The next run checks for expired copies.
.PARAMETER PrepareOnly
    Validate the inputs, copy the runtime and prepare the Git history. Never start Unreal Editor.
.PARAMETER EngineRoot
    UE 5.9 installation or Engine directory. Optional during preparation.
.PARAMETER Showcase
    Capture property and function selection, link presentation and hover details, slash commands,
    images, a rendered Mermaid decision and navigation from a selected asset. Requires a previously verified local Mermaid installation. Never downloads.
.PARAMETER KeepArtifacts
    Retain the isolated project, screenshots and log indefinitely. Use with PrepareOnly to hand
    the prepared project to another workflow.
.PARAMETER VerifyOnly
    Run every Showcase check, then release the successful copy without retaining screenshots.
.EXAMPLE
    ./Test-MDHarborReviewWorkflow.ps1 -Culture ja -Showcase
.EXAMPLE
    ./Test-MDHarborReviewWorkflow.ps1 -Culture ja -PrepareOnly
.EXAMPLE
    ./Test-MDHarborReviewWorkflow.ps1 -Culture en -EngineRoot $env:UE_5_9_ROOT
#>
[CmdletBinding()]
param(
    [ValidateSet('ja', 'en')] [string] $Culture = 'ja',
    [string] $EngineRoot,
    [switch] $PrepareOnly,
    [switch] $Showcase,
    [switch] $VerifyOnly,
    [switch] $KeepArtifacts
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($VerifyOnly -and (!$Showcase -or $KeepArtifacts -or $PrepareOnly)) {
    throw 'Use VerifyOnly with Showcase and without KeepArtifacts or PrepareOnly.'
}

if ([IO.Path]::DirectorySeparatorChar -ne [char]92) { throw 'This fixture requires Windows and a Win64 Development Editor build.' }
$Culture = $Culture.ToLowerInvariant()
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$lf = [string][char]10
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../..')).TrimEnd('\')
. (Join-Path $PSScriptRoot 'ReviewArtifactStorage.ps1')
$tools = '.agents/skills/mdharbordev-workflow/scripts'
$fixtures = "$tools/Tests/Fixtures/Review"
$plugin = 'Plugins/MDHarbor'
$testName = 'MDHarbor.Slate.ReviewWorkflow'
$git = (Get-Command git.exe -CommandType Application | Select-Object -First 1).Source
$script:reviewChildMayBeActive = $false

<#
 @brief Resolve only published, relative file names. Check each component before descending.
#>
function Get-ReviewFile([string] $Base, [string] $Relative) {
    $cursor = $Base
    foreach ($part in $Relative.Split('/')) {
        if ($part -cnotmatch '^[A-Za-z0-9_.-]+$' -or $part.EndsWith('.') -or
            $part -match '^(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:[.]|$)') { throw 'Invalid review path.' }
        $cursor = [IO.Path]::Combine($cursor, $part)
        $item = Get-Item -LiteralPath $cursor -Force -ErrorAction Stop
        if ($item.Name -cne $part -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Use an ordinary file with matching case for $Relative."
        }
    }
    if ($item -isnot [IO.FileInfo] -or $item.Length -le 0) { throw "Missing or empty review input $Relative." }
    return $cursor
}

<#
 @brief Populate a fresh checkout with one approved file and no linked source directories.
#>
function Copy-ReviewFile([string] $Relative, [string] $Destination = $Relative) {
    $source = Get-ReviewFile $root $Relative
    # Destination components are fixed below or validated by Get-ReviewFile at their source.
    $target = [IO.Path]::GetFullPath([IO.Path]::Combine($project, $Destination))
    if (!$target.StartsWith($project + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Review target escaped its project.' }
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
    [IO.File]::Copy($source, $target, $false)
}

<#
 @brief Select only the exact editor modules for the sample and plugin. Ignore adjacent build products.
#>
function Copy-ReviewModules([string] $Folder, [string[]] $Names) {
    $path = "$Folder/UnrealEditor.modules"
    Copy-ReviewFile $path
    $manifest = [IO.File]::ReadAllText((Join-Path $project $path), $utf8) | ConvertFrom-Json
    $actual = @($manifest.Modules.PSObject.Properties.Name)
    if (!$manifest.BuildId -or $actual.Count -ne $Names.Count -or (Compare-Object $Names $actual -CaseSensitive)) {
        throw "Build the current Development Editor target before copying $Folder."
    }
    foreach ($module in $Names) {
        $leaf = [string]$manifest.Modules.$module
        if ($leaf -cne "UnrealEditor-$module.dll") { throw "Unexpected editor binary for $module. Use a regular Development build." }
        Copy-ReviewFile "$Folder/$leaf"
    }
    return [string]$manifest.BuildId
}

<#
 @brief Find the local editor without building, opening or closing the source project.
#>
function Find-ReviewEditor([string] $Requested, [string] $BuildId) {
    $locations = @($Requested)
    if (!$Requested) {
        $locations = @($env:UE_5_9_ROOT)
        $registry = Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9' -Name InstalledDirectory -ErrorAction SilentlyContinue
        if ($registry) { $locations += $registry.InstalledDirectory }
        $custom = Get-Item 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
        if ($custom) {
            foreach ($name in $custom.GetValueNames()) { $locations += $custom.GetValue($name) }
        }
        $locations += Join-Path $env:ProgramFiles 'Epic Games/UE_5.9'
    }
    foreach ($base in $locations) {
        if (!$base -or $base -isnot [string] -or $base -notmatch '^[A-Za-z]:[\\/]') { continue }
        foreach ($candidate in $base, (Join-Path $base 'Engine')) {
            $version = Join-Path $candidate 'Build/Build.version'
            $modules = Join-Path $candidate 'Binaries/Win64/UnrealEditor.modules'
            $executable = Join-Path $candidate 'Binaries/Win64/UnrealEditor.exe'
            if (![IO.File]::Exists($version) -or ![IO.File]::Exists($modules) -or ![IO.File]::Exists($executable)) { continue }
            $build = [IO.File]::ReadAllText($version, $utf8) | ConvertFrom-Json
            $editor = [IO.File]::ReadAllText($modules, $utf8) | ConvertFrom-Json
            if ($build.MajorVersion -eq 5 -and $build.MinorVersion -eq 9 -and $editor.BuildId -ceq $BuildId) {
                return [IO.Path]::GetFullPath($executable)
            }
        }
    }
    throw 'Provide -EngineRoot for the UE 5.9 installation used to build this sample.'
}

<#
 @brief Isolate Git for both the setup process and all Git calls the editor makes.
#>
function New-ReviewProcess([string] $Program, [string] $Arguments) {
    $info = [Diagnostics.ProcessStartInfo]::new()
    $info.FileName = $Program
    $info.WorkingDirectory = $project
    $info.Arguments = $Arguments
    $info.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = [Text.Encoding]::UTF8
    $variables = $info.EnvironmentVariables
    foreach ($key in @($variables.Keys)) {
        if ($key -match '^(?:GIT_|GCM_|SSH_|P4)') { $variables.Remove($key) }
    }
    # Git for Windows 2.29 still resolves ~/.gitconfig and the XDG path without GIT_CONFIG_GLOBAL.
    $variables['P4CONFIG'] = ".mdharbor-$id"
    $variables['P4ENVIRO'] = Join-Path $run 'enviro'
    $variables['P4IGNORE'] = 'p4ignore.txt'
    $variables['HOME'] = $run
    $variables['XDG_CONFIG_HOME'] = Join-Path $run 'empty'
    $variables['GIT_CONFIG_NOSYSTEM'] = '1'
    $variables['GIT_CONFIG_GLOBAL'] = Join-Path $run '.gitconfig'
    $variables['GIT_CEILING_DIRECTORIES'] = $run
    $variables['GIT_ATTR_NOSYSTEM'] = '1'
    $variables['GIT_ALLOW_PROTOCOL'] = 'none'
    $variables['GIT_NO_LAZY_FETCH'] = '1'
    $variables['GIT_TERMINAL_PROMPT'] = '0'
    $variables['GCM_INTERACTIVE'] = 'never'
    return $info
}

<#
 @brief Run Git only in this new working directory. No shell, inherited repository, user identity or external hooks.
#>
function Invoke-ReviewGit([string[]] $Arguments, [byte[]] $Bytes, [switch] $AlternateIndex) {
    $quoted = foreach ($arg in $Arguments) {
        if ($arg -match '["\x00-\x1F]' -or $arg.EndsWith('\')) { throw 'Invalid Git argument.' }
        '"' + $arg + '"'
    }
    $info = New-ReviewProcess $git ($quoted -join ' ')
    $info.RedirectStandardError = $true
    $info.RedirectStandardInput = $true
    if ($AlternateIndex) { $info.EnvironmentVariables['GIT_INDEX_FILE'] = Join-Path $project '.git/review.index' }
    $script:reviewChildMayBeActive = $true
    $process = [Diagnostics.Process]::Start($info)
    try {
        $errors = $process.StandardError.ReadToEndAsync()
        $output = $process.StandardOutput.ReadToEndAsync()
        if ($Bytes) { $process.StandardInput.BaseStream.Write($Bytes, 0, $Bytes.Length) }
        $process.StandardInput.Close()
        if (!$process.WaitForExit(60000) -or !$errors.Wait(5000) -or !$output.Wait(5000)) {
            throw "Private Git process $($process.Id) did not finish. Inspect the review directory."
        }
        $diagnostics = $errors.GetAwaiter().GetResult()
        if ($process.ExitCode -or $diagnostics -match '(?m)^(?:fatal|error):') {
            throw "Fixture git $($Arguments[0]) failed. $diagnostics"
        }
        return $output.GetAwaiter().GetResult().Trim()
    } finally {
        try {
            if ($process.HasExited) { $script:reviewChildMayBeActive = $false }
        } finally {
            $process.Dispose()
        }
    }
}

<#
 @brief Model incoming edits on another local branch without touching the prepared checkout's real index.
#>
function Initialize-ReviewHistory {
    $template = [IO.Directory]::CreateDirectory((Join-Path $run 'empty')).FullName
    # No system/user settings are read. Older Git interprets core.fsmonitor=false as a command.
    $config = @'
[core]
    hooksPath = .git/disabled-hooks
    autocrlf = false
[protocol]
    allow = never
[credential]
    helper =
[commit]
    gpgSign = false
[user]
    name = MDHarbor Review
    email = review@invalid
'@
    [IO.File]::WriteAllText((Join-Path $run '.gitconfig'), $config + $lf, $utf8)
    $null = Invoke-ReviewGit @('init', '--quiet', '--initial-branch=local', "--template=$template", '.')
    $local = Invoke-ReviewGit @('rev-parse', '--show-toplevel')
    if ([IO.Path]::GetFullPath($local) -ine $project -or ![IO.Directory]::Exists((Join-Path $project '.git'))) {
        throw 'The fixture must own its Git checkout.'
    }
    if ((Invoke-ReviewGit @('config', '--get-all', 'user.name')) -cne 'MDHarbor Review' -or
        (Invoke-ReviewGit @('config', '--get-all', 'user.email')) -cne 'review@invalid' -or
        (Invoke-ReviewGit @('config', '--get-all', 'core.hooksPath')) -cne '.git/disabled-hooks' -or
        (Invoke-ReviewGit @('config', '--get-all', 'protocol.allow')) -cne 'never' -or
        (Invoke-ReviewGit @('config', '--get-all', 'credential.helper'))) {
        throw 'Expected an isolated Git identity, no hooks, no credentials and no transport.'
    }
    $null = Invoke-ReviewGit @('add', '--all', '--', '.')
    $null = Invoke-ReviewGit @('commit', '-qm', 'Prepare the bilingual playtest')
    $null = Invoke-ReviewGit @('read-tree', 'HEAD') -AlternateIndex
    $changes = foreach ($lang in 'en','ja') {
        $relative = "$inputFolder/Review/Sheets/Check.$lang.md"
        $current = [IO.File]::ReadAllText((Get-ReviewFile $project $relative), $utf8)
        $bytes = $utf8.GetBytes($current + $lf + $expected.$lang.incoming + $lf)
        $blob = Invoke-ReviewGit @('hash-object', '-w', '--stdin') -Bytes $bytes
        $null = Invoke-ReviewGit @('update-index', '--add', '--cacheinfo', '100644', $blob, $relative) -AlternateIndex
        $relative
    }
    $tree = Invoke-ReviewGit @('write-tree') -AlternateIndex
    $commit = Invoke-ReviewGit @('commit-tree', $tree, '-p', 'HEAD', '-m', 'Add a second test location')
    $null = Invoke-ReviewGit @('update-ref', 'refs/heads/review', $commit)
    $null = Invoke-ReviewGit @('branch', '--set-upstream-to=review', 'local')
    $incoming = Invoke-ReviewGit @('diff', '--name-only', '--no-renames', 'HEAD...@{upstream}')
    $revisionAuthors = Invoke-ReviewGit @('log', '--all', '--format=%an|%ae|%cn|%ce')
    $identity = 'MDHarbor Review|review@invalid|MDHarbor Review|review@invalid'
    if ((Invoke-ReviewGit @('remote')) -or (Invoke-ReviewGit @('status', '--porcelain')) -or
        (Invoke-ReviewGit @('ls-files', '--', 'Binaries/', "$plugin/Binaries/")) -or
        $revisionAuthors.Replace([string][char]13, '') -cne ($identity + $lf + $identity) -or
        $incoming.Replace([string][char]13, '') -cne ($changes -join $lf)) {
        throw 'Expected a clean local-only checkout with exactly two incoming check sheets and no tracked build products.'
    }
    return $changes
}

<#
 @brief Require exactly one successful run, including the queue completion and process exit.
#>
function Invoke-ReviewAutomation([string] $Editor) {
    $arguments = @(
        ('"' + $descriptor + '"'), '/Engine/Maps/Entry', '-MDHarborTestRendering', '-AllowCommandletRendering',
        "-MDHarborWorkflow=$id", '-Unattended', '-NoSplash', '-RenderOffscreen', '-NoSound', '-NoLiveCoding',
        '-SCCProvider=Git', '-NoPause', '-NoCrashDialog', '-NoAutoLoadEditorStartupLevel',
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        '-stdout', '-FullStdOutLogOutput', '-UTF8Output', '-ResX=1660', '-ResY=1030', '-ForceRes', "-culture=$Culture",
        '-ini:Engine:[/Script/Engine.AutomationTestSettings]:DefaultInteractiveFramerateDuration=0.5',
        ('-ExecCmds="Automation Now;RunTests ' + $testName + '"'), '-TestExit="Automation Test Queue Empty"'
    )
    if ($Showcase) { $arguments += '-MDHarborShowcase' }
    if ($Culture -ceq 'ja') { $arguments += '-LogCmds="LogAutomationTest Log"' }
    $info = New-ReviewProcess $Editor ($arguments -join ' ')
    $known = @{ FUnifiedErrorTest_CreateErrorMessage = 7; FUnifiedErrorTest_CreateErrorMessageWithContext = 4; FStructuredLogFormatTest = 6 }
    $seen = @{}
    $smoke = ''
    $starts = $passes = $queues = $failures = 0
    $logPath = Join-Path $run 'ReviewWorkflow.log'
    $log = [IO.StreamWriter]::new($logPath, $false, $utf8)
    $process = $null
    try {
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        $script:reviewChildMayBeActive = $true
        $process = [Diagnostics.Process]::Start($info)
        while ($true) {
            $remaining = 600000 - $deadline.ElapsedMilliseconds
            if ($remaining -le 0) { throw "Review editor $($process.Id) exceeded 10 minutes. Inspect $logPath." }
            $next = $process.StandardOutput.ReadLineAsync()
            if (!$next.Wait([int]$remaining)) { throw "Review editor $($process.Id) stopped responding. Inspect $logPath." }
            $line = $next.GetAwaiter().GetResult()
            if ($null -eq $line) { break }
            $log.WriteLine($line)
            # Match only the three known localized UE Core diagnostics, by test, frame and count.
            if ($Culture -ceq 'ja' -and !$starts -and $line -cmatch '\[\s*0\]LogAutomationTest: (.+)$') {
                $eventText = $Matches[1]
                if ($eventText -ceq 'Error: Condition failed' -and $smoke -cin $known.Keys) {
                    $seen[$smoke] = 1 + [int]$seen[$smoke]
                    continue
                }
                $smoke = ''
                if ($eventText -cmatch '^([a-zA-Z0-9_]+): .+ \([0-9.,]+ms\)$') { $smoke = $Matches[1] }
            }
            if ($line -cmatch 'LogAutomationController:.*Test Started\..*Path=\{([^}]+)\}') {
                if ($Matches[1] -cne $testName) { $failures++ }
                $starts++
            }
            if ($line -cmatch 'LogAutomationController:.*Test Completed\..*Result=\{([^}]+)\}.*Path=\{([^}]+)\}') {
                if ($Matches[1] -cne 'Success' -or $Matches[2] -cne $testName) { $failures++ }
                $passes++
            }
            if ($line -cmatch 'LogAutomationCommandLine:.*Automation Test Queue Empty 1 tests performed\.') { $queues++ }
            if ($line -match '(?:Log[A-Za-z0-9_]+|SourceControl): Error:|Fatal error:|Assertion failed:|Ensure condition failed:|Result=\{Fail') { $failures++ }
        }
        $remaining = 600000 - $deadline.ElapsedMilliseconds
        if ($remaining -le 0 -or !$process.WaitForExit([int]$remaining)) {
            throw "Review editor $($process.Id) did not exit by the deadline. Inspect $logPath."
        }
        if ($seen.Count) {
            foreach ($name in $known.Keys) {
                if ([int]$seen[$name] -ne $known[$name]) { $failures++ }
                Write-Warning "UE Japanese startup test $name reported $([int]$seen[$name]) failed conditions."
            }
        }
        if ($process.ExitCode -or $failures -or $starts -ne 1 -or $passes -ne 1 -or $queues -ne 1) {
            throw "Review workflow failed. Exit $($process.ExitCode), failures $failures, starts $starts, completions $passes, queues $queues. Inspect $logPath."
        }
    } finally {
        $log.Dispose()
        if ($process) {
            try {
                if ($process.HasExited) { $script:reviewChildMayBeActive = $false }
            } finally {
                $process.Dispose()
            }
        }
    }
}

<#
 @brief A skipped or partially completed editor test must never count as a successful capture.
#>
function Assert-ReviewOutput {
    $sheet = "$inputFolder/Review/Sheets/Trial.$Culture.md"
    $saved = [IO.File]::ReadAllText((Get-ReviewFile $project $sheet), $utf8)
    $changed = Invoke-ReviewGit @('diff', '--name-only', 'HEAD', '--', "$inputFolder/Review/Sheets")
    if (!$saved.Contains($expected.$Culture.saved) -or !$saved.Contains('550 cm') -or $changed -cne $sheet) {
        throw 'Expected one saved trial edit with emphasis and a 550 cm table value. Inspect the disposable copy.'
    }
    if ($Showcase) {
        $manifest = [IO.File]::ReadAllText((Get-ReviewFile $project "$inputFolder/Review/spec.json"), $utf8) | ConvertFrom-Json
        if (!$saved.Contains('```mermaid') -or !$saved.Contains('flowchart LR') -or !$saved.Contains($expected.target) -or !$saved.Contains($expected.action) -or
            !$saved.Contains('.png') -or !$saved.Contains(([char]0x00b7).ToString() + ' 550 cm') -or @($manifest.attachments).Count -ne 1) {
            throw 'Showcase did not save the diagram, reference and image in the original document.'
        }
        $asset = [string]$manifest.attachments[0]
        if ($asset -cnotmatch '^Attachments/[^/\\]+\.png$') { throw 'Unexpected staged image path.' }
        $original = Get-ReviewFile $project 'MDHarborDocs/Skyloom/Attachments/Islands.png'
        $attached = Get-ReviewFile $project "$inputFolder/Review/$asset"
        if ((Get-FileHash $attached -Algorithm SHA256).Hash -cne (Get-FileHash $original -Algorithm SHA256).Hash) {
            throw 'The attached image differs from the public source.'
        }
    }
    $images = @(Get-ChildItem -LiteralPath $outputFolder -File -Filter '*.png')
    if ($images.Count -ne $labels.Count) { throw 'Unexpected number of review images.' }
    foreach ($label in $labels) {
        $image = Get-ReviewFile $project "$outputRelative/$label.png"
        $stream = [IO.File]::OpenRead($image)
        try {
            $header = [byte[]]::new(8)
            if ($stream.Length -lt 1024 -or $stream.Read($header, 0, 8) -ne 8 -or
                [BitConverter]::ToString($header) -cne '89-50-4E-47-0D-0A-1A-0A') { throw "Invalid capture $label." }
        } finally { $stream.Dispose() }
    }
}

Assert-ReviewDirectory $root
if ([IO.File]::ReadAllText((Get-ReviewFile $root '.gitignore'), $utf8) -cnotmatch '(?m)^/\.local/\r?$') {
    throw 'Use the development checkout with its private .local directory excluded from Git.'
}
$localFolder = Join-Path $root '.local'
if (!(Test-Path -LiteralPath $localFolder)) { [void][IO.Directory]::CreateDirectory($localFolder) }
Assert-ReviewDirectory $localFolder
& (Join-Path $PSScriptRoot 'Remove-MDHarborReviewArtifacts.ps1') -Apply | ForEach-Object {
    if ($_.Action -ceq 'Removed') { Write-Verbose "Removed expired review artifacts at $($_.RunDirectory)" }
}
$id = [Guid]::NewGuid().ToString('N').ToUpperInvariant()
$run = Join-Path $localFolder "review-$id"
$project = Join-Path $run 'Project'
$descriptor = Join-Path $project 'MDHarborSample.uproject'
$inputFolder = "MDHarborTests/$id"
$outputRelative = "Saved/MDHarborWorkflow/$id"
$outputFolder = Join-Path $project $outputRelative
# Never select an existing checkout, output directory or history as a destination.
$null = New-Item -ItemType Directory -Path $run -ErrorAction Stop
$lease = Open-ReviewArtifactLease -Root $root -Run $run -Create
Write-Host "Preparing isolated review $run"
try {
    $null = New-Item -ItemType Directory -Path $project -ErrorAction Stop
    Assert-ReviewDirectory $project

    $sampleModules = @('MDHarborSample', 'MDHarborSampleEditor', 'MDHarborSampleTests')
    $pluginModules = @('MDHarbor', 'MDHarborMcp', 'MDHarborTests', 'MDHarborMermaid', 'MDHarborMermaidTests')
    $build = Copy-ReviewModules 'Binaries/Win64' $sampleModules
    if ((Copy-ReviewModules "$plugin/Binaries/Win64" $pluginModules) -cne $build) {
        throw 'Sample and plugin BuildIds differ. Rebuild the sample editor.'
    }
    $editor = if (!$PrepareOnly -or $EngineRoot) { Find-ReviewEditor $EngineRoot $build }
    foreach ($path in 'MDHarborSample.uproject','Config/DefaultEditor.ini','Config/DefaultEngine.ini','Config/DefaultGame.ini',
            'Config/DefaultInput.ini',"$plugin/MDHarbor.uplugin","$plugin/Resources/Icon128.png") {
        Copy-ReviewFile $path
    }
    $projectInfo = [IO.File]::ReadAllText($descriptor, $utf8) | ConvertFrom-Json
    $pluginInfo = [IO.File]::ReadAllText((Join-Path $project "$plugin/MDHarbor.uplugin"), $utf8) | ConvertFrom-Json
    if ($projectInfo.EngineAssociation -cne '5.9' -or (Compare-Object $sampleModules $projectInfo.Modules.Name -CaseSensitive) -or
        (Compare-Object $pluginModules $pluginInfo.Modules.Name -CaseSensitive)) {
        throw 'Unexpected project or plugin module list.'
    }
    foreach ($target in 'SkyloomRelay', 'MDHarbor') {
        $base = if ($target -ceq 'MDHarbor') { "$plugin/Content" } else { 'Content' }
        Copy-ReviewFile "$base/Localization/$target/$target.locmeta"
        foreach ($locale in 'en', 'ja', 'de', 'es', 'fr', 'ko', 'pt-BR', 'zh-Hans') {
            Copy-ReviewFile "$base/Localization/$target/$locale/$target.locres"
        }
    }
    $icons = @(Get-Content -LiteralPath (Get-ReviewFile $root "$plugin/Config/FilterPlugin.ini") -Encoding UTF8 |
        Where-Object { $_ -cmatch '^/Resources/Icons/[a-zA-Z0-9_-]+\.svg$' })
    if (!$icons.Count) { throw 'No reviewed plugin icons found.' }
    foreach ($icon in $icons) { Copy-ReviewFile ($plugin + $icon) }
    if ($Showcase) {
        # Verify the two files again in the disposable project before the renderer may load them.
        $installer = "$plugin/Tools/Mermaid/Install-Mermaid.ps1"
        Copy-ReviewFile $installer
        foreach ($leaf in 'mermaid.min.js','LICENSE') {
            Copy-ReviewFile "$plugin/Resources/ThirdParty/mermaid/$leaf"
        }
        $runtime = & (Get-ReviewFile $project $installer) -Check
        if ($runtime.Status -cne 'Verified' -or $runtime.Files -ne 2) {
            throw 'Showcase needs a verified local renderer and license.'
        }
    }

    # Do not enumerate Content, MDHarborDocs, Saved or the source Git work tree.
    $published = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($file in [IO.File]::ReadAllLines((Get-ReviewFile $root "$tools/Distribution/SamplePayload.txt"), $utf8)) {
        if (!$file.StartsWith('MDHarborDocs/') -and !$file.StartsWith('Content/Skyloom/')) { continue }
        if ($file -cnotmatch '^Content/Skyloom/(?:Blueprints|Data|Maps|Materials|Meshes|Sounds|UI)/[A-Za-z0-9_-]+\.(?:uasset|umap)$' -and
            $file -cnotmatch '^MDHarborDocs/(?:Skyloom|SkyloomEngineering|Workshop)/(?:spec\.json|Sheets/[A-Za-z0-9_-]+\.(?:en|ja)\.md|Attachments/[A-Za-z0-9_-]+(?:\.(?:en|ja))?\.(?:png|mp4))$') {
            throw 'Review the public sample payload before copying it.'
        }
        if (!$published.Add($file)) { throw 'Duplicate sample payload entry.' }
        Copy-ReviewFile $file
    }
    foreach ($asset in 'Data/DA_RelayTuning.uasset','Blueprints/BP_Courier.uasset','Blueprints/BP_Beacon.uasset','Maps/L_SkyloomRelay.umap') {
        if (!$published.Contains("Content/Skyloom/$asset")) { throw "Missing public sample asset $asset." }
    }

    # Keep the captured editor's three-document library separate from the project's published examples.
    $expected = [IO.File]::ReadAllText((Get-ReviewFile $root "$fixtures/Verification.json"), $utf8) | ConvertFrom-Json
    Copy-ReviewFile "$fixtures/spec.json" "$inputFolder/Review/spec.json"
    foreach ($lang in 'ja','en') {
        foreach ($topic in 'Trial','Check') {
            $name = "Sheets/$topic.$lang.md"
            Copy-ReviewFile "$fixtures/$name" "$inputFolder/Review/$name"
        }
        $trial = [IO.File]::ReadAllText((Get-ReviewFile $project "$inputFolder/Review/Sheets/Trial.$lang.md"), $utf8)
        if (!$trial.Contains($expected.target) -or !$trial.Contains('400 cm') -or $trial.Contains('550 cm') -or
            !$expected.$lang.incoming -or !$expected.$lang.typed -or !$expected.$lang.saved) {
            throw "Unexpected trial input for $lang."
        }
        if ($Showcase -and $lang -ceq $Culture) {
            # Leave the authored words in the disposable copy. Both links must be created by the real picker.
            foreach ($target in $expected.target, $expected.action) {
                $pattern = '\[([^\]\r\n]+)\]\(' + [regex]::Escape($target) + '\)(?: <!-- mdharbor:card -->)?'
                if ([regex]::Matches($trial, $pattern).Count -ne 1) { throw 'Expected one example of each reflected link.' }
                $trial = [regex]::Replace($trial, $pattern, '$1')
            }
            [IO.File]::WriteAllText((Get-ReviewFile $project "$inputFolder/Review/Sheets/Trial.$lang.md"), $trial, $utf8)
        }
    }
    [IO.File]::WriteAllText((Join-Path $project "$inputFolder/.fixture"), $id, $utf8)
    [IO.File]::WriteAllText((Join-Path $project "$inputFolder/.target"), $expected.target, $utf8)
    $order = 1
    foreach ($book in 'SkyloomEngineering', 'Workshop') {
        $source = "MDHarborDocs/$book"
        $meta = [IO.File]::ReadAllText((Get-ReviewFile $project "$source/spec.json"), $utf8) | ConvertFrom-Json
        if ($meta.id -cne $book -or !$meta.sheets.Count) { throw 'Unexpected public sheet manifest.' }
        $meta.order = ++$order
        $meta.linkedSpecs = @()
        foreach ($leaf in (@($meta.sheets.path) + @($meta.attachments))) {
            if (!$published.Contains("$source/$leaf")) { throw "Only published sheets and attachments may enter $book." }
            Copy-ReviewFile "$source/$leaf" "$inputFolder/$book/$leaf"
        }
        $json = ($meta | ConvertTo-Json -Depth 32).Replace([string][char]13 + $lf, $lf) + $lf
        [IO.File]::WriteAllText((Join-Path $project "$inputFolder/$book/spec.json"), $json, $utf8)
    }

    # Track the review inputs only. Keep local modules, generated settings and visual outputs outside history.
    $ignore = '/*' + $lf + '!/.gitignore' + $lf + '!/MDHarborTests/' + $lf
    [IO.File]::WriteAllText((Join-Path $project '.gitignore'), $ignore, $utf8)
    $incomingFiles = @(Initialize-ReviewHistory)
    $labels = @('Read','Edit','Select','Bold','Range','Value','Split','Save','Other','Preview','PreviewLink','References','Member','GitBefore','GitAfter')
    for ($n = 1; $n -le $expected.$Culture.typed.Length; $n++) { $labels += ('Type{0:D2}' -f $n) }
    if ($Showcase) {
        $labels += 'CardStart','CardDialog','InlineDialog','InlineDone','ImageFull','ImageSelected','ImageHalf','FlowDecision','FlowYes','FlowReady','SavedView',
            'PreviewTarget','AssetPicker','AssetActions','AssetReferences','AssetPage','RowAdded','Row0','Row1','Row2','TaskBefore','TaskAfter',
            'Raw','Raw0','Raw1','Raw2','VisualAgain','PropertyCard','HoverProperty','HoverFunction'
        foreach ($member in 'Property','Function') {
            foreach ($stage in 'Selection','Dialog','Query1','Query2','Owner','Members','Scope','Typed','Result','Done') {
                $labels += $member + $stage
            }
        }
        foreach ($command in 'Heading','Image','Diagram') {
            foreach ($state in 'Start','Menu','Query','Filtered') { $labels += $command + $state }
        }
        for ($n = 1; $n -le 5; $n++) { $labels += ('Heading{0:D2}' -f $n) }
        foreach ($label in 'Heading','Image','Diagram') {
            $length = @{ Heading = 3; Image = 6; Diagram = 8 }[$label]
            for ($n = 2; $n -lt $length; $n++) { $labels += ('{0}Key{1:D2}' -f $label, $n) }
        }
        for ($n = 1; $n -le 24; $n++) { $labels += ('Drag{0:D2}' -f $n) }
        for ($n = 1; $n -le 32; $n++) { $labels += ('Flow{0:D2}' -f $n) }
    }
    if (!$PrepareOnly) {
        Invoke-ReviewAutomation $editor
        Assert-ReviewOutput
    }

    $state = if ($KeepArtifacts) {
        'Kept'
    } elseif ($Showcase -and !$PrepareOnly -and !$VerifyOnly) {
        'Showcase'
    } else {
        'Disposable'
    }
    try {
        Save-ReviewArtifactManifest -Root $root -Run $run -Lease $lease -State $state -Kind Review
    } catch {
        Write-Warning "Review completed, but its artifacts could not be recorded for cleanup. $($_.Exception.Message)"
    }
} catch {
    if (!$script:reviewChildMayBeActive -and $_.Exception -isnot [Management.Automation.PipelineStoppedException]) {
        $failureState = if ($KeepArtifacts) { 'Kept' } else { 'Failed' }
        try {
            Save-ReviewArtifactManifest -Root $root -Run $run -Lease $lease -State $failureState -Kind Review
        } catch {
            Write-Warning "Failed review artifacts could not be recorded for cleanup. $($_.Exception.Message)"
        }
    }
    Write-Warning "Review artifacts are available at $run"
    throw
} finally {
    $lease.Dispose()
}

$cleanup = $null
if ($state -ceq 'Disposable') {
    $cleanup = Invoke-ReviewArtifactCleanup -Root $root -Run $run -Apply
    if ($cleanup.Action -cne 'Removed') {
        Write-Warning "Review cleanup at $run reported $($cleanup.Action). $($cleanup.Reason)"
    }
}

$artifactsRetained = [IO.Directory]::Exists($run)
[pscustomobject]@{
    Prepared = $true
    EditorRan = !$PrepareOnly
    Culture = $Culture
    ArtifactsRetained = $artifactsRetained
    CleanupAction = if ($cleanup) { $cleanup.Action } else { $null }
    RunDirectory = if ($artifactsRetained) { $run } else { $null }
    Project = if ([IO.File]::Exists($descriptor)) { $descriptor } else { $null }
    BuildId = $build
    FixtureId = $id
    IncomingFiles = $incomingFiles
    ExpectedImages = $labels.Count
    Images = if ($PrepareOnly) { 0 } else { $labels.Count }
    Output = if ([IO.Directory]::Exists($outputFolder)) { $outputFolder } else { $null }
}
