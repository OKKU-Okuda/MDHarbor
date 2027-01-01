# Tuning ledger | Follow the consequences of one change

[Controls](mdharbor-sheet:Skyloom/controls-en) · [Playtest](mdharbor-sheet:Skyloom/playtest-en) · [Practice a review](mdharbor-sheet:Workshop/workshop-en)

**Baseline**   The [courier preset](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#property/Tuning) is [DA_RelayTuning](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning), an instance of [URelayTuning](ueasset:/Script/MDHarborSample.RelayTuning). These are course defaults. Record proposed alternatives separately. See [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) for individual guard settings.

## Mobility and actions

| Field | Default | Compare |
| --- | ---: | --- |
| [RunSpeed](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/RunSpeed) | 650 cm/s | Faster approach shortens the time between a warning and contact. |
| [JumpSpeed](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/JumpSpeed) | 740 cm/s | A smaller launch speed narrows the clearance window. |
| [DashDistance](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDistance) | 380 cm | Count the safe steps left after dashing down a ramp. |
| [DashDuration](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDuration) | 0.18 s | Contact protection and burst speed change together. Falls remain dangerous. |
| [DashCooldown](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashCooldown) | 1.25 s | A longer cooldown increases the value of a refund. |
| [PulseRadius](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) | 400 cm | Area where one pulse can catch both a guard and a flower. |
| [PulseCooldown](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseCooldown) | 0.65 s | Can the player recover from a miss before contact? |
| [StunDuration](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/StunDuration) | 3.0 s | Is the same guard awake on the return trip? |

Cooldown starts on activation. Normal dash recovery takes the longer of its cooldown and burst duration. A counter bypasses that wait.

## Risk and goals

| Field | Default | Inspect after a change |
| --- | ---: | --- |
| [MaxHearts](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/MaxHearts) | 3 | Number of heart slots in the upper left |
| [Invulnerability](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/Invulnerability) | 1.5 s | Contact protection after a hit, fall or retry |
| [FallZ](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/FallZ) | −480 cm | Delay between leaving the ledge and recovery |
| [ParTime](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/ParTime) | 24.0 s | Express grade and replay challenge |
| [CounterGoal](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/CounterGoal) | 2 | Results denominator and grade condition |

<details open>
<summary>Design note · What would a larger pulse change?</summary>

Approach the west flower in a straight line at 650 cm/s. Increasing reach from 400 cm to 550 cm removes 150 cm each way, theoretically saving about 0.46 seconds for a round trip. That excludes acceleration, slope and braking. An early stun might also cost a counter opportunity.
</details>

:::note warn
Compare one field at a time on a working copy. End play between presets to keep their records separate. Distinguish calculated examples from measured runs.
:::
