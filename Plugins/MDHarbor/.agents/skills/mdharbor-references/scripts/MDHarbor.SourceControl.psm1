#Requires -Version 5.1
<#
 @file MDHarbor.SourceControl.psm1
 @brief Local filesystem checks and lossless, revision-checked metadata updates.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$script:Utf8 = [Text.UTF8Encoding]::new($false, $true)

<#
 @brief Resolve only a local filesystem directory. Reject links, network paths and volume roots.
#>
function Get-HubLocalDirectory([string] $Path) {
    if ([string]::IsNullOrWhiteSpace($Path) -or $Path -match '^(?:[\\/]{2}|[a-z]+://)') {
        throw 'Choose a local MDHarborDocs directory.'
    }
    $item = Get-Item -LiteralPath $Path -Force
    if ($item -isnot [IO.DirectoryInfo] -or !$item.Parent -or $item.FullName -match '^[\\/]{2}') {
        throw 'The library must be a local directory below a volume root.'
    }
    if ([IO.Path]::DirectorySeparatorChar -eq [char]92 -and [IO.DriveInfo]::new($item.Root.FullName).DriveType -eq [IO.DriveType]::Network) {
        throw 'Choose a local MDHarborDocs directory.'
    }
    for ($part = $item; $part; $part = $part.Parent) {
        if ($part.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'A directory is a link or a reparse point.' }
    }
    return $item
}

<#
 @brief Read strict UTF-8 while retaining the exact original bytes for stale-write checks.
#>
function Read-HubLocalText([string] $Path, [switch] $AllowMissing) {
    $null = Get-HubLocalDirectory ([IO.Path]::GetDirectoryName($Path))
    $file = [IO.FileInfo]::new($Path)
    if ([IO.Directory]::Exists($Path) -or ($file.Exists -and ($file.Attributes -band [IO.FileAttributes]::ReparsePoint))) { throw 'Unexpected link or directory at a metadata path.' }
    if (!$file.Exists) {
        if (!$AllowMissing) { throw 'The reviewed file no longer exists.' }
        return [pscustomobject]@{ Text = ''; Exists = $false; Bom = $false; Hash = ''; ReadOnly = $false }
    }
    if ($file.Length -gt 32MB) { throw 'Review metadata larger than 32 MiB separately.' }
    $bytes = [IO.File]::ReadAllBytes($file.FullName)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hash = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '') }
    finally { $sha.Dispose() }
    $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 0xef -and $bytes[1] -eq 0xbb -and $bytes[2] -eq 0xbf
    $offset = if ($bom) { 3 } else { 0 }
    $text = $script:Utf8.GetString($bytes, $offset, $bytes.Length - $offset)
    if ($text.Contains([char]0)) { throw 'The file must contain UTF-8 text.' }
    return [pscustomobject]@{
        Text = $text
        Exists = $true
        Bom = $bom
        Hash = $hash
        ReadOnly = $file.IsReadOnly
    }
}

<#
 @brief Stage a sibling copy and reject stale or read-only input immediately before replacing one file.
#>
function Write-HubReviewedText([string] $Path, [string] $Text, [psobject] $Original) {
    if ($Original.ReadOnly) { throw 'Check out the read-only file first.' }
    $parent = Get-HubLocalDirectory ([IO.Path]::GetDirectoryName($Path))
    $temporary = [IO.Path]::Combine($parent.FullName, '.mdharbor-' + [guid]::NewGuid().ToString('N') + '.writing')
    $stream = [IO.File]::Open($temporary, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try {
        try {
            if ($Original.Bom) { $stream.Write([byte[]]@(0xef, 0xbb, 0xbf), 0, 3) }
            $bytes = $script:Utf8.GetBytes($Text)
            $stream.Write($bytes, 0, $bytes.Length)
            $stream.Flush($true)
        } finally { $stream.Dispose() }
        $current = Read-HubLocalText $Path -AllowMissing
        if ($current.ReadOnly -or $current.Exists -ne $Original.Exists -or $current.Hash -cne $Original.Hash) {
            throw 'The file changed during review. Inspect the current version and try again.'
        }
        if ($Original.Exists) {
            # Framework File.Move has no replace overload. File.Replace keeps the destination ACL.
            [IO.File]::Replace($temporary, $Path, [Management.Automation.Language.NullString]::Value)
        } else {
            [IO.File]::Move($temporary, $Path)
        }
    } finally {
        if ([IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
    }
}

Export-ModuleMember -Function Get-HubLocalDirectory, Read-HubLocalText, Write-HubReviewedText
