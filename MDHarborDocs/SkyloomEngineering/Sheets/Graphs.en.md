# Blueprint | Graphs and components

[Art brief](mdharbor-sheet:Skyloom/parts-en) · [Signal dispatch](mdharbor-sheet:SkyloomEngineering/activation-en) · [Asset pipeline](mdharbor-sheet:SkyloomEngineering/assets-en)

[Signal event](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged) <!-- mdharbor:card -->

## When the halo stops

1. Open the Event Graph in [BP_Beacon](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon). The [Active pin](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive) feeds the Branch condition. Check the white execution wire too.
2. True calls [SetOrbitSpeed()](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed) with 168 [degrees per second](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed/parameter/DegreesPerSecond). False passes 70. Watch [the native speed](ueasset:/Script/MDHarborSample.RelayDevice#property/OrbitSpeed).
3. Light the flower and retry. If the value changes while the halo stays still, inspect the Orbit component's `Skyloom_Spin` tag and attachment to [VisualRoot](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#property/VisualRoot).

~~~mermaid
flowchart LR
  E[On Signal Changed] --> Q{Active?}
  Q -->|True| A[168 deg/s]
  Q -->|False| B[70 deg/s]
  A --> C[Orbit]
  B --> C
~~~

## Compare with a windmill

In [BP_Windmill](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill), Event Tick passes [elapsed seconds](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades/parameter/DeltaSeconds) into [TurnBlades()](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades) every frame. Multiply by [angular speed](ueasset:/Script/MDHarborSample.RelayWindmill#property/DegreesPerSecond) and turn the [sails](ueasset:/Script/MDHarborSample.RelayWindmill#property/Blades) around local X. The [tower](ueasset:/Script/MDHarborSample.RelayWindmill#property/Tower) stays fixed. Check both the execution and time wires from Tick.

## Keep these component tags when replacing art

| Parent | Regular | Switched |
| --- | --- | --- |
| [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) | CeramicShell, Lights, SeedRotor (`Skyloom_Spin`) | JetTrail uses `Skyloom_Dash`, Broadcast uses `Skyloom_Pulse` |
| Flower | Lotus, Orbit (`Skyloom_Spin`), Waiting | Online |
| [BP_Sentinel](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) | Shell, Threat | Resting |
| [BP_SunGate](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate) | Frame, Closed | Passage |

On the final three rows, the outgoing piece uses `Skyloom_Off` and the incoming one uses `Skyloom_On`. Permanent components carry neither tag. Keep added visual parts on NoCollision.

<details>
<summary>A wire disappears only during generation</summary>

`SkyloomBlueprints.cpp` searches pins by name after K2 creates each node. Inspect the result of `TryCreateConnection` on the schema and the Blueprint compile result separately. The generator has no in-place update path for existing hand-edited graphs.

</details>

### Open source meshes for replacement

- Keep [lamps](ueasset:/Game/Skyloom/Meshes/SM_CourierLamps.SM_CourierLamps) attached to the shell. Only the rotor spins independently.
- Keep the [pedestal](ueasset:/Game/Skyloom/Meshes/SM_LotusPost.SM_LotusPost) and [halo](ueasset:/Game/Skyloom/Meshes/SM_Orbit.SM_Orbit) while switching between the [idle crystal](ueasset:/Game/Skyloom/Meshes/SM_LotusIdle.SM_LotusIdle) and [lit column](ueasset:/Game/Skyloom/Meshes/SM_LotusLit.SM_LotusLit).
- Retain the [shell](ueasset:/Game/Skyloom/Meshes/SM_Sentry.SM_Sentry) while switching between [threat spikes](ueasset:/Game/Skyloom/Meshes/SM_SentryThreat.SM_SentryThreat) and the [rest ring](ueasset:/Game/Skyloom/Meshes/SM_SentryRest.SM_SentryRest). They are mutually exclusive.
- Check that the [gate frame](ueasset:/Game/Skyloom/Meshes/SM_SunGate.SM_SunGate) stays visible when the [open ring](ueasset:/Game/Skyloom/Meshes/SM_GateOpen.SM_GateOpen) appears.
- From the side, check that the [tower](ueasset:/Game/Skyloom/Meshes/SM_Windmill.SM_Windmill) bearing and [sail](ueasset:/Game/Skyloom/Meshes/SM_MillSails.SM_MillSails) pivot coincide.
