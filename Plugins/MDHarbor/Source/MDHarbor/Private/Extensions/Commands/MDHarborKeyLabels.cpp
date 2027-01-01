/** @file MDHarborKeyLabels.cpp
 * Shared localized names for keyboard actions. Key combinations are appended at presentation time.
 */
#include "Extensions/Commands/MDHarborKeys.h"
#include "Markdown/Inline/MDHarborTextTags.h"

#define LOCTEXT_NAMESPACE "MDHarborShortcuts"

namespace MDHarborKeys
{
	/** Keep the workspace, table ranges, context menus and floating bar on identical tokens. */
	const TCHAR* InlineMarker(EAction Action)
	{
		switch (Action)
		{
		case EAction::Bold: return TEXT("**");
		case EAction::Italic: return TEXT("*");
		case EAction::Underline: return MDHarborInline::Format::Underline;
		case EAction::Strike: return TEXT("~~");
		case EAction::InlineCode: return TEXT("`");
		case EAction::Highlight: return MDHarborInline::Format::Highlight;
		case EAction::ClearFormat: return MDHarborInline::Format::Clear;
		default: return nullptr;
		}
	}

	/** Use the same text identity as the command when an existing label describes it exactly. */
	FText Label(EAction Action)
	{
		switch (Action)
		{
		case EAction::Guide: return NSLOCTEXT("SMDHarborWindow", "HelpMenu", "Quick guide");
		case EAction::Rename: return NSLOCTEXT("SMDHarborWindow", "ContextRename", "Rename");
		case EAction::Reload: return LOCTEXT("Reload", "Reload from disk");
		case EAction::Preferences: return NSLOCTEXT("MDHarborWindowLayout", "PreferencesTip", "Preferences and extensions");
		case EAction::QuickOpen: return NSLOCTEXT("MDHarborWindowLayout", "QuickOpen", "Open document or sheet");
		case EAction::QuickPreview: return NSLOCTEXT("MDHarborPreview", "Title", "Quick preview");
		case EAction::StartEdit: return NSLOCTEXT("MDHarborWindowLayout", "StartTip", "Edit this sheet");
		case EAction::Save: return NSLOCTEXT("MDHarborWindowLayout", "Save", "Save");
		case EAction::Back: return NSLOCTEXT("MDHarborPreferences", "Back", "Back");
		case EAction::Forward: return LOCTEXT("Forward", "Forward");
		case EAction::PreviousSheet: return LOCTEXT("PreviousSheet", "Previous sheet");
		case EAction::NextSheet: return LOCTEXT("NextSheet", "Next sheet");
		case EAction::Library: return NSLOCTEXT("SMDHarborWindow", "HelpLibrary", "Toggle document list");
		case EAction::Focus: return NSLOCTEXT("SMDHarborWindow", "HelpFocus", "Toggle focus mode");
		case EAction::Outline: return LOCTEXT("Outline", "Toggle outline and related items");
		case EAction::Assets: return NSLOCTEXT("SMDHarborWindow", "GuidePick", "Choose an asset to insert");
		case EAction::PageWidth: return NSLOCTEXT("SMDHarborWindow", "ExpandPage", "Fit page to window");
		case EAction::ZoomIn: return LOCTEXT("ZoomIn", "Zoom in");
		case EAction::ZoomOut: return LOCTEXT("ZoomOut", "Zoom out");
		case EAction::ZoomReset: return LOCTEXT("ZoomReset", "Reset zoom");
		case EAction::Source: return NSLOCTEXT("SMDHarborWindow", "HelpSource", "Toggle source view");
		case EAction::Split: return NSLOCTEXT("MDHarborWorkspaceBar", "Split", "Source and preview");
		case EAction::Find: return LOCTEXT("Find", "Find in sheet");
		case EAction::Replace: return LOCTEXT("Replace", "Replace");
		case EAction::FindDocument: return NSLOCTEXT("SMDHarborWindow", "CurrentSpecSearchTitle", "Search document");
		case EAction::FindNext: return LOCTEXT("FindNext", "Next match");
		case EAction::FindPrevious: return LOCTEXT("FindPrevious", "Previous match");
		case EAction::Undo: return LOCTEXT("Undo", "Undo");
		case EAction::Redo: return LOCTEXT("Redo", "Redo");
		case EAction::Bold: return LOCTEXT("Bold", "Bold");
		case EAction::Italic: return LOCTEXT("Italic", "Italic");
		case EAction::Underline: return LOCTEXT("Underline", "Underline");
		case EAction::Highlight: return LOCTEXT("Highlight", "Highlight");
		case EAction::ClearFormat: return LOCTEXT("ClearFormat", "Clear formatting");
		case EAction::Strike: return NSLOCTEXT("SMDHarborWindow", "GuideStrike", "Strikethrough");
		case EAction::InlineCode: return NSLOCTEXT("MDHarborSelection", "Code", "Inline code");
		case EAction::Link: return LOCTEXT("Link", "Add or edit link");
		case EAction::Unlink: return NSLOCTEXT("MDHarborProseCommands", "Unlink", "Remove link");
		case EAction::Paragraph: return NSLOCTEXT("MDHarborMarkdownElements", "ParagraphElement", "Paragraph");
		case EAction::Heading1: return NSLOCTEXT("SMDHarborMarkdownEditor", "SlashH1", "Heading 1");
		case EAction::Heading2: return NSLOCTEXT("MDHarborWorkspaceBar", "HeadingTip", "Heading 2");
		case EAction::Heading3: return NSLOCTEXT("SMDHarborMarkdownEditor", "SlashH3", "Heading 3");
		case EAction::Numbered: return LOCTEXT("Numbered", "Toggle numbered list");
		case EAction::Bulleted: return LOCTEXT("Bulleted", "Toggle bulleted list");
		case EAction::Checklist: return LOCTEXT("Checklist", "Toggle checklist");
		case EAction::PastePlain: return LOCTEXT("PastePlain", "Paste without linking");
		case EAction::CopyMarkdown: return NSLOCTEXT("MDHarborProseCommands", "Markdown", "Copy Markdown");
		case EAction::Duplicate: return LOCTEXT("Duplicate", "Duplicate below");
		case EAction::MoveUp: return NSLOCTEXT("MDHarborTableBands", "MoveUp", "Move up");
		case EAction::MoveDown: return NSLOCTEXT("MDHarborTableBands", "MoveDown", "Move down");
		case EAction::DeleteSelection: return LOCTEXT("DeleteSelection", "Delete selection");
		case EAction::GoToCell: return LOCTEXT("GoToCell", "Go to cell or range");
		case EAction::SelectTable: return NSLOCTEXT("MDHarborTableTools", "SelectAll", "Select entire table");
		case EAction::AddRow: return NSLOCTEXT("MDHarborTableBands", "Below", "Insert 1 row below");
		case EAction::AfterTable: return NSLOCTEXT("SMDHarborWindow", "GuideExit", "Add a paragraph below the table");
		case EAction::InsertTableColumn: return NSLOCTEXT("MDHarborTableBands", "Right", "Insert 1 column right");
		case EAction::InsertTableContent: return NSLOCTEXT("SMDHarborMarkdownEditor", "InsertCellContent", "Add content to cell");
		default:
			// Context-specific keys such as Enter and Tab always provide their own description.
			return FText::GetEmpty();
		}
	}

	/** Join the standard name with the current binding for the active platform. */
	FText Tip(EAction Action)
	{
		return Tip(Action, Label(Action));
	}

	/** Keep both commands readable in narrow hover cards. */
	FText Pair(EAction First, EAction Second)
	{
		return FText::Format(INVTEXT("{0}\n{1}"), Tip(First), Tip(Second));
	}
}

#undef LOCTEXT_NAMESPACE
