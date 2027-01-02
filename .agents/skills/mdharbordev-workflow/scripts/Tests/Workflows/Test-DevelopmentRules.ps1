#Requires -Version 5.1
<#
 @file Test-DevelopmentRules.ps1
.SYNOPSIS
    Verify the local links, role instructions and entry points used by the development checkout.
#>
[CmdletBinding()]
param([string] $RepositoryRoot)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../Distribution/Resolve-MDHarborReleasePath.ps1')
if (!$RepositoryRoot) { $RepositoryRoot = Join-Path $PSScriptRoot '../../../../../..' }
$root = Resolve-MDHarborReleasePath $RepositoryRoot
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$workflow = '.agents/skills/mdharbordev-workflow'
$api = '.agents/skills/mdharbordev-ue-api-review/SKILL.md'
$standards = 'Docs/CodingStandards.md'
$delegation = "$workflow/references/delegation.md"
$verification = "$workflow/references/verification.md"
$editor = "$workflow/references/editor.md"
$index = 'Docs/Troubleshooting-ja.md'

# Check actual Markdown destinations so a mention inside a code example cannot satisfy a required link.
$required = @{
    'AGENTS.md' = @($standards, "$workflow/SKILL.md", $delegation, $verification, $editor)
    "$workflow/SKILL.md" = @($standards, $api, $delegation, $verification, $editor)
    $api = @($standards)
    $standards = @('.agents/skills/mdharbordev-localization/SKILL.md')
    '.agents/skills/mdharbordev-troubleshooting/SKILL.md' = @($index)
}
$documents = @('AGENTS.md', 'CLAUDE.md', $standards, $index)

# Every topic must be reachable from the index, even before it has been staged.
$topics = Resolve-MDHarborReleasePath (Join-Path $root 'Docs/Troubleshooting')
$required[$index] = @(foreach ($file in Get-ChildItem -LiteralPath $topics -File -Filter '*.md') {
    "Docs/Troubleshooting/$($file.Name)"
})
if (!$required[$index].Count) { throw 'Missing troubleshooting topics.' }
$skills = Resolve-MDHarborReleasePath (Join-Path $root '.agents/skills')
foreach ($folder in Get-ChildItem -LiteralPath $skills -Directory -Filter 'mdharbordev-*') {
    if ($folder.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected skill: $($folder.Name)" }
    if (Test-Path -LiteralPath (Join-Path $folder.FullName 'SKILL.md') -PathType Leaf) {
        $documents += ".agents/skills/$($folder.Name)/SKILL.md"
    }
}
$references = Resolve-MDHarborReleasePath (Join-Path $root "$workflow/references")
foreach ($file in Get-ChildItem -LiteralPath $references -File -Filter '*.md') {
    $documents += "$workflow/references/$($file.Name)"
}

$links = @(& (Join-Path $PSScriptRoot '../Distribution/Test-ReadmeLinks.ps1') -RepositoryRoot $root -DevelopmentDocuments $documents)
foreach ($source in $required.Keys) {
    $targets = @($links | Where-Object { $_.document -ceq $source } | ForEach-Object { $_.target })
    foreach ($target in $required[$source]) {
        if ($target -cnotin $targets) { throw "Missing required link from $source to $target" }
    }
}
if ([IO.File]::ReadAllText((Join-Path $root 'CLAUDE.md'), $utf8) -cnotmatch '(?m)^@AGENTS\.md\s*$') {
    throw 'CLAUDE.md must import AGENTS.md.'
}

# Only read public role definitions. Local configuration and handoff notes stay private.
$roles = Resolve-MDHarborReleasePath (Join-Path $root '.codex/agents')
$guide = [IO.File]::ReadAllText((Join-Path $root $delegation), $utf8)
$names = @([regex]::Matches($guide, '`(md_[a-z_]+)`') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
foreach ($name in 'md_worker','md_tests','md_patch','md_visual_impl','md_review','md_visual','md_simple','md_explore','md_check','md_results') {
    if ($name -cnotin $names) { throw "Missing role in delegation guide: $name" }
    $path = Resolve-MDHarborReleasePath (Join-Path $roles "$name.toml") -Kind File
    $role = [IO.File]::ReadAllText($path, $utf8)
    if ($role -cnotmatch ('(?m)^name\s*=\s*"' + $name + '"\s*$') -or
        $role -cnotmatch '(?ms)^developer_instructions\s*=\s*"""(?<body>.*?)"""') {
        throw "Invalid role name or missing instructions: $name"
    }
    $body = $Matches.body
    $inputs = @('AGENTS.md')
    if ($name -in 'md_worker','md_tests','md_patch','md_visual_impl','md_review') { $inputs += $standards }
    if ($name -in 'md_check','md_results') { $inputs += $verification }
    foreach ($inputPath in $inputs) {
        if (!$body.Contains($inputPath)) { throw "Missing reference from $name to $inputPath" }
    }
}

[pscustomobject]@{ passed = $true; documents = $documents.Count; checkedLinks = $links.Count; roles = $names.Count }
