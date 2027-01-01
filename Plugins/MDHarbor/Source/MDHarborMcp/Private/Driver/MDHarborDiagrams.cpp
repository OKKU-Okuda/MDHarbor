/** @file MDHarborDiagrams.cpp
 * Exercise preview controls and read the asynchronous result without controlling the OS browser.
 */
#include "Driver/MDHarborInteraction.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Extensions/MDHarborFencePreview.h"
#include "Toolset/MDHarborMcpContext.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

namespace MDHarborMcpDiagramsPrivate
{
	/** Stop at each preview host. The implementation and its descendants belong to the optional extension. */
	static void Find(const TSharedRef<SWidget>& Widget, TArray<TSharedRef<FMDHarborPreviewMetadata>>& Out)
	{
		if (const TSharedPtr<FMDHarborPreviewMetadata> Metadata = Widget->GetMetaData<FMDHarborPreviewMetadata>())
		{
			// Metadata is owned by the editor. Each invocation resolves its current host independently.
			Out.Add(Metadata.ToSharedRef());
			return;
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				Find(Children->GetChildAt(Index), Out);
			}
		}
	}

	/** Expose stable machine-readable states regardless of the current UI language. */
	static const TCHAR* Name(EMDHarborPreviewState State)
	{
		switch (State)
		{
		case EMDHarborPreviewState::Empty: return TEXT("empty");
		case EMDHarborPreviewState::Waiting: return TEXT("waiting");
		case EMDHarborPreviewState::Loading: return TEXT("loading");
		case EMDHarborPreviewState::Rendering: return TEXT("rendering");
		case EMDHarborPreviewState::Ready: return TEXT("ready");
		case EMDHarborPreviewState::Error: return TEXT("error");
		case EMDHarborPreviewState::Unavailable: return TEXT("unavailable");
		case EMDHarborPreviewState::Installing: return TEXT("installing");
		}
		return TEXT("unknown");
	}
}

/** Use SetText on the current field so preview debounce and document history see the same change. */
bool FMDHarborInteraction::Diagram(const FMDHarborAction& Action, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	if (Action.Op.Equals(TEXT("code"), ESearchCase::IgnoreCase))
	{
		if (Editor->Blocks.IsValidIndex(Action.Index) && Editor->Blocks[Action.Index].Type == EMDHarborMarkdownBlockType::CodeBlock)
		{
			if (TSharedPtr<SMDHarborTextBox> Field = Editor->ProseBox({ Action.Index, INDEX_NONE }))
			{
				Field->SetText(FText::FromString(Action.Text));
				return true;
			}
		}
		Error = TEXT("No editable code field at this block index.");
		return false;
	}

	TArray<TSharedRef<FMDHarborPreviewMetadata>> Previews;
	MDHarborMcpDiagramsPrivate::Find(Editor.ToSharedRef(), Previews);
	if (!Previews.IsValidIndex(Action.Index))
	{
		Error = TEXT("No preview at this diagram index.");
		return false;
	}
	const bool bToggle = Action.Op.Equals(TEXT("theme"), ESearchCase::IgnoreCase);
	const EMDHarborPreviewAction Request = bToggle ? EMDHarborPreviewAction::ToggleTheme : EMDHarborPreviewAction::Refresh;
	if (Previews[Action.Index]->Request(Request))
	{
		return true;
	}
	Error = TEXT("This preview cannot change theme or refresh in its current state.");
	return false;
}

/** Include both revision numbers so a previous valid image cannot be mistaken for a successful edit. */
void FMDHarborInteraction::InspectDiagrams(const TSharedRef<FJsonObject>& State) const
{
	TArray<TSharedRef<FMDHarborPreviewMetadata>> Previews;
	MDHarborMcpDiagramsPrivate::Find(Window->SheetEditor->Blocks.ToSharedRef(), Previews);
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const TSharedRef<FMDHarborPreviewMetadata>& Preview : Previews)
	{
		FMDHarborPreviewStatus Status;
		if (!Preview->Inspect(Status))
		{
			continue;
		}
		const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("status"), MDHarborMcpDiagramsPrivate::Name(Status.State));
		Item->SetNumberField(TEXT("requested"), Status.Requested);
		Item->SetNumberField(TEXT("rendered"), Status.Rendered);
		Item->SetBoolField(TEXT("dark"), Status.bDark);
		Item->SetStringField(TEXT("message"), MDHarborMcp::BoundedPrefix(Status.Message.ToString(), 512));
		Values.Add(MakeShared<FJsonValueObject>(Item));
	}
	State->SetArrayField(TEXT("diagrams"), Values);
}
