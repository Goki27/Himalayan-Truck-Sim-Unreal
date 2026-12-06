// The front end's sound in the game (Vehicle/Core/HtsAudMenu.h does the sound itself, plain C++ and tested): one non-spatial synth voice per game world that plays the menu music and the
// valley ambience while a front-end screen is up (main menu, settings, profiles, map, hub, job board, prep, garage, credits) and the UI sounds on every screen, the pause menu included.
// The volumes are the settings' sliders (UHtsUiSubsystem): music, ui, world (the ambience) and master when the engine does not already apply it. On by default, no tool needed.
// Docs/DRIVING.md "Menu audio".
#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "HAL/CriticalSection.h"
#include "Subsystems/WorldSubsystem.h"
#include "UI/Core/HtsUiCue.h"
#include "UI/Core/HtsUiFlow.h"
#include "UI/Core/HtsUiSamples.h"
#include "Vehicle/Core/HtsAudMenu.h"
#include "HtsMenuAudio.generated.h"

class UHtsUiSubsystem;

/** The settings screen's bus volumes for the world's game instance (all 1 without a UI subsystem): HtsAud::BusGain of each slider, master included unless the engine applies it. */
HIMALAYANTRUCKSIM_API void HtsReadBusVolumes(const UWorld* World, float& Engine, float& WorldBus, float* Music = nullptr, float* Ui = nullptr);

/** The recorded front-end sounds (Data/AudioUi), decoded off the game thread and handed to the voice in one piece. */
struct FHtsMenuSampleSet
{
	HtsUi::Samples::Pcm Sfx[4];
	HtsUi::Samples::Pcm Music[HtsUi::Samples::MusicCount];
};

/** The voice: renders HtsAud::MenuSynth on the audio thread. The game thread hands it the mix targets and the UI sounds to start (a short lock). */
UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsMenuSynthComponent : public USynthComponent
{
	GENERATED_BODY()

public:
	UHtsMenuSynthComponent(const FObjectInitializer& ObjectInitializer);
	virtual ~UHtsMenuSynthComponent() override;

	void PushMix(const HtsAud::MenuMixIn& Mix);
	void QueueSound(HtsAud::UiSound Sound);
	/** A recorded UI sound; it is only played when the set has arrived (HasSamples), else the caller uses the synthesised one. */
	void QueueSample(HtsUi::Samples::Slot Slot);
	void GiveSamples(TSharedPtr<FHtsMenuSampleSet, ESPMode::ThreadSafe> Set);
	bool HasSample(HtsUi::Samples::Slot Slot) const;

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	FCriticalSection Lock;
	HtsAud::MenuMixIn Pending;                     // under Lock
	TArray<HtsAud::UiSound> Queued;                // under Lock
	TArray<HtsAud::UiSound> Taken;                 // audio thread
	TArray<HtsUi::Samples::Slot> QueuedSlots;       // under Lock
	TArray<HtsUi::Samples::Slot> TakenSlots;        // audio thread
	TSharedPtr<FHtsMenuSampleSet, ESPMode::ThreadSafe> PendingSet;   // under Lock
	HtsUi::Samples::Player Samples;                 // audio thread
	TAtomic<uint32> SlotMask{ 0 };                  // which recorded UI sounds are loaded, readable from the game thread
	TUniquePtr<HtsAud::MenuSynth> Synth;           // made in Init, then only the audio thread touches it
};

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsMenuAudioSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Starts a UI sound now (any screen). */
	void PlayUiSound(HtsAud::UiSound Sound);

private:
	UPROPERTY(Transient)
	TObjectPtr<AActor> Host;
	UPROPERTY(Transient)
	TObjectPtr<UHtsMenuSynthComponent> Voice;
	void OnCue(HtsUi::Cue C, HtsUi::Screen S);

	TWeakObjectPtr<UHtsUiSubsystem> CueSource;
	FDelegateHandle CueHandle;
	bool bLoggedStart = false;
};
