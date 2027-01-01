# Level design | Return to the compass

[Game brief](mdharbor-sheet:Skyloom/play-en) · [Sentry behavior](mdharbor-sheet:Skyloom/encounters-en) · [Level assembly](mdharbor-sheet:SkyloomEngineering/scene-en)

**Intent**   Offer three visible routes from the center. A marker recommends the nearest unlit flower without enforcing a sequence. At the compass the player has room to stop and choose another goal.

![Six islands and their bridges, with two windmills outside the course](../Attachments/Islands.png){width=580px align=center}

## Purpose of each segment

| Segment | Landmark | Decision |
| :--- | :--- | :--- |
| Arrival → center | [Level bridge](ueasset:/Game/Skyloom/Meshes/SM_LevelWalk.SM_LevelWalk) between two flags | Learn movement and jump on a safe straight. |
| Central orchard | [Large compass](ueasset:/Game/Skyloom/Meshes/SM_Compass.SM_Compass) | Pick a side garden or the forward crossing. |
| West apricot grove | Left ramp and mill | Light the flower and counter in one action on the ramp. |
| East mint grove | Right ramp and mill | Read a patrol with a different period. |
| North crossing | Two rows of [pavers](ueasset:/Game/Skyloom/Meshes/SM_Paver.SM_Paver) | Fire at the crossing guard or close in on the flower first. |
| Sun Gate | Tall ring above the [ramp](ueasset:/Game/Skyloom/Meshes/SM_RiseWalk.SM_RiseWalk) | Save a dash for the final guard or use it on the climb. |

~~~mermaid
flowchart TD
    S[Arrival] --> H[Compass]
    L[Apricot] <--> H
    H <--> R[Mint]
    H <--> N[Crossing]
    N --> G[Sun Gate]
~~~

## Two route plans

**Learning the course**   Try west, east, north. Turn right the instant the west flower lights. Cross the compass to reach the east flower, then return to the center and head up. Swapping west and east works too.

**Time trial**   On each side ramp, turn back the moment the beacon enters pulse range. Interrupt the guard during its tell and the dash used on the way out is ready for the return. Lighting north first costs distance but can make the final guard easier to time on the way back.

:::note warn
The [windmill](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill) islands and distant gardens have no walkable floor. Pavers mark the route. The whole course is walkable, and jumping can help clear guards. Keep tall trees out of the foreground when dressing the course.
:::

[Inspect the course in the level editor](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay)
