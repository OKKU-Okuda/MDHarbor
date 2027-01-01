# Sound cues | One response per input sample

[Interface](mdharbor-sheet:Skyloom/hud-en) · [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) · [Audio implementation](mdharbor-sheet:SkyloomEngineering/locale-en)

Use short, bright effects. When a flower activates, let its success cue come through clearly. Visuals carry simultaneous events. The game has no dedicated background score.

## Selection order

<!-- mdharbor-table: width=100 fill=2 columns=76,214,166,126 -->
| Priority | Condition | Source | Pitch |
| ---: | :--- | :--- | ---: |
| 1 | Gate crossed, result shown | [SW_Crossing](ueasset:/Game/Skyloom/Sounds/SW_Crossing.SW_Crossing) | 1.00 |
| 2 | New flower lit | [SW_Light](ueasset:/Game/Skyloom/Sounds/SW_Light.SW_Light) | 1.00 |
| 3 | Heart lost | [SW_Hit](ueasset:/Game/Skyloom/Sounds/SW_Hit.SW_Hit) | 1.00 |
| 4 | Counter earned | [SW_Light](ueasset:/Game/Skyloom/Sounds/SW_Light.SW_Light) | 1.25 |
| 5 | Pulse sent | [SW_Pulse](ueasset:/Game/Skyloom/Sounds/SW_Pulse.SW_Pulse) | 1.00 |
| 6 | Dash started | [SW_Dash](ueasset:/Game/Skyloom/Sounds/SW_Dash.SW_Dash) | 1.00 |
| 7 | Incoming attack first announced | [SW_Dash](ueasset:/Game/Skyloom/Sounds/SW_Dash.SW_Dash) | 0.65 |

Play the first matching cue per player update. An earlier cue can finish ringing. Use a 0.5 volume multiplier. Local 2D playback keeps the task readable without distance attenuation or stereo positioning.

## Simultaneous transitions

**One pulse catches a flower and a guard**   Play the [activation sound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/BeaconSound) at normal pitch. Confirm the counter with the dash gauge and the lower-center prompt.

**Dash as a guard acquires the courier**   Even if the dash wins the audio slot, the dashed lane and diamond communicate the attack.

**Last heart lost**   Reset the clock without replaying all the transitions caused by a restart. The restored heart strip and landing pad announce the new attempt.

### Listening checks

- [ ] Fire once out of range. No activation sound or signal confirmation.
- [ ] Counter near a flower. The normal success sound should play only once.
- [ ] Without changing volume, check that the visuals alone distinguish each event.

[Sound assignments](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode)
