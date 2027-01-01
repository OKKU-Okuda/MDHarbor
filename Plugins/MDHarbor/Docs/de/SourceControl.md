# Versionsverwaltung und externe Änderungen

[MDHarbor](../../README.md) · [Editorhandbuch](Guide.md) · [Markdown-Formate](Markdown.md) · [Tests](Testing.md)

## Welche Dateien gehören ins Repository?

Neue Bibliotheken liegen im Projektstamm unter `MDHarborDocs/`. Existiert nur der bisherige Ordner, verwendet MDHarbor ihn weiter. Sind beide vorhanden, hat `MDHarborDocs/` Vorrang. Führen Sie die folgenden Befehle im Projektstamm aus und passen Sie den Pfad an den verwendeten Ordner an.

Übernehmen Sie `spec.json`, `Sheets/*.md` und die referenzierten Dateien aus `Attachments/` gemeinsam. `.mdharbor_folder.json` speichert die Ordnerreihenfolge, `.mdharbor_templates/` die gemeinsamen Vorlagen. Stimmen Sie die Ausschlussregeln im Team ab.

`.mdharbor_drafts/`, `.mdharbor_cache/`, `.tmp/`, `*.lock` im Stammverzeichnis der Bibliothek sowie temporäre Dateien mit den Mustern `.mdharbor-*.writing` und `.mdharbor-*.backup` bleiben lokal. Ausschlussregeln wirken sich nicht auf bereits versionierte Dateien aus.

## JSON-Änderungen prüfen

Der Editor speichert in UTF-8 mit LF-Zeilenenden und zwei Leerzeichen pro Ebene. Jedes Feld und jedes Arrayelement erhält eine eigene Zeile. Leere Objekte und Arrays bleiben kompakt. Beim Öffnen älterer einzeiliger Dateien bleibt die Formatierung erhalten.

Beenden Sie vor einer einmaligen Umstellung die Bearbeitung und checken Sie schreibgeschützte Dateien bei Bedarf aus. Starten Sie [das Formatierungsskript](../../.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1) mit Windows PowerShell 5.1 oder PowerShell 7 im Projektstamm. Prüfen Sie beim ersten Aufruf die Dateiliste. Führen Sie die zweite Variante mit `-Apply` erst dann aus, wenn Sie die Änderungen übernehmen möchten. Prüfen Sie die Formatierung getrennt von inhaltlichen Änderungen.

```powershell
$format = './Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
& $format -Root ./MDHarborDocs
& $format -Root ./MDHarborDocs -Apply
```

Das Skript prüft vorab alle ausgewählten Metadaten veröffentlichter Dokumente, Ordner und Vorlagen. Vor jedem Austausch prüft es auf zwischenzeitliche Änderungen. Schlüsselreihenfolge, Escape-Sequenzen, Zahlenschreibweise, eigene Felder und die vorhandene UTF-8-BOM bleiben erhalten. Prüfen Sie nach einem Abbruch zunächst die bereits umgestellten Dateien. Markdown, Anhänge, Entwürfe und Cache bleiben unverändert.

## Git und Perforce

Beim Einrichten der Bibliothek ergänzt der Editor fehlende Regeln in `MDHarborDocs/.gitignore` und der lokalen Perforce-Ausschlussdatei. Kommentare, vorhandene Zeilen und Dateien mit alten Namen bleiben erhalten. Öffnen Sie das Projekt nach Änderungen an den Clienteinstellungen erneut.

- Die Suche beginnt in `MDHarborDocs/` und folgt den übergeordneten Ordnern. Die nächste von `P4CONFIG` benannte Datei mit einem Eintrag für `P4IGNORE` hat Vorrang. Der Editor berücksichtigt außerdem die Prozessumgebung, die Perforce-Einstellungen unter Windows und `P4ENVIRO`.
- Bei mehreren durch Semikola getrennten Namen bevorzugt der Editor einen sicheren lokalen Namen, der bereits in der Nähe verwendet wird. Sonst folgt er der nächsten übergeordneten Konvention, `.p4ignore` oder `p4ignore.txt`. In einem neuen Arbeitsbereich verwendet er `.p4ignore`. Mögliche lokale Namen sind `.p4ignore.local` und `team.ignore`.
- Absolute Pfade, Verweise auf übergeordnete Ordner, Unterordner und unsichere Dateitypen sind für automatische Schreibvorgänge gesperrt. Ergänzen Sie externe oder schreibgeschützte Listen in Ihrer Clientkonfiguration. Das Plugin ändert keine Dateien übergeordneter Verzeichnisse.

Führen Sie den Befehl für Ihren Client aus, um die wirksame Regel zu sehen. Nutzen Sie in der Perforce-Datei Verzeichnismuster wie `/.mdharbor_drafts/`.

```powershell
git check-ignore -v -- MDHarborDocs/.mdharbor_drafts/Sample/Sheet.json
p4 -d (Resolve-Path -LiteralPath ./MDHarborDocs).Path ignores -i -v .mdharbor_drafts/Sample/Sheet.json
```

## Subversion und Mercurial

Bei der Initialisierung von `MDHarborDocs/` prüft der Editor die nächstgelegene Arbeitskopie im Hintergrund. Ein Einrichtungsskript ist nicht erforderlich. Prüfen Sie die Regeln selbst, wenn mehrere Systeme dasselbe Stammverzeichnis nutzen. Für diese Einrichtung kontaktiert der Editor keinen Server und legt keinen Commit an.

- Für Mercurial ergänzt der Editor die `.hgignore` im Repository-Stamm um Regeln, die nur diese Bibliothek betreffen. Vorhandene Regeln und Syntaxangaben bleiben erhalten.
- Für ein versioniertes Subversion-Verzeichnis ergänzt ein unterstützter lokaler `svn`-Client die Eigenschaft `svn:ignore`. Sie gilt nur für direkte Einträge. Prüfen Sie temporäre Dateien in Unterordnern getrennt. Unter Windows werden Standardinstallationen in Program Files wie TortoiseSVN mit Befehlszeilenwerkzeugen unterstützt. Linux verwendet `/usr/bin/svn`. Fehlt ein unterstützter Client, setzen Sie die Eigenschaft in Ihrem SVN-Client. Nach einer Korrektur der Rechte versucht **Liste neu laden** die Einrichtung erneut.

## Ein Blatt sicher neu laden

- Öffnen Sie über das Zahnrad die **Einstellungen**. Aktivieren oder deaktivieren Sie **Externe Änderungen automatisch neu laden**. Im Lesemodus aktualisiert sich ein lokal unverändertes Blatt, sobald die Schreibvorgänge kurz ruhen. Entwürfe und laufende Bearbeitungen bleiben geschützt.
- Öffnen Sie im Hauptfenster **… → Dateiaktualisierung**. In der Leseansicht liest **Von Datenträger laden** oder `F5` die lokale Datei neu ein. Beim Bearbeiten öffnet **Mit lokaler Datei vergleichen** oder `F5` nur bei Änderungen einen Vergleich. Andernfalls bestätigt ein Hinweis die Prüfung. Ihre Eingaben bleiben erhalten.
- In einer [Schnellvorschau](Guide.md) zeigt `F5` nur in diesem Fenster die gespeicherte Version an. **Haupttext anzeigen** übernimmt die ungespeicherten Änderungen desselben Blatts in die Vorschau.
- Die automatische Aktualisierung erfasst nur registrierte Dokumente. Über die Schaltfläche zum Aktualisieren unter dem Dokumentbaum registrieren Sie neue Markdown-Dateien. Bei leerer Liste trägt sie die Aufschrift **Liste neu laden**.

## Blatt auf Änderungen in der Versionsverwaltung prüfen

Bei verbundener Versionsverwaltung prüft MDHarbor beim Öffnen eines Blatts, ob eine neuere Version vorliegt. Wenn Sie mehrere Registerkarten schnell nacheinander auswählen, wird das zuletzt gewählte Blatt geprüft. **Einstellungen → Allgemein und Erweiterungen → Beim Öffnen eines Blatts nach Updates suchen** ist standardmäßig aktiviert. Die Prüfung synchronisiert keine Dateien.

Ein Pfeil nach unten auf der Registerkarte zeigt Änderungen an, ein Warnsymbol einen Konflikt. Unter **Verwandt → Versionsverwaltung** sehen Sie den Status und können mit **Auf Updates prüfen** erneut prüfen.

- Perforce prüft Dateien, die in der Client-`View` enthalten und bereits mit dem Arbeitsbereich synchronisiert sind. Verwenden Sie für Pfade mit `*`, `#`, `@`, `%` oder `...` den Perforce-Client zum Prüfen und Synchronisieren.
- Bei Perforce und Subversion erhalten Sie eine neuere Version erst, wenn Sie **Aktuelles Blatt abrufen** wählen. Die Aktion betrifft nur die aktuelle Markdown-Datei unter Versionsverwaltung. Laufende Bearbeitungen, lokale Änderungen, Entwürfe und Konflikte blockieren den Abruf. Der Wechsel in die **Leseansicht** behält den Entwurf bei. Speichern Sie benötigte Entwürfe und klären Sie lokale Änderungen vor dem Abruf.
- Bei verbundenem Git vergleicht **Auf Updates prüfen** die Markdown-Datei im letzten Commit des aktuellen Branches mit dem zuletzt abgerufenen Upstream-Stand. Bei Unterschieden prüft MDHarbor, ob die Datei seit dem gemeinsamen Vorfahren im Upstream geändert wurde. Rein lokale Commits lösen keine Update-Markierung aus. Der Vergleich erfolgt lokal. Führen Sie zuvor einen Fetch im Git-Client aus, um neue Änderungen auf dem Server zu berücksichtigen.
- Für den Vergleich verwendet MDHarbor Git im Standardinstallationspfad unter Windows oder `/usr/bin/git` unter Linux. Bei nicht versionierten Dateien, Branches ohne Upstream, partiellen Klonen oder fehlendem Client bleibt der Status ungeprüft. Die Registerkarte zeigt das letzte Prüfergebnis an. Prüfen Sie nach einem Fetch oder Branchwechsel erneut.
- Bei Git oder zusammengehörigen Änderungen an mehreren Blättern, Manifesten oder Bildern aktualisieren Sie den gesamten Satz im Client. Warten Sie anschließend auf das automatische Neuladen oder drücken Sie `F5`.

[Offlinetests](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/SourceControl/Test-SourceControl.ps1) prüfen die JSON-Formatierung. [Editortests](Testing.md) prüfen die Ausschlussregeln.
