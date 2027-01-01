# Usar MDHarbor con Unreal MCP

Abre el proyecto deseado en Unreal Editor 5.9. Activa MDHarbor, el servidor Unreal MCP integrado y su registro de conjuntos de herramientas. Usa una compilación Development Editor. Limita el servidor a la dirección de bucle local. Estos ejemplos se ejecutan en la raíz del proyecto con Windows PowerShell 5.1 o PowerShell 7. Consulta la [referencia de Markdown](Markdown.md) antes de crear contenido.

> Los scripts de desarrollo están en la raíz del repositorio MDHarbor. Ejecuta los ejemplos desde `MDHarborSample.uproject` (./) en una copia completa. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Previsualizar e importar un archivo Markdown externo

Empieza con un único archivo `.md` o `.markdown` en UTF-8. Se admite la marca de orden de bytes UTF-8. Coloca las imágenes PNG, JPEG o WebP locales en un directorio `Attachments` junto al archivo. Para `Factory floor.png` puedes usar `![Factory floor](Attachments/Factory%20floor.png)`. Para `Café #1.png`, usa `![Map](Attachments/Caf%C3%A9%20%231.png)`. Conserva el nombre real del archivo en el disco. La exportación mantiene la escritura del enlace. Los archivos del directorio que carezcan de enlaces en el documento quedan intactos.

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

Sustituye el archivo y la carpeta por los tuyos. Omite `Folder` para usar la raíz de la biblioteca. Usa `Title` para sustituir el título derivado del nombre del archivo sin extensión. Si hay varios procesos del editor en ejecución, indica el PID previsto en `ExpectedProcessId`. La vista previa no crea ningún documento ni prepara copias de los medios. En caso de conflicto de nombres, se genera un nuevo ID que incluye la carpeta.

Revisa el destino y cada nombre de imagen. Ejecuta el siguiente comando **una sola vez** para la importación revisada. Omite `-IncludeAttachments` si el origen solo contiene texto. Añade `-Open` para abrir el documento inmediatamente después de publicarlo en la sesión del proyecto.

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

El cliente envía texto JSON y solo los bytes de imagen que has aprobado expresamente. El servidor no acepta rutas arbitrarias del sistema para esta operación. El archivo original permanece en su sitio. Si se agota el tiempo de espera, comprueba primero el ID revisado con `GetDocument`. Una importación correcta puede devolver `opened = false` si el editor no puede cambiar de documento.

### Añadir una hoja a un documento existente

Elige con `ListDocuments` el ID de un documento publicado. Usa `AppendTo` en lugar de `Folder`. El ejemplo añade una hoja de texto al documento que acabas de crear.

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

Revisa el nombre propuesto para la hoja y la lista de adjuntos. Aplica el mismo plan una vez. Si la nueva hoja enlaza imágenes, añade `-IncludeAttachments` al siguiente comando.

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

Las hojas originales conservan sus ID, orden y contenido. Una edición en curso, un borrador, un adjunto con el mismo nombre o un manifiesto modificado externamente impiden añadir la hoja. Cambia el nombre de los medios nuevos en conflicto y actualiza sus enlaces en el origen. Cualquier cambio en el Markdown revisado o en la lista de nombres de imágenes requiere otra vista previa. La vista previa solo revisa los nombres de las imágenes enlazadas. Los bytes se leen al aplicar el plan.

### Límites

- El texto admite hasta 1 048 576 unidades de código UTF-16. Se permiten como máximo 32 imágenes y 4 MiB en total antes de la codificación Base64. Para medios de mayor tamaño o vídeos, usa el selector de archivos del editor.
- Los archivos locales usan sus nombres literales dentro de `Attachments/`. El cliente admite una sola capa de codificación porcentual UTF-8 en Markdown. Conserva `+` literalmente y evita los signos de porcentaje codificados, los separadores de ruta y los caracteres de control. No sigas enlaces simbólicos ni uses rutas de unidad, rutas que suban a directorios superiores o recursos compartidos remotos. Los enlaces Markdown con destino HTTP o HTTPS se conservan como enlaces.
- Los enlaces de ejemplo en bloques de código, código en línea y comentarios no crean dependencias. La importación adapta las rutas de los medios vinculados a la ubicación de la hoja. La exportación las recalcula para un archivo Markdown junto a su carpeta de adjuntos.

## Conectar y comprobar el resultado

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

En las listas paginadas, `offset` es el índice de la coincidencia a partir de cero y `limit` admite valores de 1 a 100. Para texto, las posiciones y los límites se miden en unidades de código UTF-16. Usa el valor exacto de `nextOffset` hasta que sea `-1`. Una página puede terminar antes para mantener juntas las dos partes de un par sustituto. Las líneas se numeran a partir de uno.

### Buscar comandos de barra disponibles

Usa `Library.ListEditorCommands` para ver los comandos activados en la zona de edición elegida. Cada elemento de `items[]` incluye `command`, `aliases`, `label`, `description` y `owner`. El propietario es `MDHarbor` o el ID de una extensión. Consultar la lista nunca ejecuta una función de creación de bloques.

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## Enlazar tipos nativos, miembros de Blueprint y Data Assets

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

Inserta el `markdown` devuelto en un párrafo o en una celda de tabla. Los propietarios nativos usan `/Script/Module.Class`. Los Blueprints y Data Assets usan rutas de objeto como `/Game/Example/BP_Bench.BP_Bench`. El fragmento identifica `#property/Name` o `#function/Name`. Los caracteres reservados de los nombres se codifican en formato porcentual. El texto visible se puede traducir o cambiar por separado.

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

Un despachador de eventos expuesto es una propiedad con `event` activado. Las funciones de una interfaz nativa están disponibles a través de la clase que la implementa. El enlace conserva la clase elegida en `owner` y registra la interfaz en `declaredBy`, salvo que una clase ya declare la función. El valor `editable` refleja la clase o instancia elegida. Usa el nombre público con su puntuación como etiqueta. Una función de Blueprint llamada `Is Ready?` tiene el fragmento `#function/Is%20Ready%3F`. Evita escribir los fragmentos a mano.

La ruta del banco de trabajo es un ejemplo. Usa los nombres de reflexión que devuelve el editor. Un lector de Markdown puede mostrar la etiqueta aunque no pueda abrir un destino `ueasset:`. Las herramientas solo consultan metadatos. No ejecutan lógica de Blueprint, no invocan funciones ni revelan valores de instancias.

## Conjuntos de herramientas

Cuando el editor está ocupado, UE 5.9 puede rechazar expresamente una solicitud **antes** de ejecutarla. El cliente espera hasta 45 segundos por operación y solo reintenta `list_toolsets` y `call_tool` al recibir esa respuesta exacta. Pasa `-SlowTaskTimeoutSeconds 0` a `Connect-MDHarborProject` o `Connect-MDHarbor` para que falle de inmediato. Consulta `$client.SlowTaskWaits` para conocer el número de esperas. Los tiempos de espera agotados, las respuestas perdidas y los errores de herramientas no se reintentan automáticamente. Comprueba el documento de destino y su revisión actual antes de repetir una escritura.

El [cliente local de PowerShell](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1) inicia una sesión en `http://127.0.0.1:18590/mcp`, comprueba la identidad del servidor, invoca `tools/list` y `list_toolsets` y después ejecuta las peticiones mediante `call_tool`. Respeta los ajustes de acceso MCP del editor. Los nombres cortos del cliente corresponden a los siguientes conjuntos registrados.

| Nombre corto | Nombre registrado | Uso |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Leer, validar, exportar y publicar Markdown |
| References | `MDHarborMcp.MDHarborReferenceToolset` | Consultar metadatos y seguir enlaces en ambos sentidos |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | Recorrer encabezados, tareas, tablas, diagramas y enlaces de Unreal en un mismo origen |
| Verification | `MDHarborMcp.MDHarborToolset` | Probar el editor real en un espacio de trabajo temporal |

Tras la inicialización, un cliente MCP directo puede enviar estos parámetros a `tools/call`.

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

Comprueba los errores de protocolo y `isError`, analiza el texto de la respuesta y después decodifica la cadena JSON de `returnValue`. El cliente de PowerShell procesa ambas capas. Comprueba los campos `ok` y `error` antes de usar los datos recibidos.

### Library

Todas las llamadas de biblioteca requieren una `session` explícita. Usa el valor literal `project` para la biblioteca del editor o el token de la sesión de verificación actual para documentos temporales. Los tokens desconocidos o caducados se rechazan.

| Herramienta | Argumentos principales y comportamiento |
| --- | --- |
| `DescribeLibrary` | Confirma el proyecto, el ámbito y los límites de texto y medios antes de enviar contenido. Cada entrada de `extensions[]` indica `id`, `enabled`, `registered` y `languages`. La disponibilidad del navegador se comprueba por separado. |
| `ListEditorCommands` | Configura `surface` como `document`, `inline` o `cell`. Deja `query` vacío o busca un nombre, un `/alias`, una etiqueta traducida o una palabra clave. Usa `offset` y `limit` como en `ListDocuments`. |
| `ListDocuments` | Envía `query` o una cadena vacía. Devuelve los metadatos y los ID publicados. |
| `GetDocument` | Envía `documentId` para obtener los ID de las hojas en orden, los adjuntos y los indicadores de borrador. |
| `ReadSheet` | Envía `documentId`, `sheetId` y, si lo necesitas, los parámetros de paginación del texto. La lectura completa incluye la revisión. |
| `SearchText` | Envía `query` y `documentId`. Usa un ID vacío para buscar en todas las hojas publicadas. La búsqueda en el origen incluye ejemplos de código. |
| `ValidateLinks` | Envía `documentId`. Examina los destinos rotos por hoja, etiqueta, línea y motivo. |
| `ExportMarkdown` | Envía `documentId`. Devuelve el Markdown combinado y los nombres de los adjuntos tras ejecutar los manejadores de exportación, sin escribir archivos. |
| `ImportMarkdown` | Envía `submission` con `title`, `folder` y `markdown`. Solicita primero la vista previa. Para aplicar, usa el `documentId` devuelto como `expectedId`, la `revision` recibida, `bApply: true` y, si procede, entradas `media` con el nombre literal `name` y los datos Base64 en `data`. |
| `ImportSheet` | Envía `documentId` con la misma estructura `submission` y omite `folder`. Aplica con el `sheetId` devuelto como `expectedId` y la `revision` revisada. |
| `PatchSheet` | Envía `documentId`, `sheetId`, `revision`, un texto literal no vacío `before` y su sustitución `after`. Revisa `line`, `offset`, `changed` y las longitudes. Repite con `bApply: true` para guardar. |
| `PatchRanges` | Envía `documentId`, `sheetId` y un `patch` con `revision` y entre 1 y 32 cambios en orden ascendente de posición en el origen. Revisa la vista previa y añade `previewId` y `bApply: true` al mismo parche para publicarlo una vez. |
| `UpdateSheet` | Envía `documentId`, `sheetId`, el `markdown` de sustitución completo y `revision`. Solicita una vista previa y vuelve a enviar con `bApply: true`. |
| `OpenDocument`, `OpenSheet` | Navega por la interfaz del proyecto con el ID del documento y una hoja opcional. Una edición en curso puede impedir la navegación. |

Usa `PatchSheet` para una pequeña corrección o para sustituir una sola frase por `ResolveReference.markdown`. La coincidencia distingue mayúsculas y minúsculas y exige los mismos espacios y finales de línea. Incluye suficiente contexto para identificar una única aparición, incluso si el texto también figura en un bloque de código. Si no hay coincidencias, están duplicadas o se solapan, la operación falla. Un `after` vacío elimina solo el texto encontrado.

Para cada actualización lee la hoja completa en **una sola** llamada. El límite predeterminado es 65 536. Si hace falta, súbelo hasta el máximo indicado. Conserva intactos los pasajes sin cambios, los finales de línea y las etiquetas de los enlaces. Una revisión obsoleta, una edición activa, un borrador local o un nuevo enlace roto impiden la publicación. Si el documento ha cambiado, vuelve a leerlo y compáralo antes de continuar. Nunca sustituyas el trabajo de otra persona con una versión obsoleta.

### References

| Herramienta | Argumentos principales y comportamiento |
| --- | --- |
| `FindOwners` | Envía `query` con `bNative` y `bAssets` opcionales. Acota la búsqueda si los resultados están truncados. |
| `ListMembers` | Envía `owner`, `query` y `kind` con `all`, `property` o `function`. Establece `bIncludeInherited` en false para obtener solo los miembros declarados directamente. Para `kind = 'parameter'`, pasa el destino completo del enlace de función como `owner`. Los resultados incluyen `parameter`, `functionTarget` y `direction` (`input`, `output` o `return`). |
| `ResolveReference` | Envía `target` como ruta de objeto o destino `ueasset:`. Devuelve un enlace canónico y metadatos expuestos. |
| `InspectMarkdown` | Envía `markdown` para examinar las posiciones en el origen sin publicar. Añade `bResolve` para obtener metadatos. |
| `ListReferences` | Envía `session` y `documentId` para los enlaces salientes. Añade `bResolve` para obtener detalles de la página actual. |
| `FindBacklinks` | Envía `session`, `target` y `documentId`. Un ID vacío busca en toda la biblioteca. Un propietario incluye sus miembros. Un miembro limita el resultado a ese destino exacto. |

Usa `InspectMarkdown` para examinar la cadena de origen intacta antes de editarla. Cada fila incluye `syntax`, `owner`, `kind`, un `member` opcional y una etiqueta legible `caption`, incluso si `bResolve` es false. Todos los intervalos se miden en UTF-16 desde cero y excluyen el extremo final. Extrae `start…end` para el enlace completo, `labelStart…labelEnd` para la etiqueta original y `targetStart…targetEnd` para el destino con `ueasset:`. Este último intervalo excluye las comillas, los corchetes angulares y los títulos que lo rodean. Lee la subcadena original antes de sustituirla. Los destinos normalizados pueden diferir de la escritura original. Usa solo las posiciones de la misma revisión de la fuente.

`ListReferences` y `FindBacklinks` agrupan las apariciones de un mismo destino en una misma línea. La línea cero identifica una asociación manual del documento. Los borradores privados se excluyen salvo que actives expresamente `bIncludeDrafts`.

### Structure

Usa `source = @{ session = 'text'; markdown = $body }` para examinar una cadena proporcionada sin leer archivos de la biblioteca. Para una hoja publicada, usa `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }` o sustituye la sesión por un token de verificación activo. Mezclar texto en línea con ID de hojas provoca un error. Las herramientas mantienen intactos el documento abierto, los borradores privados y el registro de recursos.

Cada resultado incluye una huella `sourceId` del texto. Añádela al siguiente `source` para rechazar posiciones e ID de bloques obsoletos. Un esquema nuevo sin huella inicia otra revisión. Solo una lectura completa con `Library.ReadSheet` proporciona una revisión válida para editar.

| Herramienta | Argumentos principales y comportamiento |
| --- | --- |
| `Outline` | Envía `source` y `filter` con `all`, `headings`, `lists`, `tables` o `diagrams`. Cada fila conserva su `block` original, la `line` numerada desde uno, el inicio absoluto `start` y el final exclusivo `end`. `parentHeading` indica el encabezado superior más cercano o `-1`. |
| `ReadSection` | Envía `source` y `block`. Un encabezado incluye los apartados subordinados y los espacios anteriores al siguiente encabezado de igual o menor profundidad. Usa `bBlockOnly` para leer solo su marcador y título. Los demás bloques devuelven su Markdown exacto. `offset` y `nextOffset` son relativos al `start` devuelto. |
| `ReadTableRange` | Envía `source`, el `block` de una tabla y una `address` como `B3`, `A1:C4` o `A:B`. Examina hasta 100 coordenadas en orden de aparición. La matriz `cells` incluye una vez el origen de cada combinación de celdas, incluso al consultar una celda cubierta. |
| `ListTasks` | Envía `source` y, si quieres, `bOpenOnly`. Los resultados incluyen el índice del elemento de lista, la profundidad de anidación, el estado de la casilla y el texto. Los marcadores literales de Markdown también indican `checkOffset` y el carácter exacto `checkText` entre corchetes. |
| `ListSectionReferences` | Envía `source` y un `block` opcional. El valor predeterminado `-1` busca en toda la hoja. El resultado identifica al propietario y al miembro, los intervalos en el origen, el bloque, el encabezado superior y la `address` de la celda para los enlaces en tablas. Cada aparición se devuelve por separado. Pasa un destino obtenido a `References.ResolveReference` para consultar los metadatos del editor. |

El filtro `diagrams` identifica los bloques delimitados `mermaid` y `mmd` con el analizador de lenguajes del editor. `previewAllowed` comprueba la longitud del origen y las reglas de configuración. Un resultado positivo no valida la sintaxis del diagrama ni exige que el motor de renderizado esté instalado.

`ReadTableRange` devuelve el campo `text` decodificado. Las secuencias de escape y el HTML pueden diferir de la cadena original entre `start` y `end`. Lee esa subcadena antes de editarla. Si falta un intervalo, el editor no pudo identificar una celda física en el origen, por ejemplo en una fila Markdown incompleta.

Cada llamada procesa hasta 65 536 unidades UTF-16 y 4096 líneas físicas. En un grupo de líneas consecutivas con barras verticales, el número de líneas multiplicado por el máximo de barras en una línea más uno no puede superar 32 768 celdas. Las consultas de estructura sobre documentos publicados y `PatchRanges` admiten documentos de hasta 128 hojas y un manifiesto de 512 KiB como máximo. Solo se solicita el cuerpo Markdown elegido. Para una fuente mayor, usa `Library.ReadSheet` y examina un fragmento completo e independiente en modo `text`. Sus posiciones se refieren al fragmento.

#### Localizar una propiedad expuesta mediante reflexión en una tabla

Este ejemplo comienza con un documento en línea. No abre ventanas del editor ni carga tipos mediante reflexión.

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

#### Revisar cambios en varias posiciones del origen

Usa `PatchRanges` cuando dos tareas o etiquetas contengan las mismas palabras. Cada `offset` se refiere al origen inicial. Indica un `before` no vacío que respete las mayúsculas y minúsculas, seguido de un `after` no vacío o de `bDelete: true` explícito. Los intervalos pueden ser contiguos, pero no pueden solaparse ni dividir una secuencia CRLF o un carácter Unicode. El ejemplo previsualiza las dos primeras casillas Markdown sin marcar de una hoja elegida mediante las llamadas de biblioteca anteriores.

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

Revisa las tareas elegidas y las posiciones propuestas. Para aplicar, añade `$patch.previewId = $plan.previewId` y `$patch.bApply = $true` y llama a `PatchRanges` una vez con los mismos argumentos. Cualquier cambio en la lista ordenada de ediciones, el proceso del editor, el ámbito o la revisión invalida el plan. Un solo anclaje fallido invalida toda la solicitud. Vuelve a leer la hoja publicada antes de efectuar otro cambio.

## Verificación sin controlar el escritorio

El [flujo de revisión](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importa dos hojas en japonés, modifica el texto elegido con tokens de revisión y comprueba el Markdown exportado en una biblioteca temporal. Sigue la [guía de verificación](Testing.md) para ejecutar este flujo y las comprobaciones sin conexión del envío de comandos.

Usa `RunScenario` para un lote autónomo. Crea un entorno de prueba oculto, ejecuta entre 1 y 64 acciones y libera el espacio de trabajo tanto si tiene éxito como si falla. Una aserción fallida devuelve `failedAt` y detiene el lote. La llamada rechaza tomar el control de una sesión existente.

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

Las [pruebas de estructura](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1) ejercitan los ejemplos con documentos en línea y una biblioteca temporal. Ejecútalas por separado de las pruebas basadas en sesiones.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` enumera los entornos de prueba, nombres de acciones y parámetros actuales. `BeginSession` inicia un editor aislado. `Perform` ejecuta entre 1 y 64 acciones ordenadas y se detiene en el primer fallo. `Inspect` devuelve el estado actual y `EndSession` libera el espacio de trabajo. Solo puede haber una sesión activa. Usa el token recibido para todas las operaciones de biblioteca durante el ensayo.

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

### Probar el editor visual

El conjunto de verificación puede examinar una hoja importada a la misma biblioteca temporal. Termina primero la edición inicial con `preview`. `openSheet` solo acepta ID de documento y hoja de esa sesión. Los documentos de prueba admiten hasta 12 hojas de 65 536 unidades UTF-16 cada una.

La acción `reference` requiere en `text` un propietario que se pueda resolver o un miembro expuesto. Envía el resultado de una selección única a la función real de edición. Usa `target = 'card'` en un párrafo vacío para probar el comando de barra correspondiente o `target = 'inline'` con posición y longitud para conservar el texto elegido como etiqueta. En una tabla, selecciona una sola celda con `range` y usa `target = 'cell'`. El texto existente pasa a ser la etiqueta. Las celdas vacías reciben la etiqueta predeterminada. Se rechazan las selecciones de varias celdas y las celdas con una imagen o varias líneas.

El siguiente ensayo autónomo usa los parámetros de conexión y los conjuntos de herramientas anteriores. Crea un documento temporal, lo abre en el editor de verificación, enlaza sus cinco primeras letras y comprueba que al guardar se vuelve al modo de lectura. Un segundo paso cambia una frase en la misma hoja temporal.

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

Cuando un lote termina correctamente indica el tiempo de trabajo síncrono del editor en `actionsMs`, la acción más lenta en `peakMs` y `peakIndex` y el tiempo de captura del estado en `inspectMs`. Se excluyen la planificación de HTTP, la serialización y el renderizado pendiente del navegador. Si falla, el lote se detiene de inmediato. Las acciones anteriores quedan disponibles para su revisión.

Ejecuta en orden las [pruebas de interacción](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) y las [pruebas de biblioteca](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1). Selecciona `-Language ja` para usar texto de prueba japonés o `en` para inglés. Las pruebas verifican las etiquetas y tablas del Markdown exportado. PowerShell 7 también comprueba su representación con `ConvertFrom-Markdown` sin abrir ninguna URL. El controlador de interacción prueba los manejadores de entrada de texto, composición y archivos arrastrados de Slate. No automatiza el método de entrada del sistema ni el Explorador de archivos.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### Verificar cambios en tablas sin abrir una ventana

Usa los datos de prueba `table` con `RunScenario`. Selecciona el origen con `range` y pasa a `exchange` la celda superior izquierda del destino. Al mover `A2:B2` a `B2`, `Board` ocupa `A2` mientras `Box` y `Cut` pasan a `B2:C2`.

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

- Para `row` o `column`, asigna `beforegroup` o `aftergroup` a `target` para insertar antes o después tantas filas o columnas vacías como hayas seleccionado.
- Elige un intervalo con `range`. Usa `row` o `column` con `target = 'select'` para seleccionar todas las filas o columnas que abarca. En una sola celda, incluso combinada, `cellMode` acepta `edit` y `select`. Consulta `cellEditing` antes de escribir.
- `sort` ordena por la columna en la que termina la selección. Para `target`, usa `ascending`, `descending`, `clear` (orden original) o `apply` (guardar el orden visible en un cambio que se puede deshacer). Con `Inspect` o `expect` comprueba `sortColumn` y `sortDirection`. Ambos están vacíos si no hay una ordenación temporal.
- Para `fill` y `repeat`, indica la última celda de destino en `target`. Usa `text = 'blanks'` para rellenar solo las celdas vacías de la tabla existente.
- Para `size`, elige en `target` entre `row` (alto mínimo de 32 a 812 px), `column` (ancho de 72 a 1216 px incluido el margen interior) o `percent` (ancho de tabla del 20 al 100 %). En `text` escribe un entero como cadena o `auto`. Con `fit`, usa `column` para llenar el espacio restante o `fixed` para mantener los anchos en píxeles.
- Selecciona una celda y usa `cellBlock` con `target = '/h2'` para añadir un título al final. Solo se admiten comandos integrados locales compatibles con las celdas. Se excluyen los selectores, las llamadas a extensiones y las tablas anidadas.
- Usa `web` con el `index` del bloque y `target = 'card'` o `'inline'`. Pasa la dirección HTTP(S) en `text` y, para seleccionar texto, indica `offset` y `length`. Omite `text` para convertir un enlace completo. En una tarjeta usa `title`, `description` o `address` como `target` para editar ese campo. La acción no usa la red ni el portapapeles.
- Durante la sesión, `Inspect` muestra `fillColumn` (vacío sin asignación), `widthPercent`, `columnPixels` y `rowPixels`. Un valor de cero píxeles indica que no hay una medida común disponible.

### Verificar el origen y el renderizado de Mermaid por separado

Las pruebas de interacción insertan `/mermaid`, modifican el origen, lo guardan y lo vuelven a abrir. El resultado indica `mermaid.source` y `mermaid.rendering` por separado. En el espacio de trabajo oculto predeterminado, el renderizado se marca como `skipped` con el motivo `hidden`.

Añade `-Visible` para permitir una ventana de verificación que no toma el foco en la pantalla principal. El script espera a que cargue la vista previa opcional. Si devuelve `unavailable` o `installing`, comprueba que el editor alternativo aún puede guardar el código y registra el motivo por el que se omite el renderizado. Un error inesperado, un tiempo de espera agotado o la pérdida del motor durante la prueba de renderizado hacen que falle. Usa `-Visible -RequireMermaid` para exigir la recuperación tras errores de sintaxis, el cambio de tema, el seguimiento de revisiones y el redibujado en los modos de edición y lectura.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

Sigue la [guía del editor](Guide.md) para instalar y activar la extensión Mermaid antes de exigir el renderizado. `Install-Mermaid.bat -Check -NoPause` comprueba el entorno de ejecución local. Con el motor activo, `theme` y `refresh` funcionan tanto en lectura como en edición. La acción `code` requiere el modo de edición. Las herramientas de verificación no pueden instalar software.

[AI skills](Skills.md)
