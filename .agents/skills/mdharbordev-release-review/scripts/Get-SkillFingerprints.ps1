#Requires -Version 5.1
<#
 @file Get-SkillFingerprints.ps1
.SYNOPSIS
    Compare bundled skill files with project copies. Print normalized SHA-256 values for review.
.DESCRIPTION
    Check each bundled skill against its project copy. Validate the names and prompts
    of the repository's development skills without adding them to the output.
    This command never refreshes fingerprints, installs skills or launches an editor.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..')).TrimEnd('\', '/')
$plugin = Join-Path $root 'Plugins/MDHarbor'
$utf8 = [Text.UTF8Encoding]::new($false, $true)
if (!(Test-Path -LiteralPath (Join-Path $root 'MDHarborSample.uproject') -PathType Leaf)) {
    throw 'Expected the MDHarbor development checkout.'
}

<#
 @brief Normalize CRLF only. A leading BOM remains part of the digest.
#>
function Get-ReviewedPayloadHash([string] $Base, [string] $Relative) {
    $cursor = $Base
    foreach ($part in $Relative.Split('/')) {
        $cursor = Join-Path $cursor $part
        $item = Get-Item -LiteralPath $cursor -Force -ErrorAction Stop
        if ($item.Name -cne $part -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Redirected or miscapitalized skill path: $Relative"
        }
    }
    if ($item -isnot [IO.FileInfo] -or !$item.Length -or $item.Length -gt 262144) {
        throw "Expected a nonempty skill file up to 256 KiB: $Relative"
    }
    $content = $utf8.GetString([IO.File]::ReadAllBytes($cursor))
    if ($content.Contains([char]0)) { throw "Unexpected embedded null: $Relative" }
    if ($Relative -cmatch '/skills/([^/]+)/(SKILL\.md|agents/openai\.yaml)$') {
        $id = [regex]::Escape($Matches[1])
        $pattern = if ($Matches[2] -ceq 'SKILL.md') {
            '\A(?:\uFEFF)?---\r?\nname: ' + $id + '\r?\n'
        } else {
            '(?m)^\s*default_prompt:\s*"[^"$\r\n]*\$' + $id + '(?:\s|")'
        }
        if ($content -cnotmatch $pattern) { throw "Skill ID or prompt differs from its folder: $Relative" }
    }
    $stream = [IO.MemoryStream]::new($utf8.GetBytes($content.Replace([string][char]13 + [char]10, [string][char]10)), $false)
    try { return (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
    finally { $stream.Dispose() }
}

$development = @(
    'mdharbordev-adversarial-review','mdharbordev-extensions','mdharbordev-localization',
    'mdharbordev-mojibake-guard','mdharbordev-perforce','mdharbordev-profiling',
    'mdharbordev-release-review','mdharbordev-roundtrip',
    'mdharbordev-skyloom-playtest','mdharbordev-table-qa','mdharbordev-troubleshooting',
    'mdharbordev-ue-naming-review','mdharbordev-visual-qa','mdharbordev-workflow'
)
foreach ($skill in $development) {
    foreach ($file in 'SKILL.md','agents/openai.yaml') {
        $null = Get-ReviewedPayloadHash $root ".agents/skills/$skill/$file"
    }
}

$pending = [Collections.Generic.Stack[string]]::new()
foreach ($family in '.agents', '.claude') {
    $base = Get-Item -LiteralPath (Join-Path $plugin $family) -Force
    if ($base.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected folder: $family" }
    $pending.Push($family + '/skills')
}
$paths = [Collections.Generic.List[string]]::new()
while ($pending.Count) {
    $folder = $pending.Pop()
    $directory = Get-Item -LiteralPath (Join-Path $plugin $folder) -Force
    if ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected folder: $folder" }
    foreach ($child in Get-ChildItem -LiteralPath $directory.FullName -Force) {
        $relative = $folder + '/' + $child.Name
        if ($child.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected path: $relative" }
        if ($child.PSIsContainer) { $pending.Push($relative); continue }
        if ($relative -cnotmatch '^\.(?:agents|claude)/skills/mdharbor-[a-z0-9-]+/(?:SKILL\.md|agents/openai\.yaml|scripts/[A-Za-z0-9.-]+\.(?:ps1|psm1))$') {
            throw "Unexpected packaged file: $relative"
        }
        $paths.Add($relative)
    }
}
$required = @(
    '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1',
    '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1',
    '.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1',
    '.agents/skills/mdharbor-references/scripts/MDHarbor.SourceControl.psm1'
)
foreach ($id in 'mdharbor-import','mdharbor-export','mdharbor-mcp','mdharbor-references') {
    $required += ".agents/skills/$id/SKILL.md", ".agents/skills/$id/agents/openai.yaml", ".claude/skills/$id/SKILL.md"
}
if ($paths.Count -ne $required.Count -or (Compare-Object $required $paths.ToArray() -CaseSensitive)) {
    throw 'The distributed client skills or helper scripts do not match the reviewed catalog.'
}
$hashes = @{}
$differences = 0
foreach ($relative in $paths | Sort-Object) {
    $expected = Get-ReviewedPayloadHash $plugin $relative
    $actual = Get-ReviewedPayloadHash $root $relative
    $hashes[$relative] = $expected
    $equal = $expected -ceq $actual
    if (!$equal) { $differences++ }
    [pscustomobject]@{Path=$relative; SHA256=$expected; MatchesProject=$equal}
}
foreach ($entry in $hashes.Keys) {
    if (!$entry.EndsWith('/SKILL.md')) { continue }
    $tail = $entry.Substring($entry.IndexOf('/'))
    if ($hashes['.agents' + $tail] -cne $hashes['.claude' + $tail] -or !$hashes['.agents' + $tail.Replace('SKILL.md', 'agents/openai.yaml')]) {
        throw "Review the two client instructions and Codex metadata for $tail."
    }
}
if ($differences) { throw "Review $differences project skill differences before packaging." }
