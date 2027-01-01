/** @file MDHarborMermaidModule.cpp
 * Subscribe to verified local runtime availability from a standard editor module.
 */
#include "Modules/ModuleManager.h"

#if WITH_CEF3
#include "Extensions/MDHarborExtensions.h"
#include "Markdown/MDHarborMermaid.h"
#include "Preview/MDHarborMermaidPage.h"
#include "Preview/SMDHarborMermaidPreview.h"
#include "WebBrowserModule.h"

/** Expose a live renderer only while the host has a verified package and the browser is usable. */
class FMDHarborMermaidModule final : public IModuleInterface
{
public:
	/** Return whether this module can be unloaded and reloaded at runtime. */
	virtual bool SupportsDynamicReloading() override { return false; }

	/** Initialize the module after it is loaded. */
	void StartupModule() override
	{
		// An early manual module load cannot bypass verification or trigger a download.
		MDHarborMermaid::OnRuntimeReady().AddRaw(this, &FMDHarborMermaidModule::RegisterPreview);
	}

	/** Release module resources before unloading. */
	void ShutdownModule() override
	{
		// Detach client widgets before releasing the renderer code and cached script.
		MDHarborMermaid::OnRuntimeReady().RemoveAll(this);
		if (Provider.IsValid())
		{
			// Quiescent shutdown detaches the entire view tree before the verified runtime is released.
			const bool bRemoved = FMDHarborExtensions::Unregister(Provider);
			if (!ensure(bRemoved))
			{
				return;
			}
			Provider.Reset();
		}
		FMDHarborMermaidPage::SetRuntime(FString());
	}

private:
	FDelegateHandle Provider;

	/** Register through the same typed API as a third-party module. */
	void RegisterPreview()
	{
		if (Provider.IsValid())
		{
			return;
		}
		FString Script = MDHarborMermaid::TakeVerifiedRuntime();
		if (Script.IsEmpty())
		{
			return;
		}
		const IWebBrowserModule* Browser = FModuleManager::LoadModulePtr<IWebBrowserModule>(TEXT("WebBrowser"));
		if (!Browser || !Browser->IsWebModuleAvailable())
		{
			return;
		}

		FMDHarborProvider Settings;
		Settings.Id = MDHarborMermaid::ExtensionId;
		Provider = FMDHarborExtensions::RegisterProvider(MoveTemp(Settings));
		if (!Provider.IsValid())
		{
			return;
		}

		FMDHarborFenceRenderer Renderer;
		Renderer.Language = MDHarborMermaid::Language;
		Renderer.Aliases.Add(MDHarborMermaid::Alias);
		Renderer.CreateLivePreview = [](const FMDHarborFenceContext& Context)
		{
			return SNew(SMDHarborMermaidPreview)
				.Source(Context.Source)
				.DarkTheme(Context.bDark)
				.OnInsertSample(Context.OnInsertSample)
				.OnGoToLine(Context.OnGoToLine);
		};
		// Registration broadcasts immediately. A newly constructed preview must see the verified bytes.
		FMDHarborMermaidPage::SetRuntime(MoveTemp(Script));
		if (!FMDHarborExtensions::RegisterRenderer(Provider, MoveTemp(Renderer)).IsValid())
		{
			FMDHarborExtensions::Unregister(Provider);
			Provider.Reset();
			FMDHarborMermaidPage::SetRuntime(FString());
		}
	}
};

IMPLEMENT_MODULE(FMDHarborMermaidModule, MDHarborMermaid)
#else
// A target without the browser backend never registers a preview or an activation listener.
IMPLEMENT_MODULE(FDefaultModuleImpl, MDHarborMermaid)
#endif
