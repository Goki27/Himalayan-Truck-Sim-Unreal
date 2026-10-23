// HtsVehicleAudio: the sound of the truck, driven by the state of the vehicle sim every frame (no Blueprint logic).
// Engine: four looped recordings (idle / mid / run / load) cross-faded by the engine rpm and the pedal, each with its own pitch curve; the engine voices fade in after the start sound and
// out with the stall sound when the ignition is switched off. One-shots: the horns (H cycles through three), the gear change clunk with its air hiss on every shift, the grinding of a missed
// manual shift (Fault), the puff of the brake release and the parking brake hiss; loops: the reverse beeper while in reverse, the brake squeal under firm braking at low speed.
// The cockpit camera darkens and softens everything (a low-pass filter), the chase camera is open air.
// Sounds are plain 2D voices (the truck is always the listener): UAudioComponent per voice, volume and pitch set from the sim output.
// Files: the CC0 Freesound set of the Unity project (assets/audio/unity_set) and the producer's drop (audio/, imported to Content/HimalayanTruckSim/Audio/ProducerDrop). LICENSE notes in Docs/THIRD_PARTY.md.
// Still missing: tyre roll loops by surface (asphalt, gravel, wet), wind, exhaust brake, indicator tick, interior engine.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sound/SoundBase.h"
#include "HtsVehicleAudio.generated.h"

class UAudioComponent;
class UHtsVehicleSpec;
struct FHtsVehicleOutput;

UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsVehicleAudio : public UActorComponent
{
	GENERATED_BODY()

public:
	UHtsVehicleAudio();

	/** Loads the sounds and starts the engine voices; the spec gives the idle and redline rpm. Called by the pawn when its sim starts. */
	void Setup(const UHtsVehicleSpec& Spec);

	/** Every frame: sim output, the throttle pedal, the parking brake, the ignition (fuel on: the engine runs), the starter (cranking), the automatic box, the frame time and the camera. */
	void Update(const FHtsVehicleOutput& Output, float Throttle, bool bParkingBrake, bool bIgnition, bool bStarter, bool bAutoBox, float Dt, bool bCockpit);

	/** The next horn (the Unity truck horn, then the two of the producer's drop). */
	void Horn();

	/** A missed manual shift: the grinding of the gearbox. */
	void Fault();

	/** The game is paused: every voice is held. */
	void SetPaused(bool bPaused);

	/** Everything at once; 0 = silent. */
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "2"))
	float MasterVolume = 1.f;

	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineIdle;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineMid;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineRun;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineLoad;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineStart;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> StarterLoop;      // the Unity starter motor loop: plays while the engine cranks
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineStall;
	UPROPERTY(EditAnywhere, Category = "Audio|Gearbox") TSoftObjectPtr<USoundBase> ShiftClick;      // a short mechanical click (qubodup 157451, CC-BY): quiet, new pitch and volume every shift
	UPROPERTY(EditAnywhere, Category = "Audio|Gearbox") TSoftObjectPtr<USoundBase> ShiftGrind;
	UPROPERTY(EditAnywhere, Category = "Audio|Cab") TSoftObjectPtr<USoundBase> HornSound;
	UPROPERTY(EditAnywhere, Category = "Audio|Cab") TSoftObjectPtr<USoundBase> HornSoundB;
	UPROPERTY(EditAnywhere, Category = "Audio|Cab") TSoftObjectPtr<USoundBase> HornSoundC;
	UPROPERTY(EditAnywhere, Category = "Audio|Cab") TSoftObjectPtr<USoundBase> ReverseBeeper;
	UPROPERTY(EditAnywhere, Category = "Audio|Air") TSoftObjectPtr<USoundBase> AirPuff;
	UPROPERTY(EditAnywhere, Category = "Audio|Air") TSoftObjectPtr<USoundBase> AirRelease;
	UPROPERTY(EditAnywhere, Category = "Audio|Brakes") TSoftObjectPtr<USoundBase> BrakeSqueal;

	/** What the last Update computed (for the HUD and the log): the four engine layer volumes and the engine pitch. */
	float LayerVolume[4] = { 0.f, 0.f, 0.f, 0.f };
	float LayerPitch[4] = { 1.f, 1.f, 1.f, 1.f };
	float SquealVolume = 0.f;
	bool IsReady() const { return bReady; }

private:
	UAudioComponent* MakeVoice(const TSoftObjectPtr<USoundBase>& Sound, const TCHAR* Name, bool bLoop);
	void PlayOnce(UAudioComponent* Voice, float Volume, float Pitch = 1.f);

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Layer[4];
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> HornVoice[3];
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> PuffVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> ReleaseVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> BeeperVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> StartVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> StarterVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> StallVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> ClickVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> GrindVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> SquealVoice;

	bool bReady = false;
	float IdleRpm = 600.f, RedlineRpm = 2200.f;
	float RpmS = 0.f, LoadS = 0.f, PrevBrake = 0.f, RunFade = 0.f, SinceStart = 99.f;
	int32 PrevGear = 0;
	int32 HornNext = 0;
	bool bPrevParking = true, bPrevIgnition = true, bPrevStarter = false;
	bool bFirstUpdate = true;
	float BlipT = 0.f, BlipLen = 0.3f, BlipDir = 0.f, BlipAmp = 0.07f;                     // the rev blip of a shift: the engine note dips on an upshift and blips on a downshift (the main cue of a gear change)
};
