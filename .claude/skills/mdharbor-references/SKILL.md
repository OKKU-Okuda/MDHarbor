---
name: mdharbor-references
description: Discover, verify and repair MDHarbor links to Unreal assets, Blueprints, C++ members and pins, audit forward and reverse references, and inspect document metadata without changing drafts.
---

# Trace Unreal references in both directions

Read `Plugins/MDHarbor/Docs/en/Markdown.md` for link syntax and `Plugins/MDHarbor/Docs/en/UnrealMcp.md` for tool limits. Display names can be localized. Keep canonical object paths and reflected identifiers in Markdown. Code examples, literal spans and comments do not establish dependencies.

## Discover the target

Use Windows PowerShell 5.1 or PowerShell 7 on Windows at the project root with UE 5.9 and local Unreal MCP.

```powershell
Import-Module './Plugins/MDHarbor/.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1'
$projects = @(Get-ChildItem -LiteralPath . -File -Filter '*.uproject')
if ($projects.Count -ne 1) { throw 'Select one Unreal project.' }
$client = Connect-MDHarborProject -ProjectFile $projects[0].FullName
$refs = @{ Client=$client; Toolset='References' }
$library = @{ Client=$client; Toolset='Library' }
$owners = Invoke-MDHarborTool @refs -Name FindOwners -Arguments @{query='/Script/Engine.Actor'; bNative=$true}
if (!$owners.ok) { throw $owners.error }
$owners.items | Select-Object owner
```

Replace example queries with the intended owner. Choose an exact returned object path. For a property use `kind='property'`. For a pin use `kind='parameter'` and the full function target as `owner`. Check direction, inherited members and similarly named Blueprint-generated classes. Never call the referenced function.

```powershell
$owner = '/Script/Engine.Actor'
$members = Invoke-MDHarborTool @refs -Name ListMembers -Arguments @{owner=$owner; query='Location'; kind='function'}
if (!$members.ok) { throw $members.error }
$members.items | Select-Object member, target
$resolved = Invoke-MDHarborTool @refs -Name ResolveReference -Arguments @{target=$owner}
if (!$resolved.ok) { throw $resolved.error }
$resolved | Select-Object target, markdown
```

## Audit and repair

Use `Ctrl+K` to edit an existing link or choose **Reference** to insert a type, property, function or pin. The **Inline** and **Card** presentations share the same target. A standalone card adds `<!-- mdharbor:card -->` after the link. Preserve that marker, custom captions and Markdown titles when repairing a destination. `Ctrl+Shift+K` removes the link while keeping the caption. In a reading view click the label, or use `Ctrl+click` while editing.

- Use `InspectMarkdown` with `bResolve=true` to distinguish a real link from an example. Review the original source slice before any edit. Offsets count UTF-16 units and end offsets are exclusive.
- Query `ListReferences` with exact `session`, `documentId` and `bResolve=true`. Compare the resolution target to the source. Use `FindBacklinks` with the same session and target. An owner search includes its members. A specific member isolates that member. An empty document ID searches the library.
- Follow every `nextOffset` through `-1`, refine truncated discovery queries and compare language variants. Report document, sheet, line, unresolved target and a verified candidate. Distinguish a renamed asset from an unavailable plugin or unloaded library.
- For a requested repair use `ResolveReference.markdown` or preserve a deliberate user label and replace only the verified target span. Preview with the complete sheet revision. Avoid global replacement. Read the updated sheet, rerun `ValidateLinks` and verify both directions. Keep local edits and drafts intact.

To inspect metadata formatting only, run `Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1 -Root ./MDHarborDocs` in preview mode. Pass the project's actual library directory to `-Root` if it uses an earlier location. The formatter skips previous folder metadata and template names. It does not repair asset links. Use `-Apply` only after reviewing a requested whitespace-only change. Keep client configuration, caches, drafts and credentials out of diffs.
