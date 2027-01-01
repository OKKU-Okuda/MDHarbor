# Skyloom Relay | The garden delivery

<!-- mdharbor-text:line=150;after=10 -->
**Format**   Single-player 3D action   ·   **Audience**   Players who enjoy learning a short course over several attempts

Carry the signals of three flowers across a floating garden to the Sun Gate. One action, Pulse, affects both flowers and sentries. Fire early to stop a guard, or take one more step to catch both a flower and its guard in one wave. That extra step is the central decision of the run.

<img src="../Attachments/Islands.png" alt="From the lower-right landing, cross the compass to two raised gardens and a third flower. The finish is at the upper left." width="100%" data-mdharbor-size="fill" />

## First delivery

[Floating garden map](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) <!-- mdharbor:card -->

1. Open the map above in the editor, press **Play** and hold `W` to cross the wooden bridge to the compass. Forward takes you up the screen, left and right lead to gardens.
2. Approach a gold flower and use `E` or left click to send a [pulse](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse). A blue beam means you can leave.
    1. When a guard rises, step sideways out of the dashed lane.
    2. Once in range, interrupt its charge to refill your dash.
3. Light all three beacons in any order. Climb the last ramp and pass through the gate once the crossed beams disappear.
4. Read your result and press `R` to try again. There is no timeout. A first clear is enough.

## Design commitments

| Player experience | What communicates it | Related sheets |
| :--- | :--- | :--- |
| The first step is obvious | Flags, arrows and a camera that keeps its bearing | [Controls](mdharbor-sheet:Skyloom/controls-en) · [Route design](mdharbor-sheet:Skyloom/route-en) |
| Shooting and evading are both viable | The lamp, pulse range and intervention window are legible | [Beacons & exit](mdharbor-sheet:Skyloom/signals-en) · [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) |
| The next run can test a new idea | Remaining hearts, a time to beat and independent challenges | [Recovery](mdharbor-sheet:Skyloom/recovery-en) · [Grades & retry](mdharbor-sheet:Skyloom/results-en) |
| Playing muted is viable | Color, shape and timing communicate the same event | [Art direction](mdharbor-sheet:Skyloom/parts-en) · [Interface](mdharbor-sheet:Skyloom/hud-en) · [Sound cues](mdharbor-sheet:Skyloom/audio-en) |
| A tuning change is reproducible | Defaults, comparison conditions and observations stay together | [Tuning](mdharbor-sheet:Skyloom/tuning-en) · [Playtest](mdharbor-sheet:Skyloom/playtest-en) |

---

**Follow the implementation**   Open [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) and use the related-document action in the Content Browser to find this robot again in the [engineering handbook](mdharbor-spec:SkyloomEngineering). Try the same round trip with [WBP_RelayHUD](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD) or [DA_RelayTuning](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning).

**Try editing**   The [review workshop](mdharbor-spec:Workshop) covers editing a playtest plan and reproducing a reported issue.

*Credits*　Codex generated the entire Skyloom Relay sample project, including its game, assets, design sheets and engineering notes, and the MDHarbor editor plugin.
