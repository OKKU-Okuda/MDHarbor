# Project skills for Codex and Claude Code

[MDHarbor](../../README.md) · [Markdown formats](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## Choose a skill

| Skill | Task |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Prepare Markdown and preview new documents or sheets before importing. |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | Export published Markdown and check which attachments to include. |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Connect to Unreal MCP and rehearse edits in an isolated session. |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | Find assets, C++ members and Blueprint pins. Verify links in both directions. |

## Install for this project

1. Place the plugin in `Plugins/MDHarbor/` under a folder containing exactly one `.uproject` file. Include the hidden `.agents` and `.claude` directories.
2. In MDHarbor, open the gear menu and choose **Preferences → AI skills → Check status**. This read-only check lists each project file and the proposed action.
3. Apply one card at a time. Expand **Files** to inspect the destination paths. Choose Codex, Claude Code or both. If a local edit blocks one assistant, you can still apply the other. Start a fresh assistant session at the project root afterward.

Installing a skill only copies project files. For editor operations, open the intended UE 5.9 project with MDHarbor and Unreal MCP. Verify the project identity before sending any text. MCP export returns the Markdown and attachment names. Use **Export saved version** for a folder containing media.

## Updates at editor startup

The startup check is on by default. Turn it off on the same AI skills page if you prefer manual checks. This preference is private to this project and user. The editor compares only local files. It never downloads or installs updates on its own.

A notification appears at the bottom right when an installed skill matches an earlier release and can be upgraded. Follow **Review AI skills** for a fresh check. New, uninstalled skills stay in the catalog without a notification. Setup verifies SHA-256 against reviewed releases, ignoring CRLF differences. A changed package, local customization, blocked path or stale preview prevents that selection from being applied. Review the affected files before merging changes by hand.

## Manual setup and comparison

Copy the chosen skill directory from the plugin into the same relative location next to the project file. Keep subdirectories, including Codex metadata and any helper scripts. No personal skill directory is involved. The examples use the bundled PowerShell helpers directly, so keep the plugin's hidden folders intact.

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

To inspect a conflict from the project root, replace the example relative path with the one shown on the card. A Git exit status of 1 means the files differ.

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## Try in a new session

> `$mdharbor-import` Preview the import of `Incoming/Building.md`. List the proposed document ID and attachments, then stop before applying.

> `/mdharbor-export` Review the published export and tell me which images must accompany it. Leave drafts untouched.
