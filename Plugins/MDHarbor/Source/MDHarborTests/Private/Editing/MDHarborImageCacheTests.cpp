/** @file Test image reuse, asynchronous delivery and stale-result isolation in detached editors. */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Editor/Media/MDHarborImageLimits.h"
#include "UI/Editor/Media/MDHarborImagePlacement.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestStorage.h"
#include "Widgets/Images/SImage.h"

namespace MDHarborImageCacheTestsPrivate
{
	/** Generate deterministic noise or flat color to exercise the compressed and expanded limits independently. */
	static bool WritePng(const FString& Path, int32 Width, int32 Height, bool bSolid = false)
	{
		TArray<FColor> Pixels;
		if (bSolid)
		{
			Pixels.Init(FColor::Green, Width * Height);
		}
		else
		{
			FRandomStream Random(37);
			Pixels.Reserve(Width * Height);
			for (int32 Index = 0; Index < Width * Height; ++Index)
			{
				const uint32 Sample = Random.GetUnsignedInt();
				Pixels.Emplace(uint8(Sample), uint8(Sample >> 8), uint8(Sample >> 16), 255);
			}
		}
		TArray64<uint8> Compressed;
		FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Compressed);
		return !Compressed.IsEmpty() && FFileHelper::SaveArrayToFile(Compressed, *Path);
	}

	/** Observe the actual texture held by the painted image, independent of private cache counters. */
	static UObject* TextureOf(const TSharedPtr<SWidget>& Block)
	{
		if (!Block)
		{
			return nullptr;
		}
		const TSharedPtr<SImage> Raster = MDHarborTestControls::FindControl<SImage>(Block.ToSharedRef(),
			TEXT("MDHarbor.Image.Raster"), TEXT("SImage"));
		if (!Raster)
		{
			return nullptr;
		}
		Raster->SlatePrepass(1.f);
		const FSlateBrush* Brush = Raster->GetImage();
		return Brush ? Brush->GetResourceObject() : nullptr;
	}

	/** A deferred slot must keep its original parent and may replace only its own placeholder. */
	static bool IsWaiting(const TSharedPtr<SWidget>& Block)
	{
		return Block && MDHarborTestControls::FindControl<SWidget>(Block.ToSharedRef(), TEXT("MDHarbor.Image.Deferred"), NAME_None)
			&& MDHarborTestControls::FindControl<SWidget>(Block.ToSharedRef(), TEXT("MDHarbor.Image.Placeholder"), NAME_None);
	}
}

/** Verify allocation boundaries without creating a maximum-size image or relying on available GPU memory. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImageLimitsTest, "MDHarbor.Slate.ImageLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise file, decoded-pixel and early PNG limits, including integer overflow inputs. */
bool FMDHarborImageLimitsTest::RunTest(const FString&)
{
	using FLimits = FMDHarborImageLimits;
	TestTrue(TEXT("The encoded byte budget is positive and inclusive"),
		!FLimits::AllowsFile(0) && FLimits::AllowsFile(FLimits::MaxBytes) && !FLimits::AllowsFile(FLimits::MaxBytes + 1));
	TestTrue(TEXT("RGBA8 and RGBA16 both respect the expanded byte budget"),
		FLimits::RasterBytes(8192, 8192, 4) == FLimits::MaxBytes && !FLimits::RasterBytes(8192, 8193, 4)
		&& FLimits::RasterBytes(8192, 4096, 8) == FLimits::MaxBytes && !FLimits::RasterBytes(8193, 4096, 8));
	TestTrue(TEXT("A very long side is rejected even when area is small"),
		FLimits::RasterBytes(FLimits::MaxSide, 1, 1) == FLimits::MaxSide
		&& !FLimits::RasterBytes(1, FLimits::MaxSide + 1, 1) && !FLimits::RasterBytes(FLimits::MaxSide + 1, 1, 1));
	TestTrue(TEXT("Overflowing or missing dimensions never become a small allocation"),
		!FLimits::RasterBytes(MAX_int64, MAX_int64, 8) && !FLimits::RasterBytes(2, 1, MAX_int64)
		&& !FLimits::RasterBytes(-1, 5, 4) && !FLimits::RasterBytes(1, 0, 4) && !FLimits::RasterBytes(2, 2, 0));

	// Only metadata is needed here. An indexed image can expand before the wrapper returns dimensions.
	uint8 Header[33] = {137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R',
		0, 0, 32, 0, 0, 0, 32, 0, 1, 3};
	TestTrue(TEXT("The palette needs four output channels even for one-bit indices"),
		FLimits::PngRasterBound(Header) == FLimits::MaxBytes);
	Header[23] = 1;
	TestTrue(TEXT("One extra indexed row is rejected before entering SetCompressed"), !FLimits::PngRasterBound(Header));
	Header[23] = 0;
	Header[24] = 16;
	Header[25] = 6;
	TestTrue(TEXT("A 16-bit RGBA header reserves twice as much space"), !FLimits::PngRasterBound(Header));
	Header[24] = 8;
	TestTrue(TEXT("Truncated PNG metadata cannot pass inspection"), !FLimits::PngRasterBound(MakeConstArrayView64(Header, 32)));
	Header[12] = 'X';
	TestTrue(TEXT("An unexpected first chunk is never used as dimensions"), !FLimits::PngRasterBound(Header));
	return true;
}

/** Test real uploads without opening a window, driving global input, sleeping or manually ticking Slate. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImageCacheTest, "MDHarbor.Slate.ImageCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Validate both cache-hit and cold-path behavior with isolated local images. */
bool FMDHarborImageCacheTest::RunTest(const FString&)
{
	using namespace MDHarborImageCacheTestsPrivate;
	const TSharedRef<MDHarborTests::FStorage> Storage = MakeShared<MDHarborTests::FStorage>();
	const FString Sheets = Storage->Root / TEXT("Sheets");
	const FString Small = Storage->Root / TEXT("small.png");
	const FString Large = Storage->Root / TEXT("large.png");
	const FString Replaced = Storage->Root / TEXT("replaced.png");
	const FString Flat = Storage->Root / TEXT("flat.png");
	const FString Wide = Storage->Root / TEXT("wide.png");
	IFileManager& Files = IFileManager::Get();
	if (!TestTrue(TEXT("Generate three small files and two background candidates"),
		WritePng(Small, 8, 6) && WritePng(Storage->Root / TEXT("two.png"), 11, 9)
		&& WritePng(Storage->Root / TEXT("three.png"), 17, 13)
		&& WritePng(Large, 256, 256) && WritePng(Replaced, 256, 258)
		&& Files.FileSize(*Large) > FMDHarborImageLimits::ImmediateFileBytes
		&& Files.FileSize(*Replaced) > FMDHarborImageLimits::ImmediateFileBytes))
	{
		return false;
	}
	if (!TestTrue(TEXT("Flat PNGs fit on disk within the immediate file budget"),
		WritePng(Flat, 1025, 1024, true) && WritePng(Wide, FMDHarborImageLimits::MaxSide + 1, 1, true)
		&& Files.FileSize(*Flat) <= FMDHarborImageLimits::ImmediateFileBytes
		&& Files.FileSize(*Wide) <= FMDHarborImageLimits::ImmediateFileBytes))
	{
		return false;
	}

	const auto Block = [](const TSharedRef<SMDHarborMarkdownEditor>& Owner, int32 Index) -> TSharedPtr<SWidget>
	{
		return Owner->BlockWidgetsByIndex.IsValidIndex(Index) ? Owner->BlockWidgetsByIndex[Index].Pin() : nullptr;
	};
	// On a fresh editor these are the first two files, so a count limit cannot mask the pixel-budget test.
	const TSharedRef<SMDHarborMarkdownEditor> Compact = SNew(SMDHarborMarkdownEditor);
	Compact->SetImageBaseDir(Sheets);
	Compact->SetMarkdownText(TEXT("![flat](../flat.png)\n\n![wide](../wide.png)"));
	const TSharedPtr<SWidget> Oversized = Block(Compact, 1);
	if (!TestTrue(TEXT("The compact file defers a large raster and rejects a very long side before upload"),
		IsWaiting(Block(Compact, 0)) && Oversized && !TextureOf(Oversized) && !IsWaiting(Oversized)
		&& MDHarborTestControls::FindControl<SWidget>(Oversized.ToSharedRef(), TEXT("MDHarbor.Image.Placeholder"), NAME_None)))
	{
		return false;
	}

	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	Editor->SetImageBaseDir(Sheets);
	Editor->SetMarkdownText(TEXT("![small](../small.png)\n\n![other width](../small.png){width=50%}"));
	const TSharedPtr<SWidget> First = Block(Editor, 0);
	if (!TestTrue(TEXT("The same file at two widths uses one texture immediately"),
		TextureOf(First) && TextureOf(First) == TextureOf(Block(Editor, 1))))
	{
		return false;
	}
	Editor->RebuildBlockList();
	TestTrue(TEXT("Rebuilding the editor reuses its live texture"), TextureOf(First) == TextureOf(Block(Editor, 0)));

	// Invalidate each part of the file identity separately, even if a reference to the old widget survives.
	const FDateTime Stamp = FDateTime::UtcNow() - FTimespan::FromHours(2.);
	if (!TestTrue(TEXT("Change just the timestamp of the test file"), Files.SetTimeStamp(*Small, Stamp)))
	{
		return false;
	}
	Editor->RebuildBlockList();
	const TSharedPtr<SWidget> Changed = Block(Editor, 0);
	if (!TestTrue(TEXT("Timestamp-only changes cannot return an earlier texture"),
		TextureOf(Changed) && TextureOf(Changed) != TextureOf(First)))
	{
		return false;
	}
	if (!TestTrue(TEXT("Change only file size while retaining the replacement timestamp"),
		WritePng(Small, 41, 23) && Files.SetTimeStamp(*Small, Stamp)))
	{
		return false;
	}
	Editor->RebuildBlockList();
	const TSharedPtr<FMDHarborImageView> Resize = Editor->ImageFrames.FindRef(0).Pin();
	if (!TestTrue(TEXT("Size-only changes also replace the texture"),
		Resize && Resize->Source.Equals({41., 23.}) && TextureOf(Block(Editor, 0)) != TextureOf(Changed)))
	{
		return false;
	}

	const TSharedRef<int32> Changes = MakeShared<int32>(0);
	const TSharedRef<bool> Allowed = MakeShared<bool>(true);
	const TSharedRef<SMDHarborMarkdownEditor> Document = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([Changes](const FString&) { ++*Changes; }))
		.OnResolveDraftImage(FOnMDHarborResolveDraftImage::CreateLambda([Allowed, Large](const FString&)
		{
			return *Allowed ? Large : FString();
		}));
	Document->SetImageBaseDir(Sheets);
	Document->SetMarkdownText(TEXT("![one](../small.png)\n\n![two](../two.png)\n\n![three](../three.png)\n\n")
		TEXT("![large](../large.png)\n\n![same](../large.png)\n\n![revision](../replaced.png)\n\n")
		TEXT("![private](.mdharbor_drafts/images/private.png)"));
	if (!TestTrue(TEXT("The cold count budget defers the third file and the byte budget defers every large target"),
		TextureOf(Block(Document, 0)) && TextureOf(Block(Document, 1))
		&& IsWaiting(Block(Document, 2)) && IsWaiting(Block(Document, 3)) && IsWaiting(Block(Document, 4))
		&& IsWaiting(Block(Document, 5)) && IsWaiting(Block(Document, 6))))
	{
		return false;
	}
	const TSharedPtr<SWidget> Before = Block(Document, 3);
	const uint32 Generation = Document->WidgetGeneration;
	Document->SelectSingleBlock(3);
	Document->SetImageWidth(3, 50);
	const FString Edited = Document->GetMarkdownText();
	*Allowed = false;
	if (!TestTrue(TEXT("Replace a file before its scheduled read"), WritePng(Replaced, 8, 5)))
	{
		return false;
	}

	// A retained old widget must remain untouched, even though other editors still need the same path.
	const TSharedRef<SMDHarborMarkdownEditor> Peer = SNew(SMDHarborMarkdownEditor);
	// ProjectDir can be relative to the engine executable when both share a drive.
	// A synthetic relative base keeps this assertion meaningful on separate drives too.
	Peer->SetImageBaseDir(TEXT("MDHarborRelative/Workshop/Sheets"));
	const FString Absolute = Peer->ResolveMediaPath(TEXT("../Attachments/card.png"));
	TestTrue(TEXT("A project-relative sheet resolves to an absolute texture cache key"),
		!FPaths::IsRelative(Absolute) && Absolute == FPaths::ConvertRelativePathToFull(TEXT("MDHarborRelative/Workshop/Attachments/card.png")));
	Peer->SetImageBaseDir(Files.ConvertToRelativePath(*Sheets));
	Peer->SetMarkdownText(TEXT("![old](../large.png)"));
	const TSharedPtr<SWidget> Obsolete = Block(Peer, 0);
	Peer->SetMarkdownText(TEXT("A new sheet\n\n![new](../large.png)"));
	const TSharedPtr<SWidget> Current = Block(Peer, 1);
	if (!TestTrue(TEXT("A single large file also waits on a cold editor"), IsWaiting(Obsolete) && IsWaiting(Current)))
	{
		return false;
	}

	// Let the registered ticker drive the real worker pool and uploads. No nested task pumping is necessary.
	AddCommand(new FFunctionLatentCommand([this, Storage, Document, Peer, Compact, Changes, Block, Before, Generation, Edited,
		Obsolete, Current, Deadline = FPlatformTime::Seconds() + 15.]()
	{
		if (!TextureOf(Before) || !TextureOf(Block(Document, 2)) || !TextureOf(Current) || !TextureOf(Block(Compact, 0)))
		{
			if (FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
			AddError(TEXT("Timed out waiting for the shared image queue to populate its live slots."));
			return true;
		}
		const TSharedPtr<FMDHarborImageView> Expanded = Compact->ImageFrames.FindRef(0).Pin();
		TestTrue(TEXT("The compressed preview eventually displays its original dimensions without admitting the invalid one"),
			Expanded && Expanded->Source.Equals({1025., 1024.}) && !TextureOf(Block(Compact, 1)));
		TestTrue(TEXT("All live copies, including a different editor, share one uploaded resource"),
			TextureOf(Before) == TextureOf(Block(Document, 4)) && TextureOf(Before) == TextureOf(Current));
		const TSharedPtr<FMDHarborImageView> Image = Document->ImageFrames.FindRef(3).Pin();
		TestTrue(TEXT("Only the current placeholder is replaced, preserving the selected image and its new scale"),
			Document->WidgetGeneration == Generation && Block(Document, 3) == Before && Image && Image->bRaster
			&& Image->Source.Equals({256., 256.}) && Document->SelectedImageIndex() == 3
			&& Document->ImageWidth(3) == 50 && *Changes == 1 && Document->GetMarkdownText() == Edited);
		TestTrue(TEXT("Expired draft access, obsolete controls and changed revisions receive no pixels"),
			IsWaiting(Obsolete) && IsWaiting(Block(Document, 5)) && IsWaiting(Block(Document, 6))
			&& Block(Peer, 1) == Current && Peer->GetMarkdownText().StartsWith(TEXT("A new sheet")));
		Document->RebuildBlockList();
		TestTrue(TEXT("Rebuild sees the latest file, reuses the large texture and still enforces ownership"),
			TextureOf(Block(Document, 5)) && TextureOf(Block(Document, 3)) == TextureOf(Before)
			&& !TextureOf(Block(Document, 6)) && !IsWaiting(Block(Document, 6))
			&& IFileManager::Get().DirectoryExists(*Storage->Root));
		return true;
	}));
	return true;
}

#endif
