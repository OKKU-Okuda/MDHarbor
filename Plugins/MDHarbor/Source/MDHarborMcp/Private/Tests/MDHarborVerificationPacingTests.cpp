/** @file Exercise the lifetime of the editor tick request for local verification. */
#if WITH_DEV_AUTOMATION_TESTS
#include "Toolset/MDHarborToolset.h"

#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Toolset/MDHarborMcpContext.h"

namespace MDHarborVerificationPacingTestsPrivate
{
	/** Read the structured status and require a diagnostic for rejected requests. */
	static TSharedPtr<FJsonObject> CheckReply(FAutomationTestBase& Test, const FString& Operation,
		const FString& Json, bool bExpectedOk)
	{
		TSharedPtr<FJsonObject> Reply;
		bool bOk = false;
		if (!Test.TestTrue(*(Operation + TEXT(" returns a JSON object with an ok field")),
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Reply) && Reply.IsValid()
			&& Reply->TryGetBoolField(TEXT("ok"), bOk))
			|| !Test.TestEqual(*(Operation + TEXT(" returns the expected status")), bOk, bExpectedOk))
		{
			return nullptr;
		}

		if (!bExpectedOk)
		{
			FString Error;
			Test.TestTrue(*(Operation + TEXT(" explains the rejection")),
				Reply->TryGetStringField(TEXT("error"), Error) && !Error.IsEmpty());
		}
		return Reply;
	}

	/** Verify both status fields on successful pacing requests. */
	static bool CheckPacingReply(FAutomationTestBase& Test, const FString& Operation, const FString& Json, bool bEnabled)
	{
		const TSharedPtr<FJsonObject> Reply = CheckReply(Test, Operation, Json, true);
		bool bActualEnabled = false;
		return Reply.IsValid() && Test.TestTrue(*(Operation + TEXT(" supplies an enabled field")),
			Reply->TryGetBoolField(TEXT("enabled"), bActualEnabled))
			&& Test.TestEqual(*(Operation + TEXT(" reports whether pacing is enabled")), bActualEnabled, bEnabled);
	}

	/** Check validation, ownership, renewal and a two-second inactivity deadline. */
	static void CheckRunOwnership(FAutomationTestBase& Test)
	{
		constexpr double InactivitySeconds = 2.0;
		const TArray<UEditorEngine::FShouldDisableCPUThrottling>& Callbacks = GEditor->ShouldDisableCPUThrottlingDelegates;
		const int32 Baseline = Callbacks.Num();
		FString RunId = FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
		RunId[0] = TEXT('a');
		const FString OtherRunId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		ON_SCOPE_EXIT
		{
			UMDHarborToolset::SetVerificationPacing(RunId, false);
			UMDHarborToolset::SetVerificationPacing(OtherRunId, false);
		};

		const TPair<FString, FString> InvalidIds[] = {
			{TEXT("Empty run ID"), FString()},
			{TEXT("All-zero run ID"), TEXT("00000000000000000000000000000000")},
			{TEXT("Run ID with a non-hex character"), TEXT("12345678123412341234123456789ABG")},
			{TEXT("Run ID with 31 digits"), RunId.LeftChop(1)},
			{TEXT("Run ID with trailing whitespace"), RunId + TEXT(" ")},
			{TEXT("Run ID with hyphens"), FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens)}
		};
		for (const TPair<FString, FString>& InvalidId : InvalidIds)
		{
			const FString Rejected = UMDHarborToolset::SetVerificationPacing(InvalidId.Value, true);
			CheckReply(Test, InvalidId.Key, Rejected, false);
			Test.TestFalse(*(InvalidId.Key + TEXT(" leaves run pacing inactive")),
				MDHarborMcp::IsCheckRunActiveAt(FPlatformTime::Seconds()));
			Test.TestEqual(*(InvalidId.Key + TEXT(" registers no callback")), Callbacks.Num(), Baseline);

			// Also release a test-owned request if a broken validator accepted it.
			UMDHarborToolset::SetVerificationPacing(InvalidId.Value, false);
		}

		const double BeforeStart = FPlatformTime::Seconds();
		const FString Opened = UMDHarborToolset::SetVerificationPacing(RunId, true);
		const double AfterStart = FPlatformTime::Seconds();
		if (!CheckPacingReply(Test, TEXT("Start a run using a lowercase GUID"), Opened, true))
		{
			return;
		}

		// Bracket the request timestamp so the inactivity boundary needs no sleeping.
		const double FirstExpiry = AfterStart + InactivitySeconds;
		Test.TestTrue(TEXT("A run remains active just before two seconds"),
			MDHarborMcp::IsCheckRunActiveAt(BeforeStart + InactivitySeconds - 0.001));
		Test.TestFalse(TEXT("A run has expired after two seconds"), MDHarborMcp::IsCheckRunActiveAt(FirstExpiry));
		Test.TestFalse(TEXT("Starting a run leaves fixture pacing inactive"), MDHarborMcp::IsVerifyingAt(AfterStart));
		if (Test.TestEqual(TEXT("Run pacing registers one callback"), Callbacks.Num(), Baseline + 1))
		{
			const UEditorEngine::FShouldDisableCPUThrottling& Callback = Callbacks.Last();
			Test.TestTrue(TEXT("The run requests responsive ticks without a fixture"), Callback.IsBound() && Callback.Execute());
		}

		const FString Renewed = UMDHarborToolset::SetVerificationPacing(RunId, true);
		const double AfterRenewal = FPlatformTime::Seconds();
		CheckPacingReply(Test, TEXT("Renew the owning run"), Renewed, true);
		Test.TestTrue(TEXT("Renewal extends pacing past the original deadline"), MDHarborMcp::IsCheckRunActiveAt(FirstExpiry));
		Test.TestEqual(TEXT("Renewal reuses the callback"), Callbacks.Num(), Baseline + 1);

		CheckReply(Test, TEXT("Another run attempts to enable pacing"), UMDHarborToolset::SetVerificationPacing(OtherRunId, true), false);
		const TSharedPtr<FJsonObject> ForeignRelease = CheckReply(Test, TEXT("Another run attempts to disable pacing"),
			UMDHarborToolset::SetVerificationPacing(OtherRunId, false), false);
		Test.TestTrue(TEXT("A conflicting owner is never reported as an inactive run"),
			ForeignRelease.IsValid() && !ForeignRelease->HasField(TEXT("inactive")));

		MDHarborMcp::ReclaimExpiredCheckRun(AfterRenewal);
		Test.TestEqual(TEXT("Rejected owners leave the callback count unchanged"), Callbacks.Num(), Baseline + 1);
		Test.TestTrue(TEXT("Rejected owners leave the original run active"), MDHarborMcp::IsCheckRunActiveAt(AfterRenewal));
		Test.TestFalse(TEXT("Rejected owners do not renew the deadline"),
			MDHarborMcp::IsCheckRunActiveAt(AfterRenewal + InactivitySeconds));

		CheckPacingReply(Test, TEXT("Release the owning run"), UMDHarborToolset::SetVerificationPacing(RunId, false), false);
		Test.TestFalse(TEXT("Release immediately ends run pacing"), MDHarborMcp::IsCheckRunActiveAt(AfterRenewal));
		Test.TestEqual(TEXT("Release removes the run callback"), Callbacks.Num(), Baseline);

		// Simulate the gap between expiry and ticker cleanup without delaying the test.
		if (!CheckPacingReply(Test, TEXT("Start a run that will time out"), UMDHarborToolset::SetVerificationPacing(RunId, true), true))
		{
			return;
		}
		MDHarborMcp::ReclaimExpiredCheckRun(FPlatformTime::Seconds() + InactivitySeconds);
		Test.TestEqual(TEXT("Expiry removes the callback before the next fixture"), Callbacks.Num(), Baseline);

		const TSharedPtr<FJsonObject> LateRelease = CheckReply(Test, TEXT("Release an already expired run"),
			UMDHarborToolset::SetVerificationPacing(RunId, false), false);
		bool bInactive = false;
		Test.TestTrue(TEXT("The rejected release explicitly confirms that no run is active"),
			LateRelease.IsValid() && LateRelease->TryGetBoolField(TEXT("inactive"), bInactive) && bInactive);

		CheckPacingReply(Test, TEXT("Start another run after release"), UMDHarborToolset::SetVerificationPacing(OtherRunId, true), true);
		CheckPacingReply(Test, TEXT("Release the next run"), UMDHarborToolset::SetVerificationPacing(OtherRunId, false), false);
		Test.TestEqual(TEXT("The next run removes its callback"), Callbacks.Num(), Baseline);
	}

	/** Exercise both lifetimes together and verify that neither token grants fixture access on its own. */
	static void CheckRunWithFixture(FAutomationTestBase& Test)
	{
		const TArray<UEditorEngine::FShouldDisableCPUThrottling>& Callbacks = GEditor->ShouldDisableCPUThrottlingDelegates;
		const int32 Baseline = Callbacks.Num();
		const FString RunId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		FString Session;
		ON_SCOPE_EXIT
		{
			if (!Session.IsEmpty())
			{
				UMDHarborToolset::EndSession(Session);
			}
			UMDHarborToolset::SetVerificationPacing(RunId, false);
		};

		const FString Started = UMDHarborToolset::SetVerificationPacing(RunId, true);
		const double RunStarted = FPlatformTime::Seconds();
		if (!CheckPacingReply(Test, TEXT("Start pacing before creating a fixture"), Started, true))
		{
			return;
		}

		const TSharedPtr<FJsonObject> Fixture = CheckReply(Test, TEXT("Begin a private paragraph fixture"),
			UMDHarborToolset::BeginSession(TEXT("paragraph"), false), true);
		if (!Fixture || !Test.TestTrue(TEXT("The fixture provides its own session ID"),
			Fixture->TryGetStringField(TEXT("session"), Session) && !Session.IsEmpty()))
		{
			return;
		}

		const int32 BothActive = Callbacks.Num();
		const double RunExpiry = RunStarted + 2.0;
		Test.TestTrue(TEXT("Starting a fixture preserves the run request"), MDHarborMcp::IsCheckRunActiveAt(RunStarted));
		Test.TestFalse(TEXT("Starting a fixture does not renew run pacing"), MDHarborMcp::IsCheckRunActiveAt(RunExpiry));
		CheckReply(Test, TEXT("Inspect using a run ID as the fixture ID"), UMDHarborToolset::Inspect(RunId), false);
		CheckReply(Test, TEXT("Release run pacing using the fixture ID"), UMDHarborToolset::SetVerificationPacing(Session, false), false);

		const TSharedPtr<FJsonObject> Inspected = CheckReply(Test, TEXT("Inspect a fixture independently of run pacing"),
			UMDHarborToolset::Inspect(Session), true);
		if (Inspected)
		{
			FString InspectedSession;
			FString InitialMarkdown;
			FString InspectedMarkdown;
			Test.TestTrue(TEXT("Inspect reports the same fixture ID"),
				Inspected->TryGetStringField(TEXT("session"), InspectedSession) && InspectedSession == Session);
			Test.TestTrue(TEXT("Inspect returns the original Markdown"), Fixture->TryGetStringField(TEXT("markdown"), InitialMarkdown)
				&& Inspected->TryGetStringField(TEXT("markdown"), InspectedMarkdown) && InspectedMarkdown == InitialMarkdown);
		}
		Test.TestFalse(TEXT("Inspect leaves the run deadline unchanged"), MDHarborMcp::IsCheckRunActiveAt(RunExpiry));
		Test.TestEqual(TEXT("Inspect and rejected requests add no duplicate callback"), Callbacks.Num(), BothActive);

		CheckPacingReply(Test, TEXT("Release pacing while the fixture remains open"),
			UMDHarborToolset::SetVerificationPacing(RunId, false), false);
		Test.TestFalse(TEXT("The open fixture cannot keep the run request active"), MDHarborMcp::IsCheckRunActiveAt(RunStarted));
		Test.TestTrue(TEXT("Releasing run pacing preserves fixture pacing"), MDHarborMcp::IsVerifyingAt(FPlatformTime::Seconds()));
		Test.TestEqual(TEXT("Only the fixture callback remains"), Callbacks.Num(), Baseline + 1);

		CheckPacingReply(Test, TEXT("Restart run pacing while the fixture is open"),
			UMDHarborToolset::SetVerificationPacing(RunId, true), true);
		const double RestartedAt = FPlatformTime::Seconds();
		Test.TestEqual(TEXT("Restarting recreates the previous callback count"), Callbacks.Num(), BothActive);
		const TSharedPtr<FJsonObject> Closed = CheckReply(Test, TEXT("End the owned fixture"), UMDHarborToolset::EndSession(Session), true);
		bool bClosed = false;
		if (!Closed || !Test.TestTrue(TEXT("Ending the fixture reports that it closed"),
			Closed->TryGetBoolField(TEXT("closed"), bClosed) && bClosed))
		{
			return;
		}
		const FString ClosedSession = MoveTemp(Session);
		Session.Reset();

		Test.TestTrue(TEXT("Ending the fixture preserves run pacing"), MDHarborMcp::IsCheckRunActiveAt(RestartedAt));
		Test.TestFalse(TEXT("Ending the fixture clears fixture pacing"), MDHarborMcp::IsVerifyingAt(RestartedAt));
		CheckReply(Test, TEXT("Inspect a closed fixture while run pacing is active"), UMDHarborToolset::Inspect(ClosedSession), false);
		Test.TestEqual(TEXT("Only the run callback remains"), Callbacks.Num(), Baseline + 1);

		CheckPacingReply(Test, TEXT("Release pacing after the fixture closes"),
			UMDHarborToolset::SetVerificationPacing(RunId, false), false);
		Test.TestEqual(TEXT("Ending both activities restores the baseline"), Callbacks.Num(), Baseline);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborVerificationPacingTest, "MDHarbor.Mcp.VerificationPacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check activation, inactivity and cleanup without waiting for a real client timeout. */
bool FMDHarborVerificationPacingTest::RunTest(const FString&)
{
	if (!TestNotNull(TEXT("Verification runs in an editor"), GEditor))
	{
		return false;
	}
	const double StartedAt = FPlatformTime::Seconds();
	if (!TestFalse(TEXT("The test needs an unowned verification run"), MDHarborMcp::IsCheckRunActiveAt(StartedAt)))
	{
		return false;
	}

	// A previous client may have disconnected just before this test took the callback count.
	MDHarborMcp::ReclaimExpiredCheckRun(StartedAt);
	const TArray<UEditorEngine::FShouldDisableCPUThrottling>& Callbacks = GEditor->ShouldDisableCPUThrottlingDelegates;
	const int32 Baseline = Callbacks.Num();
	const FString Opened = UMDHarborToolset::BeginSession(TEXT("paragraph"), false);
	TSharedPtr<FJsonObject> Result;
	FString Session;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Opened), Result) || !Result
		|| !Result->TryGetStringField(TEXT("session"), Session) || Session.IsEmpty())
	{
		// An existing workspace might belong to another client. Never close it.
		AddError(TEXT("Could not acquire an isolated verification fixture."));
		return false;
	}
	bool bClosed = false;
	ON_SCOPE_EXIT
	{
		if (!bClosed)
		{
			UMDHarborToolset::EndSession(Session);
		}
	};

	const double Now = FPlatformTime::Seconds();
	TestEqual(TEXT("One session requests responsive ticks"), Callbacks.Num(), Baseline + 1);
	TestTrue(TEXT("New activity is recent"), MDHarborMcp::IsVerifyingAt(Now));
	TestFalse(TEXT("A disconnected client cannot keep the editor busy"), MDHarborMcp::IsVerifyingAt(Now + 3.0));
	UMDHarborToolset::Inspect(Session);
	UMDHarborToolset::EndSession(TEXT("unknown"));
	TestEqual(TEXT("Repeated calls and stale IDs preserve the single request"), Callbacks.Num(), Baseline + 1);
	bClosed = TestTrue(TEXT("The valid session closes"), UMDHarborToolset::EndSession(Session).Contains(TEXT("\"closed\":true")));
	TestEqual(TEXT("Closing removes the callback immediately"), Callbacks.Num(), Baseline);
	TestFalse(TEXT("Closed workspaces never suppress throttling"), MDHarborMcp::IsVerifyingAt(Now));
	UMDHarborToolset::Inspect(Session);
	TestEqual(TEXT("An expired ID cannot restore the callback"), Callbacks.Num(), Baseline);
	if (!bClosed)
	{
		return false;
	}

	MDHarborVerificationPacingTestsPrivate::CheckRunOwnership(*this);
	MDHarborVerificationPacingTestsPrivate::CheckRunWithFixture(*this);
	TestEqual(TEXT("All owned resources are released"), Callbacks.Num(), Baseline);
	return true;
}
#endif
