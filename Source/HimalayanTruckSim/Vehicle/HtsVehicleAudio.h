// HtsVehicleAudio: the sound of the truck (v3, 2026-10-26: our own engine sound, Docs/DRIVING.md "Vehicle audio v3"; since 2026-10-27 the engine body of a profile with a grain set is
// the recorded firings of a real diesel, Vehicle/Core/HtsAudGrain.h, and the four pitched loops are then muted). Every frame the pawn hands it the sim output; the tested plain-C++ logic
// (Vehicle/Core/HtsAudLogic.h) turns it into the numbers of every layer, the synthesiser (Vehicle/Core/HtsAudSynth.h) plays the engine, the tyres, wind, rain, body and air on the audio thread
// (UHtsVehicleSynthComponent), and the recordings we own play on top as sample voices: the engine loops as texture near the rpm they were recorded at, the starter, the stall, the shift click,
// the grinding of a missed shift, the brake puff, the parking valve, the brake squeal, three horns, the reverse beeper.
// The listener follows the camera view (keys 1-7): view 1 is inside the cab (the cab's low-pass and drone), the others outside at their distance. The weather is read from the world state
// subsystem (rain, wet road, wind, thunder) unless the sky-weather code pushes its own numbers (SetWeather). The traffic's engines share TrafficVoices cheap voices (HtsAudTraffic.h).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sound/SoundBase.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudRain.h"
#include "Vehicle/Core/HtsAudTraffic.h"
#include "HtsVehicleAudio.generated.h"

class UAudioComponent;
class UHtsVehicleSpec;
class UHtsVehicleSynthComponent;
class UHtsRainVoiceComponent;
class UHtsSfxVoiceComponent;
struct FHtsVehicleOutput;

namespace HtsEnv { struct Sample; struct Event; }

UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsVehicleAudio : public UActorComponent
{
	GENERATED_BODY()

public:
	UHtsVehicleAudio();
	virtual ~UHtsVehicleAudio() override;

	/** Loads the sounds and starts the voices. The engine's character is the owner pawn's vehicle profile in Data/Audio/engine_sounds.json (cylinders, firing order, banks, turbo ...);
	 *  the spec gives idle, governor, gears and mass, and a spec without a turbo never whistles. Called by the pawn when its sim starts. */
	void Setup(const UHtsVehicleSpec& Spec);

	/** Every frame: sim output, the throttle pedal, the parking brake, the ignition (fuel on: the engine runs), the starter (cranking), the automatic box, the frame time and the camera. */
	void Update(const FHtsVehicleOutput& Output, float Throttle, bool bParkingBrake, bool bIgnition, bool bStarter, bool bAutoBox, float Dt, bool bCockpit);

	/** The horn: the Unity mix's air horn; without the Unity mix the next horn (the Unity truck horn, then the two of the producer's drop). */
	void Horn();

	/** The truck's sound: 0 the Unity project's mix (the default: the producer's bar, Vehicle/Core/HtsAudUnity.h), 1 the recorded firings, 2 the synthesiser with the pitched loops.
	 *  A style whose recordings are missing falls to the next. hts.audio.style switches it while driving. */
	void SetEngineStyle(int32 Style);
	int32 GetEngineStyle() const { return EngineStyle; }

	/** A missed manual shift: the grinding of the gearbox. */
	void Fault();

	/** The game is paused: every voice is held. */
	void SetPaused(bool bPaused);

	// ---------------------------------------------------------------- hooks for the other systems
	/** The weather at the truck (the sky-weather session): rain mm/h, road wetness 0..1, puddles 0..1, snow cover 0..1, wind m/s, under a roof / in a tunnel. Pushed numbers win over the
	 *  world state subsystem for 2 s. */
	void SetWeather(float RainMmH, float Wetness, float Puddle, float SnowCover, float WindMs, bool bCovered);
	void SetWeatherSample(const HtsEnv::Sample& S, bool bCovered);
	/** A lightning flash DistanceM away: the thunder follows after distance / 343 s. */
	void Thunder(float DistanceM);
	/** What a wheel stands on (HtsVeh::Surface as int); -1 = let the audio probe the ground itself (the default until the physics reports surfaces). */
	void SetWheelSurface(int32 Wheel, int32 Surface);
	/** The retarder lever 0..1 (when the truck has one). */
	void SetRetarder(float Level) { RetarderLevel = Level; }
	/** The transfer box is in low range (its gear pair whines; the truck-physics side reports it once the sim output carries the range). */
	void SetLowRange(bool bLow) { bLowRange = bLow; }

	// ---------------------------------------------------------------- volumes (the settings screen)
	/** Everything at once; 0 = silent. */
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "2"))
	float MasterVolume = 1.f;
	/** The settings' engine and world sliders (master included when the engine does not apply it), read every update: the player truck follows engine, the traffic world. */
	float BusEngine = 1.f, BusWorld = 1.f;
	/** The turbo whistle (players asked ETS2 for this slider). */
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "1"))
	float TurboVolume = 1.f;
	/** The synthesised engine against the recorded loops. */
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "1"))
	float SynthMix = 1.f;
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "1"))
	float RecordedMix = 0.35f;
	/** Shared engine voices of the traffic around the player (0 = none). */
	UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = "0", ClampMax = "16"))
	int32 TrafficVoices = 6;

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

	/** What the last Update computed (for the HUD and the log): the four engine loop volumes and pitches, the brake squeal. */
	float LayerVolume[4] = { 0.f, 0.f, 0.f, 0.f };
	float LayerPitch[4] = { 1.f, 1.f, 1.f, 1.f };
	float SquealVolume = 0.f;
	bool IsReady() const { return bReady; }
	/** The last frame's numbers (debug panel, log). */
	const HtsAud::AudioOut* LastOut() const;
	/** Game-thread cost of the last Update (ms) and the synthesiser's audio-thread cost per second of audio (ms). */
	float UpdateMs() const { return LastUpdateMs; }
	float SynthMsPerSecond() const;

#if !UE_BUILD_SHIPPING
	/** Debug: hold the engine sound at Rpm and Load (hts.audio.hold); Rpm <= 0 lets go. */
	void DebugHold(float Rpm, float Load);
	/** One line of the sound's numbers and costs to the log (hts.audio.stats, and every 10 s when "audio_stats": true is in Data/Generated/ue_drive_args.json or hts.audio.statslog 1). */
	void LogStats() const;
	bool bStatsLog = false;
#endif

private:
	UAudioComponent* MakeVoice(const TSoftObjectPtr<USoundBase>& Sound, const TCHAR* Name, bool bLoop);
	void PlayOnce(UAudioComponent* Voice, float Volume, float Pitch = 1.f);
	void ApplyFilter(UAudioComponent* Voice, float Hz);
	void PullWeather(float Dt);
	void ProbeSurface(float Dt);
	void UpdateTraffic(float Dt);
	void OnEnvEvent(const HtsEnv::Event& E);
	void UpdateRain(const HtsAud::AudioOut& A, float Dt);
	void UpdateSfx(const HtsAud::AudioOut& A);
	void ProbeRainPlace(float Dt);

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
	UPROPERTY(Transient) TObjectPtr<UHtsVehicleSynthComponent> EngineVoice;
	UPROPERTY(Transient) TArray<TObjectPtr<UHtsVehicleSynthComponent>> TrafficVoice;
	UPROPERTY(Transient) TObjectPtr<UHtsRainVoiceComponent> RainVoice;
	UPROPERTY(Transient) TObjectPtr<UHtsSfxVoiceComponent> SfxVoice;   // the generated sound beds (Data/AudioSfx)
	float Darkness01 = 0.f;

	TUniquePtr<HtsAud::VehicleAudioLogic> Logic;
	TUniquePtr<HtsAud::TrafficVoicePool> Traffic;
	HtsAud::AudioIn In;
	bool bReady = false;
	bool bPaused = false;
	bool bGrainEngine = false;            // the engine body plays recorded firings (ApplyStyle)
	int32 EngineStyle = 0;
	HtsAud::EngineProfile VoiceProfile;   // the profile the synth voice plays
	std::shared_ptr<const HtsAud::GrainSet> GrainSet;
	std::shared_ptr<const HtsAud::UnityRecordings> UnitySet;
	void ApplyStyle();
	int32 HornNext = 0;
	float KerbTonnes = 9.f, MaxCargoTonnes = 20.f, AirMaxBar = 8.f;
	float RetarderLevel = 0.f;
	bool bLowRange = false;
	TArray<float> GearRatios;             // the spec's: the transfer box turns at rpm / ratio
	HtsAud::VehicleSpecNumbers SpecNumbers;   // the spec's gearing and torque: the engine's load from the drive force
	FString ProfileName;                  // the engine_sounds.json profile in use (log, stats)
	float LastUpdateMs = 0.f;
	float StatsT = 0.f;
	float LastSampleLowpass = -1.f;
	// the CUE log: one line per event cue the logic sends
	uint32 CueSeen[HtsAud::CueKinds] = {};
	bool bCueSeen = false, bStarterLogged = false;
	void LogCues(const HtsAud::SynthParams& Sp);
	// weather
	float WeatherPushAge = 99.f, WeatherPullT = 0.f;
	FDelegateHandle EnvEventHandle;
	// the recorded rain and storm (Vehicle/Core/HtsAudRain.h, Data/AudioWeather): null without the files (the synthesiser's rain plays)
	TUniquePtr<HtsAud::RainLogic> Rain;
	std::shared_ptr<const HtsAud::RainBank> RainSet;
	float RainTempC = 15.f, RainProbeT = 0.f, RainRiversT = 0.f, RainLogT = 0.f;
	float Foliage01 = 0.f, Village01 = 0.f;
	struct FRainRiver { TWeakObjectPtr<class USplineComponent> Spline; FBox Box; };
	TArray<FRainRiver> RainRivers;
	TWeakObjectPtr<class USplineComponent> NearRiver;      // the river nearest to the camera, chosen once a second
	FVector RiverPoint = FVector::ZeroVector;              // its point nearest to the camera, looked up 5 times a second: every frame cost 0.13 ms on the long Kosi spline
	float RiverPointT = 0.f;
	struct FRainIsm { TWeakObjectPtr<class UInstancedStaticMeshComponent> Ism; FBox Box; bool bHouse = false; };
	TArray<FRainIsm> RainIsms;              // the forest's and the villages' instanced meshes (no collision: counted by their instances, not by physics)
	float RainCacheMs = 0.f;
	uint32 RainShotsLogged = 0;
#if !UE_BUILD_SHIPPING
	TArray<FVector2D> RainSchedule;      // drive arguments "rain_schedule": [[seconds after the truck starts, mm/h], ...] (listening and break tests)
	double RainScheduleT0 = -1.0;
#endif
	// surfaces
	TArray<int32> WheelSurface;           // -1 = probe
	int32 ProbedSurface = 0;
	float ProbeT = 0.f;
	// traffic
	float TrafficGatherT = 0.f;
	struct FTrafficSeen { FVector Pos = FVector::ZeroVector; FVector Vel = FVector::ZeroVector; double Time = 0.0; int32 Kind = 0; const HtsAud::EngineProfile* Profile = nullptr; };
	HtsAud::EngineSounds Sounds;          // engine_sounds.json: the player's profile and every traffic model's (TrafficSeen points into it)
	TMap<FString, FString> BodyToVehicle; // the package of a catalogue body mesh -> its vehicle id (a traffic actor is known by its body)
	TMap<int32, FTrafficSeen> TrafficSeen;
	TArray<int64> TrafficSlotCar;
};
