# Habilidades de projeto para Codex e Claude Code

[MDHarbor](../../README.md) · [Formatos Markdown](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## Escolher uma habilidade

| Habilidade | Uso |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Prepare o Markdown e confira novos documentos ou folhas antes da importação. |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | Exporte o Markdown publicado e confira quais anexos incluir. |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Conecte-se ao Unreal MCP e teste edições em uma sessão isolada. |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | Encontre ativos, membros de C++ e pinos de Blueprint. Verifique links nas duas direções. |

## Instalar no projeto

1. Coloque o plugin em `Plugins/MDHarbor/` com as pastas ocultas `.agents` e `.claude`. A raiz do projeto deve conter um único arquivo `.uproject`.
2. No MDHarbor, abra o menu da engrenagem e escolha **Preferências → Habilidades de IA → Verificar status**. A verificação mostra cada arquivo do projeto e a alteração prevista sem gravar arquivos.
3. Cada cartão representa uma habilidade. Abra **Arquivos** para conferir os caminhos e escolha Codex, Claude Code ou ambos. Se houver edições locais em um assistente, você ainda pode atualizar o outro separadamente. Depois, inicie uma nova sessão na raiz do projeto.

A instalação apenas copia arquivos do projeto. Para editar documentos, abra o projeto no UE 5.9 com MDHarbor e Unreal MCP e confirme a identidade antes de enviar texto. A exportação via MCP retorna o Markdown e os nomes dos anexos. Para incluir os arquivos de mídia, exporte a versão salva pelo editor.

## Verificar atualizações ao iniciar o editor

A verificação vem ativada. Para verificar manualmente, desative-a na página de habilidades de IA. A preferência só vale para seu usuário neste projeto. A comparação usa arquivos locais, sem downloads nem instalações automáticas.

Se uma habilidade instalada corresponder a uma versão anterior compatível, o UE exibirá uma notificação no canto inferior direito. Selecione **Revisar habilidades de IA** para verificar novamente. Habilidades não instaladas não geram avisos. O SHA-256 é verificado sobre o texto UTF-8 com CRLF convertido em LF. Alterações no pacote, edições locais, caminhos bloqueados ou uma prévia desatualizada impedem a aplicação. Compare os arquivos antes de mesclar alterações manualmente.

## Instalação manual e comparação

Copie a pasta da habilidade escolhida do plugin para o mesmo caminho relativo na raiz do projeto. Mantenha as subpastas, os metadados do Codex e os scripts auxiliares. As pastas pessoais não são alteradas. Os exemplos usam scripts do PowerShell incluídos no plugin. Preserve as pastas ocultas.

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

Na raiz do projeto, substitua o caminho do exemplo pelo exibido no cartão. O código de saída 1 do Git indica diferenças.

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## Testar em uma nova sessão

> `$mdharbor-import` Mostre a prévia da importação de `Incoming/Building.md` com o ID e os anexos. Pare antes de aplicar.

> `/mdharbor-export` Confira quais imagens devem acompanhar a exportação da versão publicada. Preserve os rascunhos.
