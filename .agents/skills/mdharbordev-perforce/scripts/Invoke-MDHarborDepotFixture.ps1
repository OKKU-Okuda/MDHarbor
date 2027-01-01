#Requires -Version 5.1
<#
 @file Invoke-MDHarborDepotFixture.ps1
.SYNOPSIS
    Verify one passive sheet check and one explicit update with UE 5.9 and a disposable loopback p4d.
.DESCRIPTION
    Opt-in Windows test for a Win64 Development Editor build. Requires Git for Windows, the standard
    Windows p4.exe and p4d.exe installations, and Get-NetTCPConnection. The review preparer creates
    a separate checkout and local Git history. Two temporary Perforce clients share one new depot.
    No server, user or existing client can be selected. Clean up successful copies after checking the logs.
.PARAMETER KeepArtifacts
    Retain the disposable project, local depot and logs for inspection.
.PARAMETER EngineRoot
    Local UE 5.9 installation or Engine directory. Defaults to UE_5_9_ROOT or the standard installation.
.PARAMETER LineEnd
    Reader workspace line endings. Use win for CRLF or unix for LF. The writer always uses LF.
.EXAMPLE
    ./Invoke-MDHarborDepotFixture.ps1 -EngineRoot $env:UE_5_9_ROOT
.EXAMPLE
    ./Invoke-MDHarborDepotFixture.ps1 -LineEnd unix
#>
[CmdletBinding()]
param(
    [string] $EngineRoot = $env:UE_5_9_ROOT,
    [ValidateSet('win', 'unix')] [string] $LineEnd = 'win',
    [switch] $KeepArtifacts
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ([IO.Path]::DirectorySeparatorChar -ne [char]92) { throw 'This test requires Windows.' }
$LineEnd = $LineEnd.ToLowerInvariant()
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$lf = [string][char]10
$readerNewline = if ($LineEnd -ceq 'win') { [string][char]13 + $lf } else { $lf }
# Code points keep the script ASCII for Windows PowerShell 5.1 while both sheets exercise Japanese UTF-8.
$rangeCheck = -join ([char[]]@(0x5C04, 0x7A0B, 0x3092, 0x78BA, 0x8A8D, 0x3002))
$testName = 'MDHarborPerforce.OpenSheet'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..')).TrimEnd('\')
$prepare = Join-Path $root '.agents/skills/mdharbordev-workflow/scripts/Verification/Test-MDHarborReviewWorkflow.ps1'
$clientExe = Join-Path $env:ProgramFiles 'Perforce/p4.exe'
$serverExe = Join-Path $env:ProgramFiles 'Perforce/Server/p4d.exe'

<#
 @brief Restrict all inputs and generated files to ordinary local paths.
#>
function Assert-PrivateDirectory([string] $Path) {
    if ($Path -notmatch '^[A-Z]:[\\/]' -or [IO.DriveInfo]::new([IO.Path]::GetPathRoot($Path)).DriveType -ne 'Fixed') {
        throw 'The fixture requires a local fixed drive.'
    }
    for ($node = [IO.DirectoryInfo]::new($Path); $node; $node = $node.Parent) {
        if (!$node.Exists -or ($node.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Refusing a missing or redirected directory: $Path"
        }
    }
}

<#
 @brief Create one UTF-8 fixture file without replacing an earlier file.
#>
function Write-NewFixtureFile([string] $Path, [string] $Body) {
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try {
        $bytes = $utf8.GetBytes($Body)
        $stream.Write($bytes, 0, $bytes.Length)
    } finally { $stream.Dispose() }
}

<#
 @brief Arguments never pass through a shell. Preserve the quotes around UE switch values containing spaces.
#>
function ConvertTo-PrivateArgument([string] $Value) {
    if (!$Value -or $Value -match '["\r\n]' -or $Value.EndsWith('\')) { throw 'Unsafe process argument.' }
    if ($Value -notmatch '\s') { return $Value }
    if ($Value -match '^(-[A-Za-z]+)=(.+)$') { return $Matches[1] + '="' + $Matches[2] + '"' }
    return '"' + $Value + '"'
}

<#
 @brief Only the launched process receives these settings. No p4 set, login, service lookup or settings import.
#>
function New-PrivateProcess([string] $Program, [string[]] $Arguments, [string] $Client, [string] $WorkingDir) {
    $info = [Diagnostics.ProcessStartInfo]::new()
    $info.FileName = $Program
    $info.WorkingDirectory = $WorkingDir
    $info.Arguments = ($Arguments | ForEach-Object { ConvertTo-PrivateArgument $_ }) -join ' '
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = [Text.Encoding]::UTF8
    $info.StandardErrorEncoding = [Text.Encoding]::UTF8
    $vars = $info.EnvironmentVariables
    foreach ($key in @($vars.Keys)) {
        if ($key -match '^(P4|GIT_|GCM_|SSH_)') { $vars.Remove($key) }
    }
    $privateEnv = @{
        HOME = $profileDir; USERPROFILE = $profileDir; XDG_CONFIG_HOME = $profileDir
        TEMP = $tempDir; TMP = $tempDir; P4TMP = $tempDir
        P4PORT = $endpoint; P4USER = $user; P4CLIENT = $Client; P4HOST = $hostName
        P4ENVIRO = "$profileDir\enviro"; P4CONFIG = ".private-$id"; P4IGNORE = "mdh-$id.ignore"
        P4TICKETS = "$profileDir\tickets"; P4TRUST = "$profileDir\trust"
        P4PASSWD = ''; P4LOGINSSO = ''; P4AUTH = ''; P4TARGET = ''
        GIT_CONFIG_GLOBAL = "$profileDir\gitconfig"; GIT_CONFIG_NOSYSTEM = '1'
        GIT_CEILING_DIRECTORIES = $run; GIT_ALLOW_PROTOCOL = 'none'; GIT_NO_LAZY_FETCH = '1'
        GIT_TERMINAL_PROMPT = '0'; GCM_INTERACTIVE = 'never'
    }
    foreach ($key in $privateEnv.Keys) { $vars[$key] = $privateEnv[$key] }
    return $info
}

<#
 @brief Verify ownership before issuing any command, including admin stop. Never probe a different endpoint.
#>
function Test-PrivateListener {
    if (!$server -or $server.HasExited) { return $false }
    $owned = @(Get-NetTCPConnection -OwningProcess $server.Id -State Listen -ErrorAction SilentlyContinue)
    if ($owned.Count -ne 1 -or $owned[0].LocalAddress -cne '127.0.0.1' -or $owned[0].LocalPort -ne $port) {
        return $false
    }
    # Reject a second listener on the port, even if the dedicated process still owns a socket.
    $bound = @(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue)
    return $bound.Count -eq 1 -and $bound[0].LocalAddress -ceq '127.0.0.1' -and
        $bound[0].OwningProcess -eq $server.Id -and !$server.HasExited
}

<#
 @brief Run one bounded CLI command on a verified private endpoint and a generated client.
#>
function Invoke-FixtureP4([string] $Client, [string[]] $Arguments, [string] $Body = '') {
    if ($Client -cnotin @($reader, $writer) -or !(Test-PrivateListener)) {
        throw 'The private p4d is not the exclusive listener on the chosen loopback port.'
    }
    $cwd = if ($Client -ceq $reader) { $project } else { $writerRoot }
    $options = @('-p', $endpoint, '-u', $user, '-c', $Client, '-H', $hostName, '-d', $cwd)
    $info = New-PrivateProcess $clientExe ($options + $Arguments) $Client $cwd
    $info.RedirectStandardInput = $true
    $child = [Diagnostics.Process]::Start($info)
    try {
        $stdout = $child.StandardOutput.ReadToEndAsync()
        $stderr = $child.StandardError.ReadToEndAsync()
        if ($Body) {
            $bytes = $utf8.GetBytes($Body)
            $child.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
        }
        $child.StandardInput.Close()
        if (!$child.WaitForExit(30000)) {
            # Limit cleanup to the p4 CLI we started for this one command, never an editor or a pre-existing client.
            if (!$child.HasExited) { $child.Kill() }
            $null = $child.WaitForExit(5000)
            throw "The fixture p4 $($Arguments[0]) command exceeded 30 seconds."
        }
        if (!$stdout.Wait(5000) -or !$stderr.Wait(5000)) { throw 'Fixture p4 output did not close.' }
        $outText = $stdout.GetAwaiter().GetResult()
        $errText = $stderr.GetAwaiter().GetResult()
        if ($child.ExitCode -ne 0) {
            throw "Fixture p4 $($Arguments[0]) failed ($($child.ExitCode)): $errText $outText"
        }
        return $outText
    } finally { $child.Dispose() }
}

<#
 @brief Map only the disposable review document into an explicitly chosen client root.
#>
function New-FixtureClient([string] $Client, [string] $Base, [string] $NewlineMode) {
    $form = @(
        "Client: $Client", "Owner: $user", "Host: $hostName", "Root: $Base",
        'Options: noallwrite noclobber nocompress unlocked nomodtime normdir', "LineEnd: $NewlineMode",
        'View:', ("    //depot/fixture/... //$Client/MDHarborDocs/Review/...")
    ) -join $lf
    $null = Invoke-FixtureP4 $Client @('client', '-i') ($form + $lf)
}

<#
 @brief Construct a two-line UTF-8 example with Japanese text and a terminal newline.
#>
function Get-FixtureBody([string] $Language, [int] $Revision) {
    return "# P4 $Language revision $Revision" + $lf + $rangeCheck + $lf
}

<#
 @brief Check the exact bytes and provider revisions without syncing, opening or editing the reader file.
#>
function Assert-ReaderFile([string] $Leaf, [int] $Have, [int] $Head, [string] $Expected) {
    $path = Join-Path $readerSpec $Leaf
    $Expected = $Expected.Replace($lf, $readerNewline)
    Assert-PrivateDirectory ([IO.Path]::GetDirectoryName($path))
    $file = Get-Item -LiteralPath $path -Force
    if ($file -isnot [IO.FileInfo] -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or !$file.IsReadOnly) {
        throw "Expected an ordinary read-only file for $Leaf."
    }
    $state = Invoke-FixtureP4 $reader @('-ztag', 'fstat', '-T', 'haveRev,headRev,action', $path)
    if ($state -notmatch "(?m)^\.\.\. haveRev $Have\r?$" -or $state -notmatch "(?m)^\.\.\. headRev $Head\r?$" -or
        $state -match '(?m)^\.\.\. action ' -or ![IO.File]::Exists($path) -or
        [Convert]::ToBase64String([IO.File]::ReadAllBytes($path)) -cne [Convert]::ToBase64String($utf8.GetBytes($Expected))) {
        throw "Unexpected state, checkout or bytes for $Leaf (expected have $Have, head $Head): $state"
    }
}

<#
 @brief Keep the second translation and the document manifest at the first revision.
#>
function Assert-FixtureRevisions([int] $EnglishHave) {
    Assert-ReaderFile 'spec.json' 1 1 $manifest
    Assert-ReaderFile 'Sheets/Check.ja.md' 1 2 (Get-FixtureBody 'ja' 1)
    Assert-ReaderFile 'Sheets/Check.en.md' $EnglishHave 2 (Get-FixtureBody 'en' $EnglishHave)
}

<#
 @brief Run the offscreen UE test with a deadline, retaining its output for the joint log check.
#>
function Invoke-FixtureEditor {
    if (!(Test-PrivateListener)) { throw 'Lost the private loopback listener before editor startup.' }
    $arguments = @(
        $descriptor, '/Engine/Maps/Entry', '-Unattended', '-RenderOffscreen', '-NoSplash', '-NoLiveCoding',
        '-MDHarborTestRendering', '-AllowCommandletRendering', '-NoSound', '-NoPause', '-NoCrashDialog',
        '-NoAutoLoadEditorStartupLevel', '-NoAnalytics', '-ResX=1660', '-ResY=1030', '-ForceRes', '-culture=en',
        "-MDHarborP4Fixture=$id", '-SCCProvider=Perforce', "-P4Port=$endpoint", "-P4User=$user",
        "-P4Client=$reader", "-P4Host=$hostName", "-UserDir=$profileDir", '-ForceUseProjectForEngineSavedDir',
        '-NoWrite', "-GameUserSettingsIni=$profileDir\GameUserSettings.ini",
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        '-ini:Engine:[/Script/Engine.AutomationTestSettings]:DefaultInteractiveFramerateDuration=0.5',
        '-stdout', '-FullStdOutLogOutput', '-UTF8Output', "-ExecCmds=Automation Now;RunTests $testName",
        '-TestExit=Automation Test Queue Empty'
    )
    $info = New-PrivateProcess $editorExe $arguments $reader $project
    # Drain both pipes while UE runs. Waiting for a newline before enforcing the deadline could
    # strand p4d during startup, on a blocked provider or after the automation queue has finished.
    $stream = [IO.File]::Open($logPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::Read)
    $child = $null
    try {
        $child = [Diagnostics.Process]::Start($info)
        $stderr = $child.StandardError.ReadToEndAsync()
        $stdout = $child.StandardOutput.BaseStream.CopyToAsync($stream)
        if (!$child.WaitForExit(600000)) {
            throw "Offscreen UE PID $($child.Id) exceeded 10 minutes. Inspect $logPath. No editor was forced to close."
        }
        if (!$stdout.Wait(5000) -or !$stderr.Wait(5000)) {
            throw "Offscreen UE PID $($child.Id) did not close its output. Inspect $logPath."
        }
        $diagnostics = $stderr.GetAwaiter().GetResult()
        if ($diagnostics) {
            $bytes = $utf8.GetBytes($lf + $diagnostics + $lf)
            $stream.Write($bytes, 0, $bytes.Length)
        }
        if ($child.ExitCode -ne 0) { throw "UE test failed with exit $($child.ExitCode). Inspect $logPath." }
    } finally {
        $stream.Dispose()
        if ($child) { $child.Dispose() }
    }
}

if (!$EngineRoot) { $EngineRoot = Join-Path $env:ProgramFiles 'Epic Games/UE_5.9' }
Assert-PrivateDirectory $EngineRoot
$EngineRoot = [IO.Path]::GetFullPath($EngineRoot)
if ([IO.Directory]::Exists((Join-Path $EngineRoot 'Engine/Build'))) { $EngineRoot = Join-Path $EngineRoot 'Engine' }
$editorExe = Join-Path $EngineRoot 'Binaries/Win64/UnrealEditor.exe'
foreach ($exe in $serverExe, $clientExe, $editorExe, $prepare) {
    Assert-PrivateDirectory ([IO.Path]::GetDirectoryName($exe))
    $item = Get-Item -LiteralPath $exe -ErrorAction Stop
    if ($item -isnot [IO.FileInfo] -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Use a local, regular executable.'
    }
}
$null = Get-Command Get-NetTCPConnection -ErrorAction Stop
. (Join-Path (Split-Path -Parent $prepare) 'ReviewArtifactStorage.ps1')
# Take over the prepared checkout before the review runner's ordinary success cleanup.
$result = & $prepare -Culture en -PrepareOnly -KeepArtifacts -EngineRoot $EngineRoot
$id = [string]$result.FixtureId
$run = [IO.Path]::GetFullPath($result.RunDirectory)
$project = Join-Path $run 'Project'
$descriptor = Join-Path $project 'MDHarborSample.uproject'
$markerDir = Join-Path $project "MDHarborTests/$id"
$readerSpec = Join-Path $project 'MDHarborDocs/Review'
$logPath = Join-Path $run 'PerforceOpenSheet.log'
if (!$result.Prepared -or $result.EditorRan -or $id -cnotmatch '^[A-F0-9]{32}$' -or
    $run -ine [IO.Path]::GetFullPath((Join-Path $root ".local/review-$id")) -or $run -match '[@*#%]|\.\.\.' -or
    $descriptor -ine [IO.Path]::GetFullPath($result.Project) -or (Test-Path -LiteralPath $readerSpec)) {
    throw 'Expected a newly prepared disposable checkout without a Review document.'
}
Assert-PrivateDirectory $markerDir
Assert-PrivateDirectory (Join-Path $project 'MDHarborDocs')
if ([IO.File]::ReadAllText((Join-Path $markerDir '.fixture'), $utf8) -cne $id) { throw 'Invalid fixture marker.' }

$privateDir = Join-Path $run 'PrivateP4'
$lease = Open-ReviewArtifactLease -Root $root -Run $run
try {
    $serverLog = Join-Path $privateDir 'server.log'
    $database = Join-Path $privateDir 'Database'
    $writerRoot = Join-Path $privateDir 'Writer'
    $writerSpec = Join-Path $writerRoot 'MDHarborDocs/Review'
    $writerSheets = Join-Path $writerSpec 'Sheets'
    $profileDir = Join-Path $privateDir 'Profile'
    $tempDir = Join-Path $profileDir 'Temp'
    $configDir = Join-Path $profileDir 'Saved/Config/WindowsEditor'
    $null = New-Item -ItemType Directory -Path $privateDir -ErrorAction Stop
    foreach ($folder in $database, $writerSheets, $tempDir, $configDir) {
        $null = [IO.Directory]::CreateDirectory($folder)
        Assert-PrivateDirectory $folder
    }
    foreach ($file in 'enviro', 'gitconfig') { Write-NewFixtureFile (Join-Path $profileDir $file) '' }
    $user = "mdh_$id"
    $reader = "mdh_read_$id"
    $writer = "mdh_write_$id"
    $hostName = "mdh_host_$id"

    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    try {
        $listener.ExclusiveAddressUse = $true
        $listener.Start()
        $port = $listener.LocalEndpoint.Port
    } finally { $listener.Stop() }
    $endpoint = "127.0.0.1:$port"
    Write-NewFixtureFile (Join-Path $markerDir '.p4fixture') $endpoint
    $settings = @(
        '[SourceControl.SourceControlSettings]', 'UseGlobalSettings=False', 'Provider=Perforce', '',
        '[PerforceSourceControl.PerforceSourceControlSettings]', 'UseP4Config=False',
        "Port=$endpoint", "UserName=$user", "Workspace=$reader", "HostOverride=$hostName", ''
    ) -join $lf
    Write-NewFixtureFile (Join-Path $configDir 'SourceControlSettings.ini') $settings
    $manifest = ([ordered]@{
        id = 'Review'; title = 'Perforce sheet check'; folderPath = ''; status = 'Draft'
        owner = 'Local QA'; tags = @(); updatedAt = ''; order = 0; linkedSpecs = @(); attachments = @()
        sheets = @(
            [ordered]@{ id = 'check-en'; title = 'Check (English)'; path = 'Sheets/Check.en.md'; order = 10 },
            [ordered]@{ id = 'check-ja'; title = 'Check (Japanese)'; path = 'Sheets/Check.ja.md'; order = 20 }
        )
    } | ConvertTo-Json -Compress -Depth 6) + $lf
    $spec = Join-Path $writerSpec 'spec.json'
    $en = Join-Path $writerSheets 'Check.en.md'
    $ja = Join-Path $writerSheets 'Check.ja.md'
    Write-NewFixtureFile $spec $manifest
    Write-NewFixtureFile $en (Get-FixtureBody 'en' 1)
    Write-NewFixtureFile $ja (Get-FixtureBody 'ja' 1)

    $serverArguments = @('-r', $database, '-p', $endpoint, '-J', "$privateDir\journal", '-L', $serverLog)
    $startInfo = New-PrivateProcess $serverExe $serverArguments $writer $database
    $startInfo.EnvironmentVariables['P4ROOT'] = $database
    $startInfo.EnvironmentVariables['P4LOG'] = $serverLog
    $startInfo.EnvironmentVariables['P4JOURNAL'] = "$privateDir\journal"
    $serverOut = $serverErr = $null
    $server = [Diagnostics.Process]::Start($startInfo)
    try {
        $serverOut = $server.StandardOutput.ReadToEndAsync()
        $serverErr = $server.StandardError.ReadToEndAsync()
        $deadline = [DateTime]::UtcNow.AddSeconds(25)
        while (!(Test-PrivateListener)) {
            if ($server.HasExited -or [DateTime]::UtcNow -gt $deadline) {
                throw "Could not verify ownership of the private loopback port. Inspect $privateDir."
            }
            Start-Sleep -Milliseconds 100
        }
        Write-Host "Dedicated p4d PID $($server.Id), $endpoint. Test log: $logPath"
        New-FixtureClient $writer $writerRoot 'unix'
        New-FixtureClient $reader $project $LineEnd
        $null = Invoke-FixtureP4 $writer @('add', '-t', 'text', $spec, $en, $ja)
        $null = Invoke-FixtureP4 $writer @('submit', '-d', 'Create two check sheets and their manifest')
        $null = Invoke-FixtureP4 $reader @('sync', '//depot/fixture/...#1')
        $null = Invoke-FixtureP4 $writer @('edit', $en, $ja)
        [IO.File]::WriteAllText($en, (Get-FixtureBody 'en' 2), $utf8)
        [IO.File]::WriteAllText($ja, (Get-FixtureBody 'ja' 2), $utf8)
        $null = Invoke-FixtureP4 $writer @('submit', '-d', 'Advance both sheets without changing their manifest')
        Assert-FixtureRevisions 1
        Invoke-FixtureEditor
        Assert-FixtureRevisions 2
        # A unique basename keeps the client isolated while allowing the plugin to create local-only rules.
        # Ask the real Perforce client whether those rules cover a draft and spare the checked-in sheet.
        $library = Join-Path $project 'MDHarborDocs'
        $rules = Join-Path $library "mdh-$id.ignore"
        $rulesFile = Get-Item -LiteralPath $rules -Force
        if ($rulesFile -isnot [IO.FileInfo] -or ($rulesFile.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Expected a regular workspace ignore file.'
        }
        $draft = Join-Path $library '.mdharbor_drafts/Review/check-en.json'
        $sheet = Join-Path $readerSpec 'Sheets/Check.en.md'
        $ignored = Invoke-FixtureP4 $reader @('ignores', '-i', '-v', $draft, $sheet)
        if ($ignored -notmatch "(?im)^.*check-en\.json.*\bignored by\b.*mdh-$id\.ignore" -or
            $ignored -notmatch '(?im)^.*Check\.en\.md.*\bnot ignored\b') {
            throw "Unexpected local Perforce ignore result: $ignored"
        }
    } finally {
        # Only the server object created above is eligible for cleanup, never an editor or an existing service.
        try {
            if (!$server.HasExited -and (Test-PrivateListener)) {
                $null = Invoke-FixtureP4 $writer @('admin', 'stop')
            }
        } finally {
            $forced = $false
            try {
                if (!$server.WaitForExit(15000)) {
                    $forced = $true
                    if (!$server.HasExited) { $server.Kill() }
                    if (!$server.WaitForExit(5000)) { throw 'The private p4d failed to exit after cleanup.' }
                }
                if (!$serverOut -or !$serverErr -or !$serverOut.Wait(5000) -or !$serverErr.Wait(5000)) {
                    throw 'Fixture server output did not close.'
                }
                $messages = $serverOut.GetAwaiter().GetResult() + $serverErr.GetAwaiter().GetResult()
                Write-NewFixtureFile (Join-Path $privateDir 'console.log') $messages
                if ($forced -or $server.ExitCode -ne 0) {
                    throw "Dedicated p4d did not shut down normally. Inspect $privateDir."
                }
            } finally { $server.Dispose() }
        }
    }
    # Inspect the server log only after normal shutdown has flushed every command.
    try {
        # p4d can append localized Windows socket diagnostics in the system code page.
        # Use replacement fallback only in that stream. The exact requested filespec must still match.
        $evidence = & (Join-Path $PSScriptRoot 'Test-MDHarborDepotResult.ps1') -FixtureId $id `
            -EnglishSheet ([IO.Path]::GetFullPath($sheet)) -EditorLines ([IO.File]::ReadLines($logPath, $utf8)) `
            -ServerLines ([IO.File]::ReadLines($serverLog, [Text.Encoding]::UTF8))
    } catch {
        throw "$($_.Exception.Message) Inspect $logPath and $serverLog."
    }

    # Success requires a normal editor and server exit, the exact two syncs and a recovery receipt.
    if (!$KeepArtifacts) {
        Save-ReviewArtifactManifest -Root $root -Run $run -Lease $lease -State Disposable -Kind Depot
    }
} catch {
    # Never offer a timed-out worker's files to the periodic cleaner.
    if (!$KeepArtifacts) {
        try {
            Assert-ReviewArtifactIdle $run $id
            Save-ReviewArtifactManifest -Root $root -Run $run -Lease $lease -State Failed -Kind Depot
        } catch {
            Write-Warning "Keeping the depot for inspection at $run. $($_.Exception.Message)"
        }
    }
    throw
} finally {
    $lease.Dispose()
}

if (!$KeepArtifacts) {
    $cleanup = Invoke-ReviewArtifactCleanup -Root $root -Run $run -Apply
    if ($cleanup.Action -cne 'Removed') { Write-Warning "Depot cleanup: $($cleanup.Action). $($cleanup.Reason)" }
}

[pscustomobject]@{
    Test = $testName
    FixtureId = $id
    ArtifactsRetained = [IO.Directory]::Exists($run)
    RunDirectory = if ([IO.Directory]::Exists($run)) { $run } else { $null }
    TestLog = if ([IO.File]::Exists($logPath)) { $logPath } else { $null }
    ServerLog = if ([IO.File]::Exists($serverLog)) { $serverLog } else { $null }
    SyncRequests = $evidence.SyncRequests
    RecoveryVerified = $evidence.RecoveryVerified
    LineEnd = $LineEnd
    EnglishHave = 2
    JapaneseHave = 1
    ManifestHave = 1
    PrivateDraftIgnored = $true
    ServerStopped = $true
}
