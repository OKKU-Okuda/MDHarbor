/** @file MDHarborToolset.cpp
 * Validate session identity and return machine-readable results from the game thread.
 */
#include "Toolset/MDHarborToolset.h"

#include "Containers/Ticker.h"
#include "Driver/MDHarborInteraction.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "HAL/PlatformTime.h"
#include "Extensions/MDHarborIds.h"
#include "Integrations/MDHarborModuleAccess.h"
#include "Modules/ModuleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Serialization/JsonSerializer.h"
#include "Toolset/MDHarborMcpContext.h"
#include "UI/Window/SMDHarborWindow.h"

namespace MDHarborMcp
{
	// Slate objects must be released on the game thread before plugin shutdown.
	static TUniquePtr<FMDHarborInteraction> Active;
	static FDelegateHandle VerificationHandle;
	static double VerificationUntil = 0.0;
	static constexpr double ResponsiveSeconds = 2.0;

	// A run has no access to the workspace. It only bridges the gap after a fixture closes.
	static FGuid CheckRun;
	static double CheckRunUntil = 0.0;
	static FTSTicker::FDelegateHandle ExpiryTicker;

	/** Whether the active fixture has received a valid request recently. */
	bool IsVerifyingAt(double Now)
	{
		return Active && Now < VerificationUntil;
	}

	/** Evaluate the deadline on every frame, even when the cleanup ticker is delayed. */
	bool IsCheckRunActiveAt(double Now)
	{
		return CheckRun.IsValid() && Now < CheckRunUntil;
	}

	/** Share one request between the two lifetimes without changing editor preferences. */
	static void UpdateTickRequest()
	{
		if (!Active && !CheckRun.IsValid())
		{
			if (GEditor && VerificationHandle.IsValid())
			{
				GEditor->ShouldDisableCPUThrottlingDelegates.RemoveAll([](const UEditorEngine::FShouldDisableCPUThrottling& Callback)
				{
					return Callback.GetHandle() == VerificationHandle;
				});
			}
			VerificationHandle.Reset();
		}
		else if (GEditor && !VerificationHandle.IsValid())
		{
			UEditorEngine::FShouldDisableCPUThrottling& Callback = GEditor->ShouldDisableCPUThrottlingDelegates.AddDefaulted_GetRef();
			Callback.BindLambda([]
			{
				const double Now = FPlatformTime::Seconds();
				return IsVerifyingAt(Now) || IsCheckRunActiveAt(Now);
			});
			VerificationHandle = Callback.GetHandle();
		}
	}

	/** Keep the existing fixture deadline independent of the verification driver. */
	static void RecordVerificationRequest()
	{
		VerificationUntil = FPlatformTime::Seconds() + ResponsiveSeconds;
		UpdateTickRequest();
	}

	/** Stop only the driver request, leaving any open fixture and its own deadline intact. */
	static void ReleaseCheckRun()
	{
		if (ExpiryTicker.IsValid())
		{
			FTSTicker::RemoveTicker(ExpiryTicker);
			ExpiryTicker.Reset();
		}

		CheckRun.Invalidate();
		CheckRunUntil = 0.0;
		UpdateTickRequest();
	}

	/** A new request may arrive after the deadline but before the next half-second tick. */
	void ReclaimExpiredCheckRun(double Now)
	{
		if (CheckRun.IsValid() && !IsCheckRunActiveAt(Now))
		{
			ReleaseCheckRun();
		}
	}

	/** Reclaim a disconnected driver's callback without removing a more recent request. */
	static bool ExpireCheckRun(float)
	{
		if (IsCheckRunActiveAt(FPlatformTime::Seconds()))
		{
			return true;
		}

		// Returning false removes this ticker. Do not wait for our own callback to finish.
		ExpiryTicker.Reset();
		ReleaseCheckRun();
		return false;
	}

	/** The requesting driver may still need ticks to verify that the old session ID is invalid. */
	static void CloseFixture()
	{
		VerificationUntil = 0.0;
		Active.Reset();
		UpdateTickRequest();
	}

	/** Emit a single JSON object so scripts need no localized string matching. */
	FString Encode(const TSharedRef<FJsonObject>& Result)
	{
		FString Text;
		FJsonSerializer::Serialize(Result, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		return Text;
	}

	/** Return a structured failure with the first unsuccessful zero-based action index. */
	FString Fail(const FString& Message, int32 Index)
	{
		const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
		Result->SetBoolField(TEXT("ok"), false);
		Result->SetStringField(TEXT("error"), Message);
		if (Index != INDEX_NONE)
		{
			Result->SetNumberField(TEXT("failedAt"), Index);
		}
		return Encode(Result);
	}

	/** Never let an expired session operate on a new fixture. */
	bool IsCurrent(const FString& Token)
	{
		if (!IsInGameThread() || !Active || !Active->Matches(Token))
		{
			return false;
		}
		RecordVerificationRequest();
		return true;
	}

	/** Resolve a valid session first. The project service is never created on demand by a remote request. */
	TSharedPtr<FMDHarborService> Storage(const FString& Session)
	{
		if (!IsInGameThread())
		{
			return nullptr;
		}
		if (!Session.Equals(TEXT("project"), ESearchCase::CaseSensitive))
		{
			return IsCurrent(Session) ? Active->GetService() : nullptr;
		}
		const IMDHarborModule* Module = FModuleManager::GetModulePtr<IMDHarborModule>(MDHarbor::ModuleName);
		return Module ? Module->GetService() : nullptr;
	}

	/** Route editor notifications to the same scope as the data operation. */
	static TSharedPtr<SMDHarborWindow> WindowFor(const FString& Session)
	{
		if (!IsInGameThread())
		{
			return {};
		}
		if (IsCurrent(Session))
		{
			return Active->GetWindow();
		}
		if (!Session.Equals(TEXT("project"), ESearchCase::CaseSensitive))
		{
			return {};
		}
		const IMDHarborModule* Module = FModuleManager::GetModulePtr<IMDHarborModule>(MDHarbor::ModuleName);
		return Module ? Module->GetWindow().Pin() : nullptr;
	}

	/** Keep automation from changing the baseline of an open edit. */
	bool IsBusy(const FString& Session, const FString& Id)
	{
		const TSharedPtr<SMDHarborWindow> Window = WindowFor(Session);
		return Window && Window->IsEditingDocument(Id);
	}

	/** Refresh only after all document files have been committed. */
	void NotifyPublished(const FString& Session, const FString& Id)
	{
		if (const TSharedPtr<SMDHarborWindow> Window = WindowFor(Session))
		{
			Window->NotifyLibraryChanged(Id);
		}
	}

	/** Identify a legitimate page before performing costly project work. */
	bool IsPage(int32 Offset, int32 Limit)
	{
		return Offset >= 0 && Limit >= 1 && Limit <= 100;
	}

	/** Start a successful result with an unambiguous status. */
	TSharedRef<FJsonObject> Success()
	{
		const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
		Result->SetBoolField(TEXT("ok"), true);
		return Result;
	}
}

/** Discover capabilities without allocating the test UI. */
FString UMDHarborToolset::Describe()
{
	return FMDHarborInteraction::Describe();
}

/** Start only after the previous workspace has explicitly been released. */
FString UMDHarborToolset::BeginSession(const FString& Fixture, bool bShowWindow)
{
	using namespace MDHarborMcp;
	if (!IsInGameThread())
	{
		return Fail(TEXT("Editor thread required."));
	}
	if (Active)
	{
		return Fail(TEXT("End the current verification session first."));
	}
	TUniquePtr<FMDHarborInteraction> Next = MakeUnique<FMDHarborInteraction>();
	FString Error;
	if (!Next->Start(Fixture, bShowWindow, Error))
	{
		return Fail(Error);
	}
	Active = MoveTemp(Next);
	RecordVerificationRequest();
	return Encode(Active->Inspect());
}

/** Execute a bounded batch with identical validation, timings and first-failure semantics for both session lifetimes. */
static FString RunMDHarborBatch(FMDHarborInteraction& Driver, const TArray<FMDHarborAction>& Actions, bool bOneShot)
{
	using namespace MDHarborMcp;
	if (Actions.IsEmpty() || Actions.Num() > 64)
	{
		return Fail(TEXT("Provide between 1 and 64 actions."));
	}
	// Measure synchronous editor work independently of the HTTP listener, frame pacing and asynchronous diagram draws.
	const double Started = FPlatformTime::Seconds();
	double Peak = 0.0;
	int32 Slowest = 0;
	for (int32 Index = 0; Index < Actions.Num(); ++Index)
	{
		const double ActionStart = FPlatformTime::Seconds();
		FString Error;
		if (!Driver.Perform(Actions[Index], Error))
		{
			return Fail(Error, Index);
		}
		const double Duration = FPlatformTime::Seconds() - ActionStart;
		if (Duration > Peak)
		{
			Peak = Duration;
			Slowest = Index;
		}
	}
	const double InspectedAt = FPlatformTime::Seconds();
	const TSharedRef<FJsonObject> Result = Driver.Inspect();
	Result->SetNumberField(TEXT("inspectMs"), 1000.0 * (FPlatformTime::Seconds() - InspectedAt));
	Result->SetNumberField(TEXT("actionsMs"), 1000.0 * (InspectedAt - Started));
	Result->SetNumberField(TEXT("peakMs"), 1000.0 * Peak);
	Result->SetNumberField(TEXT("peakIndex"), Slowest);
	Result->SetNumberField(TEXT("performed"), Actions.Num());
	if (bOneShot)
	{
		Result->RemoveField(TEXT("session"));
		Result->SetBoolField(TEXT("closed"), true);
	}
	return Encode(Result);
}

/** A stack-owned editor never occupies the persistent session slot, even on a failed assertion or disconnected client. */
FString UMDHarborToolset::RunScenario(const FString& Fixture, const TArray<FMDHarborAction>& Actions)
{
	using namespace MDHarborMcp;
	if (!IsInGameThread() || Active)
	{
		return Fail(TEXT("Run on an idle editor thread with no active verification session."));
	}
	if (Actions.IsEmpty() || Actions.Num() > 64)
	{
		return Fail(TEXT("Provide between 1 and 64 actions."));
	}
	FMDHarborInteraction Driver;
	FString Error;
	if (!Driver.Start(Fixture, false, Error))
	{
		return Fail(Error);
	}
	return RunMDHarborBatch(Driver, Actions, true);
}

/** Execute the batch synchronously and preserve the failed state for inspection. */
FString UMDHarborToolset::Perform(const FString& Session, const TArray<FMDHarborAction>& Actions)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::McpPerform);

	using namespace MDHarborMcp;
	if (!IsCurrent(Session))
	{
		return Fail(TEXT("Unknown verification session."));
	}
	return RunMDHarborBatch(*Active, Actions, false);
}

/** Return only data from the explicitly named verification session. */
FString UMDHarborToolset::Inspect(const FString& Session)
{
	using namespace MDHarborMcp;
	if (!IsCurrent(Session))
	{
		return Fail(TEXT("Unknown verification session."));
	}
	return Encode(Active->Inspect());
}

/** Destroy the current fixture and invalidate its ID. */
FString UMDHarborToolset::EndSession(const FString& Session)
{
	using namespace MDHarborMcp;
	if (!IsCurrent(Session))
	{
		return Fail(TEXT("Unknown verification session."));
	}
	CloseFixture();
	return TEXT("{\"ok\":true,\"closed\":true}");
}

/** Bound the background tick request to one caller and a short renewable deadline. */
FString UMDHarborToolset::SetVerificationPacing(const FString& RunId, bool bEnable)
{
	using namespace MDHarborMcp;
	FGuid Owner;
	if (!IsInGameThread() || !GEditor || !FGuid::ParseExact(RunId, EGuidFormats::Digits, Owner) || !Owner.IsValid())
	{
		return Fail(TEXT("A verification run GUID and the editor thread are required."));
	}

	const double Now = FPlatformTime::Seconds();
	ReclaimExpiredCheckRun(Now);
	if (bEnable)
	{
		if (CheckRun.IsValid() && CheckRun != Owner)
		{
			return Fail(TEXT("Another verification run is active."));
		}

		CheckRun = Owner;
		CheckRunUntil = Now + ResponsiveSeconds;
		UpdateTickRequest();
		if (!ExpiryTicker.IsValid())
		{
			ExpiryTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&ExpireCheckRun), 0.5f);
		}
	}
	else
	{
		if (!CheckRun.IsValid())
		{
			// The release was not applied, but the client need not warn about a leaked request.
			const TSharedRef<FJsonObject> Inactive = MakeShared<FJsonObject>();
			Inactive->SetBoolField(TEXT("ok"), false);
			Inactive->SetBoolField(TEXT("inactive"), true);
			Inactive->SetStringField(TEXT("error"), TEXT("No active verification run."));
			return Encode(Inactive);
		}
		if (Owner != CheckRun)
		{
			return Fail(TEXT("No matching verification run."));
		}
		ReleaseCheckRun();
	}

	const TSharedRef<FJsonObject> Result = Success();
	Result->SetBoolField(TEXT("enabled"), bEnable);
	return Encode(Result);
}

/** Make repeated shutdown requests harmless. */
void UMDHarborToolset::Shutdown()
{
	MDHarborMcp::CloseFixture();
	MDHarborMcp::ReleaseCheckRun();
}
