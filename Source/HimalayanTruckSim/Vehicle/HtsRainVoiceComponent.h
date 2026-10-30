// The voice of the recorded rain and storm (Vehicle/Core/HtsAudRain.h) on the audio render thread: a synth component whose OnGenerateAudio renders the core's RainVoice. The game thread
// only hands it a RainParams block every frame (a short lock and a copy); the bank of recordings is read once (Data/AudioWeather, through Unreal's file system: inside the .pak).
// One per player truck, 2D (the listener's own surroundings), on the world bus.
#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "HAL/CriticalSection.h"
#include <atomic>
#include <memory>
#include "Vehicle/Core/HtsAudRain.h"
#include "HtsRainVoiceComponent.generated.h"


UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsRainVoiceComponent : public USynthComponent
{
	GENERATED_BODY()

public:
	UHtsRainVoiceComponent(const FObjectInitializer& ObjectInitializer);
	virtual ~UHtsRainVoiceComponent() override;

	/** The recordings (the caller keeps them alive; set before Start). */
	void SetBank(std::shared_ptr<const HtsAud::RainBank> InBank);
	/** Game thread, every frame. */
	void PushParams(const HtsAud::RainParams& Params);
	float LastPeak() const { return Peak.load(std::memory_order_relaxed); }
	float RenderMsPerSecond() const { return RenderMsPerSec.load(std::memory_order_relaxed); }

	/** Data/AudioWeather, read once per process (game thread). Null with a warning when the exterior loops are missing: the vehicle synthesiser's own rain plays then. */
	static std::shared_ptr<const HtsAud::RainBank> LoadBankCached();

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	HtsAud::RainParams Pending;                    // under Lock
	std::shared_ptr<const HtsAud::RainBank> Bank;  // set before Init
	TUniquePtr<HtsAud::RainVoice> Voice;           // made in Init, then only the audio thread touches it
	std::atomic<float> Peak{ 0.f };
	std::atomic<float> RenderMsPerSec{ 0.f };
	float Rate = 48000.f;
};
