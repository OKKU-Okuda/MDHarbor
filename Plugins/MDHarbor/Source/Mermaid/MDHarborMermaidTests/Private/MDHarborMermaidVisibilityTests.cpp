/** @file Verify offscreen browser retirement and restoration without a live browser, window or wall-clock delay. */
#if WITH_CEF3 && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Preview/MDHarborMermaidPage.h"
#include "Preview/SMDHarborMermaidPreview.h"

/** Simulate actual clipping, cached paint, scroll churn and asynchronous title messages on real preview widgets. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMermaidVisibilityTest, "MDHarbor.Renderer.Mermaid.Visibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A retained Slate widget may have no browser and must not silently lose its source, theme or diagnostic. */
bool FMDHarborMermaidVisibilityTest::RunTest(const FString& Parameters)
{
	using EState = EMDHarborMermaidState;
	const FString Initial = TEXT("flowchart LR\nA[初期] --> B");
	const FSlateRect Viewport(0.f, 0.f, 900.f, 600.f);
	const FSlateRect Partial(30.f, 599.f, 430.f, 820.f);
	const FSlateRect Outside(30.f, 600.f, 430.f, 820.f);
	const FSlateRect Zero(30.f, 100.f, 30.f, 320.f);
	const TSharedRef<SMDHarborMermaidPreview> Diagram = SNew(SMDHarborMermaidPreview).Source(Initial).DarkTheme(false);
	TestFalse(TEXT("Layout alone is insufficient to start a web view"), Diagram->HasRecentPaint(1.));
	Diagram->RecordPaint(Zero, Viewport, 1.);
	TestFalse(TEXT("A zero-width paint cannot allocate CEF"), Diagram->HasRecentPaint(1.));
	Diagram->RecordPaint(Outside, Viewport, 1.);
	TestFalse(TEXT("Touching the viewport boundary is still clipped"), Diagram->HasRecentPaint(1.));
	Diagram->RecordPaint(Partial, Viewport, 1.);
	TestTrue(TEXT("A single visible row permits rendering"), Diagram->HasRecentPaint(1.1));

	// Multiple visible views remain independent even when the parent temporarily reuses a cached paint.
	TArray<TSharedRef<SMDHarborMermaidPreview>> Visible;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		const TSharedRef<SMDHarborMermaidPreview> View = SNew(SMDHarborMermaidPreview).Source(Initial);
		View->RecordPaint(Partial, Viewport, 1.);
		Visible.Add(View);
	}
	for (int32 Pass = 1; Pass <= 3; ++Pass)
	{
		const double Now = 1. + Pass * 4.;
		for (const TSharedRef<SMDHarborMermaidPreview>& View : Visible)
		{
			TestTrue(TEXT("Cached views receive a repaint probe before retirement"), View->ShouldKeepBrowser(Now) && View->RecheckAt >= 0.);
			View->RecordPaint(Partial, Viewport, Now + .1);
			TestTrue(TEXT("A visible response cancels the probe"), View->ShouldKeepBrowser(Now + 1.) && View->RecheckAt < 0.);
		}
	}

	// Replay a loaded view whose Slate tick stops entirely after scrolling.
	const uint32 Good = Diagram->GetRequestedRevision();
	const uint32 OriginalGeneration = Diagram->BrowserGeneration;
	const FString Success = FString::Printf(TEXT("mdh:%u:ok"), Good);
	Diagram->State = EState::Rendering;
	Diagram->ReceiveTitle(FText::FromString(Success), OriginalGeneration);
	TestTrue(TEXT("An inactive view receives a grace period"), Diagram->ShouldKeepBrowser(5.) && Diagram->ShouldKeepBrowser(5.2));
	if (!TestFalse(TEXT("Lack of a paint response retires even a previously ready view"), Diagram->ShouldKeepBrowser(7.)))
	{
		return false;
	}
	Diagram->ReleaseBrowser(true);
	Diagram->ReceiveTitle(FText::FromString(TEXT("mdh:failed")), OriginalGeneration);
	Diagram->ReceiveTitle(FText::FromString(TEXT("mdh:ready")), OriginalGeneration);
	TestTrue(TEXT("No stale title or hidden tick can revive the old view"),
		Diagram->GetState() == EState::Waiting && !Diagram->HasRecentPaint(7.) && !Diagram->bReady
		&& !Diagram->VisibilityCheck.IsValid() && Diagram->GetRenderedRevision() == 0 && Diagram->GetRequestedRevision() == Good);
	Diagram->RecordPaint(Partial, Viewport, 8.);
	TestTrue(TEXT("Resuming preserves the source, revision and theme"),
		Diagram->HasRecentPaint(8.1) && Diagram->RenderCommand() == FMDHarborMermaidPage::Command(Good, false, Initial));
	Diagram->State = EState::Rendering;
	Diagram->ReceiveTitle(FText::FromString(Success), Diagram->BrowserGeneration);
	TestTrue(TEXT("The restored current image needs no fallback copy"),
		Diagram->GetState() == EState::Ready && Diagram->PreviousSource.IsEmpty());

	// Keep the last valid diagram behind a syntax error across repeated eviction and redraw.
	Diagram->SetSource(FText::FromString(TEXT("flowchart LR\nA -->")));
	Diagram->SetSource(FText::FromString(TEXT("flowchart LR\nA --> [")));
	Diagram->ToggleTheme();
	const uint32 Edited = Diagram->GetRequestedRevision();
	const FText Syntax = FText::FromString(FString::Printf(TEXT("mdh:%u:error:Parse error on line 2: Expecting TOKEN"), Edited));
	Diagram->State = EState::Rendering;
	Diagram->ReceiveTitle(Syntax, Diagram->BrowserGeneration);
	const FText Diagnostic = Diagram->GetLastError();
	if (!TestTrue(TEXT("The editor retains its diagnostic and the previous image"),
		!Diagnostic.IsEmpty() && Diagram->GetRenderedRevision() == Good && Diagram->GetErrorLine() == 2))
	{
		return false;
	}
	Diagram->ReleaseBrowser(true);
	Diagram->RecordPaint(Partial, Viewport, 12.);
	TestTrue(TEXT("An invalid edit never replaces the previous draw command"), Diagram->Restore.IsSet()
		&& Diagram->RenderCommand() == FMDHarborMermaidPage::Command(Good, false, Initial));
	Diagram->ReleaseBrowser(true);
	Diagram->RecordPaint(Partial, Viewport, 18.);
	Diagram->State = EState::Rendering;
	Diagram->ReceiveTitle(FText::FromString(Success), Diagram->BrowserGeneration);
	TestTrue(TEXT("The previous image remains marked stale and preserves the exact diagnostic"),
		Diagram->GetState() == EState::Error && Diagram->GetLastError().EqualTo(Diagnostic) && Diagram->GetErrorLine() == 2
		&& Diagram->GetRequestedRevision() == Edited && Diagram->GetRenderedRevision() == Good && Diagram->IsDark());
	Diagram->ReleaseBrowser(true);
	const FString Corrected = TEXT("flowchart LR\nA --> C");
	Diagram->SetSource(FText::FromString(Corrected));
	TestTrue(TEXT("A newer offscreen edit supersedes restoration without starting a browser"),
		!Diagram->Restore && Diagram->PreviousSource.IsEmpty() && !Diagram->HasRecentPaint(19.)
		&& Diagram->RenderCommand() == FMDHarborMermaidPage::Command(Edited + 1, true, Corrected));

	const TSharedRef<SMDHarborMermaidPreview> Failure = SNew(SMDHarborMermaidPreview).Source(Initial);
	Failure->State = EState::Rendering;
	Failure->ReceiveTitle(FText::FromString(FString::Printf(TEXT("mdh:%u:invalid"), Failure->GetRequestedRevision())), Failure->BrowserGeneration);
	Failure->ReleaseBrowser(true);
	Failure->RecordPaint(Partial, Viewport, 20.);
	TestTrue(TEXT("A failure without a prior image never enters a retry loop"),
		Failure->GetState() == EState::Error && !Failure->GetLastError().IsEmpty() && !Failure->Restore);
	return true;
}

#endif
