# Guía de uso de MDHarbor

[Descripción general](../../README.md) · [Formatos Markdown](Markdown.md) · [Habilidades del proyecto](Skills.md) · [Unreal MCP](UnrealMcp.md) · [Control de versiones](SourceControl.md)

En Unreal Editor 5.9 abre **Ventana → MDHarbor** o ejecuta `MDHarbor.Open` en la consola del editor. Para abrir un documento concreto añade un espacio y su ID al comando.

En la pantalla inicial vacía, elige **Crear documento** o **Importar Markdown**. Pulsa `F1` para buscar comandos en la **Guía rápida**. La búsqueda de hojas aparece al añadir el primer documento.

Las bibliotecas nuevas se guardan en `MDHarborDocs/`, en la raíz del proyecto. Si solo existe la carpeta anterior, MDHarbor sigue usándola. Si existen ambas, tiene prioridad `MDHarborDocs/`.

## Buscar o crear una hoja

1. Usa **+** sobre el árbol de la izquierda para crear carpetas y documentos. Pasa el puntero sobre una fila para ver la persona responsable y el estado. Haz clic en el título del documento o pulsa `Ctrl+P` para buscar documentos y hojas. Separa las palabras con espacios, elige con las flechas y pulsa `Enter`.
2. Cambia de hoja con las pestañas inferiores. Una línea marca la hoja actual y un punto indica un borrador. Desplaza las pestañas con la rueda o las flechas. El menú de hojas muestra los nombres completos. La carga en segundo plano da prioridad a la última selección. `Esc` o escribir en la hoja anterior cancela el cambio.
3. Durante la edición, pulsa **+** junto a las pestañas y escribe un nombre. Para cambiarlo, haz doble clic en la pestaña, elige **Cambiar nombre** en su menú contextual o pulsa `F2`. `Enter` confirma y `Esc` cancela. Los duplicados generan un aviso. Cancelar el nombre de una hoja nueva conserva la hoja. El cambio de nombre mantiene el ID, la ruta Markdown, el borrador y el historial de edición.

**Esquema** permite saltar a un encabezado. **Relacionados** muestra enlaces, adjuntos e historial. En ventanas estrechas encontrarás más opciones en **…**. Pulsa `Esc` o haz clic fuera de un panel flotante para cerrarlo. El modo de concentración oculta los laterales, las pestañas y el pie de página. Ajusta el zoom del 80 al 150 % abajo a la derecha y pulsa la cifra para restablecerlo. El zoom y la anchura de página se aplican a la ventana. **Ancho total** guarda la anchura de la tabla en la hoja.

### Editar hojas en japonés e inglés

1. Durante la edición, abre **▼** junto a **+** en la barra de pestañas inferior. Elige **Crear hojas en japonés e inglés** e introduce un nombre común como `Signal`. Se añaden `Sheets/Signal.ja.md` y `Sheets/Signal.en.md`. Elige otro nombre si ya existe alguno de los dos archivos o sus borradores.
2. Usa **JA** y **EN** fuera del área de texto para escribir y guardar tú mismo cada traducción en UE. Las hojas tienen borradores e historiales de deshacer independientes. Puedes cambiar el nombre de cada pestaña por separado.
3. También puedes alternar entre hojas existentes si el mismo documento incluye `Name.ja.md` y `Name.en.md` en la misma carpeta. Al abrir un documento, MDHarbor da prioridad al idioma del editor de UE si la primera hoja tiene una traducción en ese idioma. Los enlaces y el historial que indican una hoja concreta siempre abren esa hoja.

### Vista previa rápida

Pulsa `Ctrl+Shift+P` para abrir la hoja actual en una ventana independiente de solo lectura. También puedes hacer clic derecho en una pestaña o documento y elegir **Vista previa rápida**. Repite la operación para comparar varias hojas en paralelo.

La vista previa conserva una copia de la hoja al abrirla. La hoja actual incluye los cambios sin guardar. Las demás se leen del disco. Si editas esa misma hoja en la ventana principal, elige **Ver texto principal** para traer los cambios confirmados una vez, sin guardar. **Ver guardado** o `F5` vuelve a leer el archivo del disco. Solo cambia esta vista previa. Cada ventana tiene su propia búsqueda, su selector de hoja y su ancho de página. Al cerrar MDHarbor se cierran todas las vistas previas.

Selecciona **JA** o **EN** en la parte superior de la vista previa para leer una traducción guardada. Pulsa una referencia a un miembro para ver los detalles en esa misma vista previa. **Buscar referencias** lleva a las apariciones publicadas. La lupa selecciona el recurso en el explorador de contenido. La ventana principal permanece en la hoja que estás editando.

Usa **Volver** (`Alt+←`) y **Adelante** (`Alt+→`) para recorrer las hojas, traducciones y referencias que has visitado. Cada ventana guarda hasta 20 entradas, incluido el borrador tal como estaba al salir de la hoja. Si falla un enlace, se conservan la vista y el historial. `F5` carga la última versión guardada. `Ctrl+F` busca en la vista previa activa. Pulsa `Esc` para cerrar la búsqueda y otra vez para cerrar la ventana.

## Preferencias

Pulsa el engranaje o `Ctrl+,` para abrir las cinco pestañas. `Esc` vuelve al documento.

- En **General y extensiones** puedes ajustar la recarga automática y las extensiones como Mermaid para tu cuenta en este proyecto. Puedes configurar por separado **Buscar actualizaciones al abrir una hoja** y la recarga automática desde el disco.
- En **Apariencia**, elige una de las cuatro paletas. Selecciona un color, escribe un valor como `#126B86` y comprueba la muestra y los avisos de contraste. Pulsa **Aplicar tema** para guardar tus colores en este proyecto.
- En **Habilidades de IA**, pulsa **Comprobar estado**. Revisa los **Archivos** de cada [habilidad](Skills.md) de importación, exportación, Unreal MCP o referencias. Aplica la que necesites a Codex, Claude Code o ambos y abre una sesión nueva. Aquí también puedes activar o desactivar los avisos de actualización al iniciar el editor.
- **Atajos** muestra los comandos integrados y los atajos de las extensiones. Pulsa `F1` para buscar por acción o combinación de teclas, por ejemplo `Ctrl+Shift+7`.
- **Ajustes del proyecto** abre las páginas del complemento para bloques de código y ayudas de edición en los ajustes del proyecto de Unreal. Estos cambios pueden afectar a todo el equipo.

## Escribir en la vista visual

Elige **Editar** o **Editar borrador**, haz doble clic en el texto o usa el lápiz del margen. El selector junto a las pestañas alterna entre la edición visual, **Fuente**, **Dividir** y **Vista previa**. Al dividir una ventana estrecha, el código fuente puede aparecer encima de la vista previa. La vista se actualiza al dejar de escribir. Los bloques intactos conservan el Markdown original. Para controlar el HTML personalizado y los espacios, edita el código fuente.

- Escribe `/` en un párrafo vacío, filtra la lista, usa las flechas y pulsa `Enter`. `Esc` cierra el menú. Al confirmar se borra la consulta. También puedes empezar la línea con `#`, `##`, `###`, `-`, `1.`, `[]`, `- [ ]`, `- [x]` o `>` seguido de un espacio. El texto compuesto con un IME se incorpora al borrador al confirmarlo.
- `/details` inserta una sección plegable. Desde el título, `Enter` o `Tab` pasa al cuerpo y `Shift+Tab` vuelve al título. En el cuerpo, `Enter` inserta una línea y `Ctrl+Enter` pasa al párrafo siguiente. El triángulo cambia la vista actual. **Abrir de forma predeterminada** define el estado guardado.

### Ajustar el formato del texto y el espaciado

- Arrastra o usa `Shift` con las flechas para seleccionar varios párrafos y elementos de lista. La barra de formato aparece junto a la selección o en la parte superior si falta espacio. Sin selección, `Ctrl+B` y `Ctrl+I` afectan al texto que escribas a continuación. Al cerrar `**negrita**`, `*cursiva*` o `~~tachado~~` se aplica el estilo.
- Haz clic derecho en el texto o pulsa `Shift+F10` y abre **Formato del texto**. Usa `↑` y `↓` para elegir, `→` para abrir un submenú, `←` para volver, `Enter` para aplicar y `Esc` para salir.
- Selecciona unas palabras y cambia **Tamaño del texto** al 130 %. El 100 % restablece el tamaño del párrafo o encabezado. **Borrar formato** quita los estilos de la selección y conserva los enlaces y encabezados.
- En **Interlineado y espaciado de párrafo**, prueba con un interlineado de 1,5 y 8 px después del bloque. El ajuste afecta a todo el bloque, lo que incluye todos los elementos de una lista. También puedes seleccionar varios bloques para cambiar la alineación o elegir **Restablecer espaciado**.

### Mover un elemento junto con sus subelementos

- Haz clic en **…** junto al elemento o haz clic derecho en su marcador. Al pulsar la casilla cambias el estado de la tarea. Cambiar el marcador o completar tareas desde el menú solo afecta a las filas seleccionadas.
- En listas numeradas y de viñetas, `Tab` anida el elemento bajo el anterior y `Shift+Tab` lo sube un nivel. El primero necesita un elemento anterior para poder anidarse. El segundo nivel se muestra como A., B., C. y conserva los marcadores numéricos en Markdown.
- Coloca el cursor en el elemento principal. `Alt+↑` y `Alt+↓` lo mueven entre elementos del mismo nivel y `Ctrl+D` lo duplica. Al mover, duplicar o aplicar sangría se incluyen los subelementos. **Añadir elemento debajo** crea otro elemento del nivel principal después del último subelemento.
- En una tabla, `Tab` cambia de celda. Usa **Aumentar sangría** y **Reducir sangría** en el menú del elemento para cambiar su nivel.

### Mover o intercambiar bloques completos

- Sitúa el puntero en el margen izquierdo. Pulsa **+** para insertar debajo. Haz clic en el asa de puntos para seleccionar el bloque entero o arrástrala hasta la línea de inserción para moverlo. Con `Shift+clic` en otra asa amplías la selección hasta ese bloque. Pulsa `Ctrl+A` dos veces para seleccionar todos los bloques de la hoja.
- Si el destino está lejos, haz clic derecho en el asa y abre **Mover o intercambiar**. Elige el principio o el final de la hoja, o bien **Mover antes de…** o **Mover después de…**. Busca el bloque por número, tipo o una palabra de la vista previa. Selecciona el resultado para mover los bloques.
- Prueba a seleccionar dos bloques consecutivos y elige **Intercambiar con otros 2 bloques…** en el mismo menú. Selecciona la otra pareja por sus números. Los intervalos deben tener la misma longitud y no solaparse. Los bloques intermedios se quedan en su lugar. `Ctrl+Z` deshace el intercambio.

### Crear y editar enlaces con Ctrl+K

- Al pegar una URL HTTP o HTTPS se inserta un enlace en el texto, incluso en una línea vacía o en una celda. Selecciona primero el texto que quieras usar como etiqueta. El título se sugiere a partir de la URL sin consultar el sitio.
- Selecciona texto o sitúa el cursor en un enlace y pulsa `Ctrl+K`. Elige **En línea** o, si está disponible, **Tarjeta** para crear un bloque independiente. También puedes crear una tarjeta con `/linkcard`. El lápiz permite editar el título y la descripción.
- Pulsa `Ctrl+Shift+K` para quitar el enlace sin perder la etiqueta. `Ctrl+Z` deshace el cambio.

### Importar Markdown y recursos multimedia

Importa archivos `.md` o `.markdown` en UTF-8 o UTF-16 con BOM. Para archivos mayores de 8 MiB, el editor pide confirmación. Puedes cancelar durante la carga. Coloca las imágenes en `Attachments/` junto al archivo, por ejemplo `![Flujo](Attachments/flow.png)`. Consulta la [sintaxis y los ejemplos](Markdown.md) de alineación, imágenes HTML y tablas.

Usa [`mdharbor-import`](Skills.md) en Codex o Claude Code. Con [Unreal MCP](UnrealMcp.md), revisa primero el destino y los adjuntos. Usa `-AppendTo` con el ID de documento para añadir una hoja. Aplica el plan revisado con `-Plan $plan -Apply` y agrega `-IncludeAttachments` para las imágenes. Para corregir un fragmento, pasa a `PatchSheet` la revisión de `ReadSheet` y contexto suficiente para obtener una sola coincidencia.

- Suelta imágenes o vídeos sobre la línea entre párrafos. Una pulsación de `Ctrl+Z` deshace el grupo. En el código fuente los archivos se insertan en el cursor o después de la selección. Los adjuntos permanecen en el borrador hasta guardar.
- Pega con `Ctrl+V` una imagen copiada en el Explorador o usa `/image`. Sustituye al párrafo vacío o aparece debajo del actual. También puedes colocar imágenes en celdas.

### Ajustar el tamaño y la posición de una imagen

- Selecciona una imagen. Los botones de alineación y **Ajustar al ancho** de la barra de herramientas se aplican al instante cuando están visibles. Arrastra un tirador lateral o una esquina inferior y suéltalo para confirmar el tamaño. Al arrastrar desde **Ajustar al ancho** o **Tamaño original** se fija el ancho en píxeles. `Esc` cancela el arrastre.
- Haz clic derecho en la imagen o abre **Imagen** para editar la ruta, la descripción, el ancho y la alineación a la vez. `Tab` cambia de campo. **Aplicar** o `Enter` confirma todos los cambios y carga la imagen nueva. `Ctrl+Z` los deshace en un paso. Antes de confirmar, pulsa **Cancelar** o `Esc`, o haz clic fuera para descartarlos.
- Escribe la ruta de la imagen en una sola línea. Usa `Shift+Enter` en **Descripción** para insertar un salto o pega varias líneas. Para ver la imagen en el editor, usa PNG o JPEG. Con WebP y GIF se conserva el enlace y se muestra el nombre del archivo.
- **Ajustar al ancho** sigue el ancho de la página o de la celda. **Tamaño original** usa las dimensiones del archivo. Escribe `320px` para fijar el ancho (1–16384 px) o `60%` para escalar la vista previa estándar (10–300 %). Si la vista previa mide 420 px de ancho, el 60 % son 252 px. En vistas estrechas, la imagen se reduce sin perder las proporciones y se conserva el tamaño solicitado.
- Las imágenes que añades, incluso en una celda, pertenecen al borrador hasta que guardas. Abre **Imágenes del borrador** y elige **Guardar hoja e imágenes**. Comparte el archivo Markdown guardado y `Attachments/` manteniendo sus rutas relativas o comparte la carpeta exportada completa. **Exportar versión guardada** omite los borradores. Si una imagen temporal ha cambiado fuera del editor, se detiene el guardado y se conserva el borrador. Vuelve a insertar esa imagen.

### Activar las vistas previas de Mermaid

Pulsa el engranaje y abre **Preferencias** → **General y extensiones**. Activa o desactiva Mermaid para tu perfil. El enlace de configuración del diagrama abre las mismas preferencias. `/mermaid` inserta un bloque de código. Los bloques `mermaid` y `mmd` se pueden leer y editar aunque la representación esté desactivada.

1. Usa **Instalar desde la caché**, selecciona el archivo original `mermaid-11.14.0.tgz` con **Elegir archivo .tgz…** o elige **Instalar Mermaid…** y autoriza la descarga desde `registry.npmjs.org` si la caché está vacía. Abrir una página no inicia ninguna descarga.
2. En Windows también puedes hacer doble clic en [Install-Mermaid.bat](../../Install-Mermaid.bat). Comprueba los archivos instalados y la caché local de npm antes de ofrecer la descarga. Para instalar sin conexión, arrastra el archivo comprimido sobre el archivo por lotes. El archivo por lotes da prioridad a PowerShell 5.1, incluido en Windows. Solo si falta, usa PowerShell 7 instalado para todo el sistema. No se necesita Node.js.
3. Ejecuta `.\Install-Mermaid.bat -Check -NoPause` para comprobar sin escribir. Tras una instalación externa, elige **Volver a comprobar** en preferencias. Si falla la verificación, mueve el archivo distinto, `LICENSE` o `mermaid.min.js` de `Resources/ThirdParty/mermaid/`, fuera del complemento para conservarlo antes de reintentar. Consulta los [avisos de terceros](ThirdParty.md).

Antes de ejecutar un script descargado, comprueba su procedencia y revisa la firma y el estado de bloqueo en las propiedades del archivo. `RemoteSigned` solo se aplica al proceso secundario. Mantén la directiva de ejecución del sistema sin cambios.

Si falta un diagrama, lee el aviso junto al código. **Abrir ajustes de extensiones** permite activar Mermaid o instalar el motor de renderizado. Al editar, haz clic en el número de línea de un error de sintaxis para ir al problema. Si la vista previa no se inicia, elige **Reintentar**.

Si hay un error de sintaxis, se mantiene el último diagrama válido. Corrige el código para volver a dibujarlo. Los navegadores de diagramas fuera de pantalla se liberan tras una espera. Inicia UE con `-NoMDHarborMermaid` para desactivar la representación durante la sesión.

## Trabajar con tablas

En **Tabla**, elige filas y columnas contando el encabezado. Las flechas ajustan la cuadrícula, `Space` alterna el ancho completo y `Enter` inserta la tabla. Para una tabla pequeña usa `/table`.

### Selecciona cuatro celdas

1. En una tabla con al menos tres filas y tres columnas, haz clic en `B2` y escribe. Pulsa **Seleccionar** o `Esc` para terminar de escribir. **Editar** vuelve a la edición del texto.
2. Arrastra de `B2` a `C3`. La dirección `B2:C3` abarca cuatro celdas. Una línea en el borde de los encabezados indica su posición. Un encabezado con fondo de color señala que has seleccionado toda la fila o columna.
3. Usa **Fila** para las filas 2 y 3, **Columna** para las columnas B y C o **Celda** para las cuatro celdas. En una ventana estrecha, abre **Celda** para encontrar más acciones.

Para conservar la cuadrícula, elige **Celda** → **Borrar solo el contenido** o pulsa `Delete`. Si eliminas filas o columnas con una selección parcial, el área afectada se marca en rojo y se indica cuántas celdas se eliminarán fuera de la selección. Vuelve atrás, revisa el área con **Seleccionar antes las filas completas** o confirma con **Eliminar filas completas**. Las columnas funcionan igual.

Aunque selecciones filas o columnas completas, la tecla `Delete` solo borra el contenido. El comando de eliminación del menú de filas o columnas elimina las filas o columnas seleccionadas sin pedir confirmación. Si una celda combinada amplía la selección a otras filas o columnas, tendrás que confirmar la eliminación. `Ctrl+Z` deshace el cambio.

### Desplazarse, ordenar e introducir datos

- Haz clic para escribir y usa `Tab` o `Shift+Tab` para avanzar o retroceder. En la última celda de una tabla sin ordenar, `Tab` añade una fila. Debajo de la tabla encontrarás **Añadir fila** y **Añadir columna**. `Enter` confirma y baja saltando combinaciones verticales hasta la última fila. En una lista o código añade una línea. `Shift+Enter` inserta un salto de línea y `Ctrl+Enter` al escribir añade una fila.
- `Esc` selecciona la celda. Muévete con las flechas y amplía la selección con `Shift+flechas`, arrastrando o con `Shift+clic`. `Enter` o `F2` reanuda la edición. Deshacer y rehacer regresan a la celda modificada. `Delete` borra solo valores. `Ctrl+G` acepta `B38`, `B2:D8`, `A:C` y `2:8`, incluso con caracteres de ancho completo, en el orden visible.
- Arrastra sobre los números de fila o las letras de columna para seleccionar, incluso si ya están seleccionados. Para moverlos, arrastra el tirador de puntos junto al número o la letra y suéltalo en un destino visible. Haz clic derecho para duplicar o eliminar. Antes de mover o quitar un encabezado protegido, desactiva el ajuste de encabezado en **Fila** o **Columna**.
- La primera fila puede permanecer visible. En tablas anchas elige **Usar primera columna como encabezado**. Los encabezados que ocupan más del 30 % de la zona visible no se fijan. `Shift+rueda` desplaza horizontalmente. `PageUp` y `PageDown` desplazan en vertical, con `Shift` para ampliar.
- Las flechas del encabezado alternan entre orden ascendente, descendente y original. Elemento 2 precede a Elemento 10. Los blancos van al final. La ordenación solo afecta a la vista. Antes de modificar la estructura de las filas, combinar celdas, intercambiar valores o añadir filas con el relleno, elige **Restaurar orden original** o **Aplicar este orden**. Esta última opción escribe el orden visible en la hoja. `Ctrl+Z` recupera la vista ordenada.
- Selecciona dos o más números para ver cantidad, suma y media. Se excluyen encabezados, blancos y textos con unidades.
- La búsqueda resalta la celda combinada completa e indica la línea coincidente. Selecciona el resultado o pulsa `Esc` al editar para trabajar en esa celda. Revisa las sustituciones masivas de tablas HTML en el código fuente.

### Insertar y mover

- Pasa el puntero por **+** junto al número de fila o la letra de columna para ver la línea de inserción. Haz clic para insertar debajo o a la derecha. Mantén pulsada `Shift` para insertar encima o a la izquierda. Aunque selecciones varias filas, **Fila** → **Insertar 1 fila debajo** añade solo una. Para añadir tantas como hayas seleccionado, elige la opción que muestra esa cantidad. **Columna** → **Insertar 1 columna a la derecha** o `Ctrl+Shift+J` añade una columna.
- Selecciona una celda, incluso si está combinada. **Añadir** o `Ctrl+Shift+M` agrega un elemento al final, por ejemplo una imagen, sin reemplazar el texto. Durante la edición se inserta debajo del elemento actual.
- Con las celdas seleccionadas, `Shift+Space` selecciona todas las filas que atraviesa el intervalo, `Ctrl+Space` las columnas y `Ctrl+Shift+Space` la tabla entera. Mueve las filas con `Alt+Shift+↑/↓` y las columnas con `Alt+Shift+←/→`.

### Intercambiar dos intervalos por dirección

1. En una tabla con al menos cinco columnas y seis filas, selecciona `B2:C3`. Abre **Intercambiar** → **Elegir destino…**.
2. Escribe solo la dirección de la celda superior izquierda del destino, `D5` o `Ｄ５`. En la vista previa, comprueba que el origen `B2:C3` y el destino `D5:E6` ocupen dos filas y dos columnas cada uno.
3. Elige **Intercambiar** o pulsa `Enter` para intercambiar los valores. Cada celda conserva su alineación. `Esc` cancela antes de confirmar y `Ctrl+Z` deshace el intercambio después.

Para una celda o una selección parcial, también puedes arrastrar los puntos de la celda superior izquierda hasta un destino visible. Para mover filas o columnas enteras, usa los puntos del encabezado. En ambos métodos de intercambio, los dos intervalos deben caber en la misma tabla y evitar las celdas combinadas. Los encabezados no se pueden intercambiar con los datos.

### Combinar y separar celdas

1. Selecciona un rectángulo como `B2:C3` y pulsa **Combinar**. Separa los encabezados del cuerpo. Los valores se unen en líneas de izquierda a derecha y de arriba abajo. La región funciona como una sola celda.
2. **Separar** recupera las posiciones si se conserva el número de líneas. Si cambia, el contenido queda en la celda superior izquierda. El menú contextual de un intervalo permite separar varias combinaciones. Se usan los atributos HTML `rowspan` y `colspan`. Tras la última separación, una tabla compatible recupera la sintaxis de barras verticales. Las superposiciones o las tablas que requieren más de 2048 celdas vacías adicionales conservan el HTML original.

### Ajustar filas, columnas y tablas

- Arrastra un borde o las líneas diagonales de la esquina inferior derecha. Selecciona varias filas o columnas enteras para ajustarlas juntas. Haz doble clic en un borde para recuperar el tamaño automático.
- En **Tamaño**, elige el 25 %, 50 %, 75 % o 100 % de ancho de tabla, fija los anchos actuales en píxeles o asigna el espacio restante a una columna. Pulsa otra vez el botón de ancho completo para recuperar el anterior. También puedes igualar anchos, ajustar las filas a la más alta seleccionada o introducir medidas exactas.
- El ancho de la tabla se mide en porcentaje y el ancho de las columnas y el alto mínimo de las filas en píxeles. `Tab` cambia de campo sin confirmar. `Enter` o **Aplicar** confirma todos los campos a la vez. Un solo `Ctrl+Z` deshace el cambio. `Esc`, **Cancelar** o un clic fuera del panel descarta los cambios pendientes.

### Rellenar celdas o continuar una serie

- El controlador de relleno se oculta mientras escribes. Pulsa `Esc` para seleccionar la celda. Escribe `Paso01` en B2 y `Paso02` justo debajo en B3. Selecciona ambas celdas y arrastra el cuadrado de la esquina inferior derecha hasta la celda vacía B4 para obtener `Paso03`. Para una serie horizontal, empieza con dos celdas contiguas de la misma fila. Los valores que se sobrescribirán aparecen resaltados como advertencia. Revisa el último valor y las filas y columnas añadidas. Mantén `Ctrl` al soltar para repetir o pulsa `Esc` para cancelar. Un doble clic rellena huecos según los datos vecinos y se detiene antes de valores existentes. Arrastrar puede reemplazarlos.
- En **Rellenar**, comprueba el origen, el destino y la cantidad de reemplazos. Con una fila, **Copiar desde arriba** usa la fila inmediatamente superior. Con varias, **Copiar la primera fila hacia abajo** usa la primera fila de datos seleccionada. Las columnas se copian igual, de izquierda a derecha. Si el destino tiene valores y celdas vacías, abre el comando de copia y elige **Rellenar solo las vacías** para conservar los valores.
- Al rellenar hacia la derecha desde una columna completa, se conserva la fila de encabezado. Los orígenes vacíos no borran los valores existentes. Al seleccionar `B2:C3`, `Ctrl+D` copia al instante B2:C2 en B3:C3 y `Ctrl+R` copia B2:B3 en C2:C3. Abre **Rellenar** para revisar los reemplazos antes de copiar.
- **Rellenar** también admite decimales y dígitos de ancho completo. Los enlaces y códigos con anchos de dígito mezclados se repiten tal cual. `Ctrl+Enter` rellena un intervalo seleccionado. Si contiene celdas ocupadas y vacías, al principio se seleccionan solo las vacías. Revisa el recuento antes de aplicar. Los encabezados se conservan. Se deshace en un paso.

### Intercambiar datos con una hoja de cálculo

Pega un rectángulo de al menos 2 × 2 valores separados por tabuladores en un párrafo vacío para crear una tabla con encabezado. Si pegas en una celda, esta será la esquina superior izquierda y se añadirán filas o columnas si hacen falta. Un intervalo menor se repite si encaja exactamente. Usa `Ctrl+C`, `Ctrl+X` y `Ctrl+V` con intervalos. **Celda** → **Copiar toda la tabla (tabuladores)** copia toda la tabla en el orden visible con Markdown. El menú contextual permite copiar solo el texto visible.

Separa las combinaciones antes de cruzarlas al pegar varias celdas o rellenar. Puedes pegar un valor en una única celda combinada seleccionada. La tabla ampliada admite hasta 2048 celdas, el pegado 524 288 caracteres y el relleno 1 048 576 caracteres generados.

## Conectar documentos con Unreal

- En el explorador de contenido, haz clic derecho sobre los recursos. En **MDHarbor**, elige **Abrir documento relacionado** y selecciona la hoja y la línea para ir al párrafo o celda correspondiente, incluidos los borradores.
- Con **Insertar un enlace o crear un documento** puedes usar la hoja actual, elegir otra o crear un documento a partir de la selección. Se reutilizan los enlaces existentes. Si eliges un único recurso compatible, **Enlazar propiedad o función…** te permite elegir el miembro antes que el destino.
- Arrastra recursos, pega una referencia copiada o usa `Ctrl+Shift+A` o `/asset`. Usa `/spec` para enlazar un documento o una hoja. Selecciona texto y pulsa `Ctrl+K` para mantenerlo como etiqueta. Dentro de una celda, selecciona parte del texto o pulsa `Esc` para enlazar la celda simple entera. Abre el enlace con un clic al leer y con `Ctrl+clic` al editar. **Relacionados** enumera referencias y localiza recursos en el explorador de contenido.
- Usa `/reference`, `/class`, `/property` o `/function`. Elige un tipo C++ nativo, un Blueprint o un Data Asset. Busca por nombre visible, declaración o categoría entre las propiedades visibles o editables, los despachadores expuestos y las funciones invocables. Abrir la referencia muestra la declaración y firma sin ejecutar la función. **Buscar referencias** localiza otras hojas y líneas. Para abrir definiciones C++ configura el editor de código.
- `Esc`ribe `/parameter` o `/pin` y elige el propietario, la función y una entrada, una salida o un valor de retorno visible. En la lista de miembros, usa **Pines** junto a la función. Esc recupera la búsqueda anterior. Desde un parámetro puedes ver su función o propietario. La búsqueda de referencias se limita a ese pin.
- `[Actor.GetActorLocation()](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)` conserva su etiqueta en Markdown convencional. Las celdas combinadas usan enlaces HTML. Al cambiar nombres se respetan las etiquetas propias. Se ignoran comentarios y ejemplos de código. Eliminar un recurso deja el enlace. Repáralo con **Elegir destino**. Los antiguos enlaces rotos no bloquean otros cambios. Los nuevos permanecen en el borrador hasta su corrección.

### Mostrar referencias de Unreal en el texto o como tarjetas

En la vista de lectura, las referencias de UE en párrafos y tablas usan el nombre visible disponible para los identificadores generados. Se conservan las etiquetas personalizadas. Durante la edición y en el archivo Markdown se mantienen los identificadores originales. Pasa el cursor por encima para consultar el nombre visible disponible, el tipo o la firma y el destino. Cuando la referencia ocupa una línea completa, se muestra primero el nombre visible de UE y después la etiqueta personalizada, si la hay. MDHarbor usa los metadatos disponibles sin cargar el recurso para buscar su nombre.

Si la referencia ocupa toda una línea, elige **Mostrar como tarjeta de enlace** para mantener visibles el tipo y la ruta. Durante la edición, **Convertir en enlace en el texto** quita la marca `<!-- mdharbor:card -->` del final de la línea. En lectura y en la vista previa rápida, el cambio es temporal. Este ejemplo muestra las etiquetas del actor en una tarjeta.

```md
[Identification tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Guardar, comparar y sincronizar

El borrador se guarda tras medio segundo de pausa, cada cinco segundos de escritura continua y al cambiar o cerrar una hoja. **Salir de edición** vuelve a la lectura y conserva el borrador. **Descartar borrador…** solicita confirmación antes de eliminarlo. **Guardar** publica solo la hoja actual, sus adjuntos y metadatos, y vuelve a la lectura. Guarda los cambios de **Detalles del documento** antes de salir, pues son independientes del borrador del texto.

Abre **… → Actualizar archivos**. En lectura, `F5` vuelve a cargar el archivo local. Al editar, comprueba el archivo y ofrece una comparación si ha cambiado. **Buscar actualizaciones** no descarga archivos. **Salir de edición** conserva el borrador. Guárdalo o descártalo antes de obtener la última versión.

En preferencias, activa **Recargar los cambios externos automáticamente** para actualizar la vista de lectura cuando cambien los archivos. Si otra ventana cambia o elimina el borrador, el guardado automático se detiene. Abre **Comparar**. A la izquierda está la versión del disco y a la derecha tu texto. Copia lo necesario antes de elegir **Descartar mis cambios y volver a cargar**. Vuelve a comparar si el archivo cambia mientras el cuadro está abierto. **Volver** conserva tu texto.

Con el control de versiones conectado, MDHarbor comprueba si hay novedades al abrir una hoja. Si cambias de pestaña rápidamente, comprueba la última hoja seleccionada. La opción **Preferencias → General y extensiones → Buscar actualizaciones al abrir una hoja** está activada de forma predeterminada.

La flecha hacia abajo indica una actualización y el aviso señala un conflicto. Consulta el estado en **Relacionados → Control de versiones** o pulsa **Buscar actualizaciones** para volver a comprobarlo. Git compara con el último estado obtenido de la rama de seguimiento. Para incluir los commits más recientes, ejecuta primero un fetch en tu cliente de Git. La comprobación automática no muestra notificaciones. Si no se ha podido verificar el estado, haz una comprobación manual para ver los detalles.

Perforce comprueba los archivos incluidos en la `View` del cliente y ya sincronizados con tu espacio de trabajo. Si la ruta contiene `*`, `#`, `@`, `%` o `...`, comprueba y sincroniza el archivo desde el cliente de Perforce.

Con Perforce o Subversion, termina la edición y resuelve los borradores antes de usar **Obtener última versión**. Solo se actualiza el archivo Markdown actual. Con Git y otros proveedores, sincroniza desde tu cliente y pulsa `F5`. Consulta el [control de versiones](SourceControl.md) para sincronizar el proyecto. Dentro de `MDHarborDocs/`, comparte `spec.json`, `Sheets/*.md` y los adjuntos definitivos de `Attachments/`. Mantén `.mdharbor_drafts/` en local. Al borrarlo podrías perder trabajo y archivos temporales.

La ventana puede recuperar el historial de hasta ocho hojas recientes si coincide el texto. Los conflictos, el procesamiento multimedia, los archivos grandes o cerrar la ventana pueden impedirlo.

## Atajos de teclado

Los ejemplos usan los nombres de tecla de Windows. En macOS, sigue las indicaciones de `Cmd` del editor. Los menús, la ayuda emergente y la guía usan las mismas etiquetas de teclas. Pulsa a la vez las teclas unidas con `+`. Las barras separan alternativas o acciones en el orden indicado. La acción depende del control activo. En las tablas, seleccionar celdas y escribir en una celda son modos distintos.

| Teclas | Acción |
| --- | --- |
| `F1` / `Ctrl+,` | Buscar atajos o abrir las preferencias |
| `Ctrl+P` | Buscar un documento o una hoja |
| `Ctrl+Shift+P` / `Ctrl+Shift+E` | Abrir una vista previa independiente o empezar a editar |
| `Ctrl+\` | Mostrar u ocultar el árbol de documentos |
| `Ctrl+Shift+O` | Mostrar u ocultar el esquema |
| `Ctrl+Shift+L` | Alternar el modo de concentración |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Acercar, alejar o restablecer el zoom |
| `Alt+←` / `Alt+→` | Atrás o adelante |
| `Ctrl+PageUp` / `Ctrl+PageDown` | Hoja anterior o siguiente |
| `Ctrl+E` | Alternar el código fuente y recuperar la selección si texto y posición coinciden |
| `Ctrl+Shift+1` / `Ctrl+Shift+2` | Alternar el ancho de página o dividir la vista entre el origen y la vista previa |
| `F5` | Recargar o comparar |
| `Ctrl+F` / `Ctrl+H` / `Ctrl+Shift+F` | Buscar, reemplazar o buscar en todo el documento |
| `Enter` / `Shift+Enter` / `Esc` | En la búsqueda, siguiente, anterior o cerrar. `F3` y `Shift+F3` también navegan |
| `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z` | Deshacer, rehacer o atajo alternativo para rehacer |
| `Ctrl+B` / `Ctrl+I` / `Ctrl+Shift+X` | Negrita, cursiva o tachado |
| `Ctrl+Shift+B` | Activar o desactivar el código en línea |
| `Ctrl+U` / `Ctrl+Shift+H` | Subrayar o resaltar |
| `Ctrl+Shift+\` | Borrar el formato del texto seleccionado en el editor visual |
| `Shift+F10` | Abrir el menú contextual de un campo de texto |
| `Ctrl+K` / `Ctrl+Shift+K` | Editar un enlace o quitarlo conservando el texto con formato |
| `Ctrl+Shift+C` | Copiar la selección como Markdown |
| `Ctrl+↑` / `Ctrl+↓` / `Ctrl+Home` / `Ctrl+End` | Ir por párrafos, al inicio o al final. Mantén `Shift` para seleccionar |
| `Alt+↑` / `Alt+↓` / `Ctrl+D` | Subir, bajar o duplicar un párrafo o elemento de lista |
| `Ctrl+Alt+0` / `Ctrl+Alt+1` / `Ctrl+Alt+2` / `Ctrl+Alt+3` | Cuerpo o encabezados de nivel 1 a 3 |
| `Ctrl+Shift+7` / `Ctrl+Shift+8` / `Ctrl+Shift+9` | Lista numerada, de viñetas o de tareas |
| `Enter` / `Shift+Enter` / `Ctrl+Enter` | Dividir el párrafo, insertar un salto de línea o añadir un párrafo |
| `Shift+↑` / `Shift+↓` / `Alt+↑` / `Alt+↓` | Desde un asa, ampliar o mover la selección |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+D` / `Ctrl+V` | Copiar, cortar, duplicar o sustituir los bloques por Markdown |
| `Delete` / `Esc` | Eliminar los bloques o anular la selección |
| `Tab` / `Shift+Tab` / `Enter` | En el código fuente, sangrar, quitar sangría o continuar una lista o cita. `Enter` en un elemento vacío termina la lista |
| `Ctrl+G` / `F2` | Ir a un intervalo o editar la celda. `F2` cambia el nombre de la pestaña |
| `Ctrl+Space` / `Shift+Space` / `Ctrl+Shift+Space` | Seleccionar todas las columnas del intervalo, todas sus filas o toda la tabla |
| `Ctrl+D` / `Ctrl+R` | Copiar al instante hacia abajo o a la derecha. Para revisar los reemplazos antes de copiar, usar **Rellenar** |
| `Alt+Shift+←` / `Alt+Shift+→` / `Alt+Shift+↑` / `Alt+Shift+↓` | Mover columnas o filas |
| `Ctrl+Shift+J` / `Ctrl+Shift+M` | Insertar una columna a la derecha o añadir contenido en una celda |
| `Ctrl+Shift+Enter` | Insertar un párrafo debajo de la tabla |
| `Ctrl+S` | Guardar la hoja actual y volver a la lectura |

[Ampliar el editor](Extending.md) · [Localización](Localization.md) · [Ejecutar pruebas](Testing.md)
