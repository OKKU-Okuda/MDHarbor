/** @file MDHarborMcpModule.cpp
 * Load the interaction driver after editor subsystems have initialized.
 */
#include "Toolset/MDHarborToolset.h"

#include "Library/MDHarborLibraryToolset.h"
#include "References/MDHarborReferenceToolset.h"
#include "Structure/MDHarborStructureToolset.h"

#include "Modules/ModuleManager.h"
#include "ToolsetRegistry/UToolsetRegistry.h"

/** Register tools only inside the editor's existing permission and transport boundary. */
class FMDHarborMcpModule final : public IModuleInterface
{
public:
	/** Initialize the module after it is loaded. */
	virtual void StartupModule() override
	{
		// Defer registration until the tool registry has its permission providers.
		if (IsRunningCommandlet() || !UToolsetRegistry::IsAvailable())
		{
			return;
		}
		for (UClass* Type : {UMDHarborToolset::StaticClass(), UMDHarborLibraryToolset::StaticClass(),
			UMDHarborReferenceToolset::StaticClass(), UMDHarborStructureToolset::StaticClass()})
		{
			if (UToolsetRegistry::IsToolsetClassRegistered(Type))
			{
				continue;
			}
			UToolsetRegistry::RegisterToolsetClass(Type);
			if (UToolsetRegistry::IsToolsetClassRegistered(Type))
			{
				Registered.Add(Type);
			}
		}
	}

	/** Release module resources before unloading. */
	virtual void ShutdownModule() override
	{
		// Unregister before releasing widgets so a closing session cannot receive new calls.
		if (UObjectInitialized() && UToolsetRegistry::IsAvailable())
		{
			for (const TWeakObjectPtr<UClass>& Type : Registered)
			{
				if (Type.IsValid())
				{
					UToolsetRegistry::UnregisterToolsetClass(Type.Get());
				}
			}
		}
		UMDHarborToolset::Shutdown();
		Registered.Reset();
	}

private:
	// Only release registrations owned by this instance, including when other editor plugins are present.
	TArray<TWeakObjectPtr<UClass>> Registered;
};

IMPLEMENT_MODULE(FMDHarborMcpModule, MDHarborMcp)
