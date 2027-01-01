/** @file Personal editor options and the installed extension list for the current project. */
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "Extensions/Optional/MDHarborMermaidRuntime.h"
#include "Markdown/MDHarborMermaid.h"
#include "ISettingsModule.h"
#include "Modules/ModuleManager.h"
#include "Settings/MDHarborCodeBlockSettings.h"
#include "Settings/MDHarborEditorSettings.h"
#include "UI/Preferences/SMDHarborAppearance.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborPreferences"

namespace MDHarborPreferencesPrivate
{
	/** Skip unavailable subtrees, including actions belonging to a disabled provider. */
	static TSharedPtr<SWidget> FindControl(const TSharedRef<SWidget>& Widget, FName Tag)
	{
		if (!Widget->GetVisibility().IsVisible() || !Widget->IsEnabled())
		{
			return {};
		}
		if (Widget->GetTag() == Tag && Widget->SupportsKeyboardFocus())
		{
			return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (TSharedPtr<SWidget> Found = FindControl(Children->GetChildAt(Index), Tag))
			{
				return Found;
			}
		}
		return {};
	}

	/** Use one scale and contrast for every explanatory paragraph. */
	static TSharedRef<SWidget> Hint(FText Text)
	{
		return SNew(STextBlock).Text(MoveTemp(Text)).AutoWrapText(true)
			.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted).LineHeightPercentage(MDHarborTextMetrics::LineHeight(125));
	}

	/** Keep section headers separate from the extension titles. */
	static TSharedRef<SWidget> Heading(FText Label)
	{
		return SNew(STextBlock).Text(MoveTemp(Label)).Font(MDHarborStyle::Font(14, true))
			.ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true);
	}

	/** Give the switch a visible word and a glyph in addition to the selection color. */
	static TSharedRef<SWidget> Switch(bool bEnabled, FName Tag, FText Tip, FOnClicked Click)
	{
		return SNew(SMDHarborButton).Tag(Tag).Tone(EMDHarborTone::Neutral)
			.Selected(bEnabled).OnClicked(MoveTemp(Click)).ToolTipText(MoveTemp(Tip))
			.Text(bEnabled ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"))
			.Icon(bEnabled ? EMDHarborIcon::Check : EMDHarborIcon::Minus).ContentPadding(FMargin(12, 7));
	}
}

/** Use a wrapping tab strip so translated labels remain visible in a narrow window. */
TSharedRef<SWidget> SMDHarborPreferences::BuildNavigation()
{
	using EIcon = EMDHarborIcon;
	const TSharedRef<SWrapBox> Strip = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5.f, 5.f));
	const auto Add = [this, Strip](int32 Page, FName ControlTag, EIcon Glyph, FText Label)
	{
		Strip->AddSlot()
		[
			SNew(SMDHarborButton).Tag(ControlTag).Icon(Glyph).Text(Label).ContentPadding(FMargin(12, 7))
			.Selected_Lambda([this, Page]() { return SelectedPage == Page; })
			.OnClicked_Lambda([this, Page]()
			{
				SelectedPage = Page;
				if (SettingsScroll)
				{
					SettingsScroll->ScrollToStart();
				}
				return FReply::Handled();
			})
		];
	};
	Add(0, TEXT("MDHarbor.Settings.General"), EIcon::Settings, LOCTEXT("General", "General and extensions"));
	Add(1, TEXT("MDHarbor.Settings.Appearance"), EIcon::Image, LOCTEXT("Appearance", "Appearance"));
	Add(2, TEXT("MDHarbor.Settings.Skills"), EIcon::Code, LOCTEXT("Skills", "AI skills"));
	Add(3, TEXT("MDHarbor.Settings.Shortcuts"), EIcon::Book, LOCTEXT("Shortcuts", "Shortcuts"));
	Add(4, TEXT("MDHarbor.Settings.Project"), EIcon::Folder, LOCTEXT("Project", "Project settings"));
	return Strip;
}

/** Clarify the scope before navigating to a page that edits shared configuration. */
TSharedRef<SWidget> SMDHarborPreferences::BuildProjectSettings()
{
	using namespace MDHarborPreferencesPrivate;
	const TSharedRef<SVerticalBox> Sections = SNew(SVerticalBox);
	Sections->AddSlot().AutoHeight()[Hint(LOCTEXT("ProjectScope", "These pages open Project Settings under Plugins. Changes can affect everyone on the project."))];
	const auto Add = [Sections](const UDeveloperSettings* Page, EMDHarborIcon Glyph)
	{
		Sections->AddSlot().AutoHeight().Padding(0, 18, 0, 6).HAlign(HAlign_Left)
		[
			SNew(SMDHarborButton).Icon(Glyph).Tone(EMDHarborTone::Neutral)
			.Text(Page->GetSectionText())
			.OnClicked_Lambda([Container = Page->GetContainerName(), Category = Page->GetCategoryName(), Section = Page->GetSectionName()]()
			{
				if (ISettingsModule* Settings = FModuleManager::LoadModulePtr<ISettingsModule>("Settings"))
				{
					Settings->ShowViewer(Container, Category, Section);
				}
				return FReply::Handled();
			})
		];
		Sections->AddSlot().AutoHeight()[Hint(Page->GetSectionDescription())];
	};
	Add(GetDefault<UMDHarborCodeBlockSettings>(), EMDHarborIcon::Code);
	Add(GetDefault<UMDHarborEditorSettings>(), EMDHarborIcon::Settings);
	return Sections;
}

/** Preserve the header and scroll position while only the controls inside the page change. */
void SMDHarborPreferences::Construct(const FArguments& Args)
{
	using namespace MDHarborPreferencesPrivate;
	namespace Style = MDHarborStyle;
	SetTag(TEXT("MDHarbor.PreferencesPage"));
	bAutoReload = Args._AutoReload;
	bCheckOnOpen = Args._CheckOnOpen;
	CheckOnOpenChanged = Args._OnCheckOnOpenChanged;
	bRememberExtensions = Args._RememberExtensions;
	ReloadChanged = Args._OnReloadChanged;
	Runtime = FMDHarborMermaidRuntime::Acquire();
	Runtime->OnChanged.AddSP(this, &SMDHarborPreferences::RebuildCards);
	FMDHarborExtensions::OnChanged().AddSP(this, &SMDHarborPreferences::HandleExtensionChanged);

	ChildSlot
	[
		SNew(SBorder).Padding(0.f).BorderImage(Style::Solid()).BorderBackgroundColor(Style::Canvas)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).Padding(12.f, 9.f).BorderImage(Style::Solid()).BorderBackgroundColor(Style::Header)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SMDHarborButton).Tag(TEXT("MDHarbor.ClosePreferences")).Icon(EMDHarborIcon::Back)
						.Text(LOCTEXT("Back", "Back")).ToolTipText(LOCTEXT("BackTip", "Return to the document (Esc)"))
						.OnClicked(Args._OnClose)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(14, 0)
					[Heading(LOCTEXT("Title", "Preferences"))]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(14, 8)[BuildNavigation()]
			+ SVerticalBox::Slot().AutoHeight()[Style::Rule()]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(SettingsScroll, SScrollBox)
				+ SScrollBox::Slot().HAlign(HAlign_Center).Padding(22, 18, 22, 36)
				[
					SNew(SBox).WidthOverride_Lambda([this]()
					{
						const float Width = GetCachedGeometry().GetLocalSize().X;
						return FOptionalSize(Width > 0.f ? FMath::Clamp(Width - 60.f, 160.f, 760.f) : 760.f);
					})
					[
						SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]() { return SelectedPage; })
						+ SWidgetSwitcher::Slot()
						[SAssignNew(Cards, SBorder).BorderImage(Style::Solid()).BorderBackgroundColor(Style::Canvas).Padding(0.f)]
						+ SWidgetSwitcher::Slot()
						[SNew(SMDHarborAppearance).Remember(bRememberExtensions).OnApply(Args._OnClose)]
						+ SWidgetSwitcher::Slot()[BuildSkills()]
						+ SWidgetSwitcher::Slot()[Args._ShortcutGuide.IsValid() ? Args._ShortcutGuide.ToSharedRef() : SNullWidget::NullWidget]
						+ SWidgetSwitcher::Slot()[BuildProjectSettings()]
					]
				]
			]
		]
	];
	RebuildCards();
}

/** Refresh metadata when other modules register, unregister or change availability. */
void SMDHarborPreferences::HandleExtensionChanged(FName)
{
	RebuildCards();
}

/** Only the subtree being replaced owns a focus request. Other tabs may have identical tags. */
TOptional<FName> SMDHarborPreferences::CaptureCardFocus(const TSharedPtr<SWidget>& Focus) const
{
	FName FocusTag = NAME_None;
	for (TSharedPtr<SWidget> Widget = Focus; Widget; Widget = Widget->GetParentWidget())
	{
		if (Widget.Get() == Cards.Get())
		{
			return FocusTag;
		}
		if (FocusTag.IsNone() && Widget->SupportsKeyboardFocus())
		{
			FocusTag = Widget->GetTag();
		}
	}
	return {};
}

/** Unloaded actions or a finished installer can remove the focused button between builds. */
TSharedPtr<SWidget> SMDHarborPreferences::ResolveCardFocus(const TOptional<FName>& FocusTag)
{
	if (!FocusTag.IsSet())
	{
		return {};
	}
	if (!FocusTag.GetValue().IsNone())
	{
		if (TSharedPtr<SWidget> Found = MDHarborPreferencesPrivate::FindControl(Cards.ToSharedRef(), FocusTag.GetValue()))
		{
			return Found;
		}
	}
	return AsShared();
}

/** The general card and extension catalog share the same layout on wide and narrow docks. */
void SMDHarborPreferences::RebuildCards()
{
	using namespace MDHarborPreferencesPrivate;
	namespace Style = MDHarborStyle;
	const TSharedRef<SVerticalBox> Stack = SNew(SVerticalBox);
	Stack->AddSlot().AutoHeight()[Hint(LOCTEXT("Scope", "These choices are saved for you in this project. They do not change shared documents."))];
	Stack->AddSlot().AutoHeight().Padding(0, 15, 0, 8)[Heading(LOCTEXT("Documents", "Documents"))];
	const auto AddDocumentSetting = [&Stack](FName ControlTag, const FText& Label, const FText& Tip, bool bEnabled, FOnClicked Toggle)
	{
		Stack->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SBorder).BorderImage(Style::Card()).Padding(16.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0, 0, 14, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(Style::Font(11, true)).AutoWrapText(true).ColorAndOpacity(Style::Text).Text(Label)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
					[Hint(Tip)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[Switch(bEnabled, ControlTag, Label, MoveTemp(Toggle))]
			]
		];
	};
	AddDocumentSetting(TEXT("MDHarbor.AutoReload"), LOCTEXT("AutoReload", "Reload external changes automatically"),
		LOCTEXT("AutoReloadTip", "Update the reading view when files change. During an edit, compare versions before saving. F5 always checks the disk."),
		bAutoReload, FOnClicked::CreateSP(this, &SMDHarborPreferences::ToggleReload));
	AddDocumentSetting(TEXT("MDHarbor.CheckOnOpen"), LOCTEXT("CheckOnOpen", "Check for updates when opening a sheet"),
		LOCTEXT("CheckOnOpenTip", "Check the connected provider without syncing files. Git compares against the last fetched upstream."),
		bCheckOnOpen, FOnClicked::CreateSP(this, &SMDHarborPreferences::ToggleCheckOnOpen));
	Stack->AddSlot().AutoHeight().Padding(0, 24, 0, 8)[Heading(LOCTEXT("Extensions", "Extensions"))];
	for (const FMDHarborExtensionInfo& Item : FMDHarborExtensions::List())
	{
		Stack->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[BuildCard(Item)];
	}
	// A check may finish after the user has switched tabs. Preserve only focus owned by these cards.
	const TSharedPtr<SWidget> Previous = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetKeyboardFocusedWidget() : TSharedPtr<SWidget>();
	const TOptional<FName> FocusTag = CaptureCardFocus(Previous);
	Cards->SetContent(Stack);
	if (!FocusTag.IsSet() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	// Respect focus changes triggered by the outgoing subtree. No deferred action can steal it later.
	FSlateApplication& Slate = FSlateApplication::Get();
	const TSharedPtr<SWidget> Current = Slate.GetKeyboardFocusedWidget();
	if (Current && Current != Previous)
	{
		return;
	}
	const TSharedPtr<SWidget> Target = ResolveCardFocus(FocusTag);
	if (!Slate.SetKeyboardFocus(Target, EFocusCause::SetDirectly) && Target.Get() != this)
	{
		Slate.SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
	}
}

/** Use stable IDs for interaction and translated titles for display. No client widget crosses this boundary. */
TSharedRef<SWidget> SMDHarborPreferences::BuildCard(const FMDHarborExtensionInfo& Info)
{
	using namespace MDHarborPreferencesPrivate;
	namespace Style = MDHarborStyle;
	const TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
	const FName SwitchTag(*(FString(TEXT("MDHarbor.Toggle.")) + Info.Id.ToString()));
	Card->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0, 0, 14, 0)
		[
			SNew(STextBlock).Font(Style::Font(12, true)).AutoWrapText(true).ColorAndOpacity(Style::Text)
			.Text(Info.DisplayName).ToolTipText(FText::FromName(Info.Id))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Switch(Info.bEnabled, SwitchTag, Info.DisplayName, FOnClicked::CreateSP(this, &SMDHarborPreferences::ToggleExtension, Info.Id))
		]
	];
	if (!Info.Description.IsEmpty())
	{
		Card->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[Hint(Info.Description)];
	}
	if (Info.Id == MDHarborMermaid::ExtensionId)
	{
		Card->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[BuildMermaidSetup()];
	}
	else
	{
		TArray<FString> Features = Info.Commands;
		Features.Append(Info.Languages);
		if (Info.bTransforms)
		{
			Features.Add(LOCTEXT("Transfers", "Import and export").ToString());
		}
		if (!Features.IsEmpty())
		{
			Card->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Hint(FText::FromString(FString::Join(Features, TEXT("   ·   "))))];
		}
	}
	// Keep all callback ownership in the registry. A stale button carries only a revocable ticket.
	for (const FMDHarborActionInfo& Action : Info.Actions)
	{
		const FName ActionTag(*(FString(TEXT("MDHarbor.Action.")) + Info.Id.ToString() + TEXT(".") + Action.Id.ToString()));
		Card->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 9, 0, 0)
		[
			SNew(SMDHarborButton).Tag(ActionTag).Text(Action.Label).ToolTipText(Action.Description).IsEnabled(Info.bEnabled)
			.OnClicked_Lambda([Action]()
			{
				FMDHarborExtensions::InvokeAction(Action);
				return FReply::Handled();
			})
		];
	}
	return SNew(SBorder).BorderImage(Style::Card()).Padding(16.f)[Card];
}

/** The outer workspace owns the watcher and persists the preference. */
FReply SMDHarborPreferences::ToggleReload()
{
	bAutoReload = !bAutoReload;
	ReloadChanged.ExecuteIfBound(bAutoReload);
	RebuildCards();
	return FReply::Handled();
}

/** Update only the passive status preference. The explicit check remains available. */
FReply SMDHarborPreferences::ToggleCheckOnOpen()
{
	bCheckOnOpen = !bCheckOnOpen;
	CheckOnOpenChanged.ExecuteIfBound(bCheckOnOpen);
	RebuildCards();
	return FReply::Handled();
}

/** The registry broadcasts once the previews, commands and transfer stages have switched together. */
FReply SMDHarborPreferences::ToggleExtension(FName Id)
{
	FMDHarborExtensions::SetEnabled(Id, !FMDHarborExtensions::IsEnabled(Id), bRememberExtensions);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
