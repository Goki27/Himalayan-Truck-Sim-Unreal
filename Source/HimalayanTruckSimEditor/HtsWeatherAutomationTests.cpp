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
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/HtsSkyWeatherActor.h"
#include "World/HtsWorldStateSubsystem.h"

// The private test project has none of the game's data files, so other subsystems report their missing data as errors; they are not what is tested here.
#define HTS_IGNORE_FOREIGN_DATA_ERRORS() AddExpectedError(TEXT("Data/Jobs/cargo.json"), EAutomationExpectedErrorFlags::Contains, 0); AddExpectedError(TEXT("Data/Ui/strings.json"), EAutomationExpectedErrorFlags::Contains, 0); AddExpectedError(TEXT("Data/World/world_map.json"), EAutomationExpectedErrorFlags::Contains, 0)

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

		// clouds: the layer sits at the real cloud base / 10 (the vertical squeeze of the map)
		TestTrue(*(Tag + TEXT(": cloud layer bottom")), Near(Sky->Clouds->LayerBottomAltitude, L.CloudBaseM / 10.0 / 1000.0, 0.002));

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
		TestTrue(*(Tag + TEXT(": exposure window")), Near(Sky->PostProcess->Settings.AutoExposureMinBrightness, L.SuggestedEV100 - Sky->ExposureWindowEV, 0.01) && Sky->PostProcess->Settings.AutoExposureMaxBrightness > Sky->PostProcess->Settings.AutoExposureMinBrightness);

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

#endif
