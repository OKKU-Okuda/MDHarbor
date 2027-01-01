# Ampliar MDHarbor

[MDHarbor](../../README.md) · [Guía del editor](Guide.md) · [Markdown](Markdown.md) · [Localización](Localization.md) · [Pruebas](Testing.md)

La [API pública](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) permite registrar comandos, vistas previas, botones de preferencias y reglas de importación y exportación. Cada función es opcional. El ejemplo añade una lista de comprobación y un estado de revisión editable. Incluso sin la extensión, otros editores Markdown pueden mostrar las tareas y el texto original del bloque de código con su identificador de lenguaje.

## Elige una ubicación

- **Plugin independiente** — Guarda los tres archivos siguientes en `Plugins/DocReview/`. Activa el plugin, compila el objetivo del editor y vuelve a abrirlo. Así puedes gestionar las versiones y las publicaciones del plugin por separado.
- **Módulo del proyecto** — Coloca solo `Source/DocReview/` en la raíz del proyecto. Copia la entrada del módulo `DocReview` en el arreglo `Modules` del archivo `.uproject` y activa `MDHarbor` en `Plugins`. Añade `ExtraModuleNames.Add("DocReview");` únicamente al constructor del objetivo del editor.
- **Dentro del mismo plugin** — Coloca el módulo junto al principal en `Source/` y añade su entrada al [descriptor del plugin](../../MDHarbor.uplugin). Las tres opciones usan el mismo `.Build.cs`. El módulo principal se carga en `Default`. Elige `PostEngineInit` para el inicio normal. Con `None` el módulo se sigue compilando y requiere activación explícita.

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

## Prueba la extensión

1. En un párrafo vacío, escribe `/review` y pulsa Intro. Aparecerán dos tareas. El mismo alias inserta una sola tarea en una celda de tabla.
2. Selecciona `/review-status` y edita `Pending`. La etiqueta se actualiza con el texto original. Un bloque escrito a mano con el lenguaje `review-state` usa la misma vista previa.
3. Abre el menú del engranaje → **Preferencias** → **Extensiones** → **Document review**. Pulsa **Show usage** (Ctrl+Shift+U). Desactiva la extensión, comprueba que desaparecen sus comandos y que el texto sigue siendo legible, y vuelve a activarla.
4. Escribe `<!-- hold -->` al principio de una hoja, publícala y expórtala. El ejemplo cancela la exportación e identifica la hoja. Retira la marca, vuelve a publicar y exporta. El archivo comienza por `<!-- DocReview export -->`. La importación elimina esa marca si figura al inicio de la hoja recibida.

## Registro y preferencias

- Llama a `RegisterProvider` una vez en `StartupModule` de un módulo `IModuleInterface` estándar. El identificador devuelto reserva un ID único y permite registrar funciones por separado. La primera función hace que aparezca la tarjeta de preferencias. Los identificadores de función, los identificadores antiguos y los tickets de menú no permiten registrar funciones.
- Guarda el identificador de cada función que quieras eliminar por separado con `Unregister(Feature)`. Los demás comandos y vistas previas seguirán activos. En `ShutdownModule`, llama a `Unregister(Provider)` para liberar todo el grupo. Un fallo individual conserva las funciones anteriores. Usa `Register(FMDHarborExtension, &Error)` para validar y registrar todas las funciones a la vez.
- Registra la extensión en el hilo del juego fuera de las llamadas de retorno y de las notificaciones de cambio. Proporciona un `Id` estable y único. Un identificador de registro no válido indica que la llamada ha fallado. Consulta `Error`. Los ID de extensión y acción, los nombres de comandos después de `/`, los lenguajes y los alias admiten de 1 a 64 caracteres ASCII. Empieza con una letra y continúa con letras, dígitos, `-`, `_` o `.`. Se ignoran las diferencias entre mayúsculas y minúsculas. Los nombres registrados siguen reservados al desactivar la extensión. Los comandos integrados y sus alias también están reservados.
- El ID `MDHarbor` está reservado para el propietario de los comandos integrados. Solo la activación verificada de Mermaid puede reservar `MDHarbor.Mermaid`.
- Si omites `DisplayName`, se muestra el ID. Proporciona una `Description` traducible y elige `bEnabledByDefault`. Cada entrada de `Actions` requiere un ID único en la extensión, una etiqueta `Label` y una función `Execute`. Puedes incluir una descripción del botón. Abrir Markdown nunca ejecuta la acción.
- `FMDHarborExtensions::List()` devuelve instantáneas con comandos, lenguajes, `bTransforms`, `bRegistered`, `bEnabled` y datos sobre las acciones. `IsEnabled` indica la preferencia del usuario. Es posible que aún falte un renderizador opcional. Llama a `InvokeAction(Action)` al hacer clic explícitamente. Desactivar, sustituir o retirar el registro invalida los permisos de acción anteriores. Cuando `OnChanged()` indique el ID afectado, vuelve a llamar a `List()`. Usa referencias débiles o elimina la suscripción al cerrar el módulo.
- `SetEnabled(Id, false, false)` desactiva los comandos, acciones, vistas previas y reglas de transferencia durante la sesión actual. Omite el último argumento para guardar la opción en `[MDHarbor.Extensions]`, en las preferencias del editor para el usuario y el proyecto. Al reactivar el mismo registro, las vistas previas abiertas vuelven a mostrar el texto más reciente.
- Antes de descargar el módulo, cancela las tareas en segundo plano, detén los temporizadores y libera las referencias adicionales a los widgets. Llama a `Unregister(Provider)` en el hilo del juego. Las vistas previas se desconectan y caducan las acciones de edición vinculadas mediante referencias débiles. Un nuevo registro con el mismo ID recibe otro identificador de registro. Las vistas ya desconectadas no se vuelven a conectar.

## Comandos con barra y lugares de inserción

El [catálogo integrado](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h) agrupa los comandos por función. Pasa un `FMDHarborSlashCommand` a `RegisterCommand` o añádelo a `Commands` al registrar un lote. Las enumeraciones privadas y el catálogo del módulo principal se mantienen intactos.

- `Command` y las entradas de `Aliases` empiezan por `/` y comparten una fila del menú. `Keywords` solo sirve para las búsquedas. Introduce texto fijo en `Content` o sustitúyelo por una sola función generadora, `CreateContent` o `CreateForContext`. La búsqueda no ejecuta esa función. Al seleccionar el comando, `Context.Command` siempre contiene su nombre canónico.
- `Context.Surface` es de tipo `FName`. Los comandos aparecen en `Document` de forma predeterminada. `bAllowInline` añade `Inline`. `bAllowInCells` añade tanto `Inline` como `Cell`. Devuelve contenido sencillo en lugares desconocidos. Los bloques no admitidos, como las tablas anidadas, se rechazan. Si defines `FenceLanguage`, devuelve solo el cuerpo del código sin delimitadores.
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` rellena `Out` con los resultados actuales en el orden del menú, incluidos los comandos externos activos, sin ejecutar las funciones generadoras. Si el lugar de inserción no es compatible, devuelve `false`.
- Para expandir un comando externo activo en una variable local `FString Markdown`, comprueba el resultado de `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)`.

## Añadir un lenguaje o un atajo

- Las [reglas del lenguaje](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h) utilizan el mismo analizador léxico que los lenguajes integrados. Pasa un `TypeId` canónico, un `DisplayName` traducido y los alias opcionales a `RegisterLanguage`. Define las palabras clave, los tipos, los delimitadores de comentarios, el color y la sangría. El selector y el resaltado funcionan con independencia de la vista previa. Markdown conserva la grafía original. Los alias siguen reservados al desactivar la extensión.
- Los [atajos](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h) combinan `FInputChord` con una etiqueta traducida. Usa Ctrl o Ctrl+Mayús con una letra, un dígito o una tecla de F1 a F12. No se admiten teclas reservadas, combinaciones duplicadas ni ID repetidos en el mismo proveedor. Usa `ListShortcuts()` para ver los atajos activos e `InvokeShortcut(Info, Context)` para ejecutarlos. Comprueba `Context.Surface` y `Context.bReadOnly` antes de editar. Devuelve `false` para dejar la tecla sin procesar.

## Integrar una vista previa o implementar un renderizador

Usa la [interfaz pública de vista previa](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h) en tu propio editor Slate. `FMDHarborCodePreview::Supports(LanguageId)` indica si se reconoce la presentación, incluidos los renderizadores desactivados y el módulo opcional Mermaid. Crea una vista de solo lectura con `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));`. Comprueba `View.Widget` antes de integrarla. Los lenguajes desconocidos devuelven un identificador vacío. Transmite las modificaciones con `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));`.

Cada renderizador debe proporcionar exactamente una función de creación. Un resultado nulo muestra el texto original. En `CreatePreview` captura el atributo dinámico por valor, como en el ejemplo. Para las vistas interactivas usa la [interfaz de vista previa en vivo](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h).

1. Deriva tu widget de `SMDHarborFencePreview`. Vincula `CreateLivePreview` a una función que acepte `const FMDHarborFenceContext&`. Copia el lenguaje, el texto inicial, `bDark` y los delegados que necesites antes de que caduque el contexto temporal.
2. Recibe el texto exacto mediante `SetSource`. Agrupa las solicitudes de renderizado costosas y descarta los resultados obsoletos. Nunca escribas en el editor desde `SetSource`. Usa `OnInsertSample` solo si está vinculado y el usuario pide insertar un ejemplo. Proporciona a `OnGoToLine` números de línea a partir de 1 para los diagnósticos.
3. Devuelve un `FMDHarborPreviewStatus` ligero desde `Inspect`. Registra `Requested` y `Rendered` por separado mientras se muestra el último resultado correcto. Implementa en `Request` las acciones de presentación compatibles, `Refresh` o `ToggleTheme`. La inspección y la reproducción de acciones no pueden iniciar el instalador.

## Importación y exportación

`RegisterTransfer` selecciona una etapa. Las reglas de una extensión se ejecutan en el orden en que se registran. Un `Transform` registrado en lote se ejecuta en todas las etapas. `Transform` recibe `DocumentTitle`, `SheetTitle` y la etapa. Se ejecutan primero los valores menores de `Order` y los empates se resuelven por orden lexicográfico del ID. Desde otro módulo, usa `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)` para aplicar el mismo proceso. Se modifica una copia de trabajo. Devolver `false` con una explicación descarta los cambios y conserva el texto del módulo que hizo la llamada.

- `ImportSheet` puede ejecutarse durante la vista previa y de nuevo al aplicar. Procura que el resultado sea determinista y sin efectos secundarios.
- `ExportSheet` se ejecuta para cada hoja publicada y después `ExportBundle` una sola vez con `SheetTitle` vacío. A continuación se recopilan los archivos adjuntos.
- La apertura normal, la indexación, la edición y el guardado omiten estas funciones.

## Módulo opcional Mermaid

El [módulo Mermaid](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp) gestiona los lenguajes reservados `mermaid` y `mmd` bajo el ID `MDHarbor.Mermaid`. El comando integrado `/mermaid` sigue disponible sin renderizador. El [widget de vista previa](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp) agrupa solicitudes consecutivas, asigna el navegador en función de la visibilidad y se recupera de los errores.

- El módulo de escritorio `EditorNoCommandlet` y el módulo separado `MDHarborMermaidTests` usan `LoadingPhase` = `None`. Las [reglas de compilación](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) añaden `WebBrowser` solo si `Target.bCompileCEF3` es verdadero. Las demás compilaciones usan `FDefaultModuleImpl` sin renderizador.
- La [comprobación del módulo principal](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) revisa la configuración del navegador, la capacidad de renderizado y la disponibilidad del módulo. Una tarea compartida en segundo plano compara los hashes del script y la licencia en `Resources/ThirdParty/mermaid/` con los valores previstos. El hilo del juego carga el módulo con un nombre fijo mediante `IModuleInterface`. El receptor registrado en `StartupModule` puede obtener los datos verificados una sola vez y llamar a `RegisterRenderer`. La carga manual también requiere verificación. Markdown no puede seleccionar un ejecutable ni iniciar la instalación.
- Usa [Preferencias](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp) para activar o instalar Mermaid, o para volver a comprobarlo después de ejecutar el archivo por lotes. `-NoMDHarborMermaid` lo desactiva para un único proceso. La opción se guarda como `bEnableMermaid` en `[MDHarbor]`. Una vez cargado, el entorno conserva los bytes verificados hasta que se cierra el módulo.

## Documentos grandes y reparto entre hilos

El [cargador de hojas](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp) toma una solicitud inmutable y prepara una instantánea del manifiesto, el Markdown y el borrador. Una [cola limitada](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h) mantiene por solicitante una tarea en curso y la última solicitud pendiente. El [lector](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp) decodifica por bloques UTF-8 y UTF-16 con BOM. El análisis conserva las posiciones originales y los números de línea lógicos aunque se mezclen distintos finales de línea. El editor reutiliza los bloques preparados, las posiciones normalizadas de inicio de línea y los encabezados.

Mantén Slate, el acceso a UObject, las funciones de creación y los procesos de transferencia en el hilo del juego. La navegación normal es asíncrona y limita los reintentos si cambia un archivo. Las aperturas explícitas mediante scripts, las comprobaciones de conflictos, la publicación, el cierre de transacciones y los informes de proyecto solicitados pueden incluir operaciones síncronas. El guardado automático, la eliminación y la publicación comparan el último borrador guardado antes de modificarlo. Añadir un renderizador no requiere migrar el formato.
