/** @file Activation and user-approved installation of the optional Mermaid fence renderer. */
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformProcess.h"
#include "Storage/Loading/MDHarborReadQueue.h"

/** A single shared probe serves all visible offers. Only a user action may start the local installer. */
class MDHARBOR_API FMDHarborMermaidRuntime final : public TSharedFromThis<FMDHarborMermaidRuntime>
{
public:
	/** The distinction between a missing runtime and unsupported rendering controls the offered actions. */
	enum class EState : uint8 { Checking, Missing, Invalid, Disabled, Installing, Ready, Off };

	/** Return the current shared operation, starting a read-only check on first use. */
	static TSharedRef<FMDHarborMermaidRuntime> Acquire();
	/** Reserve the bundled renderer ID for the host's synchronous verified activation only. */
	static bool IsActivating();
	/** Join the shared verifier even when Slate still owns a document during editor shutdown. */
	static void Shutdown();
	/** Stop polling and release the child process handle. No process is terminated. */
	~FMDHarborMermaidRuntime();

	/** Read both verified files from an explicit directory. No script is evaluated in this module. */
	static EState ReadRuntime(const FString& Directory, FString& Library, FText& OutError);
	/** Check the environment and local runtime again after a manual installation. */
	void Refresh();
	/** Install from an archive or cache. Only explicit consent can enable the installer's HTTPS fallback. */
	void Install(const FString& Archive, bool bAllowDownload = false);
	/** Notify each waiting code fence when activation or installation changes state. */
	FSimpleMulticastDelegate OnChanged;
	/** Report the most recent check without file I/O. */
	EState GetState() const { return State; }
	/** Present a localizable reason for an unavailable preview. */
	const FText& GetMessage() const { return Message; }
	/** Disable repeated requests while verification or installation is in flight. */
	bool IsBusy() const { return Ticker.IsValid(); }

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborMermaidPageTest;
#endif
	/** Recheck activation after an explicit preference change, including session-only choices. */
	void HandlePreference(FName Id);
	/** A worker may return only verified source or a localized diagnostic. */
	struct FPayload
	{
		FString Script;
		FText Error;
		EState State = EState::Invalid;
	};

	/** Poll only while a background operation exists, even if many diagrams share the same probe. */
	void Begin(EState Next);
	/** Change the visible state and release the active timer before notifying views. */
	void Finish(EState Next, FText Reason = FText());
	/** Activate the renderer only on the editor thread and only with a complete verified pair. */
	bool Poll(float DeltaTime);
	/** Keep all asynchronous work owned by the host and drain it before module unload. */
	void Stop();

	EState State = EState::Checking;
	FText Message;
	FString BaseDir;
	FProcHandle Installer;
	bool bStopped = false; /**< A retained offer must never restart a retired verifier or installer. */
	bool bInstallFailed = false; /**< An interrupted installation may leave a valid partial or complete pair. */
	FTSTicker::FDelegateHandle Ticker;
	TMDHarborReadQueue<FPayload> Reads;
};
