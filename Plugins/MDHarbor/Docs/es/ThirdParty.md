# Componentes de terceros

[Aviso original en inglés](../../THIRD_PARTY_NOTICES.md) · [Instalación y uso](Guide.md)

La licencia [MIT](../../LICENSE) cubre el código original de MDHarbor, la documentación, las traducciones, las definiciones de habilidades y las herramientas creadas por OKKU-Okuda. Cada componente externo conserva su propia licencia.

## Unreal Editor y herramientas

Este paquete de código fuente está dirigido a Unreal Editor 5.9. Incluye el código del complemento y sus traducciones compiladas. Unreal Engine, los SDK y los componentes del editor se obtienen por separado. El paquete no contiene la instalación del motor, código generado por el motor, binarios del editor ni SDK. [MDHarbor.uplugin](../../MDHarbor.uplugin) declara cinco módulos de editor. Las reglas de compilación de cada uno indican sus dependencias.

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

El editor utiliza Slate, SourceControl y otros módulos de Unreal. La integración con MCP usa ToolsetRegistry. Solo el módulo de representación de Mermaid enlaza WebBrowser en compilaciones de escritorio con CEF habilitado. Sus pruebas están en un módulo independiente. Ambos módulos se encuentran en `Source/Mermaid/`. PowerShell, Git, los clientes de control de versiones y los clientes de IA son herramientas independientes.

## Biblioteca opcional de Mermaid

El archivo [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) del complemento contiene JavaScript que pasa el texto del diagrama a una vista web local y muestra SVG. **La biblioteca de Mermaid y sus dependencias integradas quedan fuera de esta distribución del código fuente.** El paquete npm verificado identifica Mermaid 11.14.0 como software con licencia MIT y señala `github.com/mermaid-js/mermaid` como proyecto de origen.

[Install-Mermaid.bat](../../Install-Mermaid.bat) usa [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) para comprobar primero los archivos instalados y después la caché local de npm si hace falta. Puedes proporcionar el archivo original `mermaid-11.14.0.tgz`. Si falta la entrada de la caché, solo la confirmación del usuario o la opción expresa `-AllowDownload` permite solicitar `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz`. Se rechazan las redirecciones. Si el paquete local no coincide, la instalación se detiene. El instalador no ejecuta npm ni scripts del paquete y no envía texto del documento. `-Check`, `-FromCache`, un archivo local o la opción `-NoPause` por sí sola en el archivo por lotes funcionan sin conexión.

## Contenido verificado del paquete

Antes de descomprimir, el instalador comprueba que el archivo tenga 15 866 602 bytes y coincida con el valor de integridad npm siguiente. Solo se instalan los dos archivos de la tabla en `Resources/ThirdParty/mermaid/`. Se verifica su longitud y SHA-256. Antes de la activación, [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) comprueba de forma independiente las dos longitudes y los resúmenes BLAKE3.

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| Entrada del archivo comprimido | Nombre instalado | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

Se conservan la licencia original y los avisos integrados, incluido el comentario `Bundled license information`. El mapa de código fuente del paquete hace referencia a 69 pares de nombre y versión distintos bajo `.pnpm` y una ruta de `path-browserify`. El archivo incluye código de DOMPurify, js-yaml, Lodash y Cytoscape, entre otros. Esta lista parcial no recoge todas las condiciones de las licencias. La coincidencia de los resúmenes identifica los bytes comprobados sin garantizar la seguridad actual.

Se excluyen los dos archivos locales del seguimiento de Git, de los archivos generados por Git y del paquete del complemento. Mantenlos fuera de las distribuciones de código fuente. [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) comprueba el ZIP de código fuente. Sigue pendiente la revisión completa de las condiciones de las dependencias, atribuciones, textos de licencia y posibles requisitos de código fuente para redistribuir el paquete JavaScript.
