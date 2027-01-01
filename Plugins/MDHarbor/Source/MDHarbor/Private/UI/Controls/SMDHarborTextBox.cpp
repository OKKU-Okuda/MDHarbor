/** @file Resolve visual lines using the native Slate layout and commit IME input once. */
#include "UI/Controls/SMDHarborTextBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Markdown/Links/MDHarborLink.h"
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "UI/Controls/MDHarborTextMenu.h"
#include "UI/Editor/Formatting/MDHarborReferenceDisplay.h"

#include "Framework/Text/ITextLayoutMarshaller.h"
#include "Framework/Text/IRun.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/TextHitPoint.h"
#include "InputCoreTypes.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Styling/WidgetStyle.h"
#include "UI/Theme/MDHarborFieldStyle.h"

/** Return the original inline text without the read-only display names. */
FString SMDHarborTextBox::OriginalText() const
{
	return ReferenceDisplay ? ReferenceDisplay->Original : GetText().ToString();
}

/** Convert search or scroll coordinates to the current visual layout. */
FTextLocation SMDHarborTextBox::PreviewLocation(const FTextLocation& At, bool bSelectionEnd) const
{
	return ReferenceDisplay ? ReferenceDisplay->ToPreview(At, bSelectionEnd) : At;
}

/** Convert a hit in this visual layout to its original inline text coordinate. */
FTextLocation SMDHarborTextBox::OriginalLocation(const FTextLocation& At) const
{
	return ReferenceDisplay ? ReferenceDisplay->ToOriginal(At) : At;
}

namespace MDHarborTextInputPrivate
{
	/** Hit-test the midpoint of a wrapped line using a shared horizontal screen position. */
	static FTextLocation LocationOnLine(FSlateTextLayout& Layout, const FTextLayout::FLineView& View,
		const FGeometry& Geometry, double AbsoluteX)
	{
		const double PixelX = Geometry.AbsoluteToLocal(FVector2D(AbsoluteX, 0.f)).X * Layout.GetScale();
		const double PixelY = View.OffsetY + Layout.GetVerticalDisplayOffset() + View.Size.Y * .5f;
		return Layout.GetTextLocationAt(View, FVector2D(PixelX, PixelY));
	}

	// Only the current synchronous change notification belongs to this composition.
	static thread_local bool bApplyingComposition = false;
}

/** Use the current widget's text input context. */
TSharedRef<ITextInputMethodContext> SMDHarborTextBox::GetInputContext() const
{
	return MDHarborTextMenu::InputContext(*EditableText);
}

/** Report whether Slate still has an open IME composition. */
bool SMDHarborTextBox::IsComposing() const
{
	return EditableText && GetInputContext()->IsComposing();
}

/** Close the gap between the native commit and the next Slate timer tick. */
bool SMDHarborTextBox::PrepareForEditorCommand()
{
	if (IsComposing())
	{
		return false;
	}
	// The timer remains registered. FinishComposition clears the pending flag before notifying the host.
	if (bCompositionPending)
	{
		FinishComposition(GetText());
	}
	return true;
}

/** Separate the final IME commit from nearby typing in the undo history. */
bool SMDHarborTextBox::IsApplyingComposition()
{
	return MDHarborTextInputPrivate::bApplyingComposition;
}

/** Defer intermediate composition changes until the IME settles. */
void SMDHarborTextBox::HandleInputChanged(const FText& Text)
{
	if (IsComposing())
	{
		// The IME reports tentative keystrokes and candidate changes as text changes.
		// Observe completion on the next frame even if the accepted candidate is unchanged.
		bCompositionPending = true;
		if (!bCheckingComposition)
		{
			bCheckingComposition = true;
			RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborTextBox::CheckComposition));
		}
		return;
	}
	if (bCompositionPending)
	{
		FinishComposition(Text);
	}
	else
	{
		SettledTextChanged.ExecuteIfBound(Text);
	}
}

/** Commit finished input before a focus change can remove the widget. */
void SMDHarborTextBox::HandleInputCommitted(const FText& Text, ETextCommit::Type Reason)
{
	// Forward the confirmed text before a focus change can remove this field.
	if (bCompositionPending && !IsComposing())
	{
		FinishComposition(Text);
	}
	TextCommitted.ExecuteIfBound(Text, Reason);
}

/** Publish one composition edit, then refresh the caret against the new text. */
void SMDHarborTextBox::FinishComposition(const FText& Text)
{
	bCompositionPending = false;
	TGuardValue<bool> Applying(MDHarborTextInputPrivate::bApplyingComposition, true);
	SettledTextChanged.ExecuteIfBound(Text);
	// Selection offsets become meaningful again after the document receives the final text.
	if (HasFocusedDescendants() || HasKeyboardFocus())
	{
		CursorChanged.ExecuteIfBound(GetCursorLocation());
	}
}

/** Observe composition completion even if the last candidate did not change. */
EActiveTimerReturnType SMDHarborTextBox::CheckComposition(double Time, float DeltaTime)
{
	if (bCompositionPending && IsComposing())
	{
		return EActiveTimerReturnType::Continue;
	}
	bCheckingComposition = false;
	if (bCompositionPending)
	{
		FinishComposition(GetText());
	}
	return EActiveTimerReturnType::Stop;
}

/** Preview a mouse press before it reaches the target widget. */
FReply SMDHarborTextBox::OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Route selection gestures and inline link clicks before moving the caret.
	if (OnPointerPlaced && (Mouse.GetEffectingButton() == EKeys::LeftMouseButton || Mouse.GetEffectingButton() == EKeys::RightMouseButton))
	{
		FReply Placed = OnPointerPlaced(Mouse);
		if (Placed.IsEventHandled())
		{
			return Placed;
		}
	}
	if (OnInlineLink && Mouse.GetEffectingButton() == EKeys::LeftMouseButton && !Mouse.IsShiftDown() && !Mouse.IsAltDown()
		&& (bClickOpensLink || Mouse.IsControlDown() || Mouse.IsCommandDown())
		&& OpenInlineLinkAt(Mouse.GetScreenSpacePosition()))
	{
		return FReply::Handled();
	}
	ContextClick.Record(Mouse);
	return SMultiLineEditableTextBox::OnPreviewMouseButtonDown(Geometry, Mouse);
}

/** Open a link only when the pointer is over a visible character. */
bool SMDHarborTextBox::OpenInlineLinkAt(FVector2D Screen) const
{
	const TOptional<FTextLocation> Location = HitInlineGlyph(Screen);
	return Location && OnInlineLink && OnInlineLink(*Location);
}

/** Resolve the same glyph for link tooltips and clicks without moving Slate's insertion point. */
TOptional<FTextLocation> SMDHarborTextBox::HitInlineGlyph(FVector2D Screen) const
{
	const TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin();
	if (!Layout || !EditableText || bCompositionPending || IsComposing() || !EditableText->GetCachedGeometry().IsUnderLocation(Screen))
	{
		return {};
	}
	const FVector2D Local = EditableText->GetCachedGeometry().AbsoluteToLocal(Screen) * Layout->GetScale();
	return InlineGlyphAt(*Layout, Local);
}

/** Resolve a character rather than an insertion point at a scaled Slate layout position. */
TOptional<FTextLocation> SMDHarborTextBox::InlineGlyphAt(const FSlateTextLayout& Layout, FVector2D Local)
{
	FTextLocation Location;
	return MDHarborMarkdownEditor::FindLinkFragment(Layout, Local, Location)
		? TOptional<FTextLocation>(Location) : TOptional<FTextLocation>();
}

/** The layout may be stale during IME composition. Never infer a target from unconfirmed text. */
FString SMDHarborTextBox::ReferenceAt(const FTextLocation& Location) const
{
	const TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin();
	if (!Layout || !Layout->GetLineModels().IsValidIndex(Location.GetLineIndex()) || bCompositionPending || IsComposing())
	{
		return {};
	}
	const FTextLayout::FLineModel& Line = Layout->GetLineModels()[Location.GetLineIndex()];
	for (const FTextLayout::FRunModel& Run : Line.Runs)
	{
		const FTextRange Span = Run.GetTextRange();
		if (Location.GetOffset() >= Span.BeginIndex && Location.GetOffset() < Span.EndIndex)
		{
			return Run.GetRun()->GetRunInfo().MetaData.FindRef(TEXT("MDHarbor.Link"));
		}
	}
	return {};
}

/** Return the tooltip for this widget, keeping the same Slate object while a link is hovered. */
TSharedPtr<IToolTip> SMDHarborTextBox::GetToolTip()
{
	if (OnInlineLink && IsHovered() && FSlateApplication::IsInitialized())
	{
		if (const TSharedPtr<IToolTip> InlineTip = InlineToolTipAt(FSlateApplication::Get().GetCursorPos()))
		{
			return InlineTip;
		}
	}
	HoveredReference.Reset();
	ReferenceTip.Reset();
	return SMultiLineEditableTextBox::GetToolTip();
}

/** Use the same hit test as a click, without moving the insertion point. */
TSharedPtr<IToolTip> SMDHarborTextBox::InlineToolTipAt(FVector2D Screen)
{
	const TOptional<FTextLocation> Glyph = HitInlineGlyph(Screen);
	const FString Target = Glyph ? ReferenceAt(*Glyph) : FString();
	if (Target.IsEmpty())
	{
		return {};
	}
	if (ReferenceTip && Target.Equals(HoveredReference, ESearchCase::CaseSensitive))
	{
		return ReferenceTip;
	}
	TArray<FText> Lines;
	if (const TOptional<FMDHarborReference> Link = FMDHarborReference::Parse(Target))
	{
		const FMDHarborReferenceInfo Info = FMDHarborReflection::DescribeForDisplay(*Link);
		Lines.Add(Info.Title());
		if (!Info.Signature.IsEmpty())
		{
			Lines.Add(FText::FromString(Info.Signature));
		}
	}
	Lines.Add(FText::FromString(Target));
	if (FMDHarborLink{FString(), Target}.SupportsCard())
	{
		Lines.Add(bClickOpensLink
			? NSLOCTEXT("MDHarborInlineLink", "ReadHint", "Click to open")
			: NSLOCTEXT("MDHarborInlineLink", "EditHint", "Ctrl+click to open  ·  Ctrl+K to edit"));
	}
	else if (!bClickOpensLink)
	{
		Lines.Add(NSLOCTEXT("MDHarborInlineLink", "EditOnly", "Ctrl+K to edit"));
	}
	HoveredReference = Target;
	ReferenceTip = FSlateApplication::Get().MakeToolTip(FText::Join(INVTEXT("\n"), Lines));
	return ReferenceTip;
}

/** Capture the body layout while retaining the original change and commit callbacks. */
void SMDHarborTextBox::Construct(const FArguments& InArgs)
{
	FArguments Options = InArgs;
	FormattingMarshaller = InArgs._Marshaller;
	// Keep long identifiers and unbroken URLs inside their allocated column.
	Options.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
	if (InArgs._OnTextChanged.IsBound())
	{
		SettledTextChanged = InArgs._OnTextChanged;
		TextCommitted = InArgs._OnTextCommitted;
		CursorChanged = InArgs._OnCursorMoved;
		Options.OnTextChanged(this, &SMDHarborTextBox::HandleInputChanged);
		Options.OnTextCommitted(this, &SMDHarborTextBox::HandleInputCommitted);
	}
	Options.CreateSlateTextLayout_Lambda([this](SWidget* Owner, const FTextBlockStyle& BaseTextStyle)
	{
		// Slate normally updates the font after creating the first layout. Seed the correct font
		// so empty rows and IME pre-edit text keep a stable line height when focus changes.
		FTextBlockStyle InitialStyle = BaseTextStyle;
		if (FontOverride.IsSet())
		{
			InitialStyle.SetFont(FontOverride.Get());
		}
		TSharedRef<FSlateTextLayout> Layout = FSlateTextLayout::Create(Owner, InitialStyle);
		// Slate creates the body first and the hint second. Only the body controls hit testing.
		if (!VisualLayout.IsValid())
		{
			VisualLayout = Layout;
		}
		return Layout;
	});
	Options.OnContextMenuOpening(FOnContextMenuOpening::CreateSPLambda(this, [this]()
	{
		TSharedPtr<SWidget> Popup = MDHarborTextMenu::ForField(EditableText, SharedThis(this));
		LastTextMenu = Popup;
		return ContextClick.Present(EditableText, Popup);
	}));
	SMultiLineEditableTextBox::Construct(Options);
}

/** Tell Slate to rebuild styles even when its plain-text snapshot is unchanged. */
void SMDHarborTextBox::RefreshFormatting()
{
	// Dirty the current marshaller so Slate preserves the caret, selection and live input context.
	if (const TSharedPtr<ITextLayoutMarshaller> Marshaller = FormattingMarshaller.Pin())
	{
		Marshaller->MakeDirty();
	}
	Refresh();
	// A size change can also reflow the paragraph and move the next block.
	Invalidate(EInvalidateWidgetReason::Layout);
}

/** Track only live text menus, allowing other panels to retain their formatting anchor. */
bool SMDHarborTextBox::HasOpenTextMenu() const
{
	const TSharedPtr<SWidget> Popup = LastTextMenu.Pin();
	return Popup && Popup->GetParentWidget().IsValid() && FSlateApplication::Get().AnyMenusVisible();
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborTextBox::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Route menu navigation before handling ordinary field keys.
	const FReply Reply = MDHarborTextMenu::HandleKey(EditableText, Event, *this);
	return Reply.IsEventHandled() ? Reply : SMultiLineEditableTextBox::OnPreviewKeyDown(Geometry, Event);
}

/** Paint this widget and its children and return the highest layer ID used. */
int32 SMDHarborTextBox::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& InStyle, bool bParentEnabled) const
{
	// Both the hint and body use the same marshaller. Only an empty field needs extra tint.
	FWidgetStyle PaintStyle = InStyle;
	if (const TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin(); FormattingMarshaller.IsValid() && Layout && Layout->IsEmpty() && !GetHintText().IsEmpty())
	{
		PaintStyle.BlendColorAndOpacityTint(MDHarborStyle::SoftInkTint());
	}
	return SMultiLineEditableTextBox::OnPaint(Args, Geometry, CullingRect, DrawElements, LayerId, PaintStyle, bParentEnabled);
}

/** Resolve a screen position against the displayed text layout. */
FTextLocation SMDHarborTextBox::LocationAt(FVector2D Screen) const
{
	if (TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin())
	{
		return Layout->GetTextLocationAt(EditableText->GetCachedGeometry().AbsoluteToLocal(Screen) * Layout->GetScale());
	}
	return GetCursorLocation();
}

/** Move one wrapped line while preserving the preferred horizontal position. */
FTextLocation SMDHarborTextBox::AdjacentLine(const FTextLocation& Cursor, double X, int32 Direction) const
{
	if (TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin())
	{
		const int32 Index = Layout->GetLineViewIndexForTextLocation(Cursor, true) + Direction;
		if (Layout->GetLineViews().IsValidIndex(Index))
		{
			const FTextLayout::FLineView& View = Layout->GetLineViews()[Index];
			return MDHarborTextInputPrivate::LocationOnLine(*Layout, View, EditableText->GetCachedGeometry(), X);
		}
	}
	return Cursor;
}

/** Use visual wraps for Shift+Home and Shift+End across paragraph boundaries. */
FTextLocation SMDHarborTextBox::VisualLineEdge(const FTextLocation& Cursor, bool bEnd) const
{
	if (TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin())
	{
		const int32 Index = Layout->GetLineViewIndexForTextLocation(Cursor, true);
		if (Layout->GetLineViews().IsValidIndex(Index))
		{
			const FTextRange& Range = Layout->GetLineViews()[Index].Range;
			return FTextLocation(Cursor.GetLineIndex(), bEnd ? Range.EndIndex : Range.BeginIndex);
		}
	}
	return Cursor;
}

/** Return the upper or lower edge of the visual line at a text location. */
FVector2D SMDHarborTextBox::TextPosition(const FTextLocation& Location, bool bBottom) const
{
	if (TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin())
	{
		// Use the visual line edges so the formatting toolbar stays clear of every glyph.
		FVector2D Pixel = Layout->GetLocationAt(Location, true);
		const int32 Index = Layout->GetLineViewIndexForTextLocation(Location, true);
		if (Layout->GetLineViews().IsValidIndex(Index))
		{
			const FTextLayout::FLineView& View = Layout->GetLineViews()[Index];
			Pixel.Y = View.OffsetY + Layout->GetVerticalDisplayOffset() + (bBottom ? View.Size.Y : 0.f);
		}
		return EditableText->GetCachedGeometry().LocalToAbsolute(Pixel / FMath::Max(Layout->GetScale(), .01f));
	}
	return GetCachedGeometry().GetAbsolutePosition();
}

/** Test whether the requested vertical move can stay inside this widget. */
bool SMDHarborTextBox::HasVisualNeighbor(const FTextLocation& Location, bool bPrevious) const
{
	if (TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin())
	{
		const int32 Current = Layout->GetLineViewIndexForTextLocation(Location, true);
		return Current != INDEX_NONE && Layout->GetLineViews().IsValidIndex(Current + (bPrevious ? -1 : 1));
	}
	return false;
}

/** Enter an adjacent widget on its first or last visual line. */
FTextLocation SMDHarborTextBox::VerticalDestination(double AbsoluteX, bool bLast, const FTextLocation& Fallback) const
{
	if (TSharedPtr<FSlateTextLayout> Layout = VisualLayout.Pin())
	{
		const TArray<FTextLayout::FLineView>& Views = Layout->GetLineViews();
		if (!Views.IsEmpty())
		{
			const FTextLayout::FLineView& View = bLast ? Views.Last() : Views[0];
			return MDHarborTextInputPrivate::LocationOnLine(*Layout, View, EditableText->GetCachedGeometry(), AbsoluteX);
		}
	}
	return Fallback;
}
