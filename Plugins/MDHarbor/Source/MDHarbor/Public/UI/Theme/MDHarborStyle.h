/** @file Shared palette, typography, borders and form styles for MDHarbor and its extensions. */
#pragma once

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"

namespace MDHarborStyle
{
	/** All surfaces in a project use one personal palette, including separately compiled extensions. */
	struct FPalette
	{
		FLinearColor Canvas{.014f, .019f, .027f}; /**< Main reading and writing background. */
		FLinearColor Rail{.008f, .012f, .019f}; /**< Library and footer background. */
		FLinearColor Header{.011f, .016f, .024f}; /**< Persistent window header. */
		FLinearColor Tools{.020f, .027f, .039f}; /**< Toolbar and popup background. */
		FLinearColor Surface{.029f, .040f, .057f}; /**< Raised fields and neutral actions. */
		FLinearColor Edge{.048f, .063f, .088f}; /**< Quiet separators and card outlines. */
		FLinearColor Outline{.090f, .118f, .160f}; /**< Stronger outlines for interactive surfaces. */
		FLinearColor Text{.775f, .835f, .932f}; /**< Primary text and action glyphs. */
		FLinearColor Muted{.391f, .478f, .603f}; /**< Supporting text and inactive glyphs. */
		FLinearColor Accent{.255f, .521f, 1.f}; /**< Links and selected command ink. */
		FLinearColor Active{.016f, .069f, .164f}; /**< Selected rows and active command fills. */
		FLinearColor Selection{.049f, .154f, .319f, .87f}; /**< Selected text and block backgrounds. */
		FLinearColor Primary{.115f, .369f, 1.f}; /**< Primary command background. */
		FLinearColor OnPrimary{.002f, .010f, .033f}; /**< High-contrast ink on primary fills. */
		FLinearColor Draft{1.f, .591f, .147f}; /**< Unpublished changes and caution states. */
		FLinearColor Saved{.159f, .712f, .473f}; /**< Saved state and available destinations. */
		FLinearColor Danger{1.f, .291f, .223f}; /**< Errors and destructive actions. */
		FLinearColor Violet{.521f, .409f, 1.f}; /**< Reflected functions and secondary accents. */
	};

	/** The active palette has a stable address throughout the module lifetime. */
	MDHARBOR_API const FPalette& Palette();
	/** A revision changes only on a committed theme switch. */
	MDHARBOR_API uint32 PaletteRevision();

	inline const FLinearColor& Canvas = Palette().Canvas;
	inline const FLinearColor& Rail = Palette().Rail;
	inline const FLinearColor& Header = Palette().Header;
	inline const FLinearColor& Tools = Palette().Tools;
	inline const FLinearColor& Surface = Palette().Surface;
	inline const FLinearColor& Edge = Palette().Edge;
	inline const FLinearColor& Outline = Palette().Outline;
	inline const FLinearColor& Text = Palette().Text;
	inline const FLinearColor& Muted = Palette().Muted;
	inline const FLinearColor& Accent = Palette().Accent;
	inline const FLinearColor& Active = Palette().Active;
	inline const FLinearColor& Selection = Palette().Selection;
	inline const FLinearColor& Primary = Palette().Primary;
	inline const FLinearColor& OnPrimary = Palette().OnPrimary;
	inline const FLinearColor& Draft = Palette().Draft;
	inline const FLinearColor& Saved = Palette().Saved;
	inline const FLinearColor& Danger = Palette().Danger;
	inline const FLinearColor& Violet = Palette().Violet;

	/** Tint a semantic surface without assuming a light or dark background. */
	inline FLinearColor Tint(FLinearColor Background, FLinearColor Ink, float Amount)
	{
		return FMath::Lerp(Background, Ink, Amount);
	}

	/** Retain brush addresses while reinitializing only the styles requested after a palette change. */
	template <typename TStyle, typename TBuilder>
	const TStyle* Themed(TBuilder Build)
	{
		static TStyle Value = Build();
		static uint32 Revision = PaletteRevision();
		const uint32 Current = PaletteRevision();
		if (Current != Revision)
		{
			Value = Build();
			Revision = Current;
		}
		return &Value;
	}

	/** Use Slate's composite typeface to preserve CJK fallback in every control. */
	inline FSlateFontInfo Font(int32 Size = 10, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size);
	}

	/** A layout-only hit target that paints no background. */
	inline const FSlateBrush* Clear()
	{
		static const FSlateNoResource Brush;
		return &Brush;
	}

	/** A solid surface that can be tinted by its parent. */
	inline const FSlateBrush* Solid()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	/** Rounded control or small status badge. */
	inline const FSlateBrush* Round()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 6.f);
		return &Brush;
	}

	/** A round mark or pill, using half the allotted height as corner radius. */
	inline const FSlateBrush* Pill()
	{
		// Let Slate derive the radius at paint time. An oversized fixed radius clips small dots entirely.
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White);
		return &Brush;
	}

	/** A raised content panel with a thin outline. */
	inline const FSlateBrush* Card()
	{
		return Themed<FSlateRoundedBoxBrush>([] { return FSlateRoundedBoxBrush(Tools, 10.f, Edge, 1.f); });
	}

	/** Share field brushes across all rows and keep focus changes independent of layout. */
	inline const FEditableTextBoxStyle* Field()
	{
		return Themed<FEditableTextBoxStyle>([]
		{
			FEditableTextBoxStyle Result = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(TEXT("NormalEditableTextBox"));
			Result.SetFont(Font(10))
				.SetPadding(FMargin(9.f, 6.f))
				.SetBackgroundImageNormal(FSlateRoundedBoxBrush(Tools, 6.f, Edge, 1.f))
				.SetBackgroundImageHovered(FSlateRoundedBoxBrush(Surface, 6.f, Outline, 1.f))
				.SetBackgroundImageFocused(FSlateRoundedBoxBrush(Canvas, 6.f, Accent, 1.5f))
				.SetBackgroundImageReadOnly(FSlateRoundedBoxBrush(Tools, 6.f))
				.SetBackgroundColor(FLinearColor::White)
				.SetForegroundColor(Text)
				.SetFocusedForegroundColor(Text)
				.SetReadOnlyForegroundColor(Muted);
			return Result;
		});
	}

	/** Let the source editor blend into the canvas without repeating a form outline around the page. */
	inline const FEditableTextBoxStyle* EditorField()
	{
		return Themed<FEditableTextBoxStyle>([]
		{
			FEditableTextBoxStyle Result = *Field();
			const FSlateColorBrush Background(Canvas);
			Result.SetPadding(FMargin(0.f))
				.SetBackgroundImageNormal(Background)
				.SetBackgroundImageHovered(Background)
				.SetBackgroundImageFocused(Background)
				.SetBackgroundImageReadOnly(Background)
				.SetReadOnlyForegroundColor(Text);
			return Result;
		});
	}

	/** Preserve search navigation, IME composition and the built-in clear gesture. */
	inline const FSearchBoxStyle* Search()
	{
		return Themed<FSearchBoxStyle>([]
		{
			FSearchBoxStyle Result = FCoreStyle::Get().GetWidgetStyle<FSearchBoxStyle>(TEXT("SearchBox"));
			// Typing a query must not change the typeface or nudge the surrounding controls.
			Result.SetTextBoxStyle(*Field()).SetActiveFont(Font(10));
			return Result;
		});
	}

	/** Let each virtualized view inherit its host surface without an editor-style rectangular fill. */
	inline const FTableViewStyle* List()
	{
		static const FTableViewStyle Style = []
		{
			FTableViewStyle Result;
			Result.SetBackgroundBrush(*Clear());
			return Result;
		}();
		return &Style;
	}

	/** Give virtualized list rows the same hover, keyboard and selection states as the navigation rail. */
	inline const FTableRowStyle* Row()
	{
		return Themed<FTableRowStyle>([]
		{
			FTableRowStyle Result = FCoreStyle::Get().GetWidgetStyle<FTableRowStyle>(TEXT("TableView.Row"));
			Result.EvenRowBackgroundBrush = Result.OddRowBackgroundBrush = FSlateColorBrush(FLinearColor::Transparent);
			Result.EvenRowBackgroundHoveredBrush = Result.OddRowBackgroundHoveredBrush = FSlateRoundedBoxBrush(Surface, 6.f);
			Result.ActiveBrush = Result.InactiveBrush = FSlateRoundedBoxBrush(Active, 6.f);
			Result.ActiveHoveredBrush = Result.InactiveHoveredBrush = FSlateRoundedBoxBrush(Tint(Active, Accent, .12f), 6.f);
			Result.SelectorFocusedBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, 6.f, Accent, 1.f);
			Result.TextColor = Text;
			Result.SelectedTextColor = Text;
			return Result;
		});
	}

	/** Paint a single vertical rule between related control groups. */
	inline TSharedRef<SWidget> Divider(float Height = 18.f)
	{
		return SNew(SBox).HeightOverride(Height).WidthOverride(1.f)
			[SNew(SImage).Image(Solid()).ColorAndOpacity(Edge)];
	}

	/** Paint a horizontal seam between two surfaces. */
	inline TSharedRef<SWidget> Rule()
	{
		return SNew(SBox).HeightOverride(1.f)
			[SNew(SImage).Image(Solid()).ColorAndOpacity(Edge)];
	}
}
