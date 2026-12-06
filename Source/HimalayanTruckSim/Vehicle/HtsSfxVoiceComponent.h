// The voice of the generated sound beds (Vehicle/Core/HtsAudSfx.h) on the audio render thread. The game thread hands it target gains every frame; one per player truck, 2D, world bus.
#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "HAL/CriticalSection.h"
#include <atomic>
#include <memory>
#include "Vehicle/Core/HtsAudSfx.h"
#include "HtsSfxVoiceComponent.generated.h"

UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsSfxVoiceComponent : public USynthComponent
{
	GENERATED_BODY()

public:
	UHtsSfxVoiceComponent(const FObjectInitializer& ObjectInitializer);
	virtual ~UHtsSfxVoiceComponent() override;

	void SetBank(std::shared_ptr<const HtsAud::SfxBank> InBank) { Bank = MoveTemp(InBank); }
	/** Game thread, every frame. */
	void PushGains(const HtsAud::SfxGains& Gains, float Master);
	float LastPeak() const { return Peak.load(std::memory_order_relaxed); }

	/** Data/AudioSfx, read once per process (game thread). Null with a warning when no file can be read. */
	static std::shared_ptr<const HtsAud::SfxBank> LoadBankCached();

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	HtsAud::SfxGains Pending{};   // under Lock
	float PendingMaster = 0.f;    // under Lock
	std::shared_ptr<const HtsAud::SfxBank> Bank;
	TUniquePtr<HtsAud::SfxVoice> Voice;
	std::atomic<float> Peak{ 0.f };
};
