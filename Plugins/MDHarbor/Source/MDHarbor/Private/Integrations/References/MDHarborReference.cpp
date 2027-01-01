/** @file MDHarborReference.cpp
 * Parse portable Unreal destinations without touching the asset registry or loading classes.
 */
#include "Integrations/References/MDHarborReference.h"

#include "GenericPlatform/GenericPlatformHttp.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"

/** Permit Blueprint punctuation such as "Is Ready?" and "Slot #1" in a decoded name. */
bool FMDHarborReference::IsMemberName(const FString& Name)
{
	if (Name.IsEmpty() || Name.Len() >= NAME_SIZE || Name == TEXT("None")
		|| FChar::IsWhitespace(Name[0]) || FChar::IsWhitespace(Name[Name.Len() - 1]))
	{
		return false;
	}
	for (const TCHAR Ch : Name)
	{
		// Keep paths, inline HTML and table delimiters out of the visible Markdown label.
		if (Ch < 32 || Ch == 127 || Ch == 0xfffd || FCString::Strchr(TEXT("/\\<>|"), Ch))
		{
			return false;
		}
	}
	return true;
}

namespace MDHarborReferenceSyntaxPrivate
{
	/** Reject malformed percent sequences rather than binding them to a different field. */
	static bool DecodeMember(const FString& Encoded, FString& OutName)
	{
		if (Encoded.Len() > 12 * NAME_SIZE)
		{
			return false;
		}
		for (int32 Index = 0; Index < Encoded.Len(); ++Index)
		{
			// A literal second fragment is ambiguous. A reflected '#' is encoded as %23.
			if (Encoded[Index] == TEXT('#'))
			{
				return false;
			}
			if (Encoded[Index] != TEXT('%'))
			{
				continue;
			}
			if (Index + 2 >= Encoded.Len() || !FChar::IsHexDigit(Encoded[Index + 1]) || !FChar::IsHexDigit(Encoded[Index + 2])
				|| (Encoded[Index + 1] == TEXT('0') && Encoded[Index + 2] == TEXT('0')))
			{
				return false;
			}
			Index += 2;
		}
		OutName = FGenericPlatformHttp::UrlDecode(Encoded);
		return FMDHarborReference::IsMemberName(OutName);
	}
}

/** Keep the long package name and its object name together. Native paths must identify a reflected type. */
FString FMDHarborReference::NormalizeOwner(const FString& Raw)
{
	FString Result = Raw.TrimStartAndEnd();
	if (Result.StartsWith(TEXT("<")) && Result.EndsWith(TEXT(">")))
	{
		Result = Result.Mid(1, Result.Len() - 2);
	}
	Result.RemoveFromStart(TEXT("ueasset:"), ESearchCase::IgnoreCase);
	// Accept UE copy-reference text, including a class prefix and quoted path.
	Result = FPackageName::ExportTextPathToObjectPath(Result);
	Result.TrimStartAndEndInline();
	// Downstream asset registry and reflection APIs construct FNames from untrusted Markdown.
	if (Result.Len() >= NAME_SIZE)
	{
		return {};
	}
	int32 Slash;
	if (!Result.StartsWith(TEXT("/")) || !Result.FindLastChar(TEXT('/'), Slash)
		|| Slash < 2 || Slash == Result.Len() - 1 || Result.Contains(TEXT("//")))
	{
		return FString();
	}
	for (TCHAR C : Result)
	{
		if (FChar::IsWhitespace(C) || C < 32 || FCString::Strchr(TEXT("\\'\"<>:|?*()[]#,"), C))
		{
			return FString();
		}
	}
	int32 Dot;
	if (!Result.FindChar(TEXT('.'), Dot))
	{
		if (Result.StartsWith(TEXT("/Script/")))
		{
			return {};
		}
		const FString Expanded = Result + TEXT(".") + FPackageName::GetLongPackageAssetName(Result);
		return Expanded.Len() < NAME_SIZE ? Expanded : FString();
	}
	if (Result.StartsWith(TEXT("/Script/")) && (Slash != 7))
	{
		return {};
	}
	if (Dot <= Slash + 1 || Dot == Result.Len() - 1 || Result.Mid(Dot + 1).Contains(TEXT(".")))
	{
		return FString();
	}
	return Result;
}

/** Parse a bare Unreal path or the destination of an ordinary Markdown link. */
TOptional<FMDHarborReference> FMDHarborReference::Parse(const FString& Raw)
{
	FString Address = Raw.TrimStartAndEnd();
	if (Address.StartsWith(TEXT("<")) && Address.EndsWith(TEXT(">")))
	{
		Address = Address.Mid(1, Address.Len() - 2);
	}
	FMDHarborReference Result;
	int32 Split = INDEX_NONE;
	if (Address.FindChar(TEXT('#'), Split))
	{
		FString Fragment = Address.Mid(Split + 1);
		Address.LeftInline(Split);
		if (Fragment.RemoveFromStart(TEXT("property/"), ESearchCase::IgnoreCase))
		{
			Result.Kind = EMDHarborReferenceKind::Property;
		}
		else if (Fragment.RemoveFromStart(TEXT("function/"), ESearchCase::IgnoreCase))
		{
			Result.Kind = EMDHarborReferenceKind::Function;
			// Split the structural separator before decoding. Escaped slashes cannot create a new component.
			int32 Divider;
			if (Fragment.FindChar(TEXT('/'), Divider))
			{
				FString Pin = Fragment.Mid(Divider + 1);
				if (!Pin.RemoveFromStart(TEXT("parameter/"), ESearchCase::IgnoreCase)
					|| !MDHarborReferenceSyntaxPrivate::DecodeMember(Pin, Result.Parameter))
				{
					return {};
				}
				Fragment.LeftInline(Divider);
				Result.Kind = EMDHarborReferenceKind::Parameter;
			}
		}
		else
		{
			return {};
		}
		if (!MDHarborReferenceSyntaxPrivate::DecodeMember(Fragment, Result.Member))
		{
			return {};
		}
	}
	Result.Path = NormalizeOwner(Address);
	if (Result.Path.IsEmpty())
	{
		return {};
	}
	return Result;
}

/** Encode just the member component. Package paths retain their familiar Unreal form. */
FString FMDHarborReference::Target() const
{
	const FString Owner = NormalizeOwner(Path);
	if (Owner.IsEmpty() || (Kind != EMDHarborReferenceKind::Parameter && !Parameter.IsEmpty()))
	{
		return {};
	}
	FString Address = TEXT("ueasset:") + Owner;
	if (Kind == EMDHarborReferenceKind::Object)
	{
		return Member.IsEmpty() ? Address : FString();
	}
	if (!IsMemberName(Member))
	{
		return {};
	}
	if (Kind == EMDHarborReferenceKind::Property)
	{
		return Address + TEXT("#property/") + FGenericPlatformHttp::UrlEncode(Member);
	}
	if (!IsFunctionMember())
	{
		return {};
	}
	Address += TEXT("#function/") + FGenericPlatformHttp::UrlEncode(Member);
	if (Kind == EMDHarborReferenceKind::Parameter)
	{
		if (!IsMemberName(Parameter))
		{
			return {};
		}
		Address += TEXT("/parameter/") + FGenericPlatformHttp::UrlEncode(Parameter);
	}
	return Address;
}

/** Use the reflected identifier in the label so users can still read it outside Unreal. */
FString FMDHarborReference::Label() const
{
	int32 Dot = INDEX_NONE;
	FString Result = Path.FindLastChar(TEXT('.'), Dot) ? Path.Mid(Dot + 1) : FPaths::GetCleanFilename(Path);
	if (Kind != EMDHarborReferenceKind::Object)
	{
		Result += TEXT(".") + Member;
	}
	if (IsFunctionMember())
	{
		Result += TEXT("()");
	}
	if (Kind == EMDHarborReferenceKind::Parameter)
	{
		Result += TEXT(".") + Parameter;
	}
	return Result;
}

/** Encode Markdown delimiters in the label without changing the reflected name. */
FString FMDHarborReference::Markdown() const
{
	const FString Address = Target();
	if (Address.IsEmpty())
	{
		return {};
	}
	return FString::Printf(TEXT("[%s](%s)"), *MDHarborInline::EscapeLabel(Label()), *Address);
}

/** Native classes and script structs live under the /Script/ mount. */
bool FMDHarborReference::IsNative() const
{
	return Path.StartsWith(TEXT("/Script/"), ESearchCase::IgnoreCase);
}

/** Use FName-style case-insensitive equality for both path and member. */
bool FMDHarborReference::Matches(const FMDHarborReference& Other) const
{
	return Kind == Other.Kind && Path.Equals(Other.Path, ESearchCase::IgnoreCase)
		&& Member.Equals(Other.Member, ESearchCase::IgnoreCase)
		&& Parameter.Equals(Other.Parameter, ESearchCase::IgnoreCase);
}
