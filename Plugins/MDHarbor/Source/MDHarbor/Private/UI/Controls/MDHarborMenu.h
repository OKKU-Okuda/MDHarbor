/** @file Small, lazily built command menus shared by MDHarbor surfaces. */
#pragma once

#include "Framework/Commands/UIAction.h"
#include "UI/Controls/SMDHarborIcon.h"

class IMenu;

/** Present commands, in-place detail views and contextual controls on a single popup surface. */
class FMDHarborMenu
{
public:
	/** Build a secondary view only when the user opens it. */
	using FPanel = TDelegate<TSharedRef<SWidget>()>;

	/** Add a command. Only show a shortcut already handled by the caller. */
	void Add(EMDHarborIcon Icon, const FText& Label, const FText& Tooltip, FUIAction Action,
		const FText& Shortcut = FText::GetEmpty());

	/** Open a contextual panel in this menu, with a back action to return to the trigger. */
	void AddPanel(EMDHarborIcon Icon, const FText& Label, FPanel MakeContent,
		const FText& Tooltip = FText::GetEmpty(), const FText& Shortcut = FText::GetEmpty());

	/** Add a non-command element such as a block settings form. */
	void AddWidget(TSharedRef<SWidget> Content);

	/** Introduce a translated group of related commands. */
	void AddSection(const FText& Label);

	/** Place a visual divider before the next command, ignoring repeated and trailing requests. */
	void AddSeparator();

	/** Check a captured context before opening a panel or executing a deferred command. */
	TSharedRef<SWidget> MakeWidget(TFunction<bool()> IsContextCurrent = {});

	/** Present an already styled menu in the owner's window, optionally retaining the current input. */
	static TSharedPtr<IMenu> OpenContext(const TSharedRef<SWidget>& Owner, const TSharedRef<SWidget>& Content,
		FVector2D Screen, bool bFocusMenu = true);

	/** Open a field menu without committing a rename or a pending numeric edit on focus loss. */
	static FReply OpenForField(const TSharedRef<SWidget>& Field, const TSharedRef<SWidget>& Menu, FVector2D Screen, int32 UserIndex);

	/** Return an active editing field only for commands clicked inside its own open popup. */
	static TSharedPtr<SWidget> RetainedFieldForPress(const FPointerEvent& Event);

	/** Forward navigation only while this user's focused field owns an editing popup. */
	static bool RoutePopupKey(const FKeyEvent& Event);

private:
	friend class SMDHarborMenu;

	/** A menu snapshots labels, while enablement and check state remain live. */
	struct FEntry
	{
		EMDHarborIcon Icon = EMDHarborIcon::None; /**< Leading symbol, replaced by a check when active. */
		FText Label; /**< Translated action title. */
		FText Tooltip; /**< Additional context for this action. */
		FUIAction Action; /**< Execution, enablement and checked-state bindings. */
		FText Shortcut; /**< Optional trailing keyboard shortcut. */
		FPanel Panel; /**< Optional factory for an in-place view. */
		TSharedPtr<SWidget> Content; /**< Optional full-width row in place of a command. */
		bool bDivider = false; /**< Separate this row from the preceding group. */
	};

	/** Allocate a row and consume a deferred divider, if present. */
	FEntry& Append();

	TArray<FEntry> Entries; /**< Rows in display order including headings and custom contents. */
	bool bPendingDivider = false; /**< Apply the next divider only if another row is added. */
};
