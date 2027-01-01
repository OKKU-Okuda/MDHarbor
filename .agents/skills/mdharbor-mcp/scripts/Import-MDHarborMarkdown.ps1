#requires -Version 5.1
<#
 @file Import-MDHarborMarkdown.ps1
.SYNOPSIS
Preview or import one local UTF-8 Markdown file with the Unreal Editor's MDHarbor toolset.
.DESCRIPTION
The default is a preview. Inspect the returned object and pass it as Plan when applying.
Use AppendTo with an existing document ID to add a new sheet without replacing any existing sheet.
The client reads only the selected file and explicitly requested local images. It never opens external URLs.
.EXAMPLE
$plan = ./Import-MDHarborMarkdown.ps1 -Path ./Design.md -Folder Systems
./Import-MDHarborMarkdown.ps1 -Path ./Design.md -Folder Systems -Plan $plan -Apply
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)] [string] $Path,
    [string] $Title = '',
    [string] $Folder = '',
    [string] $AppendTo = '',
    [string] $Session = 'project',
    [int] $ExpectedProcessId = 0,
    [string] $ExpectedProject = '',
    [string] $ExpectedDocumentId = '',
    [psobject] $Plan,
    [switch] $IncludeAttachments,
    [switch] $Apply,
    [switch] $Open
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'MDHarbor.Mcp.psm1') -ErrorAction Stop

<#
@brief Resolve one literal filesystem path and reject network paths and reparse points before reading.
#>
function Get-LocalMarkdownFile {
    param([Parameter(Mandatory)] [string] $LiteralPath)
    if ($LiteralPath -match '^[\\/]{2}|^[A-Za-z][A-Za-z0-9+-]*://') { throw 'Use a local file path.' }
    if ($LiteralPath -match '^[A-Za-z]:(?![\\/])') { throw 'Use an absolute drive path or a project-relative path.' }
    $base = $ExecutionContext.SessionState.Path.CurrentFileSystemLocation.Path
    $fullName = [IO.Path]::GetFullPath([IO.Path]::Combine($base, $LiteralPath))
    if ($fullName -match '^[\\/]{2}') { throw 'Network paths are not supported.' }
    $root = [System.IO.Path]::GetPathRoot($fullName)
    if ([IO.Path]::DirectorySeparatorChar -eq [char]92 -and ([IO.DriveInfo]::new($root).DriveType -eq [IO.DriveType]::Network -or $fullName.Substring($root.Length).Contains(':'))) {
        throw 'Use a local file on a physical or local virtual drive.'
    }

    # Inspect from the root so a redirected ancestor cannot change which file the client reads.
    $cursor = $root
    foreach ($part in $fullName.Substring($root.Length).Split([char[]]@([System.IO.Path]::DirectorySeparatorChar), [StringSplitOptions]::RemoveEmptyEntries)) {
        $cursor = [IO.Path]::Combine($cursor, $part)
        $item = Get-Item -LiteralPath $cursor -Force -ErrorAction Stop
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Links and junctions are not allowed for imports.' }
    }
    if (-not [IO.File]::Exists($fullName)) { throw 'Expected one local file.' }
    return [IO.FileInfo]::new($fullName)
}

<#
@brief Throw on a structured failure without automatically resending any published changes.
#>
function Invoke-LibraryCall {
    param([string] $Name, [hashtable] $Arguments)
    $reply = Invoke-MDHarborTool -Client $client -Toolset Library -Name $Name -Arguments $Arguments
    if (-not $reply.ok) { throw $reply.error }
    return $reply
}

<#
@brief Associate reviewed input bytes with the selected local file and scope without exporting a path.
#>
function Get-SourceIdentity {
    param([string] $Name, [byte[]] $Content)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = [BitConverter]::ToString($sha.ComputeHash($Content)).Replace('-', '')
        $identity = @($Name, $Session, $AppendTo, $Title, $Folder, $hash) -join [char]0
        return [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($identity))).Replace('-', '')
    } finally { $sha.Dispose() }
}

if ($Open -and (-not $Apply -or $Session -cne 'project')) { throw 'Open requires an explicit project import.' }
if ($AppendTo -and $Folder) { throw 'AppendTo selects an existing document. Omit Folder.' }
if ($Apply -and -not $Plan) { throw 'Preview first and pass the reviewed result using -Plan.' }
if (-not $Apply -and ($Plan -or $IncludeAttachments)) { throw 'Plan and IncludeAttachments require Apply.' }

# Bind the client to the local project before sending the source to any listener.
if (-not $ExpectedProject) {
    # The same skill may live under the project root or its bundled plugin.
    $root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))
    if (Test-Path -LiteralPath (Join-Path $root 'MDHarbor.uplugin') -PathType Leaf) {
        $root = [IO.Path]::GetFullPath((Join-Path $root '../..'))
    }
    $choices = @(Get-ChildItem -LiteralPath $root -File -Filter '*.uproject')
    if ($choices.Count -ne 1) { throw 'Specify ExpectedProject to identify the intended editor.' }
    $ExpectedProject = $choices[0].BaseName
}
if ($Apply -and $Plan.project -cne $ExpectedProject) { throw 'The reviewed project differs. Preview the import again.' }

$source = Get-LocalMarkdownFile $Path
if ($source.Extension -notin '.md', '.markdown') { throw 'Select a .md or .markdown file.' }
if ([string]::IsNullOrWhiteSpace($Title)) { $Title = [IO.Path]::GetFileNameWithoutExtension($source.Name) }
$client = Connect-MDHarbor -ExpectedProcessId $ExpectedProcessId
$library = Invoke-LibraryCall 'DescribeLibrary' @{ session = $Session }
if ($ExpectedProject -and $library.project -cne $ExpectedProject) { throw 'A different Unreal project owns the MCP listener.' }
if ($source.Length -gt ($library.maxMarkdownLength * 4 + 3)) { throw 'The file exceeds the Markdown submission limit.' }

# Reject invalid UTF-8 instead of inserting replacement characters or guessing a legacy code page.
$bytes = [IO.File]::ReadAllBytes($source.FullName)
$sourceId = Get-SourceIdentity $source.FullName $bytes
if ($Apply -and $sourceId -cne $Plan.sourceId) { throw 'The Markdown source or destination changed. Preview the import again.' }
$markdown = [Text.UTF8Encoding]::new($false, $true).GetString($bytes)
if ($markdown.Length -and $markdown[0] -eq [char]0xFEFF) { $markdown = $markdown.Substring(1) }
if ($markdown.Length -gt $library.maxMarkdownLength -or $markdown.Contains([char]0)) { throw 'Invalid or oversized Markdown.' }

$operation = if ($AppendTo) { 'ImportSheet' } else { 'ImportMarkdown' }
$submission = @{ title = $Title; folder = $Folder; markdown = $markdown; bApply = $false; expectedId = ''; revision = ''; media = @() }
$arguments = @{ session = $Session; submission = $submission }
if ($AppendTo) { $arguments.documentId = $AppendTo }
$preview = Invoke-LibraryCall $operation $arguments
$sheetId = if ($AppendTo) { $preview.sheetId } else { $preview.sheets[0].sheetId }
if ($ExpectedDocumentId -and $preview.documentId -cne $ExpectedDocumentId) { throw 'The destination has changed. Preview the import again.' }
$reply = $preview
if ($Apply) {
    # Match the whole reviewed dependency list before resolving, reading or forwarding a single image.
    if ($Plan.scope -cne $library.scope -or $Plan.documentId -cne $preview.documentId -or $Plan.sheetId -cne $sheetId -or
        $Plan.revision -cne $preview.revision -or $Plan.operation -cne $operation -or
        ($Plan.attachments -join [char]0) -cne ($preview.attachments -join [char]0)) {
        throw 'The preview, destination or attachments changed. Preview the import again.'
    }
    if ($preview.attachments.Count -and -not $IncludeAttachments) { throw 'Review the attachment list, then opt in with IncludeAttachments.' }
    if ($preview.attachments.Count -gt $library.maxMediaCount) { throw 'Too many images. Use the in-editor file picker.' }
    $remaining = $library.maxMediaBytes
    foreach ($relative in $preview.attachments) {
        # The server returns a literal name under Attachments. Never use the Markdown URL as a system path.
        if ($relative -notmatch '^Attachments/([^/\\:]+\.(?:png|jpe?g|webp))$') { throw 'Unsupported media. Use the in-editor file picker.' }
        $name = $Matches[1]
        if ($name.StartsWith('.') -or $name -cne $name.Trim() -or $name -match '[<>|"?*\x00-\x1F]') { throw 'Invalid attachment name.' }
        $image = Get-LocalMarkdownFile ([IO.Path]::Combine($source.DirectoryName, 'Attachments', $name))
        if ($image.Length -gt $remaining) { throw 'The image budget was exceeded. Use the in-editor file picker.' }
        $content = [IO.File]::ReadAllBytes($image.FullName)
        $remaining -= $content.Length
        if ($remaining -lt 0) { throw 'The attachment changed during the import.' }
        $submission.media += @{ name = $name; data = [Convert]::ToBase64String($content) }
    }
    $submission.bApply = $true
    $submission.expectedId = if ($AppendTo) { $sheetId } else { $preview.documentId }
    $submission.revision = $Plan.revision
    $reply = Invoke-LibraryCall $operation $arguments
}

# Navigation is independent of publishing. Do not repeat an import when only navigation failed.
$opened = $false
if ($Open) {
    try {
        $null = Invoke-LibraryCall 'OpenSheet' @{ session = $Session; documentId = $reply.documentId; sheetId = $sheetId }
        $opened = $true
    }
    catch { Write-Warning ('The sheet was imported, but the editor could not open it. ' + $_.Exception.Message) }
}
$sheets = if ($AppendTo) { [pscustomobject]@{ sheetId = $reply.sheetId; title = $reply.title; hasDraft = $false } } else { $reply.sheets }
[pscustomobject]@{
    project     = $library.project
    scope       = $library.scope
    operation   = $operation
    applied     = $reply.applied
    opened      = $opened
    documentId  = $reply.documentId
    sheetId     = $sheetId
    sheets      = @($sheets)
    attachments = @($reply.attachments)
    ownerCount  = $reply.ownerCount
    revision    = $reply.revision
    sourceId    = $sourceId
}
