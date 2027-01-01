# Usar o MDHarbor com o Unreal MCP

Abra o projeto desejado no Unreal Editor 5.9. Ative o MDHarbor, o servidor Unreal MCP integrado e o registro de conjuntos de ferramentas. Use uma compilação Development Editor. Limite o servidor ao endereço de loopback. Execute os exemplos na raiz do projeto com o Windows PowerShell 5.1 ou PowerShell 7. Consulte a [referência de Markdown](Markdown.md) antes de criar conteúdo.

> Os scripts de desenvolvimento ficam na raiz do repositório MDHarbor. Execute os exemplos em `MDHarborSample.uproject` (./) após clonar o repositório completo. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Visualizar e importar um arquivo Markdown externo

Comece com um único arquivo `.md` ou `.markdown` em UTF-8. A marca de ordem de bytes UTF-8 é aceita. Coloque as imagens PNG, JPEG ou WebP locais em uma pasta `Attachments` ao lado do arquivo. Para `Factory floor.png`, use `![Factory floor](Attachments/Factory%20floor.png)`. Para `Café #1.png`, use `![Map](Attachments/Caf%C3%A9%20%231.png)`. Mantenha o nome real do arquivo no disco. A exportação preserva a grafia do link. Os arquivos da pasta sem links no texto permanecem intactos.

```powershell
$plugin = (Resolve-Path -LiteralPath './Plugins/MDHarbor').Path
$import = Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
$projects = @(Get-ChildItem -LiteralPath . -File -Filter '*.uproject')
if ($projects.Count -ne 1) { throw 'Choose the intended Unreal project first.' }
$options = @{
    Path = './Incoming/Building.md'
    Folder = 'Systems'
    ExpectedProject = $projects[0].BaseName
    ExpectedProcessId = 0
}
$plan = & $import @options
$plan | Select-Object project, scope, operation, documentId, sheetId, ownerCount
$plan.attachments | ForEach-Object { Write-Output $_ }
```

Substitua o arquivo e a pasta pelos seus. Omita `Folder` para usar a raiz da biblioteca. Use `Title` para substituir o título derivado do nome do arquivo sem extensão. Se houver vários processos do editor em execução, informe o PID desejado em `ExpectedProcessId`. A prévia não cria documentos nem prepara cópias de mídia. Em caso de conflito de nomes, um novo ID é gerado levando em conta a pasta.

Confira o destino e cada nome de imagem. Execute o próximo comando **uma única vez** para a importação revisada. Omita `-IncludeAttachments` se a origem tiver apenas texto. Adicione `-Open` para abrir o documento logo após a publicação na sessão do projeto.

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

O cliente envia texto JSON e apenas os bytes de imagem aprovados explicitamente. O servidor não aceita caminhos arbitrários do sistema nessa operação. O arquivo de origem permanece no local. Se o tempo de espera se esgotar, confira primeiro o ID revisado com `GetDocument`. Mesmo uma importação bem-sucedida pode indicar `opened = false` se o editor não conseguir trocar de documento.

### Adicionar uma planilha a um documento existente

Escolha com `ListDocuments` o ID de um documento publicado. Use `AppendTo` no lugar de `Folder`. Este exemplo adiciona uma planilha de texto ao documento recém-criado.

```powershell
$more = @{
    Path = './Incoming/Notes.md'
    AppendTo = $result.documentId
    Title = 'Implementation notes'
    ExpectedProject = $options.ExpectedProject
    ExpectedProcessId = $options.ExpectedProcessId
}
$proposal = & $import @more
$proposal | Select-Object project, scope, documentId, sheetId
$proposal.attachments | ForEach-Object { Write-Output $_ }
```

Revise o nome proposto para a planilha e a lista de anexos. Aplique o mesmo plano uma vez. Se a nova planilha tiver links para imagens, adicione `-IncludeAttachments` ao próximo comando.

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

As planilhas originais mantêm seus IDs, a ordem e o conteúdo. Uma edição ativa, um rascunho, um anexo de mesmo nome ou um manifesto alterado externamente impedem a inclusão. Renomeie os novos arquivos de mídia em conflito e atualize os links na origem. Alterar o Markdown revisado ou a lista de nomes de imagens exige uma nova prévia. A prévia verifica apenas os nomes das imagens vinculadas. Os bytes são lidos quando o plano é aplicado.

### Limites

- O texto pode ter até 1.048.576 unidades de código UTF-16. O limite de imagens é de 32 arquivos e 4 MiB no total antes da codificação Base64. Use o seletor de arquivos do editor para vídeos ou mídias maiores.
- Os arquivos locais usam seus nomes literais em `Attachments/`. O cliente aceita uma única camada de codificação percentual UTF-8 em Markdown. Mantenha `+` literal e evite sinais de porcentagem codificados, separadores de caminho e caracteres de controle. Não siga links simbólicos nem use caminhos de unidade, caminhos que subam para pastas superiores ou compartilhamentos de rede. Os links Markdown para destinos HTTP ou HTTPS continuam como links.
- Links de exemplo em blocos de código, código em linha e comentários não criam dependências. A importação adapta os caminhos de mídia ativos ao local da planilha. A exportação os recalcula para um arquivo Markdown ao lado da pasta de anexos.

## Conectar e conferir o resultado

```powershell
Import-Module (Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1')
$client = Connect-MDHarbor -ExpectedProcessId $options.ExpectedProcessId
$library = @{ Client = $client; Toolset = 'Library' }
$references = @{ Client = $client; Toolset = 'References' }
$document = @{ session = 'project'; documentId = $result.documentId }
$page = $document + @{ sheetId = $result.sheetId; offset = 0 }
$body = [Text.StringBuilder]::new()
do {
    $read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $page
    if (-not $read.ok) { throw $read.error }
    $null = $body.Append($read.markdown)
    $page.offset = $read.nextOffset
} while ($page.offset -ge 0)
$check = $document + @{ offset = 0 }
do {
    $issues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $check
    if (-not $issues.ok) { throw $issues.error }
    $issues.items | Select-Object sheetId, line, label, reason
    $check.offset = $issues.nextOffset
} while ($check.offset -ge 0)
```

Em listas paginadas, `offset` é o índice da ocorrência a partir de zero e `limit` aceita valores de 1 a 100. Para texto, as posições e os limites são expressos em unidades de código UTF-16. Use o valor exato de `nextOffset` até chegar a `-1`. Uma página pode terminar antes para manter unidas as duas partes de um par substituto. A numeração das linhas começa em um.

### Encontrar os comandos de barra disponíveis

Use `Library.ListEditorCommands` para consultar os comandos ativos na área de edição escolhida. Cada item de `items[]` contém `command`, `aliases`, `label`, `description` e `owner`. O proprietário é `MDHarbor` ou o ID de uma extensão. A consulta nunca executa uma função de criação de blocos.

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## Criar links para tipos nativos, membros de Blueprint e Data Assets

```powershell
$selection = @{ query = '/Script/Engine.Actor'; bNative = $true; bAssets = $false; limit = 1 }
$owners = Invoke-MDHarborTool @references -Name FindOwners -Arguments $selection
if (-not $owners.ok -or -not $owners.items.Count) { throw 'No matching owner.' }
$filter = @{ owner = $owners.items[0].owner; kind = 'property'; query = ''; limit = 10 }
$fields = Invoke-MDHarborTool @references -Name ListMembers -Arguments $filter
if (-not $fields.ok -or -not $fields.items.Count) { throw 'No exposed property.' }
$target = @{ target = $fields.items[0].target }
$link = Invoke-MDHarborTool @references -Name ResolveReference -Arguments $target
if (-not $link.ok) { throw $link.error }
$link | Select-Object markdown, target, kind, declaredBy, signature
$hits = Invoke-MDHarborTool @references -Name FindBacklinks -Arguments ($document + $target)
if (-not $hits.ok) { throw $hits.error }
$hits | Select-Object total, items

$pinFilter = @{ owner = 'ueasset:/Script/Engine.Actor#function/K2_GetActorLocation'; kind = 'parameter'; query = '' }
$pins = Invoke-MDHarborTool @references -Name ListMembers -Arguments $pinFilter
if (-not $pins.ok) { throw $pins.error }
$pins.items | Select-Object parameter, direction, functionTarget, markdown
```

Insira o `markdown` retornado em um parágrafo ou em uma célula de tabela. Os proprietários nativos usam `/Script/Module.Class`. Os Blueprints e Data Assets usam caminhos de objeto como `/Game/Example/BP_Bench.BP_Bench`. O fragmento identifica `#property/Name` ou `#function/Name`. Os caracteres reservados dos nomes usam codificação percentual. Você pode traduzir ou alterar o texto exibido de forma independente.

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

Um despachante de eventos exposto é uma propriedade com `event` ativado. As funções de interfaces nativas estão disponíveis por meio da classe que as implementa. O link mantém a classe escolhida em `owner` e registra a interface em `declaredBy`, a menos que uma classe já declare essa função. O valor de `editable` reflete a classe ou instância selecionada. Use o nome público com a pontuação como rótulo. Uma função de Blueprint chamada `Is Ready?` tem o fragmento `#function/Is%20Ready%3F`. Evite digitar fragmentos manualmente.

O caminho da bancada é apenas um exemplo. Use os nomes de reflexão fornecidos pelo editor. Um leitor de Markdown consegue exibir o rótulo mesmo sem conseguir abrir um destino `ueasset:`. As ferramentas consultam apenas metadados. Elas não executam lógica de Blueprint, não chamam funções nem revelam valores de instâncias.

## Conjuntos de ferramentas

Quando o editor está ocupado, a UE 5.9 pode recusar explicitamente uma solicitação **antes** de executá-la. O cliente aguarda até 45 segundos por operação e só repete `list_toolsets` e `call_tool` ao receber exatamente essa resposta. Passe `-SlowTaskTimeoutSeconds 0` a `Connect-MDHarborProject` ou `Connect-MDHarbor` para falhar imediatamente. Consulte `$client.SlowTaskWaits` para ver quantas vezes houve espera. Tempos esgotados, respostas perdidas e falhas de ferramentas nunca geram repetições automáticas. Confira o documento de destino e sua revisão atual antes de repetir uma gravação.

O [cliente local do PowerShell](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1) inicia uma sessão em `http://127.0.0.1:18590/mcp`, verifica a identidade do servidor, chama `tools/list` e `list_toolsets` e encaminha as operações por `call_tool`. Respeite as configurações de acesso MCP do editor. Os nomes curtos do cliente correspondem aos conjuntos registrados a seguir.

| Nome curto | Nome registrado | Uso |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Ler, validar, exportar e publicar Markdown |
| References | `MDHarborMcp.MDHarborReferenceToolset` | Consultar metadados e seguir links nas duas direções |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | Navegar por títulos, tarefas, tabelas, diagramas e links do Unreal em uma mesma origem |
| Verification | `MDHarborMcp.MDHarborToolset` | Testar o editor real em um espaço de trabalho temporário |

Um cliente MCP direto pode enviar estes parâmetros a `tools/call` após a inicialização.

```json
{
  "name": "call_tool",
  "arguments": {
    "toolset_name": "MDHarborMcp.MDHarborLibraryToolset",
    "tool_name": "DescribeLibrary",
    "arguments": { "session": "project" }
  }
}
```

Verifique erros de protocolo e `isError`, analise o texto da resposta e decodifique a cadeia JSON em `returnValue`. O cliente do PowerShell trata as duas camadas. Confira os campos `ok` e `error` antes de usar os dados retornados.

### Library

Todas as chamadas de biblioteca exigem uma `session` explícita. Use o valor literal `project` para a biblioteca do editor ou o token da sessão de verificação atual para documentos temporários. Tokens desconhecidos ou expirados são rejeitados.

| Ferramenta | Principais argumentos e comportamento |
| --- | --- |
| `DescribeLibrary` | Confirme o projeto, o escopo e os limites de texto e mídia antes de enviar conteúdo. Cada item de `extensions[]` informa `id`, `enabled`, `registered` e `languages`. A disponibilidade do navegador é verificada separadamente. |
| `ListEditorCommands` | Defina `surface` como `document`, `inline` ou `cell`. Deixe `query` vazio ou pesquise um nome, um `/alias`, um rótulo traduzido ou uma palavra-chave. Use `offset` e `limit` como em `ListDocuments`. |
| `ListDocuments` | Envie `query` ou uma cadeia vazia. Retorna os metadados e os IDs publicados. |
| `GetDocument` | Envie `documentId` para obter os IDs das planilhas em ordem, os anexos e os indicadores de rascunho. |
| `ReadSheet` | Envie `documentId`, `sheetId` e, se necessário, os parâmetros de paginação do texto. A leitura completa inclui uma revisão. |
| `SearchText` | Envie `query` e `documentId`. Um ID vazio pesquisa todas as planilhas publicadas. A pesquisa no código-fonte inclui exemplos de código. |
| `ValidateLinks` | Envie `documentId`. Examine destinos inválidos por planilha, rótulo, linha e motivo. |
| `ExportMarkdown` | Envie `documentId`. Retorna o Markdown combinado e os nomes dos anexos após executar as extensões de exportação, sem gravar arquivos. |
| `ImportMarkdown` | Envie `submission` com `title`, `folder` e `markdown`. Solicite primeiro a prévia. Para aplicar, use o `documentId` retornado como `expectedId`, a `revision` recebida, `bApply: true` e, quando aplicável, entradas `media` com o nome literal `name` e os dados Base64 em `data`. |
| `ImportSheet` | Envie `documentId` com a mesma estrutura `submission` e omita `folder`. Aplique usando o `sheetId` retornado como `expectedId` e a `revision` revisada. |
| `PatchSheet` | Envie `documentId`, `sheetId`, `revision`, um texto literal não vazio `before` e a substituição `after`. Confira `line`, `offset`, `changed` e os comprimentos. Repita com `bApply: true` para gravar. |
| `PatchRanges` | Envie `documentId`, `sheetId` e um `patch` com `revision` e de 1 a 32 alterações em ordem crescente de posição na origem. Confira a prévia e adicione `previewId` e `bApply: true` ao mesmo conjunto para publicá-lo uma vez. |
| `UpdateSheet` | Envie `documentId`, `sheetId`, o `markdown` de substituição completo e `revision`. Solicite a prévia e reenvie com `bApply: true`. |
| `OpenDocument`, `OpenSheet` | Navegue na interface do projeto com o ID do documento e a seleção opcional de planilha. Uma edição em andamento pode impedir a navegação. |

Use `PatchSheet` para uma pequena correção ou para substituir uma única frase por `ResolveReference.markdown`. A correspondência diferencia maiúsculas e minúsculas e exige os mesmos espaços em branco e finais de linha. Inclua contexto suficiente para identificar uma ocorrência, mesmo que o trecho também apareça em um bloco de código. A ausência de correspondência, duplicações ou sobreposições causam falha. Um `after` vazio remove apenas o trecho encontrado.

Para cada atualização, leia toda a planilha em **uma única** chamada. O limite padrão é 65.536. Aumente-o até o máximo informado quando necessário. Preserve os trechos inalterados, os finais de linha e os rótulos dos links. Uma revisão desatualizada, uma edição ativa, um rascunho local ou um novo link quebrado impedem a publicação. Se o documento mudar, releia e compare antes de continuar. Nunca sobrescreva o trabalho de outra pessoa com uma substituição desatualizada.

### References

| Ferramenta | Principais argumentos e comportamento |
| --- | --- |
| `FindOwners` | Envie `query` com os parâmetros opcionais `bNative` e `bAssets`. Refine uma pesquisa truncada. |
| `ListMembers` | Envie `owner`, `query` e `kind` com `all`, `property` ou `function`. Defina `bIncludeInherited` como false para listar apenas membros declarados diretamente. Para `kind = 'parameter'`, passe o destino completo do link da função como `owner`. Os resultados incluem `parameter`, `functionTarget` e `direction` (`input`, `output` ou `return`). |
| `ResolveReference` | Envie `target` como caminho de objeto ou destino `ueasset:`. Retorna um link canônico e metadados expostos. |
| `InspectMarkdown` | Envie `markdown` para examinar as posições na origem sem publicar. Adicione `bResolve` para obter metadados. |
| `ListReferences` | Envie `session` e `documentId` para obter os links de saída. Adicione `bResolve` para ver detalhes da página atual. |
| `FindBacklinks` | Envie `session`, `target` e `documentId`. Um ID vazio pesquisa toda a biblioteca. Um proprietário inclui seus membros. Um membro restringe o resultado ao destino exato. |

Use `InspectMarkdown` para examinar o texto de origem intacto antes de editá-lo. Cada linha fornece `syntax`, `owner`, `kind`, o campo opcional `member` e um rótulo legível `caption`, mesmo quando `bResolve` é false. Todos os intervalos usam posições UTF-16 a partir de zero e excluem o ponto final. Extraia `start…end` para o link completo, `labelStart…labelEnd` para o rótulo original e `targetStart…targetEnd` para o destino incluindo `ueasset:`. O último intervalo exclui os sinais de menor e maior, aspas e títulos ao redor. Leia o trecho bruto antes de substituí-lo. Um destino normalizado pode ter grafia diferente da original. Use apenas posições da mesma revisão da origem.

`ListReferences` e `FindBacklinks` agrupam ocorrências do mesmo destino na mesma linha. A linha zero indica uma associação manual ao documento. Rascunhos privados ficam de fora, a menos que você ative explicitamente `bIncludeDrafts`.

### Structure

Use `source = @{ session = 'text'; markdown = $body }` para examinar um texto fornecido sem ler arquivos da biblioteca. Para uma planilha publicada, use `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }` ou substitua a sessão por um token de verificação ativo. Misturar texto em linha e IDs de planilha causa falha. As ferramentas preservam o documento aberto, os rascunhos privados e o registro de assets.

Cada resultado inclui uma assinatura `sourceId` do texto. Adicione-a ao próximo `source` para rejeitar posições e IDs de bloco desatualizados. Um novo sumário sem a assinatura inicia outra revisão. Somente uma leitura completa com `Library.ReadSheet` fornece uma revisão para edição.

| Ferramenta | Principais argumentos e comportamento |
| --- | --- |
| `Outline` | Envie `source` e `filter` com `all`, `headings`, `lists`, `tables` ou `diagrams`. Cada linha mantém o `block` original, a `line` numerada a partir de um, o início absoluto `start` e o fim exclusivo `end`. `parentHeading` indica o título superior mais próximo ou `-1`. |
| `ReadSection` | Envie `source` e `block`. Um título inclui as subseções e os espaços antes do próximo título de profundidade igual ou menor. Use `bBlockOnly` para ler apenas o marcador e o título. Outros blocos retornam seu Markdown exato. `offset` e `nextOffset` são relativos ao `start` retornado. |
| `ReadTableRange` | Envie `source`, o `block` de uma tabela e uma `address` como `B3`, `A1:C4` ou `A:B`. Examine até 100 coordenadas na ordem da origem. A matriz `cells` inclui a origem de cada mesclagem uma única vez, mesmo quando a consulta aponta para uma célula coberta. |
| `ListTasks` | Envie `source` e, opcionalmente, `bOpenOnly`. Os resultados incluem o índice do item da lista, a profundidade de aninhamento, o estado da caixa de seleção e o texto. Os marcadores literais de Markdown também indicam `checkOffset` e o caractere exato `checkText` entre colchetes. |
| `ListSectionReferences` | Envie `source` e, se desejar, um `block`. O valor padrão `-1` pesquisa a planilha inteira. O resultado inclui a identificação do proprietário e do membro, os intervalos na origem, o bloco, o título superior e a `address` da célula para links de tabela. Cada ocorrência aparece separadamente. Passe um destino retornado a `References.ResolveReference` para consultar os metadados do editor. |

O filtro `diagrams` identifica os blocos delimitados `mermaid` e `mmd` com o analisador de linguagem do editor. `previewAllowed` verifica o comprimento da origem e as regras de configuração. Um resultado positivo não valida a sintaxe do diagrama nem exige a instalação do renderizador.

`ReadTableRange` retorna o campo `text` decodificado. As sequências de escape e o HTML podem diferir do texto bruto entre `start` e `end`. Leia esse trecho original antes de editar. Um intervalo ausente indica que o editor não conseguiu identificar uma célula física na origem, por exemplo em uma linha Markdown incompleta.

Cada chamada processa até 65.536 unidades UTF-16 e 4.096 linhas físicas. Para linhas consecutivas com barras verticais, o número de linhas multiplicado pelo maior número de barras por linha acrescido de um deve caber no limite de 32.768 células. Consultas de estrutura em documentos publicados e `PatchRanges` aceitam documentos com até 128 planilhas e manifesto de até 512 KiB. Apenas o corpo Markdown escolhido é solicitado para inspeção. Para uma origem maior, use `Library.ReadSheet` e examine um trecho completo e independente no modo `text`. As posições são relativas a esse trecho.

#### Localizar em uma tabela uma propriedade exposta por reflexão

Este exemplo começa com um documento fornecido em linha. Ele não abre janelas do editor nem carrega tipos por reflexão.

```powershell
$structure = @{ Client = $client; Toolset = 'Structure' }
$example = @(
    '# Assembly', '', '- [ ] Confirm the overlap event', '',
    '| Step | Event |', '| --- | --- |',
    '| Enter | [Overlap](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap) |'
) -join [Environment]::NewLine
$source = @{ session = 'text'; markdown = $example }
$outline = Invoke-MDHarborTool @structure -Name Outline -Arguments @{ source = $source; filter = 'headings' }
if (-not $outline.ok -or -not $outline.items.Count) { throw 'The example needs a heading.' }
$source.sourceId = $outline.sourceId
$query = @{ source = $source; block = $outline.items[0].block }
$links = Invoke-MDHarborTool @structure -Name ListSectionReferences -Arguments $query
if (-not $links.ok -or -not $links.items.Count) { throw 'No Unreal link in the selected section.' }
$hit = $links.items[0]
$hit | Select-Object line, block, address, owner, kind, member
$cell = @{ source = $source; block = $hit.block; address = $hit.address }
$grid = Invoke-MDHarborTool @structure -Name ReadTableRange -Arguments $cell
if (-not $grid.ok) { throw $grid.error }
$grid.cells | Select-Object address, range, text, start, end
```

#### Revisar alterações em várias posições da origem

Use `PatchRanges` quando duas tarefas ou rótulos contiverem as mesmas palavras. Cada `offset` aponta para a origem inicial. Forneça um `before` não vazio respeitando maiúsculas e minúsculas, seguido de um `after` não vazio ou de `bDelete: true` explícito. Os intervalos podem ser adjacentes, mas não podem se sobrepor nem dividir uma sequência CRLF ou um caractere Unicode. O exemplo mostra uma prévia das duas primeiras caixas Markdown desmarcadas de uma planilha escolhida com as chamadas de biblioteca anteriores.

```powershell
$sheet = $document + @{ sheetId = $result.sheetId }
$read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
if (-not $read.ok -or -not $read.complete) { throw 'Review a complete sheet first.' }
$tasks = Invoke-MDHarborTool @structure -Name ListTasks -Arguments @{
    source = @{ session = 'text'; markdown = $read.markdown }
    bOpenOnly = $true
    limit = 2
}
if (-not $tasks.ok -or $tasks.items.Count -ne 2) { throw 'Choose a sheet with two open tasks.' }
$edits = @(foreach ($task in $tasks.items) {
    if (-not $task.PSObject.Properties['checkOffset']) { throw 'No literal checkbox marker.' }
    @{ offset = $task.checkOffset; before = $task.checkText; after = 'x' }
})
$patch = @{ revision = $read.revision; edits = $edits }
$plan = Invoke-MDHarborTool @library -Name PatchRanges -Arguments ($sheet + @{ patch = $patch })
if (-not $plan.ok) { throw $plan.error }
$tasks.items | Select-Object line, text
$plan.edits | Select-Object line, offset, afterOffset, changed
```

Confira as tarefas escolhidas e as posições propostas. Para aplicar, adicione `$patch.previewId = $plan.previewId` e `$patch.bApply = $true` e chame `PatchRanges` uma vez com os mesmos argumentos. Uma alteração na lista ordenada de edições, no processo do editor, no escopo ou na revisão invalida o plano. Uma única âncora incorreta faz com que toda a solicitação seja rejeitada. Leia a planilha publicada novamente antes de qualquer outra edição.

## Verificação sem controlar a área de trabalho

O [fluxo de revisão](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importa duas planilhas em japonês, edita o texto selecionado com tokens de revisão e verifica o Markdown exportado em uma biblioteca temporária. Siga o [guia de verificação](Testing.md) para executar esse fluxo e as verificações offline de encaminhamento de comandos.

Use `RunScenario` para um lote autônomo. Ele cria um ambiente de teste oculto, executa de 1 a 64 ações e libera o espaço de trabalho tanto em caso de êxito quanto de falha. Uma asserção com falha retorna `failedAt` e interrompe o lote. A chamada se recusa a assumir uma sessão existente.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'blank'; actions = @(
    @{ op = 'type'; text = 'Ready to review' },
    @{ op = 'save' },
    @{ op = 'expect'; target = 'editing'; text = 'false' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs, peakMs
```

As [verificações de estrutura](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1) testam esses exemplos com documentos em linha e uma biblioteca temporária. Execute-as separadamente das verificações baseadas em sessão.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` lista os ambientes de teste, nomes de ações e parâmetros atuais. `BeginSession` inicia um editor isolado. `Perform` executa de 1 a 64 ações na ordem indicada e para na primeira falha. `Inspect` retorna o estado atual e `EndSession` libera o espaço de trabalho. Só pode haver uma sessão ativa por vez. Use o token recebido em cada operação da biblioteca durante o teste.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank'; bShowWindow = $false }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $preview = & $import @options -Session $start.session
    $trial = & $import @options -Session $start.session -Apply -IncludeAttachments -Plan $preview
    $trialDoc = $scope + @{ documentId = $trial.documentId }
    $trialPage = $trialDoc + @{ sheetId = $trial.sheetId }
    $trialRead = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $trialPage
    if (-not $trialRead.ok) { throw $trialRead.error }
    $trialIssues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $trialDoc
    if (-not $trialIssues.ok) { throw $trialIssues.error }
    $trialRead | Select-Object documentId, sheetId, length
    $trialIssues | Select-Object total, items
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

### Testar o editor visual

O conjunto de ferramentas de verificação pode examinar uma planilha importada na mesma biblioteca temporária. Primeiro, encerre a edição inicial com `preview`. `openSheet` aceita apenas IDs de documento e de planilha dessa sessão. Cada documento de teste permite até 12 planilhas de no máximo 65.536 unidades UTF-16 cada.

A ação `reference` exige em `text` um proprietário que possa ser resolvido ou um membro exposto. Ela fornece o resultado de uma única seleção à função de retorno real da edição. Use `target = 'card'` em um parágrafo vazio para testar o comando de barra correspondente ou `target = 'inline'` com posição e comprimento para conservar o texto selecionado como rótulo. Em tabelas, selecione uma única célula com `range` e use `target = 'cell'`. O texto existente vira o rótulo. Células vazias recebem o rótulo padrão. Seleções de várias células ou células com imagem ou várias linhas são rejeitadas.

O teste autônomo a seguir usa os parâmetros de conexão e conjuntos de ferramentas anteriores. Ele cria um documento temporário, abre-o no editor de verificação, vincula suas cinco primeiras letras e confirma que salvar leva de volta ao modo de leitura. Uma segunda etapa altera uma frase na mesma planilha temporária.

```powershell
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank' }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $submission = @{ title = 'Navigation'; markdown = 'Actor location in world space.' }
    $request = $scope + @{ submission = $submission }
    $preview = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $preview.ok) { throw $preview.error }
    $submission.expectedId = $preview.documentId
    $submission.revision = $preview.revision
    $submission.bApply = $true
    $demo = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $demo.ok) { throw $demo.error }
    $steps = @(
        @{ op = 'preview' },
        @{ op = 'openSheet'; target = $demo.documentId; text = $demo.sheets[0].sheetId },
        @{ op = 'edit' },
        @{ op = 'reference'; target = 'inline'; text = 'ueasset:/Script/Engine.Actor'; index = 0; offset = 0; length = 5 },
        @{ op = 'expect'; target = 'contains'; text = '[Actor](ueasset:/Script/Engine.Actor)' },
        @{ op = 'save' },
        @{ op = 'expect'; target = 'editing'; text = 'false' }
    )
    $verified = Invoke-MDHarborTool @fixture -Name Perform -Arguments ($scope + @{ actions = $steps })
    if (-not $verified.ok) { throw $verified.error }
    $verified | Select-Object performed, actionsMs, peakMs, inspectMs, documentId, sheetId

    # A new read after saving supplies the current published revision.
    $sheet = $scope + @{ documentId = $verified.documentId; sheetId = $verified.sheetId }
    $old = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $old.ok -or -not $old.complete) { throw 'Expected one complete sheet.' }
    $edit = $sheet + @{ revision = $old.revision; before = 'world space'; after = 'world coordinates' }
    $plan = Invoke-MDHarborTool @library -Name PatchSheet -Arguments $edit
    if (-not $plan.ok -or $plan.line -ne 1 -or $plan.applied) { throw 'Unexpected preview.' }
    $published = Invoke-MDHarborTool @library -Name PatchSheet -Arguments ($edit + @{ bApply = $true })
    if (-not $published.ok -or -not $published.applied) { throw 'The edit failed.' }
    $new = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $new.ok -or $new.markdown -cne $old.markdown.Replace($edit.before, $edit.after)) { throw 'Unexpected content.' }
    $new | Select-Object sheetId, markdown
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

Um lote bem-sucedido informa o tempo de trabalho síncrono do editor em `actionsMs`, a ação mais demorada em `peakMs` e `peakIndex` e o tempo de captura do estado em `inspectMs`. As medições excluem o agendamento HTTP, a serialização e a renderização pendente do navegador. Um lote com falha para imediatamente. As ações anteriores ficam disponíveis para inspeção.

Execute em sequência as [verificações de interação](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) e as [verificações de biblioteca](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1). Selecione `-Language ja` para texto de teste em japonês ou `en` para inglês. Os testes conferem os rótulos e tabelas do Markdown exportado. O PowerShell 7 também verifica a renderização com `ConvertFrom-Markdown` sem abrir URLs. O controlador de interação testa os manipuladores do Slate para entrada de texto, composição e arquivos arrastados. Ele não automatiza o método de entrada do sistema nem o Explorador de Arquivos.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### Verificar edições em tabelas sem abrir janelas

Use os dados de teste `table` com `RunScenario`. Selecione a origem com `range` e passe a célula superior esquerda do destino a `exchange`. Ao mover `A2:B2` para `B2`, `Board` passa para `A2` e `Box` e `Cut` ocupam `B2:C2`.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'table'; actions = @(
    @{ op = 'range'; target = 'A2:B2' },
    @{ op = 'exchange'; target = 'B2' },
    @{ op = 'expect'; target = 'range'; text = 'B2:C2' },
    @{ op = 'range'; target = 'A2' },
    @{ op = 'expect'; target = 'selection'; text = 'Board' },
    @{ op = 'size'; target = 'column'; text = '176' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs
```

- Em `row` ou `column`, defina `target` como `beforegroup` ou `aftergroup` para inserir, antes ou depois da seleção, o mesmo número de linhas ou colunas vazias.
- Selecione um intervalo com `range`. Use `row` ou `column` com `target = 'select'` para selecionar as linhas ou colunas inteiras do intervalo. Para uma única célula, mesmo mesclada, `cellMode` aceita `edit` e `select`. Consulte `cellEditing` antes de digitar.
- `sort` usa a coluna em que termina a seleção. Em `target`, defina `ascending`, `descending`, `clear` (ordem original) ou `apply` (gravar a ordem exibida em uma única alteração que pode ser desfeita). Confira `sortColumn` e `sortDirection` com `Inspect` ou `expect`. Os dois ficam vazios sem classificação temporária.
- Em `fill` e `repeat`, informe a última célula de destino em `target`. Defina `text = 'blanks'` para preencher apenas as células vazias da tabela existente.
- Em `size`, escolha `row` (altura mínima de 32 a 812 px), `column` (largura de 72 a 1216 px, incluindo o espaçamento interno) ou `percent` (largura da tabela de 20 a 100%) em `target`. Informe em `text` um inteiro como cadeia de caracteres ou `auto`. Com `fit`, use `column` para preencher o espaço restante ou `fixed` para manter as larguras em pixels.
- Selecione uma célula e use `cellBlock` com `target = '/h2'` para acrescentar um título ao final. Só são aceitos comandos locais integrados compatíveis com a célula. Seletores, chamadas de extensões e tabelas aninhadas ficam de fora.
- Use `web` com o `index` do bloco e `target = 'card'` ou `'inline'`. Passe o endereço HTTP(S) em `text` e, para selecionar texto, informe `offset` e `length`. Omita `text` ao converter um link inteiro. Em um cartão, use `title`, `description` ou `address` como `target` para editar o campo. A ação não usa a rede nem a área de transferência.
- Durante uma sessão, `Inspect` mostra `fillColumn` (vazio quando não definido), `widthPercent`, `columnPixels` e `rowPixels`. Um valor de zero pixels indica que não há uma medida comum disponível.

### Verificar o código-fonte e a renderização do Mermaid separadamente

As verificações de interação inserem `/mermaid`, editam o código-fonte, salvam e reabrem o conteúdo. O resultado informa `mermaid.source` e `mermaid.rendering` separadamente. No espaço de trabalho oculto padrão, a renderização recebe o status `skipped` com o motivo `hidden`.

Adicione `-Visible` para permitir uma janela de verificação sem tomar o foco na tela principal. O script aguarda o carregamento da prévia opcional. Se ela informar `unavailable` ou `installing`, o script verifica se o editor alternativo ainda consegue salvar o código e registra o motivo para pular a renderização. Erros inesperados, tempo de espera esgotado ou perda do renderizador durante o teste causam falha. Use `-Visible -RequireMermaid` para exigir recuperação após erro de sintaxe, troca de tema, acompanhamento de revisões e redesenho nos modos de edição e leitura.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

Siga o [guia do editor](Guide.md) para instalar e ativar a extensão Mermaid antes de exigir a saída renderizada. `Install-Mermaid.bat -Check -NoPause` verifica o ambiente de execução local. Com o renderizador ativo, `theme` e `refresh` funcionam nos modos de leitura e edição. A ação `code` exige o modo de edição. O conjunto de ferramentas de verificação não instala software.

[AI skills](Skills.md)
