# Traduzir o MDHarbor

[MDHarbor](../../README.md) · [Guia do editor](Guide.md) · [Extensões](Extending.md) · [Testes](Testing.md)

> Os scripts de desenvolvimento ficam na raiz do repositório MDHarbor. Execute os exemplos em `Plugins/MDHarbor` após clonar o repositório completo. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

O editor carrega o destino de localização `MDHarbor` do plugin. O idioma de origem é o inglês, que também aparece quando não há uma tradução disponível. Os códigos dos idiomas incluídos são os seguintes.

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## Alterar uma tradução

1. Localize a linha pelo **namespace e pela chave** em [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv). Confira onde o texto aparece na interface. Por exemplo, `MDHarborReferences/Owner` identifica o tipo ou ativo “Proprietário” de um membro. `SMDHarborWindow/OwnerHint` indica a pessoa “Responsável” por um documento.
2. Edite a coluna do idioma de destino em UTF-8. Mantenha uma linha por entrada, preserve os tabuladores entre os campos e a ordem das colunas. Preencha todos os campos de idioma.
3. Na pasta do plugin, execute [o compilador offline](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1) com Windows PowerShell 5.1 ou PowerShell 7. O Unreal Editor pode ficar fechado.

Antes de executar um script baixado, confira a origem e verifique a assinatura e o estado de bloqueio nas propriedades do arquivo. `RemoteSigned` vale apenas para o processo filho. Mantenha a política de execução do sistema inalterada.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

O primeiro comando regenera os arquivos alterados em `Content/Localization/MDHarbor/`. O segundo verifica as chaves do código C++, o texto em inglês, as traduções, os marcadores e os bytes exatos dos recursos sem gravar arquivos. Também é possível executar apenas `-Check` em uma cópia limpa. Faça o commit do TSV, do código C++ alterado e dos arquivos atualizados `MDHarbor.locmeta` e `<culture>/MDHarbor.locres` em conjunto.

## Adicionar uma mensagem em inglês

Use uma chave estável para cada significado. Mantenha o tipo `FText` até a exibição. Passe nomes de arquivos, quantidades e entradas do usuário como argumentos para que cada idioma possa reordená-los.

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

O compilador examina os arquivos `.cpp`, `.h` e `.inl` em `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/`. Defina `LOCTEXT_NAMESPACE` ao usar `LOCTEXT` ou forneça o namespace explicitamente com `NSLOCTEXT`. Use um único literal entre aspas duplas por argumento. O analisador lê o código-fonte diretamente. Evite encapsular argumentos em macros ou incluir exemplos de chamadas em comentários de C++.

Copie o conteúdo exato do literal em inglês para `en`. A Unreal verifica o hash do texto original ao carregar a tradução. Para ajustes de redação, mantenha a chave e revise todos os idiomas. Chamadas que usam a mesma chave e o mesmo namespace devem compartilhar um único texto de origem e uma linha no catálogo. Ao remover a última chamada, remova também a linha.

## Preservar a formatação

| Texto no catálogo | Regra |
| --- | --- |
| `{0}`, `{Name}` | Preserve a grafia, as maiúsculas e o número de ocorrências. A ordem pode mudar. |
| `\n` / `\r` / `\t` | Quebra de linha, retorno de carro ou tabulação dentro de um campo. |
| `\"` / `\\` | Aspas duplas ou barra invertida literal. |
| `\x20` | Preserva um espaço intencional no fim da tradução. |

Mantenha os identificadores, a sintaxe Markdown, os destinos dos links, os comandos com barra, os campos MCP e o conteúdo escrito pelo autor. Traduza os textos da interface ao redor deles. Para adicionar outro idioma, inclua um código exclusivo no cabeçalho, traduza cada linha e gere os recursos novamente. Atualize também os guias e as verificações de distribuição.

## Verificar no editor

Recompile o código C++ modificado e abra o editor no idioma de destino. Confira o menu de preferências, as ferramentas de tabela, a pesquisa de referências, os avisos de conflito e as mensagens com valores reais. Diminua a largura dos painéis para detectar rótulos cortados, caracteres ausentes e atalhos difíceis de ler.

Com o Unreal MCP em execução, os [testes de interação](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) aceitam `-Language en` ou `-Language ja`. Essa opção seleciona apenas o texto de teste. Configure o idioma do editor separadamente.
