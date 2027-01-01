#requires -Version 5.1
<#
.SYNOPSIS
    Build and open Skyloom Relay with an installed Unreal Engine 5.9.
.DESCRIPTION
    No downloads. Editor opens the design workspace. Game opens the playable level
    directly via UnrealEditor -game. Build returns a launch plan for the test script.
.EXAMPLE
    .\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor
.EXAMPLE
    .\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Game -SkipBuild
#>
[CmdletBinding()]
param(
    [ValidateSet('Editor', 'Game', 'Build')] [string] $Mode = 'Editor',
    [string] $EngineRoot,
    [ValidateSet('en','ja','de','es','fr','ko','pt-BR','zh-Hans')] [string] $Culture = 'ja',
    [switch] $SkipBuild,
    [switch] $Mcp
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

<#
 @brief Resolve either the installation folder or its Engine subfolder without executing discovery scripts.
#>
function Resolve-SkyloomEngine {
    $locations = @($EngineRoot)
    if (!$EngineRoot) {
        $registered = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9' -Name InstalledDirectory -ErrorAction SilentlyContinue
        $locations = @($env:UE_5_9_ROOT)
        if ($registered) { $locations += $registered.InstalledDirectory }
        # Source builds and preview installations can be registered per user.
        $buildKey = 'HKCU:\Software\Epic Games\Unreal Engine\Builds'
        if (Test-Path -LiteralPath $buildKey) {
            $builds = Get-Item -LiteralPath $buildKey
            foreach ($name in $builds.GetValueNames()) {
                $location = $builds.GetValue($name)
                if ($location -is [string] -and $location -match '^[a-zA-Z]:[\\/]') { $locations += $location }
            }
        }
        if ($env:ProgramFiles) { $locations += Join-Path $env:ProgramFiles 'Epic Games\UE_5.9' }
    }
    foreach ($location in $locations) {
        if (!$location) { continue }
        foreach ($directory in @($location, (Join-Path $location 'Engine'))) {
            $candidate = Join-Path $directory 'Build\Build.version'
            if (!(Test-Path -LiteralPath $candidate -PathType Leaf)) { continue }
            $version = Get-Content -LiteralPath $candidate -Raw -Encoding UTF8 | ConvertFrom-Json
            if ($version.MajorVersion -eq 5 -and $version.MinorVersion -eq 9) {
                return (Get-Item -LiteralPath $directory).FullName
            }
        }
    }
    throw 'Unreal Engine 5.9 not found. Supply -EngineRoot or set UE_5_9_ROOT to the installation directory.'
}

$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))
$engine = Resolve-SkyloomEngine
$plan = [pscustomobject]@{
    Root = $root
    Project = Join-Path $root 'MDHarborSample.uproject'
    Editor = Join-Path $engine 'Binaries\Win64\UnrealEditor.exe'
    Builder = Join-Path $engine 'Build\BatchFiles\Build.bat'
}
foreach ($file in @($plan.Project, $plan.Editor, $plan.Builder, (Join-Path $root 'Content\Skyloom\Maps\L_SkyloomRelay.umap'))) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing required file $file" }
}
if ($Mcp -and $Mode -ne 'Editor') { throw 'MCP is an editor-only option.' }
if ($Mode -ne 'Game' -or !$SkipBuild) {
    # Build also creates the plan for unattended tests. Keep the guard with -SkipBuild.
    $active = Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%.exe'"
    $projectArgument = '(?:^|\s)(?:"?-project=)?"?' + [regex]::Escape($plan.Project) + '"?(?=\s|$)'
    foreach ($app in $active) {
        if ($app.Name -notmatch '^UnrealEditor(?:-Cmd)?(?:-Win64-(?:DebugGame|Development|Debug))?(?:-Cmd)?\.exe$') {
            continue
        }
        # A source build or IDE can pass -project="D:/...". Do not match another checkout or a path suffix.
        if ($app.CommandLine -and $app.CommandLine.Replace('/', '\') -match $projectArgument) {
            throw 'This checkout is already open. Reuse its editor, or save and close it before building or testing.'
        }
    }
}
if (!$SkipBuild) {
    & $plan.Builder MDHarborSampleEditor Win64 Development "-Project=$($plan.Project)" -WaitMutex -NoHotReloadFromIDE | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Build failed with code $LASTEXITCODE." }
}
if ($Mode -eq 'Build') { return $plan }

if ($Mcp -and (Get-NetTCPConnection -LocalPort 18590 -State Listen -ErrorAction SilentlyContinue)) {
    throw 'The local Unreal MCP port 18590 is already in use. Check the existing editor first.'
}
$launch = @('"' + $plan.Project + '"')
if ($Culture) { $launch += "-culture=$Culture" }
if ($Mode -eq 'Game') {
    $launch += @('-game', '-windowed', '-ResX=1440', '-ResY=810', '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
} else {
    $launch += '-ExecCmds="MDHarbor.Open Skyloom"'
    if ($Mcp) { $launch += @('-ModelContextProtocolStartServer', '-ModelContextProtocolPort=18590') }
}
# Foreground launch is intentional only for the interactive modes of this script.
Start-Process -FilePath $plan.Editor -ArgumentList $launch -WorkingDirectory $root -WindowStyle Normal -PassThru
