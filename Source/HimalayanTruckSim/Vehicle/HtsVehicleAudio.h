// HtsVehicleAudio: the sound of the truck, driven by the state of the vehicle sim every frame (no Blueprint logic).
// Engine: four looped recordings (idle / mid / run / load) cross-faded by the engine rpm and the pedal, each with its own pitch curve; one-shots for the horn, the brake release
// puff and the parking brake release; the reverse beeper while the truck is in reverse. The cockpit camera darkens and softens everything (a low-pass filter), the chase camera is open air.
// Sounds are plain 2D voices (the truck is always the listener): UAudioComponent per voice, volume and pitch set from the sim output.
// The sound files are the CC0 Freesound set of the Unity project (assets/audio/unity_set, imported by the editor to Content/HimalayanTruckSim/Audio, LICENSE.txt next to them).
// Missing on purpose until the producer provides files: tyre roll loops by surface (asphalt, gravel, wet), wind, brake squeal, exhaust brake, indicator tick, interior engine.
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

	/** Every frame: sim output, the throttle pedal, the parking brake, the frame time and the camera. */
	void Update(const FHtsVehicleOutput& Output, float Throttle, bool bParkingBrake, float Dt, bool bCockpit);

	void Horn();

	/** Everything at once; 0 = silent. */
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "2"))
	float MasterVolume = 1.f;

	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineIdle;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineMid;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineRun;
	UPROPERTY(EditAnywhere, Category = "Audio|Engine") TSoftObjectPtr<USoundBase> EngineLoad;
	UPROPERTY(EditAnywhere, Category = "Audio|Cab") TSoftObjectPtr<USoundBase> HornSound;
	UPROPERTY(EditAnywhere, Category = "Audio|Air") TSoftObjectPtr<USoundBase> AirPuff;
	UPROPERTY(EditAnywhere, Category = "Audio|Air") TSoftObjectPtr<USoundBase> AirRelease;
	UPROPERTY(EditAnywhere, Category = "Audio|Cab") TSoftObjectPtr<USoundBase> ReverseBeeper;

	/** What the last Update computed (for the HUD and the log): the four engine layer volumes and the engine pitch. */
	float LayerVolume[4] = { 0.f, 0.f, 0.f, 0.f };
	float LayerPitch[4] = { 1.f, 1.f, 1.f, 1.f };
	bool IsReady() const { return bReady; }

private:
	UAudioComponent* MakeVoice(const TSoftObjectPtr<USoundBase>& Sound, const TCHAR* Name, bool bLoop);

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Layer[4];
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> HornVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> PuffVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> ReleaseVoice;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> BeeperVoice;

	bool bReady = false;
	float IdleRpm = 600.f, RedlineRpm = 2200.f;
	float RpmS = 0.f, LoadS = 0.f, PrevBrake = 0.f;
	bool bPrevParking = true;
	bool bFirstUpdate = true;
};
