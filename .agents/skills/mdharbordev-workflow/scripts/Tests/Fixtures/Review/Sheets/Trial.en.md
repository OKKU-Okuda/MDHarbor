# Compare pulse range

Stand halfway across the bridge.

| Parameter | Trial value | Watch for |
| :--- | ---: | :--- |
| Pulse radius | 400 cm | Does the flower light up before the ramp? |
| Dash distance | 380 cm | Can you jump from the same spot? |
| Run speed | 650 cm/s | Can you dodge the sentry? |

## Tuning data

[Pulse radius](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) <!-- mdharbor:card -->

Use the [courier’s pulse](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) to light the flower. When the [signal changes](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged), the ring spins faster.

- [x] Record the original range
- [ ] Try twice from the same spot
- [ ] Restore the initial value after testing

[Open playtest checks](mdharbor-sheet:Review/check-en)
