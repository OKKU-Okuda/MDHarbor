/** @file Additional native editor captures for an opt-in, disposable review checkout. */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "ContentBrowserDelegates.h"

class FMDHarborService;
class SMDHarborMarkdownEditor;
class SMDHarborWindow;
class SWindow;
class SWidget;

/** Drive public editor interactions in a dedicated window. Never send OS input or open a file picker. */
class FMDHarborShowcaseCapture final
{
public:
	using FCapture = TFunction<bool(const FString&, TSharedPtr<SWindow>)>;

	/** Retain the isolated fixture for the duration of its asynchronous diagram redraws. */
	FMDHarborShowcaseCapture(const TSharedRef<SMDHarborWindow>& InHub, const TSharedRef<FMDHarborService>& InService,
		FCapture InCapture, bool bInJapanese);

	/** Insert and edit actual blocks on the current trial sheet. */
	bool Edit();

	/** Wait for the real picker opened on the next Slate tick by the link dialog. */
	bool MemberPickerReady() const;

	/** Choose one reflected member and continue with the next trial edit. */
	bool PickMember(bool bFunction);

	/** Show the link actions and native tooltips after navigating back from the Content Browser. */
	bool HoverReferences();

	/** Check for the staged image's decoded surface before changing its size. */
	bool ImageReady() const;

	/** Resize the loaded image, insert a code block and enter the decision flow. */
	bool EditDiagram();

	/** Append one branch after the renderer has displayed the previous revision. */
	bool ExtendDiagram(int32 Line);

	/** Edit the actual Markdown source and return to the live document. */
	bool Source();

	/** Verify that the highlighted reference remains visible after the media has loaded. */
	bool AssetVisible() const;

	/** Wait for the live diagram to acknowledge the last typed revision. */
	bool Ready(const TSharedPtr<SWidget>& Preview = {}) const;

	/** Build a Content Browser asset view with the sample's real tuning asset selected. */
	bool ShowAsset();

	/** Wait for the view to select the loaded object instead of capturing a pending filter. */
	bool SelectionReady() const;

	/** Execute the related-document command on an actual captured asset. */
	bool JumpToDocument(const FString& Sheet, const FString& Target);

	/** Close the extra fixture window even if the test exits early. */
	~FMDHarborShowcaseCapture();

private:
	/** Open a slash popup from an empty paragraph and confirm the filtered action. */
	bool Insert(int32 Index, const FString& Command, const FString& Label);

	/** Add a tuning row and mark a completed playtest step using the visual controls. */
	bool AddExample();

	/** Select an existing phrase and open its Unreal reference picker from the link form. */
	bool BeginMember(bool bFunction);

	/** Insert a heading and an illustration after the link edits have committed. */
	bool AddContent();

	/** Change an existing reference using the same form as Ctrl+K. */
	bool LinkMode();

	/** Capture typed revisions of a fenced diagram before the renderer finishes. */
	bool Diagram(int32 StartLine, int32 EndLine);

	TSharedRef<SMDHarborWindow> Hub;
	TSharedRef<FMDHarborService> Service;
	FCapture Capture;
	bool bJapanese;
	TSharedPtr<SWindow> AssetWindow;
	FGetCurrentSelectionDelegate Selection;
	FSyncToAssetsDelegate SyncSelection;
	mutable double NextFrameCheck = 0.;
	mutable int32 FrameChecks = 0;
	mutable TOptional<uint32> LastDiagram;
	mutable TOptional<uint32> PreviousRevision;
};

#endif // WITH_DEV_AUTOMATION_TESTS
