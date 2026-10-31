// Integration tests of the weather system in the real engine (Docs/WEATHER_SYSTEM.md section 7): a transient game world, the world subsystem, the sky actor with the engine's own components, the material
// parameter collection, the console commands, the events and the drive-args hook. The plain-C++ core has its own 104 tests (Tests/WorldCore, no editor).
// Run: UnrealEditor-Cmd <project> -ExecCmds="Automation RunTests Hts.Weather; Quit" -unattended -RenderOffScreen -NoSound -TestExit="Automation Test Queue Empty"
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HtsWeatherAssets.h"
#include "Factories/MaterialFactoryNew.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant4Vector.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialFunction.h"
#include "UObject/Package.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/Core/HtsEnvCollection.h"
#include "World/HtsSkyWeatherActor.h"
#include "World/HtsWorldStateSubsystem.h"

// The private test project has none of the game's data files, so other subsystems report their missing data as errors; they are not what is tested here.
// (Occurrences -1 = silently ignored, whether they occur or not: with 0 the engine REQUIRES one or more, so the tests failed in a project that has the data files.)
#define HTS_IGNORE_FOREIGN_DATA_ERRORS() AddExpectedError(TEXT("Data/Jobs/cargo.json"), EAutomationExpectedErrorFlags::Contains, -1); AddExpectedError(TEXT("Data/Ui/strings.json"), EAutomationExpectedErrorFlags::Contains, -1); AddExpectedError(TEXT("Data/World/world_map.json"), EAutomationExpectedErrorFlags::Contains, -1)

namespace
{
	/** A transient game world that has begun play, destroyed at the end of the scope. */
	struct FGameWorld
	{
		UWorld* World = nullptr;
		UGameInstance* Instance = nullptr;

		explicit FGameWorld(TFunction<void(UWorld&)> BeforeBegin = nullptr)
		{
			// a game instance that makes its own game world and world context, a game mode so that BeginPlay really starts the world (actors begin play and tick)
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
			World->SetGameMode(FURL());
			World->InitializeActorsForPlay(FURL());
			if (BeforeBegin) BeforeBegin(*World);
			World->BeginPlay();
		}
		~FGameWorld()
		{
			if (!World) return;
			for (TActorIterator<AActor> It(World); It; ++It) It->RouteEndPlay(EEndPlayReason::Quit);   // the world was played: end the play of its actors before the world goes (the engine warns otherwise)
			if (Instance) Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			if (Instance) Instance->RemoveFromRoot();
		}
		void Tick(int32 Frames, float Dt = 0.1f)
		{
			for (int32 I = 0; I < Frames; ++I) { ++GFrameCounter; World->Tick(LEVELTICK_All, Dt); }   // a frame of the engine: the tick scheduler works per frame number
		}
		UHtsWorldStateSubsystem* State() const { return UHtsWorldStateSubsystem::Get(World); }
		AHtsSkyWeatherActor* Sky() const
		{
			for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It) return *It;
			return nullptr;
		}
	};

	void EnsureAssets() { UHtsWeatherAssets::BuildWeatherAssets(false, false); }

	bool Near(double A, double B, double Eps) { return FMath::Abs(A - B) <= Eps; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherSkyDrivesComponents, "Hts.Weather.SkyDrivesTheEngineComponents", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherSkyDrivesComponents::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	EnsureAssets();
	FGameWorld G;
	UHtsWorldStateSubsystem* Sys = G.State();
	if (!TestNotNull(TEXT("the world has a world-state subsystem"), Sys)) return false;
	AHtsSkyWeatherActor* Sky = G.Sky();
	if (!TestNotNull(TEXT("a level without a sky actor gets one spawned"), Sky)) return false;
	TestTrue(TEXT("IsSkyEnabled"), Sys->IsSkyEnabled());
	for (int32 K = 0; K < 4; ++K) { const uint32 T0 = Sky->TickCount; G.Tick(1); TestTrue(*FString::Printf(TEXT("the sky actor ticks with every world tick (%u -> %u)"), T0, Sky->TickCount), Sky->TickCount == T0 + 1); }
	G.Tick(3);

	for (const TCHAR* Preset : { TEXT("ClearNoon"), TEXT("GoldenHour"), TEXT("MonsoonDusk"), TEXT("ValleyFogDawn"), TEXT("SnowPass"), TEXT("NightHeadlights"), TEXT("StormAfternoon"), TEXT("OvercastWet") })
	{
		TestTrue(*FString::Printf(TEXT("preset %s applies"), Preset), Sys->ApplyPresetByName(Preset));
		G.Tick(3);
		const HtsEnv::Look L = Sys->LookAt(FVector::ZeroVector);
		const HtsEnv::Look& A = Sky->LastLook();
		const FString Tag = Preset;
		TestTrue(*(Tag + TEXT(": the actor applied the look of the subsystem")), Near(A.SunElevDeg, L.SunElevDeg, 1e-6) && Near(A.CloudCover, L.CloudCover, 1e-6));

		// the sun light points down at the angle of the elevation (game axes)
		const double SinEl = -Sky->SunLight->GetForwardVector().Z;
		TestTrue(*(Tag + TEXT(": sun direction")), Near(SinEl, FMath::Sin(FMath::DegreesToRadians(L.SunElevDeg)), 0.01));
		const double Fade = FMath::SmoothStep(-20.0, -12.0, L.SunElevDeg);
		TestTrue(*(Tag + FString::Printf(TEXT(": sun intensity %.0f lux, expected %.0f"), Sky->SunLight->Intensity, L.SunTopLux * Fade)), Near(Sky->SunLight->Intensity, L.SunTopLux * Fade, FMath::Max(2.0, 0.01 * L.SunTopLux)));
		TestTrue(*(Tag + TEXT(": atmosphere light indices")), Sky->SunLight->GetAtmosphereSunLightIndex() == 0 && Sky->MoonLight->GetAtmosphereSunLightIndex() == 1);
		TestTrue(*(Tag + TEXT(": real-time sky light")), Sky->SkyLight->bRealTimeCapture);
		TestTrue(*(Tag + FString::Printf(TEXT(": night glow light %.6f lux, expected %.6f"), Sky->GlowLight->Intensity, L.GlowLux)), Near(Sky->GlowLight->Intensity, L.GlowLux * Sky->NightGlowScale, 1e-6) && !Sky->GlowLight->IsUsedAsAtmosphereSunLight() && Sky->GlowLight->GetForwardVector().Z < 0.f);   // an ordinary light from above (not an atmosphere light)

		// the post-process material (rain, snow, stars, flash) is loaded and switched on exactly when the look has something to draw; the one-line report (weather_log, hts.wx.report) says so
		{
			const FString Line = Sky->DebugLine();
			const bool bDraws = L.Rain01 > 0.003 || L.Snow01 > 0.003 || L.StarVisibility01 > 0.003 || L.Lightning01 > 0.003;
			TestTrue(*(Tag + TEXT(": the report says the post material is loaded: ") + Line), Line.Contains(TEXT("post material loaded")));
			TestTrue(*(Tag + TEXT(": the report's post weight follows what there is to draw: ") + Line), Line.Contains(bDraws ? TEXT("weight 1") : TEXT("weight 0")));
			TestTrue(*(Tag + TEXT(": the report sees the collection")), Line.Contains(TEXT("collection loaded")));
		}

		// clouds: the layer sits at the real cloud base / the map's vertical scale (the subsystem's: an unlisted test world gets 1 and a warning; Kumaon 10, the corridor 1)
		TestTrue(*(Tag + TEXT(": cloud layer bottom")), Near(Sky->Clouds->LayerBottomAltitude, L.CloudBaseM / static_cast<double>(Sys->GetAltitudeScale()) / 1000.0, 0.002));

		// the cloud material is not monotonic in its coverage parameter (1 = clear sky, 0 = broken cumulus, 0.4-0.5 = grey sheet): clear skies must read as clear, overcast as a sheet
		if (UMaterialInstanceDynamic* CloudMat = Sky->GetCloudMaterial())
		{
			float Cov = -1.f;
			if (CloudMat->GetScalarParameterValue(FName("Cloud_GlobalCoverage"), Cov))
			{
				TestTrue(*(Tag + FString::Printf(TEXT(": cloud material coverage %.2f in 0..1"), Cov)), Cov >= 0.f && Cov <= 1.f);
				if (L.CloudCover < 0.05) TestTrue(*(Tag + FString::Printf(TEXT(": a clear sky has material coverage %.2f near 1"), Cov)), Cov > 0.9f);
				if (L.CloudCover > 0.95) TestTrue(*(Tag + FString::Printf(TEXT(": an overcast sky has material coverage %.2f of a grey sheet"), Cov)), Cov > 0.3f && Cov < 0.55f);
			}
		}

		// fog: density = 14.42 x extinction at the camera
		const double ExpectedFog = FMath::Clamp(L.FogExtinctionPerM * 14.42 * Sky->FogDensityScale, 0.0, 6.0);
		TestTrue(*(Tag + FString::Printf(TEXT(": fog density %.4f, expected %.4f"), Sky->HeightFog->FogDensity, ExpectedFog)), Near(Sky->HeightFog->FogDensity, ExpectedFog, 0.002 + 0.01 * ExpectedFog));

		// exposure: the window follows the light of the moment
		{
			const double Widen = Sky->ExposureWindowEV / 1.5;   // the core window (1.5 EV by day, 10 EV down at night with the lights on) scaled by the actor property
			const double ExpectedMin = FMath::Clamp(L.SuggestedEV100 - (L.SuggestedEV100 - L.ExposureMinEV) * (L.bHeadlights ? 1.0 : Widen), -10.0, 20.0);   // the night window below the lit road is not stretched
			TestTrue(*(Tag + FString::Printf(TEXT(": exposure window min %.2f, expected %.2f"), Sky->PostProcess->Settings.AutoExposureMinBrightness, ExpectedMin)), Near(Sky->PostProcess->Settings.AutoExposureMinBrightness, ExpectedMin, 0.01) && Sky->PostProcess->Settings.AutoExposureMaxBrightness > Sky->PostProcess->Settings.AutoExposureMinBrightness);
			// 3 EV since 30 Oct (db25a217e, NightWindowBelowEV in HtsEnvState.cpp): at 5 every lit surface clipped, at 1 the cab and the road were black; the floor is EV -2
			if (L.bHeadlights && L.SuggestedEV100 < 1.01) TestTrue(*(Tag + FString::Printf(TEXT(": a dark night with the lights on: the window reaches 3 EV below the lit road (EV -2) and no further, min %.2f"), Sky->PostProcess->Settings.AutoExposureMinBrightness)), Sky->PostProcess->Settings.AutoExposureMinBrightness <= -1.5f && Sky->PostProcess->Settings.AutoExposureMinBrightness >= -2.5f);
			TestTrue(*(Tag + TEXT(": the sky's post process outranks the level's own PostProcessVolume (priority 0), which clamped the exposure to EV 10..16")), Sky->PostProcess->Priority >= 10.f);
		}

		// the collection the road materials read
		if (UMaterialParameterCollection* Mpc = Sky->Collection.Get())
		{
			UMaterialParameterCollectionInstance* I = G.World->GetParameterCollectionInstance(Mpc);
			float Wet = -1.f, Rain = -1.f, Stars = -1.f;
			TestTrue(TEXT("collection has Wetness"), I && I->GetScalarParameterValue(FName("Wetness"), Wet));
			I->GetScalarParameterValue(FName("Rain01"), Rain);
			I->GetScalarParameterValue(FName("StarVisibility"), Stars);
			TestTrue(*(Tag + TEXT(": Wetness in the collection")), Near(Wet, L.Wetness, 0.01));
			TestTrue(*(Tag + TEXT(": Rain01 in the collection")), Near(Rain, L.Rain01, 0.01));
			TestTrue(*(Tag + TEXT(": StarVisibility in the collection")), Near(Stars, L.StarVisibility01, 0.01));
		}
		else AddError(TEXT("MPC_HTS_Weather could not be loaded"));
	}

	// what the presets mean in the engine
	Sys->ApplyPresetByName(TEXT("NightHeadlights"));
	G.Tick(3);
	TestTrue(TEXT("night: the sun light is off and the moon light is not negative"), Sky->SunLight->Intensity < 1.f && Sky->MoonLight->Intensity >= 0.f);
	Sys->ApplyPresetByName(TEXT("ValleyFogDawn"));
	G.Tick(3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherOldSkyHidden, "Hts.Weather.OldSkyActorsAreHiddenAndGiveBack", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherOldSkyHidden::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	ADirectionalLight* OldSun = nullptr;
	AExponentialHeightFog* OldFog = nullptr;
	FGameWorld G([&](UWorld& W) {
		OldSun = W.SpawnActor<ADirectionalLight>();
		OldFog = W.SpawnActor<AExponentialHeightFog>();
	});
	if (!TestNotNull(TEXT("old sun"), OldSun) || !TestNotNull(TEXT("old fog"), OldFog)) return false;
	TestTrue(TEXT("the old sun is hidden while the weather sky plays"), OldSun->IsHidden() && !OldSun->GetLightComponent()->IsVisible());
	TestTrue(TEXT("the old fog is hidden"), OldFog->IsHidden());
	UHtsWorldStateSubsystem* Sys = G.State();
	Sys->SetSkyEnabled(false);
	G.Tick(2);
	TestTrue(TEXT("sky actor is gone"), !Sys->IsSkyEnabled() && G.Sky() == nullptr);
	TestTrue(TEXT("the old sun is back"), !OldSun->IsHidden() && OldSun->GetLightComponent()->IsVisible());
	Sys->SetSkyEnabled(true);
	G.Tick(2);
	TestTrue(TEXT("sky actor is back and hides the old sun again"), Sys->IsSkyEnabled() && OldSun->IsHidden());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherConsole, "Hts.Weather.ConsoleCommandsDriveTheState", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherConsole::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	FGameWorld G;
	UHtsWorldStateSubsystem* Sys = G.State();
	if (!TestNotNull(TEXT("subsystem"), Sys)) return false;
	GEngine->Exec(G.World, TEXT("hts.wx.preset SnowPass"));
	TestTrue(TEXT("preset freezes the clock"), !Sys->IsClockRunning());
	TestTrue(TEXT("snow pass is January"), Sys->GetSummary(FVector::ZeroVector).Contains(TEXT("2026-01-")));
	GEngine->Exec(G.World, TEXT("hts.wx.preset NoSuchLook"));   // must not crash
	GEngine->Exec(G.World, TEXT("hts.wx.date 2026 7 20 15"));
	TestTrue(TEXT("date and hour"), Sys->GetSummary(FVector::ZeroVector).Contains(TEXT("2026-07-20 15:00")) && Near(Sys->GetTimeOfDayHours(), 15.0, 0.01));
	GEngine->Exec(G.World, TEXT("hts.wx.regime Storm 1"));
	TestTrue(TEXT("forced storm"), Sys->GetSummary(FVector::ZeroVector).Contains(TEXT("| Storm |")));
	GEngine->Exec(G.World, TEXT("hts.wx.regime Banana"));
	TestTrue(TEXT("a wrong regime changes nothing"), Sys->GetSummary(FVector::ZeroVector).Contains(TEXT("| Storm |")));
	GEngine->Exec(G.World, TEXT("hts.wx.auto"));
	TestTrue(TEXT("released"), !Sys->State().GetOverrides().bRegime);
	GEngine->Exec(G.World, TEXT("hts.wx.speed 600"));
	TestTrue(TEXT("speed runs the clock"), Sys->IsClockRunning() && Near(Sys->State().GetConfig().TimeScale, 600.0, 1e-6));
	const double Before = Sys->State().GetClock().AbsSeconds();
	G.Tick(20, 0.1f);   // two real seconds at 600x: twenty game minutes
	TestTrue(TEXT("the clock moved by the time scale"), Near(Sys->State().GetClock().AbsSeconds() - Before, 1200.0, 61.0));
	GEngine->Exec(G.World, TEXT("hts.wx.freeze 1"));
	const double Frozen = Sys->State().GetClock().AbsSeconds();
	G.Tick(10);
	TestTrue(TEXT("frozen"), Near(Sys->State().GetClock().AbsSeconds(), Frozen, 1e-9));
	GEngine->Exec(G.World, TEXT("hts.wx.seed 77"));
	GEngine->Exec(G.World, TEXT("hts.wx.cold -8"));
	GEngine->Exec(G.World, TEXT("hts.wx.fog 1"));
	GEngine->Exec(G.World, TEXT("hts.wx.report"));
	TestTrue(TEXT("overrides arrived"), Near(Sys->State().GetOverrides().TempOffsetC, -8.0, 1e-9) && Near(Sys->State().GetOverrides().FogBias, 1.0, 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherEventsAndSamples, "Hts.Weather.EventsAndSamplesReachTheConsumers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherEventsAndSamples::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	FGameWorld G;
	UHtsWorldStateSubsystem* Sys = G.State();
	if (!TestNotNull(TEXT("subsystem"), Sys)) return false;
	int32 RainStarts = 0, Thunders = 0, Flashes = 0;
	Sys->OnEvent.AddLambda([&](const HtsEnv::Event& E) {
		if (E.What == HtsEnv::Event::Kind::RainStart) ++RainStarts;
		if (E.What == HtsEnv::Event::Kind::Thunder) ++Thunders;
		if (E.What == HtsEnv::Event::Kind::Lightning) ++Flashes;
	});
	Sys->SetDateAndHour(2026, 7, 20, 16.f);
	Sys->ForceRegimeByName(TEXT("Clear"));
	Sys->SetClockRunning(true);
	Sys->SetTimeScaleX(1.f);
	G.Tick(5);
	Sys->ForceRegimeByName(TEXT("Storm"), 0.8f);
	G.Tick(300, 0.5f);   // two and a half minutes of a storm
	TestTrue(TEXT("rain start reached the listener"), RainStarts >= 1);
	TestTrue(TEXT("lightning flashes reached the listener"), Flashes >= 1);
	TestTrue(TEXT("thunder follows its flash later (not more than the flashes)"), Thunders <= Flashes);

	// a sample by value at two heights of the same place
	const HtsEnv::Sample Low = Sys->SampleAt(FVector(0, 0, 5000));     // 50 m game = 500 m real
	const HtsEnv::Sample High = Sys->SampleAt(FVector(0, 0, 200000));   // 2000 m game = 20,000 real? no: 200000 cm = 2000 m game; the map's tops are 300 m game
	TestTrue(TEXT("the lower place is warmer"), Low.TempC > High.TempC);
	TestTrue(TEXT("rain at the place"), Low.RainMmH > 0.5);
	TestTrue(TEXT("grip scale from the wet road"), Low.GripScale < 0.9 && Low.GripScale >= 0.05);
	const HtsEnv::Sample Tunnel = Sys->SampleAt(FVector(0, 0, 5000), true);
	TestTrue(TEXT("no rain in a tunnel"), Tunnel.RainMmH == 0.0);
	TestTrue(TEXT("summary line"), Sys->GetSummary(FVector(0, 0, 5000)).Contains(TEXT("Storm")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherDriveArgsHook, "Hts.Weather.DriveArgsWxRowsRunAsConsoleCommands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherDriveArgsHook::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	const FString File = FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json");
	FString Old;
	const bool bHadOld = FFileHelper::LoadFileToString(Old, *File);
	FFileHelper::SaveStringToFile(TEXT("{\"wx\": [[0.5, \"hts.wx.preset MonsoonDusk\"], [2.0, \"hts.wx.preset ClearNoon\"]]}"), *File);
	{
		FGameWorld G;
		UHtsWorldStateSubsystem* Sys = G.State();
		if (TestNotNull(TEXT("subsystem"), Sys))
		{
			G.Tick(3, 0.1f);   // 0.3 s: nothing yet
			TestTrue(TEXT("before the first row the start state"), Sys->State().GetOverrides().bRegime == false);
			G.Tick(5, 0.1f);   // 0.8 s: the first row ran
			TestTrue(TEXT("first row: monsoon dusk (rain forced)"), Sys->State().GetOverrides().bRegime && Sys->State().GetOverrides().Forced == HtsEnv::Regime::Rain);
			G.Tick(15, 0.1f);  // 2.3 s: the second row
			TestTrue(TEXT("second row: clear noon (clear forced)"), Sys->State().GetOverrides().Forced == HtsEnv::Regime::Clear);
		}
	}
	if (bHadOld) FFileHelper::SaveStringToFile(Old, *File); else IFileManager::Get().Delete(*File);
	return true;
}

// The recorded run: a drive-args file with the keys weather_preset, time_of_day_hours, weather_seed, weather_log, weather_sky sets the weather before the first frame (no console needed)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherDriveArgsKeys, "Hts.Weather.DriveArgsKeysSetTheWeatherAtStart", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherDriveArgsKeys::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	const FString File = FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json");
	FString Old;
	const bool bHadOld = FFileHelper::LoadFileToString(Old, *File);
	auto Run = [&](const TCHAR* Json, TFunction<void(FGameWorld&, UHtsWorldStateSubsystem&)> Check)
	{
		FFileHelper::SaveStringToFile(Json, *File);
		{
			FGameWorld G;
			UHtsWorldStateSubsystem* Sys = G.State();
			if (TestNotNull(*FString::Printf(TEXT("subsystem for %s"), Json), Sys)) Check(G, *Sys);
		}
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);   // a destroyed test world must be gone before the next one starts: the Water plugin keeps pointers to worlds it has seen
	};

	// the four keys of the brief: preset (snake case is fine), hour, seed, log
	Run(TEXT("{\"weather_preset\": \"monsoon_dusk\", \"time_of_day_hours\": 17.5, \"weather_seed\": 12345, \"weather_log\": true}"), [&](FGameWorld& G, UHtsWorldStateSubsystem& S) {
		TestTrue(TEXT("seed 12345 from the file"), S.Seed == 12345);
		TestTrue(TEXT("preset monsoon dusk: rain forced and the clock frozen"), S.State().GetOverrides().bRegime && S.State().GetOverrides().Forced == HtsEnv::Regime::Rain && !S.IsClockRunning());
		TestTrue(*FString::Printf(TEXT("the hour of the file (17.5), got %.2f"), S.GetTimeOfDayHours()), Near(S.GetTimeOfDayHours(), 17.5, 0.01));
		TestTrue(TEXT("the sky was spawned"), G.Sky() != nullptr);
		G.Tick(105, 0.1f);   // 10.5 s: the log wrote its first line
		TestTrue(*FString::Printf(TEXT("weather_log wrote %d line(s) in 10.5 s, wanted exactly 1"), S.GetWeatherLogCount()), S.GetWeatherLogCount() == 1);
		TestTrue(TEXT("the hour stands (frozen)"), Near(S.GetTimeOfDayHours(), 17.5, 0.01));
	});
	// no log key: no log line; an hour alone leaves the clock running
	Run(TEXT("{\"time_of_day_hours\": 6.25}"), [&](FGameWorld& G, UHtsWorldStateSubsystem& S) {
		TestTrue(TEXT("hour alone: clock keeps running"), S.IsClockRunning() && Near(S.GetTimeOfDayHours(), 6.25, 0.01));
		G.Tick(105, 0.1f);
		TestTrue(TEXT("no weather_log key, no log line"), S.GetWeatherLogCount() == 0);
	});
	// weather_sky false: the baseline run without our sky
	Run(TEXT("{\"weather_sky\": false, \"weather_preset\": \"clear_noon\"}"), [&](FGameWorld& G, UHtsWorldStateSubsystem& S) {
		G.Tick(3);
		TestTrue(TEXT("weather_sky false: no sky actor"), G.Sky() == nullptr && !S.IsSkyEnabled());
	});
	// break it: wrong types, unknown names, absurd numbers, empty and broken files: nothing crashes, the state stays finite and sane
	const TCHAR* Hostile[] = {
		TEXT("{\"weather_preset\": 5, \"time_of_day_hours\": \"noon\", \"weather_seed\": \"abc\", \"weather_log\": \"yes\"}"),
		TEXT("{\"weather_preset\": \"NoSuchLook\", \"time_of_day_hours\": 1e30, \"weather_seed\": 1e30}"),
		TEXT("{\"weather_preset\": \"\", \"time_of_day_hours\": -7, \"weather_seed\": -1}"),
		TEXT("{\"weather_preset\": null, \"time_of_day_hours\": null, \"weather_seed\": null, \"weather_log\": null, \"weather_sky\": null}"),
		TEXT("{\"weather_preset\": [\"a\"], \"time_of_day_hours\": [1], \"weather_seed\": {\"a\": 1}}"),
		TEXT("{\"time_of_day_hours\": 99999}"), TEXT("{broken json"), TEXT(""), TEXT("[]") };
	for (const TCHAR* Json : Hostile)
	{
		Run(Json, [&](FGameWorld& G, UHtsWorldStateSubsystem& S) {
			G.Tick(105, 0.1f);
			const HtsEnv::Sample P = S.SampleAt(FVector(0, 0, 5000));
			TestTrue(*FString::Printf(TEXT("hostile args %s: finite sample, hour in 0..24"), Json), FMath::IsFinite(P.TempC) && FMath::IsFinite(P.GripScale) && S.GetTimeOfDayHours() >= 0.f && S.GetTimeOfDayHours() <= 24.f);
		});
	}
	if (bHadOld) FFileHelper::SaveStringToFile(Old, *File); else IFileManager::Get().Delete(*File);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherHostile, "Hts.Weather.HostileInputsNeverCrash", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherHostile::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	FGameWorld G;
	UHtsWorldStateSubsystem* Sys = G.State();
	if (!TestNotNull(TEXT("subsystem"), Sys)) return false;
	const TCHAR* Commands[] = { TEXT("hts.wx.time nan"), TEXT("hts.wx.time 1e30"), TEXT("hts.wx.time -5"), TEXT("hts.wx.time"), TEXT("hts.wx.date 99999 99 99 99"), TEXT("hts.wx.date 2026"), TEXT("hts.wx.date -1 -1 -1 -1"),
		TEXT("hts.wx.speed -1"), TEXT("hts.wx.speed 1e30"), TEXT("hts.wx.speed nan"), TEXT("hts.wx.seed 99999999999"), TEXT("hts.wx.seed -1"), TEXT("hts.wx.cold nan"), TEXT("hts.wx.cold 1e30"), TEXT("hts.wx.fog -9"),
		TEXT("hts.wx.regime Storm nan"), TEXT("hts.wx.regime"), TEXT("hts.wx.preset"), TEXT("hts.wx.sky"), TEXT("hts.wx.sky 7"), TEXT("hts.wx.freeze nan"), TEXT("hts.wx.report") };
	for (const TCHAR* Cmd : Commands)
	{
		GEngine->Exec(G.World, Cmd);
		G.Tick(2);
		const HtsEnv::Sample S = Sys->SampleAt(FVector(1e12, -1e12, 1e9));
		TestTrue(*FString::Printf(TEXT("after \"%s\" the sample is finite"), Cmd), FMath::IsFinite(S.TempC) && FMath::IsFinite(S.GripScale) && FMath::IsFinite(S.VisibilityM) && FMath::IsFinite(S.WindX) && S.GripScale >= 0.05);
	}
	for (int32 K = 0; K < 10; ++K)   // the sky on and off ten times with frames in between: no name clash, no leftover actor, no crash
	{
		Sys->SetSkyEnabled(false); G.Tick(1);
		TestTrue(TEXT("sky off"), G.Sky() == nullptr);
		Sys->SetSkyEnabled(true); G.Tick(1);
		TestTrue(TEXT("sky on"), G.Sky() != nullptr);
	}
	int32 Count = 0;
	for (TActorIterator<AHtsSkyWeatherActor> It(G.World); It; ++It) ++Count;
	TestEqual(TEXT("exactly one sky actor"), Count, 1);
	if (AHtsSkyWeatherActor* Sky = G.Sky())
	{
		Sky->Collection = nullptr;      // no collection, no post-process material: the sky must still run
		Sky->PostMaterial = nullptr;
		Sky->bDriveFromProperties = true;
		Sky->Year = 99999; Sky->Month = 77; Sky->Day = -4; Sky->TimeOfDayHours = 1e9f; Sky->RainScale = 1e9f; Sky->WindScale = -3.f; Sky->TemperatureOffsetC = 1e9f;
		G.Tick(3);
		TestTrue(TEXT("the sky survives hostile properties"), FMath::IsFinite(static_cast<float>(Sky->LastLook().SunElevDeg)) && FMath::IsFinite(static_cast<float>(Sky->LastLook().SuggestedEV100)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherAuthoredStart, "Hts.Weather.LevelAuthoredStartState", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherAuthoredStart::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	AHtsSkyWeatherActor* Authored = nullptr;
	FGameWorld G([&](UWorld& W) {
		Authored = W.SpawnActor<AHtsSkyWeatherActor>();
		if (Authored)
		{
			Authored->bAuthorStartState = true;
			Authored->Preset = EHtsWeatherPreset::MonsoonDusk;
			Authored->WeatherSeed = 4242;
		}
	});
	UHtsWorldStateSubsystem* Sys = G.State();
	if (!TestNotNull(TEXT("subsystem"), Sys) || !TestNotNull(TEXT("authored actor"), Authored)) return false;
	G.Tick(3);
	int32 Count = 0;
	for (TActorIterator<AHtsSkyWeatherActor> It(G.World); It; ++It) ++Count;
	TestEqual(TEXT("a level that has its own sky actor gets no second one"), Count, 1);
	TestTrue(TEXT("the authored start state reached the world: monsoon dusk (rain forced, clock frozen)"), Sys->State().GetOverrides().bRegime && Sys->State().GetOverrides().Forced == HtsEnv::Regime::Rain && !Sys->IsClockRunning());
	TestEqual(TEXT("the authored seed"), static_cast<int32>(Sys->State().GetConfig().Seed), 4242);
	TestTrue(TEXT("the authored actor applied the look"), Authored->ApplyCount >= 1 && Authored->LastLook().RainMmH > 3.0);
	return true;
}


// The road / ground / rock hook-up: UHtsWeatherAssets::HookWeatherSurface puts MF_HTS_WeatherSurface between a material's base colour / roughness and its outputs, by code (no clicking, no Python)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherHookSurface, "Hts.Weather.SurfaceHookUpConnectsAnyMaterial", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherHookSurface::RunTest(const FString& Parameters)
{
	EnsureAssets();
	auto Make = [](bool bBase, bool bRough) {
		UMaterial* M = Cast<UMaterial>(NewObject<UMaterialFactoryNew>()->FactoryCreateNew(UMaterial::StaticClass(), GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UMaterial::StaticClass(), TEXT("HookTest")), RF_Transient, nullptr, GWarn));   // as the editor makes a new material
		if (bBase)
		{
			UMaterialExpression* Base = UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionConstant4Vector::StaticClass(), -600, 0);
			Cast<UMaterialExpressionConstant4Vector>(Base)->Constant = FLinearColor(0.2f, 0.18f, 0.15f, 1.f);
			UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT("RGB"), MP_BaseColor);
		}
		if (bRough)
		{
			UMaterialExpression* Rough = UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionScalarParameter::StaticClass(), -600, 200);
			Cast<UMaterialExpressionScalarParameter>(Rough)->ParameterName = TEXT("Rough");
			Cast<UMaterialExpressionScalarParameter>(Rough)->DefaultValue = 0.6f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Rough, FString(), MP_Roughness);
		}
		return M;
	};
	auto CallOf = [](UMaterial* M, EMaterialProperty P) { return Cast<UMaterialExpressionMaterialFunctionCall>(UMaterialEditingLibrary::GetMaterialPropertyInputNode(M, P)); };
	// the shader compile is checked only where shaders compile: under -nullrhi a material has no resource ("no material resource to check", the same on
	// 30 Oct and 31 Oct); the hook-up of the assets themselves is compile-checked by hts.wx.buildassets / hooksurface in an editor with a renderer
	const bool bCompiles = FApp::CanEverRender();
	auto CompiledClean = [bCompiles](const FString& Report) { return !bCompiles || Report.Contains(TEXT("0 shader compile errors")); };

	// 1. a normal material: both outputs go through the function, fed by what fed them before
	UMaterial* A = Make(true, true);
	UMaterialExpression* BaseBefore = UMaterialEditingLibrary::GetMaterialPropertyInputNode(A, MP_BaseColor);
	UMaterialExpression* RoughBefore = UMaterialEditingLibrary::GetMaterialPropertyInputNode(A, MP_Roughness);
	FString R = UHtsWeatherAssets::HookWeatherSurface(A, false, true);
	TestTrue(*(TEXT("report says hooked: ") + R), R.Contains(TEXT("hooked")) && !R.Contains(TEXT("already")) && CompiledClean(R));
	UMaterialExpressionMaterialFunctionCall* CB = CallOf(A, MP_BaseColor);
	UMaterialExpressionMaterialFunctionCall* CR = CallOf(A, MP_Roughness);
	// 31 Oct (head's (C)): the empty Specular pin is fed water's F0 where wet (the function's Specular output, HtsEnv::WaterF0)
	TestTrue(*(TEXT("the Specular pin comes from the same call: ") + R), CallOf(A, MP_Specular) != nullptr && CallOf(A, MP_Specular) == CB && R.Contains(TEXT("Specular fed")));
	if (TestNotNull(TEXT("base colour now comes from a function call"), CB) && TestNotNull(TEXT("roughness now comes from a function call"), CR))
	{
		TestTrue(TEXT("both outputs of ONE call"), CB == CR);
		TestTrue(TEXT("the call is MF_HTS_WeatherSurface"), CB->MaterialFunction && CB->MaterialFunction->GetName() == TEXT("MF_HTS_WeatherSurface"));
		TestTrue(TEXT("the call's colour input is the old colour source"), CB->FunctionInputs.Num() >= 2 && CB->FunctionInputs[0].Input.Expression == BaseBefore);
		TestTrue(TEXT("the call's roughness input is the old roughness source"), CB->FunctionInputs.Num() >= 2 && CB->FunctionInputs[1].Input.Expression == RoughBefore);
	}
	TestTrue(TEXT("IsWeatherSurfaceHooked"), UHtsWeatherAssets::IsWeatherSurfaceHooked(A));

	// 2. twice: nothing piles up
	const int32 Count = A->GetExpressions().Num();
	R = UHtsWeatherAssets::HookWeatherSurface(A, false, false);
	TestTrue(*(TEXT("second hook is a no-op: ") + R), R.Contains(TEXT("already")) && A->GetExpressions().Num() == Count);

	// 3. no base colour connected (a pure Substrate material, an empty one): refused, unchanged
	UMaterial* Empty = Make(false, true);
	R = UHtsWeatherAssets::HookWeatherSurface(Empty, false, false);
	TestTrue(*(TEXT("no base colour: refused: ") + R), R.Contains(TEXT("not hooked")) && !UHtsWeatherAssets::IsWeatherSurfaceHooked(Empty) && CallOf(Empty, MP_Roughness) == nullptr);

	// 4. no roughness connected: a default roughness is made and the material still compiles
	UMaterial* NoRough = Make(true, false);
	R = UHtsWeatherAssets::HookWeatherSurface(NoRough, false, true);
	TestTrue(*(TEXT("no roughness: hooked with a default: ") + R), R.Contains(TEXT("hooked")) && CompiledClean(R) && CallOf(NoRough, MP_Roughness) != nullptr);

	// 5. hostile: nothing at all, and a material the function was removed from
	R = UHtsWeatherAssets::HookWeatherSurface(nullptr, false, false);
	TestTrue(*(TEXT("null material: ") + R), R.Contains(TEXT("not hooked")));
	TestFalse(TEXT("IsWeatherSurfaceHooked(nullptr)"), UHtsWeatherAssets::IsWeatherSurfaceHooked(nullptr));
	R = UHtsWeatherAssets::HookWeatherSurfaceByPath(TEXT("/Game/NoSuchFolder/NoSuchMaterial"), false);
	TestTrue(*(TEXT("unknown path: ") + R), R.Contains(TEXT("not hooked")));
	R = UHtsWeatherAssets::HookWeatherSurfaceByPath(FString(), false);
	TestTrue(*(TEXT("empty path: ") + R), R.Contains(TEXT("not hooked")));
	R = UHtsWeatherAssets::HookWeatherSurfaceByPath(TEXT("/Game/HimalayanTruckSim/Materials/Weather/M_HTS_WeatherSurfaceTest"), false);
	TestTrue(*(TEXT("the weather test material is already hooked: ") + R), R.Contains(TEXT("already")));
	R = UHtsWeatherAssets::HookRoadAndGround(false);   // the real project materials are not in the private test project: no crash, one line each
	TestTrue(*(TEXT("road and ground report names both materials: ") + R), R.Contains(TEXT("M_HTS_Road")) && R.Contains(TEXT("M_HTS_LandscapeAuto")));

	// 6. natural ground (31 Oct, visual review image 9): the call's Ground input gets a constant 1 (no puddles, the ground's roughness floor), on a new hook
	// and on a material that is already hooked; a road hook leaves Ground open (the function's default 0)
	auto GroundOf = [](UMaterialExpressionMaterialFunctionCall* C) -> const UMaterialExpressionConstant* {
		if (!C) return nullptr;
		for (const FFunctionExpressionInput& In : C->FunctionInputs)
			if (In.ExpressionInput && In.ExpressionInput->InputName == TEXT("Ground")) return Cast<UMaterialExpressionConstant>(In.Input.Expression);
		return nullptr; };
	TestNull(TEXT("a road hook leaves Ground open"), GroundOf(CallOf(A, MP_BaseColor)));
	UMaterial* G = Make(true, true);
	R = UHtsWeatherAssets::HookWeatherSurface(G, false, true, true);
	const UMaterialExpressionConstant* G1 = GroundOf(CallOf(G, MP_BaseColor));
	TestTrue(*(TEXT("a ground hook feeds Ground a constant 1: ") + R), G1 && G1->R == 1.f && CompiledClean(R));
	const int32 Before = A->GetExpressions().Num();
	R = UHtsWeatherAssets::HookWeatherSurface(A, false, true, true);
	const UMaterialExpressionConstant* A1 = GroundOf(CallOf(A, MP_BaseColor));
	TestTrue(*(TEXT("an existing hook becomes ground: ") + R), A1 && A1->R == 1.f && A->GetExpressions().Num() == Before + 1 && R.Contains(TEXT("ground")));
	R = UHtsWeatherAssets::HookWeatherSurface(A, false, false, true);
	TestTrue(*(TEXT("ground twice is a no-op: ") + R), R.Contains(TEXT("already")) && A->GetExpressions().Num() == Before + 1);
	return true;
}


// REGRESSION of 28 Oct: rebuilding MF_HTS_WeatherSurface gave its inputs new random GUIDs and every material that called it lost its connections (the day road went flat dark grey, the paint gone). The function's inputs and
// outputs now keep fixed GUIDs: a rebuild, any number of times, leaves a hooked material connected.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherRebuildKeepsHook, "Hts.Weather.RebuildingTheFunctionKeepsHookedMaterialsConnected", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherRebuildKeepsHook::RunTest(const FString& Parameters)
{
	EnsureAssets();
	UHtsWeatherAssets::BuildWeatherAssets(true, false);   // start from a freshly built function: the saved one may predate the fixed ids
	UMaterial* M = Cast<UMaterial>(NewObject<UMaterialFactoryNew>()->FactoryCreateNew(UMaterial::StaticClass(), GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UMaterial::StaticClass(), TEXT("RebuildHookTest")), RF_Transient, nullptr, GWarn));
	if (!TestNotNull(TEXT("material"), M)) return false;
	UMaterialExpression* Base = UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionConstant4Vector::StaticClass(), -600, 0);
	UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT("RGB"), MP_BaseColor);
	UMaterialExpression* Rough = UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionScalarParameter::StaticClass(), -600, 200);
	UMaterialEditingLibrary::ConnectMaterialProperty(Rough, FString(), MP_Roughness);
	const FString R = UHtsWeatherAssets::HookWeatherSurface(M, false, false);
	TestTrue(*(TEXT("hooked: ") + R), R.Contains(TEXT("hooked")));
	UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(UMaterialEditingLibrary::GetMaterialPropertyInputNode(M, MP_BaseColor));
	if (!TestNotNull(TEXT("the call node"), Call)) return false;
	// a hook whose connections were cut (the function was rebuilt under it, or a load dropped them) is BROKEN, never "already hooked": the script that hooks the road must fail loudly then
	TestTrue(TEXT("a healthy hook reports as connected"), UHtsWeatherAssets::IsWeatherSurfaceConnected(M));
	UMaterialExpression* CutBase = Call->FunctionInputs[0].Input.Expression;
	Call->FunctionInputs[0].Input.Expression = nullptr;
	const FString Broken = UHtsWeatherAssets::HookWeatherSurface(M, false, false);
	TestTrue(*(TEXT("a cut colour input is reported BROKEN: ") + Broken), Broken.Contains(TEXT("BROKEN")) && !Broken.Contains(TEXT("already")) && !UHtsWeatherAssets::IsWeatherSurfaceConnected(M));
	Call->FunctionInputs[0].Input.Expression = CutBase;
	TestTrue(TEXT("connected again after the repair"), UHtsWeatherAssets::IsWeatherSurfaceConnected(M));

	UMaterialFunction* F = LoadObject<UMaterialFunction>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Weather/MF_HTS_WeatherSurface.MF_HTS_WeatherSurface"));
	if (!TestNotNull(TEXT("the function"), F)) return false;
	auto InputId = [&](const TCHAR* Name) { for (const TObjectPtr<UMaterialExpression>& E : F->GetExpressions()) if (const UMaterialExpressionFunctionInput* In = Cast<UMaterialExpressionFunctionInput>(E.Get())) if (In->InputName == FName(Name)) return In->Id; return FGuid(); };
	auto OutputId = [&](const TCHAR* Name) { for (const TObjectPtr<UMaterialExpression>& E : F->GetExpressions()) if (const UMaterialExpressionFunctionOutput* Out = Cast<UMaterialExpressionFunctionOutput>(E.Get())) if (Out->OutputName == FName(Name)) return Out->Id; return FGuid(); };
	// the ids the material stored when it was hooked are the key the engine uses to find the inputs again when it loads
	TestTrue(TEXT("the hooked call stores the id of the colour input"), Call->FunctionInputs.Num() >= 2 && Call->FunctionInputs[0].ExpressionInputId == InputId(TEXT("BaseColor")) && InputId(TEXT("BaseColor")).IsValid());
	TestTrue(TEXT("the hooked call stores the id of the roughness input"), Call->FunctionInputs.Num() >= 2 && Call->FunctionInputs[1].ExpressionInputId == InputId(TEXT("Roughness")) && InputId(TEXT("Roughness")).IsValid());
	const FGuid Ids[4] = { InputId(TEXT("BaseColor")), InputId(TEXT("Roughness")), OutputId(TEXT("BaseColor")), OutputId(TEXT("Roughness")) };
	for (int32 Round = 1; Round <= 2; ++Round)
	{
		UHtsWeatherAssets::BuildWeatherAssets(true, false);   // the function is deleted and built again, in place
		F = LoadObject<UMaterialFunction>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Weather/MF_HTS_WeatherSurface.MF_HTS_WeatherSurface"));
		if (!TestNotNull(TEXT("the function after the rebuild"), F)) return false;
		TestTrue(*FString::Printf(TEXT("rebuild %d: the colour input keeps its id"), Round), InputId(TEXT("BaseColor")) == Ids[0]);
		TestTrue(*FString::Printf(TEXT("rebuild %d: the roughness input keeps its id"), Round), InputId(TEXT("Roughness")) == Ids[1]);
		TestTrue(*FString::Printf(TEXT("rebuild %d: the colour output keeps its id"), Round), OutputId(TEXT("BaseColor")) == Ids[2] && Ids[2].IsValid());
		TestTrue(*FString::Printf(TEXT("rebuild %d: the roughness output keeps its id"), Round), OutputId(TEXT("Roughness")) == Ids[3] && Ids[3].IsValid());
	}
	return true;
}

// The post-process debug switch (hts.wx.ppdebug 0-3) reaches the material through the collection and cannot be set out of range
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherPpDebug, "Hts.Weather.PostDebugSwitchReachesTheCollection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherPpDebug::RunTest(const FString& Parameters)
{
	EnsureAssets();
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	FGameWorld G;
	AHtsSkyWeatherActor* Sky = G.Sky();
	if (!TestNotNull(TEXT("sky actor"), Sky) || !TestNotNull(TEXT("collection"), Sky->Collection.Get())) return false;
	auto Read = [&]() { float V = -99.f; G.Tick(2); UMaterialParameterCollectionInstance* I = G.World->GetParameterCollectionInstance(Sky->Collection.Get()); if (!I || !I->GetScalarParameterValue(FName("PpDebug"), V)) V = -77.f; return V; };
	TestTrue(*FString::Printf(TEXT("default mode 0, got %.1f"), Read()), Near(Read(), 0.0, 1e-6));
	const TCHAR* Cases[][2] = { { TEXT("hts.wx.ppdebug 1"), TEXT("1") }, { TEXT("hts.wx.ppdebug 2"), TEXT("2") }, { TEXT("hts.wx.ppdebug 3"), TEXT("3") }, { TEXT("hts.wx.ppdebug 9"), TEXT("3") }, { TEXT("hts.wx.ppdebug -4"), TEXT("0") },
		{ TEXT("hts.wx.ppdebug nan"), TEXT("0") }, { TEXT("hts.wx.ppdebug 2.4"), TEXT("2") }, { TEXT("hts.wx.ppdebug"), TEXT("0") }, { TEXT("hts.wx.ppdebug 1e30"), TEXT("3") } };
	for (const TCHAR* const* C : Cases)
	{
		GEngine->Exec(G.World, C[0]);
		const float V = Read();
		TestTrue(*FString::Printf(TEXT("%s gives mode %s, got %.1f"), C[0], C[1], V), Near(V, FCString::Atof(C[1]), 1e-6));
	}
	GEngine->Exec(G.World, TEXT("hts.wx.ppdebug 0"));
	return true;
}

// The project must CONTAIN the weather assets: without them the sky plays with no rain, no stars, no wet roads and only a log warning (the night pictures of 27 Oct had no rain streaks for this reason). This test does not build
// them (EnsureAssets): it is red in a project where hts.wx.buildassets was never run and committed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherAssetsInProject, "Hts.Weather.ProjectContainsTheWeatherAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherAssetsInProject::RunTest(const FString& Parameters)
{
	const TCHAR* Assets[] = { TEXT("/Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather.MPC_HTS_Weather"), TEXT("/Game/HimalayanTruckSim/Materials/Weather/M_HTS_PP_Weather.M_HTS_PP_Weather"), TEXT("/Game/HimalayanTruckSim/Materials/Weather/MF_HTS_WeatherSurface.MF_HTS_WeatherSurface") };
	for (const TCHAR* Path : Assets)
		TestNotNull(*FString::Printf(TEXT("%s exists: run hts.wx.buildassets in the editor and commit Content/HimalayanTruckSim/Materials/Weather"), Path), StaticLoadObject(UObject::StaticClass(), nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	return true;
}

// REGRESSION of 31 Oct (env-gap's editor frames of the corridor: road, ground and parapets white with a noise mask): an editor world has no sky actor, so materials see the collection's SAVED defaults. They must be the
// clear day the actor writes for the ClearNoon preset (HtsEnv::ClearDayCollectionDefaults; the core's own test is Tests/WorldCore/Test_EnvCollection.cpp). This test reads the asset as the project holds it (it does not
// build it first): red until hts.wx.buildassets has set the defaults and the asset is committed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherCollectionDefaults, "Hts.Weather.CollectionDefaultsAreTheClearDay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherCollectionDefaults::RunTest(const FString& Parameters)
{
	const UMaterialParameterCollection* Mpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather.MPC_HTS_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!TestNotNull(TEXT("MPC_HTS_Weather exists: run hts.wx.buildassets in the editor and commit Content/HimalayanTruckSim/Materials/Weather"), Mpc)) return false;
	const HtsEnv::CollectionValues D = HtsEnv::ClearDayCollectionDefaults();
	for (const HtsEnv::CollectionScalar& X : D.Scalars)
	{
		bool bFound = false;
		const float Saved = Mpc->GetScalarParameterDefaultValue(FName(X.Name), bFound);
		if (TestTrue(*FString::Printf(TEXT("the collection has %s"), ANSI_TO_TCHAR(X.Name)), bFound))
			TestTrue(*FString::Printf(TEXT("%s: saved %.4f, the clear day %.4f"), ANSI_TO_TCHAR(X.Name), Saved, X.Value), FMath::Abs(Saved - X.Value) <= 1e-3 * FMath::Max(1.0, FMath::Abs(X.Value)));
	}
	for (const HtsEnv::CollectionVector& X : D.Vectors)
	{
		bool bFound = false;
		const FLinearColor Saved = Mpc->GetVectorParameterDefaultValue(FName(X.Name), bFound);
		if (!TestTrue(*FString::Printf(TEXT("the collection has %s"), ANSI_TO_TCHAR(X.Name)), bFound)) continue;
		const double S[4] = { Saved.R, Saved.G, Saved.B, Saved.A };
		for (int32 K = 0; K < 4; ++K)
			TestTrue(*FString::Printf(TEXT("%s[%d]: saved %.4f, the clear day %.4f"), ANSI_TO_TCHAR(X.Name), K, S[K], X.V[K]), FMath::Abs(S[K] - X.V[K]) <= 1e-3 * FMath::Max(1.0, FMath::Abs(X.V[K])));
	}
	bool bPp = false;
	TestTrue(TEXT("PpDebug saved off"), Mpc->GetScalarParameterDefaultValue(FName(TEXT("PpDebug")), bPp) == 0.f && bPp);
	return true;
}

// The traffic drives in the light of the sky: the world state pushes Daylight01 and the fog visibility into UHtsTrafficSubsystem::SetAmbient when they change (not every frame: SetAmbient waits for the traffic step)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsWeatherTrafficAmbient, "Hts.Weather.TrafficGetsTheLightAndTheFog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsWeatherTrafficAmbient::RunTest(const FString& Parameters)
{
	HTS_IGNORE_FOREIGN_DATA_ERRORS();
	FGameWorld G;
	UHtsWorldStateSubsystem* Sys = G.State();
	if (!TestNotNull(TEXT("world state"), Sys)) return false;
	G.Tick(4);
	if (!TestTrue(TEXT("the traffic subsystem exists in the game world and has been given an ambient"), Sys->GetTrafficDaylight() >= 0.f && Sys->GetAmbientPushCount() >= 1)) return false;

	Sys->ApplyPresetByName(TEXT("ClearNoon"));
	G.Tick(4);
	TestTrue(*FString::Printf(TEXT("clear noon: traffic daylight %.2f near 1"), Sys->GetTrafficDaylight()), Sys->GetTrafficDaylight() > 0.95f && Near(Sys->GetTrafficDaylight(), Sys->GetSentDaylight(), 1e-4));
	TestTrue(*FString::Printf(TEXT("clear noon: no fog (%.0f m)"), Sys->GetSentVisibilityM()), Sys->GetSentVisibilityM() > 1000.f);

	const int32 Before = Sys->GetAmbientPushCount();
	G.Tick(100, 0.1f);   // ten seconds of the same light: no new pushes (the clock is frozen by the preset)
	TestTrue(*FString::Printf(TEXT("constant light: %d pushes in 10 s"), Sys->GetAmbientPushCount() - Before), Sys->GetAmbientPushCount() - Before <= 1);

	Sys->ApplyPresetByName(TEXT("NightHeadlights"));
	G.Tick(4);
	TestTrue(*FString::Printf(TEXT("night: traffic daylight %.2f below 0.1"), Sys->GetTrafficDaylight()), Sys->GetTrafficDaylight() < 0.1f);

	Sys->ApplyPresetByName(TEXT("MonsoonDusk"));
	G.Tick(4);
	TestTrue(*FString::Printf(TEXT("monsoon dusk: traffic daylight %.2f below 0.5 (lights on)"), Sys->GetTrafficDaylight()), Sys->GetTrafficDaylight() < 0.5f);

	GEngine->Exec(G.World, TEXT("hts.wx.valley 1"));   // a valley floor (the test world has no ground to estimate it from)
	Sys->ApplyPresetByName(TEXT("ValleyFogDawn"));
	G.Tick(4);
	TestTrue(*FString::Printf(TEXT("valley fog dawn: fog visibility %.0f m reached the traffic (below 300)"), Sys->GetSentVisibilityM()), Sys->GetSentVisibilityM() < 300.f);

	// a day in a minute (time scale 3600): the pushes follow the light, bounded (dawn and dusk), never one per frame
	GEngine->Exec(G.World, TEXT("hts.wx.valley -1"));
	Sys->ApplyPresetByName(TEXT("ClearNoon"));
	Sys->SetClockRunning(true);
	Sys->SetTimeScaleX(3600.f);
	const int32 PushesBefore = Sys->GetAmbientPushCount();
	G.Tick(600, 0.1f);   // 60 s = 60 game hours: two and a half days
	const int32 Pushes = Sys->GetAmbientPushCount() - PushesBefore;
	TestTrue(*FString::Printf(TEXT("a time lapse of 2.5 days made %d pushes of 600 frames (bounded, at least one per night)"), Pushes), Pushes >= 4 && Pushes <= 240);

	// break it: hostile console input around it
	for (const TCHAR* Cmd : { TEXT("hts.wx.time nan"), TEXT("hts.wx.speed 1e30"), TEXT("hts.wx.fog 1e30"), TEXT("hts.wx.date 99999 99 99 99") })
	{
		GEngine->Exec(G.World, Cmd);
		G.Tick(6);
		TestTrue(*FString::Printf(TEXT("after %s the ambient stays in range"), Cmd), Sys->GetTrafficDaylight() >= 0.f && Sys->GetTrafficDaylight() <= 1.f && Sys->GetSentVisibilityM() >= 1.f && FMath::IsFinite(Sys->GetSentVisibilityM()));
	}
	return true;
}

#endif
