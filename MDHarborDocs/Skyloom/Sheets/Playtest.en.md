# Playtest | Capture the first hesitation

[Game brief](mdharbor-sheet:Skyloom/play-en) · [Automation coverage](mdharbor-sheet:SkyloomEngineering/tests-en) · [Issue worksheet](mdharbor-sheet:Workshop/trace-en)

**Question**   Can a new player locate the first flower unaided? On a second run, can they choose how to defend the courier? Start from the default [L_SkyloomRelay](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) layout and the baseline [DA_RelayTuning](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning) preset.

## Moderator script

> You are a courier. Deliver the signals from three flowers to the gate. Take your time on this first run and say what you notice.

1. **First run**   Let the HUD teach the controls. Record the first stop, first button and first confusing junction.
    1. After 30 seconds without progress, offer a single prompt, “Look for the distance in meters.” Mark the intervention.
    2. Immediately after a pulse, ask “What changed just then?”
2. **Retry**   Ask the player to choose one result to improve. Record the reason and the action they prioritized.
3. **Debrief**   Ask what the dashed line, blue rings and restored gauge meant. Avoid revealing the answers beforehand.

## Observation form

| Run | First light | Route | Hearts lost | Counters | Finish & grade |
| :--- | ---: | :--- | ---: | ---: | :--- |
| First | | | | | |
| Retry | | | | | |
| Alternate input | | | | | |

Blank means untested. For an incomplete run, mark the stopping location rather than reporting zero time. Omit names and account identifiers.

## Review triggers

- [ ] **High**   The activation prompt consistently disagrees with actual reach. Compare [firing](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) with the [prompt](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/HintLabel).
- [ ] **High**   A charge appears to bend toward a player who already dodged. Compare the warned endpoint with the actual destination.
- [ ] **Medium**   The player beats their time but cannot explain a lower grade. Check whether damage, counters and par were all legible.

---

[Engineering handbook](mdharbor-spec:SkyloomEngineering)
