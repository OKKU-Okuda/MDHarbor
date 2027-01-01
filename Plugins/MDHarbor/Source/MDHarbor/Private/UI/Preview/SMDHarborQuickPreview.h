/** @file Independent, read-only sheet windows with cancellable, per-window navigation. */
#pragma once

#include "Integrations/MDHarborAssetLinks.h"
#include "Storage/Loading/MDHarborReadQueue.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

class FMDHarborService;
struct FMDHarborReference;
class SBox;
class SMDHarborWorkspace;

/** A detached preview has no write path to the library, the active draft or the editor's history. */
class MDHARBOR_API SMDHarborQuickPreview final : public SCompoundWidget
{
public:
	/** Describe the other copy without assuming either side is newer than the other. */
	enum class EEditorDifference : uint8 { None, Unsaved, Saved };
	/** Inspect only the active sheet, never request a disk read or a draft commit. */
	DECLARE_DELEGATE_RetVal_ThreeParams(EEditorDifference, FCompareEditor, const FString&, const FString&, const FString&);
	/** Transfer a new snapshot on explicit request after rechecking the editor's current page. */
	DECLARE_DELEGATE_RetVal_FourParams(bool, FCaptureEditor, SMDHarborQuickPreview&, const FString&, const FString&, int32);
	/** Host member details in the originating reader even if the main editor is hidden. */
	DECLARE_DELEGATE_TwoParams(FInspect, const FMDHarborReference&, TSharedPtr<SMDHarborQuickPreview>);

	SLATE_BEGIN_ARGS(SMDHarborQuickPreview) {}
		/** Route only application links whose targets do not depend on the selected sheet. */
		SLATE_EVENT(FOnMDHarborLinkAction, OnOpenTarget)
		/** Select a content asset without opening its editor. */
		SLATE_EVENT(FOnMDHarborLinkAction, OnBrowseTarget)
		/** Inspect an Unreal reference over this preview. */
		SLATE_EVENT(FInspect, OnInspect)
		/** Identify a differing copy without retaining a reference to the editing workspace. */
		SLATE_EVENT(FCompareEditor, OnCompareEditor)
		/** Read committed text and its exact set of temporary files without changing the editor. */
		SLATE_EVENT(FCaptureEditor, OnCaptureEditor)
	SLATE_END_ARGS()

	/** Build a compact reading surface without the library, inspector or edit controls. */
	void Construct(const FArguments& Args, const TSharedRef<FMDHarborService>& InService);
	/** Show a private copy of the visible text, including changes not yet saved. */
	void Snapshot(const FMDHarborSpec& Spec, const FString& SheetId, const FString& Text, bool bDraft, int32 Offset,
		const FOnMDHarborResolveDraftImage& Images = {});
	/** Open the active sheet at the main editor's reading position. */
	bool CaptureEditor(const FString& SpecId, const FString& SheetId, int32 Offset);
	/** Compare on editor events or a new snapshot, never from a Slate paint or visibility binding. */
	void RefreshEditorComparison();
	/** Resolve another published page without switching the main editor. */
	void Read(const FString& SpecId, const FString& SheetId = FString(), bool bAllowTitle = false);
	/** Open a published search result at the selected occurrence in this reader. */
	void ReadAssetReference(const FMDHarborAssetHit& Hit);
	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override { return true; }
	/** Stop pending preparation before module shutdown. */
	void Shutdown();
	/** Keep the same text and in-flight read when the personal palette changes. */
	void RefreshAppearance();

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FMDHarborTestReads;
	friend class FMDHarborQuickPreviewTest;
	friend class FMDHarborQuickPreviewReferenceTest;
	friend class FMDHarborPreviewHistoryTest;
	friend class FMDHarborSheetLanguageTest;
	friend class FMDHarborRenderTest;
	friend class FMDHarborWorkflowTest;
#endif
	/** Refresh the current copy in place only when the user explicitly requests a reload. */
	enum class EReadIntent : uint8 { Open, Translation, Reload };
	/** A search destination belongs to the same cancellable operation as the published text. */
	struct FPreviewRead
	{
		FMDHarborLoadedSheet Page;
		TOptional<FMDHarborAssetHit> Hit;
		EReadIntent Intent = EReadIntent::Open;
	};

	/** An immutable visit restores the text and image permissions that this reader actually displayed. */
	struct FVisit
	{
		FMDHarborSpec Page;
		FString Sheet;
		FString Body;
		FOnMDHarborResolveDraftImage Images;
		TOptional<FMDHarborAssetReference> Reference;
		int32 Offset = INDEX_NONE;
		bool bDraft = false;
	};

	static constexpr int32 MaxVisits = 20;
	/** Capture only the document metadata needed for a return visit. */
	FVisit CaptureVisit() const;
	/** Step through this window's successful visits without consulting disk or the main editor. */
	FReply NavigateHistory(bool bForward);
	/** Navigate this window without taking keyboard focus away from the reading surface. */
	TSharedRef<SWidget> BuildHistoryButton(bool bForward);
	/** Request a published sheet and supersede any earlier navigation in this preview. */
	void QueueRead(const FString& SpecId, const FString& SheetId, bool bAllowTitle, TOptional<FMDHarborAssetHit> Hit,
		EReadIntent Intent = EReadIntent::Open);
	/** Return status and reload actions to the currently displayed snapshot. */
	void UseDisplayedSheet();
	/** Commit a verified destination and record the previous visit only on success. */
	bool PresentRead(FPreviewRead& Result);
	/** Return whether the requested sheet replaced the displayed page. */
	bool Present(const FMDHarborSpec& Spec, const FString& SheetId, const FString& Text, bool bDraft,
		int32 Offset, FMDHarborPreparedText* Prepared, const FOnMDHarborResolveDraftImage& Images = {},
		const TOptional<FMDHarborAssetReference>& Reference = {});
	/** Only the displayed draft may resolve its private images. */
	FString ResolveSnapshotImage(const FString& Target) const;
	/** Consume only the latest request, avoiding selection jumps during rapid navigation. */
	EActiveTimerReturnType Poll(double Time, float Delta);
	/** Back links and relative files must resolve against this window's page. */
	void OpenTarget(const FString& Target);
	/** Locate content assets separately from open and inspect actions. */
	void BrowseTarget(const FString& Target);
	/** Recreate visual controls independently from document identity and background work. */
	void BuildReader();
	/** Let long titles and controls use separate rows in a narrow reader. */
	TSharedRef<SWidget> BuildHeader();
	/** Attach the translation controls only to a verifiable pair of saved sheets. */
	TSharedRef<SWidget> BuildLanguageSwitcher();
	/** Keep comparison controls near the title, away from the read-only body. */
	TSharedRef<SWidget> BuildDifferenceNotice();
	/** Replace just this preview with input already accepted by the editor. */
	FReply ShowEditorCopy();
	/** List just the current document's sheets. */
	TSharedRef<SWidget> BuildSheetMenu();
	/** Reload the stored text explicitly, keeping any edit in the main window intact. */
	FReply Reload();

	TSharedPtr<FMDHarborService> Service;
	TSharedPtr<SMDHarborWorkspace> Reader;
	TSharedPtr<SBox> Languages;
	TMDHarborReadQueue<FPreviewRead> Queue;
	FOnMDHarborLinkAction OpenApplicationLink;
	FOnMDHarborLinkAction BrowseApplicationLink;
	FInspect Inspect;
	FCompareEditor CompareEditor;
	FCaptureEditor CaptureFromEditor;
	FOnMDHarborResolveDraftImage SnapshotImages;
	TArray<FVisit> BackPages;
	TArray<FVisit> ForwardPages;
	TOptional<FMDHarborAssetReference> SelectedReference;
	TArray<FMDHarborSheet> Sheets;
	FString Spec;
	FString SpecTitle;
	FString Sheet;
	FString BaseDir;
	FString RequestedSpec;
	FString RequestedSheet;
	bool bRequestedTitle = false;
	FText Title;
	FText Status;
	EEditorDifference Difference = EEditorDifference::None;
	bool bDraftSnapshot = false;
	bool bReadingSaved = false;
	bool bReadingTranslation = false; /**< Only a language selector may withdraw its own pending request. */
	bool bPolling = false;
	bool bFailed = false;
	bool bStopped = false;
};
