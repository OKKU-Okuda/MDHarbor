/** @file Image placement values shared by the document, drag handles and size popup. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"
#include "Widgets/Layout/SBox.h"

/** A prospective image edit. Only the active unit and alignment are meaningful when saving. */
struct FMDHarborImagePlacement
{
	using EMode = FMDHarborImageLayout::EMode;
	FMDHarborImageLayout Layout; /**< Responsive, intrinsic, fixed-width or preview scale mode. */
	int32 Percent = 100; /**< Relative to the normal preview, never to the document width. */
	EHorizontalAlignment Alignment = HAlign_Left; /**< Position of the image within its line. */

	/** Normalize a missing alignment to the same default used for display. */
	static FMDHarborImagePlacement Read(const FMDHarborMarkdownBlock& Block)
	{
		return {Block.ImageLayout, Block.MediaWidthPercent, Block.MediaAlignment == TEXT("right") ? HAlign_Right
			: Block.MediaAlignment == TEXT("center") ? HAlign_Center : HAlign_Left};
	}

	/** Preserve the standard HTML spelling for the chosen position. */
	const TCHAR* AlignmentName() const
	{
		return Alignment == HAlign_Right ? TEXT("right") : Alignment == HAlign_Center ? TEXT("center") : TEXT("left");
	}

	/** Treat dormant scale values as irrelevant to a fixed or responsive width. */
	bool operator==(const FMDHarborImagePlacement& Other) const
	{
		return Layout == Other.Layout && Alignment == Other.Alignment
			&& (Layout.Mode != EMode::Percent || Percent == Other.Percent);
	}

	/** Format a concise mode label for the selection strip and drag readout. */
	FText Label() const;
};

/** The complete editable part of one image. Staging never modifies the block's Markdown source. */
struct FMDHarborImageSettings
{
	FString Target; /**< The entire Markdown destination, including directories and case. */
	FString Caption; /**< The original Markdown markup, independent of the editable display text. */
	FMDHarborImagePlacement Placement; /**< The only part previewed on the document while editing. */

	/** Capture only the fields owned by the image form. */
	static FMDHarborImageSettings Read(const FMDHarborMarkdownBlock& Block)
	{
		return {Block.LinkTarget, Block.Text, FMDHarborImagePlacement::Read(Block)};
	}

	/** A path is one destination. Pasting several lines must never concatenate them into another name. */
	bool HasMultilineTarget() const
	{
		for (TCHAR Ch : Target)
		{
			if (FChar::IsLinebreak(Ch))
			{
				return true;
			}
		}
		return false;
	}

	/** A same-name replacement or an intervening caption edit invalidates an older popup too. */
	bool Matches(const FMDHarborMarkdownBlock& Block) const
	{
		return Block.Type == EMDHarborMarkdownBlockType::Image
			&& Target.Equals(Block.LinkTarget, ESearchCase::CaseSensitive)
			&& Caption.Equals(Block.Text, ESearchCase::CaseSensitive)
			&& Placement == FMDHarborImagePlacement::Read(Block);
	}
};

/** Geometry owned by the displayed image. A popup may temporarily supply an unsaved placement. */
struct FMDHarborImageView
{
	FVector2D Source; /**< Raster aspect or the placeholder's logical bounds. */
	FVector2D Bounds; /**< Bounding box of the standard preview. */
	TWeakPtr<SWidget> Guide; /**< Container whose width constrains the image. */
	TWeakPtr<SBox> Host; /**< Optional left, center or right alignment slot. */
	TWeakPtr<FMDHarborImagePlacement> Preview; /**< A draft can never outlive its popup. */
	FSimpleDelegate OnSourceLoaded; /**< Refresh a still-open placement form after deferred decode. */
	double Inset = 0.; /**< Frame padding outside the drawable area. */
	bool bRaster = false; /**< Only decoded images have meaningful intrinsic dimensions. */

	/** Read the available width after the current layout pass without measuring the texture again. */
	double Available() const
	{
		const TSharedPtr<SWidget> Container = Guide.Pin();
		return Container ? FMath::Max(0., double(Container->GetCachedGeometry().GetLocalSize().X) - Inset - 1.) : 0.;
	}

	/** Track the shared Markdown layout rules for all drag and popup readouts. */
	FVector2D Size(const FMDHarborImagePlacement& Placement) const
	{
		return Placement.Layout.Measure(Source, Bounds, Placement.Percent, Available());
	}

	/** Determine the unrounded reference before a narrow viewport constrains the display. */
	FVector2D ScaleReference() const
	{
		return Source * FMath::Min3(1., Bounds.X / Source.X, Bounds.Y / Source.Y);
	}

	/** Move the existing image without rebuilding its texture or text controls. */
	void Align(EHorizontalAlignment Position) const
	{
		if (const TSharedPtr<SBox> Box = Host.Pin())
		{
			Box->SetHAlign(Position);
		}
	}
};
