/** @file Optional live code fence previews, editor actions and non-owning inspection. */
#pragma once

#include "CoreMinimal.h"
#include "Types/ISlateMetaData.h"
#include "Widgets/SCompoundWidget.h"

/** Move the caret to a one-based source line. */
DECLARE_DELEGATE_OneParam(FOnMDHarborCodeLineRequested, int32);

/** Values and weak editor actions delivered only when the author opens a rendered fence. */
struct FMDHarborFenceContext
{
	FString Language;
	FString Source;
	bool bDark = true;
	TDelegate<void(const FText&)> OnInsertSample; /**< Unbound when reading or inserting is not permitted. */
	FOnMDHarborCodeLineRequested OnGoToLine; /**< Optional jump from a diagnostic to the editable source. */
};

/** Machine-readable state. Revisions disambiguate a retained image and an in-flight request. */
enum class EMDHarborPreviewState : uint8
{
	Empty, Waiting, Loading, Rendering, Ready, Error, Unavailable, Installing
};

/** Actions that the isolated UI driver may request. Installation is intentionally absent. */
enum class EMDHarborPreviewAction : uint8
{
	Refresh, ToggleTheme
};

/** Snapshot for diagnostics without reading the diagram, accessing a browser or exposing a widget pointer. */
struct FMDHarborPreviewStatus
{
	EMDHarborPreviewState State = EMDHarborPreviewState::Empty;
	uint32 Requested = 0;
	uint32 Rendered = 0;
	bool bDark = true;
	FText Message;
};

/** Implement live previews without a second document model or a dependency on editor internals. */
class SMDHarborFencePreview : public SCompoundWidget
{
public:
	/** Receive the new source value without writing back to the editor during this callback. */
	virtual void SetSource(const FText& Value) = 0;
	/** Return read-only preview state for diagnostics. */
	virtual FMDHarborPreviewStatus Inspect() const = 0;
	/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
	virtual bool Request(EMDHarborPreviewAction Action) { return false; }
};

/** Inspect a host without owning the extension widget or retaining a pointer into its module. */
class FMDHarborPreviewMetadata final : public ISlateMetaData
{
public:
	SLATE_METADATA_TYPE(FMDHarborPreviewMetadata, ISlateMetaData)

	/** The editor binds one metadata object to a single activation of its own preview host. */
	explicit FMDHarborPreviewMetadata(const TSharedRef<SMDHarborFencePreview>& InHost) : Host(InHost) {}
	/** Copy the status only if this activation is still attached and outside another extension callback. */
	MDHARBOR_API bool Inspect(FMDHarborPreviewStatus& OutStatus) const;
	/** Reject stale, recursive and off-thread actions without entering the renderer. */
	MDHARBOR_API bool Request(EMDHarborPreviewAction Action) const;

private:
	/** Recheck the exact metadata object. A replacement can reuse the same host and language. */
	TSharedPtr<SMDHarborFencePreview> Resolve() const;
	TWeakPtr<SMDHarborFencePreview> Host;
};
