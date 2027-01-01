# Controls | Only the courier turns

[Brief](mdharbor-sheet:Skyloom/play-en) · [Movement code](mdharbor-sheet:SkyloomEngineering/motion-en) · [After a fall](mdharbor-sheet:Skyloom/recovery-en)

**Intent**   Keep stick direction aligned with the screen. A camera that swings around on the way back from a garden makes the course harder to learn. The player should be able to draw one straight line between the two side gardens.

<!-- mdharbor-table: width=100 fill=2 columns=104,180,166,220 first-row-header=true first-column-header=true -->
| Action | Keyboard / mouse | Controller | Input rule |
| :--- | :--- | :--- | :--- |
| Run | WASD or arrow keys | Left stick | Up is forward, right is right. Diagonals work. |
| Jump | Space | Bottom face button | Press to jump, release to end the input. |
| [Dash](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Dash) | Either Shift key | Right face button | Use the current planar movement input first. |
| [Pulse](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) | E or left click | Left face button | Radiate from the feet. No aiming required. |
| [Retry](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun) | R | Top face button | Available during a run and on the results card. |

Button labels on the HUD stay in keyboard and mouse notation. Use the controller column above when playing on a pad.

## Choosing where to dash

The running speed cap is [650 cm/s](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/RunSpeed). A dash covers about [380 cm](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDistance) in [0.18 seconds](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDuration) on clear, level ground. With no input, use the last movement input, then the courier’s facing.

- **Mid-bridge**   Dash forward to save time. A wall stops the burst. A ledge can still drop you.
- **In the air**   The ascent or descent continues. A dash cannot restore lost jump height.
- **Just before a charge**   Dash through contact to save a pulse for the next flower.

:::note info
Counter during a dash and the gauge fills immediately. Press again after the burst ends. Holding the button does not queue or repeat the action.
:::

### Input checks

- [ ] Stop in the left garden and return to the compass by holding right.
- [ ] At the compass, give a side input and dash together. Move sideways even if the courier was facing forward.
- [ ] After a clear, movement, jump and pulse leave the recorded time unchanged.

[Pulse range](mdharbor-sheet:Skyloom/signals-en)
