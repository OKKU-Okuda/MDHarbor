#Requires -Version 5.1
<#
 @file ReviewArtifactStorage.ps1
 @brief Private lifecycle helpers for isolated MDHarbor review copies.
#>

<# @brief Validate a local directory and each of its ancestors before enumeration. #>
function Assert-ReviewDirectory([string] $Path) {
    if ($Path -notmatch '^[A-Za-z]:[\\/]' -or [IO.DriveInfo]::new([IO.Path]::GetPathRoot($Path)).DriveType -eq 'Network') {
        throw 'Choose a local drive for the review.'
    }
    for ($node = [IO.DirectoryInfo]::new($Path); $node; $node = $node.Parent) {
        if (!$node.Exists -or ($node.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Review directories cannot be missing or redirected: $Path"
        }
    }
}

<# @brief Require an exact fixture name directly inside the checkout's .local directory. #>
function Get-ReviewArtifactId([string] $Root, [string] $Run) {
    $Run = [IO.Path]::GetFullPath($Run)
    $leaf = [IO.Path]::GetFileName($Run)
    $local = [IO.Path]::Combine([IO.Path]::GetFullPath($Root), '.local')
    if ($leaf -cnotmatch '^review-([0-9A-F]{32})$' -or [IO.Path]::GetDirectoryName($Run) -ine $local) {
        throw "Expected an exact review directory immediately below $local"
    }
    $id = $Matches[1]
    Assert-ReviewDirectory $Run
    return $id
}

<# @brief Resolve one review control file without accepting links or alternate spellings. #>
function Get-ReviewArtifactControlFile([string] $Run, [string] $Name) {
    $item = Get-Item -LiteralPath (Join-Path $Run $Name) -Force -ErrorAction Stop
    if ($item -isnot [IO.FileInfo] -or $item.Name -cne $Name -or $item.LinkType -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected review control file: $($item.FullName)"
    }
    return $item.FullName
}

<# @brief Acquire exclusive access without creating a lock for an existing unregistered copy. #>
function Open-ReviewArtifactLease([string] $Root, [string] $Run, [switch] $Create) {
    $id = Get-ReviewArtifactId $Root $Run
    $signature = "MDHarbor.ReviewArtifacts/1 $id"
    if ($Create) {
        $path = Join-Path $Run '.mdharbor-review.lock'
        $lease = [IO.File]::Open($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    } else {
        $path = Get-ReviewArtifactControlFile $Run '.mdharbor-review.lock'
        $lease = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
    }
    try {
        $bytes = [Text.Encoding]::ASCII.GetBytes($signature)
        if ($Create) {
            $lease.Write($bytes, 0, $bytes.Length)
            $lease.Flush()
        } else {
            $actual = [byte[]]::new($bytes.Length)
            if ($lease.Length -ne $bytes.Length -or $lease.Read($actual, 0, $actual.Length) -ne $actual.Length -or
                [Text.Encoding]::ASCII.GetString($actual) -cne $signature) {
                throw "Unexpected review lease signature: $path"
            }
        }
        return $lease
    } catch {
        $lease.Dispose()
        throw
    }
}

<# @brief Record the generated files and directories, including empty directories. #>
function Get-ReviewArtifactInventory(
    [string] $Run, [string] $Id, [ValidateSet('Review', 'Depot')] [string] $Kind, [switch] $Cleaning
) {
    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($Run)
    $entries = [Collections.Generic.List[object]]::new()
    $allowedTop = @('Project', 'empty', '.gitconfig', 'ReviewWorkflow.log')
    if ($Kind -ceq 'Depot') { $allowedTop += 'PrivateP4', 'PerforceOpenSheet.log' }
    $projectTop = @('.git', '.gitignore', 'Binaries', 'Config', 'Content', 'DerivedDataCache', 'Intermediate',
        'MDHarborDocs', 'MDHarborTests', 'Plugins', 'Saved', 'MDHarborSample.uproject')
    $documentsTop = @('Skyloom', 'SkyloomEngineering', 'Workshop', '.gitignore', 'p4ignore.txt',
        '.mdharbor_cache', '.mdharbor_drafts', '.mdharbor_templates')
    if ($Kind -ceq 'Depot') { $documentsTop += 'Review', "mdh-$Id.ignore" }
    $fixturePrefix = "Project/MDHarborTests/$Id/"
    $documentPrefix = 'Project/MDHarborDocs/'
    $published = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $payload = Join-Path $PSScriptRoot '../Distribution/SamplePayload.txt'
    if (Test-Path -LiteralPath $payload -PathType Leaf) {
        foreach ($line in [IO.File]::ReadLines($payload)) {
            if ($line.StartsWith('MDHarborDocs/', [StringComparison]::Ordinal)) { [void]$published.Add($line) }
        }
    }
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        while ($pending.Count) {
            $directory = $pending.Pop()
            Assert-ReviewDirectory $directory
            foreach ($item in Get-ChildItem -LiteralPath $directory -Force -ErrorAction Stop) {
                $relative = $item.FullName.Substring($Run.Length + 1).Replace('\', '/')
                $inRoot = $directory -ceq $Run
                if ($item.LinkType -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                    $relative -match '[\r\n\t]' -or $item.Name -match '[ .]$') {
                    throw "Linked or unexpected review content: $relative"
                }
                if ($inRoot -and ($relative -cin '.mdharbor-review.lock', '.mdharbor-review-artifacts.json' -or
                    ($Cleaning -and $relative -ceq '.mdharbor-review-cleaning'))) { continue }
                if (($inRoot -and $relative -cnotin $allowedTop) -or
                    ($directory -ieq (Join-Path $Run 'Project') -and $item.Name -cnotin $projectTop) -or
                    ($directory -ieq (Join-Path $Run 'Project/MDHarborTests') -and $item.Name -cne $Id) -or
                    ($directory -ieq (Join-Path $Run 'Project/Saved/MDHarborWorkflow') -and $item.Name -cne $Id) -or
                    ($directory -ieq (Join-Path $Run 'Project/MDHarborDocs') -and $item.Name -cnotin $documentsTop) -or
                    $relative.StartsWith('empty/') -or
                    ($item -is [IO.FileInfo] -and $relative -match '(?:^|/)\.mdharbor_drafts/')) {
                    throw "Unexpected review content: $relative"
                }
                if ($item -is [IO.DirectoryInfo]) {
                    $entries.Add([pscustomobject]@{ Path = $relative; Directory = $true; Stamp = 'D' })
                    $pending.Push($item.FullName)
                } elseif ($item -is [IO.FileInfo]) {
                    $inFixture = $relative.StartsWith($fixturePrefix, [StringComparison]::Ordinal)
                    $inDocuments = $relative.StartsWith($documentPrefix, [StringComparison]::Ordinal)
                    if ($inFixture -or $inDocuments) {
                        $prefix = if ($inFixture) { $fixturePrefix } else { $documentPrefix }
                        $libraryPath = $relative.Substring($prefix.Length)
                        $sidecar = $libraryPath -cin @('.gitignore', 'p4ignore.txt', '.mdharbor_cache/specs.json',
                            '.mdharbor_templates/Sheets/ImplementationNotes.json', '.mdharbor_templates/Specs/GameFeature.json')
                        $fixtureFile = $inFixture -and ($libraryPath -cin @('.fixture', '.target') -or
                            $libraryPath -cmatch '^Review/(?:spec\.json|Sheets/(?:Check|Trial)\.(?:ja|en)\.md|Attachments/Islands\.png)$')
                        $depotSidecar = $Kind -ceq 'Depot' -and $libraryPath -cin @('.p4fixture', "mdh-$Id.ignore")
                        $depotDocument = $Kind -ceq 'Depot' -and $inDocuments -and
                            $libraryPath -cmatch '^Review/(?:spec\.json|Sheets/Check\.(?:ja|en)\.md)$'
                        if (!$sidecar -and !$fixtureFile -and !$depotSidecar -and !$depotDocument -and
                            !$published.Contains("MDHarborDocs/$libraryPath")) {
                            throw "Unexpected library file in review copy: $relative"
                        }
                    }
                    $streams = @(Get-Item -LiteralPath $item.FullName -Stream '*' -Force -ErrorAction Stop)
                    if ($streams.Count -ne 1 -or $streams[0].Stream -cne ':$DATA') {
                        throw "Review file has alternate data streams: $relative"
                    }
                    $stream = [IO.File]::Open($item.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
                    try {
                        $digest = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '')
                    } finally {
                        $stream.Dispose()
                    }
                    $stamp = "F:$($item.Length):$($item.CreationTimeUtc.Ticks):$($item.LastWriteTimeUtc.Ticks):$digest"
                    $entries.Add([pscustomobject]@{ Path = $relative; Directory = $false; Stamp = $stamp })
                } else {
                    throw "Unexpected review item: $relative"
                }
            }
        }
    } finally {
        $sha.Dispose()
    }
    return $entries.ToArray()
}

<# @brief Publish a completion record while the workflow holds the copy's lease. #>
function Save-ReviewArtifactManifest(
    [string] $Root,
    [string] $Run,
    [IO.FileStream] $Lease,
    [ValidateSet('Disposable', 'Showcase', 'Failed', 'Kept')] [string] $State,
    [ValidateSet('Review', 'Depot')] [string] $Kind,
    [datetime] $CompletedUtc = [datetime]::UtcNow
) {
    $Run = [IO.Path]::GetFullPath($Run)
    $id = Get-ReviewArtifactId $Root $Run
    if (!$Lease -or !$Lease.CanRead -or $Lease.Name -ine (Join-Path $Run '.mdharbor-review.lock')) {
        throw 'The workflow must hold its own review lease when recording completion.'
    }
    $snapshot = @()
    if ($State -cne 'Kept') { $snapshot = @(Get-ReviewArtifactInventory $Run $id $Kind) }
    $record = [ordered]@{
        Format = 'MDHarbor.ReviewArtifacts/1'
        FixtureId = $id
        RunDirectory = $Run
        State = $State
        Kind = $Kind
        CompletedUtc = $CompletedUtc.ToUniversalTime().ToString('o')
        Entries = @($snapshot | ForEach-Object { $_.Path + [char]9 + $_.Stamp })
    }
    $name = '.mdharbor-review-artifacts.json'
    $path = Join-Path $Run $name
    $temp = Join-Path $Run '.mdharbor-review-artifacts.new'
    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $bytes = $utf8.GetBytes(($record | ConvertTo-Json -Depth 4 -Compress))
    $writer = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try {
        $writer.Write($bytes, 0, $bytes.Length)
        $writer.Flush()
    } finally {
        $writer.Dispose()
    }
    if (Test-Path -LiteralPath $path) {
        $path = Get-ReviewArtifactControlFile $Run $name
        [IO.File]::Replace($temp, $path, [Management.Automation.Language.NullString]::Value)
    } else {
        [IO.File]::Move($temp, $path)
    }
}

<# @brief Preserve a closed review copy currently opened by another engine or depot process. #>
function Assert-ReviewArtifactIdle([string] $Run, [string] $Id) {
    # Running fixtures hold a lease. Also look for a retained copy reopened directly in the editor.
    $filter = "Name = 'UnrealEditor.exe' OR Name = 'UnrealEditor-Cmd.exe' OR Name = 'p4d.exe'"
    try {
        $processes = @(Get-CimInstance -ClassName Win32_Process -Filter $filter -ErrorAction Stop)
    } catch {
        $live = [Diagnostics.Process]::GetProcessesByName('UnrealEditor') +
            [Diagnostics.Process]::GetProcessesByName('UnrealEditor-Cmd') + [Diagnostics.Process]::GetProcessesByName('p4d')
        if ($live.Count -gt 0) {
            foreach ($process in $live) { $process.Dispose() }
            throw
        }
        return
    }
    foreach ($process in $processes) {
        if (!$process.CommandLine -or $process.CommandLine.Contains([char]0) -or
            $process.CommandLine.IndexOf($Id, [StringComparison]::OrdinalIgnoreCase) -ge 0 -or
            $process.CommandLine.Replace('/', '\').IndexOf($Run, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
            throw "Review may be in use by process $($process.ProcessId)."
        }
    }
}

<# @brief Preview or remove a single unchanged, eligible review copy. #>
function Invoke-ReviewArtifactCleanup(
    [string] $Root, [string] $Run, [datetime] $BeforeUtc = [datetime]::UtcNow, [switch] $Apply,
    [scriptblock] $ShouldRemove
) {
    $Run = [IO.Path]::GetFullPath($Run)
    $result = [pscustomobject]@{
        FixtureId = $null
        RunDirectory = $Run
        State = 'Unknown'
        Action = 'Skipped'
        Reason = ''
        CompletedUtc = $null
    }
    $lease = $null
    $deletionStarted = $false
    try {
        $id = Get-ReviewArtifactId $Root $Run
        $result.FixtureId = $id
        $lease = Open-ReviewArtifactLease $Root $Run
        $path = Get-ReviewArtifactControlFile $Run '.mdharbor-review-artifacts.json'
        $marker = Get-Item -LiteralPath $path -Force -ErrorAction Stop
        if ($marker.Length -le 0 -or $marker.Length -gt 16MB) { throw 'Unexpected review manifest size.' }
        $record = [IO.File]::ReadAllText($path, [Text.UTF8Encoding]::new($false, $true)) | ConvertFrom-Json
        if ($record.Format -cne 'MDHarbor.ReviewArtifacts/1' -or $record.FixtureId -cne $id -or $record.RunDirectory -ine $Run -or
            $record.State -cnotin @('Disposable', 'Showcase', 'Failed', 'Kept') -or $record.Kind -cnotin @('Review', 'Depot')) {
            throw 'Unexpected review manifest.'
        }
        $completed = $record.CompletedUtc
        if ($completed -isnot [datetime]) {
            $completed = [datetime]::ParseExact([string]$completed, 'o', [Globalization.CultureInfo]::InvariantCulture,
                [Globalization.DateTimeStyles]::RoundtripKind)
        }
        if ($completed.Kind -ne [DateTimeKind]::Utc) { throw 'Expected a UTC review completion time.' }
        $result.State = $record.State
        $result.CompletedUtc = $completed
        if ($record.State -ceq 'Kept') { $result.Reason = 'Explicitly retained'; return $result }
        if ($completed -gt $BeforeUtc) { $result.Reason = 'Within retention period'; return $result }
        Assert-ReviewArtifactIdle $Run $id
        $cleaningName = '.mdharbor-review-cleaning'
        $cleaningPath = Join-Path $Run $cleaningName
        $cleaning = Test-Path -LiteralPath $cleaningPath
        if ($cleaning -or $Apply) {
            $signature = $id + ' ' + (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
        }
        if ($cleaning) {
            $cleaningPath = Get-ReviewArtifactControlFile $Run $cleaningName
            if ((Get-Item -LiteralPath $cleaningPath).Length -ne $signature.Length -or
                [IO.File]::ReadAllText($cleaningPath) -cne $signature) { throw 'Unexpected review cleanup signature.' }
            $deletionStarted = $true
        }
        $inventory = @(Get-ReviewArtifactInventory $Run $id $record.Kind -Cleaning:$cleaning)
        $expected = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($entry in $record.Entries) {
            if ($entry -isnot [string] -or !$expected.Add($entry)) { throw 'Unexpected review inventory.' }
        }
        if (!$cleaning -and ($inventory.Count -eq 0 -or $inventory.Count -ne $expected.Count)) {
            throw 'Review content changed since completion.'
        }
        foreach ($entry in $inventory) {
            if (!$expected.Contains($entry.Path + [char]9 + $entry.Stamp)) {
                throw "Review content changed since completion: $($entry.Path)"
            }
        }
        if (!$Apply -or ($ShouldRemove -and !(& $ShouldRemove $Run))) {
            $result.Action = 'Eligible'
            return $result
        }
        if (!$cleaning) {
            $writer = [IO.File]::Open($cleaningPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
            try {
                $bytes = [Text.Encoding]::ASCII.GetBytes($signature)
                $writer.Write($bytes, 0, $bytes.Length)
                $writer.Flush()
            } finally {
                $writer.Dispose()
            }
            $deletionStarted = $true
        }

        # Delete each recorded item's literal path. Never descend during deletion or remove extra entries.
        foreach ($entry in $inventory | Sort-Object { $_.Path.Length } -Descending) {
            $target = [IO.Path]::GetFullPath((Join-Path $Run $entry.Path))
            if (!$target.StartsWith($Run + '\', [StringComparison]::OrdinalIgnoreCase)) {
                throw 'Review deletion path escaped its run directory.'
            }
            Assert-ReviewDirectory ([IO.Path]::GetDirectoryName($target))
            $item = Get-Item -LiteralPath $target -Force -ErrorAction Stop
            if ($item.LinkType -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                $entry.Directory -ne ($item -is [IO.DirectoryInfo])) {
                throw "Review content changed before deletion: $target"
            }
            if ($entry.Directory) {
                [IO.Directory]::Delete($target, $false)
            } else {
                $stamp = "F:$($item.Length):$($item.CreationTimeUtc.Ticks):$($item.LastWriteTimeUtc.Ticks):"
                if (!$entry.Stamp.StartsWith($stamp, [StringComparison]::Ordinal)) {
                    throw "Review content changed before deletion: $target"
                }
                if ($item.IsReadOnly) { $item.IsReadOnly = $false }
                [IO.File]::Delete($target)
            }
        }
        Assert-ReviewDirectory $Run
        [IO.File]::Delete((Get-ReviewArtifactControlFile $Run $cleaningName))
        [IO.File]::Delete((Get-ReviewArtifactControlFile $Run '.mdharbor-review-artifacts.json'))
        $lease.Dispose()
        $lease = $null
        [IO.File]::Delete((Get-ReviewArtifactControlFile $Run '.mdharbor-review.lock'))
        [IO.Directory]::Delete($Run, $false)
        $result.Action = 'Removed'
    } catch {
        if ($deletionStarted) { $result.Action = 'Incomplete' }
        $result.Reason = $_.Exception.Message
    } finally {
        if ($lease) { $lease.Dispose() }
    }
    return $result
}

<# @brief Enumerate only the checkout's exact review folder names. #>
function Get-ReviewArtifactDirectories([string] $Root) {
    $local = Join-Path $Root '.local'
    if (Test-Path -LiteralPath $local) {
        Assert-ReviewDirectory $local
        Get-ChildItem -LiteralPath $local -Directory -Force -ErrorAction Stop |
            Where-Object { $_.Name -cmatch '^review-[0-9A-F]{32}$' }
    }
}

<# @brief Recognize legacy captures for read-only reporting. #>
function Get-LegacyReviewArtifact([string] $Root, [string] $Run) {
    $result = [pscustomobject]@{
        FixtureId = $null
        RunDirectory = $Run
        State = 'Unknown'
        Action = 'Skipped'
        Reason = ''
        CompletedUtc = $null
    }
    try {
        $id = Get-ReviewArtifactId $Root $Run
        $result.FixtureId = $id
        $expectedRoot = @('Project', 'empty', '.gitconfig', 'ReviewWorkflow.log')
        foreach ($child in Get-ChildItem -LiteralPath $Run -Force -ErrorAction Stop) {
            if ($child.Name -cnotin $expectedRoot -or $child.LinkType -or
                ($child.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Unexpected legacy review contents.' }
        }
        $inputPath = Join-Path $Run "Project/MDHarborTests/$id"
        $outputPath = Join-Path $Run "Project/Saved/MDHarborWorkflow/$id"
        Assert-ReviewDirectory $inputPath
        Assert-ReviewDirectory $outputPath
        $fixture = Get-ReviewArtifactControlFile $inputPath '.fixture'
        $profile = Get-ReviewArtifactControlFile $Run '.gitconfig'
        $log = Get-ReviewArtifactControlFile $Run 'ReviewWorkflow.log'
        if ((Get-Item -LiteralPath $fixture).Length -ne 32 -or (Get-Item -LiteralPath $profile).Length -gt 4096 -or
            (Get-Item -LiteralPath $log).Length -gt 32MB) { throw 'Unexpected legacy review signature size.' }
        $fixtureText = [IO.File]::ReadAllText($fixture)
        $profileText = [IO.File]::ReadAllText($profile)
        $logText = [IO.File]::ReadAllText($log)
        if ($fixtureText -cne $id -or
            $profileText -cnotmatch '(?m)^    name = MDHarbor Review\r?$' -or
            $profileText -cnotmatch '(?m)^    email = review@invalid\r?$' -or
            $profileText -cnotmatch '(?m)^    allow = never\r?$' -or
            $profileText -cnotmatch '(?m)^    hooksPath = \.git/disabled-hooks\r?$' -or
            $logText -cnotmatch 'Test Started\.[^\r\n]*Path=\{MDHarbor\.Slate\.ReviewWorkflow\}' -or
            $logText -cnotmatch 'Test Completed\. Result=\{Success\}[^\r\n]*Path=\{MDHarbor\.Slate\.ReviewWorkflow\}' -or
            $logText -cnotmatch 'Automation Test Queue Empty 1 tests performed\.' -or
            !(Get-ChildItem -LiteralPath $outputPath -File -Filter '*.png' | Where-Object {
                !$_.LinkType -and !($_.Attributes -band [IO.FileAttributes]::ReparsePoint)
            } | Select-Object -First 1)) {
            throw 'Legacy review signature is incomplete.'
        }
        $result.State = 'Legacy'
        $result.Action = 'LegacyReview'
        $result.Reason = 'Recognized capture without a completion inventory'
        $result.CompletedUtc = (Get-Item -LiteralPath $log).LastWriteTimeUtc
    } catch {
        $result.Reason = $_.Exception.Message
    }
    return $result
}
