/** @file Read and save reusable templates, then stage a complete document in one transaction. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "Storage/Serialization/MDHarborJson.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

namespace MDHarborTemplatesPrivate
{
	using MDHarborJson::GetStringField;
	using MDHarborJson::JsonToStringArray;
	using MDHarborJson::StringArrayToJson;

	/** Supply a default body when an older template has no explicit sheets. */
	static FMDHarborTemplate JsonToTemplate(const FString& TemplateId, const TSharedPtr<FJsonObject>& Object)
	{
		FMDHarborTemplate Template;
		Template.Id = TemplateId;
		Template.Title = GetStringField(Object, TEXT("title"), TemplateId);
		Template.Description = GetStringField(Object, TEXT("description"));
		Template.Status = GetStringField(Object, TEXT("status"), TEXT("Draft"));
		Template.Tags = JsonToStringArray(Object, TEXT("tags"));

		const TArray<TSharedPtr<FJsonValue>>* Sheets = nullptr;
		if (Object.IsValid() && Object->TryGetArrayField(TEXT("sheets"), Sheets))
		{
			for (const TSharedPtr<FJsonValue>& SheetValue : *Sheets)
			{
				const TSharedPtr<FJsonObject> SheetObject = SheetValue.IsValid() ? SheetValue->AsObject() : nullptr;
				if (!SheetObject.IsValid())
				{
					continue;
				}

				FMDHarborTemplateSheet Sheet;
				Sheet.Title = GetStringField(SheetObject, TEXT("title"), NSLOCTEXT("MDHarbor", "Overview", "Overview").ToString());
				Sheet.Body = GetStringField(SheetObject, TEXT("body"), FString::Printf(TEXT("# %s") LINE_TERMINATOR LINE_TERMINATOR, *Sheet.Title));
				Template.Sheets.Add(MoveTemp(Sheet));
			}
		}

		if (Template.Sheets.IsEmpty())
		{
			FMDHarborTemplateSheet Sheet;
			Sheet.Title = Template.Title.IsEmpty() ? NSLOCTEXT("MDHarbor", "Overview", "Overview").ToString() : Template.Title;
			Sheet.Body = FString::Printf(TEXT("# %s") LINE_TERMINATOR LINE_TERMINATOR, *Sheet.Title);
			Template.Sheets.Add(MoveTemp(Sheet));
		}
		return Template;
	}

	/** Write only template fields, excluding document identities and edit history. */
	static TSharedPtr<FJsonObject> TemplateToJson(const FMDHarborTemplate& Template)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("title"), Template.Title);
		Object->SetStringField(TEXT("description"), Template.Description);
		Object->SetStringField(TEXT("status"), Template.Status);
		Object->SetArrayField(TEXT("tags"), StringArrayToJson(Template.Tags));

		TArray<TSharedPtr<FJsonValue>> Sheets;
		Sheets.Reserve(Template.Sheets.Num());
		for (const FMDHarborTemplateSheet& Sheet : Template.Sheets)
		{
			TSharedPtr<FJsonObject> SheetObject = MakeShared<FJsonObject>();
			SheetObject->SetStringField(TEXT("title"), Sheet.Title);
			SheetObject->SetStringField(TEXT("body"), Sheet.Body);
			Sheets.Add(MakeShared<FJsonValueObject>(SheetObject));
		}
		Object->SetArrayField(TEXT("sheets"), Sheets);
		return Object;
	}

	/** Replace invalid filename characters without modifying the saved title. */
	static FString MakeSafeTemplateFileBaseName(FString Title)
	{
		Title.TrimStartAndEndInline();
		MDHarborLibrary::SanitizeFileNameInline(Title);
		return Title.IsEmpty() ? FString(TEXT("Template")) : Title;
	}

	/** Never follow a redirected library, template store or category. */
	static bool IsLocalDirectory(const FString& Directory)
	{
		IFileManager& Files = IFileManager::Get();
		const FString Store = FPaths::GetPath(Directory);
		return !Files.IsSymlink(*FPaths::GetPath(Store)) && !Files.IsSymlink(*Store) && !Files.IsSymlink(*Directory);
	}

	/** An existing customization in either store takes precedence over a newly generated example. */
	static bool IsTaken(const FString& Path)
	{
		IFileManager& Files = IFileManager::Get();
		if (Files.FileExists(*Path) || Files.IsSymlink(*Path) || Files.DirectoryExists(*Path))
		{
			return true;
		}
		const FString Other = MDHarborStorageLayout::OtherTemplateDirectory(FPaths::GetPath(Path));
		return IsLocalDirectory(Other) && Files.FileExists(*(Other / FPaths::GetCleanFilename(Path)));
	}

	/** Preserve earlier templates even when two authors choose the same title. */
	static FString MakeUniqueTemplatePath(const FString& TemplateDir, const FString& TemplateTitle)
	{
		const FString BaseName = MakeSafeTemplateFileBaseName(TemplateTitle);
		FString CandidatePath = FPaths::Combine(TemplateDir, BaseName + TEXT(".json"));
		for (int32 Suffix = 2; IsTaken(CandidatePath); ++Suffix)
		{
			CandidatePath = FPaths::Combine(TemplateDir, FString::Printf(TEXT("%s_%d.json"), *BaseName, Suffix));
		}
		return CandidatePath;
	}

	/** Keep different versions accessible in the template menu without duplicating identical files. */
	static void AppendDirectory(const FString& Directory, TMap<FString, TSharedPtr<FJsonObject>>& Loaded, TArray<FMDHarborTemplate>& Out)
	{
		if (!IsLocalDirectory(Directory) || !FPaths::DirectoryExists(Directory))
		{
			return;
		}
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
		Out.Reserve(Out.Num() + Files.Num());
		for (const FString& FileName : Files)
		{
			TSharedPtr<FJsonObject> Object;
			const FString Path = Directory / FileName;
			if (IFileManager::Get().IsSymlink(*Path) || !MDHarborJson::ReadJsonObjectFile(Path, Object))
			{
				continue;
			}
			const FString Id = FPaths::GetBaseFilename(FileName);
			FMDHarborTemplate Template = JsonToTemplate(Id, Object);
			if (const TSharedPtr<FJsonObject>* Existing = Loaded.Find(Id))
			{
				if (FJsonValueObject(*Existing) == FJsonValueObject(Object))
				{
					continue;
				}
				// The existing menu uses the ID to distinguish equal titles. Leave the title untouched.
				Template.Id = FPaths::GetCleanFilename(FPaths::GetPath(Directory)) / Id;
			}
			else
			{
				Loaded.Add(Id, Object);
			}
			Out.Add(MoveTemp(Template));
		}
	}

	/** Load readable template files from the selected library and sort equal titles by identifier. */
	static bool LoadDirectory(const FString& Directory, TArray<FMDHarborTemplate>& Out)
	{
		Out.Reset();
		TMap<FString, TSharedPtr<FJsonObject>> Loaded;
		AppendDirectory(Directory, Loaded, Out);
		AppendDirectory(MDHarborStorageLayout::OtherTemplateDirectory(Directory), Loaded, Out);
		Out.Sort([](const FMDHarborTemplate& Left, const FMDHarborTemplate& Right)
		{
			return Left.Title == Right.Title ? Left.Id < Right.Id : Left.Title < Right.Title;
		});
		return true;
	}

	/** Publish a fully written JSON file only if the name remains unclaimed. */
	static bool WriteNew(const FString& Path, const FMDHarborTemplate& Template)
	{
		FMDHarborFileBatch Batch;
		const FString Temporary = Batch.Stage(Path, false);
		return !Temporary.IsEmpty() && MDHarborJson::WriteJsonObjectFile(Temporary, TemplateToJson(Template)) && Batch.Commit();
	}

	/** Save a new user template without overwriting a customization in either store. */
	static bool Save(const FString& Directory, const FMDHarborTemplate& Template, FString& OutPath)
	{
		OutPath.Reset();
		if (!IsLocalDirectory(Directory) || !IFileManager::Get().MakeDirectory(*Directory, true))
		{
			return false;
		}
		const FString Path = MakeUniqueTemplatePath(Directory, Template.Title);
		if (!WriteNew(Path, Template))
		{
			return false;
		}
		OutPath = Path;
		return true;
	}
}

/** Create localized starter files only when missing. */
void FMDHarborService::EnsureDefaultTemplates() const
{
	// Translate new template content once. Existing templates remain user-authored files.
	const auto MakeSheet = [](const FText& Title, const TArray<FText>& Sections)
	{
		FMDHarborTemplateSheet Sheet;
		Sheet.Title = Title.ToString();
		Sheet.Body = FString::Printf(TEXT("# %s") LINE_TERMINATOR, *Sheet.Title);
		for (const FText& Section : Sections)
		{
			Sheet.Body += FString::Printf(LINE_TERMINATOR TEXT("## %s") LINE_TERMINATOR, *Section.ToString());
		}
		return Sheet;
	};

	const FString SpecTemplatePath = FPaths::Combine(GetSpecTemplateDir(), TEXT("GameFeature.json"));
	if (MDHarborTemplatesPrivate::IsLocalDirectory(GetSpecTemplateDir()) && !MDHarborTemplatesPrivate::IsTaken(SpecTemplatePath))
	{
		FMDHarborTemplate Template;
		Template.Title = NSLOCTEXT("MDHarborTemplates", "FeatureTitle", "Game feature specification").ToString();
		Template.Description = NSLOCTEXT("MDHarborTemplates", "FeatureDescription", "Document a feature’s purpose, controls, data and implementation references.").ToString();
		Template.Status = TEXT("Draft");
		Template.Tags = { TEXT("feature") };
		Template.Sheets = {
			MakeSheet(NSLOCTEXT("MDHarbor", "Overview", "Overview"), {
				NSLOCTEXT("MDHarborTemplates", "Purpose", "Purpose"),
				NSLOCTEXT("MDHarborTemplates", "PlayerExperience", "Player experience"),
				NSLOCTEXT("MDHarborTemplates", "Decisions", "Decisions")
			}),
			MakeSheet(NSLOCTEXT("MDHarborTemplates", "Specification", "Specification"), {
				NSLOCTEXT("MDHarborTemplates", "Input", "Input"),
				NSLOCTEXT("MDHarborTemplates", "Processing", "Processing"),
				NSLOCTEXT("MDHarborTemplates", "Output", "Output")
			}),
			MakeSheet(NSLOCTEXT("MDHarborTemplates", "ImplementationReferences", "Implementation references"), {
				NSLOCTEXT("MDHarborTemplates", "Source", "Source"),
				NSLOCTEXT("MDHarborTemplates", "Assets", "Assets")
			})
		};
		MDHarborTemplatesPrivate::WriteNew(SpecTemplatePath, Template);
	}

	const FString SheetTemplatePath = FPaths::Combine(GetSheetTemplateDir(), TEXT("ImplementationNotes.json"));
	if (MDHarborTemplatesPrivate::IsLocalDirectory(GetSheetTemplateDir()) && !MDHarborTemplatesPrivate::IsTaken(SheetTemplatePath))
	{
		FMDHarborTemplate Template;
		Template.Title = NSLOCTEXT("MDHarborTemplates", "ImplementationNotes", "Implementation notes").ToString();
		Template.Description = NSLOCTEXT("MDHarborTemplates", "NotesDescription", "Add a sheet to track related source files and assets.").ToString();
		Template.Status = TEXT("Draft");
		Template.Sheets = {
			MakeSheet(NSLOCTEXT("MDHarborTemplates", "ImplementationNotes", "Implementation notes"), {
				NSLOCTEXT("MDHarborTemplates", "RelatedSource", "Related source files"),
				NSLOCTEXT("MDHarborTemplates", "RelatedAssets", "Related assets"),
				NSLOCTEXT("MDHarborTemplates", "TestResults", "Test results")
			})
		};
		MDHarborTemplatesPrivate::WriteNew(SheetTemplatePath, Template);
	}
}

/** Read whole-document templates. */
bool FMDHarborService::LoadSpecTemplates(TArray<FMDHarborTemplate>& OutTemplates) const
{
	EnsureDefaultTemplates();
	return MDHarborTemplatesPrivate::LoadDirectory(GetSpecTemplateDir(), OutTemplates);
}

/** Read individual sheet templates. */
bool FMDHarborService::LoadSheetTemplates(TArray<FMDHarborTemplate>& OutTemplates) const
{
	EnsureDefaultTemplates();
	return MDHarborTemplatesPrivate::LoadDirectory(GetSheetTemplateDir(), OutTemplates);
}

/** Save a reusable document outline. */
bool FMDHarborService::SaveSpecTemplate(const FMDHarborTemplate& Template, FString& OutTemplatePath) const
{
	return MDHarborTemplatesPrivate::Save(GetSpecTemplateDir(), Template, OutTemplatePath);
}

/** Save a reusable sheet. */
bool FMDHarborService::SaveSheetTemplate(const FMDHarborTemplate& Template, FString& OutTemplatePath) const
{
	return MDHarborTemplatesPrivate::Save(GetSheetTemplateDir(), Template, OutTemplatePath);
}

/** Stage all sheets and their manifest before publishing the new document. */
bool FMDHarborService::CreateSpecFromTemplate(const FString& FolderPath, const FString& DocumentName, const FMDHarborTemplate& Template, FMDHarborSpec& OutSpec)
{
	if (Template.Sheets.IsEmpty())
	{
		return CreateSpec(FolderPath, DocumentName, OutSpec);
	}
	FText Error;
	const FString Name = DocumentName.TrimStartAndEnd();
	if (!IsValidDocumentName(Name, &Error) || !EnsureStorage())
	{
		return false;
	}
	const FString Folder = NormalizeFolderPath(FolderPath);
	const FString Title = Folder.IsEmpty() ? MakeUniqueSpecName(Name) : Name;
	FMDHarborSpec Candidate;
	if (!PrepareImport(Folder, Title, Candidate, Error) || Candidate.Title != Title)
	{
		return false;
	}
	Candidate.Status = Template.Status.IsEmpty() ? TEXT("Draft") : Template.Status;
	Candidate.Tags = Template.Tags;

	// Reserve a fresh folder. No temporary overview sheet is exposed to other editor windows.
	FMDHarborTransferFiles Files(GetSpecDir(Candidate.Id));
	if (!Files.Begin(true))
	{
		return false;
	}
	TMap<FString, FString> Bodies;
	for (const FMDHarborTemplateSheet& Source : Template.Sheets)
	{
		FMDHarborSheet Sheet;
		Sheet.Id = Sheet.Title = MakeUniqueSheetTitle(Candidate, Source.Title);
		Sheet.Path = MakeSheetPath(Candidate, Sheet.Title);
		Sheet.Order = (Candidate.Sheets.Num() + 1) * 10;
		const FString& Body = Bodies.Add(Sheet.Id, Source.Body.IsEmpty()
			? FString::Printf(TEXT("# %s") LINE_TERMINATOR LINE_TERMINATOR, *Sheet.Title) : Source.Body);
		if (!Files.StageText(Sheet.Path, Body))
		{
			return false;
		}
		Candidate.Sheets.Add(MoveTemp(Sheet));
	}
	Candidate.SheetCount = Candidate.Sheets.Num();
	SyncAssetReferences(Candidate, FString(), FString(), &Bodies);
	if (!SaveSpecToFile(Candidate, Files.StageManifest()) || !Files.Commit())
	{
		return false;
	}
	OutSpec = MoveTemp(Candidate);
	RebuildCache();
	return true;
}

/** Append the first sheet of a template using normal sheet identity and draft checks. */
bool FMDHarborService::AddSheetFromTemplate(const FString& SpecId, const FMDHarborTemplate& Template, FMDHarborSheet& OutSheet)
{
	if (Template.Sheets.IsEmpty())
	{
		return AddSheet(SpecId, Template.Title, OutSheet);
	}
	const FMDHarborTemplateSheet& Sheet = Template.Sheets[0];
	return AppendSheet(SpecId, Sheet.Title, &Sheet.Body, OutSheet);
}
