/** @file SMDHarborSkills.cpp
 * Independent review and application controls for every bundled AI skill.
 */
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "Settings/Skills/MDHarborSkillMonitor.h"
#include "Settings/Skills/MDHarborSkillPlan.h"
#include "Storage/Loading/MDHarborReadQueue.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborSkills"

/** A preferences page with one independent card per skill and one shared review operation. */
class SMDHarborSkillSetup final : public SCompoundWidget
{
	using FPlan = FMDHarborSkillPlan;
	using EClient = FPlan::EClient;
	using ESkill = FPlan::ESkill;
	using EStatus = FPlan::EStatus;
	using EResult = FPlan::EResult;
	using EIcon = EMDHarborIcon;
public:
	SLATE_BEGIN_ARGS(SMDHarborSkillSetup) : _Remember(true) {}
		/** Verification views can change the switch without persisting user preferences. */
		SLATE_ARGUMENT(bool, Remember)
	SLATE_END_ARGS()

	/** Build a read-only initial view. Only an explicit review can enable installation. */
	void Construct(const FArguments& Args)
	{
		namespace Style = MDHarborStyle;
		bRemember = Args._Remember;
		bStartup = FMDHarborSkillMonitor::IsEnabled();

		const TSharedRef<SVerticalBox> Cards = SNew(SVerticalBox);
		for (ESkill Skill : FPlan::Skills())
		{
			Cards->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[SkillCard(Skill)];
		}

		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("Title", "AI skills for this project")).AutoWrapText(true)
				.Font(Style::Font(14, true)).ColorAndOpacity(Style::Text)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 14)
			[
				Note(LOCTEXT("Scope", "Choose a skill and an assistant. Only this project’s files can change. Local edits are protected."))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0, 0, 12, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("Startup", "Notify me about skill updates when the editor starts"))
					.Font(Style::Font(10, true)).ColorAndOpacity(Style::Text).AutoWrapText(true)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Skills.Startup"))
					.Selected_Lambda([this]() { return bStartup; })
					.Icon_Lambda([this]() { return bStartup ? EIcon::Check : EIcon::Minus; })
					.Text_Lambda([this]()
					{
						return bStartup ? NSLOCTEXT("MDHarborPreferences", "On", "On")
							: NSLOCTEXT("MDHarborPreferences", "Off", "Off");
					})
					.OnClicked(this, &SMDHarborSkillSetup::ToggleStartup)
					.Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(12, 7))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 14)
			[
				Note(LOCTEXT("Local", "Checks installed skills against the plugin on this computer. Nothing is downloaded or installed automatically."))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Skills.Check")).Text(LOCTEXT("Check", "Check status"))
				.Icon(EIcon::Refresh).Tone(EMDHarborTone::Primary).ContentPadding(FMargin(10, 7))
				.IsEnabled_Lambda([this]() { return !Requests.HasWork(); })
				.OnClicked(this, &SMDHarborSkillSetup::CheckNow)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 14)
			[
				SNew(STextBlock).Text(this, &SMDHarborSkillSetup::Summary).AutoWrapText(true)
				.Font(Style::Font(10, true)).ColorAndOpacity(Style::Text).LineHeightPercentage(MDHarborTextMetrics::LineHeight(125))
			]
			+ SVerticalBox::Slot().AutoHeight()[Cards]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Note(LOCTEXT("Guide", "Start a new assistant session after applying changes. See Skills.md for manual setup."))
			]
		];
	}

	/** Refresh the review after an explicit check or notification click. */
	FReply CheckNow()
	{
		if (!Requests.HasWork())
		{
			ActiveSkill = ESkill::Count;
			Requests.Submit([Project = FPlan::ProjectRoot()](const std::atomic<bool>& Cancelled)
			{
				return FPlan::Inspect(Project, Cancelled);
			});
			RegisterActiveTimer(.08f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborSkillSetup::Poll));
		}
		return FReply::Handled();
	}

private:
	/** Return a concise explanation using the preferences page's text style. */
	static TSharedRef<SWidget> Note(FText Message)
	{
		return SNew(STextBlock).Text(MoveTemp(Message)).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(125))
			.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted);
	}

	/** Describe when the assistant should use the selected skill. */
	static FText Description(ESkill Skill)
	{
		switch (Skill)
		{
		case ESkill::Import: return LOCTEXT("Import", "Prepare Markdown and preview new documents or sheets before importing.");
		case ESkill::Export: return LOCTEXT("Export", "Export published Markdown and check which attachments to include.");
		case ESkill::Mcp: return LOCTEXT("Mcp", "Connect to Unreal MCP and rehearse edits in an isolated session.");
		case ESkill::References: return LOCTEXT("References", "Find assets, C++ members and Blueprint pins. Verify links in both directions.");
		default: return FText::GetEmpty();
		}
	}

	/** Explain whether the assistant's files are current or need attention. */
	static FText Label(EStatus State)
	{
		switch (State)
		{
		case EStatus::Create: return LOCTEXT("Create", "New file");
		case EStatus::Update: return LOCTEXT("Update", "Update an earlier release");
		case EStatus::Unchanged: return LOCTEXT("Current", "Up to date");
		case EStatus::Conflict: return LOCTEXT("Conflict", "Local changes protected. Compare and merge manually.");
		case EStatus::Package: return LOCTEXT("Package", "Plugin copy missing or unrecognized. Check the installation.");
		case EStatus::Blocked: return LOCTEXT("Blocked", "Check file permissions, links, size and UTF-8 encoding.");
		default: return LOCTEXT("Pending", "Not checked");
		}
	}

	/** Return a theme color for the status label. */
	static FSlateColor Ink(EStatus State)
	{
		namespace Style = MDHarborStyle;
		switch (State)
		{
		case EStatus::Create:
		case EStatus::Update: return Style::Accent;
		case EStatus::Unchanged: return Style::Saved;
		case EStatus::Conflict: return Style::Draft;
		case EStatus::Package:
		case EStatus::Blocked: return Style::Danger;
		default: return Style::Muted;
		}
	}

	/** Identify each action independently of its localized text. */
	static FName ControlTag(ESkill Skill, const TCHAR* Action)
	{
		return FName(*FString::Printf(TEXT("MDHarbor.Skills.%s.%s"), FPlan::Id(Skill), Action));
	}

	/** Present one skill, two client states and the available actions in a single card. */
	TSharedRef<SWidget> SkillCard(ESkill Skill)
	{
		namespace Style = MDHarborStyle;
		const TSharedRef<SWrapBox> Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
		Actions->AddSlot()[Action(Skill, EClient::Codex, TEXT("Codex"), LOCTEXT("Codex", "Apply to Codex"))];
		Actions->AddSlot()[Action(Skill, EClient::Claude, TEXT("Claude"), LOCTEXT("Claude", "Apply to Claude Code"))];
		Actions->AddSlot()[Action(Skill, EClient::Both, TEXT("Both"), LOCTEXT("Both", "Apply to both"))];
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Tag(ControlTag(Skill, TEXT("Files")))
			.Text(LOCTEXT("Files", "Files")).Icon(EIcon::Folder)
			.Selected_Lambda([this, Skill]() { return Expanded == Skill; })
			.OnClicked_Lambda([this, Skill]()
			{
				Expanded = Expanded == Skill ? ESkill::Count : Skill;
				return FReply::Handled();
			})
		];

		return SNew(SBorder).Tag(ControlTag(Skill, TEXT("Card"))).BorderImage(Style::Card()).Padding(14, 12)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::AsCultureInvariant(FPlan::Id(Skill)))
				.Font(Style::Font(12, true)).ColorAndOpacity(Style::Text).AutoWrapText(true)
				.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 8)[Note(Description(Skill))]
			+ SVerticalBox::Slot().AutoHeight()[ClientState(Skill, EClient::Codex, TEXT("Codex"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 8)[ClientState(Skill, EClient::Claude, TEXT("Claude Code"))]
			+ SVerticalBox::Slot().AutoHeight()[Actions]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text_Lambda([this, Skill]() { return FileDetails(Skill); }).Font(Style::Font(9))
				.AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
				.ColorAndOpacity(Style::Muted).Margin(FMargin(0, 8, 0, 0))
				.Visibility_Lambda([this, Skill]() { return Expanded == Skill ? EVisibility::Visible : EVisibility::Collapsed; })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(this, &SMDHarborSkillSetup::Summary).AutoWrapText(true)
				.Font(Style::Font(10)).ColorAndOpacity(Style::Text).Margin(FMargin(0, 8, 0, 0))
				.Visibility_Lambda([this, Skill]() { return ActiveSkill == Skill ? EVisibility::Visible : EVisibility::Collapsed; })
			]
		];
	}

	/** Keep the status format consistent between the summary and individual paths. */
	static FText StatusLine(const FString& Name, EStatus State)
	{
		return FText::Format(LOCTEXT("Status", "{0} · {1}"), FText::AsCultureInvariant(Name), Label(State));
	}

	/** Identify a conflicting file even when other parts of the same skill are current. */
	FText FileDetails(ESkill Skill) const
	{
		if (Skill != Expanded)
		{
			return FText::GetEmpty();
		}
		TArray<FText> Lines;
		for (const FPlan::FFileStatus& File : Plan.FileStatuses(Skill, EClient::Both))
		{
			Lines.Add(StatusLine(File.RelativePath, File.State));
		}
		return FText::Join(INVTEXT("\n"), Lines);
	}

	/** Show the most important client state, including a conflict in a supporting file. */
	TSharedRef<SWidget> ClientState(ESkill Skill, EClient Client, const TCHAR* Name)
	{
		return SNew(STextBlock)
			.Text_Lambda([this, Skill, Client, Name]()
			{
				return StatusLine(Name, Plan.Status(Skill, Client));
			})
			.ColorAndOpacity_Lambda([this, Skill, Client]() { return Ink(Plan.Status(Skill, Client)); })
			.Font(MDHarborStyle::Font(10, true)).AutoWrapText(true);
	}

	/** Offer only explicitly reviewed actions without conflicts. */
	TSharedRef<SWidget> Action(ESkill Skill, EClient Client, const TCHAR* Name, FText Caption)
	{
		return SNew(SMDHarborButton).Tag(ControlTag(Skill, Name)).Text(MoveTemp(Caption)).ContentPadding(FMargin(10, 7))
			.Icon(EIcon::Copy).Tone(EMDHarborTone::Neutral)
			.IsEnabled_Lambda([this, Skill, Client]() { return !Requests.HasWork() && Plan.CanApply(Skill, Client); })
			.OnClicked(this, &SMDHarborSkillSetup::Apply, Skill, Client);
	}

	/** Explain the most recent check or installation without exposing local paths. */
	FText Summary() const
	{
		if (Requests.HasWork())
		{
			return ActiveSkill == ESkill::Count ? LOCTEXT("Checking", "Checking project files…")
				: LOCTEXT("Applying", "Applying and verifying the selected files…");
		}
		switch (Plan.Result())
		{
		case EResult::Checked:
		{
			bool bCurrent = true;
			for (ESkill Skill : FPlan::Skills())
			{
				if (Plan.CanApply(Skill, EClient::Codex) || Plan.CanApply(Skill, EClient::Claude))
				{
					return LOCTEXT("Review", "Review the file list and choose which assistant to update.");
				}
				bCurrent &= Plan.Status(Skill, EClient::Both) == EStatus::Unchanged;
			}
			return bCurrent ? LOCTEXT("AllCurrent", "Both assistants have the latest files.")
				: LOCTEXT("Resolve", "Review the flagged files, then check again.");
		}
		case EResult::Applied: return LOCTEXT("Done", "The selected files were applied and verified.");
		case EResult::Changed: return LOCTEXT("Changed", "Could not confirm the update. Review the refreshed file list before trying again.");
		case EResult::Failed: return LOCTEXT("Failed", "Could not prepare the update. Check permissions and review the files again.");
		case EResult::Unavailable: return LOCTEXT("Unavailable", "Setup requires a local project with one .uproject file and the plugin in Plugins/MDHarbor.");
		default: return LOCTEXT("Start", "Check status to preview changes. Local edits are protected.");
		}
	}

	/** Store the startup setting separately from any installation decisions. */
	FReply ToggleStartup()
	{
		bStartup = !bStartup;
		if (bRemember)
		{
			FMDHarborSkillMonitor::SetEnabled(bStartup);
		}
		return FReply::Handled();
	}

	/** Apply a reviewed skill without allowing concurrent writes from this page. */
	FReply Apply(ESkill Skill, EClient Client)
	{
		if (!Requests.HasWork() && Plan.CanApply(Skill, Client))
		{
			ActiveSkill = Skill;
			Requests.Submit([Previous = Plan, Skill, Client](const std::atomic<bool>& Cancelled)
			{
				return Previous.Apply(Skill, Client, Cancelled);
			});
			RegisterActiveTimer(.08f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborSkillSetup::Poll));
		}
		return FReply::Handled();
	}

	/** Keep the reviewed state available until the next explicit operation. */
	EActiveTimerReturnType Poll(double, float)
	{
		if (Requests.Poll(Plan))
		{
			Invalidate(EInvalidateWidgetReason::Layout);
		}
		return Requests.HasWork() ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
	}

	FPlan Plan;
	ESkill Expanded = ESkill::Count;
	ESkill ActiveSkill = ESkill::Count;
	bool bStartup = true;
	bool bRemember = true;
	TMDHarborReadQueue<FPlan> Requests;
};

/** Build one stable skills page independent of the extension preferences. */
TSharedRef<SWidget> SMDHarborPreferences::BuildSkills()
{
	return SAssignNew(SkillsPage, SMDHarborSkillSetup).Remember(bRememberExtensions);
}

/** Open the skills page and refresh its review following a notification click. */
void SMDHarborPreferences::SelectSkills()
{
	SelectedPage = 2;
	if (SettingsScroll)
	{
		SettingsScroll->ScrollToStart();
	}
	if (SkillsPage)
	{
		SkillsPage->CheckNow();
	}
}

#undef LOCTEXT_NAMESPACE
