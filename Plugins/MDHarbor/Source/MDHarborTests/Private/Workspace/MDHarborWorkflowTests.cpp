/** @file Opt-in editing and revision control proof against a disposable Git fixture. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Integrations/References/MDHarborReference.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborShowcaseCapture.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborWorkflowPrivate
{
	/** Each step has an explicit successor, including the optional picker and rendering paths. */
	enum class EReviewStep : uint8
	{
		PickProperty,
		PickFunction,
		Image,
		FirstBranch,
		SecondBranch,
		Source,
		Save,
		Saved,
		Preview,
		PreviewTarget,
		FollowLink,
		InspectMember,
		SelectAsset,
		Jump,
		BeforeCheck,
		Check
	};

	/** Own only the test window, never an existing editor tab. */
	struct FRun
	{
		TSharedPtr<SWindow> Host;
		TSharedPtr<SMDHarborWindow> Hub;
		FString Output;
		FString Sheet;
		FString Other;
		FString Check;
		FMDHarborCaptureQueue Frames;
		EReviewStep Phase = EReviewStep::Save;
		double Deadline = 0.;
		double PreviewAt = 0.;

		/** Release the offscreen windows even after a failed edit or a provider timeout. */
		~FRun()
		{
			if (Host && FSlateApplication::IsInitialized())
			{
				FSlateApplication& Slate = FSlateApplication::Get();
				Slate.DismissAllMenus();
				Hub->Shutdown();
				Host->SetContent(SNullWidget::NullWidget);
				Slate.DestroyWindowImmediately(Host.ToSharedRef());
			}
		}

		/** Paint measured widgets after layout has settled, then capture just the requested window. */
		bool Capture(const FString& Label, TSharedPtr<SWindow> Target = nullptr)
		{
			using MDHarborRenderTests::Draw;
			const TSharedRef<SWindow> Window = (Target ? Target : Host).ToSharedRef();
			return Draw(Window, {}, {}) && Draw(Window, Output, Label, &Frames);
		}
	};

	/** Resume the test from the normal editor tick so asynchronous provider callbacks can run. */
	class FWait final : public IAutomationLatentCommand
	{
	public:
		/** Keep the fixture and its completion condition alive across editor frames. */
		explicit FWait(TFunction<bool()> InStep) : Step(MoveTemp(InStep)) {}

		/** Advance the command and return whether the final condition has been observed. */
		virtual bool Update() override { return Step(); }
	private:
		TFunction<bool()> Step;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWorkflowTest, "MDHarbor.Slate.ReviewWorkflow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Edit a bilingual example, verify the saved Markdown and detect a tracked incoming change. */
bool FMDHarborWorkflowTest::RunTest(const FString&)
{
	using namespace MDHarborWorkflowPrivate;
	FString Token;
	if (!FParse::Value(FCommandLine::Get(), TEXT("MDHarborWorkflow="), Token))
	{
		AddInfo(TEXT("Use a disposable, locally tracked fixture to enable the editing and Git proof."));
		return true;
	}

	FGuid Guid;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("unattended"))
		|| !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering"))
		|| !FGuid::ParseExact(Token, EGuidFormats::Digits, Guid))
	{
		AddError(TEXT("Expected an unattended offscreen fixture ID."));
		return false;
	}

	const FString Name = Guid.ToString(EGuidFormats::Digits);
	const FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	const FString Input = Project / TEXT("MDHarborTests") / Name;
	const TSharedRef<FRun> Run = MakeShared<FRun>();
	Run->Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MDHarborWorkflow") / Name);
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	FString Marker;
	IFileManager& Files = IFileManager::Get();
	if (!FFileHelper::LoadFileToString(Marker, *(Input / TEXT(".fixture"))) || Marker != Name
		|| !Files.DirectoryExists(*(Project / TEXT(".git"))) || Files.DirectoryExists(*(Input / TEXT(".mdharbor_drafts")))
		|| Files.DirectoryExists(*Run->Output) || !Files.MakeDirectory(*Run->Output, true))
	{
		AddError(TEXT("Expected a fresh, explicitly prepared fixture inside a separate checkout."));
		return false;
	}
	if (!TestTrue(TEXT("The active source control provider is Git"), Provider.GetName() == TEXT("Git")))
	{
		return false;
	}
	if (!Provider.IsAvailable())
	{
		Provider.Init();
	}
	FString Root = Provider.GetStatus().FindRef(ISourceControlProvider::EStatus::Repository);
	FString Folder = Project;
	FPaths::NormalizeDirectoryName(Folder);
	FPaths::NormalizeDirectoryName(Root);
	if (!TestTrue(TEXT("The Git provider is connected"), Provider.IsAvailable())
		|| !TestTrue(TEXT("The provider root matches the disposable checkout"), FPaths::IsSamePath(Folder, Root)))
	{
		return false;
	}

	const bool bJa = FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("ja");
	Run->Sheet = bJa ? TEXT("trial-ja") : TEXT("trial-en");
	Run->Other = bJa ? TEXT("trial-en") : TEXT("trial-ja");
	Run->Check = bJa ? TEXT("check-ja") : TEXT("check-en");
	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Input);
	const TSharedRef<SMDHarborWindow> Hub = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false).MonitorRevisions(true);
	Run->Hub = Hub;
	Run->Host = SNew(SWindow).ClientSize(FVector2f(1520.f, 876.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(54.f, 36.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[Hub];
	Slate.AddWindow(Run->Host.ToSharedRef());
	if (!TestTrue(TEXT("The current editor language opens first"), Hub->OpenPublishedPage(TEXT("Review"), {})
		&& Hub->CurrentSheetId == Run->Sheet && Run->Capture(TEXT("Read"))))
	{
		return false;
	}
	Hub->EnterEditMode();
	if (!TestTrue(TEXT("Visual editor"), Hub->SheetEditor && Hub->bIsEditing && Run->Capture(TEXT("Edit"))))
	{
		return false;
	}

	const TSharedPtr<SMDHarborMarkdownEditor> Blocks = Hub->SheetEditor->Blocks;
	const FString Phrase = bJa ? TEXT("パルスを1回撃つ。") : TEXT(" Fire one pulse.");
	const FString Highlight = bJa ? TEXT("パルス") : TEXT("one pulse");
	const TSharedPtr<SMDHarborTextBox> Field = Blocks ? Blocks->ProseBox({1, INDEX_NONE, 0}) : nullptr;
	if (!Field)
	{
		AddError(TEXT("The second block must be an editable paragraph."));
		return false;
	}
	const int32 End = Field->GetText().ToString().Len();
	if (!Blocks->SelectProse({1, INDEX_NONE, End}, {1, INDEX_NONE, End}))
	{
		AddError(TEXT("Could not focus the trial instructions."));
		return false;
	}
	for (int32 Index = 0; Index < Phrase.Len(); ++Index)
	{
		Field->InsertTextAtCursor(Phrase.Mid(Index, 1));
		if (!Run->Capture(FString::Printf(TEXT("Type%02d"), Index + 1)))
		{
			return false;
		}
	}
	const int32 Start = End + Phrase.Find(Highlight);
	if (!TestTrue(TEXT("Typed text reaches the document"), Field->GetText().ToString().EndsWith(Phrase)
		&& Blocks->SelectProse({1, INDEX_NONE, Start}, {1, INDEX_NONE, Start + Highlight.Len()})
		&& Run->Capture(TEXT("Select"))))
	{
		return false;
	}
	Blocks->ToggleInlineStyle(TEXT("**"));
	const FString Emphasis = TEXT("**") + Highlight + TEXT("**");
	if (!TestTrue(TEXT("Visual emphasis round-trips"), Run->Capture(TEXT("Bold"))
		&& Hub->SheetEditor->GetMarkdownText().Contains(Emphasis)))
	{
		return false;
	}

	Blocks->SetTableRange({2, {1, 1}, {1, 1}});
	if (!TestTrue(TEXT("Edit one table value"), Blocks->HasTableRange() && Run->Capture(TEXT("Range"))
		&& Blocks->PasteTableRange(TEXT("550 cm")) && Run->Capture(TEXT("Value"))))
	{
		return false;
	}
	Hub->SheetEditor->Switch(SMDHarborWorkspace::EMode::Split);
	if (!TestTrue(TEXT("Source and preview"), Run->Capture(TEXT("Split"))))
	{
		return false;
	}
	Hub->SheetEditor->Switch(SMDHarborWorkspace::EMode::Blocks);
	TSharedPtr<FMDHarborShowcaseCapture> Showcase;
	if (FParse::Param(FCommandLine::Get(), TEXT("MDHarborShowcase")))
	{
		Showcase = MakeShared<FMDHarborShowcaseCapture>(Hub, Service,
			[Run](const FString& Label, TSharedPtr<SWindow> Window) { return Run->Capture(Label, Window); }, bJa);
		if (!TestTrue(TEXT("Select the tuning label and open the Unreal reference picker"), Showcase->Edit()))
		{
			return false;
		}
	}
	// The reference picker and the renderer both need Slate ticks. Never pump a nested event loop.
	Run->Phase = Showcase ? EReviewStep::PickProperty : EReviewStep::Save;
	Run->Deadline = FPlatformTime::Seconds() + (Showcase ? 60. : 25.);
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWait>([this, Run, Hub, Service, Showcase, Emphasis, bJa]()
	{
		if (FPlatformTime::Seconds() > Run->Deadline)
		{
			AddError(FString::Printf(TEXT("The workflow timed out in phase %d."), static_cast<int32>(Run->Phase)));
			return true;
		}
		if (Run->Phase == EReviewStep::PickProperty || Run->Phase == EReviewStep::PickFunction)
		{
			if (!Showcase->MemberPickerReady())
			{
				return false;
			}
			const bool bFunction = Run->Phase == EReviewStep::PickFunction;
			if (!TestTrue(bFunction ? TEXT("Insert a Blueprint function, heading and image")
				: TEXT("Insert a property card, switch to inline and select a function label"), Showcase->PickMember(bFunction)))
			{
				return true;
			}
			Run->Phase = bFunction ? EReviewStep::Image : EReviewStep::PickFunction;
			return false;
		}
		if (Run->Phase == EReviewStep::Image)
		{
			if (!Showcase->ImageReady())
			{
				return false;
			}
			if (!TestTrue(TEXT("Resize the decoded image and enter the flowchart"), Showcase->EditDiagram()))
			{
				return true;
			}
			Run->Phase = EReviewStep::FirstBranch;
			return false;
		}
		if (Run->Phase == EReviewStep::FirstBranch || Run->Phase == EReviewStep::SecondBranch)
		{
			if (!Showcase->Ready())
			{
				return false;
			}
			if (!TestTrue(TEXT("Extend the displayed decision with another outcome"), Showcase->ExtendDiagram(Run->Phase == EReviewStep::FirstBranch ? 2 : 3)))
			{
				return true;
			}
			Run->Phase = Run->Phase == EReviewStep::FirstBranch ? EReviewStep::SecondBranch : EReviewStep::Source;
			return false;
		}
		if (Run->Phase == EReviewStep::Source)
		{
			if (!Showcase->Ready())
			{
				return false;
			}
			if (!TestTrue(TEXT("An edit to the source heading appears in the visual document"),
				Run->Capture(TEXT("FlowReady")) && Showcase->Source()))
			{
				return true;
			}
			Run->Phase = EReviewStep::Save;
			return false;
		}
		if (Run->Phase == EReviewStep::Save)
		{
			if (Showcase)
			{
				if (!Showcase->Ready())
				{
					return false;
				}
				if (!TestTrue(TEXT("Visual mode restores the diagram"), Run->Capture(TEXT("VisualAgain"))))
				{
					return true;
				}
			}
			Hub->SaveCurrentSpec();
			if (!TestTrue(TEXT("Save changes on the fixture sheet"), !Hub->bIsEditing
				&& Hub->SavedSheetMarkdown.Contains(Emphasis) && Hub->SavedSheetMarkdown.Contains(TEXT("550 cm"))
				&& Run->Capture(TEXT("Save"))))
			{
				return true;
			}
			Run->Phase = EReviewStep::Saved;
			return false;
		}
		if (Run->Phase == EReviewStep::Saved)
		{
			if (Showcase)
			{
				if (!Showcase->Ready())
				{
					return false;
				}
				if (!TestTrue(TEXT("Saved reading view contains the edited diagram and image"),
					Hub->SavedSheetMarkdown.Contains(TEXT("flowchart LR")) && Hub->SavedSheetMarkdown.Contains(TEXT(".png"))
					&& Hub->SavedSheetMarkdown.Contains(TEXT(" · 550 cm"))
					&& Hub->SavedSheetMarkdown.Contains(bJa ? TEXT("ダッシュ回復") : TEXT("Dash recovery"))
					&& Run->Capture(TEXT("SavedView"))))
				{
					return true;
				}
			}
			const FMDHarborSheet* Trial = Hub->FindSheetById(Run->Sheet);
			if (!TestTrue(TEXT("Saved file has a provider state"), Trial && ISourceControlModule::Get().GetProvider().GetState(
				Service->GetRevisionSheetPath(TEXT("Review"), *Trial), EStateCacheUsage::ForceUpdate).IsValid()))
			{
				return true;
			}
			const TSharedPtr<SButton> Alternate = MDHarborTestControls::FindButton(Hub,
				bJa ? TEXT("MDHarbor.Language.English") : TEXT("MDHarbor.Language.Japanese"));
			if (!TestTrue(TEXT("Translation control"), Alternate.IsValid()))
			{
				return true;
			}
			Alternate->SimulateClick();
			if (!TestTrue(TEXT("Independent translations"), Hub->CurrentSheetId == Run->Other
				&& !Hub->SavedSheetMarkdown.Contains(Emphasis) && Run->Capture(TEXT("Other"))))
			{
				return true;
			}
			if (!Hub->OpenPublishedPage(TEXT("Review"), Run->Sheet))
			{
				return true;
			}
			Hub->OpenQuickPreview();
			Run->Phase = EReviewStep::Preview;
			return false;
		}
		if (Run->Phase == EReviewStep::Preview || Run->Phase == EReviewStep::PreviewTarget)
		{
			const TSharedPtr<SMDHarborQuickPreview> Preview = Hub->QuickPreviews.IsEmpty() ? nullptr : Hub->QuickPreviews[0].Pin();
			if (!Preview || Preview->Sheet != Run->Sheet)
			{
				return false;
			}
			const TSharedPtr<SWindow> Popup = FSlateApplication::Get().FindWidgetWindow(Preview.ToSharedRef());
			const FString Target = TEXT("mdharbor-sheet:Review/") + Run->Check;
			if (Run->Phase == EReviewStep::Preview)
			{
				if (Showcase && !Showcase->Ready(Preview))
				{
					return false;
				}
				if (!TestTrue(TEXT("Capture independent quick preview"), Popup && Run->Capture(TEXT("Preview"), Popup)))
				{
					return true;
				}
				if (Showcase)
				{
					TArray<FString> Lines;
					Preview->Reader->GetMarkdownText().ParseIntoArrayLines(Lines, false);
					const int32 Line = Lines.IndexOfByPredicate([&Target](const FString& Text) { return Text.Contains(Target); });
					if (!TestTrue(TEXT("The playtest link is in the saved preview"), Line != INDEX_NONE))
					{
						return true;
					}
					Preview->Reader->JumpToSourceLine(Line + 1, {});
					Run->Phase = EReviewStep::PreviewTarget;
					Run->PreviewAt = FPlatformTime::Seconds() + .35;
					return false;
				}
			}
			else
			{
				if (FPlatformTime::Seconds() < Run->PreviewAt)
				{
					return false;
				}
				if (!TestTrue(TEXT("Show the playtest link before following it"), Popup && Run->Capture(TEXT("PreviewTarget"), Popup)))
				{
					return true;
				}
			}
			Preview->OpenTarget(Target);
			Run->Phase = EReviewStep::FollowLink;
			return false;
		}
		if (Run->Phase == EReviewStep::FollowLink)
		{
			const TSharedPtr<SMDHarborQuickPreview> Preview = Hub->QuickPreviews.IsEmpty() ? nullptr : Hub->QuickPreviews[0].Pin();
			if (!Preview || Preview->Sheet != Run->Check)
			{
				return false;
			}
			const TSharedPtr<SWindow> Popup = FSlateApplication::Get().FindWidgetWindow(Preview.ToSharedRef());
			if (!TestTrue(TEXT("A preview link leaves the editor on the original page"),
				Popup && Hub->CurrentSheetId == Run->Sheet && Run->Capture(TEXT("PreviewLink"), Popup)))
			{
				return true;
			}
			Hub->CloseQuickPreviews();
			Hub->SetPanel(SMDHarborWindow::EPanel::References);
			if (!TestTrue(TEXT("Show the actual reference list"), Run->Capture(TEXT("References"))))
			{
				return true;
			}
			FString Link;
			if (FFileHelper::LoadFileToString(Link, *(Service->GetRootDir() / TEXT(".target"))))
			{
				const TOptional<FMDHarborReference> Member = FMDHarborReference::Parse(Link);
				if (!TestTrue(TEXT("The fixture refers to a valid member"), Member.IsSet()
					&& Hub->SavedSheetMarkdown.Contains(Link)))
				{
					return true;
				}
				Hub->ShowReferenceDetails(*Member);
			}
			Run->Phase = EReviewStep::InspectMember;
			return false;
		}
		if (Run->Phase == EReviewStep::InspectMember)
		{
			if (!TestTrue(TEXT("Inspect a reflected member"), Run->Capture(TEXT("Member"))))
			{
				return true;
			}
			FSlateApplication::Get().DismissAllMenus();
			if (!TestTrue(TEXT("Open a different tracked page"), Hub->OpenPublishedPage(TEXT("Review"), Showcase ? Run->Other : Run->Check)))
			{
				return true;
			}
			Hub->SetPanel(SMDHarborWindow::EPanel::References);
			if (Showcase)
			{
				if (!TestTrue(TEXT("Select the public tuning asset"), Showcase->ShowAsset()))
				{
					return true;
				}
				Run->Phase = EReviewStep::SelectAsset;
				return false;
			}
			Run->Phase = EReviewStep::BeforeCheck;
			return false;
		}
		if (Run->Phase == EReviewStep::SelectAsset)
		{
			if (!Showcase->SelectionReady())
			{
				return false;
			}
			FString Target;
			if (!TestTrue(TEXT("Open the specification from the selected asset"),
				FFileHelper::LoadFileToString(Target, *(Service->GetRootDir() / TEXT(".target")))
				&& Showcase->JumpToDocument(Run->Sheet, Target)))
			{
				return true;
			}
			Run->Phase = EReviewStep::Jump;
			return false;
		}
		if (Run->Phase == EReviewStep::Jump)
		{
			if (!Showcase->Ready())
			{
				return false;
			}
			if (!Showcase->AssetVisible())
			{
				if (FPlatformTime::Seconds() > Run->Deadline - 5.)
				{
					Run->Capture(TEXT("AssetTimeout"));
					AddError(TEXT("The requested asset reference was outside the visible area after layout."));
					return true;
				}
				return false;
			}
			if (!TestTrue(TEXT("Return from the related document to the revision check"),
				Run->Capture(TEXT("AssetPage")) && Showcase->HoverReferences()
				&& Hub->OpenPublishedPage(TEXT("Review"), Run->Check)))
			{
				return true;
			}
			Hub->SetPanel(SMDHarborWindow::EPanel::References);
			Run->Phase = EReviewStep::BeforeCheck;
			return false;
		}
		if (Run->Phase == EReviewStep::BeforeCheck)
		{
			Hub->RefreshRevisionStateTimer(0., 0.f);
			if (!TestTrue(TEXT("Opening a sheet queues a check without a command"),
				(Hub->bCheckQueued || Hub->SheetSync || Hub->bCheckTimerRegistered
					|| Hub->GetSheetRevisionStateForTab(Run->Check).bComparedToUpstream)
				&& Run->Capture(TEXT("GitBefore"))))
			{
				return true;
			}
			Run->Phase = EReviewStep::Check;
			return false;
		}
		if (Hub->bCheckQueued || Hub->SheetSync || Hub->bRevisionRefreshTimerRegistered)
		{
			return false;
		}
		Hub->RefreshRevisionStateTimer(0., 0.f);
		const FMDHarborRevisionState* State = Hub->SheetRevisionStates.Find(Run->Check);
		TestTrue(TEXT("Show actual results of the Git comparison"), Run->Capture(TEXT("GitAfter")));
		TestTrue(TEXT("All review captures reached disk"), Run->Frames.Finish());
		TestTrue(TEXT("Saved edit is a local change"), Hub->CurrentRevisionState.bHasLocalChanges);
		TestTrue(TEXT("The active sheet is tracked"), State && State->bIsSourceControlled);
		TestTrue(TEXT("The active sheet was compared with its upstream"), State && State->bComparedToUpstream);
		TestTrue(TEXT("Only one tracked file has an incoming change"),
			State && State->bHasRemoteChanges && Hub->CurrentRevisionState.RemoteChangedFiles.Num() == 1);
		return true;
	}));
	return true;
}

#endif
