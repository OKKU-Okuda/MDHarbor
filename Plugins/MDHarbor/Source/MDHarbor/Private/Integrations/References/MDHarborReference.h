/** @file MDHarborReference.h
 * Portable Unreal object and member references encoded as ordinary Markdown links.
 */
#pragma once

#include "CoreMinimal.h"

/** Only object identity and visible reflection metadata are referenced. Values are never serialized. */
enum class EMDHarborReferenceKind : uint8
{
	Object,
	Property,
	Function,
	Parameter
};

/** A validated owner and optional member. No UObject load is required to parse or display the link. */
struct MDHARBOR_API FMDHarborReference
{
	/** Canonical owner path, for example /Script/Engine.Actor or /Game/Docs/BP_Box.BP_Box. */
	FString Path;
	EMDHarborReferenceKind Kind = EMDHarborReferenceKind::Object;

	/** Reflected internal name, independent of translated display text and editor settings. */
	FString Member;
	/** A pin is identified by both its declaring function in Member and its own reflected name. */
	FString Parameter = {};

	/** Function and pin links both navigate to a function declaration. */
	bool IsFunctionMember() const
	{
		return Kind == EMDHarborReferenceKind::Function || Kind == EMDHarborReferenceKind::Parameter;
	}

	/** Return a portable link to the function containing this pin. */
	FMDHarborReference FunctionReference() const
	{
		if (!IsFunctionMember())
		{
			return {};
		}
		return {Path, EMDHarborReferenceKind::Function, Member};
	}

	/** Accept a bare object path or a complete ueasset: destination including a member fragment. */
	static TOptional<FMDHarborReference> Parse(const FString& Target);

	/** Normalize an owner only. Member fragments are not valid object paths. */
	static FString NormalizeOwner(const FString& Raw);

	/** Check a decoded reflected name before presenting it in a picker or building a destination. */
	static bool IsMemberName(const FString& Name);

	/** Produce the canonical destination, escaping member names that contain Markdown delimiters. */
	FString Target() const;

	/** Provide a plain label that also makes sense in a Markdown viewer outside Unreal. */
	FString Label() const;

	/** Escape the label separately from the destination to preserve ordinary Markdown syntax. */
	FString Markdown() const;

	/** Distinguish reflected native classes and structs from Content Browser assets. */
	bool IsNative() const;

	/** Compare the name, kind and owner without relying on the currently translated label. */
	bool Matches(const FMDHarborReference& Other) const;
};
