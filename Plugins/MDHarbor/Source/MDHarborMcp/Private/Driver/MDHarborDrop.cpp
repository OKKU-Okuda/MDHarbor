/** @file MDHarborDrop.cpp
 * Replay a generated image file through the fixture's real drag-and-drop handlers.
 */
#include "Driver/MDHarborInteraction.h"

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/DragAndDrop.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Layout/SScrollBox.h"

namespace MDHarborDropPrivate
{
	/** Encode a small two-tone checkerboard without reading assets or using the desktop clipboard. */
	static bool WriteSample(const FString& File)
	{
		constexpr int32 Side = 32;
		TArray64<FColor> Pixels;
		Pixels.Reserve(Side * Side);
		for (int32 Y = 0; Y < Side; ++Y)
		{
			for (int32 X = 0; X < Side; ++X)
			{
				Pixels.Add(((X / 8 + Y / 8) % 2) ? FColor(66, 140, 245) : FColor(24, 37, 60));
			}
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Side, Side, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		return !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *File, &IFileManager::Get(), FILEWRITE_NoReplaceExisting);
	}
}

/** A nested cell accepts file events without a viewport. A document drop requires arranged geometry. */
bool FMDHarborInteraction::DropImage(const FMDHarborAction& Action, FString& Error)
{
	if (!Action.Target.IsEmpty() || !Action.Text.IsEmpty() || Action.Index != 0 || Action.Item != INDEX_NONE
		|| Action.Offset != INDEX_NONE || Action.Length != 0)
	{
		Error = TEXT("dropImage accepts no arguments. It always generates its own PNG.");
		return false;
	}
	if (!bOwnsRoot || ImageDrops >= 8)
	{
		Error = TEXT("A fixture can stage up to eight generated image drops.");
		return false;
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	if (!Editor || !Editor->BlockList || !Editor->OnImageFilesDropped.IsBound() || Window->SheetEditor->Blocks->HasTableRange())
	{
		Error = TEXT("Open a cell for editing with F2 or use an arranged document.");
		return false;
	}
	const FGeometry& Body = Editor->BlockList->GetCachedGeometry();
	const FVector2D Position = Body.LocalToAbsolute(Body.GetLocalSize() * .5f);
	if (!Editor->bMinimumMode && (!bVisible || Editor->AssetDropIndex(Position) == INDEX_NONE))
	{
		Error = TEXT("A hidden document has no drop geometry. Use range and F2 to drop in a cell.");
		return false;
	}

	// Only this session can choose the source filename. Never overwrite a preexisting file.
	const FString Name = FString::Printf(TEXT("Verification-%d.png"), ImageDrops + 1);
	const FString File = Root / Name;
	if (!FPaths::IsUnderDirectory(File, Root) || !MDHarborDropPrivate::WriteSample(File))
	{
		Error = TEXT("Could not create the generated PNG in private storage.");
		return false;
	}
	++ImageDrops;
	const int32 Before = Window->CurrentDraftAttachments.Num();
	const TSet<FKey> NoButtons;
	const FPointerEvent Pointer(0u, Position, Position, NoButtons, FKey(), 0.f, FModifierKeysState());
	const FDragDropEvent Event(Pointer, FExternalDragOperation::NewFiles({File}));
	const FGeometry Frame = Editor->GetCachedGeometry();
	if (!Editor->OnDragOver(Frame, Event).IsEventHandled() || !Editor->OnDrop(Frame, Event).IsEventHandled())
	{
		Error = TEXT("The active editor rejected the generated file event.");
		return false;
	}
	// A matching caption cannot establish ownership. Check the actual attachment and the target used by this surface.
	const TArray<FString>& Active = Window->CurrentDraftAttachments;
	const FString* Staged = Active.FindByPredicate([&Name](const FString& Path)
	{
		return FPaths::GetCleanFilename(Path).Equals(Name, ESearchCase::CaseSensitive);
	});
	if (Active.Num() != Before + 1 || !Staged)
	{
		Error = TEXT("The drop did not stage exactly one generated attachment.");
		return false;
	}
	// Cells use a logical key so neither pipe tables nor merged HTML cells contain machine paths.
	const FString Target = Editor->bMinimumMode ? MDHarborDraftFiles::CellImageTarget(*Staged) : *Staged;
	const FString& Markdown = Window->SheetEditor->GetMarkdownText();
	if (Target.IsEmpty() || !Markdown.Contains(Target, ESearchCase::CaseSensitive)
		|| !Window->ResolveActiveDraftImage(Target).Equals(*Staged, ESearchCase::CaseSensitive)
		|| (Editor->bMinimumMode && Markdown.Contains(*Staged, ESearchCase::CaseSensitive)))
	{
		Error = TEXT("The generated image does not resolve to the active draft attachment.");
		return false;
	}
	return true;
}
