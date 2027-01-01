# Enemy design | A charge you can read

[Route design](mdharbor-sheet:Skyloom/route-en) · [Grades & retry](mdharbor-sheet:Skyloom/results-en) · [State machine & contact](mdharbor-sheet:SkyloomEngineering/brain-en)

A **red sentry** charges a point ahead of the courier. The lane locks when the warning appears. A late sidestep avoids the attack. Closing the gap instead can earn a counter.

[Sentry Blueprint](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) <!-- mdharbor:card -->

## Reading the guard

<table>
<tr><th>Action</th><th>Presentation</th><th>Contact</th><th>Pulse outcome</th></tr>
<tr><td>Patrol</td><td>Red spines and ground ring, sweeping sideways</td><td rowspan="3" bgcolor="#8D392E" align="center">Danger</td><td>Stun</td></tr>
<tr><td>Aim</td><td>Leans back and rises. A diamond shrinks at the end of a dashed lane.</td><td rowspan="2" bgcolor="#196450">Stun + counter</td></tr>
<tr><td>Charge</td><td>Leans forward and flies straight to the marked point</td></tr>
<tr><td>Return</td><td>Retracts its spines and flies back to patrol with blue rings overhead</td><td rowspan="2" align="center">Safe</td><td>Stun</td></tr>
<tr><td>Stunned</td><td>Drops low and stays still with blue rings overhead</td><td>Restore 3 seconds if less remains</td></tr>
</table>

## Timing

`AI-01`   Acquire a visible courier within [560 cm](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/SightRadius) horizontally and 160 cm vertically, with a clear line to both the courier and the proposed endpoint. Acquisition pauses during a dash and while protected after damage or retry. Lead the target by 0.25 seconds, up to 145 cm. Keep the endpoint within [340 cm](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/GuardRadius) of the patrol center.

`AI-02`   After a [0.55-second](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/AimDuration) tell, charge at [1,200 cm/s](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/ChargeSpeed). Move sideways when the guard turns to face you. The return speed is 430 cm/s. For 1.2 seconds after patrol resumes, the guard cannot acquire another target. Contact with the patrolling guard is still dangerous.

:::note warn
Touching the guard during its tell still hurts. When approaching, fire as soon as the pulse reaches it. If the pulse is recharging, dash through or step aside.
:::

### Design review scene

1. Stop partway up the west ramp and remember where the diamond appeared.
2. Sidestep more than 112 cm clear of the dashed lane, keeping away from the edge. As the camera moves, the diamond should stay over the same plank until the sentry reaches it and returns.
3. Spend Dash before the east ramp. After the burst ends, let the sentry acquire you and pulse in range during aim. Within the [counter window](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/CanCounter), the dash and pulse gauges should move in opposite directions.

[Jump clearance and protection after a hit](mdharbor-sheet:Skyloom/recovery-en)

**Debug cue**   When the [stun flag](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/bStunned) clears away from the patrol position, the guard must return first. Watch for motion along its [patrol axis](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolAxis) before declaring recovery complete.

## Gameplay clip | Counter on the west bridge

<video controls src="../Attachments/Counter.en.mp4" title="A sentry marks the bridge before a single pulse lights the flower and stops the guard" width="100%" align="center"></video>

This silent clip lasts three seconds. At about 1.2 seconds, a dashed line and a diamond appear. Pulse once when the prompt changes to “Pulse now to counter!” At roughly 1.6 seconds, the flower projects a column of light and a ring appears above the sentry.

Dash was already full before this pulse. To measure the refund, spend it first as in the [triage exercise](mdharbor-sheet:Workshop/trace-en).
