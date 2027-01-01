/** @file Exercise image size fields, position previews and captured resize gestures without desktop input. */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Editor/Media/MDHarborImagePlacement.h"
#include "ImageUtils.h"
#include "Input/HittestGrid.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Rendering/DrawElements.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestStorage.h"
#include "Types/PaintArgs.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/SMultiLineEditableText.h"

namespace MDHarborImagePlacementTestsPrivate
{
	using namespace MDHarborTestControls;

	/** Locate the actual numeric input without assuming a localized label. */
	static TSharedPtr<SEditableTextBox> WidthField(const TSharedRef<SWidget>& Form)
	{
		return FindControl<SEditableTextBox>(Form, TEXT("MDHarbor.Image.Width"), NAME_None);
	}

	/** Read the visible reference independently of locale-specific heading and button labels. */
	static bool ShowsReference(const TSharedRef<SWidget>& Form, const FString& Expected)
	{
		Form->SlatePrepass(1.f);
		const TSharedPtr<STextBlock> Value = FindControl<STextBlock>(Form, TEXT("MDHarbor.Image.ReferenceWidth"), TEXT("STextBlock"));
		return Value && Value->GetText().ToString().Equals(Expected, ESearchCase::CaseSensitive);
	}

	/** Reproduce text changes, Tab and Enter using the same editable control as the popup. */
	static bool Enter(const TSharedRef<SWidget>& Form, const FString& Value, ETextCommit::Type Why = ETextCommit::OnUserMovedFocus)
	{
		const TSharedPtr<SEditableTextBox> Box = WidthField(Form);
		if (!Box)
		{
			return false;
		}
		const TSharedPtr<SEditableText> Field = FindControl<SEditableText>(Box.ToSharedRef(), NAME_None, TEXT("SEditableText"));
		if (!Field)
		{
			return false;
		}
		const FText Text = FText::FromString(Value);
		Box->SetText(Text);
		static_cast<ISlateEditableTextWidget&>(*Field).OnTextCommitted(Text, Why);
		Form->SlatePrepass(1.f);
		return true;
	}

	/** Activate only an enabled Slate command. */
	static bool Click(const TSharedRef<SWidget>& Form, FName Name)
	{
		Form->SlatePrepass(1.f);
		const TSharedPtr<SButton> Button = FindButton(Form, Name);
		if (!Button || !Button->IsEnabled())
		{
			return false;
		}
		Button->SimulateClick();
		return true;
	}

	/** Open the lazy image settings panel just as a block menu user would. */
	static TSharedRef<SWidget> OpenImageSettings(TSharedRef<SWidget> Menu)
	{
		Menu->SlatePrepass(1.f);
		const TSharedPtr<SButton> Settings = FindCommand(Menu, NSLOCTEXT("MDHarborPlacement", "ImageLayout", "Image settings"));
		if (Settings && Settings->IsEnabled())
		{
			Settings->SimulateClick();
		}
		Menu->SlatePrepass(1.f);
		return Menu;
	}

	/** The active unit must be identifiable without comparing foreground colors. */
	static bool IsChecked(const TSharedRef<SWidget>& Form, FName Unit)
	{
		Form->SlatePrepass(1.f);
		const TSharedPtr<SButton> Button = FindButton(Form, Unit);
		if (!Button)
		{
			return false;
		}
		const TSharedPtr<SWidget> Mark = FindControl<SWidget>(Button.ToSharedRef(), TEXT("MDHarbor.Image.Checked"), NAME_None);
		return Mark && Mark->GetVisibility().IsVisible();
	}

	/** Forward a path change and its actual Slate commit reason to the shared image settings form. */
	static bool SetTarget(const TSharedRef<SWidget>& Form, const FString& Path, ETextCommit::Type Reason = ETextCommit::OnUserMovedFocus)
	{
		const TSharedPtr<SMultiLineEditableTextBox> Target = FindControl<SMultiLineEditableTextBox>(Form, TEXT("MDHarbor.Media.Target"), NAME_None);
		if (!Target)
		{
			return false;
		}
		const TSharedPtr<SMultiLineEditableText> Field = FindControl<SMultiLineEditableText>(Target.ToSharedRef(), NAME_None, TEXT("SMultiLineEditableText"));
		if (!Field)
		{
			return false;
		}
		const FText Value = FText::FromString(Path);
		Target->SetText(Value);
		static_cast<ISlateEditableTextWidget&>(*Field).OnTextCommitted(Value, Reason);
		return true;
	}

	/** Exercise the same multi-line description used by the block, toolbar and image menus. */
	static bool SetCaption(const TSharedRef<SWidget>& Form, const FString& Caption)
	{
		const TSharedPtr<SMultiLineEditableTextBox> Input = FindControl<SMultiLineEditableTextBox>(Form, TEXT("MDHarbor.Media.Caption"), NAME_None);
		if (!Input)
		{
			return false;
		}
		Input->SetText(FText::FromString(Caption));
		return true;
	}

	/** The two fixture files deliberately have the same name and different dimensions. */
	static bool WriteChart(const FString& Directory, int32 Width, int32 Height, FColor Color)
	{
		TArray<FColor> Pixels;
		Pixels.Init(Color, Width * Height);
		TArray64<uint8> Bytes;
		FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Bytes);
		return IFileManager::Get().MakeDirectory(*Directory, true) && !Bytes.IsEmpty()
			&& FFileHelper::SaveArrayToFile(Bytes, *(Directory / TEXT("chart.png")));
	}

	/** Construct a pointer event at a logical position within a scaled frame. */
	static FPointerEvent Pointer(const FGeometry& Geometry, FVector2D Point, FKey Key, bool bDown)
	{
		const FVector2D Screen = Geometry.LocalToAbsolute(Point);
		static const TSet<FKey> Pressed{EKeys::LeftMouseButton};
		static const TSet<FKey> Released;
		return FPointerEvent(0, Screen, Screen, bDown ? Pressed : Released, Key, 0.f, FModifierKeysState());
	}

	/** Give the real width guide a layout pass followed by a pass for its responsive image. */
	static void PaintHost(const TSharedRef<SBox>& Host, float Width)
	{
		const FVector2D Size(Width, 600.);
		const TSharedRef<SWindow> Surface = SNew(SWindow).ClientSize(Size);
		FHittestGrid& HitGrid = Surface->GetHittestGrid();
		HitGrid.SetHittestArea(FVector2D::ZeroVector, Size);
		const FGeometry Bounds = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			FSlateWindowElementList Elements(Surface);
			const FPaintArgs Args(nullptr, HitGrid, FVector2D::ZeroVector, FPlatformTime::Seconds(), 0.f);
			Host->SlatePrepass(1.f);
			Host->Paint(Args, Bounds, Bounds.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
		}
	}
}

/** The settings popup and image handles must agree on the displayed size and edit boundary. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImagePlacementTest, "MDHarbor.Slate.ImagePlacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Drive real widget events against a detached editor and inspect serialized Markdown and history. */
bool FMDHarborImagePlacementTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborImagePlacementTestsPrivate;
	using namespace MDHarborTestControls;
	using EMode = FMDHarborImageLayout::EMode;
	MDHarborTests::FStorage Images;
	FMDHarborDocument Document;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Source)
		{
			++Changes;
			Document.Edit(Source, 1., true);
		}));
	const auto Open = [&](const FString& Source)
	{
		Editor->SetMarkdownText(Source);
		Document.Open(Source);
		Changes = 0;
		Editor->SelectSingleBlock(0);
	};
	const FKeyEvent Escape = FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	const FString Fixed = TEXT("<img src=\"stamp.missing\" alt=\"Stamp\" width=\"320\" align=\"right\" />");
	const FString Scaled = TEXT("<img src=\"stamp.missing\" alt=\"Stamp\" width=\"75%\" />");
	const FString Full = TEXT("![layout](stamp.missing){width=fill}");
	const FName Apply = TEXT("MDHarbor.Image.Apply");
	const FName Cancel = TEXT("MDHarbor.Image.Cancel");
	const FName Fit = TEXT("MDHarbor.Image.Fill");
	const FName Original = TEXT("MDHarbor.Image.Original");
	const FName Center = TEXT("MDHarbor.Image.Center");
	int32 Offset = INDEX_NONE;

	// Invalid input, even when submitted, leaves the popup editable and the stored width unchanged.
	Open(Fixed);
	const TSharedRef<SWidget> Form = Editor->BuildImageSizes(0);
	const TSharedPtr<SEditableTextBox> Field = WidthField(Form);
	const TSharedPtr<STextBlock> Feedback = FindControl<STextBlock>(Form, TEXT("MDHarbor.Image.Feedback"), TEXT("STextBlock"));
	if (!TestTrue(TEXT("Fixed width appears in the common popup and the block menu"),
		Field && Field->GetText().ToString() == TEXT("320") && Feedback
		&& WidthField(Editor->BuildImageMenu(0)) && WidthField(OpenImageSettings(Editor->BuildBlockContextMenu(0)))))
	{
		return false;
	}
	TestTrue(TEXT("A missing image never reports the fallback bounds as its scale reference"), ShowsReference(Form, TEXT("")));
	const FText Initial = Feedback->GetText();
	for (const FString& Value : TArray<FString>{TEXT("0"), TEXT("16385px"), TEXT("-18"), TEXT("7.5px"), TEXT("9%"), TEXT("301%"), TEXT("640px%"), TEXT("9999999999")})
	{
		if (!TestTrue(TEXT("Malformed or out-of-range widths have an explanation and cannot be submitted"),
			Enter(Form, Value, ETextCommit::OnEnter) && !Feedback->GetText().IsEmpty() && !Feedback->GetText().EqualTo(Initial)
			&& !Click(Form, Apply) && !Changes && Editor->GetMarkdownText() == Fixed))
		{
			return false;
		}
	}
	const TSharedPtr<FMDHarborImageView> View = Editor->ImageFrames.FindRef(0).Pin();
	if (!TestTrue(TEXT("Full-width IME digits and alignment stage together without writing on Tab"),
		View && Enter(Form, TEXT("６４０ px")) && Click(Form, Center) && View->Preview.IsValid()
		&& View->Preview.Pin()->Layout == FMDHarborImageLayout{EMode::Pixels, 640}
		&& View->Preview.Pin()->Alignment == HAlign_Center && !Changes && Editor->GetMarkdownText() == Fixed))
	{
		return false;
	}
	Form->OnPreviewKeyDown(FGeometry(), Escape);
	Enter(Form, TEXT("720"), ETextCommit::OnEnter);
	TestTrue(TEXT("Escape restores both values and rejects a late Enter"),
		!View->Preview.IsValid() && !Changes && Editor->GetMarkdownText() == Fixed);

	const TSharedRef<SWidget> Confirm = Editor->BuildImageSizes(0);
	if (!TestTrue(TEXT("Apply combines a new size unit and alignment in a single edit"),
		Enter(Confirm, TEXT("８０％")) && Click(Confirm, Center) && Click(Confirm, Apply)
		&& Changes == 1 && Editor->Blocks[0].MediaAlignment == TEXT("center")
		&& Editor->ImageLayoutAt(0).Mode == EMode::Percent && Editor->ImageWidth(0) == 80
		&& Editor->GetMarkdownText().Contains(TEXT("width=\"80%\""))))
	{
		return false;
	}
	TestTrue(TEXT("Undo restores exact source text, previous alignment and width together"),
		Document.Undo(Offset) && Document.GetText() == Fixed && !Document.CanUndo());

	Open(Scaled);
	const TSharedRef<SWidget> Correct = Editor->BuildImageSizes(0);
	const TSharedPtr<SEditableTextBox> CorrectField = WidthField(Correct);
	TestTrue(TEXT("A number entered before choosing px survives the previous percentage range error"),
		CorrectField && Enter(Correct, TEXT("480")) && !Click(Correct, Apply)
		&& Click(Correct, TEXT("MDHarbor.Image.Pixels")) && CorrectField->GetText().ToString() == TEXT("480")
		&& Click(Correct, Cancel) && Editor->ImageWidth(0) == 75 && !Changes);
	const TSharedRef<SWidget> Percent = Editor->BuildImageSizes(0);
	const TSharedPtr<SEditableTextBox> Scale = WidthField(Percent);
	if (!TestTrue(TEXT("Scale opens at its actual value and Enter accepts an explicit pixel unit"),
		Scale && Scale->GetText().ToString() == TEXT("75") && Enter(Percent, TEXT("16384px"), ETextCommit::OnEnter)
		&& Changes == 1 && Editor->ImageLayoutAt(0) == FMDHarborImageLayout{EMode::Pixels, 16384}))
	{
		return false;
	}
	Open(Full);
	const TSharedRef<SWidget> Modes = Editor->BuildImageSizes(0);
	if (!TestTrue(TEXT("Fit width has no fake pixel or percentage value"),
		Editor->ImageLayoutAt(0).Mode == EMode::Fill && WidthField(Modes) && WidthField(Modes)->GetText().IsEmpty()))
	{
		return false;
	}
	TestTrue(TEXT("Original size and alignment cancel together"), Click(Modes, Original)
		&& Click(Modes, Center) && Click(Modes, Cancel) && !Changes && Editor->GetMarkdownText() == Full);
	const TSharedRef<SWidget> Keep = Editor->BuildImageSizes(0);
	TestTrue(TEXT("Choosing fit twice is idempotent, including a drag beyond the current view"),
		Click(Keep, Fit) && Click(Keep, Fit) && Click(Keep, Apply) && !Changes);
	Editor->ResizeImage(0, {640., 480.}, {25., 0.}, true, 200.);
	TestTrue(TEXT("Pushing a fitted image against its visible limit preserves responsive sizing"),
		!Changes && Editor->ImageLayoutAt(0).Mode == EMode::Fill);
	const TSharedRef<SWidget> Stale = Editor->BuildImageSizes(0);
	const TSharedRef<SWidget> OldContext = OpenImageSettings(Editor->BuildBlockContextMenu(0));
	const TSharedPtr<SMultiLineEditableTextBox> Target = FindControl<SMultiLineEditableTextBox>(OldContext, TEXT("MDHarbor.Media.Target"), NAME_None);
	const TSharedPtr<SMultiLineEditableTextBox> Caption = FindControl<SMultiLineEditableTextBox>(OldContext, TEXT("MDHarbor.Media.Caption"), NAME_None);
	if (!TestTrue(TEXT("Old context has source controls and a draft"), Target && Caption && Click(Stale, Original)))
	{
		return false;
	}
	Open(Fixed);
	Target->SetText(INVTEXT("wrong.missing"));
	Caption->SetText(INVTEXT("Wrong caption"));
	Enter(Stale, TEXT("99"), ETextCommit::OnEnter);
	TestTrue(TEXT("No popup callback can write into a replacement document"),
		!Click(Stale, Apply) && !Changes && Editor->GetMarkdownText() == Fixed);

	// A frame can receive a late release after Escape, capture loss or another document taking its place.
	const TSharedPtr<SWidget> Frame = FindControl<SWidget>(Editor, TEXT("MDHarbor.Image.Frame"), NAME_None);
	if (!TestTrue(TEXT("The real image surface exposes its resize frame"), Frame.IsValid()))
	{
		return false;
	}
	const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(344., 96.), FSlateLayoutTransform(2.f));
	const FPointerEvent Press = Pointer(Geometry, {3., 35.}, EKeys::LeftMouseButton, true);
	const FPointerEvent Move = Pointer(Geometry, {43., 35.}, EKeys::Invalid, true);
	const FPointerEvent Release = Pointer(Geometry, {43., 35.}, EKeys::LeftMouseButton, false);
	const auto Drag = [&]()
	{
		return Frame->OnMouseButtonDown(Geometry, Press).IsEventHandled() && Frame->OnMouseMove(Geometry, Move).IsEventHandled()
			&& Editor->ResizingImage == 0 && Editor->ImageLayoutAt(0) == FMDHarborImageLayout{EMode::Pixels, 280};
	};
	Editor->ClearBlockSelection();
	Frame->OnMouseButtonDown(Geometry, Pointer(Geometry, {110., 35.}, EKeys::RightMouseButton, false));
	if (!TestTrue(TEXT("The image itself selects the right-clicked block and offers settings"),
		Editor->SelectedImageIndex() == 0 && WidthField(Editor->BuildImageMenu(0))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Right alignment mirrors the handle and accounts for DPI without creating a draft"),
		Drag() && !Changes && Editor->GetMarkdownText() == Fixed))
	{
		return false;
	}
	const FKeyEvent Backspace = FKeyEvent(EKeys::BackSpace, FModifierKeysState(), 0, false, 0, 0);
	TestTrue(TEXT("A drag cannot delete the selected image"), Editor->OnPreviewKeyDown(Geometry, Backspace).IsEventHandled()
		&& !Changes && Editor->Blocks.Num() == 1);
	Editor->OnPreviewKeyDown(Geometry, Escape);
	Frame->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
	Frame->OnMouseButtonUp(Geometry, Release);
	TestTrue(TEXT("Escape followed by a delayed release never saves"), Editor->ResizingImage == INDEX_NONE
		&& !Changes && Editor->GetMarkdownText() == Fixed && Editor->ImageLayoutAt(0).Pixels == 320);
	if (!TestTrue(TEXT("A cancelled handle can capture again"), Drag()))
	{
		return false;
	}
	Frame->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
	Frame->OnMouseButtonUp(Geometry, Release);
	TestTrue(TEXT("Independent capture loss also restores the original"), !Changes && Editor->ImageLayoutAt(0).Pixels == 320);
	if (!TestTrue(TEXT("A successful release alone saves the new width"),
		Drag() && Frame->OnMouseButtonUp(Geometry, Release).IsEventHandled() && Changes == 1
		&& Editor->GetMarkdownText().Contains(TEXT("width=\"280\""))))
	{
		return false;
	}
	Frame->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
	TestTrue(TEXT("A whole resize is undone in one step"), Document.Undo(Offset) && Document.GetText() == Fixed && !Document.CanUndo());

	Open(Scaled);
	Frame->OnMouseButtonDown(Geometry, Press);
	Frame->OnMouseButtonUp(Geometry, Release);
	TestTrue(TEXT("A detached stale handle cannot start a resize"), !Changes && Editor->ResizingImage == INDEX_NONE);
	Editor->SetMarkdownText(Scaled, true);
	TestFalse(TEXT("Read-only images have no editing hit targets"),
		FindControl<SWidget>(Editor, TEXT("MDHarbor.Image.Frame"), NAME_None).IsValid());

	// Use a real, temporary 2:1 raster to distinguish intrinsic pixels, preview scale and available width.
	TArray<FColor> Pixels;
	Pixels.Init(FColor::Green, 600 * 300);
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(600, 300, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	if (!TestTrue(TEXT("Generate only the local sizing fixture"), !Png.IsEmpty()
		&& FFileHelper::SaveArrayToFile(Png, *(Images.Root / TEXT("measure.png")))))
	{
		return false;
	}
	Editor->SetImageBaseDir(Images.Root / TEXT("Sheets"));
	Open(TEXT("![measure](../measure.png){width=fill}"));
	const TSharedPtr<FMDHarborImageView> Raster = Editor->ImageFrames.FindRef(0).Pin();
	if (!TestTrue(TEXT("A real raster supplies original and standard preview sizes"),
		Raster && Raster->bRaster && Raster->Host.IsValid() && Raster->Source.Equals({600., 300.})
		&& Raster->ScaleReference().Equals({420., 210.})))
	{
		return false;
	}
	const TSharedRef<SBox> Host = Raster->Host.Pin().ToSharedRef();
	PaintHost(Host, 333.f);
	const TSharedPtr<SWidget> Picture = FindControl<SWidget>(Host, TEXT("MDHarbor.Image.Raster"), NAME_None);
	const TSharedRef<SWidget> RasterForm = Editor->BuildImageSizes(0);
	const TSharedPtr<SEditableTextBox> RasterWidth = WidthField(RasterForm);
	TestTrue(TEXT("The scale reference remains 420 px even when the body only has 320 px"), ShowsReference(RasterForm, TEXT("100% = 420 px")));
	if (!TestTrue(TEXT("The narrow body shows a 320 by 160 area and seeds px from the actual render"),
		RasterWidth && Picture && FVector2D(Picture->GetCachedGeometry().GetLocalSize()).Equals({320., 160.}, .5)
		&& Raster->Size(FMDHarborImagePlacement::Read(Editor->Blocks[0])).Equals({320., 160.})
		&& Click(RasterForm, TEXT("MDHarbor.Image.Pixels")) && RasterWidth->GetText().ToString() == TEXT("320")))
	{
		return false;
	}
	TestTrue(TEXT("A unit change uses the standard preview width instead of the body or the original"),
		Click(RasterForm, TEXT("MDHarbor.Image.Percent")) && RasterWidth->GetText().ToString() == TEXT("76"));
	const FName PixelsTag = TEXT("MDHarbor.Image.Pixels");
	const FName PercentTag = TEXT("MDHarbor.Image.Percent");
	const TSharedPtr<STextBlock> Conversion = FindControl<STextBlock>(RasterForm, TEXT("MDHarbor.Image.Conversion"), TEXT("STextBlock"));
	TestTrue(TEXT("The checked unit and equivalent pixel width stay visible after rounding to a percentage"),
		IsChecked(RasterForm, PercentTag) && !IsChecked(RasterForm, PixelsTag) && Conversion
		&& Conversion->GetText().ToString().Contains(TEXT("320 px")) && Conversion->GetText().ToString().Contains(TEXT("≈")));
	TestTrue(TEXT("Undoing a rounded unit conversion restores the exact width, including user-entered values"),
		Click(RasterForm, PixelsTag) && IsChecked(RasterForm, PixelsTag) && !IsChecked(RasterForm, PercentTag)
		&& RasterWidth->GetText().ToString() == TEXT("320") && Enter(RasterForm, TEXT("190px"))
		&& Click(RasterForm, PercentTag) && RasterWidth->GetText().ToString() == TEXT("45")
		&& Click(RasterForm, PixelsTag) && RasterWidth->GetText().ToString() == TEXT("190"));
	TestTrue(TEXT("Conversion outside the scale range keeps the requested width instead of silently resizing"),
		Enter(RasterForm, TEXT("1680px")) && Click(RasterForm, PercentTag) && IsChecked(RasterForm, PixelsTag)
		&& RasterWidth->GetText().ToString() == TEXT("1680px") && !Changes);
	if (!TestTrue(TEXT("Preview the original dimensions at the center without publishing"),
		Click(RasterForm, Original) && Click(RasterForm, Center) && Raster->Preview.IsValid()
		&& Raster->Size(*Raster->Preview.Pin()).Equals({320., 160.}) && !Changes))
	{
		return false;
	}
	TestTrue(TEXT("Original size reports the raster dimensions alongside the smaller displayed size"),
		Conversion && Conversion->GetText().ToString() == TEXT("600 × 300 px"));
	PaintHost(Host, 900.f);
	TestTrue(TEXT("Changing the viewport leaves the scale reference intact"), ShowsReference(RasterForm, TEXT("100% = 420 px")));
	const TSharedPtr<SWidget> RasterFrame = FindControl<SWidget>(Host, TEXT("MDHarbor.Image.Frame"), NAME_None);
	if (!TestTrue(TEXT("The wider body restores the intrinsic size and physically centers the frame"),
		RasterFrame && Raster->Preview.IsValid() && Raster->Size(*Raster->Preview.Pin()).Equals({600., 300.})
		&& FVector2D(Picture->GetCachedGeometry().GetLocalSize()).Equals({600., 300.}, .5)
		&& FMath::IsNearlyEqual(double(RasterFrame->GetCachedGeometry().GetLocalSize().X), 612., .5)
		&& FMath::IsNearlyEqual(double(RasterFrame->GetCachedGeometry().LocalToAbsolute(FVector2D::ZeroVector).X), 144., .5)))
	{
		return false;
	}
	TestTrue(TEXT("Cancel leaves the width responsive and the generated image unmodified"),
		Click(RasterForm, Cancel) && !Raster->Preview.IsValid() && !Changes
		&& Editor->ImageLayoutAt(0).Mode == EMode::Fill && Raster->Size(FMDHarborImagePlacement::Read(Editor->Blocks[0])).Equals({887., 443.5}));
	if (!TestTrue(TEXT("Generate a height-limited portrait"), WriteChart(Images.Root / TEXT("Portrait"), 127, 520, FColor::Blue)))
	{
		return false;
	}
	Open(TEXT("![portrait](../Portrait/chart.png)"));
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(2);
	TestTrue(TEXT("The reference shows a fractional width when the preview height sets the scale"),
		ShowsReference(Editor->BuildImageSizes(0), FText::Format(INVTEXT("100% ≈ {0} px"), FText::AsNumber(63.5, &Options)).ToString()));
	return true;
}

/** Source changes must be atomic with image layout across all popup entry points. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImageSettingsTest, "MDHarbor.Slate.ImageSettings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise two actual PNGs with the same name, plus a retained popup and a multi-selection. */
bool FMDHarborImageSettingsTest::RunTest(const FString&)
{
	using namespace MDHarborImagePlacementTestsPrivate;
	using namespace MDHarborTestControls;
	MDHarborTests::FStorage Images;
	if (!TestTrue(TEXT("Generate two local charts with the same file name"),
		WriteChart(Images.Root / TEXT("North"), 128, 64, FColor::Green)
		&& WriteChart(Images.Root / TEXT("South"), 72, 96, FColor::Blue)))
	{
		return false;
	}
	const FString North = TEXT("../North/chart.png");
	const FString South = TEXT("../South/chart.png");
	const FString Source = TEXT("<img src=\"../North/chart.png\" alt=\"Alpha\" width=\"75%\" />\n\nNext paragraph");
	const FName Apply = TEXT("MDHarbor.Image.Apply");
	const FName Cancel = TEXT("MDHarbor.Image.Cancel");
	const FName Center = TEXT("MDHarbor.Image.Center");
	const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	int32 Offset = INDEX_NONE;
	int32 Changes = 0;
	FMDHarborDocument Document;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Text)
		{
			++Changes;
			Document.Edit(Text, 1., true);
		}));
	Editor->SetImageBaseDir(Images.Root / TEXT("Sheets"));
	const auto Open = [&]()
	{
		Editor->SetMarkdownText(Source);
		Editor->SelectSingleBlock(0);
		Document.Open(Source);
		Changes = 0;
	};
	const auto HasImage = [&](const FString& Target, FVector2D Dimensions)
	{
		const TSharedPtr<FMDHarborImageView> View = Editor->ImageFrames.FindRef(0).Pin();
		return View && View->bRaster && View->Source.Equals(Dimensions)
			&& Editor->Blocks[0].LinkTarget.Equals(Target, ESearchCase::CaseSensitive);
	};
	Open();
	const TSharedPtr<FMDHarborImageView> Original = Editor->ImageFrames.FindRef(0).Pin();
	if (!TestTrue(TEXT("North initially appears at the requested scale"),
		HasImage(North, {128., 64.}) && Editor->ImageWidth(0) == 75 && Editor->Blocks.Num() == 2))
	{
		return false;
	}

	// The block menu used to publish the first two fields before its own Apply button.
	const TSharedRef<SWidget> Context = OpenImageSettings(Editor->BuildBlockContextMenu(0));
	TestTrue(TEXT("Changing the path hides the previous image's measurements until it is restored"),
		ShowsReference(Context, TEXT("100% = 128 px")) && SetTarget(Context, South) && ShowsReference(Context, TEXT(""))
		&& SetTarget(Context, North) && ShowsReference(Context, TEXT("100% = 128 px")));
	if (!TestTrue(TEXT("Tab, caption input and alignment stage without changing the file or the selected block"),
		SetTarget(Context, South) && SetCaption(Context, TEXT("Bravo")) && Enter(Context, TEXT("125%"))
		&& Click(Context, Center) && Original->Preview.IsValid() && HasImage(North, {128., 64.})
		&& Editor->SelectedImageIndex() == 0 && Editor->GetMarkdownText() == Source && Changes == 0))
	{
		return false;
	}
	const FMDHarborImagePlacement Preview = Editor->DisplayedImagePlacement(0);
	TestTrue(TEXT("Toolbar and handles reflect a staged scale and alignment while storage keeps the old values"),
		Preview.Percent == 125 && Preview.Alignment == HAlign_Center && Editor->ImageWidth(0) == 75
		&& Preview == *Original->Preview.Pin());
	TestTrue(TEXT("Cancel rolls back every field and a late path commit is harmless"),
		Click(Context, Cancel) && SetTarget(Context, South, ETextCommit::OnEnter) && !Original->Preview.IsValid()
		&& Editor->DisplayedImagePlacement(0) == FMDHarborImagePlacement::Read(Editor->Blocks[0])
		&& !Document.CanUndo() && HasImage(North, {128., 64.}) && Editor->GetMarkdownText() == Source && !Changes);
	const TSharedRef<SWidget> EscapeForm = Editor->BuildImageSizes(0);
	TestTrue(TEXT("Escape cancels text and placement even with a focused field"),
		SetCaption(EscapeForm, TEXT("Discard")) && SetTarget(EscapeForm, South) && Click(EscapeForm, Center)
		&& EscapeForm->OnPreviewKeyDown(FGeometry(), Escape).IsEventHandled() && !Click(EscapeForm, Apply)
		&& !Original->Preview.IsValid() && Editor->GetMarkdownText() == Source && !Changes);
	{
		// Detached outside-click simulation releases the entire popup without clicking either button.
		const TSharedRef<SWidget> Dismissed = Editor->BuildImageMenu(0);
		if (!TestTrue(TEXT("The image menu offers the same complete draft"),
			SetTarget(Dismissed, South) && SetCaption(Dismissed, TEXT("Discard")) && Click(Dismissed, Center)
			&& Original->Preview.IsValid()))
		{
			return false;
		}
	}
	TestTrue(TEXT("Dropping an unconfirmed menu restores its frame"), !Original->Preview.IsValid()
		&& !Changes && !Document.CanUndo() && HasImage(North, {128., 64.}));

	const TSharedRef<SWidget> ChangePath = OpenImageSettings(Editor->BuildBlockContextMenu(0));
	if (!TestTrue(TEXT("Changing only the directory replaces the real raster at an unchanged width"),
		SetTarget(ChangePath, South) && Click(ChangePath, Apply) && HasImage(South, {72., 96.})
		&& Editor->Blocks[0].Text == TEXT("Alpha") && Editor->ImageWidth(0) == 75
		&& Editor->GetMarkdownText().Contains(South) && Editor->SelectedImageIndex() == 0 && Changes == 1))
	{
		return false;
	}
	TestTrue(TEXT("A second Apply or late Enter never creates a second edit"),
		!Click(ChangePath, Apply) && SetTarget(ChangePath, North, ETextCommit::OnEnter)
		&& HasImage(South, {72., 96.}) && Changes == 1);
	const uint32 SameGeneration = Editor->WidgetGeneration;
	const TSharedRef<SWidget> Unchanged = Editor->BuildImageMenu(0);
	TestTrue(TEXT("The new chart has its own scale reference despite its identical filename"), ShowsReference(Unchanged, TEXT("100% = 72 px")));
	TestTrue(TEXT("An identical path and layout neither reload the frame nor dirty history"),
		SetTarget(Unchanged, South) && Click(Unchanged, Apply) && Changes == 1 && Editor->WidgetGeneration == SameGeneration);
	if (!TestTrue(TEXT("Undo restores the exact original chart in one step"),
		Document.Undo(Offset) && !Document.CanUndo() && Document.GetText() == Source))
	{
		return false;
	}
	Editor->SetMarkdownText(Document.GetText());
	TestTrue(TEXT("Reopening the undone source renders North"), HasImage(North, {128., 64.}));

	Open();
	const TSharedRef<SWidget> Combined = Editor->BuildImageMenu(0);
	if (!TestTrue(TEXT("Enter in the path field applies the caption, width, position and replacement together"),
		SetCaption(Combined, TEXT("Bravo")) && Enter(Combined, TEXT("240px")) && Click(Combined, Center)
		&& SetTarget(Combined, South, ETextCommit::OnEnter) && HasImage(South, {72., 96.})
		&& Editor->Blocks[0].Text == TEXT("Bravo") && Editor->Blocks[0].MediaAlignment == TEXT("center")
		&& Editor->ImageLayoutAt(0) == FMDHarborImageLayout{FMDHarborImageLayout::EMode::Pixels, 240}
		&& Changes == 1 && Document.Undo(Offset) && !Document.CanUndo() && Document.GetText() == Source))
	{
		return false;
	}

	Open();
	const TSharedRef<SWidget> OldCaption = Editor->BuildImageMenu(0);
	const TSharedRef<SWidget> CaptionOnly = OpenImageSettings(Editor->BuildBlockContextMenu(0));
	const uint32 CaptionGeneration = Editor->WidgetGeneration;
	if (!TestTrue(TEXT("A caption-only edit keeps the same frame and invalidates another form's snapshot"),
		SetTarget(OldCaption, South) && SetCaption(CaptionOnly, TEXT("ALPHA")) && Click(CaptionOnly, Apply)
		&& Editor->Blocks[0].Text.Equals(TEXT("ALPHA"), ESearchCase::CaseSensitive)
		&& Editor->WidgetGeneration == CaptionGeneration && !Click(OldCaption, Apply)
		&& HasImage(North, {128., 64.}) && Changes == 1))
	{
		return false;
	}

	Open();
	// Use Slate's own insertion path without touching the user's clipboard or global modifier state.
	const TSharedRef<SWidget> Multiline = Editor->BuildImageSizes(0);
	const TSharedPtr<SMultiLineEditableTextBox> TargetBox = FindControl<SMultiLineEditableTextBox>(Multiline, TEXT("MDHarbor.Media.Target"), NAME_None);
	const TSharedPtr<SMultiLineEditableTextBox> CaptionBox = FindControl<SMultiLineEditableTextBox>(Multiline, TEXT("MDHarbor.Media.Caption"), NAME_None);
	if (!TestTrue(TEXT("Both image fields preserve pasted line breaks for validation"), TargetBox && CaptionBox))
	{
		return false;
	}
	const TSharedPtr<SMultiLineEditableText> PathInput = FindControl<SMultiLineEditableText>(TargetBox.ToSharedRef(), NAME_None, TEXT("SMultiLineEditableText"));
	const TSharedPtr<SMultiLineEditableText> CaptionInput = FindControl<SMultiLineEditableText>(CaptionBox.ToSharedRef(), NAME_None, TEXT("SMultiLineEditableText"));
	if (!TestTrue(TEXT("Drive native image text controls"), PathInput && CaptionInput))
	{
		return false;
	}
	PathInput->SelectAllText();
	PathInput->InsertTextAtCursor(North + TEXT("\r\n") + South);
	if (!TestTrue(TEXT("A multiline path cannot be joined silently or published through the Apply button"),
		!Click(Multiline, Apply) && HasImage(North, {128., 64.}) && !Changes))
	{
		return false;
	}
	if (!TestTrue(TEXT("A pasted newline also blocks Enter, then a corrected path can be used"),
		SetTarget(Multiline, North + TEXT("\n") + South, ETextCommit::OnEnter) && !Click(Multiline, Apply)
		&& !Changes && SetTarget(Multiline, North)))
	{
		return false;
	}

	// The native widget reads physical Shift globally. Exercise the popup's routing and insert the same newline locally.
	const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
	const FKeyEvent NewLine(EKeys::Enter, Shift, 0, false, 0, 0);
	CaptionInput->SelectAllText();
	CaptionInput->InsertTextAtCursor(FString(TEXT("第一行")));
	TestFalse(TEXT("Shift+Enter is not treated as a form submission"), Multiline->OnKeyDown(FGeometry(), NewLine).IsEventHandled());
	CaptionInput->InsertTextAtCursor(FString(TEXT("\n")));
	CaptionInput->InsertTextAtCursor(FString(TEXT("第二行\r\n\"Third\" & &#10;")));
	if (!TestTrue(TEXT("A multiline caption is one edit and the path still belongs to the same image"),
		!Changes && Click(Multiline, Apply) && Changes == 1 && HasImage(North, {128., 64.})
		&& Editor->GetMarkdownText().Contains(TEXT("alt=\"第一行&#10;第二行&#10;&quot;Third&quot; &amp; &amp;#10;\""))))
	{
		return false;
	}
	const FString Edited = Editor->GetMarkdownText();
	Editor->SetMarkdownText(Edited);
	if (!TestTrue(TEXT("The reloaded image and following paragraph survive caption edits"),
		Editor->Blocks.Num() == 2 && Editor->Blocks[0].Type == EMDHarborMarkdownBlockType::Image
		&& Editor->Blocks[0].Text == TEXT("第一行\n第二行\n\"Third\" & &#10;")
		&& Editor->Blocks[1].Text == TEXT("Next paragraph") && HasImage(North, {128., 64.})
		&& Document.Undo(Offset) && Document.GetText() == Source && !Document.CanUndo()))
	{
		return false;
	}

	Open();
	const TSharedRef<SWidget> OldTarget = Editor->BuildImageSizes(0);
	if (!SetCaption(OldTarget, TEXT("Stale")))
	{
		return false;
	}
	// Simulate an external update of only the block target, with the same selection and generation.
	Editor->Blocks[0].LinkTarget = South;
	TestTrue(TEXT("The original full path is checked on publication"),
		!Click(OldTarget, Apply) && Editor->Blocks[0].Text == TEXT("Alpha") && !Changes);

	Open();
	const TSharedRef<SWidget> OldSelection = Editor->BuildImageMenu(0);
	TestTrue(TEXT("An empty path cannot remove the image by accident"),
		SetTarget(OldSelection, TEXT("  ")) && !Click(OldSelection, Apply) && SetTarget(OldSelection, South));
	Editor->SelectBlockRange(1);
	const TSharedPtr<SWidget> Frame = FindControl<SWidget>(Editor, TEXT("MDHarbor.Image.Frame"), NAME_None);
	const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(150., 90.), FSlateLayoutTransform());
	int32 First = INDEX_NONE;
	int32 Last = INDEX_NONE;
	TestTrue(TEXT("Right-click preserves a range containing the image and disables older single-image settings"),
		Frame && Frame->OnMouseButtonDown(Geometry, Pointer(Geometry, {40., 20.}, EKeys::RightMouseButton, false)).IsEventHandled()
		&& Editor->GetSelectedBlockRange(First, Last) && First == 0 && Last == 1
		&& !WidthField(OpenImageSettings(Editor->BuildBlockContextMenu(0))) && !Click(OldSelection, Apply)
		&& !Changes && !Document.CanUndo() && Editor->GetMarkdownText() == Source);
	return true;
}

#endif
