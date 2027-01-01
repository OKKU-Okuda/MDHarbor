/** @file Route diagnostic actions through one current, non-owning editor host. */
#include "Extensions/MDHarborFencePreview.h"

#include "Extensions/MDHarborRegistryState.h"

/** Resolve a fresh host for each operation. Never let a copied reference follow a new activation. */
TSharedPtr<SMDHarborFencePreview> FMDHarborPreviewMetadata::Resolve() const
{
	if (!IsInGameThread() || MDHarborRegistry::bDispatching || MDHarborRegistry::bNotifying)
	{
		return {};
	}
	const TSharedPtr<SMDHarborFencePreview> Owner = Host.Pin();
	if (!Owner || Owner->GetMetaData<FMDHarborPreviewMetadata>().Get() != this)
	{
		return {};
	}
	return Owner;
}

/** Leave the caller's previous snapshot untouched if the widget has retired. */
bool FMDHarborPreviewMetadata::Inspect(FMDHarborPreviewStatus& OutStatus) const
{
	const TSharedPtr<SMDHarborFencePreview> Owner = Resolve();
	if (!Owner)
	{
		return false;
	}
	OutStatus = Owner->Inspect();
	return true;
}

/** The host owns renderer dispatch. A built-in setup offer can instead trigger a local runtime check. */
bool FMDHarborPreviewMetadata::Request(EMDHarborPreviewAction Action) const
{
	const TSharedPtr<SMDHarborFencePreview> Owner = Resolve();
	return Owner && Owner->Request(Action);
}
