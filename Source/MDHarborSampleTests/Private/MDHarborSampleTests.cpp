/** @file Register the sample tests in the editor and standalone editor-hosted games. */
#include "Modules/ModuleManager.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "Tests/RelayCourseProof.h"

/** Lifetime of the optional standalone input driver. */
class FMDHarborSampleTestsModule final : public IModuleInterface
{
public:
	/** Initialize the module after it is loaded. */
	virtual void StartupModule() override
	{
		// Normal editor launches leave the proof delegate unbound.
		Proof = Skyloom::InstallCourseProof();
	}

	/** Release module resources before unloading. */
	virtual void ShutdownModule() override
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(Proof);
	}

private:
	FDelegateHandle Proof;
};

IMPLEMENT_MODULE(FMDHarborSampleTestsModule, MDHarborSampleTests);
#else
IMPLEMENT_MODULE(FDefaultModuleImpl, MDHarborSampleTests);
#endif
