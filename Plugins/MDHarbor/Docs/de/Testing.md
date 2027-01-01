# MDHarbor prüfen

[Bedienung](Guide.md) · [Unreal MCP](UnrealMcp.md) · [Versionsverwaltung](SourceControl.md) · [Alle Sprachen](../../README.md)

> Die Entwicklungsskripte liegen im Stammverzeichnis des MDHarbor-Repositorys. Führen Sie die Beispiele im vollständigen Checkout unter `Plugins/MDHarbor` aus. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Editor-Automatisierung starten

Kompilieren Sie das Ziel **Development Editor** des UE-5.9-Projekts. [MDHarborTests](../../Source/MDHarborTests/Private) registriert sich in `PostEngineInit`. Nutzen Sie Session Frontend oder geben Sie Folgendes in die Editorkonsole ein.

```text
Automation RunTests MDHarbor.
```

Für einen separaten unbeaufsichtigten Lauf installieren Sie das Plugin unter `Plugins/MDHarbor/`. Setzen Sie `UE_ROOT` auf das Unreal-Installationsverzeichnis mit `Engine`. Speichern Sie die Arbeit und schließen Sie den interaktiven Editor für dieses Projekt. Führen Sie die Befehle in derselben PowerShell-Sitzung aus.

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

Prüfen Sie, dass der Filter Tests gefunden hat und alle erfolgreich waren. Wiederholen Sie den Lauf mit `-culture=ja`. Die UE-Startprüfungen erscheinen separat. Falls diese auf Japanisch fehlschlagen, vergleichen Sie mit deaktiviertem Plugin in einem temporären Projekt, bevor Sie die Ursache zuordnen.

| Filter | Prüfumfang |
| --- | --- |
| `MDHarbor.Storage.Loading.` | Atomares Ersetzen, Abbruch, Entwurfsrevisionen, konsistentes Lesen und normalisierte Positionen |
| `MDHarbor.Storage.SourceControl.` | C++-Tests für JSON-Formatierung, Revisionscache, Namen der Ausschlussdateien und Ausschlussregeln für Subversion (SVN) und Mercurial (Hg) |
| `MDHarbor.Workspace.Loading.` | Tastaturnavigation, letzte Auswahl, Wiederherstellung, Entwurfsvergleich und Schließen |
| `MDHarbor.Workspace.Updates.` | Dateibenachrichtigungen, Neuladen, Konflikte und Abgleich einer einzelnen Datei |
| `MDHarbor.Workspace.Inspector.` | Aufwendige Berichte erst beim Öffnen des Abschnitts |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | URLs prüfen und zwischen Karte und Inline-Link wechseln, ohne die Lesbarkeit des Markdown zu beeinträchtigen |
| `MDHarbor.Slate.IndependentPreviews` | In zwei Schnellvorschauen unabhängig navigieren und ein veröffentlichtes Blatt laden, ohne den Entwurf zu ändern |
| `MDHarbor.Workspace.Preferences.Appearance` | Palettenkontrast, Farbeingabe und Übernahme eines Designs prüfen |
| `MDHarbor.Slate.Shortcuts.` | Tastenkonflikte erkennen, laufende IME-Eingaben schützen und die Hilfe bei geänderten Erweiterungen aktualisieren |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | Eingaben in formatiertem Text getrennt von Format- oder Bildgrößenänderungen rückgängig machen |
| `MDHarbor.Slate.TextLayout` | Formatierten Text, Links und Überschriften erneut öffnen, Zeilenhöhe und Abstände prüfen und Zeichenformate ohne Inhaltsverlust entfernen |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | Schaltflächen der Liste prüfen und Einträge zusammen mit ihren Untereinträgen verschieben oder duplizieren |
| `MDHarbor.Slate.BlockMove` | Blöcke nur an der angezeigten Einfügelinie ablegen und zwei getrennte, gleich lange Bereiche tauschen |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | Größenänderung vorab ansehen und abbrechen, dann Pfad, Beschreibung, Breite und Ausrichtung zusammen übernehmen und in einem Schritt rückgängig machen |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | Bildgrenzen, asynchrones Laden und Zwischenspeicher nach einer Dateiänderung prüfen |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | Asset-Menü, Schutz vor Änderungen an einem anderen Blatt und Bearbeitung von Linktexten prüfen |
| `MDHarbor.Tables.` | Änderungen an Zeilen und Spalten, umkehrbaren Tausch überlappender Bereiche sowie TSV mit leeren Zellen und Zeilenumbrüchen in Anführungszeichen ohne Fenster prüfen |
| `MDHarbor.Slate.Table` | Zellbereiche tauschen, Inhalte einfügen, Zeilen und Spalten skalieren, Zellen verbinden und ausfüllen |
| `MDHarbor.Slate.TableSortHistory` | Sortierschlüssel bearbeiten, sichtbare Reihenfolge kopieren und nach dem Rückgängigmachen und Wiederholen Reihenfolge und Auswahl prüfen |
| `MDHarbor.Slate.ShellDrop` | Unter Windows eine erzeugte PNG-Datei über ein Shell-Datenobjekt (`CF_HDROP`) in eine Zelle einfügen. Der Test verwendet ein temporäres Dokument und lässt Maus, Zwischenablage und Explorer-Fenster unverändert. |
| `MDHarbor.Extensions.` | Einzelne Funktionen an- und abmelden, Konflikte erkennen und fehlgeschlagene Übertragungen rückgängig machen |
| `MDHarbor.References.Parameter` | Freigegebene Eingaben, Ausgaben und Rückgabewerte von Blueprint und C++ suchen und ihre Links beibehalten |
| `MDHarbor.Workspace.Skills.` | Projektdateien prüfen und Schreibzugriffe bis zur Auswahl eines Clients verhindern |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | Fehlerhafte Installation, bearbeitbarer Quelltext und Anzeige ohne Browser |
| `MDHarbor.Renderer.Mermaid.` | Darstellungsprotokoll, Vorschauzustand und Freigabe nicht sichtbarer Browser |

## Optionale Editorprüfungen ausführen

Verwenden Sie die oben gesetzten Variablen `$editor` und `$common`. Führen Sie die Befehle einzeln aus. Prüfen Sie, ob der genannte Test tatsächlich ausgeführt und bestanden wurde. Fordert die Ausgabe einen zusätzlichen Startparameter an, wurde die Prüfung übersprungen.


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**Der Test zur japanischen Eingabe unter Windows** lässt Microsoft IME einige fest vorgegebene Ausdrücke umwandeln und übergibt passende Vorschläge an den Eingabekontext der Tabellenzellen. Fehlt das japanische IME oder stimmt keiner der ersten Vorschläge überein, schlägt der Test fehl. Er bedient weder die Tastatur noch das Auswahlfenster.

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**Offscreen-Rendering.** Verwenden Sie ein verfügbares Grafik-Backend und lassen Sie `-NullRHI` weg. Der [Fenstertest](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp) erfordert `-RenderOffscreen` und `-MDHarborTestRendering`. Er zeichnet ein Beispielblatt und die Einstellungen, öffnet zwei Schnellvorschauen und prüft, ob der Entwurf nach einem Designwechsel erhalten bleibt.

Der [Symboltest](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp) prüft die Pixel aller Symbole. Er erfasst beide Striche des Pluszeichens und prüft, ob die Punkte von Menüs und Ziehgriffen getrennt sichtbar sind.

Die [Symbolgalerie](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp) prüft Details der Symbole für Fettschrift, Buch und Seitenleiste auf hellem und dunklem Hintergrund bei 75 %, 100 %, 125 %, 150 % und 200 %. Die [Bearbeitungsgalerie](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp) öffnet die Menüs für Formatierung, Liste, Bild und Verschieben und prüft auch schmale Fenster. Der [Test der Dokumentmenüs](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp) verwendet `Shift+F10`, prüft den Schutz nach einem Wechsel der Auswahl, fügt einen Link ein und testet Rückgängig und Wiederholen beim Wechsel zwischen visueller und Quelltextansicht. Der [Popup-Test](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp) prüft die vier abgerundeten Ecken, die Position nach einem Rechtsklick oder `Shift+F10` und den Fokus im Eingabefeld. Verwenden Sie alle drei Filter.

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

Standardmäßig werden keine Bilder gespeichert. Zur Layoutprüfung fügen Sie im Rendering-Befehl vor `-culture=en` den Parameter `-MDHarborCaptureFixtures` ein. Suchen Sie in der Ausgabe nach `MDH fixture set <id>`, `MDH edit gallery <id>`, `MDH icon gallery <id>`, `MDH menu gallery <id>`, `MDH popup gallery <id>` und öffnen Sie `MDHarborFixtures/<id>/` im temporären Benutzerverzeichnis. Die PNGs zeigen nur die Testfenster. Prüfen Sie sie lokal und löschen Sie anschließend den Ordner dieses Testlaufs.

## Optionales Mermaid-Modul prüfen

[Aktivieren und installieren Sie Mermaid](Guide.md) in den Einstellungen. Öffnen Sie einen `mermaid`-Block und warten Sie auf die Vorschau. Das separate [Modul MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests) registriert sich nach der Aktivierung. Nutzen Sie für den unbeaufsichtigten Lauf dieselben Variablen und ein aktives Grafik-Backend. Der Testschalter fordert nur die Prüfung und Aktivierung an.

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

Bei null passenden Darstellungstests prüfen Sie die Aktivierung. `-NullRHI`, `-NoCEF` und `-NoMDHarborMermaid` verhindern sie. Prüfen Sie diese Fälle in einer temporären Kopie.

| Ausgangslage | Aktion | Erwartetes Ergebnis |
| --- | --- | --- |
| Nicht installiert | Blöcke `mermaid` und `mmd` öffnen | Lesbarer Quelltext mit Einstellungslink. Keine automatische Installation |
| Lokaler Cache vorhanden | Aus dem Cache installieren und Blatt während der Prüfung neu öffnen | Eine Installation für beide Vorschauen. Text und Bearbeitungsverlauf bleiben erhalten |
| Originalarchiv vorhanden | Dateiauswahl abbrechen, dann gültige `.tgz` auswählen | Abbruch ändert nichts. Darstellung beginnt nach der Prüfung |
| Cache leer | Download ablehnen | Kein Download. Quelltext bleibt bearbeitbar |
| Per Batch installiert | In den Einstellungen erneut prüfen | Vorschau startet ohne UE-Neustart |
| Eine Datei fehlt | Installation wiederholen | Nur die fehlende Datei wird wiederhergestellt |
| Datei weicht ab oder Pfad ist blockiert | Einstellungen prüfen | Konflikt wird angezeigt und Datei bleibt erhalten |
| Erweiterung aus | Bearbeiten, speichern und exportieren | Beide Sprachkennungen bleiben in normalen Markdown-Codeblöcken |

## Editoraktionen über Unreal MCP wiedergeben

Öffnen Sie den vorgesehenen interaktiven Editor und folgen Sie der [Anleitung für die lokale Verbindung](UnrealMcp.md). Geben Sie die Prozess-ID des Editors ein. Wechseln Sie im vollständigen Repository zurück zu `Plugins/MDHarbor`. Das Skript prüft die Bearbeitung auf Japanisch und Englisch nacheinander und danach Bibliothek, Struktur und Prüfablauf jeweils einmal. Mit `-StandardPacing` bleibt die übliche Drosselung im Hintergrund zwischen den Sitzungen aktiv.

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

Der [Prüfablauf](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importiert eine [japanische Spezifikation](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md) und ein [Prüfprotokoll](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md) in eine temporäre Bibliothek. Er prüft freigegebene Änderungen, Ablehnung veralteter Freigaben, Referenzen, Aufgaben und Diagramme. Beide Versionen prüfen Linksyntax, Beschriftungen und Tabellenstruktur im exportierten Markdown. Wenn `ConvertFrom-Markdown` in PowerShell 7 verfügbar ist, wird auch die Darstellung geprüft. `passed` und `released` müssen true sein. Projektdokumente bleiben unverändert.

Der Test ruft die echten Editorfunktionen auf und simuliert Texteingabe und Dateiablage ohne Systemereignisse für Tastatur, Maus oder Zwischenablage. Der echte CEF-Test öffnet ein Fenster auf dem Hauptbildschirm, ohne den Fokus zu übernehmen.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

Prüfen Sie, dass `mermaid.rendering` den Wert `passed` hat. Ohne `-RequireMermaid` genügt bei fehlender Darstellung auch die geprüfte Quelltextansicht.
