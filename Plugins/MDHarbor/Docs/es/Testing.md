# Verificar MDHarbor

[Guía de uso](Guide.md) · [Unreal MCP](UnrealMcp.md) · [Control de versiones](SourceControl.md) · [Todos los idiomas](../../README.md)

> Los scripts de desarrollo están en la raíz del repositorio MDHarbor. Ejecuta los ejemplos desde `Plugins/MDHarbor` en una copia completa. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Ejecutar las pruebas automatizadas del editor

Compila el destino **Development Editor** del proyecto UE 5.9. [MDHarborTests](../../Source/MDHarborTests/Private) se registra en `PostEngineInit`. Usa Session Frontend o introduce este comando en la consola del editor.

```text
Automation RunTests MDHarbor.
```

Para una ejecución independiente sin supervisión, instala el complemento en `Plugins/MDHarbor/`. Asigna a `UE_ROOT` el directorio de instalación de Unreal que contiene `Engine`. Guarda tu trabajo y cierra el editor interactivo de ese proyecto. Ejecuta los comandos en una misma sesión de PowerShell.

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

Comprueba que el filtro haya encontrado pruebas y que todas hayan pasado. Repite con `-culture=ja`. Las comprobaciones de inicio de UE aparecen aparte. Si fallan en japonés, compara el resultado en un proyecto temporal con el complemento desactivado antes de atribuir la causa.

| Filtro | Cobertura |
| --- | --- |
| `MDHarbor.Storage.Loading.` | Sustitución atómica, cancelación, revisiones de borrador, lecturas coherentes y posiciones normalizadas |
| `MDHarbor.Storage.SourceControl.` | Pruebas en C++ del formato JSON, la caché de revisiones, los nombres de archivos de exclusión y las reglas para Subversion (SVN) y Mercurial (Hg) |
| `MDHarbor.Workspace.Loading.` | Navegación por teclado, última selección, recuperación, comparación de borradores y cierre |
| `MDHarbor.Workspace.Updates.` | Avisos de cambios en archivos, recarga, conflictos y sincronización de un solo archivo |
| `MDHarbor.Workspace.Inspector.` | Informes costosos solo al abrir la sección correspondiente |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | Validar las URL y alternar entre tarjeta y enlace en línea conservando un Markdown legible |
| `MDHarbor.Slate.IndependentPreviews` | Navegar por dos vistas previas rápidas independientes y recargar una hoja publicada sin cambiar el borrador |
| `MDHarbor.Workspace.Preferences.Appearance` | Comprobar el contraste de la paleta, la introducción de colores y la aplicación del tema |
| `MDHarbor.Slate.Shortcuts.` | Detectar conflictos de atajos, proteger la composición del IME y actualizar la ayuda al cambiar las extensiones |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | Deshacer la escritura de texto con formato por separado de cambios de formato o de tamaño de imagen |
| `MDHarbor.Slate.TextLayout` | Volver a abrir texto con formato, enlaces y encabezados, verificar el interlineado y el espaciado y borrar los estilos sin perder contenido |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | Comprobar los botones de los elementos de lista y mover o duplicar un elemento junto con sus subelementos |
| `MDHarbor.Slate.BlockMove` | Soltar los bloques solo en la línea indicada e intercambiar dos intervalos separados de la misma longitud |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | Previsualizar y cancelar un cambio de tamaño, aplicar ruta, descripción, ancho y alineación a la vez y deshacerlo todo en un paso |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | Comprobar los límites de las imágenes, la carga asíncrona y la caché al cambiar un archivo |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | Comprobar el menú de los recursos, la protección tras cambiar de hoja y la edición de los textos de los enlaces |
| `MDHarbor.Tables.` | Comprobar sin abrir ventanas los cambios en filas y columnas, el intercambio reversible de rangos superpuestos y los datos TSV con celdas vacías y saltos de línea entre comillas |
| `MDHarbor.Slate.Table` | Intercambiar rangos de celdas, insertar contenido, ajustar filas y columnas, combinar y rellenar |
| `MDHarbor.Slate.TableSortHistory` | Editar una clave de ordenación, copiar en el orden visible y comprobar las filas y la selección al deshacer y rehacer |
| `MDHarbor.Slate.ShellDrop` | En Windows, obtener un PNG de prueba de un objeto de datos del Shell (`CF_HDROP`) e insertarlo en una celda. La prueba usa un documento temporal sin interactuar con el ratón, el portapapeles ni las ventanas del Explorador. |
| `MDHarbor.Extensions.` | Registrar y retirar funciones por separado, detectar conflictos y revertir transferencias fallidas |
| `MDHarbor.References.Parameter` | Buscar entradas, salidas y valores de retorno expuestos por Blueprint y C++ y conservar sus enlaces |
| `MDHarbor.Workspace.Skills.` | Revisar los archivos del proyecto e impedir la escritura hasta elegir un cliente |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | Instalaciones incorrectas, código editable y lectura sin navegador |
| `MDHarbor.Renderer.Mermaid.` | Protocolo de representación, estado de la vista previa y liberación de navegadores fuera de pantalla |

## Ejecutar comprobaciones opcionales del editor

Reutiliza `$editor` y `$common` definidos arriba. Ejecuta cada comando por separado. Comprueba que la prueba indicada se haya ejecutado y haya terminado correctamente. Si se solicita un argumento de inicio, la comprobación se ha omitido.


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**La prueba de entrada en japonés en Windows** convierte frases fijas con Microsoft IME y envía las sugerencias esperadas al contexto de entrada de las celdas. La prueba falla si el IME japonés no está disponible o si ninguna primera sugerencia coincide. No se manipulan el teclado ni la ventana de sugerencias.

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**Renderizado fuera de pantalla.** Usa un sistema gráfico disponible y omite `-NullRHI`. La [prueba de ventanas](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp) necesita tanto `-RenderOffscreen` como `-MDHarborTestRendering`. Dibuja una hoja de ejemplo y las preferencias, abre dos vistas previas rápidas y comprueba que el borrador se conserve al cambiar el tema.

La [prueba de iconos](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp) examina los píxeles de cada icono. Comprueba ambos trazos del signo más y la separación de los puntos en los menús y los controles de arrastre.

La [galería de iconos](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp) revisa los detalles de negrita, libro y barra lateral sobre fondos claros y oscuros al 75 %, 100 %, 125 %, 150 % y 200 %. La [galería de edición](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp) abre los menús de formato, lista, imagen y movimiento y comprueba las ventanas estrechas. La [prueba de los menús del documento](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp) usa `Shift+F10` para comprobar la protección al cambiar la selección, el pegado de enlaces y las acciones de deshacer y rehacer entre los modos visual y de código fuente. La [prueba de menús emergentes](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp) compara las cuatro esquinas con el fondo, comprueba la posición al hacer clic con el botón derecho o pulsar `Shift+F10` y verifica que el campo conserva el foco. Usa los tres filtros.

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

De forma predeterminada no se guardan imágenes. Para revisar el diseño, añade `-MDHarborCaptureFixtures` antes de `-culture=en` en el comando de renderizado. Busca `MDH fixture set <id>`, `MDH edit gallery <id>`, `MDH icon gallery <id>`, `MDH menu gallery <id>`, `MDH popup gallery <id>` en la salida y abre `MDHarborFixtures/<id>/` en el directorio temporal del usuario. Los PNG solo muestran las ventanas de prueba. Revísalos localmente y elimina la carpeta de esa ejecución.

## Comprobar el módulo opcional Mermaid

[Activa e instala Mermaid](Guide.md) en las preferencias. Abre un bloque `mermaid` y espera la vista previa. El [módulo MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests) se registra tras la activación. Para las pruebas sin supervisión, reutiliza las variables anteriores con un motor gráfico activo. La opción de prueba solo solicita la verificación y activación.

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

Si no hay pruebas de representación coincidentes, revisa la activación. `-NullRHI`, `-NoCEF` y `-NoMDHarborMermaid` la impiden. Prueba estos casos en una copia temporal.

| Estado inicial | Acción | Resultado esperado |
| --- | --- | --- |
| Sin instalar | Abrir bloques `mermaid` y `mmd` | Código legible y enlace a preferencias. Sin instalación automática |
| Caché local disponible | Instalar desde la caché y volver a abrir la hoja durante la revisión | Una instalación para ambas vistas previas. Se conserva el texto y el historial |
| Archivo original disponible | Cancelar el selector y elegir después el `.tgz` válido | Cancelar no cambia nada. Se dibuja tras la verificación |
| Caché vacía | Rechazar la descarga | Sin descarga. El código sigue siendo editable |
| Instalado por lotes | Volver a comprobar en preferencias | La vista previa se inicia sin reiniciar UE |
| Falta un archivo | Volver a ejecutar la instalación | Solo se restaura el archivo ausente |
| Un archivo difiere o su ruta está bloqueada | Consultar preferencias | Se identifica y conserva el elemento en conflicto |
| Extensión desactivada | Editar, guardar y exportar | Se conservan ambos identificadores en bloques de código Markdown |

## Reproducir acciones del editor con Unreal MCP

Abre el editor interactivo correspondiente y sigue la [guía de conexión local](UnrealMcp.md). Introduce el ID del proceso del editor cuando se solicite. En el repositorio completo, vuelve a `Plugins/MDHarbor`. El script prueba la edición en japonés y en inglés por turnos y luego comprueba una vez la biblioteca, la estructura y el flujo de revisión. Añade `-StandardPacing` para mantener los límites habituales en segundo plano entre sesiones.

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

El [flujo de revisión](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importa una [especificación en japonés](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md) y un [registro de revisión](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md) en una biblioteca temporal. Comprueba los cambios aprobados, el rechazo de aprobaciones caducadas, las referencias, las tareas y los diagramas. Ambas versiones comprueban la sintaxis de los enlaces, las etiquetas visibles y la estructura de las tablas en el Markdown exportado. En PowerShell 7, el script también comprueba el resultado visual si está disponible `ConvertFrom-Markdown`. Tanto `passed` como `released` deben valer true. Los documentos del proyecto permanecen intactos.

El controlador invoca los manejadores reales del editor y simula composición y arrastre de archivos sin inyectar eventos del teclado, el ratón o el portapapeles. La prueba real de CEF abre una ventana en la pantalla principal sin robar el foco.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

Comprueba que `mermaid.rendering` sea `passed`. Sin `-RequireMermaid` también se acepta el código fuente verificado cuando la representación no está disponible.
