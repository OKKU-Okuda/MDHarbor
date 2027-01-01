# Verify MDHarbor

[User guide](Guide.md) · [Unreal MCP](UnrealMcp.md) · [Source control](SourceControl.md) · [All languages](../../README.md)

> Development scripts live at the root of the MDHarbor repository. Run their examples from `Plugins/MDHarbor` in a full checkout. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Run editor automation

Build the project’s UE 5.9 **Development Editor** target. [MDHarborTests](../../Source/MDHarborTests/Private) registers during `PostEngineInit`. Use Session Frontend or enter this in the editor console.

```text
Automation RunTests MDHarbor.
```

For a separate unattended run, install the plugin under `Plugins/MDHarbor/`. Set `UE_ROOT` to the Unreal installation directory containing `Engine`. Close the interactive editor for that project after saving your work. Run these commands in one PowerShell session.

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

Check that the filter found tests and every result succeeded. Repeat with `-culture=ja`. UE startup checks appear separately. If Japanese startup checks fail, compare with the plugin disabled in a disposable project before attributing them to MDHarbor.

| Filter | Coverage |
| --- | --- |
| `MDHarbor.Storage.Loading.` | Atomic replacement, cancellation, draft revisions, consistent reads and normalized offsets |
| `MDHarbor.Storage.SourceControl.` | C++ tests for JSON layout, cached revisions, ignore filenames and exclusion rules for Subversion (SVN) and Mercurial (Hg) |
| `MDHarbor.Workspace.Loading.` | Keyboard navigation, latest selection, recovery, draft comparison and shutdown |
| `MDHarbor.Workspace.Updates.` | File notifications, reload and conflict handling, single-file synchronization |
| `MDHarbor.Workspace.Inspector.` | Costly reports run only after opening the corresponding section |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | Validate URLs and switch between a card and an inline link while preserving readable Markdown |
| `MDHarbor.Slate.IndependentPreviews` | Navigate two quick previews independently and reload a published sheet without changing a draft |
| `MDHarbor.Workspace.Preferences.Appearance` | Check palette contrast, color input and applying a theme |
| `MDHarbor.Slate.Shortcuts.` | Detect key conflicts, respect IME composition and refresh help when extensions change |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | Undo styled typing separately from formatting or resizing an image |
| `MDHarbor.Slate.TextLayout` | Reopen styled text, links and headings, verify line height and spacing, and clear formatting without losing content |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | Move and duplicate nested items, check marker buttons and keep subitems with their parent |
| `MDHarbor.Slate.BlockMove` | Drop only at the indicated boundary and swap equal, separate ranges |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | Preview or cancel a resize, then apply path, description, width and alignment in a single undo step |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | Check image bounds, asynchronous loading and reuse after changing the file |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | Open asset actions, reject changes to a different sheet and edit link captions |
| `MDHarbor.Tables.` | Check row and column changes, reversible swaps across overlapping ranges, and tab-separated values with empty cells and quoted line breaks. No window is required. |
| `MDHarbor.Slate.Table` | Exchange cell ranges, insert content, resize rows and columns, merge and fill |
| `MDHarbor.Slate.TableSortHistory` | Edit a sort key, copy the visible rows, and verify the order and selection after undo and redo. |
| `MDHarbor.Slate.ShellDrop` | On Windows, obtain a generated PNG from a Shell data object (`CF_HDROP`) and insert it into a cell. The test uses a private document and leaves the mouse, clipboard and Explorer windows untouched. |
| `MDHarbor.Extensions.` | Register and remove individual features, detect collisions and roll back failed transfers |
| `MDHarbor.References.Parameter` | Find exposed Blueprint and C++ inputs, outputs and return values and preserve their links |
| `MDHarbor.Workspace.Skills.` | Review project files and block changes until the user selects a client |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | Invalid installations, editable source and fallback without a browser |
| `MDHarbor.Renderer.Mermaid.` | Renderer protocol, preview state and releasing offscreen browsers |

## Run optional editor checks

Reuse `$editor` and `$common` above. Run each command separately. Confirm that the named test ran and passed. An instruction to enable a switch means the check was skipped.


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**Japanese input on Windows** uses Microsoft IME to convert a short list of fixed phrases. The test sends known candidates to the same text input context used by table cells. It fails if the Japanese IME is unavailable or none of the first candidates match. It never drives the keyboard or the candidate window.

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**Offscreen rendering.** Use an available graphics backend and omit `-NullRHI`. The [window test](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp) requires both `-RenderOffscreen` and `-MDHarborTestRendering`. It draws a sample sheet and preferences, opens two quick previews and checks that the draft survives a theme change.

The [icon test](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp) examines pixels for every icon. It checks both arms of the plus sign and the separate dots in menus and drag handles.

The [icon gallery](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp) checks bold, book and sidebar details on light and dark backgrounds at 75%, 100%, 125%, 150% and 200%. The [editing gallery](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp) opens formatting, list, image and move menus and tests narrow layouts. The [document menu test](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp) uses `Shift+F10` to check selection safety, link paste, undo and redo across the visual and source editors. The [popup test](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp) compares the four corners with the background, checks placement after right-click and `Shift+F10`, and verifies that the field keeps focus. Include all three filters.

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

No images are saved by default. To inspect the layout, add `-MDHarborCaptureFixtures` before `-culture=en` in the rendering command. Find `MDH fixture set <id>`, `MDH edit gallery <id>`, `MDH icon gallery <id>`, `MDH menu gallery <id>`, `MDH popup gallery <id>` in the output and open `MDHarborFixtures/<id>/` under the user’s temporary directory. The PNGs capture only the test windows. Review them locally, then remove that run’s folder.

## Check the optional Mermaid module

[Enable and install Mermaid](Guide.md) in preferences. Open a `mermaid` block and wait for a preview. The separate [MDHarborMermaidTests module](../../Source/Mermaid/MDHarborMermaidTests) registers after activation. For an unattended run, reuse the variables above with a rendering backend. The switch requests verification and activation only.

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

Zero matching renderer tests means the module did not activate. `-NullRHI`, `-NoCEF` and `-NoMDHarborMermaid` suppress activation. Try these cases in a disposable copy.

| Starting state | Action | Expected result |
| --- | --- | --- |
| Not installed | Open `mermaid` and `mmd` blocks | Readable source and a link to preferences. No automatic installation |
| Local cache | Install from cache, then reopen the sheet while checking | Both previews share the installation. Text and undo history survive |
| Original archive | Cancel the file picker, then select the verified `.tgz` | Cancel changes nothing. The verified archive enables rendering |
| Empty cache | Decline the download request | No download. Source stays editable |
| Installed by batch | Check again in preferences | Previews start without restarting UE |
| One file missing | Run setup again | Only the missing file is restored |
| A file differs or its path is blocked | Inspect preferences | The conflicting item is identified and preserved |
| Extension off | Edit, save and export | Both fence names remain ordinary Markdown code blocks |

## Replay editor actions through Unreal MCP

Start the intended interactive editor and follow the [loopback guide](UnrealMcp.md). Enter the editor process ID when prompted. In a full checkout, return to `Plugins/MDHarbor`. The script checks Japanese and English editing in sequence, then verifies the library, structure and review workflow once each. Use `-StandardPacing` to keep the usual background limits between sessions.

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

The [review workflow](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) imports a [Japanese specification](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md) and [review record](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md) into a temporary library. It tests reviewed changes, stale approvals, references, tasks and diagrams. It checks link syntax, visible captions and table structure in exported Markdown on both hosts. PowerShell 7 also checks the rendered output when `ConvertFrom-Markdown` is available. Expect `passed` and `released` to be true. Project documents stay untouched.

The interaction driver invokes actual editor handlers. It simulates composition and file drops without injecting keyboard, mouse or clipboard events. To test real CEF rendering, allow a nonactivating window on the primary display.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

Verify `mermaid.rendering` equals `passed`. Without `-RequireMermaid` the driver also accepts the verified source fallback when the renderer is unavailable.
