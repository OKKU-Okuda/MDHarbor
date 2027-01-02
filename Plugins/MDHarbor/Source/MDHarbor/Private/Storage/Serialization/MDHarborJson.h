/** @file Small JSON helpers shared by documents, drafts and templates. */
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

struct FMDHarborSpecSummary;

namespace MDHarborJson
{
	/** Read shared manifest and index metadata without changing cache-only fields. */
	void ReadSummaryFields(const TSharedPtr<FJsonObject>& Object, FMDHarborSpecSummary& OutSummary);

	/** Update shared metadata in place, preserving any other fields on the object. */
	void WriteSummaryFields(FJsonObject& Object, const FMDHarborSpecSummary& Summary);

	/** Read a JSON number only when it fits the requested signed integer field. */
	int32 GetIntField(const TSharedPtr<FJsonObject>& Object, const FString& FieldName, int32 DefaultValue = 0);

	/** Store a string array in document order. */
	TArray<TSharedPtr<FJsonValue>> StringArrayToJson(const TArray<FString>& Values);

	/** Read valid strings from an optional array. */
	TArray<FString> JsonToStringArray(const TSharedPtr<FJsonObject>& Object, const FString& FieldName);

	/** Read a UTF-8 JSON object, clearing stale output on failure. */
	bool ReadJsonObjectFile(const FString& FilePath, TSharedPtr<FJsonObject>& OutObject, FString* OutSource = nullptr);

	/** Put each field and each array element on its own line, including primitive arrays. */
	FString FormatForStorage(const FString& Compact);

	/** Write indented UTF-8 JSON with a single trailing newline. */
	bool WriteJsonObjectFile(const FString& FilePath, const TSharedPtr<FJsonObject>& Object, FString* OutSource = nullptr);

	/** Return the fallback when the named string is absent. */
	FString GetStringField(const TSharedPtr<FJsonObject>& Object, const FString& FieldName, const FString& DefaultValue = FString());
}
