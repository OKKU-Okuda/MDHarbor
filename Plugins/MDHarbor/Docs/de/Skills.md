# Projekt-Skills für Codex und Claude Code

[MDHarbor](../../README.md) · [Markdown-Formate](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## Skill auswählen

| Skill | Einsatz |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Markdown vorbereiten und neue Dokumente oder Blätter vor dem Import prüfen. |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | Veröffentlichtes Markdown exportieren und benötigte Anhänge prüfen. |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Mit Unreal MCP verbinden und Änderungen in einer isolierten Sitzung ausprobieren. |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | Assets, C++-Member und Blueprint-Pins finden. Links in beide Richtungen prüfen. |

## Im Projekt installieren

1. Kopieren Sie das Plugin samt den versteckten Ordnern `.agents` und `.claude` nach `Plugins/MDHarbor/`. Im Projektstamm muss genau eine `.uproject`-Datei liegen.
2. Öffnen Sie in MDHarbor das Zahnradmenü und wählen Sie **Einstellungen → KI-Skills → Status prüfen**. Die Prüfung zeigt für jede Projektdatei die geplante Änderung an und schreibt keine Dateien.
3. Jede Karte steht für einen Skill. Prüfen Sie unter **Dateien** die Zielpfade und wählen Sie Codex, Claude Code oder beide. Bei lokalen Änderungen an einem Assistenten können Sie den anderen getrennt aktualisieren. Starten Sie anschließend eine neue Sitzung im Projektstamm.

Die Installation kopiert nur Projektdateien. Öffnen Sie für Editoraktionen das gewünschte Projekt in UE 5.9 mit MDHarbor und Unreal MCP. Prüfen Sie vor der Textübertragung die Projektidentität. Der MCP-Export liefert Markdown und Anhangnamen. Für einen Ordner mit Medien exportieren Sie die gespeicherte Version im Editor.

## Beim Editorstart auf Updates prüfen

Die Prüfung ist standardmäßig aktiv. Für manuelle Prüfungen deaktivieren Sie sie auf derselben Seite. Die Einstellung gilt nur für Sie in diesem Projekt. Die Prüfung vergleicht lokale Dateien. Sie lädt und installiert nichts automatisch.

Entspricht ein installierter Skill einer unterstützten älteren Version, erscheint unten rechts in UE eine Benachrichtigung. **KI-Skills prüfen** aktualisiert die Übersicht. Fehlende Skills lösen keinen Hinweis aus. Die SHA-256-Prüfung verwendet UTF-8 mit LF anstelle von CRLF. Bei Änderungen am Paket, eigenen Anpassungen, gesperrten Pfaden oder veralteter Vorschau wird die Auswahl nicht angewendet. Vergleichen Sie die Dateien und führen Sie Änderungen bei Bedarf manuell zusammen.

## Manuelle Einrichtung und Vergleich

Kopieren Sie den gewünschten Skill-Ordner aus dem Plugin an denselben relativen Pfad im Projektstamm. Behalten Sie Unterordner, Codex-Metadaten und Hilfsskripte bei. Persönliche Skill-Ordner bleiben unverändert. Die Beispiele verwenden PowerShell-Skripte aus dem Plugin. Behalten Sie dessen versteckte Ordner bei.

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

Ersetzen Sie den Beispielpfad im Projektstamm durch den auf der Karte angezeigten Pfad. Git meldet Unterschiede mit dem Exitcode 1.

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## In einer neuen Sitzung testen

> `$mdharbor-import` Zeige eine Vorschau des Imports von `Incoming/Building.md` mit Dokument-ID und Anhängen. Wende noch keine Änderungen an.

> `/mdharbor-export` Prüfe, welche Bilder für den Export der veröffentlichten Version benötigt werden. Behalte Entwürfe bei.
