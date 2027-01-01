/** @file Synthesize short, original non-musical cues for the courier's actions. */
#include "Authoring/SkyloomCatalog.h"

#include "Audio.h"
#include "Memory/SharedBuffer.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"

namespace Skyloom
{
	/** Build an attack, a swept oscillator and a breath of filtered noise in mono PCM. */
	static bool MakeSound(FCatalog& Catalog, const TCHAR* Name, float Seconds, float StartHz, float EndHz, float Air)
	{
		constexpr int32 SampleRate = 44100;
		const int32 Count = FMath::RoundToInt(Seconds * SampleRate);
		FRandomStream Noise(6387 + Count);
		TArray<int16> PCM;
		PCM.Reserve(Count);
		double Phase = 0.;
		float Filter = 0.f;
		for (int32 I = 0; I < Count; ++I)
		{
			const float T = float(I) / SampleRate;
			const float U = float(I) / (Count - 1);
			const float Envelope = FMath::Min(1.f, T / .008f) * FMath::Square(1.f - U);
			const float Hz = FMath::Lerp(EndHz, StartHz, FMath::Exp(-6.f * U));
			Phase += UE_DOUBLE_TWO_PI * Hz / SampleRate;
			Filter += .18f * (Noise.FRandRange(-1.f, 1.f) - Filter);
			const float Carrier = float(.68 * FMath::Sin(Phase) + .18 * FMath::Sin(Phase * 2.018));
			const float Signal = Envelope * FMath::Lerp(Carrier, 1.6f * Filter, Air);
			PCM.Add(int16(FMath::Clamp(Signal, -.97f, .97f) * 23000.f));
		}

		// Keep the source inside the asset. No external audio import paths are required.
		UPackage* Outer = Catalog.Package(FString(TEXT("Sounds/")) + Name);
		if (!Outer)
		{
			return false;
		}
		TArray<uint8> WaveBytes;
		SerializeWaveFile(WaveBytes, reinterpret_cast<const uint8*>(PCM.GetData()), Count * sizeof(int16), 1, SampleRate);
		USoundWave* Wave = NewObject<USoundWave>(Outer, Name, RF_Public | RF_Standalone | RF_Transactional);
		Wave->RawData.UpdatePayload(FSharedBuffer::Clone(WaveBytes.GetData(), WaveBytes.Num()));
		Wave->SetImportedSampleRate(SampleRate);
		Wave->SetSampleRate(SampleRate);
		Wave->NumChannels = 1;
		Wave->Duration = float(Count) / SampleRate;
		Wave->TotalSamples = Count;
		Wave->InvalidateCompressedData();
		return Catalog.Publish(Wave);
	}

	/** Distinguish movement, signal, impact and goal without a soundtrack. */
	bool BuildSounds(FCatalog& Catalog)
	{
		return MakeSound(Catalog, TEXT("SW_Dash"), .235f, 265.f, 58.f, .82f)
			&& MakeSound(Catalog, TEXT("SW_Pulse"), .35f, 495.f, 105.f, .12f)
			&& MakeSound(Catalog, TEXT("SW_Light"), .52f, 325.f, 990.f, .025f)
			&& MakeSound(Catalog, TEXT("SW_Hit"), .21f, 170.f, 39.f, .46f)
			&& MakeSound(Catalog, TEXT("SW_Crossing"), .95f, 163.f, 687.f, .09f);
	}
}
