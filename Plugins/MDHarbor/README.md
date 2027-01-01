# MDHarbor

<img align="right" src="Resources/Icon128.png" width="88" height="88" alt="MDHarbor">

**[日本語で読む](README_ja.md)** · [Changes](CHANGELOG.md) · [Markdown reference](Docs/en/Markdown.md) · [Editor guide](Docs/en/Guide.md)

Write Markdown specifications in Unreal Editor. Select text to format it, drag a handle to resize an image, or rearrange a checklist without separating a task from its subtasks. Open the linked Blueprint, data asset or native class from the page that describes it.

**Unreal Engine C++ powers Markdown rendering, editing, import and export.** Slate renders text and tables directly, so you can edit them in place. Only [Mermaid diagram previews](Docs/en/ThirdParty.md) use an optional JavaScript library.

![Visual editing in a sample workshop sheet with a nested checklist, a floating format bar and an image](Docs/Images/Workshop-en.png)

| Package | Environment | What you need |
| --- | --- | --- |
| 0.7.1 · prebuilt plugin | Unreal Engine 5.9 · Win64 | Build ID `61469031` · no local build required |
| 0.7.1 · editor plugin source | Unreal Engine 5.9 · Win64 | A C++ project and the Development Editor toolchain |

The plugin runs in the editor. Its core editing features work offline. No Mermaid setup, AI client or MCP connection is required. Skyloom Relay is available separately in the sample package.

[English](Docs/en/Index.md) · [日本語](Docs/ja/Index.md) · [简体中文](Docs/zh-Hans/Index.md) · [한국어](Docs/ko/Index.md) · [Français](Docs/fr/Index.md) · [Deutsch](Docs/de/Index.md) · [Español](Docs/es/Index.md) · [Português (Brasil)](Docs/pt-BR/Index.md)

## Prebuilt plugin

Check `BuildId` in your UE installation's `Engine/Binaries/Win64/UnrealEditor.modules`. If it is `61469031`, download [`MDHarbor-0.7.1-UE5.9-Win64.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-UE5.9-Win64.zip). If it differs, use the source package below.

Before opening the ZIP, verify it against the matching `.sha256` linked in the [v0.7.1 release table](https://github.com/OKKU-Okuda/MDHarbor/releases/tag/v0.7.1). Close UE, move any previous copy aside and extract `MDHarbor` into the project's `Plugins` directory, including `.agents` and `.claude`. Enable **MDHarbor**, restart and choose **Window → MDHarbor**.

## Install from source

If you are upgrading from an earlier plugin name, close the editor and move the old plugin folder outside the project's plugin search path. Update explicit plugin references in the project descriptor and rebuild. Leave the document library and its hidden folders in place. MDHarbor can still read and edit [older Markdown formats](Docs/en/Markdown.md).

1. Extract [`MDHarbor-0.7.1-source.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-source.zip) or open `Plugins/MDHarbor/` in a repository checkout. Copy the **one folder** containing the descriptor into your project's `Plugins/` directory. Keep the icons, translations and hidden skill folders alongside the source.
2. Check the layout below. Enable **MDHarbor** for the project. Close the editor and build the project's **Development Editor** target for Win64. Restart the editor.
3. Open **Window → MDHarbor**. You can also run `MDHarbor.Open` in the editor console.

```text
YourProject/
  YourProject.uproject
  Plugins/
    MDHarbor/
      MDHarbor.uplugin
      .agents/skills/
      .claude/skills/
      Source/
      Resources/Icon128.png
      Resources/Icons/
      Content/Localization/MDHarbor/
```

## Try it in a new sheet

1. Click **+** above the library and create a document. Choose **Edit**. Type `/` on an empty line and pick a checklist. Type two items. Press `Tab` on the second to make it a subtask.
2. `Shift+Tab` moves the subtask out one level. The **three dots** on a row act on that item and its children. The **six dots** next to **+** act on the whole list. Select a word to try **Bold**, **Highlight** or **Text size**. Right-click or press `Shift+F10` for context commands.
3. Drag in a local PNG or JPEG and select it. Open **Image** above the page, choose **Fit width**, then **Apply**. Drag a blue dot at the bottom to resize. To put the image above the list, right-click the six dots beside it, choose **Move or swap → Move before…** and select the list.
4. Press `Ctrl+E` to inspect the Markdown. A successful `Ctrl+S` returns to reading. Other sheets keep their drafts. Use `Ctrl+P` to find a document.

Use `/class`, `/property`, `/function` and `/parameter` to link to exposed Unreal types, members and pins. Following a link opens the target. The plugin never calls the documented function. Outside Unreal the label stays readable. See the [editor guide](Docs/en/Guide.md) and the [format reference with examples](Docs/en/Markdown.md).

## Keep context while editing

- Press `Ctrl+Shift+P` to compare the current draft with another sheet in a separate read-only window. Open more previews as needed. A draft preview is a snapshot. Refresh shows the latest saved copy.
- Paste an HTTP or HTTPS URL to insert an inline link, even on an empty line. Select text first to keep it as the label. To create a card, choose **Card** in `Ctrl+K` or use `/linkcard`. The editor suggests titles from the URL without contacting the site.
- Open the gear menu with `Ctrl+,` for appearance, extensions, AI skills and project settings. Search `F1` for a command or key. See [Extending the editor](Docs/en/Extending.md) to register commands, shortcuts and Markdown handlers in your own module.

## Follow changes to a specification

New libraries use `MDHarborDocs/` at the project root. If only the previous folder exists, MDHarbor keeps using it. If both exist, MDHarbor uses `MDHarborDocs/`. Keep `spec.json`, `Sheets/*.md` and referenced media in `Attachments/` together. Leave `.mdharbor_drafts/` and `.mdharbor_cache/` local. Existing one-line JSON can be [reformatted separately](Docs/en/SourceControl.md) without changing keys or values.

- The editor installs [ignore rules](Docs/en/SourceControl.md) when it initializes the library. It honors the active Perforce filename, keeps Git rules in the library and detects Mercurial or Subversion in the background. No script is required to set up exclusions.
- Reading views pick up changes on disk. The gear opens **Preferences**, where you can switch automatic reload off for this project. `F5` reads from disk even when source control is disconnected. An active edit stays in place for comparison. Choose **Reload document list** to register new Markdown files. Opening the editor or saving an unrelated draft leaves unregistered files alone.
- With source control connected, opening a sheet checks for updates by default. After rapid tab changes, MDHarbor checks the last sheet you selected. A down arrow on its tab indicates incoming changes. See **Related → Revision control** for details. To turn off the check, open **Preferences → General and extensions → Check for updates when opening a sheet**.
- Checking does not download a file. Git compares against the last fetched upstream. Fetch and update in your Git client. Perforce checks files mapped by the client `View` and already synced to your workspace. **Get latest sheet** in Perforce or Subversion updates only the selected Markdown file on request, after checking for local changes, drafts and conflicts. Use your client for [special Perforce paths and multi-file changes](Docs/en/SourceControl.md).

## Mermaid extension

Open **Preferences → General and extensions** to enable Mermaid or install its preview files. You can write a `mermaid` or `mmd` fence without the renderer. Opening a document never starts a download. Settings are per user and project.

On Windows, double-click [Install-Mermaid.bat](Install-Mermaid.bat). It checks the installed files and the local npm cache first. On a cache miss, you can approve a download of the pinned archive from `registry.npmjs.org`. No Node.js or npm installation is needed. For an offline install, drop the original `mermaid-11.14.0.tgz` onto the batch file. These commands run from the plugin folder.

```powershell
./Install-Mermaid.bat -Check -NoPause
./Install-Mermaid.bat -FromCache -NoPause
./Install-Mermaid.bat -AllowDownload -NoPause
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./Tools/Mermaid/Install-Mermaid.ps1 -ArchivePath '../downloads/mermaid-11.14.0.tgz'
```

`-NoPause` alone stays offline. The installer verifies the archive and the two extracted files. It refuses conflicting files and never runs package scripts. After an external installation, choose **Check again**. A session started with `-NoMDHarborMermaid` keeps the browser preview unavailable.

Only the optional renderer module links WebBrowser. Its local script and license live in `Resources/ThirdParty/mermaid/`. The source package excludes both files. See [third-party components](THIRD_PARTY_NOTICES.md).

## Project skills

Choose **Preferences → AI skills → Check status**. Each [project skill](Docs/en/Skills.md) has its own card for Markdown import, export, Unreal MCP or references. Open **Files** to inspect each target, then apply the skill to Codex, Claude Code or both. Start a new session at the project root to discover the changes.

At editor startup, MDHarbor compares installed files with the bundled copies and notifies you when a recognized older version can be updated. This check is optional and local. It never installs files automatically. Locally edited files are protected.

## Bring in Markdown

Use the editor's import command, or preview a local file from the project root with Windows PowerShell 5.1 or PowerShell 7 and the editor's Unreal MCP server running.

Windows already includes PowerShell 5.1. If local scripts are restricted, start a fresh session with `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned` before running the example. This applies only to that process. Check the source and signature of downloaded files and follow your organization's policy.

```powershell
$scripts = './Plugins/MDHarbor/.agents/skills/mdharbor-mcp/scripts'
Import-Module (Join-Path $scripts 'MDHarbor.Mcp.psm1')
$import = Join-Path $scripts 'Import-MDHarborMarkdown.ps1'
$project = @(Get-ChildItem -LiteralPath . -File -Filter '*.uproject')
if ($project.Count -ne 1) { throw 'Select the intended project first.' }
$client = Connect-MDHarborProject -ProjectFile $project[0].FullName
$options = @{ ExpectedProject = $client.ProjectName; ExpectedProcessId = $client.EditorProcessId }
$plan = & $import -Path './Incoming/Building.md' -Folder 'Systems' @options
$plan | Select-Object project, scope, documentId, sheetId
$plan.attachments | ForEach-Object { Write-Output $_ }
```

The preview leaves the library unchanged. See [how to apply a reviewed import](Docs/en/UnrealMcp.md) for images, adding sheets to an existing document, project selection and verification. The [project skills](#project-skills) use the same client.

## Editor modules

| Module | Purpose |
| --- | --- |
| `MDHarbor` | Document storage, visual editor, references and [public extension API](Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) |
| `MDHarborMcp` | Four [Unreal MCP toolsets](Docs/en/UnrealMcp.md) for documents, references, Markdown structure and isolated interaction replay |
| `MDHarborTests` | [Editor regression tests](Docs/en/Testing.md) run with `Automation RunTests MDHarbor.` |
| `MDHarborMermaid` | Optional diagram rendering, loaded only with a usable browser and verified local files |
| `MDHarborMermaidTests` | Renderer-specific automation in its own module under `Source/Mermaid/` |

Use the [extension example](Docs/en/Extending.md) to register commands, code fences, settings actions and transfer hooks from another module. The [localization guide](Docs/en/Localization.md) covers the English source strings and seven translations.

Original plugin code and documentation are available under the [MIT license](LICENSE). The standalone plugin package omits the optional sample game.

The MDHarbor plugin was generated with OpenAI Codex.
