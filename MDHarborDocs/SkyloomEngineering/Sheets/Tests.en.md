# Regression tests | Reading a pass

[Playtest brief](mdharbor-sheet:Skyloom/playtest-en) · [Triage exercise](mdharbor-sheet:Workshop/trace-en) · [Document care](mdharbor-sheet:SkyloomEngineering/library-en)

## Local run

Open PowerShell at the repository root with UE 5.9 and a C++ toolchain installed. Save changes and close any editor running this checkout before testing. The first invocation checks the sample and plugin in English, the second checks the sample in Japanese. Both capture the live route. Omit `-SkipBuild` after C++ changes.

~~~powershell
$test = './.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1'
& $test -IncludePlugin -Capture
& $test -SkipBuild -Culture ja -Capture
~~~

The Automation prefix is `MDHarborSample.`. Gameplay tests live in `MDHarborSampleTests`. Asset and UI tests live in `MDHarborSampleEditor`.

| Group | Cases | Coverage |
| --- | --- | --- |
| Gameplay | Movement, InputMappings | Input, dash, jump |
| Gameplay | SignalRoute, Survival, Result | Gate, recovery, grade and record |
| Gameplay | VisualStates, PresetAndPatrol | Tags, custom tuning, patrol and stun duration |
| Gameplay | GuardSight, GuardCharge, Counter | Occlusion and prediction, charge contact, return, counter |
| UI | DesignerTree, RunState, Captions | Real widget, prompt priority, localization |
| Content | SceneBlueprints, WalkableSurface, BilingualLibrary | Graphs, floor, paired sheets and attachments |

`Gameplay.SignalRoute` and `Gameplay.Result` use a miniature world with two flowers. The route proof checks all three in the shipped level. `Gameplay.Result` exercises an initial S followed by a C after reducing par to one second. Compare A, B and ties separately with the grade rules.

## End-to-end route

Load the [actual level](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) with `-game -Unattended -SkyloomProof` and send input inside the sample. No system keyboard injection is involved. `-SkyloomCapture` leaves seven PNGs in a per-run folder under `Saved/SkyloomProof`.

After finishing and retrying, the proof sends D and Right Shift in the same frame from rest. At 0.18 seconds, require at least 260 cm of travel to the right, at most 25 cm of forward or backward drift and a spent dash charge. Capture runs press R again to restore the starting pose before framing the overview.

- [ ] Check overlap between the courier, floor and guidance in Approach and Grove.
- [ ] Compare the first flower with its guard in Broadcast. Look for the counter message and full dash together.
- [ ] Examine the three lights, gate, grade and par in Gate and Finish. Require `Skyloom: PASS.` at the end.
- [ ] Use Islands and Courier for a HUD-free overview and model review. Run an audible [playtest](mdharbor-sheet:Skyloom/playtest-en) to assess cues and handling.

:::note warn
This UE build reported 17 Core conditions only during Japanese startup before testing. `FUnifiedErrorTest_CreateErrorMessage` accounted for 7, `FUnifiedErrorTest_CreateErrorMessageWithContext` for 4 and `FStructuredLogFormatTest` for 6. Zero is a clean startup. If present, match names, timing and exact counts and investigate any additional failures.
:::

<details>
<summary>Checking Verse availability</summary>

Read the `Skyloom: Verse compiler` line from `Content.SceneBlueprints`. Inspect compiler support, the native VM and engine environment registration separately. An enabled compiler alone cannot establish a working game runtime for this project. This route runs in C++ and Blueprint.

</details>

### Clip frames

Run the following from the same directory after building the sample Editor target. Pass `-SkyloomClip` directly to UE. The benchmark runs at 60 Hz and captures every other frame starting at 3.75 seconds, for a total of 90 frames. Play `Frame000.png` through `Frame089.png` at 30 fps to reproduce the [west bridge clip](mdharbor-sheet:Skyloom/encounters-en). Each run uses a fresh output folder. Keep the raw sequence local.

~~~powershell
$start = './.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1'
$plan = & $start -Mode Build -SkipBuild
$flags = @(
    '-game', '-Unattended', '-RenderOffscreen', '-NoSound', '-NoLiveCoding',
    '-windowed', '-ResX=1280', '-ResY=720', '-culture=ja',
    '-SkyloomProof', '-SkyloomClip', '-benchmark', '-fps=60', '-benchmarkseconds=68',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
)
$argsForGame = @('"' + $plan.Project + '"') + $flags
$proof = Start-Process -FilePath $plan.Editor -ArgumentList $argsForGame -WindowStyle Hidden -Wait -PassThru
if ($proof.ExitCode -ne 0) { throw "Route proof failed ($($proof.ExitCode))" }
~~~

For English, use `-culture=en`. Check the UE log for `Skyloom: PASS.` and the run directory, then verify 90 numbered files. MP4 encoding is a separate step.
