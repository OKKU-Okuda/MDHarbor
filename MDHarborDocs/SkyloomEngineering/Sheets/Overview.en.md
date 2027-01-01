# Engineering guide | From map load to the first frame

**Scope**   UE 5.9, Win64, one local player. Start with the [game brief](mdharbor-sheet:Skyloom/play-en) for design intent. Source paths are relative to `Source/`. If design and behavior differ, compare preset values, placed overrides and the live snapshot in that order.

## Module boundaries

| Module | Responsibility | Entry point |
| --- | --- | --- |
| `MDHarborSample` | Runtime movement, objectives, enemies and presentation | `Private/Gameplay`, `Run`, `UI` |
| `MDHarborSampleEditor` | Authoring commandlets and saved asset, localization and UI tests | `Private/Authoring`, `Art`, `Tests` |
| `MDHarborSampleTests` | Isolated game worlds and unattended `-game` input verification on the Editor target | `Private/Tests` |
| `MDHarbor` | Editing, reading and reverse navigation | Editor plugin independent of game modules |

## First frame

1. Both map defaults in `Config/DefaultEngine.ini` select [L_SkyloomRelay](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay). World Settings selects [BP_RelayGameMode](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode). A blank level falls back to the native [ARelayGameMode](ueasset:/Script/MDHarborSample.RelayGameMode).
2. The map game mode spawns [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) for [ARelayPlayerController](ueasset:/Script/MDHarborSample.RelayPlayerController). Its [Display Class](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/DisplayClass) selects [WBP_RelayHUD](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD).
3. [ARelayRunner](ueasset:/Script/MDHarborSample.RelayRunner) records the actual spawn transform and indexes devices and art in `BeginPlay`. Presentation receives a [read-only snapshot](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/GetRunView).

~~~mermaid
flowchart LR
    Map --> GameMode
    GameMode --> Courier
    GameMode --> Controller
    Courier --> Devices
    Devices --> Courier
    Courier --> Snapshot
    Snapshot --> Controller
    Controller --> HUD
    Controller --> Audio
~~~

## Find a symptom

- Motion stalls or a dash fails to recover → [Character motion](mdharbor-sheet:SkyloomEngineering/motion-en) · [Scoring & reset](mdharbor-sheet:SkyloomEngineering/scoring-en)
- A beacon stays dark or a guard ignores a pulse → [Signal dispatch](mdharbor-sheet:SkyloomEngineering/activation-en) · [Interception AI](mdharbor-sheet:SkyloomEngineering/brain-en)
- A halo stops spinning, text is wrong or cues are missing → [Blueprint graphs](mdharbor-sheet:SkyloomEngineering/graphs-en) · [HUD implementation](mdharbor-sheet:SkyloomEngineering/screen-en) · [Text & audio](mdharbor-sheet:SkyloomEngineering/locale-en)
- Missing floor, sky or foliage → [Asset pipeline](mdharbor-sheet:SkyloomEngineering/assets-en) · [Level assembly](mdharbor-sheet:SkyloomEngineering/scene-en)
- Verification and maintenance → [Regression tests](mdharbor-sheet:SkyloomEngineering/tests-en) · [Document care](mdharbor-sheet:SkyloomEngineering/library-en)

:::note info
The complete sample project and the MDHarbor plugin were both generated with Codex. The game runs independently. Its own assets are the live targets for these documentation links.
:::
