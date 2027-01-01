# Verificar o MDHarbor

[Guia de uso](Guide.md) · [Unreal MCP](UnrealMcp.md) · [Controle de versão](SourceControl.md) · [Todos os idiomas](../../README.md)

> Os scripts de desenvolvimento ficam na raiz do repositório MDHarbor. Execute os exemplos em `Plugins/MDHarbor` após clonar o repositório completo. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Executar a automação do editor

Compile o alvo **Development Editor** do projeto UE 5.9. [MDHarborTests](../../Source/MDHarborTests/Private) é registrado em `PostEngineInit`. Use o Session Frontend ou digite o comando a seguir no console do editor.

```text
Automation RunTests MDHarbor.
```

Para uma execução separada sem supervisão, instale o plugin em `Plugins/MDHarbor/`. Defina `UE_ROOT` como o diretório de instalação do Unreal que contém `Engine`. Salve seu trabalho e feche o editor interativo desse projeto. Execute os comandos na mesma sessão do PowerShell.

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

Verifique se o filtro encontrou testes e se todos passaram. Repita com `-culture=ja`. As verificações de inicialização da UE aparecem separadamente. Se falharem em japonês, compare o resultado em um projeto temporário com o plugin desativado antes de determinar a causa.

| Filtro | Cobertura |
| --- | --- |
| `MDHarbor.Storage.Loading.` | Substituição atômica, cancelamento, revisões de rascunho, leituras consistentes e posições normalizadas |
| `MDHarbor.Storage.SourceControl.` | Testes em C++ da formatação JSON, do cache de revisões, dos nomes de arquivos de exclusão e das regras do Subversion (SVN) e Mercurial (Hg) |
| `MDHarbor.Workspace.Loading.` | Navegação pelo teclado, última seleção, recuperação, comparação de rascunhos e encerramento |
| `MDHarbor.Workspace.Updates.` | Avisos sobre arquivos, recarga, conflitos e sincronização de um arquivo |
| `MDHarbor.Workspace.Inspector.` | Relatórios mais pesados só ao abrir a seção correspondente |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | Validar URLs e alternar entre cartão e link em linha, preservando a legibilidade do Markdown |
| `MDHarbor.Slate.IndependentPreviews` | Navegar em duas prévias rápidas independentes e recarregar uma planilha publicada sem alterar o rascunho |
| `MDHarbor.Workspace.Preferences.Appearance` | Verificar o contraste da paleta, a entrada de cores e a aplicação do tema |
| `MDHarbor.Slate.Shortcuts.` | Detectar conflitos de atalhos, proteger a composição do IME e atualizar a ajuda quando as extensões mudam |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | Desfazer a digitação de texto formatado separadamente das mudanças de estilo ou de tamanho de imagem |
| `MDHarbor.Slate.TextLayout` | Reabrir textos formatados, links e títulos, verificar a altura da linha e o espaçamento e limpar a formatação sem perder conteúdo |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | Verificar os botões dos itens da lista e mover ou duplicar um item com seus subitens |
| `MDHarbor.Slate.BlockMove` | Soltar os blocos apenas na linha indicada e trocar dois intervalos separados de mesmo tamanho |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | Visualizar e cancelar um redimensionamento, aplicar caminho, descrição, largura e alinhamento juntos e desfazer tudo de uma vez |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | Verificar os limites das imagens, o carregamento assíncrono e o cache após alterar um arquivo |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | Verificar o menu de ativos, a proteção após mudar de planilha e a edição dos textos dos links |
| `MDHarbor.Tables.` | Verificar sem abrir janelas as alterações de linhas e colunas, a troca reversível entre intervalos sobrepostos e os dados TSV com células vazias e quebras de linha entre aspas |
| `MDHarbor.Slate.Table` | Trocar intervalos de células, inserir conteúdo, redimensionar linhas e colunas, mesclar e preencher |
| `MDHarbor.Slate.TableSortHistory` | Editar uma chave de classificação, copiar na ordem exibida e conferir a ordem e a seleção após desfazer e refazer |
| `MDHarbor.Slate.ShellDrop` | No Windows, obter um PNG de teste de um objeto de dados do Shell (`CF_HDROP`) e inseri-lo em uma célula. O teste usa um documento temporário e não altera o mouse, a área de transferência ou as janelas do Explorador. |
| `MDHarbor.Extensions.` | Registrar e remover recursos individualmente, detectar conflitos e reverter transferências com falha |
| `MDHarbor.References.Parameter` | Encontrar entradas, saídas e valores de retorno expostos por Blueprint e C++ e preservar os respectivos links |
| `MDHarbor.Workspace.Skills.` | Revisar os arquivos do projeto e impedir a gravação até a seleção de um cliente |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | Instalações incorretas, código editável e leitura sem navegador |
| `MDHarbor.Renderer.Mermaid.` | Protocolo de renderização, estado da prévia e liberação de navegadores fora da tela |

## Executar verificações opcionais do editor

Reutilize `$editor` e `$common` definidos acima. Execute cada comando separadamente. Confira se o teste indicado foi executado e passou. Se a saída pedir um argumento de inicialização, a verificação foi ignorada.


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**O teste de entrada em japonês no Windows** converte algumas frases fixas com o Microsoft IME e envia as sugestões esperadas ao contexto de entrada das células da tabela. O teste falha se o IME japonês não estiver disponível ou se nenhuma das primeiras sugestões corresponder ao esperado. Ele não controla o teclado nem a janela de sugestões.

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**Renderização fora da tela.** Use um sistema gráfico disponível e omita `-NullRHI`. O [teste de janelas](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp) exige `-RenderOffscreen` e `-MDHarborTestRendering`. Ele desenha uma planilha de exemplo e as preferências, abre duas prévias rápidas e verifica se o rascunho é preservado ao trocar o tema.

O [teste de ícones](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp) examina os pixels de cada ícone. Ele verifica os dois traços do sinal de adição e a separação dos pontos nos menus e nas alças de arraste.

A [galeria de ícones](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp) verifica os detalhes dos ícones de negrito, livro e barra lateral sobre fundos claros e escuros em 75%, 100%, 125%, 150% e 200%. A [galeria de edição](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp) abre os menus de formatação, lista, imagem e movimentação e verifica também as janelas estreitas. O [teste de menus do documento](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp) usa `Shift+F10` para verificar a proteção após mudar a seleção, a colagem de links e as ações de desfazer e refazer ao alternar entre os modos visual e de código-fonte. O [teste de menus de contexto](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp) compara os quatro cantos com o fundo, verifica a posição após um clique com o botão direito ou o uso de `Shift+F10` e confirma que o campo mantém o foco. Use os três filtros.

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

Por padrão, nenhuma imagem é salva. Para inspecionar o layout, adicione `-MDHarborCaptureFixtures` antes de `-culture=en` no comando de renderização. Procure `MDH fixture set <id>`, `MDH edit gallery <id>`, `MDH icon gallery <id>`, `MDH menu gallery <id>`, `MDH popup gallery <id>` na saída e abra `MDHarborFixtures/<id>/` no diretório temporário do usuário. Os PNGs mostram apenas as janelas do teste. Revise-os localmente e exclua a pasta dessa execução.

## Verificar o módulo opcional do Mermaid

[Ative e instale o Mermaid](Guide.md) nas preferências. Abra um bloco `mermaid` e aguarde a prévia. O [módulo MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests) é registrado após a ativação. Para uma execução sem supervisão, reutilize as variáveis acima com um mecanismo gráfico ativo. A opção de teste solicita apenas verificação e ativação.

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

Se nenhum teste de renderização for encontrado, confira a ativação do módulo. `-NullRHI`, `-NoCEF` e `-NoMDHarborMermaid` impedem a ativação. Teste estes cenários em uma cópia temporária.

| Estado inicial | Ação | Resultado esperado |
| --- | --- | --- |
| Sem instalação | Abrir blocos `mermaid` e `mmd` | Código legível e link para as preferências. Sem instalação automática |
| Cache local disponível | Instalar pelo cache e reabrir a planilha durante a verificação | Uma instalação para as duas prévias. O texto e o histórico são preservados |
| Arquivo original disponível | Cancelar a seleção e depois escolher o `.tgz` válido | Cancelar não altera nada. A renderização começa após a verificação |
| Cache vazio | Recusar o download | Nenhum download. O código permanece editável |
| Instalado em lote | Verificar novamente nas preferências | A prévia começa sem reiniciar a UE |
| Um arquivo ausente | Repetir a instalação | Somente o arquivo ausente é restaurado |
| Um arquivo difere ou o caminho está bloqueado | Consultar as preferências | O item em conflito é identificado e preservado |
| Extensão desativada | Editar, salvar e exportar | Ambos os identificadores permanecem em blocos de código Markdown |

## Reproduzir ações do editor pelo Unreal MCP

Abra o editor interativo desejado e siga o [guia de conexão local](UnrealMcp.md). Digite o ID do processo do editor quando solicitado. No repositório completo, volte para `Plugins/MDHarbor`. O script testa a edição em japonês e em inglês em sequência e depois verifica a biblioteca, a estrutura e o fluxo de revisão uma vez cada. Use `-StandardPacing` para manter os limites normais de processamento em segundo plano entre as sessões.

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

O [fluxo de revisão](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importa uma [especificação em japonês](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md) e um [registro de revisão](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md) em uma biblioteca temporária. Testa mudanças aprovadas, rejeição de aprovações vencidas, referências, tarefas e diagramas. As duas versões verificam a sintaxe dos links, os rótulos visíveis e a estrutura das tabelas no Markdown exportado. No PowerShell 7, o script também verifica a renderização quando `ConvertFrom-Markdown` está disponível. `passed` e `released` devem ser true. Os documentos do projeto permanecem intactos.

O teste aciona os manipuladores reais do editor e simula a composição e o arraste de arquivos sem injetar eventos do teclado, mouse ou área de transferência. O teste real do CEF abre uma janela no monitor principal sem assumir o foco.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

Confira se `mermaid.rendering` é `passed`. Sem `-RequireMermaid`, o teste também aceita a exibição verificada do código-fonte quando o renderizador está indisponível.
