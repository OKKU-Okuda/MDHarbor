/** @file Consistent, localization-independent glyphs for block insertion and contextual actions. */
#pragma once

#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Controls/SMDHarborIcon.h"

namespace MDHarborBlockIcons
{
	/** Use the same symbol for a given block in the insert menu and slash palette. */
	inline EMDHarborIcon ForBlock(EMDHarborMarkdownBlockType Type)
	{
		using EType = EMDHarborMarkdownBlockType;
		using EIcon = EMDHarborIcon;
		switch (Type)
		{
		case EType::Heading: return EIcon::Heading;
		case EType::Paragraph: return EIcon::Paragraph;
		case EType::BulletList: return EIcon::List;
		case EType::NumberedList: return EIcon::NumberedList;
		case EType::CheckList: return EIcon::Checklist;
		case EType::Table: return EIcon::Table;
		case EType::SpecLink: return EIcon::Document;
		case EType::AssetLink: return EIcon::Asset;
		case EType::LinkCard: return EIcon::Link;
		case EType::Image: return EIcon::Image;
		case EType::Video: return EIcon::Video;
		case EType::Footnote: return EIcon::Book;
		case EType::CodeBlock:
		case EType::HtmlBlock: return EIcon::Code;
		case EType::Note: return EIcon::Info;
		case EType::HorizontalRule: return EIcon::Minus;
		case EType::Details: return EIcon::Right;
		case EType::Blockquote: return EIcon::Quote;
		default: return EIcon::Plus;
		}
	}

	/** Distinguish destructive actions and expose each operation's effect at a glance. */
	inline EMDHarborIcon ForAction(EMDHarborMarkdownElementAction Action)
	{
		using EAction = EMDHarborMarkdownElementAction;
		using EIcon = EMDHarborIcon;
		switch (Action)
		{
		case EAction::Copy:
		case EAction::Duplicate: return EIcon::Copy;
		case EAction::Cut: return EIcon::Cut;
		case EAction::Delete:
		case EAction::DeleteTableLastRow:
		case EAction::DeleteTableLastColumn: return EIcon::Trash;
		case EAction::InsertParagraphAfter:
		case EAction::AddListLine: return EIcon::Plus;
		case EAction::ConvertToParagraph: return EIcon::Paragraph;
		case EAction::ConvertToHeading: return EIcon::Heading;
		case EAction::ConvertToBulletList: return EIcon::List;
		case EAction::ConvertToNumberedList: return EIcon::NumberedList;
		case EAction::ConvertToCheckList:
		case EAction::ToggleAllCheckListItems: return EIcon::Checklist;
		case EAction::IncreaseHeadingLevel: return EIcon::Up;
		case EAction::DecreaseHeadingLevel: return EIcon::Down;
		case EAction::AddTableRow: return EIcon::InsertRow;
		case EAction::AddTableColumn: return EIcon::InsertColumn;
		case EAction::SetTextAlignLeft:
		case EAction::SetMediaAlignLeft: return EIcon::AlignLeft;
		case EAction::SetTextAlignCenter:
		case EAction::SetMediaAlignCenter: return EIcon::AlignCenter;
		case EAction::SetTextAlignRight:
		case EAction::SetMediaAlignRight: return EIcon::AlignRight;
		case EAction::SetNoteInfo: return EIcon::Info;
		case EAction::SetNoteWarn:
		case EAction::SetNoteAlert: return EIcon::Warning;
		case EAction::ToggleDetailsOpen: return EIcon::Right;
		case EAction::SetMediaWidth25:
		case EAction::SetMediaWidth50:
		case EAction::SetMediaWidth75:
		case EAction::SetMediaWidth100:
		case EAction::SetTableSizeAuto: return EIcon::Expand;
		default: return EIcon::Edit;
		}
	}
}
