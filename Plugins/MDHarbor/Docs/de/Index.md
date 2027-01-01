# Dokumentation zu MDHarbor

[English](../en/Index.md) · [日本語](../ja/Index.md) · [简体中文](../zh-Hans/Index.md) · [한국어](../ko/Index.md) · [Français](../fr/Index.md) · **Deutsch** · [Español](../es/Index.md) · [Português (Brasil)](../pt-BR/Index.md) · [Änderungen](../../CHANGELOG.md)

Verknüpfen Sie Markdown-Spezifikationen mit Unreal-Assets. Ein Dokument kann mehrere Blätter enthalten. Jedes Blatt ist eine Textdatei, die Sie auch in anderen Editoren öffnen können.

## Das erste Dokument erstellen

1. Kopieren Sie das Plugin in den Ordner `Plugins/MDHarbor/` eines C++-Projekts für Unreal Engine 5.9. Aktivieren Sie es und kompilieren Sie das Ziel **Development Editor**. Öffnen Sie MDHarbor im Menü Fenster oder führen Sie `MDHarbor.Open` in der Konsole aus.
2. Legen Sie mit **+** ein Dokument an. Geben Sie im Bearbeitungsmodus in einer leeren Zeile `/table` ein und bestätigen Sie den Befehl. Klicken Sie zum Schreiben auf `B2`. Klicken Sie dann auf **Auswählen**. Neben der Adresse finden Sie **Zeile**, **Spalte** und **Zelle**. `Strg+S` speichert und öffnet die Leseansicht. Mit `Strg+P` suchen Sie ein Blatt, mit `F5` laden Sie es neu.
3. Über das Zahnrad öffnen Sie Ihre persönlichen Einstellungen. Dort können Sie Mermaid einschalten und die geprüften Dateien installieren. Der Quelltext lässt sich auch ohne Vorschau bearbeiten und exportieren.

## Nach Aufgabe suchen

- [Blätter verwalten, Listen verschachteln, Zellen verbinden und das Ausfüllkästchen nutzen](Guide.md)
- [Unterstützte Markdown- und HTML-Formate, Medien, Ausrichtung und Verweise nachschlagen](Markdown.md)
- [JSON und Markdown versionieren, Ausschlüsse festlegen und ein Blatt sicher aktualisieren](SourceControl.md)
- [Projekt-Skills für Codex und Claude Code installieren](Skills.md)
- [Mit Unreal MCP Dateien importieren, Verweise prüfen und Eingaben wiedergeben](UnrealMcp.md)
- [Editorerweiterungen mit Befehlen, Vorschauen und Einstellungen entwickeln](Extending.md)
- [Übersetzungen bearbeiten und Sprachdateien neu erstellen](Localization.md)
- [Automatisierte Editortests und Offlineprüfungen ausführen](Testing.md)
- [Laufzeitdateien und Hinweise zu Drittanbietern prüfen](ThirdParty.md)

[MDHarbor](../../README.md) · [Lizenz für die eigenen Bestandteile (MIT)](../../LICENSE)
