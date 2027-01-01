# Document care | Keep the rules and code together

[Game design](mdharbor-spec:Skyloom) · [Runtime map](mdharbor-sheet:SkyloomEngineering/overview-en) · [Editing lab](mdharbor-sheet:Workshop/workshop-en)

## Example change · Pulse radius

1. Search for “beacon” with `Ctrl+P`. Open [Beacons & exit](mdharbor-sheet:Skyloom/signals-en). Open Quick Preview with `Ctrl+Shift+P` and press `F5` to load the saved copy. Click [400 cm horizontally](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) and choose **Find references**. Compare the value in the [tuning table](mdharbor-sheet:Skyloom/tuning-en) and [dispatch rules](mdharbor-sheet:SkyloomEngineering/activation-en).
2. After following a reference in the preview, use `Alt+Left` to return to the original sheet. In the main window, press `Ctrl+Shift+E` on the same sheet and add a line of notes. In the preview, choose **Show main copy** to see the draft or press `F5` to see the saved revision. Undo your practice edit in the main window with `Ctrl+Z`.
3. Use **JA / EN** outside the text area. `Signals.ja.md` and `Signals.en.md` form a pair in one folder. Test both the editor-language default and direct sheet links. Enter and save each translation separately.
4. With Git or Perforce connected, opening a sheet checks for updates by default. To check again, use **Related → Revision control → Check for updates**. Git compares against the last fetched upstream. Fetch in a Git client first to include newer remote changes. Untracked files and branches without upstreams have no comparison. Preserve drafts and inspect diffs before resolving conflicts.

## Check the references

[Native pulse](ueasset:/Script/MDHarborSample.RelayRunner#function/Pulse)

[Courier pulse](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) <!-- mdharbor:card -->

These have different owners for the same action. Inspect source with `Ctrl+E`. Keep the `ueasset:` path and member name intact when changing a label. Search for links to pins when renaming functions.

### Check all references with Unreal MCP

After building the sample, open PowerShell in the project root. Skip the launch command if this editor already has Unreal MCP running. If you started the project without a listener, save your work and close this project’s editor before running the command.

~~~powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor -SkipBuild -Mcp -Culture en
~~~

Wait for the editor to finish starting, then run the check below. Omit `-Open en` to keep the current sheet open.

~~~powershell
$tools = './.agents/skills/mdharbordev-workflow/scripts'
& "$tools/Test-SkyloomLinks.ps1" -Open en
~~~

The script checks the process listening on local port `18590` against the project’s absolute path. It uses `list_toolsets` and `DescribeLibrary` to confirm the `project` session in `MDHarborSample`. If `ValidateLinks` fails, inspect the owner with `ListReferences` and `ResolveReference`. Match members and arguments with `ListMembers`.

## Sharing

- Share `spec.json`, `Sheets` and referenced `Attachments` for co-editing. Keep drafts and caches on the local machine.
- Choose **Export saved version** for readers. Deliver Markdown and attachments together. Open the export from a different location to check images and links.
- Open settings with `Ctrl+,` and search shortcuts with `F1`. Choose only the AI skills needed for the task.

[MDHarbor](<https://github.com/OKKU-Okuda/MDHarbor> "Plugin and sample repository") <!-- mdharbor:card -->
