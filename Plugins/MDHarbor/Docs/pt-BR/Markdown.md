# Guia de escrita e exibição de Markdown

[MDHarbor](../../README.md) · [Guia de uso](Guide.md) · [Importação com o Unreal MCP](UnrealMcp.md) · [Habilidades do projeto](Skills.md)

Consulte os formatos aceitos pelo editor visual ao preparar uma especificação em outro aplicativo ou orientar um assistente. Outros visualizadores podem exibir o código-fonte de blocos personalizados ou ocultar o HTML.

Você pode continuar lendo, editando e salvando links de documentos, cartões, ajustes de parágrafos e tabelas, tamanhos de imagens e células mescladas do formato anterior. Para novos conteúdos, siga os exemplos desta página. Mantenha os exemplos de código e o texto comum como estão.

## Arquivos e anexos

- **Editor** — Abra um arquivo local `.md` ou `.markdown` por vez. UTF-8 funciona com ou sem marca de ordem de bytes (BOM). UTF-16 requer BOM. Remova caracteres nulos incorporados. O editor pede confirmação para arquivos com mais de 8 MiB.
- **Windows PowerShell 5.1 ou PowerShell 7 e MCP** — Use UTF-8. Cada importação aceita até 1.048.576 unidades de código UTF-16 e 32 imagens que somem no máximo 4 MiB. Os formatos aceitos são PNG, JPG, JPEG e WebP. Confira os anexos e adicione `-IncludeAttachments` ao aplicar um plano com imagens.
- Coloque os arquivos diretamente na pasta `Attachments/` ao lado do arquivo de entrada. Use barras normais nos links, `%20` para espaços e `%23` para um `#` literal. Mantenha os nomes reais dos arquivos no disco. Uma planilha em `Sheets/` usa `../Attachments/`. Na exportação, o caminho passa a ser `Attachments/`. Evite caminhos absolutos, compartilhamentos de rede, links simbólicos e referências arbitrárias a pastas superiores.

## Texto e listas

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

- Comece os títulos com um a seis `#` e um espaço. Separe os parágrafos com linhas em branco. Comece cada linha de citação com `>`. Para uma linha horizontal, repita pelo menos três vezes o mesmo caractere entre `-`, `*` e `_`.
- Também é possível usar `__texto__` para negrito e `_texto_` para itálico. Encoste os delimitadores no texto sem espaços internos. Use uma barra invertida para escapar sinais de pontuação. O código em linha fica entre crases simples. A referência e a definição de uma nota de rodapé compartilham o mesmo ID.
- Use `-`, `+`, `*` ou um número de até nove dígitos e um ponto, seguidos de espaço. Acrescente `[ ]`, `[x]` ou `[X]` após um marcador de lista. Recue itens consecutivos com dois ou quatro espaços ou uma tabulação. No editor, `Tab` aumenta o recuo e `Shift+Tab` o reduz. A edição pode ajustar a numeração e os recuos.
- Use números em todos os níveis. No editor visual, as três etapas abaixo de `Transfer` aparecem como A., B. e C. Os níveis seguintes alternam números e letras. Depois de Z vem AA.

## Alinhamento e HTML em linha

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

O texto é alinhado à esquerda por padrão. Especifique `left`, `center` ou `right` em `align` ou na propriedade CSS `text-align`. Mantenha cada elemento `p`, `h1` a `h6`, `ul` ou `ol` em uma única linha, incluindo as tags de abertura e fechamento. O texto alinhado à esquerda pode voltar a ser salvo como Markdown comum.

Os blocos alinhados e as células HTML aceitam `br`, `strong`/`b`, `em`/`i`, `del`/`s`/`strike`, `code`, `u`, `mark`, elementos `span` com cor ou tamanho, `a href` e `img src`. Atributos e estruturas aninhadas sem suporte podem mudar durante a edição. O HTML bruto, scripts e iframes aparecem como código-fonte, sem execução.

### Estilos de texto e espaçamento de parágrafos

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- Envolva o texto com `<u>` e `</u>` para sublinhar ou com `<mark>` e `</mark>` para realçar. Em um `span`, use `color` no formato `#RRGGBB`, `font-size` com uma porcentagem inteira de `70%` a `250%` ou ambos. O tamanho é relativo ao parágrafo ou ao título. Outros leitores podem ignorar esses estilos.
- Coloque o comentário opcional `mdharbor-text` na linha imediatamente anterior ao parágrafo, título, lista, citação, nota ou seção recolhível. Mantenha os espaços e a ordem dos campos do exemplo. `line` aceita um número inteiro de 100 a 240. Use 150 para altura de linha de 1,5 ou 0 para o valor padrão. `after` acrescenta de 0 a 48 px abaixo do bloco. Em uma lista, escreva o comentário uma vez, antes do primeiro item.
- Só citações, notas e seções recolhíveis aceitam `;align=center` ou `;align=right` no fim. Omita esse campo para alinhar à esquerda. Para os outros blocos de texto, use as tags HTML acima. Quando os dois números forem 0 e não houver campo de alinhamento, omita o comentário inteiro.

## Imagens e vídeos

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

Coloque cada bloco de mídia em uma linha própria. A primeira forma é a mais compatível com outros leitores. Uma imagem Markdown no meio do texto aparece como rótulo. Uma célula também pode conter uma imagem. Use `alt` para a descrição e `title` para o título opcional.

Escreva `src` em uma única linha. Em `alt` e `title`, use `&#10;` para inserir uma quebra de linha e `&amp;#10;` para exibir o texto literal `&#10;`. O editor normaliza as quebras da descrição para LF e salva a tag em uma linha, inclusive em células da tabela.

Nas imagens, `width=fill` acompanha a largura disponível da página ou célula. `width=auto` usa o tamanho original e `width=420px` fixa a largura em 420 pixels. Em HTML, um número sem unidade como `width="420"` indica pixels (1 a 16384). Mantenha `width="100%"` junto de `data-mdharbor-size="fill"` para que outros leitores também usem toda a largura.

Para definir as dimensões de imagens em células, use o formato HTML. Em imagens Markdown em uma linha própria, acrescente `px` ao valor em pixels para diferenciá-lo de uma porcentagem.

Escreva o sinal `%` (10–300%, padrão 100%). Para uma imagem isolada, a prévia padrão ajusta o original a uma área de até 420 × 260 px sem ampliá-lo. Se a prévia tem 420 px de largura, 60% equivalem a 252 px. Uma imagem pequena ou vertical pode ter uma largura inicial menor. No modo de porcentagem, a largura mínima é de 24 px antes do ajuste proporcional ao espaço disponível. Use porcentagens para vídeos.

Há prévia para imagens PNG e JPEG. Imagens WebP e GIF mantêm o link para o anexo e aparecem pelo nome do arquivo. A prévia aceita imagens de até 16384 px por lado. O arquivo e os dados de pixels decodificados têm um limite de 256 MiB cada. Os limites de importação via MCP indicados no início também se aplicam.

Use `align` para posicionar. Em `style`, `margin-left:auto` alinha à direita e o acréscimo de `margin-right:auto` centraliza a imagem. O sufixo `{width=60% align=right}` tem prioridade sobre os atributos da tag. Redimensionar ou alinhar a imagem pode converter o Markdown em HTML.

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

O editor também aceita imagens GIF e vídeos MP4, WebM, MOV ou M4V. A reprodução depende dos codecs disponíveis. Use o editor para importar esses arquivos. Uma URL remota não cria um anexo local.

## Tabelas

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

O cabeçalho e a linha separadora devem ter o mesmo número de colunas. `:---` alinha à esquerda, `:---:` centraliza e `---:` alinha à direita. Use `\|` para uma barra vertical em uma célula e `<br>` para uma quebra de linha. Deixe uma linha em branco depois da tabela.

O comentário opcional `mdharbor-table` fica na linha imediatamente acima da tabela. `width` aceita valores de 20 a 100 por cento. `fill=2` atribui a largura livre à segunda coluna. Em unidades do editor, `columns` aceita de 56 a 1200 e `heights` de 20 a 800. Zero ativa o dimensionamento automático. `cell-align` aceita endereços separados por vírgulas, como `A2:center,B3:right`. `first-row-header` e `first-column-header` aceitam `true` ou `false`.

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

A mesclagem de células usa os atributos HTML `rowspan` e `colspan`. Evite sobreposições e omita as células cobertas. Ao desfazer a última mesclagem, o editor pode restaurar a tabela Markdown original. Tabelas malformadas, com sobreposições ou com espaços vazios em excesso podem permanecer como código-fonte. Ao editar em outro aplicativo, mantenha os comentários de layout gerados.

## Links e referências do Unreal

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

Um pino usa `#function/Nome/parameter/Pino`. Codifique separadamente os dois nomes de reflexão com codificação percentual. O rótulo continua legível em Markdown. O link contém apenas metadados e exclui pinos ocultos ou internos.

Escreva cada link em uma linha. Se o destino contiver espaços ou parênteses, coloque-o entre `<` e `>`, como em `[Resumo](<mdharbor-spec:Design (v2)>)`. Uma URL HTTP ou HTTPS sozinha na linha aparece como link no texto e mantém a forma original. Substitua os caminhos de exemplo pelos IDs reais dos documentos, planilhas e ativos. Para propriedades expostas e funções que podem ser chamadas, use o seletor ou `ResolveReference` do MCP. Mantenha o destino e a codificação percentual retornados. Outros leitores podem exibir os rótulos mesmo sem abrir os links do Unreal.

Para mostrar um link da web, de documento, de planilha ou do Unreal como cartão, coloque o link sozinho em uma linha e acrescente `<!-- mdharbor:card -->` no fim. Sem a marca, o ícone de corrente e o rótulo aparecem como em uma frase. O texto entre colchetes é o rótulo, e o título opcional do Markdown serve de descrição. Omita a marca em frases e células. A exibição do cartão não acessa o site.

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Notas e seções recolhíveis

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

Use `:::note` com `info`, `warn` ou `alert`. Feche com `:::` em uma linha própria. Omita `open` para recolher a seção por padrão. Coloque o resumo antes do corpo do texto.

## Código e diagramas

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

Abra com pelo menos três crases ou tils, com recuo máximo de três espaços. Feche em outra linha repetindo o mesmo caractere pelo menos tantas vezes quanto na abertura. O nome opcional do arquivo vem depois da linguagem e de dois-pontos. O realce de sintaxe integrado reconhece os seguintes identificadores de linguagem.

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

Com a visualização opcional instalada e habilitada, `mermaid` e `mmd` exibem diagramas. Sem a visualização, o código continua editável. As [extensões](Extending.md) podem adicionar formas de exibição e ajustar a importação e a exportação.

## Salvar e importar novamente

O editor visual preserva o código-fonte intacto sempre que possível. Nos blocos editados, os delimitadores, os espaços e o HTML podem mudar. Confira a visualização do código se precisar de sintaxe exata. A exportação conjunta reúne as planilhas publicadas em um arquivo com dados do documento e títulos das planilhas. Copia os anexos referenciados e exclui os rascunhos privados. Importar novamente esse arquivo cria uma planilha, sem restaurar a divisão original.
