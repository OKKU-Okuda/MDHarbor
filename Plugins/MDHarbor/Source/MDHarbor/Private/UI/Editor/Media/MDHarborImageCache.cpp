/** @file Share image decoding across documents while creating and releasing Slate resources on the game thread. */
#include "UI/Editor/Media/MDHarborImageCache.h"
#include "Algo/AnyOf.h"

#include "Containers/Queue.h"
#include "Containers/Ticker.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Serialization/Archive.h"
#include "Storage/Loading/MDHarborReadQueue.h"
#include "UI/Editor/Media/MDHarborImageLimits.h"

namespace MDHarborImageLoading
{
	using FLimits = FMDHarborImageLimits;

	/** File identity includes both metadata values so a same-size replacement can invalidate the preview. */
	struct FRevision
	{
		FString Path;
		FDateTime Modified;
		int64 Bytes = 0;

		/** Preserve case on filesystems where case distinguishes two different attachments. */
		bool operator==(const FRevision& Other) const
		{
			return Bytes == Other.Bytes && Modified == Other.Modified &&
				Path.Equals(Other.Path, PLATFORM_WINDOWS ? ESearchCase::IgnoreCase : ESearchCase::CaseSensitive);
		}

		/** Coalesce only identical path and revision pairs. */
		friend uint32 GetTypeHash(const FRevision& Value)
		{
			return HashCombineFast(GetTypeHash(Value.Path), HashCombineFast(GetTypeHash(Value.Bytes), GetTypeHash(Value.Modified.GetTicks())));
		}

		/** Recheck before reading and again before publishing so changed files never populate an old revision. */
		bool IsCurrent() const
		{
			const FFileStatData Stat = IFileManager::Get().GetStatData(*Path);
			return Stat.bIsValid && !Stat.bIsDirectory && Stat.FileSize == Bytes && Stat.ModificationTime == Modified;
		}
	};

	/** All callbacks belong to the game thread and refer only weakly to editor controls. */
	struct FRecipient
	{
		FMDHarborImageCache::FValidate Validate;
		FMDHarborImageCache::FReady Ready;
	};

	/** One cache entry can serve many copies of the same image at different sizes. */
	struct FEntry
	{
		FRevision Revision;
		TWeakObjectPtr<UTexture2D> Texture;
		TWeakPtr<FMDHarborImageSurface> Surface;
		TArray<FRecipient> Recipients;
		bool bUsed = false;
		bool bQueued = false;
		bool bFailed = false;

		/** Reuse the existing brush when possible, or wrap its still-live texture during a rebuild. */
		TSharedPtr<FMDHarborImageSurface> FindSurface()
		{
			if (const TSharedPtr<FMDHarborImageSurface> Shared = Surface.Pin())
			{
				return Shared;
			}
			if (UTexture2D* Existing = Texture.Get())
			{
				const TSharedRef<FMDHarborImageSurface> Result = MakeShared<FMDHarborImageSurface>(Existing);
				Surface = Result;
				return Result;
			}
			return {};
		}

		/** Stop abandoned jobs before disk access or texture creation whenever possible. */
		bool IsWanted() const
		{
			return Recipients.ContainsByPredicate([](const FRecipient& Item) { return Item.Validate(); });
		}

		/** Detach callbacks before swapping content. A widget is free to disappear during delivery. */
		void Finish(const TSharedPtr<FMDHarborImageSurface>& Result, bool bInvalidFile)
		{
			bQueued = false;
			bFailed = bInvalidFile;
			TArray<MDHarborImageLoading::FRecipient> Waiting = MoveTemp(Recipients);
			if (!Result)
			{
				return;
			}
			Surface = Result;
			Texture = CastChecked<UTexture2D>(Result->Texture.Get());
			for (const FRecipient& Item : Waiting)
			{
				if (Item.Validate())
				{
					Item.Ready(Result.ToSharedRef());
				}
			}
		}
	};

	/** Own the bytes that were inspected, including small files handed off to a background worker. */
	struct FInput
	{
		TArray64<uint8> Data;

		/** Check the open handle before allocating. Never reopen a path between inspection and decoding. */
		bool Read(const FRevision& Revision)
		{
			if (!FLimits::AllowsFile(Revision.Bytes) || !Revision.IsCurrent())
			{
				return false;
			}
			if (!Data.IsEmpty())
			{
				return Data.Num() == Revision.Bytes;
			}
			TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Revision.Path, FILEREAD_Silent));
			if (!Reader || Reader->TotalSize() != Revision.Bytes)
			{
				return false;
			}
			Data.SetNumUninitialized(Revision.Bytes);
			Reader->Serialize(Data.GetData(), Revision.Bytes);
			return Reader->Close() && !Reader->IsError();
		}

		/** Inspect compressed metadata first. Neither this path nor the worker accesses Slate or UObjects. */
		FImage Decode(const FRevision& Revision, bool* OutDefer = nullptr)
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::DecodeImage);
			if (!Read(Revision))
			{
				return {};
			}
			IImageWrapperModule* Module = FModuleManager::GetModulePtr<IImageWrapperModule>(TEXT("ImageWrapper"));
			if (!Module)
			{
				return {};
			}
			const EImageFormat Codec = Module->DetectImageFormat(Data.GetData(), Data.Num());
			if (Codec == EImageFormat::PNG)
			{
				// Some PNGs expand inside SetCompressed, before the regular wrapper checks below.
				const int64 Bound = FLimits::PngRasterBound(Data);
				if (!Bound)
				{
					return {};
				}
				if (OutDefer && Bound > FLimits::ImmediateRasterBytes)
				{
					*OutDefer = true;
					return {};
				}
			}
			else if (Codec != EImageFormat::JPEG && Codec != EImageFormat::GrayscaleJPEG)
			{
				return {};
			}

			TSharedPtr<IImageWrapper> Wrapper = Module->CreateImageWrapper(Codec);
			if (!Wrapper || !Wrapper->SetCompressed(Data.GetData(), Data.Num()))
			{
				return {};
			}
			const int64 Width = Wrapper->GetWidth();
			const int64 Height = Wrapper->GetHeight();
			const int32 Depth = Wrapper->GetBitDepth();
			const ERGBFormat Channels = Wrapper->GetFormat();
			if ((Depth != 8 && Depth != 16) || (Channels != ERGBFormat::BGRA
				&& Channels != ERGBFormat::RGBA && Channels != ERGBFormat::Gray))
			{
				return {};
			}
			const int64 Expected = FLimits::RasterBytes(Width, Height, IImageWrapper::GetRGBFormatBytesPerPel(Channels, Depth));
			if (!Expected)
			{
				return {};
			}
			if (OutDefer && Expected > FLimits::ImmediateRasterBytes)
			{
				*OutDefer = true;
				return {};
			}

			// GetRawImage is not exported on UE 5.9. Consume native pixels once when no conversion is needed.
			FImage Pixels;
			bool bNative = false;
			const ERawImageFormat::Type Format = Wrapper->GetClosestRawImageFormat(&bNative);
			if (Format == ERawImageFormat::Invalid)
			{
				return {};
			}
			if (bNative)
			{
				Data.Empty();
				if (!Wrapper->GetRaw(Pixels.RawData))
				{
					return {};
				}
				Pixels.SizeX = int32(Width);
				Pixels.SizeY = int32(Height);
				Pixels.NumSlices = 1;
				Pixels.Format = Format;
				Pixels.GammaSpace = ERawImageFormat::GetDefaultGammaSpace(Format);
			}
			else
			{
				// Let UE convert non-native channel ordering from the very same validated bytes.
				Wrapper.Reset();
				if (!FImageUtils::DecompressImage(Data.GetData(), Data.Num(), Pixels))
				{
					return {};
				}
			}
			if (Pixels.SizeX != Width || Pixels.SizeY != Height || Pixels.NumSlices != 1 || Pixels.Format != Format
				|| Pixels.RawData.Num() != Expected || FLimits::RasterBytes(Pixels.SizeX, Pixels.SizeY, Pixels.GetBytesPerPixel()) != Expected)
			{
				return {};
			}
			return Pixels;
		}
	};

	/** Transient texture upload is restricted to the game thread, including cache misses in a small document. */
	static TSharedPtr<FMDHarborImageSurface> Upload(const FImage& Pixels)
	{
		check(IsInGameThread());
		if (!Pixels.RawData.IsEmpty())
		{
			if (UTexture2D* Texture = FImageUtils::CreateTexture2DFromImage(Pixels))
			{
				return MakeShared<FMDHarborImageSurface>(Texture);
			}
		}
		return {};
	}

	/** Subscribers in different editors can share the same read without sharing access decisions. */
	struct FJob
	{
		FRevision Revision;
		FInput Input;
		TArray<TWeakPtr<FEntry>> Subscribers;

		/** A read is useful only while some current editor still resolves and displays this path. */
		bool IsWanted() const
		{
			return Algo::AnyOf(Subscribers, [](const TWeakPtr<FEntry>& Weak)
			{
				const TSharedPtr<FEntry> Entry = Weak.Pin();
				return Entry && Entry->IsWanted();
			});
		}
	};

	/** Keep CPU work bounded across nested editors and windows, with at most one game-thread upload per tick. */
	class FDecoder final : public TSharedFromThis<FDecoder>
	{
	public:
		/** Only immutable revisions and privately owned compressed data enter the worker pool. */
		void Enqueue(const TSharedRef<FEntry>& Entry, FInput&& Input)
		{
			check(IsInGameThread());
			Entry->bQueued = true;
			TSharedPtr<MDHarborImageLoading::FJob>& Job = Jobs.FindOrAdd(Entry->Revision);
			if (!Job)
			{
				Job = MakeShared<FJob>();
				Job->Revision = Entry->Revision;
				Job->Input = MoveTemp(Input);
				Waiting.Enqueue(Job);
			}
			Job->Subscribers.RemoveAllSwap([](const auto& Weak) { return !Weak.IsValid(); });
			Job->Subscribers.Add(Entry);
			if (!Ticker.IsValid())
			{
				Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this, &FDecoder::Tick));
			}
		}

		/** Do not enqueue a completion task that can run after the plugin unloads. */
		void Stop()
		{
			if (Ticker.IsValid())
			{
				FTSTicker::RemoveTicker(Ticker);
			}
			Ticker.Reset();
			Waiting.Empty();
			Jobs.Reset();
			for (MDHarborImageLoading::FDecoder::FSlot& Slot : Slots)
			{
				Slot.Queue.Drain();
				Slot.Active.Reset();
			}
		}

	private:
		/** Use the same cancellable worker primitive as the document read path. */
		struct FSlot
		{
			TMDHarborReadQueue<FImage> Queue;
			TSharedPtr<FJob> Active;
		};

		/** Publish only a current revision. A stale recipient cannot resurrect a removed block or an expired draft. */
		void Finish(const TSharedRef<FJob>& Job, const FImage* Pixels)
		{
			Jobs.Remove(Job->Revision);
			const bool bCurrent = Pixels && Job->IsWanted() && Job->Revision.IsCurrent();
			const TSharedPtr<FMDHarborImageSurface> Result = bCurrent ? Upload(*Pixels) : TSharedPtr<FMDHarborImageSurface>();
			for (const TWeakPtr<MDHarborImageLoading::FEntry>& Weak : Job->Subscribers)
			{
				if (const TSharedPtr<MDHarborImageLoading::FEntry> Entry = Weak.Pin())
				{
					Entry->Finish(Result, bCurrent && !Result);
				}
			}
		}

		/** Skip abandoned requests before launching the next worker, without blocking input on a decode. */
		void StartNext(FSlot& Slot, int32& ScanBudget)
		{
			TSharedPtr<FJob> Job;
			while (ScanBudget > 0 && Waiting.Dequeue(Job))
			{
				--ScanBudget;
				if (!Job->IsWanted())
				{
					Finish(Job.ToSharedRef(), nullptr);
					continue;
				}
				Slot.Active = Job;
				Slot.Queue.Submit([Revision = Job->Revision, Input = MoveTemp(Job->Input)](const std::atomic<bool>& Cancelled) mutable
				{
					return Cancelled.load() ? FImage() : Input.Decode(Revision);
				});
				return;
			}
		}

		/** Stop ticking entirely once every subscriber has an image or has left the document. */
		bool Tick(float)
		{
			check(IsInGameThread());
			// Alternate the first candidate. A long run of small files cannot starve a completed second decoder.
			constexpr int32 WorkerCount = int32(UE_ARRAY_COUNT(Slots));
			for (int32 Offset = 0; Offset < WorkerCount; ++Offset)
			{
				const int32 Candidate = (First + Offset) % WorkerCount;
				MDHarborImageLoading::FDecoder::FSlot& Slot = Slots[Candidate];
				FImage Pixels;
				if (!Slot.Active || !Slot.Queue.Poll(Pixels))
				{
					continue;
				}
				const TSharedPtr<MDHarborImageLoading::FJob> Job = MoveTemp(Slot.Active);
				Finish(Job.ToSharedRef(), &Pixels);
				First = (Candidate + 1) % WorkerCount;
				break;
			}
			// Retire abandoned requests incrementally after rapid navigation through image-heavy sheets.
			int32 ScanBudget = 32;
			for (MDHarborImageLoading::FDecoder::FSlot& Slot : Slots)
			{
				if (!Slot.Active)
				{
					StartNext(Slot, ScanBudget);
				}
			}
			if (!Jobs.IsEmpty())
			{
				return true;
			}
			Jobs.Empty();
			Ticker.Reset();
			return false;
		}

		FSlot Slots[2]; /**< Bound simultaneous decoders even with many open documents. */
		int32 First = 0; /**< Round-robin delivery priority between worker slots. */
		TQueue<TSharedPtr<FJob>> Waiting; /**< File order within each editor. */
		TMap<FRevision, TSharedPtr<FJob>> Jobs; /**< Deduplicate pending and already-running reads alike. */
		FTSTicker::FDelegateHandle Ticker; /**< Exists only while work is outstanding. */
	};

	static TSharedPtr<FDecoder> Decoder;
	static FDelegateHandle PreExit;
	static bool bStopping = false;
}

/** Create an image surface that retains the supplied texture. */
FMDHarborImageSurface::FMDHarborImageSurface(UTexture2D* InTexture)
	: Texture(InTexture), Size(InTexture->GetSizeX(), InTexture->GetSizeY())
{
	// Each live brush keeps its own texture safe through a widget replacement or a deferred paint.
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = Size;
	Brush.SetResourceObject(InTexture);
}

/** The first ticker runs after the current layout finishes constructing its recipients. */
void FMDHarborImageCache::FResult::Watch(FValidate Validate, FReady Ready) const
{
	check(IsInGameThread() && Pending && Validate && Ready);
	Pending->Recipients.Add({MoveTemp(Validate), MoveTemp(Ready)});
}

/** Keep only the previous layout's weak texture references for immediate reuse. */
void FMDHarborImageCache::BeginLayout()
{
	SynchronousLoads = 0;
	for (auto It = Entries.CreateIterator(); It; ++It)
	{
		MDHarborImageLoading::FEntry& Entry = *It.Value();
		if (!Entry.bUsed)
		{
			It.RemoveCurrent();
			continue;
		}
		Entry.bUsed = false;
		Entry.Recipients.Reset();
	}
}

/** Check file identity before cache lookup and load ImageWrapper before any worker can access it. */
FMDHarborImageCache::FResult FMDHarborImageCache::Resolve(const FString& ResolvedPath)
{
	using namespace MDHarborImageLoading;
	check(IsInGameThread());
	if (bStopping || ResolvedPath.IsEmpty() || FPaths::IsRelative(ResolvedPath))
	{
		return {};
	}
	FString Path = ResolvedPath;
	FPaths::NormalizeFilename(Path);
	if (!FPaths::CollapseRelativeDirectories(Path))
	{
		return {};
	}
	const FFileStatData Stat = IFileManager::Get().GetStatData(*Path);
	if (!Stat.bIsValid || Stat.bIsDirectory || !FLimits::AllowsFile(Stat.FileSize))
	{
		return {};
	}

	const FRevision Revision{Path, Stat.ModificationTime, Stat.FileSize};
	TSharedPtr<MDHarborImageLoading::FEntry>& Entry = Entries.FindOrAdd(Path);
	if (!Entry || !(Entry->Revision == Revision))
	{
		Entry = MakeShared<FEntry>();
		Entry->Revision = Revision;
	}
	Entry->bUsed = true;
	if (const TSharedPtr<FMDHarborImageSurface> Surface = Entry->FindSurface())
	{
		return {Surface, {}};
	}
	if (Entry->bQueued)
	{
		return {{}, Entry};
	}
	if (Entry->bFailed)
	{
		return {};
	}
	if (!FModuleManager::LoadModulePtr<IImageWrapperModule>(TEXT("ImageWrapper")))
	{
		return {};
	}

	FInput Input;
	if (Revision.Bytes <= FLimits::ImmediateFileBytes && SynchronousLoads < FLimits::ImmediateImages)
	{
		++SynchronousLoads;
		bool bDefer = false;
		const FImage Pixels = Input.Decode(Revision, &bDefer);
		if (!Revision.IsCurrent())
		{
			return {};
		}
		if (!bDefer)
		{
			const TSharedPtr<FMDHarborImageSurface> Surface = Upload(Pixels);
			Entry->Finish(Surface, !Surface);
			return {Surface, {}};
		}
	}
	if (!Decoder)
	{
		// Engine exit may otherwise release ImageWrapper or the pool before the editor module unloads.
		PreExit = FCoreDelegates::OnEnginePreExit.AddStatic(&FMDHarborImageCache::Shutdown);
		Decoder = MakeShared<FDecoder>();
	}
	Decoder->Enqueue(Entry.ToSharedRef(), MoveTemp(Input));
	return {{}, Entry};
}

/** Drain before ImageWrapper and this module can be released by the editor. */
void FMDHarborImageCache::Shutdown()
{
	using namespace MDHarborImageLoading;
	bStopping = true;
	if (PreExit.IsValid())
	{
		FCoreDelegates::OnEnginePreExit.Remove(PreExit);
	}
	PreExit.Reset();
	if (Decoder)
	{
		Decoder->Stop();
	}
	Decoder.Reset();
}
