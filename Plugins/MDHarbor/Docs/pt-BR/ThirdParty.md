# Componentes de terceiros

[Aviso original em inglês](../../THIRD_PARTY_NOTICES.md) · [Instalação e uso](Guide.md)

A licença [MIT](../../LICENSE) abrange o código original do MDHarbor, a documentação, as traduções, as definições de habilidades e as ferramentas criadas por OKKU-Okuda. Cada componente externo mantém sua própria licença.

## Unreal Editor e ferramentas

Este pacote de código-fonte destina-se ao Unreal Editor 5.9. Ele inclui o código-fonte do plugin e suas traduções compiladas. Obtenha a Unreal Engine, os SDKs e os componentes do editor separadamente. O pacote não inclui instalação do motor, código gerado pelo motor, binários do editor ou SDK. O arquivo [MDHarbor.uplugin](../../MDHarbor.uplugin) declara cinco módulos do editor. As regras de compilação de cada módulo especificam suas dependências.

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

O editor usa Slate, SourceControl e outros módulos do Unreal. A integração com o MCP usa ToolsetRegistry. Apenas o renderizador do Mermaid vincula o WebBrowser em compilações para desktop com CEF ativado. Seus testes ficam em um módulo separado. Os dois módulos estão em `Source/Mermaid/`. PowerShell, Git, clientes de controle de versão e clientes de IA são ferramentas separadas.

## Biblioteca opcional do Mermaid

O arquivo [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) do plugin contém JavaScript que envia o texto do diagrama a uma visualização web local e exibe o SVG. **A biblioteca do Mermaid e suas dependências integradas estão excluídas desta distribuição de código-fonte.** O pacote npm verificado identifica o Mermaid 11.14.0 como software sob licença MIT e informa `github.com/mermaid-js/mermaid` como projeto de origem.

O [Install-Mermaid.bat](../../Install-Mermaid.bat) usa o [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) para verificar os arquivos instalados e depois o cache local do npm, se necessário. Você pode fornecer o arquivo original `mermaid-11.14.0.tgz`. Na ausência da entrada no cache, somente uma confirmação ou a opção explícita `-AllowDownload` permite uma solicitação a `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz`. Redirecionamentos são rejeitados. Um pacote local divergente interrompe a instalação. O instalador não executa o npm nem scripts do pacote e não envia texto de documentos. `-Check`, `-FromCache`, um arquivo local ou a opção `-NoPause` isolada no arquivo em lotes funcionam sem conexão.

## Conteúdo verificado do pacote

Antes da descompactação, o instalador verifica se o arquivo tem 15.866.602 bytes e corresponde ao valor de integridade do npm abaixo. Somente os dois arquivos da tabela são instalados em `Resources/ThirdParty/mermaid/`. O tamanho e o SHA-256 de ambos são verificados. Antes da ativação, [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) verifica de forma independente os dois tamanhos e os resumos BLAKE3.

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| Entrada do arquivo compactado | Nome instalado | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

A licença original e os avisos incorporados são preservados, inclusive o comentário `Bundled license information`. O mapa de código-fonte do pacote faz referência a 69 pares distintos de nome de pacote e versão em `.pnpm` e a um caminho de `path-browserify`. O pacote contém código de DOMPurify, js-yaml, Lodash e Cytoscape, entre outros. Essa lista parcial não cobre todas as condições de licença. Resumos idênticos identificam os bytes verificados sem garantir a segurança atual.

Os dois arquivos instalados localmente são excluídos do rastreamento do Git, dos arquivos gerados pelo Git e do pacote do plugin. Mantenha-os fora das distribuições de código-fonte. O [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) verifica o ZIP de código-fonte. A revisão das condições das dependências, das atribuições, dos textos de licença e dos possíveis requisitos de código-fonte para redistribuição do pacote JavaScript ainda não foi concluída.
