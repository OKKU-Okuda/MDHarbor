# Étendre MDHarbor

[MDHarbor](../../README.md) · [Guide de l’éditeur](Guide.md) · [Markdown](Markdown.md) · [Localisation](Localization.md) · [Tests](Testing.md)

L’[API publique](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) permet d’enregistrer des commandes, des aperçus, des boutons dans les préférences et des règles d’import et d’export. Chaque fonction est facultative. Cet exemple ajoute une liste de contrôle et un état de révision modifiable. Même sans l’extension, les autres éditeurs Markdown affichent les tâches et le texte source du bloc de code identifié par son langage.

## Choisir un emplacement

- **Plugin séparé** — Enregistrez les trois fichiers ci-dessous dans `Plugins/DocReview/`. Activez le plugin, compilez la cible de l’éditeur et rouvrez celui-ci. Vous pouvez gérer la version et la diffusion du plugin indépendamment.
- **Module du projet** — Placez uniquement `Source/DocReview/` à la racine du projet. Copiez l’entrée du module `DocReview` dans le tableau `Modules` du fichier `.uproject` et activez `MDHarbor` dans `Plugins`. Ajoutez `ExtraModuleNames.Add("DocReview");` uniquement au constructeur de la cible de l’éditeur.
- **Dans le même plugin** — Placez le module à côté du module principal dans `Source/` et ajoutez son entrée au [descripteur du plugin](../../MDHarbor.uplugin). Les trois configurations utilisent le même `.Build.cs`. Le module principal se charge à la phase `Default`. Choisissez `PostEngineInit` pour un démarrage normal. Avec `None`, le module reste inclus dans la compilation et nécessite une activation explicite.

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

## Essayer l’extension

1. Dans un paragraphe vide, saisissez `/review` puis appuyez sur Entrée. Deux tâches apparaissent. Dans une cellule de tableau, le même alias n’en insère qu’une.
2. Sélectionnez `/review-status` et modifiez `Pending`. Le libellé suit le texte source. Un bloc de code rédigé à la main avec le langage `review-state` affiche le même aperçu.
3. Ouvrez la roue dentée → **Préférences** → **Extensions** → **Document review**. Cliquez sur **Show usage** (Ctrl+Shift+U). Désactivez l’extension, vérifiez que ses commandes disparaissent et que le texte reste lisible, puis réactivez-la.
4. Placez `<!-- hold -->` au tout début d’une feuille, publiez-la et exportez-la. L’exemple annule l’export et indique la feuille concernée. Retirez la marque, publiez à nouveau et exportez. Le fichier commence par `<!-- DocReview export -->`. L’import supprime cette marque si elle se trouve au début de la feuille entrante.

## Enregistrement et préférences

- Appelez `RegisterProvider` une fois dans `StartupModule` d’un module `IModuleInterface` standard. Le handle retourné réserve un ID unique et permet d’enregistrer chaque fonction séparément. La première fonction fait apparaître la carte des préférences. Un handle de fonction, un ancien handle ou un ticket de menu ne donne aucun droit d’enregistrement.
- Conservez le handle de chaque fonction à retirer séparément par `Unregister(Feature)`. Les autres commandes et aperçus restent disponibles. Appelez `Unregister(Provider)` dans `ShutdownModule` pour libérer l’ensemble. Un échec individuel conserve les fonctions déjà ajoutées. Pour un enregistrement atomique, utilisez `Register(FMDHarborExtension, &Error)`.
- Enregistrez l’extension sur le fil de jeu, en dehors des rappels et des notifications de changement. Fournissez un `Id` stable et unique. Un handle invalide signale l’échec de cet appel. Consultez `Error`. Les identifiants d’extension et d’action, les noms de commande après `/`, les langages et les alias acceptent de 1 à 64 caractères ASCII. Commencez par une lettre puis utilisez des lettres, des chiffres, `-`, `_` ou `.`. La casse est ignorée. Les noms enregistrés restent réservés après désactivation. Les commandes intégrées et leurs alias sont également réservés.
- L’ID `MDHarbor` est réservé au propriétaire des commandes intégrées. Seule l’activation vérifiée de Mermaid peut réserver `MDHarbor.Mermaid`.
- Si `DisplayName` est vide, l’identifiant sert de titre. Renseignez une `Description` traduisible et choisissez `bEnabledByDefault`. Chaque entrée de `Actions` requiert un ID unique dans l’extension, un `Label` et un rappel `Execute`. Une description facultative explique le bouton. Ouvrir un fichier Markdown ne déclenche aucune action.
- `FMDHarborExtensions::List()` fournit un instantané des commandes, des langages, de `bTransforms`, `bRegistered`, `bEnabled` et des informations sur les actions. `IsEnabled` indique le choix de l’utilisateur. Un moteur de rendu facultatif peut encore manquer. Appelez `InvokeAction(Action)` lors d’un clic explicite. Désactiver, remplacer ou retirer l’enregistrement invalide les anciens tickets. Quand `OnChanged()` signale l’ID concerné, rappelez `List()`. Utilisez une référence faible ou retirez votre écouteur à l’arrêt.
- `SetEnabled(Id, false, false)` désactive les commandes, actions, aperçus et traitements de transfert pour la session en cours. Omettez le dernier argument pour mémoriser ce choix dans `[MDHarbor.Extensions]`, dans les paramètres de l’éditeur propres à l’utilisateur et au projet. Réactiver le même enregistrement rétablit les aperçus ouverts avec le dernier texte source.
- Avant de décharger le module, annulez les tâches en arrière-plan, arrêtez les minuteries et libérez les références supplémentaires aux widgets. Appelez `Unregister(Provider)` sur le fil de jeu. Les aperçus se détachent et les actions d’édition liées par référence faible expirent. Un nouvel enregistrement avec le même ID reçoit un autre handle. Les vues détachées ne se reconnectent pas.

## Commandes slash et emplacements d’insertion

Le [catalogue intégré](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h) regroupe les commandes par usage. Passez `FMDHarborSlashCommand` à `RegisterCommand` ou ajoutez cette structure au tableau `Commands` d’un enregistrement groupé. Les énumérations privées et le catalogue du module principal restent inchangés.

- `Command` et les entrées de `Aliases` commencent par `/` et partagent une ligne du menu. `Keywords` sert uniquement à la recherche. Utilisez `Content` pour du texte fixe ou remplacez-le par une seule fabrique, `CreateContent` ou `CreateForContext`. La recherche ne l’exécute pas. Lors de la sélection, `Context.Command` contient toujours le nom canonique.
- `Context.Surface` est de type `FName`. Par défaut, les commandes apparaissent dans `Document`. `bAllowInline` ajoute `Inline`. `bAllowInCells` ajoute `Inline` et `Cell`. Pour les emplacements inconnus, renvoyez un contenu simple. Les blocs incompatibles tels que les tableaux imbriqués sont refusés. Si `FenceLanguage` est défini, renvoyez le corps du code sans délimiteurs.
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` remplit `Out` avec les résultats actuels dans l’ordre du menu, y compris les commandes externes actives, sans exécuter les fabriques. Un emplacement non pris en charge renvoie `false`.
- Pour développer une commande externe active dans une variable locale `FString Markdown`, vérifiez la valeur renvoyée par `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)`.

## Ajouter un langage ou un raccourci

- Les [règles de langage](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h) utilisent le même analyseur lexical que les langages intégrés. Fournissez à `RegisterLanguage` un `TypeId` canonique, un `DisplayName` traduit et des alias facultatifs. Vous pouvez définir les mots-clés, les types, les délimiteurs de commentaires, la couleur et le retrait. Le sélecteur et la coloration fonctionnent indépendamment de l’aperçu. Le Markdown conserve son libellé d’origine. Les alias restent réservés après désactivation.
- Les [raccourcis](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h) associent `FInputChord` à un libellé traduit. Combinez Ctrl ou Ctrl+Maj avec une lettre, un chiffre ou une touche de F1 à F12. Les touches réservées, les combinaisons déjà prises et les ID en double chez un fournisseur sont refusés. Utilisez `ListShortcuts()` pour obtenir les raccourcis actifs et `InvokeShortcut(Info, Context)` pour les exécuter. Vérifiez `Context.Surface` et `Context.bReadOnly` avant toute modification. Renvoyez `false` si la touche reste disponible.

## Intégrer un aperçu ou créer un moteur de rendu

Utilisez l’[interface publique d’aperçu](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h) dans votre éditeur Slate. `FMDHarborCodePreview::Supports(LanguageId)` indique si la disposition est connue, y compris pour les moteurs désactivés et le module Mermaid facultatif. Créez un aperçu en lecture seule avec `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));`. Vérifiez `View.Widget` avant de l’intégrer. Un langage inconnu renvoie un handle vide. Transmettez les modifications avec `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));`.

Chaque moteur fournit exactement une fabrique. Un résultat nul affiche le texte source. Avec `CreatePreview`, capturez l’attribut dynamique par valeur comme dans l’exemple. Pour ajouter des interactions, utilisez l’[interface d’aperçu dynamique](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h).

1. Dérivez votre widget de `SMDHarborFencePreview`. Associez à `CreateLivePreview` une fabrique acceptant `const FMDHarborFenceContext&`. Copiez le langage, le texte initial, `bDark` et les délégués nécessaires avant la fin de vie du contexte temporaire.
2. Recevez le texte exact par `SetSource`. Regroupez les rendus coûteux et ignorez les résultats obsolètes. Ne réécrivez jamais le texte depuis `SetSource`. Utilisez `OnInsertSample` uniquement s’il est lié et que l’utilisateur demande une insertion. Passez à `OnGoToLine` des numéros de ligne commençant à 1 pour les diagnostics.
3. Renvoyez un `FMDHarborPreviewStatus` léger depuis `Inspect`. Suivez séparément `Requested` et `Rendered` quand le dernier rendu réussi reste affiché. Implémentez dans `Request` les actions de présentation prises en charge, `Refresh` ou `ToggleTheme`. L’inspection et la répétition des actions ne peuvent pas lancer l’installation.

## Import et export

`RegisterTransfer` cible une étape précise. Les règles d’une même extension suivent leur ordre d’enregistrement. Un `Transform` enregistré avec un lot intervient à chaque étape. `Transform` reçoit `DocumentTitle`, `SheetTitle` et l’étape en cours. Les valeurs de `Order` les plus basses passent en premier, puis l’ordre lexicographique des ID départage les égalités. Un autre module peut exécuter le même traitement via `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)`. Les modifications portent sur une copie de travail. Renvoyer `false` avec une explication les annule et préserve le texte de l’appelant.

- `ImportSheet` peut s’exécuter lors de l’aperçu puis à l’application. Gardez ce traitement déterministe et sans effets de bord.
- `ExportSheet` s’exécute pour chaque feuille publiée, puis `ExportBundle` une seule fois avec `SheetTitle` vide. Les pièces jointes sont ensuite collectées.
- L’ouverture normale, l’indexation, la modification et l’enregistrement ne passent pas par ces rappels.

## Module Mermaid facultatif

Le [module Mermaid](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp) gère les langages réservés `mermaid` et `mmd` sous l’ID `MDHarbor.Mermaid`. La commande intégrée `/mermaid` reste disponible sans moteur de rendu. Le [widget d’aperçu](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp) regroupe les demandes rapprochées, alloue son navigateur selon la visibilité et reprend après une erreur.

- Le module de bureau `EditorNoCommandlet` et son module de tests distinct `MDHarborMermaidTests` ont `LoadingPhase` réglé sur `None`. Les [règles de compilation](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) ajoutent `WebBrowser` uniquement si `Target.bCompileCEF3` est vrai. Les autres cibles utilisent `FDefaultModuleImpl` sans rendu.
- Le [contrôle du module principal](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) examine la configuration du navigateur, les capacités de rendu et la présence du module. Un traitement partagé en arrière-plan compare les empreintes du script et de la licence dans `Resources/ThirdParty/mermaid/` aux valeurs attendues. Le fil de jeu charge le module par son nom fixe via `IModuleInterface`. L’écouteur inscrit dans `StartupModule` peut récupérer une seule fois les données vérifiées, puis appeler `RegisterRenderer`. Le chargement manuel reste soumis à la vérification. Le contenu Markdown ne peut ni choisir un exécutable ni déclencher l’installation.
- Utilisez les [préférences](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp) pour activer ou installer Mermaid, ou pour relancer la vérification après le script d’installation. `-NoMDHarborMermaid` le désactive pour un processus. Le choix persistant correspond à `bEnableMermaid` dans `[MDHarbor]`. Une fois chargé, le moteur conserve les octets vérifiés jusqu’à l’arrêt du module.

## Documents volumineux et répartition du travail

Le [chargeur de feuilles](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp) utilise une requête immuable pour produire un instantané du manifeste, du Markdown et du brouillon. Une [file bornée](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h) conserve pour chaque demandeur une tâche en cours et la dernière requête en attente. Le [lecteur](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp) décode par blocs l’UTF-8 et l’UTF-16 avec BOM. L’analyse préserve les positions d’origine et les numéros de ligne logiques même si les fins de ligne varient. L’éditeur réutilise les blocs préparés, les positions normalisées des débuts de ligne et les titres.

Gardez Slate, les accès aux UObject, les fabriques et les rappels de transfert sur le fil de jeu. La navigation normale est asynchrone et le nombre de nouvelles tentatives est limité si le fichier change. Les ouvertures explicites par script, contrôles de conflit, publications, finalisations de transaction et rapports de projet demandés peuvent inclure des opérations synchrones. L’enregistrement automatique, la suppression et la publication vérifient le dernier brouillon enregistré. L’ajout d’un moteur de rendu ne nécessite aucune migration de format.
