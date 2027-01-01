# HUD implementation | Projection and update frequency

[Interface design](mdharbor-sheet:Skyloom/hud-en) · [Localization](mdharbor-sheet:SkyloomEngineering/locale-en) · [Regression tests](mdharbor-sheet:SkyloomEngineering/tests-en)

[View pin on Update Run](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun/parameter/View) <!-- mdharbor:card -->

## Snapshot producer

[ARelayPlayerController](ueasset:/Script/MDHarborSample.RelayPlayerController) creates a screen only for a local player, calls [GetRunView()](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView) in `PlayerTick` and forwards the value to [UpdateRun()](ueasset:/Script/MDHarborSample.RelayHUDWidget#function/UpdateRun). `EndPlay` removes the widget from its parent. A blank test map can run without a screen.

## Avoid rendering the same value repeatedly

| Data | Cache | On change |
| --- | --- | --- |
| Clock | `LastTenths` | Use one string for the [clock](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/RunClock) and [finish time](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/FinishTime). |
| Goal | `LastLit`, `LastTotal` | Update the [count](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/BeaconCount) and [task](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/RouteGoal). |
| Charges | Current progress bar value | Clamp [dash](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/DashCharge) and [pulse](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/PulseCharge) to 0–1. |
| Prompt | `LastHint` | Clear the key when hidden. Format dynamic goals on entry. |
| Results | `bResultShown` | Format `FinishBanner` and `TrialSummary` once on completion. |

`NativeOnInitialized` inserts `TrialSummary` below `FinishTime` only if the saved `FinishStack` lacks that entry. This affects the live instance without resaving the source WBP. A designer-supplied text block with the same name takes precedence.

## Two projections

- **Objective**   Use player-relative output from `ProjectWorldLocationToWidgetPosition`. The [marker](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/TargetPanel) has centered anchors and alignment. Shift the projected point up by 32 UMG units and intersect the center ray with a rectangle inset 154 vertically and 80 horizontally. For rear targets derive the relative direction using yaw only.
- **Incoming lane**   Pick the nearest attacking guard by horizontal distance. Project both endpoints 18 cm above the floor. If both project, `NativePaint` draws a dashed line and diamond. The radius contracts from 32 to 12. Invalidate paint on the first hidden frame to clear residual marks.

### When only the hearts shift

Compare [remaining](ueasset:/Script/MDHarborSample.RelayGlyph#function/SetVitality/parameter/Remaining) and [capacity](ueasset:/Script/MDHarborSample.RelayGlyph#function/SetVitality/parameter/Maximum) on [Set Vitality](ueasset:/Script/MDHarborSample.RelayGlyph#function/SetVitality). A capacity change also changes the required width. Keep the slot count consistent between Slate measurement and painting.
