# Estender o MDHarbor

[MDHarbor](../../README.md) · [Guia do editor](Guide.md) · [Markdown](Markdown.md) · [Localização](Localization.md) · [Testes](Testing.md)

A [API pública](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) permite registrar comandos, pré-visualizações, botões nas preferências e regras de importação e exportação. Cada recurso é opcional. O exemplo adiciona uma lista de verificação e um status de revisão editável. Mesmo sem a extensão, outros editores Markdown exibem as tarefas e o texto original do bloco de código com a identificação da linguagem.

## Escolha um local

- **Plugin separado** — Salve os três arquivos abaixo em `Plugins/DocReview/`. Ative o plugin, compile o alvo do editor e reabra o editor. Essa opção permite gerenciar a versão e os lançamentos do plugin de forma independente.
- **Módulo do projeto** — Coloque apenas `Source/DocReview/` na raiz do projeto. Copie a entrada do módulo `DocReview` para o array `Modules` do arquivo `.uproject` e ative `MDHarbor` em `Plugins`. Adicione `ExtraModuleNames.Add("DocReview");` somente ao construtor do alvo do editor.
- **No mesmo plugin** — Coloque o módulo ao lado do módulo principal em `Source/` e adicione a entrada ao [descritor do plugin](../../MDHarbor.uplugin). As três opções usam o mesmo `.Build.cs`. O módulo principal é carregado na fase `Default`. Escolha `PostEngineInit` para a inicialização normal. A opção `None` exige ativação explícita e mantém o módulo na compilação.

### `DocReview.uplugin`

```json
{
  "FileVersion": 3,
  "Version": 1,
  "VersionName": "1.0",
  "FriendlyName": "Document Review",
  "Plugins": [{ "Name": "MDHarbor", "Enabled": true }],
  "Modules": [
    { "Name": "DocReview", "Type": "Editor", "LoadingPhase": "PostEngineInit" }
  ]
}
```

### `Source/DocReview/DocReview.Build.cs`

```csharp
/** @file Build a project-side editor extension against public headers only. */
using UnrealBuildTool;

/** Keep review commands and their Slate presentation in the editor. */
public class DocReview : ModuleRules
{
    /** Use the same dependencies for a project module or a companion plugin. */
    public DocReview(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "MDHarbor"
        });
    }
}
```

### `Source/DocReview/Private/DocReviewModule.cpp`

```cpp
/** @file Register review commands, a preview, a preferences action and a transfer policy. */
#include "CoreMinimal.h"
#include "Extensions/MDHarborExtensions.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DocReview"

DEFINE_LOG_CATEGORY_STATIC(LogDocReview, Log, All);

/** Keep all review features under one user preference and one registration handle. */
class FDocReviewModule final : public IModuleInterface
{
public:
    /** Each feature is independent. This example chooses to roll back if any registration fails. */
    void StartupModule() override
    {
        FText Error;
        if (!RegisterFeatures(Error))
        {
            ReleaseFeatures();
            UE_LOG(LogDocReview, Error, TEXT("DocReview registration failed. %s"), *Error.ToString());
        }
    }

    /** Release the callbacks before the module code is unloaded. */
    void ShutdownModule() override { ReleaseFeatures(); }

private:
    using API = FMDHarborExtensions;
    using EStage = EMDHarborTransferStage;
    FDelegateHandle Provider;

    /** Show help only on an explicit user action. */
    static void ShowUsage()
    {
        FMessageDialog::Open(EAppMsgType::Ok,
            LOCTEXT("Usage", "Insert tasks with /review or add a status with /review-status."));
    }

    /** One provider handle removes every feature that this module still owns. */
    void ReleaseFeatures()
    {
        if (!Provider.IsValid()) return;
        const bool bRemoved = API::Unregister(Provider);
        ensure(bRemoved);
        Provider.Reset();
    }

    /** Keep a returned feature handle if the feature should be detachable on its own. */
    bool RegisterFeatures(FText& Error)
    {
        Provider = API::RegisterProvider({
            TEXT("DocReview.Commands"), LOCTEXT("Name", "Document review"),
            LOCTEXT("About", "Add checklists and review status previews."), 20
        }, &Error);
        if (!Provider.IsValid()) return false;

        FMDHarborSlashCommand Tasks;
        Tasks.Command = TEXT("/review-list");
        Tasks.Aliases.Add(TEXT("/review"));
        Tasks.Label = LOCTEXT("Tasks", "Review checklist");
        Tasks.Description = LOCTEXT("TasksHint", "Insert review tasks for this location.");
        Tasks.Keywords = TEXT("verify reproduce");
        Tasks.bAllowInCells = true;
        Tasks.CreateForContext = [](const FMDHarborCommandContext& Context)
        {
            // Keep the short version portable to inline and table editors.
            return Context.Surface == MDHarbor::Surface::Document
                ? FString(TEXT("- [ ] Reproduce\n- [ ] Verify the fix"))
                : FString(TEXT("- [ ] Verify the fix"));
        };

        FMDHarborSlashCommand Status;
        Status.Command = TEXT("/review-status");
        Status.Label = LOCTEXT("Status", "Review status");
        Status.Description = LOCTEXT("StatusHint", "Insert a review status code block.");
        Status.FenceLanguage = TEXT("review-status");
        Status.CreateContent = []() { return FString(TEXT("Pending")); };

        FMDHarborCodeLanguage Language;
        Language.TypeId = FName(*Status.FenceLanguage);
        Language.DisplayName = Status.Label;
        Language.Aliases.Add(TEXT("review-state"));
        Language.Keywords = {TEXT("Pending"), TEXT("Accepted"), TEXT("Blocked")};
        Language.bAutoIndent = false;
        Language.bAutoDedent = false;

        FMDHarborFenceRenderer Renderer;
        Renderer.Language = Status.FenceLanguage;
        Renderer.Aliases = Language.Aliases;
        Renderer.CreatePreview = [](const TAttribute<FString>& Body) -> TSharedPtr<SWidget>
        {
            // Capture the live attribute by value. The source remains in the host editor.
            return SNew(STextBlock).AutoWrapText(true).Text_Lambda([Body]()
            {
                return FText::Format(LOCTEXT("Preview", "Review status ({0})"),
                    FText::FromString(Body.Get().TrimStartAndEnd()));
            });
        };

        FMDHarborPreferenceAction Help;
        Help.Id = TEXT("Help");
        Help.Label = LOCTEXT("Help", "Show usage");
        Help.Description = LOCTEXT("HelpHint", "Show the available review commands.");
        Help.Execute = &FDocReviewModule::ShowUsage;

        FMDHarborShortcut Shortcut;
        Shortcut.Id = Help.Id;
        Shortcut.Label = Help.Label;
        Shortcut.Chord = FInputChord(EKeys::U, true, true, false, false);
        Shortcut.Execute = [](const FMDHarborShortcutContext&)
        {
            ShowUsage();
            return true;
        };

        // Stop on the first error. Each successful call returns an individual lifetime handle.
        return API::RegisterCommand(Provider, MoveTemp(Tasks), &Error).IsValid()
            && API::RegisterCommand(Provider, MoveTemp(Status), &Error).IsValid()
            && API::RegisterLanguage(Provider, MoveTemp(Language), &Error).IsValid()
            && API::RegisterRenderer(Provider, MoveTemp(Renderer), &Error).IsValid()
            && API::RegisterAction(Provider, MoveTemp(Help), &Error).IsValid()
            && API::RegisterShortcut(Provider, MoveTemp(Shortcut), &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ImportSheet, &Transform, &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ExportSheet, &Transform, &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ExportBundle, &Transform, &Error).IsValid();
    }

    /** Mark exported bundles, remove that marker on import and veto sheets on hold. */
    static bool Transform(const FMDHarborTransferContext& Context, FString& Markdown, FText& Error)
    {
        const FString Marker = TEXT("<!-- DocReview export -->");
        switch (Context.Stage)
        {
        case EMDHarborTransferStage::ImportSheet:
            if (Markdown.RemoveFromStart(Marker, ESearchCase::CaseSensitive))
            {
                if (!Markdown.RemoveFromStart(TEXT("\r\n"))) Markdown.RemoveFromStart(TEXT("\n"));
            }
            break;
        case EMDHarborTransferStage::ExportSheet:
            if (Markdown.StartsWith(TEXT("<!-- hold -->"), ESearchCase::CaseSensitive))
            {
                Error = FText::Format(LOCTEXT("Held", "Remove the review hold from {0} before export."),
                    FText::FromString(Context.SheetTitle));
                return false;
            }
            break;
        case EMDHarborTransferStage::ExportBundle:
            Markdown = Marker + TEXT("\n") + Markdown;
            break;
        }
        return true;
    }
};

IMPLEMENT_MODULE(FDocReviewModule, DocReview)
#undef LOCTEXT_NAMESPACE
```

## Experimente a extensão

1. Em um parágrafo vazio, digite `/review` e pressione Enter. Duas tarefas são inseridas. Em uma célula da tabela, o mesmo alias insere apenas uma tarefa.
2. Selecione `/review-status` e edite `Pending`. O rótulo acompanha as alterações no texto original. Um bloco de código escrito manualmente com a linguagem `review-state` usa a mesma pré-visualização.
3. Abra a engrenagem → **Preferências** → **Extensões** → **Document review**. Clique em **Show usage** (Ctrl+Shift+U). Desative a extensão, confirme que os comandos desaparecem e que o texto continua legível e depois reative a extensão.
4. Coloque `<!-- hold -->` no início de uma planilha, publique-a e exporte-a. O exemplo cancela a exportação e identifica a planilha. Remova a marca, publique novamente e exporte. O arquivo começa com `<!-- DocReview export -->`. A importação remove essa marca quando ela aparece no início da planilha recebida.

## Registro e preferências

- Chame `RegisterProvider` uma vez em `StartupModule` de um módulo `IModuleInterface` padrão. O identificador retornado reserva um ID exclusivo e permite registrar cada recurso separadamente. O cartão de preferências aparece com o primeiro recurso. Identificadores de recursos, identificadores antigos e tíquetes de menus não autorizam novos registros.
- Guarde o identificador de cada recurso que quiser remover individualmente com `Unregister(Feature)`. Os outros comandos e prévias continuam ativos. Em `ShutdownModule`, chame `Unregister(Provider)` para liberar o grupo inteiro. Uma falha individual mantém os recursos já registrados. Use `Register(FMDHarborExtension, &Error)` para validar e registrar tudo de uma vez.
- Faça o registro na thread do jogo, fora de callbacks e notificações de alteração. Forneça um `Id` estável e exclusivo. Um identificador de registro inválido indica que a chamada falhou. Confira `Error`. Os IDs de extensão e ação, os nomes dos comandos após `/`, as linguagens e os aliases aceitam de 1 a 64 caracteres ASCII. Comece com uma letra e continue com letras, dígitos, `-`, `_` ou `.`. A comparação ignora maiúsculas e minúsculas. Os nomes registrados continuam reservados após a desativação. Os comandos integrados e seus aliases também são reservados.
- O ID `MDHarbor` é reservado para o proprietário dos comandos integrados. Somente a ativação verificada do Mermaid pode reservar `MDHarbor.Mermaid`.
- Se `DisplayName` estiver vazio, o título será o ID. Forneça uma `Description` traduzível e defina `bEnabledByDefault`. Cada entrada em `Actions` precisa de um ID exclusivo na extensão, um `Label` e um callback `Execute`. Uma descrição opcional explica o botão. Abrir o Markdown nunca executa a ação.
- `FMDHarborExtensions::List()` retorna instantâneos com comandos, linguagens, `bTransforms`, `bRegistered`, `bEnabled` e metadados das ações. `IsEnabled` indica a preferência do usuário. Um renderizador opcional ainda pode estar ausente. Chame `InvokeAction(Action)` quando o usuário clicar no botão. Desativar, substituir ou remover o registro invalida os tickets anteriores. Quando `OnChanged()` indicar o ID afetado, consulte `List()` novamente. Use uma referência fraca ou remova a inscrição ao encerrar o módulo.
- `SetEnabled(Id, false, false)` desativa comandos, ações, pré-visualizações e regras de transferência na sessão atual. Omita o último argumento para salvar a escolha em `[MDHarbor.Extensions]` nas configurações do editor específicas do usuário e do projeto. Reativar o mesmo registro restaura as pré-visualizações abertas com o texto mais recente.
- Antes de descarregar o módulo, cancele as tarefas em segundo plano, interrompa os temporizadores e libere referências adicionais aos widgets. Chame `Unregister(Provider)` na thread do jogo. As visualizações são desconectadas e as ações de edição ligadas por referências fracas expiram. Um novo registro com o mesmo ID recebe outro identificador de registro. As visualizações já desconectadas permanecem assim.

## Comandos com barra e locais de inserção

O [catálogo integrado](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h) agrupa comandos por função. Passe `FMDHarborSlashCommand` para `RegisterCommand` ou adicione o comando a `Commands` no registro em lote. As enumerações privadas e o catálogo do módulo principal permanecem intactos.

- `Command` e cada item em `Aliases` começam com `/` e usam a mesma linha no menu. `Keywords` serve apenas para pesquisa. Defina o texto fixo em `Content` ou substitua-o por uma única função geradora, `CreateContent` ou `CreateForContext`. A pesquisa não executa a função. Ao selecionar o comando, `Context.Command` sempre contém o nome canônico.
- `Context.Surface` é do tipo `FName`. Por padrão, os comandos aparecem em `Document`. `bAllowInline` inclui `Inline`. `bAllowInCells` inclui `Inline` e `Cell`. Retorne conteúdo simples para locais desconhecidos. Blocos sem suporte, como tabelas aninhadas, são rejeitados. Quando definir `FenceLanguage`, retorne apenas o corpo do código sem delimitadores.
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` preenche `Out` com os resultados atuais na ordem do menu, incluindo os comandos externos ativos, sem executar as funções geradoras. Um local de inserção sem suporte retorna `false`.
- Para expandir um comando externo ativo em uma variável local `FString Markdown`, verifique o resultado de `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)`.

## Adicionar uma linguagem ou um atalho

- As [regras da linguagem](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h) usam o mesmo analisador léxico das linguagens integradas. Passe o `TypeId` canônico, o `DisplayName` traduzido e os aliases opcionais para `RegisterLanguage`. Configure palavras-chave, nomes de tipos, delimitadores de comentários, cor e recuo. A seleção da linguagem e o realce da sintaxe funcionam independentemente da prévia. O Markdown preserva a grafia original. Os aliases continuam reservados quando a extensão é desativada.
- Os [atalhos](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h) combinam `FInputChord` com um rótulo traduzido. Use Ctrl ou Ctrl+Shift com uma letra, um dígito ou uma tecla de F1 a F12. Teclas reservadas, combinações duplicadas e IDs repetidos no mesmo provedor são recusados. Use `ListShortcuts()` para listar os atalhos ativos e `InvokeShortcut(Info, Context)` para executá-los. Confira `Context.Surface` e `Context.bReadOnly` antes de editar. Retorne `false` para deixar a tecla sem tratamento.

## Incorporar uma pré-visualização ou implementar um renderizador

Use a [interface pública de pré-visualização](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h) no seu editor Slate. `FMDHarborCodePreview::Supports(LanguageId)` informa se o layout é conhecido, incluindo renderizadores desativados e o Mermaid opcional. Crie uma visualização somente leitura com `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));`. Verifique `View.Widget` antes de incorporá-lo. Linguagens desconhecidas retornam um identificador vazio. Encaminhe as alterações no texto com `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));`.

Cada renderizador deve fornecer exatamente uma função de criação. Um resultado nulo exibe o texto original. Em `CreatePreview`, capture o atributo dinâmico por valor, como no exemplo. Para adicionar interações, use a [interface de pré-visualização ao vivo](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h).

1. Derive seu widget de `SMDHarborFencePreview`. Vincule `CreateLivePreview` a uma função que aceite `const FMDHarborFenceContext&`. Copie a linguagem, o texto inicial, `bDark` e os delegados necessários antes que o contexto temporário expire.
2. Receba o texto exato em `SetSource`. Agrupe as solicitações de renderização com alto custo e descarte os resultados desatualizados. Nunca grave de volta no editor a partir de `SetSource`. Use `OnInsertSample` apenas quando estiver vinculado e o usuário solicitar uma inserção. Encaminhe a `OnGoToLine` números de linha a partir de 1 para diagnósticos.
3. Retorne uma estrutura leve `FMDHarborPreviewStatus` em `Inspect`. Acompanhe `Requested` e `Rendered` separadamente enquanto exibe o último resultado bem-sucedido. Em `Request`, implemente as ações de apresentação disponíveis, `Refresh` ou `ToggleTheme`. A inspeção e a reprodução de ações não podem iniciar o instalador.

## Importação e exportação

`RegisterTransfer` escolhe uma etapa. As regras de uma extensão são executadas na ordem de registro. Um `Transform` registrado em lote é executado em todas as etapas. `Transform` recebe `DocumentTitle`, `SheetTitle` e a etapa atual. Os valores menores de `Order` são processados primeiro. Em caso de empate, vale a ordem lexicográfica do ID. Outros módulos podem executar o mesmo fluxo por meio de `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)`. As alterações são feitas em uma cópia de trabalho. Retornar `false` com uma explicação descarta as alterações e preserva o texto de quem fez a chamada.

- `ImportSheet` pode ser executado na pré-visualização e novamente na aplicação. Evite efeitos colaterais e produza o mesmo resultado para a mesma entrada.
- `ExportSheet` é executado para cada planilha publicada. Em seguida, `ExportBundle` é executado uma vez com `SheetTitle` vazio. Só depois os anexos são coletados.
- A abertura normal, a indexação, a edição e o salvamento não passam por esses callbacks.

## Módulo opcional Mermaid

O [módulo Mermaid](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp) responde pelas linguagens reservadas `mermaid` e `mmd` sob o ID `MDHarbor.Mermaid`. O comando integrado `/mermaid` continua disponível sem renderizador. O [widget de pré-visualização](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp) agrupa renderizações consecutivas, aloca o navegador de acordo com a visibilidade e se recupera de erros.

- O módulo de desktop `EditorNoCommandlet` e o módulo separado `MDHarborMermaidTests` usam `LoadingPhase` = `None`. As [regras de compilação](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) incluem `WebBrowser` somente quando `Target.bCompileCEF3` é verdadeiro. As demais compilações usam `FDefaultModuleImpl` sem renderizador.
- A [verificação do módulo principal](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) considera a configuração do navegador, a capacidade de renderização e a disponibilidade do módulo. Uma tarefa compartilhada em segundo plano compara os hashes do script e da licença em `Resources/ThirdParty/mermaid/` com os valores esperados. A thread do jogo carrega o módulo com nome fixo via `IModuleInterface`. O ouvinte registrado em `StartupModule` pode receber os dados verificados uma única vez e chamar `RegisterRenderer`. O carregamento manual também exige verificação. O Markdown não pode escolher um executável nem iniciar a instalação.
- Use as [preferências](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp) para ativar ou instalar o Mermaid, ou para repetir a verificação depois de executar o arquivo em lote. `-NoMDHarborMermaid` desativa o recurso em um único processo. A opção é salva como `bEnableMermaid` em `[MDHarbor]`. Uma vez carregado, o ambiente conserva os bytes verificados até o encerramento do módulo.

## Documentos grandes e divisão entre threads

O [carregador de planilhas](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp) usa uma solicitação imutável para preparar um instantâneo do manifesto, do Markdown e do rascunho. Uma [fila limitada](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h) mantém uma tarefa em andamento e a solicitação pendente mais recente de cada solicitante. O [leitor](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp) decodifica UTF-8 e UTF-16 com BOM em blocos. A análise conserva as posições originais dos caracteres e os números das linhas lógicas mesmo com quebras de linha diferentes. O editor reutiliza os blocos preparados, as posições normalizadas de início de linha e os títulos.

Mantenha o Slate, o acesso a UObject, as funções de criação e os callbacks de transferência na thread do jogo. A navegação normal é assíncrona e limita as novas tentativas quando um arquivo muda. Aberturas explícitas por script, verificações de conflitos, publicação, conclusão de transações e relatórios de projeto solicitados podem envolver operações síncronas. O salvamento automático, a exclusão e a publicação verificam o último rascunho salvo antes de alterá-lo. Adicionar um renderizador dispensa a migração de formato.
