# Results | Give the next run a purpose

[Game brief](mdharbor-sheet:Skyloom/play-en) · [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) · [Calculation and persistence](mdharbor-sheet:SkyloomEngineering/scoring-en)

Light all three beacons and reach the gate to finish. <mark>Missing a challenge never blocks the gate.</mark> Finish once, then choose one result to improve.

## Three independent marks

| Mark | Condition | How to improve |
| --- | --- | --- |
| Clean | Finish with all starting hearts | Avoid falls and hits. Watch the outside edge on turns. |
| Express | Clock at or below [00:24.0](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/ParTime) | Light each flower before reaching its center and turn back early. |
| Defense | At least [2 counters](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/CounterGoal) | Wait for the tell and stop the guard in the same pulse as the beacon. |

<table>
<tr><th>Marks</th><td align="center">0</td><td align="center">1</td><td align="center">2</td><td align="center">3</td></tr>
<tr><th>Grade</th><td align="center">C</td><td align="center">B</td><td align="center">A</td><td align="center" bgcolor="#196450"><strong>S</strong></td></tr>
</table>

[Results panel at the gate](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/FinishPanel)

Both the clock and the grade discard fractions below a tenth. `00:24.09` reads `00:24.0` and earns Express. `00:24.1` misses it.[^start]

## Counting interruptions

- Each guard stunned during aim or charge earns one counter. Catch two attackers in one pulse and earn two.
- Preemptively stunning a patrolling guard is safe but awards no mark or dash refund. Extending a stun works the same way.
- The same guard can count again on a later attack. Waiting for it costs time.

## Records

The result card shows this attempt and the session record separately. The shortest displayed time wins regardless of grade. A first clear always sets a record. A tie at the same visible tenth does not. The record survives [retry](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun) and expires when play ends.

## Reading a result

<img src="../Attachments/Finish.en.png" alt="Rank S, new best 00:14.9, zero hits, four counters against a goal of two, par 00:24.0" width="100%" data-mdharbor-size="fill" />

**4/2 means counters landed / target.** Hits include hearts lost to falls. The denominator is the two counters required for S. The total can exceed that target. This run landed four counters, took no damage and beat par by 9.1 seconds, earning S.

[^start]: The clock starts with gameplay. It does not wait for movement or the first activation.
