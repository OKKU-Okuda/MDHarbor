/** @file Library context commands and a searchable destination picker for moving one or more items. */
#include "UI/Window/SMDHarborWindow.h"
#include "Algo/AllOf.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Misc/Paths.h"
#include "Misc/PathViews.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborPickerList.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Use normalized relative folder paths for both sibling and descendant checks. */
FString FMDHarborTreeItem::ParentFolder() const
{
	return bIsFolder ? FPaths::GetPath(FolderPath).Replace(TEXT("\\"), TEXT("/")) : FolderPath;
}

/** Resolve a parent directly from the tree index and keep only siblings of the same kind. */
TArray<TSharedPtr<FMDHarborTreeItem>> SMDHarborWindow::TreeSiblings(const FMDHarborTreeItem& Item) const
{
	const FString ParentPath = Item.ParentFolder();
	const TSharedPtr<FMDHarborTreeItem> Parent = ParentPath.IsEmpty() ? nullptr : SpecTreeNodes.FindRef(ParentPath);
	if (!ParentPath.IsEmpty() && (!Parent || !Parent->bIsFolder))
	{
		return {};
	}
	const TArray<TSharedPtr<FMDHarborTreeItem>>& Nodes = Parent ? Parent->Children : SpecTreeRoots;
	return Nodes.FilterByPredicate([&Item](const auto& Node) { return Node && Node->bIsFolder == Item.bIsFolder; });
}

/** Bind operations to the clicked node and disable actions at the ends of a sibling group. */
TSharedPtr<SWidget> SMDHarborWindow::BuildSpecTreeContextMenu(TSharedPtr<FMDHarborTreeItem> Item)
{
	using EIcon = EMDHarborIcon;
	FMDHarborMenu Menu;
	Menu.Add(EIcon::Document, LOCTEXT("ContextNewSpec", "New document here"),
		LOCTEXT("ContextNewSpecTooltip", "Create a document in the selected folder or at this level."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { CreateNewSpec(); })));
	Menu.Add(EIcon::Type, NSLOCTEXT("MDHarborWindowAssets", "CreateFromReference", "Create from Unreal reference…"),
		NSLOCTEXT("MDHarborWindowAssets", "CreateFromReferenceHint", "Start a document with a link to a class, property or function."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { PickLibraryReference(true); })));
	Menu.Add(EIcon::FolderPlus, LOCTEXT("ContextNewFolder", "New folder here"),
		LOCTEXT("ContextNewFolderTooltip", "Create a folder in the selected folder or at this level."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { CreateNewFolder(); })));
	if (!Item)
	{
		return Menu.MakeWidget();
	}

	const auto Enabled = [this, Item](bool bAllowed)
	{
		return FCanExecuteAction::CreateSPLambda(this, [this, Item, bAllowed]()
		{
			return bAllowed && SpecTreeNodes.FindRef(Item->Id) == Item;
		});
	};
	const TArray<TSharedPtr<FMDHarborTreeItem>> Siblings = TreeSiblings(*Item);
	const int32 Index = Siblings.IndexOfByKey(Item);
	if (!Item->bIsFolder)
	{
		Menu.AddSeparator();
		Menu.Add(EIcon::NewWindow, NSLOCTEXT("MDHarborPreview", "Title", "Quick preview"),
			NSLOCTEXT("MDHarborPreview", "Open", "Open in a new preview window"),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item]() { PreviewPage(Item->Id, FString()); }), Enabled(true)));
	}
	Menu.AddSeparator();
	Menu.Add(EIcon::Up, LOCTEXT("ContextMoveUp", "Move up"), LOCTEXT("ContextMoveUpTooltip", "Move up within this level."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item]() { MoveTreeItemOrder(Item, -1); }), Enabled(Index > 0)));
	Menu.Add(EIcon::Down, LOCTEXT("ContextMoveDown", "Move down"), LOCTEXT("ContextMoveDownTooltip", "Move down within this level."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item]() { MoveTreeItemOrder(Item, 1); }),
			Enabled(Index != INDEX_NONE && Index + 1 < Siblings.Num())));
	TArray<TSharedPtr<FMDHarborTreeItem>> Selected = SpecTreeView ? SpecTreeView->GetSelectedItems() : TArray<TSharedPtr<FMDHarborTreeItem>>();
	if (!Selected.Contains(Item))
	{
		Selected = {Item};
	}
	Menu.Add(EIcon::Folder, LOCTEXT("ContextMoveToFolder", "Move to folder"),
		LOCTEXT("ContextMoveToFolderTooltip", "Move the selected document or folder to another folder."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborWindow::ChooseMoveFolder, MoveTemp(Selected)), Enabled(true)));
	Menu.AddSeparator();
	Menu.Add(EIcon::Edit, LOCTEXT("ContextRename", "Rename"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item]() { RenameTreeItem(Item); }), Enabled(true)), MDHarborKeys::Hint(MDHarborKeys::EAction::Rename));
	Menu.Add(EIcon::Trash, LOCTEXT("ContextDelete", "Delete"), LOCTEXT("ContextDeleteTooltip", "Delete the selected document or empty folder."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item]() { DeleteTreeItem(Item); }), Enabled(true)));
	return Menu.MakeWidget();
}

/** Filter out descendants, duplicate operations and destinations that would be a no-op. */
void SMDHarborWindow::ChooseMoveFolder(TArray<TSharedPtr<FMDHarborTreeItem>> Items)
{
	if (!Service)
	{
		return;
	}
	TSet<FString> SelectedFolders;
	for (const TSharedPtr<FMDHarborTreeItem>& Item : Items)
	{
		if (!Item || SpecTreeNodes.FindRef(Item->Id) != Item)
		{
			return;
		}
		if (Item->bIsFolder)
		{
			SelectedFolders.Add(Item->FolderPath);
		}
	}
	// Moving a selected parent already moves every selected descendant with it.
	Items.RemoveAll([&SelectedFolders](const auto& Item)
	{
		for (FString Parent = Item->ParentFolder(); !Parent.IsEmpty(); Parent = FPaths::GetPath(Parent))
		{
			if (SelectedFolders.Contains(Parent))
			{
				return true;
			}
		}
		return false;
	});
	if (Items.IsEmpty())
	{
		return;
	}

	using FList = SMDHarborPickerList<FString>;
	FList::FSource Source;
	const auto AddTarget = [&Items, &Source](const FString& Path)
	{
		bool bAnyChange = false;
		for (const TSharedPtr<FMDHarborTreeItem>& Item : Items)
		{
			if (Item->bIsFolder && FPathViews::IsParentPathOf(Item->FolderPath, Path))
			{
				return;
			}
			bAnyChange |= Item->ParentFolder() != Path;
		}
		if (bAnyChange)
		{
			Source.Items.Add(MakeShared<FString>(Path));
		}
	};
	AddTarget(FString());
	TArray<FMDHarborFolder> Folders;
	Service->LoadFolders(Folders);
	for (const FMDHarborFolder& Folder : Folders)
	{
		AddTarget(Folder.Path);
	}
	const FText Root = LOCTEXT("MoveToRootFolder", "Root");
	Source.Matches = [Root](const FString& Path, const TArray<FString>& Terms)
	{
		const FString& Label = Path.IsEmpty() ? Root.ToString() : Path;
		return Algo::AllOf(Terms, [&Label](const FString& Term)
		{
			return Label.Contains(Term);
		});
	};
	Source.BuildRow = [Root](FList::FItem Path) -> TSharedRef<SWidget>
	{
		const FText Label = Path->IsEmpty() ? Root : FText::FromString(*Path);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(Path->IsEmpty() ? EMDHarborIcon::Library : EMDHarborIcon::Folder)
				.ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).ToolTipText(Label).Font(MDHarborStyle::Font())
				.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
	};
	const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
	Source.OnChosen = [Weak, Items = MoveTemp(Items)](const FString& Path)
	{
		if (const TSharedPtr<SMDHarborWindow> Window = Weak.Pin())
		{
			Window->MoveSelectedItemsToFolder(Path, Items);
		}
	};
	const bool bSearch = !Source.Items.IsEmpty();
	const TSharedRef<FList> Picker = SNew(FList, MoveTemp(Source)).ShowSearch(bSearch)
		.Hint(LOCTEXT("FilterFolders", "Search folders"))
		.EmptyMessage(LOCTEXT("NoMoveTargets", "No other folders available"))
		.NoMatches(LOCTEXT("NoFolderMatches", "No matching folders."));
	const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[
			SNew(STextBlock).Text(LOCTEXT("ContextMoveToFolder", "Move to folder"))
			.Font(MDHarborStyle::Font(13, true)).ColorAndOpacity(MDHarborStyle::Text)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)[Picker];
	ShowPicker(Content, FVector2D(480.f, bSearch ? 390.f : 144.f), bSearch ? Picker->GetSearch() : nullptr);
}

#undef LOCTEXT_NAMESPACE
