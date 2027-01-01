/** @file Create, rename, move and reorder documents and folders in the library. */
#include "UI/Window/SMDHarborWindow.h"

#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Misc/PathViews.h"
#include "Misc/ScopedSlowTask.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Resolve the selected folder or a selected document's parent for newly created items. */
FString SMDHarborWindow::GetSelectedFolderForCreation() const
{
	if (!SpecTreeView.IsValid())
	{
		return FString();
	}

	const TArray<TSharedPtr<FMDHarborTreeItem>> SelectedItems = SpecTreeView->GetSelectedItems();
	if (SelectedItems.IsEmpty() || !SelectedItems[0].IsValid())
	{
		return FString();
	}
	return SelectedItems[0]->FolderPath;
}

/** Prompt for a name and add a folder at the selected library level. */
FReply SMDHarborWindow::CreateNewFolder()
{
	if (!Service.IsValid())
	{
		return FReply::Handled();
	}

	const FString ParentPath = GetSelectedFolderForCreation();

	const FString Name = PromptForText(LOCTEXT("CreateFolderDialogTitle", "Create folder"), LOCTEXT("CreateFolderDialogLabel", "Folder name"), NSLOCTEXT("MDHarbor", "NewFolder", "New folder").ToString());
	FMDHarborFolder Folder;
	if (Name.IsEmpty())
	{
		return FReply::Handled();
	}
	if (Service->CreateFolder(ParentPath, Name, Folder))
	{
		RefreshSpecList();
	}
	else
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("NewFolderFailed", "Could not create the folder. Check its name, location and write permissions."));
	}
	return FReply::Handled();
}

/** Refresh disk-backed summaries and redraw the library. */
FReply SMDHarborWindow::RebuildCache()
{
	if (Service.IsValid())
	{
		FScopedSlowTask SlowTask(1.0f, LOCTEXT("RebuildCacheSlowTask", "Reloading documents…"));
		SlowTask.MakeDialog();
		SlowTask.EnterProgressFrame(1.0f);
		CancelWatchedIndex();
		TArray<FMDHarborSpecSummary> Summaries;
		if (Service->DiscoverLooseMarkdown(&Summaries))
		{
			ApplySpecRows(MoveTemp(Summaries));
			// A deliberate rescan must show adopted tabs even if automatic reload is off.
			// An active edit gets a quiet conflict check instead of a modal prompt or replacement.
			if (!RestartPageLoad())
			{
				RefreshPublishedSheet(!IsEditingDocument(FString()));
			}
		}
		else
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("DiscoveryIncomplete", "Some documents could not be indexed. Check sync status and write permissions, then reload the list."));
		}
	}
	return FReply::Handled();
}

/** Reload the active document following a successful move or rename. */
void SMDHarborWindow::ReloadMovedSpec(const FString& SpecId)
{
	if (!bHasCurrentSpec || SpecId.IsEmpty() || SpecId == CurrentSpec.Id)
	{
		return;
	}
	FMDHarborSpec Reloaded;
	if (!Service->LoadSpec(SpecId, Reloaded))
	{
		return;
	}
	CurrentSpec = MoveTemp(Reloaded);
	RefreshSpecLinkOptions();
	LoadSheet(CurrentSheetId);
	QueueRevisionStateRefresh();
}

/** Protect the active document from concurrent storage changes, without disturbing unrelated edits. */
bool SMDHarborWindow::PrepareLibraryChange(const FMDHarborTreeItem& Item)
{
	const bool bAffectsCurrent = bHasCurrentSpec && (Item.bIsFolder
		? CurrentSpec.Id.StartsWith(Item.FolderPath + TEXT("/")) : Item.Id == CurrentSpec.Id);
	if (!bAffectsCurrent)
	{
		return true;
	}
	if (!CanChangeSheet())
	{
		return false;
	}
	if (!CheckForExternalChanges())
	{
		return true;
	}
	FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("LibraryRefreshNeeded",
		"The document changed outside this window. Review the latest version before moving, renaming or deleting it."));
	return false;
}

/** Rename the selected folder or document and remap any matching page history. */
FReply SMDHarborWindow::RenameTreeItem(TSharedPtr<FMDHarborTreeItem> Item)
{
	if (!Item || !Service || SpecTreeNodes.FindRef(Item->Id) != Item)
	{
		return FReply::Handled();
	}

	const FString NewName = PromptForText(LOCTEXT("RenameDialogTitle", "Rename"), LOCTEXT("RenameDialogLabel", "New name"), Item->Name);
	if (NewName.IsEmpty() || NewName == Item->Name || !PrepareLibraryChange(*Item))
	{
		return FReply::Handled();
	}

	if (Item->bIsFolder)
	{
		if (!Service->RenameFolder(Item->FolderPath, NewName))
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("RenameFolderFailed", "Cannot rename. Check for a folder with the same name, conflicting drafts and write permissions."));
		}
		else
		{
			RemapPageHistory(Item->FolderPath, FPaths::GetPath(Item->FolderPath) / NewName.TrimStartAndEnd(), true);
			ReloadMovedSpec(VisiblePage.Spec);
		}
	}
	else
	{
		FMDHarborSpec RenamedSpec;
		if (!Service->RenameSpec(Item->Id, NewName, RenamedSpec))
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("RenameSpecFailed", "Could not rename the document. Check for duplicate names or invalid characters."));
		}
		else
		{
			RemapPageHistory(Item->Id, RenamedSpec.Id, false);
			ReloadMovedSpec(VisiblePage.Spec);
		}
	}

	RefreshSpecList();
	return FReply::Handled();
}

/** Confirm and remove a document or empty folder, then restore a valid library selection. */
FReply SMDHarborWindow::DeleteTreeItem(TSharedPtr<FMDHarborTreeItem> Item)
{
	if (!Item || !Service || SpecTreeNodes.FindRef(Item->Id) != Item)
	{
		return FReply::Handled();
	}

	const FText Blocked = LOCTEXT("DeleteFailed", "Could not delete this item. Check for drafts, recent changes, links, extra files or folders, and write restrictions.");
	const FString Target = Item->bIsFolder ? Item->FolderPath : Item->Id;
	FMDHarborTreeRemoval Review;
	if (!Service->ReviewTreeRemoval(Target, Item->bIsFolder, Review))
	{
		FMessageDialog::Open(EAppMsgType::Ok, Blocked);
		return FReply::Handled();
	}
	const FText Message = Item->bIsFolder
		? FText::Format(LOCTEXT("DeleteFolderConfirm", "Delete folder “{0}”? Only empty folders can be deleted."), FText::FromString(Item->Name))
		: FText::Format(LOCTEXT("DeleteSpecConfirm", "Delete document “{0}”?"), FText::FromString(Item->Name));
	if (FMessageDialog::Open(EAppMsgType::YesNo, Message) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}

	if (SpecTreeNodes.FindRef(Item->Id) != Item || !PrepareLibraryChange(*Item))
	{
		return FReply::Handled();
	}
	const bool bDeleted = Item->bIsFolder ? Service->DeleteFolder(Target, &Review) : Service->DeleteSpec(Target, &Review);
	if (!bDeleted)
	{
		FMessageDialog::Open(EAppMsgType::Ok, Blocked);
		return FReply::Handled();
	}

	if (!Item->bIsFolder)
	{
		ForgetPage(Item->Id);
	}
	if (!Item->bIsFolder && bHasCurrentSpec && CurrentSpec.Id == Item->Id)
	{
		bHasCurrentSpec = false;
		bIsEditing = false;
		SheetEditor.Reset();
		CurrentSpec = FMDHarborSpec();
		CurrentSheetId.Reset();
		CurrentSheetMarkdown.Reset();
		SavedSheetMarkdown.Reset();
		RefreshEditState();
		RebuildDetails();
	}

	RefreshSpecList();
	return FReply::Handled();
}

/** Update sibling ordering and retain the current sheet editor where possible. */
FReply SMDHarborWindow::MoveTreeItemOrder(TSharedPtr<FMDHarborTreeItem> Item, int32 Direction)
{
	if (!Item.IsValid() || !Service.IsValid() || Direction == 0)
	{
		return FReply::Handled();
	}

	TArray<TSharedPtr<FMDHarborTreeItem>> SameTypeItems = TreeSiblings(*Item);
	const int32 ItemIndex = SameTypeItems.IndexOfByKey(Item);
	const int32 TargetIndex = ItemIndex + (Direction < 0 ? -1 : 1);
	if (ItemIndex == INDEX_NONE || !SameTypeItems.IsValidIndex(TargetIndex))
	{
		return FReply::Handled();
	}

	if (!Item->bIsFolder)
	{
		// Advance the conflict snapshot without rebuilding the active sheet or metadata fields.
		if (!Service->SwapSpecOrder(Item->Id, SameTypeItems[TargetIndex]->Id, CurrentSpec, SavedSpecSnapshot))
		{
			if (bHasCurrentSpec)
			{
				CheckForExternalChanges();
			}
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ReorderFailed", "Cannot reorder. Check for external changes and write permissions."));
		}
		RefreshSpecList();
		return FReply::Handled();
	}

	SameTypeItems.Swap(ItemIndex, TargetIndex);
	if (bTreeFiltered)
	{
		// Hidden peers keep their positions. Reordering a filtered pair must not renumber only visible folders.
		const FString ParentPath = Item->ParentFolder();
		TArray<TSharedPtr<FMDHarborTreeItem>> AllSiblings;
		for (const TTuple<FString, TSharedPtr<FMDHarborTreeItem>>& Pair : SpecTreeNodes)
		{
			const TSharedPtr<FMDHarborTreeItem>& Node = Pair.Value;
			if (Node->bIsFolder && Node->ParentFolder() == ParentPath)
			{
				AllSiblings.Add(Node);
			}
		}
		AllSiblings.Sort([](const auto& Left, const auto& Right)
		{
			return Left->Order == Right->Order ? Left->Name < Right->Name : Left->Order < Right->Order;
		});
		const int32 First = AllSiblings.IndexOfByKey(Item);
		const int32 Second = AllSiblings.IndexOfByKey(SameTypeItems[ItemIndex]);
		if (First == INDEX_NONE || Second == INDEX_NONE)
		{
			return FReply::Handled();
		}
		AllSiblings.Swap(First, Second);
		SameTypeItems = MoveTemp(AllSiblings);
	}
	FScopedSlowTask SlowTask(static_cast<float>(SameTypeItems.Num()), LOCTEXT("ReorderMDHarborDocs", "Updating display order…"));
	SlowTask.MakeDialog();
	for (int32 Index = 0; Index < SameTypeItems.Num(); ++Index)
	{
		SlowTask.EnterProgressFrame(1.0f);
		const int32 NewOrder = (Index + 1) * 10;
		if (SameTypeItems[Index]->Order != NewOrder && !Service->SetFolderOrder(SameTypeItems[Index]->FolderPath, NewOrder))
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ReorderFailed", "Cannot reorder. Check for external changes and write permissions."));
			break;
		}
	}

	RefreshSpecList();
	return FReply::Handled();
}

/** Relocate selected items and update page history for each successful move. */
FReply SMDHarborWindow::MoveSelectedItemsToFolder(const FString& TargetFolderPath,
	TArray<TSharedPtr<FMDHarborTreeItem>> SelectedItems)
{
	if (!Service)
	{
		return FReply::Handled();
	}
	for (const TSharedPtr<FMDHarborTreeItem>& Item : SelectedItems)
	{
		// A library refresh may have removed the selected folder while its destination picker was open.
		if (!Item || SpecTreeNodes.FindRef(Item->Id) != Item)
		{
			return FReply::Handled();
		}
		if (Item->bIsFolder && FPathViews::IsParentPathOf(Item->FolderPath, TargetFolderPath))
		{
			return FReply::Handled();
		}
	}
	SelectedItems.RemoveAll([&TargetFolderPath](const auto& Item) { return Item->ParentFolder() == TargetFolderPath; });
	if (SelectedItems.IsEmpty())
	{
		return FReply::Handled();
	}

	const FText Message = FText::Format(
		LOCTEXT("MoveSpecsConfirm", "Move the selected items ({0}) to “{1}”?"),
		FText::AsNumber(SelectedItems.Num()),
		TargetFolderPath.IsEmpty() ? LOCTEXT("RootFolderName", "Root") : FText::FromString(TargetFolderPath));
	if (FMessageDialog::Open(EAppMsgType::YesNo, Message) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}

	for (const TSharedPtr<FMDHarborTreeItem>& Item : SelectedItems)
	{
		if (!PrepareLibraryChange(*Item))
		{
			return FReply::Handled();
		}
	}

	FScopedSlowTask SlowTask(static_cast<float>(SelectedItems.Num()), LOCTEXT("MovingMDHarborDocs", "Moving documents…"));
	SlowTask.MakeDialog();

	TArray<FString> Failed;
	for (const TSharedPtr<FMDHarborTreeItem>& Item : SelectedItems)
	{
		SlowTask.EnterProgressFrame(1.0f, FText::FromString(Item->Name));
		if (Item->bIsFolder)
		{
			if (!Service->MoveFolderToFolder(Item->FolderPath, TargetFolderPath))
			{
				Failed.Add(Item->Name);
			}
			else
			{
				RemapPageHistory(Item->FolderPath, TargetFolderPath / FPaths::GetCleanFilename(Item->FolderPath), true);
			}
			continue;
		}

		FMDHarborSpec MovedSpec;
		if (!Service->MoveSpecToFolder(Item->Id, TargetFolderPath, MovedSpec))
		{
			Failed.Add(Item->Name);
		}
		else
		{
			RemapPageHistory(Item->Id, MovedSpec.Id, false);
		}
	}

	RefreshSpecList();
	ReloadMovedSpec(VisiblePage.Spec);
	if (!Failed.IsEmpty())
	{
		ShowMDHarborErrorDialog(LOCTEXT("MoveFailedTitle", "Items that could not be moved"),
			LOCTEXT("MoveFailedDetail", "Check the destination for duplicate names or drafts and verify write permissions."), Failed);
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
