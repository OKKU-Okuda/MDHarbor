# Results and retry | Commit once

[Grade rules](mdharbor-sheet:Skyloom/results-en) · [Damage rules](mdharbor-sheet:Skyloom/recovery-en) · [HUD implementation](mdharbor-sheet:SkyloomEngineering/screen-en)

[Run snapshot](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue)

`FRelayRunView` is the boundary between character state and presentation. The screen needs no pawn pointer or course array. The character owns `State` and passes a value copy to presentation.

## Reset scope

| Field | Contact | Fall | Retry | New play |
| --- | --- | --- | --- | --- |
| Position | Knockback | Last safe pose | Spawn pose | Spawn pose |
| Hearts | −1 | −1 | Full | Full |
| Lights and counters | Keep | Keep | 0 | 0 |
| Clock | Continue | Continue | 0 | 0 |
| Session record | Keep | Keep | Keep | Unset |

If a contact or fall spends the final heart, use the retry column. `RecoverAt` cancels burst, jump, pending movement input, accumulated forces and velocity, then teleports and restores walking. Store the initialized `BeginPlay` pose because movement can adjust the requested PlayerStart transform.

## Committing results

1. When `UpdateObjectives` finds the courier inside an open exit, stop movement on that frame, set `bFinished` and call `ScoreFinish`.
2. `ClockTenths` floors elapsed seconds multiplied by ten. `BestTime` starts negative. A tie at the same visible tenth keeps the previous record. Store the underlying time in seconds.
3. Award one point each for meeting [par](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/ParTime), keeping all hearts and reaching the [counter goal](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/CounterGoal). Map the total to C, B, A or S.
4. On [retry](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun), `StartAttempt` creates a fresh structure. Restore only `BestTime` and reread initial health, par and counter goal from the preset.

~~~cpp:RelayRunView.h
return FMath::Max(0, FMath::FloorToInt(Seconds * 10.f));
~~~

:::note info
The record lives as long as this courier. There are no per-preset saves or online rankings. Restart play to compare independent presets.
:::

[Gameplay.Result and Gameplay.Survival](mdharbor-sheet:SkyloomEngineering/tests-en)
