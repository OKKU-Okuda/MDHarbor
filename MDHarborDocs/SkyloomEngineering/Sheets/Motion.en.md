# Character motion | Capsule, camera and burst

[Runtime map](mdharbor-sheet:SkyloomEngineering/overview-en) · [Input design](mdharbor-sheet:Skyloom/controls-en) · [Restoring a pose](mdharbor-sheet:SkyloomEngineering/scoring-en)

[Dash entry point](ueasset:/Script/MDHarborSample.RelayRunner#function/Dash) <!-- mdharbor:card -->

`MDHarborSample/Private/Gameplay/RelayRunner.cpp` owns input and movement. `RelayFlight.cpp` owns presentation. Use `UCharacterMovementComponent::GetActorFeetLocation()` so pulse, contact and targeting share a reference point across capsule sizes.

## Initial values

| Owner | Values | Debugging consequence |
| --- | --- | --- |
| [ARelayRunner](ueasset:/Script/MDHarborSample.RelayRunner) | Radius 39, half-height 74 cm | Read physics at the capsule. The visual root bobs. |
| Movement component | Gravity scale 1.5, air control 0.78, max acceleration 4,800 | Ground speed alone cannot explain airborne steering. |
| Camera boom | Length 945, downward pitch 27 degrees, lag speed 13 | Absolute rotation and no boom collision test. Solve foreground occlusion in level layout. |
| [Tuning](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#property/Tuning) | [Running](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/RunSpeed) and [jump](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/JumpSpeed) speeds | Applied to movement on attempt start |

## Trace a dash

1. On the press edge of `RelayDash`, read this frame’s `RelayForward` and `RelayRight` with `GetInputAxisValue`. Normalize the horizontal direction. With both axes neutral, fall back to pending movement input, then the previous movement input and finally the courier’s facing.
2. Give `FRootMotionSource_ConstantForce` a speed of distance divided by duration, about 2,111 cm/s by default. Priority 200, override, `IgnoreZAccumulate`. Jump and gravity own vertical motion.
3. Empty the gauge only when `ApplyRootMotionSource` returns a valid ID. Clamp final velocity to walking speed. Character movement handles ordinary expiry. `StopDash` handles recovery and finish.
4. Use the maximum of [configured cooldown](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashCooldown), burst duration and 0.05 seconds. Even after a refund, a positive `BurstRemaining` prevents stacking.

~~~cpp:RelayRunner.cpp
Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
Source->Duration = Duration;
Source->Force = Direction * Speed;
~~~

:::note warn
UE 5.9 dispatches pressed actions before the axis callbacks. Reading only pending movement can send a stationary courier forward when the player presses D and Shift together. `Gameplay.Movement` supplies lateral input first, so the route proof checks simultaneous presses on the actual course.
:::

`Gameplay.Movement` also covers wall blocking and a normal jump. Check vertical velocity during a midair dash on both ascent and descent in play.

[Test index](mdharbor-sheet:SkyloomEngineering/tests-en)
