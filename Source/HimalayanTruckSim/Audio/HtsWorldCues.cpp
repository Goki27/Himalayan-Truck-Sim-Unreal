#include "Audio/HtsWorldCues.h"

#include "Audio/HtsMenuAudio.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeLock.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsWorldCues, Log, All);

namespace
{
	constexpr int32 MaxWorldVoices = 32;
	constexpr double FreeAfterSeconds = 2.0;

	HtsAud::WorldSound WorldSoundOf(EHtsWorldCue C)
	{
		switch (C)
		{
		case EHtsWorldCue::BarrierMotorUp: return HtsAud::WorldSound::MotorUp;
		case EHtsWorldCue::BarrierMotorDown: return HtsAud::WorldSound::MotorDown;
		case EHtsWorldCue::BarrierMotorStop: return HtsAud::WorldSound::MotorStop;
		case EHtsWorldCue::ReceiptBeep: return HtsAud::WorldSound::Receipt;
		case EHtsWorldCue::DeniedBuzz: return HtsAud::WorldSound::Denied;
		case EHtsWorldCue::BoothAmbienceOn: return HtsAud::WorldSound::BoothOn;
		case EHtsWorldCue::BoothAmbienceOff: return HtsAud::WorldSound::BoothOff;
		default: return HtsAud::WorldSound::Count;
		}
	}
}

void HtsWorldCue(const UObject* WorldContext, EHtsWorldCue Cue, const FVector& Location, int32 SourceId)
{
	UWorld* W = WorldContext && GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (UHtsWorldCueSubsystem* S = W ? W->GetSubsystem<UHtsWorldCueSubsystem>() : nullptr) S->Play(Cue, Location, SourceId);
}

// ------------------------------------------------------------------------------------------------ the voice

UHtsWorldCueComponent::UHtsWorldCueComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	NumChannels = 1;
	PreferredBufferLength = 512;
	bAllowSpatialization = true;
	bOverrideAttenuation = true;
	AttenuationOverrides.bAttenuate = true;
	AttenuationOverrides.bSpatialize = true;
	AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
	AttenuationOverrides.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);   // full level within 3 m of the machine
	AttenuationOverrides.FalloffDistance = 3700.f;                              // gone at about 40 m
}

UHtsWorldCueComponent::~UHtsWorldCueComponent() = default;

void UHtsWorldCueComponent::QueueTrigger(HtsAud::WorldSound S)
{
	FScopeLock L(&Lock);
	if (Queued.Num() < 16) Queued.Add(S);
	bSounding.store(true, std::memory_order_relaxed);
}

bool UHtsWorldCueComponent::Init(int32& SampleRate)
{
	NumChannels = 1;
	Synth = MakeUnique<HtsAud::WorldCueSynth>(SampleRate > 0 ? static_cast<float>(SampleRate) : 48000.f, 1u);
	Taken.Reserve(16);
	return true;
}

int32 UHtsWorldCueComponent::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Synth.IsValid() || NumSamples <= 0)
	{
		if (NumSamples > 0) FMemory::Memzero(OutAudio, sizeof(float) * NumSamples);
		return FMath::Max(0, NumSamples);
	}
	{
		FScopeLock L(&Lock);
		Taken.Reset();
		Taken.Append(Queued);
		Queued.Reset();
	}
	for (HtsAud::WorldSound S : Taken) Synth->Trigger(S);
	Synth->Render(OutAudio, NumSamples);
	bSounding.store(Synth->Active(), std::memory_order_relaxed);
	return NumSamples;
}

// ------------------------------------------------------------------------------------------------ the subsystem

bool UHtsWorldCueSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UHtsWorldCueSubsystem::Deinitialize()
{
	for (auto& Pair : Voices) if (Pair.Value.Comp) Pair.Value.Comp->Stop();
	Voices.Reset();
	Keep.Reset();
	Host = nullptr;
	Super::Deinitialize();
}

TStatId UHtsWorldCueSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsWorldCueSubsystem, STATGROUP_Tickables);
}

void UHtsWorldCueSubsystem::Play(EHtsWorldCue Cue, const FVector& Location, int32 SourceId)
{
	const HtsAud::WorldSound S = WorldSoundOf(Cue);
	UWorld* W = GetWorld();
	if (S == HtsAud::WorldSound::Count || !W || !W->HasBegunPlay() || Location.ContainsNaN()) return;
	FVoice* V = Voices.Find(SourceId);
	if (!V)
	{
		// an off or a stop for a source that has no voice has nothing to stop
		if (S == HtsAud::WorldSound::MotorStop || S == HtsAud::WorldSound::BoothOff) return;
		if (Voices.Num() >= MaxWorldVoices)
		{
			if (!bWarnedFull) UE_LOG(LogHtsWorldCues, Warning, TEXT("World cues: %d voices in use, source %d not heard"), MaxWorldVoices, SourceId);
			bWarnedFull = true;
			return;
		}
		if (!Host)
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Host = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
			if (!Host) return;
		}
		UHtsWorldCueComponent* C = NewObject<UHtsWorldCueComponent>(Host);
		C->RegisterComponent();
		C->SetWorldLocation(Location);
		float Engine = 1.f, WorldBus = 1.f;
		HtsReadBusVolumes(W, Engine, WorldBus);
		C->SetVolumeMultiplier(WorldBus);
		C->Start();
		Keep.Add(C);
		V = &Voices.Add(SourceId, FVoice{ C, 0.0 });
	}
	V->Comp->SetWorldLocation(Location);
	V->Comp->QueueTrigger(S);
	V->LastUse = W->GetRealTimeSeconds();
}

void UHtsWorldCueSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* W = GetWorld();
	if (!W || Voices.Num() == 0) return;
	float Engine = 1.f, WorldBus = 1.f;
	HtsReadBusVolumes(W, Engine, WorldBus);
	const double Now = W->GetRealTimeSeconds();
	for (auto It = Voices.CreateIterator(); It; ++It)
	{
		UHtsWorldCueComponent* C = It.Value().Comp;
		if (!C) { It.RemoveCurrent(); continue; }
		C->SetVolumeMultiplier(WorldBus);
		if (!C->IsSounding() && Now - It.Value().LastUse > FreeAfterSeconds)
		{
			C->Stop();
			C->DestroyComponent();
			Keep.Remove(C);
			It.RemoveCurrent();
			bWarnedFull = false;
		}
	}
}
