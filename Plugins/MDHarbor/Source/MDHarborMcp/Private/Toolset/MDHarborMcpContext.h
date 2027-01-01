/** @file Shared JSON replies and explicitly scoped access to local MDHarbor storage. */
#pragma once

#include "CoreMinimal.h"
#include "Containers/StringConv.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Storage/Analysis/MDHarborResultPage.h"

class FMDHarborService;
struct FMDHarborSpec;

namespace MDHarborMcp
{
	/** Cap individual text submissions, leaving headroom for JSON framing and preview data. */
	inline constexpr int32 MaxMarkdownLength = 1024 * 1024;
	/** Bound inline media independently of Markdown. Larger bundles use the local editor file picker. */
	inline constexpr int32 MaxMediaBytes = 4 * 1024 * 1024;
	inline constexpr int32 MaxMediaCount = 32;

	/** Whether the active verification fixture still needs responsive editor ticks at the given time. */
	bool IsVerifyingAt(double Now);

	/** Whether a verification driver has explicitly requested responsive ticks between fixtures. */
	bool IsCheckRunActiveAt(double Now);

	/** Reclaim a timed-out driver on the game thread, even between cleanup ticks. */
	void ReclaimExpiredCheckRun(double Now);

	/** Reject offsets in the middle of a supplementary character. */
	inline bool InsideCharacter(const FString& Value, int32 Position)
	{
		return Position > 0 && Position < Value.Len() && StringConv::IsLowSurrogate(Value[Position]);
	}

	/** Preserve complete Unicode characters when clipping text for a JSON response. */
	inline FString BoundedPrefix(const FString& Value, int32 Limit)
	{
		const int32 End = FMath::Clamp(Limit, 0, Value.Len());
		return Value.Left(InsideCharacter(Value, End) ? End - 1 : End);
	}

	/** Enforce library-relative IDs, including every directory component and reserved names. */
	bool ValidId(const FMDHarborService& Service, const FString& Id);

	/** Check all manifest paths. A finite sheet budget skips optional directory scans for local status badges. */
	bool LoadDocument(const FMDHarborService& Service, const FString& Id, FMDHarborSpec& Out, int32 MaxSheets = MAX_int32);

	/** Encode one complete reply without relying on the editor's current language. */
	FString Encode(const TSharedRef<FJsonObject>& Result);

	/** Return a structured error and an optional failing action index. */
	FString Fail(const FString& Message, int32 Index = INDEX_NONE);

	/** Return a new successful reply to which operation-specific fields can be added. */
	TSharedRef<FJsonObject> Success();

	/** Use the live project only for the literal scope "project". An expired token never falls back. */
	TSharedPtr<FMDHarborService> Storage(const FString& Session);

	/** Check for a live editing conflict before writing a sheet or switching the visible document. */
	bool IsBusy(const FString& Session, const FString& Id);

	/** Update the live tree after publishing. Scratch sessions never trigger a desktop interaction. */
	void NotifyPublished(const FString& Session, const FString& Id);

	/** Enforce the same pagination constraints on document, reference and search operations. */
	bool IsPage(int32 Offset, int32 Limit);

	/** Retain the overall match count when the caller has collected only the requested window. */
	inline FString EncodeRows(TArray<TSharedPtr<FJsonValue>> Rows, int32 Offset, int64 Total,
		const TSharedRef<FJsonObject>& Result = Success())
	{
		const int64 End = int64(Offset) + Rows.Num();
		Result->SetArrayField(TEXT("items"), MoveTemp(Rows));
		Result->SetNumberField(TEXT("total"), Total);
		Result->SetNumberField(TEXT("nextOffset"), End < Total && End <= MAX_int32 ? End : INDEX_NONE);
		return Encode(Result);
	}

	/** Format matches that the storage layer has already paginated. */
	template <typename ItemType, typename Render>
	FString CollectedPage(const TArray<ItemType>& Items, const FMDHarborResultPage& Range, Render&& ToJson)
	{
		TArray<TSharedPtr<FJsonValue>> Rows;
		Rows.Reserve(Items.Num());
		for (const ItemType& Item : Items)
		{
			Rows.Add(MakeShared<FJsonValueObject>(ToJson(Item)));
		}
		return EncodeRows(MoveTemp(Rows), Range.Offset, Range.Total);
	}

	/** Build a stable page of structured rows without formatting entries outside the requested window. */
	template <typename ItemType, typename Render>
	FString Page(const TArray<ItemType>& Items, int32 Offset, int32 Limit, Render&& ToJson)
	{
		if (!IsPage(Offset, Limit))
		{
			return Fail(TEXT("Use a nonnegative offset and a limit of 1 to 100."));
		}
		const int32 Start = FMath::Min(Offset, Items.Num());
		const int32 Count = FMath::Min(Limit, Items.Num() - Start);
		TArray<TSharedPtr<FJsonValue>> Rows;
		Rows.Reserve(Count);
		for (int32 Index = Start; Index < Start + Count; ++Index)
		{
			Rows.Add(MakeShared<FJsonValueObject>(ToJson(Items[Index])));
		}
		return EncodeRows(MoveTemp(Rows), Start, Items.Num());
	}
}
