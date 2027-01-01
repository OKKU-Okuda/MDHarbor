# Documentação do MDHarbor

[English](../en/Index.md) · [日本語](../ja/Index.md) · [简体中文](../zh-Hans/Index.md) · [한국어](../ko/Index.md) · [Français](../fr/Index.md) · [Deutsch](../de/Index.md) · [Español](../es/Index.md) · **Português (Brasil)** · [Histórico de alterações](../../CHANGELOG.md)

Escreva especificações em Markdown e vincule-as aos ativos do Unreal. Um documento pode ter várias planilhas. Cada uma é um arquivo de texto que também pode ser aberto em outro editor.

## Crie o primeiro documento

1. Coloque o plugin em `Plugins/MDHarbor/` dentro de um projeto C++ do Unreal Engine 5.9. Ative o plugin e compile o destino **Development Editor**. Abra o MDHarbor no menu Janela ou execute `MDHarbor.Open` no console.
2. Use **+** para criar um documento. No modo de edição, digite `/table` em uma linha vazia e confirme o comando. Clique em `B2` para escrever. Clique em **Selecionar**. Ao lado do endereço estão os menus **Linha**, **Coluna** e **Célula**. `Ctrl+S` salva e volta à leitura. Pesquise com `Ctrl+P` ou recarregue com `F5`.
3. A engrenagem abre suas preferências. Nelas, você pode ativar o Mermaid e instalar o renderizador verificado. Mesmo sem ele, ainda é possível editar e exportar o texto-fonte.

## Escolha uma tarefa

- [Organizar planilhas, aninhar listas, mesclar células e usar a alça de preenchimento](Guide.md)
- [Consultar os formatos Markdown e HTML, mídias, alinhamento e links aceitos](Markdown.md)
- [Controlar versões de JSON e Markdown, regras de exclusão e atualizações de planilhas](SourceControl.md)
- [Instalar as habilidades de projeto do Codex e do Claude Code](Skills.md)
- [Importar arquivos, conferir referências e reproduzir ações com o Unreal MCP](UnrealMcp.md)
- [Criar uma extensão do editor com comandos, prévias e preferências](Extending.md)
- [Editar as traduções e gerar novamente os recursos de localização](Localization.md)
- [Executar testes no editor e verificações offline](Testing.md)
- [Consultar arquivos de execução e avisos de terceiros](ThirdParty.md)

[MDHarbor](../../README.md) · [Licença dos materiais originais (MIT)](../../LICENSE)
