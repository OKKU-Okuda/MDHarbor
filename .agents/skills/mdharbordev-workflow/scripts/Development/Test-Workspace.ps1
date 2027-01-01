#Requires -Version 5.1
<#
 @file Test-Workspace.ps1
.SYNOPSIS
    Check the MDHarbor development root without launching UE or writing files.
.DESCRIPTION
    Run from the repository root. Missing optional clients and skills are reported
    separately. This does not read private client settings or connect to an editor.
.PARAMETER InitialRelease
    Check a first public snapshot for parent commits, including in a shallow clone.
    Report a non-GitHub privacy address without printing any name or address.
#>
[CmdletBinding()]
param([switch] $InitialRelease)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../..'))
if ((Get-Location).Provider.Name -ne 'FileSystem' -or (Get-Location).ProviderPath -ine $root) {
    throw 'Run this check from the root containing MDHarborSample.uproject.'
}
$git = (Get-Command git -CommandType Application | Select-Object -First 1).Source
$previous = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false, $true)
    $top = & $git --no-optional-locks rev-parse --show-toplevel
} finally { [Console]::OutputEncoding = $previous }
if ($LASTEXITCODE -ne 0 -or !$top -or [IO.Path]::GetFullPath($top) -ine $root) {
    throw 'This directory must be the root of the standalone Git checkout.'
}

# Include new source files and compilable documentation examples, even before staging.
$logPaths = @('Source', 'Plugins/MDHarbor/Source', 'Plugins/MDHarbor/Docs/*/Extending.md')
$PSNativeCommandUseErrorActionPreference = $false
$temporary = @(& $git --no-optional-locks grep --untracked -I -n -w -e LogTemp -- @logPaths)
if ($LASTEXITCODE -eq 0) {
    $locations = @($temporary | ForEach-Object { ($_ -split ':', 3)[0..1] -join ':' })
    throw "Replace LogTemp with a module or feature category at $($locations -join ', ')."
}
if ($LASTEXITCODE -ne 1) { throw 'Could not check local log categories.' }

# Require an unambiguous target even when an older checkout contains the same plugin.
$projects = @(Get-ChildItem -LiteralPath $root -Filter '*.uproject' -File)
if ($projects.Count -ne 1 -or $projects[0].Name -cne 'MDHarborSample.uproject') {
    throw 'Expected a single MDHarborSample.uproject.'
}
$project = Get-Content -LiteralPath $projects[0].FullName -Raw -Encoding UTF8 | ConvertFrom-Json
$plugin = Get-Content -LiteralPath 'Plugins/MDHarbor/MDHarbor.uplugin' -Raw -Encoding UTF8 | ConvertFrom-Json
if ($project.EngineAssociation -ne '5.9' -or $plugin.FriendlyName -cne 'MDHarbor') {
    throw 'Check the engine association and plugin name in the project and plugin descriptors.'
}

# Detect incomplete renames without starting the editor or parsing game assets.
foreach ($target in 'MDHarborSample', 'MDHarborSampleEditor') {
    if ($target -cnotin $project.Modules.Name -or !(Test-Path -LiteralPath "Source/$target.Target.cs" -PathType Leaf)) {
        throw "Missing project module or target: $target"
    }
}
foreach ($module in 'MDHarbor', 'MDHarborMcp', 'MDHarborTests', 'MDHarborMermaid', 'MDHarborMermaidTests') {
    $path = if ($module.StartsWith('MDHarborMermaid')) { "Mermaid/$module" } else { $module }
    $rules = "Plugins/MDHarbor/Source/$path/$module.Build.cs"
    if ($module -cnotin $plugin.Modules.Name -or !(Test-Path -LiteralPath $rules -PathType Leaf)) {
        throw "Missing plugin module or build rules: $module"
    }
}
if ('MDHarborSampleTests' -cnotin $project.Modules.Name -or
    !(Test-Path -LiteralPath 'Source/MDHarborSampleTests/MDHarborSampleTests.Build.cs')) {
    throw 'The sample test module is missing.'
}
$enabled = @($project.Plugins | Where-Object { $_.Enabled } | ForEach-Object { $_.Name })
foreach ($name in 'MDHarbor', 'ModelContextProtocol', 'EditorToolset') {
    if ($name -cnotin $enabled) { throw "Missing editor integration: $name" }
}
foreach ($file in 'AGENTS.md', 'CLAUDE.md', 'PROJECT_OVERVIEW.md',
    '.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1', '.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1', '.agents/skills/mdharbordev-workflow/scripts/Test-SkyloomLinks.ps1',
    '.agents/skills/mdharbordev-workflow/scripts/Get-SkyloomImpact.ps1',
    '.agents/skills/mdharbordev-profiling/scripts/Measure-MDHarborCpu.ps1',
    'Plugins/MDHarbor/Resources/Icon128.png', 'Plugins/MDHarbor/Resources/Icons/Anchor.svg',
    'Source/MDHarborSample/MDHarborSample.Build.cs',
    'Source/MDHarborSampleEditor/MDHarborSampleEditor.Build.cs',
    'MDHarborDocs/Skyloom/spec.json', 'MDHarborDocs/Workshop/spec.json') {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing required file: $file" }
}

# Check only the paths. Personal configuration values and document bodies remain private.
$local = [ordered]@{
    DevelopmentHandoff = '.local/DEVELOPMENT_HANDOFF.md'
    CodexConfig = '.codex/config.toml'
    ClaudeMcpConfig = '.mcp.json'
    AgentsImportSkill = '.agents/skills/mdharbor-import/SKILL.md'
    ClaudeImportSkill = '.claude/skills/mdharbor-import/SKILL.md'
    NamingReview = '.agents/skills/mdharbordev-ue-naming-review/SKILL.md'
    EncodingReview = '.agents/skills/mdharbordev-mojibake-guard/SKILL.md'
    CpuProfiling = '.agents/skills/mdharbordev-profiling/SKILL.md'
}
$copy = [ordered]@{}
foreach ($item in $local.GetEnumerator()) {
    if ($item.Value -match '^\.(agents|claude)/skills/') {
        & $git --no-optional-locks check-ignore --no-index -q -- $item.Value
        if ($LASTEXITCODE -ne 1) { throw "Skill should be public: $($item.Key)" }
        $copy[$item.Key] = Test-Path -LiteralPath $item.Value -PathType Leaf
        continue
    }
    & $git --no-optional-locks check-ignore -q -- $item.Value
    if ($LASTEXITCODE -ne 0) { throw "Check the Git exclusion for $($item.Key)." }
    $copy[$item.Key] = Test-Path -LiteralPath $item.Value -PathType Leaf
}
$head = & $git --no-optional-locks rev-parse --short HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot determine the current commit.' }
if ($InitialRelease) {
    # rev-list can hide parents at a shallow boundary. Inspect the actual commit
    # header, without traversing parents or printing user details or the message.
    $raw = @(& $git --no-optional-locks --no-replace-objects cat-file commit HEAD)
    $end = [Array]::IndexOf($raw, '')
    if ($LASTEXITCODE -or $end -lt 3) { throw 'Cannot read the initial commit header.' }
    $headers = $raw[0..($end - 1)]
    if ($headers -cmatch '^parent ') { throw 'The initial release must have no parent commits.' }
    if (@($headers -cmatch '^(author|committer) .* <[^<>]+@users\.noreply\.github\.com> ').Count -ne 2) {
        Write-Warning 'Review both public Git identities. A GitHub privacy address was not found for each identity.'
    }
}
[pscustomobject]@{
    Project = $projects[0].BaseName
    Engine = $project.EngineAssociation
    Plugin = $plugin.VersionName
    Commit = $head
    InitialCommitChecked = [bool]$InitialRelease
    LocalFiles = [pscustomobject]$copy
}
