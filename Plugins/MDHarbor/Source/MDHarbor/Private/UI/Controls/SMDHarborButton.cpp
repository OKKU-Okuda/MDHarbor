/** @file Shared interaction surfaces, typography and active indicators for workspace actions. */
#include "UI/Controls/SMDHarborButton.h"

#include "Rendering/DrawElements.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborButtonsPrivate
{
	using ETone = EMDHarborTone;

	/**
	 * Paint a disabled label once with our palette, avoiding Slate's stacked disabled effects.
	 * Input and accessibility stay on the disabled parent button.
	 */
	class SActionFace final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SActionFace) {}
			/** Custom face used when no text label is supplied. */
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		/** Take the already assembled face, which may include editor-provided formatted text. */
		void Construct(const FArguments& InArgs, ETone InTone)
		{
			Tone = InTone;
			SetCanTick(false);
			ChildSlot[InArgs._Content.Widget];
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			// Preserve theme-specific ink on disabled primary fills and soften other labels with a single tint.
			if (bParentEnabled)
			{
				return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, WidgetStyle, true);
			}
			FWidgetStyle Disabled = WidgetStyle;
			Disabled.SetForegroundColor(Tone == ETone::Primary ? MDHarborStyle::OnPrimary : MDHarborStyle::Text);
			if (Tone != ETone::Primary)
			{
				Disabled.BlendColorAndOpacityTint(MDHarborStyle::SoftInkTint());
			}
			return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, Disabled, true);
		}

	private:
		ETone Tone = ETone::Quiet; /**< Disabled colour treatment inherited from the action. */
	};

	/** Keep all button states the same size, including the pressed and disabled states. */
	static FButtonStyle MakeStyle(FLinearColor Normal, FLinearColor Hovered, FLinearColor Pressed, FLinearColor Disabled = FLinearColor::Transparent)
	{
		FButtonStyle Result;
		Result.SetNormal(FSlateRoundedBoxBrush(Normal, 6.f))
			.SetHovered(FSlateRoundedBoxBrush(Hovered, 6.f))
			.SetPressed(FSlateRoundedBoxBrush(Pressed, 6.f))
			.SetDisabled(FSlateRoundedBoxBrush(Disabled, 6.f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));
		return Result;
	}

	/** Share the brushes between every instance instead of allocating styles per row. */
	static const FButtonStyle* SurfaceStyle(ETone Tone)
	{
		using namespace MDHarborStyle;
		switch (Tone)
		{
		case ETone::Primary:
			return Themed<FButtonStyle>([]
			{
				const FPrimaryFills Fills;
				return MakeStyle(Fills.Normal, Fills.Hovered, Fills.Pressed, Fills.Disabled);
			});
		case ETone::Neutral:
			return Themed<FButtonStyle>([] { return MakeStyle(Surface, Edge, Tint(Edge, Outline, .30f), Surface); });
		case ETone::Danger:
			return Themed<FButtonStyle>([] { return MakeStyle(FLinearColor::Transparent, Danger.CopyWithNewOpacity(.15f), Danger.CopyWithNewOpacity(.24f)); });
		default:
			return Themed<FButtonStyle>([] { return MakeStyle(FLinearColor::Transparent, Text.CopyWithNewOpacity(.08f), Text.CopyWithNewOpacity(.14f)); });
		}
	}

	/** Resolve static colours once. Only selected or caller-supplied bindings are dynamic. */
	template<typename ArgsType>
	static TAttribute<FSlateColor> Foreground(const ArgsType& Args)
	{
		using namespace MDHarborStyle;
		if (Args._ForegroundColor.IsSet())
		{
			return Args._ForegroundColor;
		}
		if (Args._Tone == ETone::Primary)
		{
			return FSlateColor(OnPrimary);
		}
		if (Args._Tone == ETone::Danger)
		{
			return FSlateColor(Danger);
		}
		const FLinearColor Resting = Args._Tone == ETone::Tab ? Muted : Text;
		if (!Args._Selected.IsBound())
		{
			return FSlateColor(Args._Selected.Get() ? Accent : Resting);
		}
		return TAttribute<FSlateColor>::CreateLambda([Selected = Args._Selected, Resting]()
		{
			return FSlateColor(Selected.Get() ? MDHarborStyle::Accent : Resting);
		});
	}

	/** Leave single glyphs lightweight. Wrap text and custom faces for consistent disabled contrast. */
	template<typename ArgsType>
	static TSharedRef<SWidget> Content(const ArgsType& Args, TSharedRef<SWidget> Label, bool bArrow)
	{
		const TAttribute<FSlateColor> Ink = Foreground(Args);
		if (Args._Text.IsSet())
		{
			Label = SNew(STextBlock).Text(Args._Text).ColorAndOpacity(Ink)
				.Font(MDHarborStyle::Font(10, Args._Tone == ETone::Primary))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis);
		}
		const bool bLabel = Label != SNullWidget::NullWidget;
		const bool bIcon = Args._Icon.IsSet();
		if (!bIcon && !bArrow)
		{
			return SNew(SActionFace, Args._Tone)[Label];
		}
		const auto Icon = [&]()
		{
			return SNew(SMDHarborIcon).Icon(Args._Icon).Size(Args._IconSize).ColorAndOpacity(Ink);
		};
		if (bIcon && !bLabel && !bArrow && Args._Tone != ETone::Primary)
		{
			return Icon();
		}
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bIcon)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Icon()];
		}
		if (bLabel)
		{
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(bIcon ? 6.f : 0.f, 0.f, 0.f, 0.f)[Label];
		}
		if (bArrow)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(bIcon || bLabel ? 5.f : 0.f, 0.f, 0.f, 0.f)
				[SNew(SMDHarborIcon).Icon(EMDHarborIcon::Down).Size(12.f).ColorAndOpacity(Ink)];
		}
		return SNew(SActionFace, Args._Tone)[Row];
	}
}

/** Use Slate's input and accessibility implementation while replacing its content and styling. */
void SMDHarborButton::Construct(const FArguments& InArgs)
{
	Selected = InArgs._Selected;
	Tone = InArgs._Tone;
	SButton::Construct(SButton::FArguments()
		.ButtonStyle(MDHarborButtonsPrivate::SurfaceStyle(Tone))
		.ContentPadding(InArgs._ContentPadding)
		.HAlign(InArgs._HAlign).VAlign(InArgs._VAlign)
		.IsFocusable(InArgs._IsFocusable)
		.OnClicked(InArgs._OnClicked)
		[MDHarborButtonsPrivate::Content(InArgs, InArgs._Content.Widget, false)]);
}

/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
FReply SMDHarborButton::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// Keep Slate's press, capture and cancellation behavior. Suppress its implicit focus transfer for field commands.
	FReply Reply = SButton::OnMouseButtonDown(Geometry, Event);
	if (Reply.IsEventHandled() && !Reply.GetUserFocusRecepient().IsValid())
	{
		if (const TSharedPtr<SWidget> Field = FMDHarborMenu::RetainedFieldForPress(Event))
		{
			Reply.SetUserFocus(Field.ToSharedRef());
		}
	}
	return Reply;
}

/** Paint this widget and its children and return the highest layer ID used. */
int32 SMDHarborButton::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const
{
	// Highlight the active sheet along its edge and mark the active outline row on its leading side.
	using namespace MDHarborStyle;
	const FVector2f Size(Geometry.GetLocalSize());
	if (Selected.Get() && Size.X > 4.f && Size.Y > 4.f)
	{
		const FLinearColor Tint = WidgetStyle.GetColorAndOpacityTint();
		if (Tone != EMDHarborTone::Tab)
		{
			FSlateDrawElement::MakeBox(Elements, LayerId++, Geometry.ToPaintGeometry(), Round(), ESlateDrawEffect::None, Tint * Active);
		}
		if (Tone == EMDHarborTone::Tab || Tone == EMDHarborTone::Navigation)
		{
			const bool bTab = Tone == EMDHarborTone::Tab;
			const FVector2f Extent = bTab ? FVector2f(Size.X - 4.f, 2.f) : FVector2f(2.f, Size.Y - 4.f);
			const FVector2f Offset = bTab ? FVector2f(2.f, Size.Y - 2.f) : FVector2f(0.f, 2.f);
			FSlateDrawElement::MakeBox(Elements, LayerId++, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Offset)),
				Solid(), ESlateDrawEffect::None, Tint * Accent);
		}
	}
	return SButton::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, WidgetStyle, bParentEnabled);
}

/** Replace the editor's dropdown arrow with the same path used in the sidebar and toolbar. */
void SMDHarborComboButton::Construct(const FArguments& InArgs)
{
	SComboButton::Construct(SComboButton::FArguments()
		.ButtonStyle(MDHarborButtonsPrivate::SurfaceStyle(InArgs._Tone))
		.ContentPadding(InArgs._ContentPadding)
		.Method(EPopupMethod::UseCurrentWindow)
		.MenuPlacement(InArgs._MenuPlacement)
		.HasDownArrow(false)
		.OnGetMenuContent(InArgs._OnGetMenuContent)
		.ButtonContent()[MDHarborButtonsPrivate::Content(InArgs, InArgs._ButtonContent.Widget, InArgs._HasDownArrow)]);

	// Hosted dropdowns already provide a rounded card. Suppress both the stack and combo borders.
	bShowMenuBackground = false;
	MenuBorderBrush = FStyleDefaults::GetNoBrush();
	MenuBorderPadding = FMargin(0.f);
}
