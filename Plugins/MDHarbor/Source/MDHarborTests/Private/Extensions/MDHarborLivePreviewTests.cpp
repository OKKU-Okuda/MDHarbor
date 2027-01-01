/** @file Exercise the public live fence API through a real Markdown editor with no browser or project resources. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborCodePreview.h"
#include "Extensions/MDHarborExtensions.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborLivePreviewTestsPrivate
{
	/** Keep the last factory arguments and a weak view so an ownership leak remains observable. */
	struct FProbe
	{
		FMDHarborFenceContext Context;
		TWeakPtr<SMDHarborFencePreview> View;
		FString LastSource;
		int32 Created = 0;
		int32 Updates = 0;
		FDelegateHandle ReentrantRemoval;
		int32 RejectedMutations = 0;
	};

	/** A deterministic text-only renderer that receives updates through the same host as external modules. */
	class STestFence final : public SMDHarborFencePreview
	{
	public:
		SLATE_BEGIN_ARGS(STestFence) {}
		SLATE_END_ARGS()

		/** Record the original value separately from subsequent SetSource notifications. */
		void Construct(const FArguments&, const TSharedRef<FProbe>& InProbe, const FMDHarborFenceContext& Context)
		{
			Probe = InProbe;
			Probe->Context = Context;
			Probe->LastSource = Context.Source;
			++Probe->Created;
			Status = {EMDHarborPreviewState::Ready, 1, 1, Context.bDark, FText::GetEmpty()};
			ChildSlot[SAssignNew(Label, STextBlock).Text(FText::FromString(Context.Source))];
		}

		/** Receive the new source value without writing back to the editor during this callback. */
		virtual void SetSource(const FText& Value) override
		{
			// Count each host notification, including any accidental duplicate.
			Probe->LastSource = Value.ToString();
			++Probe->Updates;
			Label->SetText(Value);
			Status.Rendered = ++Status.Requested;
		}

		/** Return read-only preview state for diagnostics. */
		virtual FMDHarborPreviewStatus Inspect() const override
		{
			// Try to remove an active provider in the middle of a diagnostics snapshot.
			if (Probe->ReentrantRemoval.IsValid() && !FMDHarborExtensions::Unregister(Probe->ReentrantRemoval))
			{
				++Probe->RejectedMutations;
			}
			return Status;
		}

		/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
		virtual bool Request(EMDHarborPreviewAction Action) override
		{
			// A tool action must not be able to detach its own widget while executing.
			if (Probe->ReentrantRemoval.IsValid() && !FMDHarborExtensions::SetEnabled(TEXT("Tests.LiveFence"), false, false))
			{
				++Probe->RejectedMutations;
			}
			if (Action == EMDHarborPreviewAction::ToggleTheme)
			{
				Status.bDark = !Status.bDark;
			}
			Status.Rendered = ++Status.Requested;
			return true;
		}

	private:
		TSharedPtr<FProbe> Probe;
		TSharedPtr<STextBlock> Label;
		FMDHarborPreviewStatus Status;
	};

	/** The alias and primary name intentionally differ in case from the test fences. */
	static FMDHarborExtension Provider(const TSharedRef<FProbe>& Probe)
	{
		FMDHarborExtension Extension;
		Extension.Id = TEXT("Tests.LiveFence");
		FMDHarborFenceRenderer& Renderer = Extension.Renderers.AddDefaulted_GetRef();
		Renderer.Language = TEXT("MDH-Live-Test");
		Renderer.Aliases = {TEXT("Mdh-Alternate"), TEXT("mdh-other")};
		Renderer.CreateLivePreview = [Probe](const FMDHarborFenceContext& Context) -> TSharedPtr<SMDHarborFencePreview>
		{
			const TSharedRef<STestFence> View = SNew(STestFence, Probe, Context);
			Probe->View = View;
			return View;
		};
		return Extension;
	}

	/** Release an unexpected registration immediately so later tests remain independent. */
	static bool IsRejected(FMDHarborExtension Candidate)
	{
		FText Reason;
		const FDelegateHandle Handle = FMDHarborExtensions::Register(MoveTemp(Candidate), &Reason);
		if (Handle.IsValid())
		{
			FMDHarborExtensions::Unregister(Handle);
		}
		return !Handle.IsValid() && !Reason.IsEmpty();
	}

	/** Confirm the fallback paints its own text and surface even inside an independently themed code editor. */
	static bool HasReadableFallback(const TSharedRef<SWidget>& Host, const TCHAR* Expected)
	{
		FChildren* Children = Host->GetChildren();
		if (!Children || Children->Num() != 1 || Children->GetChildAt(0)->GetType() != TEXT("SBorder"))
		{
			return false;
		}
		const TSharedRef<SBorder> Frame = StaticCastSharedRef<SBorder>(Children->GetChildAt(0));
		Children = Frame->GetChildren();
		if (!Children || Children->Num() != 1 || Children->GetChildAt(0)->GetType() != TEXT("STextBlock"))
		{
			return false;
		}
		const TSharedRef<STextBlock> Label = StaticCastSharedRef<STextBlock>(Children->GetChildAt(0));
		Label->UpdateAllAttributes();
		const FWidgetStyle Context;
		return Label->GetText().ToString() == Expected
			&& Frame->GetBorderBackgroundColor().GetColor(Context) == MDHarborStyle::Tools
			&& Label->GetColorAndOpacity().GetColor(Context) == MDHarborStyle::Text;
	}

	/** Inspect only public host metadata. Do not retain the extension widget during unload. */
	static TSharedPtr<SWidget> PreviewHost(const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetMetaData<FMDHarborPreviewMetadata>())
		{
			return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (TSharedPtr<SWidget> Host = PreviewHost(Children->GetChildAt(Index)))
			{
				return Host;
			}
		}
		return {};
	}
}

/** A name is owned by one renderer for exactly the lifetime of its registration. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLivePreviewRegistrationTest, "MDHarbor.Extensions.LivePreviewRegistration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reject ambiguous factories and collisions before exposing a partially valid alias set. */
bool FMDHarborLivePreviewRegistrationTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborLivePreviewTestsPrivate;
	const TSharedRef<FProbe> Probe = MakeShared<FProbe>();
	FMDHarborExtension Candidate = Provider(Probe);
	FMDHarborFenceRenderer& Renderer = Candidate.Renderers[0];
	Renderer.Aliases.Add(TEXT("MDH-ALTERNATE"));
	TestTrue(TEXT("Alias uniqueness ignores case"), IsRejected(Candidate));
	Renderer.Aliases.Last() = TEXT("mdh-live-test");
	TestTrue(TEXT("An alias cannot repeat the primary language"), IsRejected(Candidate));
	Renderer.Aliases.Last() = TEXT("bad alias");
	TestTrue(TEXT("An alias cannot contain whitespace"), IsRejected(Candidate));
	Renderer.Aliases.Pop();
	Renderer.CreatePreview = [](const TAttribute<FString>&) -> TSharedPtr<SWidget> { return {}; };
	TestTrue(TEXT("A renderer must select one factory"), IsRejected(Candidate));

	const FDelegateHandle Handle = FMDHarborExtensions::Register(Provider(Probe));
	if (!TestTrue(TEXT("Rejected candidates left all names available"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { FMDHarborExtensions::Unregister(Handle); };
	FMDHarborExtension Other = Provider(Probe);
	Other.Id = TEXT("Tests.OtherLiveFence");
	FMDHarborFenceRenderer& Another = Other.Renderers[0];
	Another.Language = TEXT("MDH-OTHER");
	Another.Aliases.Reset();
	TestTrue(TEXT("A registered alias blocks another primary name"), IsRejected(Other));
	Another.Language = TEXT("mdh-second");
	Another.Aliases = {TEXT("mdh-live-test")};
	TestTrue(TEXT("A second alias cannot shadow a primary name"), IsRejected(Other));
	Another.Aliases = {TEXT("mdh-alternate")};
	TestTrue(TEXT("Aliases are unique across registrations"), IsRejected(Other));
	Another.Aliases = {TEXT("mdh-second-alias")};
	const FDelegateHandle Corrected = FMDHarborExtensions::Register(MoveTemp(Other));
	TestTrue(TEXT("A corrected provider can reuse its previously rejected name"), Corrected.IsValid());
	if (Corrected.IsValid())
	{
		FMDHarborExtensions::Unregister(Corrected);
	}
	TestEqual(TEXT("Registration alone never creates a view"), Probe->Created, 0);
	return true;
}

/** Exercise source, callbacks, host metadata and fallback behavior across a module reload. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLivePreviewTest, "MDHarbor.Extensions.LivePreviewLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep readers, editors and captured actions alive across unregister to detect stale extension references. */
bool FMDHarborLivePreviewTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborLivePreviewTestsPrivate;
	const TSharedRef<FProbe> Probe = MakeShared<FProbe>();
	FDelegateHandle Handle = FMDHarborExtensions::Register(Provider(Probe));
	if (!TestTrue(TEXT("Register the live renderer"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (Handle.IsValid())
		{
			FMDHarborExtensions::Unregister(Handle);
		}
	};

	const TSharedRef<SMDHarborMarkdownEditor> Reader = SNew(SMDHarborMarkdownEditor);
	const FString Original = TEXT("~~~mdh-live-test\nread only\n~~~");
	Reader->SetMarkdownText(Original, true);
	const TWeakPtr<SMDHarborFencePreview> Reading = Probe->View;
	const TSharedPtr<SWidget> ReadHost = PreviewHost(Reader);
	if (!TestTrue(TEXT("A reader receives the initial source without editing actions"),
		ReadHost && Reading.IsValid() && Probe->Context.Language == TEXT("mdh-live-test")
		&& Probe->Context.Source == TEXT("read only") && !Probe->Context.OnGoToLine.IsBound()
		&& !Probe->Context.OnInsertSample.IsBound()))
	{
		return false;
	}

	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Writer = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
	const FString Prefix = TEXT("~~~MDH-ALTERNATE:plan.txt\n");
	const FString Initial = TEXT("Line A\nLine B");
	// Restore a caret in the fence to activate its actual source field without a native window or mouse.
	Writer->SetMarkdownText(Prefix + Initial + TEXT("\n~~~"), false, Prefix.Len());
	const TWeakPtr<SMDHarborFencePreview> Editing = Probe->View;
	const TSharedPtr<SWidget> WriteHost = PreviewHost(Writer);
	const TSharedPtr<SMDHarborTextBox> Field = Writer->ProseBox({0, INDEX_NONE});
	const FMDHarborFenceContext Actions = Probe->Context;
	if (!TestTrue(TEXT("An editable alias supplies its actual language and both editor actions"),
		Field && WriteHost && Editing.IsValid() && Editing.Pin() != Reading.Pin()
		&& Actions.Language.Equals(TEXT("mdh-alternate"), ESearchCase::CaseSensitive)
		&& Actions.Source == Initial && Actions.OnInsertSample.IsBound() && Actions.OnGoToLine.IsBound()))
	{
		return false;
	}
	const TSharedPtr<FMDHarborPreviewMetadata> Metadata = WriteHost->GetMetaData<FMDHarborPreviewMetadata>();
	FMDHarborPreviewStatus OriginalState, UpdatedState;
	Probe->ReentrantRemoval = Handle;
	if (!TestTrue(TEXT("The diagnostic host identifies the current renderer"), Metadata && Metadata->Inspect(OriginalState)))
	{
		return false;
	}
	TestTrue(TEXT("Refresh and theme changes are presentation-only"),
		Metadata->Request(EMDHarborPreviewAction::ToggleTheme) && Metadata->Request(EMDHarborPreviewAction::Refresh)
		&& Metadata->Inspect(UpdatedState) && UpdatedState.bDark != OriginalState.bDark
		&& UpdatedState.Rendered == OriginalState.Rendered + 2 && Changes == 0 && Probe->Updates == 0);
	TestEqual(TEXT("Inspection and both actions reject reentrant removal or disablement"), Probe->RejectedMutations, 4);
	Probe->ReentrantRemoval.Reset();

	const FString Literal = TEXT("First &amp; <tag>\n\tSecond 日本語");
	Field->SetText(FText::FromString(Literal));
	Field->SetText(FText::FromString(Literal));
	const FString Edited = Prefix + Literal + TEXT("\n~~~");
	TestTrue(TEXT("The same view receives exactly one literal edit"), Editing.IsValid() && Probe->View.Pin() == Editing.Pin()
		&& Probe->LastSource.Equals(Literal, ESearchCase::CaseSensitive) && Probe->Updates == 1
		&& Writer->GetMarkdownText().Equals(Edited, ESearchCase::CaseSensitive));
	Actions.OnGoToLine.ExecuteIfBound(2);
	const int32 BeforeSample = Changes;
	Actions.OnInsertSample.ExecuteIfBound(FText::FromString(TEXT("unwanted")));
	TestTrue(TEXT("Navigation moves the caret and a sample cannot replace existing source"),
		Writer->ActiveCodeCursorLineIndex == 1 && Changes == BeforeSample && Writer->GetMarkdownText() == Edited);

	const TSharedRef<SMDHarborMarkdownEditor> Empty = SNew(SMDHarborMarkdownEditor);
	const FString Blank = TEXT("~~~mdh-other\n\n~~~");
	Empty->SetMarkdownText(Blank, false, 0);
	const TDelegate<void(const FText&)> Insert = Probe->Context.OnInsertSample;
	Insert.ExecuteIfBound(FText::FromString(TEXT("sample")));
	TestEqual(TEXT("The second alias inserts through the real editor"), Empty->GetMarkdownText(), FString(TEXT("~~~mdh-other\nsample\n~~~")));
	Empty->SetMarkdownText(Blank, false, 0);
	const TDelegate<void(const FText&)> Delayed = Probe->Context.OnInsertSample;
	TestTrue(TEXT("The new empty fence exposes its sample callback"), Delayed.IsBound());
	Insert.ExecuteIfBound(FText::FromString(TEXT("expired")));
	TestEqual(TEXT("A rebuilt fence rejects an earlier action"), Empty->GetMarkdownText(), Blank);

	const FDelegateHandle Previous = Handle;
	if (!TestTrue(TEXT("Unregister all live views"), FMDHarborExtensions::Unregister(Previous)))
	{
		return false;
	}
	Handle.Reset();
	TestFalse(TEXT("Reader, writer, sample and inspection references are released"), Reading.IsValid() || Editing.IsValid()
		|| Probe->View.IsValid());
	TestTrue(TEXT("Copied metadata cannot inspect or control an unregistered renderer"),
		!Metadata->Inspect(UpdatedState) && !Metadata->Request(EMDHarborPreviewAction::Refresh)
		&& UpdatedState.Rendered == OriginalState.Rendered + 2);
	TestFalse(TEXT("Surviving hosts no longer expose extension metadata"), ReadHost->GetMetaData<FMDHarborPreviewMetadata>()
		|| WriteHost->GetMetaData<FMDHarborPreviewMetadata>());
	Delayed.ExecuteIfBound(FText::FromString(TEXT("after unload")));
	Actions.OnGoToLine.ExecuteIfBound(1);
	TestTrue(TEXT("Copied actions become inert after unregister"), Empty->GetMarkdownText() == Blank
		&& Writer->ActiveCodeCursorLineIndex == 1 && Reader->GetMarkdownText() == Original && Writer->GetMarkdownText() == Edited);

	const TSharedRef<FProbe> Replacement = MakeShared<FProbe>();
	Handle = FMDHarborExtensions::Register(Provider(Replacement));
	if (!TestTrue(TEXT("A new provider can reuse every name"), Handle.IsValid() && Handle != Previous))
	{
		return false;
	}
	TestFalse(TEXT("The old handle cannot release the replacement"), FMDHarborExtensions::Unregister(Previous));
	const int32 PriorUpdates = Probe->Updates;
	Field->SetText(FText::FromString(TEXT("still editable")));
	const FString Updated = Prefix + TEXT("still editable\n~~~");
	TestTrue(TEXT("A detached editor retains its source and never calls either renderer"),
		Writer->GetMarkdownText().Equals(Updated, ESearchCase::CaseSensitive) && Probe->Updates == PriorUpdates && Replacement->Created == 0);
	Writer->SetMarkdownText(Updated, false, Prefix.Len());
	TestTrue(TEXT("Reopening a fence restores the new alias binding and current text"),
		Replacement->View.IsValid() && Replacement->Context.Source == TEXT("still editable")
		&& Replacement->Context.OnInsertSample.IsBound() && Writer->GetMarkdownText() == Updated);
	return true;
}

/** Cover the public preview entry point used outside the editor module. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreviewSwitchTest, "MDHarbor.Extensions.SwitchPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A stale error link must not move the cursor after a provider has been disabled and enabled again. */
bool FMDHarborPreviewSwitchTest::RunTest(const FString&)
{
	using namespace MDHarborLivePreviewTestsPrivate;
	using API = FMDHarborExtensions;
	const FName Id(TEXT("Tests.LiveFence"));
	const TSharedRef<FProbe> Probe = MakeShared<FProbe>();
	const FDelegateHandle Handle = API::Register(Provider(Probe));
	if (!Handle.IsValid())
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Handle); };
	int32 Target = 0;
	const FMDHarborCodePreview Preview = FMDHarborCodePreview::Create(TEXT("MDH-ALTERNATE"), TEXT("First"), {},
		FOnMDHarborCodeLineRequested::CreateLambda([&Target](int32 Line) { Target = Line; }));
	if (!TestTrue(TEXT("Created the hosted preview"), Preview.Widget && Probe->View.IsValid()))
	{
		return false;
	}
	const TSharedPtr<FMDHarborPreviewMetadata> OldMetadata = Preview.Widget->GetMetaData<FMDHarborPreviewMetadata>();
	if (!TestTrue(TEXT("The host exposes one current diagnostics target"), OldMetadata.IsValid()))
	{
		return false;
	}
	const FOnMDHarborCodeLineRequested Old = Probe->Context.OnGoToLine;
	Old.ExecuteIfBound(3);
	TestEqual(TEXT("Active callback"), Target, 3);
	TestTrue(TEXT("Switch off in memory"), API::SetEnabled(Id, false, false));
	TestFalse(TEXT("The renderer no longer owns an active view"), Probe->View.IsValid());
	Preview.OnSourceChanged.ExecuteIfBound(INVTEXT("Second"));
	Old.ExecuteIfBound(7);
	TestTrue(TEXT("Source fallback is quiet"), Target == 3 && Probe->Updates == 0 && Probe->Created == 1);
	TestTrue(TEXT("Fallback shows the latest text on its own surface"), HasReadableFallback(Preview.Widget.ToSharedRef(), TEXT("Second")));
	TestTrue(TEXT("Switch on again"), API::SetEnabled(Id, true, false));
	TestTrue(TEXT("Restored the most recent source"), Probe->Created == 2 && Probe->LastSource == TEXT("Second"));
	const TSharedPtr<FMDHarborPreviewMetadata> Current = Preview.Widget->GetMetaData<FMDHarborPreviewMetadata>();
	FMDHarborPreviewStatus State;
	TestTrue(TEXT("Copied metadata cannot follow a replacement renderer on the same host"),
		Current && !OldMetadata->Inspect(State) && !OldMetadata->Request(EMDHarborPreviewAction::ToggleTheme)
		&& Current->Inspect(State) && State.Rendered == 1);
	Old.ExecuteIfBound(9);
	TestEqual(TEXT("A previous session remains inert"), Target, 3);
	Probe->Context.OnGoToLine.ExecuteIfBound(4);
	TestEqual(TEXT("Only the new callback is active"), Target, 4);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
