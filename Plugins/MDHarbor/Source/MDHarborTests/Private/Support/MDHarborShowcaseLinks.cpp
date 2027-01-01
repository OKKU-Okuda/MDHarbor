/** @file Drive both stages of the real Unreal reference picker in an isolated editor. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborShowcaseCapture.h"

#include "Framework/Application/SlateApplication.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestsLog.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Window/References/SMDHarborReferencePicker.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SWindow.h"

namespace MDHarborShowcaseLinksPrivate
{
	/** Only accept the picker itself, never a link menu still awaiting dismissal. */
	static TSharedPtr<SMDHarborReferencePicker> Find(const TSharedPtr<SWindow>& Window)
	{
		return Window ? MDHarborTestControls::FindControl<SMDHarborReferencePicker>(
			Window.ToSharedRef(), NAME_None, TEXT("SMDHarborReferencePicker")) : nullptr;
	}
}

/** Turn an authored phrase into a property card or a function linked inside the original sentence. */
bool FMDHarborShowcaseCapture::BeginMember(bool bFunction)
{
	using MDHarborTestControls::FindButton;
	const FString Label = bFunction ? TEXT("Function") : TEXT("Property");
	const FString Phrase = bFunction ? (bJapanese ? TEXT("配達ロボのパルス") : TEXT("courier’s pulse"))
		: (bJapanese ? TEXT("パルスの半径") : TEXT("Pulse radius"));
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	const int32 Index = bFunction ? 5 : 4;
	const TSharedPtr<SMDHarborTextBox> Field = Editor->ProseBox({Index, INDEX_NONE, 0});
	const int32 Start = Field ? Field->GetText().ToString().Find(Phrase, ESearchCase::CaseSensitive) : INDEX_NONE;
	if (Start == INDEX_NONE || !Editor->SelectProse({Index, INDEX_NONE, Start}, {Index, INDEX_NONE, Start + Phrase.Len()})
		|| !Capture(Label + TEXT("Selection"), {}) || !Editor->EditInlineLink().IsEventHandled())
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("Could not select the %s label in the trial."), *Label);
		return false;
	}
	const TSharedPtr<SWindow> Window = FSlateApplication::Get().GetVisibleMenuWindow();
	if (!Window || !Capture(Label + TEXT("Dialog"), Window))
	{
		return false;
	}
	if (!bFunction)
	{
		const TSharedPtr<SButton> Card = FindButton(Window.ToSharedRef(), TEXT("MDHarbor.Link.Card"));
		if (!Card || !Card->GetVisibility().IsVisible())
		{
			return false;
		}
		Card->SimulateClick();
		if (!Capture(TEXT("PropertyCard"), Window))
		{
			return false;
		}
	}
	const TSharedPtr<SButton> Reference = FindButton(Window.ToSharedRef(), TEXT("MDHarbor.Link.Reference"));
	if (!Reference || !Reference->GetVisibility().IsVisible())
	{
		return false;
	}
	Reference->SimulateClick();
	return true;
}

/** The picker runs a deferred open so that closing the previous popup cannot also close the new one. */
bool FMDHarborShowcaseCapture::MemberPickerReady() const
{
	return MDHarborShowcaseLinksPrivate::Find(FSlateApplication::Get().GetVisibleMenuWindow()).IsValid();
}

/** Select the owner, filter its reflected members and apply one verified destination to the original selection. */
bool FMDHarborShowcaseCapture::PickMember(bool bFunction)
{
	const TSharedPtr<SWindow> Window = FSlateApplication::Get().GetVisibleMenuWindow();
	const TSharedPtr<SMDHarborReferencePicker> Picker = MDHarborShowcaseLinksPrivate::Find(Window);
	const FString Label = bFunction ? TEXT("Function") : TEXT("Property");
	const FString Asset = bFunction ? TEXT("BP_Courier") : TEXT("DA_RelayTuning");
	const FString Owner = bFunction ? TEXT("/Game/Skyloom/Blueprints/BP_Courier.BP_Courier")
		: TEXT("/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning");
	const FString Member = bFunction ? TEXT("Pulse") : TEXT("PulseRadius");
	const EMDHarborReferenceKind Kind = bFunction ? EMDHarborReferenceKind::Function : EMDHarborReferenceKind::Property;
	const FMDHarborReference Expected{Owner, Kind, Member};
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	if (!Picker || !Picker->Search || Editor->GetMarkdownText().Contains(Expected.Target()))
	{
		return false;
	}

	// Use the same query and row activation as interactive search, without relying on registry result order.
	const auto Choose = [&Picker, &Window, this](const FMDHarborReference& Target, const FString& Name)
	{
		const int32 Index = Picker->Rows.IndexOfByPredicate([&Target](const TSharedPtr<FMDHarborReferenceInfo>& Row)
		{
			return Row && Row->Reference.Matches(Target);
		});
		if (Index == INDEX_NONE)
		{
			UE_LOG(LogMDHarborTests, Error, TEXT("The %s filter returned %d rows without its expected result."), *Name, Picker->Rows.Num());
			return false;
		}
		Picker->Select(Index);
		if (!Capture(Name, Window))
		{
			return false;
		}
		Picker->CommitQuery(Picker->Search->GetText(), ETextCommit::OnEnter);
		return true;
	};
	for (int32 Part = 1; Part <= 3; ++Part)
	{
		const FText Text = FText::FromString(Asset.Left(Asset.Len() * Part / 3));
		Picker->Search->SetText(Text);
		Picker->Refresh();
		if (Part < 3 && !Capture(Label + FString::Printf(TEXT("Query%d"), Part), Window))
		{
			return false;
		}
	}
	if (!Choose({Owner, EMDHarborReferenceKind::Object, FString()}, Label + TEXT("Owner"))
		|| !Picker->Owner || !Capture(Label + TEXT("Members"), Window))
	{
		return false;
	}
	const TSharedPtr<SButton> Scope = MDHarborTestControls::FindButton(Window.ToSharedRef(),
		bFunction ? TEXT("MDHarbor.Reference.Functions") : TEXT("MDHarbor.Reference.Properties"));
	if (!Scope)
	{
		return false;
	}
	Scope->SimulateClick();
	if (!Capture(Label + TEXT("Scope"), Window))
	{
		return false;
	}
	Picker->Search->SetText(FText::FromString(bFunction ? TEXT("Pul") : TEXT("Rad")));
	if (!Capture(Label + TEXT("Typed"), Window))
	{
		return false;
	}
	Picker->Search->SetText(FText::FromString(bFunction ? TEXT("Pulse") : TEXT("Radius")));
	if (!Choose(Expected, Label + TEXT("Result")) || !Editor->GetMarkdownText().Contains(Expected.Target())
		|| !Capture(Label + TEXT("Done"), {}))
	{
		UE_LOG(LogMDHarborTests, Error, TEXT("The %s action did not add the selected reference."), *Label);
		return false;
	}
	return bFunction ? AddContent() : LinkMode() && BeginMember(true);
}

#endif // WITH_DEV_AUTOMATION_TESTS
