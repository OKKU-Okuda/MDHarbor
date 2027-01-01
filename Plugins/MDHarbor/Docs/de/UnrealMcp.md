# MDHarbor mit Unreal MCP verwenden

Öffnen Sie das gewünschte Projekt im Unreal Editor 5.9. Aktivieren Sie MDHarbor, den integrierten Unreal MCP-Server und dessen Toolset-Registrierung. Verwenden Sie einen Development-Editor-Build. Lassen Sie den Server nur auf der Loopback-Adresse lauschen. Die Beispiele setzen Windows PowerShell 5.1 oder PowerShell 7 voraus und werden im Projektstamm ausgeführt. Lesen Sie vor dem Verfassen neuer Inhalte die [Markdown-Referenz](Markdown.md).

> Die Entwicklungsskripte liegen im Stammverzeichnis des MDHarbor-Repositorys. Führen Sie die Beispiele im vollständigen Checkout unter `MDHarborSample.uproject` (./) aus. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Externe Markdown-Datei prüfen und importieren

Beginnen Sie mit einer einzelnen UTF-8-Datei mit der Endung `.md` oder `.markdown`. Eine UTF-8-Bytereihenfolgemarkierung ist zulässig. Legen Sie lokale PNG-, JPEG- oder WebP-Bilder im Ordner `Attachments` neben der Datei ab. Für `Factory floor.png` können Sie `![Factory floor](Attachments/Factory%20floor.png)` verwenden, für `Café #1.png` den Verweis `![Map](Attachments/Caf%C3%A9%20%231.png)`. Behalten Sie den echten Dateinamen auf dem Datenträger bei. Beim Export bleibt die Schreibweise des Links erhalten. Dateien ohne Verweis im Text bleiben unberührt.

```powershell
$plugin = (Resolve-Path -LiteralPath './Plugins/MDHarbor').Path
$import = Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
$projects = @(Get-ChildItem -LiteralPath . -File -Filter '*.uproject')
if ($projects.Count -ne 1) { throw 'Choose the intended Unreal project first.' }
$options = @{
    Path = './Incoming/Building.md'
    Folder = 'Systems'
    ExpectedProject = $projects[0].BaseName
    ExpectedProcessId = 0
}
$plan = & $import @options
$plan | Select-Object project, scope, operation, documentId, sheetId, ownerCount
$plan.attachments | ForEach-Object { Write-Output $_ }
```

Ersetzen Sie Datei und Ordner durch Ihre eigenen Angaben. Lassen Sie `Folder` für das Stammverzeichnis der Bibliothek weg. Mit `Title` überschreiben Sie den Namen, der aus dem Dateinamen ohne Endung abgeleitet wird. Bei mehreren laufenden Editoren übergeben Sie die gewünschte Prozess-ID als `ExpectedProcessId`. Die Vorschau legt weder ein Dokument noch temporäre Medien an. Bei Namenskonflikten wird eine neue ID gebildet, die den Ordner einschließt.

Prüfen Sie das Ziel und jeden Bildnamen. Führen Sie den nächsten Befehl für den geprüften Import **einmal** aus. Lassen Sie `-IncludeAttachments` für reine Textquellen weg. Mit `-Open` wechseln Sie in der Projektsitzung direkt nach der Veröffentlichung zum Dokument.

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

Der Client überträgt JSON-Text und nur die ausdrücklich genehmigten Bilddaten. Der Server akzeptiert hierfür keine beliebigen Systempfade. Die Quelldatei bleibt an ihrem Ort. Prüfen Sie nach einer Zeitüberschreitung zuerst die bestätigte ID mit `GetDocument`. Auch bei einem erfolgreichen Import kann `opened = false` gemeldet werden, wenn der Editor das Dokument nicht wechseln kann.

### Einem bestehenden Dokument ein Blatt hinzufügen

Wählen Sie mit `ListDocuments` die ID eines veröffentlichten Dokuments. Verwenden Sie `AppendTo` anstelle von `Folder`. Das Beispiel fügt dem gerade angelegten Dokument ein reines Textblatt hinzu.

```powershell
$more = @{
    Path = './Incoming/Notes.md'
    AppendTo = $result.documentId
    Title = 'Implementation notes'
    ExpectedProject = $options.ExpectedProject
    ExpectedProcessId = $options.ExpectedProcessId
}
$proposal = & $import @more
$proposal | Select-Object project, scope, documentId, sheetId
$proposal.attachments | ForEach-Object { Write-Output $_ }
```

Prüfen Sie den vorgeschlagenen Blattnamen und die Liste der Anhänge. Wenden Sie denselben Plan einmal an. Bei Bildverweisen im neuen Blatt ergänzen Sie im nächsten Befehl `-IncludeAttachments`.

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

Die bestehenden Blätter behalten IDs, Reihenfolge und Inhalte. Eine laufende Bearbeitung, ein Entwurf, ein gleichnamiger Anhang oder ein extern geändertes Manifest verhindern das Hinzufügen. Benennen Sie kollidierende neue Medien um und passen Sie die Verweise in der Quelle an. Nach Änderungen am geprüften Markdown oder an der Liste der Bildnamen ist eine neue Vorschau erforderlich. Die Vorschau prüft nur die Namen der verknüpften Bilder. Die Bilddaten werden erst beim Anwenden gelesen.

### Grenzen

- Der Text darf höchstens 1.048.576 UTF-16-Codeeinheiten umfassen. Vor der Base64-Kodierung sind maximal 32 Bilder mit insgesamt 4 MiB erlaubt. Verwenden Sie für größere Medien oder Videos die Dateiauswahl des Editors.
- Lokale Dateien stehen unter ihrem tatsächlichen Namen in `Attachments/`. Der Client verarbeitet eine einfache UTF-8-Prozentkodierung in Markdown. Lassen Sie `+` unverändert und vermeiden Sie kodierte Prozentzeichen, Pfadtrenner und Steuerzeichen. Folgen Sie keinen symbolischen Links und verwenden Sie weder Laufwerkspfade noch übergeordnete Verzeichnisse oder Netzwerkfreigaben. Markdown-Links auf HTTP- oder HTTPS-Ziele bleiben Links.
- Beispielverweise in Codeblöcken, Inlinecode und Kommentaren erzeugen keine Abhängigkeiten. Beim Import werden aktive Medienpfade an den Ablageort des Blatts angepasst, beim Export an eine Markdown-Datei neben dem Anhangsordner.

## Verbindung herstellen und Ergebnis prüfen

```powershell
Import-Module (Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1')
$client = Connect-MDHarbor -ExpectedProcessId $options.ExpectedProcessId
$library = @{ Client = $client; Toolset = 'Library' }
$references = @{ Client = $client; Toolset = 'References' }
$document = @{ session = 'project'; documentId = $result.documentId }
$page = $document + @{ sheetId = $result.sheetId; offset = 0 }
$body = [Text.StringBuilder]::new()
do {
    $read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $page
    if (-not $read.ok) { throw $read.error }
    $null = $body.Append($read.markdown)
    $page.offset = $read.nextOffset
} while ($page.offset -ge 0)
$check = $document + @{ offset = 0 }
do {
    $issues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $check
    if (-not $issues.ok) { throw $issues.error }
    $issues.items | Select-Object sheetId, line, label, reason
    $check.offset = $issues.nextOffset
} while ($check.offset -ge 0)
```

Bei paginierten Listen ist `offset` der nullbasierte Trefferindex. `limit` liegt zwischen 1 und 100. Für Text zählen Position und Länge in UTF-16-Codeeinheiten. Übernehmen Sie `nextOffset` unverändert, bis der Wert `-1` erreicht ist. Eine Seite kann früher enden, damit beide Teile eines Surrogatpaars zusammenbleiben. Zeilennummern beginnen bei eins.

### Verfügbare Schrägstrichbefehle finden

Fragen Sie mit `Library.ListEditorCommands` die aktiven Befehle für den gewählten Bearbeitungsbereich ab. Jeder Eintrag in `items[]` enthält `command`, `aliases`, `label`, `description` und `owner`. Der Anbieter ist `MDHarbor` oder die ID einer Erweiterung. Die Abfrage ruft keine Fabrikfunktion zur Blockerzeugung auf.

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## Native Typen, Blueprint-Mitglieder und Data Assets verknüpfen

```powershell
$selection = @{ query = '/Script/Engine.Actor'; bNative = $true; bAssets = $false; limit = 1 }
$owners = Invoke-MDHarborTool @references -Name FindOwners -Arguments $selection
if (-not $owners.ok -or -not $owners.items.Count) { throw 'No matching owner.' }
$filter = @{ owner = $owners.items[0].owner; kind = 'property'; query = ''; limit = 10 }
$fields = Invoke-MDHarborTool @references -Name ListMembers -Arguments $filter
if (-not $fields.ok -or -not $fields.items.Count) { throw 'No exposed property.' }
$target = @{ target = $fields.items[0].target }
$link = Invoke-MDHarborTool @references -Name ResolveReference -Arguments $target
if (-not $link.ok) { throw $link.error }
$link | Select-Object markdown, target, kind, declaredBy, signature
$hits = Invoke-MDHarborTool @references -Name FindBacklinks -Arguments ($document + $target)
if (-not $hits.ok) { throw $hits.error }
$hits | Select-Object total, items

$pinFilter = @{ owner = 'ueasset:/Script/Engine.Actor#function/K2_GetActorLocation'; kind = 'parameter'; query = '' }
$pins = Invoke-MDHarborTool @references -Name ListMembers -Arguments $pinFilter
if (-not $pins.ok) { throw $pins.error }
$pins.items | Select-Object parameter, direction, functionTarget, markdown
```

Fügen Sie das zurückgegebene `markdown` in Fließtext oder eine Tabellenzelle ein. Native Typen verwenden `/Script/Module.Class`, Blueprints und Data Assets Objektpfade wie `/Game/Example/BP_Bench.BP_Bench`. Das Fragment kennzeichnet `#property/Name` oder `#function/Name`. Reservierte Zeichen in Namen werden prozentkodiert. Der sichtbare Text lässt sich unabhängig davon übersetzen oder ändern.

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

Ein freigegebener Event Dispatcher ist eine Eigenschaft mit gesetztem `event`. Native Schnittstellenfunktionen sind über die implementierende Klasse verfügbar. Der Link behält die gewählte Klasse als `owner` und vermerkt die Schnittstelle unter `declaredBy`, sofern die Funktion nicht bereits in einer Klasse deklariert ist. `editable` berücksichtigt die ausgewählte Klasse oder Instanz. Verwenden Sie den öffentlichen Namen einschließlich Satzzeichen als Beschriftung. Eine Blueprint-Funktion namens `Is Ready?` hat das Fragment `#function/Is%20Ready%3F`. Übernehmen Sie Fragmente aus der Ausgabe.

Der Pfad der Werkbank ist ein Beispiel. Verwenden Sie die vom Editor gelieferten Reflection-Namen. Markdown-Programme zeigen die Beschriftung auch an, wenn sie `ueasset:`-Ziele nicht öffnen können. Die Werkzeuge prüfen ausschließlich Metadaten. Sie führen keine Blueprint-Logik aus, rufen keine Funktionen auf und legen keine Instanzwerte offen.

## Toolsets

Ein ausgelasteter Editor kann in UE 5.9 eine Anfrage ausdrücklich **vor** der Ausführung ablehnen. Der Client wartet pro Vorgang bis zu 45 Sekunden und wiederholt `list_toolsets` und `call_tool` nur bei genau dieser Antwort. Geben Sie `-SlowTaskTimeoutSeconds 0` an `Connect-MDHarborProject` oder `Connect-MDHarbor` weiter, um sofort abzubrechen. `$client.SlowTaskWaits` zeigt die Zahl der Wartephasen. Bei Zeitüberschreitungen, verlorenen Antworten und Werkzeugfehlern erfolgt keine automatische Wiederholung. Prüfen Sie vor einem erneuten Schreibversuch das Zieldokument und seine aktuelle Revision.

Der [lokale PowerShell-Client](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1) eröffnet eine Sitzung unter `http://127.0.0.1:18590/mcp`, prüft die Serveridentität, ruft `tools/list` und `list_toolsets` auf und führt Befehle über `call_tool` aus. Beachten Sie die MCP-Zugriffseinstellungen im Editor. Die Kurznamen des Clients bezeichnen die folgenden registrierten Toolsets.

| Kurzname | Registrierter Name | Aufgabe |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Markdown lesen, prüfen, exportieren und veröffentlichen |
| References | `MDHarborMcp.MDHarborReferenceToolset` | Metadaten prüfen und Verknüpfungen in beide Richtungen verfolgen |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | Überschriften, Aufgaben, Tabellen, Diagramme und Unreal-Links innerhalb einer Quelle finden |
| Verification | `MDHarborMcp.MDHarborToolset` | Den echten Editor in einem temporären Arbeitsbereich testen |

Ein direkter MCP-Client kann diese Parameter nach der Initialisierung an `tools/call` senden.

```json
{
  "name": "call_tool",
  "arguments": {
    "toolset_name": "MDHarborMcp.MDHarborLibraryToolset",
    "tool_name": "DescribeLibrary",
    "arguments": { "session": "project" }
  }
}
```

Prüfen Sie Protokollfehler und `isError`, lesen Sie den Textinhalt der Antwort ein und dekodieren Sie anschließend die JSON-Zeichenfolge in `returnValue`. Der PowerShell-Client verarbeitet beide Ebenen. Prüfen Sie `ok` und `error`, bevor Sie die zurückgegebenen Daten verwenden.

### Library

Alle Bibliotheksaufrufe erfordern eine ausdrückliche `session`. Verwenden Sie für die Bibliothek des Editors den Wert `project`, für temporäre Dokumente das Token der aktuellen Prüfsitzung. Unbekannte oder abgelaufene Tokens werden abgelehnt.

| Werkzeug | Wichtigste Argumente und Verhalten |
| --- | --- |
| `DescribeLibrary` | Prüfen Sie Projekt, Geltungsbereich sowie Text- und Mediengrenzen vor der Übermittlung. Jeder Eintrag in `extensions[]` liefert `id`, `enabled`, `registered` und `languages`. Die Betriebsbereitschaft des Browsers wird separat geprüft. |
| `ListEditorCommands` | Setzen Sie `surface` auf `document`, `inline` oder `cell`. Lassen Sie `query` leer oder suchen Sie nach einem Namen, `/alias`, einer übersetzten Beschriftung oder einem Stichwort. Verwenden Sie `offset` und `limit` wie bei `ListDocuments`. |
| `ListDocuments` | Senden Sie `query` oder eine leere Zeichenfolge. Liefert Metadaten und IDs veröffentlichter Dokumente. |
| `GetDocument` | Senden Sie `documentId` für sortierte Blatt-IDs, Anhänge und Hinweise auf Entwürfe. |
| `ReadSheet` | Senden Sie `documentId`, `sheetId` und optional die Seiteneinteilung für Text. Das vollständige Ergebnis enthält eine Revision. |
| `SearchText` | Senden Sie `query` und `documentId`. Eine leere ID durchsucht alle veröffentlichten Blätter. Die Quelltextsuche erfasst Codebeispiele. |
| `ValidateLinks` | Senden Sie `documentId`. Prüfen Sie fehlerhafte Verweisziele nach Blatt, Beschriftung, Zeile und Ursache. |
| `ExportMarkdown` | Senden Sie `documentId`. Liefert zusammengeführtes Markdown und Anhangsnamen nach den Export-Hooks, ohne Dateien zu schreiben. |
| `ImportMarkdown` | Senden Sie `submission` mit `title`, `folder` und `markdown`. Prüfen Sie zuerst die Vorschau. Verwenden Sie zum Anwenden die zurückgegebene `documentId` als `expectedId`, die zurückgegebene `revision`, `bApply: true` sowie ggf. `media`-Einträge mit unverändertem `name` und Base64-Daten in `data`. |
| `ImportSheet` | Senden Sie `documentId` mit der gleichen `submission`-Struktur ohne `folder`. Verwenden Sie zum Anwenden die zurückgegebene `sheetId` als `expectedId` und die geprüfte `revision`. |
| `PatchSheet` | Senden Sie `documentId`, `sheetId`, `revision`, den nicht leeren exakten Suchtext `before` und den Ersatztext `after`. Prüfen Sie `line`, `offset`, `changed` und die Längen. Wiederholen Sie den Aufruf mit `bApply: true` zum Speichern. |
| `PatchRanges` | Senden Sie `documentId`, `sheetId` und einen `patch` mit `revision` und 1–32 Änderungen in aufsteigender Reihenfolge im Quelltext. Prüfen Sie die Vorschau und ergänzen Sie denselben Patch um `previewId` und `bApply: true`, um ihn einmal zu veröffentlichen. |
| `UpdateSheet` | Senden Sie `documentId`, `sheetId`, das vollständige neue `markdown` und `revision`. Prüfen Sie die Vorschau und senden Sie den Aufruf mit `bApply: true` erneut. |
| `OpenDocument`, `OpenSheet` | Navigieren Sie in der Projektoberfläche mit der Dokument-ID und optionaler Blattauswahl. Eine laufende Bearbeitung kann den Wechsel verhindern. |

Verwenden Sie `PatchSheet` für kleine Korrekturen oder um eine einzelne Wendung durch `ResolveReference.markdown` zu ersetzen. Groß- und Kleinschreibung, Leerraum und Zeilenenden müssen genau übereinstimmen. Geben Sie genug Kontext für genau einen Treffer an, auch wenn der Suchtext in einem Codeblock vorkommt. Kein Treffer, mehrere oder überlappende Treffer führen zum Abbruch. Ein leeres `after` entfernt nur den gefundenen Text.

Lesen Sie vor jeder Änderung das vollständige Blatt in **einem** Aufruf. Die Standardgrenze beträgt 65.536. Erhöhen Sie sie bei Bedarf bis zum gemeldeten Höchstwert. Erhalten Sie unveränderte Texte, Zeilenenden und Linkbeschriftungen. Eine veraltete Revision, eine laufende Bearbeitung, ein lokaler Entwurf oder ein neuer ungültiger Verweis verhindern die Veröffentlichung. Lesen Sie ein geändertes Dokument erneut und vergleichen Sie es vor dem Fortfahren. Überschreiben Sie fremde Änderungen niemals mit einer veralteten Fassung.

### References

| Werkzeug | Wichtigste Argumente und Verhalten |
| --- | --- |
| `FindOwners` | Senden Sie `query` mit optionalen `bNative` und `bAssets`. Grenzen Sie eine abgeschnittene Suche ein. |
| `ListMembers` | Senden Sie `owner`, `query` und `kind` mit `all`, `property` oder `function`. Setzen Sie `bIncludeInherited` auf false, um nur direkt deklarierte Mitglieder anzuzeigen. Bei `kind = 'parameter'` geben Sie das vollständige Linkziel der Funktion als `owner` an. Die Ergebnisse enthalten `parameter`, `functionTarget` und `direction` (`input`, `output` oder `return`). |
| `ResolveReference` | Senden Sie `target` als Objektpfad oder `ueasset:`-Ziel. Liefert einen kanonischen Link und freigegebene Metadaten. |
| `InspectMarkdown` | Senden Sie `markdown`, um Positionen im Quelltext ohne Veröffentlichung zu prüfen. Ergänzen Sie `bResolve` für Metadaten. |
| `ListReferences` | Senden Sie `session` und `documentId` für ausgehende Verweise. Ergänzen Sie `bResolve` für Details auf der aktuellen Seite. |
| `FindBacklinks` | Senden Sie `session`, `target` und `documentId`. Eine leere ID durchsucht die Bibliothek. Ein Besitzer schließt seine Mitglieder ein. Ein einzelnes Mitglied beschränkt die Suche auf genau dieses Ziel. |

Prüfen Sie die unveränderte Quelle vor dem Bearbeiten mit `InspectMarkdown`. Jede Zeile liefert `syntax`, `owner`, `kind`, optional `member` und eine lesbare `caption`, auch wenn `bResolve` false ist. Alle Bereiche verwenden nullbasierte UTF-16-Positionen mit exklusivem Ende. `start…end` umfasst den gesamten Verweis, `labelStart…labelEnd` die ursprüngliche Beschriftung und `targetStart…targetEnd` das Ziel einschließlich `ueasset:`. Der letzte Bereich schließt umgebende spitze Klammern, Anführungszeichen und Titel aus. Lesen Sie die ursprüngliche Teilzeichenfolge vor dem Ersetzen. Normalisierte Ziele können von der ursprünglichen Schreibweise abweichen. Verwenden Sie nur Positionen aus derselben Quellrevision.

`ListReferences` und `FindBacklinks` fassen gleiche Ziele in derselben Zeile zusammen. Zeile null kennzeichnet eine manuelle Zuordnung zum Dokument. Private Entwürfe werden nur bei ausdrücklich aktiviertem `bIncludeDrafts` einbezogen.

### Structure

Prüfen Sie mit `source = @{ session = 'text'; markdown = $body }` eine Zeichenfolge, ohne Bibliotheksdateien zu lesen. Verwenden Sie für ein veröffentlichtes Blatt `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }` oder ersetzen Sie den Sitzungswert durch ein gültiges Prüftoken. Inline-Text und Blatt-IDs dürfen nicht kombiniert werden. Die Werkzeuge lassen das geöffnete Dokument, private Entwürfe und die Asset Registry unverändert.

Jedes Ergebnis enthält einen Fingerabdruck des Textes als `sourceId`. Ergänzen Sie damit die nächste `source`, um veraltete Block-IDs und Positionen abzulehnen. Eine neue Gliederung ohne Fingerabdruck beginnt eine neue Prüfung. Nur ein vollständiger Aufruf von `Library.ReadSheet` liefert eine Revision zum Bearbeiten.

| Werkzeug | Wichtigste Argumente und Verhalten |
| --- | --- |
| `Outline` | Senden Sie `source` und `filter` mit `all`, `headings`, `lists`, `tables` oder `diagrams`. Jede Zeile bewahrt den ursprünglichen `block`, die bei eins beginnende `line`, den absoluten `start` und das exklusive `end`. `parentHeading` ist die nächste übergeordnete Überschrift oder `-1`. |
| `ReadSection` | Senden Sie `source` und `block`. Eine Überschrift umfasst Unterabschnitte und den Leerraum bis zur nächsten gleich- oder höherrangigen Überschrift. Mit `bBlockOnly` erhalten Sie nur Markierung und Titel. Andere Blöcke liefern das exakte Markdown. `offset` und `nextOffset` beziehen sich auf den zurückgegebenen `start`. |
| `ReadTableRange` | Senden Sie `source`, den Tabellen-`block` und eine `address` wie `B3`, `A1:C4` oder `A:B`. Prüfen Sie bis zu 100 Koordinaten in Quellreihenfolge. Das Array `cells` enthält den Ursprung jeder verbundenen Zelle einmal, selbst wenn nur eine überdeckte Zelle abgefragt wurde. |
| `ListTasks` | Senden Sie `source` und optional `bOpenOnly`. Das Ergebnis enthält Index, Verschachtelungstiefe, Kontrollkästchenstatus und Text des Listeneintrags. Bei wörtlichen Markdown-Markierungen gibt es zusätzlich `checkOffset` und das genaue Zeichen `checkText` zwischen den Klammern. |
| `ListSectionReferences` | Senden Sie `source` und optional einen `block`. Standardmäßig durchsucht `-1` das gesamte Blatt. Das Ergebnis umfasst Besitzer und Mitglied, Quellbereiche, Block, übergeordnete Überschrift und bei Tabellenlinks die Zelladresse `address`. Jeder Treffer steht für sich. Übergeben Sie ein zurückgegebenes Ziel für Editor-Metadaten an `References.ResolveReference`. |

Der Filter `diagrams` erkennt die Codezäune `mermaid` und `mmd` mit dem Sprachparser des Editors. `previewAllowed` prüft die Länge der Quelle und die Konfigurationsvorgaben. Ein positives Ergebnis bestätigt weder die Diagrammsyntax noch die Installation des Renderers.

`ReadTableRange` gibt dekodierten `text` zurück. Escape-Sequenzen und HTML können von der unverarbeiteten Zeichenfolge zwischen `start` und `end` abweichen. Lesen Sie vor einer Änderung die ursprüngliche Teilzeichenfolge. Ein fehlender Bereich bedeutet, dass der Editor keine physische Quellzelle bestimmen konnte, etwa bei einer verkürzten Markdown-Zeile.

Jeder Aufruf verarbeitet bis zu 65.536 UTF-16-Einheiten und 4.096 physische Zeilen. Für zusammenhängende Zeilen mit senkrechten Strichen darf die Zeilenzahl multipliziert mit der höchsten Anzahl solcher Striche pro Zeile plus eins höchstens 32.768 Zellen ergeben. Strukturabfragen veröffentlichter Dokumente und `PatchRanges` akzeptieren bis zu 128 Blätter und ein Manifest von maximal 512 KiB. Zur Prüfung wird nur der gewählte Markdown-Inhalt angefordert. Bei größeren Quellen lesen Sie mit `Library.ReadSheet` und prüfen einen vollständigen, eigenständigen Auszug im Modus `text`. Positionen beziehen sich auf diesen Auszug.

#### Eine per Reflection verfügbare Eigenschaft in einer Tabelle suchen

Dieses Beispiel beginnt mit einem Inline-Dokument. Es öffnet kein Editorfenster und lädt keinen Typ über Reflection.

```powershell
$structure = @{ Client = $client; Toolset = 'Structure' }
$example = @(
    '# Assembly', '', '- [ ] Confirm the overlap event', '',
    '| Step | Event |', '| --- | --- |',
    '| Enter | [Overlap](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap) |'
) -join [Environment]::NewLine
$source = @{ session = 'text'; markdown = $example }
$outline = Invoke-MDHarborTool @structure -Name Outline -Arguments @{ source = $source; filter = 'headings' }
if (-not $outline.ok -or -not $outline.items.Count) { throw 'The example needs a heading.' }
$source.sourceId = $outline.sourceId
$query = @{ source = $source; block = $outline.items[0].block }
$links = Invoke-MDHarborTool @structure -Name ListSectionReferences -Arguments $query
if (-not $links.ok -or -not $links.items.Count) { throw 'No Unreal link in the selected section.' }
$hit = $links.items[0]
$hit | Select-Object line, block, address, owner, kind, member
$cell = @{ source = $source; block = $hit.block; address = $hit.address }
$grid = Invoke-MDHarborTool @structure -Name ReadTableRange -Arguments $cell
if (-not $grid.ok) { throw $grid.error }
$grid.cells | Select-Object address, range, text, start, end
```

#### Änderungen an mehreren Quellpositionen prüfen

Verwenden Sie `PatchRanges`, wenn zwei Aufgaben oder Beschriftungen denselben Wortlaut haben. Jeder `offset` bezieht sich auf die ursprüngliche Quelle. Geben Sie einen nicht leeren, in der Groß- und Kleinschreibung passenden Wert für `before` sowie einen nicht leeren Wert für `after` oder ausdrücklich `bDelete: true` an. Bereiche dürfen aneinandergrenzen, sich aber weder überlappen noch ein CRLF-Paar oder Unicode-Zeichen trennen. Das Beispiel zeigt eine Vorschau für die ersten zwei offenen Markdown-Kontrollkästchen auf einem mit den obigen Bibliotheksaufrufen ausgewählten Blatt.

```powershell
$sheet = $document + @{ sheetId = $result.sheetId }
$read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
if (-not $read.ok -or -not $read.complete) { throw 'Review a complete sheet first.' }
$tasks = Invoke-MDHarborTool @structure -Name ListTasks -Arguments @{
    source = @{ session = 'text'; markdown = $read.markdown }
    bOpenOnly = $true
    limit = 2
}
if (-not $tasks.ok -or $tasks.items.Count -ne 2) { throw 'Choose a sheet with two open tasks.' }
$edits = @(foreach ($task in $tasks.items) {
    if (-not $task.PSObject.Properties['checkOffset']) { throw 'No literal checkbox marker.' }
    @{ offset = $task.checkOffset; before = $task.checkText; after = 'x' }
})
$patch = @{ revision = $read.revision; edits = $edits }
$plan = Invoke-MDHarborTool @library -Name PatchRanges -Arguments ($sheet + @{ patch = $patch })
if (-not $plan.ok) { throw $plan.error }
$tasks.items | Select-Object line, text
$plan.edits | Select-Object line, offset, afterOffset, changed
```

Prüfen Sie die gewählten Aufgaben und die vorgeschlagenen Positionen. Ergänzen Sie zur Anwendung `$patch.previewId = $plan.previewId` und `$patch.bApply = $true` und rufen Sie `PatchRanges` einmal mit denselben Argumenten auf. Änderungen an der Reihenfolge oder am Inhalt der Bearbeitungen, am Editorprozess, am Geltungsbereich oder an der Revision machen den Plan ungültig. Ein fehlerhafter Anker verwirft die gesamte Anfrage. Lesen Sie das veröffentlichte Blatt vor jeder weiteren Änderung erneut.

## Prüfung ohne Eingaben auf dem Desktop

Der [Prüfablauf](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importiert zwei japanische Blätter, ändert ausgewählten Text mit Prüftokens und kontrolliert das exportierte Markdown in einer temporären Bibliothek. Die [Prüfanleitung](Testing.md) beschreibt diesen Ablauf und die Offline-Prüfungen der Befehlsweiterleitung.

Verwenden Sie `RunScenario` für einen eigenständigen Durchlauf. Es legt eine verborgene Testumgebung an, führt 1–64 Aktionen aus und gibt den Arbeitsbereich bei Erfolg oder Fehler frei. Eine fehlgeschlagene Zusicherung gibt `failedAt` zurück und beendet den Durchlauf. Eine bestehende Sitzung kann nicht übernommen werden.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'blank'; actions = @(
    @{ op = 'type'; text = 'Ready to review' },
    @{ op = 'save' },
    @{ op = 'expect'; target = 'editing'; text = 'false' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs, peakMs
```

Die [Strukturprüfungen](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1) testen diese Beispiele mit Inline-Dokumenten und einer temporären Bibliothek. Führen Sie sie getrennt von sitzungsbasierten Prüfungen aus.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` listet verfügbare Testumgebungen, Aktionen und Parameter auf. `BeginSession` startet einen isolierten Editor. `Perform` führt 1–64 Aktionen nacheinander aus und stoppt beim ersten Fehler. `Inspect` liefert den aktuellen Zustand. `EndSession` gibt den Arbeitsbereich frei. Es kann jeweils nur eine Sitzung aktiv sein. Verwenden Sie das erhaltene Token bei jedem Bibliotheksaufruf im Test.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank'; bShowWindow = $false }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $preview = & $import @options -Session $start.session
    $trial = & $import @options -Session $start.session -Apply -IncludeAttachments -Plan $preview
    $trialDoc = $scope + @{ documentId = $trial.documentId }
    $trialPage = $trialDoc + @{ sheetId = $trial.sheetId }
    $trialRead = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $trialPage
    if (-not $trialRead.ok) { throw $trialRead.error }
    $trialIssues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $trialDoc
    if (-not $trialIssues.ok) { throw $trialIssues.error }
    $trialRead | Select-Object documentId, sheetId, length
    $trialIssues | Select-Object total, items
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

### Den visuellen Editor testen

Das Prüf-Toolset kann ein in dieselbe temporäre Bibliothek importiertes Blatt untersuchen. Beenden Sie die anfängliche Bearbeitung zuerst mit `preview`. `openSheet` akzeptiert nur Dokument- und Blatt-IDs aus dieser Sitzung. Testdokumente dürfen bis zu 12 Blätter mit jeweils maximal 65.536 UTF-16-Einheiten haben.

Die Aktion `reference` benötigt in `text` einen auflösbaren Besitzer oder ein freigegebenes Mitglied. Sie übergibt das Ergebnis einer einzelnen Auswahl an den tatsächlichen Bearbeitungs-Callback. Verwenden Sie `target = 'card'` für einen leeren Absatz, um den passenden Schrägstrichbefehl zu testen, oder `target = 'inline'` mit Position und Länge, um den markierten Text als Beschriftung zu behalten. Markieren Sie in Tabellen mit `range` eine einzelne Zelle und verwenden Sie `target = 'cell'`. Bestehender Text wird zur Beschriftung, leere Zellen erhalten die Standardbeschriftung. Mehrfachauswahlen und Zellen mit Bild oder mehreren Zeilen werden abgelehnt.

Der folgende eigenständige Test verwendet die obigen Verbindungs- und Toolset-Parameter. Er legt ein temporäres Dokument an, öffnet es im Prüfeditor, verknüpft seine ersten fünf Buchstaben und prüft, dass das Speichern in den Lesemodus zurückführt. Im zweiten Schritt ändert er eine Wendung auf demselben temporären Blatt.

```powershell
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank' }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $submission = @{ title = 'Navigation'; markdown = 'Actor location in world space.' }
    $request = $scope + @{ submission = $submission }
    $preview = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $preview.ok) { throw $preview.error }
    $submission.expectedId = $preview.documentId
    $submission.revision = $preview.revision
    $submission.bApply = $true
    $demo = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $demo.ok) { throw $demo.error }
    $steps = @(
        @{ op = 'preview' },
        @{ op = 'openSheet'; target = $demo.documentId; text = $demo.sheets[0].sheetId },
        @{ op = 'edit' },
        @{ op = 'reference'; target = 'inline'; text = 'ueasset:/Script/Engine.Actor'; index = 0; offset = 0; length = 5 },
        @{ op = 'expect'; target = 'contains'; text = '[Actor](ueasset:/Script/Engine.Actor)' },
        @{ op = 'save' },
        @{ op = 'expect'; target = 'editing'; text = 'false' }
    )
    $verified = Invoke-MDHarborTool @fixture -Name Perform -Arguments ($scope + @{ actions = $steps })
    if (-not $verified.ok) { throw $verified.error }
    $verified | Select-Object performed, actionsMs, peakMs, inspectMs, documentId, sheetId

    # A new read after saving supplies the current published revision.
    $sheet = $scope + @{ documentId = $verified.documentId; sheetId = $verified.sheetId }
    $old = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $old.ok -or -not $old.complete) { throw 'Expected one complete sheet.' }
    $edit = $sheet + @{ revision = $old.revision; before = 'world space'; after = 'world coordinates' }
    $plan = Invoke-MDHarborTool @library -Name PatchSheet -Arguments $edit
    if (-not $plan.ok -or $plan.line -ne 1 -or $plan.applied) { throw 'Unexpected preview.' }
    $published = Invoke-MDHarborTool @library -Name PatchSheet -Arguments ($edit + @{ bApply = $true })
    if (-not $published.ok -or -not $published.applied) { throw 'The edit failed.' }
    $new = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $new.ok -or $new.markdown -cne $old.markdown.Replace($edit.before, $edit.after)) { throw 'Unexpected content.' }
    $new | Select-Object sheetId, markdown
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

Ein erfolgreicher Durchlauf meldet die synchrone Editorzeit in `actionsMs`, die langsamste Aktion in `peakMs` und `peakIndex` sowie die Zustandsaufnahme in `inspectMs`. HTTP-Planung, Serialisierung und ausstehendes Browser-Rendering sind ausgenommen. Ein fehlerhafter Durchlauf endet sofort. Frühere Aktionen bleiben zur Prüfung erhalten.

Führen Sie die [Interaktionsprüfungen](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) und die [Bibliotheksprüfungen](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1) nacheinander aus. Wählen Sie `-Language ja` für japanischen Testtext oder `en` für Englisch. Die Bibliotheksprüfungen kontrollieren Beschriftungen und Tabellen im exportierten Markdown. PowerShell 7 rendert sie zusätzlich mit `ConvertFrom-Markdown`. Es wird keine URL geöffnet. Der Interaktionstest prüft die Slate-Handler für Texteingabe, Komposition und abgelegte Dateien. Die Eingabemethode des Betriebssystems und der Explorer werden dabei nicht automatisiert.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### Tabellen ohne sichtbares Fenster prüfen

Verwenden Sie `RunScenario` mit dem Testdatensatz `table`. Wählen Sie die Quelle mit `range` aus und geben Sie bei `exchange` die linke obere Zielzelle an. Nach dem Verschieben von `A2:B2` nach `B2` steht `Board` in `A2`, in `B2:C2` stehen `Box` und `Cut`.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'table'; actions = @(
    @{ op = 'range'; target = 'A2:B2' },
    @{ op = 'exchange'; target = 'B2' },
    @{ op = 'expect'; target = 'range'; text = 'B2:C2' },
    @{ op = 'range'; target = 'A2' },
    @{ op = 'expect'; target = 'selection'; text = 'Board' },
    @{ op = 'size'; target = 'column'; text = '176' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs
```

- Setzen Sie bei `row` oder `column` das Feld `target` auf `beforegroup` oder `aftergroup`, um vor oder nach der Auswahl ebenso viele leere Zeilen oder Spalten einzufügen.
- Markieren Sie mit `range` einen Bereich. Mit `row` oder `column` und `target = 'select'` wählen Sie die betroffenen Zeilen oder Spalten vollständig aus. Bei einer einzelnen oder verbundenen Zelle schaltet `cellMode` mit `edit` und `select` den Modus um. Prüfen Sie vor der Eingabe `cellEditing`.
- `sort` sortiert nach der Spalte am Ende der Auswahl. Als `target` sind `ascending`, `descending`, `clear` (ursprüngliche Reihenfolge) und `apply` (sichtbare Reihenfolge mit einem rückgängig machbaren Schritt übernehmen) möglich. `Inspect` und `expect` zeigen mit `sortColumn` und `sortDirection` die temporäre Sortierung an. Ohne Sortierung sind beide Werte leer.
- Für `fill` und `repeat` geben Sie die letzte Zielzelle in `target` an. Mit `text = 'blanks'` füllen Sie nur leere Zellen der bestehenden Tabelle.
- Für `size` bestimmt `target` die Größe. `row` setzt die Mindesthöhe auf 32–812 px, `column` die Breite einschließlich Innenabstand auf 72–1216 px und `percent` die Tabellenbreite auf 20–100 %. Übergeben Sie in `text` eine ganze Zahl als Zeichenfolge oder `auto`. Bei `fit` nutzt `column` den restlichen Platz und `fixed` behält die Pixelbreiten bei.
- Markieren Sie eine Zelle und rufen Sie `cellBlock` mit `target = '/h2'` auf, um eine Überschrift anzuhängen. Zulässig sind nur lokale integrierte Zellbefehle. Auswahldialoge, Erweiterungsfunktionen und verschachtelte Tabellen sind ausgeschlossen.
- Für `web` den Block mit `index` angeben und `target = 'card'` oder `'inline'` wählen. Die HTTP(S)-Adresse in `text` übergeben, für markierten Text optional auch `offset` und `length`. Beim Umwandeln eines ganzen Links `text` weglassen. Auf Karten über `target` das Feld `title`, `description` oder `address` bearbeiten. Die Aktion greift weder auf das Netzwerk noch auf die Zwischenablage zu.
- Während einer Sitzung liefert `Inspect` die Felder `fillColumn` (leer, wenn nicht gesetzt), `widthPercent`, `columnPixels` und `rowPixels`. Ein Pixelwert von null bedeutet, dass keine gemeinsame Größe verfügbar ist.

### Mermaid-Quelltext und Darstellung getrennt prüfen

Die Interaktionsprüfungen fügen `/mermaid` ein, bearbeiten den Quelltext, speichern ihn und öffnen ihn erneut. Das Ergebnis meldet `mermaid.source` und `mermaid.rendering` getrennt. Im standardmäßig verborgenen Arbeitsbereich erhält das Rendering den Status `skipped` mit dem Grund `hidden`.

Mit `-Visible` erlauben Sie ein Prüffenster ohne Fokusübernahme auf dem Hauptbildschirm. Das Skript wartet, bis die optionale Vorschau geladen ist. Bei `unavailable` oder `installing` prüft es, ob der Ersatzeditor weiterhin Code speichern kann, und vermerkt den Grund für das Überspringen der Darstellung. Ein unerwarteter Fehler, eine Zeitüberschreitung oder ein Ausfall des Renderers während des Tests führt zum Fehlschlag. Mit `-Visible -RequireMermaid` verlangen Sie die Prüfung der Fehlerbehebung nach ungültiger Syntax, des Designwechsels, der Revisionsverfolgung und der Neudarstellung im Bearbeitungs- und Lesemodus.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

Installieren und aktivieren Sie die Mermaid-Erweiterung anhand der [Editoranleitung](Guide.md), bevor Sie eine gerenderte Ausgabe voraussetzen. `Install-Mermaid.bat -Check -NoPause` prüft die lokale Laufzeitumgebung. Mit aktivem Renderer funktionieren `theme` und `refresh` im Lese- und Bearbeitungsmodus. Die Aktion `code` setzt den Bearbeitungsmodus voraus. Das Prüf-Toolset kann keine Software installieren.

[AI skills](Skills.md)
