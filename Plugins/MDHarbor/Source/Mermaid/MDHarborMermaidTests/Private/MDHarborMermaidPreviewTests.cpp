/** @file Exercise the private browser protocol only when the optional renderer module is loaded. */
#if WITH_CEF3 && WITH_DEV_AUTOMATION_TESTS

#include "Markdown/MDHarborMermaid.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "Misc/Base64.h"
#include "Preview/MDHarborMermaidPage.h"
#include "Preview/MDHarborMermaidSamples.h"
#include "Preview/SMDHarborMermaidPreview.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

/** Verify the activated runtime's transport and stale-response protection. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMermaidProtocolTest, "MDHarbor.Renderer.Mermaid.Protocol",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Preserve Unicode and punctuation as data while rejecting stale responses. */
bool FMDHarborMermaidProtocolTest::RunTest(const FString& Parameters)
{
	IModuleInterface* Renderer = FModuleManager::GetModulePtr<IModuleInterface>(MDHarborMermaid::ModuleName);
	TestTrue(TEXT("CEF callbacks stay resident across provider switches"), Renderer && !Renderer->SupportsDynamicReloading());
	using FPage = FMDHarborMermaidPage;
	FText Error;
	const FString* Script = FPage::Bootstrap(Error);
	if (!TestTrue(TEXT("Only an active renderer exposes its verified script"), Script != nullptr))
	{
		return false;
	}
	TestTrue(TEXT("The verified renderer is cached and forbids remote loads"), Error.IsEmpty()
		&& FPage::Bootstrap(Error) == Script && Script->Contains(TEXT("default-src 'none'"))
		&& Script->Contains(TEXT("connect-src 'none'")) && Script->Contains(TEXT("securityLevel:'strict'")));
	const FString Input = TEXT("flowchart LR\n\tA[\"組立 &amp; </script> '\\\\\"] --> B[完了]");
	const FString Command = FPage::Command(23, false, Input);
	const FString Prefix = TEXT("window.mdhRender(23,false,'");
	TestTrue(TEXT("User input is data, never part of the executable JavaScript"), Command.StartsWith(Prefix)
		&& Command.EndsWith(TEXT("');")) && !Command.Contains(TEXT("</script>")) && !Command.Contains(TEXT("flowchart")));
	FString Original;
	TestTrue(TEXT("Unicode, entity spelling, punctuation and line breaks survive UTF-8 transport"),
		FBase64::Decode(Command.Mid(Prefix.Len(), Command.Len() - Prefix.Len() - 3), Original)
		&& Input.Equals(Original, ESearchCase::CaseSensitive));

	Error = INVTEXT("Current error");
	int32 ErrorLine = 7;
	TestFalse(TEXT("Stale render reports cannot overwrite the current result"), FPage::ReadResult(TEXT("mdh:22:ok"), 23, Error, ErrorLine));
	TestEqual(TEXT("Stale results keep the current error message"), Error.ToString(), FString(TEXT("Current error")));
	TestEqual(TEXT("Stale results keep the current error location"), ErrorLine, 7);
	TestTrue(TEXT("A parser error is visible and a fresh render clears it"),
		FPage::ReadResult(TEXT("mdh:23:error:Parse error on line 12: Expecting AMP"), 23, Error, ErrorLine)
		&& Error.ToString().Contains(TEXT("Expecting AMP")) && ErrorLine == 12
		&& FPage::ReadResult(TEXT("mdh:24:ok"), 24, Error, ErrorLine) && Error.IsEmpty() && ErrorLine == INDEX_NONE);
	TestTrue(TEXT("An unlocated error cannot jump to the wrong row"),
		FPage::ReadResult(TEXT("mdh:25:error:Unknown diagram"), 25, Error, ErrorLine) && ErrorLine == 0);
	return true;
}

/** Exercise sample insertion, diagnostics and the last valid diagram without starting a web view. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMermaidEditingTest, "MDHarbor.Renderer.Mermaid.Preview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Replay real messages against the preview controls using a local text sink. */
bool FMDHarborMermaidEditingTest::RunTest(const FString& Parameters)
{
	using EState = EMDHarborMermaidState;
	int32 Changes = 0;
	int32 Jump = 0;
	FString Selected;
	const TSharedRef<SMDHarborMermaidPreview> Preview = SNew(SMDHarborMermaidPreview)
		.OnInsertSample(FOnTextChanged::CreateLambda([&](const FText& Value) { ++Changes; Selected = Value.ToString(); }))
		.OnGoToLine(FOnMDHarborCodeLineRequested::CreateLambda([&](int32 Line) { Jump = Line; }));
	const auto Find = [&](const TSharedRef<SWidget>& Parent, FName Tag)
	{
		const auto Visit = [&](auto& Self, const TSharedRef<SWidget>& Widget) -> TSharedPtr<SWidget>
		{
			if (Widget->GetTag() == Tag)
			{
				return Widget;
			}
			FChildren* Children = Widget->GetChildren();
			for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<SWidget> Child = Self(Self, Children->GetChildAt(Index)))
				{
					return Child;
				}
			}
			return {};
		};
		return Visit(Visit, Parent);
	};
	const TSharedPtr<SButton> Button = StaticCastSharedPtr<SButton>(Find(Preview, TEXT("MDHarbor.MermaidSample")));
	if (!TestTrue(TEXT("Only an empty fence offers samples"), Button && Preview->GetState() == EState::Empty))
	{
		return false;
	}
	Button->SimulateClick();
	if (!TestTrue(TEXT("Choosing a sample inserts portable source"), Changes == 1 && Selected == MDHarborMermaid::Samples()[0].Source))
	{
		return false;
	}
	Preview->SetSource(FText::FromString(Selected));
	Button->SimulateClick();
	TestEqual(TEXT("A stale sample cannot overwrite newer text"), Changes, 1);
	if (!TestTrue(TEXT("No browser is allocated until the widget appears"), Preview->GetState() == EState::Waiting
		&& Preview->GetRenderedRevision() == 0))
	{
		return false;
	}
	const bool bWasDark = Preview->IsDark();
	const uint32 First = Preview->GetRequestedRevision();
	Preview->ToggleTheme();
	Preview->Refresh();
	TestTrue(TEXT("Theme and refresh request redraws without changing Markdown"), Preview->IsDark() != bWasDark
		&& Preview->GetRequestedRevision() == First + 2 && Changes == 1);
	const FString Literal = TEXT("graph LR\n A[\"&lt;red&gt; &amp; <span color=\"red\">A</span>\"]");
	Preview->SetSource(FText::FromString(Literal));
	TestTrue(TEXT("Each edit schedules one revision"), Preview->GetRequestedRevision() == First + 3);
	Preview->SetSource(FText::FromString(Literal));
	TestEqual(TEXT("Identical notifications are ignored"), Preview->GetRequestedRevision(), First + 3);
	// Replay the embedded renderer's response to exercise the real Slate navigation delegate.
	Preview->State = EState::Rendering;
	Preview->ReceiveTitle(FText::FromString(FString::Printf(TEXT("mdh:%u:error:Parse error on line 2: Expecting AMP"),
		Preview->GetRequestedRevision())), Preview->BrowserGeneration);
	TestTrue(TEXT("The compact diagnostic hides parser tokens while retaining them in the tooltip"),
		Preview->GetState() == EState::Error && Preview->GetErrorLine() == 2
		&& !Preview->GetErrorSummary().ToString().Contains(TEXT("Expecting AMP"))
		&& Preview->GetLastError().ToString().Contains(TEXT("Expecting AMP")));
	const int32 BeforeJump = Changes;
	const FText EditableSummary = Preview->GetErrorSummary();
	const TSharedPtr<SButton> JumpAction = StaticCastSharedPtr<SButton>(Find(Preview, TEXT("MDHarbor.MermaidJump")));
	const TSharedPtr<STextBlock> Diagnostic = StaticCastSharedPtr<STextBlock>(Find(Preview, TEXT("MDHarbor.MermaidDiagnostic")));
	if (!TestTrue(TEXT("Diagnostics provide an action and a read-only alternative"), JumpAction && Diagnostic))
	{
		return false;
	}
	JumpAction->UpdateAllAttributes();
	Diagnostic->UpdateAllAttributes();
	JumpAction->SimulateClick();
	TestTrue(TEXT("A parser error offers only the line action and never edits text"),
		JumpAction->GetVisibility().IsVisible() && !Diagnostic->GetVisibility().IsVisible() && Jump == 2 && Changes == BeforeJump);
	Preview->SetSource(FText::FromString(TEXT("%%{init: {}}%%")));
	JumpAction->UpdateAllAttributes();
	Diagnostic->UpdateAllAttributes();
	TestTrue(TEXT("Unsupported settings give immediate feedback without a stale jump target"),
		Preview->GetState() == EState::Error && !Preview->GetLastError().IsEmpty() && !Preview->JumpToError().IsEventHandled()
		&& !JumpAction->GetVisibility().IsVisible() && Diagnostic->GetVisibility().IsVisible()
		&& Diagnostic->GetText().EqualTo(Preview->GetLastError()));
	Preview->SetSource(FText::FromString(TEXT("graph LR\n A --> B")));
	TestTrue(TEXT("A corrected edit clears the old error"), Preview->GetState() == EState::Waiting && Preview->GetLastError().IsEmpty());

	const TSharedRef<SMDHarborMermaidPreview> Reading = SNew(SMDHarborMermaidPreview).Source(Selected);
	TestFalse(TEXT("Reading mode has no sample actions"), Find(Reading, TEXT("MDHarbor.MermaidSample")).IsValid());
	const TSharedPtr<STextBlock> Fallback = StaticCastSharedPtr<STextBlock>(Find(Reading, TEXT("MDHarbor.MermaidFallback")));
	if (!TestTrue(TEXT("Reading mode has a source fallback"), Fallback.IsValid()))
	{
		return false;
	}
	// A headless widget has no automatic Slate attribute pass. Sample after each real response.
	const auto Respond = [&](const TCHAR* Message)
	{
		Reading->State = EState::Rendering;
		Reading->ReceiveTitle(FText::FromString(FString::Printf(TEXT("mdh:%u:%s"), Reading->GetRequestedRevision(), Message)),
			Reading->BrowserGeneration);
		Fallback->UpdateAllAttributes();
	};
	Respond(TEXT("error:Unavailable"));
	TestTrue(TEXT("Missing preview exposes the original diagram without rewriting it"),
		Reading->GetState() == EState::Error && Fallback->GetVisibility().IsVisible()
		&& Fallback->GetText().ToString().TrimStartAndEnd() == MDHarborMermaid::Samples()[0].Source.TrimStartAndEnd()
		&& Changes == 1);
	Respond(TEXT("error:Parse error on line 2: Expecting TOKEN"));
	const TSharedPtr<SButton> ReadOnlyJump = StaticCastSharedPtr<SButton>(Find(Reading, TEXT("MDHarbor.MermaidJump")));
	const TSharedPtr<STextBlock> ReadOnlyLabel = StaticCastSharedPtr<STextBlock>(Find(Reading, TEXT("MDHarbor.MermaidDiagnostic")));
	const TSharedPtr<SButton> Redraw = StaticCastSharedPtr<SButton>(Find(Reading, TEXT("MDHarbor.MermaidRedraw")));
	if (!TestTrue(TEXT("The reader contains diagnostic and redraw controls"), ReadOnlyJump && ReadOnlyLabel && Redraw))
	{
		return false;
	}
	ReadOnlyJump->UpdateAllAttributes();
	ReadOnlyLabel->UpdateAllAttributes();
	TestTrue(TEXT("A reader shows a line reference without offering an edit command"), !ReadOnlyJump->GetVisibility().IsVisible()
		&& ReadOnlyLabel->GetVisibility().IsVisible() && ReadOnlyLabel->GetText().EqualTo(Reading->GetErrorSummary())
		&& !Reading->GetErrorSummary().EqualTo(EditableSummary) && !Reading->JumpToError().IsEventHandled());
	const uint32 BeforeRetry = Reading->GetRequestedRevision();
	Redraw->SimulateClick();
	TestTrue(TEXT("Redrawing requests another revision without changing the document"),
		Reading->GetRequestedRevision() == BeforeRetry + 1 && Reading->GetLastError().IsEmpty() && Changes == 1);
	Respond(TEXT("ok"));
	TestTrue(TEXT("A successful preview hides the fallback"),
		Reading->GetState() == EState::Ready && !Fallback->GetVisibility().IsVisible());
	Reading->Refresh();
	Respond(TEXT("error:Invalid diagram"));
	TestTrue(TEXT("A later error keeps the previous diagram without showing duplicate source"),
		Reading->GetState() == EState::Error && Reading->GetRenderedRevision() > 0 && !Fallback->GetVisibility().IsVisible());
	return true;
}
#endif
