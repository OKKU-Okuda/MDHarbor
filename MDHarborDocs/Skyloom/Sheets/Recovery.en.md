# Recovery | Return to a learned position

[Controls](mdharbor-sheet:Skyloom/controls-en) · [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) · [Reset scope](mdharbor-sheet:SkyloomEngineering/scoring-en)

Keep interruptions brief. While hearts remain, <u>keep lit flowers and elapsed time</u>. A courier starts with [3 hearts](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/MaxHearts). One contact or fall spends one.

## After contact

- A dangerous guard hits when the feet are **less than 132 cm** above or below its reference plane and within [112 cm](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/ContactRadius) horizontally. Jump early enough for the apex to coincide with the guard.
- A hit launches the courier upward and away. The robot rocks and the hearts swell. For [1.5 seconds](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/Invulnerability) even another guard cannot chain a hit.
- A live dash, a stunned guard or a withdrawing guard allows safe passage. A recharging dash gauge alone offers no protection.

## After leaving the floor

1. Stand on walkable ground for 0.35 seconds at a horizontal speed of 60 cm/s or slower to record a recovery position and heading.
    - Air time, a dash or post-hit protection disqualifies the stop.
    - Fall before any qualifying stop and return to the start.
2. When the capsule center drops below [Z = −480 cm](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/FallZ), cancel the jump and burst, clear their momentum and recover at the recorded stop.
3. Losing the last heart restarts the attempt. Guards and flowers return to their initial states and the clock returns to zero. The session record survives.

:::note alert
Contact protection lasts 1.5 seconds after a hit, fall or retry. Falls still cost a heart during protection. After a hit near a ledge, release lateral input and check your footing on recovery.
:::

### Boundary checks

| Situation | Expected result |
| --- | --- |
| Fall with two lit flowers and two hearts | Two lit flowers and one heart after recovery |
| Feet exactly 132 cm above the guard | No contact damage |
| Fall with one heart | Fresh attempt on the arrival island |
| [Retry](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun) after results | Full health and a record to beat |

[Damage and the top grade](mdharbor-sheet:Skyloom/results-en)
