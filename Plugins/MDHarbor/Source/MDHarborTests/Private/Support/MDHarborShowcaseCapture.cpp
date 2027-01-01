/** @file Capture editor operations using only the fixture's windows and public sample assets. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborShowcaseCapture.h"
#include "ContentBrowserModule.h"
#include "Extensions/MDHarborFencePreview.h"
#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IContentBrowserSingleton.h"
#include "Integrations/MDHarborAssetMenu.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Markdown/MDHarborListEdits.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Storage/MDHarborService.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestsLog.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Editor/Media/MDHarborImagePlacement.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborShowcasePrivate
{
	/** Keep nested Slate menus in the capture target, including the asset submenu. */
	class SAssetCaptureWindow final : public SWindow
	{
	public:
		/** Choose the popup method for descendants of this window. */
		virtual FPopupMethodReply OnQueryPopupMethod() const override
		{
			return FPopupMethodReply::UseMethod(EPopupMethod::UseCurrentWindow);
		}
	};

	/** Inspect the live extension host without reaching into the browser or reading generated SVG. */
	static bool HasRenderedDiagram(const TSharedRef<SWidget>& Widget, uint32& Surface)
	{
		if (const TSharedPtr<FMDHarborPreviewMetadata> View = Widget->GetMetaData<FMDHarborPreviewMetadata>())
		{
			FMDHarborPreviewStatus Status;
			return View->Inspect(Status) && Status.State == EMDHarborPreviewState::Ready
				&& Status.Rendered > 0 && Status.Rendered == Status.Requested && MDHarborRenderTests::DiagramPixels(Widget, Surface);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (HasRenderedDiagram(Children->GetChildAt(Index), Surface))
			{
				return true;
			}
		}
		return false;
	}

	/** Return the first related document entry whose localized title matches the selected occurrence. */
	static TSharedPtr<SButton> RelatedButton(const TSharedRef<SWidget>& Widget, const FString& SheetTitle, const FString& Label,
		TSharedPtr<SButton> Parent = {})
	{
		if (Widget->GetType() == TEXT("SMDHarborButton"))
		{
			Parent = StaticCastSharedRef<SButton>(Widget);
		}
		if (Parent && Widget->GetType() == TEXT("STextBlock"))
		{
			const FString Text = StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString();
			if (Text.Contains(SheetTitle) && Text.Contains(Label))
			{
				return Parent;
			}
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (const TSharedPtr<SButton> Found = RelatedButton(Children->GetChildAt(Index), SheetTitle, Label, Parent))
			{
				return Found;
			}
		}
		return {};
	}

	/** Load just the public tuning object in this disposable project. */
	static FAssetData Tuning()
	{
		return FAssetData(LoadObject<UObject>(nullptr, TEXT("/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning")));
	}
}

/** Retain the review host and the isolated library it is editing. */
FMDHarborShowcaseCapture::FMDHarborShowcaseCapture(const TSharedRef<SMDHarborWindow>& InHub,
	const TSharedRef<FMDHarborService>& InService, FCapture InCapture, bool bInJapanese)
	: Hub(InHub), Service(InService), Capture(MoveTemp(InCapture)), bJapanese(bInJapanese)
{
}

/** Release only the extra offscreen window owned by this fixture. */
FMDHarborShowcaseCapture::~FMDHarborShowcaseCapture()
{
	if (AssetWindow && FSlateApplication::IsInitialized())
	{
		AssetWindow->SetContent(SNullWidget::NullWidget);
		FSlateApplication::Get().DestroyWindowImmediately(AssetWindow.ToSharedRef());
	}
}

/** Switch from a card to inline text through the actual link dialog. */
bool FMDHarborShowcaseCapture::LinkMode()
{
	using MDHarborTestControls::FindButton;
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	const int32 Card = Editor->Blocks.IndexOfByPredicate([](const FMDHarborMarkdownBlock& Block) { return Block.bReferenceCard; });
	if (Card == INDEX_NONE)
	{
		return false;
	}
	Editor->SelectSingleBlock(Card);
	if (!Capture(TEXT("CardStart"), {}) || !Editor->EditInlineLink().IsEventHandled())
	{
		return false;
	}
	const TSharedPtr<SWindow> Menu = FSlateApplication::Get().GetVisibleMenuWindow();
	if (!Menu || !Capture(TEXT("CardDialog"), Menu))
	{
		return false;
	}
	const TSharedPtr<SButton> Inline = FindButton(Menu.ToSharedRef(), TEXT("MDHarbor.Link.Inline"));
	const TSharedPtr<SButton> Apply = FindButton(Menu.ToSharedRef(), TEXT("MDHarbor.Link.Apply"));
	if (!Inline || !Apply)
	{
		return false;
	}
	Inline->SimulateClick();
	if (!Capture(TEXT("InlineDialog"), Menu))
	{
		return false;
	}
	Apply->SimulateClick();
	return Editor->Blocks.IsValidIndex(Card) && !Editor->Blocks[Card].bReferenceCard && Capture(TEXT("InlineDone"), {});
}

/** Place a genuine slash query at the requested location, retaining the editor's focus and menu routing. */
bool FMDHarborShowcaseCapture::Insert(int32 Index, const FString& Command, const FString& Label)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	Editor->InsertParagraphAfter(Index - 1);
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({Index, INDEX_NONE, 0});
	if (!Box || !Editor->SelectProse({Index, INDEX_NONE, 0}, {Index, INDEX_NONE, 0}) || !Capture(Label + TEXT("Start"), {}))
	{
		return false;
	}
	Box->InsertTextAtCursor(TEXT("/"));
	if (!Editor->HasOpenSlashMenu())
	{
		return false;
	}
	const TSharedPtr<IMenu> Popup = Editor->SlashCommandPopup.Pin();
	const TSharedPtr<SWindow> Window = Popup ? Popup->GetOwnedWindow() : nullptr;
	if (!Popup || !Capture(Label + TEXT("Menu"), Window))
	{
		return false;
	}
	for (int32 Position = 1; Position < Command.Len(); ++Position)
	{
		Box->InsertTextAtCursor(Command.Mid(Position, 1));
		if (Position + 1 < Command.Len() && !Capture(Label + FString::Printf(TEXT("Key%02d"), Position + 1), Window))
		{
			return false;
		}
	}
	if (!Editor->HasOpenSlashMenu() || !Capture(Label + TEXT("Query"), {}) || !Capture(Label + TEXT("Filtered"), Window))
	{
		return false;
	}
	return Editor->ApplySelectedSlashCommand() && !Editor->HasOpenSlashMenu();
}

/** Enter a complete decision diagram in small steps and verify the resulting code block. */
bool FMDHarborShowcaseCapture::Diagram(int32 StartLine, int32 EndLine)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	const TSharedPtr<SMDHarborTextBox> Code = Editor->ProseBox({4, INDEX_NONE});
	if (!Code || !Editor->Blocks.IsValidIndex(4) || Editor->Blocks[4].Type != EMDHarborMarkdownBlockType::CodeBlock)
	{
		return false;
	}
	FSlateApplication::Get().SetKeyboardFocus(Code, EFocusCause::SetDirectly);
	if (StartLine == 0)
	{
		Code->SelectAllText();
	}
	const TArray<FString> Lines = bJapanese
		? TArray<FString>{TEXT("flowchart LR"), TEXT("    A[パルス] --> B{射程内？}"), TEXT("    B -->|はい| C[点灯]"), TEXT("    B -->|いいえ| D[近づく]")}
		: TArray<FString>{TEXT("flowchart LR"), TEXT("    A[Pulse] --> B{In range?}"), TEXT("    B -->|Yes| C[Light beacon]"), TEXT("    B -->|No| D[Move closer]")};
	for (int32 Index = StartLine; Index < EndLine; ++Index)
	{
		const FString& Line = Lines[Index];
		constexpr int32 Steps = 8;
		for (int32 Part = 0; Part < Steps; ++Part)
		{
			const int32 Start = Line.Len() * Part / Steps;
			const int32 Stop = Line.Len() * (Part + 1) / Steps;
			const FString Break = Index && !Part ? TEXT("\n") : TEXT("");
			Code->InsertTextAtCursor(Break + Line.Mid(Start, Stop - Start));
			if (!Capture(FString::Printf(TEXT("Flow%02d"), Index * Steps + Part + 1), {}))
			{
				return false;
			}
		}
	}
	return EndLine < Lines.Num() || Editor->GetMarkdownText().Contains(FString::Join(Lines, TEXT("\n")));
}

/** A table row and a checked task demonstrate how a trial progresses beyond a single value edit. */
bool FMDHarborShowcaseCapture::AddExample()
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	if (!Editor || !Editor->Blocks.IsValidIndex(2) || Editor->Blocks[2].TableRows.Num() != 4)
	{
		return false;
	}
	Editor->AddTableRow(2);
	if (Editor->Blocks[2].TableRows.Num() != 5 || !Capture(TEXT("RowAdded"), {}))
	{
		return false;
	}
	const FString Cells[] = {
		bJapanese ? TEXT("ダッシュ回復") : TEXT("Dash recovery"),
		bJapanese ? TEXT("1回") : TEXT("1 charge"),
		bJapanese ? TEXT("迎撃直後に使えるか") : TEXT("Can you dash after a counter?")
	};
	for (int32 Column = 0; Column < UE_ARRAY_COUNT(Cells); ++Column)
	{
		Editor->SetTableRange({2, {Column, 4}, {Column, 4}});
		if (!Editor->PasteTableRange(Cells[Column]) || !Editor->GetMarkdownText().Contains(Cells[Column])
			|| !Capture(FString::Printf(TEXT("Row%d"), Column), {}))
		{
			return false;
		}
	}
	const int32 List = Editor->Blocks.IndexOfByPredicate([](const FMDHarborMarkdownBlock& Block)
	{
		return Block.Type == EMDHarborMarkdownBlockType::CheckList;
	});
	const FString Before = Editor->GetMarkdownText();
	return List != INDEX_NONE && Editor->SelectProse({List, 1, 0}, {List, 1, 0})
		&& Capture(TEXT("TaskBefore"), {}) && Editor->ApplyListEdit(MDHarborList::EEdit::ToggleChecks)
		&& Before != Editor->GetMarkdownText() && Capture(TEXT("TaskAfter"), {});
}

/** Edit a heading in source mode while the inserted image and Mermaid fence are still in the draft. */
bool FMDHarborShowcaseCapture::Source()
{
	using EMode = SMDHarborWorkspace::EMode;
	const TSharedPtr<SMDHarborWorkspace> Workspace = Hub->SheetEditor;
	const FString Heading = bJapanese ? TEXT("## 点灯の流れ") : TEXT("## Lighting the beacon");
	Workspace->Switch(EMode::Source);
	const int32 Start = Workspace->Display.Find(Heading, ESearchCase::CaseSensitive);
	const int32 Fence = Workspace->Display.Find(TEXT("```mermaid"), ESearchCase::CaseSensitive);
	if (!Workspace->SourceBox || Start == INDEX_NONE || Fence <= Start || !Workspace->Display.Contains(TEXT(".png")))
	{
		return false;
	}
	Workspace->SelectSource(Fence, Fence + 10, true);
	if (!Capture(TEXT("Raw"), {}))
	{
		return false;
	}
	Workspace->SelectSource(Start + Heading.Len(), Start + Heading.Len(), true);
	const FString Pieces[] = {TEXT(" · "), TEXT("550"), TEXT(" cm")};
	for (int32 Part = 0; Part < UE_ARRAY_COUNT(Pieces); ++Part)
	{
		Workspace->SourceBox->InsertTextAtCursor(Pieces[Part]);
		if (!Capture(FString::Printf(TEXT("Raw%d"), Part), {}))
		{
			return false;
		}
	}
	const FString Updated = Heading + TEXT(" · 550 cm");
	if (!Workspace->GetMarkdownText().Contains(Updated))
	{
		return false;
	}
	Workspace->Switch(EMode::Blocks);
	return Workspace->Blocks && Workspace->Blocks->GetMarkdownText().Contains(Updated);
}

/** Edit one trial sheet, using the ordinary staging path in place of the operating system picker. */
bool FMDHarborShowcaseCapture::Edit()
{
	if (!AddExample())
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("Showcase could not extend the table and complete a checklist item."));
		return false;
	}
	return BeginMember(false);
}

/** Enter the new section in the live document without a separate file dialog. */
bool FMDHarborShowcaseCapture::AddContent()
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	if (!Insert(3, TEXT("/h2"), TEXT("Heading")))
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("Showcase could not insert a heading from the slash menu."));
		return false;
	}
	const TSharedPtr<SMDHarborTextBox> Title = Editor->ProseBox({3, INDEX_NONE, 0});
	if (!Title || !Editor->SelectProse({3, INDEX_NONE, 0}, {3, INDEX_NONE, 0}))
	{
		return false;
	}
	const FString Heading = bJapanese ? TEXT("点灯の流れ") : TEXT("Lighting the beacon");
	for (int32 Part = 0; Part < 5; ++Part)
	{
		const int32 Start = Heading.Len() * Part / 5;
		Title->InsertTextAtCursor(Heading.Mid(Start, Heading.Len() * (Part + 1) / 5 - Start));
		if (!Capture(FString::Printf(TEXT("Heading%02d"), Part + 1), {}))
		{
			return false;
		}
	}
	// Supply a reviewed public illustration to the same import and draft confirmation logic as the picker.
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("MDHarborDocs/Skyloom/Attachments/Islands.png"));
	const FOnMDHarborImageInsertRequested Original = Editor->OnImageInsertRequested;
	Editor->OnImageInsertRequested = FOnMDHarborImageInsertRequested::CreateLambda([this, File]()
	{
		return Hub->ImportImageFilesForMarkdown({File});
	});
	const bool bInserted = Insert(4, TEXT("/image"), TEXT("Image"));
	Editor->OnImageInsertRequested = Original;
	if (!bInserted || !Editor->Blocks.IsValidIndex(4) || Editor->Blocks[4].Type != EMDHarborMarkdownBlockType::Image)
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("Showcase could not stage the published map image."));
		return false;
	}
	return true;
}

/** Wait for the deferred image cache to replace its placeholder. */
bool FMDHarborShowcaseCapture::ImageReady() const
{
	const TSharedPtr<FMDHarborImageView> Image = Hub->SheetEditor->Blocks->ImageFrames.FindRef(4).Pin();
	return Image && Image->bRaster;
}

/** Use the same image size and code entry commands as the visual editor. */
bool FMDHarborShowcaseCapture::EditDiagram()
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	if (!Capture(TEXT("ImageFull"), {}))
	{
		return false;
	}
	Editor->SelectSingleBlock(4);
	const TSharedPtr<FMDHarborImageView> Image = Editor->ImageFrames.FindRef(4).Pin();
	if (!Image || !Image->bRaster || !Capture(TEXT("ImageSelected"), {}))
	{
		return false;
	}
	const FVector2D Reference = Image->ScaleReference();
	const FString BeforeDrag = Editor->GetMarkdownText();
	constexpr int32 Steps = 24;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const double Fraction = FMath::SmoothStep(0., 1., double(Step) / Steps);
		Editor->ResizeImage(4, Reference, {-Reference.X * .5 * Fraction, 0.}, false, Image->Available());
		if (!Capture(FString::Printf(TEXT("Drag%02d"), Step), {}) || Editor->GetMarkdownText() != BeforeDrag)
		{
			return false;
		}
	}
	Editor->ResizeImage(4, Reference, {-Reference.X * .5, 0.}, true, Image->Available());
	if (Editor->ImageWidth(4) != 50 || Editor->GetMarkdownText() == BeforeDrag || !Capture(TEXT("ImageHalf"), {}) || !Insert(4, TEXT("/mermaid"), TEXT("Diagram")) || !Diagram(0, 2))
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("Showcase could not enter a Mermaid diagram."));
		return false;
	}
	return true;
}

/** Capture a partial flowchart before typing the next outcome into the same editable block. */
bool FMDHarborShowcaseCapture::ExtendDiagram(int32 Line)
{
	if (Line != 2 && Line != 3)
	{
		return false;
	}
	PreviousRevision = LastDiagram;
	return Capture(Line == 2 ? TEXT("FlowDecision") : TEXT("FlowYes"), {}) && Diagram(Line, Line + 1);
}

/** Require an acknowledged revision from a visible renderer before each final capture. */
bool FMDHarborShowcaseCapture::Ready(const TSharedPtr<SWidget>& Preview) const
{
	const double Now = FPlatformTime::Seconds();
	if (Now < NextFrameCheck)
	{
		return false;
	}
	NextFrameCheck = Now + .1;
	uint32 Surface = 0;
	if (MDHarborShowcasePrivate::HasRenderedDiagram(Preview ? Preview.ToSharedRef() : StaticCastSharedRef<SWidget>(Hub), Surface) && (!PreviousRevision || *PreviousRevision != Surface))
	{
		PreviousRevision.Reset();
		LastDiagram = Surface;
		FrameChecks = 0;
		return true;
	}
	if (++FrameChecks == 60)
	{
		Capture(TEXT("DiagramTimeout"), {});
	}
	return false;
}

/** Check the actual block geometry after both the image and diagram have displaced the reference. */
bool FMDHarborShowcaseCapture::AssetVisible() const
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	const int32 Index = Editor->JumpHighlightBlockIndex;
	if (!Editor->BlockList || !Editor->BlockWidgetsByIndex.IsValidIndex(Index))
	{
		return false;
	}
	const TSharedPtr<SWidget> Block = Editor->BlockWidgetsByIndex[Index].Pin();
	if (!Block)
	{
		return false;
	}
	const FGeometry& Area = Editor->BlockList->GetCachedGeometry();
	const FGeometry& Target = Block->GetCachedGeometry();
	const float Top = Area.AbsoluteToLocal(Target.GetAbsolutePosition()).Y;
	const float Height = Target.GetLocalSize().Y;
	return Height > 0.f && Top >= -1.f && Top + Height <= Area.GetLocalSize().Y + 1.f;
}

/** Select the real data asset in Unreal's asset picker without opening another project's browser. */
bool FMDHarborShowcaseCapture::ShowAsset()
{
	const FAssetData Asset = MDHarborShowcasePrivate::Tuning();
	if (!Asset.IsValid())
	{
		return false;
	}
	FAssetPickerConfig Options;
	// PackagePaths in an asset picker are virtual Content Browser roots and can include /All.
	// Match the exact package through the asset registry filter regardless of the user's root view.
	Options.Filter.PackageNames.Add(Asset.PackageName);
	Options.bCanShowClasses = false;
	for (const TCHAR* Neighbor : {
		TEXT("Materials/M_Firefly"), TEXT("Materials/M_Horizon"), TEXT("Materials/M_Sunwash"),
		TEXT("Meshes/SM_ApricotTree"), TEXT("Meshes/SM_Bramble"), TEXT("Meshes/SM_Cascade"),
		TEXT("Meshes/SM_Chevron"), TEXT("Meshes/SM_Compass"), TEXT("Meshes/SM_Courier"),
		TEXT("Meshes/SM_CourierLamps"), TEXT("Meshes/SM_Cumulus"), TEXT("Meshes/SM_Cypress"),
		TEXT("Meshes/SM_Daisies"), TEXT("Meshes/SM_Daylight"), TEXT("Meshes/SM_Flag"),
		TEXT("Meshes/SM_FloatingGarden"), TEXT("Meshes/SM_GateLocked"), TEXT("Meshes/SM_GateOpen")})
	{
		Options.Filter.PackageNames.Add(FName(*(FString(TEXT("/Game/Skyloom/")) + Neighbor)));
	}
	Options.InitialAssetSelection = Asset;
	Options.GetCurrentSelectionDelegates.Add(&Selection);
	Options.SyncToAssetsDelegates.Add(&SyncSelection);
	Options.InitialAssetViewType = EAssetViewType::Tile;
	Options.bFocusSearchBoxWhenOpened = false;
	Options.bAllowNullSelection = false;
	FContentBrowserModule& Browser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	AssetWindow = SNew(MDHarborShowcasePrivate::SAssetCaptureWindow).ClientSize(FVector2f(1200.f, 640.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(60.f, 40.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)
		[
			Browser.Get().CreateAssetPicker(Options)
		];
	FSlateApplication::Get().AddWindow(AssetWindow.ToSharedRef());
	MDHarborRenderTests::Draw(AssetWindow.ToSharedRef(), {}, {});
	SyncSelection.ExecuteIfBound({Asset});
	FrameChecks = 0;
	NextFrameCheck = 0.;
	return true;
}

/** Read the same selection the Content Browser will pass to its extenders. */
bool FMDHarborShowcaseCapture::SelectionReady() const
{
	if (!Selection.IsBound())
	{
		return false;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextFrameCheck)
	{
		return false;
	}
	NextFrameCheck = Now + .08;
	// An offscreen asset view receives its filtering ticks only when the window is drawn.
	MDHarborRenderTests::Draw(AssetWindow.ToSharedRef(), {}, {});
	++FrameChecks;
	const TArray<FAssetData> Assets = Selection.Execute();
	const FAssetData Asset = MDHarborShowcasePrivate::Tuning();
	if (Assets.Num() == 1 && Assets[0].GetSoftObjectPath() == Asset.GetSoftObjectPath())
	{
		// Allow the real thumbnail pool a few render ticks to fill the surrounding asset tiles.
		return FrameChecks >= 5;
	}
	if (FrameChecks == 4 || FrameChecks == 12)
	{
		SyncSelection.ExecuteIfBound({Asset});
	}
	if (FrameChecks == 40)
	{
		Capture(TEXT("SelectionTimeout"), AssetWindow);
		UE_LOG(LogMDHarborTests, Error, TEXT("Asset view did not select the tuning object. Selected %d assets."), Assets.Num());
		return true;
	}
	return false;
}

/** Open the real related-document submenu and activate its matching property occurrence. */
bool FMDHarborShowcaseCapture::JumpToDocument(const FString& Sheet, const FString& Target)
{
	if (!AssetWindow || !Selection.IsBound() || Selection.Execute().Num() != 1 || !Capture(TEXT("AssetPicker"), AssetWindow))
	{
		return false;
	}
	const FAssetData Asset = MDHarborShowcasePrivate::Tuning();
	const TArray<FMDHarborAssetHit> Hits = Hub->FindAssetReferences({Asset.GetSoftObjectPath().ToString()});
	const FMDHarborAssetHit* Hit = Hits.FindByPredicate([&Sheet, &Target](const FMDHarborAssetHit& Entry)
	{
		return Entry.SpecId == TEXT("Review") && Entry.SheetId == Sheet && Entry.Target == Target;
	});
	if (!Hit)
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("No backlink found for the selected tuning property."));
		return false;
	}

	FSlateApplication& Slate = FSlateApplication::Get();
	const TSharedRef<FMDHarborAssetMenu> Actions = MakeShared<FMDHarborAssetMenu>(Selection.Execute(), Service,
		[Window = Hub](FMDHarborAssetMenu::EWindow) { return TSharedPtr<SMDHarborWindow>(Window); });
	FMenuBuilder Builder(true, nullptr);
	Actions->Extend(Builder);
	const TSharedRef<SWidget> ActionsWidget = Builder.MakeWidget();
	const TSharedPtr<IMenu> Parent = Slate.PushMenu(AssetWindow.ToSharedRef(), FWidgetPath(), ActionsWidget,
		FVector2f(210.f, 168.f), FPopupTransitionEffect::ContextMenu, false, FVector2f::ZeroVector, EPopupMethod::UseCurrentWindow);
	if (!Parent || !Capture(TEXT("AssetActions"), AssetWindow))
	{
		return false;
	}
	const TSharedPtr<SMenuAnchor> Anchor = MDHarborTestControls::FindControl<SMenuAnchor>(ActionsWidget, NAME_None, TEXT("SMenuAnchor"));
	if (!Anchor)
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("Content Browser did not create a related-document anchor."));
		return false;
	}
	Anchor->SetIsOpen(true, false);
	if (!Capture(TEXT("AssetReferences"), AssetWindow))
	{
		return false;
	}
	const TSharedPtr<SButton> Button = MDHarborShowcasePrivate::RelatedButton(AssetWindow.ToSharedRef(), Hit->SheetTitle, Hit->Label);
	if (!Button)
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("The live related-document menu did not contain the expected occurrence."));
		return false;
	}
	Button->SimulateClick();
	Slate.DismissAllMenus();
	AssetWindow->SetContent(SNullWidget::NullWidget);
	Slate.DestroyWindowImmediately(AssetWindow.ToSharedRef());
	AssetWindow.Reset();
	return Hub->CurrentSheetId == Sheet && Hub->SavedSheetMarkdown.Contains(Target);
}

#endif // WITH_DEV_AUTOMATION_TESTS
