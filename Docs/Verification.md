# Verify Skyloom Relay

[日本語](Verification-ja.md) · [Home](../README.md) · [Distribution](Distribution.md)

These checks target the current source tree with UE 5.9 Win64 Development Editor and Windows PowerShell 5.1. Run the commands in the directory containing `MDHarborSample.uproject`.

## 1. Check the archive

Compare the first 64 characters of the matching `.sha256` file with the result of `Get-FileHash -Algorithm SHA256` before extracting. Matching digests check integrity. Verify the source independently before running any scripts.

- Extract into an empty local folder with a short path. Keep one version of the plugin at `Plugins/MDHarbor`.
- Check for `Content/Skyloom/Maps/L_SkyloomRelay.umap`. The sample contains one map, six Blueprints, one Widget Blueprint, one tuning asset, 37 meshes, three materials and five sound effects.
- If a local policy blocks script execution, follow the policy for your machine. You can build the editor target manually and open the project file directly.

## 2. Build and run the game

Use [the test driver](../.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1) with `-PlanOnly` to list the expected test names and number of UE launches. This works while the editor is open.

```powershell
$dev = './.agents/skills/mdharbordev-workflow/scripts'
$plan = & "$dev/Test-Skyloom.ps1" -Suite Quick -PlanOnly
$plan.expected.Count
```

In a Git checkout, use `-Changed -PlanOnly` to inspect `impact.reasons`, `expected` and `impact.checks`. Then run `-Changed` to group related tests in one automation process. The plan combines staged, unstaged and untracked paths, including both sides of a rename. Ignored files stay out. Add `-BaseRef HEAD~1` to include the last commit. With the sample ZIP, use a suite or pass project-relative names such as `-Changed -ChangedPaths 'Plugins/MDHarbor/Source/MDHarbor/Private/Tables/MDHarborTableTsv.cpp'`.

Review shared callers and run relevant checks listed in `impact.checks` separately. These can include MCP, Perforce and localization. Run entries marked `requires the development checkout` from the repository, as the sample ZIP omits those helpers. A plan with no UE work returns `NoUESelected` and a null `passed` value on execution. Unclassified source changes and shared configuration expand to all standard automation and the playable route.

Changes to the route driver run all 20 stages, including the seven camera checks, in the same launch. Changes to the published sheet test stage its inputs in the shared automation process and release the images after verification.

Save your work and close the sample editor before running the selected checks. Each invocation builds once by default. Add `-SkipBuild` when your binaries already match the source.

| Goal | Selection | UE launches per run |
| --- | --- | ---: |
| Current changes | `-Changed` selects related checks. Inspect the plan before running. | 0–2 |
| Smoke checks | `-Suite Quick` runs 16 sample tests and eight plugin checks covering editing, storage, references, MCP and related features | 1 |
| Game features | `-Suite Gameplay` runs ten checks without rendering. `-Suite UI` covers HUD and localization. `-Suite Content` covers assets and documents. | 1 |
| Editing features | `-Suite Plugin` runs plugin automation. `-Suite Automation -IncludePlugin` adds sample automation. | 1 |
| Player input | `-Suite Play` runs the saved course. Add `-Capture` for screenshots. | 1 |
| Sample | The default `-Suite Sample` runs sample automation and the playable course | 2 |
| Release checks | `-Suite Full` covers the same checks as `-IncludePlugin -Capture -CaptureSheets` | 2 |

For individual tests, omit `-Suite` and pass exact names or dot-terminated prefixes to `-Tests`. The runner skips rendering for selections consisting entirely of reviewed gameplay, raw TSV or nonvisual sheet loading tests. Adding a UI check enables rendering for the whole selection.

Selecting `-Tests MDHarbor.Slate.PublishedSheets` automatically stages the public sheets and checks the 52 images. To run `MDHarbor.Slate.ReviewWorkflow`, use the separate review script below. The runner rejects that exact name because it needs a disposable Git checkout. When a suite or prefix includes either test without its fixture, `withoutFixture` lists the entries that UE counts without running the scenario. Check this field alongside the test count.

```powershell
& "$dev/Test-Skyloom.ps1" -Suite Quick
& "$dev/Test-Skyloom.ps1" -SkipBuild -Tests MDHarbor.Storage.,MDHarborSample.Gameplay.Counter
& "$dev/Test-Skyloom.ps1" -Suite Full -SkipBuild
& "$dev/Test-Skyloom.ps1" -Suite Full -SkipBuild -Culture ja
```

Hidden UE processes run in sequence. Simulated keys go to the in-game controller and isolated Slate test windows. Desktop input remains untouched. Captures use the game viewport and isolated test widgets. Rendering checks need a GPU with offscreen support.

Each test process uses `-NoWrite` and a fresh `GameUserSettings.ini` path under `Intermediate/MDHarborTests/<id>/`. UE can discard incompatible settings during startup. The runner rejects junctions and symbolic links along its test directories. Interactive launches keep their normal settings.

After the worker exits, the runner releases its private settings and temporary copies of public sheets. Full and PublishedSheets verify the images and remove successful temporary captures. To retain images for comparison, request `-Capture` for the game or `-CaptureSheets` for documents. The runner preserves unexpected files and avoids cleaning up after a worker that may still be running.

| Check | Expected result |
| --- | --- |
| Sample | 16 checks covering movement, recovery, sentry sight and prediction, counters, grading, assets, input, HUD, localization, sheet pairs and attachments |
| `-IncludePlugin` | Each required sample and plugin test in the source must start and complete once. Duplicates, missing names and mismatched queue totals fail the run. |
| Course | Run, jump, dash, pulse, activate all three beacons, finish and retry. Press D and right Shift together from rest to verify a sideways dash. Look for `Skyloom: PASS`. |
| `-Capture` | Seven PNGs in `Saved/SkyloomProof/<run-id>/`, including live HUD, finish screen, overview and courier |
| `-CaptureSheets` | Stage only the three public documents and render the top of all 52 sheets to `Saved/MDHarborTests/<run-id>/`. Working drafts stay separate. |

The driver checks exit status, individual results and completion markers. Initial shader compilation may take several minutes. Try the controller, sound levels and feel of the movement separately in Play In Editor.

`Failed automation tests` lists unsuccessful results. `Unfinished tests` lists tests that started without reporting completion. `Missing required tests` lists required tests that never started. Pass a failed test name to `-Tests` to reproduce it in isolation. If the process stopped early, check the first error and the UE log before rerunning.

### Where the time went

Local automation skips the fixed worker discovery delay. For offscreen rendering checks, UE requires a stable frame rate for 0.5 seconds instead of 5 seconds in that process only. The target frame rate, timeout and regular editor settings stay unchanged.

With `-CaptureSheets`, the test renders other sheets while images and diagrams load. It uses up to three offscreen windows and keeps at most three PNG writes in flight. When Mermaid is available, the test checks the visible part of the diagram for rendered content. Without it the editor shows the source. If a media check fails, look for a `FailedPage` image to review that page.

Isolated widgets wait for a worker completion signal before polling through the usual callbacks. `MDHarbor.Workspace.Updates.IncompleteIndex` supplies Slate timestamps just before and at each retry deadline (0.3 and 0.9 seconds). File reads and timeouts use real time. `NativeWatcher` also checks actual operating system notifications.

`-Repeat 2` runs preflight and build once, then uses fresh processes for each pass. `buildAndPreflightMs` covers those shared costs. For each process, the runner times startup until the first test marker, the checks, and shutdown after the last marker. See `play` for the course. `testTimes` measures the wall time between receiving each start and completion notification. It includes dispatch and output buffering.

```powershell
$run = & "$dev/Test-Skyloom.ps1" -Suite Quick -SkipBuild -Repeat 2
$run.runs | Select-Object iteration,totalMs
$run.runs[0].automation | Select-Object startupMs,executionMs,shutdownMs
$run.runs[0].automation.testTimes | Sort-Object ms -Descending | Select-Object -First 5
```

### Measure plugin work

When editing or loading is slow, use `mdharbordev-profiling` from the development checkout. Regular runs leave CPU tracing off. The default workload reads a large sheet.

```powershell
$measure = './.agents/skills/mdharbordev-profiling/scripts/Measure-MDHarborCpu.ps1'
& $measure -PlanOnly
$profile = & $measure -Tests MDHarbor.Storage.Loading.LargeSheet -Repeat 3
$profile.runs[0].timers | Select-Object -First 8
```

Compare `MDHarbor::` timers in Unreal Insights using the same inputs and build settings. `inclusiveMs` includes child scopes and `exclusiveMs` excludes them. Both measure elapsed time including waits. They do not measure processor utilization. The profiler releases the trace after analysis by default.

### Verify a Git review

`MDHarbor.Slate.ReviewWorkflow` exercises editing, saving, preview navigation and incoming Git changes only in a separate disposable repository with `-MDHarborWorkflow=<GUID>`. Without that fixture it exits after checking the prerequisites. A normal test count alone does not validate a live Git provider.

After building the repository checkout, run `.\.agents\skills\mdharbordev-workflow\scripts\Verification\Test-MDHarborReviewWorkflow.ps1 -Culture en`. Repeat with `-Culture ja`. The separate review driver and fixtures are development tools available in the repository. Use the normal suite with the sample ZIP.

Append `-Showcase` to exercise table row insertion, task completion, property and function selection with `Ctrl + K`, inline and card views, type and signature tooltips, slash commands, map import and resizing, incremental Mermaid rendering, source editing, the saved reading view, navigation from an asset to the matching line and an automatic Git check on open. This requires a verified local Mermaid installation. The test downloads nothing. Its `Output` field identifies the capture folder.

For an automated check, use `-Showcase -VerifyOnly`. It verifies all 158 Japanese or 165 English images and removes the successful copy. Omit `-KeepArtifacts` and `-PrepareOnly` in this mode.

### Manage review copies

The Git review and live Perforce fixtures create `.local/review-<ID>`. Successful ordinary reviews, preparation checks and Perforce runs remove their copies. Check `ArtifactsRetained` in the result. A normal review checks the change to 550 cm, emphasis, the preview link and Git update indicators across 24 Japanese or 31 English images.

On subsequent preparations, the driver checks recorded failures and Showcase runs that are at least seven days old. It skips copies marked with `-KeepArtifacts`, live processes, changed contents, links, private drafts and missing inventories. Use the command below to preview eligible copies, then add `-Apply` to remove them. `-IncludeLegacy` only reports recognizable older copies.

```powershell
& "$dev/Verification/Remove-MDHarborReviewArtifacts.ps1"
```

Record reproducible inputs, language, test name, results, the failing step and remaining coverage in text. Keep raw images, logs and test depots out of public notes.

### Verify Perforce in a disposable workspace

Use the `mdharbordev-perforce` skill from the development checkout. The sample ZIP omits this skill. Before a release, inspect the plan and then run Full.

```powershell
$p4test = './.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1'
& $p4test -Suite Full -PlanOnly   # Inspect selection and launch count
$result = & $p4test -Suite Full
$result.DepotRuns | Format-List
```

Use `& $p4test` for daily offline checks or `& $p4test -Suite Depot -LineEnd win` for a single CRLF depot test. Quick uses one Japanese editor process. Depot runs a separate English editor for each reader line ending. Choose `win` for CRLF or `unix` for LF. Omit `-LineEnd` to run both. Full builds once, then runs Quick and Depot. The regular `Test-Skyloom.ps1 -Suite Full` suite omits live depot tests.

Depot requires Windows, Git for Windows, `Get-NetTCPConnection` and the standard Program Files installations of `Perforce/p4.exe` and `Perforce/Server/p4d.exe`. Each run creates a loopback server, a private depot and two clients under `.local/review-<ID>`. It verifies that its own server has stopped before releasing the temporary workspace. No existing Perforce account or workspace is needed.

`MDHarborPerforce.OpenSheet` checks that opening a sheet reports a newer revision without syncing it. A single extra space in the writable file must prevent an update. After restoring the file, an explicit request must advance only the English sheet to revision 2. The Japanese sheet and manifest must stay at revision 1. `SyncRequests` counts the initial checkout of revision 1 and the single-file sync. The test delivers a file-specific failure while the provider still has a clean revision cached. Verify that the badge becomes unknown until a fresh check succeeds. The test also asks `p4 ignores` about a private draft and a published sheet. Check that `RecoveryVerified`, `PrivateDraftIgnored` and `ServerStopped` are all true.

### Optional PIE and Mermaid checks

After building, choose the check you need.

```powershell
& "$dev/Test-Skyloom.ps1" -SkipBuild -Culture en -Tests MDHarbor.Slate.EditorLanguage -RealPIE
& "$dev/Test-Skyloom.ps1" -SkipBuild -Tests MDHarbor.Renderer.Mermaid.
```

`-RealPIE` requires this exact test as the only selection. It starts and stops Play In Editor after the regular localization checks and verifies that the editor keeps its language. Use `-Culture ja` for Japanese. For a manual run, use a dedicated UnrealEditor process and append these arguments after the absolute project path.

```text
/Game/Skyloom/Maps/L_SkyloomRelay -Unattended -RenderOffscreen -AllowCommandletRendering -MDHarborTestGamePreview -MDHarborTestRealPIE -culture=en -ExecCmds="Automation Now;RunTests ^MDHarbor.Slate.EditorLanguage$" -TestExit="Automation Test Queue Empty"
```

Look for `Playing in editor` and then `Stopped PIE` in the `MDHarbor language test` log entries, followed by a successful test result. The regular `Full` suite does not launch PIE.

The three Mermaid renderer tests require an [installed and enabled renderer](../Plugins/MDHarbor/Docs/en/Testing.md). Selecting them explicitly adds `-MDHarborTestMermaid` to verify the local files at startup. The runner never installs a package. The three tests remain optional in the regular `Full` suite.

### Rounded menus

`MDHarbor.Slate.PopupSurfaces` compares pixels at all four corners with the same window before a menu opens. It checks right-click, Shift+F10, dropdowns, selection, placement near an edge and dismissal. `MDHarbor.Slate.DocumentMenus` checks document commands and history. The `-IncludePlugin` run supplies the required `-RenderOffscreen -MDHarborTestRendering -AllowCommandletRendering` flags.

### Japanese startup diagnostics

The tested UE 5.9 build reports 17 frame-zero `LogAutomationTest: Error: Condition failed` messages when launched in Japanese. A separate build of the same game with the plugin physically absent and disabled in the project descriptor gives the same result. English startup produces zero such messages.

| UE Core smoke test | Conditions | Checked in the installed engine source |
| --- | ---: | --- |
| `FUnifiedErrorTest_CreateErrorMessage` | 7 | `UnifiedErrorTests.cpp` lines 486–510 |
| `FUnifiedErrorTest_CreateErrorMessageWithContext` | 4 | Same file, lines 523–534 |
| `FStructuredLogFormatTest` | 6 | `StructuredLogFormatTest.cpp` lines 183 and 257 |

These tests compare localized messages and formatting with fixed English expectations. Running the tests individually identified the failing checks. All 15 tests in the corresponding groups passed in English.

The engine, the user's locale and the normal editor log are unchanged. During the Japanese test run the driver reports these three known groups as warnings only when their names, messages, counts and frame match. Unexpected errors or counts fail verification. To diagnose a different engine build, add `-LogCmds="LogAutomationTest Log"` to the UE command line to show each smoke test's name before its conditions.

## 3. Navigate between assets and sheets

Once the editor target has been built, start the sample with local Unreal MCP if you want to run link verification. Check which project owns port 18590 if it is already in use.

```powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor -SkipBuild -Mcp -Culture en
# Wait for the editor and MDHarbor to finish opening.
.\.agents\skills\mdharbordev-workflow\scripts\Test-SkyloomLinks.ps1 -Open en
```

[The link check](../.agents/skills/mdharbordev-workflow/scripts/Test-SkyloomLinks.ps1) verifies the owning process, project path, Unreal MCP toolsets and library identity before reading the project documents. Omit `-Open en` to leave the current sheet unchanged.

For a background editor, the link check requests responsive ticks during verification through `SetVerificationPacing` in the Verification toolset. Use `-StandardPacing` with read-only permissions. If the editor declines the request, the link checks continue at normal speed.

- Check 52 English and Japanese sheets across Skyloom, Skyloom Engineering and Workshop. Resolve 476 UE references to 142 distinct targets across 65 owners. Expect zero broken links in all three documents. The check reassembles the three published Markdown exports in memory, then checks sheet order and the nine declared media files.
- Six backlink examples cover an asset, a callable function, a Blueprint event input, a data property, a Widget Blueprint input and a native return pin. Each leads back to both languages.
- Follow **BP_Beacon** from the [Blueprint graphs](../MDHarborDocs/SkyloomEngineering/Sheets/Graphs.en.md) and inspect the [two branches](Images/Beacon-ja.png). Open **WBP_RelayHUD** in the UMG Designer. Compare its child widgets with the hearts and timer in play.

See [plugin testing](../Plugins/MDHarbor/Docs/en/Testing.md) for additional isolated MCP exercises covering images, tables, input methods and batch editing.

### Run live MCP checks in the development checkout

Use the already open sample editor. The runner verifies the listener PID, absolute project path, toolsets and library. Supply `-ExpectedProcessId` to pin a known editor. `-PlanOnly` shows the stages without connecting.

```powershell
$dev = './.agents/skills/mdharbordev-workflow/scripts'
$live = & "$dev/Verification/Invoke-MDHarborLiveChecks.ps1" -Suite Full -Language Both
$live.stages | Select-Object name,elapsedMs,pacingRequests
$live.stages[0].result.timings | Sort-Object ms -Descending | Select-Object -First 5
```

`elapsedMs` covers the whole stage. The run reports initial connection time in `connectMs` and end-to-end time in `totalMs`. `result.requests` counts direct check requests. `pacingRequests` counts the separate requests for responsive ticks. `result.slowTaskWaits` counts waits after UE explicitly declined a request before dispatch. Calls made by the separate importer contribute only to elapsed time.

`-Suite Quick -Language ja` checks publication, IME, tables, rejection handling and Mermaid source. `-Suite Full -Language Both` covers both sets of editor fixtures plus one pass through the library, structure and review checks. The language option controls fixture text only. Use `-Suite Tables` or `-Suite Structure` to focus a run. Sessions are sequential and disposable.

The live runner compares the initial Windows listener lookup with the IP Helper API. Each subsequent check reads the current PID again. If the API is unavailable, the runner uses the standard Windows command. During editor and structure checks the runner briefly requests responsive ticks between workspaces. The run ID grants no document or session access. The runner releases its request on exit, and a request expires after two seconds without renewal. Editor preferences stay unchanged.

For a timing comparison, run the same checks on the same editor with and without `-StandardPacing`. The switch skips the extra tick requests and uses the original Windows command for every PID check. Both modes exercise the same operations in the same order.

### AI skill update notification

![Unreal notification for one installed skill update](Images/Updates-en.png)

1. In a test project, open **Preferences → AI skills → Check status**. Each of the four [bundled skills](../Plugins/MDHarbor/Docs/en/Skills.md) has its own card.
2. Expect no notification for a new installation or for an up-to-date copy. The sample includes the current skills. To check an upgrade, use a disposable project with a recognized earlier skill release, replace only the plugin and start the editor interactively.
3. Follow **Review AI skills** at the bottom right and inspect the affected files. Opening the notification leaves them intact. Before applying, disable the startup check and restart. The notification should disappear and a manual check should still find the update. Locally edited files require manual review.

## 4. Inspect or reproduce the source assets

The supplied assets are ready to use. For an authoring experiment, use a **separate copy** containing the project file, source, configuration and plugin. Leave the original content intact.

- [SkyloomAuthor](../Source/MDHarborSampleEditor/Private/Authoring/SkyloomAuthorCommandlet.cpp) checks the project name and creation flag. It refuses to author into an existing `Content/Skyloom` directory. Build the editor target for that copy and pass `-run=SkyloomAuthor -CreateSkyloom -AllowCommandletRendering -RenderOffscreen -culture=en` to UnrealEditor-Cmd with its project file.
- [SkyloomLocale](../Source/MDHarborSampleEditor/Private/Authoring/SkyloomLocaleCommandlet.cpp) uses [English captions](../Source/MDHarborSample/Private/UI/RelayCaptions.cpp) and [translations](../Config/DefaultEditor.ini) for 23 entries in eight languages. `-run=SkyloomLocale -CompileSkyloom -culture=en` updates the files under `Content/Localization/SkyloomRelay`.
- Unreal can assign fresh internal IDs when authoring assets. Compare the asset inventory, references, graphs and playthrough for a regenerated set. Use the archive digest to verify an exact download.
- The [project browser portrait](../MDHarborSample.png) is a game viewport capture. Run the same unattended playthrough with `-game -windowed -ResX=512 -ResY=512 -ForceRes -RenderOffscreen -Unattended -SkyloomProof -SkyloomCapture -benchmark -fps=60 -benchmarkseconds=68` in the editor executable. A square viewport selects the close-up for the final `Courier.png`. The game and normal editor camera are unchanged.
