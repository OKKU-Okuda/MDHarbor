/** @file Collect individual implementation references and reverse references from project source. */
#include "Storage/MDHarborService.h"

#include "Documents/MDHarborSourceEdit.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/Links/MDHarborLinkScan.h"

namespace MDHarborCoveragePrivate
{
	/** Restrict reverse lookup to C++ and module or target rules. */
	static bool IsSource(const FString& Path)
	{
		const FString Extension = FPaths::GetExtension(Path);
		return Extension == TEXT("h") || Extension == TEXT("cpp") || Extension == TEXT("cs");
	}

	/** Canonicalize local source paths and optional line numbers without stripping a plugin's root. */
	static FString SourcePath(FString Target)
	{
		Target.ReplaceInline(TEXT("\\"), TEXT("/"));
		if ((!Target.Contains(TEXT("Source/")) && !Target.Contains(TEXT("Plugins/"))) || Target.StartsWith(TEXT("ueasset:")))
		{
			return {};
		}
		Target = MDHarborLinkScan::StripTargetFragmentAndQuery(MDHarborLinkScan::CleanMarkdownTarget(MoveTemp(Target)));
		Target.RemoveFromStart(TEXT("file://"));
		if (Target.Contains(TEXT("://")) || !MDHarborLinkScan::DecodeLocalPath(Target))
		{
			return {};
		}

		int32 Colon;
		if (Target.FindLastChar(TEXT(':'), Colon) && Colon + 1 < Target.Len())
		{
			int32 At = Colon + 1;
			while (At < Target.Len() && FChar::IsDigit(Target[At]))
			{
				++At;
			}
			if (At == Target.Len())
			{
				Target.LeftInline(Colon);
			}
		}
		if (!IsSource(Target))
		{
			return {};
		}

		// Keep Plugins/Foo/Source/Bar.cpp intact, including when preceded by an absolute directory.
		if (!Target.StartsWith(TEXT("Source/")) && !Target.StartsWith(TEXT("Plugins/")))
		{
			const int32 Source = Target.Find(TEXT("/Source/"));
			const int32 Plugins = Target.Find(TEXT("/Plugins/"));
			const int32 Begin = Plugins != INDEX_NONE && (Source == INDEX_NONE || Plugins < Source) ? Plugins : Source;
			if (Begin == INDEX_NONE)
			{
				return {};
			}
			Target.RightChopInline(Begin + 1);
		}
		if (Target.Contains(TEXT("/../")) || Target.Contains(TEXT(":")))
		{
			return {};
		}
		return Target;
	}

	/** Accept bare file names and inline code examples in addition to explicit Markdown links. */
	static void VisitLoosePaths(const FString& Text, TFunctionRef<void(const FString&)> Visitor)
	{
		if (!Text.Contains(TEXT("Source")) && !Text.Contains(TEXT("Plugins")))
		{
			return;
		}
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);
		FMDHarborFenceState Fence;
		for (FString& Line : Lines)
		{
			if (Fence.Consume(Line) || Fence.IsInside() || (!Line.Contains(TEXT("Source")) && !Line.Contains(TEXT("Plugins"))))
			{
				continue;
			}
			for (TCHAR& Character : Line)
			{
				if (FCString::Strchr(TEXT("`\"'()[]{}<>|,;"), Character))
				{
					Character = TEXT(' ');
				}
			}
			TArray<FString> Tokens;
			Line.ParseIntoArrayWS(Tokens);
			for (const FString& Token : Tokens)
			{
				Visitor(Token);
			}
		}
	}

	/** Scan only actual source folders. Ignore generated, third-party and redirected trees. */
	static void FindMentions(const FString& Directory, const FMDHarborSpec& Spec, TArray<FString>& Out)
	{
		IFileManager& Manager = IFileManager::Get();
		if (Manager.IsSymlink(*Directory))
		{
			return;
		}
		Manager.IterateDirectory(*Directory, [&](const TCHAR* Path, bool bDirectory)
		{
			if (bDirectory)
			{
				const FString Name = FPaths::GetCleanFilename(Path);
				if (!Name.StartsWith(TEXT(".")) && Name != TEXT("ThirdParty") && Name != TEXT("Intermediate")
					&& Name != TEXT("Binaries") && Name != TEXT("Content") && Name != TEXT("Saved"))
				{
					FindMentions(Path, Spec, Out);
				}
				return true;
			}
			if (!IsSource(Path) || Manager.IsSymlink(Path))
			{
				return true;
			}
			FString Source;
			if (!FFileHelper::LoadFileToString(Source, Path))
			{
				return true;
			}
			if (!Source.Contains(Spec.Id) && (Spec.Title.IsEmpty() || !Source.Contains(Spec.Title)))
			{
				return true;
			}
			FString Relative = Path;
			FPaths::MakePathRelativeTo(Relative, *FPaths::ProjectDir());
			FPaths::NormalizeFilename(Relative);
			Out.AddUnique(MoveTemp(Relative));
			return true;
		});
	}
}

/** Count distinct canonical destinations, including different members on the same Unreal type. */
bool FMDHarborService::CollectImplementationCoverage(const FString& SpecId, FMDHarborImplementationCoverage& OutCoverage, const TMap<FString, FString>* SheetOverrides) const
{
	OutCoverage = FMDHarborImplementationCoverage();

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec))
	{
		return false;
	}

	using namespace MDHarborCoveragePrivate;
	TSet<FString> SeenAssets;
	TSet<FString> SeenSource;
	const FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	const auto AddSource = [&](const FString& Target)
	{
		FString Path = SourcePath(Target);
		if (Path.IsEmpty() || SeenSource.Contains(Path))
		{
			return;
		}
		SeenSource.Add(Path);
		const FString File = Project / Path;
		if (MDHarborLinkScan::ContainsSymlink(Project, File) || !FPaths::FileExists(File))
		{
			OutCoverage.MissingSourceFiles.Add(Path);
		}
		OutCoverage.ReferencedSourceFiles.Add(MoveTemp(Path));
	};

	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Stored;
		const FString* Text = SheetOverrides ? SheetOverrides->Find(Sheet.Id) : nullptr;
		if (!Text)
		{
			if (!LoadSheetText(Spec.Id, Sheet, Stored))
			{
				continue;
			}
			Text = &Stored;
		}
		MDHarborLinkScan::Visit(*Text, [&](const FString&, const FString& Target, int32)
		{
			if (!Target.StartsWith(TEXT("ueasset:")))
			{
				AddSource(Target);
				return;
			}
			if (SeenAssets.Contains(Target))
			{
				return;
			}
			SeenAssets.Add(Target);
			OutCoverage.ReferencedAssets.Add(Target);
			if (!IsAssetReferenceValid(Target))
			{
				OutCoverage.MissingAssets.Add(Target);
			}
		});
		VisitLoosePaths(*Text, AddSource);
	}

	FindMentions(FPaths::ProjectDir() / TEXT("Source"), Spec, OutCoverage.SourceFilesReferencingSpec);
	for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetDiscoveredPlugins())
	{
		if (Plugin->GetLoadedFrom() != EPluginLoadedFrom::Project)
		{
			continue;
		}
		const FString Directory = Plugin->GetBaseDir() / TEXT("Source");
		if (FPaths::IsUnderDirectory(Directory, FPaths::ProjectPluginsDir()))
		{
			FindMentions(Directory, Spec, OutCoverage.SourceFilesReferencingSpec);
		}
	}
	OutCoverage.SourceFilesReferencingSpec.Sort();
	return true;
}
