/** @file Registry-only owner search and explicit, metadata-only member verification. */
#include "Integrations/References/MDHarborReflection.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "String/ParseTokens.h"

#include "Algo/BinarySearch.h"
#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Blueprint/BlueprintSupport.h"
#include "EditorCategoryUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataAsset.h"
#include "Engine/TimelineTemplate.h"
#include "Integrations/References/MDHarborGeneratedEvents.h"
#include "Interfaces/IPluginManager.h"
#include "Interfaces/IProjectManager.h"
#include "Misc/PackageName.h"
#include "PluginDescriptor.h"
#include "ProjectDescriptor.h"
#include "UObject/Class.h"
#include "UObject/GarbageCollection.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "MDHarborReflection"

namespace MDHarborReflection
{
	using FInfo = FMDHarborReferenceInfo;
	using EKind = EMDHarborReferenceKind;
	using EResolution = FMDHarborReflection::EResolution;

	/** Restrict live reflection to periods in which UObject iteration and synchronous loads are safe. */
	static bool CanInspect()
	{
		return IsInGameThread() && !IsGarbageCollecting() && !UE::IsSavingPackage();
	}

	/** Hidden type metadata can apply to all descendants, including a script struct that declares BlueprintType. */
	static bool IsHiddenType(const UStruct& Type)
	{
		return Type.HasMetaData(TEXT("BlueprintInternalUseOnly")) || Type.HasMetaData(TEXT("Hidden"))
			|| Type.HasMetaDataHierarchical(TEXT("BlueprintInternalUseOnlyHierarchical")) != nullptr;
	}

	/** Exclude stale hot-reload classes, compiler intermediates and private implementation details. */
	static bool IsNativeOwner(const UStruct* Type)
	{
		if (!IsValid(Type) || Type->HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed)
			|| !Type->GetOutermost()->HasAnyPackageFlags(PKG_CompiledIn))
		{
			return false;
		}
		if (const UClass* Class = Cast<UClass>(Type))
		{
			if (!Class->HasAnyClassFlags(CLASS_Native)
				|| Class->HasAnyClassFlags(CLASS_CompiledFromBlueprint | CLASS_Hidden | CLASS_Deprecated | CLASS_NewerVersionExists))
			{
				return false;
			}
		}
		else
		{
			const UScriptStruct* Struct = Cast<UScriptStruct>(Type);
			if (!Struct || !(Struct->StructFlags & STRUCT_Native) || (Struct->StructFlags & STRUCT_NewerVersionExists)
				|| !Struct->HasMetaData(TEXT("BlueprintType")) || Struct->HasMetaData(TEXT("NotBlueprintType")))
			{
				return false;
			}
		}
		return !IsHiddenType(*Type);
	}

	/** Keep translated labels separate from the script path used in Markdown. */
	static FInfo DescribeNative(const UStruct& Type)
	{
		FInfo Info;
		Info.Reference.Path = Type.GetPathName();
		Info.OwnerType = Type.IsA<UClass>() ? TEXT("Class") : TEXT("Struct");
		Info.DisplayName = Type.GetDisplayNameText().ToString();
		Info.Signature = FString(Type.GetPrefixCPP()) + Type.GetName();
		Info.DeclaringClass = Info.Reference.Path;
		return Info;
	}

	/** Asset class names are available even if neither the class nor the asset has been loaded. */
	static FInfo DescribeAsset(const FAssetData& Asset, const TCHAR* Kind)
	{
		FInfo Info;
		Info.Reference.Path = Asset.GetObjectPathString();
		Info.OwnerType = Kind;
		Info.DisplayName = Asset.GetTagValueRef<FString>(FBlueprintTags::BlueprintDisplayName).TrimStartAndEnd();
		if (Info.DisplayName.IsEmpty())
		{
			Info.DisplayName = Asset.GetTagValueRef<FText>(TEXT("DisplayName")).ToString().TrimStartAndEnd();
		}
		if (Info.DisplayName.IsEmpty())
		{
			Info.DisplayName = Asset.AssetName.ToString();
		}
		Info.Signature = Asset.AssetClassPath.GetAssetName().ToString();
		Info.DeclaringClass = Asset.AssetClassPath.ToString();
		return Info;
	}

	/** Rank exact and prefix matches before substring matches, with a stable path tie breaker. */
	struct FCandidate
	{
		FInfo Info;
		int32 Rank;

		/** Keep ties deterministic regardless of asset registry or UObject iteration order. */
		bool operator<(const FCandidate& Other) const
		{
			if (Rank != Other.Rank)
			{
				return Rank < Other.Rank;
			}
			const int32 ByName = Info.DisplayName.Compare(Other.Info.DisplayName, ESearchCase::IgnoreCase);
			return ByName != 0 ? ByName < 0 : Info.Reference.Path < Other.Info.Reference.Path;
		}
	};

	/** Populate both native module names and mounted content roots for the active project. */
	static void ProjectScope(TSet<FName>& Modules, TArray<FName>& Roots)
	{
		Roots.Add(TEXT("/Game"));
		const auto AddModules = [&Modules](const auto& Descriptors)
		{
			for (const FModuleDescriptor& Module : Descriptors)
			{
				Modules.Add(FName(*(TEXT("/Script/") + Module.Name.ToString())));
			}
		};
		if (const FProjectDescriptor* Project = IProjectManager::Get().GetCurrentProject())
		{
			AddModules(Project->Modules);
		}
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
		{
			if (Plugin->GetLoadedFrom() != EPluginLoadedFrom::Project)
			{
				continue;
			}
			AddModules(Plugin->GetDescriptor().Modules);
			if (!Plugin->CanContainContent() || !Plugin->IsMounted())
			{
				continue;
			}
			FString Root = Plugin->GetMountedAssetPath();
			Root.RemoveFromEnd(TEXT("/"));
			if (!Root.IsEmpty())
			{
				Roots.AddUnique(FName(*Root));
			}
		}
	}
}

/** Search project owners first. A nonempty query also considers engine types. No assets are loaded. */
TArray<FMDHarborReferenceInfo> FMDHarborReflection::FindOwners(const FString& Query, bool bNative, bool bAssets, int32 Limit)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::FindOwners);

	using namespace MDHarborReflection;
	if (Limit <= 0 || (!bNative && !bAssets) || !CanInspect())
	{
		return {};
	}
	const FString Search = Query.TrimStartAndEnd();
	TSet<FName> Modules;
	FARFilter Filter;
	ProjectScope(Modules, Filter.PackagePaths);
	TArray<FCandidate> Candidates;

	// Keep only the requested best matches so large projects do not allocate a full results list.
	const auto Consider = [&](FInfo Info, const FString& Name, bool bProject)
	{
		const bool bExact = Name == Search || Info.Reference.Path == Search || Info.DisplayName == Search
			|| (Info.Reference.IsNative() && Info.Signature == Search);
		const bool bPrefix = Name.StartsWith(Search) || Info.DisplayName.StartsWith(Search);
		if (!Search.IsEmpty() && !bExact && !bPrefix && !Info.DisplayName.Contains(Search)
			&& !Info.Reference.Path.Contains(Search) && !(Info.Reference.IsNative() && Info.Signature.Contains(Search)))
		{
			return;
		}
		const int32 Rank = (bExact ? 0 : bPrefix ? 2 : 4) + (bProject ? 0 : 1);
		FCandidate Candidate{MoveTemp(Info), Rank};
		if (Candidates.Num() == Limit && !(Candidate < Candidates.Last()))
		{
			return;
		}
		const int32 At = Algo::LowerBound(Candidates, Candidate);
		if (Candidates.IsValidIndex(At) && Candidates[At].Info.Reference.Path == Candidate.Info.Reference.Path)
		{
			return;
		}
		if (Candidate.Info.Reference.Target().IsEmpty())
		{
			return;
		}
		Candidates.Insert(MoveTemp(Candidate), At);
		if (Candidates.Num() > Limit)
		{
			Candidates.Pop(EAllowShrinking::No);
		}
	};

	if (bNative && (!Search.StartsWith(TEXT("/")) || Search.StartsWith(TEXT("/Script/"))))
	{
		const auto Native = [&](UStruct* Type)
		{
			const bool bProject = Modules.Contains(Type->GetOutermost()->GetFName());
			if ((!bProject && Search.IsEmpty()) || !IsNativeOwner(Type))
			{
				return;
			}
			Consider(DescribeNative(*Type), Type->GetName(), bProject);
		};
		for (UClass* Class : TObjectRange<UClass>())
		{
			Native(Class);
		}
		for (UScriptStruct* Struct : TObjectRange<UScriptStruct>())
		{
			Native(Struct);
		}
	}

	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (bAssets && Registry && !Search.StartsWith(TEXT("/Script/")))
	{
		// Separate recursive class filters identify unloaded Blueprint-derived data assets as well.
		Filter.bRecursiveClasses = true;
		Filter.bRecursivePaths = true;
		const auto Enumerate = [&](const UClass* Base, const TCHAR* Kind)
		{
			Filter.ClassPaths = {Base->GetClassPathName()};
			Registry->EnumerateAssets(Filter, [&](const FAssetData& Asset)
			{
				if (Asset.IsValid() && !Asset.IsRedirector() && Asset.IsUAsset())
				{
					Consider(DescribeAsset(Asset, Kind), Asset.AssetName.ToString(), true);
				}
				return true;
			});
		};
		Enumerate(UBlueprint::StaticClass(), TEXT("Blueprint"));
		Enumerate(UDataAsset::StaticClass(), TEXT("DataAsset"));
	}

	TArray<FInfo> Matches;
	Matches.Reserve(Candidates.Num());
	for (FCandidate& Candidate : Candidates)
	{
		Matches.Add(MoveTemp(Candidate.Info));
	}
	return Matches;
}

namespace MDHarborReflection
{
	/** Consult registry ancestry when the class of a Blueprint-derived data asset is unloaded. */
	static const TCHAR* AssetKind(const FAssetData& Asset, const IAssetRegistry& Registry)
	{
		if (const UClass* Class = Asset.GetClass())
		{
			if (Class->IsChildOf(UBlueprint::StaticClass()))
			{
				return TEXT("Blueprint");
			}
			if (Class->IsChildOf(UDataAsset::StaticClass()))
			{
				return TEXT("DataAsset");
			}
			return TEXT("Asset");
		}
		TArray<FTopLevelAssetPath> Parents;
		Registry.GetAncestorClassNames(Asset.AssetClassPath, Parents);
		if (Parents.Contains(UBlueprint::StaticClass()->GetClassPathName()))
		{
			return TEXT("Blueprint");
		}
		if (Parents.Contains(UDataAsset::StaticClass()->GetClassPathName()))
		{
			return TEXT("DataAsset");
		}
		return TEXT("Asset");
	}

	/** Read the live definition of an already selected owner without opening another package. */
	static bool LoadedOwner(const UObject* Object, FInfo& Owner, const UStruct*& Type, FText& Error)
	{
		Type = nullptr;
		if (const UStruct* Native = Cast<UStruct>(Object); IsNativeOwner(Native))
		{
			Type = Native;
			Owner = DescribeNative(*Native);
			return true;
		}
		if (const UBlueprint* Blueprint = Cast<UBlueprint>(Object))
		{
			Owner.OwnerType = TEXT("Blueprint");
			if (!Blueprint->bBeingCompiled && Blueprint->Status != BS_Error)
			{
				Type = Blueprint->GeneratedClass.Get();
			}
		}
		else if (Object && Object->IsA<UDataAsset>())
		{
			Owner.OwnerType = TEXT("DataAsset");
			Type = Object->GetClass();
		}
		const UClass* Class = Cast<UClass>(Type);
		if (!IsValid(Class) || Class->HasAnyClassFlags(CLASS_NewerVersionExists | CLASS_Deprecated))
		{
			Error = LOCTEXT("UnavailableType", "The asset has no usable class. Check that it loads and any Blueprint compiles.");
			return false;
		}
		Owner.Reference.Path = Object->GetPathName();
		return true;
	}

	/** Resolve a live selection before enumerating its members or a function's parameters. */
	static bool SelectedOwner(const UObject* Object, FInfo& Owner, const UStruct*& Type, FText& Error)
	{
		Error = FText::GetEmpty();
		if (!CanInspect() || !IsValid(Object))
		{
			Error = LOCTEXT("UnavailableObject", "The selected object is no longer available for inspection.");
			return false;
		}
		return LoadedOwner(Object, Owner, Type, Error);
	}

	/** Look up exactly one canonical path. Never load an arbitrary string or follow a redirector. */
	static EResolution OpenOwner(const FString& Input, bool bMembers, FInfo& Owner, const UStruct*& Type, FText& Error, bool bAllowLoad)
	{
		Type = nullptr;
		if (!CanInspect())
		{
			Error = LOCTEXT("Busy", "Unreal cannot inspect references right now. Try again after the editor finishes its current task.");
			return bAllowLoad ? EResolution::Broken : EResolution::Deferred;
		}

		const FString Path = FMDHarborReference::NormalizeOwner(Input);
		int32 Dot = INDEX_NONE;
		if (!Path.FindChar(TEXT('.'), Dot) || Dot >= NAME_SIZE || Path.Len() - Dot - 1 >= NAME_SIZE)
		{
			Error = LOCTEXT("InvalidOwner", "Use a valid Unreal object path.");
			return EResolution::Broken;
		}
		if (Path.StartsWith(TEXT("/Script/")))
		{
			// Never load an arbitrary module to satisfy a link in a document.
			Type = FindObject<UStruct>(nullptr, Path);
			if (!IsNativeOwner(Type) || Type->GetPathName() != Path)
			{
				Error = LOCTEXT("MissingNativeType", "The native type is unavailable. Check its name and whether its module is loaded.");
				return EResolution::Broken;
			}
			Owner = DescribeNative(*Type);
			return EResolution::Resolved;
		}

		IAssetRegistry* Registry = IAssetRegistry::Get();
		if (!Registry || !FPackageName::IsValidObjectPath(Path))
		{
			Error = LOCTEXT("InvalidAsset", "The asset path or its content folder is unavailable.");
			return EResolution::Broken;
		}
		const FAssetData Data = Registry->GetAssetByObjectPath(FSoftObjectPath(Path));
		if (!Data.IsValid() || Data.IsRedirector() || Data.GetObjectPathString() != Path)
		{
			Error = LOCTEXT("MissingAsset", "The asset was moved, renamed or removed. Choose its current path.");
			return EResolution::Broken;
		}
		Owner = DescribeAsset(Data, AssetKind(Data, *Registry));
		if (!bMembers)
		{
			return EResolution::Resolved;
		}
		if (Owner.OwnerType == TEXT("Asset") || !Data.IsUAsset())
		{
			Error = LOCTEXT("UnsupportedOwner", "Choose a native type, Blueprint or data asset to browse members.");
			return EResolution::Broken;
		}

		// Only an explicit member lookup may load the selected Blueprint or data asset.
		UObject* Object = Data.FastGetAsset(bAllowLoad);
		if (!Object && !bAllowLoad)
		{
			return EResolution::Deferred;
		}
		return LoadedOwner(IsValid(Object) && Object->GetPathName() == Path ? Object : nullptr, Owner, Type, Error)
			? EResolution::Resolved : EResolution::Broken;
	}

	/** Preserve nested template arguments, including array, set and map element types. */
	static FString PropertyType(const FProperty& Property)
	{
		FString Extension;
		const FString Type = Property.GetCPPType(&Extension);
		return Type + Extension;
	}

	/** Omit metadata marked as hidden or internal, while respecting explicit false values. */
	template <typename FieldType>
	static bool IsInternal(const FieldType& Field)
	{
		for (const TCHAR* Key : {TEXT("Hidden"), TEXT("BlueprintInternalUseOnly"), TEXT("InternalUseOnly"), TEXT("HideInDetailPanel")})
		{
			if (Field.HasMetaData(Key) && Field.GetMetaData(Key) != TEXT("false"))
			{
				return true;
			}
		}
		return false;
	}

	/** Exclude internal node wiring on the function and on any declaration it overrides. */
	static TSet<FString> HiddenPins(const UFunction& Function)
	{
		TSet<FString> Hidden;
		for (const UFunction* Base = &Function; Base; Base = Base->GetSuperFunction())
		{
			for (const TCHAR* Key : {TEXT("HidePin"), TEXT("InternalUseParam"), TEXT("WorldContext"), TEXT("LatentInfo"),
				TEXT("ExpandBoolAsExecs"), TEXT("ExpandEnumAsExecs")})
			{
				const FString& Names = Base->GetMetaData(Key);
				if (Names.IsEmpty())
				{
					continue;
				}
				Hidden.Add(Names.TrimStartAndEnd());
				if (Names.Contains(TEXT(",")) || Names.Contains(TEXT("|")))
				{
					static constexpr TCHAR Separators[] = {TEXT(','), TEXT('|')};
					UE::String::ParseTokensMultiple(FStringView(Names), Separators, [&Hidden](FStringView Name)
					{
						Hidden.Add(FString(Name.TrimStartAndEnd()));
					}, UE::String::EParseTokensOptions::SkipEmpty);
				}
			}
			// A Blueprint override can omit an explicit hidden marker from its base's parameter.
			if (Base == &Function)
			{
				continue;
			}
			for (TFieldIterator<FProperty> It(Base, EFieldIterationFlags::None); It; ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_Parm) && (IsInternal(**It) || It->HasAnyPropertyFlags(CPF_Deprecated)
					|| It->HasMetaData(TEXT("DeprecatedProperty"))))
				{
					Hidden.Add(It->GetName());
				}
			}
		}
		return Hidden;
	}

	/** Read only reflected names, types and direction flags. Never inspect defaults or invoke the function. */
	static void DescribeFunction(const UFunction& Function, FInfo& Info, TArray<FInfo>* OutParameters)
	{
		using EDirection = EMDHarborParameterDirection;
		const TSet<FString> Hidden = HiddenPins(Function);
		FString ReturnType = TEXT("void");
		FString Arguments;
		for (TFieldIterator<FProperty> It(&Function, EFieldIterationFlags::None); It; ++It)
		{
			const FProperty& Pin = **It;
			if (!Pin.HasAnyPropertyFlags(CPF_Parm) || Pin.HasAnyPropertyFlags(CPF_Deprecated)
				|| Pin.HasMetaData(TEXT("DeprecatedProperty")) || IsInternal(Pin))
			{
				continue;
			}
			const FString Name = Pin.GetName();
			if (Name.StartsWith(TEXT("__")) || Hidden.Contains(Name) || !FMDHarborReference::IsMemberName(Name))
			{
				continue;
			}

			const bool bReturn = Pin.HasAnyPropertyFlags(CPF_ReturnParm);
			const bool bOut = Pin.HasAnyPropertyFlags(CPF_OutParm)
				&& !Pin.HasAnyPropertyFlags(CPF_ReferenceParm | CPF_ConstParm);
			FString Type = PropertyType(Pin);
			if (bReturn)
			{
				ReturnType = Type;
			}
			else
			{
				if (Pin.HasAnyPropertyFlags(CPF_ConstParm))
				{
					Type = TEXT("const ") + Type;
				}
				if (Pin.HasAnyPropertyFlags(CPF_ReferenceParm | CPF_OutParm))
				{
					Type += TEXT("&");
				}
				if (!Arguments.IsEmpty())
				{
					Arguments += TEXT(", ");
				}
				Arguments += Type + TEXT(" ") + Name;
			}
			++Info.ParameterCount;
			// Avoid allocating pin rows for every function during a broad owner search.
			if (!OutParameters)
			{
				continue;
			}
			FInfo& Row = OutParameters->AddDefaulted_GetRef();
			Row.Reference = {Info.Reference.Path, EKind::Parameter, Info.Reference.Member, Name};
			Row.DisplayName = Pin.GetDisplayNameText().ToString();
			Row.Signature = MoveTemp(Type);
			Row.OwnerType = Info.OwnerType;
			Row.DeclaringClass = Info.DeclaringClass;
			Row.Category = Info.Category;
			Row.bInherited = Info.bInherited;
			Row.bBlueprintVisible = Function.HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure | FUNC_BlueprintEvent);
			Row.Direction = bReturn ? EDirection::Return : bOut ? EDirection::Output : EDirection::Input;
		}
		Info.Signature = ReturnType + TEXT(" ") + Info.Reference.Member + TEXT("(") + Arguments
			+ (Function.HasAnyFunctionFlags(FUNC_Const) ? TEXT(") const") : TEXT(")"));
	}

	/** Exclude compiler wiring while keeping native event declarations and their Blueprint overrides. */
	static bool IsGeneratedCallback(const UFunction& Function, const FString& Name)
	{
		const UBlueprintGeneratedClass* Generated = Cast<UBlueprintGeneratedClass>(Function.GetOuterUClass());
		if (!Generated || Function.GetSuperFunction())
		{
			return false;
		}
		if (IsGeneratedEventName(Name))
		{
			return true;
		}

		// Event tracks can carry arbitrary user names. Use the actual template binding for those.
		const FName Key = Function.GetFName();
		for (const UTimelineTemplate* Timeline : Generated->Timelines)
		{
			if (!IsValid(Timeline))
			{
				continue;
			}
			if (Timeline->GetUpdateFunctionName() == Key || Timeline->GetFinishedFunctionName() == Key)
			{
				return true;
			}
			for (const FTTEventTrack& Track : Timeline->EventTracks)
			{
				if (Track.GetFunctionName() == Key)
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Prefer concrete class declarations, including inherited overrides, over interface fallbacks. */
	static TArray<const UClass*, TInlineAllocator<4>> FunctionSources(const UClass& Class)
	{
		TArray<const UClass*, TInlineAllocator<4>> Sources;
		Sources.Add(&Class);
		// Some native implementations only have a UFunction on the interface, not on the implementing class.
		for (const UClass* Parent = &Class; Parent; Parent = Parent->GetSuperClass())
		{
			for (const FImplementedInterface& Entry : Parent->Interfaces)
			{
				const UClass* Interface = Entry.Class;
				if (!IsValid(Interface) || Interface->HasAnyClassFlags(CLASS_Hidden | CLASS_Deprecated | CLASS_NewerVersionExists)
					|| IsHiddenType(*Interface))
				{
					continue;
				}
				Sources.AddUnique(Interface);
			}
		}
		return Sources;
	}

	/** Build the same public set for browsing and verification, including inherited definitions once. */
	static void CollectMembers(const FInfo& Owner, const UStruct& Type, const FMDHarborReference* Requested,
		TArray<FInfo>& Out, TArray<FInfo>* OutParameters = nullptr)
	{
		// A transient selection can have an unsupported path even when its class is valid.
		if (Owner.Reference.Target().IsEmpty())
		{
			return;
		}
		const UClass* Class = Cast<UClass>(&Type);
		TArray<FString> Hidden;
		FEditorCategoryUtils::GetClassHideCategories(&Type, Hidden);
		const auto HiddenCategory = [&](const FString& Category)
		{
			return !Category.IsEmpty() && !Hidden.IsEmpty() && FEditorCategoryUtils::IsCategoryHiddenFromClass(Hidden, &Type, Category);
		};
		const auto Add = [&](EKind Kind, const auto& Field, const UStruct* Declaring, const FString& Category) -> FInfo&
		{
			FInfo& Info = Out.AddDefaulted_GetRef();
			Info.Reference = { Owner.Reference.Path, Kind, Field.GetName() };
			Info.DisplayName = Field.GetDisplayNameText().ToString();
			Info.OwnerType = Owner.OwnerType;
			Info.DeclaringClass = Declaring->GetPathName();
			Info.Category = Category;
			Info.bInherited = Declaring != &Type;
			return Info;
		};

		// A hidden override still shadows the inherited definition of the same name.
		TSet<FName> Seen;
		const auto Accept = [&](const FName& Name)
		{
			const FString Member = Name.ToString();
			if ((Requested && Member != Requested->Member) || !FMDHarborReference::IsMemberName(Member))
			{
				return false;
			}
			bool bSeen = false;
			Seen.Add(Name, &bSeen);
			return !bSeen;
		};
		if (!Requested || Requested->Kind == EKind::Property)
		{
			// Event dispatchers can be exposed exclusively through their multicast delegate flags.
			constexpr EPropertyFlags BlueprintAccess = CPF_BlueprintVisible | CPF_BlueprintAssignable | CPF_BlueprintCallable;
			const bool bDataAsset = Owner.OwnerType == TEXT("DataAsset");
			for (TFieldIterator<FProperty> It(&Type, EFieldIterationFlags::IncludeSuper); It; ++It)
			{
				const FProperty& Property = **It;
				if (!Accept(Property.GetFName()) || !Property.HasAnyPropertyFlags(CPF_Edit | BlueprintAccess)
					|| Property.HasAnyPropertyFlags(CPF_Parm | CPF_Deprecated)
					|| Property.HasMetaData(TEXT("DeprecatedProperty")) || IsInternal(Property))
				{
					continue;
				}
				const FString& Category = Property.GetMetaData(TEXT("Category"));
				if (HiddenCategory(Category))
				{
					continue;
				}
				FInfo& Info = Add(EKind::Property, Property, Property.GetOwnerStruct(), Category);
				Info.Signature = PropertyType(Property);
				// Type references describe all editing contexts. A data asset refers to a concrete instance.
				Info.bEditable = Property.HasAnyPropertyFlags(CPF_Edit) && !Property.HasAnyPropertyFlags(CPF_EditConst)
					&& !(bDataAsset && Property.HasAnyPropertyFlags(CPF_DisableEditOnInstance))
					&& !Property.HasAllPropertyFlags(CPF_DisableEditOnTemplate | CPF_DisableEditOnInstance);
				Info.bBlueprintVisible = Property.HasAnyPropertyFlags(BlueprintAccess);
				Info.bEvent = Property.HasAnyPropertyFlags(CPF_BlueprintAssignable);
				Info.bCallable = Property.HasAnyPropertyFlags(CPF_BlueprintCallable);
				if (Requested)
				{
					return;
				}
			}
		}
		if (!Class || (Requested && !Requested->IsFunctionMember()))
		{
			return;
		}

		Seen.Reset();
		for (const UClass* Source : FunctionSources(*Class))
		{
			for (TFieldIterator<UFunction> It(Source, EFieldIterationFlags::IncludeSuper); It; ++It)
			{
				const UFunction& Function = **It;
				if (!Accept(Function.GetFName()) || Function.HasAnyFunctionFlags(FUNC_Private | FUNC_Delegate | FUNC_MulticastDelegate | FUNC_UbergraphFunction))
				{
					continue;
				}
				const bool bEditor = Function.HasMetaData(TEXT("CallInEditor")) && Function.GetMetaData(TEXT("CallInEditor")) != TEXT("false");
				const bool bCallable = Function.HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure);
				const bool bEvent = Function.HasAnyFunctionFlags(FUNC_BlueprintEvent);
				if (!bEditor && !bCallable && !bEvent)
				{
					continue;
				}
				const FString Name = Function.GetName();
				if (Class->IsFunctionHidden(*Name) || (bEvent && IsGeneratedCallback(Function, Name)))
				{
					continue;
				}

				// Blueprint overrides may inherit the category and internal marker from a native declaration.
				FString Category;
				bool bHidden = false;
				for (const UFunction* Base = &Function; Base; Base = Base->GetSuperFunction())
				{
					if (IsInternal(*Base) || Base->HasMetaData(TEXT("DeprecatedFunction")))
					{
						bHidden = true;
						break;
					}
					if (Category.IsEmpty())
					{
						Category = Base->GetMetaData(TEXT("Category"));
					}
				}
				if (bHidden || HiddenCategory(Category))
				{
					continue;
				}
				FInfo& Info = Add(EKind::Function, Function, Function.GetOuterUClass(), Category);
				DescribeFunction(Function, Info, OutParameters);
				Info.bCallable = bCallable || bEditor;
				Info.bPure = Function.HasAnyFunctionFlags(FUNC_BlueprintPure);
				Info.bEvent = bEvent;
				Info.bCallInEditor = bEditor;
				if (Requested)
				{
					return;
				}
			}
		}
	}

	/** Put the owner's own fields before inherited fields in each member group. */
	static void SortMembers(TArray<FInfo>& Out)
	{
		Out.Sort([](const FInfo& A, const FInfo& B)
		{
			if (A.Reference.Kind != B.Reference.Kind)
			{
				return A.Reference.Kind < B.Reference.Kind;
			}
			if (A.bInherited != B.bInherited)
			{
				return !A.bInherited;
			}
			if (A.Category != B.Category)
			{
				return A.Category < B.Category;
			}
			return A.Reference.Member < B.Reference.Member;
		});
	}
}

/** Inspect an existing selection, including unsaved assets, without a registry lookup. */
bool FMDHarborReflection::ListLoadedMembers(const UObject* Object, TArray<FMDHarborReferenceInfo>& Out, FText& Error)
{
	using namespace MDHarborReflection;
	Out.Reset();
	FInfo Owner;
	const UStruct* Type = nullptr;
	if (!SelectedOwner(Object, Owner, Type, Error))
	{
		return false;
	}
	CollectMembers(Owner, *Type, nullptr, Out);
	SortMembers(Out);
	return true;
}

/** Inspect a single owner, including visible inherited members, without reading instance values. */
bool FMDHarborReflection::ListMembers(const FString& Path, TArray<FMDHarborReferenceInfo>& Out, FText& Error)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ListMembers);

	using namespace MDHarborReflection;
	Out.Reset();
	Error = FText::GetEmpty();
	FInfo Owner;
	const UStruct* Type = nullptr;
	if (OpenOwner(Path, true, Owner, Type, Error, true) != EResolution::Resolved)
	{
		return false;
	}
	CollectMembers(Owner, *Type, nullptr, Out);
	SortMembers(Out);
	return true;
}

/** Inspect one selected function without depending on whether an unsaved object has been indexed yet. */
bool FMDHarborReflection::ListLoadedParameters(const UObject* Object, const FString& Function,
	TArray<FMDHarborReferenceInfo>& Out, FText& Error)
{
	using namespace MDHarborReflection;
	Out.Reset();
	FInfo Owner;
	const UStruct* Type = nullptr;
	if (!SelectedOwner(Object, Owner, Type, Error))
	{
		return false;
	}
	const FMDHarborReference Request{Owner.Reference.Path, EKind::Function, Function};
	TArray<FInfo> Matches;
	if (!Request.Target().IsEmpty())
	{
		CollectMembers(Owner, *Type, &Request, Matches, &Out);
	}
	if (!Matches.IsEmpty())
	{
		return true;
	}
	Error = LOCTEXT("UnavailableMember", "The member was renamed, removed or is no longer exposed by this type.");
	return false;
}

/** Keep the portable label as a fallback for unloaded, invalid or no longer exposed members. */
FMDHarborReferenceInfo FMDHarborReflection::DescribeForDisplay(const FMDHarborReference& Reference)
{
	FMDHarborReferenceInfo Info;
	FText Error;
	if (!Resolve(Reference, Info, Error, nullptr, false))
	{
		Info.Reference = Reference;
	}
	return Info;
}

/** Only a fully resolved destination can be used by an explicit validation or selection. */
bool FMDHarborReflection::Resolve(const FMDHarborReference& Reference, FMDHarborReferenceInfo& Out, FText& Error,
	TArray<FMDHarborReferenceInfo>* OutParameters, bool bAllowLoad)
{
	return Inspect(Reference, Out, Error, bAllowLoad, OutParameters) == EResolution::Resolved;
}

/** Verify the precise member kind and name. Object-only links use registry metadata for assets. */
FMDHarborReflection::EResolution FMDHarborReflection::Inspect(const FMDHarborReference& Reference, FMDHarborReferenceInfo& Out,
	FText& Error, bool bAllowLoad, TArray<FMDHarborReferenceInfo>* OutParameters)
{
	using namespace MDHarborReflection;
	Out = {};
	if (OutParameters)
	{
		OutParameters->Reset();
	}
	Error = FText::GetEmpty();
	if (Reference.Target().IsEmpty())
	{
		Error = LOCTEXT("MalformedReference", "The reference has an invalid owner or member name.");
		return EResolution::Broken;
	}
	FInfo Owner;
	const UStruct* Type = nullptr;
	const bool bMember = Reference.Kind != EKind::Object;
	const EResolution State = OpenOwner(Reference.Path, bMember, Owner, Type, Error, bAllowLoad);
	if (State != EResolution::Resolved)
	{
		return State;
	}
	if (!bMember)
	{
		Out = MoveTemp(Owner);
		return EResolution::Resolved;
	}

	TArray<FInfo> Matches;
	TArray<FInfo> Pins;
	const bool bPin = Reference.Kind == EKind::Parameter;
	CollectMembers(Owner, *Type, &Reference, Matches, bPin ? &Pins : OutParameters);
	if (bPin)
	{
		// Never degrade a missing or hidden pin into a link to its parent function.
		if (FMDHarborReferenceInfo* Found = Pins.FindByPredicate([&Reference](const FInfo& Pin) { return Pin.Reference.Matches(Reference); }))
		{
			Out = MoveTemp(*Found);
			return EResolution::Resolved;
		}
		Error = LOCTEXT("UnavailableParameter", "This function or parameter is no longer exposed. Choose a visible input, output or return value.");
		return EResolution::Broken;
	}
	if (Matches.IsEmpty())
	{
		Error = LOCTEXT("UnavailableMember", "The member was renamed, removed or is no longer exposed by this type.");
		return EResolution::Broken;
	}
	Out = MoveTemp(Matches[0]);
	return EResolution::Resolved;
}

#undef LOCTEXT_NAMESPACE
