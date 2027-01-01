# Traducir MDHarbor

[MDHarbor](../../README.md) · [Guía del editor](Guide.md) · [Extensiones](Extending.md) · [Pruebas](Testing.md)

> Los scripts de desarrollo están en la raíz del repositorio MDHarbor. Ejecuta los ejemplos desde `Plugins/MDHarbor` en una copia completa. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

El editor carga el destino de localización `MDHarbor` del plugin. El inglés es el idioma de origen y se usa cuando no hay una traducción disponible. Estos son los códigos de idioma incluidos.

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## Modificar una traducción

1. Busca la fila por **espacio de nombres y clave** en [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv). Comprueba dónde aparece en la interfaz. Por ejemplo, `MDHarborReferences/Owner` identifica el tipo o recurso «Propietario» de un miembro. `SMDHarborWindow/OwnerHint` designa a la persona «Responsable» de un documento.
2. Edita la columna del idioma de destino en UTF-8. Conserva una línea por entrada, los tabuladores de separación y el orden de las columnas. Completa todos los campos de idioma.
3. Ejecuta [el compilador sin conexión](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1) con Windows PowerShell 5.1 o PowerShell 7 desde la carpeta del plugin. Unreal Editor puede permanecer cerrado.

Antes de ejecutar un script descargado, comprueba su procedencia y revisa la firma y el estado de bloqueo en las propiedades del archivo. `RemoteSigned` solo se aplica al proceso secundario. Mantén la directiva de ejecución del sistema sin cambios.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

El primer comando regenera los archivos modificados en `Content/Localization/MDHarbor/`. El segundo comprueba las claves de C++, los textos en inglés, las traducciones, los marcadores de posición y los bytes exactos de los recursos sin escribir archivos. Puedes ejecutar `-Check` por separado en una copia limpia. Confirma en el mismo cambio el TSV, el código C++ modificado y los archivos actualizados `MDHarbor.locmeta` y `<culture>/MDHarbor.locres`.

## Añadir un mensaje en inglés

Asigna una clave estable a cada significado. Mantén el tipo `FText` hasta la presentación del texto. Pasa como argumentos los nombres de archivos, las cantidades y las entradas del usuario para que cada traducción pueda reordenarlos.

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

El compilador analiza archivos `.cpp`, `.h` e `.inl` de `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/`. Define `LOCTEXT_NAMESPACE` para `LOCTEXT` o indica el espacio de nombres de forma explícita con `NSLOCTEXT`. Cada argumento debe ser un único literal entre comillas dobles. El analizador lee el código directamente. Evita ocultar argumentos tras macros e incluir ejemplos de llamadas en comentarios de C++.

Copia el contenido exacto del literal inglés en `en`. Unreal comprueba el hash del texto original al cargar una traducción. Si solo cambias la redacción, conserva la clave y revisa todos los idiomas. Las llamadas con la misma clave y el mismo espacio de nombres deben compartir un único original y una fila del catálogo. Cuando elimines la última llamada, borra la fila correspondiente.

## Mantener el formato

| Texto en el catálogo | Regla |
| --- | --- |
| `{0}`, `{Name}` | Conserva las mayúsculas, la ortografía y el número de apariciones. El orden puede cambiar. |
| `\n` / `\r` / `\t` | Salto de línea, retorno de carro o tabulador dentro de un campo. |
| `\"` / `\\` | Comillas dobles o barra inversa literal. |
| `\x20` | Conserva un espacio intencionado al final de una traducción. |

Mantén los identificadores, la sintaxis de Markdown, los destinos de enlaces, los comandos con barra, los campos MCP y el contenido del autor. Traduce los textos de la interfaz que los rodean. Para incorporar otro idioma, añade un código único en el encabezado, traduce todas las filas y regenera los recursos. Actualiza las guías y las comprobaciones de distribución.

## Verificar en el editor

Vuelve a compilar el código C++ modificado y abre el editor en el idioma de destino. Comprueba el menú de preferencias, las herramientas de tablas, la búsqueda de referencias, los avisos de conflictos y los mensajes con valores reales. Estrecha los paneles para detectar etiquetas recortadas, caracteres ausentes y atajos difíciles de leer.

Con Unreal MCP en ejecución, [las pruebas de interacción](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) aceptan `-Language en` y `-Language ja`. La opción solo elige el texto de prueba. Configura el idioma del editor por separado.
