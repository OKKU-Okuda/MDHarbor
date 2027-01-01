# Editing in MDHarbor

[Overview](../../README.md) · [Markdown formats](Markdown.md) · [Project skills](Skills.md) · [Unreal MCP](UnrealMcp.md) · [Source control](SourceControl.md)

In Unreal Editor 5.9, open **Window → MDHarbor** or run `MDHarbor.Open` in the editor console. To open a specific document, append its ID after a space.

On the empty home page, choose **Create a document** or **Import Markdown**. Press `F1` to search the **Quick guide**. Sheet search appears when you add your first document.

New libraries use `MDHarborDocs/` at the project root. If only the previous folder exists, MDHarbor keeps using it. If both exist, `MDHarborDocs/` takes precedence.

## Find or create a sheet

1. Use **+** above the left tree to create a folder or document. Hover over a row to check its owner and status. Click the document title or press `Ctrl+P` to search by document and sheet. Separate words with spaces, move with the arrow keys and press `Enter`.
2. Use the bottom tabs to change sheets. An underline marks the current sheet and a dot marks a draft. Scroll the tabs or use the arrows. The sheet menu shows full names. Loading runs in the background. The last selection wins. `Esc` or typing in the previous sheet cancels the switch.
3. While editing, click **+** beside the tabs and type a name. Double-click a tab, right-click it and choose **Rename**, or press `F2` to rename it. `Enter` confirms and `Esc` cancels. A duplicate name shows a warning. Canceling a new name keeps the sheet. Renaming preserves the ID, Markdown path, draft and editing history.

**Outline** jumps to headings. **Related** shows links, attachments and history. Narrow windows move some controls into **…**. Press `Esc` or click outside a floating panel to close it. Focus mode hides the side panels, tabs and footer. Zoom at the lower right ranges from 80% to 150%. Click the number to reset. Zoom and page width affect this window. **Full width** saves the table width in the sheet.

### Edit Japanese and English sheets

1. While editing, open **▼** beside **+** in the bottom tab bar. Choose **Japanese and English sheets** and enter a common name such as `Signal`. This adds both `Sheets/Signal.ja.md` and `Sheets/Signal.en.md`. Choose a different name if either file or draft already exists.
2. Use **JA** and **EN** outside the text area to write and save each translation in UE. The sheets have separate drafts and undo histories. You can rename their tabs independently. Supply the translated text yourself.
3. Existing sheets also work when the same document lists both `Name.ja.md` and `Name.en.md` in one folder. When opening a document, MDHarbor prefers the UE editor language if the first sheet has a matching translation. Links and navigation history that specify a sheet always open that sheet.

The tab bar shows the selected language of each pair, plus all unpaired or ambiguous sheets. `Ctrl+PageUp` and `Ctrl+PageDown` follow this order. Open the sheet menu for full titles, drafts and updates in both languages. Moving a tab left or right moves the pair together. Renaming or deleting a sheet affects only the selected translation.

### Quick preview

Press `Ctrl+Shift+P` to open the current sheet in a separate read-only window. You can also right-click a tab or document and choose **Quick preview**. Repeat to compare sheets side by side.

The preview takes a copy when it opens. The current sheet includes unsaved edits. Other sheets open from disk. If you change the same sheet in the main window, choose **Show main copy** in the preview to pull those edits in once, without saving. **Show saved** or `F5` reads the file from disk. Only this preview changes. Each preview has its own search, sheet selector and page width. Closing MDHarbor closes all previews.

Use **JA** or **EN** at the top of the preview to read a saved translation. Click a member reference to inspect it in that preview. **Find references** jumps to published uses. The magnifying glass selects an asset in the Content Browser. The main window stays on the sheet you are editing.

Use **Back** (`Alt+Left`) and **Forward** (`Alt+Right`) to revisit a sheet, translation or reference result. Each window remembers up to 20 visits, including the draft as it appeared when you left it. A failed link leaves the current view and history intact. Use `F5` to replace the displayed copy with its saved version. `Ctrl+F` searches the active preview. `Esc` closes search first, then the window.

## Preferences

Open the gear menu or press `Ctrl+,` to see the five tabs. Press `Esc` to return to the document.

- **General and extensions** controls automatic reloads and extensions such as Mermaid for your account in this project. **Check for updates when opening a sheet** and automatic reload from disk are separate settings.
- In **Appearance**, start with one of four palettes. Select a color, enter a value like `#126B86` and check the sample and contrast warning. Choose **Apply theme** to save your colors for this project.
- In **AI skills**, choose **Check status**. Review **Files** on each [skill card](Skills.md) for Markdown import, export, Unreal MCP or references. Apply the selected skill to Codex, Claude Code or both, then start a new session. You can turn local update notifications on or off here.
- **Shortcuts** lists built-in commands and extension shortcuts. Press `F1` to search directly by action or key combination, such as `Ctrl+Shift+7`.
- **Project settings** opens the plugin pages under Unreal’s project settings for code blocks and editing aids. Changes here can affect the whole team.

## Write visually

Choose **Edit** or **Edit draft**, double-click text or use the pencil beside a paragraph. The mode selector beside the tabs switches between the visual canvas, **Source**, **Split** and **Preview**. In a narrow split, the source may sit above the preview. Preview updates after you pause. Untouched blocks retain their original Markdown. Use source mode to preserve custom HTML and exact whitespace.

- Type `/` in an empty paragraph. Filter, select with arrows and press `Enter`. `Esc` closes the menu. Confirming a choice clears the query. At the start of a line, type `#`, `##`, `###`, `-`, `1.`, `[]`, `- [ ]`, `- [x]` or `>` followed by a space. IME text enters the draft only after composition finishes.
- Insert `/details` for a collapsible section. From the title, `Enter` or `Tab` moves to the body. `Shift+Tab` returns. In the body, `Enter` adds a line and `Ctrl+Enter` moves beyond the section. The triangle changes the current view. **Open by default** controls the saved state.

### Format text and adjust spacing

- Drag or use `Shift` with the arrow keys to select across paragraphs and list items. The formatting bar appears beside the selection or at the top when space is tight. With no selection, `Ctrl+B` and `Ctrl+I` affect upcoming input. Closing `**bold**`, `*italic*` or `~~deleted~~` applies the style.
- Right-click the text or press `Shift+F10` and open **Text formatting**. Use `↑` and `↓` to choose, `→` to open a submenu, `←` to return and `Enter` to apply. `Esc` backs out.
- Try **Text size** at 130% on a phrase. 100% restores the size for that paragraph or heading. **Clear formatting** removes inline styles from the selection and keeps links and headings.
- To spread out a paragraph, choose **Line and paragraph spacing**. Try a line height of 1.5 and 8 px after the block. This affects the whole block, including all items in a list. You can select several blocks, change **Alignment** or use **Reset spacing**.

### Move an item with its subitems

- Click **…** beside an item or right-click its marker. Clicking the checkbox itself toggles the task. Changing the marker or marking tasks complete from the menu affects only the selected rows.
- In bulleted and numbered lists, `Tab` nests under the preceding item and `Shift+Tab` moves back out. The first item needs a parent before it can be indented. Second-level numbers display as A., B., C. while the Markdown keeps numeric markers.
- Put the caret in a parent item. `Alt+↑` and `Alt+↓` move it among siblings, and `Ctrl+D` duplicates it. Moving, duplicating and indenting include its subitems. **Add item below** starts a sibling after the last subitem.
- In a table cell, use **Indent** and **Outdent** in the item menu. `Tab` moves between cells.

### Move or swap whole blocks

- Hover in the left margin. Use **+** to insert below. Click the dotted handle to select a whole block or drag it to the insertion line. `Shift+click` another handle to select everything between them. Press `Ctrl+A` twice to select all blocks in the sheet.
- For a long move, right-click the handle and choose **Move or swap**. Pick the top or bottom of the sheet, or use **Move before…** or **Move after…**. Search by number, type or a word in the preview. Choose a result to move the selection.
- To exchange two pairs of blocks, select the first pair and choose **Swap with 2 other blocks…**. Choose the other pair by its numbers. Both ranges must be the same length and separate. Blocks between them stay in place. `Ctrl+Z` undoes the swap.

### Create and edit links with Ctrl+K

1. Select text and press `Ctrl+K`. The selection becomes the **Display name**. Put the caret inside an existing link to edit its destination or description. The pencil on a card opens the same form.
2. Choose **Inline** for a link within a sentence or **Card** for a separate block. Converting a link in a paragraph leaves the text before and after it in separate paragraphs. Use inline links in table cells and where splitting would break formatting.
3. Enter a URL and select **Insert** or **Apply**. To use a picker, set the display name, description and presentation first. Choosing a result confirms the link.
   - **Document** offers whole documents and individual sheets. A document opens the first translated pair in the reader’s editor language when available. A sheet opens the exact page you choose.
   - **Asset** opens the asset picker. **Reference** also offers C++ types, Blueprints, properties, functions and exposed pins.
4. Hover over a label with a chain icon to check its destination. Click it while reading or in Quick preview. Use `Ctrl+click` while editing. The arrow on a card opens the destination. The magnifying glass locates an asset in the Content Browser.
5. Press `Ctrl+Shift+K` or choose **Remove link** to keep the caption. Press `Ctrl+Z` to undo the last change. In Source or Split, edit a single Markdown link on one line. Use a line containing just the link to switch to a card.

Pasting an HTTP or HTTPS URL into prose or a table cell creates an inline link, even on an empty line. Select text first to use it as the label. To create a separate card, choose **Card** in `Ctrl+K` or use `/linkcard`. Suggested titles come from the URL without contacting the site.

A standalone reference or URL shows a chain icon and its label. Hover over the link or focus it with the keyboard to reveal actions such as opening or copying the destination. While editing, press `Ctrl+K` to check the destination. Use `Tab` or `Shift+Tab` to move through the form. In a text field, press `Enter` to apply or `Esc` to cancel.

### Bring in Markdown and media

Import a `.md` or `.markdown` file in UTF-8 or UTF-16 with a BOM. The editor asks before importing files larger than 8 MiB. You can cancel while loading. Put referenced images in `Attachments/` beside the file, for example `![Flow](Attachments/flow.png)`. See [accepted syntax and examples](Markdown.md) for alignment, HTML images and tables.

Use [`mdharbor-import`](Skills.md) in Codex or Claude Code. With [Unreal MCP](UnrealMcp.md), preview the destination and attachments first. Use `-AppendTo` with a document ID for a new sheet, then apply the reviewed plan with `-Plan $plan -Apply` and include `-IncludeAttachments` for images. For a targeted change, give `PatchSheet` the revision from `ReadSheet` and enough surrounding text to identify a single match.

- Drop images or videos at the line between paragraphs. One `Ctrl+Z` undoes the group. In source mode the files are inserted at the cursor or after the selection. Attachments stay with the draft until saved.
- Paste an image copied from Explorer with `Ctrl+V` or use `/image`. It replaces an empty paragraph or appears below the current one. Images also fit in table cells.

### Size and position an image

- Select one image. The toolbar’s alignment and **Fit width** buttons apply immediately when visible. Drag a side or lower corner and release to resize. Dragging from **Fit width** or **Original size** sets a fixed width. `Esc` cancels the drag.
- Right-click the image or open **Image** to edit the path, description, width and alignment together. `Tab` moves between fields. **Apply** or `Enter` confirms the group in one undo step. **Cancel**, `Esc` or clicking outside discards it. A new file loads after confirmation.
- Keep the image path on one line. Use `Shift+Enter` in **Description** for a second line, or paste several lines there. Use PNG or JPEG to see the image in the editor. For WebP and GIF the editor retains the link and displays the filename.
- Choose **Fit width** to follow the page or cell, or **Original size** to start at the file’s dimensions. Enter `320px` for a fixed width (1–16384 px) or `60%` to scale the standard preview (10–300%). If the preview is 420 px wide, 60% gives 252 px. Narrow views shrink the image proportionally and keep the requested size.
- An image you insert, even in a table cell, stays with that draft until you save. Open **Draft images** and choose **Save sheet and images**. Share the saved Markdown with `Attachments/` in its original relative location, or share the whole exported folder. **Export saved version** omits drafts. If a staged image changed outside the editor, saving stops and keeps the draft. Insert that image again.

### Enable Mermaid previews

Use the gear button to open **Preferences** → **General and extensions**. Switch Mermaid on or off for this user. The diagram's setup link opens the same preferences. `/mermaid` inserts a fenced code block. Both `mermaid` and `mmd` remain readable and editable with rendering disabled.

1. Use **Install from cache**, **Choose .tgz…** for the original `mermaid-11.14.0.tgz`, or choose **Install Mermaid…** and approve a download from `registry.npmjs.org` if the cache is empty. Opening a page never downloads the runtime.
2. On Windows you can also double-click [Install-Mermaid.bat](../../Install-Mermaid.bat). It checks installed files and the local npm cache before asking to download. Drop a local archive on the batch file for offline installation. Windows PowerShell 5.1 is built in. The batch uses a system-wide PowerShell 7 installation only if 5.1 is missing. Node.js is unnecessary.
3. Run `.\Install-Mermaid.bat -Check -NoPause` to verify without writing. Choose **Check again** in preferences after external installation. If verification fails, preserve the differing `LICENSE` or `mermaid.min.js` under `Resources/ThirdParty/mermaid/` by moving it outside the plugin before retrying. See [third-party notices](ThirdParty.md).

Before running downloaded scripts, check the source, any signature and the blocked status in file properties. `RemoteSigned` applies only to the child process. Keep the system policy unchanged.

If a diagram is missing, read the status above the source. **Open extension settings** lets you enable Mermaid or install its runtime. While editing, click the line number in a syntax error to jump to the problem. If the preview failed to start, choose **Retry**.

The last valid diagram stays visible during a syntax error. Correct the source to redraw. Browsers for offscreen diagrams are released after a delay. Start UE with `-NoMDHarborMermaid` to suppress the renderer for that session.

## Work with tables

Use **Table** to choose rows and columns including the header. Arrows adjust the grid, `Space` toggles full width and `Enter` inserts. Use `/table` for a small table.

### Try a selection

1. In a table with at least three rows and three columns, click `B2` and type a value. Choose **Select cell** or press `Esc` to leave text entry. **Edit text** puts the cursor back in the text.
2. Drag from `B2` to `C3`. The address `B2:C3` covers four cells. A line at each heading marks their position. A filled heading means the entire row or column is selected.
3. Use **Row** for rows 2 and 3, **Column** for columns B and C or **Cell** for the four cells. In a narrow window, open **Cell** for more commands.

Use **Cell** → **Clear contents only** or `Delete` to keep the grid. If you delete rows or columns from a partial selection, red marks the entire target and a count shows how many additional cells will disappear. Go back, choose **Select entire rows first** to inspect them, or choose **Delete entire rows**. Columns work the same way.

Even with whole rows or columns selected, `Delete` clears only the contents. The delete command in the row or column menu removes the selected rows or columns without confirmation. If a merged cell expands the selection to additional rows or columns, you’ll be asked to confirm. `Ctrl+Z` undoes the change.

### Navigate, sort and edit

- Click to type. `Tab` and `Shift+Tab` move between cells. At the end of an unsorted table, `Tab` adds a row. Use **Add row** or **Add column** below the grid to extend it. `Enter` commits and moves down over merged cells, stopping at the last row. Inside a list or code it adds a line. `Shift+Enter` inserts a line break. `Ctrl+Enter` while typing adds a row.
- `Esc` selects the cell. Use arrows to move and `Shift+arrows` to extend, or drag and `Shift+click`. `Enter` or `F2` resumes editing. Undo and redo return to the affected cell. `Delete` clears values. `Ctrl+G` accepts `B38`, `B2:D8`, `A:C` and `2:8`, including full-width characters, in visible row order.
- Drag row numbers or column letters to select, even if they are already selected. To move them, drag the dotted grip beside the number or letter and release over a visible destination. Right-click a heading to duplicate or delete. To move or remove a protected header, turn off its header setting in **Row** or **Column** first.
- The top row can stay visible. Use **Use first column as header** for wide tables. Headers larger than 30% of the viewport are not pinned. `Shift+wheel` scrolls sideways. `PageUp` and `PageDown` scroll vertically, with `Shift` to extend.
- Use the header arrows to cycle through ascending, descending and original order. Item 2 precedes item 10. Blanks come last. Sorting changes the view only. Before changing rows, merging, swapping or adding rows with the fill handle, choose **Restore original order** or **Apply order to table**. Applying writes the visible order to the sheet. `Ctrl+Z` returns to the sorted view.
- Select two or more numbers for count, sum and mean. Headers, blanks and text with units are excluded.
- Search highlights the whole merged cell and identifies the matching line. Select the result or press `Esc` while editing to work in that cell. Check bulk replacements in HTML tables in source mode.

### Insert and move

- Hover over **+** beside a row number or column letter to see the insertion line. Click to insert below or on the right. Hold `Shift` for above or on the left. For a range, **Row** → **Insert 1 row below** inserts just one. Choose the command showing the selection count to insert that many. **Column** → **Insert 1 column right** or `Ctrl+Shift+J` adds one column.
- Select one cell, including a merged cell. **Add content** or `Ctrl+Shift+M` appends an element such as an image while preserving your text. During editing, it goes below the current element.
- From a cell selection, `Shift+Space` selects all intersecting rows, `Ctrl+Space` all intersecting columns and `Ctrl+Shift+Space` the whole table. Move selected rows with `Alt+Shift+↑/↓` or columns with `Alt+Shift+←/→`.

### Swap two ranges by address

1. In a table at least five columns wide and six rows tall, select `B2:C3`. Choose **Swap** → **Choose destination…**.
2. Enter just the top-left cell of the destination, `D5` or `Ｄ５`. Check the preview. The two ranges should be `B2:C3` and `D5:E6`, both two by two.
3. Choose **Swap** or press `Enter` to exchange the values. `Esc` cancels before applying and `Ctrl+Z` undoes the swap. Text alignment stays in place.

For a single cell or a partial range, you can also drag the dots in its upper-left cell to a visible target. Use the heading grip to move whole rows or columns. Both ranges must fit inside the same table, avoid merged cells and keep headers separate from data.

### Merge and unmerge cells

1. Select a rectangle such as `B2:C3` and choose **Merge**. Keep headers separate from body cells. Values join by lines from left to right, then top to bottom. The selection behaves as one cell.
2. **Unmerge** restores positions if the number of lines is unchanged. Otherwise the edited content remains in the upper-left cell. Right-click a range to split several merges. Merges use HTML `rowspan` and `colspan`. After the last split, a compatible table returns to pipe syntax. Overlapping spans and tables requiring more than 2,048 added blank cells keep their original HTML.

### Resize rows, columns or the table

- Drag a border or the diagonal grip at the lower right. Select entire rows or columns to resize them together. Double-click a border for automatic sizing.
- Under **Size**, choose 25%, 50%, 75% or 100%, keep the current widths in pixels, or let one column fill the remaining width. Toggle full width again to return to the previous width. You can also equalize column widths, match the tallest selected row or enter exact dimensions.
- Use percentages for table width and pixels for column width and minimum row height. `Tab` only moves between fields. `Enter` or **Apply** commits all fields together. One `Ctrl+Z` undoes the change. `Esc`, **Cancel** or clicking outside discards unconfirmed values.

### Fill cells or extend a series

- The fill square is hidden while typing. Press `Esc` to select the cell. Enter `Step01` in B2 and `Step02` directly below it in B3. Select both cells and drag the square at the bottom right to an empty B4 to get `Step03`. For a horizontal series, start with two cells side by side. A warning highlights values that will be replaced. Review the last value and added rows or columns. Hold `Ctrl` on release to repeat, or press `Esc` to cancel. Double-click fills blanks along neighboring data, stopping before existing values. A drag can overwrite them.
- Open **Fill** to check the source, destination and number of replacements. For one row, **Copy from above** uses the row immediately above it. For several rows, **Copy first row down** uses the first data row in the selection. Columns work the same way from the left. If the destination has both values and blanks, open the copy command and choose **Fill only blanks** to keep existing values.
- Filling to the right from a whole column preserves the header row. Blank source cells never erase existing values. With `B2:C3` selected, `Ctrl+D` immediately copies B2:C2 to B3:C3 and `Ctrl+R` copies B2:B3 to C2:C3. Use **Fill** to review replacements first.
- **Fill** also handles decimals and full-width numbers. Links and mixed-width identifiers repeat unchanged. With a range selected, `Ctrl+Enter` fills in bulk. When blank and populated cells mix, only blanks are selected by default. Review the count before applying. Headers are preserved. Undo once to revert the operation.

### Exchange data with a spreadsheet

Paste a rectangular tab-separated range of at least 2 × 2 into an empty paragraph to create a table with a header. In a cell, paste starts at the upper left and can add rows and columns. A smaller range repeats when it fits the selection exactly. Use `Ctrl+C`, `Ctrl+X` and `Ctrl+V` for ranges. Choose **Cell** → **Copy entire table (tab-separated)** to copy the table in display order with Markdown. The context menu can copy visible text only.

Unmerge before a multi-cell paste or fill crosses a span. A single value can go into a selected merged cell. Growth is limited to 2,048 cells, paste to 524,288 characters and generated fills to 1,048,576 characters.

## Connect specifications to Unreal

- Right-click assets in the Content Browser. Under **MDHarbor**, choose **Open related document** to jump to the linked paragraph or cell by sheet and line, including drafts.
- Choose **Insert a link or create a document** to use the current sheet, pick a different one or start a document from the selection. Existing links are reused. For one supported asset, **Link a property or function…** lets you choose a member before the destination.
- Drag assets, paste **Copy Reference**, or use `Ctrl+Shift+A` or `/asset`. Use `/spec` to link a document or sheet. Select text and use `Ctrl+K` to keep it as the link caption. In a cell select part of the text or press `Esc` to link a simple cell. Click a link while reading and `Ctrl+click` while editing. **Related** lists references and lets you locate assets in the Content Browser.
- Use `/reference`, `/class`, `/property` or `/function`. Pick a native C++ type, Blueprint or data asset, then search by display name, declaration or category. Visible or editable properties, exposed dispatchers and callable functions appear. Opening a reference shows its declaration and signature without invoking it. **Find references** locates other sheets and lines. Opening a C++ definition requires a configured source editor.
- Type `/parameter` or `/pin`, pick an owner, then select a function and a visible input, output or return value. In the member picker, use **Pins** beside a function. `Esc` returns to the same search. Follow a parameter link to inspect its function or owner. **Find references** matches that pin exactly.
- `[Actor.GetActorLocation()](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)` retains its caption in ordinary Markdown. Merged cells use HTML links. Renames preserve custom captions. Code samples and comments are ignored. Deleting an asset leaves a link. Use **Choose target** to repair it. Existing broken links do not block unrelated changes. New broken links stay in the draft until fixed.

### Show Unreal references inline or as cards

When you read a paragraph, a table or a standalone reference, Unreal links use available display names for generated identifiers. Custom captions stay as written. The Markdown file keeps the original identifiers. A card shows the Unreal display name first, followed by any custom caption. MDHarbor uses available metadata without loading an asset to find its name.

For a standalone reference, choose **Show as a link card** to keep its type and path visible. In edit mode, **Convert to an inline link** removes the trailing `<!-- mdharbor:card -->` marker. While reading or in Quick preview, expanding or collapsing a card affects only that view. This example shows the actor’s tags as a card.

```md
[Identification tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Save, compare and synchronize

Drafts are saved after about half a second of inactivity, every five seconds of continuous typing and on switching or closing sheets. **Finish editing** returns to reading with the draft intact. **Discard draft…** asks before deleting it. **Save** publishes only the current sheet, attachments and metadata, then returns to reading. Save changes to **Document details** before moving away. They are separate from body drafts.

Open **… → File updates**. While reading, `F5` reloads the local file. While editing, it checks the file and offers a comparison if it changed. Checking for updates in version control downloads nothing. Before getting the latest copy, save or discard the draft. **Finish editing** keeps it.

Use **Reload external changes automatically** in preferences to refresh the reading view when files change. If another window changes or deletes the draft, autosave stops. Open **Compare**. The disk version is on the left and your edits on the right. Copy anything needed before **Discard my edits and reload**. Compare again if the file changes while the dialog is open. **Back** keeps your input.

With source control connected, MDHarbor checks for updates when you open a sheet. If you switch tabs quickly, it checks the last one you select. **Preferences → General and extensions → Check for updates when opening a sheet** is on by default.

A down arrow on a tab indicates incoming changes. A warning indicates a conflict. Open **Related → Revision control** to see the status or select **Check for updates** to check again. Git compares against the last fetched upstream. Fetch in your Git client first to include newer commits. Automatic checks are silent. Run a manual check for details if the sheet status is unverified.

Perforce checks files mapped by the client `View` and already synced to your workspace. For paths containing `*`, `#`, `@`, `%` or `...`, use your Perforce client to check and sync the file.

For Perforce or Subversion, finish editing and resolve any draft before using **Get latest sheet**. It updates only the current Markdown file. For Git and other providers, sync in your client and press `F5`. See [source control](SourceControl.md) before syncing a project. Under `MDHarborDocs/`, share `spec.json`, `Sheets/*.md` and finalized `Attachments/`. Keep `.mdharbor_drafts/` local. Deleting it can remove work and temporary media.

The window can reuse editing history for up to eight recent sheets when the text matches. Conflicts, media processing, large files or closing the window may prevent restoration.

## Keyboard reference

The examples use Windows key names. On macOS, follow the `Cmd` labels shown in the editor. Menus, tooltips and the guide use the same key labels. Press keys joined by `+` together. A slash separates alternatives or actions in the order shown. Shortcuts act on the focused control. In a table, selecting cells and typing in a cell are different modes.

| Keys | Action |
| --- | --- |
| `F1` / `Ctrl+,` | Search shortcuts or open preferences |
| `Ctrl+P` | Find a document or sheet |
| `Ctrl+Shift+P` / `Ctrl+Shift+E` | Open an independent preview or start editing |
| `Ctrl+\` | Toggle the document tree |
| `Ctrl+Shift+O` | Toggle the outline |
| `Ctrl+Shift+L` | Toggle focus mode |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom in, zoom out or reset |
| `Alt+←` / `Alt+→` | Back or forward |
| `Ctrl+PageUp` / `Ctrl+PageDown` | Previous or next sheet |
| `Ctrl+E` | Toggle source, restoring the selection when text and position still match |
| `Ctrl+Shift+1` / `Ctrl+Shift+2` | Toggle page width or split source and preview |
| `F5` | Reload or compare |
| `Ctrl+F` / `Ctrl+H` / `Ctrl+Shift+F` | Find, replace or search the document |
| `Enter` / `Shift+Enter` / `Esc` | In search, next, previous or close. `F3` and `Shift+F3` also navigate |
| `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z` | Undo, redo or alternate redo |
| `Ctrl+B` / `Ctrl+I` / `Ctrl+Shift+X` | Bold, italic or strikethrough |
| `Ctrl+Shift+B` | Toggle inline code |
| `Ctrl+U` / `Ctrl+Shift+H` | Underline or highlight |
| `Ctrl+Shift+\` | Clear inline formatting in the visual editor |
| `Shift+F10` | Open the context menu in a text field |
| `Ctrl+K` / `Ctrl+Shift+K` | Edit a link or remove it while keeping formatted text |
| `Ctrl+Shift+C` | Copy the selection as Markdown |
| `Ctrl+↑` / `Ctrl+↓` / `Ctrl+Home` / `Ctrl+End` | Move by paragraph or to either end. Hold `Shift` to select |
| `Alt+↑` / `Alt+↓` / `Ctrl+D` | Move a paragraph or list item up or down, or duplicate it |
| `Ctrl+Alt+0` / `Ctrl+Alt+1` / `Ctrl+Alt+2` / `Ctrl+Alt+3` | Body or heading levels 1–3 |
| `Ctrl+Shift+7` / `Ctrl+Shift+8` / `Ctrl+Shift+9` | Numbered, bulleted or task list |
| `Enter` / `Shift+Enter` / `Ctrl+Enter` | Split text, insert a line break or add the next paragraph |
| `Shift+↑` / `Shift+↓` / `Alt+↑` / `Alt+↓` | With a block handle, extend the selection or move it |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+D` / `Ctrl+V` | Copy, cut, duplicate or replace selected blocks with Markdown |
| `Delete` / `Esc` | Delete selected blocks or clear selection |
| `Tab` / `Shift+Tab` / `Enter` | In source, indent, outdent or continue a list or quote. `Enter` on an empty item ends it |
| `Ctrl+G` / `F2` | Go to a range or edit the selected cell. `F2` on a tab renames it |
| `Ctrl+Space` / `Shift+Space` / `Ctrl+Shift+Space` | Select all columns or rows touched by a cell selection, or the whole table |
| `Ctrl+D` / `Ctrl+R` | Copy down or right immediately. Use **Fill** to review replacements first |
| `Alt+Shift+←` / `Alt+Shift+→` / `Alt+Shift+↑` / `Alt+Shift+↓` | Move table columns or rows |
| `Ctrl+Shift+J` / `Ctrl+Shift+M` | Insert a column to the right or add content to a cell |
| `Ctrl+Shift+Enter` | Insert a paragraph below the table |
| `Ctrl+S` | Save the current sheet and return to reading |

[Extend the editor](Extending.md) · [Localization](Localization.md) · [Run tests](Testing.md)
