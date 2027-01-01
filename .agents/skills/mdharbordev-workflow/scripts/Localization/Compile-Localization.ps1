#Requires -Version 5.1
<#
 @file Compile-Localization.ps1
.SYNOPSIS
    Compile the MDHarbor editor localization target or check it without writing.
.DESCRIPTION
    Run with Windows PowerShell 5.1 or PowerShell 7 after editing MDHarbor.tsv.
    Use -Check to compare the packaged resources with the catalog and C++ source.
    Store one row per namespace/key. The en column must match the C++ literal.
    Use C++ escapes for quotes, backslashes, newlines and tabs in all columns.
    Escape trailing spaces in translations as \x20 so that editors preserve them.
    The output uses Unreal's Compact LocRes and AddedIsUGC LocMeta formats.
.EXAMPLE
    powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
#>
[CmdletBinding()]
param([switch]$Check)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$plugin = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../Plugins/MDHarbor'))
# Both the document editor and its optional verification host present UI labels.
$sources = @('MDHarbor', 'Mermaid/MDHarborMermaid', 'MDHarborMcp') | ForEach-Object {
    [IO.Path]::Combine($plugin, 'Source', $_)
}
$target = Join-Path $plugin 'Content/Localization/MDHarbor'
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$catalog = [IO.File]::ReadAllLines((Join-Path $PSScriptRoot 'MDHarbor.tsv'), $utf8)
$columns = $catalog[0].Split([char]9)
if ($columns.Count -lt 4 -or ($columns[0..2] -join ',') -cne 'Namespace,Key,en') {
    throw 'Expected Namespace, Key, en and at least one additional culture.'
}
$cultures = $columns[2..($columns.Count - 1)]
$seenCultures = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($culture in $cultures) {
    if ($culture -cnotmatch '^[a-z]{2}(?:-[A-Za-z]{2,4})?$' -or !$seenCultures.Add($culture)) {
        throw "Invalid or duplicate culture '$culture'."
    }
}

# Gather literal LOCTEXT and NSLOCTEXT calls in declaration order. Reject unrecognized forms.
$entries = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
$token = [regex]'(?m)^\s*#define\s+LOCTEXT_NAMESPACE\s+"(?<define>[^"]+)"|^\s*#undef\s+LOCTEXT_NAMESPACE|\b(?<macro>NSLOCTEXT|LOCTEXT)\s*\('
$literal = [regex]'\G\s*"(?<name>[^"]+)"\s*,\s*(?:"(?<key>[^"]+)"\s*,\s*)?"(?<value>(?:\\.|[^"\\])*)"\s*\)'
foreach ($file in Get-ChildItem -LiteralPath $sources -Recurse -File) {
    # Windows PowerShell ignores -Include with -LiteralPath. Filter before decoding any file.
    if ($file.Extension -notin '.cpp', '.h', '.inl') { continue }
    $content = [IO.File]::ReadAllText($file.FullName, $utf8)
    $namespace = ''
    foreach ($match in $token.Matches($content)) {
        if (!$match.Groups['macro'].Success) {
            $namespace = $match.Groups['define'].Value
            continue
        }
        $argsMatch = $literal.Match($content, $match.Index + $match.Length)
        $explicit = $match.Groups['macro'].Value -ceq 'NSLOCTEXT'
        if (!$argsMatch.Success -or $explicit -ne $argsMatch.Groups['key'].Success -or (!$explicit -and !$namespace)) {
            throw "Unsupported text macro in $($file.Name) at offset $($match.Index)."
        }
        $id = if ($explicit) {
            $argsMatch.Groups['name'].Value + '/' + $argsMatch.Groups['key'].Value
        } else {
            $namespace + '/' + $argsMatch.Groups['name'].Value
        }
        $value = $argsMatch.Groups['value'].Value
        if ($entries.ContainsKey($id) -and $entries[$id] -cne $value) {
            throw "Conflicting source text for $id in $($file.Name)."
        }
        $entries[$id] = $value
    }
}

# FCrc::StrCrc32 processes each UTF-16 code unit as a zero-extended little-endian word.
$crcTable = [uint32[]]::new(256)
$polynomial = [Convert]::ToUInt32('EDB88320', 16)
for ($i = 0; $i -lt 256; $i++) {
    $crc = [uint32]$i
    for ($bit = 0; $bit -lt 8; $bit++) {
        if ($crc -band 1) { $crc = ($crc -shr 1) -bxor $polynomial } else { $crc = $crc -shr 1 }
    }
    $crcTable[$i] = $crc
}

<# @brief Compute the exact source hash used when Unreal looks up translated text. #>
function Get-TextHash([string]$Text) {
    $crc = [uint32]::MaxValue
    foreach ($character in $Text.ToCharArray()) {
        $crc = $crc -bxor [uint32]$character
        for ($i = 0; $i -lt 4; $i++) {
            $crc = ($crc -shr 8) -bxor $crcTable[$crc -band 255]
        }
    }
    return [uint32]($crc -bxor [uint32]::MaxValue)
}

# Validate the complete catalog before creating or updating any resources.
$groups = [Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
$placeholder = [regex]'\{[A-Za-z0-9_]+\}'
for ($line = 1; $line -lt $catalog.Length; $line++) {
    $fields = $catalog[$line].Split([char]9)
    if ($fields.Length -ne $columns.Length) { throw "Wrong field count in row $($line + 1)." }
    $namespace, $key = $fields[0..1]
    $id = "$namespace/$key"
    if (!$entries.ContainsKey($id)) { throw "Unknown or duplicate catalog entry $id." }
    if ($entries[$id] -cne $fields[2]) { throw "Source text changed for $id. Review translations." }
    [void]$entries.Remove($id)
    $values = $fields[2..($fields.Count - 1)]
    for ($i = 0; $i -lt $values.Length; $i++) {
        $raw = $values[$i]
        if ([string]::IsNullOrWhiteSpace($raw) -or $raw -match '[\u0000\uFFFD\uFEFF]' -or
            $raw.Replace('\\', '').Replace('\"', '') -match '\\(?![nrt]|x20)') {
            throw "Empty text, invalid character or unsupported escape in $id ($($cultures[$i]))."
        }
        $values[$i] = [regex]::Unescape($raw)
        $tokens = ($placeholder.Matches($raw) | ForEach-Object Value | Sort-Object -CaseSensitive) -join ','
        if ($i -eq 0) { $expected = $tokens }
        if ($tokens -cne $expected -or $placeholder.Replace($raw, '') -match '[{}]') {
            throw "Placeholder mismatch in $id ($($cultures[$i]))."
        }
    }
    if (!$groups.ContainsKey($namespace)) { $groups[$namespace] = [Collections.Generic.List[object]]::new() }
    $groups[$namespace].Add(@{ Key = $key; Hash = Get-TextHash $values[0]; Values = $values })
}
if ($entries.Count) { throw "Missing catalog entries: $($entries.Keys -join ', ')" }

<# @brief Write an FString, including the terminator in its signed character count. #>
function Write-UnrealString([IO.BinaryWriter]$Writer, [string]$Value) {
    if ($Value -cmatch '^[\x01-\x7F]+$') {
        $Writer.Write([int]($Value.Length + 1))
        $Writer.Write([Text.Encoding]::ASCII.GetBytes($Value))
        $Writer.Write([byte]0)
    } else {
        $Writer.Write([int](-1 - $Value.Length))
        $Writer.Write([Text.Encoding]::Unicode.GetBytes($Value))
        $Writer.Write([uint16]0)
    }
}

<# @brief Preserve timestamps on unchanged resources and report stale output in check mode. #>
function Publish-Resource([string]$Name, [IO.BinaryWriter]$Writer) {
    $path = Join-Path $target $Name
    $data = $Writer.BaseStream.ToArray()
    $Writer.Dispose()
    if ([IO.File]::Exists($path) -and
        [Convert]::ToBase64String([IO.File]::ReadAllBytes($path)) -ceq [Convert]::ToBase64String($data)) { return }
    if ($Check) { throw "Missing or outdated resource $Name. Recompile the catalog." }
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllBytes($path, $data)
    Write-Output "Updated $Name"
}

# Compact LocRes v1 stores text keys as strings and deduplicates translated values.
for ($i = 0; $i -lt $cultures.Length; $i++) {
    $writer = [IO.BinaryWriter]::new([IO.MemoryStream]::new())
    # Parse unsigned words explicitly. The unsigned literal suffix is only available in PowerShell 7.
    foreach ($part in '7574140E','FC034A67','9D90154A','1B7F37C3') { $writer.Write([Convert]::ToUInt32($part, 16)) }
    $writer.Write([byte]1)
    $offsetPosition = $writer.BaseStream.Position
    $writer.Write([long]0)
    $writer.Write($groups.Count)
    $strings = [Collections.Generic.List[string]]::new()
    $indices = [Collections.Generic.Dictionary[string,int]]::new([StringComparer]::Ordinal)
    foreach ($group in $groups.GetEnumerator()) {
        Write-UnrealString $writer $group.Key
        $writer.Write($group.Value.Count)
        foreach ($entry in $group.Value) {
            $text = $entry.Values[$i]
            if (!$indices.ContainsKey($text)) {
                $indices[$text] = $strings.Count
                $strings.Add($text)
            }
            Write-UnrealString $writer $entry.Key
            $writer.Write($entry.Hash)
            $writer.Write($indices[$text])
        }
    }
    $offset = $writer.BaseStream.Position
    $writer.BaseStream.Position = $offsetPosition
    $writer.Write($offset)
    $writer.BaseStream.Position = $offset
    $writer.Write($strings.Count)
    foreach ($value in $strings) { Write-UnrealString $writer $value }
    Publish-Resource "$($cultures[$i])/MDHarbor.locres" $writer
}

# LocMeta v2 names the native resource and lists the cultures included in this target.
$writer = [IO.BinaryWriter]::new([IO.MemoryStream]::new())
foreach ($part in 'A14CEE4F','83554868','BD464C6C','7C50DA70') { $writer.Write([Convert]::ToUInt32($part, 16)) }
$writer.Write([byte]2)
Write-UnrealString $writer 'en'
Write-UnrealString $writer 'en/MDHarbor.locres'
$writer.Write($cultures.Length)
foreach ($culture in $cultures) { Write-UnrealString $writer $culture }
$writer.Write([uint32]0)
Publish-Resource 'MDHarbor.locmeta' $writer
Write-Output "Verified $($catalog.Length - 1) keys in $($cultures.Count) cultures."
