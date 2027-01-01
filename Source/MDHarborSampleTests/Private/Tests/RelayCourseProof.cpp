/** @file Exercise real player input on the saved course and capture optional viewport shots. */
#include "Tests/RelayCourseProof.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AssetCompilingManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/RelayBeacon.h"
#include "Gameplay/RelayRunner.h"
#include "Gameplay/RelayTuning.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Logging/LogMacros.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Run/RelayGameMode.h"
#include "Scenery/RelayWindmill.h"
#include "UI/RelayHUDWidget.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogMDHarborSampleTests, Log, All);

namespace Skyloom
{
	/** One integration run. All movement, even the retry, goes through player input. */
	class FCourseProof final
	{
	public:
		/** Advance once per standalone world frame, never in a normal PIE or editor world. */
		void Tick(UWorld* World, ELevelTick, float Delta);

	private:
		/** Apply an input transition without moving the desktop pointer or changing focus. */
		void SetKey(FKey Key, bool bDown);
		/** Press for one input frame and queue a release on the next tick. */
		void Tap(FKey Key);
		/** Use a small braking margin to reach the next waypoint without teleporting. */
		bool WalkTo(double X, double Y);
		/** Record completed transitions and restart the step timeout. */
		void Next();
		/** Capture a named still during the standard seven-shot proof. */
		void Capture(const TCHAR* Name, bool bUI = true);
		/** Save a single frame from the standalone game viewport. */
		void RequestFrame(const FString& Name, bool bUI);
		/** Record the first approach and counter at 30 fps from the 60 Hz benchmark. */
		void CaptureCounter(float Elapsed, float Delta);
		/** Stop only the process that opted into this unattended check. */
		void Finish(const TCHAR* Issue = nullptr);
		/** Check the serialized game defaults and one animated level Blueprint. */
		bool Inspect(UWorld& World);
		/** Check that the signal graph drives both the lit and the idle presentation. */
		bool CheckBeacons(UWorld& World, int32 ExpectedLit) const;
		/** Compose a separate overview in this temporary game instance. */
		void Overview(UWorld& World);
		/** Compose a character portrait in the same temporary playthrough. */
		void Portrait(UWorld& World);
		/** Trigger a pulse when approaching a danger or a beacon. */
		void Broadcast(const FRelayRunView& View);

		ARelayPlayerController* Controller = nullptr;
		ARelayRunner* Pawn = nullptr;
		TWeakObjectPtr<ARelayWindmill> Mill;
		FQuat Rotor;
		TSet<FKey> Down;
		TArray<FKey> Taps;
		FString CaptureRoot;
		TArray<FString> Requested;
		FVector Position = FVector::ZeroVector;
		FVector DashStart = FVector::ZeroVector;
		float StepTime = 0.f;
		float RunTime = 0.f;
		int32 Step = 0;
		bool bComplete = false;
		bool bJumped = false;
		bool bDashed = false;
		bool bSawWarning = false;
		bool bCapturing = false;
		bool bCapturedPulse = false;
		bool bClip = false;
		int32 ClipTicks = 0;
		static constexpr int32 ClipFrames = 90;
	};

	/** Match the same bindings used by a player on the keyboard. */
	void FCourseProof::SetKey(FKey Key, bool bDown)
	{
		if (Down.Contains(Key) == bDown)
		{
			return;
		}
		if (bDown)
		{
			Down.Add(Key);
		}
		else
		{
			Down.Remove(Key);
		}
		Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}

	/** Avoid triggering both action edges in one frame. */
	void FCourseProof::Tap(FKey Key)
	{
		SetKey(Key, true);
		Taps.Add(Key);
	}

	/** The bearings correspond to the fixed camera, with X up and Y right. */
	bool FCourseProof::WalkTo(double X, double Y)
	{
		constexpr double Margin = 44.;
		SetKey(EKeys::W, X - Position.X > Margin);
		SetKey(EKeys::S, X - Position.X < -Margin);
		SetKey(EKeys::D, Y - Position.Y > Margin);
		SetKey(EKeys::A, Y - Position.Y < -Margin);
		return FMath::Abs(X - Position.X) <= Margin && FMath::Abs(Y - Position.Y) <= Margin;
	}

	/** Log the route to make regressions diagnosable without a desktop capture. */
	void FCourseProof::Next()
	{
		UE_LOG(LogMDHarborSampleTests, Display, TEXT("Skyloom: passed step %d at %s after %.2fs"), Step, *Position.ToCompactString(), RunTime);
		++Step;
		StepTime = 0.f;
	}

	/** Select named stills only when the caller has not requested a continuous clip. */
	void FCourseProof::Capture(const TCHAR* Name, bool bUI)
	{
		if (bCapturing && !bClip)
		{
			RequestFrame(Name, bUI);
		}
	}

	/** Record three seconds of real game frames including the first warning and pulse. */
	void FCourseProof::CaptureCounter(float Elapsed, float Delta)
	{
		if (!bClip || Elapsed < 3.75f || Requested.Num() >= ClipFrames)
		{
			return;
		}
		if (!FMath::IsNearlyEqual(Delta, 1.f / 60.f, .0001f))
		{
			Finish(TEXT("Use -benchmark -fps=60 with -SkyloomClip."));
			return;
		}
		if (ClipTicks % 2 == 0)
		{
			RequestFrame(FString::Printf(TEXT("Frame%03d"), Requested.Num()), true);
		}
		++ClipTicks;
	}

	/** Keep screenshots in a unique folder for each unattended game process. */
	void FCourseProof::RequestFrame(const FString& Name, bool bUI)
	{
		if (FScreenshotRequest::IsScreenshotRequested())
		{
			Finish(TEXT("Screenshot requests overlapped."));
			return;
		}
		const FString Path = CaptureRoot / (Name + TEXT(".png"));
		Requested.Add(Path);
		FScreenshotRequest::RequestScreenshot(Path, bUI, false, false, FIntRect(), true);
	}

	/** Never request a forced exit, even on failure. */
	void FCourseProof::Finish(const TCHAR* Issue)
	{
		if (bComplete)
		{
			return;
		}
		bComplete = true;
		if (Issue)
		{
			UE_LOG(LogMDHarborSampleTests, Error, TEXT("Skyloom: step %d at %s failed. %s"), Step, *Position.ToCompactString(), Issue);
		}
		else
		{
			UE_LOG(LogMDHarborSampleTests, Display, TEXT("Skyloom: PASS. Ran, jumped, dashed, broadcast, lit all three beacons, finished, retried and dashed sideways from rest. Captures %d."), Requested.Num());
		}
		FPlatformMisc::RequestExitWithStatus(false, Issue ? 8 : 0);
	}

	/** The native fallbacks alone must not be sufficient to pass this test. */
	bool FCourseProof::Inspect(UWorld& World)
	{
		const ARelayGameMode* Rules = World.GetAuthGameMode<ARelayGameMode>();
		const URelayHUDWidget* Hud = Controller->GetRelayHUD();
		if (!Rules || !Rules->DisplayClass || !Hud || !Hud->IsInViewport() || !Hud->IsA(Rules->DisplayClass)
			|| !Rules->PulseSound || !Rules->DashSound || !Rules->BeaconSound || !Rules->GateSound || !Rules->ImpactSound
			|| !Pawn->Tuning || !Pawn->GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint))
		{
			return false;
		}
		int32 Mills = 0;
		for (ARelayWindmill* Candidate : TActorRange<ARelayWindmill>(&World))
		{
			if (!Candidate->Blades->GetStaticMesh() || !Candidate->Tower->GetStaticMesh())
			{
				return false;
			}
			Mill = Candidate;
			Rotor = Candidate->Blades->GetRelativeRotation().Quaternion();
			++Mills;
		}
		const FRelayRunView Initial = Pawn->GetRunView();
		bClip = FParse::Param(FCommandLine::Get(), TEXT("SkyloomClip"));
		bCapturing = bClip || FParse::Param(FCommandLine::Get(), TEXT("SkyloomCapture"));
		if (bCapturing)
		{
			CaptureRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SkyloomProof")
				/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
			if (!IFileManager::Get().MakeDirectory(*CaptureRoot, true))
			{
				return false;
			}
			UE_LOG(LogMDHarborSampleTests, Display, TEXT("Skyloom: shots %s"), *FPaths::GetCleanFilename(CaptureRoot));
			FAssetCompilingManager::Get().FinishAllCompilation();
		}
		return Mills == 2 && Initial.Total == 3 && !Initial.Lit && Initial.bHasTarget && !Initial.bFinished;
	}

	/** Read back the graph-controlled speed after a broadcast and after a reset. */
	bool FCourseProof::CheckBeacons(UWorld& World, int32 ExpectedLit) const
	{
		int32 Total = 0;
		int32 Lit = 0;
		for (const ARelayBeacon* Beacon : TActorRange<ARelayBeacon>(&World))
		{
			const float Expected = Beacon->bLit ? 168.f : 70.f;
			if (!FMath::IsNearlyEqual(Beacon->OrbitSpeed, Expected))
			{
				return false;
			}
			++Total;
			Lit += Beacon->bLit ? 1 : 0;
		}
		return Total == 3 && Lit == ExpectedLit;
	}

	/** Show the entire route from above without changing any saved editor camera. */
	void FCourseProof::Overview(UWorld& World)
	{
		const FVector Origin(-3470., -2680., 4740.);
		const FRotator Rotation = (FVector(271., 0., 45.) - Origin).Rotation();
		ACameraActor* Camera = World.SpawnActor<ACameraActor>(Origin, Rotation);
		if (!Camera)
		{
			Finish(TEXT("Overview camera unavailable."));
			return;
		}
		Camera->GetCameraComponent()->SetFieldOfView(64.f);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Controller->GetRelayHUD()->SetVisibility(ESlateVisibility::Collapsed);
		Controller->SetViewTarget(Camera);
	}

	/** Frame the courier against the route after turning around with the normal movement binding. */
	void FCourseProof::Portrait(UWorld& World)
	{
		// Frame a closer portrait for the project browser when the caller requests a square viewport.
		int32 Width = 0;
		int32 Height = 0;
		Controller->GetViewportSize(Width, Height);
		const bool bThumbnail = Width > 0 && Width == Height;
		const FVector Offset = bThumbnail ? FVector(-322., 71., 88.) : FVector(-345., 120., 118.);
		const FVector Origin = Position + Offset;
		const FRotator Orientation = bThumbnail
			? (FVector(0., 0., 14.) - Offset).Rotation()
			: FRotator(-13.4, -5.5, 0.);
		ACameraActor* Camera = World.SpawnActor<ACameraActor>(Origin, Orientation);
		if (!Camera)
		{
			Finish(TEXT("Portrait camera unavailable."));
			return;
		}
		Camera->GetCameraComponent()->SetFieldOfView(bThumbnail ? 52.f : 65.f);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Controller->SetViewTarget(Camera);
	}

	/** The stun range extends past the player's contact radius. */
	void FCourseProof::Broadcast(const FRelayRunView& View)
	{
		if (View.PulseReady >= 1.f && (View.bNearBeacon || (Position.X > 420. && Position.X < 790.)
			|| Position.X > 1880.))
		{
			Tap(EKeys::E);
		}
	}

	/** Update the actor for the elapsed game time. */
	void FCourseProof::Tick(UWorld* World, ELevelTick, float Delta)
	{
		// Use a closed loop so different frame times do not result in a skipped waypoint.
		if (bComplete || !World || World->WorldType != EWorldType::Game || !World->HasBegunPlay())
		{
			return;
		}
		StepTime += Delta;
		RunTime += Delta;
		Controller = Cast<ARelayPlayerController>(World->GetFirstPlayerController());
		Pawn = Controller ? Cast<ARelayRunner>(Controller->GetPawn()) : nullptr;
		if (!Controller || !Pawn || StepTime > 9.f || RunTime > 50.f)
		{
			Finish(TEXT("Incorrect player, missing pawn or route timeout."));
			return;
		}
		for (const FKey& Key : Taps)
		{
			SetKey(Key, false);
		}
		Taps.Reset();
		Position = Pawn->GetActorLocation();
		const FRelayRunView View = Pawn->GetRunView();
		CaptureCounter(View.Elapsed, Delta);
		if (Step > 1 && Step < 10)
		{
			bJumped |= Position.Z > 165. && Position.X < -500.;
			bDashed |= View.DashReady < 1.f;
			bSawWarning |= View.bThreat;
			Broadcast(View);
			if (View.Lit == 1 && View.PulseAlpha > .21f && View.PulseAlpha < .68f && !bCapturedPulse)
			{
				Capture(TEXT("Broadcast"));
				bCapturedPulse = true;
			}
		}

		switch (Step)
		{
		case 0:
			if (StepTime < .25f)
			{
				break;
			}
			if (!Inspect(*World))
			{
				Finish(TEXT("Missing Blueprint defaults, sound, HUD, windmill, tuning or objectives."));
				return;
			}
			Next();
			break;
		case 1:
			if (StepTime < 1.f)
			{
				break;
			}
			if (!Mill.IsValid() || Rotor.Equals(Mill->Blades->GetRelativeRotation().Quaternion(), .01f))
			{
				Finish(TEXT("The saved windmill event graph did not drive the sails."));
				return;
			}
			Capture(TEXT("Approach"));
			Next();
			break;
		case 2:
			if (StepTime < .25f)
			{
				break;
			}
			WalkTo(0., 0.);
			if (Position.X > -1510.)
			{
				Tap(EKeys::SpaceBar);
				Next();
			}
			break;
		case 3:
			WalkTo(0., 0.);
			if (Position.X > -830.)
			{
				Tap(EKeys::LeftShift);
				Next();
			}
			break;
		case 4:
			if (WalkTo(0., 0.))
			{
				if (!bJumped || !bDashed)
				{
					Finish(TEXT("Jump or dash binding was not observed."));
					return;
				}
				Next();
			}
			break;
		case 5:
			if (WalkTo(0., -1210.) && View.Lit == 1 && View.PulseReady > .88f)
			{
				Capture(TEXT("Grove"));
				Next();
			}
			break;
		case 6:
			if (WalkTo(0., 1200.) && View.Lit == 2)
			{
				Next();
			}
			break;
		case 7:
			if (WalkTo(0., 0.))
			{
				Next();
			}
			break;
		case 8:
			if (WalkTo(1110., 0.) && View.Lit == 3)
			{
				if (!CheckBeacons(*World, 3))
				{
					Finish(TEXT("The beacon graph did not accelerate every active orbit."));
					return;
				}
				Capture(TEXT("Gate"));
				Next();
			}
			break;
		case 9:
			if (!View.bFinished)
			{
				WalkTo(2430., 0.);
				break;
			}
			if (!bSawWarning || View.Counters < 1 || View.Grade.IsNone() || !View.bNewBest || View.BestTime != View.Elapsed)
			{
				Finish(TEXT("The saved course did not exercise the warning, counter and finish grade."));
				return;
			}
			UE_LOG(LogMDHarborSampleTests, Display, TEXT("Skyloom: rank %s, %d counters, best %.2fs."),
				*View.Grade.ToString(), View.Counters, View.BestTime);
			WalkTo(Position.X, Position.Y);
			Next();
			break;
		case 10:
			if (StepTime > .62f)
			{
				Capture(TEXT("Finish"));
				Next();
			}
			break;
		case 11:
			if (StepTime > .35f)
			{
				Tap(EKeys::R);
				Next();
			}
			break;
		case 12:
			if (StepTime < .35f)
			{
				break;
			}
			if (View.bFinished || View.Lit || View.Hearts != View.MaxHearts || Position.X > -1600. || !CheckBeacons(*World, 0)
				|| View.BestTime <= 0.f || View.bNewBest || !View.Grade.IsNone() || View.Counters != 0 || View.bThreat)
			{
				Finish(TEXT("Retry did not restore the spawn, health and objective state."));
				return;
			}
			// Supply both keys before the same input tick. A held axis would mask a one-frame delay.
			DashStart = Position;
			Tap(EKeys::D);
			Tap(EKeys::RightShift);
			Next();
			break;
		case 13:
			if (StepTime < .18f)
			{
				break;
			}
			if (View.DashReady >= 1.f || Position.Y - DashStart.Y < 260. || FMath::Abs(Position.X - DashStart.X) > 25.)
			{
				Finish(TEXT("Pressing D and Right Shift together did not dash right from rest."));
				return;
			}
			if (!bCapturing)
			{
				Finish();
				return;
			}
			// Restore the original pose for the overview and portrait.
			Tap(EKeys::R);
			Next();
			break;
		case 14:
			if (StepTime < .35f)
			{
				break;
			}
			if (FVector::DistSquared2D(Position, DashStart) > FMath::Square(1.) || View.DashReady < 1.f)
			{
				Finish(TEXT("Retry after a lateral dash did not restore the courier."));
				return;
			}
			Overview(*World);
			Next();
			break;
		case 15:
			if (StepTime > .75f)
			{
				Capture(TEXT("Islands"), false);
				Next();
			}
			break;
		case 16:
			if (StepTime <= .32f)
			{
				break;
			}
			SetKey(EKeys::S, true);
			Next();
			break;
		case 17:
			if (StepTime <= .25f)
			{
				break;
			}
			SetKey(EKeys::S, false);
			Next();
			break;
		case 18:
			if (StepTime <= .35f)
			{
				break;
			}
			Portrait(*World);
			Next();
			break;
		case 19:
			if (StepTime > .5f)
			{
				Capture(TEXT("Courier"), false);
				Next();
			}
			break;
		default:
			// The viewport resets this request after saving the image. No extra frames are needed.
			if (FScreenshotRequest::IsScreenshotRequested())
			{
				break;
			}
			if (Requested.Num() != (bClip ? ClipFrames : 7))
			{
				Finish(TEXT("Unexpected number of viewport captures."));
				return;
			}
			for (const FString& Path : Requested)
			{
				if (IFileManager::Get().FileSize(*Path) < 1024)
				{
					Finish(TEXT("A viewport capture is missing."));
					return;
				}
			}
			Finish();
			break;
		}
	}

	/** Do not install delegates for a normal launch, a commandlet or another project. */
	FDelegateHandle InstallCourseProof()
	{
		const TCHAR* Cmd = FCommandLine::Get();
		if (IsRunningCommandlet() || !FApp::IsUnattended() || !FParse::Param(Cmd, TEXT("game"))
			|| !FParse::Param(Cmd, TEXT("SkyloomProof")) || FString(FApp::GetProjectName()) != TEXT("MDHarborSample"))
		{
			return {};
		}
		return FWorldDelegates::OnWorldPostActorTick.AddLambda(
			[Proof = MakeShared<FCourseProof>()](UWorld* World, ELevelTick Tick, float Delta)
			{
				Proof->Tick(World, Tick, Delta);
			});
	}
}
#endif
