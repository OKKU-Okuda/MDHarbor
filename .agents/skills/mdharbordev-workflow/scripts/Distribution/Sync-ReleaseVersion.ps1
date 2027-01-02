#Requires -Version 5.1
<#
 @file Sync-ReleaseVersion.ps1
.SYNOPSIS
    Check the local release metadata. Use -Apply to synchronize it.
.DESCRIPTION
    Change VersionName and Version in the plugin descriptor first. Supply the
    verified prebuilt editor's BuildId with -EditorBuild when it changes.
    Without -EditorBuild, all four guides must agree on the build ID.
#>
[CmdletBinding()]
param(
    [string] $RepositoryRoot = (Join-Path $PSScriptRoot '../../../../..'),
    [ValidatePattern('\A[a-zA-Z0-9._-]{1,128}\z')] [string] $EditorBuild,
    [switch] $Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot '../Tests/Distribution/Resolve-MDHarborReleasePath.ps1')
$root = Resolve-MDHarborReleasePath $RepositoryRoot
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$versionPattern = '[0-9]+\.[0-9]+\.[0-9]+'
$buildPattern = '[a-zA-Z0-9._-]{1,128}'
$releaseUrl = [regex]::Escape('https://github.com/OKKU-Okuda/MDHarbor/releases')

function Read-ReleaseText([string] $Path) {
    $text = $utf8.GetString([IO.File]::ReadAllBytes($Path))
    if ($text.Contains([string][char]0)) {
        throw 'Release metadata must be UTF-8 text.'
    }
    return $text
}

function Get-ReleaseDocument([string] $RelativePath) {
    $path = Resolve-MDHarborReleasePath (Join-Path $root $RelativePath) -Kind File
    return [pscustomobject]@{
        Name = $RelativePath
        Path = $path
        Original = Read-ReleaseText $path
        Updated = $null
        Values = [Collections.Generic.List[object]]::new()
    }
}

function Get-ReleaseScope($Document, [string] $Pattern, [string] $Label) {
    $matches = [regex]::Matches($Document.Original, $Pattern)
    if ($matches.Count -ne 1) {
        throw "Expected one $Label in $($Document.Name)."
    }
    return $matches[0]
}

function Get-GuideSection($Document, [string] $Heading) {
    $pattern = '(?ms)^## ' + [regex]::Escape($Heading) + '[ \t]*\r?\n.*?(?=^#{1,2} |\z)'
    return Get-ReleaseScope $Document $pattern $Heading
}

function Add-ReleaseValues($Document, $Scope, [string] $Pattern, [string] $Label) {
    $matches = [regex]::Matches($Scope.Value, $Pattern)
    if ($matches.Count -ne 1) {
        throw "Expected one $Label in $($Document.Name)."
    }

    foreach ($kind in 'version', 'build') {
        foreach ($value in $matches[0].Groups[$kind].Captures) {
            $Document.Values.Add([pscustomobject]@{
                Kind = $kind
                Text = $value.Value
                Index = $Scope.Index + $value.Index
            })
        }
    }
}

function Add-PackageLink($Document, $Scope, [string] $Package, [string] $Suffix) {
    $filename = [regex]::Escape($Package + '-') + "(?<version>$versionPattern)" + [regex]::Escape($Suffix)
    $pattern = '\[`' + $filename + '`\]\(' + $releaseUrl + "/download/v(?<version>$versionPattern)/" + $filename + '\)'
    Add-ReleaseValues $Document $Scope $pattern "$Package$Suffix release link"
}

function Add-ReleaseTableLink($Document, $Scope) {
    $pattern = "\[v(?<version>$versionPattern)" + ' [^\]\r\n]+\]\(' + $releaseUrl + "/tag/v(?<version>$versionPattern)\)"
    Add-ReleaseValues $Document $Scope $pattern 'release table link'
}

function Add-EditorBuildValue($Document, $Scope) {
    $pattern = '(?m)^(?=[^\r\n]*`BuildId`)(?=[^\r\n]*`Engine/Binaries/Win64/UnrealEditor\.modules`)' +
        '[^\r\n]*?(?:If it is `|確認します。`)(?<build>' + $buildPattern + ')`'
    Add-ReleaseValues $Document $Scope $pattern 'editor BuildId instruction'
}

function Write-ReleaseDocuments([object[]] $Documents) {
    $writes = [Collections.Generic.List[object]]::new()
    try {
        foreach ($document in $Documents) {
            [void](Resolve-MDHarborReleasePath $document.Path -Kind File)
            if ([IO.File]::GetAttributes($document.Path) -band [IO.FileAttributes]::ReadOnly) {
                throw "Release metadata is read-only in $($document.Name)."
            }

            # Stage each replacement next to the destination before touching any originals.
            $temporary = Join-Path ([IO.Path]::GetDirectoryName($document.Path)) ('.release-version-' + [guid]::NewGuid().ToString('N'))
            $file = [IO.File]::Open($temporary, [IO.FileMode]::CreateNew)
            $writes.Add([pscustomobject]@{ Document = $document; Temporary = $temporary; Backup = "$temporary.backup"; Replaced = $false })
            try {
                $bytes = $utf8.GetBytes($document.Updated)
                $file.Write($bytes, 0, $bytes.Length)
            } finally {
                $file.Dispose()
            }
        }

        foreach ($write in $writes) {
            $document = $write.Document
            [void](Resolve-MDHarborReleasePath $document.Path -Kind File)
            # UTF-8 is decoded without removing a BOM or normalizing characters.
            if (![string]::Equals((Read-ReleaseText $document.Path), $document.Original, [StringComparison]::Ordinal)) {
                throw "Release metadata changed during synchronization in $($document.Name)."
            }
            [IO.File]::Replace($write.Temporary, $document.Path, $write.Backup)
            $write.Replaced = $true
            if (![string]::Equals((Read-ReleaseText $write.Backup), $document.Original, [StringComparison]::Ordinal)) {
                throw "Release metadata changed during synchronization in $($document.Name)."
            }
        }
    } catch {
        foreach ($write in $writes) {
            $document = $write.Document
            if ($write.Replaced) {
                try {
                    [void](Resolve-MDHarborReleasePath $document.Path -Kind File)
                    if (![string]::Equals((Read-ReleaseText $document.Path), $document.Updated, [StringComparison]::Ordinal)) {
                        throw 'File changed after replacement.'
                    }
                    [IO.File]::Replace($write.Backup, $document.Path, [Management.Automation.Language.NullString]::Value)
                } catch {
                    Write-Warning "Restore $($document.Name) from the retained backup $([IO.Path]::GetFileName($write.Backup))."
                }
            } elseif ([IO.File]::Exists($write.Backup)) {
                Write-Warning "Review $($document.Name) and the retained backup $([IO.Path]::GetFileName($write.Backup))."
            }
        }
        throw
    } finally {
        foreach ($write in $writes) {
            [IO.File]::Delete($write.Temporary)
        }
    }

    foreach ($write in $writes) {
        [IO.File]::Delete($write.Backup)
    }
}

$descriptor = Get-ReleaseDocument 'Plugins/MDHarbor/MDHarbor.uplugin'
$metadata = $descriptor.Original.TrimStart([char]0xFEFF) | ConvertFrom-Json
if ('VersionName' -cnotin $metadata.PSObject.Properties.Name -or
    $metadata.VersionName -isnot [string] -or $metadata.VersionName -cnotmatch "\A$versionPattern\z" -or
    'Version' -cnotin $metadata.PSObject.Properties.Name -or
    ($metadata.Version -isnot [int] -and $metadata.Version -isnot [long]) -or
    $metadata.Version -lt 0 -or $metadata.Version -gt [int]::MaxValue) {
    throw 'Expected VersionName and a nonnegative integer Version in Plugins/MDHarbor/MDHarbor.uplugin.'
}
$version = $metadata.VersionName

$config = Get-ReleaseDocument 'Config/DefaultGame.ini'
$settings = Get-ReleaseScope $config '(?ms)^(?:\uFEFF)?\[/Script/EngineSettings\.GeneralProjectSettings\][ \t]*\r?\n.*?(?=^\[|\z)' 'project settings section'
if ([regex]::Matches($settings.Value, '(?im)^[ \t]*ProjectVersion[ \t]*=').Count -ne 1) {
    throw 'Expected one ProjectVersion in the project settings section.'
}
Add-ReleaseValues $config $settings "(?im)^[ \t]*ProjectVersion[ \t]*=[ \t]*(?<version>$versionPattern)[ \t]*\r?$" 'ProjectVersion'

$changelog = Get-ReleaseDocument 'Plugins/MDHarbor/CHANGELOG.md'
$title = Get-ReleaseScope $changelog '\A[^\r\n]*' 'changelog title'
Add-ReleaseValues $changelog $title "\A(?:\uFEFF)?# MDHarbor (?<version>$versionPattern)[ \t]*\z" 'current changelog title'

$documents = @($config, $changelog)
foreach ($language in @(
    @{ File = 'README.md'; Install = 'Install MDHarbor'; Prebuilt = 'Prebuilt plugin'; Source = 'Install from source';
        BinaryLabel = ' · prebuilt plugin'; SourceLabel = ' · editor plugin source'; BuildLabel = '[Bb]uild ID' }
    @{ File = 'README_ja.md'; Install = 'MDHarbor を導入する'; Prebuilt = 'ビルド済み版'; Source = 'ソース版を導入する';
        BinaryLabel = ' ビルド済み版'; SourceLabel = ' エディタ用プラグインのソース'; BuildLabel = 'ビルド ID' }
)) {
    $guide = Get-ReleaseDocument $language.File
    $install = Get-GuideSection $guide $language.Install
    Add-PackageLink $guide $install 'MDHarbor' '-UE5.9-Win64.zip'
    Add-PackageLink $guide $install 'MDHarbor' '-source.zip'
    Add-PackageLink $guide $install 'MDHarborSample' '-UE5.9-source.zip'
    Add-ReleaseTableLink $guide $install
    Add-EditorBuildValue $guide $install
    $tableBuild = '(?m)^\|[^|\r\n]*' + $language.BuildLabel + ' `(?<build>' + $buildPattern +
        ')`[^|\r\n]*\|[ \t]+\[`MDHarbor-' + $versionPattern + '-UE5\.9-Win64\.zip`\]'
    Add-ReleaseValues $guide $install $tableBuild 'prebuilt table build ID'

    $pluginGuide = Get-ReleaseDocument ('Plugins/MDHarbor/' + $language.File)
    $prebuilt = Get-GuideSection $pluginGuide $language.Prebuilt
    $source = Get-GuideSection $pluginGuide $language.Source
    $intro = Get-ReleaseScope $pluginGuide '(?ms)\A.*?(?=^## )' 'package overview'
    Add-PackageLink $pluginGuide $prebuilt 'MDHarbor' '-UE5.9-Win64.zip'
    Add-PackageLink $pluginGuide $source 'MDHarbor' '-source.zip'
    Add-ReleaseTableLink $pluginGuide $prebuilt
    Add-EditorBuildValue $pluginGuide $prebuilt
    $packageRow = "(?m)^\| (?<version>$versionPattern)"
    $binaryRow = $packageRow + [regex]::Escape($language.BinaryLabel) + ' \|[^|\r\n]+\| ' +
        $language.BuildLabel + ' `(?<build>' + $buildPattern + ')`'
    $sourceRow = $packageRow + [regex]::Escape($language.SourceLabel) + ' \|'
    Add-ReleaseValues $pluginGuide $intro $binaryRow 'prebuilt package row'
    Add-ReleaseValues $pluginGuide $intro $sourceRow 'source package row'
    $documents += $guide, $pluginGuide
}

if (!$PSBoundParameters.ContainsKey('EditorBuild')) {
    $buildIds = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($document in $documents) {
        foreach ($value in $document.Values) {
            if ($value.Kind -eq 'build') {
                [void]$buildIds.Add($value.Text)
                $EditorBuild = $value.Text
            }
        }
    }
    if ($buildIds.Count -ne 1) {
        throw 'The guide BuildIds disagree. Supply the verified value with -EditorBuild.'
    }
}

$changed = @(foreach ($document in $documents) {
    $document.Updated = $document.Original
    foreach ($value in ($document.Values | Sort-Object Index -Descending)) {
        $replacement = if ($value.Kind -eq 'version') { $version } else { $EditorBuild }
        $document.Updated = $document.Updated.Remove($value.Index, $value.Text.Length).Insert($value.Index, $replacement)
    }
    if (![string]::Equals($document.Updated, $document.Original, [StringComparison]::Ordinal)) {
        $document
    }
})

if ($changed.Count) {
    if (!$Apply) {
        throw "Release metadata differs in $($changed.Name -join ', '). Run Sync-ReleaseVersion.ps1 -Apply."
    }
    if (![string]::Equals((Read-ReleaseText $descriptor.Path), $descriptor.Original, [StringComparison]::Ordinal)) {
        throw 'The plugin descriptor changed during synchronization.'
    }
    Write-ReleaseDocuments $changed
}

[pscustomobject]@{
    passed = $true
    version = $version
    pluginVersion = [int]$metadata.Version
    editorBuild = $EditorBuild
    changed = @($changed | ForEach-Object { $_.Name })
}
