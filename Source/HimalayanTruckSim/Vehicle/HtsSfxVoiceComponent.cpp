#include "Vehicle/HtsSfxVoiceComponent.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

UHtsSfxVoiceComponent::UHtsSfxVoiceComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	NumChannels = 2;
	PreferredBufferLength = 512;
	bAllowSpatialization = false;
}

UHtsSfxVoiceComponent::~UHtsSfxVoiceComponent() = default;

void UHtsSfxVoiceComponent::PushGains(const HtsAud::SfxGains& Gains, float Master)
{
	FScopeLock L(&Lock);
	Pending = Gains;
	PendingMaster = Master;
}

bool UHtsSfxVoiceComponent::Init(int32& SampleRate)
{
	NumChannels = 2;
	Voice = MakeUnique<HtsAud::SfxVoice>(Bank, SampleRate > 0 ? static_cast<float>(SampleRate) : 48000.f);
	return true;
}

int32 UHtsSfxVoiceComponent::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Voice.IsValid() || NumSamples <= 0)
	{
		if (NumSamples > 0) FMemory::Memzero(OutAudio, sizeof(float) * NumSamples);
		return NumSamples;
	}
	HtsAud::SfxGains G;
	float M;
	{
		FScopeLock L(&Lock);
		G = Pending;
		M = PendingMaster;
	}
	Voice->Render(OutAudio, NumSamples / 2, G, M);
	Peak.store(Voice->LastPeak(), std::memory_order_relaxed);
	return NumSamples;
}

std::shared_ptr<const HtsAud::SfxBank> UHtsSfxVoiceComponent::LoadBankCached()
{
	static bool bTried = false;
	static std::shared_ptr<const HtsAud::SfxBank> Cache;
	if (bTried) return Cache;
	bTried = true;
	const FString Dir = FPaths::ProjectDir() / TEXT("Data/AudioSfx");
	HtsAud::SfxFileReader Read = [&Dir](const std::string& File, std::vector<uint8_t>& Bytes)
	{
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *(Dir / UTF8_TO_TCHAR(File.c_str())), FILEREAD_Silent)) return false;
		Bytes.assign(Data.GetData(), Data.GetData() + Data.Num());
		return true;
	};
	std::shared_ptr<HtsAud::SfxBank> B;
	std::string Why;
	const bool bOk = HtsAud::LoadSfxBank(Read, B, Why);
	if (bOk) { UE_LOG(LogTemp, Log, TEXT("HtsSfxVoice: generated sound beds read from %s (missing: %s)"), *Dir, Why.empty() ? TEXT("none") : UTF8_TO_TCHAR(Why.c_str())); Cache = B; }
	else UE_LOG(LogTemp, Warning, TEXT("HtsSfxVoice: no generated sounds (%s)"), UTF8_TO_TCHAR(Why.c_str()));
	return Cache;
}
