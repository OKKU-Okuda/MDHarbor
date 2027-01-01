/** @file Document, sheet, asset and web links with editable labels and destinations. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/Links/MDHarborLink.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "UI/Links/SMDHarborReferenceLabel.h"
#include "UI/Links/SMDHarborWebCard.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "InputCoreTypes.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Widgets/SNullWidget.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Window/References/MDHarborReferenceView.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	namespace MDHarborMarkdownLinkElementsPrivate
	{
		/** Compare an internal link scheme independently of case. */
		static bool StartsWithScheme(const FString& Target, const FString& Scheme)
		{
			return Target.StartsWith(Scheme, ESearchCase::IgnoreCase);
		}

		/** Show document and sheet destinations without their internal scheme prefixes. */
		static FString MakeReadableLinkTarget(const FString& Target)
		{
			if (StartsWithScheme(Target, TEXT("ueasset:")))
			{
				return Target.Mid(8);
			}
			if (const int32 Prefix = MDHarborSyntax::SpecLength(Target))
			{
				return FText::Format(NSLOCTEXT("MDHarbor", "DocumentTarget", "Document   {0}"), FText::FromString(Target.Mid(Prefix))).ToString();
			}
			if (const int32 Prefix = MDHarborSyntax::SheetLength(Target))
			{
				return FText::Format(NSLOCTEXT("MDHarbor", "SheetTarget", "Sheet   {0}"), FText::FromString(Target.Mid(Prefix))).ToString();
			}
			return Target;
		}

		/** Prefer a meaningful label while accepting older path-only names. */
		static FString MakeLinkPropertyDisplayName(const FString& Label, const FString& Target)
		{
			FString CleanLabel = Label.TrimStartAndEnd();
			if (StartsWithScheme(Target, TEXT("ueasset:")))
			{
				CleanLabel.RemoveFromStart(TEXT("Asset:"), ESearchCase::IgnoreCase);
				CleanLabel.TrimStartAndEndInline();
				if (CleanLabel.IsEmpty())
				{
					if (const TOptional<FMDHarborReference> Ref = FMDHarborReference::Parse(Target))
					{
						return Ref->Label();
					}
					return MakeReadableLinkTarget(Target);
				}
				return CleanLabel;
			}
			if (const int32 Prefix = MDHarborSyntax::SpecLength(Target))
			{
				CleanLabel.RemoveFromStart(TEXT("Spec:"), ESearchCase::IgnoreCase);
				CleanLabel.TrimStartAndEndInline();
				return CleanLabel.IsEmpty() ? Target.Mid(Prefix).TrimStartAndEnd() : CleanLabel;
			}
			if (const int32 Prefix = MDHarborSyntax::SheetLength(Target))
			{
				CleanLabel.RemoveFromStart(TEXT("Sheet:"), ESearchCase::IgnoreCase);
				CleanLabel.TrimStartAndEndInline();
				return CleanLabel.IsEmpty() ? Target.Mid(Prefix).TrimStartAndEnd() : CleanLabel;
			}
			return CleanLabel.IsEmpty() ? MakeReadableLinkTarget(Target) : CleanLabel;
		}

		/** Match link type and missing state to the shared icon set. */
		static EMDHarborIcon LinkIcon(const FString& Target, bool bMissing, const TOptional<FMDHarborReference>& Ref)
		{
			if (bMissing)
			{
				return EMDHarborIcon::Warning;
			}
			if (Ref)
			{
				if (Ref->Kind == EMDHarborReferenceKind::Property)
				{
					return EMDHarborIcon::Property;
				}
				if (Ref->Kind == EMDHarborReferenceKind::Function)
				{
					return EMDHarborIcon::Function;
				}
				if (Ref->Kind == EMDHarborReferenceKind::Parameter)
				{
					return EMDHarborIcon::Pin;
				}
				if (Ref->IsNative())
				{
					return EMDHarborIcon::Type;
				}
			}
			if (StartsWithScheme(Target, TEXT("ueasset:")))
			{
				return EMDHarborIcon::Asset;
			}
			if (MDHarborSyntax::SpecLength(Target))
			{
				return EMDHarborIcon::Document;
			}
			if (MDHarborSyntax::SheetLength(Target))
			{
				return EMDHarborIcon::Sheets;
			}
			return EMDHarborIcon::Link;
		}

	}

	using namespace MDHarborMarkdownLinkElementsPrivate;

	/** Create a link element with a display label and an initial destination. */
	FLinkElement::FLinkElement(const FText& InDisplayName, const FString& InDefaultTarget)
		: FNamedElement(InDisplayName)
		, DefaultTarget(InDefaultTarget)
	{
	}

	/** Serialize this element as Markdown. */
	FString FLinkElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Compose a labeled Markdown link.
		if (Block.Text.IsEmpty() && Block.LinkTarget.IsEmpty())
		{
			return FString();
		}
		const FString Address = FMDHarborLink::FormatDestination(Block.LinkTarget, Block.LinkFormat);
		FString Link = FString::Printf(TEXT("[%s](%s)"), *Block.Text, *Address);
		if (Block.bReferenceCard)
		{
			Link += TEXT(" ");
			Link += MDHarborWebLink::CardMarker;
		}
		return Link;
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FLinkElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.LinkTarget = DefaultTarget;
		// The toolbar and /linkcard explicitly request a card, even if the author omits its caption.
		Block.bReferenceCard = Type == EMDHarborMarkdownBlockType::LinkCard;
		return Block;
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FLinkElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Exclude internal reference controls from inline formatting.
		return Block.Type != EMDHarborMarkdownBlockType::SpecLink && Block.Type != EMDHarborMarkdownBlockType::AssetLink
			&& Block.Type != EMDHarborMarkdownBlockType::LinkCard;
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FLinkElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Test whether the link contains any authored content.
		return FStringView(Block.Text).TrimStart().IsEmpty() && FStringView(Block.LinkTarget).TrimStart().IsEmpty();
	}

	/** Extract the primary text to preserve when converting to another element. */
	FString FLinkElement::GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const
	{
		// Choose the text retained when changing the block type.
		return FStringView(Block.Text).TrimStart().IsEmpty() ? Block.LinkTarget : Block.Text;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FLinkElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Build navigation, renaming and target replacement controls for an internal link.
		const FMDHarborMarkdownBlock& Block = Editor.Blocks[BlockIndex];
		const FString Target = Block.LinkTarget;
		const bool bMissing = Target.IsEmpty() || Editor.IsLinkTargetBroken(Target);
		const bool bWeb = Block.Type == EMDHarborMarkdownBlockType::LinkCard;
		const bool bAsset = Block.Type == EMDHarborMarkdownBlockType::AssetLink;
		const TOptional<FMDHarborReference> Ref = bAsset ? FMDHarborReference::Parse(Target) : TOptional<FMDHarborReference>();
		const bool bNative = Ref && Ref->IsNative();
		const FMDHarborReferenceInfo Info = Ref && !bMissing ? FMDHarborReflection::DescribeForDisplay(*Ref) : FMDHarborReferenceInfo();
		const FLinearColor Accent = bMissing ? MDHarborStyle::Draft : MDHarborStyle::Accent;
		const FString Caption = bWeb ? Block.Text : MDHarborInline::UnescapeLabel(Block.Text);
		const FText Name = FText::FromString(bWeb && (Caption.IsEmpty() || Caption == Target)
			? MDHarborWebLink::SuggestTitle(Target) : MakeLinkPropertyDisplayName(Caption, Target));
		const auto Format = [Display = FText::FromString(Info.DisplayName), Identifier = Ref ? Ref->Label() : FString()](const FText& Authored)
		{
			return MDHarborReferenceView::Caption(Display, Identifier, Authored);
		};
		const bool bTitleButton = (Editor.bReadOnly || bWeb) && !bMissing;
		const TSharedRef<bool> Expanded = MakeShared<bool>(Target.IsEmpty()
			|| (bWeb ? !MDHarborWebLink::IsBare(Block) : Block.bReferenceCard));
		// Keep the member readable even when an author supplied an unrelated custom label.
		FString Detail = bWeb ? MDHarborWebLink::Host(Target) : Ref ? Ref->Path : MakeReadableLinkTarget(Target);
		if (Ref && !Ref->Member.IsEmpty())
		{
			Detail += TEXT("  ·  ") + Ref->Member;
			if (Ref->Kind == EMDHarborReferenceKind::Function)
			{
				Detail += TEXT("()");
			}
			if (Ref->Kind == EMDHarborReferenceKind::Parameter)
			{
				Detail += TEXT("().") + Ref->Parameter;
			}
		}
		const FText Path = FText::FromString(bWeb ? Target : Detail);
		const FText Metadata = Info.Signature.IsEmpty() ? FText::FromString(Block.LinkFormat.TitleText())
			: FText::Join(INVTEXT("   ·   "), MDHarborReferenceView::Kind(Info), FText::FromString(Info.Signature));
		// The renameable title receives pointer events in edit mode. Give it the same target context as prose.
		FText Destination = FText::FromString(Target);
		if (!Metadata.IsEmpty())
		{
			Destination = FText::Join(INVTEXT("\n"), Metadata, Destination);
		}
		if (!Info.DisplayName.IsEmpty())
		{
			Destination = FText::Join(INVTEXT("\n"), Info.Title(), Destination);
		}
		if (bAsset && Ref && Ref->Kind == EMDHarborReferenceKind::Object && !bNative)
		{
			Detail = NSLOCTEXT("MDHarbor", "AssetPrefix", "Asset   ").ToString() + Detail;
		}
		const uint32 Generation = Editor.WidgetGeneration;
		const FOnClicked Open = FOnClicked::CreateSPLambda(&Editor, [&Editor, Target, Generation]()
		{
			if (!Editor.bRebuilding && Generation == Editor.WidgetGeneration)
			{
				Editor.RequestOpenLinkTarget(Target);
			}
			return FReply::Handled();
		});
		const FLinearColor CardColor = MDHarborStyle::Tint(MDHarborStyle::Tools,
			bMissing ? MDHarborStyle::Danger : MDHarborStyle::Accent, .08f);
		const TSharedRef<SBorder> Body = SNew(SBorder)
			.Tag(TEXT("MDHarbor.Reference.Row"))
			.BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor_Lambda([Expanded, CardColor]() { return FSlateColor(*Expanded ? CardColor : FLinearColor::Transparent); })
			.Padding(FMargin(0.f))
			.ToolTipText(Path);
		const FSimpleDelegate Select = Editor.bReadOnly ? FSimpleDelegate() : FSimpleDelegate::CreateSPLambda(&Editor,
			[&Editor, BlockIndex, Generation]()
		{
			if (!Editor.bReadOnly && !Editor.bRebuilding && Generation == Editor.WidgetGeneration
				&& Editor.Blocks.IsValidIndex(BlockIndex) && Editor.PrepareForEditorCommand() && Generation == Editor.WidgetGeneration)
			{
				Editor.MarkEditingBlock(BlockIndex);
			}
		});
		const FOnMDHarborReferenceInline BuildInline = FOnMDHarborReferenceInline::CreateSPLambda(&Editor,
			[&Editor, BlockIndex, Generation, Target, bWeb](const FText& Authored) -> TSharedRef<SMDHarborTextBox>
		{
			if (Editor.WidgetGeneration != Generation || !Editor.Blocks.IsValidIndex(BlockIndex))
			{
				return SNew(SMDHarborTextBox);
			}
			// The same prose renderer owns the chain, reflected names, line wrapping and glyph navigation after a save.
			const FMDHarborMarkdownBlock& Current = Editor.Blocks[BlockIndex];
			const FMDHarborLink Link{bWeb ? Current.Text : Authored.ToString(), Target, Current.LinkFormat};
			const TSharedRef<SMDHarborTextBox> Line = Editor.BuildInlinePreviewText(Link.Markdown(), Editor.BodyFont(),
				Editor.GetBlockTextJustification(BlockIndex));
			Line->bClickOpensLink = Editor.bReadOnly;
			Line->SetTag(TEXT("MDHarbor.Reference.Inline"));
			return Line;
		});
		Body->SetContent(
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(3.f).Visibility_Lambda([Expanded]() { return *Expanded ? EVisibility::Visible : EVisibility::Collapsed; })
				[SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(Accent)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(LinkIcon(Target, bMissing, Ref)).Size(15.f)
				.Visibility_Lambda([Expanded]() { return *Expanded ? EVisibility::Visible : EVisibility::Collapsed; })
				.ColorAndOpacity(FSlateColor(Accent))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Reference.Caption")).ContentPadding(FMargin(0.f))
					.Visibility_Lambda([Expanded, bTitleButton]() { return *Expanded && bTitleButton ? EVisibility::Visible : EVisibility::Collapsed; })
					.ToolTipText(Path).HAlign(HAlign_Left)
					.OnClicked(Open)
					[
						SNew(STextBlock).Text(Format(Name)).Tag(TEXT("MDHarbor.Reference.Title")).ColorAndOpacity(MDHarborStyle::Text)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Font(MDHarborStyle::Font(11, true))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SMDHarborReferenceLabel).Text(Name).Format(Format).Tag(TEXT("MDHarbor.Reference.Label"))
					.Visibility_Lambda([Expanded, bTitleButton]() { return *Expanded && bTitleButton ? EVisibility::Collapsed : EVisibility::Visible; })
					.ReadOnly(Editor.bReadOnly || bWeb)
					.Expanded(Expanded)
					.OnSelect(Select)
					.OnBuildInline(BuildInline)
					.ToolTipText_Lambda([Expanded, bWeb, bReading = Editor.bReadOnly, Path, Destination]()
					{
						if (bReading)
						{
							return Path;
						}
						const FText Rename = MDHarborKeys::Tip(MDHarborKeys::EAction::Rename,
							NSLOCTEXT("MDHarborWorkspace", "PreviewHint", "Double-click to edit"));
						if (*Expanded)
						{
							return Rename;
						}
						const FText Hint = NSLOCTEXT("MDHarborInlineLink", "EditHint", "Ctrl+click to open  ·  Ctrl+K to edit");
						return FText::Join(INVTEXT("\n"), Destination, bWeb ? Hint : FText::Join(INVTEXT("\n"), Hint, Rename));
					})
					.OnStart(FOnMDHarborStartReferenceRename::CreateSPLambda(&Editor,
						[&Editor, BlockIndex, Generation](TSharedRef<SMDHarborReferenceLabel> Label)
					{
						if (Editor.bReadOnly || Editor.bRebuilding || Editor.WidgetGeneration != Generation
							|| !Editor.Blocks.IsValidIndex(BlockIndex) || !Editor.PrepareForEditorCommand()
							|| Editor.WidgetGeneration != Generation)
						{
							return false;
						}
						Editor.MarkEditingBlock(BlockIndex);
						Editor.PendingReferenceLabel = Label;
						Editor.ReferenceLabelGeneration = Generation;
						return true;
					}))
					.OnRename(FOnMDHarborRenameReference::CreateSPLambda(&Editor, [&Editor, BlockIndex, Generation, Target, Name](const FText& Value)
					{
						if (Editor.bReadOnly || Editor.WidgetGeneration != Generation || !Editor.Blocks.IsValidIndex(BlockIndex)
							|| Editor.Blocks[BlockIndex].LinkTarget != Target)
						{
							return Name;
						}
						FString Label = Value.ToString().TrimStartAndEnd();
						if (Label.IsEmpty())
						{
							Label = MakeLinkPropertyDisplayName(FString(), Target);
						}
						FMDHarborMarkdownBlock& Link = Editor.Blocks[BlockIndex];
						const FString Current = MakeLinkPropertyDisplayName(MDHarborInline::UnescapeLabel(Link.Text), Target);
						if (Current.Equals(Label, ESearchCase::CaseSensitive))
						{
							return FText::FromString(Current);
						}
						Link.Text = MDHarborInline::EscapeLabel(Label);
						Editor.NotifyMarkdownChanged(BlockIndex);
						return FText::FromString(MakeLinkPropertyDisplayName(Label, Target));
					}))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Tag(TEXT("MDHarbor.Reference.Metadata"))
					.Visibility_Lambda([Expanded, bEmpty = Metadata.IsEmpty()]()
					{
						return *Expanded && !bEmpty ? EVisibility::Visible : EVisibility::Collapsed;
					})
					.Text(Metadata).ToolTipText(Metadata).Font(MDHarborStyle::Font(10))
					.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Tag(TEXT("MDHarbor.Reference.Path"))
					.Visibility_Lambda([Expanded]() { return *Expanded ? EVisibility::Visible : EVisibility::Collapsed; })
					.Text(FText::FromString(bMissing ? NSLOCTEXT("MDHarbor", "BrokenLinkPrefix", "Broken link   ").ToString() + Detail : Detail))
					.ColorAndOpacity(FSlateColor(Accent)).Font(MDHarborStyle::Font(9))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox).Tag(TEXT("MDHarbor.Reference.Actions"))
				.Visibility_Lambda([Expanded, Owner = Body.ToWeakPtr()]()
				{
					// Keep the hit area and line breaks stable when the pointer moves from the chip to its actions.
					const TSharedPtr<SBorder> Row = Owner.Pin();
					return *Expanded || (Row && (Row->IsHovered() || Row->HasFocusedDescendants()))
						? EVisibility::Visible : EVisibility::Hidden;
				})
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(bWeb ? TEXT("MDHarbor.Card.Open") : TEXT("MDHarbor.Reference.Open")).Icon(EMDHarborIcon::Forward)
					.Visibility(bMissing ? EVisibility::Collapsed : EVisibility::Visible)
					.ToolTipText(FText::Join(INVTEXT(" · "), LOCTEXT("OpenInEditor", "Open"), Path))
					.OnClicked(Open)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Reference.Locate")).Icon(EMDHarborIcon::Search)
					.Visibility(bMissing || !bAsset || bNative ? EVisibility::Collapsed : EVisibility::Visible)
					.ToolTipText(FText::Join(INVTEXT(" · "), LOCTEXT("LocateAsset", "Locate"), LOCTEXT("RevealAssetHelp", "Select in the Content Browser")))
					.OnClicked(FOnClicked::CreateSPLambda(&Editor, [&Editor, Target, Generation]()
					{
						if (!Editor.bRebuilding && Generation == Editor.WidgetGeneration)
						{
							Editor.RequestBrowseLinkTarget(Target);
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(bWeb ? TEXT("MDHarbor.Card.Inline") : TEXT("MDHarbor.Reference.Display"))
					.Visibility(!bMissing ? EVisibility::Visible : EVisibility::Collapsed)
					.Icon_Lambda([Expanded]() { return *Expanded ? EMDHarborIcon::Link : EMDHarborIcon::Preview; })
					.ToolTipText_Lambda([Expanded, bReading = Editor.bReadOnly]()
					{
						return *Expanded ? (bReading ? LOCTEXT("CompactReference", "Show compact reference")
							: NSLOCTEXT("MDHarborWebCard", "Inline", "Convert to an inline link"))
							: NSLOCTEXT("MDHarborLinkEditor", "AsCard", "Show as a link card");
					})
					.OnClicked(FOnClicked::CreateSPLambda(&Editor, [&Editor, BlockIndex, Generation, Target, Expanded]()
					{
						if (Editor.bRebuilding || Generation != Editor.WidgetGeneration
							|| (!Editor.bReadOnly && !Editor.PrepareForEditorCommand())
							|| Generation != Editor.WidgetGeneration || !Editor.Blocks.IsValidIndex(BlockIndex)
							|| Editor.Blocks[BlockIndex].LinkTarget != Target)
						{
							return FReply::Handled();
						}
						if (!Editor.bReadOnly && *Expanded)
						{
							Editor.ChangeCardDisplay(BlockIndex, true, Generation);
							return FReply::Handled();
						}
						*Expanded = !*Expanded;
						// Readers can inspect a card temporarily. Only an explicit authoring action changes the document.
						if (!Editor.bReadOnly)
						{
							Editor.MarkEditingBlock(BlockIndex);
							if (TOptional<FMDHarborLink> Link = FMDHarborLink::FromBlock(Editor.Blocks[BlockIndex]))
							{
								Link->bCard = *Expanded;
								Link->WriteBlock(Editor.Blocks[BlockIndex]);
								Editor.NotifyMarkdownChanged(BlockIndex);
							}
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Card.Copy")).Icon(EMDHarborIcon::Copy)
					.ToolTipText(NSLOCTEXT("MDHarborLinkEditor", "CopyHelp", "Copy link address"))
					.OnClicked(FOnClicked::CreateSPLambda(&Editor, [&Editor, Generation, Target]()
					{
						if (Generation == Editor.WidgetGeneration)
						{
							FPlatformApplicationMisc::ClipboardCopy(*Target);
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Card.Edit")).Icon(EMDHarborIcon::Edit)
					.Visibility(Editor.bReadOnly ? EVisibility::Collapsed : EVisibility::Visible)
					.Text(bMissing ? LOCTEXT("RepairAsset", "Choose target") : FText::GetEmpty())
					.ToolTipText(MDHarborKeys::Tip(MDHarborKeys::EAction::Link, bMissing
						? LOCTEXT("ReplaceAsset", "Replace") : NSLOCTEXT("MDHarborWebCard", "Edit", "Edit link card")))
					.OnClicked(FOnClicked::CreateSP(&Editor, &SMDHarborMarkdownEditor::EditLinkBlock, BlockIndex, Generation))
				]
			]);
		return SNew(SBox).HAlign(HAlign_Left)[Body];
	}

	/** Create a link element for Unreal objects and reflected members. */
	FAssetLinkElement::FAssetLinkElement()
		: FLinkElement(LOCTEXT("AssetLinkElement", "Asset"))
	{
	}

	/** Create a link element for documents and sheets. */
	FSpecLinkElement::FSpecLinkElement()
		: FLinkElement(LOCTEXT("SpecLinkElement", "Document link"))
	{
	}

	/** Create a footnote definition element. */
	FFootnoteElement::FFootnoteElement()
		: FLinkElement(LOCTEXT("FootnoteElement", "Footnote"), TEXT("note"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FFootnoteElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Compose a footnote definition with its original identifier.
		return FString::Printf(TEXT("[^%s]: %s"), *Block.LinkTarget, *Block.Text);
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FFootnoteElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Keep the footnote identifier separate from its rich text.
		if (Editor.ShouldRenderPreview(BlockIndex))
		{
			return Editor.BuildPreviewEditButton(BlockIndex, SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 8.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("[^%s]"), *Editor.Blocks[BlockIndex].LinkTarget)))
					.ColorAndOpacity(FSlateColor(MDHarborStyle::Accent))
					.Font(MDHarborStyle::Font(9, true))
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					Editor.BuildInlinePreviewText(Editor.Blocks[BlockIndex].Text, MDHarborStyle::Font(10))
				]);
		}

		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(MDHarborStyle::Card())
			.Padding(FMargin(10.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("FootnoteLabel", "Footnote"))
						.Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted)
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f)
					[
						SNew(SMDHarborEntry)
						.Style(MDHarborStyle::Field())
						.Text(FText::FromString(Editor.Blocks[BlockIndex].LinkTarget))
						.HintText(LOCTEXT("BlockMetaHint", "Type / ID"))
						.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockTargetChanged, BlockIndex, Editor.WidgetGeneration)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SAssignNew(TextBox, SMDHarborTextBox)
					.Style(&Editor.PlainTextBoxStyle)
					.AutoWrapText(true)
					.ClearKeyboardFocusOnCommit(false)
					.ClearTextSelectionOnFocusLoss(false)
					.ModiferKeyForNewLine(EModifierKey::Shift)
					.Font(MDHarborStyle::Font(10))
					.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE, MDHarborStyle::Font(10)))
					.Text(FText::FromString(Editor.MakeInlineTextEditable(Editor.Blocks[BlockIndex].Text)))
					.HintText(LOCTEXT("FootnoteHint", "Footnote text"))
					.OnCursorMoved_Lambda([&Editor, BlockIndex](const FTextLocation& Location)
					{
						Editor.UpdateInlineCursor(BlockIndex, Location);
					})
					.OnKeyDownHandler_Lambda([&Editor, BlockIndex](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
					{
						return Editor.HandleBlockKeyDown(BlockIndex, INDEX_NONE, MyGeometry, KeyEvent);
					})
					.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockBodyChanged, BlockIndex, Editor.WidgetGeneration)
				]
			];

		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}

	/** Create a standalone web link card element. */
	FLinkCardElement::FLinkCardElement()
		: FLinkElement(LOCTEXT("LinkCardElement", "Link card"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FLinkCardElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Keep literal legacy URLs and store named cards as ordinary Markdown links.
		return MDHarborWebLink::Card(Block);
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FLinkCardElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Connect card actions to the live generation of this block only.
		const FMDHarborMarkdownBlock& Source = Editor.Blocks[BlockIndex];
		const uint32 Generation = Editor.WidgetGeneration;
		const FString Caption = Source.Text.Equals(Source.LinkTarget, ESearchCase::CaseSensitive) ? FString() : Source.Text;
		const FMDHarborCardText Initial{Source.LinkTarget, Caption, Source.LinkFormat.TitleText()};
		const TSharedRef<SMDHarborWebCard> Widget = SNew(SMDHarborWebCard).Content(Initial).ReadOnly(Editor.bReadOnly)
			.OnBuildFace(FMDHarborBuildCard::CreateSPLambda(&Editor, [this, &Editor, BlockIndex, Generation]() -> TSharedRef<SWidget>
			{
				if (Editor.WidgetGeneration != Generation || !Editor.Blocks.IsValidIndex(BlockIndex))
				{
					return SNullWidget::NullWidget;
				}
				return FLinkElement::BuildEditorWidget(Editor, BlockIndex);
			}))
			.OnEditing(FSimpleDelegate::CreateSPLambda(&Editor, [&Editor, BlockIndex, Generation]()
			{
				if (Generation == Editor.WidgetGeneration)
				{
					Editor.MarkEditingBlock(BlockIndex);
				}
			}))
			.OnInline(FOnClicked::CreateSPLambda(&Editor, [&Editor, BlockIndex, Generation]()
			{
				Editor.ChangeCardDisplay(BlockIndex, true, Generation);
				return FReply::Handled();
			}))
			.OnChanged(FMDHarborCardChange::CreateSPLambda(&Editor, [&Editor, BlockIndex, Generation](const FMDHarborCardText& Value)
			{
				if (Editor.bReadOnly || Editor.bRebuilding || Editor.WidgetGeneration != Generation || !Editor.Blocks.IsValidIndex(BlockIndex))
				{
					return;
				}
				FMDHarborMarkdownBlock& Card = Editor.Blocks[BlockIndex];
				if (Card.Type != EMDHarborMarkdownBlockType::LinkCard)
				{
					return;
				}
				Card.Text = FStringView(Value.Label).TrimStart().IsEmpty() ? Value.Target : Value.Label;
				Card.LinkTarget = Value.Target;
				// Retain the original quote and bracket style unless the actual description changed.
				if (!Card.LinkFormat.TitleText().Equals(Value.Description, ESearchCase::CaseSensitive))
				{
					const bool bAngle = Card.LinkFormat.bAngle;
					Card.LinkFormat = MDHarborInline::FLinkFormat::FromTitleText(Value.Description);
					Card.LinkFormat.bAngle = bAngle;
				}
				Editor.NotifyMarkdownChanged(BlockIndex);
			}));
		if (!Editor.bReadOnly)
		{
			Editor.WebCards.Add(BlockIndex, Widget);
		}
		if (const TSharedPtr<SEditableTextBox> Field = Widget->GetAddressField())
		{
			Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, Field);
		}
		return Widget;
	}
}

#undef LOCTEXT_NAMESPACE
