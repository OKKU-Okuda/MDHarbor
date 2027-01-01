# MDHarbor übersetzen

[MDHarbor](../../README.md) · [Editorhandbuch](Guide.md) · [Erweiterungen](Extending.md) · [Tests](Testing.md)

> Die Entwicklungsskripte liegen im Stammverzeichnis des MDHarbor-Repositorys. Führen Sie die Beispiele im vollständigen Checkout unter `Plugins/MDHarbor` aus. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

Der Editor lädt das Lokalisierungsziel `MDHarbor` aus dem Plugin. Englisch ist die Ausgangssprache und wird auch bei fehlender Übersetzung verwendet. Folgende Sprachcodes sind enthalten.

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## Eine Übersetzung ändern

1. Suchen Sie die Zeile in [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv) anhand von **Namespace und Schlüssel**. Prüfen Sie die Verwendung im Editor. `MDHarborReferences/Owner` bezeichnet etwa den Typ oder das Asset als „Besitzer“ eines Elements. `SMDHarborWindow/OwnerHint` bezeichnet die für ein Dokument zuständige Person.
2. Bearbeiten Sie die Sprachspalte in UTF-8. Behalten Sie eine Zeile pro Eintrag, die Tabulatoren zwischen den Feldern und die Spaltenreihenfolge bei. Füllen Sie alle Sprachfelder aus.
3. Führen Sie den [Offline-Compiler](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1) mit Windows PowerShell 5.1 oder PowerShell 7 im Plugin-Verzeichnis aus. Der Unreal Editor kann geschlossen bleiben.

Prüfen Sie vor dem Ausführen heruntergeladener Skripte die Herkunft sowie eine vorhandene Signatur und den Sperrstatus in den Dateieigenschaften. `RemoteSigned` gilt nur für den gestarteten Unterprozess. Ändern Sie die Ausführungsrichtlinie des Systems nicht.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

Der erste Befehl erneuert die geänderten Dateien unter `Content/Localization/MDHarbor/`. Der zweite prüft C++-Schlüssel, englische Texte, Übersetzungen, Platzhalter und die exakten Ressourcendaten, ohne Dateien zu schreiben. Sie können `-Check` nach einem sauberen Checkout auch einzeln ausführen. Übernehmen Sie TSV, geänderten C++-Code und die aktualisierten Dateien `MDHarbor.locmeta` und `<culture>/MDHarbor.locres` gemeinsam ins Repository.

## Eine englische Meldung hinzufügen

Vergeben Sie pro Bedeutung einen stabilen Schlüssel. Verwenden Sie `FText` bis zur Anzeige. Übergeben Sie Dateinamen, Anzahlen und Eingaben als Argumente, damit sich die Reihenfolge an die jeweilige Sprache anpassen lässt.

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

Der Compiler durchsucht `.cpp`-, `.h`- und `.inl`-Dateien unter `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/`. Definieren Sie für `LOCTEXT` den Wert `LOCTEXT_NAMESPACE` oder geben Sie den Namespace mit `NSLOCTEXT` explizit an. Verwenden Sie für jedes Argument genau ein Zeichenkettenliteral in doppelten Anführungszeichen. Die Prüfung liest den Quelltext direkt. Vermeiden Sie zusätzliche Makros und Beispielaufrufe in C++-Kommentaren.

Kopieren Sie den Inhalt des englischen Literals genau in `en`. Unreal prüft beim Laden den Hash des englischen Texts. Behalten Sie bei einer neuen Formulierung den Schlüssel und prüfen Sie jede Übersetzung. Alle Aufrufe mit demselben Namespace und Schlüssel müssen einen gemeinsamen englischen Text und genau eine Katalogzeile haben. Entfernen Sie nach dem letzten Aufruf auch die Zeile.

## Formatierung bewahren

| Katalogeintrag | Regel |
| --- | --- |
| `{0}`, `{Name}` | Schreibung, Groß- und Kleinschreibung sowie Anzahl beibehalten. Die Reihenfolge darf sich ändern. |
| `\n` / `\r` / `\t` | Zeilenumbruch, Wagenrücklauf oder Tabulator in einem Feld. |
| `\"` / `\\` | Doppeltes Anführungszeichen oder umgekehrter Schrägstrich. |
| `\x20` | Bewahrt ein beabsichtigtes Leerzeichen am Ende einer Übersetzung. |

Lassen Sie Kennungen, Markdown-Syntax, Linkziele, Slash-Befehle, MCP-Felder und bereits verfasste Inhalte unverändert. Übersetzen Sie die umgebende Oberfläche. Für eine weitere Sprache fügen Sie den eindeutigen Code in der Kopfzeile ein, übersetzen jede Zeile und erzeugen die Ressourcen neu. Aktualisieren Sie auch die Anleitungen und Paketprüfungen.

## Im Editor prüfen

Kompilieren Sie geänderten C++-Code und starten Sie den Editor in der Zielsprache. Prüfen Sie das Zahnradmenü, die Tabellenwerkzeuge, die Referenzsuche, Konfliktwarnungen und Meldungen mit echten Werten. Verkleinern Sie die Seitenleisten, um abgeschnittene Beschriftungen, fehlende Zeichen und unleserliche Tastenkürzel zu entdecken.

Bei laufendem Unreal MCP akzeptieren die [Interaktionstests](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) `-Language en` und `-Language ja`. Die Option wählt nur die Testtexte aus. Stellen Sie die Editorsprache separat ein.
