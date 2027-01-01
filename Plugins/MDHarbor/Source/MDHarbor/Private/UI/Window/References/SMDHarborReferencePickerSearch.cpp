/** @file Deferred owner lookup, member filtering and keyboard navigation for the reference picker. */
#include "UI/Window/References/SMDHarborReferencePicker.h"

#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"

#define LOCTEXT_NAMESPACE "MDHarborReferences"

/** Filter local member data immediately and coalesce project-wide searches on the game thread. */
void SMDHarborReferencePicker::QueryChanged(const FText& Value)
{
	if (bRestoring)
	{
		return;
	}
	Query = Value.ToString();
	Failure = FText::GetEmpty();
	if (Owner)
	{
		Refresh();
		return;
	}

	bPending = true;
	SearchDue = FPlatformTime::Seconds() + .16;
	ResultCount = LOCTEXT("Searching", "Searching…");
	if (bTimerActive)
	{
		return;
	}
	bTimerActive = true;
	RegisterActiveTimer(.08f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborReferencePicker::SearchTick));
}

/** A single active timer services all input changes until the query stops changing. */
EActiveTimerReturnType SMDHarborReferencePicker::SearchTick(double, float)
{
	if (bPending && FPlatformTime::Seconds() < SearchDue)
	{
		return EActiveTimerReturnType::Continue;
	}
	bTimerActive = false;
	if (bPending)
	{
		Refresh();
	}
	return EActiveTimerReturnType::Stop;
}

/** Build only a bounded result page for project owners and filter members without another registry read. */
void SMDHarborReferencePicker::Refresh()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::RefreshReferencePicker);
	constexpr int32 Limit = 100;
	bPending = false;
	Failure = Owner ? MemberError : FText::GetEmpty();
	List->ClearSelection();
	Rows.Reset();
	bool bLimited = false;
	const FString Terms = Query.Replace(TEXT("　"), TEXT(" ")).TrimStartAndEnd();
	if (!Owner)
	{
		TArray<FMDHarborReferenceInfo> Found = FMDHarborReflection::FindOwners(Terms, OwnerScope != EScope::Assets, OwnerScope != EScope::Native, Limit + 1);
		bLimited = Found.Num() > Limit;
		Rows.Reserve(FMath::Min(Found.Num(), Limit));
		for (FMDHarborReferenceInfo& Item : Found)
		{
			if (Rows.Num() == Limit)
			{
				break;
			}
			Rows.Add(MakeShared<FInfo>(MoveTemp(Item)));
		}
	}
	else
	{
		TArray<FString> Tokens;
		Terms.ParseIntoArrayWS(Tokens);
		const TArray<SMDHarborReferencePicker::FItem>& Candidates = SelectedFunction ? Pins : Members;
		for (const TSharedPtr<SMDHarborReferencePicker::FInfo>& Item : Candidates)
		{
			if (!SelectedFunction)
			{
				if (MemberScope == EScope::Properties && Item->Reference.Kind != EMDHarborReferenceKind::Property)
				{
					continue;
				}
				if (MemberScope == EScope::Functions && Item->Reference.Kind != EMDHarborReferenceKind::Function)
				{
					continue;
				}
				if (MemberScope == EScope::Parameters && Item->ParameterCount == 0)
				{
					continue;
				}
			}
			const bool bExcluded = Tokens.ContainsByPredicate([&Item](const FString& Token)
			{
				return !Item->DisplayName.Contains(Token) && !Item->Reference.Member.Contains(Token) && !Item->Reference.Parameter.Contains(Token)
					&& !Item->Signature.Contains(Token) && !Item->Category.Contains(Token) && !Item->DeclaringClass.Contains(Token);
			});
			if (!bExcluded)
			{
				Rows.Add(Item);
			}
		}
	}
	ResultCount = FText::Format(bLimited ? LOCTEXT("ResultLimit", "First {0} results. Refine your search.")
		: LOCTEXT("ResultCount", "{0} results"), FText::AsNumber(Rows.Num()));
	List->RequestListRefresh();
	Select(0);
}

/** Keep the selected row inside the viewport while arrow keys leave typing focus in the input. */
void SMDHarborReferencePicker::Select(int32 Index)
{
	if (Rows.IsEmpty())
	{
		return;
	}
	const TSharedPtr<SMDHarborReferencePicker::FInfo>& Item = Rows[FMath::Clamp(Index, 0, Rows.Num() - 1)];
	List->SetSelection(Item);
	List->RequestScrollIntoView(Item);
}

/** An explicit confirmation always applies to the latest query, even before its timer fires. */
void SMDHarborReferencePicker::CommitQuery(const FText& Value, ETextCommit::Type Reason)
{
	if (Reason != ETextCommit::OnEnter)
	{
		return;
	}
	if (!Value.ToString().Equals(Query, ESearchCase::CaseSensitive))
	{
		QueryChanged(Value);
	}
	if (bPending)
	{
		Refresh();
	}
	const TArray<SMDHarborReferencePicker::FItem> Selection = List->GetSelectedItems();
	if (!Selection.IsEmpty())
	{
		Activate(Selection[0]);
	}
}

/** Let Escape go up one level and arrows move through the current results. */
FReply SMDHarborReferencePicker::Navigate(const FGeometry&, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape)
	{
		return Back();
	}
	if (Key != EKeys::Up && Key != EKeys::Down)
	{
		return FReply::Unhandled();
	}
	if (bPending)
	{
		Refresh();
	}
	const TArray<SMDHarborReferencePicker::FItem> Selection = List->GetSelectedItems();
	const int32 Index = Selection.IsEmpty() ? INDEX_NONE : Rows.IndexOfByKey(Selection[0]);
	Select(Index == INDEX_NONE ? 0 : Index + (Key == EKeys::Up ? -1 : 1));
	return FReply::Handled();
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborReferencePicker::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Preserve keyboard operation after the user tabs from search to the result list.
	if (Event.GetKey() == EKeys::Escape)
	{
		return Back();
	}
	if (Event.GetKey() == EKeys::Enter && List->HasKeyboardFocus())
	{
		CommitQuery(Search->GetText(), ETextCommit::OnEnter);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

/** Populate the current owner's members for both search selection and direct browser entry. */
void SMDHarborReferencePicker::ReadMembers()
{
	Members.Reset();
	MemberError = FText::GetEmpty();
	TArray<FInfo> Fields;
	if (FMDHarborReflection::ListMembers(Owner->Reference.Path, Fields, MemberError))
	{
		Members.Reserve(Fields.Num());
		for (FMDHarborReferenceInfo& Field : Fields)
		{
			Members.Add(MakeShared<FInfo>(MoveTemp(Field)));
		}
	}
}

/** Revalidate the selected function before creating its parameter page. */
FReply SMDHarborReferencePicker::ShowParameters(FItem Item)
{
	if (!Owner || SelectedFunction || !Item || !Rows.Contains(Item)
		|| Item->Reference.Kind != EMDHarborReferenceKind::Function)
	{
		return FReply::Handled();
	}
	TArray<FInfo> Fields;
	FInfo Function;
	if (!FMDHarborReflection::Resolve(Item->Reference, Function, Failure, &Fields))
	{
		return FReply::Handled();
	}
	if (Fields.IsEmpty())
	{
		Failure = LOCTEXT("EmptyParameters", "This function has no visible parameters.");
		return FReply::Handled();
	}
	MemberQuery = Query;
	SelectedFunction = Item;
	Pins.Reset(Fields.Num());
	for (FMDHarborReferenceInfo& Field : Fields)
	{
		Pins.Add(MakeShared<FInfo>(MoveTemp(Field)));
	}
	Scopes->SetContent(BuildScopes());
	RestoreQuery(FString());
	return FReply::Handled();
}

/** List members only for one explicitly chosen owner, and never activate a stale result. */
void SMDHarborReferencePicker::Activate(FItem Item)
{
	if (bPending)
	{
		Refresh();
		return;
	}
	if (!Item || !Rows.Contains(Item))
	{
		return;
	}
	if (Owner && !SelectedFunction && MemberScope == EScope::Parameters)
	{
		ShowParameters(Item);
		return;
	}
	if (Owner || bTypeOnly)
	{
		Insert(Item->Reference);
		return;
	}

	OwnerQuery = Query;
	Owner = Item;
	ReadMembers();
	Scopes->SetContent(BuildScopes());
	RestoreQuery(FString());
}

/** Confirm that a member still exists after a compile or asset rename before inserting its link. */
void SMDHarborReferencePicker::Insert(const FMDHarborReference& Reference)
{
	FInfo Checked;
	if (!OnPicked.IsBound() || !FMDHarborReflection::Resolve(Reference, Checked, Failure))
	{
		return;
	}
	const FString Markdown = Checked.Reference.Markdown();
	if (Markdown.IsEmpty())
	{
		Failure = LOCTEXT("Unknown", "Reference unavailable");
		return;
	}
	// Retain both values across dismissal. Closing the menu releases its owning widget tree.
	FMDHarborReferencePicked Apply = MoveTemp(OnPicked);
	FSlateApplication::Get().DismissAllMenus();
	Apply.ExecuteIfBound(Markdown);
}

/** Reuse the same query field when changing pages to avoid focus and IME churn. */
void SMDHarborReferencePicker::RestoreQuery(const FString& Value)
{
	Query = Value;
	{
		TGuardValue<bool> Restoring(bRestoring, true);
		Search->SetText(FText::FromString(Query));
	}
	Refresh();
	FSlateApplication::Get().SetKeyboardFocus(Search, EFocusCause::SetDirectly);
	Search->SelectAllText();
}

/** Restore the previous owner query and selection when leaving the member page. */
FReply SMDHarborReferencePicker::Back()
{
	if (SelectedFunction)
	{
		// Returning from pins restores the function even when the Content Browser fixed the owner.
		const FItem Previous = MoveTemp(SelectedFunction);
		Pins.Reset();
		Scopes->SetContent(BuildScopes());
		RestoreQuery(MemberQuery);
		const int32 Index = Rows.IndexOfByKey(Previous);
		if (Index != INDEX_NONE)
		{
			Select(Index);
		}
		return FReply::Handled();
	}
	if (bFixedOwner || !Owner)
	{
		return Close();
	}
	const FString Previous = Owner->Reference.Path;
	Owner.Reset();
	Members.Reset();
	Scopes->SetContent(BuildScopes());
	RestoreQuery(OwnerQuery);
	const int32 Index = Rows.IndexOfByPredicate([&Previous](const FItem& Item) { return Item->Reference.Path == Previous; });
	if (Index != INDEX_NONE)
	{
		Select(Index);
	}
	return FReply::Handled();
}

/** Dismiss the popup without producing an editor command. */
FReply SMDHarborReferencePicker::Close()
{
	FSlateApplication::Get().DismissAllMenus();
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
