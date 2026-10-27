// The world's machine sounds in the game (the sound itself: Vehicle/Core/HtsAudWorldCue.h, plain C++ and tested). One call for gameplay code (the toll plaza first):
//   HtsWorldCue(this, EHtsWorldCue::BarrierMotorUp, BarrierLocation, BoothIndex);
// Each SourceId gets one 3D synth voice at its latest Location (heard to about 40 m), made on first use and freed when it has been silent for 2 s. Motor Up / Down run until Stop for the
// same SourceId (or 8 s); BoothAmbienceOn / Off toggle that source's hum; Receipt and Denied are one-shots. The world slider sets the volume. Game thread; game and PIE worlds only.
#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "HAL/CriticalSection.h"
#include "Subsystems/WorldSubsystem.h"
#include "Vehicle/Core/HtsAudWorldCue.h"
#include <atomic>
#include "HtsWorldCues.generated.h"

enum class EHtsWorldCue : uint8 { BarrierMotorUp, BarrierMotorDown, BarrierMotorStop, ReceiptBeep, DeniedBuzz, BoothAmbienceOn, BoothAmbienceOff };

/** Plays Cue for SourceId at Location. A null or editor-world context does nothing. */
HIMALAYANTRUCKSIM_API void HtsWorldCue(const UObject* WorldContext, EHtsWorldCue Cue, const FVector& Location, int32 SourceId);

/** One source's voice: renders HtsAud::WorldCueSynth (mono) on the audio thread; triggers come from the game thread under a short lock. */
UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsWorldCueComponent : public USynthComponent
{
	GENERATED_BODY()

public:
	UHtsWorldCueComponent(const FObjectInitializer& ObjectInitializer);
	virtual ~UHtsWorldCueComponent() override;

	void QueueTrigger(HtsAud::WorldSound S);
	/** Something sounds or waits to (as of the last audio block). */
	bool IsSounding() const { return bSounding.load(std::memory_order_relaxed); }

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	TArray<HtsAud::WorldSound> Queued;            // under Lock
	TArray<HtsAud::WorldSound> Taken;             // audio thread
	TUniquePtr<HtsAud::WorldCueSynth> Synth;
	std::atomic<bool> bSounding{ false };
};

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsWorldCueSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void Play(EHtsWorldCue Cue, const FVector& Location, int32 SourceId);
	int32 NumVoices() const { return Voices.Num(); }

private:
	struct FVoice
	{
		TObjectPtr<UHtsWorldCueComponent> Comp;
		double LastUse = 0.0;
	};

	UPROPERTY(Transient)
	TObjectPtr<AActor> Host;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHtsWorldCueComponent>> Keep;   // keeps the voices alive for the garbage collector
	TMap<int32, FVoice> Voices;
	bool bWarnedFull = false;
};
