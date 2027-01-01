/** @file Pass a Windows Shell file object through an isolated Slate editor, draft store and undo history. */
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS

#include "Documents/MDHarborDocument.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Async/Async.h"
#include "ImageUtils.h"
#include "Input/DragAndDrop.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <shellapi.h>
#include <shlobj.h>
#include <shlguid.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

namespace MDHarborShellDropTestsPrivate
{
	/** Return only the extracted path or a diagnostic that cannot expose a local filename. */
	struct FShellResult
	{
		FString Path;
		FString Error;
	};

	/** Report the failing Shell call without returning any user-specific error details. */
	static FShellResult Failure(const TCHAR* Stage, HRESULT Code)
	{
		return {FString(), FString::Printf(TEXT("Windows Shell %s failed (0x%08X)."), Stage, static_cast<uint32>(Code))};
	}

	/** Obtain the actual file data object from the Windows filesystem namespace in a private COM apartment. */
	static FShellResult ReadShellFile(const FString& NativePath)
	{
		// No OLE drag loop, clipboard, registered target or cursor input is involved.
		HRESULT Result = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
		if (FAILED(Result))
		{
			return Failure(TEXT("CoInitializeEx"), Result);
		}
		ON_SCOPE_EXIT { ::CoUninitialize(); };

		IShellItem* Item = nullptr;
		Result = ::SHCreateItemFromParsingName(*NativePath, nullptr, IID_PPV_ARGS(&Item));
		if (FAILED(Result) || !Item)
		{
			return Failure(TEXT("SHCreateItemFromParsingName"), Result);
		}
		ON_SCOPE_EXIT { Item->Release(); };

		IDataObject* Data = nullptr;
		Result = Item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&Data));
		if (FAILED(Result) || !Data)
		{
			return Failure(TEXT("BindToHandler"), Result);
		}
		ON_SCOPE_EXIT { Data->Release(); };

		// Use the same file format, aspect and storage type requested by WindowsWindow in UE 5.9.
		FORMATETC Format{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
		Result = Data->QueryGetData(&Format);
		if (Result != S_OK)
		{
			return Failure(TEXT("QueryGetData(CF_HDROP)"), Result);
		}
		STGMEDIUM Medium{};
		Result = Data->GetData(&Format, &Medium);
		if (Result != S_OK)
		{
			return Failure(TEXT("GetData(CF_HDROP)"), Result);
		}
		ON_SCOPE_EXIT { ::ReleaseStgMedium(&Medium); };
		if (Medium.tymed != TYMED_HGLOBAL || !Medium.hGlobal || ::GlobalSize(Medium.hGlobal) < sizeof(DROPFILES))
		{
			return Failure(TEXT("CF_HDROP storage"), DV_E_TYMED);
		}

		// Confirm that the Shell supplied Unicode filenames before asking it to extract the only entry.
		const DROPFILES* Header = static_cast<const DROPFILES*>(::GlobalLock(Medium.hGlobal));
		if (!Header)
		{
			return Failure(TEXT("GlobalLock"), E_FAIL);
		}
		const bool bWide = Header->fWide != 0 && Header->pFiles >= sizeof(DROPFILES)
			&& Header->pFiles + 2 * sizeof(WCHAR) <= ::GlobalSize(Medium.hGlobal);
		::GlobalUnlock(Medium.hGlobal);
		if (!bWide)
		{
			return Failure(TEXT("Unicode DROPFILES header"), DV_E_FORMATETC);
		}

		const HDROP Drop = reinterpret_cast<HDROP>(Medium.hGlobal);
		if (::DragQueryFileW(Drop, 0xffffffff, nullptr, 0) != 1)
		{
			return Failure(TEXT("entry count"), E_FAIL);
		}
		const uint32 Length = ::DragQueryFileW(Drop, 0, nullptr, 0);
		if (!Length || Length >= 32768)
		{
			return Failure(TEXT("filename length"), E_FAIL);
		}
		TArray<WCHAR> Buffer;
		Buffer.SetNumZeroed(static_cast<int32>(Length) + 1);
		if (::DragQueryFileW(Drop, 0, Buffer.GetData(), Buffer.Num()) != Length)
		{
			return Failure(TEXT("DragQueryFileW"), E_FAIL);
		}
		return {FString(static_cast<int32>(Length), Buffer.GetData()), FString()};
	}

	/** Write an actual PNG without consulting the user's files or overwriting another fixture. */
	static bool WriteImage(const FString& Path, TArray64<uint8>& Png)
	{
		TArray64<FColor> Pixels;
		Pixels.Init(FColor(50, 146, 224), 16);
		FImageUtils::PNGCompressImageArray(4, 4, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		return !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *Path, &IFileManager::Get(), FILEWRITE_NoReplaceExisting);
	}
}

/** Exercise a Shell-created CF_HDROP without opening or targeting a native window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborShellDropTest, "MDHarbor.Slate.ShellDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Stage the exact Unicode file returned by the Shell and verify its draft and reversible edit. */
bool FMDHarborShellDropTest::RunTest(const FString&)
{
	using namespace MDHarborShellDropTestsPrivate;
	MDHarborTests::FStorage Storage;
	const FString Directory = Storage.Root / TEXT("画像 テスト");
	const FString Name = TEXT("配置 図 01.png");
	const FString File = Directory / Name;
	TArray64<uint8> Png;
	if (!TestTrue(TEXT("Create a private image fixture with a Unicode path containing spaces"),
		FPaths::IsUnderDirectory(File, Storage.Root) && IFileManager::Get().MakeDirectory(*Directory, true)
		&& !IFileManager::Get().IsSymlink(*Directory) && WriteImage(File, Png)))
	{
		return false;
	}

	// Isolate COM from the editor's own apartment. All interfaces are released before the worker returns.
	const FShellResult Shell = Async(EAsyncExecution::Thread, [NativePath = File.Replace(TEXT("/"), TEXT("\\"))]
	{
		return ReadShellFile(NativePath);
	}).Get();
	if (!Shell.Error.IsEmpty())
	{
		AddError(Shell.Error);
		return false;
	}
	FString Normalized = Shell.Path;
	FPaths::NormalizeFilename(Normalized);
	if (!TestTrue(TEXT("The native data object contains only the generated PNG with its exact filename"),
		FPaths::IsSamePath(Normalized, File) && FPaths::GetCleanFilename(Normalized).Equals(Name, ESearchCase::CaseSensitive)))
	{
		return false;
	}

	FMDHarborSpec Spec;
	const FString Base = TEXT("Before drop");
	FMDHarborService& Service = Storage.Service;
	if (!TestTrue(TEXT("Prepare a private document with a known published version"),
		Service.CreateSpec(FString(), TEXT("ShellDrop"), Spec) && !Spec.Sheets.IsEmpty()
		&& Service.SaveSheetText(Spec.Id, Spec.Sheets[0], Base)))
	{
		return false;
	}

	FMDHarborDocument Document;
	Document.Open(Base);
	TArray<FString> Active;
	FMDHarborService::FAttachmentHistory History;
	int32 Drops = 0;
	int32 Edits = 0;
	FString Target;
	TSharedPtr<SMDHarborMarkdownEditor> Editor;
	// A detached cell accepts file drops without screen geometry. Its host stages only the verified source.
	SAssignNew(Editor, SMDHarborMarkdownEditor)
		.TableCellEditor(true)
		.OnImageFilesDropped(FOnMDHarborImageFilesDropped::CreateLambda([&](const TArray<FString>& Files, int32 At)
		{
			++Drops;
			if (Files.Num() != 1 || !Files[0].Equals(Shell.Path, ESearchCase::CaseSensitive) || At != INDEX_NONE)
			{
				return;
			}
			FString Filename;
			if (!Service.StageDraftAttachment(Spec.Id, Normalized, Target, Filename)
				|| !Filename.Equals(Name, ESearchCase::CaseSensitive) || !FPaths::IsUnderDirectory(Target, Storage.Root))
			{
				return;
			}
			Active.Add(Target);
			const FString Label = MDHarborInline::EscapeLabel(FPaths::GetBaseFilename(Filename));
			const FString Destination = MDHarborInline::FLinkFormat().Format(Target, true);
			Editor->InsertMarkdownSnippet(TEXT("![") + Label + TEXT("](") + Destination + TEXT(")"), At);
		}))
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Markdown)
		{
			if (Document.Edit(Markdown, 1., false))
			{
				++Edits;
			}
		}));
	Editor->SetMarkdownText(Base);
	const FDragDropEvent Event(FPointerEvent(), FExternalDragOperation::NewFiles({Shell.Path}));
	if (!TestTrue(TEXT("The detached cell accepts the Shell file without editing on hover"),
		Editor->OnDragOver(FGeometry(), Event).IsEventHandled() && Drops == 0 && Edits == 0))
	{
		return false;
	}
	if (!TestTrue(TEXT("One drop inserts one attachment as one visual edit"),
		Editor->OnDrop(FGeometry(), Event).IsEventHandled() && Drops == 1 && Edits == 1 && Active.Num() == 1
		&& Document.GetText() == Editor->GetMarkdownText() && Document.GetText().Contains(TEXT("![配置 図 01](<") + Target + TEXT(">)"))))
	{
		return false;
	}

	TArray64<uint8> Copy;
	const FString Inserted = Document.GetText();
	Service.UpdateDraftAttachments(Spec.Id, Inserted, Active, History);
	if (!TestTrue(TEXT("The staged image is identical and retained for history"), Active.Num() == 1
		&& History.Contains(Target) && FFileHelper::LoadFileToArray(Copy, *Target) && Copy == Png))
	{
		return false;
	}
	FMDHarborDraft Draft;
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	if (!TestTrue(TEXT("Save and reload the draft with exactly one attachment"),
		Service.SaveDraft(Spec.Id, Sheet.Id, Base, Inserted, Active) && Service.LoadDraft(Spec.Id, Sheet.Id, Draft)
		&& Draft.DraftText == Inserted && Draft.StagedAttachments == Active))
	{
		return false;
	}

	// The document model performs undo and redo directly, without sending key events or requesting focus.
	int32 Caret = INDEX_NONE;
	if (!TestTrue(TEXT("A single undo restores the original sheet"),
		Document.Undo(Caret) && Document.GetText() == Base && !Document.CanUndo()))
	{
		return false;
	}
	Service.UpdateDraftAttachments(Spec.Id, Document.GetText(), Active, History);
	TestTrue(TEXT("Undo unlinks the file and keeps it available to redo"), Active.IsEmpty() && History.Contains(Target));
	if (!TestTrue(TEXT("Redo restores the same image reference"), Document.Redo(Caret) && Document.GetText() == Inserted))
	{
		return false;
	}
	Service.UpdateDraftAttachments(Spec.Id, Document.GetText(), Active, History);
	FString Published;
	TestTrue(TEXT("Redo reuses the staged copy and leaves the published sheet unchanged"),
		Active.Num() == 1 && Active[0] == Target && Service.LoadSheetText(Spec.Id, Sheet, Published) && Published == Base);
	return true;
}

#endif
