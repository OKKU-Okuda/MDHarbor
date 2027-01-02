/** @file Convert string arrays and persist UTF-8 JSON for MDHarbor storage. */
#include "Storage/Serialization/MDHarborJson.h"

#include "HAL/FileManager.h"
#include "Storage/MDHarborTypes.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace MDHarborJson
{
	/** Read shared manifest and index metadata without changing cache-only fields. */
	void ReadSummaryFields(const TSharedPtr<FJsonObject>& Object, FMDHarborSpecSummary& OutSummary)
	{
		OutSummary.Id = GetStringField(Object, TEXT("id"));
		OutSummary.Title = GetStringField(Object, TEXT("title"));
		OutSummary.FolderPath = GetStringField(Object, TEXT("folderPath"));
		OutSummary.Status = GetStringField(Object, TEXT("status"), TEXT("Draft"));
		OutSummary.Owner = GetStringField(Object, TEXT("owner"));
		OutSummary.Tags = JsonToStringArray(Object, TEXT("tags"));
		OutSummary.UpdatedAt = GetStringField(Object, TEXT("updatedAt"));
		OutSummary.Order = GetIntField(Object, TEXT("order"));
	}

	/** Update shared metadata in place, preserving any other fields on the object. */
	void WriteSummaryFields(FJsonObject& Object, const FMDHarborSpecSummary& Summary)
	{
		Object.SetStringField(TEXT("id"), Summary.Id);
		Object.SetStringField(TEXT("title"), Summary.Title);
		Object.SetStringField(TEXT("folderPath"), Summary.FolderPath);
		Object.SetStringField(TEXT("status"), Summary.Status);
		Object.SetStringField(TEXT("owner"), Summary.Owner);
		Object.SetArrayField(TEXT("tags"), StringArrayToJson(Summary.Tags));
		Object.SetStringField(TEXT("updatedAt"), Summary.UpdatedAt);
		Object.SetNumberField(TEXT("order"), Summary.Order);
	}

	/** Keep invalid numeric metadata from changing the order of adjacent documents. */
	int32 GetIntField(const TSharedPtr<FJsonObject>& Object, const FString& FieldName, int32 DefaultValue)
	{
		double Value = 0.0;
		if (!Object || !Object->TryGetNumberField(FieldName, Value) || !FMath::IsFinite(Value)
			|| Value < double(MIN_int32) || Value > double(MAX_int32))
		{
			return DefaultValue;
		}
		return static_cast<int32>(Value);
	}

	/** Store a string array in document order. */
	TArray<TSharedPtr<FJsonValue>> StringArrayToJson(const TArray<FString>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> JsonValues;
		JsonValues.Reserve(Values.Num());
		for (const FString& Value : Values)
		{
			JsonValues.Add(MakeShared<FJsonValueString>(Value));
		}
		return JsonValues;
	}

	/** Read valid strings from an optional array. */
	TArray<FString> JsonToStringArray(const TSharedPtr<FJsonObject>& Object, const FString& FieldName)
	{
		TArray<FString> Result;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(FieldName, Values))
		{
			return Result;
		}

		Result.Reserve(Values->Num());
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString StringValue;
			if (Value.IsValid() && Value->TryGetString(StringValue))
			{
				Result.Add(MoveTemp(StringValue));
			}
		}
		return Result;
	}

	/** Read a UTF-8 JSON object, clearing stale output on failure. */
	bool ReadJsonObjectFile(const FString& FilePath, TSharedPtr<FJsonObject>& OutObject, FString* OutSource)
	{
		OutObject.Reset();
		if (OutSource)
		{
			OutSource->Reset();
		}
		FString JsonText;
		if (!FMDHarborTextReader::Read(FilePath, JsonText))
		{
			return false;
		}

		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
		if (!FJsonSerializer::Deserialize(Reader, OutObject) || !OutObject.IsValid())
		{
			return false;
		}
		// Conflict detection must use the text that produced these exact fields.
		if (OutSource)
		{
			*OutSource = MoveTemp(JsonText);
		}
		return true;
	}

	/** Reflow only structural characters in valid JSON emitted by UE's condensed writer. */
	FString FormatForStorage(const FString& Compact)
	{
		// One line per scalar array item keeps tag, link and attachment changes independent in a diff.
		FString Result;
		Result.Reserve(Compact.Len());
		int32 Depth = 0;
		const auto NewLine = [&]()
		{
			Result.AppendChar(TEXT('\n'));
			for (int32 Level = 0; Level < Depth; ++Level)
			{
				Result += TEXT("  ");
			}
		};

		// Copy whole spans, including escaped quotes and Markdown punctuation in long draft strings.
		int32 Begin = 0;
		for (int32 Index = 0; Index < Compact.Len(); ++Index)
		{
			const TCHAR Token = Compact[Index];
			if (Token == TEXT('"'))
			{
				while (++Index < Compact.Len() && Compact[Index] != TEXT('"'))
				{
					if (Compact[Index] == TEXT('\\'))
					{
						++Index;
					}
				}
				continue;
			}
			if (Token != TEXT('{') && Token != TEXT('[') && Token != TEXT('}') && Token != TEXT(']')
				&& Token != TEXT(',') && Token != TEXT(':'))
			{
				continue;
			}

			Result.AppendChars(*Compact + Begin, Index - Begin);
			if (Token == TEXT('{') || Token == TEXT('['))
			{
				Result.AppendChar(Token);
				// Empty collections stay on one line and do not affect later indentation.
				if (Index + 1 < Compact.Len() && (Compact[Index + 1] == TEXT('}') || Compact[Index + 1] == TEXT(']')))
				{
					Result.AppendChar(Compact[++Index]);
				}
				else
				{
					++Depth;
					NewLine();
				}
			}
			else if (Token == TEXT('}') || Token == TEXT(']'))
			{
				--Depth;
				NewLine();
				Result.AppendChar(Token);
			}
			else if (Token == TEXT(','))
			{
				Result.AppendChar(Token);
				NewLine();
			}
			else
			{
				Result += TEXT(": ");
			}
			Begin = Index + 1;
		}
		Result.AppendChars(*Compact + Begin, Compact.Len() - Begin);
		Result.AppendChar(TEXT('\n'));
		return Result;
	}

	/** Write indented UTF-8 JSON with stable newlines on every platform. */
	bool WriteJsonObjectFile(const FString& FilePath, const TSharedPtr<FJsonObject>& Object, FString* OutSource)
	{
		if (!Object)
		{
			return false;
		}
		FString JsonText;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&JsonText);
		if (!FJsonSerializer::Serialize(Object.ToSharedRef(), Writer))
		{
			return false;
		}

		JsonText = FormatForStorage(JsonText);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
		if (!FFileHelper::SaveStringToFile(JsonText, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8))
		{
			return false;
		}
		// Return the serialized revision. A concurrent save can replace the destination before a second read.
		if (OutSource)
		{
			*OutSource = MoveTemp(JsonText);
		}
		return true;
	}

	/** Return the fallback when the named string is absent. */
	FString GetStringField(const TSharedPtr<FJsonObject>& Object, const FString& FieldName, const FString& DefaultValue)
	{
		FString Value;
		return Object.IsValid() && Object->TryGetStringField(FieldName, Value) ? Value : DefaultValue;
	}
}
