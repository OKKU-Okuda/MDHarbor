/** @file Exercise reference insertion in a disposable editor without opening a picker on the desktop. */
#include "Driver/MDHarborInteraction.h"

#include "Integrations/References/MDHarborReflection.h"
#include "UI/Controls/MDHarborPicker.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

namespace MDHarborMcpReferences
{
	/** Restrict the temporary callback to the same member kind as the command being exercised. */
	static FString CommandFor(const FMDHarborReference& Link)
	{
		if (Link.Kind == EMDHarborReferenceKind::Property)
		{
			return TEXT("/property");
		}
		if (Link.Kind == EMDHarborReferenceKind::Function)
		{
			return TEXT("/function");
		}
		if (Link.Kind == EMDHarborReferenceKind::Parameter)
		{
			return TEXT("/parameter");
		}
		return Link.IsNative() ? TEXT("/class") : TEXT("/reference");
	}
}

/** Submit a verified selection through the actual picker completion delegate and the normal editing history. */
bool FMDHarborInteraction::Reference(const FMDHarborAction& Action, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	const bool bCell = Action.Target.Equals(TEXT("cell"), ESearchCase::IgnoreCase);
	const bool bInline = Action.Target.Equals(TEXT("inline"), ESearchCase::IgnoreCase);
	if ((!bInline && !bCell && !Action.Target.IsEmpty() && !Action.Target.Equals(TEXT("card"), ESearchCase::IgnoreCase))
		|| (bInline && (Action.Length <= 0 || Action.Offset < 0)) || (!bInline && (Action.Item != INDEX_NONE || Action.Length != 0))
		|| Editor->bSlashCommandMenuOpen || Window->SheetEditor->Blocks->HasTableRange() != bCell)
	{
		Error = TEXT("Use card on an empty paragraph, inline with a text selection or cell with one table cell selected.");
		return false;
	}

	if (bCell)
	{
		// Use the same selection guard as the picker without creating a desktop notification on rejection.
		SMDHarborMarkdownEditor::FLinkSelection Cell;
		if (!Editor->ReadLinkSelection(Cell) || !Cell.Cell)
		{
			Error = TEXT("Select one simple cell. For rich content select text inside the cell instead.");
			return false;
		}
	}

	const TOptional<FMDHarborReference> Link = FMDHarborReference::Parse(Action.Text);
	FMDHarborReferenceInfo Info;
	FText Reason;
	if (!Link || !FMDHarborReflection::Resolve(*Link, Info, Reason))
	{
		Error = Reason.IsEmpty() ? TEXT("Select a resolvable Unreal owner or visible member.") : Reason.ToString();
		return false;
	}
	const FString Command = MDHarborMcpReferences::CommandFor(Info.Reference);
	const FString Mode = bInline || bCell ? TEXT("reference") : Command.RightChop(1);
	const FString Before = Window->SheetEditor->GetMarkdownText();

	// The editor gets one answer for one mode, never a general picker or an OS input event.
	const FOnMDHarborReferencePicker Pick = FOnMDHarborReferencePicker::CreateLambda(
		[Mode, Markdown = Info.Reference.Markdown()](const FString& Requested, FMDHarborReferencePicked Complete)
	{
		if (Requested == Mode)
		{
			Complete.ExecuteIfBound(Markdown);
		}
	});
	TGuardValue<FOnMDHarborReferencePicker> BindPicker(Editor->OnReferencePicker, Pick);
	if (bInline || bCell)
	{
		if (bInline)
		{
			FMDHarborAction Range = Action;
			Range.Op = TEXT("select");
			Range.Text.Reset();
			if (!Type(Range, Error))
			{
				return false;
			}
		}
		if (!Editor->PickReference(Mode).IsEventHandled())
		{
			Error = TEXT("The selected field cannot contain a reference.");
			return false;
		}
	}
	else
	{
		// Only this scope permits a reference command. Other interactive slash options remain blocked.
		TGuardValue<FString> Permit(ReferenceCommand, Command);
		FMDHarborAction Insert;
		Insert.Op = TEXT("slash");
		Insert.Index = Action.Index;
		Insert.Target = Command;
		if (!Slash(Insert, Error))
		{
			return false;
		}
	}

	const FString& After = Window->SheetEditor->GetMarkdownText();
	if (Before.Equals(After, ESearchCase::CaseSensitive) || !After.Contains(Info.Reference.Target(), ESearchCase::CaseSensitive))
	{
		Error = TEXT("The picker did not change the intended target. Inspect the selection.");
		return false;
	}
	return true;
}
