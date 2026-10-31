// AHtsSkyWeatherActor: the look of the sky and the weather (Docs/WEATHER_SYSTEM.md). One actor owns the engine's own sky components (sky atmosphere, a sun and a moon directional light, a real-time sky light,
// volumetric clouds, exponential height fog, an unbound post-process volume for the exposure and the grading) and drives them from the Look() of the shared world state (UHtsWorldStateSubsystem, plain C++ core HtsEnv).
// It also writes the material parameter collection MPC_HTS_Weather (wet roads, puddles, snow line, rain, stars...) that the road, ground and rock materials and the weather post-process material read.
//   * In a game world the actor follows the subsystem's clock and weather. With bDriveFromProperties (or bAuthorStartState at the start of play) the actor's own properties set the date, the hour, the preset, the
//     seed and the overrides: they are `interp`, so Sequencer can key them, and the state is rebuilt deterministically for every new value (a scrub or a render frame always shows the same sky).
//   * In the editor (not playing) the actor has its own preview of the state: the details panel is the control panel (preset, date, hour, buttons). It never exists in a shipping build's tools: the editor-only buttons are WITH_EDITOR.
//   * Every engine component is only touched when its value moved (setters dirty the render state), at most 10 times a second.
//   * Any other sky atmosphere, sky light, directional light, height fog or cloud actor of the level is switched off while this actor plays (bHideOtherSkyActors), so the old lighting actors cannot fight it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/Core/HtsEnvState.h"
#include "HtsSkyWeatherActor.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPostProcessComponent;
class USceneComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UVolumetricCloudComponent;
class UHtsWorldStateSubsystem;

UENUM(BlueprintType)
enum class EHtsWeatherPreset : uint8
{
	Auto UMETA(DisplayName = "Auto (date, hour and the seeded weather)"),
	ClearNoon,
	GoldenHour,
	MonsoonDusk,
	ValleyFogDawn,
	SnowPass,
	NightHeadlights,
	StormAfternoon UMETA(DisplayName = "Storm in cloud (StormInCloud: the road is inside the storm cloud)"),
	OvercastWet,
	StormBelowCloud UMETA(DisplayName = "Storm below its cloud (rain under a cloud base 1,000 m above the road)"),
};

UENUM(BlueprintType)
enum class EHtsForcedRegime : uint8
{
	Seeded UMETA(DisplayName = "Seeded (the climate decides)"),
	Clear,
	Fair,
	Cloudy,
	Overcast,
	LightRain,
	Rain,
	Storm,
};

UCLASS(ClassGroup = (Hts), meta = (DisplayName = "Hts Sky And Weather"))
class HIMALAYANTRUCKSIM_API AHtsSkyWeatherActor : public AActor
{
	GENERATED_BODY()

public:
	AHtsSkyWeatherActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

	// ---------------------------------------------------------------- components (all engine built-ins)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphere;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDirectionalLightComponent> SunLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDirectionalLightComponent> MoonLight;
	/** The night glow (Look::GlowLux, the natural night sky, 0.8 mlux clear to 0.1 mlux overcast, from above): an ordinary directional light, not an atmosphere light, so a moonless night still shows the road in the lamps' reach and the tree line. */
	UPROPERTY(VisibleAnywhere, Category = "Weather|Components")
	TObjectPtr<UDirectionalLightComponent> GlowLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPostProcessComponent> PostProcess;

	// ---------------------------------------------------------------- control: the panel in the editor, the tracks in Sequencer
	/** True: the properties of this section set the world state (Sequencer, the editor panel). False in a game: the actor only shows what the subsystem says. In the editor (not playing) it is always on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control")
	bool bDriveFromProperties = false;
	/** At the start of play the properties below become the start state of the game (a level-authored time of day and weather). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Control")
	bool bAuthorStartState = false;
	/** A named trailer look: sets date, hour, weather, the road's history and freezes the clock. Auto = the fields below. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control")
	EHtsWeatherPreset Preset = EHtsWeatherPreset::Auto;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "1970", ClampMax = "2400"))
	int32 Year = 2026;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "1", ClampMax = "12"))
	int32 Month = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "1", ClampMax = "31"))
	int32 Day = 14;
	/** Local hour of the day 0-24 (India time). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "0", ClampMax = "24", UIMin = "0", UIMax = "24"))
	float TimeOfDayHours = 12.f;
	/** The clock stands still (a fixed time of day for a shot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control")
	bool bFreezeTime = true;
	/** Game seconds per real second when the clock runs (600 = a time-lapse of a day in 2.4 minutes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "0", ClampMax = "20000"))
	float TimeLapseScale = 60.f;
	/** The weather seed: the same seed and the same date give exactly the same weather, so a shot repeats. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control")
	int32 WeatherSeed = 20261026;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control")
	EHtsForcedRegime ForcedRegime = EHtsForcedRegime::Seeded;
	/** Inside the forced regime: 0 weakest .. 1 strongest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "0", ClampMax = "1"))
	float ForcedIntensity = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "0", ClampMax = "5"))
	float RainScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "-1", ClampMax = "1"))
	float CloudBias = 0.f;
	/** A cold or warm spell in degrees: -10 brings the snow line down from the passes to the hero road. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "-30", ClampMax = "30"))
	float TemperatureOffsetC = 0.f;
	/** A valley fog bank of at least this strength every morning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "0", ClampMax = "1"))
	float FogBias = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "Weather|Control", meta = (ClampMin = "0", ClampMax = "5"))
	float WindScale = 1.f;

	/** The altitude (real metres) and valley depth the editor preview looks from (in a game the camera decides). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Preview")
	float PreviewAltitudeM = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewValleyDepth = 0.3f;

	// ---------------------------------------------------------------- look tuning (art direction; the physics numbers are in the core)
	/** Editor preview only (no world-state subsystem): real altitude = game height x this. While playing, the loaded map's scale is used (UHtsWorldStateSubsystem::GetAltitudeScale,
	 *  World/Core/HtsWorldScale.h): the cloud layers are placed at real height / that. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look")
	float AltitudeScale = 1.f;
	/** Turns the sun's azimuth: the angle between true north and the map's -Y axis (GeoReferencing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look")
	float NorthYawOffsetDeg = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float SunIntensityScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float MoonIntensityScale = 1.f;
	/** The night glow light (Look::GlowLux, the natural night sky): 1 as measured, 0 off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float NightGlowScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float SkyLightScale = 1.f;
	/** Exposure compensation in EV added to the automatic exposure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look")
	float ExposureCompensationEV = 0.f;
	/** The auto exposure window: the suggested EV of the light of the moment plus and minus this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0.5", ClampMax = "6"))
	float ExposureWindowEV = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float FogDensityScale = 0.5f;
	/** The aerial perspective of the sky atmosphere in 1:19 game distances: far hills at 2.6 game km are 50 real km away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float AerialPerspectiveScale = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float CloudCoverageGain = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float CloudDensityGain = 1.f;
	/** Thickness of the cloud layer in game kilometres for thin and for rain cloud: NOT divided by the vertical squeeze of the map (a cloud is a cloud); only its base is placed at real height / 10. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0.1"))
	float CloudLayerThinKm = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0.1"))
	float CloudLayerThickKm = 3.2f;
	/** Extinction scale of the volumetric fog (its units are not the height fog's: measured in the weather lab). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look", meta = (ClampMin = "0"))
	float VolumetricFogExtinctionScale = 1.f;
#if !UE_BUILD_SHIPPING
	/** Tuning hooks (hts.wx.cloudraw): below 0 = off; else the material parameters of the cloud are set to these values whatever the weather says. */
	float DebugCloudCoverage = -1.f, DebugCloudDensity = -1.f;
	/** hts.wx.ppdebug: 0 off, 1 tints the picture magenta where the weather post material runs, 2 stars on every pixel (the sky-depth mask off), 3 the scene depth as grey (white = 1e8 cm). Written to the collection. */
	float DebugPpMode = 0.f;
	/** hts.wx.exposure: the auto exposure window in EV100 that replaces the core's (A/B of the night look); NoOverride (-100) = the core decides. */
	float DebugExposureMinEV = -100.f, DebugExposureMaxEV = -100.f;
#endif
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look")
	bool bVolumetricFog = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look")
	bool bMoonCastsShadows = false;
	/** Switch off every other sky atmosphere, sky light, directional light, height fog and cloud actor of the level while playing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Look")
	bool bHideOtherSkyActors = true;

	// ---------------------------------------------------------------- assets (built by hts.wx.buildassets in the editor, Docs/WEATHER_SYSTEM.md)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Assets")
	TSoftObjectPtr<UMaterialParameterCollection> Collection;
	/** The full-screen weather material (rain, snow, stars, lightning). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather|Assets")
	TSoftObjectPtr<UMaterialInterface> PostMaterial;

	/** The look that was applied last (read only: a debug HUD or a test can read it). */
	const HtsEnv::Look& LastLook() const { return Applied; }
	/** The instance of the engine cloud material the look drives (null before the first look; read only for tests). */
	UMaterialInstanceDynamic* GetCloudMaterial() const { return CloudMaterial; }
	/** Counters of ticks and of look applications (the integration tests read them). */
	uint32 TickCount = 0, ApplyCount = 0;
#if !UE_BUILD_SHIPPING
	/** Seconds this actor's Tick has taken in total (the weather_log line of the drive args reads it: the CPU cost of the visual side). */
	double CostSeconds = 0.0;
#endif
	/** Apply the look again at the next tick (after a tuning property was changed from code or the console). */
	void RefreshLook() { bDirty = true; }
	/** One line of what the sky is doing: the post-process material loaded and switched on or off, the collection, what the look has to draw (stars, rain, snow, flash), the exposure window, the lights. For weather_log and hts.wx.report: a night film without stars says here why. */
	FString DebugLine() const;

#if WITH_EDITOR
	/** Editor panel: apply the properties to the preview now. */
	UFUNCTION(CallInEditor, Category = "Weather|Panel")
	void ApplyNow();
	UFUNCTION(CallInEditor, Category = "Weather|Panel")
	void PlusOneHour();
	UFUNCTION(CallInEditor, Category = "Weather|Panel")
	void MinusOneHour();
	/** Write a one-line report of the preview to the log. */
	UFUNCTION(CallInEditor, Category = "Weather|Panel")
	void ReportToLog();
#endif

private:
	HtsEnv::World Preview;                 // the state of the editor preview (not used in a game world)
	HtsEnv::Look Applied;
	TWeakObjectPtr<UHtsWorldStateSubsystem> Subsystem;
	/** The map's altitude scale while playing (the subsystem's), the preview property otherwise. */
	double EffectiveAltitudeScale() const;
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
	TArray<TWeakObjectPtr<AActor>> HiddenActors;
	uint32 LastPropertyHash = 0;
	bool bHaveHash = false;
	bool bDirty = true;
	bool bPlaying = false;
	bool bAssetsLoaded = false;
	double SinceUpdate = 1e9;
	FVector LastFogPosition = FVector(1e30);
	double PreviewTime = 0.0;

	HtsEnv::World* Source();
	const HtsEnv::World* Source() const;
	uint32 PropertyHash() const;
	void ApplyPropertiesTo(HtsEnv::World& W);
	HtsEnv::SiteQuery CameraQuery(FVector& OutCameraLocation);
	void ApplyLook(const HtsEnv::Look& L, const FVector& CameraLocation, bool bForce);
	void WriteCollection(const HtsEnv::World& W, const HtsEnv::Look& L, const HtsEnv::SiteQuery& Q);
	void LoadAssets();
	void HideOtherSkyActors();
	void ShowOtherSkyActors();
};
