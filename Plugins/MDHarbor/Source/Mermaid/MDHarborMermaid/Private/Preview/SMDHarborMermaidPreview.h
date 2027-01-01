/** @file Slate controls and lifecycle for one offline Mermaid preview. */
#pragma once

#include "Containers/Ticker.h"
#include "Extensions/MDHarborFencePreview.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class SWebBrowser;

using EMDHarborMermaidState = EMDHarborPreviewState;

/** Display one diagram without exposing browser scripting to the document editor. */
class MDHARBORMERMAID_API SMDHarborMermaidPreview final : public SMDHarborFencePreview
{
public:
	SLATE_BEGIN_ARGS(SMDHarborMermaidPreview)
		: _DarkTheme(true)
	{}
		SLATE_ARGUMENT(FString, Source)
		SLATE_ARGUMENT(bool, DarkTheme)
		SLATE_EVENT(FOnTextChanged, OnInsertSample)
		SLATE_EVENT(FOnMDHarborCodeLineRequested, OnGoToLine)
	SLATE_END_ARGS()

	/** Build controls immediately and defer browser allocation until the diagram is visible. */
	void Construct(const FArguments& InArgs);
	/** Remove the low-frequency visibility check before the renderer module can unload. */
	virtual ~SMDHarborMermaidPreview() override;
	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
	/** Update the widget for the current geometry, real time and elapsed frame time. */
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
	/** Receive the new source value without writing back to the editor during this callback. */
	virtual void SetSource(const FText& Text) override;
	/** Return read-only preview state for diagnostics. */
	virtual FMDHarborPreviewStatus Inspect() const override;
	/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
	virtual bool Request(EMDHarborPreviewAction Action) override;
	/** Retry a failed render or redraw after changing the preview theme. */
	FReply Refresh();
	/** Toggle the diagram background and Mermaid theme without editing the fence. */
	FReply ToggleTheme();

	/** Current status of the requested revision. */
	EMDHarborMermaidState GetState() const { return State; }
	/** The complete diagnostic shown in the tooltip. */
	const FText& GetLastError() const { return LastError; }
	/** Short localized guidance for the visible error row. */
	FText GetErrorSummary() const;
	/** Parser line, zero when no position was returned, or INDEX_NONE for non-parser events. */
	int32 GetErrorLine() const { return ErrorLine; }
	/** Move the source caret to the reported line when this diagram is editable. */
	FReply JumpToError();
	/** The revision of the last successfully displayed SVG, or zero before the first render. */
	uint32 GetRenderedRevision() const { return RenderedRevision; }
	/** Unique request number within this widget, including manual refreshes. */
	uint32 GetRequestedRevision() const { return Revision; }
	/** The active preview theme, independent of the syntax highlighter. */
	bool IsDark() const { return bDark; }

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborMermaidEditingTest;
	friend class FMDHarborMermaidVisibilityTest;
#endif

	/** Preserve the diagnostic when an offscreen web view was displaying a previous valid diagram. */
	struct FRetainedDiagram
	{
		uint32 Revision;
		FText Diagnostic;
		int32 Line;
	};

	/** Exclude fully clipped and zero-size paints, including children retained by a scroll box. */
	void RecordPaint(const FSlateRect& Bounds, const FSlateRect& Clip, double Now) const;
	/** Require a recent visible paint before creating the browser or keeping a cached one. */
	bool HasRecentPaint(double Now) const;
	/** Recheck cached Slate paint once before considering an inactive browser hidden. */
	bool ShouldKeepBrowser(double Now);
	/** Detect a hidden diagram even when Slate no longer ticks its widget. */
	bool CheckVisibility(float DeltaTime);
	/** Unsubscribe while this module and all of its callbacks are still resident. */
	void StopWatching();
	/** Collect edits until a brief pause in typing. */
	void Queue(bool bImmediate);
	/** Create a blank, isolated web view with no navigation or popup capability. */
	void StartBrowser();
	/** Detach the web view, optionally retaining its presentation for a subsequent visible paint. */
	void ReleaseBrowser(bool bOffscreen = false);
	/** Submit either the latest source or the last good diagram behind a retained diagnostic. */
	FString RenderCommand() const;
	/** Handle ready, successful and failed draw reports from the current browser only. */
	void ReceiveTitle(const FText& Title, uint32 Generation);
	/** Explain the preview state while a previous valid diagram remains visible. */
	FText StatusText() const;
	/** Offer navigation only while this source revision has an actionable parser location. */
	bool CanJumpToError() const;
	/** Let an author start an empty fence from a sample without replacing existing work. */
	TSharedRef<SWidget> BuildEmptyPanel();

	FOnTextChanged OnInsertSample;
	FOnMDHarborCodeLineRequested OnGoToLine;
	TSharedPtr<SBox> Host;
	TSharedPtr<SBox> Placeholder;
	TSharedPtr<SWebBrowser> Browser;
	FString Source;
	FString PreviousSource; /**< Allocated only while an edit differs from a displayed successful revision. */
	TOptional<FRetainedDiagram> Restore;
	FTSTicker::FDelegateHandle VisibilityCheck;
	mutable double LastPaintAt = -1.;
	mutable double RecheckAt = -1.;
	FText LastError;
	int32 ErrorLine = INDEX_NONE;
	EMDHarborMermaidState State = EMDHarborMermaidState::Empty;
	uint32 Revision = 0;
	uint32 RenderedRevision = 0;
	uint32 BrowserGeneration = 0;
	double SubmitAt = 0.;
	double Deadline = 0.;
	bool bDark = true;
	bool bRenderedDark = true;
	bool bBootstrapped = false;
	bool bReady = false;
};
