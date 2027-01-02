#Requires -Version 5.1
<#
 @file Test-ReadmeLinkChecks.ps1
.SYNOPSIS
    Exercise the offline README link verifier with a temporary checkout and ZIP.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression

$checker = Join-Path $PSScriptRoot 'Test-ReadmeLinks.ps1'
$temp = (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName.TrimEnd([IO.Path]::DirectorySeparatorChar)
$root = [IO.Path]::Combine($temp, 'mdharbor-readme-' + [Guid]::NewGuid().ToString('N'))
$repository = 'https://github.com/OKKU-Okuda/MDHarbor'
$utf8 = [Text.UTF8Encoding]::new($false)
$payloadPath = '.agents/skills/mdharbordev-workflow/scripts/Distribution/SamplePayload.txt'
$download = "$repository/releases/download/v1.2.3"
$tag = '[v1.2.3 release](' + "$repository/releases/tag/v1.2.3)"
$source = '[`MDHarbor-1.2.3-source.zip`](' + "$download/MDHarbor-1.2.3-source.zip)"
$win64 = '[`MDHarbor-1.2.3-UE5.9-Win64.zip`](' + "$download/MDHarbor-1.2.3-UE5.9-Win64.zip)"
$sample = '[`MDHarborSample-1.2.3-UE5.9-source.zip`](' + "$download/MDHarborSample-1.2.3-UE5.9-source.zip)"
$pluginReadme = ($tag, $source, $win64 -join "`n")
$readme = ($pluginReadme, $sample -join "`n") + "`n" + @'
[Heading](Docs/Guide%20with%20space.md#with-code-and-punctuation)
[Explicit anchor](<Docs/Guide with space.md#%E5%88%9D>)
[Repeated heading](<Docs/Guide with space.md#repeat-1>)
[Setext heading](<Docs/Guide with space.md#setext>)
[![Preview](Docs/Showcase/Clip.gif)](Docs/Showcase/Clip.mp4)
`[These examples are not links](Missing.md)`
<!-- [Hidden](Missing.md) -->
~~~markdown
[Fenced](Missing.md)
~~~
'@
$guide = @'
## With `code` and punctuation!

## Repeat

## Repeat

Setext
------
'@
$guide += "`n" + ('<a name="{0}"></a>' -f [char]0x521D)
$files = @{
    'README.md' = $readme
    'README_ja.md' = "$pluginReadme`n$sample"
    'Plugins/MDHarbor/README.md' = $pluginReadme
    'Plugins/MDHarbor/README_ja.md' = $pluginReadme
    'Plugins/MDHarbor/MDHarbor.uplugin' = '{"VersionName":"1.2.3"}'
    'Docs/Distribution.md' = '[Readme](../README.md)'
    'Docs/Distribution-ja.md' = '[Guide](<Guide with space.md>)'
    'Docs/Troubleshooting-ja.md' = '[Build](Troubleshooting/Build.md#target)'
    'Docs/Troubleshooting/Build.md' = "## Target`n[Back](../Troubleshooting-ja.md)"
    'Docs/Guide with space.md' = $guide
    'Docs/Unlisted.md' = '# Checkout only'
    'Docs/Showcase/README.md' = "<video src='Clip.mp4' poster='Clip.gif'></video>`n[Clip]($repository/raw/refs/heads/main/Docs/Showcase/Clip.mp4)"
    'Docs/Showcase/Clip.mp4' = 'video'
    'Docs/Showcase/Clip.gif' = 'image'
    $payloadPath = @('Docs/Distribution.md', 'Docs/Distribution-ja.md', 'Docs/Guide with space.md', 'Docs/Showcase/README.md',
        'Docs/Showcase/Clip.mp4', 'Docs/Showcase/Clip.gif', 'Docs/Troubleshooting-ja.md', 'Docs/Troubleshooting/Build.md') -join "`n"
}

function Write-ReadmeFixture([string] $Path, [string] $Contents) {
    $file = Join-Path $root $Path
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
    [IO.File]::WriteAllText($file, $Contents, $utf8)
}

function New-ReadmeFixtureArchive([string] $Name, [string] $ClipName = 'Docs/Showcase/Clip.mp4') {
    $path = Join-Path $root $Name
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    $stream = [IO.File]::Open($path, 'CreateNew')
    $zip = $null
    try {
        $zip = [IO.Compression.ZipArchive]::new($stream, 'Create', $true, $utf8)
        foreach ($file in $files.Keys) {
            if ($file -ceq 'Docs/Unlisted.md') { continue }
            $nameInZip = if ($file -ceq 'Docs/Showcase/Clip.mp4') { $ClipName } else { $file }
            $writer = [IO.StreamWriter]::new($zip.CreateEntry("MDHarborSample/$nameInZip").Open(), $utf8)
            try {
                $contents = if ($file -ceq 'README_ja.md') { '# Earlier release README' } else { $files[$file] }
                $writer.Write($contents)
            } finally { $writer.Dispose() }
        }
    } finally {
        if ($zip) { $zip.Dispose() }
        $stream.Dispose()
    }
    return $path
}

function Assert-ReadmeFixtureFailure([string] $Expected, [string] $Archive) {
    try {
        [void](& $checker -RepositoryRoot $root -SampleArchivePath $Archive)
    } catch {
        if ($_.Exception.Message -like "*$Expected*") { return }
        throw
    }
    throw "Link verifier accepted a fixture expected to fail: $Expected"
}

try {
    foreach ($file in $files.Keys) { Write-ReadmeFixture $file $files[$file] }
    $good = & $checker -RepositoryRoot $root
    if (!$good.passed -or $good.sampleArchive -or $good.documents -ne 9 -or $good.checkedLinks -lt 26) {
        throw 'The valid checkout fixture did not verify its documents and links.'
    }

    $topic = 'Docs/Troubleshooting/Build.md'
    Write-ReadmeFixture $topic '## Renamed'
    Assert-ReadmeFixtureFailure 'Missing Markdown anchor'
    Write-ReadmeFixture $topic "## Target`n[Missing](Missing.md)"
    Assert-ReadmeFixtureFailure 'Missing checkout link target'
    Write-ReadmeFixture $topic $files[$topic]

    $unlisted = @{ content = "$readme`n[Unlisted](Docs/Unlisted.md)"; error = 'absent from the reviewed sample payload' }
    $cases = @(
        @{ content = "$readme`n[Missing file](Docs/Missing.md)"; error = 'Missing checkout link target' }
        @{ content = $readme.Replace('Clip.gif', 'clip.gif'); error = 'incorrect case' }
        @{ content = $readme.Replace('#repeat-1', '#Repeat-1'); error = 'Missing Markdown anchor' }
        $unlisted
        @{ content = $readme.Replace("$download/MDHarbor-1.2.3-source.zip", "$download/MDHarbor-1.2.3-UE5.9-Win64.zip"); error = 'Release download label' }
        @{ content = $readme.Replace('[v1.2.3 release]', '[v1.2.2 release]'); error = 'Release tag or its label differs' }
        @{ content = $readme.Replace($sample, '`MDHarborSample-1.2.3-UE5.9-source.zip`'); error = 'Missing release download link' }
    )
    foreach ($case in $cases) {
        Write-ReadmeFixture 'README.md' $case.content
        Assert-ReadmeFixtureFailure $case.error
    }
    Write-ReadmeFixture 'README.md' $readme

    $archive = New-ReadmeFixtureArchive 'Packages/MDHarborSample-1.2.3-UE5.9-source.zip'
    $zipped = & $checker -RepositoryRoot $root -SampleArchivePath $archive
    if (!$zipped.passed -or !$zipped.sampleArchive -or $zipped.checkedLinks -le $good.checkedLinks) {
        throw 'The valid sample ZIP fixture did not verify its document contents.'
    }

    Write-ReadmeFixture 'README.md' $unlisted.content
    Assert-ReadmeFixtureFailure $unlisted.error $archive
    Assert-ReadmeFixtureFailure $unlisted.error
    Write-ReadmeFixture 'README.md' $readme

    $badArchive = New-ReadmeFixtureArchive 'incorrect-case.zip' 'Docs/Showcase/clip.mp4'
    Assert-ReadmeFixtureFailure 'Missing sample ZIP link target or incorrect case' $badArchive
    [pscustomobject]@{ passed = $true; cases = $cases.Count + 7 }
} finally {
    if ([IO.Directory]::Exists($root)) {
        $resolved = (Get-Item -LiteralPath $root).FullName
        if ($resolved -cne $root -or [IO.Path]::GetDirectoryName($resolved) -cne $temp -or
            [IO.Path]::GetFileName($resolved) -cnotmatch '^mdharbor-readme-[a-f0-9]{32}$') {
            throw 'The temporary fixture path changed.'
        }
        [IO.Directory]::Delete($resolved, $true)
    }
}
