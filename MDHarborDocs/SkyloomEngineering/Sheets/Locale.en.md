# Localization and sound | Shipping a change

[HUD brief](mdharbor-sheet:Skyloom/hud-en) · [Sound brief](mdharbor-sheet:Skyloom/audio-en) · [Regression tests](mdharbor-sheet:SkyloomEngineering/tests-en)

## Before adding a language

`UI/RelayCaptions.cpp` supplies the 23 English source strings and keys in the `SkyloomRelay` namespace. Sections of `Config/DefaultEditor.ini` supply Japanese, German, Spanish, French, Korean, Brazilian Portuguese and Simplified Chinese. These are independent from the editor's paired design sheets.

~~~ini:DefaultEditor.ini
[SkyloomRelay.HUD.ja]
ResultGrade="ランク {0}    ·    {1}"
TrialSummary="被弾 {0}    カウンター {1}/{2}    目標 {3}"
~~~

:::note alert
Double-quote the full value of every format pattern. If config parsing strips the braces, players see a literal “Rank 0 · 1”. The second argument of `ResultGrade` already contains the formatted personal best.
:::

1. Update the source and seven translations together. Arguments can change order. Keep keys, argument indices and the set of arguments consistent.
2. Build the sample Editor target, then run `-run=SkyloomLocale -CompileSkyloom -culture=en` with the sample project.
3. After checking counts, blank values, replacement characters and formats, write eight locres files and the locmeta under `Content/Localization/SkyloomRelay`. Exit code 8 indicates an invalid format or argument mismatch.
4. `UI.Captions` checks source hashes, compiled text and formatted substitutions. `UI.RunState` sends values through the [actual HUD](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD) to exercise completion and retry.

## Sound bindings

| [Mode](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode) default | Reference | Seconds |
| --- | --- | ---: |
| [DashSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/DashSound) | [SW_Dash](ueasset:/Game/Skyloom/Sounds/SW_Dash.SW_Dash) | 0.235 |
| [PulseSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/PulseSound) | [SW_Pulse](ueasset:/Game/Skyloom/Sounds/SW_Pulse.SW_Pulse) | 0.350 |
| [BeaconSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/BeaconSound) | [SW_Light](ueasset:/Game/Skyloom/Sounds/SW_Light.SW_Light) | 0.520 |
| [ImpactSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/ImpactSound) | [SW_Hit](ueasset:/Game/Skyloom/Sounds/SW_Hit.SW_Hit) | 0.210 |
| [GateSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/GateSound) | [SW_Crossing](ueasset:/Game/Skyloom/Sounds/SW_Crossing.SW_Crossing) | 0.950 |

The saved sources are synthesized mono waves at 44,100 Hz. Playback uses `UGameplayStatics::PlaySound2D`. Trigger a light and counter on the same frame. The higher-priority normal-pitch beacon cue should be the only new sound. Offscreen checks disable sound, so use an audible play session to judge the mix.
