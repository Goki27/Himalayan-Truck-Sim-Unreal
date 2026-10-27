// The voice that plays the vehicle synthesiser (Vehicle/Core/HtsAudSynth.h) on the audio render thread: a synth component whose OnGenerateAudio renders the core's samples. The game thread
// only hands it a SynthParams block every frame (a short lock and a copy); the synthesiser itself never touches Unreal. One per player truck (full) and one per shared traffic voice (light).
#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "HAL/CriticalSection.h"
#include <atomic>
#include "Vehicle/Core/HtsAudSynth.h"
#include "HtsVehicleSynthComponent.generated.h"


UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsVehicleSynthComponent : public USynthComponent
{
	GENERATED_BODY()

public:
	UHtsVehicleSynthComponent(const FObjectInitializer& ObjectInitializer);
	virtual ~UHtsVehicleSynthComponent() override;

	/** The engine it sounds like, whether it is a light traffic voice, and the recorded firings of its engine body (null: all synthesised), the Unity mix's recordings (null: none). Takes effect at once, also while playing
	 *  (the audio thread rebuilds its synthesiser, no allocation; the caller keeps the grain set alive, so the audio thread never frees it). */
	void Configure(const HtsAud::EngineProfile& Profile, bool bLight, std::shared_ptr<const HtsAud::GrainSet> Grains = nullptr, std::shared_ptr<const HtsAud::UnityRecordings> Unity = nullptr);

	/** Game thread, every frame: the targets of the next audio blocks. */
	void PushParams(const HtsAud::SynthParams& Params);

	/** CPU time of the synthesiser per second of audio (ms, moving average): the audio thread's cost of this voice. */
	float RenderMsPerSecond() const { return RenderMsPerSec.load(std::memory_order_relaxed); }
	float LastPeak() const { return Peak.load(std::memory_order_relaxed); }
	/** The engine bed the event cues are set against, dB (K-weighted mean square; the CUE log). */
	float CueBedDb() const { return BedDb.load(std::memory_order_relaxed); }

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	HtsAud::SynthParams Pending;                   // under Lock
	HtsAud::EngineProfile PendingProfile;          // under Lock
	bool bPendingLight = false;                    // under Lock
	std::shared_ptr<const HtsAud::GrainSet> PendingGrains;   // under Lock
	std::shared_ptr<const HtsAud::UnityRecordings> PendingUnity;   // under Lock
	std::shared_ptr<const HtsAud::CueBank> PendingCues;           // under Lock: built on the game thread, so the audio thread's rebuild allocates nothing
	uint32 ProfileSerial = 0;                      // under Lock: a new profile to rebuild with
	uint32 BuiltSerial = 0;                        // audio thread
	TUniquePtr<HtsAud::VehicleSynth> Synth;        // made in Init (game thread, before any render), then only the audio thread touches it
	float Rate = 48000.f;
	std::atomic<float> RenderMsPerSec{ 0.f };
	std::atomic<float> Peak{ 0.f };
	std::atomic<float> BedDb{ -200.f };
};
