/** @file MDHarborModuleAccess.h
 * Private integration points shared by the editor and its verification modules.
 */
#pragma once

#include "Integrations/MDHarborAssetLinks.h"
#include "Modules/ModuleInterface.h"

class SMDHarborWindow;
class FMDHarborService;

/** Expose registered handles and weak views without exposing the service lifetime. */
class IMDHarborModule : public IModuleInterface
{
public:
	/** Return the handle installed on the active Content Browser. */
	virtual FDelegateHandle GetAssetMenuHandle() const = 0;

	/** Return a weak reference to the current editor window. */
	virtual TWeakPtr<SMDHarborWindow> GetWindow() const = 0;

	/** Return the existing project service for a scoped editor tool call. */
	virtual TSharedPtr<FMDHarborService> GetService() const = 0;

	/** Open an existing published document or sheet on explicit request and report whether navigation succeeded. */
	virtual bool OpenDocument(const FString& Id, const FString& SheetId = FString()) = 0;
};

namespace MDHarbor
{
	/** Add paths to menu labels only when a shorter name would be ambiguous. */
	MDHARBOR_API TArray<FString> RelatedAssetLabels(const TArray<FMDHarborAssetHit>& Hits, bool bMultiple, const FString& Library = TEXT("MDHarborDocs"));
}
