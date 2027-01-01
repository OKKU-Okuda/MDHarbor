/** @file Debounced, local diagram previews with Slate-native feedback and sample insertion. */
#include "Preview/SMDHarborMermaidPreview.h"

#if WITH_CEF3

#include "Markdown/MDHarborMermaid.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "SWebBrowser.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Preview/MDHarborMermaidPage.h"
#include "Preview/MDHarborMermaidSamples.h"
#include "UI/Theme/MDHarborStyle.h"
#include "WebBrowserModule.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

DEFINE_LOG_CATEGORY_STATIC(LogMDHarborMermaid, Log, All);

namespace MDHarborMermaidPreviewPrivate
{
	using EState = EMDHarborMermaidState;
	constexpr double EditDelay = .18;
	constexpr double Timeout = 15.;
	// Allow a quick scroll back without relaunching CEF. A cached paint needs one independent probe.
	constexpr float CheckInterval = .5f;
	constexpr double PaintGrace = 1.5;
	constexpr double ProbeGrace = .9;
}

/** The Slate slots release their own widgets. Only the independent ticker needs explicit cancellation. */
SMDHarborMermaidPreview::~SMDHarborMermaidPreview()
{
	StopWatching();
}

/** Paint this widget and its children and return the highest layer ID used. */
int32 SMDHarborMermaidPreview::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const
{
	// Painting only records visibility. Browser construction and release must not mutate slots during paint.
	RecordPaint(Geometry.GetRenderBoundingRect(), CullingRect, FPlatformTime::Seconds());
	return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, WidgetStyle, bParentEnabled);
}

/** Scroll panels can keep a full-size widget in the layout after its last pixel has disappeared. */
void SMDHarborMermaidPreview::RecordPaint(const FSlateRect& Bounds, const FSlateRect& Clip, double Now) const
{
	if (FMath::Max(Bounds.Left, Clip.Left) >= FMath::Min(Bounds.Right, Clip.Right)
		|| FMath::Max(Bounds.Top, Clip.Top) >= FMath::Min(Bounds.Bottom, Clip.Bottom))
	{
		LastPaintAt = -1.;
		return;
	}
	LastPaintAt = Now;
	RecheckAt = -1.;
}

/** A release consumes the paint record so an offscreen tick cannot immediately recreate the browser. */
bool SMDHarborMermaidPreview::HasRecentPaint(double Now) const
{
	return LastPaintAt >= 0. && Now - LastPaintAt <= MDHarborMermaidPreviewPrivate::PaintGrace;
}

/** A visible but cached widget may have skipped painting. Ask Slate once before releasing resources. */
bool SMDHarborMermaidPreview::ShouldKeepBrowser(double Now)
{
	if (HasRecentPaint(Now))
	{
		return true;
	}
	if (RecheckAt < 0.)
	{
		RecheckAt = Now;
		Invalidate(EInvalidateWidgetReason::Paint);
		return true;
	}
	return Now - RecheckAt < MDHarborMermaidPreviewPrivate::ProbeGrace;
}

/** Run only while a browser exists. There is no global cap on the number of actually visible diagrams. */
bool SMDHarborMermaidPreview::CheckVisibility(float)
{
	if (ShouldKeepBrowser(FPlatformTime::Seconds()))
	{
		return true;
	}
	// The current delegate removes itself by returning false. Do not remove it recursively.
	VisibilityCheck.Reset();
	ReleaseBrowser(true);
	return false;
}

/** Never leave a ticker behind after clearing a fence, timing out or closing the page. */
void SMDHarborMermaidPreview::StopWatching()
{
	if (VisibilityCheck.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(VisibilityCheck);
	}
	VisibilityCheck.Reset();
}

/** Return read-only preview state for diagnostics. */
FMDHarborPreviewStatus SMDHarborMermaidPreview::Inspect() const
{
	// Read stable, language-independent preview information without examining browser contents.
	return { State, Revision, RenderedRevision, bDark, LastError };
}

/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
bool SMDHarborMermaidPreview::Request(EMDHarborPreviewAction Action)
{
	// Route verification actions through the same controls as the visible diagram toolbar.
	switch (Action)
	{
	case EMDHarborPreviewAction::Refresh: return Refresh().IsEventHandled();
	case EMDHarborPreviewAction::ToggleTheme: return ToggleTheme().IsEventHandled();
	default: return false;
	}
}

/** Build controls immediately and defer browser allocation until the diagram is visible. */
void SMDHarborMermaidPreview::Construct(const FArguments& InArgs)
{
	using namespace MDHarborMermaidPreviewPrivate;
	namespace Style = MDHarborStyle;
	SetTag(TEXT("MDHarbor.MermaidPreview"));
	OnInsertSample = InArgs._OnInsertSample;
	OnGoToLine = InArgs._OnGoToLine;
	bDark = InArgs._DarkTheme;
	Source = InArgs._Source;
	ChildSlot
	[
		SNew(SBorder).BorderImage(Style::Card()).Padding(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.f, 4.f, 5.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
				[
					SNew(SMDHarborIcon).Icon(EMDHarborIcon::Dot).Size(12.f)
					.ColorAndOpacity_Lambda([this]()
					{
						return FSlateColor(State == EState::Ready ? Style::Saved : State == EState::Error ? Style::Danger : Style::Muted);
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Style::Font(9, true)).ColorAndOpacity(Style::Text)
					.Text(this, &SMDHarborMermaidPreview::StatusText)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).IsFocusable(false).Icon(EMDHarborIcon::Preview)
					.Text_Lambda([this]() { return bDark ? LOCTEXT("Dark", "Dark") : LOCTEXT("Light", "Light"); })
					.ToolTipText(LOCTEXT("ThemeHint", "Switch between light and dark diagram themes."))
					.OnClicked(this, &SMDHarborMermaidPreview::ToggleTheme)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.MermaidRedraw")).IsFocusable(false).Icon(EMDHarborIcon::Refresh)
					.Text_Lambda([this]()
					{
						return State == EState::Error && ErrorLine == INDEX_NONE ? LOCTEXT("RetryDraw", "Retry") : FText::GetEmpty();
					})
					.IsEnabled_Lambda([this]() { return State != EState::Empty; })
					.ToolTipText(LOCTEXT("RedrawHint", "Redraw the current diagram."))
					.OnClicked(this, &SMDHarborMermaidPreview::Refresh)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[Style::Rule()]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).Padding(12.f, 6.f)
				.Visibility_Lambda([this]() { return State == EState::Error ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
					[
						SNew(SMDHarborButton).Tag(TEXT("MDHarbor.MermaidJump")).Icon(EMDHarborIcon::Edit)
						.Tone(EMDHarborTone::Neutral)
						.Visibility_Lambda([this]() { return CanJumpToError() ? EVisibility::Visible : EVisibility::Collapsed; })
						.Text(this, &SMDHarborMermaidPreview::GetErrorSummary).ForegroundColor(Style::Draft)
						.ToolTipText_Lambda([this]() { return LastError; })
						.OnClicked(this, &SMDHarborMermaidPreview::JumpToError)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Tag(TEXT("MDHarbor.MermaidDiagnostic")).Text(this, &SMDHarborMermaidPreview::GetErrorSummary)
						.Visibility_Lambda([this]() { return CanJumpToError() ? EVisibility::Collapsed : EVisibility::Visible; })
						.ToolTipText_Lambda([this]() { return LastError; }).AutoWrapText(true)
						.Font(Style::Font(9)).ColorAndOpacity(Style::Draft)
					]
					// Keep the source readable without a runtime. The editing pane already shows the same text.
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
					[
						SNew(STextBlock).Tag(TEXT("MDHarbor.MermaidFallback"))
						.Visibility_Lambda([this]()
						{
							return !OnInsertSample.IsBound() && !RenderedRevision && State == EState::Error
								? EVisibility::Visible : EVisibility::Collapsed;
						})
						.Text_Lambda([this]() { return FText::FromString(Source); })
						.Font(Style::Font(10)).ColorAndOpacity(Style::Text).AutoWrapText(true)
						.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.HeightOverride_Lambda([this]()
				{
					if (State == EState::Empty)
					{
						return FOptionalSize(OnInsertSample.IsBound() ? 170.f : 60.f);
					}
					if (State == EState::Error && RenderedRevision == 0)
					{
						return FOptionalSize(0.f);
					}
					return FOptionalSize(OnInsertSample.IsBound() ? 240.f : 340.f);
				})
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SAssignNew(Host, SBox).Visibility(EVisibility::HitTestInvisible)
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
					SAssignNew(Placeholder, SBox)
					]
				]
			]
		]
	];
	Queue(true);
}

/** Let an author start an empty fence from a sample without replacing existing work. */
TSharedRef<SWidget> SMDHarborMermaidPreview::BuildEmptyPanel()
{
	namespace Style = MDHarborStyle;
	if (!OnInsertSample.IsBound())
	{
		return SNew(STextBlock).Text(LOCTEXT("EmptyPreview", "Empty Mermaid diagram"))
			.ColorAndOpacity(Style::Muted).Font(Style::Font(10));
	}
	TSharedRef<SVerticalBox> Panel = SNew(SVerticalBox);
	Panel->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
	[
		SNew(STextBlock).Text(LOCTEXT("Samples", "Start with an example"))
		.ColorAndOpacity(Style::Muted).Font(Style::Font(9))
	];
	for (const MDHarborMermaid::FSample& Sample : MDHarborMermaid::Samples())
	{
		const TSharedRef<SMDHarborButton> Button = SNew(SMDHarborButton).Icon(EMDHarborIcon::Template).Tone(EMDHarborTone::Neutral)
			.Text(Sample.Label).HAlign(HAlign_Left).ToolTipText(FText::FromString(Sample.Source))
			.OnClicked(FOnClicked::CreateSPLambda(this, [this, Example = Sample.Source]()
			{
				if (State == EMDHarborMermaidState::Empty)
				{
					OnInsertSample.ExecuteIfBound(FText::FromString(Example));
				}
				return FReply::Handled();
			}));
		Button->SetTag(TEXT("MDHarbor.MermaidSample"));
		Panel->AddSlot().AutoHeight().Padding(0.f, 2.f)[Button];
	}
	return Panel;
}

/** Explain the preview state while a previous valid diagram remains visible. */
FText SMDHarborMermaidPreview::StatusText() const
{
	using namespace MDHarborMermaidPreviewPrivate;
	switch (State)
	{
	case EState::Loading: return LOCTEXT("Loading", "Loading Mermaid…");
	case EState::Waiting:
	case EState::Rendering: return LOCTEXT("Rendering", "Drawing…");
	case EState::Error: return RenderedRevision ? LOCTEXT("Previous", "Last valid preview") : LOCTEXT("Error", "Preview unavailable");
	default: return OnInsertSample.IsBound() ? LOCTEXT("EditorPreview", "Preview") : LOCTEXT("Preview", "Mermaid preview");
	}
}

/** Short localized guidance for the visible error row. */
FText SMDHarborMermaidPreview::GetErrorSummary() const
{
	if (CanJumpToError())
	{
		return FText::Format(LOCTEXT("JumpSyntaxLine", "Syntax error · Go to line {0}"), FText::AsNumber(ErrorLine));
	}
	if (ErrorLine > 0)
	{
		return FText::Format(LOCTEXT("SyntaxLine", "Check the syntax on line {0}."), FText::AsNumber(ErrorLine));
	}
	return ErrorLine == 0 ? LOCTEXT("Syntax", "Check the diagram type and syntax. For a flowchart, start with flowchart LR.") : LastError;
}

/** An old button must not move the caret while a replacement diagram is being drawn. */
bool SMDHarborMermaidPreview::CanJumpToError() const
{
	return State == EMDHarborMermaidState::Error && ErrorLine > 0 && OnGoToLine.IsBound();
}

/** Move the source caret to the reported line when this diagram is editable. */
FReply SMDHarborMermaidPreview::JumpToError()
{
	if (!CanJumpToError())
	{
		return FReply::Unhandled();
	}
	OnGoToLine.Execute(ErrorLine);
	return FReply::Handled();
}

/** Receive the new source value without writing back to the editor during this callback. */
void SMDHarborMermaidPreview::SetSource(const FText& Text)
{
	// Queue a new source revision without modifying the Markdown.
	const FString& Updated = Text.ToString();
	if (Source.Equals(Updated, ESearchCase::CaseSensitive))
	{
		return;
	}
	// Preserve only the first source superseded by edits since the last successful draw.
	if (RenderedRevision && PreviousSource.IsEmpty())
	{
		PreviousSource = MoveTemp(Source);
	}
	Source = Updated;
	Queue(false);
}

/** Retry a failed render or redraw after changing the preview theme. */
FReply SMDHarborMermaidPreview::Refresh()
{
	Queue(true);
	return FReply::Handled();
}

/** Toggle the diagram background and Mermaid theme without editing the fence. */
FReply SMDHarborMermaidPreview::ToggleTheme()
{
	bDark = !bDark;
	return Refresh();
}

/** Collect edits until a brief pause in typing. */
void SMDHarborMermaidPreview::Queue(bool bImmediate)
{
	using namespace MDHarborMermaidPreviewPrivate;
	// Invalidate a draw before debouncing the new input, even if validation rejects that input.
	if (Browser && State == EState::Rendering)
	{
		Browser->ExecuteJavascript(TEXT("window.mdhCancel();"));
	}
	if (Browser && State == EState::Error && !bReady)
	{
		ReleaseBrowser();
	}
	Restore.Reset();
	if (!RenderedRevision)
	{
		PreviousSource.Empty();
	}
	if (State == EState::Empty)
	{
		Placeholder->SetContent(SNullWidget::NullWidget);
	}
	++Revision;
	ErrorLine = INDEX_NONE;
	LastError = MDHarborMermaid::Validate(Source);
	if (!LastError.IsEmpty())
	{
		State = EState::Error;
		return;
	}
	if (FStringView(Source).TrimStart().IsEmpty())
	{
		ReleaseBrowser();
		State = EState::Empty;
		Placeholder->SetContent(BuildEmptyPanel());
		return;
	}
	SubmitAt = FPlatformTime::Seconds() + (bImmediate ? 0. : EditDelay);
	State = EState::Waiting;
	if (!Browser)
	{
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

/** Create a blank, isolated web view with no navigation or popup capability. */
void SMDHarborMermaidPreview::StartBrowser()
{
	using namespace MDHarborMermaidPreviewPrivate;
	// Respect the host's browser settings before loading CEF or creating a web view.
	bool bEnabled = true;
	GConfig->GetBool(TEXT("Browser"), TEXT("bEnabled"), bEnabled, GEngineIni);
	if (!bEnabled || !FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("nocef")))
	{
		State = EState::Error;
		LastError = LOCTEXT("BrowserDisabled", "Mermaid needs an editor with the web browser enabled. You can still edit the diagram source.");
		return;
	}

	// A source-only installation does not need to load CEF or allocate a browser.
	if (!FMDHarborMermaidPage::Bootstrap(LastError))
	{
		State = EState::Error;
		return;
	}

	// UE 5.9's SWebBrowserView expects its caller to load WebBrowser before constructing the view.
	const IWebBrowserModule* Module = FModuleManager::LoadModulePtr<IWebBrowserModule>(TEXT("WebBrowser"));
	if (!Module || !Module->IsWebModuleAvailable())
	{
		State = EState::Error;
		LastError = LOCTEXT("BrowserUnavailable", "The editor could not load its web browser. You can still edit the diagram source.");
		return;
	}
	State = EState::Loading;
	Deadline = FPlatformTime::Seconds() + Timeout;
	const uint32 Generation = ++BrowserGeneration;
	Host->SetContent(
		SAssignNew(Browser, SWebBrowser)
		.InitialURL(TEXT("about:blank"))
		.Visibility(EVisibility::HitTestInvisible)
		.ShowControls(false).ShowAddressBar(false).ShowErrorMessage(false)
		.ShowInitialThrobber(false).SupportsTransparency(false).BrowserFrameRate(12)
		.SupportsThumbMouseButtonNavigation(false).JSBindingsInMainFrameOnly(true)
		.BackgroundColor(FColor(21, 27, 36))
		.OnBeforeNavigation_Lambda([](const FString& Url, const FWebNavigationRequest&) { return Url != TEXT("about:blank"); })
		.OnBeforePopup_Lambda([](FString, FString) { return true; })
		.OnLoadUrl_Lambda([](const FString&, const FString& Url, FString& Response)
		{
			// Supply an empty response locally if a resource request reaches the browser at all.
			Response.Reset();
			return Url != TEXT("about:blank");
		})
		.OnTitleChanged(this, &SMDHarborMermaidPreview::ReceiveTitle, Generation));
	VisibilityCheck = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateSP(this, &SMDHarborMermaidPreview::CheckVisibility), CheckInterval);
}

/** Retain source, theme and the requested revision, never a web page, texture or executable script. */
void SMDHarborMermaidPreview::ReleaseBrowser(bool bOffscreen)
{
	using namespace MDHarborMermaidPreviewPrivate;
	StopWatching();
	if (bOffscreen && State == EState::Error && RenderedRevision)
	{
		Restore = FRetainedDiagram{RenderedRevision, LastError, ErrorLine};
	}
	else if (!bOffscreen || State == EState::Error)
	{
		Restore.Reset();
	}
	if (!Restore)
	{
		PreviousSource.Empty();
	}
	// Terminal failures without a previous image remain readable and do not retry on every scroll.
	if (bOffscreen && (State != EState::Error || Restore))
	{
		State = EState::Waiting;
		SubmitAt = 0.;
	}
	++BrowserGeneration;
	LastPaintAt = RecheckAt = -1.;
	Host->SetContent(SNullWidget::NullWidget);
	Browser.Reset();
	bReady = bBootstrapped = false;
	RenderedRevision = 0;
}

/** Rebuild an evicted SVG from source without inventing an edit or resubmitting known invalid syntax. */
FString SMDHarborMermaidPreview::RenderCommand() const
{
	if (Restore)
	{
		return FMDHarborMermaidPage::Command(Restore->Revision, bRenderedDark, PreviousSource.IsEmpty() ? Source : PreviousSource);
	}
	return FMDHarborMermaidPage::Command(Revision, bDark, Source);
}

/** Update the widget for the current geometry, real time and elapsed frame time. */
void SMDHarborMermaidPreview::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	// Defer rapid changes and bound how long an unresponsive browser can remain in a pending state.
	using namespace MDHarborMermaidPreviewPrivate;
	SCompoundWidget::Tick(Geometry, CurrentTime, DeltaTime);
	if (State == EState::Empty || State == EState::Ready || State == EState::Error)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (State == EState::Waiting)
	{
		if (Now < SubmitAt || Geometry.GetLocalSize().X < 1.f)
		{
			return;
		}
		if (!Browser)
		{
			if (!HasRecentPaint(Now))
			{
				return;
			}
			StartBrowser();
			if (!Browser)
			{
				return;
			}
		}
		else
		{
			State = EState::Loading;
		}
	}
	if (State == EState::Loading && bReady)
	{
		State = EState::Rendering;
		Deadline = Now + Timeout;
		Browser->ExecuteJavascript(RenderCommand());
	}
	else if (State == EState::Loading && !bBootstrapped && (Browser->IsLoaded()
		|| (!Browser->IsLoading() && Now >= Deadline - Timeout + 1.)))
	{
		// An initial about:blank page can remain idle without a document load notification.
		if (const FString* Script = FMDHarborMermaidPage::Bootstrap(LastError))
		{
			bBootstrapped = true;
			Browser->ExecuteJavascript(*Script);
		}
		else
		{
			State = EState::Error;
			ReleaseBrowser();
		}
	}
	else if (Now >= Deadline)
	{
		UE_LOG(LogMDHarborMermaid, Warning, TEXT("Preview timeout. PageLoaded=%d ScriptSubmitted=%d RendererReady=%d"),
			Browser->IsLoaded(), bBootstrapped, bReady);
		State = EState::Error;
		LastError = LOCTEXT("Timeout", "The preview timed out. Refresh it or try a smaller diagram.");
		ReleaseBrowser();
	}
}

/** Handle ready, successful and failed draw reports from the current browser only. */
void SMDHarborMermaidPreview::ReceiveTitle(const FText& Title, uint32 Generation)
{
	using namespace MDHarborMermaidPreviewPrivate;
	if (Generation != BrowserGeneration)
	{
		return;
	}
	const FString& Message = Title.ToString();
	if (Message == TEXT("mdh:ready"))
	{
		bReady = true;
		return;
	}
	if (Message == TEXT("mdh:failed"))
	{
		LastError = LOCTEXT("StartupFailed", "Mermaid could not start. Refresh the preview to try again.");
		State = EState::Error;
		return;
	}
	const uint32 Drawing = Restore ? Restore->Revision : Revision;
	if (State != EState::Rendering || !FMDHarborMermaidPage::ReadResult(Message, Drawing, LastError, &ErrorLine))
	{
		return;
	}
	if (LastError.IsEmpty())
	{
		RenderedRevision = Drawing;
		if (Restore)
		{
			LastError = Restore->Diagnostic;
			ErrorLine = Restore->Line;
		}
		else
		{
			PreviousSource.Empty();
			bRenderedDark = bDark;
		}
	}
	Restore.Reset();
	State = LastError.IsEmpty() ? EState::Ready : EState::Error;
}

#undef LOCTEXT_NAMESPACE
#endif // WITH_CEF3
