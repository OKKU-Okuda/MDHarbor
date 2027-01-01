/** @file Navigate headings, inspect diagram constraints and locate tasks through the editor's Markdown model. */
#include "Structure/MDHarborStructureToolset.h"

#include "Library/MDHarborMcpLibrary.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/MDHarborMermaid.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Structure/MDHarborStructure.h"

namespace MDHarborMcpStructure
{
	using EKind = EMDHarborMarkdownBlockType;

	/** Use stable, locale-independent names even when the editor menu is translated. */
	static const TCHAR* KindName(EKind Type)
	{
		switch (Type)
		{
		case EKind::Paragraph: return TEXT("paragraph");
		case EKind::Heading: return TEXT("heading");
		case EKind::BulletList: return TEXT("bullets");
		case EKind::NumberedList: return TEXT("numbered");
		case EKind::CheckList: return TEXT("tasks");
		case EKind::Table: return TEXT("table");
		case EKind::Image: return TEXT("image");
		case EKind::Video: return TEXT("video");
		case EKind::AssetLink: return TEXT("assetLink");
		case EKind::SpecLink: return TEXT("documentLink");
		case EKind::CodeBlock: return TEXT("code");
		case EKind::Blockquote: return TEXT("quote");
		case EKind::HorizontalRule: return TEXT("divider");
		case EKind::Note: return TEXT("note");
		case EKind::Details: return TEXT("details");
		case EKind::Footnote: return TEXT("footnote");
		case EKind::LinkCard: return TEXT("webLink");
		case EKind::HtmlBlock: return TEXT("html");
		default: return TEXT("unknown");
		}
	}

	/** Mixed lists use the root marker as their block type. Every row has an independent marker. */
	static bool IsList(EKind Type)
	{
		return Type == EKind::BulletList || Type == EKind::NumberedList || Type == EKind::CheckList;
	}

	/** Return the exact block span, keeping heading section ends separate from the heading marker itself. */
	static TSharedRef<FJsonObject> DescribeBlock(const FSnapshot& Sheet, int32 Index, const FString& Language)
	{
		const FMDHarborMarkdownBlock& Block = Sheet.Blocks[Index];
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("block"), Index);
		Row->SetNumberField(TEXT("parentHeading"), Sheet.Parents[Index]);
		Row->SetStringField(TEXT("kind"), KindName(Block.Type));
		Row->SetNumberField(TEXT("line"), Sheet.LineAt(Block.SourceStartOffset));
		Row->SetNumberField(TEXT("endLine"), Sheet.LineAt(Block.SourceEndOffset));
		Row->SetNumberField(TEXT("start"), Block.SourceStartOffset);
		Row->SetNumberField(TEXT("end"), Block.SourceEndOffset);
		if (Block.Type == EKind::Heading)
		{
			Row->SetNumberField(TEXT("level"), Block.HeadingLevel);
			Row->SetNumberField(TEXT("sectionEnd"), Sheet.SectionEnds[Index]);
			Row->SetStringField(TEXT("title"), Block.Text);
		}
		else if (Block.Type == EKind::Table)
		{
			const FIntPoint Bounds = TableSize(Block);
			Row->SetNumberField(TEXT("rows"), Bounds.Y);
			Row->SetNumberField(TEXT("columns"), Bounds.X);
			Row->SetNumberField(TEXT("merges"), Block.TableModel.Merges.Num());
			Row->SetStringField(TEXT("format"), Block.TableModel.bPreferHtml ? TEXT("html") : TEXT("pipe"));
		}
		else if (Block.Type == EKind::CodeBlock)
		{
			Row->SetStringField(TEXT("language"), Language);
			const bool bDiagram = MDHarborMermaid::IsLanguage(Language);
			Row->SetBoolField(TEXT("mermaid"), bDiagram);
			if (bDiagram)
			{
				// This checks the editor's preview policy without spinning up a browser or claiming syntax validity.
				const FText Problem = MDHarborMermaid::Validate(Block.Text);
				Row->SetBoolField(TEXT("previewAllowed"), Problem.IsEmpty());
				if (!Problem.IsEmpty())
				{
					Row->SetStringField(TEXT("previewError"), Problem.ToString());
				}
			}
		}
		else if (IsList(Block.Type))
		{
			Row->SetNumberField(TEXT("items"), Block.Lines.Num());
		}
		else if (Block.Type == EKind::Details)
		{
			Row->SetStringField(TEXT("title"), Block.LinkTarget);
		}
		else if (Block.Type == EKind::AssetLink || Block.Type == EKind::SpecLink)
		{
			Row->SetStringField(TEXT("target"), Block.LinkTarget);
			Row->SetStringField(TEXT("caption"), Block.Text);
		}
		return Row;
	}
}

/** Filter the parsed model, retaining the original block numbers across pages and filters. */
FString UMDHarborStructureToolset::Outline(const FMDHarborStructureSource& Source, const FString& Filter,
	int32 Offset, int32 Limit)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::McpOutline);

	using namespace MDHarborMcp;
	using namespace MDHarborMcpStructure;
	if (!IsPage(Offset, Limit) || Filter.Len() > 32)
	{
		return Fail(TEXT("Invalid page or filter."));
	}
	const FString Mode = Filter.TrimStartAndEnd().ToLower();
	if (Mode != TEXT("all") && Mode != TEXT("headings") && Mode != TEXT("lists")
		&& Mode != TEXT("tables") && Mode != TEXT("diagrams"))
	{
		return Fail(TEXT("Filter by all, headings, lists, tables or diagrams."));
	}
	FString Error;
	FSnapshot Sheet;
	if (!Sheet.Read(Source, Error))
	{
		return Fail(Error);
	}
	FMDHarborResultPage PageRange{Offset, Limit};
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (int32 Index = 0; Index < Sheet.Blocks.Num(); ++Index)
	{
		const FMDHarborMarkdownBlock& Block = Sheet.Blocks[Index];
		if ((Mode == TEXT("headings") && Block.Type != EKind::Heading)
			|| (Mode == TEXT("lists") && !IsList(Block.Type))
			|| (Mode == TEXT("tables") && Block.Type != EKind::Table)
			|| (Mode == TEXT("diagrams") && Block.Type != EKind::CodeBlock))
		{
			continue;
		}
		FString Language;
		if (Block.Type == EKind::CodeBlock)
		{
			Language = MDHarborMarkdownEditor::ParseCodeFenceInfo(Block.LinkTarget).LanguageId;
			if (Mode == TEXT("diagrams") && !MDHarborMermaid::IsLanguage(Language))
			{
				continue;
			}
		}
		if (PageRange.IncludeNext())
		{
			Rows.Add(MakeShared<FJsonValueObject>(DescribeBlock(Sheet, Index, Language)));
		}
	}
	return EncodeRows(MoveTemp(Rows), Offset, PageRange.Total, Sheet.Result());
}

/** Return a page of original Markdown, including spacing and line endings before the next peer heading. */
FString UMDHarborStructureToolset::ReadSection(const FMDHarborStructureSource& Source, int32 Block,
	bool bBlockOnly, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	using namespace MDHarborMcpStructure;
	if (Block < 0 || Offset < 0 || Limit < 1 || Limit > MaxSourceLength)
	{
		return Fail(TEXT("Invalid block or Markdown page."));
	}
	FString Error;
	FSnapshot Sheet;
	if (!Sheet.Read(Source, Error))
	{
		return Fail(Error);
	}
	if (!Sheet.Blocks.IsValidIndex(Block))
	{
		return Fail(TEXT("Unknown block. Use Outline first."));
	}
	const FMDHarborMarkdownBlock& Entry = Sheet.Blocks[Block];
	const int32 Start = Entry.SourceStartOffset;
	const int32 End = bBlockOnly ? Entry.SourceEndOffset : Sheet.SectionEnds[Block];
	const TSharedRef<FJsonObject> Reply = Sheet.Result();
	if (!MDHarborMcpLibrary::TextPage(Sheet.Text.Mid(Start, End - Start), Offset, Limit, Reply))
	{
		return Fail(TEXT("Invalid section page. Keep Unicode characters intact."));
	}
	Reply->SetNumberField(TEXT("block"), Block);
	Reply->SetNumberField(TEXT("start"), Start);
	Reply->SetNumberField(TEXT("end"), End);
	Reply->SetNumberField(TEXT("line"), Sheet.LineAt(Start));
	Reply->SetNumberField(TEXT("parentHeading"), Sheet.Parents[Block]);
	return Encode(Reply);
}

/** Report checkboxes in mixed and nested lists without treating fenced examples as tasks. */
FString UMDHarborStructureToolset::ListTasks(const FMDHarborStructureSource& Source, bool bOpenOnly,
	int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	using namespace MDHarborMcpStructure;
	if (!IsPage(Offset, Limit))
	{
		return Fail(TEXT("Invalid task page."));
	}
	FString Error;
	FSnapshot Sheet;
	if (!Sheet.Read(Source, Error))
	{
		return Fail(Error);
	}
	FMDHarborResultPage PageRange{Offset, Limit};
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (int32 Index = 0; Index < Sheet.Blocks.Num(); ++Index)
	{
		const FMDHarborMarkdownBlock& Block = Sheet.Blocks[Index];
		if (!IsList(Block.Type))
		{
			continue;
		}
		const int32 First = Sheet.LineAt(Block.SourceStartOffset);
		const bool bLinePerItem = Sheet.LineAt(Block.SourceEndOffset) - First + 1 == Block.Lines.Num();
		for (int32 Item = 0; Item < Block.Lines.Num(); ++Item)
		{
			const FMDHarborListItem Info = Block.ListItems.IsValidIndex(Item) ? Block.ListItems[Item] : FMDHarborListItem{Block.Type};
			const bool bChecked = Block.CheckedStates.IsValidIndex(Item) && Block.CheckedStates[Item];
			if (Info.Type != EKind::CheckList || (bOpenOnly && bChecked) || !PageRange.IncludeNext())
			{
				continue;
			}
			const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
			Row->SetNumberField(TEXT("block"), Index);
			Row->SetNumberField(TEXT("parentHeading"), Sheet.Parents[Index]);
			Row->SetNumberField(TEXT("item"), Item);
			Row->SetNumberField(TEXT("depth"), Info.Depth);
			Row->SetBoolField(TEXT("checked"), bChecked);
			Row->SetStringField(TEXT("text"), Block.Lines[Item]);
			Row->SetNumberField(TEXT("line"), bLinePerItem ? First + Item : First);
			// Aligned HTML lists can have several items on one line. Only offer a patch anchor for literal Markdown.
			MDHarborList::FMarker Marker;
			if (bLinePerItem && MDHarborList::ReadMarker(Sheet.Line(First + Item), Marker) && Marker.Check != INDEX_NONE)
			{
				const int32 Position = Sheet.StartOfLine(First + Item) + Marker.Check;
				Row->SetNumberField(TEXT("checkOffset"), Position);
				Row->SetStringField(TEXT("checkText"), Sheet.Text.Mid(Position, 1));
			}
			Rows.Add(MakeShared<FJsonValueObject>(Row));
		}
	}
	return EncodeRows(MoveTemp(Rows), Offset, PageRange.Total, Sheet.Result());
}
