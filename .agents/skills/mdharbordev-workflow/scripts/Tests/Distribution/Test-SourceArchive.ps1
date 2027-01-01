#Requires -Version 5.1
<#
 @file Test-SourceArchive.ps1
.SYNOPSIS
    Inspect a MDHarbor source ZIP without extracting or executing anything inside it.
.DESCRIPTION
    Review a local release before distribution. The optional comparison requires a Git
    checkout and compares the tracked plugin files with the package, ignoring only CRLF
    versus LF in text. Use a regular, single-disk git archive. Only a Git object ID
    and a modification timestamp are accepted in comment and extra fields. Findings
    identify the category without echoing detected secrets.
.PARAMETER RelatedArchives
    Open sample and Win64 ZIP streams held by the release checker. A complete release
    cannot include comments, even a commit ID. The caller retains ownership of the streams.
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1 -ArchivePath ../release.zip -CompareWithSource
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string] $ArchivePath,
    [switch] $CompareWithSource,
    [IO.Stream[]] $RelatedArchives = @()
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
$source = [IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, '../../../../../../Plugins/MDHarbor'))
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$files = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$paths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$folders = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$support = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$guides = @{}
$expected = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$required = @(
    'MDHarbor.uplugin', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md', 'README_ja.md', 'CHANGELOG.md',
    'Install-Mermaid.bat', 'Tools/Mermaid/Install-Mermaid.ps1', 'Config/FilterPlugin.ini',
    'Content/Localization/MDHarbor/MDHarbor.locmeta'
)
foreach ($skill in 'mdharbor-import', 'mdharbor-export', 'mdharbor-mcp', 'mdharbor-references') {
    $required += @(".agents/skills/$skill/SKILL.md", ".agents/skills/$skill/agents/openai.yaml", ".claude/skills/$skill/SKILL.md")
}
$required += @(
    '.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1',
    '.agents/skills/mdharbor-references/scripts/MDHarbor.SourceControl.psm1',
    '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1',
    '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1'
)
$moduleNames = @('MDHarbor', 'MDHarborTests', 'MDHarborMcp', 'MDHarborMermaid', 'MDHarborMermaidTests')
foreach ($module in $moduleNames) {
    $subtree = if ($module -clike 'MDHarborMermaid*') { 'Mermaid/' } else { '' }
    $required += "Source/$subtree$module/$module.Build.cs"
}
$locales = @('en', 'ja', 'fr', 'de', 'ko', 'zh-Hans', 'es', 'pt-BR')
$topics = @('Index', 'Guide', 'Markdown', 'SourceControl', 'Skills', 'Extending', 'Localization', 'Testing', 'UnrealMcp', 'ThirdParty')
foreach ($locale in $locales) {
    $required += "Content/Localization/MDHarbor/$locale/MDHarbor.locres"
    foreach ($topic in $topics) {
        $required += "Docs/$locale/$topic.md"
    }
}

# Only reviewed Slate screenshots and the plugin browser icon can enter the package.
$reviewedPng = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
$reviewedPng.Add('Docs/Images/Workshop-en.png', 'D95C02875832E0F340AC1369642E8627A9D5D888641888199ADD12E56F17C18B')
$reviewedPng.Add('Docs/Images/Workshop-ja.png', '1D4AB860B6F18C7039324825A947CFB83A4AB8223B5FFBFF0E0AFC03C37B2578')
$browserIcon = 'Resources/Icon128.png'
$reviewedPng.Add($browserIcon, '14B2604BA1B123B35D6725E2880225ACB1B9A2383BF0B677B7CE90E8D6A967F1')
foreach ($name in $reviewedPng.Keys) { $required += $name }

# Pin the reviewed static vectors by name and SHA-256 in this trusted checker.
# Before repinning, check both the white Slate masks and the CSS preview in a browser. Use UTF-8 with LF and no BOM.
$reviewedIcons = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
foreach ($pin in @(
    'AlignCenter 8A467DBCA12E14D126C1F0ABBEF3755702C312DF77CF5C55A90CC43B5464E787'
    'AlignLeft 6D8220AA5AAF5541B15A75B838DCB0565BEE0A350494C714E6C97B9953920979'
    'AlignRight 59D384E63945EC4804EDD3A075A414DDEE6EA6C19286AA7C91DB5C39AD55391E'
    'Anchor 113D72B132D310F08043214A3498E3DB72AAC909286E62A8DDC8C3CF3C7BE09F'
    'Asset FE6202E0A212694A5C907185035B70A0A81212AF816F4267D5BBA1AFD0EC4162'
    'Back BBF82E079CDF7DFF15EDAFA23C8E62D4994BAD2B8923CFC0CE8AC24F0EEF3A16'
    'Blocks EFDE36DE574CE9B2035873DCD51B809B69CB0FE921F278104E0B09FF35D87E68'
    'Bold 7F34A1EE28AB798E5E960B9D69DB212723BC7F492D62AA4B829EF1FBB4768529'
    'Book 389ED72B53A400AB3CA0DA656D1BF2A3C1E69EEBE20FE17DAF3C05EBA30E3CA6'
    'BoxChecked 34843B936A152E16EB92D9E9CAE579EE122C3C730D7F172D48B6A08881BCAB1F'
    'BoxEmpty 5D083FD31841DE167EE5D60E9CDB06463421B4E80368183D9F21D6B7FCC3B98F'
    'Check E48E1A2481383A5691EA3F318C9AA03A0A30F65620F39A7149644D5C3C44C906'
    'Checklist E237335125D8090C12535505D6A18A85EFA188E9DE4A39E895E2633E6EB0D2CD'
    'ClearFormat ACB2B6A32971365A11BBD9C92D1E326F6AEFCFF5855DB6DEF9D0109D1D2FA706'
    'Clock 7F45C78921FDA4D4D68617B0AA4224E5BFDBDEDC79674DB46D1DDC1EC02FC7F4'
    'Close A4BB287BDE273EC33F690783C279DF753C27DB066E67E394F751F95E8F4837DB'
    'Code A42A3659DD14C39A2584C86CF08A68F0686E5695FB235408718DE077FBC537F1'
    'Collapse 46894066EE5284D0A851671DA52627C203BC0A660F981E522BE6194159029EB2'
    'Compare 3451D7F0C62FCB2F1570ED126796D49EA3A42B5989124CB15066CDE65F9947F8'
    'Copy B379657E6F774C4773798EE65C4931D52E3E51C3200766682AB48236A14DF5E8'
    'Cut 404E9D3F6D741DA143B3EC26FA41ABE1D0D58D4F39ABC78796BD3C7A6340851E'
    'Document 270EF001891685A83DDF379395CCC85A0180F5A0EB85177CEF9B3A47072948FA'
    'Dot EC07F6A12EAFB7FA7CCEE6041D1955E047DC77CCE70607AFECAB5BD5C3D93461'
    'Down 519A7C86F1AE33781F57B500782088550955CEC22C35FFE6F2A0FE54E38345D6'
    'Download 77A1771499964790C4495D152BF070AE102F2A6BBF5DD1C24A0C5833E718E3DA'
    'Edit 40E06A2866C059A59404EA01929044E3435629C39119118C6F9DAA31F68AB1C8'
    'Expand 70609DA0619A920608F6D9EDAB3CD801E8064A47F4CB32E4EDF75B3B7F988B78'
    'FillCells CD95B6D445A23FBF206B2C3607720B9B9659E0EEC97903188C811A02ECA08608'
    'Filter 6907DEBBE7964D10911877AB6C5986FB3A9E985A4F71C25C4515D412BDFE85F6'
    'Find ACC21FBA05D9E3441B6C2F5032C58E09654D337EA70F581A1ACA73C79E00B1D3'
    'Focus 0B0E39194A1F3DAADCAB96261A4A3CFC1C7F81043BB348AC67B7FEFDCE1B69E7'
    'Folder F9DDFC76DF802F07F1D8660C37387F4827B5C13856075CD62CA7A4422E3E6CB9'
    'FolderPlus C774FEDAC19CA9080B3A16419CC84F62EA6AE408930D3FEBD3518277857C4DB6'
    'FontSize 8FE4C22A66408D531917FB0725829C04456C557FEF5AF53F21C10E7ECD267E2A'
    'Forward DA5EE1D4059DF0DA1BD9CE9ACEF2647758A8E54BBE52AAD8517B1CCE7313846E'
    'Function D543D69A5BFED2AAB1AEC98AD4582C1508E426D663CA45FE55EED4F49C0FD409'
    'Grip 7C7DC11B4AD2FFCA7739F35AB643E628A46ACD7A92AA3DC68C862902844FFDE2'
    'Heading 08F01A817124CC84AF553AFA1369106953DE4EA17B50923813D4D4DC7B4D31F9'
    'Highlight 8B9D0B6F34861B0BC7D2C37E6B5C8D5EB5BC9F3D588A797001452F81923D1F41'
    'History D4656B76FF3EE3C3791A1197843B3570F3ACD6BE2AE8B2FE5046DFFC579C171D'
    'Image 97BE99CFAC5E6ABA45FB644BEE1CE0508DE1684C45AB6B34984A45675B68F7C4'
    'Indent 96B950A58C5507EFC5784477EFC4AAE5EB801FB256D477A96604CCEA4D0195CF'
    'Info F6776257C179817C2E8A41E8BC2631FEBBB196946F7DCD21BFA6C393E7C250E2'
    'Insert B4401780EC3B500FB49F44220764708E4A220794C17511FE681E15F180FE7BFD'
    'InsertColumn 54E232328A26929701922EBA15818BA5880094ECB85B1067F2713FFD16456C07'
    'InsertRow 0DB25EC02894D3F56F63424F88F45A671527246955679E26C3B426EAE3B5D970'
    'Italic FA7D0D21109319F58AA836E8B5465B781979645DB0C2BDE17795961D8578E0F5'
    'Left C8559DE8805BDD94DDF912F1A0E8C82C207D6485235A376BBE53F7258BEDF76C'
    'Library 5D55FCE67BC539564F6333503CDE725A672FD9BCF59A3917E8393CAB9528FA21'
    'LineSpacing 0DF066EEA516BC74AB33520DE2F2C37BAC75E136773A89A1156D77CE76BCDBEB'
    'Link BEC6C4AF879CB259398D579557C15B3FB5FDE891B4ACE4E4E497FD06865F6AAD'
    'List 1A4DAFB2C47F5F97FC0AB98960ECCDFBAF7E15C387106CF7ABB827EA5C61ABBC'
    'MergeCells ED5E8310FDF21568FBA574D5EE7AA7F1C662D4240A6356187B9429493D77500D'
    'Minus C49D536FAB2C36028B4C422C3A5C31C7769EDE0B278E3A3AB2B8A4EE2C66D4A8'
    'More 74356E03495EA8133B46A96A26A1CD840E6AA3B715D1D958219AA3C205051C8A'
    'Move 2127D49D7EDCDBF8E3648D4AE4ABDDAD569DF9013FD0583F4B45594A301D04B1'
    'MoveBottom C0E73E3C6E2F1A13FB45E9A07F0DD0F19E48EE0B4FCFDC9E8EAC7E18DD98C07A'
    'MoveTop F4FA9098DA7D0F5CD156EF91F5FFD698BCB6CD629B4C11C5908FFB1EF7A1EF9C'
    'NewWindow C930952632DFB847D4F3891E377BE9EE3BEC560E6203B418C38890449FCA01FA'
    'NumberedList 5E26001079E1DF847CFAC50B481712C875B53235FD8B742EAA7FA18EFBE56D80'
    'Outdent A7348E367646AEC125B0545F4223E307E9413350D4818BE142E5E38A584003F3'
    'Outline 20B5FA29E6A1CC332BCCA7DB234ECD7579D83841C72EFD681F31C7DFABEB774E'
    'Paragraph 81E52B4422C3976D167FCA5CE65D8311FDF299A593AE5CA97CC98FE2B7AE6E9F'
    'Pin 5F29E480AFB4E8E76D72F86601B9C46222EDF4F748AC0E1F526C08058013834E'
    'Plus 456DCFEF06286F303C89F4F7653276E400AACF6104E3CB90E65AF2FAF3A64481'
    'Preview A132691D0D64ADF1D3003E1875E619B65B56E2FAE4AAD3732CD89846F75FC604'
    'Property 7ECC00D9D43DEDB4410D748EADF865AA1D4F74AB9693A59A6A09B0163B0EEC8B'
    'Quote D151695DBE320605743AD5848A5DDD5905D095650003A975F2433DCD2F7812B0'
    'Redo 0C2EBAE215FDCDFD357871885327EB00D7B44592CC1EB845E34E14C1DCDC524F'
    'Refresh 4485AEA01A642EEC668C421E089CEF823657C5955E455B00CA851F0B2AE39119'
    'Replace D2FEB481E232A99E1DE964D9B5099A09A57FB115AA4E6611D22CA4FCDFD91436'
    'ResizeLeft 167DA95F7D2E543C7010A002E623223D5889CE8F886090A6DC33A68C38242CB2'
    'ResizeRight 69AF683A54DF62FC2BEF24DAED804A646C9CF18DC195214BD1004FF473F664C9'
    'Right 2AE63912F3C2AB55D72614E252B85CFFD547070CF10C9FB47150157C5A2AA5FE'
    'Save DD6E2326444AD269991C629FA7119A68F2D11FDDA6844F0FC7FE5927341CB80E'
    'Search AB02ADD9A8788F8A7DA52FAAD1F67BB6321D3A96CD85DEA2DDA1822B1B767EA2'
    'Settings 02861915AFB469D489FB0C27E8C15FFE94D22A14A59D24F673714625A58FB209'
    'Sheets B15DF7C936A41312FF31678BF41C1CDB23B5150FA923C6C5B1D09BEFB511B69C'
    'Source 4EC4C71F2ADA5571445BBCABEA00FFC01BA584DF8F38FAD570988FA7693C72AD'
    'Split F13C30D72FEB579493F565130903DF42A84A7C6A9EC1E3205FFBC3B604965A21'
    'Strike C53F9F11E194F3E2553C69A8035FF426B2AE3CED910B68907D9C8D9986F4B8C1'
    'Swap 2E744625474AE2A19526975D52144F79EE2D91D619AD2310D1D2853D740E9A09'
    'Table BFBE4BE7697763F70753705AE26446715EABD430381F621051F46F7376426CD5'
    'Tag 837FFC20B486B7DF3F9F205634E5DAFEB587E5766CE53AAD7FF2BB36A8B6B523'
    'Template 142EE05AC4AB0E65A1944BB5E4A74ADE1ECCA1C60FF6EDDCE9851B0B96439BFA'
    'TextColor 0C75174A57CA9D9DE9DD3707501E7BF55D7655F8BFD73D6E6FAFDC29D3653063'
    'Trash BD99327BE68A405BEFC0146DDED1E9A5D058853704616454440D3C4C0432F576'
    'Type F100A31F06143D8ECB481B6C5F54B3590552B096008756CB426D868EEE47780B'
    'Underline D7C9F582CC438490E9456706603BE040E28F327AC934900FC6D741A20707BCED'
    'Undo 4338CE1FA84F04836EB2C25E55A8C75682827EACABC703039B7AA7011C9BC969'
    'UnmergeCells 3D7A3E93AAE2793A9B467A06377A3A67B5590CDBB584947A312273B31B018EE2'
    'Up 8964C67EE2715DC09BF621785D4DB2EB4F8C7FB8FF607002277DBE6F58C48480'
    'Upload 33E993DF498BFF093F49DBD31B5EB03E6EF49E797973075F7159DB723226C137'
    'Video 2DC92BCECE22D44D57DD835765EE6B0AF01F5F7E0B7895C87EED2A871F153D46'
    'Warning 4772B9F1A05747368D012CB33CB6C13C920457FC05D1EC6182184CC053420AF0'
)) {
    $stem, $sha = $pin.Split(' ')
    $resource = "Resources/Icons/$stem.svg"
    $reviewedIcons.Add($resource, $sha)
    $required += $resource
}

<#
 @brief Accept only previously reviewed geometry. Never parse or render SVG supplied by an archive.
 @details A changed tag, external URL, event handler, namespace or file substitution changes the digest.
#>
function Assert-ReleaseIcon([string] $Name, [string] $Text) {
    $data = [IO.MemoryStream]::new($utf8.GetBytes($Text.Replace("`r`n", "`n")), $false)
    try { $actual = (Get-FileHash -InputStream $data -Algorithm SHA256).Hash }
    finally { $data.Dispose() }
    if ($actual -cne $reviewedIcons[$Name]) { throw "Unreviewed vector data in $Name." }
    # Keep the browser fallback for both filled and outlined icons when updating an otherwise valid pin.
    if (!$Text.Contains('svg:root [fill="#FFFFFF"]') -or !$Text.Contains('svg:root [stroke="#FFFFFF"]')) {
        throw "Missing browser preview rules in $Name."
    }
}

<#
 @brief Allow source, plugin localization and reviewed support files only.
#>
function Test-ReleaseName([string] $Name) {
    if ($Name -cmatch '^(?:\.gitignore|\.gitattributes|MDHarbor\.uplugin|LICENSE|README(?:_ja)?\.md|CHANGELOG\.md|THIRD_PARTY_NOTICES\.md|Config/FilterPlugin\.ini|Install-Mermaid\.bat)$') { return $true }
    if ($Name -cmatch '^\.(?:agents|claude)/') { return $Name -cin $required }
    if ($Name -cmatch '^Content/') { return $Name -cin $required }
    if ($Name -cmatch '^Resources/') { return $Name -ceq $browserIcon -or $reviewedIcons.ContainsKey($Name) }
    if ($Name -match '(?:^|/)(?:\.|Saved/|Binaries/|DerivedDataCache/|Intermediate/|Content/|node_modules/|MDHarborDocs/|Resources/|Attachments/)') { return $false }
    if ($Name -cmatch '^Docs/') { return $Name -cin $required }
    return $Name -cmatch '^(?:Source/(?:MDHarbor(?:Tests|Mcp)?|Mermaid/MDHarborMermaid(?:Tests)?)/[\w./-]+\.(?:h|inl|cpp|Build\.cs)|Tools/Mermaid/Install-Mermaid\.ps1)$'
}

<#
 @brief Check common disclosure patterns without collecting the string that matched.
#>
function Assert-ReleaseText([string] $Value, [string] $EntryName = '') {
    $emailScan = $Value
    if ($EntryName -ceq 'THIRD_PARTY_NOTICES.md') {
        # The original OpenSSL and SSLeay acknowledgments contain public author addresses.
        # Accept only the complete reviewed section in this file. Scan all surrounding text.
        $lf = [string][char]10
        $emailScan = $Value.Replace([string][char]13 + $lf, $lf)
        $heading = $lf + '## OpenSSL and original SSLeay notices' + $lf
        $start = $emailScan.IndexOf($heading, [StringComparison]::Ordinal)
        if ($start -lt 0) { throw 'Missing OpenSSL notices.' }
        $start++
        $fence = $lf + '```' + $lf
        $end = $emailScan.IndexOf($fence, $start, [StringComparison]::Ordinal)
        if ($end -lt 0) { throw 'Incomplete OpenSSL notices.' }
        $length = $end + $fence.Length - $start
        $section = [IO.MemoryStream]::new($utf8.GetBytes($emailScan.Substring($start, $length)), $false)
        try { $hash = (Get-FileHash -InputStream $section -Algorithm SHA256).Hash }
        finally { $section.Dispose() }
        if ($hash -cne '3FBB1E1872D89038C2F4A3757FB78C62F253C8E36FD1B4C4424796100A9C36FA') {
            throw 'Review the changed OpenSSL license text and acknowledgments.'
        }
        $emailScan = $emailScan.Remove($start, $length)
    }
    if ($emailScan -match '(?i)\b[\w.+%-]+@[\w.-]+\.[a-z]{2,}\b') { throw 'Possible email address in source ZIP.' }
    if ($Value -match '(?i)\b[a-z]:[\\/]+Users[\\/]+|/(?:Users|home)/[^\s/]+/') { throw 'Possible home directory in source ZIP.' }
    if ($Value -match '(?i)-----BEGIN [A-Z ]*PRIVATE KEY-----|\b(?:gh[porsu]_[a-z0-9]{28,}|github_pat_[a-z0-9_]{44,}|AKIA[A-Z0-9]{16}|sk-(?:proj-)?[a-z0-9_-]{32,})') {
        throw 'Possible credential in source ZIP.'
    }
}

<#
 @brief Accept an empty extra field or Git's single UT modification time, in either ZIP header.
#>
function Read-ReleaseTimestamp([IO.BinaryReader] $Reader, [int] $Length) {
    if (!$Length) { return -1L }
    # UT consists of a tag, a length, a field mask and one Unix timestamp.
    if ($Length -ne 9 -or $Reader.ReadUInt16() -ne 0x5455 -or
        $Reader.ReadUInt16() -ne 5 -or $Reader.ReadByte() -ne 1) {
        throw 'Unsupported ZIP extra field. Regenerate with git archive using only the modification time.'
    }
    return [long]$Reader.ReadUInt32()
}

<#
 @brief Check the narrow release ZIP format before .NET reads entries or decompresses data.
 @details Windows PowerShell 5.1 does not expose ZIP comments or extra fields. Inspect both
          copies of each header and account for every byte outside the compressed payloads.
#>
function Assert-ReleaseMetadata([IO.Stream] $Stream, [switch] $Generated) {
    $limit = if ($Generated) { 640MB } else { 96MB }
    $maxEntries = if ($Generated) { 8192 } else { 4096 }
    if ($Stream.Length -lt 22 -or $Stream.Length -gt $limit) { throw 'Unexpected ZIP size.' }
    $reader = [IO.BinaryReader]::new($Stream, $utf8, $true)
    try {
        # Only standalone Git archive inspections may accept an object ID. The three
        # release builders produce no ZIP comments. Never print an untrusted comment.
        $found = $false
        $lengths = if ($RelatedArchives.Count) { 0 } else { 0, 40, 64 }
        foreach ($length in $lengths) {
            $end = $Stream.Length - 22 - $length
            if ($end -lt 0) { break }
            $Stream.Position = $end
            if ($reader.ReadUInt32() -ne 0x06054b50) { continue }
            $disks = $reader.ReadUInt32()
            $onDisk = $reader.ReadUInt16()
            $count = $reader.ReadUInt16()
            $size = [long]$reader.ReadUInt32()
            $directory = [long]$reader.ReadUInt32()
            if ($reader.ReadUInt16() -ne $length) { continue }
            if ($length -and [Text.Encoding]::ASCII.GetString($reader.ReadBytes($length)) -cnotmatch '\A[0-9a-f]+\z') { break }
            $found = $true
            break
        }
        if (!$found) { throw 'Unexpected ZIP trailer or comment.' }
        if ($disks -or $onDisk -ne $count -or $count -lt 1 -or $count -gt $maxEntries -or $directory + $size -ne $end) {
            throw 'Expected a single-disk ZIP with a valid entry count and no ZIP64 or extra records.'
        }

        # A regular Git archive orders its local records exactly like its central directory.
        $next = 0L
        $cursor = $directory
        for ($i = 0; $i -lt $count; $i++) {
            $Stream.Position = $cursor
            if ($cursor + 46 -gt $end -or $reader.ReadUInt32() -ne 0x02014b50) {
                throw 'Invalid ZIP central directory record.'
            }
            $Stream.Position += 2  # Creator version.
            # The 24 shared bytes span the required version through the filename length.
            $shared = $reader.ReadBytes(24)
            $flags = [BitConverter]::ToUInt16($shared, 2)
            $method = [BitConverter]::ToUInt16($shared, 4)
            $compressed = [long][BitConverter]::ToUInt32($shared, 14)
            $original = [long][BitConverter]::ToUInt32($shared, 18)
            $nameLength = [BitConverter]::ToUInt16($shared, 22)
            $extra = $reader.ReadUInt16()
            if ($Generated -and $extra) { throw 'Unexpected metadata in a generated ZIP.' }
            if ($reader.ReadUInt16()) { throw 'Remove individual ZIP entry comments before distribution.' }
            if ($reader.ReadUInt16()) { throw 'Split ZIP entries are unsupported.' }
            $Stream.Position += 6  # Internal and external attributes.
            $local = [long]$reader.ReadUInt32()
            # Accept only the UTF-8 and compression-level flags for stored or deflated files.
            if (($flags -band (-bnot 0x0806)) -or $method -notin 0, 8) {
                throw 'Unsupported ZIP flags or compression. Use git archive without encryption or streaming descriptors.'
            }
            if (($method -eq 0 -and $original -ne $compressed) -or (!$original -and $compressed)) {
                throw 'Unexpected payload in a stored or empty ZIP entry.'
            }
            if (!$nameLength -or $nameLength -gt 1024 -or $Stream.Position + $nameLength + $extra -gt $end) {
                throw 'Invalid ZIP name or extra field length.'
            }
            $name = $reader.ReadBytes($nameLength)
            try { $decoded = $utf8.GetString($name) }
            catch [Text.DecoderFallbackException] { throw 'Invalid UTF-8 in a ZIP filename.' }
            if (!($flags -band 0x0800) -and $decoded -cmatch '[^\x00-\x7F]') {
                throw 'Non-ASCII ZIP filenames must carry the UTF-8 flag.'
            }
            Assert-ReleaseText $decoded
            $stamp = Read-ReleaseTimestamp $reader $extra
            $cursor = $Stream.Position

            # Refuse gaps, overlapping records and alternate names visible only to some extractors.
            if ($local -ne $next -or $local + 30 + $nameLength -gt $directory) {
                throw 'Unexpected ZIP local record order, padding or overlap. Regenerate with git archive.'
            }
            $Stream.Position = $local
            if ($reader.ReadUInt32() -ne 0x04034b50 -or ![Linq.Enumerable]::SequenceEqual($shared, $reader.ReadBytes(24))) {
                throw 'ZIP local header differs from the central directory.'
            }
            $localExtra = $reader.ReadUInt16()
            if (![Linq.Enumerable]::SequenceEqual($name, $reader.ReadBytes($nameLength)) -or
                $localExtra -ne $extra -or (Read-ReleaseTimestamp $reader $localExtra) -ne $stamp) {
                throw 'ZIP local name or timestamp differs from the central directory.'
            }
            $next = $Stream.Position + $compressed
            if ($next -gt $directory) { throw 'ZIP entry overlaps its central directory.' }
        }
        if ($next -ne $directory -or $cursor -ne $end) { throw 'Unexpected data between ZIP records.' }
    } finally {
        $reader.Dispose()
        $Stream.Position = 0
    }
}

<#
 @brief Resolve an inline help link against the archive root without touching disk or the network.
#>
function Resolve-DocumentationLink([string] $Page, [string] $Target) {
    $path = [Uri]::UnescapeDataString($Target.Split('#')[0])
    if (!$path) { return $Page }
    if ($path -match '^/|[:\\\x00-\x1F]') { throw "Invalid local link in $Page." }
    $parts = [Collections.Generic.List[string]]::new()
    $parts.AddRange($Page.Split('/'))
    $parts.RemoveAt($parts.Count - 1)
    foreach ($part in $path.Split('/')) {
        if (!$part -or $part -ceq '.') { continue }
        if ($part -ceq '..') {
            if (!$parts.Count) { throw "Link outside the plugin in $Page." }
            $parts.RemoveAt($parts.Count - 1)
        } else {
            $parts.Add($part)
        }
    }
    return $parts -join '/'
}

<#
 @brief Check the links used by the shipped guides and every explicit support file in FilterPlugin.ini.
#>
function Test-ReleaseReferences {
    $links = 0
    foreach ($page in $guides.Keys) {
        # Ignore literal examples and fenced code. Only resolve relative destinations from the guides.
        $plain = $guides[$page] -replace '(?ms)^```.*?^```[^\S\r\n]*\r?$', ''
        $plain = $plain -replace '`[^`\r\n]*`', ''
        foreach ($hit in [Regex]::Matches($plain, '\[[^\]\r\n]*\]\(([^)\r\n]+)\)')) {
            $target = $hit.Groups[1].Value
            if ($target -match '^https?://') { continue }
            $name = Resolve-DocumentationLink $page $target
            if (!$paths.Contains($name)) { throw "Broken or miscapitalized local link in $page." }
            $links++
        }
    }

    # Hidden skill paths are restored by explicit rules after the hidden-directory exclusion.
    foreach ($file in $support) {
        if (!$files.Contains($file)) { throw 'A support file listed in FilterPlugin.ini is missing.' }
    }
    foreach ($file in $files) {
        if ($file -cmatch '^(?:Source/|Content/|MDHarbor\.uplugin$|\.git(?:ignore|attributes)$)') { continue }
        if (!$support.Contains($file)) { throw 'FilterPlugin.ini is missing a support file.' }
    }
    return $links
}

<#
 @brief Validate every localized help page. Parse instructions as data and never run an example from an archive.
#>
function Test-LocalizedExamples {
    $examples = 0
    $block = [regex]::new('(?ms)^```([^\r\n]*)\r?\n(.*?)^```[ \t]*\r?$', [Text.RegularExpressions.RegexOptions]::None, [TimeSpan]::FromSeconds(2))
    foreach ($topic in $topics) {
        $original = @($block.Matches($guides["Docs/en/$topic.md"]))
        foreach ($locale in $locales) {
            $page = "Docs/$locale/$topic.md"
            $body = $guides[$page]
            if ($body -notmatch '(?m)^# \S' -or $body -notmatch '(?m)^## \S') { throw "Missing help sections in $page." }
            $matchesInPage = @($block.Matches($body))
            if ($matchesInPage.Count -ne $original.Count) { throw "Missing or unexpected example in $page." }
            for ($i = 0; $i -lt $original.Count; $i++) {
                $sample = $matchesInPage[$i]
                if ($sample.Value.Replace("`r`n", "`n") -cne $original[$i].Value.Replace("`r`n", "`n")) {
                    throw "Translated instructions changed the code in $page, example $($i + 1)."
                }
                if ($sample.Groups[1].Value -ceq 'powershell') {
                    $tokens = $null
                    $diagnostics = $null
                    [void][Management.Automation.Language.Parser]::ParseInput($sample.Groups[2].Value, [ref]$tokens, [ref]$diagnostics)
                    if ($diagnostics.Count) { throw "Invalid PowerShell example in $page." }
                }
                $examples++
            }
        }
    }
    return $examples
}

if ($CompareWithSource) {
    # Git prints raw UTF-8 for the localized fixture names. Restore the caller's console encoding on exit.
    $previousEncoding = [Console]::OutputEncoding
    try {
        [Console]::OutputEncoding = $utf8
        $tracked = @(git -c core.quotepath=false -C $source ls-files -- .)
    } finally { [Console]::OutputEncoding = $previousEncoding }
    if ($LASTEXITCODE -or !$tracked.Count) { throw 'The comparison needs a Git checkout of the source.' }
    foreach ($name in $tracked) {
        # A private host can track its local pair. Neither file may enter the release.
        if ($name -cmatch '^Resources/ThirdParty/mermaid/(?:mermaid\.min\.js|LICENSE)$') { continue }
        if (!$expected.Add($name)) { throw 'Duplicate entry in the source index.' }
    }
}

. (Join-Path $PSScriptRoot 'Resolve-MDHarborReleasePath.ps1')
$path = Resolve-MDHarborReleasePath $ArchivePath -Kind File
$archive = [IO.File]::OpenRead($path)
$zip = $null
$resources = 0
$total = 0L
try {
    # Inspect, decompress and hash through a single read-only handle.
    Assert-ReleaseMetadata $archive
    foreach ($related in $RelatedArchives) {
        Assert-ReleaseMetadata $related -Generated
    }
    $zip = [IO.Compression.ZipArchive]::new($archive, [IO.Compression.ZipArchiveMode]::Read, $true, $utf8)
    foreach ($entry in $zip.Entries) {
        $name = $entry.FullName
        if (!$name.StartsWith('MDHarbor/', [StringComparison]::Ordinal) -or
            $name -match '(?:^|/)\.{1,2}(?:/|$)|//|[:\\\x00-\x1F]' -or
            (($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000) {
            throw 'Unexpected root, path or symbolic link in source ZIP.'
        }
        if ($name.EndsWith('/')) {
            if ($entry.Length -or $name -match '/(?:\.git|Saved|Binaries|Intermediate|MDHarborDocs|node_modules)/' -or
                ($name -match '/Resources/' -and $name -cnotin 'MDHarbor/Resources/', 'MDHarbor/Resources/Icons/')) {
                throw 'Unexpected directory.'
            }
            $folder = $name.Substring('MDHarbor/'.Length).TrimEnd('/')
            if ($folder -and !$folders.Add($folder)) { throw 'Duplicate directory.' }
            continue
        }
        $name = $name.Substring('MDHarbor/'.Length)
        if (!(Test-ReleaseName $name) -or !$seen.Add($name)) { throw 'Unreviewed or duplicate package entry.' }
        [void]$files.Add($name)
        # ZIP directory records are optional. Derive valid directory links only from accepted files.
        $parent = $name
        while ($paths.Add($parent) -and $parent.Contains('/')) {
            $parent = $parent.Substring(0, $parent.LastIndexOf('/'))
        }
        if ($CompareWithSource -and !$expected.Remove($name)) { throw 'Untracked or misnamed package entry.' }
        $total += $entry.Length
        if ($reviewedIcons.ContainsKey($name) -and $entry.Length -gt 2KB) { throw 'Unexpectedly large icon.' }
        if ($entry.Length -gt 8MB -or $total -gt 64MB) { throw 'Review the unexpectedly large source archive.' }
        $bytes = [byte[]]::new($entry.Length)
        $stream = $entry.Open()
        try {
            # A compressed stream may return only part of the requested entry on any read.
            $offset = 0
            while ($offset -lt $bytes.Length) {
                $size = $stream.Read($bytes, $offset, $bytes.Length - $offset)
                if ($size -le 0) { throw 'Truncated source archive entry.' }
                $offset += $size
            }
            if ($stream.ReadByte() -ne -1) { throw 'Incorrect entry size.' }
        } finally { $stream.Dispose() }
        if ($CompareWithSource) { $local = [IO.File]::ReadAllBytes([IO.Path]::Combine($source, $name)) }
        if ($reviewedPng.ContainsKey($name)) {
            # Treat the preview as opaque bytes. Do not invoke any image decoder.
            $picture = [IO.MemoryStream]::new($bytes, $false)
            try { $pictureHash = (Get-FileHash -InputStream $picture -Algorithm SHA256).Hash }
            finally { $picture.Dispose() }
            if ($pictureHash -cne $reviewedPng[$name]) { throw 'Unreviewed PNG file.' }
            if ($CompareWithSource -and ![Linq.Enumerable]::SequenceEqual($local, $bytes)) { throw 'Different PNG file.' }
            continue
        }
        if ($name -cmatch '\.loc(?:res|meta)$') {
            $resources++
            if (!$bytes.Length) { throw 'Missing translation data.' }
            if ($CompareWithSource -and ![Linq.Enumerable]::SequenceEqual($local, $bytes)) { throw 'Translation bytes differ from source.' }
            Assert-ReleaseText ([Text.Encoding]::ASCII.GetString($bytes))
            Assert-ReleaseText ([Text.Encoding]::Unicode.GetString($bytes))
            Assert-ReleaseText ([Text.Encoding]::Unicode.GetString($bytes, 1, $bytes.Length - 1))
            continue
        }
        $text = $utf8.GetString($bytes)
        if ($text.Contains([char]0) -or $text.Contains([char]0xFFFD)) { throw 'Unexpected binary data or damaged text.' }
        Assert-ReleaseText $text $name
        if ($reviewedIcons.ContainsKey($name)) { Assert-ReleaseIcon $name $text }
        if ($name -ceq 'Config/FilterPlugin.ini') {
            # Unreal includes all of Resources before applying this filter. The deny rule must come first.
            $resourcesExcluded = $false
            $inFilter = $false
            foreach ($line in $text -split '\r?\n') {
                $rule = $line.Trim()
                if (!$rule -or $rule.StartsWith(';')) { continue }
                if ($rule.StartsWith('[')) {
                    $inFilter = $rule -ceq '[FilterPlugin]'
                    continue
                }
                if (!$inFilter) { continue }
                if ($rule -ceq '-/Resources/...') {
                    if ($resourcesExcluded) { throw 'Duplicate Resources exclusion in FilterPlugin.ini.' }
                    $resourcesExcluded = $true
                } elseif ($rule.StartsWith('/')) {
                    $fileName = $rule.Substring(1)
                    if ($fileName -match '^Resources/' -and (!$resourcesExcluded -or !(Test-ReleaseName $fileName))) {
                        throw 'Unexpected Resources inclusion in FilterPlugin.ini.'
                    }
                    [void]$support.Add($fileName)
                } elseif (!$rule.StartsWith('-')) {
                    # Relative and tagged include patterns could silently restore a whole resource tree.
                    throw 'Use an explicit plugin-relative path starting with / for each FilterPlugin.ini inclusion.'
                }
            }
            if (!$resourcesExcluded) { throw 'FilterPlugin.ini must exclude Resources before restoring the reviewed icons.' }
        }
        if ($name.EndsWith('.md') -and !$name.StartsWith('Tests/Fixtures/')) { $guides[$name] = $text }
        if ($name -cmatch '\.ps(m)?1$') {
            # Parsing catches damaged scripts without running code shipped inside the archive.
            $tokens = $null
            $errors = $null
            $scriptText = $text.TrimStart([char]0xFEFF)
            if ($scriptText -cmatch '[^\x00-\x7F]' -and $text[0] -ne [char]0xFEFF) {
                throw "Include the UTF-8 BOM so Windows PowerShell reads $name correctly."
            }
            if ($scriptText -notmatch '(?im)^#requires -Version 5\.1\s*$') { throw "Review the Windows PowerShell requirement in $name." }
            [void][Management.Automation.Language.Parser]::ParseInput($scriptText, [ref]$tokens, [ref]$errors)
            if ($errors.Count) { throw 'A packaged PowerShell script does not parse.' }
        }
        if ($CompareWithSource -and !$text.Replace("`r`n", "`n").Equals($utf8.GetString($local).Replace("`r`n", "`n"), [StringComparison]::Ordinal)) {
            throw "Archive text differs from the tracked copy of $name."
        }
        if ($name -ceq 'LICENSE' -and (!$text.Contains('MIT License') -or !$text.Contains('Copyright (c) 2026 OKKU-Okuda'))) {
            throw 'The agreed license notice is missing.'
        }
        if ($name -ceq 'MDHarbor.uplugin') {
            $descriptor = $text | ConvertFrom-Json
            if ($descriptor.FriendlyName -cne 'MDHarbor' -or $descriptor.CreatedBy -cne 'OKKU-Okuda' -or @(Compare-Object $moduleNames $descriptor.Modules.Name -CaseSensitive).Count) {
                throw 'Review plugin attribution and module list.'
            }
            foreach ($module in $descriptor.Modules) {
                if ($module.Type -cnotin 'Editor', 'EditorNoCommandlet') { throw 'A module escaped the editor target.' }
                if ($module.Name -clike 'MDHarborMermaid*' -and $module.LoadingPhase -cne 'None') {
                    throw 'The optional renderer and its tests must load on demand.'
                }
            }
        }
    }
    $archive.Position = 0
    $digest = (Get-FileHash -InputStream $archive -Algorithm SHA256).Hash.ToLowerInvariant()
} finally {
    if ($zip) { $zip.Dispose() }
    $archive.Dispose()
}

if ($expected.Count -or $resources -ne 9) { throw 'Tracked files or translation data are missing from the package.' }
foreach ($name in $required) {
    if (!$files.Contains($name)) { throw "Required file missing from the package: $name" }
}
foreach ($folder in $folders) {
    if (!$paths.Contains($folder) -or $files.Contains($folder)) { throw 'Unexpected empty or conflicting directory.' }
}
# Keep both installation pages aligned with the descriptor and with the archive layout.
if ($descriptor.VersionName -cnotmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Invalid plugin version.' }
foreach ($language in 'en', 'ja') {
    $page = if ($language -ceq 'en') { 'README.md' } else { 'README_ja.md' }
    $intro = $guides[$page]
    if (!$intro.Contains("MDHarbor-$($descriptor.VersionName)-source.zip") -or
        !$intro.Contains($browserIcon) -or !$intro.Contains("Docs/Images/Workshop-$language.png") -or !$intro.Contains('MDHarbor.uplugin')) {
        throw "Review the version, installation paths and preview image in $page."
    }
}
if (!$guides['CHANGELOG.md'].Contains("# MDHarbor $($descriptor.VersionName)")) {
    throw 'The change log is missing the packaged version.'
}
$links = Test-ReleaseReferences
$exampleCount = Test-LocalizedExamples
[pscustomobject]@{
    passed = $true
    files = $seen.Count
    localLinks = $links
    helpPages = $locales.Count * $topics.Count
    examples = $exampleCount
    supportFiles = $support.Count
    sourceCompared = [bool] $CompareWithSource
    localization = $resources
    icons = $reviewedIcons.Count
    screenshots = @($reviewedPng.Keys | Where-Object { $_ -clike 'Docs/Images/*' }).Count
    pluginIcon = $browserIcon
    sha256 = $digest
}
