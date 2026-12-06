// UHtsWorldStateSubsystem: the shared world state of the game (Docs/WEATHER_SYSTEM.md). It owns one plain-C++ HtsEnv::World (World/Core/HtsEnv*.h: date and time of day, seeded weather, wet roads, puddles, snow, ice, valley fog,
// wind, air density) and steps it every frame at 10 Hz. Everything that needs the weather asks it for a Sample at ITS place and gets a small trivially copyable struct BY VALUE: the truck pawn pushes it into the vehicle
// input (grip, air density, wind), the traffic world into DriverEnv (fog, grip aware braking), the audio into its voices (rain, wet tyres, thunder). The physics thread never reads this object.
// The visual side (AHtsSkyWeatherActor) reads Look() from here and drives the engine's sky components. Control (presets, time of day, freeze, seed) is by the Blueprint functions below, by the hts.wx.* console commands
// (not in a shipping build) and by the actor's properties, which Sequencer can key.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/Core/HtsEnvState.h"
#include "HtsWorldStateSubsystem.generated.h"

class FJsonObject;

DECLARE_MULTICAST_DELEGATE_OneParam(FHtsEnvEventDelegate, const HtsEnv::Event&);

UCLASS(Config = Game, DefaultConfig)
class HIMALAYANTRUCKSIM_API UHtsWorldStateSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The subsystem of a world (nullptr when there is none: an editor preview world, a dedicated server). */
	static UHtsWorldStateSubsystem* Get(const UObject* WorldContext);

	// ---------------------------------------------------------------- settings (DefaultGame.ini, section [/Script/HimalayanTruckSim.HtsWorldStateSubsystem])
	/** The weather seed: the same seed and start give the same weather. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	int32 Seed = 20261026;
	/** Game seconds per real second: 1 real time, 15 a day in 96 minutes. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather", meta = (ClampMin = "0", ClampMax = "20000"))
	float TimeScale = 15.f;
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	int32 StartYear = 2026;
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	int32 StartMonth = 10;
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	int32 StartDay = 14;
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather", meta = (ClampMin = "0", ClampMax = "24"))
	float StartHour = 9.f;
	/** A preset name ("GoldenHour", ...) applied at the start instead of the date above; empty = none. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	FString StartPreset;
	/** Real altitude in metres = game height in metres x this: the vertical squeeze of the LOADED MAP, the ONE source for the weather core, the sky, the truck's thin-air
	 *  power loss and its wind (World/Core/HtsWorldScale.h: Kumaon 10, the 1:1 corridor 1; an unlisted map logs a warning and gets 1). Not a setting any more. */
	UFUNCTION(BlueprintPure, Category = "Hts|Weather")
	float GetAltitudeScale() const { return AltitudeScale; }
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	float SiteLatitude = 29.597f;
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	float SiteLongitude = 79.659f;
	/** The direction the wind blows towards in game axes: 0 = +X (east), 90 = +Y (south). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	float PrevailingWindToDeg = 90.f;

	/** Play a level that has no AHtsSkyWeatherActor with one that is spawned for the game (and switches the old sky, light and fog actors off). The producer places a real one in the level; this keeps every map working. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Hts|Weather")
	bool bAutoSpawnSky = true;

	// ---------------------------------------------------------------- the state
	const HtsEnv::World& State() const { return Env; }
	HtsEnv::World& MutableState() { return Env; }

	/** Unreal world location (cm) to the place the core wants: real altitude, valley depth (estimated from the ground round it, cached), game metres. */
	HtsEnv::SiteQuery MakeQuery(const FVector& WorldLocation, bool bCovered = false) const;
	/** What a vehicle, a driver or a voice needs at a place, by value. A few microseconds: fine every physics step. The valley depth is estimated with ground traces at most every 10 s per 100 m cell. */
	HtsEnv::Sample SampleAt(const FVector& WorldLocation, bool bCovered = false) const { return Env.SampleAt(MakeQuery(WorldLocation, bCovered)); }
	HtsEnv::Look LookAt(const FVector& CameraLocation) const { return Env.MakeLook(MakeQuery(CameraLocation, false)); }

	/** Fires on the game thread for every rain start / stop, fog, sunrise, sunset, lights, lightning (at once) and thunder (when the sound would arrive). */
	FHtsEnvEventDelegate OnEvent;

	// ---------------------------------------------------------------- control (the same calls as the hts.wx.* console commands)
	/** The clock runs by itself (true) or stands where it is (false). */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetClockRunning(bool bRunning);
	UFUNCTION(BlueprintPure, Category = "Hts|Weather")
	bool IsClockRunning() const { return !Env.bFreezeTime; }
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetTimeScaleX(float NewScale);
	/** Jump to an hour of the day on the same date; the roads keep their last 36 hours of weather history (rebuilt, deterministic). */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetTimeOfDayHours(float Hour);
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetDateAndHour(int32 Year, int32 Month, int32 Day, float Hour);
	UFUNCTION(BlueprintPure, Category = "Hts|Weather")
	float GetTimeOfDayHours() const { return static_cast<float>(Env.GetClock().Hour()); }
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetWeatherSeed(int32 NewSeed);
	/** Apply a trailer preset by name ("ClearNoon", "GoldenHour", "MonsoonDusk", "ValleyFogDawn", "SnowPass", "NightHeadlights", "StormInCloud" (also "StormAfternoon"), "OvercastWet", "StormBelowCloud"). False for an unknown name. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	bool ApplyPresetByName(const FString& Name);
	/** Force a weather regime ("Clear" ... "Storm") with an intensity 0..1 (below 0 = from the seed). False for an unknown name. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	bool ForceRegimeByName(const FString& Name, float Intensity = -1.f);
	/** Back to the seeded weather of the climate. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void ReleaseWeather();
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetTemperatureOffset(float DegC);
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetFogBias(float Bias01);
	/** One line for a debug HUD or the log: date, time, regime, rain, snow, wetness, visibility. */
	UFUNCTION(BlueprintPure, Category = "Hts|Weather")
	FString GetSummary(const FVector& Where) const;

	/** Apply a whole override set (the sky actor keys these in Sequencer). */
	void SetOverrides(const HtsEnv::Overrides& O) { Env.SetOverrides(O); }
#if !UE_BUILD_SHIPPING
	/** Test hook (hts.wx.valley): below 0 = the valley depth is estimated from the ground; 0 .. 1 = this value everywhere (the weather lab has no valleys). */
	float DebugValleyOverride = -1.f;
#endif

	/** The light and the fog the traffic was last given (UHtsTrafficSubsystem::SetAmbient): Daylight01 0 night .. 1 day (DaylightFromSceneLux of the light where the player is), the visibility in metres. GetTrafficDaylight asks the traffic subsystem itself: -1 when the world has none. */
	float GetSentDaylight() const { return SentDaylight; }
	float GetSentVisibilityM() const { return SentVisibilityM; }
	int32 GetAmbientPushCount() const { return AmbientPushes; }
	float GetTrafficDaylight() const;

	/** How many weather_log lines the drive args made (the test reads it). */
	int32 GetWeatherLogCount() const { return WeatherLogCount; }

	/** Spawn (true) or remove (false) the sky and weather actor: off gives the level's own sky, light and fog actors back. */
	UFUNCTION(BlueprintCallable, Category = "Hts|Weather")
	void SetSkyEnabled(bool bEnabled);
	UFUNCTION(BlueprintPure, Category = "Hts|Weather")
	bool IsSkyEnabled() const;

private:
	HtsEnv::World Env;
	float AltitudeScale = 1.f;   // resolved per loaded map in Initialize (ResolveAltitudeScale); read through GetAltitudeScale()
	void ResolveAltitudeScale();
	int32 WeatherLogCount = 0;
	float SentDaylight = 1.f, SentVisibilityM = 100000.f;
	float SentWetness = 0.f, SentHour = -100.f;
	int32 AmbientPushes = 0;
	double AmbientClock = 1e9;
	void PushAmbientToTraffic(float DeltaTime);
	FVector PlayerLocation() const;
	TArray<HtsEnv::Event> PendingThunder;   // thunder arrives later than its flash
	mutable TMap<FIntPoint, TPair<float, double>> ValleyCache;   // 100 m cell -> (valley depth 0..1, real seconds when measured)

	float EstimateValleyDepth(const FVector& WorldLocation) const;
	void DrainEvents();
#if !UE_BUILD_SHIPPING
	/** Test hook: "wx" rows of Data/Generated/ue_drive_args.json, [seconds, "hts.wx.preset GoldenHour"], run as console commands at those seconds after the level starts (the route-drive screenshots of every preset). */
	struct FScriptedCommand { double T = 0.0; FString Command; };
	TArray<FScriptedCommand> ScriptedCommands;
	int32 NextScripted = 0;
	double ScriptClock = 0.0;
	double SegmentSum = 0.0, SegmentMax = 0.0;   // frame time since the last scripted command: the before / after of a measurement
	int32 SegmentFrames = 0;
	FString SegmentLabel = TEXT("start");
	void LoadScriptedCommands();
	void RunScriptedCommands(float DeltaTime);
	/** The keys of the drive-args file that set the weather at the start of a recorded run (preset, hour, seed, log, sky); see ReadStartKeys. */
	FString DrivePreset;
	double DriveHour = -1.0;
	int32 DriveSeed = 0;
	bool bDriveSeed = false, bDriveLog = false, bDriveNoSky = false;
	double LogClock = 0.0, LogSum = 0.0, LogMax = 0.0, LogStateSeconds = 0.0, LastSkyCost = 0.0;
	int32 LogFrames = 0;
	void ReadStartKeys(const FJsonObject& Root);
	void ApplyStartKeys();
	void LogWeatherCost(float DeltaTime);
#endif
};
