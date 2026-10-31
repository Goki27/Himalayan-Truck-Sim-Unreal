#include "World/HtsSkyWeatherActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "World/HtsWorldStateSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsSky, Log, All);

namespace
{
	constexpr float ExposureVolumePriority = 100.f;   // above every PostProcessVolume of the level (they default to 0): the weather system owns the exposure window
	constexpr double MoonTopFromGround = 1.0 / 0.85;   // the moon light is set at the top of the atmosphere: the air takes about 15 % on the way down
	constexpr float HeightFogUnitsPerExtinction = 14.42f;   // FogDensity = 56.4 / visibility(m) and extinction = 3.912 / visibility(m) (Docs/Research/SKY_WEATHER_REFERENCE.md 2.5)

	/** Direction TO a body (game axes: x east, y south, z up) from the azimuth (from north, clockwise) and the elevation. */
	FVector DirectionTo(double AzimuthDeg, double ElevationDeg, double NorthYawDeg)
	{
		const double Az = FMath::DegreesToRadians(AzimuthDeg + NorthYawDeg), El = FMath::DegreesToRadians(ElevationDeg);
		return FVector(FMath::Cos(El) * FMath::Sin(Az), -FMath::Cos(El) * FMath::Cos(Az), FMath::Sin(El));
	}

	bool Moved(double A, double B, double Eps) { return FMath::Abs(A - B) > Eps; }

	/** Cloud cover (0 clear .. 1 overcast) to the engine cloud material's Cloud_GlobalCoverage. The material is not monotonic: measured in the weather lab 1.0 = clear sky, 0.75 = thin veil, 0.5 = flat grey sheet,
	 *  0.25 = dark sheet, 0.0 = broken bright cumulus, so the table walks clear -> veil -> cumulus -> sheet. */
	float CloudMaterialCoverage(double Cover)
	{
		static const double Cov[] = { 0.0, 0.12, 0.3, 0.62, 0.93, 1.0 };
		static const double Par[] = { 1.0, 0.9, 0.1, 0.0, 0.5, 0.4 };
		const double C = FMath::Clamp(Cover, 0.0, 1.0);
		for (int32 K = 1; K < UE_ARRAY_COUNT(Cov); ++K)
			if (C <= Cov[K]) return static_cast<float>(FMath::Lerp(Par[K - 1], Par[K], (C - Cov[K - 1]) / (Cov[K] - Cov[K - 1])));
		return static_cast<float>(Par[UE_ARRAY_COUNT(Par) - 1]);
	}
}

AHtsSkyWeatherActor::AHtsSkyWeatherActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(Root);
	SkyAtmosphere->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtAbsoluteWorldOrigin;   // game z = 0 is sea level: the cloud layer is placed against it
	SkyAtmosphere->TransmittanceMinLightElevationAngle = -2.f;   // a dim sun light and shadows until the disc is two degrees below the horizon

	SunLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	SunLight->SetupAttachment(Root);
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetAtmosphereSunLight(true);
	SunLight->SetAtmosphereSunLightIndex(0);
	SunLight->SetIntensity(127500.f);
	SunLight->SetCastShadows(true);

	MoonLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	MoonLight->SetupAttachment(Root);
	MoonLight->SetMobility(EComponentMobility::Movable);
	MoonLight->SetAtmosphereSunLight(true);
	MoonLight->SetAtmosphereSunLightIndex(1);
	MoonLight->SetLightColor(FLinearColor(0.72f, 0.82f, 1.f));
	MoonLight->SetIntensity(0.f);
	MoonLight->SetCastShadows(false);
	GlowLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("NightGlow"));
	GlowLight->SetupAttachment(Root);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetAtmosphereSunLight(false);   // the engine's directional light is an atmosphere sun light by default: this one is only a fill
	GlowLight->SetLightColor(FLinearColor(0.62f, 0.74f, 1.f));
	GlowLight->SetIntensity(0.f);
	GlowLight->SetCastShadows(false);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->SourceType = SLS_CapturedScene;
	SkyLight->bLowerHemisphereIsBlack = false;

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(Root);

	HeightFog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("HeightFog"));
	HeightFog->SetupAttachment(Root);
	HeightFog->SetVolumetricFog(true);

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(Root);
	PostProcess->bUnbound = true;
	PostProcess->BlendWeight = 1.f;
	PostProcess->Priority = ExposureVolumePriority;   // the level's own unbound PostProcessVolume (priority 0) clamps the exposure to EV 10..16 with -0.4 bias (HDR overlay of the 29 Oct night film): the night was black through it

	Collection = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather.MPC_HTS_Weather")));
	PostMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Materials/Weather/M_HTS_PP_Weather.M_HTS_PP_Weather")));
}

void AHtsSkyWeatherActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	bDirty = true;
	bHaveHash = false;
}

#if WITH_EDITOR
void AHtsSkyWeatherActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	bDirty = true;
}

void AHtsSkyWeatherActor::ApplyNow()
{
	bHaveHash = false;
	bDirty = true;
}

void AHtsSkyWeatherActor::PlusOneHour()
{
	TimeOfDayHours = FMath::Fmod(TimeOfDayHours + 1.f, 24.f);
	ApplyNow();
}

void AHtsSkyWeatherActor::MinusOneHour()
{
	TimeOfDayHours = FMath::Fmod(TimeOfDayHours + 23.f, 24.f);
	ApplyNow();
}

void AHtsSkyWeatherActor::ReportToLog()
{
	const HtsEnv::Sample S = Preview.SampleAt(HtsEnv::SiteQuery{ PreviewAltitudeM, PreviewValleyDepth });
	UE_LOG(LogHtsSky, Log, TEXT("preview: hour %.2f sun %.1f deg rain %.1f mm/h wet %.2f snow %.0f cm vis %.0f m T %.1f C grip %.2f"), Preview.GetClock().Hour(), S.SunElevDeg, S.RainMmH, S.Wetness, S.SnowDepthM * 100.0, S.VisibilityM, S.TempC, S.GripScale);
}
#endif

void AHtsSkyWeatherActor::LoadAssets()
{
	bAssetsLoaded = true;
	if (!Collection.IsNull()) Collection.LoadSynchronous();
	if (!PostMaterial.IsNull()) PostMaterial.LoadSynchronous();
	if (!Collection.Get()) UE_LOG(LogHtsSky, Warning, TEXT("the material parameter collection %s is not there: run hts.wx.buildassets in the editor; roads will not get wet, rain and stars are off"), *Collection.ToString());

	if (PostProcess)
	{
		PostProcess->Settings.WeightedBlendables.Array.Reset();
		if (UMaterialInterface* M = PostMaterial.Get()) PostProcess->Settings.AddBlendable(M, 0.f);   // weight 0 until there is rain, snow, night or lightning
	}
	if (Clouds && !CloudMaterial)
	{
		if (UMaterialInterface* Base = Clouds->Material.LoadSynchronous()) CloudMaterial = UMaterialInstanceDynamic::Create(Base, this);
		if (CloudMaterial) Clouds->SetMaterial(CloudMaterial);
	}
}

void AHtsSkyWeatherActor::HideOtherSkyActors()
{
	UWorld* World = GetWorld();
	if (!World) return;
	auto Hide = [&](AActor* A) {
		if (!A || A == this) return;
		A->SetActorHiddenInGame(true);
		if (USceneComponent* R = A->GetRootComponent()) R->SetVisibility(false, true);
		if (ADirectionalLight* L = Cast<ADirectionalLight>(A)) if (L->GetLightComponent()) L->GetLightComponent()->SetVisibility(false);
		if (ASkyLight* L = Cast<ASkyLight>(A)) if (L->GetLightComponent()) L->GetLightComponent()->SetVisibility(false);
		HiddenActors.Add(A);
		UE_LOG(LogHtsSky, Log, TEXT("hidden while the weather system plays: %s"), *A->GetPathName());
	};
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It) Hide(*It);
	for (TActorIterator<AVolumetricCloud> It(World); It; ++It) Hide(*It);
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It) Hide(*It);
	for (TActorIterator<ASkyLight> It(World); It; ++It) Hide(*It);
	for (TActorIterator<ADirectionalLight> It(World); It; ++It) Hide(*It);
}

void AHtsSkyWeatherActor::ShowOtherSkyActors()
{
	for (const TWeakObjectPtr<AActor>& W : HiddenActors)
	{
		AActor* A = W.Get();
		if (!A) continue;
		A->SetActorHiddenInGame(false);
		if (USceneComponent* R = A->GetRootComponent()) R->SetVisibility(true, true);
		if (ADirectionalLight* L = Cast<ADirectionalLight>(A)) if (L->GetLightComponent()) L->GetLightComponent()->SetVisibility(true);
		if (ASkyLight* L = Cast<ASkyLight>(A)) if (L->GetLightComponent()) L->GetLightComponent()->SetVisibility(true);
	}
	HiddenActors.Reset();
}

void AHtsSkyWeatherActor::BeginPlay()
{
	Super::BeginPlay();
	bPlaying = GetWorld() && GetWorld()->IsGameWorld();
	Subsystem = UHtsWorldStateSubsystem::Get(this);
	LoadAssets();
	if (bPlaying && bHideOtherSkyActors) HideOtherSkyActors();
	if (bPlaying && Subsystem.IsValid() && bAuthorStartState) ApplyPropertiesTo(Subsystem->MutableState());
	bDirty = true;
}

void AHtsSkyWeatherActor::EndPlay(const EEndPlayReason::Type Reason)
{
	ShowOtherSkyActors();
	Super::EndPlay(Reason);
}

// ---- state ------------------------------------------------------------------------------------------------------------------------------------

HtsEnv::World* AHtsSkyWeatherActor::Source()
{
	if (bPlaying && Subsystem.IsValid()) return &Subsystem->MutableState();
	return &Preview;
}

const HtsEnv::World* AHtsSkyWeatherActor::Source() const
{
	if (bPlaying && Subsystem.IsValid()) return &Subsystem->State();
	return &Preview;
}

uint32 AHtsSkyWeatherActor::PropertyHash() const
{
	uint32 H = 0x811C9DC5u;
	auto Mix = [&](uint32 V) { H = (H ^ V) * 16777619u; };
	auto MixF = [&](float V) { Mix(static_cast<uint32>(FMath::RoundToInt(V * 1000.f))); };
	Mix(static_cast<uint32>(Preset)); Mix(static_cast<uint32>(Year)); Mix(static_cast<uint32>(Month)); Mix(static_cast<uint32>(Day));
	MixF(TimeOfDayHours); Mix(bFreezeTime ? 1u : 0u); MixF(TimeLapseScale); Mix(static_cast<uint32>(WeatherSeed)); Mix(static_cast<uint32>(ForcedRegime));
	MixF(ForcedIntensity); MixF(RainScale); MixF(CloudBias); MixF(TemperatureOffsetC); MixF(FogBias); MixF(WindScale);
	return H;
}

void AHtsSkyWeatherActor::ApplyPropertiesTo(HtsEnv::World& W)
{
	if (W.GetConfig().Seed != static_cast<uint64>(static_cast<uint32>(WeatherSeed))) W.SetSeed(static_cast<uint64>(static_cast<uint32>(WeatherSeed)));
	W.SetTimeScale(TimeLapseScale);

	HtsEnv::Overrides O;
	if (ForcedRegime != EHtsForcedRegime::Seeded)
	{
		O.bRegime = true;
		O.Forced = static_cast<HtsEnv::Regime>(static_cast<int32>(ForcedRegime) - 1);
		O.Intensity01 = ForcedIntensity;
	}
	O.RainScale = RainScale;
	O.CloudBias = CloudBias;
	O.TempOffsetC = TemperatureOffsetC;
	O.FogBias = FogBias;
	O.WindScale = WindScale;

	if (Preset != EHtsWeatherPreset::Auto)
	{
		W.ApplyPreset(static_cast<HtsEnv::Preset>(static_cast<int32>(Preset) - 1));   // date, hour, weather and the road's history of the look
		HtsEnv::Overrides P = W.GetOverrides();
		P.RainScale = RainScale;
		P.CloudBias += CloudBias;
		P.TempOffsetC += TemperatureOffsetC;
		P.FogBias = FMath::Max(P.FogBias, FogBias);
		P.WindScale = WindScale;
		W.SetOverrides(P);
	}
	else
	{
		W.SetOverrides(O);
		W.SeekTo(HtsEnv::Clock::FromDate(Year, Month, Day, TimeOfDayHours));
	}
	W.bFreezeTime = bFreezeTime;
}

HtsEnv::SiteQuery AHtsSkyWeatherActor::CameraQuery(FVector& OutCameraLocation)
{
	OutCameraLocation = GetActorLocation();
	if (bPlaying)
	{
		if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0)) OutCameraLocation = Cam->GetCameraLocation();
		if (Subsystem.IsValid()) return Subsystem->MakeQuery(OutCameraLocation, false);
	}
	HtsEnv::SiteQuery Q;
	Q.AltitudeM = PreviewAltitudeM;
	Q.ValleyDepth01 = PreviewValleyDepth;
	return Q;
}

// ---- tick ------------------------------------------------------------------------------------------------------------------------------------

void AHtsSkyWeatherActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	++TickCount;
#if !UE_BUILD_SHIPPING
	struct FCost { double& Total; double T0 = FPlatformTime::Seconds(); ~FCost() { Total += FPlatformTime::Seconds() - T0; } } Cost{ CostSeconds };
#endif
	UWorld* World = GetWorld();
	if (!World) return;
	bPlaying = World->IsGameWorld();
	if (bPlaying && !Subsystem.IsValid()) Subsystem = UHtsWorldStateSubsystem::Get(this);
	HtsEnv::World* W = Source();
	if (!W) return;
	const bool bPreview = (W == &Preview);

	if (bPreview || bDriveFromProperties)
	{
		const uint32 H = PropertyHash();
		if (!bHaveHash || H != LastPropertyHash)
		{
			ApplyPropertiesTo(*W);
			LastPropertyHash = H;
			bHaveHash = true;
			bDirty = true;
		}
		if (bPreview && !W->bFreezeTime) W->Advance(DeltaSeconds);   // the editor viewport runs the clock only while it is real-time
	}
	if (!bAssetsLoaded) LoadAssets();

	SinceUpdate += DeltaSeconds;
	FVector Cam;
	const HtsEnv::SiteQuery Q = CameraQuery(Cam);
	const HtsEnv::Look L = W->MakeLook(Q);
	const bool bFlash = L.Lightning01 > 0.01 || Applied.Lightning01 > 0.01;
	if (bDirty || SinceUpdate >= 0.1 || bFlash)
	{
		ApplyLook(L, Cam, bDirty);
		SinceUpdate = 0.0;
		bDirty = false;
	}
	WriteCollection(*W, L, Q);
}

// ---- the engine components ------------------------------------------------------------------------------------------------------------------

double AHtsSkyWeatherActor::EffectiveAltitudeScale() const
{
	return Subsystem.IsValid() ? static_cast<double>(Subsystem->GetAltitudeScale()) : static_cast<double>(AltitudeScale);
}

void AHtsSkyWeatherActor::ApplyLook(const HtsEnv::Look& L, const FVector& Cam, bool bForce)
{
	// sun and moon
	const double SunAz = L.SunAzDeg, MoonAz = L.MoonAzDeg;
	if (bForce || Moved(L.SunElevDeg, Applied.SunElevDeg, 0.02) || Moved(SunAz, Applied.SunAzDeg, 0.02))
		SunLight->SetWorldRotation(FRotationMatrix::MakeFromX(-DirectionTo(SunAz, L.SunElevDeg, NorthYawOffsetDeg)).Rotator());
	if (bForce || Moved(L.MoonElevDeg, Applied.MoonElevDeg, 0.02) || Moved(MoonAz, Applied.MoonAzDeg, 0.02))
		MoonLight->SetWorldRotation(FRotationMatrix::MakeFromX(-DirectionTo(MoonAz, L.MoonElevDeg, NorthYawOffsetDeg)).Rotator());

	const float SunIntensity = static_cast<float>(L.SunTopLux * SunIntensityScale * FMath::SmoothStep(-20.0, -12.0, L.SunElevDeg));
	if (bForce || Moved(SunIntensity, SunLight->Intensity, FMath::Max(1.0, 0.002 * SunIntensity))) SunLight->SetIntensity(SunIntensity);
	const float MoonIntensity = static_cast<float>(L.MoonLux * MoonTopFromGround * MoonIntensityScale);
	if (bForce || Moved(MoonIntensity, MoonLight->Intensity, FMath::Max(0.0005, 0.002 * MoonIntensity))) MoonLight->SetIntensity(MoonIntensity);
	if (bForce) MoonLight->SetCastShadows(bMoonCastsShadows);
	if (bForce || Moved(L.GlowElevDeg, Applied.GlowElevDeg, 0.02) || Moved(L.GlowAzDeg, Applied.GlowAzDeg, 0.02))
		GlowLight->SetWorldRotation(FRotationMatrix::MakeFromX(-DirectionTo(L.GlowAzDeg, L.GlowElevDeg, NorthYawOffsetDeg)).Rotator());
	const float GlowIntensity = static_cast<float>(L.GlowLux * NightGlowScale);
	if (bForce || Moved(GlowIntensity, GlowLight->Intensity, FMath::Max(0.0002, 0.002 * GlowIntensity))) GlowLight->SetIntensity(GlowIntensity);
	if (bForce || Moved(L.SunKelvin, Applied.SunKelvin, 25.0))
	{
		SunLight->SetUseTemperature(false);   // the sky atmosphere colours the light; the kelvin value is in the Look for tools
	}

	// sky light: the real-time capture sees the atmosphere and the clouds; a flash of lightning lifts it
	// under thick cloud by day the diffuse light of the sky (SkyLux) is far more than the capture of an atmosphere lit by the cut sun gives: SkyDiffuseBoost (and the overcast tint) scale the sky dome's luminance up to it,
	// ONCE: the real-time SkyLight capture sees that brighter dome and lights the world with it. 31 Oct A/B (claude_temp/sky_p5/sheets/boost_ab_grid.png): with the boost on the SkyLight intensity as well the
	// ground read 0.43-0.55 of the sky under OvercastWet (boost squared); with the dome only 0.12-0.16, about the albedo of the verge, as a flat ground under a uniform overcast must (Lansdowne photo: forest 0.07 of the sky)
	const float SkyBoost = static_cast<float>(L.SkyDiffuseBoost);
	const float SkyScale = SkyLightScale * (1.f + 8.f * static_cast<float>(L.Lightning01));
	if (bForce || Moved(SkyScale, SkyLight->Intensity, 0.01)) SkyLight->SetIntensity(SkyScale);
	const FLinearColor SkyTint(static_cast<float>(L.SkyDiffuseTint[0]), static_cast<float>(L.SkyDiffuseTint[1]), static_cast<float>(L.SkyDiffuseTint[2]));   // overcast light is near neutral (6,750 K), the engine's sky is the clear blue: Test_EnvState
	if (bForce || Moved(L.SkyDiffuseBoost, Applied.SkyDiffuseBoost, 0.02) || Moved(L.SkyDiffuseTint[2], Applied.SkyDiffuseTint[2], 0.01))
	{
		SkyAtmosphere->SetSkyLuminanceFactor(SkyTint * SkyBoost);
	}

	// aerial perspective: the haze of the month in 1:19 game distances
	if (bForce || Moved(L.HazeExtinctionPerM, Applied.HazeExtinctionPerM, 1e-5))
	{
		const double Clear = HtsEnv::ExtinctionFromVisibility(30000.0);
		SkyAtmosphere->SetAerialPespectiveViewDistanceScale(static_cast<float>(FMath::Clamp(AerialPerspectiveScale * L.HazeExtinctionPerM / Clear, 0.5, 40.0)));
	}

	// clouds: the layer at the real cloud base / the vertical squeeze (the road drives into it), thickness grows with the cloud's weight
	if (bForce || Moved(L.CloudBaseM, Applied.CloudBaseM, 5.0) || Moved(L.CloudThickness, Applied.CloudThickness, 0.01))
	{
		const double ScaleM = FMath::Max(1.0, EffectiveAltitudeScale());
		Clouds->SetLayerBottomAltitude(static_cast<float>(L.CloudBaseM / ScaleM / 1000.0));
		// the layer keeps a cloud's real size (1.2 km of a fair-weather cloud to 3.2 km of a rain cloud, in game units): squeezed 1:10 like the land it would be 100 m thin and render as a grainy sheet
		Clouds->SetLayerHeight(static_cast<float>(CloudLayerThinKm + (CloudLayerThickKm - CloudLayerThinKm) * L.CloudThickness));
	}
	if (CloudMaterial && (bForce || Moved(L.CloudCover, Applied.CloudCover, 0.01) || Moved(L.CloudThickness, Applied.CloudThickness, 0.01)))
	{
		float Coverage = CloudMaterialCoverage(L.CloudCover * CloudCoverageGain), Density = static_cast<float>((0.25 + 1.5 * L.CloudThickness) * CloudDensityGain);
#if !UE_BUILD_SHIPPING
		if (DebugCloudCoverage >= 0.f) { Coverage = DebugCloudCoverage; if (DebugCloudDensity >= 0.f) Density = DebugCloudDensity; }
#endif
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), Coverage);
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), Density);
	}

	// fog: extinction at the camera, density = 14.42 x extinction, the bank's top set by how much of it is valley fog; the fog stands at the camera's height so the road in front always has the density the core says
	if (bForce || Moved(L.FogExtinctionPerM, Applied.FogExtinctionPerM, 0.0002) || Moved(L.FogAmount01, Applied.FogAmount01, 0.01))
	{
		HeightFog->SetFogDensity(static_cast<float>(FMath::Clamp(L.FogExtinctionPerM * HeightFogUnitsPerExtinction * FogDensityScale, 0.0, 6.0)));
		HeightFog->SetFogHeightFalloff(static_cast<float>(0.03 + 0.5 * L.FogAmount01));
		HeightFog->SetVolumetricFog(bVolumetricFog && L.FogExtinctionPerM > 0.0004);
		HeightFog->SetVolumetricFogExtinctionScale(VolumetricFogExtinctionScale);
	}
	if (bForce || FMath::Abs(Cam.Z - LastFogPosition.Z) > 200.0)
	{
		LastFogPosition = FVector(0.0, 0.0, Cam.Z);
		HeightFog->SetWorldLocation(FVector(Cam.X, Cam.Y, Cam.Z));
	}

	// exposure and colour: the auto exposure window follows the light of the moment, so the sunlit road is not white and the night is not black
	{
		FPostProcessSettings& S = PostProcess->Settings;
		S.bOverride_AutoExposureMethod = true;
		S.AutoExposureMethod = AEM_Histogram;
		S.bOverride_AutoExposureMinBrightness = true;
		S.bOverride_AutoExposureMaxBrightness = true;
		// the core's window (+-1.5 EV by day, 10 EV down at night with the lights on) scaled by ExposureWindowEV / 1.5
		const double Widen = ExposureWindowEV / 1.5;
		const double MinWiden = L.bHeadlights ? 1.0 : Widen;   // the night window below the lit road is a measured value (HtsEnvState NightWindowBelowEV): not stretched
		S.AutoExposureMinBrightness = static_cast<float>(FMath::Clamp(L.SuggestedEV100 - (L.SuggestedEV100 - L.ExposureMinEV) * MinWiden, -10.0, 20.0));
		S.AutoExposureMaxBrightness = static_cast<float>(FMath::Clamp(L.SuggestedEV100 + (L.ExposureMaxEV - L.SuggestedEV100) * Widen, -10.0, 20.0));
#if !UE_BUILD_SHIPPING
		if (DebugExposureMinEV > -99.f) S.AutoExposureMinBrightness = DebugExposureMinEV;
		if (DebugExposureMaxEV > -99.f) S.AutoExposureMaxBrightness = DebugExposureMaxEV;
#endif
		S.bOverride_AutoExposureBias = true;
		S.AutoExposureBias = ExposureCompensationEV;
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(L.SaturationScale, L.SaturationScale, L.SaturationScale, 1.0);
		const bool bActive = L.Rain01 > 0.003 || L.Snow01 > 0.003 || L.StarVisibility01 > 0.003 || L.Lightning01 > 0.003;
		if (S.WeightedBlendables.Array.Num() > 0) S.WeightedBlendables.Array[0].Weight = bActive ? 1.f : 0.f;
	}
	Applied = L;
	++ApplyCount;
}

void AHtsSkyWeatherActor::WriteCollection(const HtsEnv::World& W, const HtsEnv::Look& L, const HtsEnv::SiteQuery& Q)
{
	UMaterialParameterCollection* Mpc = Collection.Get();
	UWorld* World = GetWorld();
	if (!Mpc || !World) return;
	UMaterialParameterCollectionInstance* I = World->GetParameterCollectionInstance(Mpc);
	if (!I) return;
	auto S = [&](const TCHAR* Name, double V) { I->SetScalarParameterValue(FName(Name), static_cast<float>(V)); };
	auto V4 = [&](const TCHAR* Name, double A, double B, double C, double D) { I->SetVectorParameterValue(FName(Name), FLinearColor(static_cast<float>(A), static_cast<float>(B), static_cast<float>(C), static_cast<float>(D))); };

	S(TEXT("Wetness"), L.Wetness);
	S(TEXT("Puddle"), L.Puddle);
	S(TEXT("SnowCover"), L.SnowCover01);
	S(TEXT("Ice"), L.Ice01);
	S(TEXT("Rain01"), L.Rain01);
	S(TEXT("Snow01"), L.Snow01);
	S(TEXT("Darkness"), L.Darkness01);
	S(TEXT("StarVisibility"), L.StarVisibility01);
#if !UE_BUILD_SHIPPING
	S(TEXT("PpDebug"), FMath::Clamp(FMath::RoundToDouble(FMath::IsFinite(DebugPpMode) ? DebugPpMode : 0.0), 0.0, 3.0));
#endif
	S(TEXT("Lightning"), L.Lightning01);
	S(TEXT("FogAmount"), L.FogAmount01);
	S(TEXT("WindSpeed"), L.WindSpeedMs);
	S(TEXT("MoonPhase"), L.MoonPhase);
	S(TEXT("CameraAltitudeM"), Q.AltitudeM);
	S(TEXT("AltitudeScale"), EffectiveAltitudeScale());
	S(TEXT("RoadTemperatureC"), L.TempC);
	// wind direction in the game plane (the post-process rain leans with it)
	const double WindDir = FMath::DegreesToRadians(L.WindDirDeg);
	V4(TEXT("WindDir"), FMath::Cos(WindDir), FMath::Sin(WindDir), 0.0, L.WindSpeedMs);
	S(TEXT("WindDirX"), FMath::Cos(WindDir) * L.WindSpeedMs);   // m/s along the game axes: the rain leans with them
	S(TEXT("WindDirY"), FMath::Sin(WindDir) * L.WindSpeedMs);
	const FVector ToSun = DirectionTo(L.SunAzDeg, L.SunElevDeg, NorthYawOffsetDeg);
	const FVector ToMoon = DirectionTo(L.MoonAzDeg, L.MoonElevDeg, NorthYawOffsetDeg);
	V4(TEXT("SunDir"), ToSun.X, ToSun.Y, ToSun.Z, L.SunElevDeg);
	V4(TEXT("MoonDir"), ToMoon.X, ToMoon.Y, ToMoon.Z, L.MoonIlluminated);

	// the road's state by real altitude: eight bands of 500 m (0 .. 3,500), four to a vector, so a material interpolates by its own height
	HtsEnv::Surface B[8];
	for (int32 K = 0; K < 8; ++K) B[K] = W.SurfaceAt(K * 500.0);
	V4(TEXT("WetLow"), B[0].Wetness, B[1].Wetness, B[2].Wetness, B[3].Wetness);
	V4(TEXT("WetHigh"), B[4].Wetness, B[5].Wetness, B[6].Wetness, B[7].Wetness);
	V4(TEXT("PuddleLow"), B[0].Puddle, B[1].Puddle, B[2].Puddle, B[3].Puddle);
	V4(TEXT("PuddleHigh"), B[4].Puddle, B[5].Puddle, B[6].Puddle, B[7].Puddle);
	V4(TEXT("SnowLow"), B[0].SnowM, B[1].SnowM, B[2].SnowM, B[3].SnowM);
	V4(TEXT("SnowHigh"), B[4].SnowM, B[5].SnowM, B[6].SnowM, B[7].SnowM);
	V4(TEXT("IceLow"), B[0].Ice, B[1].Ice, B[2].Ice, B[3].Ice);
	V4(TEXT("IceHigh"), B[4].Ice, B[5].Ice, B[6].Ice, B[7].Ice);
	// the snow line: the lowest real altitude with 3 cm of snow (a very high number when there is none)
	double Line = 9000.0;
	for (int32 K = 0; K < 8; ++K)
		if (B[K].SnowM >= 0.03) { Line = K == 0 ? 0.0 : K * 500.0 - 500.0 * FMath::Clamp((B[K].SnowM - 0.03) / FMath::Max(1e-4, B[K].SnowM - B[K - 1].SnowM), 0.0, 1.0); break; }
	S(TEXT("SnowLineAltM"), Line);
}

#if !UE_BUILD_SHIPPING
#include "HAL/IConsoleManager.h"
namespace
{
	FAutoConsoleCommandWithWorldAndArgs GWxCloud(TEXT("hts.wx.cloud"), TEXT("hts.wx.cloud <coverage gain> [density gain] [layer thin km] [layer thick km]: tune the clouds of the weather sky (art direction while looking at a sky; not saved)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (!World) return;
			for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It)
			{
				if (Args.Num() > 0) It->CloudCoverageGain = FCString::Atof(*Args[0]);
				if (Args.Num() > 1) It->CloudDensityGain = FCString::Atof(*Args[1]);
				if (Args.Num() > 2) It->CloudLayerThinKm = FCString::Atof(*Args[2]);
				if (Args.Num() > 3) It->CloudLayerThickKm = FCString::Atof(*Args[3]);
				It->RefreshLook();
			}
		}));
}
#endif

#if !UE_BUILD_SHIPPING
namespace
{
	FAutoConsoleCommandWithWorldAndArgs GWxPpDebug(TEXT("hts.wx.ppdebug"), TEXT("hts.wx.ppdebug <0-3>: 0 off, 1 magenta tint where the weather post material runs, 2 stars on every pixel (sky-depth mask off), 3 scene depth as grey"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (!World) return;
			for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It) { It->DebugPpMode = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f; It->RefreshLook(); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxExposure(TEXT("hts.wx.exposure"), TEXT("hts.wx.exposure <minEV> [maxEV]: replace the auto exposure window (EV100); -100 = the weather core decides again"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (!World) return;
			for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It)
			{
				It->DebugExposureMinEV = Args.Num() > 0 ? FCString::Atof(*Args[0]) : -100.f;
				It->DebugExposureMaxEV = Args.Num() > 1 ? FCString::Atof(*Args[1]) : -100.f;
				It->RefreshLook();
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxCloudRaw(TEXT("hts.wx.cloudraw"), TEXT("hts.wx.cloudraw <coverage|-1> [density]: set the cloud material's Cloud_GlobalCoverage / Cloud_GlobalDensity directly (-1 = the weather decides again)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (!World) return;
			for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It)
			{
				It->DebugCloudCoverage = Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.f;
				It->DebugCloudDensity = Args.Num() > 1 ? FCString::Atof(*Args[1]) : -1.f;
				It->RefreshLook();
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxFogParam(TEXT("hts.wx.fogparam"), TEXT("hts.wx.fogparam <volumetric 0|1> [volumetric extinction scale] [fog density scale]: tune the fog of the weather sky (not saved)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (!World) return;
			for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It)
			{
				if (Args.Num() > 0) It->bVolumetricFog = FCString::Atoi(*Args[0]) != 0;
				if (Args.Num() > 1) It->VolumetricFogExtinctionScale = FCString::Atof(*Args[1]);
				if (Args.Num() > 2) It->FogDensityScale = FCString::Atof(*Args[2]);
				It->RefreshLook();
			}
		}));
}
#endif

FString AHtsSkyWeatherActor::DebugLine() const
{
	const FPostProcessSettings& S = PostProcess->Settings;
	const bool bMaterial = S.WeightedBlendables.Array.Num() > 0 && S.WeightedBlendables.Array[0].Object != nullptr;
	const float Weight = bMaterial ? S.WeightedBlendables.Array[0].Weight : -1.f;
	return FString::Printf(TEXT("sky: post material %s weight %.0f, collection %s | stars %.2f rain %.2f snow %.2f flash %.2f | EV %.1f window %.1f..%.1f | cloud %.2f | sun light %.0f lux, moon light %.4f lux (moon %.1f deg) | applies %u"),
		bMaterial ? TEXT("loaded") : TEXT("MISSING"), Weight, Collection.Get() ? TEXT("loaded") : TEXT("MISSING"), Applied.StarVisibility01, Applied.Rain01, Applied.Snow01, Applied.Lightning01,
		Applied.SuggestedEV100, S.AutoExposureMinBrightness, S.AutoExposureMaxBrightness, Applied.CloudCover, SunLight ? SunLight->Intensity : -1.f, MoonLight ? MoonLight->Intensity : -1.f, Applied.MoonElevDeg, ApplyCount);
}
