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
. (Join-Path $PSScriptRoot 'SkillCopies.ps1')
if (!(Test-Path -LiteralPath (Join-Path $root 'MDHarborSample.uproject') -PathType Leaf)) {
    throw 'Expected the MDHarbor development checkout.'
}

$development = @(
    'mdharbordev-adversarial-review','mdharbordev-extensions','mdharbordev-localization',
    'mdharbordev-mojibake-guard','mdharbordev-perforce','mdharbordev-profiling',
    'mdharbordev-release-review','mdharbordev-roundtrip',
    'mdharbordev-skyloom-playtest','mdharbordev-table-qa','mdharbordev-troubleshooting',
    'mdharbordev-ue-api-review','mdharbordev-visual-qa','mdharbordev-workflow'
)
foreach ($skill in $development) {
    foreach ($file in 'SKILL.md','agents/openai.yaml') {
        $null = Read-ReviewedPayload $root ".agents/skills/$skill/$file"
    }
}

$paths = Get-ReviewedSkillPaths $plugin
$hashes = @{}
$differences = 0
foreach ($relative in $paths) {
    $expected = (Read-ReviewedPayload $plugin $relative).Hash
    $actual = (Read-ReviewedPayload $root $relative).Hash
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
