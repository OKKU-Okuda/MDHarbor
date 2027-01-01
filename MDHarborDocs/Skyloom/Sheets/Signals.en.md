# Progression | What a pulse can do

[Controls](mdharbor-sheet:Skyloom/controls-en) · [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) · [Dispatch order](mdharbor-sheet:SkyloomEngineering/activation-en)

`SIG-01`   A pulse samples the courier’s feet at the instant of input. The expanding ring communicates the result. It cannot catch an actor that enters later. A jump does not prevent a broadcast.

## Resolution order

1. If the run is live and the pulse is charged, empty its gauge and start the ring. Even a miss costs [0.65 seconds](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseCooldown) of recharge.
2. Broadcast to every flower and guard within [400 cm horizontally](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) and 250 cm vertically, measured from the feet. Check each target independently. A pulse does not test for occlusion.
    1. A dark [flower](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon) lights and projects a beam. Subsequent broadcasts to that flower earn nothing.
    2. A [guard](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) stops for [3 seconds](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/StunDuration). Interrupting aim or charge also earns a counter.
3. Lighting all flowers opens the [gate](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate) and moves the distance marker to the exit. No extra button is required.

<img src="../Attachments/Broadcast.png" alt="The wave stays at the firing point. A beam rises from the flower on the left. Blue rings hover above the lowered guard." width="100%" data-mdharbor-size="fill" />

## Boundary examples

<!-- mdharbor-table: width=100 fill=4 columns=90,120,120,260 cell-align=A2:center,A3:center,A4:center,A5:center -->
| Case | Horizontal | Height gap | Outcome |
| :---: | ---: | ---: | :--- |
| A | 400 cm | 250 cm | Both flower and guard receive the wave. |
| B | 401 cm | 0 cm | Miss. |
| C | 10 cm | 251 cm | Miss. |
| D | 0 cm | 0 cm | An input during recharge changes nothing. |

`SIG-02`   The gate opens when every beacon is lit and at least one exists. Finish within [160 cm](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate#property/FinishRadius) horizontally and 250 cm vertically of the open gate. Within 340 cm horizontally and 250 cm vertically of a closed gate, the prompt requests the remaining flowers unless a higher-priority warning is active.

<details>
<summary>What can break when tuning reach</summary>

Change the prompt condition and the activation check together. Distance rounds to whole meters. A displayed 4 m can still be outside the actual radius. Trust the interaction prompt and the gauge.
</details>

[Input pin that selects the active or idle branch](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive) <!-- mdharbor:card -->

### Cross-check with gameplay

Follow the [broadcast entry point](ueasset:/Script/MDHarborSample.RelayRunner#function/Pulse) to [beacon activation](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/ActivateBeacon) and the [stun command](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun). To check the duration, follow the stun duration link under “Resolution order” and read `StunDuration` in `DA_RelayTuning`. The [Seconds pin](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun/parameter/Seconds) receives that value.
