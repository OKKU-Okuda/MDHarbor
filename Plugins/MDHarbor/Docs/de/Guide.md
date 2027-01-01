# MDHarbor bedienen

[Überblick](../../README.md) · [Markdown-Formate](Markdown.md) · [Projekt-Skills](Skills.md) · [Unreal MCP](UnrealMcp.md) · [Versionsverwaltung](SourceControl.md)

Öffnen Sie im Unreal Editor 5.9 **Fenster → MDHarbor** oder geben Sie `MDHarbor.Open` in die Editorkonsole ein. Um ein bestimmtes Dokument zu öffnen, hängen Sie ein Leerzeichen und seine ID an.

Wählen Sie auf der leeren Startseite **Dokument erstellen** oder **Markdown importieren**. Mit `F1` können Sie in der **Kurzanleitung** nach Befehlen suchen. Nach dem ersten Dokument erscheint die Blattsuche.

Neue Bibliotheken liegen im Projektstamm unter `MDHarborDocs/`. Existiert nur der bisherige Ordner, verwendet MDHarbor ihn weiter. Sind beide vorhanden, hat `MDHarborDocs/` Vorrang.

## Blätter finden und anlegen

1. Mit **+** über dem linken Verzeichnisbaum erstellen Sie Ordner und Dokumente. Zeigen Sie auf eine Zeile, um Zuständigkeit und Status zu sehen. Klicken Sie auf den Dokumenttitel oder drücken Sie `Ctrl+P`, um Dokumente und Blätter zu suchen. Trennen Sie Suchbegriffe mit Leerzeichen, wählen Sie mit den Pfeiltasten und bestätigen Sie mit `Enter`.
2. Wechseln Sie über die unteren Registerkarten zwischen Blättern. Die Linie markiert das aktuelle Blatt, ein Punkt einen Entwurf. Blättern Sie mit Mausrad oder Pfeilen. Das Blattmenü zeigt vollständige Namen. Beim Laden im Hintergrund gilt die letzte Auswahl. `Esc` oder eine Eingabe im bisherigen Blatt bricht den Wechsel ab.
3. Klicken Sie beim Bearbeiten neben den Registerkarten auf **+** und geben Sie einen Namen ein. Zum Umbenennen doppelklicken Sie auf die Registerkarte, wählen im Kontextmenü **Umbenennen** oder drücken `F2`. `Enter` bestätigt, `Esc` bricht ab. Doppelte Namen lösen eine Warnung aus. Das neue Blatt bleibt bei Abbruch erhalten. Die Umbenennung behält ID, Markdown-Pfad, Entwurf und Bearbeitungsverlauf bei.

Über **Gliederung** springen Sie zu Überschriften. **Verwandt** enthält Links, Anhänge und Verlauf. Bei schmalen Fenstern finden Sie weitere Befehle unter **…**. Schließen Sie schwebende Bereiche mit `Esc` oder einem Klick daneben. Der Fokusmodus blendet Seitenbereiche, Registerkarten und Fußzeile aus. Stellen Sie den Zoom unten rechts auf 80 bis 150 % ein. Ein Klick auf die Zahl setzt ihn zurück. Zoom und Seitenbreite gelten für das Fenster. **Volle Breite** speichert die Tabellenbreite im Blatt.

### Japanische und englische Blätter bearbeiten

1. Öffnen Sie beim Bearbeiten in der unteren Registerleiste **▼** neben **+**. Wählen Sie **Japanisches und englisches Blatt erstellen** und geben Sie einen gemeinsamen Namen wie `Signal` ein. Dadurch entstehen `Sheets/Signal.ja.md` und `Sheets/Signal.en.md`. Falls eine der Dateien oder ein zugehöriger Entwurf bereits existiert, wählen Sie einen anderen Namen.
2. Wechseln Sie außerhalb des Textbereichs mit **JA** und **EN** zwischen den Blättern. Schreiben und speichern Sie die Übersetzungen selbst in UE. Jedes Blatt hat einen eigenen Entwurf und einen eigenen Verlauf zum Rückgängigmachen. Die Registerkarten können Sie einzeln umbenennen.
3. Sie können auch zwischen vorhandenen Blättern wechseln, wenn dasselbe Dokument `Name.ja.md` und `Name.en.md` aus demselben Ordner enthält. Gibt es für das erste Blatt eine Fassung in der Sprache des UE-Editors, öffnet MDHarbor diese zuerst. Links und Verlaufseinträge mit einem bestimmten Blatt führen direkt dorthin.

### Schnellvorschau

Mit `Ctrl+Shift+P` öffnen Sie das aktuelle Blatt in einem eigenen schreibgeschützten Fenster. Alternativ wählen Sie per Rechtsklick auf eine Registerkarte oder ein Dokument **Schnellvorschau**. Öffnen Sie mehrere Fenster, um Blätter nebeneinander zu vergleichen.

Die Vorschau hält den Stand beim Öffnen fest. Beim aktuellen Blatt sind ungespeicherte Änderungen enthalten. Andere Blätter werden vom Datenträger gelesen. Haben Sie dasselbe Blatt im Hauptfenster geändert, übernimmt **Haupttext anzeigen** die bestätigten Eingaben einmalig, ohne zu speichern. **Gespeichert laden** oder `F5` liest die Datei erneut vom Datenträger. Nur diese Vorschau ändert sich. Suche, Blattauswahl und Seitenbreite sind je Fenster unabhängig. Wenn Sie MDHarbor schließen, schließen sich alle Vorschauen.

Über **JA** und **EN** am oberen Rand der Vorschau lesen Sie die gespeicherte Übersetzung. Klicken Sie auf einen Mitgliedsverweis, um Details in derselben Vorschau zu sehen. **Verweise suchen** zeigt veröffentlichte Verwendungsstellen. Mit der Lupe wählen Sie ein Asset im Inhaltsbrowser aus. Das Hauptfenster bleibt auf dem Blatt, das Sie gerade bearbeiten.

Mit **Zurück** (`Alt+←`) und **Vor** (`Alt+→`) wechseln Sie zwischen besuchten Blättern, Übersetzungen und Fundstellen. Jedes Fenster merkt sich bis zu 20 Einträge, einschließlich des Entwurfs beim Verlassen des Blatts. Schlägt ein Aufruf fehl, bleiben Ansicht und Verlauf erhalten. `F5` lädt die aktuelle gespeicherte Version. `Ctrl+F` durchsucht die aktive Vorschau. Mit `Esc` schließen Sie zuerst die Suche und beim nächsten Tastendruck das Fenster.

## Einstellungen

Klicken Sie auf das Zahnrad oder drücken Sie `Ctrl+,`, um die fünf Registerkarten zu öffnen. Mit `Esc` kehren Sie zum Dokument zurück.

- Unter **Allgemein und Erweiterungen** stellen Sie das automatische Neuladen und Erweiterungen wie Mermaid für Ihr Konto in diesem Projekt ein. **Beim Öffnen eines Blatts nach Updates suchen** und das automatische Neuladen von der Festplatte lassen sich getrennt einstellen.
- Wählen Sie unter **Darstellung** eine der vier Paletten. Klicken Sie auf eine Farbe, geben Sie etwa `#126B86` ein und prüfen Sie das Beispiel und etwaige Kontrastwarnungen. Mit **Design anwenden** speichern Sie Ihre Farben für dieses Projekt.
- Wählen Sie unter **KI-Skills** die Option **Status prüfen**. Prüfen Sie unter **Dateien** jeden [Skill](Skills.md) für Import, Export, Unreal MCP oder Verweise. Übernehmen Sie den gewünschten Skill für Codex, Claude Code oder beide und starten Sie eine neue Sitzung. Hier können Sie auch die Update-Hinweise beim Editorstart ein- oder ausschalten.
- Unter **Tastenkürzel** finden Sie integrierte Befehle und Erweiterungskürzel. Mit `F1` suchen Sie direkt nach einem Befehl oder einer Tastenkombination wie `Ctrl+Shift+7`.
- **Projekteinstellungen** öffnet die Plugin-Seiten für Codeblöcke und Bearbeitungshilfen in den Unreal-Projekteinstellungen. Änderungen können das ganze Team betreffen.

## Visuell schreiben

Wählen Sie **Bearbeiten** oder **Entwurf bearbeiten**, doppelklicken Sie auf Text oder nutzen Sie das Stiftsymbol am Absatz. Neben den Registerkarten wechseln Sie zwischen visueller Bearbeitung, **Quelltext**, **Teilen** und **Vorschau**. In schmaler geteilter Ansicht kann der Quelltext über der Vorschau stehen. Eine kurze Eingabepause aktualisiert die Vorschau. Unveränderte Blöcke behalten ihr Markdown. Nutzen Sie den Quelltext für eigenes HTML und präzise Leerzeichen.

- Tippen Sie `/` in einen leeren Absatz. Filtern Sie die Liste, wählen Sie mit den Pfeiltasten und bestätigen Sie mit `Enter`. `Esc` schließt das Menü. Nach der Auswahl verschwindet der Filtertext. Am Zeilenanfang funktionieren auch `#`, `##`, `###`, `-`, `1.`, `[]`, `- [ ]`, `- [x]` und `>` mit folgendem Leerzeichen. IME-Eingaben gelangen erst nach Bestätigung in den Entwurf.
- `/details` fügt einen einklappbaren Abschnitt ein. Vom Titel gelangen Sie mit `Enter` oder `Tab` zum Inhalt und mit `Shift+Tab` zurück. Im Inhalt fügt `Enter` eine Zeile ein und `Ctrl+Enter` wechselt zum nächsten Absatz. Das Dreieck ändert die aktuelle Ansicht. **Standardmäßig öffnen** legt den gespeicherten Anfangszustand fest.

### Text formatieren und Abstände ändern

- Markieren Sie mit der Maus oder `Shift` und Pfeiltasten über mehrere Absätze und Listeneinträge hinweg. Die Formatleiste erscheint neben der Auswahl oder bei wenig Platz oben. Ohne Auswahl wirken `Ctrl+B` und `Ctrl+I` auf den folgenden Text. Schließen Sie `**fett**`, `*kursiv*` oder `~~gestrichen~~`, um den Stil anzuwenden.
- Klicken Sie mit der rechten Maustaste auf den Text oder drücken Sie `Shift+F10` und öffnen Sie **Textformatierung**. Mit `↑` und `↓` wählen Sie Befehle aus. `→` öffnet ein Untermenü, `←` führt zurück. `Enter` bestätigt, `Esc` schließt das Menü.
- Markieren Sie einige Wörter und setzen Sie die **Schriftgröße** auf 130 %. 100 % stellt die normale Größe des Absatzes oder der Überschrift wieder her. **Formatierung löschen** entfernt Zeichenformate aus der Auswahl und behält Links und Überschriften bei.
- Probieren Sie unter **Zeilen- und Absatzabstand** eine Zeilenhöhe von 1,5 und 8 px Abstand nach dem Block aus. Das gilt für den gesamten Block, bei einer Liste also für alle Einträge. Markieren Sie mehrere Blöcke, um deren Ausrichtung zu ändern oder **Abstände zurücksetzen** zu wählen.

### Einen Eintrag mit Untereinträgen verschieben

- Klicken Sie auf **…** neben einem Eintrag oder mit der rechten Maustaste auf das Listenzeichen. Ein Klick auf das Kontrollkästchen wechselt den Aufgabenstatus. Im Menü betreffen Änderungen am Listenzeichen oder Aufgabenstatus nur die markierten Zeilen.
- Bei Aufzählungen und nummerierten Listen ordnet `Tab` den Eintrag dem vorherigen unter. `Shift+Tab` hebt ihn eine Ebene an. Dem ersten Eintrag fehlt der übergeordnete Eintrag zum Einrücken. Die zweite Ebene erscheint als A., B., C. Im Markdown bleiben die Ziffern erhalten.
- Setzen Sie die Einfügemarke in den übergeordneten Eintrag. `Alt+↑` und `Alt+↓` verschieben ihn auf derselben Ebene, `Ctrl+D` dupliziert ihn. Verschieben, Duplizieren und Einrücken schließen Untereinträge ein. **Eintrag darunter hinzufügen** fügt nach dem letzten Untereintrag eine Zeile auf der Ebene des übergeordneten Eintrags ein.
- In Tabellen wechselt `Tab` die Zelle. Ändern Sie die Ebene über **Einrücken** und **Ausrücken** im Menü des Eintrags.

### Ganze Blöcke verschieben oder tauschen

- Bewegen Sie den Zeiger an den linken Rand. Mit **+** fügen Sie darunter einen Block ein. Ein Klick auf den gepunkteten Griff markiert den ganzen Block. Ziehen Sie ihn zum Verschieben an die Einfügelinie. Mit `Shift+Klick` auf einen zweiten Griff erweitern Sie die Auswahl bis zu diesem Block. Zweimal `Ctrl+A` markiert alle Blöcke des Blatts.
- Ist das Ziel weit entfernt, klicken Sie mit der rechten Maustaste auf den Griff und öffnen Sie **Verschieben oder tauschen**. Sie können die Auswahl an den Anfang oder das Ende setzen oder **Verschieben vor…** bzw. **Verschieben hinter…** wählen. Suchen Sie das Ziel anhand der Nummer, des Typs oder eines Worts aus der Vorschau. Wählen Sie einen Treffer, um die Blöcke zu verschieben.
- Markieren Sie zum Beispiel zwei aufeinanderfolgende Blöcke. Wählen Sie im selben Menü **Mit 2 anderen Blöcken tauschen…** und das andere Paar anhand seiner Nummern. Die Bereiche müssen gleich lang sein und dürfen sich nicht überschneiden. Dazwischenliegende Blöcke bleiben an ihrem Platz. `Ctrl+Z` macht den Tausch rückgängig.

### Links mit Ctrl+K einfügen und bearbeiten

- Beim Einfügen einer HTTP- oder HTTPS-Adresse entsteht ein Link im Text, auch in einer leeren Zeile oder Tabellenzelle. Markieren Sie vorher Text, um ihn als Beschriftung zu verwenden. Der Titelvorschlag stammt aus der URL. Die Website wird dafür nicht aufgerufen.
- Markieren Sie Text oder setzen Sie den Cursor in einen Link und drücken Sie `Ctrl+K`. Wählen Sie **Im Text** oder, falls verfügbar, **Karte** für einen eigenen Block. Auch `/linkcard` erstellt eine Karte. Über den Stift bearbeiten Sie Titel und Beschreibung.
- Mit `Ctrl+Shift+K` entfernen Sie den Link und behalten die Beschriftung. `Ctrl+Z` macht die Änderung rückgängig.

### Markdown und Medien importieren

Importieren Sie `.md` oder `.markdown` in UTF-8 oder UTF-16 mit BOM. Bei mehr als 8 MiB fragt der Editor nach. Der Ladevorgang lässt sich abbrechen. Legen Sie Bilder neben der Datei unter `Attachments/` ab, etwa `![Ablauf](Attachments/flow.png)`. Beispiele für Ausrichtung, HTML-Bilder und Tabellen finden Sie unter [Markdown-Formate](Markdown.md).

Verwenden Sie in Codex oder Claude Code den Skill [`mdharbor-import`](Skills.md). Prüfen Sie in [Unreal MCP](UnrealMcp.md) zuerst Ziel und Anhänge. Geben Sie zum Hinzufügen eines Blatts die Dokument-ID mit `-AppendTo` an. Übernehmen Sie den geprüften Plan mit `-Plan $plan -Apply` und ergänzen Sie für Bilder `-IncludeAttachments`. Für einzelne Korrekturen übergeben Sie `PatchSheet` die Revision aus `ReadSheet` und genug umgebenden Text für einen eindeutigen Treffer.

- Ziehen Sie Bilder oder Videos an die Einfügelinie zwischen Absätzen. Einmal `Ctrl+Z` macht die gesamte Gruppe rückgängig. Im Quelltext landen Dateien am Cursor oder hinter der Auswahl. Anhänge bleiben bis zum Speichern im Entwurf.
- Fügen Sie ein im Explorer kopiertes Bild mit `Ctrl+V` ein oder nutzen Sie `/image`. Es ersetzt einen leeren Absatz oder erscheint unter dem aktuellen. Bilder passen auch in Tabellenzellen.

### Bildgröße und Position ändern

- Markieren Sie ein Bild. Die sichtbaren Schaltflächen für die Ausrichtung und **Breite anpassen** in der Werkzeugleiste wirken sofort. Ziehen Sie einen seitlichen Griff oder eine untere Ecke und lassen Sie los, um die Größe zu bestätigen. Bei **Breite anpassen** und **Originalgröße** legt das Ziehen eine feste Pixelbreite fest. `Esc` bricht das Ziehen ab.
- Klicken Sie mit der rechten Maustaste auf das Bild oder öffnen Sie **Bild**. Ändern Sie Pfad, Beschreibung, Breite und Ausrichtung zusammen. `Tab` wechselt das Feld. **Übernehmen** oder `Enter` bestätigt alle Änderungen und lädt ein neues Bild. Mit `Ctrl+Z` machen Sie alles in einem Schritt rückgängig. Vorher verwirft **Abbrechen**, `Esc` oder ein Klick außerhalb die Änderungen.
- Der Bildpfad muss in einer Zeile stehen. Im Feld **Beschreibung** fügt `Shift+Enter` einen Umbruch ein. Sie können auch mehrere Zeilen einfügen. Für die Bildvorschau verwenden Sie PNG oder JPEG. Bei WebP und GIF bleibt der Link erhalten und der Dateiname wird angezeigt.
- **Breite anpassen** folgt der Seiten- oder Zellenbreite, **Originalgröße** verwendet die Abmessungen der Datei. Geben Sie `320px` für eine feste Breite (1–16384 px) ein oder `60%` für eine Skalierung der Standardvorschau (10–300 %). Bei einer Vorschau von 420 px Breite ergeben 60 % genau 252 px. In schmalen Ansichten wird das Bild proportional verkleinert. Die gewünschte Größe bleibt gespeichert.
- Eingefügte Bilder gehören bis zum Speichern zum Entwurf, auch in Tabellenzellen. Öffnen Sie **Entwurfsbilder** und wählen Sie **Blatt und Bilder speichern**. Geben Sie die Markdown-Datei und `Attachments/` mit unveränderten relativen Pfaden oder den gesamten Exportordner weiter. **Gespeicherte Version exportieren** lässt Entwürfe aus. Hat sich ein vorläufiges Bild außerhalb des Editors geändert, bricht der Speichervorgang ab. Der Entwurf bleibt erhalten. Fügen Sie das Bild erneut ein.

### Mermaid-Vorschau einschalten

Öffnen Sie über das Zahnrad **Einstellungen** → **Allgemein und Erweiterungen** und schalten Sie Mermaid für Ihr Profil ein oder aus. Der Einstellungslink im Diagramm führt zur selben Ansicht. `/mermaid` fügt einen Codeblock ein. Auch bei ausgeschalteter Darstellung können Sie `mermaid` und `mmd` lesen und bearbeiten.

1. Verwenden Sie **Aus Cache installieren**, öffnen Sie die Originaldatei `mermaid-11.14.0.tgz` über **.tgz auswählen…** oder wählen Sie **Mermaid installieren…** und erlauben Sie den Download von `registry.npmjs.org`, falls der Cache leer ist. Das Öffnen einer Seite startet keinen Download.
2. Unter Windows können Sie auch [Install-Mermaid.bat](../../Install-Mermaid.bat) doppelklicken. Die Datei prüft die lokale Installation und den npm-Cache, bevor sie einen Download anbietet. Für die Offlineinstallation ziehen Sie das Archiv auf die Batchdatei. Die Batchdatei verwendet das mit Windows gelieferte PowerShell 5.1. Nur wenn es fehlt, nutzt sie eine systemweite Installation von PowerShell 7. Node.js ist nicht erforderlich.
3. Prüfen Sie die Dateien ohne Schreibzugriff mit `.\Install-Mermaid.bat -Check -NoPause`. Wählen Sie nach externer Installation **Erneut prüfen** in den Einstellungen. Bei einer Abweichung verschieben Sie die betroffene Datei `LICENSE` oder `mermaid.min.js` aus `Resources/ThirdParty/mermaid/` zur Sicherung aus dem Plugin und versuchen es erneut. Beachten Sie die [Hinweise zu Drittanbietern](ThirdParty.md).

Prüfen Sie vor dem Ausführen heruntergeladener Skripte die Herkunft sowie eine vorhandene Signatur und den Sperrstatus in den Dateieigenschaften. `RemoteSigned` gilt nur für den gestarteten Unterprozess. Ändern Sie die Ausführungsrichtlinie des Systems nicht.

Fehlt das Diagramm, lesen Sie den Hinweis beim Quelltext. Über **Erweiterungseinstellungen öffnen** aktivieren Sie Mermaid oder installieren die benötigten Dateien. Klicken Sie beim Bearbeiten eines Syntaxfehlers auf die Zeilennummer, um dorthin zu springen. Startet die Vorschau nicht, wählen Sie **Erneut versuchen**.

Bei Syntaxfehlern bleibt das letzte gültige Diagramm sichtbar. Nach der Korrektur zeichnet der Editor es neu. Browser für Diagramme außerhalb der Ansicht werden zeitversetzt freigegeben. Mit `-NoMDHarborMermaid` starten Sie UE für diese Sitzung ohne Diagrammdarstellung.

## Tabellen bearbeiten

Wählen Sie unter **Tabelle** Zeilen und Spalten einschließlich der Kopfzeile. Pfeiltasten ändern das Raster, `Space` schaltet die volle Breite um und `Enter` fügt die Tabelle ein. Für eine kleine Tabelle genügt `/table`.

### Vier Zellen auswählen

1. Klicken Sie in einer Tabelle mit mindestens drei Zeilen und drei Spalten auf `B2` und geben Sie Text ein. Mit **Auswählen** oder `Esc` beenden Sie die Texteingabe. Mit **Bearbeiten** schreiben Sie weiter.
2. Ziehen Sie von `B2` bis `C3`. Die Adresse `B2:C3` umfasst vier Zellen. Ein Strich an den Zeilennummern und Spaltenbuchstaben zeigt ihre Position. Ein farbiger Hintergrund kennzeichnet vollständig markierte Zeilen oder Spalten.
3. **Zeile** betrifft die Zeilen 2 und 3, **Spalte** die Spalten B und C, **Zelle** die vier markierten Zellen. In schmalen Fenstern finden Sie weitere Befehle unter **Zelle**.

Mit **Zelle** → **Nur Inhalte löschen** oder `Delete` bleibt die Tabelle erhalten. Wenn Sie bei einer Teilauswahl Zeilen oder Spalten löschen, markiert Rot den gesamten Zielbereich. Eine Zahl gibt an, wie viele Zellen außerhalb der Auswahl entfallen. Gehen Sie zurück, prüfen Sie den Bereich mit **Zuerst ganze Zeilen auswählen** oder bestätigen Sie mit **Ganze Zeilen löschen**. Das Gleiche gilt für Spalten.

Auch bei vollständig markierten Zeilen oder Spalten löscht die Taste `Delete` nur den Inhalt. Der Löschbefehl im Zeilen- oder Spaltenmenü entfernt die markierten Zeilen oder Spalten ohne Rückfrage. Erweitert eine verbundene Zelle die Auswahl um weitere Zeilen oder Spalten, müssen Sie das Löschen bestätigen. `Ctrl+Z` macht den Vorgang rückgängig.

### Navigieren, sortieren und eingeben

- Klicken Sie zum Eingeben. `Tab` und `Shift+Tab` wechseln zwischen Zellen. In der letzten Zelle einer unsortierten Tabelle fügt `Tab` eine Zeile hinzu. Unter der Tabelle stehen **Zeile hinzufügen** und **Spalte hinzufügen** zur Verfügung. `Enter` bestätigt und springt über verbundene Zellen nach unten bis zur letzten Zeile. In Listen oder Code fügt die Taste einen Zeilenumbruch ein. `Shift+Enter` erzeugt einen Umbruch, `Ctrl+Enter` während der Eingabe eine neue Tabellenzeile.
- `Esc` wählt die Zelle aus. Navigieren Sie mit Pfeiltasten und erweitern Sie mit `Shift+Pfeiltaste`, Ziehen oder `Shift+Klick`. `Enter` oder `F2` setzt die Bearbeitung fort. Rückgängig und Wiederholen führen zur betroffenen Zelle zurück. `Delete` löscht nur Werte. `Ctrl+G` akzeptiert `B38`, `B2:D8`, `A:C`, `2:8` und Zeichen voller Breite in der angezeigten Reihenfolge.
- Ziehen Sie zur Auswahl über Zeilennummern oder Spaltenbuchstaben. Das gilt auch bei vorhandener Auswahl. Zum Verschieben ziehen Sie den gepunkteten Griff neben der Nummer oder dem Buchstaben und lassen ihn an einem sichtbaren Ziel los. Ein Rechtsklick erlaubt Duplizieren und Löschen. Deaktivieren Sie vor dem Verschieben oder Löschen einer geschützten Kopfzeile oder Kopfspalte die entsprechende Einstellung unter **Zeile** oder **Spalte**.
- Die erste Zeile kann sichtbar bleiben. Wählen Sie bei breiten Tabellen **Erste Spalte als Kopfspalte**. Kopfbereiche über 30 % des sichtbaren Bereichs werden nicht fixiert. `Shift+Mausrad` scrollt seitwärts. `PageUp` und `PageDown` blättern senkrecht, mit `Shift` erweitern sie die Auswahl.
- Die Pfeile im Kopf wechseln zwischen aufsteigender, absteigender und ursprünglicher Reihenfolge. Eintrag 2 kommt vor Eintrag 10, leere Werte zuletzt. Der Sortierpfeil ändert nur die Ansicht. Wählen Sie **Originalreihenfolge** oder **Reihenfolge übernehmen**, bevor Sie die Zeilenstruktur ändern, Zellen verbinden, Werte tauschen oder per Ausfüllen Zeilen anfügen. **Reihenfolge übernehmen** schreibt die sichtbare Reihenfolge ins Blatt. `Ctrl+Z` stellt die sortierte Ansicht wieder her.
- Markieren Sie mindestens zwei Zahlen für Anzahl, Summe und Mittelwert. Kopfzellen, leere Zellen und Texte mit Einheiten zählen nicht mit.
- Die Suche hebt die gesamte verbundene Zelle hervor und zeigt die passende Textzeile. Wählen Sie den Treffer oder drücken Sie beim Bearbeiten `Esc`, um in dieser Zelle weiterzuarbeiten. Prüfen Sie Sammelersetzungen in HTML-Tabellen im Quelltext.

### Einfügen und verschieben

- Zeigen Sie auf **+** neben einer Zeilennummer oder einem Spaltenbuchstaben. Eine Linie zeigt die Einfügeposition an. Ein Klick fügt unten oder rechts ein, mit `Shift` oben oder links. **Zeile** → **1 Zeile darunter einfügen** ergänzt auch bei Mehrfachauswahl nur eine Zeile. Für die ganze Anzahl wählen Sie den Befehl mit der Zahl der markierten Zeilen. **Spalte** → **1 Spalte rechts einfügen** oder `Ctrl+Shift+J` fügt eine Spalte ein.
- Wählen Sie eine einzelne oder verbundene Zelle aus. Mit **Einfügen** oder `Ctrl+Shift+M` hängen Sie etwa ein Bild an, ohne Text zu ersetzen. Beim Bearbeiten erscheint das neue Element unter dem aktuellen.
- Bei markierten Zellen wählt `Shift+Space` alle betroffenen Zeilen aus, `Ctrl+Space` alle betroffenen Spalten und `Ctrl+Shift+Space` die ganze Tabelle. Verschieben Sie Zeilen mit `Alt+Shift+↑/↓` oder Spalten mit `Alt+Shift+←/→`.

### Zwei Bereiche per Adresse tauschen

1. Markieren Sie `B2:C3` in einer Tabelle mit mindestens fünf Spalten und sechs Zeilen. Öffnen Sie **Tauschen** → **Ziel wählen…**.
2. Geben Sie nur die Adresse der linken oberen Zielzelle ein, etwa `D5` oder `Ｄ５`. Prüfen Sie in der Vorschau, ob Quelle `B2:C3` und Ziel `D5:E6` jeweils zwei Zeilen und zwei Spalten umfassen.
3. Mit **Tauschen** oder `Enter` tauschen Sie die Werte. Die Textausrichtung jeder Zelle bleibt erhalten. `Esc` bricht vor der Bestätigung ab. Danach macht `Ctrl+Z` den Tausch rückgängig.

Bei einer Zelle oder einer Teilauswahl können Sie auch die Punkte der linken oberen Zelle an ein sichtbares Ziel ziehen. Ganze Zeilen und Spalten verschieben Sie am gepunkteten Griff im Kopf. Für beide Tauschverfahren müssen beide Bereiche in dieselbe Tabelle passen und dürfen keine verbundenen Zellen berühren. Kopfzellen und Datenzellen lassen sich nicht gegeneinander tauschen.

### Zellen verbinden und trennen

1. Wählen Sie ein Rechteck wie `B2:C3` und klicken Sie auf **Verbinden**. Trennen Sie Kopf und Inhalt. Die Werte erscheinen zeilenweise von links nach rechts, dann von oben nach unten in einer Zelle.
2. **Trennen** stellt die Positionen bei gleicher Textzeilenzahl wieder her. Sonst bleibt der bearbeitete Inhalt links oben. Ein Rechtsklick auf einen Bereich trennt mehrere Verbindungen. Verbindungen nutzen HTML mit `rowspan` und `colspan`. Nach der letzten Trennung wechselt eine geeignete Tabelle zur Schreibweise mit senkrechten Strichen zurück. Bei Überschneidungen oder mehr als 2.048 nötigen zusätzlichen Leerzellen bleibt das ursprüngliche HTML erhalten.

### Zeilen, Spalten und Tabelle anpassen

- Ziehen Sie eine Kante oder die diagonale Markierung rechts unten. Wählen Sie ganze Zeilen oder Spalten aus, um mehrere zugleich anzupassen. Ein Doppelklick auf eine Kante stellt die automatische Größe wieder her.
- Unter **Größe** wählen Sie 25 %, 50 %, 75 % oder 100 % für die Tabellenbreite, fixieren die aktuellen Spaltenbreiten in Pixeln oder weisen einer Spalte den restlichen Platz zu. Erneutes Umschalten der vollen Breite stellt die vorherige Breite wieder her. Sie können auch Spaltenbreiten angleichen, die höchste markierte Zeile als Maß übernehmen oder genaue Werte eingeben.
- Die Tabellenbreite wird in Prozent, die Spaltenbreite und die Mindestzeilenhöhe werden in Pixeln angegeben. `Tab` wechselt nur das Feld. `Enter` oder **Übernehmen** übernimmt alle Felder zusammen. Einmal `Ctrl+Z` macht die Änderung rückgängig. `Esc`, **Abbrechen** oder ein Klick außerhalb des Formulars verwirft alle unbestätigten Eingaben.

### Zellen ausfüllen oder Reihen fortsetzen

- Während der Texteingabe ist das Ausfüllkästchen ausgeblendet. Markieren Sie die Zelle mit `Esc`. Geben Sie in B2 `Schritt01` und direkt darunter in B3 `Schritt02` ein. Markieren Sie beide Zellen und ziehen Sie das Quadrat rechts unten bis zur leeren Zelle B4. Dort erscheint `Schritt03`. Für eine waagerechte Reihe geben Sie die ersten beiden Werte nebeneinander ein. Eine Warnfarbe markiert die Werte, die überschrieben werden. Prüfen Sie Endwert und zusätzliche Zeilen oder Spalten. Halten Sie zum Wiederholen beim Loslassen `Ctrl`, oder brechen Sie mit `Esc` ab. Ein Doppelklick füllt Lücken entlang der Nachbardaten bis zum nächsten Wert. Ziehen kann vorhandene Werte ersetzen.
- Prüfen Sie unter **Ausfüllen** Quelle, Ziel und die Zahl der Ersetzungen. Bei einer Zeile verwendet **Von oben kopieren** die Zeile direkt darüber. Bei mehreren Zeilen verwendet **Erste Zeile nach unten kopieren** die erste markierte Datenzeile. Spalten funktionieren entsprechend von links nach rechts. Enthält das Ziel gefüllte und leere Zellen, öffnen Sie den Kopierbefehl und wählen Sie **Nur leere Zellen füllen**, um die vorhandenen Werte zu behalten.
- Wenn Sie von einer ganzen Spalte aus nach rechts ausfüllen, bleibt die Kopfzeile erhalten. Leere Quellzellen löschen keine vorhandenen Werte. Bei markiertem Bereich `B2:C3` kopiert `Ctrl+D` sofort B2:C2 nach B3:C3 und `Ctrl+R` kopiert B2:B3 nach C2:C3. Prüfen Sie Ersetzungen vorab unter **Ausfüllen**.
- **Ausfüllen** unterstützt auch Dezimalzahlen und Ziffern voller Breite. Links und Kennungen mit gemischten Zeichenbreiten wiederholen sich unverändert. `Ctrl+Enter` befüllt einen markierten Bereich. Bei gemischten Inhalten werden zunächst nur leere Zellen befüllt. Prüfen Sie die Anzahl vor der Übernahme. Die Kopfzeile bleibt erhalten. Einmal Rückgängig genügt.

### Daten mit einer Tabellenkalkulation austauschen

Fügen Sie ein tabulatorgetrenntes Rechteck von mindestens 2 × 2 Zellen in einen leeren Absatz ein. Die erste Zeile wird zum Kopf. Beim Einfügen in eine Zelle beginnt der Bereich dort links oben und kann Zeilen oder Spalten ergänzen. Kleinere Bereiche wiederholen sich bei exakter Teilbarkeit. Verwenden Sie `Ctrl+C`, `Ctrl+X` und `Ctrl+V` für Bereiche. **Zelle** → **Ganze Tabelle kopieren (Tabstopps)** kopiert die ganze Tabelle in Anzeigereihenfolge mit Markdown. Das Kontextmenü kann nur den sichtbaren Text kopieren.

Trennen Sie Verbindungen vor dem übergreifenden Einfügen mehrerer Zellen oder Ausfüllen. Ein einzelner Wert passt in eine ausgewählte verbundene Zelle. Die Erweiterung ist auf 2.048 Zellen begrenzt, das Einfügen auf 524.288 Zeichen und das Ausfüllen auf 1.048.576 erzeugte Zeichen.

## Dokumente mit Unreal verknüpfen

- Klicken Sie im Inhaltsbrowser mit rechts auf Assets. Wählen Sie unter **MDHarbor** den Eintrag **Zugehöriges Dokument öffnen** und dann Blatt und Zeile, um zum verknüpften Absatz oder zur Zelle zu springen. Das geht auch bei Entwürfen.
- Mit **Link einfügen oder Dokument erstellen** fügen Sie Links ins aktuelle oder ein anderes Blatt ein oder erstellen aus der Auswahl ein Dokument. Vorhandene Links werden wiederverwendet. Bei einem einzelnen unterstützten Asset können Sie mit **Eigenschaft oder Funktion verlinken…** zuerst das Mitglied und dann das Ziel auswählen.
- Ziehen Sie Assets hinein, fügen Sie eine kopierte Referenz ein oder verwenden Sie `Ctrl+Shift+A` oder `/asset`. Mit `/spec` verlinken Sie ein Dokument oder ein Blatt. Wählen Sie Text und drücken Sie `Ctrl+K`, um ihn als Beschriftung zu behalten. Markieren Sie einen Textteil in einer Zelle oder drücken Sie `Esc` für eine ganze einfache Zelle. Öffnen Sie Links beim Lesen per Klick und beim Bearbeiten per `Ctrl+Klick`. **Verwandt** zeigt Referenzen und führt zum Asset im Inhaltsbrowser.
- Verwenden Sie `/reference`, `/class`, `/property` oder `/function`. Wählen Sie einen nativen C++-Typ, Blueprint oder ein Data Asset. Suchen Sie nach Anzeigename, Deklaration oder Kategorie unter sichtbaren oder bearbeitbaren Eigenschaften, freigegebenen Dispatchern und aufrufbaren Funktionen. Beim Öffnen sehen Sie Deklaration und Signatur ohne Funktionsaufruf. **Verweise suchen** findet weitere Blätter und Zeilen. C++-Definitionen benötigen einen eingerichteten Quelltexteditor.
- Geben Sie `/parameter` oder `/pin` ein und wählen Sie Besitzer, Funktion und einen sichtbaren Eingang, Ausgang oder Rückgabewert. In der Mitgliederliste erreichen Sie die Auswahl auch über **Pins** neben der Funktion. `Esc` stellt die Suche wieder her. Über den Parameter gelangen Sie zur Funktion oder zum Besitzer. Die Referenzsuche berücksichtigt genau diesen Pin.
- `[Actor.GetActorLocation()](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)` bleibt in normalem Markdown lesbar. Verbundene Zellen nutzen HTML-Links. Umbenennen erhält eigene Beschriftungen. Codebeispiele und Kommentare werden ignoriert. Gelöschte Assets hinterlassen einen Link. Korrigieren Sie ihn über **Ziel wählen**. Bestehende defekte Links blockieren andere Änderungen nicht. Neue bleiben bis zur Korrektur im Entwurf.

### Unreal-Verweise im Text oder als Karte anzeigen

Beim Lesen zeigt MDHarbor in Absätzen und Tabellen für automatisch erzeugte UE-Bezeichner den verfügbaren Anzeigenamen an. Eigene Beschriftungen bleiben erhalten. Im Bearbeitungsmodus und in der Markdown-Datei stehen die ursprünglichen Bezeichner. Zeigen Sie darauf, um den verfügbaren Anzeigenamen, den Typ oder die Signatur und das Ziel zu sehen. Bei einem alleinstehenden Verweis erscheint zuerst der UE-Anzeigename, danach die eigene Beschriftung. MDHarbor nutzt vorhandene Metadaten, ohne dafür Assets zu laden.

Steht der Verweis in einer eigenen Zeile, hält **Als Linkkarte anzeigen** den Typ und den Pfad sichtbar. Beim Bearbeiten entfernt **In Textlink umwandeln** die Markierung `<!-- mdharbor:card -->` am Zeilenende. Beim Lesen und in der Schnellvorschau gilt die Umschaltung nur für die jeweilige Ansicht. Das Beispiel zeigt die Tags des Actors als Karte.

```md
[Identification tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Speichern, vergleichen und synchronisieren

Entwürfe werden nach etwa einer halben Sekunde Pause, alle fünf Sekunden fortlaufender Eingabe und beim Wechseln oder Schließen gespeichert. **Leseansicht** kehrt mit dem Entwurf zur Leseansicht zurück. **Entwurf verwerfen…** löscht ihn nach Bestätigung. **Speichern** übernimmt nur das aktuelle Blatt, Anhänge und Metadaten und wechselt zur Leseansicht. Speichern Sie Änderungen unter **Dokumentdetails** vor dem Wechsel. Sie sind vom Textentwurf getrennt.

Öffnen Sie **… → Dateiaktualisierung**. In der Leseansicht lädt `F5` die lokale Datei erneut. Beim Bearbeiten prüft die Taste die Datei und bietet bei Änderungen einen Vergleich an. **Auf Updates prüfen** lädt keine Dateien herunter. Der Wechsel in die **Leseansicht** behält den Entwurf. Speichern oder verwerfen Sie ihn, bevor Sie die aktuelle Version abrufen.

Aktivieren Sie in den Einstellungen **Externe Änderungen automatisch neu laden**, um die Leseansicht bei Dateiänderungen zu aktualisieren. Ändert oder löscht ein anderes Fenster den Entwurf, stoppt das automatische Speichern. Öffnen Sie **Vergleichen**. Links steht die gespeicherte Fassung, rechts Ihre Eingabe. Kopieren Sie benötigte Stellen, bevor Sie **Meine Änderungen verwerfen und neu laden** wählen. Bei einer weiteren Änderung vergleichen Sie erneut. **Zurück** erhält die Eingabe.

Bei verbundener Versionsverwaltung prüft MDHarbor jedes geöffnete Blatt auf Änderungen. Wenn Sie schnell zwischen Registerkarten wechseln, wird das zuletzt ausgewählte Blatt geprüft. **Einstellungen → Allgemein und Erweiterungen → Beim Öffnen eines Blatts nach Updates suchen** ist standardmäßig aktiviert.

Ein Pfeil nach unten zeigt Änderungen an, ein Warnsymbol einen Konflikt. Unter **Verwandt → Versionsverwaltung** sehen Sie den Status und können mit **Auf Updates prüfen** erneut prüfen. Git vergleicht mit dem letzten abgerufenen Stand des Upstream-Branches. Führen Sie für neuere Commits zuerst einen Fetch im Git-Client aus. Die automatische Prüfung zeigt keine Benachrichtigung. Prüfen Sie bei ungeklärtem Status manuell, um weitere Informationen zu erhalten.

Perforce prüft Dateien, die in der Client-`View` enthalten und bereits mit dem Arbeitsbereich synchronisiert sind. Verwenden Sie für Pfade mit `*`, `#`, `@`, `%` oder `...` den Perforce-Client zum Prüfen und Synchronisieren.

Beenden Sie bei Perforce und Subversion die Bearbeitung und klären Sie offene Entwürfe, bevor Sie **Aktuelles Blatt abrufen** wählen. Nur die aktuelle Markdown-Datei wird aktualisiert. Bei Git und anderen Anbietern synchronisieren Sie im Client und drücken `F5`. Lesen Sie für das Projekt die [Hinweise zur Versionsverwaltung](SourceControl.md). Teilen Sie unter `MDHarborDocs/` die Dateien `spec.json`, `Sheets/*.md` und die endgültigen Anhänge in `Attachments/`. Behalten Sie `.mdharbor_drafts/` lokal. Löschen kann Entwürfe und temporäre Medien entfernen.

Das Fenster kann den Bearbeitungsverlauf der letzten acht Blätter bei übereinstimmendem Text wiederherstellen. Konflikte, Medienverarbeitung, große Dateien oder das Schließen des Fensters können dies verhindern.

## Tastenkürzel

Die Beispiele verwenden die Windows-Tastenbezeichnungen. Beachten Sie unter macOS die im Editor angezeigten Kombinationen mit `Cmd`. Menüs, Kurzinfos und Anleitung verwenden einheitliche Tastenbezeichnungen. Drücken Sie mit `+` verbundene Tasten gleichzeitig. Schrägstriche trennen Alternativen oder Aktionen in der angegebenen Reihenfolge. Die Aktion richtet sich nach dem aktiven Steuerelement. In Tabellen unterscheiden sich Zellenauswahl und Texteingabe.

| Tasten | Aktion |
| --- | --- |
| `F1` / `Ctrl+,` | Tastenkürzel suchen oder Einstellungen öffnen |
| `Ctrl+P` | Dokument oder Blatt suchen |
| `Ctrl+Shift+P` / `Ctrl+Shift+E` | Eigenständige Vorschau öffnen oder Bearbeitung beginnen |
| `Ctrl+\` | Dokumentbaum ein- oder ausblenden |
| `Ctrl+Shift+O` | Gliederung ein- oder ausblenden |
| `Ctrl+Shift+L` | Fokusmodus wechseln |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Vergrößern, verkleinern oder zurücksetzen |
| `Alt+←` / `Alt+→` | Zurück oder vorwärts |
| `Ctrl+PageUp` / `Ctrl+PageDown` | Vorheriges oder nächstes Blatt |
| `Ctrl+E` | Quelltext umschalten und bei gleichem Text und gleicher Position Auswahl wiederherstellen |
| `Ctrl+Shift+1` / `Ctrl+Shift+2` | Seitenbreite ändern oder geteilte Ansicht mit Quelle und Vorschau umschalten |
| `F5` | Neu laden oder vergleichen |
| `Ctrl+F` / `Ctrl+H` / `Ctrl+Shift+F` | Suchen, ersetzen oder im gesamten Dokument suchen |
| `Enter` / `Shift+Enter` / `Esc` | In der Suche weiter, zurück oder schließen. `F3` und `Shift+F3` wechseln ebenfalls den Treffer |
| `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z` | Rückgängig, wiederholen oder alternative Wiederholung |
| `Ctrl+B` / `Ctrl+I` / `Ctrl+Shift+X` | Fett, kursiv oder durchgestrichen |
| `Ctrl+Shift+B` | Inline-Code ein- oder ausschalten |
| `Ctrl+U` / `Ctrl+Shift+H` | Unterstreichen oder hervorheben |
| `Ctrl+Shift+\` | Zeichenformate der Auswahl im visuellen Editor entfernen |
| `Shift+F10` | Kontextmenü eines Textfelds öffnen |
| `Ctrl+K` / `Ctrl+Shift+K` | Link bearbeiten oder unter Beibehaltung des formatierten Textes entfernen |
| `Ctrl+Shift+C` | Auswahl als Markdown kopieren |
| `Ctrl+↑` / `Ctrl+↓` / `Ctrl+Home` / `Ctrl+End` | Absatzweise oder zum Anfang oder Ende wechseln. `Shift` erweitert die Auswahl |
| `Alt+↑` / `Alt+↓` / `Ctrl+D` | Absatz oder Listeneintrag nach oben oder unten verschieben oder duplizieren |
| `Ctrl+Alt+0` / `Ctrl+Alt+1` / `Ctrl+Alt+2` / `Ctrl+Alt+3` | Fließtext oder Überschriftenebenen 1 bis 3 |
| `Ctrl+Shift+7` / `Ctrl+Shift+8` / `Ctrl+Shift+9` | Nummerierte Liste, Aufzählung oder Aufgaben |
| `Enter` / `Shift+Enter` / `Ctrl+Enter` | Absatz teilen, Zeilenumbruch oder nächsten Absatz einfügen |
| `Shift+↑` / `Shift+↓` / `Alt+↑` / `Alt+↓` | Am Blockgriff die Auswahl erweitern oder verschieben |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+D` / `Ctrl+V` | Ausgewählte Blöcke kopieren, ausschneiden, duplizieren oder durch Markdown ersetzen |
| `Delete` / `Esc` | Ausgewählte Blöcke löschen oder Auswahl aufheben |
| `Tab` / `Shift+Tab` / `Enter` | Im Quelltext einrücken, ausrücken oder Liste oder Zitat fortsetzen. `Enter` bei leerem Eintrag beendet die Liste |
| `Ctrl+G` / `F2` | Zum Bereich springen oder Zelle bearbeiten. `F2` benennt eine Registerkarte um |
| `Ctrl+Space` / `Shift+Space` / `Ctrl+Shift+Space` | Alle betroffenen Spalten, alle betroffenen Zeilen oder die ganze Tabelle auswählen |
| `Ctrl+D` / `Ctrl+R` | Sofort nach unten oder rechts kopieren. Vorherige Prüfung über **Ausfüllen** |
| `Alt+Shift+←` / `Alt+Shift+→` / `Alt+Shift+↑` / `Alt+Shift+↓` | Spalten oder Zeilen verschieben |
| `Ctrl+Shift+J` / `Ctrl+Shift+M` | Rechts eine Spalte einfügen oder einer Zelle Inhalte hinzufügen |
| `Ctrl+Shift+Enter` | Unter der Tabelle einen Absatz einfügen |
| `Ctrl+S` | Aktuelles Blatt speichern und zur Leseansicht zurückkehren |

[Editor erweitern](Extending.md) · [Lokalisierung](Localization.md) · [Tests ausführen](Testing.md)
