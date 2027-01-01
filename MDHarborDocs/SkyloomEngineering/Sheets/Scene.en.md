# Level | Placement and profiling

[Route brief](mdharbor-sheet:Skyloom/route-en) · [Interception AI](mdharbor-sheet:SkyloomEngineering/brain-en) · [Asset pipeline](mdharbor-sheet:SkyloomEngineering/assets-en)

[L_SkyloomRelay](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) <!-- mdharbor:card -->

## Alignment reference

World coordinates are in cm. +X points toward the gate and +Y toward Mint. These are actor origins placed in `SkyloomMap.cpp`. Floor height and character feet use different reference points.

| Role | X | Y | Z |
| --- | ---: | ---: | ---: |
| PlayerStart | −1700 | 0 | 90 |
| [Apricot flower](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon) | 0 | −1390 | 123 |
| Mint flower | 0 | 1390 | 123 |
| Crossing flower | 1210 | 0 | 6 |
| [Exit](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate) | 2430 | 0 | 126 |

For a near miss on a straight approach, inspect the actor in `02 Gameplay` separately from the [landing decal geometry](ueasset:/Game/Skyloom/Meshes/SM_Landing.SM_Landing). Apricot island is centered on Y = −1545. Its flower sits 155 cm closer to the ramp. Keep the [recovery threshold](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/FallZ) above the level's Kill Z of −1980.

## Per-instance patrol settings

The [axis](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolAxis) is local to the original placement. Apply the initial rotation and project onto the horizontal plane. [Span](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolSpan) is one-sided amplitude in cm. [Period](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolPeriod) uses seconds. [Phase](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolPhase) is the starting fraction of one cycle.

| Sentry | Origin | Axis | Span | Period | Phase |
| --- | --- | --- | ---: | ---: | ---: |
| North | 727, 0, 4 | Y | 312 | 4.1 | 0.16 |
| West | 0, −1197, 122 | X | 225 | 4.7 | 0.42 |
| East | 0, 1197, 122 | X | 235 | 5.2 | 0.81 |
| Home | 2167, 0, 124 | Y | 227 | 3.9 | 0.67 |

## Profiling order

1. Capture a `stat unit` and `stat gpu` baseline at a fixed camera pose. Fog density is 0.061. Exposure is manual, bloom 0.14, motion blur 0. Precomputed lighting is disabled.
2. Temporarily hide `04 Horizon` to measure its contribution. Count 24 distant islands, 42 [cloud banks](ueasset:/Game/Skyloom/Meshes/SM_Cumulus.SM_Cumulus) and 3 foreground banks.
3. Compare `03 Garden`. Foliage is grouped into collision-free `UInstancedStaticMeshComponent` batches. Isolate shadow cost from instance count.
4. Restore visibility. Generation uses seed `20261106`. Changes to draw order in the random stream can still change placement.

[Observation points for a first run](mdharbor-sheet:Skyloom/playtest-en)

### Readability after replacing scenery

| Group | Question |
| --- | --- |
| Path | Do [arrows](ueasset:/Game/Skyloom/Meshes/SM_Chevron.SM_Chevron), [flags](ueasset:/Game/Skyloom/Meshes/SM_Flag.SM_Flag) and [lanterns](ueasset:/Game/Skyloom/Meshes/SM_Lantern.SM_Lantern) frame bridge entrances? |
| Trees | Can players distinguish [Apricot](ueasset:/Game/Skyloom/Meshes/SM_ApricotTree.SM_ApricotTree) on the left from [Mint](ueasset:/Game/Skyloom/Meshes/SM_MintTree.SM_MintTree) on the right past the [cypresses](ueasset:/Game/Skyloom/Meshes/SM_Cypress.SM_Cypress)? |
| Ground | Is the warning line readable over [shrubs](ueasset:/Game/Skyloom/Meshes/SM_Bramble.SM_Bramble), [grass](ueasset:/Game/Skyloom/Meshes/SM_Grass.SM_Grass) and [daisies](ueasset:/Game/Skyloom/Meshes/SM_Daisies.SM_Daisies)? |
| Edges | Do [waterfalls](ueasset:/Game/Skyloom/Meshes/SM_Cascade.SM_Cascade) or [rocks](ueasset:/Game/Skyloom/Meshes/SM_Rubble.SM_Rubble) suggest a false landing? |
| Sky | Do the signal columns remain distinct against the [sky gradient](ueasset:/Game/Skyloom/Meshes/SM_PaintedSky.SM_PaintedSky) and [sun disc](ueasset:/Game/Skyloom/Meshes/SM_Daylight.SM_Daylight)? |
