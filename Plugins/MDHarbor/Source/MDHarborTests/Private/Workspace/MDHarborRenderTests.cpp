/** @file Opt-in offscreen UI smoke test using a private, synthetic library and real Slate windows. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Theme/MDHarborTheme.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborRenderTests
{
	using MDHarborTestControls::FindButton;
	using MDHarborTestControls::FindControl;
}

/** Interactive use of an editor process must never trigger window creation or captures. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborRenderTest, "MDHarbor.Slate.OffscreenWorkspace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Check keyboard focus, view isolation and the same settings actions used in a normal editor session. */
bool FMDHarborRenderTest::RunTest(const FString&)
{
	using namespace MDHarborRenderTests;
	namespace Theme = MDHarborTheme;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		AddInfo(TEXT("Use -RenderOffscreen -MDHarborTestRendering to enable the optional window test."));
		return true;
	}
	FString Folder;
	if (!BeginCapture(Folder, TEXT("fixture set")))
	{
		return false;
	}

	const MDHarborStyle::FPalette Original = MDHarborStyle::Palette();
	ON_SCOPE_EXIT { Theme::Apply(Original, false); };
	Theme::Apply(Theme::Preset(Theme::EPreset::Midnight), false);
	MDHarborSessionTests::FStorage Library;
	const TSharedRef<SMDHarborWindow> Hub = SNew(SMDHarborWindow, Library.Service).WatchFiles(false);
	const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(1420.f, 900.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(64.f, 42.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[Hub];
	Slate.AddWindow(Host);
	ON_SCOPE_EXIT
	{
		Hub->CloseQuickPreviews();
		Host->SetContent(SNullWidget::NullWidget);
		Slate.DestroyWindowImmediately(Host);
	};
	if (!TestTrue(TEXT("Show the first actions before a document exists"), Draw(Host, Folder, TEXT("Welcome"))))
	{
		return false;
	}
	for (const TCHAR* Name : {TEXT("Create"), TEXT("Import"), TEXT("Guide"), TEXT("Search")})
	{
		const TSharedPtr<SButton> Button = FindButton(Hub, FName(*(FString(TEXT("MDHarbor.Start.")) + Name)));
		const bool bSearch = FCString::Strcmp(Name, TEXT("Search")) == 0;
		if (!TestTrue(FString::Printf(TEXT("Initial availability of %s"), Name),
			Button && Button->GetVisibility().IsVisible() != bSearch))
		{
			return false;
		}
	}

	FMDHarborSpec Page;
	FMDHarborSheet Detail;
	const bool bJapanese = FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("ja");
	if (!Library.Service->CreateSpec({}, bJapanese ? TEXT("出荷ステーション") : TEXT("Delivery station"), Page) || Page.Sheets.IsEmpty()
		|| !Library.Service->AddSheet(Page.Id, bJapanese ? TEXT("レシピ") : TEXT("Recipes"), Detail))
	{
		return false;
	}
	const FString Prefix = bJapanese ? TEXT("出荷前に") : TEXT("Before delivery, see ");
	const FString Text = bJapanese
		? TEXT("# 出荷ステーション\n\n出荷前に必要な素材と数量を確認します。\n\n")
		TEXT("| 素材 | 必要数 | 状態 |\n| :--- | ---: | :---: |\n| 木材 | 12 | 準備完了 |\n| 石材 | 6 | 入荷待ち |\n\n")
		TEXT("[受け入れ条件](https://example.invalid/review \"保管庫の容量と投入順を確認する\") <!-- mdharbor:card -->\n\n")
		TEXT("1. 注文を選ぶ\n   1. 素材を照合する\n   2. 数量を確定する\n2. ステーションへ送る\n\n")
		TEXT("[出荷位置](ueasset:/Script/Engine.Actor#function/K2_SetActorLocation/parameter/NewLocation)")
		// Insert the link between the two existing spaces. Adjacent Japanese text needs no separators.
		: TEXT("# Delivery station\n\nBefore delivery, see  the list of materials below.\n\n")
		TEXT("| Item | Units | Status |\n| :--- | ---: | :---: |\n| Wood | 12 | Ready |\n| Stone | 6 | Waiting |\n\n")
		TEXT("[Review notes](https://example.invalid/review \"Check input capacity\") <!-- mdharbor:card -->\n\n")
		TEXT("1. Choose an order\n   1. Inspect ingredients\n   2. Confirm amount\n2. Send to station\n\n")
		TEXT("[Actor.K2_SetActorLocation().NewLocation](ueasset:/Script/Engine.Actor#function/K2_SetActorLocation/parameter/NewLocation)");
	if (!Library.Service->SaveSheetText(Page.Id, Page.Sheets[0], Text))
	{
		return false;
	}
	Hub->RefreshSpecList();
	// Slate evaluates the visibility binding during its next layout pass.
	if (!TestEqual(TEXT("The new document appears in the library index"), Hub->AllSpecRows.Num(), 1))
	{
		return false;
	}
	if (!TestTrue(TEXT("Render the populated home page"), Draw(Host, Folder, TEXT("Library"))))
	{
		return false;
	}
	const TSharedPtr<SButton> Search = FindButton(Hub, TEXT("MDHarbor.Start.Search"));
	if (!TestTrue(TEXT("The first import enables search without recreating the home page"), Search && Search->GetVisibility().IsVisible()))
	{
		return false;
	}
	Hub->SelectSpecById(Page.Id);
	Hub->EnterEditMode();
	if (!TestTrue(TEXT("A real editor opens the scratch sheet"), Hub->bIsEditing && Hub->SheetEditor
		&& Hub->SheetEditor->GetMarkdownText().Contains(Prefix)))
	{
		return false;
	}
	TestTrue(TEXT("Render dark theme"), Draw(Host, Folder, TEXT("Edit")));
	const TSharedPtr<SMDHarborMarkdownEditor> Blocks = Hub->SheetEditor->Blocks;
	if (!Blocks->SelectProse({1, INDEX_NONE, Prefix.Len()}, {1, INDEX_NONE, Prefix.Len()}))
	{
		return false;
	}
	TestTrue(TEXT("Paste in focused prose creates a normal inline link"), Blocks->PasteWebAddress(TEXT("https://example.invalid/item"))
		&& Hub->SheetEditor->GetMarkdownText().Contains(TEXT("[https://example.invalid/item](https://example.invalid/item)")));
	// Use real editable text rather than a manufactured link callback to test selection preservation.
	if (!Blocks->SelectProse({1, INDEX_NONE, Prefix.Len()}, {1, INDEX_NONE, Prefix.Len() + FString(TEXT("https://example.invalid/item")).Len()}))
	{
		return false;
	}
	SMDHarborMarkdownEditor::FLinkSelection Link;
	if (!Blocks->ReadLinkSelection(Link) || !Blocks->WriteLinkSelection(Link, bJapanese ? TEXT("注文票で") : TEXT("order details and"), Link.Url))
	{
		return false;
	}
	const FString Draft = Hub->SheetEditor->GetMarkdownText();
	TestTrue(TEXT("Editing the link preserves the surrounding whitespace for this language"), Draft.Contains(bJapanese
		? TEXT("出荷前に[注文票で](https://example.invalid/item)必要な")
		: TEXT("see [order details and](https://example.invalid/item) the list")));
	TestTrue(TEXT("Track the caret in the second paragraph independently of the viewport"),
		Hub->SheetEditor->GetRestyleOffset() > Text.Find(Prefix));
	Hub->OpenQuickPreview();
	Hub->OpenQuickPreview();
	if (!TestEqual(TEXT("Open two independent windows"), Hub->QuickPreviews.Num(), 2))
	{
		return false;
	}
	const TSharedPtr<SMDHarborQuickPreview> Reader = Hub->QuickPreviews[0].Pin();
	const TSharedPtr<SMDHarborQuickPreview> Other = Hub->QuickPreviews[1].Pin();
	if (!Reader || !Other || Reader == Other)
	{
		return false;
	}
	const TSharedPtr<SWindow> Window = Slate.FindWidgetWindow(Reader.ToSharedRef());
	const TSharedPtr<SWindow> Second = Slate.FindWidgetWindow(Other.ToSharedRef());
	if (!TestTrue(TEXT("Separate OS windows"), Window && Second && Window != Second && Window != Host))
	{
		return false;
	}
	TestTrue(TEXT("Render a preview of the unsaved draft"), Draw(Window.ToSharedRef(), Folder, TEXT("Preview")));
	TestTrue(TEXT("Each reader owns a snapshot"), Reader->Reader->GetMarkdownText() == Draft && Other->Reader->GetMarkdownText() == Draft);
	const FVector2f SecondPosition = Second->GetPositionInScreen();
	TestFalse(TEXT("A second title bar remains reachable"), SecondPosition.Equals(Window->GetPositionInScreen(), 16.f));
	const auto AdvancePreviewLayout = [&Slate, &Second]()
	{
		// Slate paints offscreen windows, but its general prepass skips hidden native windows.
		// Update bound visibility before the pending focus or popup timer resolves a widget path.
		Second->SlatePrepass(Second->GetDPIScaleFactor());
		Slate.Tick(ESlateTickType::TimeAndWidgets);
	};
	// Drive Slate's own routing within the offscreen worker, without pumping platform input.
	const FModifierKeysState FindModifiers(false, false, true, false, false, false, false, false, false);
	if (!TestTrue(TEXT("Find works immediately in the newly opened reader"),
		Other->HasKeyboardFocus() && Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::F, FindModifiers, 0, false, 0, 0))
		&& Other->Reader->IsFinding() && !Reader->Reader->IsFinding()))
	{
		return false;
	}
	TArray<FString> FocusTrace;
	bool bReturnedToEditor = false;
	const FDelegateHandle Trace = Slate.OnFocusChanging().AddLambda(
		[&FocusTrace, &bReturnedToEditor, &Host, &Window, &Second](const FFocusEvent&, const FWeakWidgetPath&,
			const TSharedPtr<SWidget>&, const FWidgetPath& Path, const TSharedPtr<SWidget>& Widget)
		{
			if (Path.IsValid() && Widget)
			{
				const TSharedRef<SWindow> Target = Path.GetWindow();
				const TCHAR* Surface = Target == Host ? TEXT("editor") : Target == Window ? TEXT("first")
					: Target == Second ? TEXT("second") : TEXT("other");
				FocusTrace.Add(FString(Surface) + TEXT("/") + Widget->GetTypeAsString());
				bReturnedToEditor |= Target == Host;
			}
		});
	AdvancePreviewLayout();
	Slate.OnFocusChanging().Remove(Trace);
	const TSharedPtr<SWidget> SearchFocus = Slate.GetKeyboardFocusedWidget();
	if (!TestTrue(FString::Printf(TEXT("Search owns the keyboard throughout the delayed edit (focus %s, path %s)"),
		SearchFocus ? *SearchFocus->GetTypeAsString() : TEXT("none"), *FString::Join(FocusTrace, TEXT(" > "))),
		!bReturnedToEditor && SearchFocus && Other->Reader->FindBox->HasFocusedDescendants()))
	{
		return false;
	}
	Second->OnIsActiveChanged(FWindowActivateEvent(FWindowActivateEvent::EA_Deactivate, Second.ToSharedRef()));
	Slate.SetKeyboardFocus(Reader);
	Second->OnIsActiveChanged(FWindowActivateEvent(FWindowActivateEvent::EA_Activate, Second.ToSharedRef()));
	TestTrue(TEXT("Reactivating a reader restores the field instead of focusing the root"),
		Slate.GetKeyboardFocusedWidget() == SearchFocus);
	TestTrue(TEXT("Escape dismisses search before closing the preview"),
		Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0))
		&& !Other->Reader->IsFinding() && !Other->bStopped);

	// The member, hosted details, published hit and return action must all use the same reader.
	const TSharedPtr<SButton> Inspect = FindButton(Other.ToSharedRef(), TEXT("MDHarbor.Reference.Open"));
	const TSharedPtr<SWidget> MemberActions = Inspect ? Inspect->GetParentWidget() : nullptr;
	TSharedPtr<SWidget> MemberRow = MemberActions;
	while (MemberRow && MemberRow->GetTag() != TEXT("MDHarbor.Reference.Row"))
	{
		MemberRow = MemberRow->GetParentWidget();
	}
	if (!TestTrue(TEXT("The member action belongs to its own reference row"),
		MemberRow && MemberActions->GetTag() == TEXT("MDHarbor.Reference.Actions")))
	{
		return false;
	}
	const TSet<FKey> Pressed;
	const FPointerEvent Mouse(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Pressed, EKeys::Invalid, 0.f, FModifierKeysState());
	MemberRow->OnMouseEnter(MemberRow->GetCachedGeometry(), Mouse);
	MemberActions->UpdateAllAttributes();
	if (!TestTrue(TEXT("Hover exposes the member action before the click"),
		MemberActions->GetVisibility().IsVisible() && Inspect->GetVisibility().IsVisible() && Inspect->IsEnabled()))
	{
		MemberRow->OnMouseLeave(Mouse);
		return false;
	}
	Inspect->SimulateClick();
	MemberRow->OnMouseLeave(Mouse);
	AdvancePreviewLayout();
	const TSharedPtr<SButton> Usages = MDHarborTestControls::FindCommand(Second.ToSharedRef(),
		NSLOCTEXT("MDHarborReferences", "FindUsages", "Find references"));
	if (!TestTrue(TEXT("The details popup opens in the clicked preview"), Usages.IsValid()))
	{
		return false;
	}
	Usages->SimulateClick();
	AdvancePreviewLayout();
	const TSharedPtr<SWidget> PickerFocus = Slate.GetKeyboardFocusedWidget();
	if (!TestTrue(TEXT("The reference picker accepts the selected result in this reader"),
		PickerFocus && Slate.FindWidgetWindow(PickerFocus.ToSharedRef()) == Second
		&& Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0))))
	{
		return false;
	}
	if (!TestTrue(TEXT("The selected reference finishes loading"), FMDHarborTestReads::Preview(*Other)))
	{
		return false;
	}
	Second->SlatePrepass(Second->GetDPIScaleFactor());
	const TSharedPtr<SButton> GoBack = FindButton(Other.ToSharedRef(), TEXT("MDHarbor.Preview.Back"));
	if (!TestTrue(TEXT("Only the clicked preview switches from a private draft to the saved occurrence"),
		GoBack && GoBack->IsEnabled() && Other->Reader->GetMarkdownText() == Text
		&& Other->Reader->Blocks->GetSearchHitLine() > 0 && Reader->Reader->GetMarkdownText() == Draft
		&& Hub->CurrentSheetMarkdown == Draft && Hub->bIsEditing))
	{
		return false;
	}
	const FModifierKeysState HistoryModifiers(false, false, false, false, true, false, false, false, false);
	TestTrue(TEXT("Dismissing the results returns keyboard navigation to the originating reader"),
		Other->HasKeyboardFocus() && Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::Left, HistoryModifiers, 0, false, 0, 0)));
	TestTrue(TEXT("Back restores the private body and leaves the main document unchanged"),
		Other->Reader->GetMarkdownText() == Draft && Other->bDraftSnapshot && Hub->CurrentSheetMarkdown == Draft);
	Hub->OpenPreferences();
	for (const TCHAR* Name : {TEXT("General"), TEXT("Appearance"), TEXT("Skills"), TEXT("Shortcuts")})
	{
		Host->SlatePrepass(1.f);
		const TSharedPtr<SButton> Tab = FindButton(Hub, FName(*(FString(TEXT("MDHarbor.Settings.")) + Name)));
		if (!Tab)
		{
			return false;
		}
		Tab->SimulateClick();
		TestTrue(TEXT("Settings page renders"), Draw(Host, Folder, Name));
	}
	Theme::Apply(Theme::Preset(Theme::EPreset::Paper), false);
	Hub->ClosePreferences();
	TestTrue(TEXT("Render light theme"), Draw(Host, Folder, TEXT("Paper")));
	TestTrue(TEXT("Readers and edits survive a palette rebuild"), Reader->Reader->GetMarkdownText() == Draft
		&& Hub->SheetEditor->GetMarkdownText() == Draft && Hub->bIsEditing);
	TestTrue(TEXT("A restored text caret never selects the heading for deletion"),
		!Hub->SheetEditor->Blocks->HasBlockSelection() && Hub->SheetEditor->Blocks->ActiveBlockIndex == 1);
	// Use a real cell range at both desktop width and the width of a narrow dock.
	const TSharedPtr<SMDHarborMarkdownEditor> Restyled = Hub->SheetEditor->Blocks;
	Restyled->SetTableRange({2, {1, 1}, {2, 2}});
	if (!TestTrue(TEXT("Grid tools become available on selection"), Restyled->HasTableRange()))
	{
		return false;
	}
	TestTrue(TEXT("Render table controls"), Draw(Host, Folder, TEXT("Table")));
	// Resolve the wrapper that actually contains a control. Host bounds can conceal a clipped dropdown.
	const auto ContainingPopup = [&](const TSharedPtr<SWidget>& Control) -> TSharedPtr<SWidget>
	{
		FWidgetPath Path;
		if (!Control || !Slate.GeneratePathToWidgetUnchecked(Control.ToSharedRef(), Path))
		{
			return {};
		}
		const TSharedPtr<IMenu> PopupMenu = Slate.FindMenuInWidgetPath(Path);
		return PopupMenu && PopupMenu->GetParentWindow() == Host ? PopupMenu->GetContent() : nullptr;
	};
	// Exercise real toolbar dropdowns, including their popup layout and dismissal paths.
	const auto InspectMenu = [&](const FString& Name, const FString& CaptureLabel = {})
	{
		const TSharedPtr<SComboButton> Menu = FindControl<SComboButton>(Hub, FName(*(TEXT("MDHarbor.Table.") + Name)), TEXT("SMDHarborComboButton"));
		if (!TestTrue(Name + TEXT(" is available in the toolbar"), Menu && Menu->GetVisibility().IsVisible()
			&& Menu->GetCachedGeometry().GetLocalSize().X >= 16.f))
		{
			return;
		}
		Menu->SetIsOpen(true, true);
		const TSharedPtr<SWindow> Popup = Menu->GetMenuWindow();
		// Allow translated labels to wrap and the backing surface to match the resulting popup size.
		if (Popup)
		{
			Draw(Popup.ToSharedRef(), {}, {});
		}
		TestTrue(Name + TEXT(" opens from its actual anchor in the document window"), Menu->IsOpen() && Popup == Host
			&& Draw(Popup.ToSharedRef(), Folder, CaptureLabel.IsEmpty() ? TEXT("Table") + Name : CaptureLabel));
		if (Popup && Name == TEXT("Exchange"))
		{
			const TSharedPtr<SButton> Choose = MDHarborTestControls::FindCommand(Menu.ToSharedRef(),
				NSLOCTEXT("MDHarborTableExchange", "ChooseTarget", "Choose destination…"));
			if (!TestTrue(TEXT("Destination command in the live menu"), Choose && Choose->IsEnabled()))
			{
				return;
			}
			Choose->SimulateClick();
			const TSharedPtr<SWidget> Focus = Slate.GetKeyboardFocusedWidget();
			const TSharedPtr<SWidget> Prompt = ContainingPopup(Focus);
			TestFalse(TEXT("Choosing a target closes the dropdown"), Menu->IsOpen());
			if (!TestTrue(TEXT("Focus is in a document popup"), Prompt.IsValid()))
			{
				return;
			}
			const TSharedPtr<SEditableTextBox> Box = FindControl<SEditableTextBox>(Prompt.ToSharedRef(), TEXT("MDHarbor.Table.Input"), NAME_None);
			const TSharedPtr<SButton> Apply = FindButton(Prompt.ToSharedRef(), TEXT("MDHarbor.Table.ApplyInput"));
			const TSharedPtr<SButton> Cancel = FindButton(Prompt.ToSharedRef(), TEXT("MDHarbor.Table.CancelInput"));
			if (!TestTrue(TEXT("Target address and both actions"), Box && Apply && Cancel
				&& (Box->HasKeyboardFocus() || Box->HasFocusedDescendants())))
			{
				return;
			}
			Box->SetText(INVTEXT("B1"));
			Draw(Host, {}, {});
			TestTrue(TEXT("Reject an exchange with the header"), !Apply->IsEnabled()
				&& Draw(Host, Folder, TEXT("ExchangeBlocked")));
			Box->SetText(INVTEXT("Ｂ３"));
			Draw(Host, {}, {});
			TestTrue(TEXT("Preview the exchange in place before applying"), Apply->IsEnabled()
				&& Draw(Host, Folder, TEXT("ExchangePreview")));
			Cancel->SimulateClick();
			TestTrue(TEXT("Cancel keeps the current cell"), Restyled->HasTableRange() && Restyled->TableRange->Label() == TEXT("B2"));
		}
		if (Popup && Name == TEXT("Size"))
		{
			const TSharedPtr<SWidget> Fields = FindControl<SWidget>(Menu.ToSharedRef(), TEXT("MDHarbor.Table.Dimensions"), NAME_None);
			if (TestTrue(TEXT("The size popup includes the live dimension fields"), Fields.IsValid()))
			{
				const FSlateRect Form = Fields->GetCachedGeometry().GetLayoutBoundingRect();
				const TSharedPtr<SWidget> Surface = ContainingPopup(Fields);
				if (!TestTrue(TEXT("The dimension form is inside the open menu"), Surface.IsValid()))
				{
					return;
				}
				const FSlateRect Frame = Surface->GetCachedGeometry().GetLayoutBoundingRect();
				TestTrue(TEXT("All three dimension fields fit without scrolling"), Form.Bottom > Form.Top
					&& Form.Top >= Frame.Top - 1.f && Form.Bottom <= Frame.Bottom + 1.f);
				// Check the last item as well. A wrapped action row used to hide half of it in German.
				const FSlateRect Available = Slate.GetPreferredWorkArea();
				if ((Available.Bottom - Available.Top) / Slate.GetApplicationScale() >= 900.f)
				{
					const TSharedPtr<SButton> Last = MDHarborTestControls::FindCommand(Menu.ToSharedRef(),
						NSLOCTEXT("MDHarborTableTools", "Reset", "Reset all widths and heights to automatic"));
					if (TestTrue(TEXT("Size reset command is present"), Last.IsValid()))
					{
						const FSlateRect Bounds = Last->GetCachedGeometry().GetLayoutBoundingRect();
						TestTrue(TEXT("Size reset fits completely on a full-height desktop"),
							Bounds.Bottom > Bounds.Top && Bounds.Top > Form.Bottom && Bounds.Bottom <= Frame.Bottom + 1.f);
					}
				}
			}
		}
		if (Popup && (Name == TEXT("Rows") || Name == TEXT("Columns")))
		{
			const bool bRows = Name == TEXT("Rows");
			const FText Label = FText::Format(bRows ? NSLOCTEXT("MDHarborTableBands", "DeleteRows", "Delete rows {0}")
				: NSLOCTEXT("MDHarborTableBands", "DeleteColumns", "Delete columns {0}"), bRows ? INVTEXT("2–3") : INVTEXT("B–C"));
			const TSharedPtr<SButton> Remove = MDHarborTestControls::FindCommand(Menu.ToSharedRef(), Label);
			if (TestTrue(TEXT("A partial band command is reachable"), Remove && Remove->IsEnabled()))
			{
				Remove->SimulateClick();
				Draw(Popup.ToSharedRef(), {}, {});
				TestTrue(TEXT("Render removal review"), Draw(Popup.ToSharedRef(), Folder, TEXT("Confirm") + Name));
				TestTrue(TEXT("Show the full affected bands on the grid"), Draw(Host, Folder, TEXT("Highlight") + Name));
			}
		}
		Menu->SetIsOpen(false);
		TestTrue(Name + TEXT(" dismisses without changing the selection or draft"),
			!Menu->IsOpen() && Restyled->HasTableRange() && Hub->SheetEditor->GetMarkdownText() == Draft);
	};
	InspectMenu(TEXT("Rows"));
	InspectMenu(TEXT("Columns"));
	InspectMenu(TEXT("Selection"));
	InspectMenu(TEXT("Size"));
	InspectMenu(TEXT("Fill"));
	InspectMenu(TEXT("Actions"));
	Restyled->SetTableRange({2, {1, 1}, {1, 1}});
	Draw(Host, {}, {});
	InspectMenu(TEXT("Content"));
	InspectMenu(TEXT("Exchange"));
	Restyled->SetTableRange({2, {1, 1}, {2, 2}});
	Host->Resize(FVector2f(610.f, 670.f));
	Draw(Host, {}, {});
	TestTrue(TEXT("Render a compact dock"), Draw(Host, Folder, TEXT("Compact")));
	// A second opening must keep the fields above the fold after the host shrinks.
	InspectMenu(TEXT("Size"), TEXT("CompactSize"));
	InspectMenu(TEXT("Actions"), TEXT("CompactActions"));
	// Validate the mounted geometry after shrinking, not just the presence of commands in the widget tree.
	const auto CheckButtons = [&](std::initializer_list<const TCHAR*> Labels)
	{
		const FSlateRect Frame = Host->GetCachedGeometry().GetLayoutBoundingRect();
		float Right = Frame.Left;
		for (const TCHAR* Name : Labels)
		{
			const TSharedPtr<SWidget> Control = FindControl<SWidget>(Hub, FName(*(TEXT("MDHarbor.Table.") + FString(Name))), NAME_None);
			if (!TestTrue(FString(Name) + TEXT(" controls exist"), Control.IsValid()))
			{
				return false;
			}
			// Unarranged children may retain valid desktop geometry after the dock shrinks.
			const TSharedPtr<SWidget> Owner = Control->GetParentWidget();
			if (!Owner)
			{
				return false;
			}
			FArrangedChildren Visible(EVisibility::Visible);
			Owner->ArrangeChildren(Owner->GetCachedGeometry(), Visible);
			int32 Slot = 0;
			while (Slot < Visible.Num() && Visible[Slot].Widget != Control)
			{
				++Slot;
			}
			if (!TestTrue(FString(Name) + TEXT(" is arranged at the current width"), Slot < Visible.Num()))
			{
				return false;
			}
			const FSlateRect Bounds = Visible[Slot].Geometry.GetLayoutBoundingRect();
			if (!TestTrue(FString(Name) + TEXT(" fits the compact toolbar"), Bounds.Left >= Right - 1.f && Bounds.Right <= Frame.Right + 1.f
				&& Bounds.Right - Bounds.Left >= 18.f && Bounds.Bottom - Bounds.Top >= 18.f))
			{
				return false;
			}
			Right = Bounds.Right;
		}
		return true;
	};
	CheckButtons({TEXT("Selection"), TEXT("Rows"), TEXT("Columns"), TEXT("Actions"), TEXT("Size"), TEXT("Fill"), TEXT("Exchange")});
	Restyled->SetTableRange({2, {1, 1}, {1, 1}});
	Draw(Host, {}, {});
	TestTrue(TEXT("Render cell selection"), Draw(Host, Folder, TEXT("CompactCell")));
	CheckButtons({TEXT("Selection"), TEXT("Rows"), TEXT("Columns"), TEXT("Actions"), TEXT("Mode"), TEXT("Content"), TEXT("Size"), TEXT("Exchange")});
	const TSharedPtr<SButton> Mode = FindButton(Hub, TEXT("MDHarbor.Table.Mode"));
	if (!TestTrue(TEXT("Cell mode switch"), Mode.IsValid()))
	{
		return false;
	}
	Mode->SimulateClick();
	Draw(Host, {}, {});
	TestTrue(TEXT("Edit switches to the real text editor"), Restyled->ActiveCellEditor.IsValid()
		&& !Restyled->HasTableRange() && Draw(Host, Folder, TEXT("CompactTyping")));
	CheckButtons({TEXT("Selection"), TEXT("Rows"), TEXT("Columns"), TEXT("Actions"), TEXT("Mode"), TEXT("Content"), TEXT("Size")});
	Mode->SimulateClick();
	TestTrue(TEXT("Select returns to the same cell"), Restyled->HasTableRange() && Restyled->TableRange->Label() == TEXT("B2"));
	Restyled->SetTableRange({2, {2, 2}, {1, 1}});
	Restyled->ExpandTableSelection(true);
	Draw(Host, {}, {});
	TestTrue(TEXT("Full rows look different from a partial rectangle"), Restyled->TableRange && Restyled->TableRange->Label() == TEXT("A2:C3")
		&& Draw(Host, Folder, TEXT("FullRows")));
	Restyled->SetTableRange({2, {2, 2}, {1, 1}});
	Restyled->ExpandTableSelection(false);
	Draw(Host, {}, {});
	TestTrue(TEXT("Full columns use the same affordance"), Restyled->TableRange && Restyled->TableRange->Label() == TEXT("B1:C3")
		&& Draw(Host, Folder, TEXT("FullColumns")));

	// Hover uses real Slate events on the heading buttons. No system cursor or physical desktop is involved.
	Restyled->SetTableRange({2, {1, 1}, {1, 1}});
	Draw(Host, {}, {});
	for (const bool bRows : {true, false})
	{
		const SMDHarborMarkdownEditor::FTableGrid& Grid = Restyled->TableGrids.FindChecked(2);
		const TSharedPtr<SWidget> Handle = (bRows ? Grid.RowHandles[1] : Grid.ColumnHandles[1]).Pin();
		if (!Handle)
		{
			return false;
		}
		const TSharedPtr<SButton> Button = FindButton(Handle.ToSharedRef(), bRows ? TEXT("MDHarbor.InsertRow") : TEXT("MDHarbor.InsertColumn"));
		if (!Button)
		{
			return false;
		}
		Button->OnMouseEnter(Button->GetCachedGeometry(), Mouse);
		TestTrue(TEXT("Preview the insertion boundary"), Draw(Host, Folder, bRows ? TEXT("InsertRow") : TEXT("InsertColumn")));
		Button->OnMouseLeave(Mouse);
	}
	const TSharedPtr<SButton> Toggle = FindButton(Hub, TEXT("MDHarbor.Table.Sort"));
	if (!TestTrue(TEXT("The visible heading can sort"), Toggle.IsValid()))
	{
		return false;
	}
	Toggle->SimulateClick();
	Draw(Host, {}, {});
	const TSharedPtr<SButton> Reset = FindButton(Hub, TEXT("MDHarbor.Table.ClearSort"));
	const TSharedPtr<SButton> Commit = FindButton(Hub, TEXT("MDHarbor.Table.ApplySort"));
	if (!TestTrue(TEXT("A sorted view offers two explicit exits"), Reset && Commit && Restyled->TableSortStates.Contains(2)
		&& Draw(Host, Folder, TEXT("Sorted"))))
	{
		return false;
	}
	const TSharedPtr<SButton> Append = FindButton(Hub, TEXT("MDHarbor.AppendRow"));
	TestTrue(TEXT("Sorted insert is visibly disabled"), Append && !Append->IsEnabled());
	Reset->SimulateClick();
	TestFalse(TEXT("Restoring order only clears the view"), Restyled->TableSortStates.Contains(2));
	Restyled->SetTableRange({2, {1, 1}, {2, 2}});
	TestTrue(TEXT("Resizing neither breaks the selection nor rewrites the table"),
		Restyled->HasTableRange() && Hub->SheetEditor->GetMarkdownText() == Draft);
	// In small docks the primary menu must remain operable even when some shortcuts do not fit.
	Host->Resize(FVector2f(410.f, 650.f));
	Draw(Host, {}, {});
	TestTrue(TEXT("Render the primary menu strip in a narrow dock"), Draw(Host, Folder, TEXT("Narrow")));
	CheckButtons({TEXT("Selection"), TEXT("Rows"), TEXT("Columns"), TEXT("Actions")});
	InspectMenu(TEXT("Actions"), TEXT("NarrowActions"));
	// A real draft change must offer an explicit refresh without advancing the other preview.
	Hub->AppendToCurrentSheet(bJapanese ? TEXT("積み込み完了を記録する。") : TEXT("Record the loading time."));
	Draw(Window.ToSharedRef(), {}, {});
	const TSharedPtr<SButton> Update = FindButton(Window.ToSharedRef(), TEXT("MDHarbor.Preview.ShowEditor"));
	if (!TestTrue(TEXT("Show main copy is visible on an out-of-date preview"), Update && Update->IsEnabled()
		&& Update->GetCachedGeometry().GetLocalSize().X > 16.f && Draw(Window.ToSharedRef(), Folder, TEXT("PreviewDifference"))))
	{
		return false;
	}
	Update->SimulateClick();
	TestTrue(TEXT("The button updates just one reader and leaves the editor open"),
		Reader->Reader->GetMarkdownText() == Hub->CurrentSheetMarkdown && Other->Reader->GetMarkdownText() == Draft
		&& Hub->CurrentSheetMarkdown != Draft && Hub->bIsEditing);
	Slate.DestroyWindowImmediately(Window.ToSharedRef());
	// The test retains the widget tree. Check the live top-level windows independently of those references.
	if (!TestTrue(TEXT("Closing the first reader immediately releases its slot even if the widget is retained"),
		Reader->bStopped && !Slate.GetTopLevelWindows().Contains(Window.ToSharedRef())
		&& Hub->QuickPreviews.Num() == 1 && Hub->QuickPreviews[0].Pin() == Other))
	{
		return false;
	}
	Hub->OpenQuickPreview();
	const TSharedPtr<SMDHarborQuickPreview> Third = Hub->QuickPreviews.Last().Pin();
	const TSharedPtr<SWindow> Replacement = Third ? Slate.FindWidgetWindow(Third.ToSharedRef()) : nullptr;
	TestTrue(TEXT("A newly opened reader does not cover the surviving window's title bar"),
		Hub->QuickPreviews.Num() == 2 && Replacement && Replacement != Second
		&& !SecondPosition.Equals(Replacement->GetPositionInScreen(), 16.f) && SecondPosition.Equals(Second->GetPositionInScreen(), 1.f));
	Hub->CloseQuickPreviews();
	TestTrue(TEXT("All owned windows detach at shutdown"), Hub->QuickPreviews.IsEmpty()
		&& Other->bStopped && !Slate.FindWidgetWindow(Other.ToSharedRef())
		&& Third && Third->bStopped && !Slate.FindWidgetWindow(Third.ToSharedRef()));
	// Operate a saved, standalone reference without a mouse or clipboard. Reopening must not need a second click.
	const TSharedRef<SMDHarborWorkspace> Keyboard = SNew(SMDHarborWorkspace);
	Host->SetContent(Keyboard);
	const FString Standalone = TEXT("[設定](mdharbor-spec:Design)");
	Keyboard->Open(Standalone, FString(), false);
	Draw(Host, {}, {});
	const TSharedPtr<SWidget> LinkLabel = FindControl<SWidget>(Keyboard, TEXT("MDHarbor.Reference.Label"), TEXT("SMDHarborReferenceLabel"));
	if (!TestTrue(TEXT("A compact reference can receive keyboard focus"), LinkLabel && Slate.SetKeyboardFocus(LinkLabel)))
	{
		return false;
	}
	for (const FKey& Dismiss : {EKeys::Enter, EKeys::Escape})
	{
		if (!TestTrue(TEXT("Ctrl+K reaches the selected standalone reference"),
			Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::K, FindModifiers, 0, false, 0, 0))))
		{
			return false;
		}
		const TSharedPtr<SEditableTextBox> LinkField = FindControl<SEditableTextBox>(Host,
			TEXT("MDHarbor.Link.Target"), TEXT("SMDHarborEntry"));
		if (!TestTrue(TEXT("The address field owns the keyboard and returns it after Enter or Escape"),
			LinkField && LinkField->HasFocusedDescendants() && LinkField->GetText().ToString() == TEXT("mdharbor-spec:Design")
			&& Slate.ProcessKeyDownEvent(FKeyEvent(Dismiss, FModifierKeysState(), 0, false, 0, 0))
			&& Keyboard->HasFocusedDescendants() && Keyboard->GetMarkdownText() == Standalone))
		{
			return false;
		}
	}
	const TSharedRef<SMDHarborMarkdownEditor> Small = SNew(SMDHarborMarkdownEditor);
	Host->SetContent(Small);
	// Paste at a real empty caret without changing the system clipboard. The author can continue the sentence.
	Small->SetMarkdownText(FString());
	Draw(Host, {}, {});
	const FString PasteAddress = TEXT("https://example.invalid/start");
	TestTrue(TEXT("Pasting into an empty paragraph leaves an ordinary inline link without a card marker"),
		Small->SelectProse({0, INDEX_NONE, 0}, {0, INDEX_NONE, 0}) && Small->PasteWebAddress(PasteAddress)
		&& Small->Blocks.Num() == 1 && Small->Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph
		&& Small->GetMarkdownText() == TEXT("[https://example.invalid/start](https://example.invalid/start)"));
	// Exercise the smallest editable table with every translation. Neither caption may expand the column.
	Small->SetMarkdownText(TEXT("| A |\r\n| --- |\r\n| 1 |"));
	Small->SetTableRange({0, {0, 1}, {0, 1}});
	Small->SetTableColumnWidth(0, 0, 56);
	Draw(Host, {}, {});
	if (!TestTrue(TEXT("Single column still has independent append actions"), Draw(Host, Folder, TEXT("OneColumn"))))
	{
		return false;
	}
	const TSharedPtr<SButton> ExtraRow = FindButton(Small, TEXT("MDHarbor.AppendRow"));
	const TSharedPtr<SButton> ExtraColumn = FindButton(Small, TEXT("MDHarbor.AppendColumn"));
	if (!TestTrue(TEXT("Both small append buttons are mounted"), ExtraRow && ExtraColumn))
	{
		return false;
	}
	const FSlateRect Left = ExtraRow->GetCachedGeometry().GetLayoutBoundingRect();
	const FSlateRect Right = ExtraColumn->GetCachedGeometry().GetLayoutBoundingRect();
	TestTrue(TEXT("Distinct click targets in the minimum width"), Left.Right <= Right.Left + 1.f
		&& Left.Right - Left.Left >= 26.f && Right.Right - Right.Left >= 26.f && Right.Right - Left.Left <= 90.f);
	ExtraColumn->SimulateClick();
	TestTrue(TEXT("Click the narrow column footer"), Small->Blocks[0].TableRows.Num() == 2 && Small->Blocks[0].TableRows[0].Num() == 2);
	ExtraRow->SimulateClick();
	TestTrue(TEXT("An obsolete footer cannot insert another band"), Small->Blocks[0].TableRows.Num() == 2);
	return true;
}
#endif
