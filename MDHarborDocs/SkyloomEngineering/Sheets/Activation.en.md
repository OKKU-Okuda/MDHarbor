# Signal dispatch | Input to gate update

[Runtime map](mdharbor-sheet:SkyloomEngineering/overview-en) · [Progression design](mdharbor-sheet:Skyloom/signals-en) · [Blueprint effects](mdharbor-sheet:SkyloomEngineering/graphs-en)

[Pulse()](ueasset:/Script/MDHarborSample.RelayRunner#function/Pulse) in `RelayCourse.cpp` resolves a broadcast. `DiscoverCourse` indexes weak actor references in the current world. The sample assumes one non-streaming map and enumerates at start and retry. A post added during play joins on the next retry. Destroyed posts are skipped.

## One call

~~~mermaid
sequenceDiagram
    participant R as Runner
    participant B as Beacon
    participant S as Sentinel
    participant G as Gate
    R->>B: ActivateBeacon
    B-->>R: changed
    R->>S: CanCounter
    R->>S: Stun
    R->>G: SetOpen
~~~

1. Ignore calls before startup, after completion or during recharge. Sample feet and radius, then update gauge and visual state.
2. Call [ActivateBeacon()](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/ActivateBeacon) on each reachable [ARelayBeacon](ueasset:/Script/MDHarborSample.RelayBeacon). A true [return value](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/ActivateBeacon/parameter/ReturnValue) means a new activation. OR the results into `bLitThisPulse` so a later false result cannot erase an earlier success.
3. Remember [counter eligibility](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/CanCounter) before calling [Stun()](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun). Pass [StunDuration](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/StunDuration) to the [Seconds input](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun/parameter/Seconds). Increment only for attacks that were stopped and fill the dash gauge.
4. `UpdateObjectives` counts surviving flowers. With a positive total and every flower lit, call `SetOpen` on [ARelayGate](ueasset:/Script/MDHarborSample.RelayGate) to open the exit. Keep it closed otherwise.

## Marker consistency

`IsInReach` checks squared planar distance and height difference. Both the proximity prompt and the action use it. Default [PulseRadius](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) is 400 cm with a vertical allowance of 250 cm. Target choice uses planar distance alone. Raise the drawing point 210 cm above the actor and divide centimeters between floor points by 100 for the reading. The gate hint uses the larger of 340 cm and [finish radius](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate#property/FinishRadius).

<details>
<summary>If a miss reports a fresh activation</summary>

Light one beacon, return and pulse again. A positive total with no fresh activation should give no success prompt. Check the repeated broadcast in `Gameplay.Counter` and the HUD’s `OnlineHint` condition together.
</details>

[Stun and counter boundaries](mdharbor-sheet:SkyloomEngineering/brain-en)
