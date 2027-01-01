# Triage lab | The same pulse gives two outcomes

[Previous exercise](mdharbor-sheet:Workshop/workshop-en) · [Sentry rules](mdharbor-sheet:Skyloom/encounters-en) · [AI implementation](mdharbor-sheet:SkyloomEngineering/brain-en) · [Regression tests](mdharbor-sheet:SkyloomEngineering/tests-en)

<p align="center"><span style="color:#089883;font-size:130%">Observe → Hypothesize → Reproduce → Decide</span></p>

> **Practice report**　The flower lit and the robot stopped. Sometimes Dash came back and sometimes it didn't. Both looked like a success.

Replace ~~counter bug~~ with *conditions where Dash stays empty* to focus the investigation. The rows below are a plan for recording observations.

## 1　Vary the input at one location

Approach the [same sentry](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) on the west landing. Use Dash just before each attempt to leave space in the teal gauge. Retry with R between cases. Measure the distance to the sentry. The on-screen meter points to the flower.

1. In A, dash in before the sentry locks on. Pulse during the burst, within 400 cm while the guard is still patrolling.
2. In B, let the sentry acquire you after the dash. Fire on “Pulse now to counter!”
3. In C, stop more than 400 cm and at most 560 cm from the sentry. Fire on the dodge prompt, then step out of the lane.

<!-- mdharbor-table: width=100 fill=3 columns=88,162,225,118 heights=34,44,44,44 -->
| Case | Pulse timing | Expected | Observed |
| --- | --- | --- | --- |
| A | Patrol, in range | Stops, no credit | Pending |
| B | Aiming, in range | One counter, full Dash | Pending |
| C | Aiming, out of range | Finishes aiming and charges, no credit | Pending |

## 2　Trace it into the implementation

In PIE, set breakpoints in `ARelayRunner::Pulse` in `RelayCourse.cpp` with the C++ debugger. The links show types and parameters. The debugger shows live values.

- Compare [radius](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) with the two positions. Flower and sentry checks are independent.
- Read `Sentinel->Action` for the current [action](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/Action) and `bWasAttacking` for [counter eligibility](ueasset:/Script/MDHarborSample.RelaySentinel#function/CanCounter/parameter/ReturnValue) at the call to [stun](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun). In C the sentry is out of range, so this call is skipped for that sentry.
- At the final call to `UpdateObjectives()`, inspect `State.Counters` and `State.DashReady`, the values returned in the [run snapshot](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue). If correct, follow the [charge bar](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/DashCharge) into [presentation](mdharbor-sheet:SkyloomEngineering/screen-en).

<details>
<summary>Reveal the decision</summary>

Only B refills Dash immediately. In A the guard stops before attacking. In C the pulse misses. Both leave the normal recharge running. In C the guard pauses to aim, then charges along the dashed lane. Watch from the instant you fire until the charge ends. No blue rings appear during that interval. They appear on the return even after a miss. If B grants credit but leaves the gauge empty, log clip time, state and presentation in that order.

</details>

## 3　Preserve evidence

<table>
<tr><th>Review example</th><th>What to record</th></tr>
<tr><td><img src="../Attachments/editor-example.png" alt="Writing into a review checklist" width="180" /></td><td>Language, island, case, time<br>Lights, counters, charge<br>Difference from expectation and reproduction rate</td></tr>
</table>

Open `Ctrl+Shift+P` immediately after reproducing the issue. Click a function to view its details and confirm that the main table remains in edit mode. Record only reproduced conditions in the [playtest sheet](mdharbor-sheet:Skyloom/playtest-en).
