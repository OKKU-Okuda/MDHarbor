/** @file Construct the sample's editable Widget Blueprint using only native UMG controls and original symbols. */
#include "UI/RelayHUDDesigner.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/RelayGlyph.h"
#include "UI/RelayHUDWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace RelayHUDDesigner
{
	/** Define colors in sRGB so the values correspond to the Designer's hexadecimal fields. */
	static FLinearColor Color(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	/** Assemble a responsive tree rather than drawing an opaque, fixed-resolution HUD image. */
	class FLayout
	{
	public:
		/** Work exclusively inside the asset supplied by the sample generator. */
		FLayout(UWidgetTree& InTree, UCanvasPanel& InCanvas)
			: Tree(InTree), Canvas(InCanvas)
		{
		}

		/** Keep leaf names stable for the native bindings and the generated documentation. */
		void Build()
		{
			Canvas.SetVisibility(ESlateVisibility::HitTestInvisible);
			Route();
			Clock();
			Movement();
			Abilities();
			Guidance();
			Finish();
		}

	private:
		UWidgetTree& Tree;
		UCanvasPanel& Canvas;
		const FLinearColor Deep = Color(12, 35, 46, 239);
		const FLinearColor Key = Color(42, 69, 77);
		const FLinearColor Paper = Color(248, 249, 233);
		const FLinearColor Mint = Color(115, 238, 199);
		const FLinearColor Gold = Color(255, 211, 107);
		const FLinearColor Coral = Color(255, 132, 112);

		/** Keep static elements out of the Blueprint variable list until a native binding requests them. */
		template <typename T>
		T* Make(FName Name) const
		{
			T* Result = Tree.ConstructWidget<T>(T::StaticClass(), Name);
			Result->bIsVariable = false;
			return Result;
		}

		/** Anchor each group at its own pivot so text growth does not push it outside the screen. */
		void Place(UWidget* Widget, FVector2D Anchor, FVector2D Offset, int32 ZOrder = 0) const
		{
			UCanvasPanelSlot* Slot = Canvas.AddChildToCanvas(Widget);
			Slot->SetAnchors(FAnchors(static_cast<float>(Anchor.X), static_cast<float>(Anchor.Y)));
			Slot->SetAlignment(Anchor);
			Slot->SetPosition(Offset);
			Slot->SetAutoSize(true);
			Slot->SetZOrder(ZOrder);
			Widget->SetRenderTransformPivot(Anchor);
		}

		/** Center a child in a horizontal stack and optionally let it consume the available width. */
		static void Across(UHorizontalBox* Row, UWidget* Widget, float Gap = 0.f, bool bFill = false)
		{
			UHorizontalBoxSlot* Slot = Row->AddChildToHorizontalBox(Widget);
			Slot->SetVerticalAlignment(VAlign_Center);
			Slot->SetPadding(FMargin(Gap, 0.f, 0.f, 0.f));
			if (bFill)
			{
				Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}

		/** Place a row beneath its predecessor using content size, without hard-coding text height. */
		static void Below(UVerticalBox* Column, UWidget* Widget, float Gap = 0.f, EHorizontalAlignment Alignment = HAlign_Fill)
		{
			UVerticalBoxSlot* Slot = Column->AddChildToVerticalBox(Widget);
			Slot->SetHorizontalAlignment(Alignment);
			Slot->SetPadding(FMargin(0.f, Gap, 0.f, 0.f));
		}

		/** Build an editable rounded panel with a subtle rim that reads against sky and grass. */
		UBorder* Panel(FName Name, FLinearColor Fill, float Radius, FMargin Padding, bool bRim = true) const
		{
			UBorder* Result = Make<UBorder>(Name);
			const FLinearColor Rim = bRim ? Color(211, 255, 249, 68) : FLinearColor::Transparent;
			Result->SetBrush(FSlateRoundedBoxBrush(Fill, Radius, Rim, bRim ? 1.f : 0.f));
			Result->SetPadding(Padding);
			Result->SetHorizontalAlignment(HAlign_Fill);
			Result->SetVerticalAlignment(VAlign_Center);
			return Result;
		}

		/** Reuse the text control's default font so the Blueprint has no sample font asset dependency. */
		UTextBlock* Label(FName Name, const TCHAR* Value, float Size, FLinearColor Ink, int32 Spacing = 0) const
		{
			UTextBlock* Result = Make<UTextBlock>(Name);
			FSlateFontInfo Font = Result->GetFont();
			Font.Size = Size;
			Font.LetterSpacing = Spacing;
			Result->SetFont(Font);
			Result->SetColorAndOpacity(FSlateColor(Ink));
			Result->SetText(FText::AsCultureInvariant(Value));
			return Result;
		}

		/** Add an original vector control whose shape and color are visible to the Designer. */
		URelayGlyph* Symbol(FName Name, ERelayGlyphKind Kind, float Size, FLinearColor Ink) const
		{
			URelayGlyph* Result = Make<URelayGlyph>(Name);
			Result->Symbol = Kind;
			Result->Diameter = Size;
			Result->Ink = Ink;
			return Result;
		}

		/** Give keyboard prompts a consistent silhouette across movement and action cards. */
		UBorder* Keycap(const TCHAR* Prefix, const TCHAR* Caption) const
		{
			UBorder* Result = Panel(FName(*(FString(Prefix) + TEXT("Keycap"))), Key, 6.f, FMargin(8.f, 4.f), false);
			Result->SetContent(Label(FName(*(FString(Prefix) + TEXT("Binding"))), Caption, 11.f, Paper, 50));
			return Result;
		}

		/** Put progress and health together so the player can check both with a single glance. */
		void Route() const
		{
			UBorder* Outer = Panel(TEXT("RoutePanel"), Deep, 18.f, FMargin(20.f, 14.f));
			UVerticalBox* Stack = Make<UVerticalBox>(TEXT("RouteStack"));
			Outer->SetContent(Stack);

			UHorizontalBox* Flight = Make<UHorizontalBox>(TEXT("FlightHeader"));
			Across(Flight, Symbol(TEXT("RouteEmblem"), ERelayGlyphKind::Beacon, 21.f, Mint));
			Across(Flight, Label(TEXT("FlightName"), TEXT("SKYLOOM RELAY"), 11.f, Mint, 160), 7.f, true);
			Across(Flight, Symbol(TEXT("LifeStrip"), ERelayGlyphKind::Vitality, 21.f, Coral), 22.f);
			Below(Stack, Flight);

			UHorizontalBox* Task = Make<UHorizontalBox>(TEXT("CurrentObjective"));
			UTextBlock* Goal = Label(TEXT("RouteGoal"), TEXT("Light the beacons"), 19.f, Paper);
			Goal->SetMinDesiredWidth(220.f);
			Across(Task, Goal, 0.f, true);
			UBorder* Counter = Panel(TEXT("CountBackground"), Key, 10.f, FMargin(11.f, 5.f), false);
			Counter->SetContent(Label(TEXT("BeaconCount"), TEXT("0 / 3"), 15.f, Gold, 30));
			Across(Task, Counter, 18.f);
			Below(Stack, Task, 7.f);
			Place(Outer, FVector2D(0, 0), FVector2D(30, 28));
		}

		/** Size the clock to a stable width so fractional changes never slide the glyph. */
		void Clock() const
		{
			UBorder* Outer = Panel(TEXT("TimePanel"), Deep, 16.f, FMargin(17.f, 10.f));
			UHorizontalBox* Row = Make<UHorizontalBox>(TEXT("TimeRow"));
			Outer->SetContent(Row);
			Across(Row, Symbol(TEXT("Stopwatch"), ERelayGlyphKind::Clock, 22.f, Mint));
			UTextBlock* Time = Label(TEXT("RunClock"), TEXT("00:00.0"), 18.f, Paper, 35);
			Time->SetMinDesiredWidth(95.f);
			Time->SetJustification(ETextJustify::Center);
			Across(Row, Time, 10.f);
			Place(Outer, FVector2D(1, 0), FVector2D(-30, 28));
		}

		/** Group the basic controls in a low-priority strip that can collapse on narrow screens. */
		void Movement() const
		{
			UBorder* Outer = Panel(TEXT("MovementPanel"), Deep, 15.f, FMargin(15.f, 12.f));
			UHorizontalBox* Row = Make<UHorizontalBox>(TEXT("MovementBindings"));
			Outer->SetContent(Row);
			Across(Row, Keycap(TEXT("Move"), TEXT("WASD")));
			Across(Row, Label(TEXT("MoveAction"), TEXT("Move"), 13.f, Paper), 8.f);
			Across(Row, Keycap(TEXT("Jump"), TEXT("SPACE")), 18.f);
			Across(Row, Label(TEXT("JumpAction"), TEXT("Jump"), 13.f, Paper), 8.f);
			Across(Row, Keycap(TEXT("Restart"), TEXT("R")), 18.f);
			Across(Row, Label(TEXT("RestartAction"), TEXT("Retry"), 13.f, Paper), 8.f);
			Place(Outer, FVector2D(0, 1), FVector2D(30, -28));
		}

		/** Create one named action card, leaving its charge bar accessible in the Designer. */
		UBorder* Ability(const TCHAR* Name, const TCHAR* Binding, ERelayGlyphKind Kind, FLinearColor Accent) const
		{
			const auto Id = [Name](const TCHAR* Suffix) { return FName(*(FString(Name) + Suffix)); };
			UBorder* Outer = Panel(Id(TEXT("Panel")), Deep, 16.f, FMargin(16.f, 13.f));
			UVerticalBox* Column = Make<UVerticalBox>(Id(TEXT("Stack")));
			Outer->SetContent(Column);

			UHorizontalBox* Row = Make<UHorizontalBox>(Id(TEXT("Header")));
			Across(Row, Symbol(Id(TEXT("Symbol")), Kind, 23.f, Accent));
			Across(Row, Label(Id(TEXT("Action")), Name, 15.f, Paper), 9.f, true);
			Across(Row, Keycap(Name, Binding), 18.f);
			Below(Column, Row);

			USizeBox* Gauge = Make<USizeBox>(Id(TEXT("Track")));
			Gauge->SetHeightOverride(5.f);
			Gauge->SetMinDesiredWidth(170.f);
			UProgressBar* Charge = Make<UProgressBar>(Id(TEXT("Charge")));
			FProgressBarStyle Style;
			Style.SetBackgroundImage(FSlateRoundedBoxBrush(Key, 2.5f));
			Style.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 2.5f));
			Charge->SetWidgetStyle(Style);
			Charge->SetBarFillStyle(EProgressBarFillStyle::Scale);
			Charge->SetBorderPadding(FVector2D::ZeroVector);
			Charge->SetFillColorAndOpacity(Accent);
			Charge->SetPercent(1.f);
			Gauge->SetContent(Charge);
			Below(Column, Gauge, 10.f);
			return Outer;
		}

		/** Match the action accents to the corresponding mobility and pulse effects. */
		void Abilities() const
		{
			UHorizontalBox* Group = Make<UHorizontalBox>(TEXT("ActionsPanel"));
			Across(Group, Ability(TEXT("Dash"), TEXT("SHIFT"), ERelayGlyphKind::Dash, Mint));
			Across(Group, Ability(TEXT("Pulse"), TEXT("E / LMB"), ERelayGlyphKind::Pulse, Gold), 10.f);
			Place(Group, FVector2D(1, 1), FVector2D(-30, -28));
		}

		/** Keep the marker center-anchored because runtime projection supplies its offset. */
		void Guidance() const
		{
			UBorder* Marker = Panel(TEXT("TargetPanel"), Deep, 19.f, FMargin(12.f, 6.f, 16.f, 6.f));
			UHorizontalBox* Row = Make<UHorizontalBox>(TEXT("TargetRow"));
			Marker->SetContent(Row);
			Across(Row, Symbol(TEXT("DirectionPointer"), ERelayGlyphKind::Pointer, 20.f, Gold));
			Across(Row, Label(TEXT("TargetDistance"), TEXT("12 m"), 14.f, Gold), 5.f);
			Place(Marker, FVector2D(.5, .5), FVector2D::ZeroVector);

			UBorder* Hint = Panel(TEXT("HintPanel"), Deep, 22.f, FMargin(22.f, 11.f));
			Hint->SetContent(Label(TEXT("HintLabel"), TEXT("Use Pulse near a beacon to light it."), 15.f, Paper));
			Place(Hint, FVector2D(.5, 1), FVector2D(0, -126), 1);
		}

		/** Leave the result card in the hierarchy for editing, hidden until a run has finished. */
		void Finish() const
		{
			UBorder* Result = Panel(TEXT("FinishPanel"), Color(10, 33, 44, 248), 24.f, FMargin(56.f, 35.f));
			UVerticalBox* Column = Make<UVerticalBox>(TEXT("FinishStack"));
			Result->SetContent(Column);
			Below(Column, Symbol(TEXT("FinishEmblem"), ERelayGlyphKind::Beacon, 42.f, Gold), 0.f, HAlign_Center);
			Below(Column, Label(TEXT("FinishBanner"), TEXT("SKYLOOM RELAY"), 12.f, Mint, 210), 12.f, HAlign_Center);
			Below(Column, Label(TEXT("FinishHeadline"), TEXT("Relay complete"), 30.f, Paper), 4.f, HAlign_Center);
			Below(Column, Label(TEXT("FinishTime"), TEXT("00:00.0"), 24.f, Gold, 50), 8.f, HAlign_Center);
			UHorizontalBox* Replay = Make<UHorizontalBox>(TEXT("ReplayHint"));
			Across(Replay, Keycap(TEXT("Replay"), TEXT("R")));
			Across(Replay, Label(TEXT("ReplayAction"), TEXT("Run again"), 14.f, Paper), 9.f);
			Below(Column, Replay, 24.f, HAlign_Center);

			Result->SetVisibility(ESlateVisibility::Collapsed);
			Place(Result, FVector2D(.5, .5), FVector2D::ZeroVector, 2);
		}
	};
}

/** Populate an empty widget tree and report whether it matches the native HUD bindings. */
bool RelayHUDDesigner::Populate(UWidgetBlueprint* Blueprint, FString& Error)
{
	Error.Reset();
	if (!Blueprint || !Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf(URelayHUDWidget::StaticClass()) || !Blueprint->WidgetTree)
	{
		Error = TEXT("Create the HUD using the native RelayHUDWidget parent and a Widget Blueprint factory.");
		return false;
	}

	// Never replace a user's authored hierarchy during a rebuild.
	UWidgetTree& Tree = *Blueprint->WidgetTree;
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(Tree.RootWidget);
	if (Tree.RootWidget && (!Canvas || Canvas->GetChildrenCount() > 0))
	{
		Error = TEXT("Use an empty Widget Blueprint or an empty Canvas Panel for the sample HUD.");
		return false;
	}

	Blueprint->Modify();
	Tree.Modify();
	if (!Canvas)
	{
		Canvas = Tree.ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RelayCanvas"));
		Tree.RootWidget = Canvas;
	}
	Canvas->bIsVariable = false;
	FLayout Layout(Tree, *Canvas);
	Layout.Build();

	// A blank blueprint may compile before population. Make all optional bindings mandatory at authoring time.
	for (TFieldIterator<FObjectProperty> It(URelayHUDWidget::StaticClass(), EFieldIterationFlags::None); It; ++It)
	{
		if (!It->HasMetaData(TEXT("BindWidgetOptional")))
		{
			continue;
		}
		UWidget* Widget = Tree.FindWidget(It->GetFName());
		if (!Widget || !Widget->IsA(It->PropertyClass))
		{
			Error = FString::Printf(TEXT("Missing or mismatched HUD widget: %s"), *It->GetName());
			return false;
		}
		Widget->bIsVariable = true;
	}

	// Register stable identities for Designer renames, including controls that are not Blueprint variables.
	Tree.ForEachWidget([Blueprint](UWidget* Widget)
	{
		if (!Blueprint->WidgetVariableNameToGuidMap.Contains(Widget->GetFName()))
		{
			Blueprint->OnVariableAdded(Widget->GetFName());
		}
	});
	Blueprint->bCanCallInitializedWithoutPlayerContext = true;
	return true;
}
