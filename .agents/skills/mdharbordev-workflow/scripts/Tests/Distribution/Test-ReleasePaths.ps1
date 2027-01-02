#Requires -Version 5.1
<#
 @file Test-ReleasePaths.ps1
.SYNOPSIS
    Exercise the release path checks with in-memory Git trees, without running Git or reading document bodies.
#>
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# Load just the path policy from the trusted sibling checker. No ZIP, checkout or network is needed.
$tokens = $diagnostics = $null
$checker = Join-Path $PSScriptRoot 'Test-ReleaseArchives.ps1'
$ast = [Management.Automation.Language.Parser]::ParseFile($checker, [ref]$tokens, [ref]$diagnostics)
if ($diagnostics.Count) { throw 'Cannot parse the release verifier.' }
foreach ($name in 'Assert-PublicReleaseTree','Get-PublicLibrarySettings','Assert-ReviewedSamplePaths') {
    $definition = $ast.Find({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -ceq $name
    }, $false)
    if (!$definition) { throw "Missing release check: $name" }
    . ([scriptblock]::Create($definition.Extent.Text))
}

<#
 @brief Read the shipped runner list without invoking either packaging script.
#>
function Get-PackagedTools([Management.Automation.Language.ScriptBlockAst] $Script) {
    $lists = @($Script.FindAll({
        param($node)
        $node -is [Management.Automation.Language.AssignmentStatementAst] -and
            $node.Operator -eq 'Equals' -and $node.Left.Extent.Text -ceq '$required'
    }, $true))
    if ($lists.Count -ne 1) { throw 'Expected one sample requirements list.' }

    $strings = $lists[0].Right.FindAll({
        param($node)
        $node -is [Management.Automation.Language.StringConstantExpressionAst] -or
            $node -is [Management.Automation.Language.ExpandableStringExpressionAst]
    }, $true)
    foreach ($item in $strings) {
        if ($item.Value -match '\.(ps1|bat)$') {
            $item.Value.Replace('$tools/', '.agents/skills/mdharbordev-workflow/scripts/')
        }
    }
}

# A helper missing from either list breaks the first run in a fresh sample extraction.
$builder = Join-Path $PSScriptRoot '../../Distribution/New-SampleArchive.ps1'
$builderAst = [Management.Automation.Language.Parser]::ParseFile($builder, [ref]$tokens, [ref]$diagnostics)
if ($diagnostics.Count) { throw 'Cannot parse the sample archive builder.' }

$builtTools = @(Get-PackagedTools $builderAst)
$checkedTools = @(Get-PackagedTools $ast)
if (Compare-Object $builtTools $checkedTools -CaseSensitive) { throw 'Sample builder and verifier disagree about the packaged scripts.' }
foreach ($tool in 'Start-Skyloom.ps1','Test-Skyloom.ps1','Get-SkyloomImpact.ps1',
    'Test-SkyloomLinks.ps1','Verification/MDHarborCheckPacing.ps1') {
    if ($builtTools -cnotcontains ".agents/skills/mdharbordev-workflow/scripts/$tool") {
        throw "Required sample runner dependency missing: $tool"
    }
}

$plugin = 'Plugins/MDHarbor/'
$payload = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../../Distribution/SamplePayload.txt') -Encoding UTF8
$settings = @('MDHarborDocs/.gitignore','MDHarborDocs/p4ignore.txt',
    'MDHarborDocs/.mdharbor_templates/Specs/GameFeature.json','MDHarborDocs/.mdharbor_templates/Sheets/ImplementationNotes.json')
$private = 'Review private files, generated artifacts or conflicting paths in the public Git tree.'
$unlisted = 'Unreviewed document, attachment or sample asset in the public Git tree.'
$invalid = 'Invalid, missing or duplicate entry in the reviewed sample payload.'

function Test-ReleasePathCase {
    param([string] $Label, [string[]] $Extra, [string[]] $Listed, [string] $Expected = '')
    $tree = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
    foreach ($file in @($payload) + @($Extra)) {
        if ($file) { $tree.Add($file, 'fixture') }
    }
    $actual = ''
    try {
        Assert-PublicReleaseTree
        Assert-ReviewedSamplePaths (@($payload) + @($Listed | Where-Object { $_ }))
    } catch { $actual = $_.Exception.Message }
    if ($actual -cne $Expected) { throw "Unexpected release decision for $Label. $actual" }
    $Label
}

$extra = 'MDHarborDocs/Skyloom/Sheets/Extra.en.md'
$hidden = 'MDHarborDocs/Workshop/Sheets/.hidden.md'
$cases = @(
    Test-ReleasePathCase 'reviewed list only'
    Test-ReleasePathCase 'known settings' -Extra $settings
    Test-ReleasePathCase 'development guide in Git' -Extra 'Docs/CodingStandards.md'
    Test-ReleasePathCase 'development guide in ZIP' -Extra 'Docs/CodingStandards.md' -Listed 'Docs/CodingStandards.md' -Expected $invalid
    Test-ReleasePathCase 'private guide variant' -Extra 'Docs/CodingStandards.local.md' -Expected $unlisted
    Test-ReleasePathCase 'shared examples' -Extra '.codex/config.example.toml','.codex/agents/md_visual_impl.toml'
    Test-ReleasePathCase 'bounded edits and log summaries' -Extra '.codex/agents/md_patch.toml','.codex/agents/md_results.toml'
    Test-ReleasePathCase 'private variant of a shared role' -Extra '.codex/agents/md_results_local.toml' -Expected $private
    Test-ReleasePathCase 'personal settings' -Extra '.codex/config.toml' -Expected $private
    Test-ReleasePathCase 'unreviewed role' -Extra '.codex/agents/md_local.toml' -Expected $private
    Test-ReleasePathCase 'nested client settings' -Extra 'Plugins/MDHarbor/.codex/config.example.toml' -Expected $private
    Test-ReleasePathCase 'role backup' -Extra '.codex/agents/md_tests.toml.backup' -Expected $private
    Test-ReleasePathCase 'reviewed addition' -Extra $extra -Listed $extra
    Test-ReleasePathCase 'unlisted sheet' -Extra $extra -Expected $unlisted
    Test-ReleasePathCase 'unlisted media' -Extra 'MDHarborDocs/Workshop/Attachments/local.png' -Expected $unlisted
    Test-ReleasePathCase 'another root' -Extra 'OtherLibrary/Book/spec.json' -Expected $private
    Test-ReleasePathCase 'other template' -Extra 'MDHarborDocs/.mdharbor_templates/Sheets/Private.json' -Expected $unlisted
    Test-ReleasePathCase 'wrong case' -Extra 'MDHarborDocs/P4IGNORE.TXT' -Expected $unlisted
    Test-ReleasePathCase 'invisible character' -Extra ('MDHarborDocs/.git' + [char]0xAD + 'ignore') -Expected $unlisted
    Test-ReleasePathCase 'previous draft layout' -Extra 'MDHarborDocs/.previous_drafts/temp.json' -Expected $private
    Test-ReleasePathCase 'hidden sheet even if listed' -Extra $hidden -Listed $hidden -Expected $invalid
    Test-ReleasePathCase 'duplicate entry' -Listed $payload[0] -Expected $invalid
    Test-ReleasePathCase 'missing entry' -Listed $extra -Expected $invalid
    Test-ReleasePathCase 'unlisted guide' -Extra 'Docs/Private.md' -Expected $unlisted
    Test-ReleasePathCase 'unlisted asset' -Extra 'Content/Skyloom/Meshes/SM_Test.uasset' -Expected $unlisted
)
. (Join-Path $PSScriptRoot 'Resolve-MDHarborReleasePath.ps1')
if ((Resolve-MDHarborReleasePath $PSScriptRoot) -cne $PSScriptRoot -or
    (Resolve-MDHarborReleasePath $checker -Kind File) -cne $checker) {
    throw 'The verifier and its parent must resolve to their original names.'
}
$rejected = @(
    { Resolve-MDHarborReleasePath $checker },
    { Resolve-MDHarborReleasePath $PSScriptRoot -Kind File },
    { Resolve-MDHarborReleasePath ($checker + '/child') -AllowNewDirectory },
    { Resolve-MDHarborReleasePath ([IO.Path]::GetPathRoot($PSScriptRoot)) },
    { Resolve-MDHarborReleasePath 'https://example.invalid/archive.zip' -Kind File },
    { Resolve-MDHarborReleasePath ('\\' + 'example.invalid\archive') -AllowNewDirectory }
)
if ([IO.Path]::DirectorySeparatorChar -eq [char]92) {
    $rejected += { Resolve-MDHarborReleasePath ($checker + ':alternate') -Kind File }
}
foreach ($probe in $rejected) {
    $blocked = $false
    try { [void](& $probe) } catch { $blocked = $true }
    if (!$blocked) { throw 'An invalid release path was accepted.' }
}
[pscustomobject]@{ passed = $true; cases = $cases.Count; localPaths = 2 + $rejected.Count; reviewed = $payload.Count; tools = $builtTools.Count }
