# Markdown schreiben und anzeigen

[MDHarbor](../../README.md) · [Bedienung](Guide.md) · [Import mit Unreal MCP](UnrealMcp.md) · [Projekt-Skills](Skills.md)

Diese Referenz beschreibt die Formate des visuellen Editors für extern erstellte Spezifikationen und Anfragen an Assistenten. Andere Markdown-Programme zeigen eigene Blöcke unter Umständen als Quelltext an oder blenden HTML aus.

Ältere Dokumentlinks, Karten, Absatz- und Tabelleneinstellungen, Bildgrößen und verbundene Zellen lassen sich weiterhin öffnen, bearbeiten und speichern. Verwenden Sie für neue Inhalte die folgenden Schreibweisen. Beispiele in Code und Fließtext können unverändert bleiben.

## Dateien und Anhänge

- **Editor** — Öffnen Sie eine lokale `.md`- oder `.markdown`-Datei. UTF-8 funktioniert mit und ohne BOM, UTF-16 benötigt eine BOM. Entfernen Sie eingebettete Nullzeichen. Ab einer Größe von über 8 MiB fragt der Editor nach einer Bestätigung.
- **Windows PowerShell 5.1 oder PowerShell 7 und MCP** — Verwenden Sie UTF-8. Pro Import sind 1.048.576 UTF-16-Codeeinheiten und bis zu 32 Bilder mit insgesamt 4 MiB möglich. Zulässig sind PNG, JPG, JPEG und WebP. Prüfen Sie die Liste der Anhänge und geben Sie beim Import mit Bildern `-IncludeAttachments` an.
- Legen Sie die Dateien direkt im Ordner `Attachments/` neben der Quelldatei ab. Schreiben Sie in Links Schrägstriche, `%20` für Leerzeichen und `%23` für ein wörtliches `#`. Behalten Sie den tatsächlichen Dateinamen bei. Ein Blatt in `Sheets/` verwendet `../Attachments/`. Beim Export wird daraus `Attachments/`. Vermeiden Sie absolute Pfade, Netzwerkfreigaben, symbolische Links und beliebige übergeordnete Ordner.

## Text und Listen

```markdown
# Conveyor
**Input** · *Output* · ~~Legacy~~ · `Rate` · <span style="color:#2277CC">A</span>

1. Feed
    - [x] A
    - [ ] B
2. Transfer[^rate]
    1. Inspect
    2. Move
    3. Verify

> 20 / min

---

[^rate]: 1 × 20
```

- Überschriften beginnen mit einem bis sechs `#` und einem Leerzeichen. Trennen Sie Absätze durch Leerzeilen. Stellen Sie jeder Zitatzeile ein `>` voran. Eine Trennlinie besteht aus mindestens drei gleichen Zeichen der Art `-`, `*` oder `_`.
- Auch `__Text__` für Fettdruck und `_Text_` für Kursivschrift werden erkannt. Setzen Sie die Markierungen direkt an den Text. Ein umgekehrter Schrägstrich maskiert Satzzeichen. Inline-Code steht zwischen einzelnen Backticks. Verweis und Fußnotendefinition haben dieselbe ID.
- Verwenden Sie `-`, `+`, `*` oder bis zu neun Ziffern mit einem Punkt, gefolgt von Leerraum. Nach einem Aufzählungszeichen sind `[ ]`, `[x]` und `[X]` möglich. Rücken Sie aufeinanderfolgende Einträge um zwei oder vier Leerzeichen oder einen Tabulator ein. Im Editor rückt `Tab` ein und `Shift+Tab` aus. Nach Änderungen können sich Nummerierung und Einrückung anpassen.
- Verwenden Sie auf jeder Ebene Ziffern. Im visuellen Editor erscheinen die drei Schritte unter `Transfer` als A., B. und C. Auf tieferen Ebenen wechseln sich Zahlen und Buchstaben ab. Auf Z folgt AA.

## Ausrichtung und Inline-HTML

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

Text ist standardmäßig linksbündig. Setzen Sie `align` oder die CSS-Eigenschaft `text-align` auf `left`, `center` oder `right`. Halten Sie jedes Element `p`, `h1` bis `h6`, `ul` oder `ol` mit Anfangs- und End-Tag auf einer einzigen Zeile. Linksbündigen Text kann der Editor wieder als normales Markdown speichern.

Ausgerichtete Blöcke und HTML-Tabellenzellen unterstützen `br`, `strong`/`b`, `em`/`i`, `del`/`s`/`strike`, `code`, `u`, `mark`, `span`-Elemente für Farbe und Größe, `a href` und `img src`. Nicht unterstützte Attribute und Verschachtelungen können sich beim Bearbeiten ändern. Rohes HTML, Skripte und iframes erscheinen als Quelltext und werden nicht ausgeführt.

### Zeichenformate und Absatzabstände

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- Verwenden Sie `<u>` und `</u>` zum Unterstreichen sowie `<mark>` und `</mark>` zum Hervorheben. Ein `span` kann mit `color` eine Farbe im Format `#RRGGBB`, mit `font-size` einen ganzzahligen Prozentwert von `70%` bis `250%` oder beides angeben. Die Größe bezieht sich auf den jeweiligen Absatz oder die Überschrift. Andere Programme können diese Stile ignorieren.
- Setzen Sie den optionalen Kommentar `mdharbor-text` in die Zeile direkt vor einem Absatz, einer Überschrift, einer Liste, einem Zitat, einem Hinweis oder einem aufklappbaren Abschnitt. Behalten Sie die Leerzeichen und die Reihenfolge der Felder bei. `line` akzeptiert ganze Zahlen von 100 bis 240. Verwenden Sie 150 für einen Zeilenabstand von 1,5 und 0 für die Voreinstellung. `after` fügt 0 bis 48 px unter dem Block hinzu. Bei Listen genügt ein Kommentar vor dem ersten Eintrag.
- Nur Zitate, Hinweise und aufklappbare Abschnitte erlauben am Ende `;align=center` oder `;align=right`. Für linksbündigen Text entfällt dieses Feld. Verwenden Sie bei anderen Textblöcken die HTML-Elemente oben. Sind beide Werte 0 und fehlt das Ausrichtungsfeld, lassen Sie den ganzen Kommentar weg.

## Bilder und Videos

```markdown
![A](Attachments/Line%20A.png "Layout")

![B](Attachments/B.jpg){width=60% align=right}

![A](Attachments/Line%20A.png){width=fill}

![A](Attachments/Line%20A.png){width=auto}

![A](Attachments/Line%20A.png){width=420px align=center}

<img src="Attachments/Line%20A.png" alt="A" width="50%" align="center" />

<img src="Attachments/Line%20A.png" alt="A" width="100%" data-mdharbor-size="fill" />

<img src="Attachments/Line%20A.png" alt="A" data-mdharbor-size="original" />

<img src="Attachments/Line%20A.png" alt="A" width="420" align="center" />

<img src="Attachments/Line%20A.png" alt="Line A&#10;20/min" />
```

Schreiben Sie einen Medienblock auf eine eigene Zeile. Die erste Variante funktioniert in den meisten anderen Programmen. Ein Markdown-Bild im Fließtext erscheint als Beschriftung. Auch eine Tabellenzelle kann ein Bild enthalten. Verwenden Sie `alt` für die Beschreibung und `title` für einen optionalen Titel.

Schreiben Sie `src` auf eine Zeile. In `alt` und `title` steht `&#10;` für einen Zeilenumbruch. Schreiben Sie `&amp;#10;`, um die Zeichenfolge `&#10;` anzuzeigen. Der Editor vereinheitlicht Umbrüche in der Beschreibung zu LF und speichert das Tag auch in Tabellenzellen in einer Zeile.

Bei Bildern passt `width=fill` die Breite an die Seite oder Zelle an. `width=auto` verwendet die Originalgröße. `width=420px` legt die Breite auf 420 Pixel fest. In HTML stehen Zahlen ohne Einheit wie `width="420"` für Pixel (1–16384). Geben Sie für die volle Breite `width="100%"` und `data-mdharbor-size="fill"` zusammen an, damit auch andere Programme die Breite erkennen.

Verwenden Sie für Bilder mit Größenangaben in Tabellenzellen die HTML-Form. Ergänzen Sie bei eigenständigen Markdown-Bildern Pixelwerte um `px`, um sie von Prozentwerten zu unterscheiden.

Geben Sie `%` ausdrücklich an (10–300 %, Standard 100 %). Bei einem eigenständigen Bild passt die Standardvorschau das Original ohne Vergrößerung in 420 × 260 px ein. Bei einer Vorschaubreite von 420 px ergeben 60 % genau 252 px. Kleinere Bilder oder Hochformate können eine schmalere Ausgangsbreite haben. Im Prozentmodus beträgt die Mindestbreite 24 px, bevor das Bild proportional an den verfügbaren Platz angepasst wird. Verwenden Sie für Videos Prozentwerte.

PNG und JPEG erhalten eine Bildvorschau. Bei WebP und GIF bleiben die Links zu den Anhängen erhalten und es erscheint der Dateiname. Für die Vorschau darf jede Bildseite höchstens 16384 px lang sein. Für die Datei und die dekodierten Bilddaten gilt jeweils eine Grenze von 256 MiB. Die oben genannten Grenzen für den MCP-Import gelten zusätzlich.

Die Position bestimmt `align`. Im `style`-Attribut richtet `margin-left:auto` rechts aus, zusammen mit `margin-right:auto` zentriert es das Bild. Nachgestelltes `{width=60% align=right}` hat Vorrang vor den Attributen im Tag. Größen- oder Positionsänderungen können Markdown-Bilder in HTML umwandeln.

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

Der Editor unterstützt außerdem GIF-Bilder sowie MP4-, WebM-, MOV- und M4V-Videos. Die Wiedergabe hängt von den verfügbaren Codecs ab. Verwenden Sie für diese Dateien den Editor. Eine externe URL erzeugt keinen lokalen Anhang.

## Tabellen

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

Kopf- und Trennzeile müssen gleich viele Spalten haben. `:---` richtet links aus, `:---:` zentriert und `---:` richtet rechts aus. Verwenden Sie `\|` für einen senkrechten Strich und `<br>` für einen Umbruch in einer Zelle. Lassen Sie nach der Tabelle eine Zeile frei.

Der optionale Kommentar `mdharbor-table` steht direkt über der Tabelle. `width` reicht von 20 bis 100 Prozent. `fill=2` weist der zweiten Spalte die übrige Breite zu. In Editoreinheiten gilt für `columns` der Bereich 56–1200 und für `heights` 20–800. Null steht für automatische Größe. `cell-align` akzeptiert durch Kommas getrennte Angaben wie `A2:center,B3:right`. `first-row-header` und `first-column-header` akzeptieren `true` oder `false`.

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

Verbundene Zellen werden mit `rowspan` und `colspan` in HTML gespeichert. Vermeiden Sie Überschneidungen und lassen Sie überdeckte Zellen weg. Beim Aufheben des letzten Verbunds kann der Editor das ursprüngliche Markdown-Tabellenformat wiederherstellen. Ungültige, überlappende oder extrem dünn besetzte Tabellen können als Quelltext erscheinen. Bewahren Sie automatisch erzeugte Layoutkommentare bei externer Bearbeitung auf.

## Links und Unreal-Verweise

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

Ein Pin verwendet `#function/Name/parameter/Pin`. Kodieren Sie beide Reflexionsnamen getrennt mit Prozentkodierung. Die Beschriftung bleibt in gewöhnlichem Markdown lesbar. Der Link enthält nur Metadaten. Ausgeblendete und interne Pins sind ausgeschlossen.

Schreiben Sie jeden Link in eine Zeile. Setzen Sie Ziele mit Leerzeichen oder runden Klammern in spitze Klammern, etwa `[Übersicht](<mdharbor-spec:Design (v2)>)`. Eine alleinstehende HTTP- oder HTTPS-Adresse erscheint als Textlink. Der Quelltext bleibt erhalten. Ersetzen Sie die Beispielpfade durch echte Dokument-, Blatt- und Asset-IDs. Verwenden Sie für sichtbare Eigenschaften und aufrufbare Funktionen die Auswahl im Editor oder `ResolveReference` über MCP. Behalten Sie das zurückgegebene Ziel mit Prozentkodierung bei. Andere Programme können die Beschriftungen auch ohne Unterstützung für Unreal-Links anzeigen.

Setzen Sie einen Link zu einer Webseite, einem Dokument, einem Blatt oder einem Unreal-Objekt auf eine eigene Zeile und hängen Sie `<!-- mdharbor:card -->` an, um eine Karte zu zeigen. Ohne Markierung erscheinen Kettensymbol und Beschriftung wie im Fließtext. Der Text in eckigen Klammern ist die Beschriftung, der optionale Markdown-Titel die Beschreibung. Lassen Sie die Markierung in Sätzen und Tabellenzellen weg. Für die Karte wird keine externe Webseite abgerufen.

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Hinweise und aufklappbare Abschnitte

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

Verwenden Sie `:::note` mit `info`, `warn` oder `alert` und beenden Sie den Hinweis mit `:::` auf einer eigenen Zeile. Lassen Sie `open` weg, um den Abschnitt standardmäßig einzuklappen. Die Zusammenfassung steht vor dem Inhalt.

## Code und Diagramme

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

Beginnen Sie mit mindestens drei Backticks oder Tilden nach maximal drei Leerzeichen. Schließen Sie den Block auf einer eigenen Zeile mit mindestens derselben Anzahl desselben Zeichens. Der optionale Dateiname folgt nach einem Doppelpunkt auf die Sprache. Die integrierte Syntaxhervorhebung unterstützt diese Kennungen.

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

Bei installierter und aktivierter Vorschau stellen `mermaid` und `mmd` Diagramme dar. Ohne Vorschau bleibt der Code bearbeitbar. [Erweiterungen](Extending.md) können weitere Darstellungen anbieten sowie Import und Export anpassen.

## Speichern und erneut importieren

Unberührter Quelltext bleibt nach Möglichkeit erhalten. Bei bearbeiteten Blöcken können sich Markierungen, Leerraum und HTML ändern. Prüfen Sie bei Bedarf die Quelltextansicht. Der Export fasst die veröffentlichten Blätter mit Dokumentinformationen und Blattüberschriften in einer Datei zusammen und kopiert verknüpfte Anhänge. Private Entwürfe bleiben außen vor. Beim erneuten Import entsteht ein Blatt ohne die ursprüngliche Aufteilung.
