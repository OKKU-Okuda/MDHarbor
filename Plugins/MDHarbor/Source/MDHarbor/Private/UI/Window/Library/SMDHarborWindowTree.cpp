/** @file Library model construction, search filtering and the selected tag chips. */
#include "UI/Window/SMDHarborWindow.h"

#include "Integrations/MDHarborAssetLinks.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Expose the filtered, ordered children of an expanded folder. */
void SMDHarborWindow::GetSpecTreeChildren(TSharedPtr<FMDHarborTreeItem> Item, TArray<TSharedPtr<FMDHarborTreeItem>>& OutChildren) const
{
	if (Item.IsValid())
	{
		OutChildren.Append(Item->Children);
	}
}

/** Close temporary navigation and open the selected document on user selection. */
void SMDHarborWindow::HandleSpecTreeSelectionChanged(TSharedPtr<FMDHarborTreeItem> Item, ESelectInfo::Type SelectInfo)
{
	if (SelectInfo != ESelectInfo::Direct && Item.IsValid() && !Item->bIsFolder)
	{
		ViewLayout.bPeek = false;
		if (bIsEditing && Item->Id == CurrentSpec.Id)
		{
			CancelPageLoad();
		}
		else
		{
			RequestPage({Item->Id, FString()});
		}
	}
}

/** Read fresh summaries before rebuilding the tree and link choices. */
void SMDHarborWindow::RefreshSpecList()
{
	CancelWatchedIndex();
	TArray<FMDHarborSpecSummary> Summaries;
	if (Service && Service->LoadSummaries(Summaries))
	{
		ApplySpecRows(MoveTemp(Summaries));
	}
}

/** Share the same tree update between synchronous library edits and asynchronous notifications. */
void SMDHarborWindow::ApplySpecRows(TArray<FMDHarborSpecSummary>&& Summaries)
{
	AllSpecRows.Reset(Summaries.Num());
	for (FMDHarborSpecSummary& Summary : Summaries)
	{
		AllSpecRows.Add(MakeShared<FMDHarborSpecSummary>(MoveTemp(Summary)));
	}

	RebuildSpecTree();
	RefreshSpecLinkOptions();
}

/** Reuse nodes by ID, attach parent folders, sort siblings and prune filtered branches. */
void SMDHarborWindow::RebuildSpecTree()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::RebuildSpecTree);
	// Reuse existing nodes so a refresh preserves selection and expanded folders.
	if (SpecTreeView && !bTreeFiltered)
	{
		ExpandedFolders.Reset();
		for (const TTuple<FString, TSharedPtr<FMDHarborTreeItem>>& Pair : SpecTreeNodes)
		{
			if (Pair.Value->bIsFolder && SpecTreeView->IsItemExpanded(Pair.Value))
			{
				ExpandedFolders.Add(Pair.Key);
			}
		}
	}
	bTreeFiltered = HasActiveSearchFilters();
	TMap<FString, TSharedPtr<FMDHarborTreeItem>> Previous = MoveTemp(SpecTreeNodes);
	auto AcquireNode = [this, &Previous](const FString& Id, bool bFolder)
	{
		TSharedPtr<FMDHarborTreeItem> Node = Previous.FindRef(Id);
		if (!Node || Node->bIsFolder != bFolder)
		{
			Node = MakeShared<FMDHarborTreeItem>();
		}
		Node->Children.Reset();
		Node->Id = Id;
		Node->bIsFolder = bFolder;
		SpecTreeNodes.Add(Id, Node);
		return Node;
	};
	SpecTreeRoots.Reset();
	TMap<FString, TSharedPtr<FMDHarborTreeItem>> FolderNodes;

	auto FindOrCreateFolderNode = [&FolderNodes, &AcquireNode](const FString& FolderPath) -> TSharedPtr<FMDHarborTreeItem>
	{
		const FString CleanPath = FolderPath.Replace(TEXT("\\"), TEXT("/"));
		if (CleanPath.IsEmpty())
		{
			return nullptr;
		}
		if (TSharedPtr<FMDHarborTreeItem>* ExistingNode = FolderNodes.Find(CleanPath))
		{
			return *ExistingNode;
		}

		TSharedPtr<FMDHarborTreeItem> Node = AcquireNode(CleanPath, true);
		Node->FolderPath = CleanPath;
		Node->Name = FPaths::GetCleanFilename(CleanPath);
		FolderNodes.Add(CleanPath, Node);
		return Node;
	};

	TArray<FMDHarborFolder> Folders;
	if (Service.IsValid())
	{
		Service->LoadFolders(Folders);
	}
	for (const FMDHarborFolder& Folder : Folders)
	{
		TSharedPtr<FMDHarborTreeItem> Node = FindOrCreateFolderNode(Folder.Path);
		if (Node.IsValid())
		{
			Node->Name = Folder.Name;
			Node->Order = Folder.Order;
		}
	}

	// Split the search terms once per refresh, independent of the size of the library.
	const TArray<FString> TagTokens = ParseFilterTokens(TagFilterText);
	const TArray<FString> FullTextTokens = ParseFilterTokens(FullTextSearchText);

	// Resolve complete Unreal addresses once. Invalid member fragments must never fall back to their owner.
	const bool bExactReference = AssetReferenceFilter.StartsWith(TEXT("ueasset:"))
		|| AssetReferenceFilter.StartsWith(TEXT("<ueasset:")) || AssetReferenceFilter.Contains(TEXT("#"))
		|| (AssetReferenceFilter.StartsWith(TEXT("[")) && AssetReferenceFilter.Contains(TEXT("ueasset:")))
		|| (AssetReferenceFilter.StartsWith(TEXT("/")) && AssetReferenceFilter.Contains(TEXT(".")))
		|| AssetReferenceFilter.EndsWith(TEXT("'"));
	TSet<FString> MatchingDocuments;
	if (bExactReference)
	{
		FString Target = AssetReferenceFilter;
		if (Target.StartsWith(TEXT("[")))
		{
			const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Target);
			if (Links.Num() == 1)
			{
				Target = Links[0].Target;
			}
		}
		for (const FMDHarborAssetHit& Hit : FindAssetReferences({Target}))
		{
			MatchingDocuments.Add(Hit.SpecId);
		}
	}
	for (const TSharedPtr<FMDHarborSpecSummary>& Summary : AllSpecRows)
	{
		if (!Summary.IsValid() || !DoesSummaryPassFilters(*Summary, TagTokens, FullTextTokens,
			bExactReference ? &MatchingDocuments : nullptr))
		{
			continue;
		}

		TSharedPtr<FMDHarborTreeItem> Node = AcquireNode(Summary->Id, false);
		Node->Name = Summary->Title;
		Node->FolderPath = Summary->FolderPath;
		Node->Order = Summary->Order;
		Node->bHasDraft = Summary->bHasDraft;
		Node->Summary = Summary;

		if (Summary->FolderPath.IsEmpty())
		{
			SpecTreeRoots.Add(Node);
		}
		else
		{
			FindOrCreateFolderNode(Summary->FolderPath)->Children.Add(Node);
		}
	}

	// Attach implicit parent folders using a separate queue to avoid mutating the map during iteration.
	TArray<FString> FolderPaths;
	FolderNodes.GetKeys(FolderPaths);
	for (int32 Index = 0; Index < FolderPaths.Num(); ++Index)
	{
		const TSharedPtr<FMDHarborTreeItem> Node = FolderNodes.FindChecked(FolderPaths[Index]);
		const FString ParentPath = FPaths::GetPath(Node->Id).Replace(TEXT("\\"), TEXT("/"));
		if (ParentPath.IsEmpty())
		{
			SpecTreeRoots.Add(Node);
		}
		else
		{
			if (!FolderNodes.Contains(ParentPath))
			{
				FolderPaths.Add(ParentPath);
			}
			FindOrCreateFolderNode(ParentPath)->Children.Add(Node);
		}
	}

	TFunction<void(TArray<TSharedPtr<FMDHarborTreeItem>>&)> SortNodes = [&SortNodes](TArray<TSharedPtr<FMDHarborTreeItem>>& Nodes)
	{
		Nodes.Sort([](const TSharedPtr<FMDHarborTreeItem>& Left, const TSharedPtr<FMDHarborTreeItem>& Right)
		{
			if (Left->bIsFolder != Right->bIsFolder)
			{
				return Left->bIsFolder;
			}
			if (Left->Order != Right->Order)
			{
				return Left->Order < Right->Order;
			}
			return Left->Name < Right->Name;
		});
		for (const TSharedPtr<FMDHarborTreeItem>& Node : Nodes)
		{
			SortNodes(Node->Children);
		}
	};
	SortNodes(SpecTreeRoots);

	if (bTreeFiltered)
	{
		TFunction<bool(TArray<TSharedPtr<FMDHarborTreeItem>>&)> PruneFolders = [this, &PruneFolders](TArray<TSharedPtr<FMDHarborTreeItem>>& Nodes)
		{
			for (int32 Index = Nodes.Num() - 1; Index >= 0; --Index)
			{
				TSharedPtr<FMDHarborTreeItem> Node = Nodes[Index];
				if (!Node.IsValid() || !Node->bIsFolder)
				{
					continue;
				}

				PruneFolders(Node->Children);
				if (Node->Children.IsEmpty() && !DoesFolderMatchFilters(*Node))
				{
					Nodes.RemoveAt(Index);
				}
			}
			return !Nodes.IsEmpty();
		};
		PruneFolders(SpecTreeRoots);
	}

	if (SpecTreeView.IsValid())
	{
		SpecTreeView->RequestTreeRefresh();
		for (const TTuple<FString, TSharedPtr<FMDHarborTreeItem>>& Folder : FolderNodes)
		{
			SpecTreeView->SetItemExpansion(Folder.Value, bTreeFiltered || ExpandedFolders.Contains(Folder.Key));
		}
	}
}

/** Expand parent folders and scroll to the active document without triggering navigation. */
void SMDHarborWindow::RevealCurrentSpec()
{
	if (!SpecTreeView || !bHasCurrentSpec)
	{
		return;
	}
	const TSharedPtr<FMDHarborTreeItem> Node = SpecTreeNodes.FindRef(CurrentSpec.Id);
	if (!Node || Node->bIsFolder || SpecTreeView->IsItemSelected(Node))
	{
		return;
	}
	for (FString Path = Node->FolderPath; !Path.IsEmpty(); Path = FPaths::GetPath(Path))
	{
		TSharedPtr<FMDHarborTreeItem> Parent = SpecTreeNodes.FindRef(Path);
		if (!Parent || !Parent->bIsFolder)
		{
			break;
		}
		SpecTreeView->SetItemExpansion(Parent, true);
	}
	SpecTreeView->SetSelection(Node, ESelectInfo::Direct);
	SpecTreeView->RequestScrollIntoView(Node);
}

/** Apply library title, draft, tag, asset and body filters to a document. */
bool SMDHarborWindow::DoesSummaryPassFilters(const FMDHarborSpecSummary& Summary,
	const TArray<FString>& TagTokens, const TArray<FString>& FullTextTokens, const TSet<FString>* MatchingDocuments) const
{
	if (bShowDraftOnly && !Summary.bHasDraft)
	{
		return false;
	}
	if (!SpecSearchText.IsEmpty()
		&& !Summary.Title.Contains(SpecSearchText, ESearchCase::IgnoreCase)
		&& !Summary.Id.Contains(SpecSearchText, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!DoesSummaryMatchTagFilter(Summary, TagTokens))
	{
		return false;
	}
	if (MatchingDocuments ? !MatchingDocuments->Contains(Summary.Id) : !DoesSummaryMatchAssetFilter(Summary))
	{
		return false;
	}
	if (!FullTextTokens.IsEmpty() && Service.IsValid())
	{
		bool bMatchedText = false;
		for (const FString& Token : FullTextTokens)
		{
			if (Service->SpecContainsText(Summary.Id, Token))
			{
				bMatchedText = true;
				break;
			}
		}
		if (!bMatchedText)
		{
			return false;
		}
	}
	return true;
}

/** Check a summary against the selected tag tokens. */
bool SMDHarborWindow::DoesSummaryMatchTagFilter(const FMDHarborSpecSummary& Summary, const TArray<FString>& Tokens) const
{
	if (Tokens.IsEmpty())
	{
		return true;
	}

	for (const FString& Token : Tokens)
	{
		for (const FString& TagText : Summary.Tags)
		{
			if (TagText.Contains(Token, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
	}
	return false;
}

/** Search partial names only in actual links, including labels in the live draft. */
bool SMDHarborWindow::DoesSummaryMatchAssetFilter(const FMDHarborSpecSummary& Summary) const
{
	if (AssetReferenceFilter.IsEmpty() || !Service)
	{
		return true;
	}
	const FMDHarborEditingSheet Editing{CurrentSpec.Id, CurrentSheetId, CurrentSheetMarkdown};
	const TArray<FMDHarborAssetHit> Hits = Service->FindAssetReferences({}, Summary.Id, bIsEditing && !bSheetLoadFailed ? &Editing : nullptr);
	return Hits.ContainsByPredicate([this](const FMDHarborAssetHit& Hit)
	{
		return Hit.Label.Contains(AssetReferenceFilter) || Hit.Target.Contains(AssetReferenceFilter);
	});
}

/** Return whether the library is restricted by any search criterion. */
bool SMDHarborWindow::HasActiveSearchFilters() const
{
	return bShowDraftOnly
		|| !FStringView(SpecSearchText).TrimStart().IsEmpty()
		|| !FStringView(TagFilterText).TrimStart().IsEmpty()
		|| !FStringView(AssetReferenceFilter).TrimStart().IsEmpty()
		|| !FStringView(FullTextSearchText).TrimStart().IsEmpty();
}

/** Determine whether a folder with no visible children should remain in search results. */
bool SMDHarborWindow::DoesFolderMatchFilters(const FMDHarborTreeItem& FolderItem) const
{
	if (FStringView(SpecSearchText).TrimStart().IsEmpty())
	{
		return false;
	}

	return FolderItem.Name.Contains(SpecSearchText, ESearchCase::IgnoreCase)
		|| FolderItem.FolderPath.Contains(SpecSearchText, ESearchCase::IgnoreCase);
}

/** Refresh available link targets while excluding the current document. */
void SMDHarborWindow::RefreshSpecLinkOptions()
{
	SpecLinkRows.Reset();
	for (const TSharedPtr<FMDHarborSpecSummary>& Row : AllSpecRows)
	{
		if (Row.IsValid() && (!bHasCurrentSpec || Row->Id != CurrentSpec.Id))
		{
			SpecLinkRows.Add(Row);
		}
	}
	SelectedSpecLinkOption = SpecLinkRows.Num() > 0 ? SpecLinkRows[0] : nullptr;
}

/** Refresh matching titles only when the search field changes. */
void SMDHarborWindow::SetSpecSearchText(const FText& NewText)
{
	const FString& Next = NewText.ToString();
	if (SpecSearchText.Equals(Next, ESearchCase::CaseSensitive))
	{
		return;
	}
	SpecSearchText = Next;
	RebuildSpecTree();
}

/** Trim the asset search value before refreshing matching documents. */
void SMDHarborWindow::SetAssetFilterText(const FText& NewText)
{
	FString Next = NewText.ToString().TrimStartAndEnd();
	if (AssetReferenceFilter.Equals(Next, ESearchCase::CaseSensitive))
	{
		return;
	}
	AssetReferenceFilter = MoveTemp(Next);
	RebuildSpecTree();
}

/** Update the body search and refresh matching documents. */
void SMDHarborWindow::SetFullTextSearchText(const FText& NewText)
{
	FString Next = NewText.ToString().TrimStartAndEnd();
	if (FullTextSearchText.Equals(Next, ESearchCase::CaseSensitive))
	{
		return;
	}
	FullTextSearchText = MoveTemp(Next);
	RebuildSpecTree();
}

/** Restrict the library to documents with pending drafts when requested. */
void SMDHarborWindow::SetDraftFilterState(ECheckBoxState NewState)
{
	const bool bDrafts = NewState == ECheckBoxState::Checked;
	if (bShowDraftOnly == bDrafts)
	{
		return;
	}
	bShowDraftOnly = bDrafts;
	RebuildSpecTree();
}

/** Clear all library criteria and reflect the reset in visible fields and chips. */
void SMDHarborWindow::ResetSearchFilters()
{
	SpecSearchText.Reset();
	TagFilterText.Reset();
	AssetReferenceFilter.Reset();
	FullTextSearchText.Reset();
	bShowDraftOnly = false;
	if (SpecSearchBox.IsValid())
	{
		SpecSearchBox->SetText(FText::GetEmpty());
	}
	if (AssetFilterBox.IsValid())
	{
		AssetFilterBox->SetText(FText::GetEmpty());
	}
	if (FullTextSearchBox.IsValid())
	{
		FullTextSearchBox->SetText(FText::GetEmpty());
	}
	RefreshTagFilterTokenBar();
	RebuildSpecTree();
}

/** Replace only the removable filter chips after a tag change. */
void SMDHarborWindow::RefreshTagFilterTokenBar()
{
	if (TagFilterTokenContainer.IsValid())
	{
		TagFilterTokenContainer->SetContent(BuildTagFilterTokensContent());
	}
}

/** Add a unique tag criterion and update the active filter. */
void SMDHarborWindow::AddTagFilterToken(const FString& TagText)
{
	const FString CleanTag = TagText.TrimStartAndEnd();
	if (CleanTag.IsEmpty())
	{
		return;
	}

	TArray<FString> Tokens = ParseFilterTokens(TagFilterText);
	if (Tokens.Contains(CleanTag))
	{
		return;
	}
	Tokens.Add(CleanTag);
	TagFilterText = FString::Join(Tokens, TEXT(", "));
	RefreshTagFilterTokenBar();
	RebuildSpecTree();
}

/** Remove one tag criterion while retaining the other search terms. */
void SMDHarborWindow::RemoveTagFilterToken(const FString& TagText)
{
	const FString CleanTag = TagText.TrimStartAndEnd();
	TArray<FString> Tokens = ParseFilterTokens(TagFilterText);
	Tokens.RemoveAll([&CleanTag](const FString& Token)
	{
		return Token.Equals(CleanTag, ESearchCase::IgnoreCase);
	});
	TagFilterText = FString::Join(Tokens, TEXT(" "));
	RefreshTagFilterTokenBar();
	RebuildSpecTree();
}

/** Produce a trimmed, deduplicated set of filter terms. */
TArray<FString> SMDHarborWindow::ParseFilterTokens(const FString& FilterText) const
{
	TArray<FString> RawTokens;
	FilterText.ParseIntoArray(RawTokens, TEXT(","), true);

	TArray<FString> Tokens;
	for (const FString& RawToken : RawTokens)
	{
		TArray<FString> SpaceTokens;
		RawToken.ParseIntoArrayWS(SpaceTokens);
		if (SpaceTokens.IsEmpty())
		{
			SpaceTokens.Add(RawToken);
		}
		for (FString Token : SpaceTokens)
		{
			Token.TrimStartAndEndInline();
			if (!Token.IsEmpty())
			{
				Tokens.AddUnique(Token);
			}
		}
	}
	return Tokens;
}

#undef LOCTEXT_NAMESPACE
