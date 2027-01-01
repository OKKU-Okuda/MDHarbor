/** @file MDHarborComposition.cpp
 * Simulate a real Slate composition without registering an operating-system input method.
 */
#include "Driver/MDHarborInteraction.h"

#include "GenericPlatform/ITextInputMethodSystem.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** Capture the exact selected substring so cancellation also works over existing text. */
bool FMDHarborInteraction::BeginPreedit(const TSharedRef<SMDHarborTextBox>& Field, int32 Offset, int32 Length,
	const FString& Candidate, FString& Error)
{
	if (Preedit || Field->IsComposing())
	{
		Error = TEXT("The input field is already composing text.");
		return false;
	}
	if (Candidate.IsEmpty() || Candidate.Contains(TEXT("\n")) || Candidate.Contains(TEXT("\r")))
	{
		Error = TEXT("An IME candidate must be a nonempty single line.");
		return false;
	}
	FMDHarborInteraction::FPreedit& Pending = Preedit.Emplace();
	Pending.Field = Field;
	Pending.Document = Window->SheetEditor->GetMarkdownText();
	Pending.Blocks = Window->SheetEditor->Blocks->GetMarkdownText();
	Pending.Original = Field->GetText().ToString().Mid(Offset, Length);
	Pending.Offset = Offset;
	Pending.Candidate = Pending.Original;
	Field->GetInputContext()->BeginComposition();
	return ContinuePreedit(TEXT("imeupdate"), Candidate, Error);
}

/** Emulate candidate replacement, conversion, commit and cancellation in the live text layout. */
bool FMDHarborInteraction::ContinuePreedit(const FString& Op, const FString& Text, FString& Error)
{
	const TSharedPtr<SMDHarborTextBox> Field = Preedit ? Preedit->Field.Pin() : nullptr;
	if (!Field || !Field->IsComposing())
	{
		Preedit.Reset();
		Error = TEXT("Start a composition in the fixture before updating it.");
		return false;
	}
	const bool bCancel = Op == TEXT("imecancel");
	const bool bUpdate = Op == TEXT("imeupdate");
	if (!bCancel && (Text.Contains(TEXT("\n")) || Text.Contains(TEXT("\r")) || (bUpdate && Text.IsEmpty())))
	{
		Error = TEXT("Use a single-line candidate or cancel the composition.");
		return false;
	}
	const TSharedRef<ITextInputMethodContext> Context = Field->GetInputContext();
	const int32 Start = Preedit->Offset;
	const FString Next = bCancel ? Preedit->Original : Text;
	const TSharedPtr<SMDHarborWorkspace>& Workspace = Window->SheetEditor;
	const auto IsIsolated = [&]()
	{
		return Workspace->GetMarkdownText().Equals(Preedit->Document, ESearchCase::CaseSensitive)
			&& Workspace->Blocks->GetMarkdownText().Equals(Preedit->Blocks, ESearchCase::CaseSensitive);
	};

	// Check the visible preedit independently of the committed document and its draft.
	Context->SetTextInRange(Start, Preedit->Candidate.Len(), Next);
	Context->UpdateCompositionRange(Start, Next.Len());
	Preedit->Candidate = Next;
	const bool bVisibleCandidate = Field->GetText().ToString().Mid(Start, Next.Len()).Equals(Next, ESearchCase::CaseSensitive);
	if (!bVisibleCandidate || !IsIsolated())
	{
		Context->SetTextInRange(Start, Next.Len(), Preedit->Original);
		Context->EndComposition();
		Field->CheckComposition(0., 0.f);
		Preedit.Reset();
		Error = bVisibleCandidate ? TEXT("An uncommitted IME value reached the document.") : TEXT("The candidate did not reach the input field.");
		return false;
	}
	if (bUpdate)
	{
		return true;
	}

	// Hidden fixtures do not receive a paint frame, so settle the same deferred notification explicitly.
	Context->EndComposition();
	Field->CheckComposition(0., 0.f);
	const bool bRestored = !bCancel || IsIsolated();
	Preedit.Reset();
	if (!bRestored)
	{
		Error = TEXT("Cancelling a composition changed the document.");
		return false;
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	if (Editor && Editor->PendingTransform)
	{
		Editor->ApplyPendingTextTransform(0., 0.f);
	}
	return true;
}
