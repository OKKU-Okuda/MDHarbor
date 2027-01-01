# Asset generation | Protect existing content

[Runtime map](mdharbor-sheet:SkyloomEngineering/overview-en) · [Level assembly](mdharbor-sheet:SkyloomEngineering/scene-en) · [Blueprint graphs](mdharbor-sheet:SkyloomEngineering/graphs-en)

Work directly with the supplied [level](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) and [preset](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning). Edit the generated meshes, Blueprints, sounds and map through the Content Browser. Play starts without invoking the authoring tools.

:::note warn
Run `SkyloomAuthor` only to reproduce initial generation in a separate clean copy where `Content/Skyloom` has never existed. It exits if that directory is present. Keep the working content intact.
:::

## Build order and exit codes

| Code | Stage | First check |
| ---: | --- | --- |
| 2 | Startup | Project name, commandlet mode, creation flag |
| 3 | Destination | Existing folder |
| 4 | Art | 3 materials, 37 meshes, 5 sound effects |
| 5 | BP | 6 Blueprints, 1 Widget Blueprint, 1 data asset |
| 6 | Level | Game mode, placement, map save |
| 0 | Complete | 53 dependencies and 1 playable level |

~~~text
-run=SkyloomAuthor -CreateSkyloom -AllowCommandletRendering -RenderOffscreen -culture=en
~~~

`FCatalog::Package` checks long package names and collisions on disk and in memory. `Publish` notifies the Asset Registry and saves through `UPackage::SavePackage`. Wait for `FinishAllCompilation` after art and after Blueprints. A failed run may leave partial output. Retry in another clean copy.

## When colors shift

Raise vertex colors to power 2.2 before computing emission. All three materials support instanced geometry. Inspect the Pigment material slot and the vertex colors first.

| Material | Lighting | Emission multiplier |
| --- | --- | ---: |
| [M_Sunwash](ueasset:/Game/Skyloom/Materials/M_Sunwash.M_Sunwash) | Default Lit, roughness 0.88, specular 0.15 | 0.39 |
| [M_Horizon](ueasset:/Game/Skyloom/Materials/M_Horizon.M_Horizon) | Unlit, two-sided sky | 1.18 |
| [M_Firefly](ueasset:/Game/Skyloom/Materials/M_Firefly.M_Firefly) | Unlit signals and lamps | 3.4 |

Of the meshes made with `BuildFromMeshDescriptions`, the [island](ueasset:/Game/Skyloom/Meshes/SM_FloatingGarden.SM_FloatingGarden), [flat bridge](ueasset:/Game/Skyloom/Meshes/SM_LevelWalk.SM_LevelWalk) and [incline](ueasset:/Game/Skyloom/Meshes/SM_RiseWalk.SM_RiseWalk) use complex geometry for simple collision. If a character falls through a bridge edge, check both [WalkableSurface](mdharbor-sheet:SkyloomEngineering/tests-en) and the level transforms.
