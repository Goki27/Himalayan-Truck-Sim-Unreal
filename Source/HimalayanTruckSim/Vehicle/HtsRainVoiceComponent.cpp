#include "Vehicle/HtsRainVoiceComponent.h"

#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

UHtsRainVoiceComponent::UHtsRainVoiceComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	NumChannels = 2;
	PreferredBufferLength = 512;
	bAllowSpatialization = false;
}

UHtsRainVoiceComponent::~UHtsRainVoiceComponent() = default;

void UHtsRainVoiceComponent::SetBank(std::shared_ptr<const HtsAud::RainBank> InBank)
{
	Bank = MoveTemp(InBank);
}

void UHtsRainVoiceComponent::PushParams(const HtsAud::RainParams& Params)
{
	FScopeLock L(&Lock);
	Pending = Params;
}

bool UHtsRainVoiceComponent::Init(int32& SampleRate)
{
	NumChannels = 2;
	Rate = SampleRate > 0 ? static_cast<float>(SampleRate) : 48000.f;
	Voice = MakeUnique<HtsAud::RainVoice>(Bank, Rate, 0x5EEDu);
	return true;
}

int32 UHtsRainVoiceComponent::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Voice.IsValid() || NumSamples <= 0)
	{
		if (NumSamples > 0) FMemory::Memzero(OutAudio, sizeof(float) * NumSamples);
		return NumSamples;
	}
	HtsAud::RainParams Params;
	{
		FScopeLock L(&Lock);
		Params = Pending;
	}
	const uint64 C0 = FPlatformTime::Cycles64();
	Voice->Render(OutAudio, NumSamples / 2, Params);
	const double Ms = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - C0);
	const float PerSecond = static_cast<float>(Ms * Rate / FMath::Max(1, NumSamples / 2));
	const float Prev = RenderMsPerSec.load(std::memory_order_relaxed);
	RenderMsPerSec.store(Prev + (PerSecond - Prev) * 0.05f, std::memory_order_relaxed);
	Peak.store(Voice->LastPeak(), std::memory_order_relaxed);
	return NumSamples;
}

std::shared_ptr<const HtsAud::RainBank> UHtsRainVoiceComponent::LoadBankCached()
{
	static bool bTried = false;
	static std::shared_ptr<const HtsAud::RainBank> Cache;
	if (bTried) return Cache;
	bTried = true;
	// the producer's Pixabay recordings, prepared (assets/audio_rain/prepared, Docs/Research/RAIN_AUDIO_REFERENCE.md): read through Unreal's file system, so a package keeps them in the .pak
	const FString Dir = FPaths::ProjectDir() / TEXT("Data/AudioWeather");
	HtsAud::RainFileReader Read = [&Dir](const std::string& File, std::vector<uint8_t>& Bytes)
	{
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *(Dir / UTF8_TO_TCHAR(File.c_str())), FILEREAD_Silent)) return false;
		Bytes.assign(Data.GetData(), Data.GetData() + Data.Num());
		return true;
	};
	std::shared_ptr<HtsAud::RainBank> Bank;
	std::string Why;
	const double T0 = FPlatformTime::Seconds();
	const bool bOk = HtsAud::LoadRainBank(Read, Bank, Why);
	size_t Bytes = 0;
	if (Bank) for (const HtsAud::RainClipData& C : Bank->Clip) Bytes += C.Pcm.size() * sizeof(int16_t);
	if (bOk)
	{
		UE_LOG(LogTemp, Log, TEXT("HtsRainVoice: the recorded rain read from %s in %.0f ms, %.1f MB (silent: %s)"), *Dir, (FPlatformTime::Seconds() - T0) * 1000.0, Bytes / 1048576.0,
			Why.empty() ? TEXT("none") : UTF8_TO_TCHAR(Why.c_str()));
		Cache = Bank;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("HtsRainVoice: the recorded rain cannot play (%s): the vehicle synthesiser's rain and thunder play instead"), UTF8_TO_TCHAR(Why.c_str()));
	}
	return Cache;
}
