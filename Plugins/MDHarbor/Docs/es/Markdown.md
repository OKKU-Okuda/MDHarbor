# Referencia de escritura y visualización de Markdown

[MDHarbor](../../README.md) · [Guía de uso](Guide.md) · [Importación con Unreal MCP](UnrealMcp.md) · [Habilidades del proyecto](Skills.md)

Consulta los formatos que reconoce el editor visual al redactar una especificación en otra aplicación o al dar instrucciones a un asistente. Algunos visores muestran el código fuente de los bloques personalizados u ocultan el HTML.

Puedes seguir leyendo, editando y guardando enlaces a documentos, tarjetas, ajustes de párrafo y tabla, tamaños de imagen y celdas combinadas del formato anterior. Para el contenido nuevo, sigue los ejemplos de esta página. Conserva el texto y los ejemplos de código tal como están.

## Archivos y adjuntos

- **Editor** — Abre un archivo local `.md` o `.markdown` cada vez. UTF-8 admite archivos con o sin marca de orden de bytes (BOM). UTF-16 requiere BOM. Elimina los caracteres nulos incrustados. El editor pide confirmación si el archivo supera los 8 MiB.
- **Windows PowerShell 5.1 o PowerShell 7 y MCP** — Utiliza UTF-8. Cada importación admite hasta 1.048.576 unidades de código UTF-16 y 32 imágenes que sumen como máximo 4 MiB. Usa PNG, JPG, JPEG o WebP. Revisa la lista de adjuntos y añade `-IncludeAttachments` al aplicar un plan con imágenes.
- Coloca los archivos directamente en la carpeta `Attachments/` junto al documento de entrada. Usa barras inclinadas, `%20` para los espacios y `%23` para un `#` literal en los enlaces. Conserva los nombres reales en disco. Una hoja en `Sheets/` usa `../Attachments/`. La exportación cambia la ruta a `Attachments/`. Evita rutas absolutas, recursos compartidos de red, enlaces simbólicos y referencias arbitrarias a carpetas superiores.

## Texto y listas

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

- Los encabezados empiezan por entre uno y seis `#` y un espacio. Separa los párrafos con líneas en blanco. Empieza cada línea de cita con `>`. Para una línea horizontal repite al menos tres veces el mismo carácter entre `-`, `*` y `_`.
- También puedes usar `__texto__` para negrita y `_texto_` para cursiva. Coloca los delimitadores junto al texto sin espacios internos. Usa una barra inversa para escapar signos de puntuación. El código en línea se delimita con acentos graves simples. La referencia y la definición de una nota al pie comparten el mismo ID.
- Usa `-`, `+`, `*` o hasta nueve dígitos y un punto, seguidos de un espacio. Tras una viñeta se admiten `[ ]`, `[x]` o `[X]`. Aplica una sangría de dos o cuatro espacios o un tabulador a elementos consecutivos. En el editor, `Tab` aumenta la sangría y `Shift+Tab` la reduce. La edición puede ajustar la numeración y la sangría.
- Usa números en todos los niveles. En el editor visual, los tres pasos de `Transfer` aparecen como A., B. y C. Los niveles siguientes alternan números y letras. Después de Z viene AA.

## Alineación y HTML en línea

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

El texto se alinea a la izquierda de forma predeterminada. Utiliza `left`, `center` o `right` en `align` o en la propiedad CSS `text-align`. Escribe cada elemento `p`, `h1` a `h6`, `ul` u `ol` en una sola línea, incluidas las etiquetas de apertura y cierre. El texto alineado a la izquierda puede volver a guardarse como Markdown ordinario.

Los bloques alineados y las celdas HTML admiten `br`, `strong`/`b`, `em`/`i`, `del`/`s`/`strike`, `code`, `u`, `mark`, elementos `span` con color o tamaño, `a href` e `img src`. Los atributos y anidamientos no admitidos pueden cambiar al editar. El HTML sin procesar, los scripts y los iframes se muestran como código fuente sin ejecutarse.

### Estilos de texto y espaciado de párrafo

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- Rodea el texto con `<u>` y `</u>` para subrayarlo o con `<mark>` y `</mark>` para resaltarlo. En un `span` puedes indicar `color` en formato `#RRGGBB`, `font-size` con un porcentaje entero de `70%` a `250%` o ambos. El tamaño se calcula en relación con el párrafo o encabezado. Otros lectores pueden omitir estos estilos.
- Pon el comentario opcional `mdharbor-text` en la línea inmediatamente anterior al párrafo, encabezado, lista, cita, aviso o sección plegable. Respeta los espacios y el orden de los campos del ejemplo. `line` acepta un entero de 100 a 240. Usa 150 para un interlineado de 1,5 o 0 para el valor predeterminado. `after` añade de 0 a 48 px debajo del bloque. Para una lista, escribe el comentario una sola vez antes del primer elemento.
- Solo las citas, los avisos y las secciones plegables admiten `;align=center` o `;align=right` al final. Omite este campo para alinear a la izquierda. Para los demás bloques de texto usa las etiquetas HTML anteriores. Si ambos números son 0 y no hay campo de alineación, omite todo el comentario.

## Imágenes y vídeo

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

Escribe cada bloque multimedia en su propia línea. La primera variante es la más compatible con otros visores. Una imagen Markdown dentro de un párrafo aparece como etiqueta. También puedes colocar una imagen en una celda. Escribe la descripción en `alt` y el título opcional en `title`.

Escribe `src` en una sola línea. En `alt` y `title` usa `&#10;` para insertar un salto de línea y `&amp;#10;` para mostrar el texto literal `&#10;`. El editor normaliza los saltos de la descripción a LF y guarda la etiqueta en una sola línea, incluso en las celdas.

En las imágenes, `width=fill` se ajusta al ancho disponible de la página o la celda. `width=auto` usa el tamaño original y `width=420px` fija el ancho en 420 píxeles. En HTML, un valor sin unidad como `width="420"` indica píxeles (1–16384). Incluye `width="100%"` junto a `data-mdharbor-size="fill"` para que otros lectores también aprovechen todo el ancho.

Para definir el tamaño de imágenes en celdas, usa el formato HTML. En una imagen Markdown independiente, añade `px` al valor en píxeles para distinguirlo de un porcentaje.

Escribe el signo `%` (10–300 %, valor predeterminado del 100 %). Para una imagen independiente, la vista previa estándar ajusta el original a un máximo de 420 × 260 px sin ampliarlo. Si mide 420 px de ancho, el 60 % equivale a 252 px. Una imagen pequeña o vertical puede partir de un ancho menor. El modo de porcentaje establece un mínimo de 24 px antes de ajustar la imagen proporcionalmente al espacio disponible. Usa porcentajes para los vídeos.

Las imágenes PNG y JPEG se pueden previsualizar. Las imágenes WebP y GIF conservan el enlace al adjunto y se muestran por nombre de archivo. La vista previa admite hasta 16384 px por lado. Tanto el archivo como los datos de píxeles descodificados tienen un límite de 256 MiB cada uno. También se aplican los límites de importación mediante MCP indicados al principio.

Usa `align` para la posición. En `style`, `margin-left:auto` alinea a la derecha y añadir `margin-right:auto` centra la imagen. El sufijo `{width=60% align=right}` tiene prioridad sobre los atributos de la etiqueta. Cambiar el tamaño o la alineación puede convertir la imagen Markdown a HTML.

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

El editor también acepta imágenes GIF y vídeos MP4, WebM, MOV o M4V. La reproducción depende de los códecs instalados. Usa el editor para estos archivos. Una URL remota no crea un adjunto local.

## Tablas

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

El encabezado y la fila de separación deben tener el mismo número de columnas. `:---` alinea a la izquierda, `:---:` centra y `---:` alinea a la derecha. Usa `\|` para una barra vertical dentro de una celda y `<br>` para un salto de línea. Deja una línea en blanco al final de la tabla.

El comentario opcional `mdharbor-table` va en la línea anterior a la tabla. `width` admite porcentajes de 20 a 100. `fill=2` asigna el ancho libre a la segunda columna. En unidades del editor, `columns` admite de 56 a 1200 y `heights` de 20 a 800. El cero activa el ajuste automático. `cell-align` admite direcciones separadas por comas como `A2:center,B3:right`. `first-row-header` y `first-column-header` admiten `true` o `false`.

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

Al combinar celdas se utilizan los atributos HTML `rowspan` y `colspan`. Evita los solapamientos y omite las celdas cubiertas. Al separar la última combinación, el editor puede restablecer el formato de tabla Markdown original. Las tablas mal formadas, con solapamientos o con demasiados huecos pueden conservarse como código fuente. Mantén los comentarios de diseño generados cuando edites el documento en otra aplicación.

## Enlaces y referencias de Unreal

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

Un pin usa `#function/Nombre/parameter/Pin`. Codifica los dos nombres de reflexión por separado con codificación porcentual. El título sigue siendo legible en Markdown. El enlace solo contiene metadatos y excluye los pines internos u ocultos.

Escribe cada enlace en una línea. Si el destino contiene espacios o paréntesis, enciérralo entre `<` y `>`, como en `[Resumen](<mdharbor-spec:Design (v2)>)`. Una URL HTTP o HTTPS sola en una línea se muestra como enlace en línea y conserva su código original. Sustituye las rutas de ejemplo por los ID reales de documentos, hojas y recursos. Para propiedades expuestas y funciones invocables, usa el selector o `ResolveReference` de MCP. Conserva el destino y la codificación porcentual devueltos. Otros visores pueden mostrar las etiquetas aunque no abran los enlaces de Unreal.

Para mostrar como tarjeta un enlace web, de documento, de hoja o de Unreal, coloca el enlace en una línea propia y añade `<!-- mdharbor:card -->` al final. Sin esa marca, se muestran el icono de cadena y la etiqueta como en una frase. El texto entre corchetes es la etiqueta y el título opcional de Markdown sirve de descripción. Omite la marca en las frases y celdas. La tarjeta se muestra sin acceder al sitio.

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Avisos y secciones plegables

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

Usa `:::note` con `info`, `warn` o `alert`. Cierra con `:::` en su propia línea. Omite `open` para plegar la sección de forma predeterminada. Coloca el resumen antes del contenido.

## Código y diagramas

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

Abre el bloque con al menos tres acentos graves o virgulillas y hasta tres espacios de sangría. Cierra en otra línea repitiendo el mismo carácter al menos tantas veces como al abrir. El nombre opcional del archivo se escribe después del lenguaje y dos puntos. El resaltado de sintaxis integrado reconoce estos identificadores.

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

Con la vista previa opcional instalada y habilitada, `mermaid` y `mmd` muestran diagramas. Sin vista previa se puede seguir editando el código. Las [extensiones](Extending.md) pueden añadir visualizadores y adaptar la importación y la exportación.

## Guardar y volver a importar

El editor visual conserva el código fuente sin modificar cuando es posible. En los bloques editados pueden cambiar los delimitadores, los espacios y el HTML. Comprueba la vista de código si necesitas una sintaxis exacta. La exportación conjunta reúne las hojas publicadas en un archivo con información del documento y encabezados de hoja. Copia los adjuntos referenciados y excluye los borradores privados. Al importar ese archivo se crea una hoja sin recuperar la división original.
