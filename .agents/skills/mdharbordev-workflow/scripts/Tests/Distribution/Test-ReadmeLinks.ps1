#Requires -Version 5.1
<#
 @file Test-ReadmeLinks.ps1
.SYNOPSIS
    Verify public README and distribution links offline.
.DESCRIPTION
    Check the inline Markdown links and HTML media used by the public landing pages.
    Ordinary external links are not requested. MDHarbor release and raw URLs are checked locally.
.PARAMETER SampleArchivePath
    Also read the sample ZIP without extracting it. When omitted, use the current ZIP under
    Packages if available. The checkout always uses the reviewed payload list and standard files.
.PARAMETER DevelopmentDocuments
    Return verified local links for development rules outside the sample ZIP.
#>
[CmdletBinding(DefaultParameterSetName='Distribution')]
param(
    [string] $RepositoryRoot,
    [Parameter(ParameterSetName='Distribution')] [string] $SampleArchivePath,
    [Parameter(Mandatory,ParameterSetName='Development')] [string[]] $DevelopmentDocuments
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Resolve-MDHarborReleasePath.ps1')

if (!$RepositoryRoot) { $RepositoryRoot = Join-Path $PSScriptRoot '../../../../../..' }
$root = Resolve-MDHarborReleasePath $RepositoryRoot
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$publicRepository = 'https://github.com/OKKU-Okuda/MDHarbor'
$repositoryPattern = [regex]::Escape($publicRepository)
$plugin = 'Plugins/MDHarbor/'
$payloadPath = '.agents/skills/mdharbordev-workflow/scripts/Distribution/SamplePayload.txt'
$pathTypes = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
$archiveEntries = [Collections.Generic.Dictionary[string,object]]::new([StringComparer]::Ordinal)
$archiveDirectories = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$anchorsByDocument = @{}

function Get-ReadmePathType([string] $Path) {
    if (!$Path) { return 'Directory' }
    if ($pathTypes.ContainsKey($Path)) { return $pathTypes[$Path] }

    $parent = Split-Path -Parent $Path
    if ((Get-ReadmePathType ($parent -replace '\\', '/')) -cne 'Directory') { return 'Missing' }
    $name = Split-Path -Leaf $Path
    $directory = [IO.Path]::Combine($root, $parent)
    $type = 'Missing'
    foreach ($entry in [IO.Directory]::EnumerateFileSystemEntries($directory)) {
        if ([IO.Path]::GetFileName($entry) -cne $name) { continue }
        $attributes = [IO.File]::GetAttributes($entry)
        if ($attributes -band [IO.FileAttributes]::ReparsePoint) { break }
        $type = if ($attributes -band [IO.FileAttributes]::Directory) { 'Directory' } else { 'File' }
        break
    }

    $pathTypes.Add($Path, $type)
    return $type
}

function Read-ReadmeDocument([string] $Path, [bool] $InArchive) {
    if ($InArchive) {
        if (!$archiveEntries.ContainsKey($Path)) { throw "Missing document in sample ZIP: $Path" }
        $reader = [IO.StreamReader]::new($archiveEntries[$Path].Open(), $utf8)
        try { return $reader.ReadToEnd() } finally { $reader.Dispose() }
    }

    if ((Get-ReadmePathType $Path) -cne 'File') { throw "Missing document or incorrect path case: $Path" }
    return [IO.File]::ReadAllText([IO.Path]::Combine($root, $Path), $utf8)
}

function Get-ReadmeLines([string] $Contents) {
    # Keep line numbers after removing comments and fenced examples.
    $visible = [regex]::Replace($Contents, '(?s)<!--.*?-->', { param($match) $match.Value -replace '[^\r\n]', ' ' })
    $fence = ''
    foreach ($line in ($visible -split '\r?\n')) {
        if ($fence) {
            if ($line -match ('^ {0,3}' + [regex]::Escape($fence) + [regex]::Escape($fence.Substring(0, 1)) + '*\s*$')) {
                $fence = ''
            }
            ''
        } elseif ($line -match '^ {0,3}(?<fence>`{3,}|~{3,})') {
            $fence = $Matches.fence
            ''
        } else {
            $line
        }
    }
}

function Get-ReadmeAnchors([string] $Path, [bool] $InArchive) {
    $key = "$InArchive/$Path"
    if (!$anchorsByDocument.ContainsKey($key)) {
        $anchors = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $headings = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $previous = ''
        foreach ($line in (Get-ReadmeLines (Read-ReadmeDocument $Path $InArchive))) {
            $visible = $line -creplace '(`+)(?:(?!\1).)*?\1', ''
            foreach ($anchor in [regex]::Matches($visible, '(?i)<[a-z][\w-]*\b[^>]*?\s(?:id|name)\s*=\s*(["''])(?<id>[^"'']+)\1')) {
                [void]$anchors.Add([Net.WebUtility]::HtmlDecode($anchor.Groups['id'].Value))
            }

            $heading = ''
            if ($line -match '^ {0,3}#{1,6}\s+(?<text>.+?)\s*#*\s*$') {
                $heading = $Matches.text
            } elseif ($previous -match '^ {0,3}\S' -and $line -match '^ {0,3}(?:=+|-+)\s*$') {
                $heading = $previous.Trim()
            }
            $previous = $line
            if (!$heading) { continue }

            $text = $heading -replace '\[([^\]]+)\]\([^)]*\)', '$1' -replace '<[^>]+>', ''
            $text = [Net.WebUtility]::HtmlDecode($text).ToLowerInvariant()
            $slug = $text -replace '[^\p{L}\p{M}\p{Nd}_ -]', '' -replace ' ', '-'
            $anchorName = $slug
            $suffix = 1
            while (!$headings.Add($anchorName)) {
                $anchorName = "$slug-$suffix"
                $suffix++
            }
            [void]$anchors.Add($anchorName)
        }
        $anchorsByDocument[$key] = $anchors
    }

    return ,$anchorsByDocument[$key]
}

function Get-ReadmeLinks([string] $Line) {
    # Mask code examples while keeping the offsets and the labels of real links.
    $visible = [regex]::Replace($Line, '(`+)(?:(?!\1).)*?\1', { param($match) ' ' * $match.Length })
    # Look ahead at both brackets in a linked image so the image and its hyperlink are checked.
    $markdown = '(?<!\\)(?=\[(?<label>(?:\\.|[^\[\]\\]|\[[^\[\]]*\])*)\]\([ \t]*(?<url><[^>]+>|(?:\\[()]|[^\s()\\]|\([^()]*\))+)(?:[ \t]+(?:"[^"]*"|''[^'']*''))?[ \t]*\))'
    foreach ($match in [regex]::Matches($Line, $markdown)) {
        if ($visible[$match.Index] -eq '[') {
            [pscustomobject]@{ destination = $match.Groups['url'].Value.Trim('<', '>'); label = $match.Groups['label'].Value }
        }
    }

    foreach ($tag in [regex]::Matches($visible, '(?i)<(?:a|img|video|source)\b[^>]*>')) {
        foreach ($attribute in [regex]::Matches($tag.Value, '(?i)\s(?:href|src|poster)\s*=\s*(?:"(?<url>[^"]+)"|''(?<url>[^'']+)''|(?<url>[^\s>]+))')) {
            [pscustomobject]@{ destination = [Net.WebUtility]::HtmlDecode($attribute.Groups['url'].Value); label = '' }
        }
    }
}

function Resolve-ReadmeTarget([string] $Document, [string] $Path, [string] $Location) {
    if (!$Path) { return $Document }
    if ($Path -match '[\x00-\x1f\\:]') { throw "Invalid local link at ${Location}: $Path" }

    $parts = [Collections.Generic.List[string]]::new()
    if (!$Path.StartsWith('/') -and $Document.Contains('/')) {
        $parts.AddRange($Document.Substring(0, $Document.LastIndexOf('/')).Split('/'))
    }
    foreach ($part in $Path.Split('/')) {
        if (!$part -or $part -ceq '.') { continue }
        if ($part -ceq '..') {
            if (!$parts.Count) { throw "Local link leaves the checkout at ${Location}: $Path" }
            $parts.RemoveAt($parts.Count - 1)
        } else {
            $parts.Add($part)
        }
    }

    return ($parts -join '/')
}

function Assert-ReadmeTarget([string] $Destination, [string] $Document, [string] $Location, [bool] $InArchive) {
    $parts = $Destination.Split('#', 2)
    $urlPath = $parts[0].Split('?', 2)[0] -replace '\\([()])', '$1'
    $target = Resolve-ReadmeTarget $Document ([Uri]::UnescapeDataString($urlPath)) $Location

    if ($InArchive) {
        if (!$archiveEntries.ContainsKey($target) -and !$archiveDirectories.Contains($target)) {
            throw "Missing sample ZIP link target or incorrect case at ${Location}: $target"
        }
    } else {
        if ((Get-ReadmePathType $target) -ceq 'Missing') {
            throw "Missing checkout link target or incorrect case at ${Location}: $target"
        }
        if (!$DevelopmentDocuments -and !$target.StartsWith($plugin, [StringComparison]::Ordinal) -and
            !$sampleFiles.Contains($target) -and !$sampleDirectories.Contains($target)) {
            throw "Link target is absent from the reviewed sample payload at ${Location}: $target"
        }
    }

    if ($parts.Length -eq 2 -and $parts[1] -and $target.EndsWith('.md', [StringComparison]::OrdinalIgnoreCase)) {
        $anchor = [Uri]::UnescapeDataString($parts[1])
        if (!(Get-ReadmeAnchors $target $InArchive).Contains($anchor)) {
            throw "Missing Markdown anchor at ${Location}: $target#$anchor"
        }
    }

    if ($DevelopmentDocuments) { [pscustomobject]@{ document = $Document; target = $target } }
}

function Test-ReadmeDocument([string] $Document, [bool] $InArchive) {
    $expectedDownloads = if (!$InArchive) { $readmeDownloads[$Document] }
    $downloads = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $hasReleaseTag = $false
    $lineNumber = 0
    $checked = 0

    foreach ($line in (Get-ReadmeLines (Read-ReadmeDocument $Document $InArchive))) {
        $lineNumber++
        $location = "${Document}:$lineNumber"
        if ($InArchive) { $location = "sample ZIP $location" }
        foreach ($link in (Get-ReadmeLinks $line)) {
            $destination = $link.destination
            $label = $link.label.Trim([char]96)
            if ($destination -match "^$repositoryPattern/releases/download(?:/|$)" -or $label -match '^MDHarbor(?:Sample)?-.+\.zip$') {
                if ($packageNames -cnotcontains $label -or $destination -cne "$publicRepository/releases/download/$tag/$label") {
                    throw "Release download label, tag or filename differs at ${location}: $label"
                }
                [void]$downloads.Add($label)
            } elseif ($destination -match "^$repositoryPattern/releases/tag(?:/|$)") {
                $tags = @([regex]::Matches($label, '(?<![\w.])v[0-9]+\.[0-9]+\.[0-9]+(?![\w.])'))
                if ($destination -cne "$publicRepository/releases/tag/$tag" -or $tags.Count -ne 1 -or $tags[0].Value -cne $tag) {
                    throw "Release tag or its label differs at ${location}: $label"
                }
                $hasReleaseTag = $true
            } elseif ($destination -match "^$repositoryPattern/raw/(?:refs/heads/)?[^/]+/(?<file>.+)$") {
                Assert-ReadmeTarget ('/' + $Matches.file) $Document $location $InArchive
            } elseif ($destination -notmatch '^(?:[a-z][a-z0-9+.-]*:|//)') {
                Assert-ReadmeTarget $destination $Document $location $InArchive
            } else {
                continue
            }
            $checked++
        }
    }

    if ($expectedDownloads) {
        foreach ($name in $expectedDownloads) {
            if (!$downloads.Contains($name)) { throw "Missing release download link in ${Document}: $name" }
        }
        if (!$hasReleaseTag) { throw "Missing release tag link in ${Document}: $tag" }
    }

    return $checked
}

if ($DevelopmentDocuments) {
    foreach ($document in $DevelopmentDocuments) {
        if ($document -cnotmatch '^(?:[\w.-]+/)*[\w.-]+\.md$' -or $document.Split('/') -contains '..') {
            throw "Invalid development document path: $document"
        }
        $number = 0
        foreach ($line in (Get-ReadmeLines (Read-ReadmeDocument $document $false))) {
            $number++
            foreach ($link in (Get-ReadmeLinks $line)) {
                if ($link.destination -notmatch '^(?:[a-z][a-z0-9+.-]*:|//)') {
                    Assert-ReadmeTarget $link.destination $document "${document}:$number" $false
                }
            }
        }
    }
    return
}

$version = (Read-ReadmeDocument "${plugin}MDHarbor.uplugin" $false | ConvertFrom-Json).VersionName
if ($version -cnotmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Invalid MDHarbor VersionName.' }
$tag = "v$version"
$sampleName = "MDHarborSample-$version-UE5.9-source.zip"
$pluginPackages = @("MDHarbor-$version-source.zip", "MDHarbor-$version-UE5.9-Win64.zip")
$packageNames = $pluginPackages + $sampleName
$readmeDownloads = @{
    'README.md' = $packageNames
    'README_ja.md' = $packageNames
    'Plugins/MDHarbor/README.md' = $pluginPackages
    'Plugins/MDHarbor/README_ja.md' = $pluginPackages
}
$documents = @($readmeDownloads.Keys | Sort-Object) + @('Docs/Showcase/README.md', 'Docs/Distribution.md', 'Docs/Distribution-ja.md')
if ((Get-ReadmePathType 'Docs') -ceq 'Directory') {
    $documents += @(Get-ChildItem -LiteralPath (Join-Path $root 'Docs') -Filter 'Distribution*.md' -File |
        ForEach-Object { 'Docs/' + $_.Name } | Where-Object { $_ -cnotin $documents } | Sort-Object)
}

if (!$SampleArchivePath -and (Get-ReadmePathType "Packages/$sampleName") -ceq 'File') {
    $SampleArchivePath = Join-Path $root "Packages/$sampleName"
}
$usingArchive = [bool]$SampleArchivePath
$sampleFiles = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$sampleDirectories = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$checked = 0

# Apply the checkout's payload policy even when an older ZIP is available.
$standardFiles = @('README.md', 'README_ja.md', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'PROJECT_OVERVIEW.md',
    'MDHarborSample.uproject', 'MDHarborSample.png', $payloadPath,
    '.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat', '.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1')
[void]$sampleDirectories.Add($plugin.TrimEnd('/'))
[void]$sampleDirectories.Add('')
$reviewedFiles = (Read-ReadmeDocument $payloadPath $false) -split '\r?\n'
foreach ($path in ($standardFiles + $reviewedFiles)) {
    if (!$path -or $path.StartsWith('#')) { continue }
    [void]$sampleFiles.Add($path)
    $directory = $path -replace '/[^/]+$', ''
    while ($directory -cne $path) {
        [void]$sampleDirectories.Add($directory)
        $path = $directory
        $directory = $path -replace '/[^/]+$', ''
    }
}

# Check every published troubleshooting page, including links between topics inside the ZIP.
$documents += @($sampleFiles | Where-Object { $_ -cmatch '^Docs/Troubleshooting(?:-ja|/[^/]+)\.md$' } | Sort-Object)
foreach ($document in $documents) {
    if (!$document.StartsWith($plugin, [StringComparison]::Ordinal) -and !$sampleFiles.Contains($document)) {
        throw "Document is absent from the reviewed sample payload: $document"
    }
    $checked += Test-ReadmeDocument $document $false
}

if ($usingArchive) {
    Add-Type -AssemblyName System.IO.Compression
    $sampleFile = [IO.File]::OpenRead((Resolve-MDHarborReleasePath $SampleArchivePath -Kind File))
    $archive = $null
    try {
        $archive = [IO.Compression.ZipArchive]::new($sampleFile, 'Read', $true, $utf8)
        [void]$archiveDirectories.Add('')
        $prefix = 'MDHarborSample/'
        foreach ($entry in $archive.Entries) {
            if (!$entry.FullName.StartsWith($prefix, [StringComparison]::Ordinal) -or !$entry.Name) { continue }
            $path = $entry.FullName.Substring($prefix.Length)
            if ($archiveEntries.ContainsKey($path)) { throw "Duplicate sample ZIP path: $path" }
            $archiveEntries.Add($path, $entry)

            $directory = $path -replace '/[^/]+$', ''
            while ($directory -cne $path -and $archiveDirectories.Add($directory)) {
                $path = $directory
                $directory = $path -replace '/[^/]+$', ''
            }
        }
        foreach ($document in $documents) {
            $checked += Test-ReadmeDocument $document $true
        }
    } finally {
        if ($archive) { $archive.Dispose() }
        $sampleFile.Dispose()
    }
}

[pscustomobject]@{ passed = $true; documents = $documents.Count; checkedLinks = $checked; version = $version; sampleArchive = $usingArchive }
