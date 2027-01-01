/** @file Isolated reflected types used by the editor-only reference tests. */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UObject/Interface.h"
#include "MDHarborReflectionTests.generated.h"

/** Verify the property path of a Blueprint-visible native structure. */
USTRUCT(BlueprintType)
struct FMDHarborReflectionTestRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fixture")
	int32 Quantity = 0;

	UPROPERTY()
	int32 InternalCount = 0;
};

/** Keep a hidden family out of the owner picker even when a derived type opts into BlueprintType. */
USTRUCT(BlueprintType, meta = (BlueprintInternalUseOnlyHierarchical))
struct FMDHarborPrivateRow
{
	GENERATED_BODY()
};

/** Derive a visible-looking row from an internal data structure. */
USTRUCT(BlueprintType)
struct FMDHarborDerivedPrivateRow : public FMDHarborPrivateRow
{
	GENERATED_BODY()
};

/** Hold a callable declaration that has no reflected override on the implementing class. */
UINTERFACE(meta = (CannotImplementInterfaceInBlueprint))
class UMDHarborCountProvider : public UInterface
{
	GENERATED_BODY()
};

/** Native test contract for verifying inherited interface lookup. */
class IMDHarborCountProvider
{
	GENERATED_BODY()

public:
	/** Return the number of samples provided by this object. */
	UFUNCTION(BlueprintCallable, Category = "Fixture")
	virtual int32 GetProvidedCount() const = 0;

	/** Perform the provider's internal action, hidden from Blueprint users. */
	UFUNCTION(BlueprintCallable, Category = "Fixture", meta = (BlueprintInternalUseOnly = "true"))
	virtual void InternalProviderAction() = 0;
};

/** Supply known reflection flags without relying on project content or changing any settings. */
UCLASS(Abstract, Blueprintable)
class UMDHarborReflectionTestBase : public UDataAsset, public IMDHarborCountProvider
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fixture")
	TArray<int32> Samples;

	UPROPERTY(VisibleAnywhere, Category = "Fixture")
	int32 ReadOnlyNumber = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Fixture")
	int32 DefaultsOnlyNumber = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Fixture")
	int32 BlueprintNumber = 0;

	UPROPERTY(EditAnywhere, Category = "TestingHidden")
	int32 HiddenNumber = 0;

	UPROPERTY()
	int32 InternalNumber = 0;

	/** Return the number of samples provided by this object. */
	virtual int32 GetProvidedCount() const override { return Samples.Num(); }

	/** Perform the provider's internal action, hidden from Blueprint users. */
	virtual void InternalProviderAction() override {}

	/** The verifier must not execute these functions. */
	UFUNCTION(BlueprintCallable, Category = "Fixture")
	void AddSample(int32 Value) { Samples.Add(Value); }

	/** Exercise visible input, mutable reference, output and return pins alongside hidden node wiring. */
	UFUNCTION(BlueprintCallable, Category = "Fixture", meta = (HidePin = "HiddenInput", InternalUseParam = "InternalPin"))
	bool ReviewSample(int32 InputValue, UPARAM(ref) int32& MutableInput, int32& OutputValue, int32 HiddenInput, int32 InternalPin)
	{
		OutputValue = 0;
		return false;
	}

	/** Provide both a return value and a const qualifier. */
	UFUNCTION(BlueprintPure, Category = "Fixture")
	int32 SampleCount() const { return Samples.Num(); }

	/** An editor-only action is exposed even without BlueprintCallable. */
	UFUNCTION(CallInEditor, Category = "Fixture")
	void ClearSamples() { Samples.Reset(); }

	/** An event need not have a BlueprintCallable entry point. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Fixture")
	void OnSampleChanged();

	/** An internal Blueprint utility should not appear in authoring tools. */
	UFUNCTION(BlueprintCallable, Category = "Fixture", meta = (BlueprintInternalUseOnly = "true"))
	void InternalAction() {}

	/** The derived class explicitly hides this otherwise callable function. */
	UFUNCTION(BlueprintCallable, Category = "Fixture")
	void HiddenAction() {}

	/** Reflection alone is insufficient to expose a function. */
	UFUNCTION()
	void PlainAction() {}
};

/** Test inherited fields and editor hide rules on a concrete data asset. */
UCLASS(NotBlueprintable, HideCategories = (TestingHidden), HideFunctions = (HiddenAction))
class UMDHarborReflectionTestAsset : public UMDHarborReflectionTestBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Fixture")
	FString OwnTitle;
};
