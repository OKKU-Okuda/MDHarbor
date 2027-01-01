/** @file Create and release modeless readers without transferring ownership of the active document. */
#include "UI/Window/SMDHarborWindow.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborPreviewWindowsPrivate
{
	/** Prefer the centre of the owner's monitor, then expose another title bar on each diagonal step. */
	FVector2f FindPosition(const FSlateRect& Area, const FVector2f& Size, const TArray<TWeakPtr<SMDHarborQuickPreview>>& Readers)
	{
		TArray<FVector2f> Occupied;
		for (const TWeakPtr<SMDHarborQuickPreview>& Entry : Readers)
		{
			if (const TSharedPtr<SMDHarborQuickPreview> Reader = Entry.Pin())
			{
				if (const TSharedPtr<SWindow> Host = FSlateApplication::Get().FindWidgetWindow(Reader.ToSharedRef()))
				{
					Occupied.Emplace(Host->GetPositionInScreen());
				}
			}
		}

		constexpr float Step = 40.f;
		const FVector2f Center((Area.Left + Area.Right - Size.X) * .5f, (Area.Top + Area.Bottom - Size.Y) * .5f);
		const int32 Side = FMath::Max(0, FMath::FloorToInt((Center.X - Area.Left - 12.f) / Step));
		const int32 Height = FMath::Max(0, FMath::FloorToInt((Center.Y - Area.Top - 12.f) / Step));
		const int32 Columns = Side * 2 + 1;
		const int32 Rows = Height * 2 + 1;
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				const int32 X = (Column + Row + Side) % Columns - Side;
				const int32 Y = (Row + Height) % Rows - Height;
				const FVector2f Candidate = Center + FVector2f(X * Step, Y * Step);
				// Allow for native window borders and for a reader the user moved between slots.
				if (!Occupied.ContainsByPredicate([Candidate](const FVector2f& Position)
				{
					return Candidate.Equals(Position, 28.f);
				}))
				{
					return Candidate;
				}
			}
		}
		return Center;
	}
}

/** Take a single snapshot after the current editor has accepted its input. */
FReply SMDHarborWindow::OpenQuickPreview()
{
	if (bHasCurrentSpec && SheetEditor && !bSheetLoadFailed && !HasPendingPageLoad())
	{
		PreviewPage(CurrentSpec.Id, CurrentSheetId);
	}
	return FReply::Handled();
}

/** Compare accepted input on change. A display binding must never rescan Markdown or ask the IME to commit. */
void SMDHarborWindow::RefreshPreviewSources()
{
	if (bShuttingDown)
	{
		return;
	}
	for (const TWeakPtr<SMDHarborQuickPreview>& Entry : QuickPreviews)
	{
		if (const TSharedPtr<SMDHarborQuickPreview> Preview = Entry.Pin())
		{
			Preview->RefreshEditorComparison();
		}
	}
}

/** Bind weak editor callbacks for both initially opened snapshots and explicit updates. */
TSharedRef<SMDHarborQuickPreview> SMDHarborWindow::CreatePreviewReader()
{
	using FReader = SMDHarborQuickPreview;
	const auto CanRead = [this](const FString& Owner, const FString& Id)
	{
		return !bShuttingDown && Service && bHasCurrentSpec && !bSheetLoadFailed && SheetEditor
			&& CurrentSpec.Id == Owner && CurrentSheetId == Id;
	};
	const FReader::FCompareEditor Compare = FReader::FCompareEditor::CreateSPLambda(this,
		[this, CanRead](const FString& Owner, const FString& Id, const FString& Copy)
		{
			// Most keystrokes change the length. Only compare equal-length text, including undo and replacements.
			if (!CanRead(Owner, Id) || (Copy.Len() == CurrentSheetMarkdown.Len()
				&& Copy.Equals(CurrentSheetMarkdown, ESearchCase::CaseSensitive)))
			{
				return FReader::EEditorDifference::None;
			}
			return bIsEditing && bSheetTextChanged ? FReader::EEditorDifference::Unsaved : FReader::EEditorDifference::Saved;
		});
	const FReader::FCaptureEditor Capture = FReader::FCaptureEditor::CreateSPLambda(this,
		[this, CanRead](FReader& Target, const FString& Owner, const FString& Id, int32 Offset)
		{
			if (!CanRead(Owner, Id))
			{
				return false;
			}

			// Freeze the exact active files. A later sheet switch must not change this preview's permissions.
			FMDHarborService::FAttachmentHistory Files;
			for (const FString& Path : CurrentDraftAttachments)
			{
				if (const TSharedPtr<FMDHarborHistoryAttachment>* Entry = AttachmentHistory.Find(Path))
				{
					Files.Add(Path, *Entry);
				}
			}
			const FOnMDHarborResolveDraftImage Images = FOnMDHarborResolveDraftImage::CreateLambda(
				[Storage = Service, Document = CurrentSpec.Id, Active = CurrentDraftAttachments, Files = MoveTemp(Files)](const FString& Link)
				{
					return Storage->ResolveDraftImage(Document, Link, Active, Files);
				});
			// The session body contains confirmed input only. Never read or flush an in-progress composition.
			Target.Snapshot(CurrentSpec, CurrentSheetId, CurrentSheetMarkdown, bIsEditing && bSheetTextChanged, Offset, Images);
			return true;
		});
	const TSharedRef<SMDHarborQuickPreview> Preview = SNew(SMDHarborQuickPreview, Service.ToSharedRef())
		.OnOpenTarget(this, &SMDHarborWindow::OpenMarkdownLinkTarget)
		.OnBrowseTarget(this, &SMDHarborWindow::BrowseMarkdownLinkTarget)
		.OnInspect(this, &SMDHarborWindow::ShowReferenceDetails)
		.OnCompareEditor(Compare)
		.OnCaptureEditor(Capture);
	QuickPreviews.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
	QuickPreviews.Add(Preview);
	return Preview;
}

/** Anchor each independent reader to the editor's monitor, cascading away from earlier windows. */
void SMDHarborWindow::PreviewPage(const FString& SpecId, const FString& SheetId)
{
	if (bShuttingDown || !Service || SpecId.IsEmpty() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const bool bVisible = bHasCurrentSpec && !bSheetLoadFailed && SheetEditor && SpecId == CurrentSpec.Id
		&& (SheetId.IsEmpty() || SheetId == CurrentSheetId);
	if (bVisible && !SheetEditor->PrepareForEditorCommand())
	{
		return;
	}
	FSlateApplication& App = FSlateApplication::Get();
	const TSharedPtr<SWindow> Owner = App.FindWidgetWindow(AsShared());
	const FSlateRect Area = App.GetWorkArea(Owner ? Owner->GetRectInScreen() : GetCachedGeometry().GetLayoutBoundingRect());
	const float Width = FMath::Min(980.f, Area.GetSize().X * .76f);
	const float Height = FMath::Min(850.f, Area.GetSize().Y * .76f);
	const FVector2f Size(Width, Height);
	const FVector2f Position = MDHarborPreviewWindowsPrivate::FindPosition(Area, Size, QuickPreviews);
	const TSharedRef<SMDHarborQuickPreview> Reader = CreatePreviewReader();
	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(NSLOCTEXT("MDHarborPreview", "Title", "Quick preview"))
		.ClientSize(Size).MinWidth(360.f).MinHeight(240.f)
		.AutoCenter(EAutoCenter::None).ScreenPosition(Position)
		.AdjustInitialSizeAndPositionForDPIScale(false)
		[Reader];
	// Closing an individual window must revoke its resolver even if another UI object still holds the reader.
	Window->SetOnWindowClosed(FOnWindowClosed::CreateLambda(
		[Weak = TWeakPtr<SMDHarborQuickPreview>(Reader), Editor = TWeakPtr<SMDHarborWindow>(SharedThis(this))](const TSharedRef<SWindow>&)
		{
			if (const TSharedPtr<SMDHarborQuickPreview> Preview = Weak.Pin())
			{
				Preview->Shutdown();
			}
			if (const TSharedPtr<SMDHarborWindow> Parent = Editor.Pin())
			{
				Parent->QuickPreviews.RemoveAll([&Weak](const TWeakPtr<SMDHarborQuickPreview>& Entry)
				{
					return !Entry.IsValid() || Entry.Pin() == Weak.Pin();
				});
			}
		}));
	App.AddWindow(Window, false);
	if (!bVisible || !Reader->CaptureEditor(SpecId, CurrentSheetId, SheetEditor->GetViewOffset()))
	{
		Reader->Read(SpecId, SheetId);
	}
	Window->ShowWindow();
	// Set focus once. A permanent activation target would override SWindow's restoration of the find field.
	App.SetKeyboardFocus(Reader, EFocusCause::WindowActivate);
}

/** Destroy readers before removing extension callbacks or unloading optional renderers. */
void SMDHarborWindow::CloseQuickPreviews()
{
	for (const TWeakPtr<SMDHarborQuickPreview>& Entry : QuickPreviews)
	{
		if (const TSharedPtr<SMDHarborQuickPreview> Reader = Entry.Pin())
		{
			Reader->Shutdown();
			if (!FSlateApplication::IsInitialized())
			{
				continue;
			}
			if (const TSharedPtr<SWindow> Host = FSlateApplication::Get().FindWidgetWindow(Reader.ToSharedRef()))
			{
				Host->SetOnWindowClosed(FOnWindowClosed());
				Host->SetContent(SNullWidget::NullWidget);
				Host->RequestDestroyWindow();
			}
		}
	}
	QuickPreviews.Reset();
}
