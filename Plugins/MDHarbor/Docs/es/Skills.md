# Habilidades de proyecto para Codex y Claude Code

[MDHarbor](../../README.md) · [Formatos Markdown](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## Elegir una habilidad

| Habilidad | Uso |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Prepara Markdown y revisa los nuevos documentos u hojas antes de importarlos. |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | Exporta el Markdown publicado y comprueba qué adjuntos incluir. |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Conéctate a Unreal MCP y prueba las ediciones en una sesión aislada. |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | Busca recursos, miembros de C++ y pines de Blueprint. Verifica los enlaces en ambos sentidos. |

## Instalar en este proyecto

1. Coloca el complemento en `Plugins/MDHarbor/` con las carpetas ocultas `.agents` y `.claude`. La raíz del proyecto debe contener un único archivo `.uproject`.
2. En MDHarbor, abre el menú del engranaje y elige **Preferencias → Habilidades de IA → Comprobar estado**. La comprobación muestra cada archivo del proyecto y el cambio previsto sin escribir archivos.
3. Cada tarjeta corresponde a una habilidad. Despliega **Archivos** para revisar las rutas y elige Codex, Claude Code o ambos. Si hay cambios locales en uno, aún puedes actualizar el otro. Inicia una sesión nueva en la raíz del proyecto.

La instalación solo copia archivos del proyecto. Para editar documentos abre el proyecto en UE 5.9 con MDHarbor y Unreal MCP y comprueba su identidad antes de enviar texto. MCP devuelve Markdown y los nombres de los adjuntos. Para incluir los archivos multimedia, exporta la versión guardada desde el editor.

## Comprobar actualizaciones al iniciar el editor

La comprobación está activada de forma predeterminada. Para hacerla manualmente, desactívala en la página de habilidades de IA. La preferencia se guarda para tu usuario en este proyecto. Solo se comparan archivos locales, sin descargas ni instalaciones automáticas.

Si una habilidad instalada coincide con una versión anterior compatible, aparece una notificación abajo a la derecha en UE. Elige **Revisar habilidades de IA** para repetir la comprobación. Las habilidades sin instalar no generan avisos. Se verifica SHA-256 del texto UTF-8 tras convertir CRLF en LF. Los cambios del paquete, las personalizaciones locales, una ruta bloqueada o una vista previa desactualizada impiden aplicar la selección. Compara los archivos antes de fusionarlos manualmente.

## Instalación manual y comparación

Copia la carpeta elegida desde el complemento a la misma ruta relativa en la raíz del proyecto. Conserva las subcarpetas, los metadatos de Codex y los scripts auxiliares. Las carpetas personales no cambian. Los ejemplos utilizan los scripts de PowerShell del complemento. Conserva sus carpetas ocultas.

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

Desde la raíz del proyecto, sustituye la ruta del ejemplo por la de la tarjeta. El código de salida 1 de Git indica que hay diferencias.

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## Probar en una sesión nueva

> `$mdharbor-import` Muestra la vista previa de la importación de `Incoming/Building.md` con el ID y los adjuntos. Detente antes de aplicarla.

> `/mdharbor-export` Comprueba qué imágenes acompañan a la exportación de la versión publicada. Conserva los borradores.
