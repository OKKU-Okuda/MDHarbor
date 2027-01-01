#Requires -Version 5.1
<#
.SYNOPSIS
    Build the Win64 UE 5.9 editor plugin from the checked source ZIP, offline.
.DESCRIPTION
    UAT runs only against a fresh extraction. Keep the work directory for build diagnostics.
    No tag, upload or GitHub operation is performed.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)][ValidateNotNullOrEmpty()][string] $ArchivePath,
    [Parameter(Mandatory)][string] $OutputDirectory,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z]:[\\/]MDHarborBuild[\\/]?$')][string] $BuildRoot,
    [string] $EngineRoot
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot '../Tests/Distribution/Resolve-MDHarborReleasePath.ps1')
$inputFile = Resolve-MDHarborReleasePath $ArchivePath -Kind File
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../..'))
$descriptor = Join-Path $root 'Plugins/MDHarbor/MDHarbor.uplugin'
$meta = Get-Content -LiteralPath $descriptor -Raw -Encoding UTF8 | ConvertFrom-Json
if ($meta.VersionName -cnotmatch '^\d+\.\d+\.\d+$') { throw 'Invalid version.' }
$check = Join-Path $PSScriptRoot '../Tests/Distribution/Test-SourceArchive.ps1'
$plan = & (Join-Path $PSScriptRoot '../Start-Skyloom.ps1') -Mode Build -SkipBuild -EngineRoot $EngineRoot
$uat = Join-Path (Split-Path -Parent $plan.Builder) 'RunUAT.bat'
$engine = [IO.Path]::GetFullPath((Join-Path (Split-Path -Parent $plan.Builder) '../..'))
$editor = Get-Content -LiteralPath (Join-Path $engine 'Binaries/Win64/UnrealEditor.modules') -Raw -Encoding UTF8 | ConvertFrom-Json
if (!$editor.BuildId -or !(Test-Path -LiteralPath $uat -PathType Leaf)) { throw 'Expected an installed editor and RunUAT.' }
$output = Resolve-MDHarborReleasePath $OutputDirectory -AllowNewDirectory
$packages = [IO.Path]::Combine($root, 'Packages')
if (!(($output.TrimEnd('\') + '\').StartsWith($packages + '\', [StringComparison]::OrdinalIgnoreCase))) {
    throw 'Choose the ignored Packages directory or a subdirectory.'
}
$name = "MDHarbor-$($meta.VersionName)-UE5.9-Win64.zip"
$target = Join-Path $output $name
if ((Test-Path -LiteralPath $target) -or (Test-Path -LiteralPath "$target.sha256")) { throw 'An output already exists.' }
# Development DLLs embed __FILE__ paths. Use a short, neutral build directory outside the checkout.
$staging = [IO.Path]::GetFullPath($BuildRoot)
if ([IO.DriveInfo]::new([IO.Path]::GetPathRoot($staging)).DriveType -ne 'Fixed' -or
    ((Test-Path -LiteralPath $staging) -and ([IO.File]::GetAttributes($staging) -band [IO.FileAttributes]::ReparsePoint))) {
    throw 'Choose a fixed local drive and a plain MDHarborBuild directory.'
}
$work = Join-Path $staging ('uat-' + [guid]::NewGuid().ToString('N').Substring(0, 12))
if (Test-Path -LiteralPath $work) { throw 'Unexpected staging directory.' }
$stage = Join-Path $work 'Source'
$build = Join-Path $work 'Build'
$source = Join-Path $stage 'MDHarbor'
# Engine discovery can take time. Recheck the same absolute path immediately before opening it.
$file = [IO.File]::OpenRead((Resolve-MDHarborReleasePath $inputFile -Kind File))
try {
    $report = & $check -ArchivePath $inputFile -CompareWithSource
    if (!$report.passed -or !$report.sourceCompared) { throw 'Source verification failed.' }
    if (!$PSCmdlet.ShouldProcess($target, 'Build and package the Win64 editor plugin')) { return }
    [void][IO.Directory]::CreateDirectory($output)
    [IO.Compression.ZipFile]::ExtractToDirectory($inputFile, $stage)
} finally { $file.Dispose() }

& $uat BuildPlugin "-Plugin=$source\MDHarbor.uplugin" "-Package=$build" -NoTargetPlatforms -NoP4 -UTF8Output | Out-Host
if ($LASTEXITCODE) { throw "BuildPlugin failed ($LASTEXITCODE)." }
$built = Get-Content -LiteralPath (Join-Path $build 'MDHarbor.uplugin') -Raw -Encoding UTF8 | ConvertFrom-Json
if (!$built.Installed -or $built.EngineVersion -cne '5.9.0' -or $built.VersionName -cne $meta.VersionName) {
    throw 'UAT generated an unexpected plugin descriptor.'
}
$modules = Get-Content -LiteralPath (Join-Path $build 'Binaries/Win64/UnrealEditor.modules') -Raw -Encoding UTF8 | ConvertFrom-Json
if ($modules.BuildId -cne $editor.BuildId) { throw 'Editor build mismatch.' }
$paths = @('MDHarbor.uplugin', 'Binaries/Win64/UnrealEditor.modules')
foreach ($item in $meta.Modules) {
    $dll = "UnrealEditor-$($item.Name).dll"
    if ($modules.Modules.($item.Name) -cne $dll) { throw 'Missing editor module.' }
    # Check byte strings and UTF-16 strings in either alignment. Do not print a matching path.
    $bytes = [IO.File]::ReadAllBytes((Join-Path $build "Binaries/Win64/$dll"))
    foreach ($text in [Text.Encoding]::ASCII.GetString($bytes), [Text.Encoding]::Unicode.GetString($bytes),
        [Text.Encoding]::Unicode.GetString($bytes, 1, $bytes.Length - 1)) {
        if ($text -match '(?i)[a-z]:[\\/](?:Users|Project|Documents and Settings)[\\/]|[\\/]\.local[\\/]' -or
            $text.IndexOf($root, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
            throw "Private build path in $dll. Check the UE installation and compiler paths."
        }
    }
    $paths += "Binaries/Win64/$dll"
}
if (@($modules.Modules.PSObject.Properties).Count -ne $meta.Modules.Count) { throw 'Unexpected editor modules.' }
# Only reviewed source payload and declared binaries. Never collect UAT scratch files or symbols.
foreach ($entry in Get-ChildItem -LiteralPath $source -Force -Recurse -File) {
    $relative = $entry.FullName.Substring($source.Length + 1).Replace('\','/')
    if ($relative -cin 'MDHarbor.uplugin','.gitignore','.gitattributes') { continue }
    $copy = Join-Path $build $relative
    if (!(Test-Path -LiteralPath $copy -PathType Leaf) -or
        (Get-FileHash -LiteralPath $copy).Hash -cne (Get-FileHash -LiteralPath $entry.FullName).Hash) {
        throw "Missing or altered UAT payload: $relative"
    }
    $paths += $relative
}
$pending = Join-Path $output ('.win64-' + [guid]::NewGuid().ToString('N') + '.zip')
$zip = [IO.Compression.ZipFile]::Open($pending, 'Create')
try {
    foreach ($relative in $paths) {
        $path = Join-Path $build $relative
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $path, "MDHarbor/$relative")
    }
} finally { $zip.Dispose() }
$zip = [IO.Compression.ZipFile]::OpenRead($pending)
try {
    if ($zip.Entries.Count -ne $paths.Count) { throw 'Incomplete archive.' }
    foreach ($relative in $paths) {
        $stream = $zip.GetEntry("MDHarbor/$relative").Open()
        try { $actual = (Get-FileHash -InputStream $stream).Hash } finally { $stream.Dispose() }
        if ($actual -cne (Get-FileHash -LiteralPath (Join-Path $build $relative)).Hash) { throw 'Archive verification failed.' }
    }
} finally { $zip.Dispose() }
$digest = (Get-FileHash -LiteralPath $pending).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$pending.sha256", "$digest  $name`n", [Text.UTF8Encoding]::new($false))
[IO.File]::Move($pending, $target)
[IO.File]::Move("$pending.sha256", "$target.sha256")
[pscustomobject]@{
    archive = $target
    checksum = "$target.sha256"
    sha256 = $digest
    editorBuild = $modules.BuildId
    files = $paths.Count
    sourceSha256 = $report.sha256
    verified = $true
}
