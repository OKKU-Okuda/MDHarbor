/** @file Image and video presentation, source fields and media layout controls. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "UI/Controls/SMDHarborFields.h"
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "UI/Editor/Media/MDHarborImagePlacement.h"
#include "Widgets/SNullWidget.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Engine/Texture2D.h"
#include "FileMediaSource.h"
#include "ImageUtils.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "Misc/Paths.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	/** Scale the placeholder using the same percentage limits as real media. */
	static FVector2D ApplyMediaWidthPercent(const FVector2D& Size, int32 WidthPercent)
	{
		const float PercentScale = FMath::Clamp(WidthPercent, FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax) / 100.0f;
		return FVector2D(FMath::Max(24.0f, Size.X * PercentScale), FMath::Max(24.0f, Size.Y * PercentScale));
	}

	/** Create a media element for the supplied HTML tag and localized field hints. */
	FMediaElement::FMediaElement(const FText& InDisplayName, const FString& InTagName, const FText& InTitleHintText, const FText& InTargetHintText)
		: FNamedElement(InDisplayName)
		, TagName(InTagName)
		, TitleHintText(InTitleHintText)
		, TargetHintText(InTargetHintText)
	{
	}

	/** Serialize this element as Markdown. */
	FString FMediaElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Serialize media with its current size and alignment.
		if (Block.LinkTarget.IsEmpty() && Block.Text.IsEmpty())
		{
			return FString();
		}
		return ComposeMediaHtmlTag(Block, TagName);
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FMediaElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.MediaAlignment = TEXT("left");
		Block.MediaWidthPercent = 100;
		return Block;
	}

	/** Build optional controls embedded in the block context menu. */
	TSharedPtr<SWidget> FMediaElement::BuildElementSpecificContextWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Open media controls for an existing source.
		return SNew(SBox)
			.WidthOverride(Editor.Blocks[BlockIndex].Type == EMDHarborMarkdownBlockType::Image ? 358.f : 320.f)
			.Padding(FMargin(6.0f, 2.0f, 6.0f, 8.0f))
			[
				// An existing image has one reversible form in every popup. Video controls still edit live.
				Editor.Blocks[BlockIndex].Type == EMDHarborMarkdownBlockType::Image
					? Editor.BuildImageSizes(BlockIndex) : BuildMediaControls(Editor, BlockIndex)
			];
	}

	/** Append commands specific to the current element. */
	void FMediaElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// The image form already exposes every alignment and percent preset in context.
		if (Block.Type == EMDHarborMarkdownBlockType::Image)
		{
			return;
		}
		OutActions.Add({ EMDHarborMarkdownElementAction::SetMediaAlignLeft, LOCTEXT("MediaAlignLeftAction", "Align left"), LOCTEXT("MediaAlignLeftActionTooltip", "Align the media to the left.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetMediaAlignCenter, LOCTEXT("MediaAlignCenterAction", "Center"), LOCTEXT("MediaAlignCenterActionTooltip", "Center the media.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetMediaAlignRight, LOCTEXT("MediaAlignRightAction", "Align right"), LOCTEXT("MediaAlignRightActionTooltip", "Align the media to the right.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetMediaWidth50, LOCTEXT("MediaWidthHalfAction", "50% width"), LOCTEXT("MediaWidthHalfActionTooltip", "Set the media width to 50%.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetMediaWidth100, LOCTEXT("MediaWidthFullAction", "100% width"), LOCTEXT("MediaWidthFullActionTooltip", "Set the media width to 100%.") });
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FMediaElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Test whether the media still has a source or caption.
		return FStringView(Block.Text).TrimStart().IsEmpty() && FStringView(Block.LinkTarget).TrimStart().IsEmpty();
	}

	/** Extract the primary text to preserve when converting to another element. */
	FString FMediaElement::GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const
	{
		// Return the caption or fall back to the source path during conversion.
		return FStringView(Block.Text).TrimStart().IsEmpty() ? Block.LinkTarget : Block.Text;
	}

	/** Keep popup callbacks weak, including the live caption marshaller and video slider. */
	TSharedRef<SWidget> FMediaElement::BuildMediaControls(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		const TWeakPtr<SMDHarborMarkdownEditor> Weak = StaticCastSharedRef<SMDHarborMarkdownEditor>(Editor.AsShared());
		const uint32 Generation = Editor.WidgetGeneration;
		const auto Current = [Weak, Generation, BlockIndex]() -> TSharedPtr<SMDHarborMarkdownEditor>
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Owner = Weak.Pin();
			if (!Owner || Owner->bReadOnly || Owner->bRebuilding || Generation != Owner->WidgetGeneration
				|| !Owner->Blocks.IsValidIndex(BlockIndex))
			{
				return {};
			}
			return Owner;
		};
		const TAttribute<FString> Caption = TAttribute<FString>::CreateLambda([Current, BlockIndex]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Owner = Current();
			return Owner ? Owner->Blocks[BlockIndex].Text : FString();
		});
		const auto KeyDown = [Current, BlockIndex](const FGeometry& Geometry, const FKeyEvent& Key)
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Owner = Current();
			return Owner ? Owner->HandleBlockKeyDown(BlockIndex, INDEX_NONE, Geometry, Key) : FReply::Unhandled();
		};

		const TSharedRef<SVerticalBox> Fields = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SMDHarborTextBox).Tag(TEXT("MDHarbor.Media.Caption"))
				.Style(MDHarborStyle::Field()).IsReadOnly_Lambda([Current]() { return !Current(); })
				.AutoWrapText(true).ClearKeyboardFocusOnCommit(false).ClearTextSelectionOnFocusLoss(false)
				.ModiferKeyForNewLine(EModifierKey::Shift).Font(MDHarborStyle::Font(10))
				.Marshaller(MDHarborMarkdownEditor::CreateMarkdownRichTextMarshaller(Caption, MDHarborStyle::Font(10)))
				.Text(FText::FromString(Editor.MakeInlineTextEditable(Editor.Blocks[BlockIndex].Text)))
				.HintText(TitleHintText)
				.OnCursorMoved_Lambda([Current, BlockIndex](const FTextLocation&)
				{
					if (const TSharedPtr<SMDHarborMarkdownEditor> Owner = Current())
					{
						Owner->MarkEditingBlock(BlockIndex);
					}
				})
				.OnKeyDownHandler_Lambda(KeyDown)
				.OnTextChanged_Lambda([Current, BlockIndex](const FText& NewText)
				{
					if (const TSharedPtr<SMDHarborMarkdownEditor> Owner = Current())
					{
						Owner->MarkEditingBlock(BlockIndex);
						if (Owner->UpdateInlineTextFromEditable(Owner->Blocks[BlockIndex].Text, NewText.ToString()))
						{
							Owner->NotifyMarkdownChanged(BlockIndex);
						}
					}
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(SMDHarborEntry).Tag(TEXT("MDHarbor.Media.Target"))
				.Style(MDHarborStyle::Field()).IsReadOnly_Lambda([Current]() { return !Current(); })
				.ClearKeyboardFocusOnCommit(false)
				.Text(FText::FromString(Editor.Blocks[BlockIndex].LinkTarget)).HintText(TargetHintText)
				.OnKeyDownHandler_Lambda(KeyDown)
				.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockTargetChanged, BlockIndex, Generation)
			];

		const auto ReadPercent = [Current, BlockIndex]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Owner = Current();
			return Owner ? FMath::Clamp(Owner->Blocks[BlockIndex].MediaWidthPercent,
				FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax) : 100;
		};
		Fields->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("MediaWidthLabel", "Width"))
				.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f)
			[
				SNew(SMDHarborPercentSlider)
				.Minimum(FMDHarborMarkdown::MediaWidthPercentMin)
				.Maximum(FMDHarborMarkdown::MediaWidthPercentMax)
				.IsEnabled_Lambda([Current]() { return Current().IsValid(); })
				.Value_Lambda([ReadPercent]() { return static_cast<float>(ReadPercent()); })
				.OnValueChanged_Lambda([Current, BlockIndex](float NewValue)
				{
					const TSharedPtr<SMDHarborMarkdownEditor> Owner = Current();
					if (!Owner)
					{
						return;
					}
					const int32 Percent = FMath::Clamp(FMath::RoundToInt(NewValue),
						FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax);
					FMDHarborMarkdownBlock& Block = Owner->Blocks[BlockIndex];
					if (Block.MediaWidthPercent == Percent && Block.ImageLayout.Mode == FMDHarborImageLayout::EMode::Percent)
					{
						return;
					}
					Block.ImageLayout = {};
					Block.MediaWidthPercent = Percent;
					if (Owner->BlockList)
					{
						Owner->BlockList->Invalidate(EInvalidateWidgetReason::Layout);
					}
					Owner->NotifyMarkdownChanged(BlockIndex);
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				// A fixed label width prevents the track from moving when the value crosses 100%.
				SNew(SBox).WidthOverride(54.f).HAlign(HAlign_Right)
				[
					SNew(STextBlock).Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text)
					.Text_Lambda([ReadPercent, Previous = int32(INDEX_NONE), Value = FText()]() mutable
					{
						const int32 Percent = ReadPercent();
						if (Previous != Percent)
						{
							Previous = Percent;
							Value = FText::AsPercent(Percent / 100.0);
						}
						return Value;
					})
				]
			]
		];
		Fields->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[Editor.BuildMediaAlignmentButton(BlockIndex, TEXT("left"), LOCTEXT("MediaAlignLeft", "Left"))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
			[Editor.BuildMediaAlignmentButton(BlockIndex, TEXT("center"), LOCTEXT("MediaAlignCenter", "Center"))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
			[Editor.BuildMediaAlignmentButton(BlockIndex, TEXT("right"), LOCTEXT("MediaAlignRight", "Right"))]
		];
		return Fields;
	}

	/** Focus a new source field and resolve its destination when Enter is pressed. */
	TSharedRef<SWidget> FMediaElement::BuildMediaPathEntry(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Offer direct path entry while a newly inserted block has no destination.
		const uint32 Generation = Editor.WidgetGeneration;
		TSharedPtr<SEditableTextBox> Input;
		TSharedRef<SWidget> Field = SAssignNew(Input, SMDHarborEntry)
			.Style(MDHarborStyle::Field())
			.HintText(FText::Format(LOCTEXT("NewMediaPath", "Enter {0} and press Enter"), TargetHintText))
			.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockTargetChanged, BlockIndex, Generation)
			.OnTextCommitted_Lambda([Weak = TWeakPtr<SWidget>(Editor.AsShared()), BlockIndex, Generation](const FText&, ETextCommit::Type Reason)
			{
				const TSharedPtr<SMDHarborMarkdownEditor> Owner = StaticCastSharedPtr<SMDHarborMarkdownEditor>(Weak.Pin());
				if (!Owner || Reason != ETextCommit::OnEnter || Generation != Owner->WidgetGeneration || Owner->bReadOnly
					|| !Owner->Blocks.IsValidIndex(BlockIndex) || Owner->Blocks[BlockIndex].LinkTarget.IsEmpty())
				{
					return;
				}
				Owner->RebuildBlockList();
			});
		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, Input);
		return Field;
	}

	/** Create an image element with caption and source fields. */
	FImageElement::FImageElement()
		: FMediaElement(
			LOCTEXT("ImageElement", "Image"),
			TEXT("img"),
			LOCTEXT("ImageAltHint", "Image name"),
			LOCTEXT("ImageTargetHint", "Image path"))
	{
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FImageElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Present the image surface or an entry field for a new image.
		if (!Editor.bReadOnly && Editor.Blocks[BlockIndex].LinkTarget.IsEmpty())
		{
			return BuildMediaPathEntry(Editor, BlockIndex);
		}
		const bool bPreviewMode = Editor.ShouldRenderPreview(BlockIndex);
		SMDHarborMarkdownEditor::FEmbeddedImagePreviewOptions PreviewOptions;
		PreviewOptions.MaxPreviewSize = FVector2D(420.0f, 260.0f);
		PreviewOptions.WidthPercent = Editor.Blocks[BlockIndex].MediaWidthPercent;
		PreviewOptions.ImageLayout = Editor.Blocks[BlockIndex].ImageLayout;
		PreviewOptions.ImagePadding = FMargin(6.0f);
		PreviewOptions.PlaceholderPadding = FMargin(12.0f, 10.0f);
		PreviewOptions.PlaceholderWidth = 420.0f;
		PreviewOptions.bCompactPlaceholder = false;
		PreviewOptions.bAllowResize = !Editor.bReadOnly;
		PreviewOptions.EditableBlockIndex = BlockIndex;

		// A mutable slot previews alignment without rebuilding the block or decoding the source again.
		const FMDHarborImagePlacement Placement = FMDHarborImagePlacement::Read(Editor.Blocks[BlockIndex]);
		const TSharedRef<SBox> Box = SNew(SBox).HAlign(Placement.Alignment).VAlign(VAlign_Top);
		PreviewOptions.WidthGuide = Box;
		PreviewOptions.AlignmentHost = Box;
		Box->SetContent(Editor.BuildEmbeddedImagePreview(Editor.Blocks[BlockIndex].LinkTarget, PreviewOptions));

		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
			.Padding(FMargin(2.0f, 4.0f))
			[
				Box
			];

		return bPreviewMode ? Editor.BuildPreviewEditButton(BlockIndex, Widget) : Widget;
	}

	/** Create a video element with a media path field. */
	FVideoElement::FVideoElement()
		: FMediaElement(
			LOCTEXT("VideoElement", "Video"),
			TEXT("video"),
			LOCTEXT("VideoTitleHint", "Video name"),
			LOCTEXT("VideoTargetHint", "Video path"))
	{
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FVideoElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		if (!Editor.bReadOnly && Editor.Blocks[BlockIndex].LinkTarget.IsEmpty())
		{
			return BuildMediaPathEntry(Editor, BlockIndex);
		}
		const FString ResolvedPath = Editor.ResolveMediaPath(Editor.Blocks[BlockIndex].LinkTarget);
		const FVector2D PlaceholderSize = ApplyMediaWidthPercent(FVector2D(420.0f, 140.0f), Editor.Blocks[BlockIndex].MediaWidthPercent);
		const bool bFileExists = !ResolvedPath.IsEmpty() && FPaths::FileExists(ResolvedPath);

		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

		if (bFileExists)
		{
			UMediaPlayer* MediaPlayer = NewObject<UMediaPlayer>();
			UFileMediaSource* MediaSource = NewObject<UFileMediaSource>();
			UMediaTexture* MediaTexture = NewObject<UMediaTexture>();
			MediaSource->SetFilePath(ResolvedPath);
			MediaTexture->SetMediaPlayer(MediaPlayer);
			MediaTexture->UpdateResource();
			MediaPlayer->SetLooping(true);
			const bool bOpened = MediaPlayer->OpenSource(MediaSource);
			if (bOpened)
			{
				MediaPlayer->Play();
			}

			Editor.MediaObjects.Add(TStrongObjectPtr<UObject>(MediaPlayer));
			Editor.MediaObjects.Add(TStrongObjectPtr<UObject>(MediaSource));
			Editor.MediaObjects.Add(TStrongObjectPtr<UObject>(MediaTexture));

			TSharedPtr<FSlateBrush> VideoBrush = MakeShared<FSlateBrush>();
			VideoBrush->SetResourceObject(MediaTexture);
			VideoBrush->ImageSize = PlaceholderSize;
			Editor.MediaBrushes.Add(VideoBrush);

			Box->AddSlot()
			.AutoHeight()
			[
				Editor.BuildAlignedBlockContent(BlockIndex, SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Rail)
					.Padding(FMargin(6.0f))
					[
						SNew(SBox)
						.WidthOverride(PlaceholderSize.X)
						.HeightOverride(PlaceholderSize.Y)
						[
							SNew(SImage)
							.Image(VideoBrush.Get())
						]
					])
			];
		}
		else
		{
			Box->AddSlot()
			.AutoHeight()
			[
				Editor.BuildAlignedBlockContent(BlockIndex, SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Tools)
					.Padding(FMargin(12.0f, 10.0f))
					[
						SNew(SBox)
						.WidthOverride(PlaceholderSize.X)
						.MinDesiredHeight(PlaceholderSize.Y)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(STextBlock)
								.Text(LOCTEXT("MissingVideoTitle", "Video not found"))
								.Font(MDHarborStyle::Font(10, true))
								.ColorAndOpacity(FSlateColor(MDHarborStyle::Draft))
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 6.0f, 0.0f, 0.0f)
							[
								SNew(STextBlock)
								.Text(FText::FromString(Editor.Blocks[BlockIndex].LinkTarget))
								.AutoWrapText(true)
								.ColorAndOpacity(FSlateColor(MDHarborStyle::Text))
							]
						]
					])
			];
		}

		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
			.Padding(FMargin(2.0f, 4.0f))
			[
				Box
			];

		return Editor.ShouldRenderPreview(BlockIndex) ? Editor.BuildPreviewEditButton(BlockIndex, Widget) : Widget;
	}
}

#undef LOCTEXT_NAMESPACE
