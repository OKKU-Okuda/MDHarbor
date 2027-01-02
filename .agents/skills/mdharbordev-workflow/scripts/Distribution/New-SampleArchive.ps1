#Requires -Version 5.1
<#
 @file New-SampleArchive.ps1
.SYNOPSIS
    Package the standalone Skyloom Relay project from a reviewed local commit.
.DESCRIPTION
    Run in the trusted sample repository after building the separate source ZIP.
    Use only selected, committed project files and the verified plugin payload.
    No editor, network, Git remote, tag or release service is needed. Existing
    outputs are never replaced. The sample ZIP includes no Git object metadata.
.PARAMETER ArchivePath
    Source ZIP produced by .agents/skills/mdharbordev-workflow/scripts/Distribution/New-SourceArchive.ps1.
.PARAMETER OutputDirectory
    A local directory outside the project or in the ignored Packages folder.
.EXAMPLE
    $release = & ./.agents/skills/mdharbordev-workflow/scripts/Distribution/New-SourceArchive.ps1 -OutputDirectory ./Packages
    ./.agents/skills/mdharbordev-workflow/scripts/Distribution/New-SampleArchive.ps1 -ArchivePath $release.archive -OutputDirectory ./Packages
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string] $ArchivePath,
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string] $OutputDirectory
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$git = (Get-Command git -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$project = 'MDHarborSample'
$prefix = $project + '/'
$mapName = 'Skyloom/Maps/L_SkyloomRelay'
$separator = [IO.Path]::DirectorySeparatorChar
$comparison = [StringComparison]::OrdinalIgnoreCase

. (Join-Path $PSScriptRoot '../Tests/Distribution/Resolve-MDHarborReleasePath.ps1')

<#
 @brief Bind the release to an unmodified checkout, including staged and untracked project files.
#>
function Get-CleanCommit {
    $status = @(& $git @gitArgs status --porcelain=v1 --untracked-files=normal -- .)
    if ($LASTEXITCODE -or $status.Count) { throw 'Review and commit the sample before packaging it.' }
    $id = & $git @gitArgs rev-parse --verify HEAD
    if ($LASTEXITCODE -or $id -cnotmatch '^(?:[a-f0-9]{40}|[a-f0-9]{64})$') { throw 'A committed sample is required.' }
    return $id
}

<#
 @brief The public sample is a small set of game and document roots, never a checkout mirror.
#>
function Test-ProjectPath([string] $Name) {
    if ($Name -cin $required -or $Name -cin $optional) { return $true }
    if ($Name -match '(?:^|/)(?:\.|__External|Binaries/|Saved/|Intermediate/|DerivedDataCache/|node_modules/)' -or
        $Name -match '(?:^|/)(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:[./]|$)|[. ](?:/|$)') { return $false }
    if ($Name -cmatch '^Source/MDHarborSample(?:Editor|Tests)?/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.(?:h|cpp)$') { return $true }
    if ($Name -cmatch '^Content/Skyloom/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.uasset$') { return $true }
    if ($Name -cmatch '^MDHarborDocs/(?:Workshop|Skyloom|SkyloomEngineering)/(?:Sheets/[\p{L}\p{N}_][\p{L}\p{N}_. -]*\.md|Attachments/(?:[\p{L}\p{N}_][\p{L}\p{N}_. -]*\.png|Counter\.(?:ja|en)\.mp4))$') { return $true }
    if ($Name -ceq 'Docs/Showcase/MDHarbor-agent.en.mp4' -or $Name -cmatch '^Docs/Showcase/MDHarbor\.(?:en|ja)\.(?:mp4|gif)$') { return $true }
    return $Name -cmatch '^Docs/(?:[\p{L}\p{N}_-]+/)*[\p{L}\p{N}_][\p{L}\p{N}_. -]*\.(?:md|png)$'
}

<#
 @brief Select regular blobs from one commit. No submodules, symlinks or LFS downloads.
#>
function Get-ProjectPlan([string] $Commit) {
    # Keep unrelated design notes and new Content Browser assets out until explicitly reviewed.
    $payload = @(& $git @gitArgs cat-file blob ("${Commit}:" + $payloadFile))
    if ($LASTEXITCODE -or !$payload.Count) { throw 'A committed sample payload list is required.' }
    $reviewed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($item in $payload) {
        if ($item -cnotmatch '^(?:Content/Skyloom/|MDHarborDocs/(?:Skyloom|SkyloomEngineering|Workshop)/|Docs/)' -or
            !(Test-ProjectPath $item) -or !$reviewed.Add($item)) {
            throw 'Review the sample payload list for invalid or duplicate entries.'
        }
    }
    $rows = @(& $git @gitArgs ls-tree -rl --full-tree $Commit)
    if ($LASTEXITCODE -or !$rows.Count) { throw 'Cannot enumerate the sample commit.' }
    $plan = [ordered]@{}
    $total = 0L
    foreach ($line in $rows) {
        if ($line -cnotmatch '^100(?:644|755) blob ([a-f0-9]+) +([0-9]+)\t(.+)$') { throw 'Only regular tracked files are supported.' }
        $id, $size, $name = $Matches[1], [long]$Matches[2], $Matches[3]
        if (!(Test-ProjectPath $name)) { continue }
        if ($name -cmatch '^(?:Content/Skyloom/|MDHarborDocs/(?:Skyloom|SkyloomEngineering|Workshop)/|Docs/)' -and !$reviewed.Contains($name)) {
            continue
        }
        if ($plan.Contains($name)) { throw 'A case-insensitive path collision was found.' }
        $total += $size
        if ($size -gt 128MB -or $total -gt 512MB) { throw 'Review the sample asset size before packaging.' }
        $plan[$name] = [pscustomobject]@{ id = $id; size = $size }
    }
    foreach ($name in ($required + $payload)) {
        if ($name -cnotin $plan.Keys) { throw "Required sample file missing: $name" }
    }
    foreach ($pattern in '/BP_[^/]+\.uasset$', '/WBP_[^/]+\.uasset$', '/DA_RelayTuning\.uasset$',
            '^MDHarborDocs/SkyloomEngineering/Sheets/.+\.md$', '^MDHarborDocs/Skyloom/Sheets/.+\.md$', '^MDHarborDocs/Workshop/Sheets/.+\.md$') {
        if (!@($plan.Keys -cmatch $pattern).Count) { throw "Missing a required sample file type: $pattern" }
    }
    return $plan
}

<#
 @brief Read exactly one object through git cat-file without PowerShell text transcoding.
 @details Send only object IDs, never paths. No smudge filters or working-tree data are used.
#>
function Read-ProjectBlob([Diagnostics.Process] $Process, $Blob) {
    $query = [Text.Encoding]::ASCII.GetBytes($Blob.id + [char]10)
    $request = $Process.StandardInput.BaseStream
    $request.Write($query, 0, $query.Length)
    $request.Flush()
    $response = $Process.StandardOutput.BaseStream
    $expected = $Blob.id + ' blob ' + $Blob.size + [char]10
    foreach ($code in [Text.Encoding]::ASCII.GetBytes($expected)) {
        if ($response.ReadByte() -ne $code) { throw 'Git did not return the selected object.' }
    }
    $buffer = [byte[]]::new($Blob.size)
    $offset = 0
    while ($offset -lt $buffer.Length) {
        $count = $response.Read($buffer, $offset, $buffer.Length - $offset)
        if (!$count) { throw 'Truncated Git object.' }
        $offset += $count
    }
    if ($response.ReadByte() -ne 10) { throw 'Incorrect Git object size.' }
    return ,$buffer
}

<#
 @brief Check for accidental machine-specific data. Never echo matching values.
#>
function Assert-PortableText([string] $Text) {
    if (($Text.Contains('@') -and $Text -match '(?i)\b[\w.+%-]{1,64}@[\w.-]{1,252}\.[a-z]{2,32}\b') -or
        $Text -match '(?i)\b[a-z]:[\\/]+(?:Users|Project|Documents and Settings)[\\/]+|/(?:Users|home)/[^\s/]+/' -or
        $Text -match '(?im)^\s*(?:SecurityToken|AccessToken|AuthToken|ApiKey|Password|PrivateKey|ClientSecret)\s*=\s*\S' -or
        $Text -match '(?i)-----BEGIN [A-Z ]*PRIVATE KEY-----|\b(?:gh[porsu]_[a-z0-9]{28,}|github_pat_[a-z0-9_]{44,}|AKIA[A-Z0-9]{16}|sk-(?:proj-)?[a-z0-9_-]{32,})') {
        throw 'Potential personal data or credentials in a selected file. Review the source locally.'
    }
}

<#
 @brief Do not silently drop an attachment or include a private sheet beside the example.
#>
function Assert-DocumentPlan([string] $SpecName, $Spec) {
    $folder = $SpecName.Substring(0, $SpecName.Length - 'spec.json'.Length)
    $paths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $members = @($Spec.sheets | ForEach-Object { $_.path }) + @($Spec.attachments)
    foreach ($relative in $members) {
        $member = $folder + $relative
        if ($relative -cnotmatch '^(?:Sheets/.+\.md|Attachments/.+\.(?:png|mp4))$' -or
            $member -cnotin $plan.Keys -or !$paths.Add($member)) {
            throw 'A document references an unexpected, missing or duplicate file.'
        }
    }
    foreach ($name in $plan.Keys) {
        if ($name.StartsWith($folder, [StringComparison]::Ordinal) -and $name -cne $SpecName -and !$paths.Contains($name)) {
            throw 'An unlisted document file would enter the sample. Check the sheet and attachment lists.'
        }
    }
}

<#
 @brief Refuse non-game assets, damaged text, broken LFS checkouts and mismatched startup maps.
#>
function Assert-ProjectFile([string] $Name, [byte[]] $Bytes) {
    if ($Name -cmatch '\.(?:uasset|umap|locres|locmeta)$') {
        $magic = 'C1-83-2A-9E'
        if ($Name.EndsWith('.locres')) { $magic = '0E-14-74-75-67-4A-03-FC-4A-15-90-9D-C3-37-7F-1B' }
        if ($Name.EndsWith('.locmeta')) { $magic = '4F-EE-4C-A1-68-48-55-83-6C-4C-46-BD-70-DA-50-7C' }
        $prefix = [int](($magic.Length + 1) / 3)
        if ($Bytes.Length -lt 64 -or [BitConverter]::ToString($Bytes, 0, $prefix) -cne $magic) {
            throw 'Expected a binary UE asset or localization file, not a pointer or empty file.'
        }
        # Search both byte alignments for UTF-16 package strings. Overlap the scan windows.
        for ($offset = 0; $offset -lt $Bytes.Length; $offset += 1MB) {
            $count = [Math]::Min([int](1MB + 512), $Bytes.Length - $offset)
            Assert-PortableText ([Text.Encoding]::ASCII.GetString($Bytes, $offset, $count))
            Assert-PortableText ([Text.Encoding]::Unicode.GetString($Bytes, $offset, $count))
            if ($count -gt 1) { Assert-PortableText ([Text.Encoding]::Unicode.GetString($Bytes, $offset + 1, $count - 1)) }
        }
    } elseif ($Name.EndsWith('.mp4')) {
        # Apply the silent MP4 checks to the game clips and editor walkthroughs.
        $counter = $Name -cmatch '^MDHarborDocs/Skyloom/Attachments/Counter\.(?:ja|en)\.mp4$'
        $showcase = $Name -ceq 'Docs/Showcase/MDHarbor-agent.en.mp4' -or $Name -cmatch '^Docs/Showcase/MDHarbor\.(?:ja|en)\.mp4$'
        if ((!$counter -and !$showcase) -or $Bytes.Length -lt 1024 -or $Bytes.Length -gt 32MB -or
            ($counter -and $Bytes.Length -gt 16MB)) { throw 'Unexpected clip name or size.' }
        $boxes = @()
        for ($at = 0; $at -lt $Bytes.Length; $at += $length) {
            if ($at + 8 -gt $Bytes.Length) { throw 'Truncated MP4 header.' }
            $length = [Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($Bytes, $at))
            if ($length -lt 8 -or $length -gt $Bytes.Length - $at) { throw 'Invalid MP4 box length.' }
            $type = [Text.Encoding]::ASCII.GetString($Bytes, $at + 4, 4)
            if ($type -cnotin 'ftyp','moov','mdat','free','skip','wide') { throw 'Unexpected MP4 box.' }
            $boxes += $type
            if ($type -ceq 'moov') {
                $metadata = [Text.Encoding]::ASCII.GetString($Bytes, $at, $length)
                Assert-PortableText $metadata
                if (!$metadata.Contains('vide') -or $metadata.Contains('soun') -or $metadata.Contains('loci')) {
                    throw 'Expected a silent video with no location track.'
                }
            }
        }
        if ($boxes[0] -cne 'ftyp' -or 'mdat' -cnotin $boxes -or 'moov' -cnotin $boxes) { throw 'Incomplete MP4.' }
    } elseif ($Name.EndsWith('.gif')) {
        # This preview has one global palette, a single loop control, and no comment or text blocks.
        if ($Name -cnotmatch '^Docs/Showcase/MDHarbor\.(?:ja|en)\.gif$' -or $Bytes.Length -gt 8MB -or
            $Bytes.Length -lt 1024 -or [Text.Encoding]::ASCII.GetString($Bytes, 0, 6) -cne 'GIF89a' -or
            [BitConverter]::ToUInt16($Bytes, 6) -ne 896 -or [BitConverter]::ToUInt16($Bytes, 8) -ne 504 -or
            $Bytes[10] -ne 247 -or [BitConverter]::ToString($Bytes, 781, 19) -cne
            '21-FF-0B-4E-45-54-53-43-41-50-45-32-2E-30-03-01-00-00-00') { throw 'Unexpected animation format.' }
        $cursor = 800
        $frames = 0
        while ($cursor -lt $Bytes.Length -and $Bytes[$cursor] -ne 59) {
            if ($cursor + 19 -ge $Bytes.Length -or [BitConverter]::ToString($Bytes, $cursor, 4) -cne '21-F9-04-05' -or
                $Bytes[$cursor+7] -ne 0 -or $Bytes[$cursor+8] -ne 44 -or $Bytes[$cursor+17] -ne 0 -or
                $Bytes[$cursor+18] -ne 8) { throw 'Unexpected GIF block or extension.' }
            $cursor += 19
            while ($cursor -lt $Bytes.Length -and $Bytes[$cursor] -ne 0) {
                $cursor += [int]$Bytes[$cursor] + 1
            }
            ++$cursor
            ++$frames
        }
        if ($frames -lt 2 -or $cursor -ne $Bytes.Length - 1 -or $Bytes[$cursor] -ne 59) { throw 'Incomplete preview.' }
    } elseif ($Name.EndsWith('.png')) {
        if ($Bytes.Length -lt 33 -or [BitConverter]::ToString($Bytes, 0, 8) -cne '89-50-4E-47-0D-0A-1A-0A') { throw 'Invalid PNG.' }
        $position = 8
        while ($position -le $Bytes.Length - 12) {
            $length = [Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($Bytes, $position))
            $chunk = [Text.Encoding]::ASCII.GetString($Bytes, $position + 4, 4)
            if ($length -lt 0 -or $length -gt $Bytes.Length - $position - 12 -or $chunk -cin 'iTXt','tEXt','zTXt','eXIf') {
                throw 'Review unexpected PNG data or remove private metadata.'
            }
            $position += $length + 12
            if ($chunk -ceq 'IEND') { break }
        }
        if ($chunk -cne 'IEND' -or $position -ne $Bytes.Length) { throw 'Incorrect PNG size.' }
    } else {
        $text = $utf8.GetString($Bytes).TrimStart([char]0xFEFF)
        if ($text.Contains([char]0) -or $text.Contains([char]0xFFFD)) { throw 'Review UTF-8 text in the sample.' }
        Assert-PortableText $text
        if ($Name.EndsWith('/spec.json')) { Assert-DocumentPlan $Name ($text | ConvertFrom-Json) }
        if ($Name -ceq "$project.uproject") {
            $descriptor = $text | ConvertFrom-Json
            $enabledPlugin = @($descriptor.Plugins | Where-Object { $_.Name -ceq 'MDHarbor' -and $_.Enabled })
            if ($descriptor.EngineAssociation -cne '5.9' -or $enabledPlugin.Count -ne 1) {
                throw 'Review the UE version and required editor plugin for this sample.'
            }
        }
        if ($Name -ceq 'Config/DefaultEngine.ini' -and !$text.Contains("GameDefaultMap=/Game/$mapName")) {
            throw 'The sample does not open its playable map.'
        }
    }
}

<#
 @brief Write an entry and retain the SHA-256 of the original uncompressed data.
#>
function Add-ProjectEntry([IO.Compression.ZipArchive] $Zip, [string] $Name, [byte[]] $Bytes) {
    $path = $prefix + $Name
    if ($manifest.Contains($path)) { throw 'Duplicate sample entry.' }
    $manifest[$path] = [BitConverter]::ToString($sha.ComputeHash($Bytes))
    $entry = $Zip.CreateEntry($path, [IO.Compression.CompressionLevel]::Optimal)
    $entry.LastWriteTime = [DateTimeOffset]::new(2000, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
    $stream = $entry.Open()
    try { $stream.Write($Bytes, 0, $Bytes.Length) } finally { $stream.Dispose() }
}

<#
 @brief Compose a single-root project with the exact checked plugin files.
#>
function Write-SampleZip([string] $Path) {
    $file = [IO.File]::Open($Path, 'CreateNew', 'Write', 'None')
    $zip = $null
    $reader = [Diagnostics.Process]::new()
    try {
        $zip = [IO.Compression.ZipArchive]::new($file, 'Create', $true, $utf8)
        $reader.StartInfo.FileName = $git
        $reader.StartInfo.WorkingDirectory = $root
        $reader.StartInfo.Arguments = '--no-optional-locks --no-replace-objects cat-file --batch'
        $reader.StartInfo.CreateNoWindow = $true
        $reader.StartInfo.UseShellExecute = $false
        $reader.StartInfo.RedirectStandardInput = $true
        $reader.StartInfo.RedirectStandardOutput = $true
        if (!$reader.Start()) { throw 'Cannot start the local Git reader.' }
        try {
            foreach ($name in $plan.Keys) {
                $bytes = Read-ProjectBlob $reader $plan[$name]
                Assert-ProjectFile $name $bytes
                if ($name -ceq '.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat') {
                    # Git stores LF. Match the working-tree convention for the Windows batch launcher.
                    $bytes = $utf8.GetBytes(($utf8.GetString($bytes) -replace "\r?\n", "`r`n"))
                }
                Add-ProjectEntry $zip $name $bytes
            }
        } finally {
            $reader.StandardInput.Close()
            $reader.StandardOutput.Close()
            $reader.WaitForExit()
        }
        if ($reader.ExitCode) { throw 'Git object extraction failed.' }

        # The plugin ZIP stays open with writes denied from verification through copying.
        $pluginArchive.Position = 0
        $payload = [IO.Compression.ZipArchive]::new($pluginArchive, 'Read', $true, $utf8)
        try {
            foreach ($item in $payload.Entries) {
                if (!$item.Name) { continue }
                $stream = $item.Open()
                $copy = [IO.MemoryStream]::new()
                try {
                    $stream.CopyTo($copy)
                    Add-ProjectEntry $zip ('Plugins/' + $item.FullName) $copy.ToArray()
                } finally {
                    $copy.Dispose()
                    $stream.Dispose()
                }
            }
        } finally { $payload.Dispose() }
    } finally {
        $reader.Dispose()
        try { if ($zip) { $zip.Dispose() } } finally { $file.Dispose() }
    }
    if ($manifest.Count -ne $plan.Count + $checked.files) { throw 'Missing plugin files in the sample.' }
}

<#
 @brief Independently decompress each member and verify its path and SHA-256 before publishing locally.
#>
function Test-SampleZip([string] $Path) {
    $file = [IO.File]::OpenRead($Path)
    $zip = $null
    try {
        $zip = [IO.Compression.ZipArchive]::new($file, 'Read', $true, $utf8)
        $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($item in $zip.Entries) {
            if (!$seen.Add($item.FullName) -or !$manifest.Contains($item.FullName)) {
                throw 'Extra or duplicate member in the output.'
            }
            $stream = $item.Open()
            try { $actual = [BitConverter]::ToString($sha.ComputeHash($stream)) } finally { $stream.Dispose() }
            if ($actual -cne $manifest[$item.FullName]) { throw 'Sample member did not round trip.' }
        }
        if ($seen.Count -ne $manifest.Count) { throw 'Incomplete sample archive.' }
        foreach ($name in $manifest.Keys) {
            if (!$seen.Contains($name)) { throw 'Missing or renamed sample member.' }
        }
        $file.Position = 0
        return (Get-FileHash -InputStream $file -Algorithm SHA256).Hash.ToLowerInvariant()
    } finally {
        if ($zip) { $zip.Dispose() }
        $file.Dispose()
    }
}

# Keep this exact list small. Local AI configuration and repository helpers stay in the checkout.
$payloadFile = '.agents/skills/mdharbordev-workflow/scripts/Distribution/SamplePayload.txt'
$required = @(
    $payloadFile, "$project.uproject", "$project.png", 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md', 'README_ja.md',
    'PROJECT_OVERVIEW.md', '.gitignore', '.gitattributes', 'Config/DefaultEngine.ini', 'Config/DefaultGame.ini',
    'Config/DefaultInput.ini', 'Config/DefaultEditor.ini',
    "Source/$project.Target.cs", "Source/${project}Editor.Target.cs", "Source/$project/$project.Build.cs",
    "Source/${project}Editor/${project}Editor.Build.cs", "Content/$mapName.umap",
    "Source/${project}Tests/${project}Tests.Build.cs",
    'MDHarborDocs/SkyloomEngineering/spec.json', 'MDHarborDocs/Workshop/spec.json', 'MDHarborDocs/Skyloom/spec.json',
    'Content/Localization/SkyloomRelay/SkyloomRelay.locmeta',
    '.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat', '.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1', '.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1', '.agents/skills/mdharbordev-workflow/scripts/Test-SkyloomLinks.ps1',
    '.agents/skills/mdharbordev-workflow/scripts/Get-SkyloomImpact.ps1',
    '.agents/skills/mdharbordev-workflow/scripts/Verification/MDHarborCheckPacing.ps1',
    '.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Resolve-MDHarborReleasePath.ps1',
    '.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1', '.agents/skills/mdharbordev-workflow/scripts/Distribution/New-SampleArchive.ps1'
)
foreach ($language in @('en','ja','de','es','fr','ko','pt-BR','zh-Hans')) {
    $required += "Content/Localization/SkyloomRelay/$language/SkyloomRelay.locres"
}
$optional = @('MDHarborDocs/.gitignore', 'MDHarborDocs/p4ignore.txt',
    'MDHarborDocs/.mdharbor_templates/Specs/GameFeature.json', 'MDHarborDocs/.mdharbor_templates/Sheets/ImplementationNotes.json')
$root = Resolve-MDHarborReleasePath ([IO.Path]::Combine($PSScriptRoot, '../../../../..'))
$sourceZip = Resolve-MDHarborReleasePath $ArchivePath -Kind File
$destination = Resolve-MDHarborReleasePath $OutputDirectory -AllowNewDirectory
$directory = $destination + $separator
if ($directory.StartsWith($root + $separator, $comparison) -and
    !$directory.StartsWith([IO.Path]::Combine($root, 'Packages') + $separator, $comparison)) {
    throw 'Choose a destination outside the project or under Packages.'
}
$gitArgs = @('--no-optional-locks', '--no-replace-objects', '-c', 'core.quotepath=false', '-C', $root)
$oldEncoding = [Console]::OutputEncoding
$pluginArchive = $null
$sha = [Security.Cryptography.SHA256]::Create()
try {
    [Console]::OutputEncoding = $utf8
    $top = & $git @gitArgs rev-parse --show-toplevel
    if ($LASTEXITCODE -or [IO.Path]::GetFullPath($top) -ine $root) { throw 'Run from the standalone sample repository.' }
    $commit = Get-CleanCommit
    $plan = Get-ProjectPlan $commit

    # Run the trusted checkout's checker. Never call a script from the supplied ZIP.
    $checker = Resolve-MDHarborReleasePath -Kind File -Path ([IO.Path]::Combine($root, './.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1'))
    $pluginArchive = [IO.File]::OpenRead($sourceZip)
    $checked = & $checker -ArchivePath $sourceZip -CompareWithSource
    if (!$checked.passed -or !$checked.sourceCompared -or
        $checked.sha256 -ine (Get-FileHash -InputStream $pluginArchive -Algorithm SHA256).Hash) {
        throw 'The source ZIP does not match the reviewed plugin checkout.'
    }
    $descriptor = [IO.Path]::Combine($root, 'Plugins/MDHarbor/MDHarbor.uplugin')
    $version = ($utf8.GetString([IO.File]::ReadAllBytes($descriptor)) | ConvertFrom-Json).VersionName
    if ($version -cnotmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Unexpected plugin version.' }
    $name = "$project-$version-UE5.9-source.zip"
    $package = [IO.Path]::Combine($destination, $name)
    $checksum = $package + '.sha256'
    if ((Test-Path -LiteralPath $package) -or (Test-Path -LiteralPath $checksum)) { throw 'An output already exists.' }
    if (!$PSCmdlet.ShouldProcess($package, 'Build and verify the Skyloom Relay source sample')) { return }

    [void][IO.Directory]::CreateDirectory($destination)
    $pending = [IO.Path]::Combine($destination, '.sample-' + [Guid]::NewGuid().ToString('N') + '.zip')
    $receipt = $pending + '.sha256'
    $manifest = [ordered]@{}
    try {
        Write-SampleZip $pending
        $digest = Test-SampleZip $pending
        if ((Get-CleanCommit) -cne $commit) { throw 'The sample changed during packaging.' }
        [IO.File]::WriteAllText($receipt, $digest + '  ' + $name + [char]10, $utf8)
        [IO.File]::Move($pending, $package)
        [IO.File]::Move($receipt, $checksum)
        [pscustomobject]@{
            archive = $package
            checksum = $checksum
            version = $version
            files = $manifest.Count
            pluginFiles = $checked.files
            projectFiles = $plan.Count
            assets = @($plan.Keys -cmatch '\.(?:uasset|umap)$').Count
            sha256 = $digest
            pluginSha256 = $checked.sha256
            verified = $true
        }
    } finally {
        # Only remove the unique temporary files created during this call.
        foreach ($part in $pending, $receipt) {
            if ([IO.File]::Exists($part)) { [IO.File]::Delete($part) }
        }
    }
} finally {
    if ($pluginArchive) { $pluginArchive.Dispose() }
    $sha.Dispose()
    [Console]::OutputEncoding = $oldEncoding
}
