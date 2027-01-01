# Controle de versão e alterações externas

[MDHarbor](../../README.md) · [Guia do editor](Guide.md) · [Formatos Markdown](Markdown.md) · [Testes](Testing.md)

## Quais arquivos compartilhar

As novas bibliotecas ficam em `MDHarborDocs/`, na raiz do projeto. Se existir apenas a pasta anterior, o MDHarbor continua usando essa pasta. Se ambas existirem, `MDHarborDocs/` tem prioridade. Execute os exemplos a partir da raiz do projeto e ajuste o caminho à pasta em uso.

Inclua `spec.json`, `Sheets/*.md` e os arquivos referenciados em `Attachments/` na mesma alteração. Use `.mdharbor_folder.json` para compartilhar a ordem das pastas e `.mdharbor_templates/` para os modelos comuns. Revise as regras de exclusão com sua equipe.

Mantenha no computador local `.mdharbor_drafts/`, `.mdharbor_cache/`, `.tmp/`, os arquivos `*.lock` da raiz da biblioteca e os temporários `.mdharbor-*.writing` e `.mdharbor-*.backup`. As regras não afetam arquivos que já estão sob controle de versão.

## Revisar alterações em JSON

O editor salva em UTF-8 com quebras de linha LF e dois espaços de recuo por nível. Cada campo e cada item de uma lista ocupa uma linha própria. Objetos e listas vazios permanecem compactos. Abrir um manifesto antigo de uma única linha não altera a formatação.

Para reformatar os arquivos existentes, termine a edição e faça o checkout dos arquivos somente leitura que precisar alterar. Execute [o script de formatação](../../.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1) com Windows PowerShell 5.1 ou PowerShell 7 na raiz do projeto. Confira os caminhos na primeira execução. Use a segunda chamada com `-Apply` quando quiser aplicar as mudanças. Revise as diferenças de formatação separadamente das alterações de conteúdo.

```powershell
$format = './Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
& $format -Root ./MDHarborDocs
& $format -Root ./MDHarborDocs -Apply
```

O script verifica todos os metadados de documentos publicados, pastas e modelos antes de gravar. Ele confere novamente cada arquivo antes da substituição. Preserva a ordem das chaves, as sequências de escape, a notação dos números, os campos personalizados e a presença ou ausência de BOM UTF-8. Se a execução parar, verifique o que já foi alterado antes de tentar novamente. Os arquivos Markdown, anexos, rascunhos e cache permanecem intactos.

## Git e Perforce

Ao inicializar a biblioteca, o editor acrescenta as regras ausentes em `MDHarborDocs/.gitignore` e no arquivo local de exclusões do Perforce. Os comentários, as linhas existentes e os arquivos com nomes antigos são mantidos. Reabra o projeto depois de alterar as configurações do cliente.

- A busca começa em `MDHarborDocs/` e percorre as pastas superiores. O arquivo mais próximo com o nome definido em `P4CONFIG` que contenha `P4IGNORE` tem prioridade. O editor também consulta o ambiente do processo, as configurações do Perforce no Windows e `P4ENVIRO`.
- Para nomes separados por ponto e vírgula, o editor prioriza um nome local seguro já usado perto da biblioteca. Sem configuração, segue a convenção da pasta superior mais próxima, `.p4ignore` ou `p4ignore.txt`. Em uma área de trabalho nova, usa `.p4ignore`. Você pode usar nomes locais como `.p4ignore.local` ou `team.ignore`.
- Caminhos absolutos, referências a pastas superiores, subpastas e formatos inseguros ficam fora da gravação automática. Para listas externas ou somente leitura, acrescente as exclusões na configuração do cliente. O plugin não modifica arquivos das pastas superiores.

Execute o comando correspondente ao cliente instalado para verificar a regra aplicada. No arquivo do Perforce, use padrões de diretório como `/.mdharbor_drafts/`.

```powershell
git check-ignore -v -- MDHarborDocs/.mdharbor_drafts/Sample/Sheet.json
p4 -d (Resolve-Path -LiteralPath ./MDHarborDocs).Path ignores -i -v .mdharbor_drafts/Sample/Sheet.json
```

## Subversion e Mercurial

Ao inicializar `MDHarborDocs/`, o editor procura em segundo plano a cópia de trabalho mais próxima. Não é necessário executar um script de configuração. Quando vários sistemas compartilham a mesma raiz, confira as regras manualmente. O editor não acessa o servidor nem faz commits ao configurar as exclusões.

- No Mercurial, o editor acrescenta regras específicas desta biblioteca ao arquivo `.hgignore` na raiz do repositório. As regras e diretivas de sintaxe anteriores são preservadas.
- Em um diretório versionado pelo Subversion, um cliente `svn` local reconhecido inclui as entradas que faltam na propriedade `svn:ignore`. Ela se aplica apenas aos itens diretamente nesse diretório. Confira os arquivos temporários nas subpastas separadamente. O Windows aceita instalações padrão em Program Files, como o TortoiseSVN com as ferramentas de linha de comando. O Linux usa `/usr/bin/svn`. Sem um cliente compatível, defina a propriedade no seu cliente SVN. Depois de corrigir as permissões, use **Recarregar lista** para tentar novamente.

## Recarregar uma planilha com segurança

- Abra **Preferências** na engrenagem e ative ou desative **Recarregar alterações externas automaticamente**. No modo de leitura, o editor atualiza uma planilha sem alterações locais após uma breve pausa nas gravações em disco. Os rascunhos e as edições em andamento ficam protegidos.
- Abra **… → Atualizar arquivos** na janela principal. Na leitura, **Recarregar do disco** ou `F5` lê o arquivo local novamente. Durante a edição, **Comparar com o arquivo local** ou `F5` abre uma comparação apenas se o arquivo mudou. Caso contrário, aparece uma mensagem de confirmação. O conteúdo digitado é preservado.
- Em uma [prévia rápida](Guide.md), `F5` mostra a versão salva somente nessa janela. Para ver alterações não salvas da mesma planilha, escolha **Ver texto principal**.
- A atualização automática indexa apenas documentos registrados. Para importar arquivos Markdown avulsos, use o botão de atualização abaixo da árvore de documentos. Com a lista vazia, ele exibe **Recarregar lista**.

## Verificar se há atualizações para a planilha

Com o controle de versão conectado, o MDHarbor verifica se há atualizações ao abrir uma planilha. Se você alternar rapidamente entre abas, a verificação será feita na última planilha selecionada. A opção **Preferências → Geral e extensões → Verificar atualizações ao abrir uma planilha** fica ativada por padrão. A verificação não sincroniza arquivos.

Uma seta para baixo na aba indica que há uma atualização. Um aviso indica conflito. Confira o estado em **Relacionados → Controle de versão** ou escolha **Verificar atualizações** para consultar novamente.

- O Perforce verifica arquivos incluídos na `View` do cliente e já sincronizados com o seu espaço de trabalho. Para caminhos que contêm `*`, `#`, `@`, `%` ou `...`, use o cliente do Perforce para verificar e sincronizar o arquivo.
- No Perforce e no Subversion, **Obter última versão** baixa apenas o arquivo Markdown atual quando você solicita a atualização, desde que o arquivo seja versionado e exista uma revisão mais recente. Edições em andamento, alterações locais, rascunhos e conflitos impedem a atualização. **Sair da edição** preserva o rascunho. Salve o trabalho que deseja manter e resolva as alterações locais antes de atualizar.
- Com o Git conectado, **Verificar atualizações** compara o arquivo Markdown do último commit da branch atual com o da branch remota rastreada no último fetch. Se os arquivos forem diferentes, o MDHarbor verifica as alterações feitas na branch remota desde o ancestral comum. Commits exclusivamente locais não ativam o indicador de atualização. A comparação é local. Para incluir as alterações remotas mais recentes, faça um fetch no cliente Git antes da verificação.
- O MDHarbor usa o Git no local de instalação padrão do Windows ou em `/usr/bin/git` no Linux. O estado fica sem verificação se o arquivo não for rastreado, a branch não tiver uma referência remota configurada, o clone for parcial ou o cliente não for encontrado. A aba mostra o resultado da última verificação. Verifique de novo após um fetch ou uma troca de branch.
- Se usar Git ou se a alteração envolver várias planilhas, manifestos ou imagens, atualize o conjunto completo no cliente de controle de versão. Aguarde a recarga automática ou pressione `F5`.

[Os testes offline](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/SourceControl/Test-SourceControl.ps1) verificam a formatação JSON. [Os testes do editor](Testing.md) verificam as exclusões.
