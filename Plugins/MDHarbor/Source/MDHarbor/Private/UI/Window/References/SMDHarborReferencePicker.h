/** @file Search and insert Unreal type, asset and reflected member references. */
#pragma once

#include "Integrations/References/MDHarborReflection.h"
#include "UI/Controls/MDHarborPicker.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SEditableTextBox;
class SBox;

/** Browse owners, members and optional parameter lists without retaining live object pointers. */
class MDHARBOR_API SMDHarborReferencePicker final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborReferencePicker) {}
		/** Select the initial owner or member filter from the invoking command. */
		SLATE_ARGUMENT(FString, Mode)
		/** Optional canonical owner from a specific Content Browser selection. */
		SLATE_ARGUMENT(FString, InitialOwner)
		/** Apply one validated Markdown link to the original editing position. */
		SLATE_EVENT(FMDHarborReferencePicked, OnPicked)
	SLATE_END_ARGS()

	/** Build the picker before scheduling the first registry query. */
	void Construct(const FArguments& InArgs);

	/** Give the host an input target when its popup is placed. */
	TSharedPtr<SWidget> InitialFocus() const;

	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	friend class FMDHarborParameterPickerTest;
	friend class FMDHarborShowcaseCapture;

	using FInfo = FMDHarborReferenceInfo;
	using FItem = TSharedPtr<FInfo>;

	/** Owners and members have separate scope groups and retain independent selections. */
	enum class EScope : uint8 { All, Native, Assets, Properties, Functions, Parameters };

	/** Make the active owner or initial slash mode visible in the title. */
	FText Title() const;
	/** Build the appropriate segmented filters for this page. */
	TSharedRef<SWidget> BuildScopes();
	/** Create a single radio-style filter that leaves focus in the search field. */
	TSharedRef<SWidget> ScopeButton(EScope Value, const FText& Label);
	/** Describe one result using metadata already copied into the search snapshot. */
	TSharedRef<ITableRow> BuildRow(FItem Item, const TSharedRef<STableViewBase>& OwnerTable);
	/** Defer registry searches, but filter a selected owner's in-memory members immediately. */
	void QueryChanged(const FText& Value);
	/** Commit only an Enter accepted by the text input, including IME handling. */
	void CommitQuery(const FText& Value, ETextCommit::Type Reason);
	/** Move the active result without moving the typing focus out of the query. */
	FReply Navigate(const FGeometry&, const FKeyEvent& Event);
	/** Run at most one pending game-thread registry query after a typing pause. */
	EActiveTimerReturnType SearchTick(double Time, float Delta);
	/** Read metadata for matching owners or filter the selected owner's member snapshot. */
	void Refresh();
	/** Restore a prior owner selection or select the first matching row. */
	void Select(int32 Index);
	/** Read member metadata for the current owner without retaining UObject pointers. */
	void ReadMembers();
	/** Inspect a single visible function and keep the previous query for Back. */
	FReply ShowParameters(FItem Item);
	/** Enter the selected owner, or commit a chosen type or member. */
	void Activate(FItem Item);
	/** Resolve the selected destination once more before notifying the editor. */
	void Insert(const FMDHarborReference& Reference);
	/** Keep the query and selection intact when leaving the member pane. */
	FReply Back();
	/** Close the popup without changing the document. */
	FReply Close();
	/** Set a previously saved query without scheduling a redundant refresh. */
	void RestoreQuery(const FString& Value);

	FMDHarborReferencePicked OnPicked; /**< One-shot editor completion. */
	TSharedPtr<SEditableTextBox> Search; /**< Input shared by the two stages. */
	TSharedPtr<SBox> Scopes; /**< Current filter group. */
	TSharedPtr<SListView<FItem>> List; /**< Virtualized results with keyboard selection. */
	TArray<FItem> Rows; /**< Visible results in display order. */
	TArray<FItem> Members; /**< Snapshot for the selected owner, built on demand. */
	FItem Owner; /**< Selected object while browsing its members. */
	FItem SelectedFunction; /**< Member to restore when returning from its pins. */
	TArray<FItem> Pins; /**< Only the selected function's visible input, output and return rows. */
	FString MemberQuery; /**< Preserve an independent search while browsing parameters. */
	EScope OwnerScope = EScope::All; /**< Current owner source filter. */
	EScope MemberScope = EScope::All; /**< Current property or function filter. */
	bool bFixedOwner = false; /**< A direct member action cannot switch to another owner. */
	bool bLibrary = false; /**< Select a target for a library action before opening an editor. */
	bool bTypeOnly = false; /**< The class command inserts the selected owner directly. */
	bool bRestoring = false; /**< Suppress callbacks during programmatic input changes. */
	bool bPending = false; /**< The current owner query has not run yet. */
	bool bTimerActive = false; /**< A deferred registry search is already scheduled. */
	double SearchDue = 0.; /**< First permitted time for the pending registry search. */
	FString Query; /**< Text currently shown in the search field. */
	FString OwnerQuery; /**< Query to restore when navigating back. */
	FText ResultCount; /**< Cached count or search status. */
	FText Failure; /**< Resolution error for a stale or unavailable member. */
	FText MemberError; /**< Failure encountered while reading the selected owner's members. */
};
