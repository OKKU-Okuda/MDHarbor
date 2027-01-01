#Requires -Version 5.1
<#
 @file Test-McpDispatch.ps1
.SYNOPSIS
    Exercise the client's dispatch rules in memory. No editor or network connection is used.
#>
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

<# @brief Supply repeatable listener snapshots without touching the OS network table. #>
class MDHarborDispatchListenerFixture {
    static [uint32[]] $Owners
    static [int] $Reads
    static [bool] $FailRead

    <# @brief Simulate one complete Windows lookup or its failure. #>
    static [uint32[]] Read() {
        [MDHarborDispatchListenerFixture]::Reads++
        if ([MDHarborDispatchListenerFixture]::FailRead) {
            throw 'The fixture listener table could not be read.'
        }
        return [MDHarborDispatchListenerFixture]::Owners
    }
}

$module = Import-Module (Join-Path $PSScriptRoot '../../../../mdharbor-mcp/scripts/MDHarbor.Mcp.psm1') -PassThru -Force
if (!$module.ExportedFunctions.ContainsKey('Get-MDHarborListenerOwner')) {
    throw 'The current listener owner query is unavailable to verification scripts.'
}
& $module {
    param([type] $readerFixture)

    # UE 5.9 returns this exact text for an editor tool rejected before dispatch.
    $blocked = 'Not run: the Unreal Editor is running a slow task, which blocks editor tools. This call made no changes. ' +
        'The task must finish before this call can run, so wait for it to finish, then retry. Retrying while it runs returns this message again.'
    $probe = @{ calls = 0; applied = 0; delays = [Collections.Generic.List[int]]::new() }
    # The retry contract is the requested backoff, independent of host scheduling delays.
    function Start-Sleep {
        param([int] $Milliseconds)
        $probe.delays.Add($Milliseconds)
    }
    $client = @{ SlowTaskTimeoutSeconds = 5; SlowTaskWaits = 0 }
    $reply = Invoke-HubWhenReady $client {
        $probe.calls++
        if ($probe.calls -eq 1) { throw $blocked }
        $probe.applied++
        return 'complete'
    }
    if ($reply -cne 'complete' -or $probe.calls -ne 2 -or $probe.applied -ne 1 -or $client.SlowTaskWaits -ne 1 -or
        ($probe.delays -join ',') -cne '250') {
        throw 'An explicitly refused request did not apply exactly once.'
    }
    $probe.calls = 0
    $probe.delays.Clear()
    $client.SlowTaskWaits = 0
    $null = Invoke-HubWhenReady $client {
        $probe.calls++
        if ($probe.calls -le 4) { throw $blocked }
    }
    if ($client.SlowTaskWaits -ne 4 -or ($probe.delays -join ',') -cne '250,500,1000,1000') {
        throw 'Slow-task retries must back off and stay bounded.'
    }
    # Every other error could be a partial result. The existing session must not issue another request.
    $checks = 2
    foreach ($failure in @('Transport timed out.', 'The editor closed.', 'Unexpected response ID from Unreal MCP.',
                            ($blocked + ' Unknown state.'), 'An item in the batch failed.', $blocked)) {
        $probe.calls = 0
        $client.SlowTaskWaits = 0
        if ($failure -ceq $blocked) { $client.SlowTaskTimeoutSeconds = 0 }
        $observed = ''
        try {
            $null = Invoke-HubWhenReady $client {
                $probe.calls++
                throw $failure
            }
        } catch { $observed = $_.Exception.Message }
        if ($observed -cne $failure -or $probe.calls -ne 1 -or $client.SlowTaskWaits -ne 0) {
            throw 'A failed operation was replayed or its failure was hidden.'
        }
        $checks++
    }
    # Keep scalar Markdown, singleton arrays and zero-length arrays intact on the inbox Windows host.
    $json = '{"empty":[],"single":[{"name":"\u6587\u66f8\ud83d\udea7"}],"clock":"2026-10-20T11:10:20Z","date":"\/Date(0)\/","path":"\\\/Date(0)\/","nothing":null}'
    $values = ConvertFrom-HubJson $json
    $sample = [string][char]0x6587 + [char]0x66F8 + [char]::ConvertFromUtf32(0x1F6A7)
    if ($values.empty -isnot [array] -or $values.empty.Count -or $values.single -isnot [array] -or $values.single.Count -ne 1) {
        throw 'An empty or singleton array changed shape in transit.'
    }
    if ($values.single[0].name -cne $sample -or $null -ne $values.nothing) { throw 'Unicode text or null did not survive the decoder.' }
    if ($values.clock -isnot [string] -or $values.clock -cne '2026-10-20T11:10:20Z' -or
        $values.date -isnot [string] -or $values.date -cne '/Date(0)/' -or $values.path -cne '\/Date(0)/') {
        throw 'A literal Markdown timestamp or backslash changed in transit.'
    }
    if ($script:Handler.UseProxy -or $script:Handler.AllowAutoRedirect -or $script:Handler.UseCookies -or
        $script:Endpoint -cne 'http://127.0.0.1:18590/mcp') { throw 'The client must stay on the original loopback listener.' }
    # A provider-backed string must remain a leaf even when wrapped in an action, an array and an object.
    $raw = Get-Content -LiteralPath $PSCommandPath -Raw -Encoding UTF8
    $inputText = $raw.ToString()
    $shape = @{ groups = @([pscustomobject]@{ actions = @(@{ text = $raw; selected = $false; index = 0 }); empty = @() }); data = $null }
    $encoded = ConvertTo-HubRequestBytes $shape
    $decoded = ConvertFrom-HubJson ([Text.Encoding]::UTF8.GetString($encoded))
    if ($decoded.groups.Count -ne 1 -or $decoded.groups[0].empty.Count -or $null -ne $decoded.data -or
        $decoded.groups[0].actions[0].text -isnot [string] -or $decoded.groups[0].actions[0].text -cne $inputText -or
        $decoded.groups[0].actions[0].selected -ne $false -or $decoded.groups[0].actions[0].index -ne 0) {
        throw 'The transport must preserve text without serializing provider properties.'
    }
    $bad = @{}
    $bad.self = $bad
    foreach ($invalid in @($bad, [IO.FileInfo]::new($PSCommandPath), [double]::NaN)) {
        $rejected = $false
        try { $null = ConvertTo-HubRequestBytes @{ invalid = $invalid } } catch { $rejected = $true }
        if (!$rejected) { throw 'The transport accepted a value outside the JSON data model.' }
    }
    $checks += 8

    # Keep the editor process, transport and tool calls in this module invocation only.
    # No system listener, editor session, user document or clipboard participates.
    $simulation = @{ calls = 0; pages = 0; mode = 'split'; scope = 'project'; project = 'MDHarborSample'; policy = 45 }
    $listener = @{ owners = [uint32[]]@(9912, 9912); steps = [Collections.Generic.List[string]]::new(); rpcCalls = 0 }
    function Assert-DispatchRefusal {
        param([scriptblock] $Call, [string] $Expected)
        try { $null = & $Call } catch {
            if ($_.Exception.Message -like $Expected) { return }
            throw
        }
        throw "The client accepted a request that should have failed with '$Expected'."
    }
    function Get-NetTCPConnection {
        param($State, $LocalPort, $ErrorAction)
        if ($LocalPort -ne 18590 -or $State -ne 'Listen' -or $ErrorAction -ne 'Stop') { throw 'Unexpected listener query.' }
        $listener.steps.Add('standard')
        foreach ($owner in $listener.owners) {
            [pscustomobject]@{ OwningProcess = $owner }
        }
    }
    function Get-CimInstance {
        param($Class, $Filter, $ErrorAction)
        if ($Filter -ne 'ProcessId=9912' -or $Class -ne 'Win32_Process') { throw 'Unexpected process query.' }
        $listener.steps.Add('process')
        return [pscustomobject]@{ Name = 'UnrealEditor.exe'; CommandLine = $simulation.argument }
    }
    function Initialize-HubListenerReader {
        param([int] $ExpectedProcessId)
        if ($ExpectedProcessId -ne 9912) { throw 'The verified PID was lost before reader setup.' }
        $listener.steps.Add('enable')
        $script:ListenerReader = $readerFixture
    }
    function Invoke-HubRpc {
        param($Client, $Method, $Arguments, [switch] $Notification)
        $listener.rpcCalls++
        switch ($Method) {
            'initialize' { return @{ serverInfo = @{ name = 'unreal-mcp' }; protocolVersion = '2025-06-18' } }
            'notifications/initialized' { return }
            'tools/list' { return @{ tools = @(@{ name = 'list_toolsets' }, @{ name = 'call_tool' }) } }
            'tools/call' {
                switch ($Arguments.name) {
                    'list_toolsets' { return @{ content = @(@{ text = $script:Toolsets.Library }) } }
                    'call_tool' {
                        if ($Arguments.arguments.tool_name -ceq 'DescribeLibrary') {
                            $response = '{"returnValue":"{\"ok\":true,\"scope\":\"project\",\"project\":\"MDHarborSample\"}"}'
                            return @{ content = @(@{ type = 'text'; text = $response }) }
                        }
                    }
                }
            }
        }
        throw "Unexpected RPC '$Method'."
    }

    $savedReader = $script:ListenerReader
    try {
        $script:ListenerReader = $readerFixture
        $ownerCases = @(
            @{ owners = [uint32[]]@(9912); expected = '9912' }
            @{ owners = [uint32[]]@(9123); expected = '9123' }
            @{ owners = [uint32[]]@(); expected = '' }
            @{ owners = [uint32[]]@(9912, 9123); expected = '9123,9912' }
        )
        foreach ($case in $ownerCases) {
            $readerFixture::Owners = $case.owners
            $readsBefore = $readerFixture::Reads
            $callsBefore = $listener.rpcCalls

            $owners = @(Get-MDHarborListenerOwner | Sort-Object)
            if (($owners -join ',') -cne $case.expected -or $readerFixture::Reads -ne ($readsBefore + 1)) {
                throw "The listener query did not return a fresh owner set '$($case.expected)'."
            }

            if ($case.expected -ceq '9912') {
                $connected = Connect-MDHarbor -ExpectedProcessId 9912
                if (!$connected.Toolsets.ContainsKey('Library')) { throw 'The sole pinned owner could not connect.' }
            } else {
                Assert-DispatchRefusal { Connect-MDHarbor -ExpectedProcessId 9912 } '*listener*'
                if ($listener.rpcCalls -ne $callsBefore) { throw 'A rejected PID pin reached the transport.' }
            }
            if ($listener.steps.Count -ne 0 -or $readerFixture::Reads -ne ($readsBefore + 2)) {
                throw "The PID pin did not read the current owner set '$($case.expected)' through the configured reader."
            }
            $checks += 2
        }

        $readerFixture::Owners = [uint32[]]@(9912)
        $readerFixture::FailRead = $true
        $listener.owners = [uint32[]]@(9123, 9123)
        $readsBefore = $readerFixture::Reads

        $owners = @(Get-MDHarborListenerOwner)
        if (($owners -join ',') -cne '9123' -or ($listener.steps -join ',') -cne 'standard' -or
            $readerFixture::Reads -ne ($readsBefore + 1)) {
            throw 'A failed reader must repeat the standard query and return its current unique PID.'
        }
        $checks++

        $readerFixture::FailRead = $false
        if ([IO.Path]::DirectorySeparatorChar -eq [char]92) {
            $project = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../../MDHarborSample.uproject'))
            $prefix = '"D:/Apps/UnrealEditor.exe" -project="'
            $callsBefore = $listener.rpcCalls
            $readsBefore = $readerFixture::Reads
            $script:ListenerReader = $readerFixture
            $listener.steps.Clear()

            Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId 9912 -RepeatedChecks } '*listener*'
            if (($listener.steps -join ',') -cne 'standard' -or $readerFixture::Reads -ne $readsBefore) {
                throw 'Initial project verification did not check the current Windows owner before enabling the reader.'
            }

            $listener.owners = [uint32[]]@(9912, 9912)
            $listener.steps.Clear()
            $simulation.argument = $prefix + $project + '.bak"'

            Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project -RepeatedChecks } '*absolute project path*'
            if (($listener.steps -join ',') -cne 'standard,process' -or $readerFixture::Reads -ne $readsBefore) {
                throw 'The reader was enabled before the absolute project path was verified.'
            }

            $listener.steps.Clear()
            $simulation.argument = $prefix + $project.Replace('\', '/') + '" -NoSound'
            $readerFixture::Owners = [uint32[]]@(9123)

            Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project -RepeatedChecks } '*listener*'
            if (($listener.steps -join ',') -cne 'standard,process,enable' -or $readerFixture::Reads -ne ($readsBefore + 1) -or
                $listener.rpcCalls -ne $callsBefore) {
                throw 'A changed owner reached the transport after project and PID verification.'
            }

            $listener.steps.Clear()
            $readerFixture::Owners = [uint32[]]@(9912)

            $connected = Connect-MDHarborProject -ProjectFile $project -RepeatedChecks
            if ($connected.EditorProcessId -ne 9912 -or $connected.ProjectName -cne 'MDHarborSample' -or
                ($listener.steps -join ',') -cne 'standard,process,enable' -or $readerFixture::Reads -ne ($readsBefore + 2)) {
                throw 'Repeated project checks lost the verified project or its current owner.'
            }
            $checks += 4
        }
    } finally {
        $script:ListenerReader = $savedReader
        $listener.owners = [uint32[]]@(9912)
        $listener.steps.Clear()
    }

    function Connect-MDHarbor {
        param($ExpectedProcessId, $SlowTaskTimeoutSeconds)
        if ($ExpectedProcessId -ne 9912) { throw 'The verified PID was lost before connection.' }
        if (!$PSBoundParameters.ContainsKey('SlowTaskTimeoutSeconds') -or $SlowTaskTimeoutSeconds -ne $simulation.policy) {
            throw 'Toolset discovery did not receive the project retry policy.'
        }
        $simulation.calls++
        return @{ server = 'fixture'; SlowTaskTimeoutSeconds = $SlowTaskTimeoutSeconds }
    }
    # The second page starts after one Japanese character and a UTF-16 surrogate pair.
    $chunks = @(([string][char]0x3042 + [char]::ConvertFromUtf32(0x1F9ED)), 'body')
    function Invoke-MDHarborTool {
        param($Client, $Toolset, $Name, $Arguments)
        if ($Client.server -cne 'fixture' -or $Toolset -cne 'Library' -or $Arguments.session -cne 'project') {
            throw 'A request changed client, toolset or session.'
        }
        if ($Name -ceq 'DescribeLibrary') {
            if ($Client.SlowTaskTimeoutSeconds -ne $simulation.policy) { throw 'Project verification changed the retry policy.' }
            return @{ ok = $true; scope = $simulation.scope; project = $simulation.project }
        }
        if ($Name -ceq 'GetDocument') {
            return @{ ok = $true; documentId = 'id'; hasDraft = $true; editing = $true }
        }
        if ($Name -cne 'ExportMarkdown' -or $Arguments.documentId -cne 'id') { throw 'Unexpected export request.' }
        $simulation.pages++
        if ($simulation.pages -gt 4 -or $Arguments.offset -notin 0, 3) { throw 'Unexpected page request.' }
        $part = [int]($Arguments.offset -ne 0)
        $page = @{
            ok = $true; markdown = $chunks[$part]; length = 7; attachments = @('Attachments/1.png')
            nextOffset = -1; complete = $false; fileName = 'page.md'
        }
        if ($part -eq 0) { $page.nextOffset = 3 }
        switch ($simulation.mode) {
            'single' { $page.nextOffset = -1; $page.complete = $true; $page.length = 3 }
            'stalled' { $page.nextOffset = 0 }
            'incomplete' { $page.nextOffset = -1 }
            'mutate' { if ($simulation.pages -eq 4) { $page.markdown = 'Body' } }
            'media' { if ($simulation.pages -eq 2) { $page.attachments = @('Attachments/2.png') } }
            'length' { if ($simulation.pages -eq 2) { $page.length = 8 } }
        }
        return $page
    }

    $editor = @{ server = 'fixture' }
    if ([IO.Path]::DirectorySeparatorChar -eq [char]92) {
        $project = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../../MDHarborSample.uproject'))
        $prefix = '"D:/Apps/UnrealEditor.exe" -project="'
        $simulation.argument = $prefix + $project + '.bak"'
        Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId 9123 } '*listener*'
        Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project } '*absolute project path*'
        if ($simulation.calls) { throw 'The client connected before validating the PID and absolute .uproject path.' }
        $simulation.argument = $prefix + $project.Replace('\', '/') + '" -NoSound'
        $simulation.scope = 'verification'
        Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project } '*does not match*'
        $simulation.scope = 'project'
        $simulation.project = 'OtherProject'
        Assert-DispatchRefusal { Connect-MDHarborProject -ProjectFile $project } '*does not match*'
        $simulation.project = 'MDHarborSample'
        $editor = Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId 9912
        if ($editor.EditorProcessId -ne 9912 -or $editor.ProjectName -cne 'MDHarborSample') {
            throw 'A verified connection lost the selected project.'
        }
        foreach ($policy in 0,180) {
            $simulation.policy = $policy
            $adjusted = Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId 9912 -SlowTaskTimeoutSeconds $policy
            if ($adjusted.SlowTaskTimeoutSeconds -ne $policy) { throw 'A verified client lost its requested retry policy.' }
        }
        $checks += 7
    }

    $selection = @{ Client = $editor; DocumentId = 'id'; Session = 'project' }
    Assert-DispatchRefusal { Get-MDHarborExport -Client $editor -DocumentId 'ID' -Session project } '*exact*'
    $result = Get-MDHarborExport @selection
    if ($result.markdown -cne ($chunks -join '') -or $result.length -ne 7 -or !$result.hasDraft -or !$result.editing -or
        $simulation.pages -ne 4 -or $result.attachments.Count -ne 1 -or $result.attachments[0] -cne 'Attachments/1.png') {
        throw 'A split export lost text, draft indicators or attachments, or skipped its verification pass.'
    }
    $simulation.mode = 'single'
    $simulation.pages = 0
    $result = Get-MDHarborExport @selection
    if ($result.markdown -cne $chunks[0] -or $simulation.pages -ne 1) { throw 'A complete export was truncated or replayed.' }
    $checks += 3
    foreach ($mode in 'stalled', 'incomplete', 'mutate', 'media', 'length') {
        $simulation.pages = 0
        $simulation.mode = $mode
        $expected = switch ($mode) {
            'stalled' { '*offset*' }
            'incomplete' { '*Incomplete*' }
            default { '*changed*' }
        }
        Assert-DispatchRefusal { Get-MDHarborExport @selection } $expected
        $checks++
    }
    [pscustomobject]@{ passed = $true; checks = $checks; network = $false }
} ([MDHarborDispatchListenerFixture])
