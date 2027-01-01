# MDHarbor erweitern

[MDHarbor](../../README.md) · [Editorhandbuch](Guide.md) · [Markdown](Markdown.md) · [Lokalisierung](Localization.md) · [Tests](Testing.md)

Über die [öffentliche API](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) lassen sich Befehle, Vorschauen, Schaltflächen in den Einstellungen sowie Import- und Exportregeln registrieren. Jede Funktion ist optional. Das Beispiel ergänzt eine Checkliste und einen bearbeitbaren Prüfstatus. Auch ohne die Erweiterung zeigen andere Markdown-Editoren die Aufgaben und den Quelltext des Codeblocks mit seiner Sprachkennung an.

## Einen Speicherort auswählen

- **Separates Plugin** — Speichern Sie die folgenden drei Dateien unter `Plugins/DocReview/`. Aktivieren Sie das Plugin, kompilieren Sie das Editor-Target und starten Sie den Editor neu. So können Sie Versionen und Veröffentlichungen eigenständig verwalten.
- **Projektmodul** — Legen Sie nur `Source/DocReview/` im Projektstamm an. Kopieren Sie den Moduleintrag für `DocReview` in das Array `Modules` der Datei `.uproject` und aktivieren Sie `MDHarbor` unter `Plugins`. Fügen Sie `ExtraModuleNames.Add("DocReview");` ausschließlich im Konstruktor des Editor-Targets hinzu.
- **Im selben Plugin** — Legen Sie das Modul neben dem Hauptmodul unter `Source/` ab und ergänzen Sie den Eintrag im [Plugin-Deskriptor](../../MDHarbor.uplugin). Alle drei Varianten nutzen dieselbe `.Build.cs`. Das Hauptmodul lädt in der Phase `Default`. Verwenden Sie `PostEngineInit` für den normalen Start. Bei `None` bleibt das Modul Teil des Builds und muss ausdrücklich aktiviert werden.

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

## Erweiterung ausprobieren

1. Geben Sie in einem leeren Absatz `/review` ein und drücken Sie die Eingabetaste. Es erscheinen zwei Aufgaben. In einer Tabellenzelle fügt derselbe Alias eine Aufgabe ein.
2. Wählen Sie `/review-status` und ändern Sie `Pending`. Die Anzeige folgt dem Quelltext. Ein von Hand geschriebener Codeblock mit der Sprachkennung `review-state` verwendet dieselbe Vorschau.
3. Öffnen Sie über das Zahnrad **Einstellungen** → **Erweiterungen** → **Document review**. Klicken Sie auf **Show usage** (Ctrl+Shift+U). Deaktivieren Sie die Erweiterung und prüfen Sie, ob ihre Befehle verschwinden und der Text lesbar bleibt. Aktivieren Sie sie danach wieder.
4. Setzen Sie `<!-- hold -->` an den Anfang eines Blatts, veröffentlichen und exportieren Sie es. Das Beispiel bricht den Export ab und nennt das betroffene Blatt. Entfernen Sie die Markierung, veröffentlichen Sie das Blatt erneut und exportieren Sie es. Die Ausgabe beginnt mit `<!-- DocReview export -->`. Beim Import wird diese Markierung am Blattanfang entfernt.

## Registrierung und Einstellungen

- Rufen Sie `RegisterProvider` einmal in `StartupModule` eines normalen `IModuleInterface` auf. Das zurückgegebene Handle reserviert eine eindeutige ID. Registrieren Sie damit die einzelnen Funktionen. Mit der ersten Funktion erscheint die Einstellungskarte. Ein Funktions-Handle, ein altes Handle oder ein Menüticket kann keine weiteren Funktionen registrieren.
- Bewahren Sie das Handle einer Funktion auf, um nur diese Funktion mit `Unregister(Feature)` zu entfernen. Andere Befehle und Vorschauen bleiben aktiv. Rufen Sie in `ShutdownModule` die Funktion `Unregister(Provider)` für die ganze Gruppe auf. Ein Fehler betrifft nur die jeweilige Registrierung. Verwenden Sie `Register(FMDHarborExtension, &Error)`, um alle Funktionen zusammen zu prüfen und zu registrieren.
- Registrieren Sie die Erweiterung im Game Thread außerhalb von Rückrufen und Änderungsbenachrichtigungen. Geben Sie eine stabile, eindeutige `Id` an. Ein ungültiges Handle zeigt an, dass dieser Aufruf fehlgeschlagen ist. Prüfen Sie `Error`. Erweiterungs- und Aktions-IDs, Befehlsnamen nach `/`, Sprachkennungen und Aliase umfassen 1 bis 64 ASCII-Zeichen. Beginnen Sie mit einem Buchstaben. Danach sind Buchstaben, Ziffern, `-`, `_` und `.` zulässig. Die Groß- und Kleinschreibung spielt keine Rolle. Registrierte Namen bleiben auch im deaktivierten Zustand reserviert. Das gilt ebenfalls für integrierte Befehle und deren Aliase.
- Die ID `MDHarbor` ist für den Eigentümer der integrierten Befehle reserviert. Nur die geprüfte Mermaid-Aktivierung kann `MDHarbor.Mermaid` reservieren.
- Ohne `DisplayName` erscheint die ID als Titel. Geben Sie eine übersetzbare `Description` an und legen Sie mit `bEnabledByDefault` den Ausgangszustand fest. Jeder Eintrag in `Actions` benötigt eine innerhalb der Erweiterung eindeutige ID, ein `Label` und einen Rückruf `Execute`. Eine optionale Beschreibung erklärt die Schaltfläche. Das Öffnen von Markdown löst keine Aktion aus.
- `FMDHarborExtensions::List()` liefert Momentaufnahmen mit Befehlen, Sprachen, `bTransforms`, `bRegistered`, `bEnabled` und Aktionsdaten. `IsEnabled` gibt die Benutzereinstellung an. Ein optionaler Renderer kann trotzdem fehlen. Rufen Sie `InvokeAction(Action)` bei einem ausdrücklichen Klick auf. Deaktivieren, Ersetzen oder Entfernen der Registrierung macht alte Tickets ungültig. Meldet `OnChanged()` die betroffene ID, aktualisieren Sie die Ansicht über `List()`. Binden Sie den Empfänger über eine schwache Referenz oder entfernen Sie ihn beim Beenden.
- `SetEnabled(Id, false, false)` deaktiviert Befehle, Aktionen, Vorschauen und Übertragungsregeln für die aktuelle Sitzung. Ohne das letzte Argument speichert der Editor die Auswahl unter `[MDHarbor.Extensions]` in den projektbezogenen Benutzereinstellungen. Beim erneuten Aktivieren derselben Registrierung verwenden offene Vorschauen wieder den neuesten Quelltext.
- Beenden Sie vor dem Entladen des Moduls Hintergrundaufgaben und Timer und geben Sie zusätzliche Widget-Referenzen frei. Rufen Sie `Unregister(Provider)` im Game Thread auf. Offene Vorschauen werden getrennt und schwach gebundene Bearbeitungsaktionen verfallen. Eine neue Registrierung mit derselben ID erhält ein neues Handle. Bereits getrennte Ansichten bleiben getrennt.

## Slash-Befehle und Einfügeorte

Der [integrierte Katalog](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h) gruppiert zusammengehörige Befehle. Übergeben Sie `FMDHarborSlashCommand` an `RegisterCommand` oder fügen Sie den Befehl bei einer gemeinsamen Registrierung zu `Commands` hinzu. Die privaten Aufzählungstypen und der Katalog des Hauptmoduls bleiben unverändert.

- `Command` und alle Einträge in `Aliases` beginnen mit `/` und teilen sich eine Menüzeile. `Keywords` dient nur der Suche. Geben Sie festen Text in `Content` ein oder überschreiben Sie ihn mit genau einer Erzeugungsfunktion, `CreateContent` oder `CreateForContext`. Die Suche führt diese Funktion nicht aus. Bei Auswahl enthält `Context.Command` immer den kanonischen Namen.
- `Context.Surface` hat den Typ `FName`. Standardmäßig erscheinen Befehle in `Document`. `bAllowInline` ergänzt `Inline`. `bAllowInCells` ergänzt `Inline` und `Cell`. Geben Sie für unbekannte Einfügeorte einfache Inhalte zurück. Nicht unterstützte Blöcke wie verschachtelte Tabellen werden abgewiesen. Wenn `FenceLanguage` gesetzt ist, geben Sie nur den Code ohne Begrenzungszeichen zurück.
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` füllt `Out` mit den aktuellen Treffern in der Reihenfolge des Menüs einschließlich aktiver externer Befehle, ohne die Erzeugungsfunktionen aufzurufen. Bei einem unbekannten Einfügeort lautet der Rückgabewert `false`.
- Um einen aktiven externen Befehl in eine lokale Variable `FString Markdown` zu übernehmen, prüfen Sie den Rückgabewert von `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)`.

## Sprache oder Tastenkürzel hinzufügen

- Die [Sprachregeln](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h) verwenden denselben Tokenizer wie die integrierten Sprachen. Übergeben Sie `RegisterLanguage` eine kanonische `TypeId`, einen übersetzten `DisplayName` und optionale Aliase. Konfigurieren Sie Schlüsselwörter, Typnamen, Kommentarzeichen, Farbe und Einrückung. Sprachauswahl und Syntaxhervorhebung funktionieren unabhängig von der Vorschau. Die ursprüngliche Schreibweise im Markdown bleibt erhalten. Aliase bleiben auch nach der Deaktivierung reserviert.
- [Tastenkürzel](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h) bestehen aus `FInputChord` und einer übersetzten Beschriftung. Kombinieren Sie Strg oder Strg+Umschalt mit einem Buchstaben, einer Ziffer oder F1–F12. Reservierte Tasten, doppelte Tastenkombinationen und doppelte IDs beim selben Anbieter werden abgelehnt. `ListShortcuts()` listet aktive Belegungen auf. `InvokeShortcut(Info, Context)` ruft sie auf. Prüfen Sie `Context.Surface` und `Context.bReadOnly`, bevor Sie etwas ändern. Geben Sie `false` zurück, wenn die Taste frei bleiben soll.

## Vorschau einbetten oder Renderer implementieren

Verwenden Sie die [öffentliche Vorschau-API](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h) in Ihrem Slate-Editor. `FMDHarborCodePreview::Supports(LanguageId)` erkennt bekannte Darstellungsformen, auch deaktivierte Renderer und das optionale Mermaid-Modul. Erzeugen Sie mit `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));` eine schreibgeschützte Vorschau. Prüfen Sie `View.Widget` vor dem Einbinden. Unbekannte Sprachen liefern ein leeres Handle. Leiten Sie Textänderungen über `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));` weiter.

Jeder Renderer benötigt genau eine Erzeugungsfunktion. Liefert sie null, erscheint der Quelltext. Übernehmen Sie in `CreatePreview` das dynamische Attribut wie im Beispiel per Wert. Interaktive Ansichten verwenden die [Schnittstelle für Live-Vorschauen](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h).

1. Leiten Sie Ihr Widget von `SMDHarborFencePreview` ab. Binden Sie an `CreateLivePreview` eine Funktion mit dem Parameter `const FMDHarborFenceContext&`. Kopieren Sie Sprache, Anfangstext, `bDark` und benötigte Delegaten, bevor der temporäre Kontext verfällt.
2. `SetSource` liefert den unveränderten Text. Fassen Sie aufwendige Rendervorgänge zusammen und verwerfen Sie veraltete Ergebnisse. Schreiben Sie aus `SetSource` niemals zurück. Verwenden Sie ein gebundenes `OnInsertSample` nur bei ausdrücklich gewünschter Eingabe. Übergeben Sie an `OnGoToLine` Zeilennummern ab 1 für Diagnosemeldungen.
3. Geben Sie über `Inspect` ein schlankes `FMDHarborPreviewStatus` zurück. Verfolgen Sie `Requested` und `Rendered` getrennt, solange das letzte erfolgreiche Ergebnis sichtbar bleibt. Implementieren Sie in `Request` die unterstützten Anzeigeaktionen `Refresh` oder `ToggleTheme`. Zustandsabfragen und das Nachspielen von Aktionen können keine Installation starten.

## Import und Export

`RegisterTransfer` wählt eine Verarbeitungsstufe aus. Innerhalb einer Erweiterung gilt die Registrierungsreihenfolge. Ein gemeinsam registrierter `Transform` läuft auf jeder Stufe. `Transform` erhält `DocumentTitle`, `SheetTitle` und die Verarbeitungsstufe. Kleinere `Order`-Werte kommen zuerst. Bei Gleichstand entscheidet die lexikografische Reihenfolge der IDs. Andere Module können denselben Ablauf über `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)` verwenden. Änderungen erfolgen an einer Arbeitskopie. Die Rückgabe von `false` mit einer Begründung verwirft die Änderungen und erhält den Text des Aufrufers.

- `ImportSheet` kann bei der Vorschau und beim Anwenden erneut laufen. Vermeiden Sie Seiteneffekte und liefern Sie bei gleicher Eingabe dasselbe Ergebnis.
- `ExportSheet` läuft für jedes veröffentlichte Blatt. Danach folgt einmal `ExportBundle` mit leerem `SheetTitle`. Anschließend werden Anhänge gesammelt.
- Reguläres Öffnen, Indizieren, Bearbeiten und Speichern umgehen diese Rückrufe.

## Optionales Mermaid-Modul

Das [Mermaid-Modul](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp) übernimmt als `MDHarbor.Mermaid` die reservierten Sprachkennungen `mermaid` und `mmd`. Der integrierte Befehl `/mermaid` bleibt ohne Renderer verfügbar. Das [Vorschau-Widget](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp) bündelt rasch folgende Anfragen, stellt den Browser abhängig von der Sichtbarkeit bereit und kann sich nach Fehlern erholen.

- Das Desktopmodul `EditorNoCommandlet` und das separate Modul `MDHarborMermaidTests` verwenden `LoadingPhase` = `None`. Die [Build-Regeln](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) ergänzen `WebBrowser` nur bei aktivem `Target.bCompileCEF3`. Andere Builds verwenden `FDefaultModuleImpl` ohne Renderer.
- Die [Prüfung des Hauptmoduls](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) berücksichtigt Browsereinstellungen, Renderfähigkeit und Modulverfügbarkeit. Ein gemeinsamer Hintergrundprozess vergleicht die Prüfsummen von Skript und Lizenz unter `Resources/ThirdParty/mermaid/` mit den festgelegten Werten. Der Game Thread lädt das Modul mit festem Namen über `IModuleInterface`. Der in `StartupModule` registrierte Listener kann die geprüften Daten einmalig abrufen und dann `RegisterRenderer` aufrufen. Die Prüfung gilt auch beim manuellen Laden. Markdown kann weder ein Programm auswählen noch eine Installation auslösen.
- In den [Einstellungen](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp) können Sie Mermaid aktivieren, installieren oder nach Ausführung der Batchdatei erneut prüfen. `-NoMDHarborMermaid` deaktiviert es für einen Prozess. Der Schalter wird als `bEnableMermaid` unter `[MDHarbor]` gespeichert. Die geladene Laufzeit behält die geprüften Bytes bis zum Beenden des Moduls.

## Große Dokumente und Threads

Der [Blattlader](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp) erstellt aus einer unveränderlichen Anfrage eine Momentaufnahme von Manifest, Markdown und Entwurf. Eine [begrenzte Warteschlange](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h) hält pro Auftraggeber einen laufenden Auftrag und die letzte wartende Anfrage. Die [Leseroutine](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp) dekodiert UTF-8 und UTF-16 mit BOM in Abschnitten. Die Analyse erhält die ursprünglichen Zeichenpositionen und logischen Zeilennummern auch bei gemischten Zeilenenden. Der Editor nutzt vorbereitete Blöcke, normalisierte Zeilenanfänge und Überschriften erneut.

Slate, UObject-Zugriffe, Erzeugungsfunktionen und Übertragungsrückrufe gehören in den Game Thread. Die normale Navigation läuft asynchron. Bei einer Dateiänderung ist die Zahl der Wiederholungen begrenzt. Ausdrückliches Öffnen per Skript, Konfliktprüfung, Veröffentlichung, Transaktionsabschluss und angeforderte Projektberichte können synchrone Arbeit enthalten. Vor dem automatischen Speichern, Löschen oder Veröffentlichen wird der zuletzt gespeicherte Entwurf geprüft. Das Hinzufügen eines Renderers erfordert keine Formatmigration.
