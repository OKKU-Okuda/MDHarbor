# Guia de uso do MDHarbor

[Visão geral](../../README.md) · [Formatos Markdown](Markdown.md) · [Habilidades do projeto](Skills.md) · [Unreal MCP](UnrealMcp.md) · [Controle de versão](SourceControl.md)

No Unreal Editor 5.9, abra **Janela → MDHarbor** ou execute `MDHarbor.Open` no console do editor. Para abrir um documento específico, acrescente um espaço e o ID do documento ao comando.

Na tela inicial vazia, escolha **Criar documento** ou **Importar Markdown**. Pressione `F1` para buscar comandos no **Guia rápido**. A busca de planilhas aparece quando você adiciona o primeiro documento.

As novas bibliotecas ficam em `MDHarborDocs/`, na raiz do projeto. Se existir apenas a pasta anterior, o MDHarbor continua usando essa pasta. Se ambas existirem, `MDHarborDocs/` tem prioridade.

## Localizar ou criar uma planilha

1. Use **+** acima da árvore à esquerda para criar pastas e documentos. Passe o ponteiro sobre uma linha para ver o responsável e o status. Clique no título do documento ou pressione `Ctrl+P` para pesquisar documentos e planilhas. Separe as palavras com espaços, escolha com as setas e pressione `Enter`.
2. Use as abas inferiores para mudar de planilha. Uma linha identifica a planilha atual e um ponto indica um rascunho. Percorra as abas com a roda do mouse ou as setas. O menu de planilhas mostra os nomes completos. O carregamento em segundo plano prioriza a seleção mais recente. `Esc` ou digitar na planilha anterior cancela a mudança.
3. Durante a edição, clique em **+** ao lado das abas e digite um nome. Para alterá-lo, clique duas vezes na aba, escolha **Renomear** no menu de contexto ou pressione `F2`. `Enter` confirma e `Esc` cancela. Nomes repetidos geram um aviso. Cancelar o nome de uma nova planilha mantém a planilha. Renomear preserva o ID, o caminho do Markdown, o rascunho e o histórico de edição.

Use **Estrutura** para ir aos títulos e **Relacionados** para consultar links, anexos e histórico. Em janelas estreitas, procure outras opções em **…**. Pressione `Esc` ou clique fora do painel flutuante para fechá-lo. O modo de foco oculta os painéis laterais, as abas e o rodapé. Ajuste o zoom de 80 a 150% no canto inferior direito. Clique no número para redefini-lo. O zoom e a largura da página valem para a janela. **Largura total** salva a largura da tabela na planilha.

### Editar planilhas em japonês e inglês

1. Durante a edição, abra **▼** ao lado de **+** na barra de abas inferior. Escolha **Criar planilhas em japonês e inglês** e digite um nome comum como `Signal`. Isso adiciona `Sheets/Signal.ja.md` e `Sheets/Signal.en.md`. Se um dos arquivos ou rascunhos já existir, escolha outro nome.
2. Use **JA** e **EN** fora da área de texto para escrever e salvar cada tradução no UE. Você fornece o texto traduzido. Cada planilha mantém seu próprio rascunho e histórico de ações para desfazer. É possível renomear as abas separadamente.
3. Também é possível alternar entre planilhas existentes quando o mesmo documento inclui `Name.ja.md` e `Name.en.md` na mesma pasta. Ao abrir o documento, o MDHarbor prioriza o idioma do editor do UE se houver uma tradução da primeira planilha nesse idioma. Os links e o histórico que especificam uma planilha sempre abrem essa planilha.

### Prévia rápida

Pressione `Ctrl+Shift+P` para abrir a planilha atual em uma janela separada, somente para leitura. Você também pode clicar com o botão direito em uma aba ou documento e escolher **Prévia rápida**. Repita para comparar várias planilhas lado a lado.

A prévia mantém uma cópia do conteúdo no momento da abertura. A planilha atual inclui as edições ainda não salvas. As demais são lidas do disco. Se você alterar a mesma planilha na janela principal, clique em **Ver texto principal** para trazer as edições confirmadas uma única vez, sem salvar. **Ver versão salva** ou `F5` recarrega o arquivo do disco. Só esta prévia muda. Cada janela tem pesquisa, seleção de planilha e largura de página independentes. Fechar o MDHarbor fecha todas as prévias.

Use **JA** ou **EN** no alto da prévia para ler a tradução salva. Clique em uma referência a um membro para ver os detalhes na própria prévia. **Buscar referências** leva às ocorrências publicadas. A lupa seleciona o ativo no navegador de conteúdo. A janela principal permanece na planilha que você está editando.

Use **Voltar** (`Alt+←`) e **Avançar** (`Alt+→`) para revisitar planilhas, traduções e referências. Cada janela mantém até 20 entradas no histórico, incluindo o rascunho como estava ao sair da planilha. Se um link falhar, a visualização e o histórico permanecem intactos. `F5` carrega a última versão salva. `Ctrl+F` pesquisa na prévia ativa. Pressione `Esc` para fechar a pesquisa e outra vez para fechar a janela.

## Preferências

Clique na engrenagem ou pressione `Ctrl+,` para abrir as cinco abas. `Esc` volta ao documento.

- Em **Geral e extensões**, configure o recarregamento automático e as extensões como Mermaid para seu usuário neste projeto. Você pode configurar separadamente **Verificar atualizações ao abrir uma planilha** e o recarregamento automático do disco.
- Em **Aparência**, escolha uma das quatro paletas. Selecione uma cor, digite um valor como `#126B86` e verifique a amostra e os avisos de contraste. Clique em **Aplicar tema** para salvar suas cores neste projeto.
- Em **Habilidades de IA**, clique em **Verificar status**. Confira os **Arquivos** de cada [habilidade](Skills.md) de importação, exportação, Unreal MCP ou referências. Aplique a que você precisa ao Codex, ao Claude Code ou a ambos e inicie uma nova sessão. Aqui também é possível ativar ou desativar os avisos de atualização ao iniciar o editor.
- **Atalhos** mostra os comandos integrados e os atalhos das extensões. Pressione `F1` para pesquisar diretamente por ação ou por uma combinação de teclas como `Ctrl+Shift+7`.
- **Configurações do projeto** abre as páginas do plugin para blocos de código e recursos de edição nas configurações do projeto Unreal. Alterações aqui podem afetar toda a equipe.

## Escrever no editor visual

Escolha **Editar** ou **Editar rascunho**, clique duas vezes no texto ou use o lápis ao lado do parágrafo. O seletor perto das abas alterna entre a edição visual, **Fonte**, **Dividir** e **Prévia**. Na divisão de uma janela estreita, o código-fonte pode aparecer acima da prévia. A prévia é atualizada após uma pausa na digitação. Blocos intactos preservam o Markdown original. Para controlar o HTML personalizado e os espaços, edite o código-fonte.

- Digite `/` em um parágrafo vazio. Filtre a lista, escolha com as setas e confirme com `Enter`. `Esc` fecha o menu. A consulta desaparece após a confirmação. No início da linha, também é possível digitar `#`, `##`, `###`, `-`, `1.`, `[]`, `- [ ]`, `- [x]` ou `>` seguido de um espaço. Textos compostos com um IME entram no rascunho após a confirmação.
- `/details` insere uma seção recolhível. No título, use `Enter` ou `Tab` para ir ao corpo e `Shift+Tab` para voltar. No corpo, `Enter` insere uma linha e `Ctrl+Enter` passa ao parágrafo seguinte. O triângulo controla a exibição atual. **Abrir por padrão** define o estado salvo.

### Ajustar a formatação e o espaçamento

- Arraste ou use `Shift` com as setas para selecionar vários parágrafos e itens de lista. A barra de formatação fica ao lado da seleção ou na parte superior quando falta espaço. Sem seleção, `Ctrl+B` e `Ctrl+I` afetam o que você digitar em seguida. Fechar `**negrito**`, `*itálico*` ou `~~tachado~~` aplica o estilo.
- Clique com o botão direito no texto ou pressione `Shift+F10` e abra **Formatação de texto**. Use `↑` e `↓` para escolher, `→` para abrir um submenu, `←` para voltar, `Enter` para aplicar e `Esc` para sair.
- Selecione algumas palavras e ajuste **Tamanho do texto** para 130%. O valor de 100% restaura o tamanho do parágrafo ou título. **Limpar formatação** remove os estilos da seleção e preserva links e títulos.
- Em **Espaçamento entre linhas e parágrafos**, experimente uma altura de linha de 1,5 e um espaço de 8 px após o bloco. O ajuste afeta o bloco inteiro, inclusive todos os itens de uma lista. Você também pode selecionar vários blocos para mudar o alinhamento ou escolher **Redefinir espaçamento**.

### Mover um item com seus subitens

- Clique em **…** ao lado do item ou clique com o botão direito no marcador. Clicar na caixa de seleção alterna o estado da tarefa. Alterar o marcador ou concluir tarefas pelo menu afeta apenas as linhas selecionadas.
- Em listas numeradas ou com marcadores, `Tab` aninha o item sob o anterior e `Shift+Tab` o faz subir um nível. O primeiro item precisa de um item anterior para ser aninhado. O segundo nível aparece como A., B., C. e mantém os marcadores numéricos no Markdown.
- Posicione o cursor no item pai. `Alt+↑` e `Alt+↓` movem o item entre outros do mesmo nível e `Ctrl+D` o duplica. Mover, duplicar e recuar incluem os subitens. **Adicionar item abaixo** cria outro item no mesmo nível do pai após o último subitem.
- Na tabela, `Tab` muda de célula. Use **Aumentar recuo** e **Diminuir recuo** no menu do item para mudar o nível.

### Mover ou trocar blocos inteiros

- Passe o ponteiro pela margem esquerda. Use **+** para inserir abaixo. Clique na alça de pontos para selecionar o bloco inteiro ou arraste-a até a linha de inserção para movê-lo. Use `Shift+clique` em outra alça para ampliar a seleção até esse bloco. Pressione `Ctrl+A` duas vezes para selecionar todos os blocos da planilha.
- Para mover para longe, clique com o botão direito na alça e abra **Mover ou trocar**. Escolha o início ou o fim da planilha ou selecione **Mover para antes de…** ou **Mover para depois de…**. Pesquise pelo número, pelo tipo ou por uma palavra da prévia. Escolha o resultado para mover a seleção.
- Experimente selecionar dois blocos seguidos. No mesmo menu, escolha **Trocar com outros 2 blocos…** e selecione o outro par pelos números. Os intervalos devem ter o mesmo tamanho e não podem se sobrepor. Os blocos intermediários ficam no lugar. `Ctrl+Z` desfaz a troca.

### Criar e editar links com Ctrl+K

- Ao colar uma URL HTTP ou HTTPS, você insere um link no texto, mesmo em uma linha vazia ou em uma célula. Selecione antes o texto que deseja usar como rótulo. O título sugerido é gerado a partir da URL sem acessar o site.
- Selecione texto ou coloque o cursor em um link e pressione `Ctrl+K`. Escolha **Em linha** ou, se disponível, **Cartão** para criar um bloco separado. Você também pode criar um cartão com `/linkcard`. Use o lápis para editar o título e a descrição.
- Pressione `Ctrl+Shift+K` para remover o link e manter o rótulo. `Ctrl+Z` desfaz a alteração.

### Importar Markdown e mídia

Importe arquivos `.md` ou `.markdown` em UTF-8 ou UTF-16 com BOM. O editor solicita confirmação para arquivos maiores que 8 MiB. É possível cancelar durante o carregamento. Coloque as imagens em `Attachments/` ao lado do arquivo, por exemplo `![Fluxo](Attachments/flow.png)`. Consulte a [sintaxe e os exemplos](Markdown.md) de alinhamento, imagens HTML e tabelas.

Use [`mdharbor-import`](Skills.md) no Codex ou no Claude Code. Com o [Unreal MCP](UnrealMcp.md), confira primeiro o destino e os anexos. Use `-AppendTo` com o ID do documento para adicionar uma planilha. Aplique o plano revisado com `-Plan $plan -Apply` e inclua `-IncludeAttachments` para as imagens. Para corrigir um trecho, passe ao `PatchSheet` a revisão do `ReadSheet` e contexto suficiente para localizar uma única ocorrência.

- Solte imagens ou vídeos na linha entre parágrafos. Um `Ctrl+Z` desfaz o grupo inteiro. No código-fonte, os arquivos entram no cursor ou após a seleção. Os anexos ficam com o rascunho até salvar.
- Cole uma imagem copiada do Explorador de Arquivos com `Ctrl+V` ou use `/image`. Ela substitui um parágrafo vazio ou aparece abaixo do atual. Também é possível colocar imagens nas células.

### Ajustar o tamanho e a posição de uma imagem

- Selecione uma imagem. Os botões de alinhamento e **Ajustar à largura** da barra de ferramentas têm efeito imediato quando aparecem. Arraste uma alça lateral ou um canto inferior e solte para definir o tamanho. Ao arrastar em **Ajustar à largura** ou **Tamanho original**, a largura passa a ser fixa em pixels. `Esc` cancela o arraste.
- Clique com o botão direito na imagem ou abra **Imagem** para editar caminho, descrição, largura e alinhamento juntos. `Tab` muda de campo. **Aplicar** ou `Enter` confirma tudo e carrega a nova imagem. Um único `Ctrl+Z` desfaz as alterações. Antes de confirmar, use **Cancelar**, `Esc` ou clique fora do painel para descartá-las.
- Mantenha o caminho da imagem em uma única linha. Em **Descrição**, use `Shift+Enter` para inserir uma quebra de linha ou cole várias linhas. Para visualizar a imagem no editor, use PNG ou JPEG. Em WebP e GIF, o editor preserva o link e mostra o nome do arquivo.
- **Ajustar à largura** acompanha a largura da página ou da célula. **Tamanho original** usa as dimensões do arquivo. Digite `320px` para fixar a largura (1–16384 px) ou `60%` para redimensionar a prévia padrão (10–300%). Se a prévia tem 420 px de largura, 60% equivalem a 252 px. Em janelas estreitas, a imagem diminui proporcionalmente e o tamanho solicitado é preservado.
- As imagens inseridas, inclusive em células, ficam no rascunho até que você salve. Abra **Imagens do rascunho** e escolha **Salvar planilha e imagens**. Compartilhe o arquivo Markdown salvo e `Attachments/` mantendo os caminhos relativos ou envie a pasta exportada inteira. **Exportar versão salva** não inclui rascunhos. Se uma imagem temporária for substituída fora do editor, o salvamento será interrompido e o rascunho será preservado. Insira a imagem de novo.

### Ativar as prévias do Mermaid

Clique na engrenagem e abra **Preferências** → **Geral e extensões**. Ative ou desative o Mermaid para o seu perfil. O link de configuração do diagrama abre as mesmas preferências. `/mermaid` insere um bloco de código. É possível ler e editar os blocos `mermaid` e `mmd` mesmo com a renderização desativada.

1. Use **Instalar do cache**, selecione o arquivo original `mermaid-11.14.0.tgz` com **Escolher arquivo .tgz…** ou escolha **Instalar Mermaid…** e autorize o download de `registry.npmjs.org` caso o cache esteja vazio. Abrir uma página não inicia nenhum download.
2. No Windows, você também pode clicar duas vezes em [Install-Mermaid.bat](../../Install-Mermaid.bat). Ele verifica os arquivos instalados e o cache local do npm antes de oferecer o download. Para instalar sem conexão, solte o arquivo compactado sobre o arquivo em lotes. O arquivo em lotes prioriza o PowerShell 5.1, incluído no Windows. Somente se ele não estiver disponível usa o PowerShell 7 instalado para todos os usuários. O Node.js é dispensável.
3. Execute `.\Install-Mermaid.bat -Check -NoPause` para verificar sem gravar arquivos. Após a instalação externa, escolha **Verificar novamente** nas preferências. Se a verificação falhar, mova o arquivo divergente, `LICENSE` ou `mermaid.min.js` em `Resources/ThirdParty/mermaid/`, para fora do plugin para preservá-lo e tente novamente. Consulte os [avisos de terceiros](ThirdParty.md).

Antes de executar um script baixado, confira a origem e verifique a assinatura e o estado de bloqueio nas propriedades do arquivo. `RemoteSigned` vale apenas para o processo filho. Mantenha a política de execução do sistema inalterada.

Se o diagrama não aparecer, leia o aviso ao lado do código. Use **Abrir configurações de extensões** para ativar o Mermaid ou instalar o renderizador. Durante a edição, clique no número da linha de um erro de sintaxe para ir até o problema. Se a prévia não iniciar, escolha **Tentar novamente**.

Em caso de erro de sintaxe, o último diagrama válido permanece visível. Corrija o código para redesenhá-lo. Os navegadores de diagramas fora da tela são liberados após algum tempo. Inicie a UE com `-NoMDHarborMermaid` para desativar a renderização nesta sessão.

## Trabalhar com tabelas

Em **Tabela**, escolha linhas e colunas incluindo o cabeçalho. As setas ajustam a grade, `Space` alterna a largura total e `Enter` insere a tabela. Para uma tabela pequena, use `/table`.

### Selecione quatro células

1. Em uma tabela de pelo menos três linhas e três colunas, clique em `B2` e digite um valor. Clique em **Selecionar** ou pressione `Esc` para encerrar a digitação. Use **Editar** para voltar ao texto.
2. Arraste de `B2` até `C3`. O endereço `B2:C3` abrange quatro células. Um traço na borda dos cabeçalhos indica a posição da seleção. O fundo colorido do cabeçalho indica que toda a linha ou coluna foi selecionada.
3. Use **Linha** para as linhas 2 e 3, **Coluna** para as colunas B e C ou **Célula** para as quatro células. Em uma janela estreita, abra **Célula** para encontrar outras ações.

Para manter a grade, escolha **Célula** → **Limpar apenas o conteúdo** ou pressione `Delete`. Ao excluir linhas ou colunas com uma seleção parcial, o vermelho marca toda a área afetada e uma contagem mostra quantas células serão removidas fora da seleção. Volte, confira a área com **Selecionar linhas inteiras primeiro** ou confirme com **Excluir linhas inteiras**. O mesmo vale para colunas.

Mesmo com linhas ou colunas inteiras selecionadas, a tecla `Delete` apaga apenas o conteúdo. O comando de exclusão no menu de linhas ou colunas exclui as linhas ou colunas selecionadas sem pedir confirmação. Se uma célula mesclada estender a seleção a outras linhas ou colunas, será preciso confirmar a exclusão. `Ctrl+Z` desfaz a alteração.

### Navegar, classificar e digitar

- Clique para digitar. `Tab` e `Shift+Tab` avançam e recuam entre células. Na última célula de uma tabela sem classificação, `Tab` adiciona uma linha. Abaixo da tabela, use **Adicionar linha** ou **Adicionar coluna**. `Enter` confirma e desce, saltando mesclagens verticais, até a última linha. Em uma lista ou código, adiciona uma linha. `Shift+Enter` insere uma quebra de linha e `Ctrl+Enter` durante a digitação acrescenta uma linha à tabela.
- `Esc` seleciona a célula. Use as setas para mover e `Shift+setas`, arraste ou `Shift+clique` para ampliar. `Enter` ou `F2` retoma a edição. Desfazer e refazer voltam à célula alterada. `Delete` limpa só os valores. `Ctrl+G` aceita `B38`, `B2:D8`, `A:C` e `2:8` e caracteres de largura total, na ordem exibida.
- Arraste sobre números de linha ou letras de coluna para selecionar, mesmo que já estejam selecionados. Para mover, arraste a alça de pontos ao lado do número ou da letra e solte em um destino visível. Clique com o botão direito para duplicar ou excluir. Para mover ou remover um cabeçalho protegido, primeiro desative a opção de cabeçalho em **Linha** ou **Coluna**.
- A primeira linha pode permanecer visível. Em tabelas largas, use **Usar primeira coluna como cabeçalho**. Cabeçalhos maiores que 30% da área visível não são fixados. `Shift+roda do mouse` rola na horizontal. `PageUp` e `PageDown` rolam na vertical, com `Shift` para ampliar.
- As setas do cabeçalho alternam entre ordem crescente, decrescente e original. Item 2 vem antes de Item 10. Os espaços vazios ficam no fim. A classificação muda somente a exibição. Antes de alterar a estrutura das linhas, mesclar células, trocar valores ou adicionar linhas pelo preenchimento, escolha **Restaurar ordem original** ou **Aplicar esta ordem**. A segunda opção grava a ordem visível na planilha. `Ctrl+Z` restaura a exibição classificada.
- Selecione dois ou mais números para ver contagem, soma e média. Cabeçalhos, vazios e textos com unidades ficam de fora.
- A pesquisa destaca a célula mesclada inteira e mostra a linha correspondente. Escolha o resultado ou pressione `Esc` durante a edição para trabalhar na célula. Confira as substituições em massa de tabelas HTML no código-fonte.

### Inserir e mover

- Passe o ponteiro sobre **+** ao lado do número da linha ou da letra da coluna para ver a linha de inserção. Clique para inserir abaixo ou à direita. Segure `Shift` para inserir acima ou à esquerda. Mesmo se selecionar várias linhas, **Linha** → **Inserir 1 linha abaixo** acrescenta apenas uma. Para inserir a mesma quantidade da seleção, use a opção com esse número. **Coluna** → **Inserir 1 coluna à direita** ou `Ctrl+Shift+J` adiciona uma coluna.
- Selecione uma célula, inclusive uma mesclada. **Adicionar** ou `Ctrl+Shift+M` acrescenta um elemento, como uma imagem, ao final sem substituir o texto. Durante a edição, o novo elemento entra logo abaixo do atual.
- Com as células selecionadas, `Shift+Space` seleciona todas as linhas do intervalo, `Ctrl+Space` as colunas e `Ctrl+Shift+Space` a tabela inteira. Mova as linhas com `Alt+Shift+↑/↓` e as colunas com `Alt+Shift+←/→`.

### Trocar dois intervalos pelo endereço

1. Em uma tabela com pelo menos cinco colunas e seis linhas, selecione `B2:C3`. Abra **Trocar** → **Escolher destino…**.
2. Digite apenas o endereço da célula superior esquerda do destino, `D5` ou `Ｄ５`. Na prévia, confira se a origem `B2:C3` e o destino `D5:E6` ocupam duas linhas e duas colunas cada um.
3. Escolha **Trocar** ou pressione `Enter` para trocar os valores. Cada célula mantém seu alinhamento. `Esc` cancela antes de confirmar e `Ctrl+Z` desfaz a troca depois.

Para uma célula ou seleção parcial, você também pode arrastar os pontos da célula superior esquerda até um destino visível. Para mover linhas ou colunas inteiras, use os pontos do cabeçalho. Nos dois modos de troca, os intervalos devem caber na mesma tabela e evitar células mescladas. Não é possível trocar cabeçalhos por dados.

### Mesclar células e desfazer a mesclagem

1. Selecione um retângulo como `B2:C3` e clique em **Mesclar**. Separe cabeçalhos e corpo. Os valores ficam em linhas da esquerda para a direita, de cima para baixo. A área funciona como uma só célula.
2. **Desfazer mesclagem** restaura as posições se o número de linhas de texto não mudou. Caso contrário, o conteúdo editado fica na célula superior esquerda. Clique com o botão direito no intervalo para desfazer várias mesclagens. O formato usa `rowspan` e `colspan` em HTML. Ao desfazer a última mesclagem, tabelas compatíveis voltam à sintaxe de barras verticais. Sobreposições e tabelas que exigem mais de 2.048 células vazias adicionais mantêm o HTML original.

### Redimensionar linhas, colunas e tabelas

- Arraste uma borda ou os traços diagonais do canto inferior direito. Selecione várias linhas ou colunas inteiras para ajustá-las juntas. Clique duas vezes em uma borda para voltar ao tamanho automático.
- Em **Tamanho**, escolha 25%, 50%, 75% ou 100% de largura, fixe as larguras atuais em pixels ou atribua o espaço restante a uma coluna. Clique de novo no botão de largura total para restaurar a largura anterior. Você também pode igualar as larguras, ajustar as linhas à maior altura selecionada ou informar medidas exatas.
- Defina a largura da tabela em porcentagem e a largura das colunas e a altura mínima das linhas em pixels. `Tab` apenas muda de campo. `Enter` ou **Aplicar** confirma todos os campos de uma vez. Um único `Ctrl+Z` desfaz a alteração. `Esc`, **Cancelar** ou um clique fora do formulário descarta os valores pendentes.

### Preencher células ou estender uma série

- A alça de preenchimento fica oculta durante a digitação. Pressione `Esc` para selecionar a célula. Digite `Etapa01` em B2 e `Etapa02` logo abaixo, em B3. Selecione as duas células e arraste o quadrado do canto inferior direito até a célula vazia B4 para obter `Etapa03`. Para uma série horizontal, comece com duas células lado a lado. Uma cor de aviso destaca os valores que serão substituídos. Confira o último valor e as linhas e colunas adicionadas. Ao soltar, segure `Ctrl` para repetir ou pressione `Esc` para cancelar. Um clique duplo preenche espaços ao longo dos dados vizinhos até o próximo valor existente. Arrastar pode sobrescrever valores.
- Em **Preencher**, confira a origem, o destino e quantos valores serão substituídos. Com uma linha, **Copiar de cima** usa a linha imediatamente acima. Com várias, **Copiar a primeira linha para baixo** usa a primeira linha de dados selecionada. O mesmo vale para as colunas, da esquerda para a direita. Se o destino contiver valores e células em branco, abra o comando de cópia e escolha **Preencher só as células em branco** para manter os valores existentes.
- O preenchimento à direita a partir de uma coluna inteira preserva a linha de cabeçalho. Células de origem vazias não apagam os valores existentes. Com `B2:C3` selecionado, `Ctrl+D` copia B2:C2 para B3:C3 imediatamente e `Ctrl+R` copia B2:B3 para C2:C3. Abra **Preencher** para conferir as substituições antes de copiar.
- **Preencher** também aceita decimais e dígitos de largura total. Links e códigos com larguras de dígito variadas se repetem sem mudanças. Com um intervalo selecionado, `Ctrl+Enter` preenche em massa. Se houver células vazias e ocupadas, a opção inicial afeta apenas as vazias. Confira a contagem antes de aplicar. Os cabeçalhos são mantidos. Uma ação desfaz toda a operação.

### Trocar dados com planilhas eletrônicas

Cole um retângulo com pelo menos 2 × 2 valores separados por tabulações em um parágrafo vazio para criar uma tabela com cabeçalho. Ao colar em uma célula, ela se torna o canto superior esquerdo e novas linhas ou colunas podem ser adicionadas. Um intervalo menor se repete quando se encaixa exatamente. Use `Ctrl+C`, `Ctrl+X` e `Ctrl+V` em intervalos. **Célula** → **Copiar tabela inteira (tabulações)** copia a tabela na ordem exibida, com Markdown. No menu de contexto, é possível copiar apenas o texto visível.

Desfaça a mesclagem antes de preencher ou colar várias células que a atravessem. É possível colar um valor em uma única célula mesclada selecionada. A tabela ampliada admite até 2.048 células, a colagem até 524.288 caracteres e o preenchimento até 1.048.576 caracteres gerados.

## Vincular documentos ao Unreal

- No Navegador de Conteúdo, clique com o botão direito nos ativos. Em **MDHarbor**, escolha **Abrir documento relacionado** e selecione a planilha e a linha para acessar o parágrafo ou a célula, incluindo os rascunhos.
- Use **Inserir link ou criar documento** para inserir na planilha atual, escolher outra ou criar um documento a partir da seleção. Links existentes são reutilizados. Com um único ativo compatível selecionado, **Vincular propriedade ou função…** permite escolher o membro antes do destino.
- Arraste ativos, cole uma referência copiada ou use `Ctrl+Shift+A` ou `/asset`. Use `/spec` para inserir um link para um documento ou uma planilha. Selecione um texto e pressione `Ctrl+K` para usá-lo como rótulo. Em uma célula, selecione um trecho ou use `Esc` para vincular a célula simples inteira. Clique ao ler ou use `Ctrl+clique` ao editar. **Relacionados** lista referências e permite localizar ativos no Navegador de Conteúdo.
- Use `/reference`, `/class`, `/property` ou `/function`. Escolha um tipo C++ nativo, Blueprint ou Data Asset. Filtre por nome de exibição, declaração ou categoria entre propriedades visíveis ou editáveis, despachantes expostos e funções que podem ser chamadas. Abrir a referência mostra a declaração e a assinatura sem executar a função. **Buscar referências** localiza outras planilhas e linhas. Configure o editor de código para abrir uma definição C++.
- Digite `/parameter` ou `/pin` e escolha o proprietário, a função e uma entrada, uma saída ou um valor de retorno visível. Na lista de membros, use **Pinos** ao lado da função. `Esc` restaura a pesquisa anterior. Pelo parâmetro, acesse a função ou o proprietário. A busca por referências considera apenas esse pino.
- `[Actor.GetActorLocation()](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)` mantém o rótulo no Markdown comum. Células mescladas usam links HTML. Renomear preserva os rótulos personalizados. Exemplos de código e comentários são ignorados. Excluir um ativo deixa o link. Corrija-o com **Escolher destino**. Links antigos quebrados não bloqueiam outras alterações. Novos links quebrados permanecem no rascunho até a correção.

### Exibir referências do Unreal no texto ou em cartões

Durante a leitura, os links do UE em parágrafos e tabelas mostram o nome de exibição disponível para identificadores gerados. Os rótulos personalizados permanecem como foram escritos. A edição e o arquivo Markdown preservam os identificadores originais. Passe o ponteiro sobre ele para ver o nome de exibição disponível, o tipo ou a assinatura e o destino. Quando a referência ocupa uma linha inteira, o nome de exibição do UE aparece primeiro, seguido pelo rótulo personalizado, se houver. O MDHarbor usa os metadados disponíveis sem carregar o ativo para descobrir seu nome.

Quando a referência ocupa uma linha inteira, escolha **Mostrar como cartão de link** para manter o tipo e o caminho visíveis. Durante a edição, **Converter em link no texto** remove o marcador `<!-- mdharbor:card -->` do fim da linha. Na leitura ou na prévia rápida, a mudança é temporária. O exemplo mostra as tags do ator em um cartão.

```md
[Identification tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Salvar, comparar e sincronizar

O rascunho é salvo após cerca de meio segundo de pausa, a cada cinco segundos de digitação contínua e ao mudar ou fechar a planilha. **Sair da edição** volta à leitura e preserva o rascunho. **Descartar rascunho…** solicita confirmação antes de excluí-lo. **Salvar** publica apenas a planilha atual, os anexos e metadados e volta à leitura. Salve as alterações em **Detalhes do documento** antes de sair, pois são independentes do rascunho do texto.

Abra **… → Atualizar arquivos**. Na leitura, `F5` recarrega o arquivo local. Durante a edição, verifica o arquivo e oferece uma comparação se houver alterações. **Verificar atualizações** não baixa arquivos. **Sair da edição** mantém o rascunho. Salve ou descarte o rascunho antes de obter a última versão.

Nas preferências, ative **Recarregar alterações externas automaticamente** para atualizar a visualização de leitura quando os arquivos mudarem. Se outra janela mudar ou excluir o rascunho, o salvamento automático para. Abra **Comparar**. A versão do disco está à esquerda e seu texto à direita. Copie o necessário antes de escolher **Descartar minhas alterações e recarregar**. Se o arquivo mudar durante a comparação, compare novamente. **Voltar** preserva seu texto.

Com o controle de versão conectado, o MDHarbor verifica se há atualizações ao abrir uma planilha. Se você alternar rapidamente entre abas, a verificação será feita na última planilha escolhida. A opção **Preferências → Geral e extensões → Verificar atualizações ao abrir uma planilha** fica ativada por padrão.

A seta para baixo indica uma atualização e o aviso sinaliza um conflito. Confira o estado em **Relacionados → Controle de versão** ou escolha **Verificar atualizações** para verificar novamente. O Git compara com a última versão obtida da ramificação upstream. Para incluir commits mais recentes, faça primeiro um fetch no cliente Git. A verificação automática não exibe notificações. Se o estado não tiver sido verificado, faça uma verificação manual para ver os detalhes.

O Perforce verifica arquivos incluídos na `View` do cliente e já sincronizados com o seu espaço de trabalho. Para caminhos que contêm `*`, `#`, `@`, `%` ou `...`, use o cliente do Perforce para verificar e sincronizar o arquivo.

Com Perforce ou Subversion, conclua a edição e resolva os rascunhos antes de usar **Obter última versão**. Essa ação atualiza apenas o arquivo Markdown atual. Com Git e outros provedores, sincronize pelo cliente e pressione `F5`. Consulte o [controle de versão](SourceControl.md) para sincronizar o projeto. Em `MDHarborDocs/`, compartilhe `spec.json`, `Sheets/*.md` e os anexos definitivos em `Attachments/`. Mantenha `.mdharbor_drafts/` no computador. A exclusão pode remover rascunhos e mídia temporária.

A janela pode recuperar o histórico de até oito planilhas recentes se o texto for idêntico. Conflitos, processamento de mídia, arquivos grandes e o fechamento da janela podem impedir a recuperação.

## Atalhos de teclado

Os exemplos usam os nomes das teclas do Windows. No macOS, siga as indicações de `Cmd` no editor. Os menus, as dicas de ferramentas e o guia usam a mesma notação. Pressione juntas as teclas ligadas por `+`. As barras separam alternativas ou ações na ordem indicada. A ação depende do controle com foco. Nas tabelas, selecionar células e digitar em uma célula são modos distintos.

| Teclas | Ação |
| --- | --- |
| `F1` / `Ctrl+,` | Pesquisar atalhos ou abrir as preferências |
| `Ctrl+P` | Localizar documento ou planilha |
| `Ctrl+Shift+P` / `Ctrl+Shift+E` | Abrir uma prévia independente ou começar a editar |
| `Ctrl+\` | Mostrar ou ocultar a árvore de documentos |
| `Ctrl+Shift+O` | Mostrar ou ocultar a estrutura |
| `Ctrl+Shift+L` | Alternar o modo de foco |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Ampliar, reduzir ou redefinir o zoom |
| `Alt+←` / `Alt+→` | Voltar ou avançar |
| `Ctrl+PageUp` / `Ctrl+PageDown` | Planilha anterior ou seguinte |
| `Ctrl+E` | Alternar o código-fonte e restaurar a seleção se o texto e a posição coincidirem |
| `Ctrl+Shift+1` / `Ctrl+Shift+2` | Alternar a largura da página ou dividir a tela entre origem e prévia |
| `F5` | Recarregar ou comparar |
| `Ctrl+F` / `Ctrl+H` / `Ctrl+Shift+F` | Localizar, substituir ou pesquisar no documento inteiro |
| `Enter` / `Shift+Enter` / `Esc` | Na pesquisa, próximo, anterior ou fechar. `F3` e `Shift+F3` também navegam |
| `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z` | Desfazer, refazer ou atalho alternativo para refazer |
| `Ctrl+B` / `Ctrl+I` / `Ctrl+Shift+X` | Negrito, itálico ou tachado |
| `Ctrl+Shift+B` | Alternar a formatação de código no texto |
| `Ctrl+U` / `Ctrl+Shift+H` | Sublinhar ou realçar |
| `Ctrl+Shift+\` | Limpar a formatação da seleção no editor visual |
| `Shift+F10` | Abrir o menu de contexto de um campo de texto |
| `Ctrl+K` / `Ctrl+Shift+K` | Editar um link ou removê-lo mantendo o texto formatado |
| `Ctrl+Shift+C` | Copiar a seleção como Markdown |
| `Ctrl+↑` / `Ctrl+↓` / `Ctrl+Home` / `Ctrl+End` | Mover por parágrafo, para o início ou fim. Segure `Shift` para selecionar |
| `Alt+↑` / `Alt+↓` / `Ctrl+D` | Mover um parágrafo ou item de lista para cima ou para baixo, ou duplicá-lo |
| `Ctrl+Alt+0` / `Ctrl+Alt+1` / `Ctrl+Alt+2` / `Ctrl+Alt+3` | Corpo ou títulos de nível 1 a 3 |
| `Ctrl+Shift+7` / `Ctrl+Shift+8` / `Ctrl+Shift+9` | Lista numerada, com marcadores ou de tarefas |
| `Enter` / `Shift+Enter` / `Ctrl+Enter` | Dividir o parágrafo, quebrar a linha ou adicionar um parágrafo |
| `Shift+↑` / `Shift+↓` / `Alt+↑` / `Alt+↓` | Com uma alça, ampliar ou mover a seleção |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+D` / `Ctrl+V` | Copiar, recortar, duplicar ou substituir blocos por Markdown |
| `Delete` / `Esc` | Excluir blocos ou limpar a seleção |
| `Tab` / `Shift+Tab` / `Enter` | No código-fonte, recuar, remover recuo ou continuar lista ou citação. `Enter` em um item vazio encerra a lista |
| `Ctrl+G` / `F2` | Ir ao intervalo ou editar a célula. `F2` renomeia a aba |
| `Ctrl+Space` / `Shift+Space` / `Ctrl+Shift+Space` | Selecionar todas as colunas do intervalo, todas as linhas ou a tabela inteira |
| `Ctrl+D` / `Ctrl+R` | Copiar imediatamente para baixo ou para a direita. Use **Preencher** para conferir as substituições antes de copiar |
| `Alt+Shift+←` / `Alt+Shift+→` / `Alt+Shift+↑` / `Alt+Shift+↓` | Mover colunas ou linhas |
| `Ctrl+Shift+J` / `Ctrl+Shift+M` | Inserir coluna à direita ou adicionar conteúdo à célula |
| `Ctrl+Shift+Enter` | Inserir um parágrafo abaixo da tabela |
| `Ctrl+S` | Salvar a planilha atual e voltar à leitura |

[Estender o editor](Extending.md) · [Localização](Localization.md) · [Executar testes](Testing.md)
