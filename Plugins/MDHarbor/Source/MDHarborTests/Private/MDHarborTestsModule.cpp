/** @file MDHarborTestsModule.cpp
 * Register the editor automation suite independently of the production module.
 */
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Extensions/MDHarborExtensions.h"
#include "Extensions/Optional/MDHarborMermaidRuntime.h"
#include "Markdown/MDHarborMermaid.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Verification-only names must not become part of the editor's public API.
namespace MDHarborTestRuntimePrivate
{
	static constexpr TCHAR MermaidTests[] = TEXT("MDHarborMermaidTests");
	static constexpr TCHAR VerifyMermaid[] = TEXT("MDHarborTestMermaid");
}
#endif

/** Optional renderer tests register only after the verified renderer itself becomes available. */
class FMDHarborTestsModule final : public IModuleInterface
{
public:
	/** Initialize the module after it is loaded. */
	virtual void StartupModule() override
	{
		// An explicit test run may request verification before automation discovery. Never install a package.
#if WITH_DEV_AUTOMATION_TESTS
		FMDHarborExtensions::OnChanged().AddRaw(this, &FMDHarborTestsModule::OnExtensionChanged);
		OnExtensionChanged(MDHarborMermaid::ExtensionId);
		if (FParse::Param(FCommandLine::Get(), MDHarborTestRuntimePrivate::VerifyMermaid))
		{
			FMDHarborMermaidRuntime::Acquire();
		}
#endif
	}
	/** Release module resources before unloading. */
	virtual void ShutdownModule() override
	{
		// Release our registration before the test driver module is unloaded.
#if WITH_DEV_AUTOMATION_TESTS
		FMDHarborExtensions::OnChanged().RemoveAll(this);
#endif
	}

private:
#if WITH_DEV_AUTOMATION_TESTS
	/** A missing browser or package never makes the editor load a test DLL that imports the renderer. */
	void OnExtensionChanged(FName Id)
	{
		if (Id != MDHarborMermaid::ExtensionId)
		{
			return;
		}
		for (const FMDHarborExtensionInfo& Entry : FMDHarborExtensions::List())
		{
			if (Entry.Id == Id && Entry.bRegistered && Entry.bEnabled)
			{
				FModuleManager::LoadModulePtr<IModuleInterface>(MDHarborTestRuntimePrivate::MermaidTests);
				return;
			}
		}
	}
#endif
};

IMPLEMENT_MODULE(FMDHarborTestsModule, MDHarborTests)
