# Interface | Information at running speed

[Game brief](mdharbor-sheet:Skyloom/play-en) · [Sound cues](mdharbor-sheet:Skyloom/audio-en) · [UMG implementation](mdharbor-sheet:SkyloomEngineering/screen-en)

[In-game overlay](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD) <!-- mdharbor:card -->

**Eye path**   Look first at the courier’s feet, then the next target, then the next button. Leave the center clear and draw attention only when an event changes the next action.

## Screen layout

<table>
<tr><th>Upper left</th><th>Center</th><th>Upper right</th></tr>
<tr><td>Hearts and goal<br>Beacon count</td><td rowspan="2" align="center">Courier and route<br>Distance marker<br>Incoming charge</td><td align="right">Elapsed time</td></tr>
<tr><td>Movement and retry</td><td align="right">Dash<br>Pulse</td></tr>
<tr><td colspan="3" align="center">Show one contextual prompt at a time near the lower center.</td></tr>
</table>

The [game mode display class](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/DisplayClass) supplies the overlay. The [heart strip](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/LifeStrip) grows briefly after a hit. Empty slots stay dimly visible. Display straight-line horizontal distance in whole meters. Hide the marker in range of an unlit flower or within the crossing prompt radius of an open gate.

## Prompt priority

1. At the finish, hide the prompt and marker to make room for results.
2. During aim or charge, warn the player to dodge. If a charged pulse reaches the guard, suggest a counter.
3. After a counter, acknowledge the refund for up to 0.85 seconds. An immediately available beacon activation takes priority.
4. Near a flower, show the activation control or recharge message. Near a gate, instruct the player to cross or to check remaining beacons.
5. Confirm a fresh activation during the 0.35-second pulse effect only if other flowers remain. During the first six seconds with no lit flowers, show the basics or the S challenge on a replay with a record.

:::note info
In narrow windows, hide the movement panel and scale the objective, actions, prompt and result panels to 80%. The threshold is a local UMG width under 900, independent of physical screen pixels.
:::

## From display back to gameplay

The [return value](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue) of the [run snapshot](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/GetRunView) feeds [URelayHUDWidget](ueasset:/Script/MDHarborSample.RelayHUDWidget). Start at the [View pin](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun/parameter/View) on [Update Run](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun) to trace a number or effect back to gameplay.

## In play | First light

<img src="../Attachments/Counter.en.png" alt="The first beacon lights as the sentry stops. Dash is full and Pulse is recharging" width="100%" data-mdharbor-size="fill" />

Match the counter message to the full teal bar on the right. The yellow bar is still short. The next beacon is 16 m away. Check the bridge edge before using the refunded dash to return to the compass.
