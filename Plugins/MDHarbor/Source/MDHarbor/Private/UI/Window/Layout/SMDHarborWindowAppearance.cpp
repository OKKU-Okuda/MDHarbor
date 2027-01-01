/** @file Replace palette-dependent Slate controls without a disk reload or a change to the edit session. */
#include "UI/Window/SMDHarborWindow.h"

#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"

/** Preserve UI-only state as well as the body. The text fields can be ahead of the stored manifest. */
void SMDHarborWindow::RefreshAppearance()
{
	if (!WorkspaceSurface)
	{
		return;
	}
	const TSharedPtr<SMDHarborWorkspace> Previous = SheetEditor;
	const int32 Offset = SheetEditor ? SheetEditor->GetRestyleOffset() : INDEX_NONE;
	const TSharedPtr<FMDHarborEditSession> Session = SheetEditor && bIsEditing ? SheetEditor->ReleaseSession(Offset) : TSharedPtr<FMDHarborEditSession>();
	const FText Title = TitleTextBox ? TitleTextBox->GetText() : FText::GetEmpty();
	const FText Author = OwnerTextBox ? OwnerTextBox->GetText() : FText::GetEmpty();
	const FText Tags = TagsTextBox ? TagsTextBox->GetText() : FText::GetEmpty();
	const TArray<TSharedPtr<FMDHarborTreeItem>> Selection = SpecTreeView->GetSelectedItems();
	TArray<TSharedPtr<FMDHarborTreeItem>> Expanded;
	for (const TTuple<FString, TSharedPtr<FMDHarborTreeItem>>& Pair : SpecTreeNodes)
	{
		if (Pair.Value && Pair.Value->bIsFolder && SpecTreeView->IsItemExpanded(Pair.Value))
		{
			Expanded.Add(Pair.Value);
		}
	}

	// Reuse the existing index. A theme change is unrelated to any pending checkout on disk.
	WorkspaceSurface->SetContent(BuildWindowLayout());
	for (const TSharedPtr<FMDHarborTreeItem>& Item : Expanded)
	{
		SpecTreeView->SetItemExpansion(Item, true);
	}
	for (const TSharedPtr<FMDHarborTreeItem>& Item : Selection)
	{
		SpecTreeView->SetItemSelection(Item, true, ESelectInfo::Direct);
	}
	if (bHasCurrentSpec)
	{
		RebuildDetails();
		if (bIsEditing)
		{
			if (TitleTextBox)
			{
				TitleTextBox->SetText(Title);
			}
			if (OwnerTextBox)
			{
				OwnerTextBox->SetText(Author);
			}
			if (TagsTextBox)
			{
				TagsTextBox->SetText(Tags);
			}
		}
		if (SheetEditor)
		{
			SheetEditor->Open(CurrentSheetMarkdown, GetCurrentSheetBaseDir(), !bIsEditing || bSheetLoadFailed, Offset, Session.Get());
		}
		RefreshPanel();
		if (Previous && SheetEditor)
		{
			SheetEditor->RestoreAfterRestyle(*Previous);
		}
	}
	for (const TWeakPtr<SMDHarborQuickPreview>& Entry : QuickPreviews)
	{
		if (const TSharedPtr<SMDHarborQuickPreview> Reader = Entry.Pin())
		{
			Reader->RefreshAppearance();
		}
	}
}
