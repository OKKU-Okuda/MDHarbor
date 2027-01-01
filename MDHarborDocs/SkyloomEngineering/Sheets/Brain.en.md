# Interception AI | Predict once, then commit

[Enemy design](mdharbor-sheet:Skyloom/encounters-en) · [Character motion](mdharbor-sheet:SkyloomEngineering/motion-en) · [Regression tests](mdharbor-sheet:SkyloomEngineering/tests-en)

[Native guard class](ueasset:/Script/MDHarborSample.RelaySentinel) <!-- mdharbor:card -->

A guard briefly leaves its patrol line and returns to the same departure point. The route needs no path search. `RelaySentinel.cpp` advances actions while `RelayCourse.cpp` offers the target and resolves damage. Existing maps can run without navigation data.

~~~mermaid
stateDiagram-v2
    [*] --> Patrol
    Patrol --> Aim: sight
    Aim --> Charge: tell expires
    Charge --> Return: endpoint
    Patrol --> Stunned: pulse
    Aim --> Stunned: counter
    Charge --> Stunned: counter
    Return --> Stunned: pulse
    Stunned --> Return: wake
    Return --> Patrol: home
~~~

## Acquiring a target

1. `CheckContacts` resolves contact first. No new acquisition starts during protection or a dash. A committed attack continues.
2. `ObserveCourier` considers only a [patrolling guard](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/Action) whose rearm delay has expired. Require a positive travel span, a patrol axis with a horizontal component and positive [sight radius](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/SightRadius) and [guard radius](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/GuardRadius). Default limits are 560 cm horizontally and 160 cm of height difference at the feet.
3. Add 0.25 seconds of target velocity to the feet, capped at 145 cm horizontally. Flatten to patrol height, constrain to the guard radius and propose the [endpoint](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/InterceptPoint).
4. Test `ECC_Visibility` from the guard to the courier and to the proposed destination with an 84 cm vertical offset. Ignore both participants. Lock the endpoint only if both lines are clear.

## Timing and contact

`AdvanceAction` hands remaining frame time through wake, end of aim, arrival and return. `VInterpConstantTo` handles constant-speed travel. Advance patrol time only on patrol and recompute position from a sine wave with fixed span and period. Keep the original center across interruptions.

| Failure mode | Protection |
| --- | --- |
| A fast charge misses between frames | Project feet onto the guard plane and measure distance to the latest charge segment with `PointDistToSegmentSquared`. |
| A guard jumps to the center when waking | Return harmlessly to the departure point before resuming patrol. |
| A second short stun wakes a guard early | Keep the larger of `StunRemaining` and the requested duration. Reject invalid durations. |
| Repeated acquisition | Allow patrol only for 1.2 seconds after return. Clear the timer on [reset](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/ResetSentinel). |

:::note warn
A reset teleports the guard. Invalidate its last charge segment as well. `Gameplay.GuardCharge` checks for phantom contact immediately after retry.
:::

[Would an interruption earn a counter now?](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/CanCounter/parameter/ReturnValue)
