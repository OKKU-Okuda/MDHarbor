/** @file SMDHarborMarkdownEditorImages.cpp
 * Load and resize embedded images with one undo entry per drag.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Editor/Media/MDHarborImageCache.h"
#include "UI/Editor/Media/SMDHarborImageFrame.h"
#include "Markdown/Inline/MDHarborTableImages.h"
#include "Misc/Paths.h"
#include "Misc/PathViews.h"
#include "Storage/Links/MDHarborLinkScan.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace SMDHarborMarkdownEditorImagesPrivate
{
	/** Restrict inline decoding to supported raster image formats. */
	static bool IsPreviewableEmbeddedImageFile(const FString& FilePath)
	{
		// Keep unsupported attachments accessible without scheduling a decode that cannot succeed.
		const FStringView Extension = FPathViews::GetExtension(FilePath);
		return Extension.Equals(TEXT("png"), ESearchCase::IgnoreCase)
			|| Extension.Equals(TEXT("jpg"), ESearchCase::IgnoreCase)
			|| Extension.Equals(TEXT("jpeg"), ESearchCase::IgnoreCase);
	}

}

/** Release listeners attached to the previous widget generation while retaining reusable textures. */
void SMDHarborMarkdownEditor::BeginImageLayout()
{
	if (ImageCache)
	{
		ImageCache->BeginLayout();
	}
}

/** Resolve and authorize a media target before any cache lookup, including an existing texture hit. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildEmbeddedImagePreview(const FString& LinkTarget, const FEmbeddedImagePreviewOptions& Options)
{
	const bool bCheckOwner = Options.bTableImage || CommandScope == EMDHarborCommandScope::Cell
		|| MDHarborStorageLayout::ContainsDraftPath(LinkTarget);
	const FString ResolvedPath = bCheckOwner ? ResolveImagePath(LinkTarget) : ResolveMediaPath(LinkTarget);
	const bool bFileExists = !ResolvedPath.IsEmpty() && FPaths::FileExists(ResolvedPath);
	FMDHarborImageCache::FResult Result;
	if (bFileExists && SMDHarborMarkdownEditorImagesPrivate::IsPreviewableEmbeddedImageFile(ResolvedPath))
	{
		if (!ImageCache)
		{
			ImageCache = MakeShared<FMDHarborImageCache>();
		}
		Result = ImageCache->Resolve(ResolvedPath);
	}

	const int32 EditableBlockIndex = Options.EditableBlockIndex;
	const TSharedRef<FMDHarborImageView> View = MakeShared<FMDHarborImageView>();
	View->Guide = Options.WidthGuide;
	View->Host = Options.AlignmentHost;
	View->Source = FVector2D(Options.PlaceholderWidth, Options.PlaceholderWidth);
	View->Bounds = View->Source;
	View->Inset = Options.PlaceholderPadding.GetTotalSpaceAlong<Orient_Horizontal>();

	// Both raster and placeholder measurements follow the same reversible layout. Static cells have no editor binding.
	const TWeakPtr<SMDHarborMarkdownEditor> Weak = SharedThis(this);
	const auto PreviewSize = [Weak, EditableBlockIndex, View, Generation = WidgetGeneration,
		Initial = FMDHarborImagePlacement{Options.ImageLayout, Options.WidthPercent}]()
	{
		if (const TSharedPtr<FMDHarborImagePlacement> Preview = View->Preview.Pin())
		{
			return View->Size(*Preview);
		}
		if (EditableBlockIndex != INDEX_NONE)
		{
			if (const TSharedPtr<SMDHarborMarkdownEditor> Owner = Weak.Pin(); Owner && Owner->WidgetGeneration == Generation)
			{
				return View->Size({Owner->ImageLayoutAt(EditableBlockIndex), Owner->ImageWidth(EditableBlockIndex)});
			}
		}
		return View->Size(Initial);
	};
	const auto WrapResizeHandles = [this, &Options, EditableBlockIndex, View](const TSharedRef<SWidget>& Content) -> TSharedRef<SWidget>
	{
		if (!Options.bAllowResize || bReadOnly || !Blocks.IsValidIndex(EditableBlockIndex))
		{
			return Content;
		}
		ImageFrames.Add(EditableBlockIndex, View);
		return SNew(SMDHarborImageFrame, SharedThis(this), EditableBlockIndex, View)
			.Tag(TEXT("MDHarbor.Image.Frame"))[Content];
	};
	const auto Raster = [View, PreviewSize, Padding = Options.ImagePadding, Bounds = Options.MaxPreviewSize]
		(const FMDHarborImageCache::FSurface& Surface) -> TSharedRef<SWidget>
	{
		View->bRaster = true;
		View->Source = Surface->Size;
		View->Bounds = Bounds;
		View->Inset = Padding.GetTotalSpaceAlong<Orient_Horizontal>();
		return SNew(SBorder)
			.BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(MDHarborStyle::Tools)
			.Padding(Padding)
			[
				// Each occurrence chooses its own dimensions while sharing an immutable brush and texture.
				SNew(SImage).Tag(TEXT("MDHarbor.Image.Raster"))
				.Image_Lambda([Surface]() -> const FSlateBrush* { return &Surface->Brush; })
				.DesiredSizeOverride_Lambda([PreviewSize]() { return TOptional<FVector2D>(PreviewSize()); })
			];
	};
	if (Result.Image)
	{
		return WrapResizeHandles(Raster(Result.Image.ToSharedRef()));
	}

	const bool bGif = FPaths::GetExtension(ResolvedPath).ToLower() == TEXT("gif");
	const FText PlaceholderText = bFileExists
		? FText::Format(LOCTEXT("EmbeddedStaticImagePreview", "{0}: {1}"), bGif ? LOCTEXT("EmbeddedGifLabel", "GIF") : LOCTEXT("EmbeddedImageLabel", "Image"), FText::FromString(FPaths::GetCleanFilename(ResolvedPath)))
		: LOCTEXT("EmbeddedMissingImagePreview", "Image not found");
	const TSharedRef<SBorder> Placeholder = SNew(SBorder).Tag(TEXT("MDHarbor.Image.Placeholder"))
		.BorderImage(MDHarborStyle::Round())
		.BorderBackgroundColor(MDHarborStyle::Surface)
		.Padding(Options.PlaceholderPadding)
		[
			SNew(SBox)
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.WidthOverride_Lambda([PreviewSize]() { return FOptionalSize(PreviewSize().X); })
			[
				SNew(STextBlock)
				.Text(PlaceholderText)
				.AutoWrapText(true)
				.ColorAndOpacity(bFileExists ? MDHarborStyle::Muted : MDHarborStyle::Draft)
				.Font(MDHarborStyle::Font(Options.bCompactPlaceholder ? 9 : 10))
			]
		];
	if (!Result.Pending)
	{
		return WrapResizeHandles(Placeholder);
	}

	// Replace just this slot on the game thread. Never rebuild the document or disturb an active IME composition.
	const TSharedRef<SBox> Slot = SNew(SBox).Tag(TEXT("MDHarbor.Image.Deferred"))[Placeholder];
	const TWeakPtr<SBox> WeakSlot = Slot;
	Result.Watch(
		[Weak, WeakSlot, EditableBlockIndex, Generation = WidgetGeneration, LinkTarget, ResolvedPath, bCheckOwner]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Owner = Weak.Pin();
			if (!Owner || !WeakSlot.IsValid() || Owner->WidgetGeneration != Generation)
			{
				return false;
			}
			if (EditableBlockIndex != INDEX_NONE && (!Owner->Blocks.IsValidIndex(EditableBlockIndex)
				|| Owner->Blocks[EditableBlockIndex].Type != EMDHarborMarkdownBlockType::Image
				|| !Owner->Blocks[EditableBlockIndex].LinkTarget.Equals(LinkTarget, ESearchCase::CaseSensitive)))
			{
				return false;
			}
			const FString Current = bCheckOwner ? Owner->ResolveImagePath(LinkTarget) : Owner->ResolveMediaPath(LinkTarget);
			return Current.Equals(ResolvedPath, ESearchCase::CaseSensitive);
		},
		[WeakSlot, Raster, View](const FMDHarborImageCache::FSurface& Surface)
		{
			if (const TSharedPtr<SBox> Target = WeakSlot.Pin())
			{
				Target->SetContent(Raster(Surface));
				View->OnSourceLoaded.ExecuteIfBound();
			}
		});
	return WrapResizeHandles(Slot);
}

/** Read the requested percentage while a resize is in progress. */
int32 SMDHarborMarkdownEditor::ImageWidth(int32 Index) const
{
	if (Index != INDEX_NONE && Index == ResizingImage)
	{
		return ResizePreviewPercent;
	}
	return Blocks.IsValidIndex(Index) ? Blocks[Index].MediaWidthPercent : 100;
}

/** Keep uncommitted pixel sizes out of the document while the pointer is captured. */
FMDHarborImageLayout SMDHarborMarkdownEditor::ImageLayoutAt(int32 Index) const
{
	if (Index != INDEX_NONE && Index == ResizingImage)
	{
		return ResizePreviewLayout;
	}
	return Blocks.IsValidIndex(Index) ? Blocks[Index].ImageLayout : FMDHarborImageLayout{};
}

/** Read live visual state without letting popup drafts enter the document or undo history. */
FMDHarborImagePlacement SMDHarborMarkdownEditor::DisplayedImagePlacement(int32 Index) const
{
	if (!Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Image)
	{
		return {};
	}
	if (const TSharedPtr<FMDHarborImageView> View = ImageFrames.FindRef(Index).Pin())
	{
		if (const TSharedPtr<FMDHarborImagePlacement> Draft = View->Preview.Pin())
		{
			return *Draft;
		}
	}
	FMDHarborImagePlacement Result = FMDHarborImagePlacement::Read(Blocks[Index]);
	if (Index == ResizingImage)
	{
		Result.Layout = ResizePreviewLayout;
		Result.Percent = ResizePreviewPercent;
	}
	return Result;
}

/** Keep the active edge under the cursor, even when a narrower viewport clips the requested size. */
void SMDHarborMarkdownEditor::ResizeImage(int32 Index, FVector2D Reference, FVector2D Delta, bool bCommit, double Available)
{
	if (bReadOnly || !Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Image
		|| Reference.X <= 0. || Reference.Y <= 0.)
	{
		return;
	}
	// Validate ownership only at capture and publication, never on each pointer move.
	if (ResizingImage != Index)
	{
		if (CommandScope == EMDHarborCommandScope::Cell && !CanResizeTableImage(Blocks[Index].LinkTarget))
		{
			return;
		}
		SelectSingleBlock(Index);
	}

	using EMode = FMDHarborImageLayout::EMode;
	const FMDHarborImagePlacement Original = FMDHarborImagePlacement::Read(Blocks[Index]);
	const double Horizontal = Delta.X * (Original.Alignment == HAlign_Center ? 2. : 1.);
	const double Change = FMath::Abs(Delta.Y) > FMath::Abs(Delta.X) ? Delta.Y * Reference.X / Reference.Y : Horizontal;
	const auto VisibleWidth = [&](const FMDHarborImagePlacement& Size)
	{
		return Size.Layout.Measure(Reference, Reference, Size.Percent, Available).X;
	};
	const double Start = VisibleWidth(Original);
	const double Limit = Available > 0. ? FMath::Min(Available, 16384.) : 16384.;
	const double Desired = FMath::Clamp(Start + Change, 1., FMath::Max(1., Limit));
	FMDHarborImagePlacement Proposed = Original;
	if (!Delta.IsNearlyZero() && !FMath::IsNearlyEqual(Start, Desired, .5))
	{
		if (Original.Layout.Mode == EMode::Percent)
		{
			const double Percent = FMath::Clamp(100. * Desired / Reference.X,
				double(FMDHarborMarkdown::MediaWidthPercentMin), double(FMDHarborMarkdown::MediaWidthPercentMax));
			Proposed.Percent = FMath::RoundToInt32(Percent);
		}
		else
		{
			Proposed.Layout = {EMode::Pixels, FMath::RoundToInt32(Desired)};
			Proposed.Percent = 100;
		}
		// Pushing against a page edge or the minimum drawable size must not dirty a responsive layout.
		if (FMath::IsNearlyEqual(Start, VisibleWidth(Proposed), .5))
		{
			Proposed = Original;
		}
	}
	ResizePreviewLayout = Proposed.Layout;
	ResizePreviewPercent = Proposed.Percent;
	ResizingImage = bCommit ? INDEX_NONE : Index;
	if (bCommit)
	{
		SetImageLayout(Index, Proposed.Layout, Proposed.Percent);
	}
}

/** Route image scaling through the same non-destructive setter as the floating toolbar. */
void SMDHarborMarkdownEditor::SetMediaScale(int32 Index, int32 Percent)
{
	if (bReadOnly || !Blocks.IsValidIndex(Index))
	{
		return;
	}
	if (Blocks[Index].Type == EMDHarborMarkdownBlockType::Image)
	{
		SetImageWidth(Index, Percent);
		return;
	}
	if (Blocks[Index].Type != EMDHarborMarkdownBlockType::Video || Blocks[Index].MediaWidthPercent == Percent)
	{
		return;
	}
	Blocks[Index].MediaWidthPercent = Percent;
	RebuildBlockList();
	NotifyMarkdownChanged(Index);
}

/** Publish one completed image resize to history and the document. */
void SMDHarborMarkdownEditor::SetImageWidth(int32 Index, int32 Percent)
{
	SetImageLayout(Index, {}, Percent);
}

/** Route toolbar commands and drag releases through the same publisher as the image form. */
void SMDHarborMarkdownEditor::SetImageLayout(int32 Index, FMDHarborImageLayout Layout, int32 Percent,
	TOptional<EHorizontalAlignment> Alignment)
{
	if (!Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Image)
	{
		return;
	}
	FMDHarborImageSettings Settings = FMDHarborImageSettings::Read(Blocks[Index]);
	Settings.Placement = {Layout, Percent, Alignment.Get(Settings.Placement.Alignment)};
	ApplyImageSettings(Index, Settings);
}

/** Publish one image edit. A source replacement must refresh the image even at an unchanged width. */
void SMDHarborMarkdownEditor::ApplyImageSettings(int32 Index, const FMDHarborImageSettings& Settings)
{
	if (bReadOnly || bRebuilding || !Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Image)
	{
		return;
	}
	if (Settings.HasMultilineTarget())
	{
		return;
	}
	const bool bNewSource = !Settings.Target.Equals(Blocks[Index].LinkTarget, ESearchCase::CaseSensitive);
	if (CommandScope == EMDHarborCommandScope::Cell)
	{
		// Staged cell images must still be owned by this document when the menu closes.
		const uint32 Generation = WidgetGeneration;
		if (!CanResizeTableImage(Blocks[Index].LinkTarget) || (bNewSource && !CanResizeTableImage(Settings.Target))
			|| Generation != WidgetGeneration || bReadOnly || bRebuilding || !Blocks.IsValidIndex(Index))
		{
			return;
		}
	}

	FMDHarborMarkdownBlock& Block = Blocks[Index];
	const FMDHarborImagePlacement Before = FMDHarborImagePlacement::Read(Block);
	FMDHarborImagePlacement After = Settings.Placement;
	After.Layout.Pixels = FMath::Clamp(After.Layout.Pixels, 1, 16384);
	After.Percent = After.Layout.Mode == FMDHarborImageLayout::EMode::Percent
		? FMath::Clamp(After.Percent, FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax) : 100;
	const bool bCaptionChanged = !Settings.Caption.Equals(Block.Text, ESearchCase::CaseSensitive);
	if (!bNewSource && !bCaptionChanged && After == Before)
	{
		return;
	}

	if (bNewSource)
	{
		Block.LinkTarget = Settings.Target;
	}
	if (bCaptionChanged)
	{
		Block.Text = Settings.Caption;
	}
	if (!(After == Before))
	{
		Block.ImageLayout = After.Layout;
		Block.MediaWidthPercent = After.Percent;
		if (After.Alignment != Before.Alignment)
		{
			Block.MediaAlignment = After.AlignmentName();
		}
	}
	if (bNewSource)
	{
		// Retire old handles and outstanding decodes before constructing the newly authorized preview.
		RebuildBlockList();
	}
	else if (!(After == Before))
	{
		if (const TSharedPtr<FMDHarborImageView> Frame = ImageFrames.FindRef(Index).Pin())
		{
			Frame->Align(After.Alignment);
		}
		if (BlockList)
		{
			BlockList->Invalidate(EInvalidateWidgetReason::Layout);
		}
	}
	NotifyMarkdownChanged(Index);
}

/** Resolve a relative image target using the current sheet directory. */
FString SMDHarborMarkdownEditor::ResolveImagePath(const FString& LinkTarget) const
{
	// Private names and absolute paths never fall through to a generic desktop file lookup.
	if (MDHarborStorageLayout::ContainsDraftPath(LinkTarget) || !MDHarborTableImages::IsAllowedTarget(LinkTarget))
	{
		return OnResolveDraftImage.IsBound() ? OnResolveDraftImage.Execute(LinkTarget) : FString();
	}

	const FString Local = ResolveMediaPath(LinkTarget);
	if (Local.IsEmpty() || ImageBaseDir.IsEmpty())
	{
		return {};
	}
	FString Base = FPaths::ConvertRelativePathToFull(ImageBaseDir);
	FPaths::NormalizeDirectoryName(Base);
	return FPaths::IsUnderDirectory(Local, FPaths::GetPath(Base)) ? Local : FString();
}

/** Map a Markdown media target to its local file path. */
FString SMDHarborMarkdownEditor::ResolveMediaPath(const FString& LinkTarget) const
{
	// The sheet directory and its sibling Attachments directory share a document root.
	FString Directory = ImageBaseDir;
	FPaths::NormalizeDirectoryName(Directory);
	return MDHarborLinkScan::ResolveLocalPath(FPaths::GetPath(Directory), Directory, LinkTarget, true);
}

#undef LOCTEXT_NAMESPACE
