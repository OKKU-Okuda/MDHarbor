# Editing lab | Hand off a first-run review

[Game brief](mdharbor-sheet:Skyloom/play-en) · [Next exercise](mdharbor-sheet:Workshop/trace-en) · [Save and share](mdharbor-sheet:SkyloomEngineering/library-en)

**Task**　Is an early pulse always better? Give the next reviewer steps they can play right away. Choose **Edit**. Use `Ctrl+Z` to reverse practice edits. To keep the shared exercise intact, try it in a separate copy of the sample project.

## Fit the example

<img src="../Attachments/editor-example.png" alt="An example of the formatting bar on a checklist item" width="320" style="max-width:100%;" />

1. Right-click the image and preview **Original size**. Press `Esc` to restore 320 px.
2. Open it again and enter 240 px. Switch to % and back to px, center it and apply. Drag a corner to verify the aspect ratio.
3. Apply **Fit width**. Narrow the panel and check that the image scales with the text.

## Make the decision easy to scan

Select “in range” below and press `Ctrl+B`. Highlight “next dash” with `Ctrl+Shift+H`. Keep the reason readable in one line.

Pulse when the flower and sentry are in range. Interrupting aim or charge refills the gauge for your next dash. If already dashing, press Dash again when it ends.

Press `Tab` on “Dash gauge” to nest it under “Screen observations”. `Shift+Tab` reverses this. Tick the checks as you finish.

- Screen observations
- Dash gauge
- Lit flowers

- [x] Stand on the first bridge
- [ ] Compare an early [pulse](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) with a late one
- [ ] Record counters from the [results](mdharbor-sheet:Skyloom/results-en)

## Reorder the steps

Drag D just after A using the left handle, then swap C and A. Aim for A → B → C → D.

C · Fire Pulse.

B · Wait for the sentry to aim.

D · Return with the refunded dash.

A · Approach the Apricot flower.

## Practice observation table

Select 10 and 20, then drag the fill handle down two empty rows. Verify 30 and 40. Double-click the handle on West to fill the remaining locations. Widen the method column. Merge and unmerge adjacent cells with the same location.

| Trial ID | Method | Location |
| ---: | --- | --- |
| 10 | Preempt | West |
| 20 | Wait for aim | |
| | Sidestep | |
| | Pulse on charge | |

Change `attempts` to 4 in this review note. The example has no effect on game settings.

~~~json:review.json
{
  "attempts": 3,
  "route": "west",
  "measure": "counter"
}
~~~

Before saving, open Quick Preview with `Ctrl+Shift+P`. Press `F5` to see `attempts` at 3 in the saved copy. Choose **Show main copy** to see 4 in your draft. Return to the main window and press `Ctrl+S` to save. Switch to the other language and check that it still shows 3.
