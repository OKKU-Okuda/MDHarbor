# Source control and external edits

[MDHarbor](../../README.md) · [Editor guide](Guide.md) · [Markdown formats](Markdown.md) · [Tests](Testing.md)

## What to share

New libraries use `MDHarborDocs/` at the project root. If only the previous folder exists, MDHarbor keeps using it. If both exist, `MDHarborDocs/` takes precedence. Run the examples below from the project root and substitute the folder you actually use.

Keep `spec.json`, `Sheets/*.md` and referenced `Attachments/` together. Include `.mdharbor_folder.json` for folder order and `.mdharbor_templates/` for shared templates. Review the ignore rules with your team. Leave `.mdharbor_drafts/`, `.mdharbor_cache/`, `.tmp/`, root `*.lock` files and temporary `.mdharbor-*.writing` and `.mdharbor-*.backup` files local. Ignore rules have no effect on files already tracked.

## Review JSON changes

New writes use UTF-8, LF, two spaces per level and a separate line for each field and array item. Empty containers stay compact. Opening a legacy one-line manifest does not reformat it.

For a one-time migration, finish editing, check out any read-only files and run [the formatter](../../.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1) in Windows PowerShell 5.1 or PowerShell 7 from the project root. Run the first invocation to review the paths. Run the second only when ready to apply the changes. Review the resulting diff separately from content edits.

```powershell
$format = './Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
& $format -Root ./MDHarborDocs
& $format -Root ./MDHarborDocs -Apply
```

The formatter checks all selected documents, folders and templates before writing. It preserves key order, escapes, number spelling, unknown fields and any UTF-8 BOM. Each replacement checks for concurrent edits. If a replacement fails, inspect any earlier changes before retrying. Markdown, attachments, drafts and the cache stay untouched.

## Git and Perforce

On library initialization, the editor adds missing rules to `MDHarborDocs/.gitignore` and a local Perforce file. It preserves comments, existing lines and old filenames. Reopen the project after changing client settings.

- The nearest ancestor config named by `P4CONFIG` that defines `P4IGNORE` takes precedence. The search starts in `MDHarborDocs/`. Other sources include the process environment, Windows client settings and `P4ENVIRO`.
- A semicolon-separated list selects a safe local name, favoring a nearby existing match. With no setting, the editor follows the closest parent convention, `.p4ignore` or `p4ignore.txt`. For a new workspace it uses `.p4ignore`. Examples of local names include `.p4ignore.local` and `team.ignore`.
- Absolute paths, parent references, subdirectories and unsafe file types are excluded from automatic writes. For external-only lists or read-only files, add the private exclusions in your client configuration. The plugin leaves parent files alone.

Run the command for your installed client to check the matching rule. Perforce expects directory patterns such as `/.mdharbor_drafts/` in an ignore file.

```powershell
git check-ignore -v -- MDHarborDocs/.mdharbor_drafts/Sample/Sheet.json
p4 -d (Resolve-Path -LiteralPath ./MDHarborDocs).Path ignores -i -v .mdharbor_drafts/Sample/Sheet.json
```

## Subversion and Mercurial

The editor checks the nearest working copy in the background when it initializes `MDHarborDocs/`. No setup script is needed. If several systems share that root, check their rules manually. The plugin never commits these changes or contacts a server to configure exclusions.

- Mercurial adds rules restricted to this library to the nearest repository’s `.hgignore`. Existing rules and syntax directives stay in place.
- For a versioned Subversion directory the editor appends missing entries to `svn:ignore` using a recognized local `svn` client. The property applies only to immediate children. Review staging files in subfolders separately. Windows supports standard Program Files installations such as TortoiseSVN with its command-line tools. Linux uses `/usr/bin/svn`. Without a supported client, set the property in your SVN client. After fixing permissions, choose **Reload list** to retry.

## Reload a sheet safely

- Open **Preferences** with the gear button. Turn **Reload external changes automatically** on or off. A clean sheet in reading mode refreshes after a short pause in local changes. Drafts and active edits stay protected.
- Open **… → File updates** in the main window. When reading, **Reload from disk** or `F5` reads the local file. While editing, **Compare with disk** or `F5` opens a comparison only if the file has changed. Otherwise a message confirms the check. Your edits stay open.
- In a [quick preview](Guide.md), `F5` shows the saved version in that window only. To see unsaved edits from the same sheet, choose **Show main copy**.
- Automatic refresh indexes registered documents only. To adopt loose Markdown files, use the refresh button below the document tree (**Reload list** when the list is empty).

## Check a sheet for incoming changes

With source control connected, MDHarbor checks for updates when you open a sheet. If you switch tabs quickly, it checks the last sheet you selected. **Preferences → General and extensions → Check for updates when opening a sheet** is on by default. The check does not sync files.

A down arrow on a tab indicates incoming changes. A warning indicates a conflict. See **Related → Revision control** for details. If a Perforce check fails or times out, the status of that file becomes unknown. Confirmed changes and conflicts in other files remain visible. Check your connection and workspace, then select **Check for updates** to try again.

- Perforce checks files mapped by the client `View` and already synced to your workspace. For paths containing `*`, `#`, `@`, `%` or `...`, use your Perforce client to check and sync the file.
- In Perforce or Subversion, **Get latest sheet** downloads only the current tracked Markdown file, on request, when a newer revision exists. Active edits, local changes, drafts and conflicts block the update. **Finish editing** keeps the draft. Save any work you need and resolve local changes before updating.
- With Git connected, **Check for updates** compares the committed Markdown file at the current branch tip with the last fetched upstream. If they differ, MDHarbor checks for changes on the upstream side of the common ancestor. Local-only commits do not trigger an update badge. The comparison runs locally. Fetch in your Git client first to include the latest remote changes.
- The comparison uses Git in a standard Windows installation or `/usr/bin/git` on Linux. Untracked files, branches without an upstream, partial clones and missing clients leave the status unverified. The tab reflects the last check. Check again after fetching or switching branches.
- For a Git update or changes involving multiple sheets, manifests or images, update the whole set in your version control client. Then wait for automatic reload or press `F5`.

Run [the offline checks](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/SourceControl/Test-SourceControl.ps1) to verify the JSON migration. The [editor tests](Testing.md) exercise ignore rules.
