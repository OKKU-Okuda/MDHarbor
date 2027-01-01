# Art direction | State changes at a distance

[Interface](mdharbor-sheet:Skyloom/hud-en) · [Read the graphs](mdharbor-sheet:SkyloomEngineering/graphs-en) · [Asset generation](mdharbor-sheet:SkyloomEngineering/assets-en)

A runner should distinguish the white courier, scarlet beetles, gold flowers and circular gate at speed. Small motions give the robot character. Tall beams and crossed lights announce state changes across the garden.

## Courier

[BP_RelayGameMode](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode) spawns [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier). The parent [ARelayRunner](ueasset:/Script/MDHarborSample.RelayRunner) separates art from collision. Spin the sprout above the [white shell](ueasset:/Game/Skyloom/Meshes/SM_Courier.SM_Courier) and extend the jets during a dash. Banking and recoil leave the horizon level.

| Part | At rest | Change and purpose |
| --- | --- | --- |
| [Sprout rotor](ueasset:/Game/Skyloom/Meshes/SM_SeedRotor.SM_SeedRotor) | 300 degrees/s | 900 degrees/s during a burst to show acceleration |
| [Jets](ueasset:/Game/Skyloom/Meshes/SM_Jet.SM_Jet) | Hidden | Exposed only for the active burst |
| [Pulse ring](ueasset:/Game/Skyloom/Meshes/SM_SignalWave.SM_SignalWave) | Hidden | Remains at the origin and expands over 0.35 seconds |
| [Glow material](ueasset:/Game/Skyloom/Materials/M_Firefly.M_Firefly) | Preserves lamp color | Keeps the silhouette readable against the sky |

## Flower and gate transitions

1. [BP_Beacon](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon) receives a signal and becomes [lit](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#property/bLit). Inspect the [Active pin](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive) of the [state change event](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged).
2. The [angular speed](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed/parameter/DegreesPerSecond) passed into [Set Orbit Speed](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed) is 70 degrees/s at rest and 168 when lit. The [runtime speed](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#property/OrbitSpeed) should agree and the beam should persist.
3. When the gate [opens](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate#property/bOpen), the [crossed beams](ueasset:/Game/Skyloom/Meshes/SM_GateLocked.SM_GateLocked) give way to a passage and the arch briefly expands. The transition should read at the edge of the screen with audio off.

## Motion in the distance

The [rotor function](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades) of [BP_Windmill](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill) uses the [frame duration](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades/parameter/DeltaSeconds) and [angular speed](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#property/DegreesPerSecond). The west mill turns at 24 degrees/s, the east at 31. Their rhythms drift apart. Mills are landmarks on scenery islands.

[Lighting and distant scenery](mdharbor-sheet:SkyloomEngineering/scene-en)
