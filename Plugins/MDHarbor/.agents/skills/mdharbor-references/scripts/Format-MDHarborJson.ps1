#Requires -Version 5.1
<#
 @file Format-MDHarborJson.ps1
.SYNOPSIS
    Preview or apply a whitespace-only reformat of published MDHarbor JSON.
.DESCRIPTION
    Inspect spec.json, .mdharbor_folder.json and the two template directories only.
    Do not touch Markdown, attachments, caches or drafts. Preflight the entire
    selection before writing. Each replacement rechecks the reviewed source.
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1 -Root ./MDHarborDocs
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1 -Root ./MDHarborDocs -Apply
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string] $Root,
    [switch] $Apply
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'MDHarbor.SourceControl.psm1') -Force -ErrorAction Stop
$library = Get-HubLocalDirectory $Root
if ($library.Name -in '.mdharbor_cache', '.mdharbor_drafts', 'Attachments', 'Sheets' -or
    @(Get-ChildItem -LiteralPath $library.FullName -File -Filter '*.uproject').Count) {
    throw 'Choose the MDHarborDocs library directory.'
}

<#
 @brief Follow the library hierarchy only. Treat a published document as a leaf.
#>
function Get-HubMetadataFiles {
    $pending = [Collections.Generic.Stack[IO.DirectoryInfo]]::new()
    $pending.Push($library)
    while ($pending.Count) {
        $directory = $pending.Pop()
        $published = $false
        foreach ($name in 'spec.json', '.mdharbor_folder.json') {
            $file = [IO.Path]::Combine($directory.FullName, $name)
            if ([IO.File]::Exists($file)) {
                $file
                if ($name -ceq 'spec.json') { $published = $true }
            }
        }
        if ($published) { continue }
        foreach ($child in $directory.EnumerateDirectories()) {
            if ($child.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
            if ($directory.FullName -ceq $library.FullName -and $child.Name -ceq '.mdharbor_templates') {
                foreach ($group in $child.EnumerateDirectories()) {
                    if ($group.Name -cnotin 'Specs', 'Sheets' -or $group.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
                    foreach ($file in $group.EnumerateFiles('*.json')) { $file.FullName }
                }
            }
            if ($child.Name.StartsWith('.') -or $child.Name -in 'Attachments', 'Sheets') { continue }
            $pending.Push($child)
        }
    }
}

# Match one complete JSON token at the previous position. Atomic strings bound backtracking
# and the exact spelling of every token survives, including duplicate fields and large numbers.
$tokens = [regex]::new(
    '\G[ \r\n\t]*("(?>[^"\\\x00-\x1F]+|\\(?:["\\/bfnrt]|u[0-9A-Fa-f]{4}))*"|[{}\[\],:]|true|false|null|-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[Ee][+-]?[0-9]+)?)',
    [Text.RegularExpressions.RegexOptions]::CultureInvariant, [TimeSpan]::FromSeconds(5))

<#
 @brief Validate the JSON grammar and expected root field while applying whitespace only.
 Keep the stack bounded and reject unknown file shapes before any write in the batch.
#>
function Format-HubRecord([string] $Path, [string] $Text) {
    $key = if ($Path.StartsWith('.mdharbor_templates/', [StringComparison]::Ordinal)) { 'title' }
           elseif ([IO.Path]::GetFileName($Path) -ceq 'spec.json') { 'id' }
           else { 'name' }
    $output = [Text.StringBuilder]::new($Text.Length)
    $containers = [Collections.Generic.Stack[string]]::new()
    $required = $false
    $hasKey = $false
    $prior = ''
    $next = 'Root'
    $end = 0
    for ($item = $tokens.Match($Text); $item.Success; $item = $item.NextMatch()) {
        $end = $item.Index + $item.Length
        $token = $item.Groups[1].Value
        $opens = $token -in '{', '['
        $closes = $token -in '}', ']'
        $quoted = $token.StartsWith('"')
        if ($next -eq 'Root' -and $token -ne '{') { throw 'Expected a metadata object.' }

        if ($closes) {
            if ($next -notin 'Separator', 'FirstKey', 'FirstItem') { throw 'Unexpected closing token.' }
            $container = $containers.Pop()
            if (($container -eq '{') -ne ($token -eq '}')) { throw 'Mismatched closing token.' }
            $next = if ($containers.Count) { 'Separator' } else { 'Done' }
        } elseif ($next -in 'Key', 'FirstKey') {
            if (!$quoted) { throw 'Expected a property name.' }
            # The lexer has already checked all escapes. Decode only the name used for the shape check.
            $required = $containers.Count -eq 1 -and [regex]::Unescape($token.Substring(1, $token.Length - 2)) -ceq $key
            $next = 'Colon'
        } elseif ($next -eq 'Colon') {
            if ($token -ne ':') { throw 'Expected a colon.' }
            $next = 'Value'
        } elseif ($next -eq 'Separator') {
            if ($token -ne ',') { throw 'Expected a comma.' }
            $next = if ($containers.Peek() -eq '{') { 'Key' } else { 'Value' }
        } elseif ($next -in 'Root', 'Value', 'FirstItem') {
            if ($token -in ':', ',') { throw 'Expected a value.' }
            if ($required) { $hasKey = $quoted; $required = $false }
            if ($opens) {
                if ($containers.Count -ge 64) { throw 'Too many nested containers.' }
                $next = if ($token -eq '{') { 'FirstKey' } else { 'FirstItem' }
            } else { $next = 'Separator' }
        } else { throw 'Unexpected data after the root object.' }

        # Align a closing token with its opener and keep empty containers on a single line.
        if (($closes -and $prior -notin '[','{') -or (!$closes -and $prior -in '[','{',',')) {
            [void]$output.Append([char]10).Append([char]' ', $containers.Count * 2)
        } elseif ($prior -ceq ':') {
            [void]$output.Append(' ')
        }
        [void]$output.Append($token)
        if ($output.Length -gt 32MB) { throw 'Formatted metadata is too large.' }
        if ($opens) { $containers.Push($token) }
        $prior = $token
    }
    if ($next -ne 'Done' -or !$hasKey -or $Text.Substring($end) -match '[^ \r\n\t]') { throw 'Invalid metadata.' }
    return $output.Append([char]10).ToString()
}

# Retain only fingerprints between preflight and application, even in a large library.
$plan = @(foreach ($path in (Get-HubMetadataFiles | Sort-Object)) {
    $prefix = $library.FullName.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    if (!$path.StartsWith($prefix, [StringComparison]::Ordinal)) { throw 'Unexpected file outside the library.' }
    $relative = $path.Substring($prefix.Length).Replace('\', '/')
    $original = Read-HubLocalText $path
    try {
        $formatted = Format-HubRecord $relative $original.Text
    } catch { throw "Invalid MDHarbor JSON in $relative. No files have been changed." }
    $changed = !$original.Text.Equals($formatted, [StringComparison]::Ordinal)
    if ($Apply -and $changed -and $original.ReadOnly) { throw "Check out $relative before formatting." }
    [pscustomobject]@{ Path = $path; Relative = $relative; Hash = $original.Hash; Changed = $changed; ReadOnly = $original.ReadOnly }
})

foreach ($entry in $plan) {
    $status = if ($entry.Changed) { 'Preview' } else { 'Unchanged' }
    if ($entry.Changed -and $Apply -and $PSCmdlet.ShouldProcess($entry.Relative, 'Reformat JSON whitespace')) {
        $snapshot = Read-HubLocalText $entry.Path
        if ($snapshot.Hash -cne $entry.Hash) { throw "Metadata changed during review. Inspect $($entry.Relative) again." }
        Write-HubReviewedText $entry.Path (Format-HubRecord $entry.Relative $snapshot.Text) $snapshot
        $status = 'Formatted'
    }
    [pscustomobject]@{ Path = $entry.Relative; Status = $status; ReadOnly = $entry.ReadOnly }
}
