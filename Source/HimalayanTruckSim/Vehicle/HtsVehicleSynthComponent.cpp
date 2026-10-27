#include "Vehicle/HtsVehicleSynthComponent.h"

#include "HAL/PlatformTime.h"
#include "Misc/ScopeLock.h"
#include "Vehicle/Core/HtsAudSynth.h"

UHtsVehicleSynthComponent::UHtsVehicleSynthComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	NumChannels = 2;
	PreferredBufferLength = 512;                  // about 11 ms at 48 kHz: the params of a 60 fps frame reach the next block
}

UHtsVehicleSynthComponent::~UHtsVehicleSynthComponent() = default;

void UHtsVehicleSynthComponent::Configure(const HtsAud::EngineProfile& Profile, bool bLight, std::shared_ptr<const HtsAud::GrainSet> Grains, std::shared_ptr<const HtsAud::UnityRecordings> Unity)
{
	// the event cues' sounds at the voice's rate (a light traffic voice has none)
	std::shared_ptr<const HtsAud::CueBank> Cues = bLight ? nullptr : HtsAud::MakeCueBank(Rate, Unity);
	FScopeLock L(&Lock);
	PendingProfile = Profile;
	bPendingLight = bLight;
	PendingGrains = MoveTemp(Grains);
	PendingUnity = MoveTemp(Unity);
	PendingCues = MoveTemp(Cues);
	++ProfileSerial;
}

void UHtsVehicleSynthComponent::PushParams(const HtsAud::SynthParams& Params)
{
	FScopeLock L(&Lock);
	Pending = Params;
}

bool UHtsVehicleSynthComponent::Init(int32& SampleRate)
{
	NumChannels = 2;
	Rate = SampleRate > 0 ? static_cast<float>(SampleRate) : 48000.f;
	FScopeLock L(&Lock);
	if (!bPendingLight && (!PendingCues || PendingCues->SampleRate != Rate)) PendingCues = HtsAud::MakeCueBank(Rate, PendingUnity);      // Configure ran before the rate was known
	Synth = MakeUnique<HtsAud::VehicleSynth>(PendingProfile, Rate, bPendingLight, PendingGrains, PendingUnity, PendingCues);
	BuiltSerial = ProfileSerial;
	return true;
}

int32 UHtsVehicleSynthComponent::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Synth.IsValid() || NumSamples <= 0)
	{
		if (NumSamples > 0) FMemory::Memzero(OutAudio, sizeof(float) * NumSamples);
		return NumSamples;
	}
	HtsAud::SynthParams Params;
	HtsAud::EngineProfile NewProfile;
	std::shared_ptr<const HtsAud::GrainSet> NewGrains;
	std::shared_ptr<const HtsAud::UnityRecordings> NewUnity;
	std::shared_ptr<const HtsAud::CueBank> NewCues;
	bool bRebuild = false, bLight = false;
	{
		FScopeLock L(&Lock);
		Params = Pending;
		if (ProfileSerial != BuiltSerial)
		{
			NewProfile = PendingProfile; bLight = bPendingLight; NewGrains = PendingGrains; NewUnity = PendingUnity; NewCues = PendingCues;
			BuiltSerial = ProfileSerial; bRebuild = true;
		}
	}
	// the bank came from Configure or Init at this rate (a full voice always has one): nothing is allocated here
	if (bRebuild) *Synth = HtsAud::VehicleSynth(NewProfile, Rate, bLight, MoveTemp(NewGrains), MoveTemp(NewUnity), MoveTemp(NewCues));
	const uint64 C0 = FPlatformTime::Cycles64();
	Synth->Render(OutAudio, NumSamples / 2, Params);
	const double Ms = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - C0);
	const double PerSecond = Ms * Rate / FMath::Max(1, NumSamples / 2);
	const float Prev = RenderMsPerSec.load(std::memory_order_relaxed);
	RenderMsPerSec.store(Prev + (static_cast<float>(PerSecond) - Prev) * 0.05f, std::memory_order_relaxed);
	Peak.store(Synth->LastPeak(), std::memory_order_relaxed);
	return NumSamples;
}
