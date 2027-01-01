# Control de versiones y cambios externos

[MDHarbor](../../README.md) · [Guía del editor](Guide.md) · [Formatos de Markdown](Markdown.md) · [Pruebas](Testing.md)

## Qué archivos compartir

Las bibliotecas nuevas se guardan en `MDHarborDocs/`, en la raíz del proyecto. Si solo existe la carpeta anterior, MDHarbor sigue usándola. Si existen ambas, tiene prioridad `MDHarborDocs/`. Ejecuta los ejemplos desde la raíz del proyecto y adapta la ruta a la carpeta que utilices.

Incluye en el mismo cambio `spec.json`, `Sheets/*.md` y los archivos de `Attachments/` a los que se hace referencia. Añade `.mdharbor_folder.json` para compartir el orden de las carpetas y `.mdharbor_templates/` para las plantillas comunes. Revisa las reglas de exclusión con tu equipo.

Conserva en local `.mdharbor_drafts/`, `.mdharbor_cache/`, `.tmp/`, los archivos `*.lock` de la raíz de la biblioteca y los temporales `.mdharbor-*.writing` y `.mdharbor-*.backup`. Las reglas no afectan a los archivos que ya están bajo control de versiones.

## Revisar cambios en JSON

El editor guarda en UTF-8, con saltos de línea LF y dos espacios de sangría por nivel. Cada campo y cada elemento de una matriz ocupa una línea propia. Los objetos y las matrices vacíos conservan su forma compacta. Abrir un manifiesto antiguo de una sola línea no cambia su formato.

Para actualizar los archivos existentes, termina de editar y habilita la escritura de los archivos necesarios en tu cliente. Ejecuta [el script de formato](../../.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1) con Windows PowerShell 5.1 o PowerShell 7 desde la raíz del proyecto. Revisa las rutas en la primera ejecución. Ejecuta la segunda variante con `-Apply` para aplicar los cambios. Revisa las diferencias de formato por separado de los cambios de contenido.

```powershell
$format = './Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
& $format -Root ./MDHarborDocs
& $format -Root ./MDHarborDocs -Apply
```

El script comprueba todos los metadatos de documentos publicados, carpetas y plantillas antes de escribir. Vuelve a comprobar cada archivo justo antes de sustituirlo. Mantiene el orden de las claves, las secuencias de escape, la notación numérica, los campos personalizados y la presencia o ausencia de BOM UTF-8. Si se interrumpe, revisa lo que ya se haya aplicado antes de volver a ejecutarlo. El Markdown, los adjuntos, los borradores y la caché se conservan intactos.

## Git y Perforce

Al inicializar la biblioteca, el editor añade las reglas que falten a `MDHarborDocs/.gitignore` y al archivo local de exclusiones de Perforce. Conserva los comentarios, las líneas existentes y los archivos con nombres anteriores. Vuelve a abrir el proyecto tras cambiar la configuración del cliente.

- El editor busca desde `MDHarborDocs/` hacia las carpetas superiores. Tiene prioridad el archivo más cercano con el nombre indicado por `P4CONFIG` que defina `P4IGNORE`. También se consultan el entorno del proceso, la configuración de Perforce en Windows y `P4ENVIRO`.
- Si hay varios nombres separados por punto y coma, se da preferencia a un nombre local seguro que ya se use cerca. Sin configuración, el editor adopta la convención de la carpeta superior más próxima, `.p4ignore` o `p4ignore.txt`. En un espacio de trabajo nuevo usa `.p4ignore`. Puedes usar nombres locales como `.p4ignore.local` o `team.ignore`.
- El editor evita escribir automáticamente en rutas absolutas, referencias a carpetas superiores, subcarpetas y tipos de archivo inseguros. Si solo usas listas externas o de solo lectura, añade las reglas en la configuración de tu cliente. El plugin no modifica archivos de carpetas superiores.

Ejecuta el comando de tu cliente para ver la regla que se aplica. En el archivo de Perforce, usa patrones de directorio como `/.mdharbor_drafts/`.

```powershell
git check-ignore -v -- MDHarborDocs/.mdharbor_drafts/Sample/Sheet.json
p4 -d (Resolve-Path -LiteralPath ./MDHarborDocs).Path ignores -i -v .mdharbor_drafts/Sample/Sheet.json
```

## Subversion y Mercurial

Al inicializar `MDHarborDocs/`, el editor comprueba en segundo plano la copia de trabajo más cercana. No hace falta ejecutar un script de configuración. Si varios sistemas comparten la raíz, revisa las reglas manualmente. El editor no contacta con el servidor ni realiza commits para configurar estas exclusiones.

- En Mercurial, el editor añade reglas limitadas a esta biblioteca al archivo `.hgignore` de la raíz del repositorio. Conserva las reglas y directivas de sintaxis existentes.
- En un directorio bajo Subversion, un cliente `svn` local reconocido añade las entradas que faltan a la propiedad `svn:ignore`. Esta propiedad solo cubre los elementos directos. Revisa los archivos temporales de las subcarpetas por separado. En Windows se admiten las instalaciones estándar en Program Files, como TortoiseSVN con sus herramientas de línea de comandos. Linux usa `/usr/bin/svn`. Si no hay un cliente compatible, define la propiedad con tu cliente SVN. Tras corregir los permisos, usa **Recargar lista** para volver a intentarlo.

## Recargar una hoja con seguridad

- Abre **Preferencias** con el engranaje y activa o desactiva **Recargar los cambios externos automáticamente**. En modo de lectura, una hoja sin cambios locales se actualiza tras una breve pausa en la escritura de archivos. Los borradores y las ediciones en curso quedan protegidos.
- Abre **… → Actualizar archivos** en la ventana principal. En lectura, **Recargar del disco** o `F5` vuelve a leer el archivo local. Al editar, **Comparar con el archivo local** o `F5` abre una comparación solo si el archivo ha cambiado. Si no hay cambios, aparece un aviso. Se conserva lo que has escrito.
- En una [vista previa rápida](Guide.md), `F5` muestra la versión guardada solo en esa ventana. Para consultar los cambios sin guardar de la misma hoja, elige **Ver texto principal**.
- La actualización automática solo indexa documentos registrados. Para incorporar archivos Markdown sueltos, usa el botón de recarga situado bajo el árbol de documentos. Cuando la lista está vacía, muestra **Recargar lista**.

## Comprobar si hay cambios en una hoja

Cuando el control de versiones está conectado, MDHarbor busca actualizaciones al abrir una hoja. Si cambias de pestaña varias veces en poco tiempo, comprueba la última hoja seleccionada. La opción **Preferencias → General y extensiones → Buscar actualizaciones al abrir una hoja** está activada de forma predeterminada. La comprobación no sincroniza archivos.

Una flecha hacia abajo en la pestaña indica una actualización y un aviso señala un conflicto. Abre **Relacionados → Control de versiones** para ver el estado o pulsa **Buscar actualizaciones** para repetir la comprobación.

- Perforce comprueba los archivos incluidos en la `View` del cliente y ya sincronizados con tu espacio de trabajo. Si la ruta contiene `*`, `#`, `@`, `%` o `...`, comprueba y sincroniza el archivo desde el cliente de Perforce.
- Con Perforce o Subversion, **Obtener última versión** descarga solo el archivo Markdown actual cuando lo solicitas, siempre que esté bajo control de versiones y haya una revisión más reciente. La edición en curso, los cambios locales, los borradores y los conflictos bloquean la actualización. **Salir de edición** conserva el borrador. Guarda el trabajo que quieras conservar y resuelve los cambios locales antes de actualizar.
- Con Git conectado, **Buscar actualizaciones** compara el archivo Markdown del último commit de la rama actual con el de la rama de seguimiento en el último fetch. Si son distintos, MDHarbor comprueba los cambios de la rama remota desde el antecesor común. Los commits exclusivamente locales no activan el indicador de actualización. La comparación se realiza en local. Ejecuta primero un fetch en el cliente de Git para incluir los cambios remotos recientes.
- MDHarbor usa Git en la ubicación predeterminada de Windows o `/usr/bin/git` en Linux. El estado queda sin verificar si el archivo no está bajo seguimiento, la rama no tiene una rama de seguimiento, el clon es parcial o no se encuentra el cliente. La pestaña muestra el resultado de la última comprobación. Vuelve a comprobarlo tras un fetch o un cambio de rama.
- Si usas Git o el cambio afecta a varias hojas, manifiestos o imágenes, actualiza el conjunto en tu cliente de control de versiones. Espera a la recarga automática o pulsa `F5`.

[Las pruebas locales](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/SourceControl/Test-SourceControl.ps1) verifican el formato JSON. [Las pruebas del editor](Testing.md) verifican las exclusiones.
