#Requires -Version 5.1
<#
 @file Test-ReleaseArchives.ps1
.SYNOPSIS
    Check the three MDHarbor ZIPs against one Git commit without extracting or running them.
.DESCRIPTION
    The default checkout is the script's repository. The release workflow uses a separate,
    read-only checkout of the tag as the reference. No tag, fetch, upload or build is performed.
    Compare actual file bytes with SHA-256 across archives. Git object IDs independently bind
    every plugin source and sample input to HEAD, including the approved sample payload list.
.PARAMETER TreeOnly
    Check public paths and disclosure patterns in the committed snapshot before building any ZIP.
    Requires a complete local checkout. No untracked files or prior commits are examined.
.EXAMPLE
    ./Test-ReleaseArchives.ps1 -TreeOnly
.EXAMPLE
    ./Test-ReleaseArchives.ps1 -Directory ./Packages
#>
[CmdletBinding(DefaultParameterSetName = 'Archives')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Archives')] [ValidateNotNullOrEmpty()] [string] $Directory,
    [Parameter(Mandatory, ParameterSetName = 'Tree')] [switch] $TreeOnly,
    [string] $RepositoryRoot,
    [ValidatePattern('^[0-9]+\.[0-9]+\.[0-9]+$')] [string] $ExpectedVersion
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$tools = '.agents/skills/mdharbordev-workflow/scripts'
$payload = "$tools/Distribution/SamplePayload.txt"
$plugin = 'Plugins/MDHarbor/'
$descriptor = 'MDHarbor.uplugin'
$modules = 'Binaries/Win64/UnrealEditor.modules'
$sha = [Security.Cryptography.SHA256]::Create()

. (Join-Path $PSScriptRoot 'Resolve-MDHarborReleasePath.ps1')

function Get-ReleaseCommit {
    $id = & git @gitArgs rev-parse --verify HEAD
    if ($LASTEXITCODE -or $id -cnotmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') { throw 'No release commit.' }
    return $id
}

function Get-ReleaseTree {
    $previous = [Console]::OutputEncoding
    try {
        [Console]::OutputEncoding = $utf8
        $top = & git @gitArgs rev-parse --show-toplevel
        if ($LASTEXITCODE -or [IO.Path]::GetFullPath($top) -ine $root) { throw 'Expected the root of the release checkout.' }
        $entries = @(& git @gitArgs ls-tree --full-tree -r $commit)
        if ($LASTEXITCODE -or !$entries.Count) { throw 'Cannot read the release tree.' }
    } finally { [Console]::OutputEncoding = $previous }
    $tree = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
    foreach ($row in $entries) {
        if ($row -cnotmatch '^100(?:644|755) blob ([a-f0-9]+)\t(.+)$') { throw 'Only regular files may enter the release tree.' }
        $tree.Add($Matches[2], $Matches[1])
    }
    return $tree
}

# The release tag also exposes the Git tree, including files absent from every
# curated ZIP. Check committed paths directly, without opening local settings.
function Assert-PublicReleaseTree {
    $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($path in $tree.Keys) {
        # Only the reviewed role definitions and the example belong in Git. No client settings enter ZIPs.
        $sharedRole = $path -cmatch '\A\.codex/(?:config\.example|agents/md_(?:check|explore|patch|results|review|simple|tests|visual|visual_impl|worker))\.toml\z'
        # A second library under a former or custom root must not enter the public tag.
        if ((!$sharedRole -and $path.Contains('/') -and $path -cnotmatch '^(?:\.agents|\.claude|\.github|Config|Content|Docs|MDHarborDocs|Plugins/MDHarbor|Source)/') -or
            !$names.Add($path) -or $path -match '[\x00-\x1f\\:"<>|?*]|[. ](?:/|$)|(?:^|/)(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|/|$)' -or
            (!$sharedRole -and $path -match '(?:^|/)\.codex(?:/|$)') -or
            $path -match '(?:^|/)(?:\.git|\.local|\.mcp\.json|\.npmrc|\.env(?:\..*)?|\.[^/]+_(?:cache|drafts)|\.vs|\.vscode|\.idea|node_modules|Saved|Intermediate|Binaries|DerivedDataCache|Packages)(?:/|$)' -or
            $path -match '(?:^|/)\.[^/]+-[^/]*\.(?:backup|writing)$' -or
            $path -match '(?:^|/)(?:DEVELOPMENT_HANDOFF\.md|DefaultEditorPerProjectUserSettings\.ini|Thumbs\.db|\.DS_Store)$|\.(?:pem|p12|pfx|key|log|pdb|zip|7z|bak|tmp|slnx?|suo|user|vcxproj[^/]*|base64)$' -or
            ($path -match '^(?:Plugins/MDHarbor/)?\.(?:agents|claude)/' -and
             $path -cnotmatch '^(?:(?:Plugins/MDHarbor/)?\.(?:agents|claude)/skills/mdharbor-|\.agents/skills/mdharbordev-)[a-z0-9-]+/')) {
            throw 'Review private files, generated artifacts or conflicting paths in the public Git tree.'
        }
        if ($path -cmatch '^Plugins/MDHarbor/(\.(?:agents|claude)/skills/.+)$') {
            $client = $Matches[1]
            if (!$tree.ContainsKey($client) -or $tree[$client] -cne $tree[$path]) {
                throw 'The packaged and repository copies of a client skill must match.'
            }
        } elseif ($path -cmatch '^\.(?:agents|claude)/skills/mdharbor-' -and !$tree.ContainsKey($plugin + $path)) {
            throw 'A project-only skill uses the prefix reserved for distributed skills.'
        }
    }
}

# Only these optional library settings may be tracked outside the reviewed payload.
function Get-PublicLibrarySettings {
    'MDHarborDocs/.gitignore', 'MDHarborDocs/p4ignore.txt',
    'MDHarborDocs/.mdharbor_templates/Specs/GameFeature.json',
    'MDHarborDocs/.mdharbor_templates/Sheets/ImplementationNotes.json'
}

# Check membership in both directions. A note omitted from the sample ZIP is
# still public if the tagged Git tree contains it. Never read or echo the note.
function Assert-ReviewedSamplePaths([string[]] $Entries) {
    $reviewed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    # This guide links to development-only skills. Publish it in Git and keep it out of the sample ZIP.
    $developmentGuide = 'Docs/CodingStandards.md'
    $allowedOutsidePayload = @(Get-PublicLibrarySettings) + $developmentGuide
    foreach ($entry in $Entries) {
        if (($entry -cnotmatch '^Content/Skyloom/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.uasset$' -and
             $entry -cnotmatch '^Content/Skyloom/Maps/L_SkyloomRelay\.umap$' -and
             $entry -cnotmatch '^MDHarborDocs/(?:Skyloom|SkyloomEngineering|Workshop)/(?:spec\.json|Sheets/[\p{L}\p{N}_][\p{L}\p{N}_. -]*\.md|Attachments/(?:[\p{L}\p{N}_][\p{L}\p{N}_. -]*\.png|Counter\.(?:ja|en)\.mp4))$' -and
             $entry -cnotmatch '^Docs/(?:[\p{L}\p{N}_-]+/)*[\p{L}\p{N}_][\p{L}\p{N}_. -]*\.(?:md|png)$' -and
             $entry -cne 'Docs/Showcase/MDHarbor-agent.en.mp4' -and
             $entry -cnotmatch '^Docs/Showcase/MDHarbor\.(?:ja|en)\.(?:gif|mp4)$') -or
            $entry -ceq $developmentGuide -or !$tree.ContainsKey($entry) -or !$reviewed.Add($entry)) {
            throw 'Invalid, missing or duplicate entry in the reviewed sample payload.'
        }
    }
    foreach ($book in 'Skyloom','SkyloomEngineering','Workshop') {
        if (!$reviewed.Contains("MDHarborDocs/$book/spec.json")) { throw 'Missing reviewed document manifest.' }
    }
    # String.Equals via Array.IndexOf is ordinal. PowerShell -cin ignores
    # some Unicode format characters even in a case-sensitive comparison.
    foreach ($path in $tree.Keys) {
        if ($path -match '^(?:MDHarborDocs|Docs|Content/Skyloom)/' -and
            !$reviewed.Contains($path) -and [Array]::IndexOf($allowedOutsidePayload, $path) -lt 0) {
            throw 'Unreviewed document, attachment or sample asset in the public Git tree.'
        }
    }
}

# Check the actual tree, including development skills and CI files absent from all three ZIPs.
# Git lists filenames only. Never print matching text, paths, personal settings or signed credentials.
function Assert-PublicReleaseText {
    # A clean git grep reports exit code 1, even when a PowerShell profile treats nonzero exits as errors.
    $PSNativeCommandUseErrorActionPreference = $false
    & git @gitArgs grep --no-textconv -I -q -w -e LogTemp $commit -- 'Source' 'Plugins/MDHarbor/Source' 'Plugins/MDHarbor/Docs/*/Extending.md'
    if ($LASTEXITCODE -eq 0) { throw 'Replace LogTemp in the committed sources and extension examples.' }
    if ($LASTEXITCODE -ne 1) { throw 'Could not verify committed log categories.' }
    $paths = @('*.md','*.txt','*.ps1','*.psm1','*.yml','*.yaml','*.json','*.toml','*.cs','*.cpp','*.h','*.inl',
        '*.ini','*.tsv','*.bat','*.cmd','*.svg','*.uplugin','*.uproject','*.sh','*.py','LICENSE','*.gitignore','*.gitattributes')
    $credentials = '-----BEGIN [A-Z ]*PRIVATE KEY-----|(^|[^[:alnum:]_])(gh[porsu]_[a-z0-9]{28,}|github_pat_[a-z0-9_]{44,}|AKIA[A-Z0-9]{16}|sk-(proj-)?[a-z0-9_-]{32,})'
    $localPath = '[a-z]:[\\/]+(Users|Project|Documents and Settings)[\\/]+[^[:space:]\\/]+[\\/]|/(Users|home)/[^[:space:]/]+/'
    $email = '[[:alnum:]_.+%-]+@[[:alnum:]_.-]+\.[a-z]{2,}'
    foreach ($check in 'credentials','local paths','email addresses') {
        $pattern = $credentials
        if ($check -eq 'local paths') { $pattern = $localPath }
        if ($check -eq 'email addresses') {
            $pattern = $email
            # The source verifier separately pins the exact OpenSSL acknowledgments and scans the rest of this notice.
            $paths += ':(exclude)Plugins/MDHarbor/THIRD_PARTY_NOTICES.md'
        }
        $findings = @(& git @gitArgs grep --no-textconv -I -l -i -E -e $pattern $commit -- @paths)
        if ($LASTEXITCODE -eq 0) { throw "Review possible $check in $($findings.Count) committed text file(s)." }
        if ($LASTEXITCODE -ne 1) { throw 'Cannot inspect committed text offline. Use a complete local checkout.' }
    }
}

# Git stores LF for both Windows launchers. The plugin is written by git archive,
# while the sample launcher is converted explicitly by New-SampleArchive.
function Assert-ReleaseBlob([string] $Path, [byte[]] $Bytes) {
    if (!$tree.ContainsKey($Path)) { throw 'An archive member is absent from the reference commit.' }
    if ($Path -cin ($plugin + 'Install-Mermaid.bat'), "$tools/Start-Skyloom.bat") {
        $batch = $utf8.GetString($Bytes)
        if ($batch -match '(?<!\r)\n|\r(?!\n)' -or !$batch.Contains([char]13)) { throw "Expected CRLF for $Path." }
        $Bytes = $utf8.GetBytes($batch.Replace([string][char]13, ''))
    }
    # Use the repository's object format solely to compare committed Git blobs.
    $header = [Text.Encoding]::ASCII.GetBytes("blob $($Bytes.Length)" + [char]0)
    $blob.Initialize()
    [void]$blob.TransformBlock($header, 0, $header.Length, $header, 0)
    [void]$blob.TransformBlock($Bytes, 0, $Bytes.Length, $Bytes, 0)
    [void]$blob.TransformFinalBlock([byte[]]::new(0), 0, 0)
    $actual = [BitConverter]::ToString($blob.Hash).Replace('-', '').ToLowerInvariant()
    if ($tree[$Path] -cne $actual) { throw "Archive differs from the release commit at $Path." }
}

function Assert-EditorBinary([byte[]] $Bytes) {
    if ($Bytes.Length -lt 1024 -or [BitConverter]::ToUInt16($Bytes, 0) -ne 0x5A4D) { throw 'Missing DLL header.' }
    $pe = [BitConverter]::ToInt32($Bytes, 60)
    if ($pe -lt 64 -or $pe -gt $Bytes.Length - 26 -or [BitConverter]::ToUInt32($Bytes, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($Bytes, $pe + 4) -ne 0x8664 -or [BitConverter]::ToUInt16($Bytes, $pe + 24) -ne 0x20B -or
        !([BitConverter]::ToUInt16($Bytes, $pe + 22) -band 0x2000)) { throw 'Expected a Win64 x64 editor DLL.' }
    # Independently reject pre-neutral-build DLLs. Do not disclose embedded strings.
    foreach ($text in [Text.Encoding]::ASCII.GetString($Bytes), [Text.Encoding]::Unicode.GetString($Bytes),
        [Text.Encoding]::Unicode.GetString($Bytes, 1, $Bytes.Length - 1)) {
        if ($text -match '(?i)[a-z]:[\\/](?:Users|Project|Documents and Settings)[\\/]|[\\/]\.local[\\/]') {
            throw 'Private build path in an editor DLL.'
        }
    }
}

# No entry is extracted. Keep only content hashes and the small metadata needed below.
function Read-ReleaseArchive([IO.Stream] $Stream, [string] $Kind, [string] $Prefix) {
    $Stream.Position = 0
    $zip = [IO.Compression.ZipArchive]::new($Stream, 'Read', $true, $utf8)
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $hashes = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
    $textFiles = @{}
    $total = 0L
    try {
        if (!$zip.Entries.Count -or $zip.Entries.Count -gt 8192) { throw 'Unexpected ZIP entry count.' }
        foreach ($entry in $zip.Entries) {
            $path = $entry.FullName
            if (!$path.StartsWith($Prefix, [StringComparison]::Ordinal) -or !$seen.Add($path) -or
                $path -match '//|[:\\\x00-\x1f]|[. ](?:/|$)|/(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:[./]|$)' -or
                $path -match '/(?:\.git|\.local|\.codex|\.mcp\.json|Saved|Intermediate|DerivedDataCache|\.mdharbor_drafts|node_modules)/' -or
                (($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000 -or ($entry.ExternalAttributes -band 0x400)) {
                throw "Invalid root, duplicate, linked or unsafe path in $Kind ZIP."
            }
            if (!$entry.Name) {
                if ($Kind -cne 'source' -or $entry.Length) { throw "Unexpected directory in $Kind ZIP." }
                continue
            }
            $total += $entry.Length
            if ($entry.Length -gt 128MB -or $total -gt 640MB) { throw "Review the size of the $Kind ZIP." }
            $name = $path.Substring($Prefix.Length)
            $bytes = [byte[]]::new([int]$entry.Length)
            $reader = $entry.Open()
            try {
                $offset = 0
                while ($offset -lt $bytes.Length) {
                    $count = $reader.Read($bytes, $offset, $bytes.Length - $offset)
                    if (!$count) { throw 'Truncated release entry.' }
                    $offset += $count
                }
                if ($reader.ReadByte() -ne -1) { throw 'Incorrect uncompressed size.' }
            } finally { $reader.Dispose() }
            $hashes.Add($name, [BitConverter]::ToString($sha.ComputeHash($bytes)))
            if ($Kind -ceq 'source') {
                Assert-ReleaseBlob ($plugin + $name) $bytes
            } elseif ($Kind -ceq 'sample' -and !$name.StartsWith($plugin, [StringComparison]::Ordinal)) {
                Assert-ReleaseBlob $name $bytes
            } elseif ($Kind -ceq 'binary' -and $name.EndsWith('.dll')) {
                Assert-EditorBinary $bytes
            }
            if ($name -cin $descriptor, $modules, $payload, 'MDHarborSample.uproject', 'Config/DefaultEngine.ini' -or
                $name -cmatch '^MDHarborDocs/(?:Skyloom|SkyloomEngineering|Workshop)/spec\.json$') {
                if ($bytes.Length -gt 2MB) { throw 'Oversized release metadata.' }
                $textFiles[$name] = $utf8.GetString($bytes).TrimStart([char]0xFEFF)
            }
        }
    } finally { $zip.Dispose() }
    return [pscustomobject]@{ Hashes = $hashes; Text = $textFiles }
}

# UAT reorders fields and emits a few defaults. Compare every other field and list item.
function Assert-ReleaseSettings($Expected, $Actual) {
    if ($null -eq $Expected -or $null -eq $Actual -or $Expected.GetType() -ne $Actual.GetType()) {
        throw 'Missing or mistyped plugin descriptor field.'
    }
    if ($Expected -is [array]) {
        if ($Expected.Count -ne $Actual.Count) { throw 'Different descriptor array size.' }
        for ($i = 0; $i -lt $Expected.Count; $i++) { Assert-ReleaseSettings $Expected[$i] $Actual[$i] }
    } elseif ($Expected -is [pscustomobject]) {
        $names = @($Expected.PSObject.Properties.Name)
        $other = @($Actual.PSObject.Properties.Name)
        if ($names.Count -ne $other.Count) { throw 'Unexpected plugin descriptor fields.' }
        foreach ($name in $names) {
            if ($name -cnotin $other) { throw 'Missing plugin descriptor field.' }
            Assert-ReleaseSettings $Expected.$name $Actual.$name
        }
    } elseif (!$Expected.Equals($Actual)) {
        throw 'The Win64 descriptor differs from the plugin source.'
    }
}

function Assert-PluginSet {
    $meta = $source.Text[$descriptor] | ConvertFrom-Json
    $built = $binary.Text[$descriptor] | ConvertFrom-Json
    $list = $binary.Text[$modules] | ConvertFrom-Json
    if ($meta.VersionName -cne $version -or $built.Installed -isnot [bool] -or !$built.Installed -or
        $built.EngineVersion -cne '5.9.0' -or 'BuildId' -cnotin $list.PSObject.Properties.Name -or
        'Modules' -cnotin $list.PSObject.Properties.Name -or $list.BuildId -isnot [string] -or
        $list.BuildId -cnotmatch '^[a-zA-Z0-9._-]{1,128}$' -or
        @($list.PSObject.Properties).Count -ne 2 -or @($list.Modules.PSObject.Properties).Count -ne $meta.Modules.Count) {
        throw 'Invalid build, engine, version or module manifest.'
    }
    $built.PSObject.Properties.Remove('Installed')
    $built.PSObject.Properties.Remove('EngineVersion')
    foreach ($name in 'CreatedByURL','DocsURL','MarketplaceURL','SupportURL') {
        if ($name -cnotin $meta.PSObject.Properties.Name -and $name -cin $built.PSObject.Properties.Name -and
            $built.$name -is [string] -and $built.$name.Length -eq 0) { $built.PSObject.Properties.Remove($name) }
    }
    foreach ($target in $built.LocalizationTargets) {
        if ('ConfigGenerationPolicy' -cnotin $meta.LocalizationTargets[0].PSObject.Properties.Name -and
            'ConfigGenerationPolicy' -cin $target.PSObject.Properties.Name -and $target.ConfigGenerationPolicy -ceq 'Never') {
            $target.PSObject.Properties.Remove('ConfigGenerationPolicy')
        }
    }
    Assert-ReleaseSettings $meta $built

    $binaryFiles = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $dllHashes = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    [void]$binaryFiles.Add($modules)
    foreach ($module in $meta.Modules) {
        $key = $module.Name
        $leaf = "UnrealEditor-$key.dll"
        $path = "Binaries/Win64/$leaf"
        if ($key -cnotin $list.Modules.PSObject.Properties.Name -or $list.Modules.$key -isnot [string] -or
            $list.Modules.$key -cne $leaf -or
            !$binaryFiles.Add($path) -or !$binary.Hashes.ContainsKey($path)) { throw 'A required DLL is missing or misdeclared.' }
        if (!$dllHashes.Add($binary.Hashes[$path])) { throw 'Two different modules contain the same DLL.' }
    }
    $matches = 0
    foreach ($path in $tree.Keys) {
        if ($path.StartsWith($plugin, [StringComparison]::Ordinal)) {
            if (!$source.Hashes.ContainsKey($path.Substring($plugin.Length))) { throw 'Missing committed plugin source.' }
            $matches++
        }
    }
    if ($matches -ne $source.Hashes.Count) { throw 'Unexpected source payload.' }
    foreach ($name in $source.Hashes.Keys) {
        $embedded = $plugin + $name
        if (!$sample.Hashes.ContainsKey($embedded) -or $sample.Hashes[$embedded] -cne $source.Hashes[$name]) {
            throw "The sample embeds a different plugin at $name."
        }
        if ($name -cin '.gitattributes', '.gitignore') { continue }
        if (!$binaryFiles.Add($name) -or !$binary.Hashes.ContainsKey($name) -or
            ($name -cne $descriptor -and $binary.Hashes[$name] -cne $source.Hashes[$name])) {
            throw "The Win64 package differs from the source at $name."
        }
    }
    if ($binaryFiles.Count -ne $binary.Hashes.Count) { throw 'Unexpected Win64 payload or extra DLL.' }
    return $list.BuildId
}

function Assert-SampleSet {
    $project = $sample.Text['MDHarborSample.uproject'] | ConvertFrom-Json
    if ($project.EngineAssociation -cne '5.9' -or @($project.Plugins | Where-Object { $_.Name -ceq 'MDHarbor' -and $_.Enabled }).Count -ne 1 -or
        $sample.Text['Config/DefaultEngine.ini'] -cnotmatch '(?m)^GameDefaultMap=/Game/Skyloom/Maps/L_SkyloomRelay(?:\.L_SkyloomRelay)?\r?$') {
        throw 'Expected the playable UE 5.9 project, MDHarbor and the Skyloom default map.'
    }
    $expected = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    # Mirror the non-payload, non-plugin inputs of New-SampleArchive. Do not accept
    # arbitrary extra files merely because they exist somewhere in the release tree.
    $required = @(
        $payload, 'MDHarborSample.uproject','MDHarborSample.png','LICENSE','THIRD_PARTY_NOTICES.md',
        'README.md','README_ja.md','PROJECT_OVERVIEW.md','.gitignore','.gitattributes',
        'Config/DefaultEngine.ini','Config/DefaultGame.ini','Config/DefaultInput.ini','Config/DefaultEditor.ini',
        'Source/MDHarborSample.Target.cs','Source/MDHarborSampleEditor.Target.cs',
        'Source/MDHarborSample/MDHarborSample.Build.cs','Source/MDHarborSampleEditor/MDHarborSampleEditor.Build.cs',
        'Source/MDHarborSampleTests/MDHarborSampleTests.Build.cs','Content/Localization/SkyloomRelay/SkyloomRelay.locmeta',
        "$tools/Start-Skyloom.bat","$tools/Start-Skyloom.ps1","$tools/Test-Skyloom.ps1","$tools/Test-SkyloomLinks.ps1",
        "$tools/Get-SkyloomImpact.ps1",
        "$tools/Verification/MDHarborCheckPacing.ps1",
        "$tools/Tests/Distribution/Test-SourceArchive.ps1","$tools/Tests/Distribution/Resolve-MDHarborReleasePath.ps1",
        "$tools/Distribution/New-SampleArchive.ps1"
    )
    foreach ($locale in 'en','ja','de','es','fr','ko','pt-BR','zh-Hans') {
        $required += "Content/Localization/SkyloomRelay/$locale/SkyloomRelay.locres"
    }
    foreach ($name in $required) { [void]$expected.Add($name) }
    $settings = @(Get-PublicLibrarySettings)
    foreach ($name in $tree.Keys) {
        if ($name -cmatch '^Source/MDHarborSample(?:Editor|Tests)?/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.(?:h|cpp)$' -or
            [Array]::IndexOf($settings, $name) -ge 0) { [void]$expected.Add($name) }
    }
    $lines = $sample.Text[$payload].TrimEnd([char]10,[char]13) -split '\r?\n'
    # The sparse Actions checkout does not need to fetch the list. Its ZIP copy
    # was bound to the exact tagged Git blob by Read-ReleaseArchive.
    Assert-ReviewedSamplePaths $lines
    foreach ($name in $lines) {
        if (!$expected.Add($name)) { throw 'Duplicate sample payload entry.' }
    }
    foreach ($book in 'Skyloom','SkyloomEngineering','Workshop') {
        $base = "MDHarborDocs/$book/"
        $spec = $sample.Text[$base + 'spec.json'] | ConvertFrom-Json
        if ($spec.id -cne $book -or !$spec.sheets.Count -or !$expected.Contains($base + 'spec.json')) {
            throw "Missing or invalid $book manifest."
        }
        $members = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($leaf in (@($spec.sheets.path) + @($spec.attachments))) {
            if ($leaf -cnotmatch '^(?:Sheets/[^/]+\.md|Attachments/[^/]+\.(?:png|mp4))$' -or
                !$members.Add($base + $leaf) -or !$expected.Contains($base + $leaf)) { throw "Missing or duplicate member of $book." }
        }
        foreach ($name in $lines) {
            if ($name.StartsWith($base, [StringComparison]::Ordinal) -and $name -cne ($base + 'spec.json') -and !$members.Contains($name)) {
                throw "Unlisted member of $book."
            }
        }
    }
    if (!$expected.Contains('Content/Skyloom/Maps/L_SkyloomRelay.umap') -or
        $sample.Hashes.Count -ne ($expected.Count + $source.Hashes.Count)) { throw 'Incorrect sample payload or embedded plugin file set.' }
    foreach ($name in $expected) {
        if (!$sample.Hashes.ContainsKey($name)) { throw "Missing sample entry $name." }
    }
}

$useCheckout = !$RepositoryRoot
if ($useCheckout) { $RepositoryRoot = Join-Path $PSScriptRoot '../../../../../..' }
$root = Resolve-MDHarborReleasePath $RepositoryRoot
$gitArgs = @('--no-optional-locks','--no-replace-objects','-c','core.quotepath=false','-C',$root)
$assets = @()
$digests = @{}
$handles = @{}
$blob = $null
$protocols = $env:GIT_ALLOW_PROTOCOL
try {
    $env:GIT_ALLOW_PROTOCOL = 'none'
    $commit = Get-ReleaseCommit
    $tree = Get-ReleaseTree
    Assert-PublicReleaseTree
    $meta = @(& git @gitArgs cat-file blob $tree[$plugin + $descriptor])
    if ($LASTEXITCODE) { throw 'The committed plugin descriptor is unavailable.' }
    $version = (($meta -join [char]10) | ConvertFrom-Json).VersionName
    if ($version -cnotmatch '^[0-9]+\.[0-9]+\.[0-9]+$' -or ($ExpectedVersion -and $ExpectedVersion -cne $version)) {
        throw 'Release version and tag do not agree.'
    }
    # Fail before searching document contents. Read the list from this commit,
    # never from a working copy that may have different approvals.
    if ($TreeOnly -or $useCheckout) {
        if (!$tree.ContainsKey($payload)) { throw 'Missing committed sample payload list.' }
        $previous = [Console]::OutputEncoding
        try {
            [Console]::OutputEncoding = $utf8
            $entries = @(& git @gitArgs cat-file blob $tree[$payload])
            if ($LASTEXITCODE -or !$entries.Count) { throw 'Cannot read the committed sample payload list.' }
        } finally { [Console]::OutputEncoding = $previous }
        Assert-ReviewedSamplePaths $entries
        Assert-PublicReleaseText
    }
    if ($TreeOnly) {
        if ((Get-ReleaseCommit) -cne $commit) { throw 'The release checkout changed during verification.' }
        return [pscustomobject]@{ passed = $true; commit = $commit; version = $version; treeFiles = $tree.Count }
    }
    $folder = Resolve-MDHarborReleasePath $Directory
    $names = @("MDHarbor-$version-source.zip","MDHarborSample-$version-UE5.9-source.zip","MDHarbor-$version-UE5.9-Win64.zip")
    $blob = if ($commit.Length -eq 64) { [Security.Cryptography.SHA256]::Create() } else { [Security.Cryptography.SHA1]::Create() }
    foreach ($name in $names) {
        foreach ($leaf in $name, "$name.sha256") {
            $file = Get-Item -LiteralPath (Join-Path $folder $leaf) -Force
            if ($file -isnot [IO.FileInfo] -or $file.Name -cne $leaf -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                $file.Length -gt 640MB -or ($leaf -cne $name -and $file.Length -gt 256)) { throw 'Expected regular, correctly named release files.' }
            $assets += $file.FullName
            $handles[$leaf] = [IO.File]::OpenRead($file.FullName)
            $digests[$leaf] = (Get-FileHash -InputStream $handles[$leaf] -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        # Compare bytes just as the hosted verifier does. ReadAllText silently
        # accepts a BOM or UTF-16, neither of which is a sha256sum receipt.
        $receipt = [IO.File]::ReadAllBytes((Join-Path $folder "$name.sha256"))
        $expected = $utf8.GetBytes($digests[$name] + '  ' + $name + [char]10)
        if (![Linq.Enumerable]::SequenceEqual($receipt, $expected)) { throw "SHA-256 receipt mismatch for $name." }
    }
    # The ZIP readers expose only central-directory members. Check physical records
    # as well so a second name, comment or unlisted payload cannot ship unnoticed.
    $related = @($handles[$names[1]], $handles[$names[2]])
    $check = & (Join-Path $PSScriptRoot 'Test-SourceArchive.ps1') -ArchivePath $assets[0] -CompareWithSource:$useCheckout -RelatedArchives $related
    if (!$check.passed -or $check.sha256 -cne $digests[$names[0]] -or ($useCheckout -and !$check.sourceCompared)) {
        throw 'The source ZIP failed standalone inspection.'
    }
    $source = Read-ReleaseArchive $handles[$names[0]] 'source' 'MDHarbor/'
    $sample = Read-ReleaseArchive $handles[$names[1]] 'sample' 'MDHarborSample/'
    $binary = Read-ReleaseArchive $handles[$names[2]] 'binary' 'MDHarbor/'
    $buildId = Assert-PluginSet
    Assert-SampleSet
    if ((Get-ReleaseCommit) -cne $commit) { throw 'The release checkout changed during verification.' }
    [pscustomobject]@{
        passed = $true
        version = $version
        commit = $commit
        editorBuild = $buildId
        assets = $assets
        sha256 = $digests
        sourceFiles = $source.Hashes.Count
        sampleFiles = $sample.Hashes.Count
        binaryFiles = $binary.Hashes.Count
    }
} finally {
    $env:GIT_ALLOW_PROTOCOL = $protocols
    foreach ($handle in $handles.Values) { $handle.Dispose() }
    $sha.Dispose()
    if ($blob) { $blob.Dispose() }
}
