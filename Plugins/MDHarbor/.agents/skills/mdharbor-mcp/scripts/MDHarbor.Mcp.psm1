#requires -Version 5.1
<#
 @file MDHarbor.Mcp.psm1
 Connect the plugin's local scripts to the official Unreal MCP server.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$script:HasJsonDateKind = (Get-Command -Name ConvertFrom-Json -CommandType Cmdlet).Parameters.ContainsKey('DateKind')
# Use a private handler. Windows PowerShell's web cmdlets do not offer -NoProxy.
# Reuse one loopback-only transport for the session and dispose it on module reload.
Add-Type -AssemblyName System.Net.Http
$script:Handler = [System.Net.Http.HttpClientHandler]::new()
$script:Handler.UseProxy = $false
$script:Handler.AllowAutoRedirect = $false
$script:Handler.UseCookies = $false
$script:Http = [System.Net.Http.HttpClient]::new($script:Handler, $true)
$script:Http.Timeout = [TimeSpan]::FromSeconds(90)
$script:Http.MaxResponseContentBufferSize = 64MB
$ExecutionContext.SessionState.Module.OnRemove = { $script:Http.Dispose() }
$script:Endpoint = 'http://127.0.0.1:18590/mcp'
$script:Toolsets = @{
    Verification = 'MDHarborMcp.MDHarborToolset'
    Library      = 'MDHarborMcp.MDHarborLibraryToolset'
    References   = 'MDHarborMcp.MDHarborReferenceToolset'
    Structure    = 'MDHarborMcp.MDHarborStructureToolset'
}

<#
 @brief Convert tool results on PowerShell 7.2 to 7.4 without interpreting ISO timestamps as dates.
 Keep object properties and empty or single-item arrays consistent with ConvertFrom-Json.
#>
function ConvertFrom-HubJsonElement {
    param([System.Text.Json.JsonElement] $Element)
    switch ($Element.ValueKind) {
        Object {
            $fields = [ordered]@{}
            foreach ($field in $Element.EnumerateObject()) {
                $fields[$field.Name] = ConvertFrom-HubJsonElement $field.Value
            }
            return [pscustomobject]$fields
        }
        Array {
            $items = [object[]]::new($Element.GetArrayLength())
            $index = 0
            foreach ($item in $Element.EnumerateArray()) {
                $items[$index++] = ConvertFrom-HubJsonElement $item
            }
            return ,$items
        }
        String { return $Element.GetString() }
        Number {
            [long] $integer = 0
            if ($Element.TryGetInt64([ref]$integer)) { return $integer }
            return $Element.GetDouble()
        }
        True { return $true }
        False { return $false }
        Null { return $null }
        default { throw 'Unsupported Unreal tool result.' }
    }
}

<#
 @brief Preserve every JSON string, including a complete Markdown body consisting of one timestamp.
#>
function ConvertFrom-HubJson {
    param([string] $Json)
    if ($PSVersionTable.PSEdition -eq 'Desktop') {
        # JavaScriptSerializer only treats an escaped opening slash as a Microsoft date.
        # Unescaping that slash preserves the JSON value and keeps literal Markdown as text.
        return ConvertFrom-Json -InputObject ($Json.Replace('"\/Date(', '"/Date('))
    }
    if ($script:HasJsonDateKind) {
        return ConvertFrom-Json -InputObject $Json -DateKind String -Depth 64
    }
    $document = [System.Text.Json.JsonDocument]::Parse($Json)
    try { return ConvertFrom-HubJsonElement $document.RootElement }
    finally { $document.Dispose() }
}

<#
 @brief Copy only the caller's JSON data. Never serialize file-provider metadata or arbitrary .NET objects.
 Windows PowerShell attaches PSPath, PSDrive and PSProvider even to a string returned by Get-Content -Raw.
#>
function Copy-HubRpcValue {
    param([object] $Value, [int] $Depth = 0)
    if ($Depth -gt 32) { throw 'MCP arguments are too deeply nested or contain a cycle.' }
    if ($null -eq $Value) { return $null }
    if ($Value -is [string]) { return $Value.ToString() }
    if ($Value -is [bool] -or $Value -is [int] -or $Value -is [long] -or $Value -is [double] -or
        $Value -is [float] -or $Value -is [decimal] -or $Value -is [byte] -or $Value -is [System.Int16] -or
        $Value -is [System.UInt16] -or $Value -is [System.UInt32] -or $Value -is [System.UInt64] -or $Value -is [System.SByte]) {
        if (($Value -is [float] -or $Value -is [double]) -and ([double]::IsNaN($Value) -or [double]::IsInfinity($Value))) {
            throw 'MCP numbers must be finite.'
        }
        return $Value.PSObject.BaseObject
    }

    if ($Value -is [Collections.IList]) {
        $items = [object[]]::new($Value.Count)
        for ($i = 0; $i -lt $items.Length; $i++) {
            $items[$i] = Copy-HubRpcValue -Value $Value[$i] -Depth ($Depth + 1)
        }
        return ,$items
    }
    $fields = [hashtable]::new([StringComparer]::Ordinal)
    if ($Value -is [Collections.IDictionary]) {
        foreach ($item in $Value.GetEnumerator()) {
            if ($item.Key -isnot [string]) { throw 'MCP fields need string names.' }
            $fields[$item.Key.ToString()] = Copy-HubRpcValue -Value $item.Value -Depth ($Depth + 1)
        }
        return $fields
    }
    if ($Value.GetType() -eq [Management.Automation.PSCustomObject]) {
        foreach ($item in $Value.PSObject.Properties) {
            if ($item.MemberType -ne 'NoteProperty') { throw 'MCP data must contain plain fields.' }
            $fields[$item.Name] = Copy-HubRpcValue -Value $item.Value -Depth ($Depth + 1)
        }
        return $fields
    }
    throw 'Use JSON scalars, arrays, hashtables or plain objects for MCP arguments.'
}

<#
 @brief Encode a fresh JSON data tree before contacting the editor, including on Windows PowerShell 5.1.
#>
function ConvertTo-HubRequestBytes {
    param([hashtable] $Message)
    $data = Copy-HubRpcValue -Value $Message
    $json = ConvertTo-Json -InputObject $data -Depth 36 -Compress
    return ,([Text.UTF8Encoding]::new($false, $true).GetBytes($json))
}

<#
 @brief Issue a single JSON-RPC request or notification to the existing loopback listener.
 Never retry a dispatched mutation. A timeout can mean that the editor already applied it.
#>
function Invoke-HubRpc {
    param(
        [Parameter(Mandatory)] [hashtable] $Client,
        [Parameter(Mandatory)] [string] $Method,
        [Parameter(Mandatory)] [hashtable] $Parameters,
        [switch] $Notification
    )
    $message = @{ jsonrpc = '2.0'; method = $Method; params = $Parameters }
    if (-not $Notification) {
        $Client.Id++
        $message.id = $Client.Id
    }
    $payload = ConvertTo-HubRequestBytes $message
    $request = [System.Net.Http.HttpRequestMessage]::new([System.Net.Http.HttpMethod]::Post, [uri]$script:Endpoint)
    $response = $null
    try {
        $request.Content = [System.Net.Http.ByteArrayContent]::new($payload)
        $request.Content.Headers.ContentType = [System.Net.Http.Headers.MediaTypeHeaderValue]::Parse('application/json; charset=utf-8')
        foreach ($name in $Client.Headers.Keys) {
            $request.Headers.Add([string]$name, [string]$Client.Headers[$name])
        }
        $response = $script:Http.SendAsync($request).GetAwaiter().GetResult()
        [void]$response.EnsureSuccessStatusCode()
        if ($response.Headers.Contains('Mcp-Session-Id')) {
            $values = @($response.Headers.GetValues('Mcp-Session-Id'))
            if ($values.Count -ne 1) { throw 'Unexpected number of session identifiers.' }
            $Client.Headers['Mcp-Session-Id'] = [string]$values[0]
        }
        if ($Notification) { return }
        $bytes = $response.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult()
        $body = [Text.UTF8Encoding]::new($false, $true).GetString($bytes)
    } finally {
        if ($response) { $response.Dispose() }
        $request.Dispose()
    }

    # Both the streaming transport and the JSON response form are supported.
    if ($body -match '(?m)^data:\s*(.+)$') { $body = $Matches[1] }
    $reply = ConvertFrom-HubJson $body
    if ($reply.id -ne $message.id) { throw 'Unexpected response ID from Unreal MCP.' }
    if ($reply.PSObject.Properties['error']) { throw $reply.error.message }
    if ($reply.result.PSObject.Properties['isError'] -and $reply.result.isError) { throw ($reply.result.content[0].text) }
    return $reply.result
}

<#
 @brief Retry only Unreal's exact pre-dispatch refusal. A transport error may follow a successful write.
#>
function Invoke-HubWhenReady {
    param(
        [Parameter(Mandatory)] [hashtable] $Client,
        [Parameter(Mandatory)] [scriptblock] $Request
    )
    # UE 5.9 returns this exact text for an editor tool rejected before dispatch.
    $blocked = 'Not run: the Unreal Editor is running a slow task, which blocks editor tools. This call made no changes. ' +
        'The task must finish before this call can run, so wait for it to finish, then retry. Retrying while it runs returns this message again.'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $budget = [int]$Client['SlowTaskTimeoutSeconds'] * 1000
    $delay = 250
    while ($true) {
        try { return & $Request }
        catch {
            # Re-throw ambiguous failures and refusals with additional text. Never replay part of a batch.
            if (![string]::Equals($_.Exception.Message.Trim(), $blocked, [StringComparison]::Ordinal)) { throw }
            $remaining = $budget - $timer.ElapsedMilliseconds
            if ($remaining -le 0) { throw }
            if ($delay -eq 250) { Write-Verbose 'Unreal declined the request before dispatch. Waiting for its task to finish.' }
            $Client.SlowTaskWaits++
            Start-Sleep -Milliseconds ([Math]::Min([long]$delay, $remaining))
            if ($timer.ElapsedMilliseconds -ge $budget) { throw }
            $delay = [Math]::Min(1000, $delay * 2)
        }
    }
}

# Repeated verification can use IP Helper after the initial Windows listener and project checks.
# Store only the implementation, never a process ID or a snapshot of the listener table.
$script:ListenerReader = $null

<#
 @brief Return the current unique process IDs for the fixed editor endpoint, including IPv6 listeners.
#>
function Get-MDHarborListenerOwner {
    if ($null -ne $script:ListenerReader) {
        try {
            $owners = $script:ListenerReader::Read()
            return $owners
        }
        catch {
            # No partial table is trustworthy. Repeat the complete lookup using the inbox cmdlet.
            $script:ListenerReader = $null
        }
    }

    Get-NetTCPConnection -State Listen -LocalPort 18590 -ErrorAction Stop |
        Select-Object -ExpandProperty OwningProcess -Unique
}

<#
 @brief Use the Windows listener-only API for repeated checks after verifying it against the original lookup.
 The compiler or IP Helper can be unavailable under a local policy. Keep the original check in that case.
#>
function Initialize-HubListenerReader {
    param([int] $ExpectedProcessId)

    $script:ListenerReader = $null
    if ($ExecutionContext.SessionState.LanguageMode -ne 'FullLanguage') { return }

    try {
        $reader = Add-Type -PassThru -ErrorAction Stop -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Net.Sockets;
using System.Runtime.InteropServices;

namespace MDHarbor.Editor
{
    /// <summary>Read only the owner IDs for the fixed Unreal MCP listener. Never cache a PID.</summary>
    public static class McpListenerV1
    {
        const uint ListenerOwners = 3; // TCP_TABLE_OWNER_PID_LISTENER
        const uint BufferTooSmall = 122;
        const uint Listen = 2; // MIB_TCP_STATE_LISTEN
        const int McpPort = 18590;

        [DllImport("iphlpapi.dll", ExactSpelling = true)]
        [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
        static extern uint GetExtendedTcpTable([Out] byte[] table, ref int bytes, int order,
            int family, uint tableClass, uint reserved);

        /// <summary>Read both Windows listener tables, including wildcard bindings and competing owners.</summary>
        public static uint[] Read()
        {
            var owners = new HashSet<uint>();

            ReadFamily(owners, AddressFamily.InterNetwork);
            ReadFamily(owners, AddressFamily.InterNetworkV6);

            var result = new uint[owners.Count];
            owners.CopyTo(result);
            return result;
        }

        /// <summary>Reject incomplete tables so the PowerShell caller can repeat the full OS lookup.</summary>
        static void ReadFamily(HashSet<uint> owners, AddressFamily family)
        {
            // MIB_TCPROW_OWNER_PID and MIB_TCP6ROW_OWNER_PID use DWORDs and address bytes on both Win32 and Win64.
            bool ipv4 = family == AddressFamily.InterNetwork;
            int stride = ipv4 ? 24 : 56;
            int portOffset = ipv4 ? 8 : 20;
            int stateOffset = ipv4 ? 0 : 48;
            int pidOffset = stride - 4;
            int size = 4096;

            for (int attempt = 0; attempt < 3 && size >= 4 && size <= 16777216; ++attempt)
            {
                byte[] table = new byte[size];
                uint status = GetExtendedTcpTable(table, ref size, 0, (int)family, ListenerOwners, 0);
                if (status == BufferTooSmall)
                {
                    continue;
                }

                int count = BitConverter.ToInt32(table, 0);
                if (status != 0 || size < 4 || size > table.Length || count < 0 || count > (size - 4) / stride)
                {
                    break;
                }

                for (int i = 0, row = 4; i < count; ++i, row += stride)
                {
                    // The local port occupies two bytes in network order. Do not read the unused high bytes.
                    int port = (table[row + portOffset] << 8) | table[row + portOffset + 1];
                    if (port == McpPort && BitConverter.ToUInt32(table, row + stateOffset) == Listen)
                    {
                        owners.Add(BitConverter.ToUInt32(table, row + pidOffset));
                    }
                }
                return;
            }
            throw new InvalidOperationException("Cannot verify the Unreal MCP listener.");
        }
    }
}
'@
        $owners = @($reader::Read())
    }
    catch {
        Write-Verbose 'Using the standard Windows listener query for this verification run.'
        return
    }

    if ($owners.Count -ne 1 -or $owners[0] -ne $ExpectedProcessId) {
        throw 'The Unreal MCP listener changed while preparing verification.'
    }
    $script:ListenerReader = $reader
}

<#
 @brief Initialize the local MCP session and discover available MDHarbor toolsets.
 @param ExpectedProcessId If provided, abort when another editor owns the listener.
 @param SlowTaskTimeoutSeconds Wait only for an explicit rejection that guarantees no operation ran. Set to zero to fail immediately.
#>
function Connect-MDHarbor {
    [CmdletBinding()]
    param(
        [int] $ExpectedProcessId = 0,
        [ValidateRange(0, 180)] [int] $SlowTaskTimeoutSeconds = 45
    )

    if ($ExpectedProcessId -gt 0) {
        $owners = @(Get-MDHarborListenerOwner)
        if ($owners.Count -ne 1 -or $owners[0] -ne $ExpectedProcessId) {
            throw 'The Unreal MCP listener belongs to another process.'
        }
    }
    $client = @{
        Headers = @{ Accept = 'application/json, text/event-stream' }
        Id = 0
        Toolsets = @{}
        SlowTaskTimeoutSeconds = $SlowTaskTimeoutSeconds
        SlowTaskWaits = 0
    }
    $handshake = Invoke-HubRpc $client 'initialize' @{
        protocolVersion = '2025-06-18'
        capabilities = @{}
        clientInfo = @{ name = 'MDHarbor'; version = '1.0' }
    }
    if ($handshake.serverInfo.name -ne 'unreal-mcp') { throw 'The local listener is not Unreal MCP.' }
    $client.Headers['MCP-Protocol-Version'] = $handshake.protocolVersion
    Invoke-HubRpc $client 'notifications/initialized' @{} -Notification
    $available = Invoke-HubRpc $client 'tools/list' @{}
    $names = @($available.tools | ForEach-Object { $_.name })
    if ('list_toolsets' -notin $names -or 'call_tool' -notin $names) {
        throw 'The Unreal toolset registry is not available.'
    }
    $discovery = Invoke-HubWhenReady $client {
        Invoke-HubRpc $client 'tools/call' @{ name = 'list_toolsets'; arguments = @{} }
    }
    $descriptions = ($discovery.content | ForEach-Object { $_.text }) -join [Environment]::NewLine
    foreach ($pair in $script:Toolsets.GetEnumerator()) {
        if ($descriptions.Contains($pair.Value)) { $client.Toolsets[$pair.Key] = $pair.Value }
    }
    if (-not $client.Toolsets.Count) { throw 'MDHarbor tools are not loaded. Check the editor build and plugin state.' }
    return $client
}

<#
 @brief Dispatch one plugin tool and decode its structured JSON response.
 @param Toolset Choose Verification for fixtures, Library for published documents, References for metadata or Structure for navigation.
#>
function Invoke-MDHarborTool {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [hashtable] $Client,
        [Parameter(Mandatory)] [string] $Name,
        [ValidateSet('Verification', 'Library', 'References', 'Structure')] [string] $Toolset = 'Verification',
        [hashtable] $Arguments = @{}
    )
    if (-not $Client.Toolsets.ContainsKey($Toolset)) { throw "Unavailable MDHarbor toolset $Toolset." }
    $text = Invoke-HubWhenReady $Client {
        $result = Invoke-HubRpc $Client 'tools/call' @{
            name = 'call_tool'
            arguments = @{ toolset_name = $script:Toolsets[$Toolset]; tool_name = $Name; arguments = $Arguments }
        }
        $text = ($result.content | Where-Object { $_.type -eq 'text' } | ForEach-Object { $_.text }) -join [Environment]::NewLine
        if ($text -notmatch '^\s*\{') { throw $text }
        return $text
    }
    $envelope = ConvertFrom-HubJson $text
    if (-not $envelope.PSObject.Properties['returnValue']) { throw 'Missing return value from Unreal MCP.' }
    $value = [string]$envelope.returnValue
    if ($value -match '^\s*\{') { return ConvertFrom-HubJson $value }
    return $value
}

<#
 @brief Match the Windows listener to one project file before discovering the local Unreal MCP tools.
 The returned client can be passed to Invoke-MDHarborTool or Get-MDHarborExport.
 @param SlowTaskTimeoutSeconds Apply one retry policy to discovery, project verification and subsequent tool requests.
 @param RepeatedChecks Use a verified Windows listener query for frequent PID checks in the current module.
#>
function Connect-MDHarborProject {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [string] $ProjectFile,
        [ValidateRange(0, 2147483647)] [int] $ExpectedProcessId = 0,
        [ValidateRange(0, 180)] [int] $SlowTaskTimeoutSeconds = 45,
        [switch] $RepeatedChecks
    )
    if ([IO.Path]::DirectorySeparatorChar -ne [char]92) {
        throw 'Verify the editor PID and project path on this platform, then use Connect-MDHarbor.'
    }
    if ($ProjectFile -match '^[\\/]{2}|^[A-Za-z0-9_]+::') { throw 'Choose a local project file.' }
    $file = Get-Item -LiteralPath $ProjectFile -Force -ErrorAction Stop
    if ($file -isnot [IO.FileInfo] -or $file.Extension -ine '.uproject' -or
        $file.Attributes -band [IO.FileAttributes]::ReparsePoint -or $file.FullName -match '^[\\/]{2}') {
        throw 'Choose the intended local .uproject file.'
    }
    # Always establish the initial identity with the standard Windows command.
    $script:ListenerReader = $null
    $owners = @(Get-MDHarborListenerOwner)
    if ($owners.Count -ne 1 -or ($ExpectedProcessId -and $owners[0] -ne $ExpectedProcessId)) {
        throw 'Expected one Unreal MCP listener owned by the intended editor.'
    }
    $editor = Get-CimInstance Win32_Process -Filter "ProcessId=$($owners[0])" -ErrorAction Stop
    if (!$editor -or $editor.Name -notmatch '^UnrealEditor(?:-Win64-(?:DebugGame|Development|Debug))?\.exe$' -or !$editor.CommandLine) {
        throw 'The listener is not an active Unreal Editor.'
    }
    # Check a full argument. Reject suffix matches and similarly named projects in another checkout.
    $pattern = '(?:^|\s)(?:"?-project=)?"?' + [regex]::Escape($file.FullName) + '"?(?=\s|$)'
    if ($editor.CommandLine.Replace('/', '\') -notmatch $pattern) {
        throw 'Unreal Editor was not launched with the selected absolute project path.'
    }
    if ($RepeatedChecks) {
        Initialize-HubListenerReader -ExpectedProcessId $owners[0]
    }

    $client = Connect-MDHarbor -ExpectedProcessId $owners[0] -SlowTaskTimeoutSeconds $SlowTaskTimeoutSeconds
    $info = Invoke-MDHarborTool -Client $client -Toolset Library -Name DescribeLibrary -Arguments @{session='project'}
    if (!$info.ok -or $info.scope -cne 'project' -or $info.project -cne $file.BaseName) {
        throw 'The active Unreal library does not match the selected project.'
    }
    $client.EditorProcessId = $owners[0]
    $client.ProjectName = $file.BaseName
    return $client
}

<#
 @brief Assemble a published Markdown export without writing files or following media links.
 Attachment names are relative to the exported Markdown. No media bytes are included.
#>
function Get-MDHarborExport {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [hashtable] $Client,
        [Parameter(Mandatory)] [string] $DocumentId,
        [Parameter(Mandatory)] [string] $Session
    )
    $library = @{Client=$Client; Toolset='Library'}
    $request = @{session=$Session; documentId=$DocumentId}
    $doc = Invoke-MDHarborTool @library -Name GetDocument -Arguments $request
    if (!$doc.ok) { throw $doc.error }
    if ($doc.documentId -cne $DocumentId) { throw 'Select an exact published document ID.' }
    $body = [Text.StringBuilder]::new()
    $request.offset = 0
    $first = $null
    do {
        $page = Invoke-MDHarborTool @library -Name ExportMarkdown -Arguments $request
        if (!$page.ok) { throw $page.error }
        if (!$first) { $first = $page }
        if ($page.length -ne $first.length -or $page.fileName -cne $first.fileName -or
            ($page.attachments -join [char]0) -cne ($first.attachments -join [char]0)) {
            throw 'The published export changed between pages. Read it again.'
        }
        [void]$body.Append($page.markdown)
        if ($page.nextOffset -ne -1 -and ($page.nextOffset -le $request.offset -or $page.nextOffset -ne $body.Length)) {
            throw 'Invalid export offset.'
        }
        $request.offset = $page.nextOffset
    } while ($request.offset -ge 0)
    if ($body.Length -ne $first.length) { throw 'Incomplete Markdown export.' }
    if (!$first.complete) {
        # Page offsets alone cannot detect a same-length edit. Verify all chunks before returning a split export.
        $request.offset = 0
        do {
            $part = Invoke-MDHarborTool @library -Name ExportMarkdown -Arguments $request
            if (!$part.ok) { throw $part.error }
            $end = $request.offset + $part.markdown.Length
            if ($part.length -ne $body.Length -or $end -gt $body.Length -or
                ($part.nextOffset -ne -1 -and ($part.nextOffset -le $request.offset -or $part.nextOffset -ne $end)) -or
                ($part.nextOffset -eq -1 -and $end -ne $body.Length) -or
                $part.fileName -cne $first.fileName -or ($part.attachments -join [char]0) -cne ($first.attachments -join [char]0) -or
                !$part.markdown.Equals($body.ToString($request.offset, $part.markdown.Length), [StringComparison]::Ordinal)) {
                throw 'The published export changed. Read it again.'
            }
            $request.offset = $part.nextOffset
        } while ($request.offset -ge 0)
    }
    return [pscustomobject]@{
        documentId = $DocumentId
        fileName = $first.fileName
        markdown = $body.ToString()
        length = $body.Length
        attachments = @($first.attachments)
        hasDraft = $doc.hasDraft
        editing = $doc.editing
    }
}

Export-ModuleMember -Function Connect-MDHarbor, Connect-MDHarborProject, Invoke-MDHarborTool, Get-MDHarborExport, Get-MDHarborListenerOwner
