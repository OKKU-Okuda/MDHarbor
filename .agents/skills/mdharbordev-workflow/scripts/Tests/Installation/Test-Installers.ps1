#Requires -Version 5.1
<#
 @file Test-Installers.ps1
.SYNOPSIS
    Exercise the Mermaid Windows launcher against an isolated Unreal project.
.DESCRIPTION
    No downloads or real project writes. Supply the pinned package to also test
    successful archive installation, cache repair and idempotent verification.
    In Windows PowerShell the test launches the batch file without pwsh on PATH.
.EXAMPLE
    powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbordev-workflow/scripts/Tests/Installation/Test-Installers.ps1 -UseNpmCache
.EXAMPLE
    powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbordev-workflow/scripts/Tests/Installation/Test-Installers.ps1 -ArchivePath ./mermaid-11.14.0.tgz
#>
[CmdletBinding(DefaultParameterSetName='Empty')]
param(
    [Parameter(Mandatory, ParameterSetName='Cache')] [switch] $UseNpmCache,
    [Parameter(Mandatory, ParameterSetName='Archive')] [ValidateNotNullOrEmpty()] [string] $ArchivePath
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ([IO.Path]::DirectorySeparatorChar -ne '\') { throw 'These tests require Windows.' }
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$desktop = $PSVersionTable.PSEdition -eq 'Desktop'
$source = [IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, '../../../../../../Plugins/MDHarbor'))
$integrity = 'GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g=='
$key = [BitConverter]::ToString([Convert]::FromBase64String($integrity)).Replace('-', '').ToLowerInvariant()
$cacheEntry = [IO.Path]::Combine('_cacache/content-v2/sha512', $key.Substring(0, 2), $key.Substring(2, 2), $key.Substring(4))
$renderBat = 'Install-Mermaid.bat'
$scripts = @('Tools/Mermaid/Install-Mermaid.ps1')
$passed = 0
$mockInstalled = $false

<#
 @brief Stop on the first failed invariant without printing local paths or package contents.
#>
function Assert-InstallerTest([bool] $Condition, [string] $Message) {
    if (!$Condition) { throw $Message }
}

<#
 @brief Reject network and redirected paths before reading an archive or creating a fixture.
#>
function Resolve-InstallerTestPath([string] $Path) {
    if ($Path -match '^(?:[\\/]{2}|[a-z]+://|[a-z]:[^\\/])') { throw 'Use a local path for installer tests.' }
    $full = [IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath, $Path))
    $drive = [IO.Path]::GetPathRoot($full)
    if ($drive -notmatch '^[a-z]:[\\/]$' -or [IO.DriveInfo]::new($drive).DriveType -eq [IO.DriveType]::Network) {
        throw 'Installer tests require a local drive.'
    }
    $cursor = $drive
    foreach ($component in $full.Substring($drive.Length).Split([char[]]'\', [StringSplitOptions]::RemoveEmptyEntries)) {
        $cursor = [IO.Path]::Combine($cursor, $component)
        $item = Get-Item -LiteralPath $cursor -Force -ErrorAction SilentlyContinue
        if ($item -and ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Installer tests cannot use a redirected path.'
        }
    }
    if ($full.Length -eq $drive.Length) { return $drive }
    return $full.TrimEnd([char]'\')
}

# Locate only the package requested by the runner. Never launch npm or a downloader.
if ($UseNpmCache) {
    $cache = if ($env:npm_config_cache) { $env:npm_config_cache } else { [IO.Path]::Combine($env:LOCALAPPDATA, 'npm-cache') }
    if ($cache -notmatch '^[a-z]:[\\/]') { throw 'The npm cache must be an absolute local path.' }
    $ArchivePath = [IO.Path]::Combine($cache, $cacheEntry)
}
if ($ArchivePath) {
    $ArchivePath = Resolve-InstallerTestPath $ArchivePath
    Assert-InstallerTest ([IO.File]::Exists($ArchivePath)) 'The local package is missing.'
    Assert-InstallerTest ([IO.FileInfo]::new($ArchivePath).Length -eq 15866602) 'The local package has an unexpected length.'
    Assert-InstallerTest ((Get-FileHash -LiteralPath $ArchivePath -Algorithm SHA512).Hash -ieq $key) 'The local package digest differs.'
}

$parent = Resolve-InstallerTestPath ([IO.Path]::GetTempPath())
$id = [Guid]::NewGuid().ToString('N')
$run = [IO.Path]::Combine($parent, "mdh-install-$id")
$marker = [IO.Path]::Combine($run, '.test-owner')
$privateCache = [IO.Path]::Combine($run, 'isolated npm cache')
$project = [IO.Path]::Combine($run, '日本語 と空白 [A] & (B) !MDH_LITERAL!')
$plugin = [IO.Path]::Combine($project, 'Plugins', 'MDHarbor')
$mermaid = [IO.Path]::Combine($plugin, 'Resources/ThirdParty/mermaid')

<#
 @brief Copy an allowlisted fixture file to a new destination without overwriting another file.
#>
function Copy-InstallerFixture([string] $From, [string] $To) {
    $target = [IO.Path]::GetFullPath($To)
    Assert-InstallerTest ($target.StartsWith("$run\", [StringComparison]::OrdinalIgnoreCase)) 'Invalid test destination.'
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
    [IO.File]::Copy($From, $target, $false)
}

<#
 @brief Replace only the downloader factory in a disposable copy. A test can never contact npm.
#>
function Set-InstallerTestRegistry {
    $path = [IO.Path]::Combine($plugin, $scripts[0])
    $sourceText = [IO.File]::ReadAllText($path, $utf8)
    $tokens = $errors = $null
    $tree = [Management.Automation.Language.Parser]::ParseInput($sourceText, [ref]$tokens, [ref]$errors)
    $factory = $tree.Find({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -ceq 'New-MermaidHttpClient'
    }, $true)
    Assert-InstallerTest (!$errors.Count -and $null -ne $factory) 'Could not isolate the installer downloader.'
    foreach ($rule in @('AllowAutoRedirect = $false', 'UseCookies = $false', 'UseDefaultCredentials = $false',
                         'MaxResponseContentBufferSize = $archiveSize')) {
        Assert-InstallerTest ($factory.Extent.Text.Contains($rule)) 'Review the HTTPS client restrictions.'
    }

    # The production HTTP request and integrity code receive real .NET response objects backed by memory.
    $offline = @'
function New-MermaidHttpClient {
    Add-Type -AssemblyName System.Net.Http
    $fake = [pscustomobject]@{}
    $fake | Add-Member -MemberType ScriptMethod -Name Dispose -Value {}
    $fake | Add-Member -MemberType ScriptMethod -Name GetAsync -Value {
        param([Uri] $Uri)
        Write-Host 'MDH_FAKE_FETCH'
        if ($Uri.AbsoluteUri -cne 'https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz') {
            throw 'Unexpected registry URI.'
        }
        $response = [Net.Http.HttpResponseMessage]::new([Net.HttpStatusCode]::OK)
        $response.RequestMessage = [Net.Http.HttpRequestMessage]::new([Net.Http.HttpMethod]::Get, $Uri)
        $payload = [byte[]]::new(16)
        switch ($env:MDH_TEST_RESPONSE) {
            'Redirect' { $response.StatusCode = [Net.HttpStatusCode]::Redirect }
            'WrongOrigin' { $response.RequestMessage.RequestUri = [Uri]'https://example.invalid/elsewhere' }
            'Corrupt' { $payload = [byte[]]::new(15866602) }
            'Truncated' { }
            'Success' { $payload = [IO.File]::ReadAllBytes($env:MDH_TEST_PACKAGE) }
            default { throw 'Unexpected network request.' }
        }
        $response.Content = [Net.Http.ByteArrayContent]::new($payload)
        $completion = [Threading.Tasks.TaskCompletionSource[Net.Http.HttpResponseMessage]]::new()
        $completion.SetResult($response)
        return $completion.Task
    }
    return $fake
}
'@
    $text = $sourceText.Substring(0, $factory.Extent.StartOffset) + $offline + $sourceText.Substring($factory.Extent.EndOffset)
    Assert-InstallerTest ($text -notmatch 'HttpClient(Handler)?\]::new|Invoke-WebRequest|Invoke-RestMethod|WebClient') 'A network client remains in the fixture.'
    [IO.File]::WriteAllText($path, $text, $utf8)
    $script:mockInstalled = $true
}

<#
 @brief Run only a packaged launcher under cmd with autorun and delayed expansion disabled.
#>
function Test-InstallerLaunch {
    param(
        [string] $Name,
        [ValidateSet('Install-Mermaid.bat')] [string] $Batch,
        [string[]] $Options,
        [int] $ExitCode,
        [string] $Expected,
        [switch] $WithoutPwsh,
        [ValidateSet('None','Redirect','WrongOrigin','Truncated','Corrupt','Success')] [string] $RegistryCase = 'None'
    )
    $process = [Diagnostics.Process]::new()
    try {
        $start = $process.StartInfo
        $start.FileName = [IO.Path]::Combine([Environment]::SystemDirectory, 'cmd.exe')
        $start.WorkingDirectory = $run
        $start.UseShellExecute = $false
        $start.CreateNoWindow = $true
        $start.RedirectStandardInput = $true
        $start.RedirectStandardOutput = $true
        $start.RedirectStandardError = $true
        $start.Environment['npm_config_cache'] = $privateCache
        $start.Environment['POWERSHELL_TELEMETRY_OPTOUT'] = '1'
        $start.Environment['POWERSHELL_UPDATECHECK'] = 'Off'
        $start.Environment['NO_COLOR'] = '1'
        $start.Environment['MDH_LITERAL'] = 'must remain unexpanded'
        $start.Environment['ERRORLEVEL'] = '999'
        if ($Batch -eq $renderBat -and ('-AllowDownload' -in $Options -or !$Options.Count)) {
            Assert-InstallerTest $mockInstalled 'The test server must be active before enabling a simulated download.'
        }
        $start.Environment['MDH_TEST_RESPONSE'] = $RegistryCase
        if ($RegistryCase -eq 'Success') { $start.Environment['MDH_TEST_PACKAGE'] = $ArchivePath }
        # Keep only standard Windows tools. A developer's installed pwsh must not mask a broken fallback.
        if ($WithoutPwsh -or $desktop) { $start.Environment['PATH'] = [Environment]::SystemDirectory }
        # Only fixed environment variable names appear in the command string.
        $tokens = @([IO.Path]::Combine($plugin, $Batch)) + $Options
        $arguments = for ($i = 0; $i -lt $tokens.Count; $i++) {
            if ($tokens[$i] -match '["\r\n]') { throw 'Invalid launcher argument.' }
            $start.Environment["MDH_TEST_ARG_$i"] = $tokens[$i]
            '"%MDH_TEST_ARG_' + $i + '%"'
        }
        $start.Arguments = '/d /v:off /s /c "' + ($arguments -join ' ') + '"'
        $null = $process.Start()
        $process.StandardInput.Close()
        $out = $process.StandardOutput.ReadToEndAsync()
        $err = $process.StandardError.ReadToEndAsync()
        if (!$process.WaitForExit(45000)) {
            if ($desktop) { $process.Kill() } else { $process.Kill($true) }
            $process.WaitForExit()
            throw "$Name timed out."
        }
        $output = $out.GetAwaiter().GetResult() + $err.GetAwaiter().GetResult()
        Assert-InstallerTest ($process.ExitCode -eq $ExitCode) "$Name returned $($process.ExitCode), expected $ExitCode."
        Assert-InstallerTest ($output -match $Expected) "$Name did not report the expected outcome."
        Assert-InstallerTest ($output -notmatch 'MDH_INJECTION_SENTINEL') "$Name reinterpreted an argument."
        $expectedFetches = if ($RegistryCase -eq 'None') { 0 } else { 1 }
        Assert-InstallerTest ([regex]::Matches($output, 'MDH_FAKE_FETCH').Count -eq $expectedFetches) "$Name requested an unexpected number of downloads."
        $script:passed++
        Write-Verbose "PASS $Name"
    } finally {
        $process.Dispose()
    }
}

<#
 @brief Verify the installed files independently of the installer's diagnostics.
#>
function Assert-MermaidInstallation {
    $hashes = @{
        'LICENSE' = 'ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80'
        'mermaid.min.js' = '217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87'
    }
    Assert-InstallerTest (@(Get-ChildItem -LiteralPath $mermaid -Force).Count -eq 2) 'Unexpected runtime output files.'
    foreach ($file in $hashes.Keys) {
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath ([IO.Path]::Combine($mermaid, $file))).Hash
        Assert-InstallerTest ($actual -ieq $hashes[$file]) 'Unexpected installed runtime content.'
    }
}

Assert-InstallerTest (![IO.File]::Exists($run) -and ![IO.Directory]::Exists($run)) 'The unique fixture directory already exists.'
$null = [IO.Directory]::CreateDirectory($run)
[IO.File]::WriteAllText($marker, $id, $utf8)
try {
    foreach ($relative in @($renderBat) + $scripts) {
        Copy-InstallerFixture ([IO.Path]::Combine($source, $relative)) ([IO.Path]::Combine($plugin, $relative))
    }
    [IO.File]::WriteAllText([IO.Path]::Combine($project, 'Example.uproject'), '{}', $utf8)
    [IO.File]::WriteAllText([IO.Path]::Combine($plugin, 'MDHarbor.uplugin'), '{}', $utf8)
    Test-InstallerLaunch 'Verify a fixed installation without pwsh on PATH' $renderBat @('-NoPause','-Check') 1 'Preview runtime not installed' -WithoutPwsh
    Test-InstallerLaunch 'Conflicting Mermaid modes' $renderBat @('-NoPause','-Check','-FromCache') 2 'Usage'
    Test-InstallerLaunch 'Reject a second file' $renderBat @('-NoPause','first.tgz','second.tgz') 2 'Usage'
    Test-InstallerLaunch 'Reject a network path' $renderBat @('-NoPause','\\invalid\test.tgz') 2 'Usage'
    Test-InstallerLaunch 'Reject a URL before launching PowerShell' $renderBat @('-NoPause','https://invalid/package.tgz') 2 'Usage'
    Test-InstallerLaunch 'Empty renderer check' $renderBat @('-Check','-NoPause') 1 'Preview runtime not installed'
    Test-InstallerLaunch 'No automatic downloads' $renderBat @('-NoPause') 1 'was not found in the local cache'
    $badDrop = [IO.Path]::Combine($run, '破損 [1] & (2) !MDH_LITERAL!.tgz')
    [IO.File]::WriteAllText($badDrop, 'Invalid package', $utf8)
    Test-InstallerLaunch 'Reject a corrupted dropped archive' $renderBat @($badDrop, '-NoPause') 1 'Expected the unmodified'
    Assert-InstallerTest (![IO.Directory]::Exists($mermaid)) 'A failed renderer check wrote files.'

    # Network-capable switches are exercised only after the disposable downloader has been replaced.
    Set-InstallerTestRegistry
    Test-InstallerLaunch 'Reject conflicting online and offline modes' $renderBat @('-NoPause','-AllowDownload','-FromCache') 2 'Usage'
    Test-InstallerLaunch 'Do not accept redirected input as download consent' $renderBat @() 1 'No interactive console'
    Test-InstallerLaunch 'Cache-only setup remains offline on a miss' $renderBat @('-FromCache','-NoPause') 1 'was not found in the local cache'
    foreach ($case in 'Redirect','WrongOrigin','Truncated','Corrupt') {
        $reason = switch ($case) {
            'Truncated' { 'Unexpected Mermaid download size' }
            'Corrupt' { 'recorded npm integrity' }
            default { 'unexpected status or location' }
        }
        Test-InstallerLaunch "Reject a $case registry response" $renderBat @('-AllowDownload','-NoPause') 1 $reason -RegistryCase $case
        Assert-InstallerTest (![IO.Directory]::Exists($mermaid)) 'An invalid response created files.'
    }
    $cachePath = [IO.Path]::Combine($privateCache, $cacheEntry)
    Copy-InstallerFixture $badDrop $cachePath
    Test-InstallerLaunch 'Never replace a corrupt cache entry with a download' $renderBat @('-AllowDownload','-NoPause') 1 'Expected the unmodified'
    Remove-Item -LiteralPath $cachePath
    $null = [IO.Directory]::CreateDirectory($mermaid)
    $scriptFile = [IO.Path]::Combine($mermaid, 'mermaid.min.js')
    $notice = [IO.Path]::Combine($mermaid, 'LICENSE')
    [IO.File]::WriteAllText($scriptFile, 'Local renderer', $utf8)
    Test-InstallerLaunch 'Protect a local renderer' $renderBat @('-NoPause') 1 'Unexpected mermaid.min.js'
    Test-InstallerLaunch 'Refuse a conflicting renderer before download' $renderBat @('-NoPause','-AllowDownload') 1 'Unexpected mermaid.min.js'
    Assert-InstallerTest (![IO.File]::Exists($notice) -and [IO.File]::ReadAllText($scriptFile, $utf8) -ceq 'Local renderer') 'Renderer conflict caused a partial install.'
    Remove-Item -LiteralPath $scriptFile

    if ($ArchivePath) {
        $drop = [IO.Path]::Combine($run, '導入 [1] & (2) !MDH_LITERAL!.tgz')
        Copy-InstallerFixture $ArchivePath $drop
        # A preview may validate the tarball but must never leave even the notice in the installation.
        $preview = & ([IO.Path]::Combine($plugin, $scripts[0])) -ArchivePath $drop -WhatIf
        Assert-InstallerTest ($preview.Status -eq 'Preview' -and ![IO.File]::Exists($scriptFile) -and ![IO.File]::Exists($notice)) 'A preview changed the renderer.'
        $passed++
        Write-Verbose 'PASS Preview a verified installation without writing files'
        Test-InstallerLaunch 'Install from a simulated npm response' $renderBat @('-AllowDownload','-NoPause') 0 'Installed' -RegistryCase Success
        Assert-MermaidInstallation
        Test-InstallerLaunch 'Reuse an installed pair before download' $renderBat @('-AllowDownload','-NoPause') 0 'Verified'
        Remove-Item -LiteralPath $scriptFile, $notice
        # A single argument matches Explorer drag and drop. Closing stdin also exercises the pause path.
        Test-InstallerLaunch 'Install from an Explorer-style drop' $renderBat @($drop) 0 'Installed'
        Assert-MermaidInstallation
        Test-InstallerLaunch 'Verify an installed renderer without cache' $renderBat @('-NoPause','-Check') 0 'Verified'
        Test-InstallerLaunch 'Accept a relative archive path' $renderBat @('-ArchivePath',[IO.Path]::GetFileName($drop),'-NoPause') 0 'Verified'
        Copy-InstallerFixture $ArchivePath ([IO.Path]::Combine($privateCache, $cacheEntry))
        $stamp = [IO.File]::GetLastWriteTimeUtc($notice)
        Remove-Item -LiteralPath $scriptFile
        Test-InstallerLaunch 'Repair a missing script using only the private cache' $renderBat @('-NoPause') 0 'Installed'
        Assert-MermaidInstallation
        Assert-InstallerTest ([IO.File]::GetLastWriteTimeUtc($notice) -eq $stamp) 'The valid notice was overwritten.'
        Remove-Item -LiteralPath $scriptFile
        Test-InstallerLaunch 'Prefer cache before an approved registry request' $renderBat @('-AllowDownload','-NoPause') 0 'Installed'
        Assert-MermaidInstallation
        Test-InstallerLaunch 'Reuse an installed pair' $renderBat @('-FromCache','-NoPause') 0 'Verified'
        # A partially removed notice must not leave the card in an unverifiable state.
        $scriptStamp = [IO.File]::GetLastWriteTimeUtc($scriptFile)
        Remove-Item -LiteralPath $notice
        Test-InstallerLaunch 'Check refuses a missing notice' $renderBat @('-Check','-NoPause') 1 'Preview runtime not installed'
        Assert-InstallerTest (![IO.File]::Exists($notice)) 'Verification recreated a missing notice.'
        Test-InstallerLaunch 'Restore only the missing notice' $renderBat @('-NoPause','-FromCache') 0 'Installed'
        Assert-MermaidInstallation
        Assert-InstallerTest ([IO.File]::GetLastWriteTimeUtc($scriptFile) -eq $scriptStamp) 'A valid script was overwritten during repair.'
        # Change one byte without changing the length to exercise the independent digest checks.
        $damaged = [IO.File]::ReadAllBytes($drop)
        $damaged[0] = $damaged[0] -bxor 1
        [IO.File]::WriteAllBytes($drop, $damaged)
        Test-InstallerLaunch 'Reject an altered archive of the expected size' $renderBat @('-NoPause',$drop) 1 'recorded npm integrity'
        Assert-MermaidInstallation
        $edited = [IO.File]::ReadAllBytes($notice)
        $edited[0] = $edited[0] -bxor 1
        [IO.File]::WriteAllBytes($notice, $edited)
        Test-InstallerLaunch 'Protect an altered license of the expected size' $renderBat @('-NoPause') 1 'Unexpected LICENSE'
        Assert-InstallerTest ([IO.File]::ReadAllBytes($notice)[0] -eq $edited[0]) 'The changed notice was replaced.'
    } else {
        Write-Warning 'Skipped archive installation. Pass -UseNpmCache or -ArchivePath to include those cases.'
    }
    # Match the other offline suites so a caller can verify the count without parsing console messages.
    [pscustomobject]@{ passed = $true; checks = $passed; archive = [bool]$ArchivePath; network = $false }
} finally {
    # Remove only the exact directory created above after confirming its location, ownership and contents.
    $resolved = (Resolve-Path -LiteralPath $run).ProviderPath
    if ($resolved -ine $run -or [IO.Path]::GetDirectoryName($resolved) -ine $parent -or
        [IO.Path]::GetFileName($resolved) -cne "mdh-install-$id" -or
        ((Get-Item -LiteralPath $resolved -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        [IO.File]::ReadAllText($marker, $utf8) -cne $id) {
        throw 'Unexpected fixture root. Cleanup stopped.'
    }
    foreach ($item in Get-ChildItem -LiteralPath $resolved -Force -Recurse) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Unexpected link. Cleanup stopped.' }
    }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
