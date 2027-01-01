#Requires -Version 5.1
<#
 @file Install-Mermaid.ps1
.SYNOPSIS
    Verify or install the pinned Mermaid renderer without installing Node.js or npm.
.DESCRIPTION
    Check both installed files first. Only a missing local package and explicit permission
    can trigger a request to the npm registry. Validate the archive in memory before
    decompressing it. Never run package scripts or replace different files.
.PARAMETER ArchivePath
    A local copy of mermaid-11.14.0.tgz. Verify even when the runtime is installed.
.PARAMETER Check
    Verify the installed files without writing anything. This is the default.
.PARAMETER FromCache
    Use the local npm cache only. A missing or damaged entry stops the installation.
.PARAMETER PromptForDownload
    Ask at the terminal before downloading on a cache miss. Use this for interactive setup.
.PARAMETER AllowDownload
    Explicitly allow one fixed HTTPS download if the pinned cache entry is missing.
.EXAMPLE
    powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./Tools/Mermaid/Install-Mermaid.ps1 -PromptForDownload
.EXAMPLE
    powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./Tools/Mermaid/Install-Mermaid.ps1 -ArchivePath ./mermaid-11.14.0.tgz
.EXAMPLE
    powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./Tools/Mermaid/Install-Mermaid.ps1 -Check
#>
[CmdletBinding(DefaultParameterSetName='Check', SupportsShouldProcess)]
param(
    [Parameter(Mandatory, ParameterSetName='Install')]
    [ValidateNotNullOrEmpty()] [string] $ArchivePath,
    [Parameter(ParameterSetName='Check')] [switch] $Check,
    [Parameter(Mandatory, ParameterSetName='Cache')] [switch] $FromCache,
    [Parameter(Mandatory, ParameterSetName='Interactive')] [switch] $PromptForDownload,
    [Parameter(Mandatory, ParameterSetName='Online')] [switch] $AllowDownload
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$plugin = [IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, '../..'))
$windowsHost = [IO.Path]::DirectorySeparatorChar -eq '\'
$version = '11.14.0'
$archiveSize = 15866602
$packageUri = [Uri]"https://registry.npmjs.org/mermaid/-/mermaid-$version.tgz"
$integrity = 'GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g=='
$entries = [ordered]@{
    'package/LICENSE' = @{
        Name = 'LICENSE'
        Size = 1089
        SHA256 = 'ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80'
    }
    'package/dist/mermaid.min.js' = @{
        Name = 'mermaid.min.js'
        Size = 3164970
        SHA256 = '217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87'
    }
}

<#
 @brief Reject network paths and existing redirects before touching any child item.
#>
function Assert-MermaidLocalPath([string] $Path) {
    if ($Path -match '^(?:[\\/]{2}|[a-z]+://)' -or
        ($windowsHost -and $Path -notmatch '^[a-z]:[\\/][^:]*$') -or
        (!$windowsHost -and !$Path.StartsWith('/'))) {
        throw 'Use an absolute local file or folder.'
    }
    $drive = [IO.Path]::GetPathRoot($Path)
    if ($windowsHost -and [IO.DriveInfo]::new($drive).DriveType -eq [IO.DriveType]::Network) {
        throw 'Use a local drive for the Mermaid installer.'
    }
    $cursor = $drive
    foreach ($part in $Path.Substring($drive.Length) -split '[\\/]') {
        if (!$part) { continue }
        $cursor = [IO.Path]::Combine($cursor, $part)
        try { $attrs = [IO.File]::GetAttributes($cursor) }
        catch [IO.FileNotFoundException] { break }
        catch [IO.DirectoryNotFoundException] { break }
        if ($attrs -band [IO.FileAttributes]::ReparsePoint) {
            throw 'A symbolic link or junction was found. Use an ordinary local path.'
        }
    }
}

<#
 @brief Verify an individual script or license before it can be installed.
#>
function Assert-MermaidFile([hashtable] $Spec, [byte[]] $Bytes) {
    $hash = [Security.Cryptography.SHA256]::Create()
    try { $digest = [BitConverter]::ToString($hash.ComputeHash($Bytes)).Replace('-', '') }
    finally { $hash.Dispose() }
    if ($Bytes.Length -ne $Spec.Size -or $digest -ine $Spec.SHA256) {
        throw "Unexpected $($Spec.Name) for Mermaid $version. Nothing will be overwritten."
    }
}

<#
 @brief Fill a fixed buffer or consume a larger range in chunks when skipping TAR padding and data.
#>
function Read-MermaidBlock([IO.Stream] $Stream, [byte[]] $Buffer, [int] $Count) {
    while ($Count -gt 0) {
        $chunk = [Math]::Min($Count, $Buffer.Length)
        $offset = 0
        while ($offset -lt $chunk) {
            $read = $Stream.Read($Buffer, $offset, $chunk - $offset)
            if (!$read) { throw 'Unexpected end of the Mermaid package.' }
            $offset += $read
        }
        $Count -= $chunk
    }
}

<#
 @brief Read a bounded file from one open handle so a replacement never changes the allocation.
#>
function Read-MermaidBytes([string] $Path, [int] $Length, [string] $ErrorText) {
    if (![IO.File]::Exists($Path)) { throw $ErrorText }
    $inputFile = [IO.File]::OpenRead($Path)
    try {
        if ($inputFile.Length -ne $Length) { throw $ErrorText }
        $bytes = [byte[]]::new($Length)
        Read-MermaidBlock $inputFile $bytes $Length
        return ,$bytes
    } finally { $inputFile.Dispose() }
}

<#
 @brief Locate one pinned content-addressed entry without starting npm or enumerating the cache.
#>
function Find-MermaidArchive {
    $cache = $env:npm_config_cache
    if (!$cache) {
        $cache = if ($windowsHost) { Join-Path $env:LOCALAPPDATA 'npm-cache' } else { Join-Path $HOME '.npm' }
    }
    Assert-MermaidLocalPath $cache
    $key = [BitConverter]::ToString([Convert]::FromBase64String($integrity)).Replace('-', '').ToLowerInvariant()
    $path = [IO.Path]::Combine([string[]]@($cache, '_cacache/content-v2/sha512', $key.Substring(0,2), $key.Substring(2,2), $key.Substring(4)))
    Assert-MermaidLocalPath $path
    if ([IO.Directory]::Exists($path)) { throw 'The npm cache entry is not a file. Use -ArchivePath instead.' }
    if ([IO.File]::Exists($path)) { return $path }
}

<#
 @brief Build a single-use downloader with normal certificate checks and a strict response cap.
#>
function New-MermaidHttpClient {
    Add-Type -AssemblyName System.Net.Http
    $handler = [Net.Http.HttpClientHandler]::new()
    try {
        $handler.AllowAutoRedirect = $false
        $handler.UseCookies = $false
        $handler.UseDefaultCredentials = $false
        $handler.AutomaticDecompression = [Net.DecompressionMethods]::None
        # Older Windows PowerShell installations can default to obsolete network protocols.
        if ($PSVersionTable.PSEdition -eq 'Desktop') {
            $handler.SslProtocols = [Security.Authentication.SslProtocols]::Tls12
        }
        $client = [Net.Http.HttpClient]::new($handler)
        $client.Timeout = [TimeSpan]::FromSeconds(90)
        $client.MaxResponseContentBufferSize = $archiveSize
        return $client
    } catch {
        $handler.Dispose()
        throw
    }
}

<#
 @brief Fetch one exact artifact. No workspace data, user paths or document text enters the request.
#>
function Receive-MermaidArchive {
    $client = New-MermaidHttpClient
    try {
        # GetAsync buffers the response under MaxResponseContentBufferSize, including chunked transfers.
        try { $reply = $client.GetAsync($packageUri).GetAwaiter().GetResult() }
        catch { throw "Could not download mermaid-$version.tgz. Check HTTPS access or use -ArchivePath." }
        try {
            if ($reply.StatusCode -ne [Net.HttpStatusCode]::OK -or
                $reply.RequestMessage.RequestUri.AbsoluteUri -cne $packageUri.AbsoluteUri) {
                throw 'The npm registry returned an unexpected status or location. Redirects are not allowed.'
            }
            $bytes = $reply.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult()
            if ($bytes.Length -ne $archiveSize) { throw 'Unexpected Mermaid download size.' }
            return ,$bytes
        } finally { $reply.Dispose() }
    } finally { $client.Dispose() }
}

<#
 @brief Verify the whole tarball before decoding this pinned package's USTAR records in memory.
#>
function Read-MermaidArchive([byte[]] $Bytes) {
    $hash = [Security.Cryptography.SHA512]::Create()
    try { $actual = [Convert]::ToBase64String($hash.ComputeHash($Bytes)) }
    finally { $hash.Dispose() }
    if ($Bytes.Length -ne $archiveSize -or $actual -cne $integrity) {
        throw 'The archive does not match the recorded npm integrity value.'
    }

    # Windows PowerShell has GZipStream but no TarReader. Match two literal paths in the verified
    # package and ignore every other record. No archive-supplied path is ever used for disk access.
    $files = @{}
    $header = [byte[]]::new(512)
    $scratch = [byte[]]::new(65536)
    $stream = [IO.MemoryStream]::new($Bytes, $false)
    try {
        $gzip = [IO.Compression.GZipStream]::new($stream, [IO.Compression.CompressionMode]::Decompress)
        try {
            while ($true) {
                Read-MermaidBlock $gzip $header $header.Length
                if ($header[0] -eq 0) { break }
                $name = [Text.Encoding]::ASCII.GetString($header, 0, 100).TrimEnd([char]0)
                $octal = [Text.Encoding]::ASCII.GetString($header, 124, 12).Trim([char[]]@(0, 32))
                $length = [Convert]::ToInt32($octal, 8)
                $padding = (512 - $length % 512) % 512
                if ($name -cin $entries.Keys) {
                    $spec = $entries[$name]
                    # The two regular files have no USTAR prefix and no extended headers.
                    if ($header[156] -ne 48 -or $header[345] -ne 0 -or
                        $length -ne $spec.Size -or $files.ContainsKey($spec.Name)) {
                        throw 'Unexpected file type, length or duplicate entry.'
                    }
                    $content = [byte[]]::new($spec.Size)
                    Read-MermaidBlock $gzip $content $length
                    Assert-MermaidFile $spec $content
                    $files[$spec.Name] = $content
                } else {
                    Read-MermaidBlock $gzip $scratch $length
                }
                Read-MermaidBlock $gzip $scratch $padding
            }
        } finally { $gzip.Dispose() }
    } finally { $stream.Dispose() }
    if ($files.Count -ne $entries.Count) { throw 'The archive must contain both the renderer and its license.' }
    return $files
}

<#
 @brief Require positive consent from a terminal. Input redirection never authorizes a download.
#>
function Confirm-MermaidDownload {
    if ([Console]::IsInputRedirected) {
        throw 'No interactive console. Use -FromCache, -ArchivePath, or explicitly choose -AllowDownload.'
    }
    Write-Host "Mermaid $version was not found in the local npm cache."
    Write-Host "Download $($packageUri.AbsoluteUri) (15.1 MiB) over HTTPS?"
    Write-Host 'The installer verifies the archive and both files. No Node.js or npm installation is required.'
    $choice = Read-Host 'Download and install [y/N]'
    if ($choice -notmatch '^\s*y(?:es)?\s*$') {
        throw 'Download cancelled. You can supply the original local archive with -ArchivePath.'
    }
}

<#
 @brief Publish one checked file atomically without replacing a concurrent installation.
#>
function Write-MermaidFile([string] $Directory, [string] $Name, [byte[]] $Bytes) {
    Assert-MermaidLocalPath $Directory
    $target = [IO.Path]::Combine($Directory, $Name)
    $temp = [IO.Path]::Combine($Directory, [IO.Path]::GetRandomFileName())
    $handle = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
    try {
        try { $handle.Write($Bytes, 0, $Bytes.Length) }
        finally { $handle.Dispose() }
        # The two-argument overload fails when the destination exists on every supported runtime.
        [IO.File]::Move($temp, $target)
    } finally {
        if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
    }
}

# Resolve every output path from the script location, never from the archive or the current project.
Assert-MermaidLocalPath $plugin
if (![IO.File]::Exists([IO.Path]::Combine($plugin, 'MDHarbor.uplugin'))) {
    throw 'Run the installer in the original MDHarbor plugin layout.'
}
$destination = $plugin
foreach ($part in 'Resources','ThirdParty','mermaid') {
    $destination = [IO.Path]::Combine($destination, $part)
    Assert-MermaidLocalPath $destination
    if ([IO.File]::Exists($destination)) { throw "A file blocks the $part directory." }
}

# Preflight both installed files before asking for permission, accessing the cache or writing anything.
$pending = [Collections.Generic.List[string]]::new()
foreach ($spec in $entries.Values) {
    $file = [IO.Path]::Combine($destination, $spec.Name)
    Assert-MermaidLocalPath $file
    if ([IO.Directory]::Exists($file)) { throw "A directory blocks $($spec.Name)." }
    if (![IO.File]::Exists($file)) {
        $pending.Add($spec.Name)
        continue
    }
    $message = "Unexpected $($spec.Name). Preserve the existing copy and check its origin before retrying."
    Assert-MermaidFile $spec (Read-MermaidBytes $file $spec.Size $message)
}

$status = 'Verified'
$origin = 'Installed'
if ($ArchivePath -or $pending.Count) {
    if ($ArchivePath) {
        if ($ArchivePath -match '^(?:[\\/]{2}|[a-z]+://)' -or ($windowsHost -and $ArchivePath -match '^[a-z]:[^\\/]')) {
            throw 'Supply a local npm archive.'
        }
        $archiveFile = [IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath, $ArchivePath))
        Assert-MermaidLocalPath $archiveFile
        $origin = 'Archive'
    } elseif ($FromCache -or $AllowDownload -or $PromptForDownload) {
        $archiveFile = Find-MermaidArchive
        $origin = 'Cache'
    } else {
        throw "Preview runtime not installed. Supply -ArchivePath with mermaid-$version.tgz."
    }

    if ($archiveFile) {
        $bytes = Read-MermaidBytes $archiveFile $archiveSize "Expected the unmodified mermaid-$version.tgz archive."
    } else {
        # A missing cache entry is the only reason to offer the download. Never hide a failed integrity check.
        if (!$AllowDownload -and !$PromptForDownload) {
            throw "Mermaid $version was not found in the local cache. Supply -ArchivePath or rerun without -NoPause to approve a download."
        }
        $origin = 'Registry'
        if (!$PSCmdlet.ShouldProcess($packageUri.AbsoluteUri, 'Download the pinned Mermaid package')) {
            return [pscustomobject]@{ Version = $version; Status = 'Preview'; Files = 0; Source = $origin }
        }
        if ($PromptForDownload) { Confirm-MermaidDownload }
        Write-Host "Downloading Mermaid $version from registry.npmjs.org..."
        $bytes = Receive-MermaidArchive
    }

    $files = Read-MermaidArchive $bytes
    if ($pending.Count) {
        $status = 'Preview'
        if ($PSCmdlet.ShouldProcess('MDHarbor/Resources/ThirdParty/mermaid', "Install Mermaid $version")) {
            Assert-MermaidLocalPath $destination
            $null = [IO.Directory]::CreateDirectory($destination)
            # Install the notice first. The editor also rechecks the pair before loading the renderer.
            foreach ($name in $pending) { Write-MermaidFile $destination $name $files[$name] }
            $status = 'Installed'
        }
    }
}

[pscustomobject]@{ Version = $version; Status = $status; Files = $entries.Count; Source = $origin }
