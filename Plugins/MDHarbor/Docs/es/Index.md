# Documentación de MDHarbor

[English](../en/Index.md) · [日本語](../ja/Index.md) · [简体中文](../zh-Hans/Index.md) · [한국어](../ko/Index.md) · [Français](../fr/Index.md) · [Deutsch](../de/Index.md) · **Español** · [Português (Brasil)](../pt-BR/Index.md) · [Cambios](../../CHANGELOG.md)

Escribe especificaciones en Markdown y enlázalas con recursos de Unreal. Un documento puede contener varias hojas. Cada hoja es un archivo de texto que también puedes abrir con un editor externo.

## Crea tu primer documento

1. Copia el complemento en `Plugins/MDHarbor/` dentro de un proyecto C++ de Unreal Engine 5.9. Actívalo y compila el destino **Development Editor**. Abre MDHarbor desde el menú Ventana o ejecuta `MDHarbor.Open` en la consola.
2. Usa **+** para crear un documento. En modo de edición, escribe `/table` en una línea vacía y confirma el comando. Haz clic en `B2` para escribir. Pulsa **Seleccionar**. Junto a la dirección encontrarás **Fila**, **Columna** y **Celda**. `Ctrl+S` guarda la hoja y vuelve a la lectura. Busca con `Ctrl+P` o vuelve a cargar con `F5`.
3. El engranaje abre tus preferencias. Ahí puedes activar Mermaid e instalar el motor de renderizado verificado. Sin él puedes seguir editando y exportando el texto fuente.

## Elige una tarea

- [Organizar hojas, anidar listas, combinar celdas y usar el controlador de relleno](Guide.md)
- [Consultar los formatos Markdown y HTML, medios, alineación y enlaces compatibles](Markdown.md)
- [Gestionar JSON y Markdown, reglas de exclusión y la actualización de una hoja](SourceControl.md)
- [Instalar las habilidades de proyecto de Codex y Claude Code](Skills.md)
- [Importar archivos, consultar referencias y reproducir acciones con Unreal MCP](UnrealMcp.md)
- [Crear una extensión del editor con comandos, vistas previas y preferencias](Extending.md)
- [Editar traducciones y volver a generar los recursos de localización](Localization.md)
- [Ejecutar pruebas del editor y comprobaciones sin conexión](Testing.md)
- [Consultar los archivos de ejecución y los avisos de terceros](ThirdParty.md)

[MDHarbor](../../README.md) · [Licencia de los materiales originales (MIT)](../../LICENSE)
