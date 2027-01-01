/** @file Discover and verify Unreal references without reading values or invoking functions. */
#pragma once

#include "Integrations/References/MDHarborReference.h"

/** Pin direction follows the callable's signature. Explicit reference inputs remain input pins. */
enum class EMDHarborParameterDirection : uint8
{
	None, Input, Output, Return
};

/** A snapshot of author-facing reflection metadata. The reference is stable across translations. */
struct FMDHarborReferenceInfo
{
	FMDHarborReference Reference;
	FString DisplayName;
	/** Stable owner key for localized UI labels: Class, Struct, Blueprint, DataAsset or Asset. */
	FString OwnerType;
	/** Full reflected path of the type that introduced this field or function. */
	FString DeclaringClass;
	FString Category;
	/** C++ type, asset class or a function declaration with named parameters. */
	FString Signature;
	bool bEditable = false;
	bool bBlueprintVisible = false;
	bool bCallable = false;
	bool bInherited = false;
	bool bPure = false;
	bool bEvent = false;
	bool bCallInEditor = false;
	/** Count visible pins while building signatures, without materializing a list for every function. */
	int32 ParameterCount = 0;
	EMDHarborParameterDirection Direction = EMDHarborParameterDirection::None;

	/** Prefer localized Unreal metadata while keeping the stable identifier available outside the editor. */
	FText Title() const
	{
		return FText::FromString(DisplayName.IsEmpty() ? Reference.Label() : DisplayName);
	}
};

/** Game-thread discovery over loaded native types and indexed project assets. */
struct MDHARBOR_API FMDHarborReflection
{
	/** Deferred means the owner is indexed but inspecting its members would require a load. */
	enum class EResolution : uint8 { Resolved, Broken, Deferred };

	/** Search project owners first. A nonempty query also considers engine types. No assets are loaded. */
	static TArray<FMDHarborReferenceInfo> FindOwners(const FString& Query, bool bNative, bool bAssets, int32 Limit = 100);

	/** Inspect a single owner, including visible inherited members, without reading instance values. */
	static bool ListMembers(const FString& Path, TArray<FMDHarborReferenceInfo>& Out, FText& Error);

	/** Inspect an existing selection, including unsaved assets, without a registry lookup. */
	static bool ListLoadedMembers(const UObject* Object, TArray<FMDHarborReferenceInfo>& Out, FText& Error);

	/** List visible arguments of a selected in-memory Blueprint, data asset or native owner. */
	static bool ListLoadedParameters(const UObject* Object, const FString& Function, TArray<FMDHarborReferenceInfo>& Out, FText& Error);

	/** Describe a link for a label or tooltip without loading an asset or invoking any reflected function. */
	static FMDHarborReferenceInfo DescribeForDisplay(const FMDHarborReference& Reference);

	/** Distinguish unavailable reflection data from a known broken link during passive display. */
	static EResolution Inspect(const FMDHarborReference& Reference, FMDHarborReferenceInfo& Out, FText& Error,
		bool bAllowLoad, TArray<FMDHarborReferenceInfo>* OutParameters = nullptr);

	/** Resolve a visible member and optionally its pins, allowing callers to skip unloaded packages. */
	static bool Resolve(const FMDHarborReference& Reference, FMDHarborReferenceInfo& Out, FText& Error,
		TArray<FMDHarborReferenceInfo>* OutParameters = nullptr, bool bAllowLoad = true);
};
