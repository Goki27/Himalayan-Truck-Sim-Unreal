#include "World/HtsWorldStateSubsystem.h"

#include "World/HtsSkyWeatherActor.h"
#include "World/Core/HtsWorldScale.h"
#include "Misc/PackageName.h"

#include "Camera/PlayerCameraManager.h"
#include "HtsTrafficSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/PlatformTime.h"
#include "CollisionQueryParams.h"
#include "Stats/Stats.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsWeather, Log, All);

namespace
{
	/** The regime with this name (any case), or Count. */
	HtsEnv::Regime RegimeFromName(const FString& Name)
	{
		for (int32 I = 0; I < static_cast<int32>(HtsEnv::Regime::Count); ++I)
			if (Name.Equals(UTF8_TO_TCHAR(HtsEnv::RegimeName(static_cast<HtsEnv::Regime>(I))), ESearchCase::IgnoreCase)) return static_cast<HtsEnv::Regime>(I);
		return HtsEnv::Regime::Count;
	}
}

bool UHtsWorldStateSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

UHtsWorldStateSubsystem* UHtsWorldStateSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UHtsWorldStateSubsystem>() : nullptr;
}

TStatId UHtsWorldStateSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsWorldStateSubsystem, STATGROUP_Tickables);
}

void UHtsWorldStateSubsystem::ResolveAltitudeScale()
{
	const UWorld* World = GetWorld();
	const FString Map = World ? FPackageName::GetShortName(World->GetOutermost()->GetName()) : FString();
	double Scale = 1.0;
	if (HtsEnv::AltitudeScaleForMap(TCHAR_TO_UTF8(*Map), Scale)) { UE_LOG(LogHtsWeather, Log, TEXT("map '%s': altitude scale %.0f (real altitude = game height x %.0f)"), *Map, Scale, Scale); }
	else { UE_LOG(LogHtsWeather, Warning, TEXT("map '%s' has no altitude scale in World/Core/HtsWorldScale.cpp: real size (1) is used. Add the map there (the weather, the sky and the truck's thin-air power loss read it)"), *Map); }
	AltitudeScale = static_cast<float>(Scale);
}

void UHtsWorldStateSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ResolveAltitudeScale();
	HtsEnv::Config C;
	C.Seed = static_cast<uint64>(static_cast<uint32>(Seed));
	C.TimeScale = TimeScale;
	C.Where.LatDeg = SiteLatitude;
	C.Where.LonDeg = SiteLongitude;
	C.PrevailingWindToDeg = PrevailingWindToDeg;
	Env = HtsEnv::World(C);
	if (StartPreset.IsEmpty() || !ApplyPresetByName(StartPreset))
	{
		Env.SeekTo(HtsEnv::Clock::FromDate(StartYear, StartMonth, StartDay, StartHour));
		Env.bFreezeTime = false;
	}
	UE_LOG(LogHtsWeather, Log, TEXT("world state ready: seed %d, time scale %.1f, %s"), Seed, TimeScale, *GetSummary(FVector::ZeroVector));
}

void UHtsWorldStateSubsystem::Deinitialize()
{
	OnEvent.Clear();
	PendingThunder.Reset();
	ValleyCache.Reset();
	Super::Deinitialize();
}

#if !UE_BUILD_SHIPPING
void UHtsWorldStateSubsystem::LoadScriptedCommands()
{
	ScriptedCommands.Reset();
	NextScripted = 0;
	ScriptClock = 0.0;
	DrivePreset.Reset();
	DriveHour = -1.0;
	bDriveSeed = bDriveLog = bDriveNoSky = false;
	LogClock = LogSum = LogMax = LogStateSeconds = 0.0;
	LogFrames = 0;
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json")))) return;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	ReadStartKeys(*Root);
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (!Root->TryGetArrayField(TEXT("wx"), Rows)) return;
	for (const TSharedPtr<FJsonValue>& R : *Rows)
	{
		const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
		if (A.Num() < 2) continue;
		FScriptedCommand C;
		C.T = A[0]->AsNumber();
		C.Command = A[1]->AsString();
		if (!C.Command.IsEmpty()) ScriptedCommands.Add(C);
	}
	ScriptedCommands.StableSort([](const FScriptedCommand& L, const FScriptedCommand& R) { return L.T < R.T; });
	UE_LOG(LogHtsWeather, Log, TEXT("scripted weather commands from ue_drive_args.json: %d"), ScriptedCommands.Num());
}

void UHtsWorldStateSubsystem::ReadStartKeys(const FJsonObject& Root)
{
	// a recorded run without a console: {"weather_preset": "monsoon_dusk", "time_of_day_hours": 17.5, "weather_seed": 12345, "weather_log": true, "weather_sky": false}. A value of the wrong type or outside its range is
	// ignored with a warning (the run still starts); the keys never reach a shipping build.
	FString Preset;
	if (Root.TryGetStringField(TEXT("weather_preset"), Preset) && !Preset.IsEmpty()) DrivePreset = Preset;
	double Hour = 0.0;
	if (Root.TryGetNumberField(TEXT("time_of_day_hours"), Hour))
	{
		if (FMath::IsFinite(Hour) && Hour >= 0.0 && Hour <= 24.0) DriveHour = Hour;
		else UE_LOG(LogHtsWeather, Warning, TEXT("drive args: time_of_day_hours %.3f is outside 0..24, ignored"), Hour);
	}
	double SeedValue = 0.0;
	if (Root.TryGetNumberField(TEXT("weather_seed"), SeedValue))
	{
		if (FMath::IsFinite(SeedValue) && FMath::Abs(SeedValue) <= 2147483647.0) { DriveSeed = static_cast<int32>(SeedValue); bDriveSeed = true; }
		else UE_LOG(LogHtsWeather, Warning, TEXT("drive args: weather_seed %.3f does not fit a 32-bit integer, ignored"), SeedValue);
	}
	Root.TryGetBoolField(TEXT("weather_log"), bDriveLog);
	bool bSky = true;
	if (Root.TryGetBoolField(TEXT("weather_sky"), bSky)) bDriveNoSky = !bSky;
}

void UHtsWorldStateSubsystem::ApplyStartKeys()
{
	if (bDriveSeed) SetWeatherSeed(DriveSeed);   // first: a preset or an hour seeks with the seed it will keep
	if (!DrivePreset.IsEmpty() && !ApplyPresetByName(DrivePreset))
		UE_LOG(LogHtsWeather, Warning, TEXT("drive args: unknown weather_preset \"%s\" (ClearNoon, GoldenHour, MonsoonDusk, ValleyFogDawn, SnowPass, NightHeadlights, StormInCloud (StormAfternoon), OvercastWet, StormBelowCloud)"), *DrivePreset);
	if (DriveHour >= 0.0) SetTimeOfDayHours(static_cast<float>(DriveHour));   // after the preset: a preset's look at another hour; the preset's frozen clock stays frozen
	if (bDriveSeed || !DrivePreset.IsEmpty() || DriveHour >= 0.0 || bDriveLog || bDriveNoSky)
		UE_LOG(LogHtsWeather, Log, TEXT("drive args: %s"), *GetSummary(FVector::ZeroVector));
}

void UHtsWorldStateSubsystem::LogWeatherCost(float DeltaTime)
{
	if (!bDriveLog) return;
	LogClock += DeltaTime;
	LogSum += DeltaTime;
	LogMax = FMath::Max(LogMax, static_cast<double>(DeltaTime));
	++LogFrames;
	if (LogClock < 10.0) return;
	double SkyCost = 0.0;
	FString SkyLine;
	bool bSky = false;
	for (TActorIterator<AHtsSkyWeatherActor> It(GetWorld()); It; ++It) { SkyCost = It->CostSeconds; bSky = true; SkyLine = It->DebugLine(); break; }
	const double SkyDelta = FMath::Max(0.0, SkyCost - LastSkyCost);
	LastSkyCost = SkyCost;
	const FVector Where = PlayerLocation();
	UE_LOG(LogHtsWeather, Log, TEXT("weather_log: %.1f s, %d frames, frame mean %.2f ms (%.1f fps), worst %.1f ms, sky %s, sky actor CPU %.4f ms per frame, state step %.4f ms per frame | %s"),
		LogClock, LogFrames, 1000.0 * LogSum / LogFrames, LogFrames / FMath::Max(1e-6, LogSum), 1000.0 * LogMax, bSky ? TEXT("on") : TEXT("off"), 1000.0 * SkyDelta / LogFrames, 1000.0 * LogStateSeconds / LogFrames, *GetSummary(Where));
	if (!SkyLine.IsEmpty()) UE_LOG(LogHtsWeather, Log, TEXT("weather_log: %s"), *SkyLine);
	++WeatherLogCount;
	LogClock = LogSum = LogMax = LogStateSeconds = 0.0;
	LogFrames = 0;
}

void UHtsWorldStateSubsystem::RunScriptedCommands(float DeltaTime)
{
	if (NextScripted >= ScriptedCommands.Num() && SegmentFrames == 0) return;
	ScriptClock += DeltaTime;
	SegmentSum += DeltaTime;
	SegmentMax = FMath::Max(SegmentMax, static_cast<double>(DeltaTime));
	++SegmentFrames;
	while (NextScripted < ScriptedCommands.Num() && ScriptedCommands[NextScripted].T <= ScriptClock)
	{
		const FString Cmd = ScriptedCommands[NextScripted++].Command;
		if (SegmentFrames > 1) UE_LOG(LogHtsWeather, Log, TEXT("frame time of the segment before \"%s\": %d frames, mean %.2f ms (%.1f fps), worst %.1f ms"), *SegmentLabel, SegmentFrames, 1000.0 * SegmentSum / SegmentFrames, SegmentFrames / FMath::Max(1e-6, SegmentSum), 1000.0 * SegmentMax);
		SegmentSum = 0.0; SegmentMax = 0.0; SegmentFrames = 0;
		SegmentLabel = Cmd;
		UE_LOG(LogHtsWeather, Log, TEXT("scripted at %.1f s: %s"), ScriptClock, *Cmd);
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr) PC->ConsoleCommand(Cmd);   // the player's console: also HighResShot, which the engine's plain Exec does not know
		else if (GEngine) GEngine->Exec(GetWorld(), *Cmd);
	}
}
#endif

void UHtsWorldStateSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
#if !UE_BUILD_SHIPPING
	LoadScriptedCommands();
	ApplyStartKeys();
	if (bAutoSpawnSky && !bDriveNoSky) SetSkyEnabled(true);
#else
	if (bAutoSpawnSky) SetSkyEnabled(true);
#endif
}

void UHtsWorldStateSubsystem::SetSkyEnabled(bool bEnabled)
{
	UWorld* World = GetWorld();
	if (!World) return;
	if (bEnabled)
	{
		for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It) return;   // the level has its own, or it is already on
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AHtsSkyWeatherActor* Sky = World->SpawnActor<AHtsSkyWeatherActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
			UE_LOG(LogHtsWeather, Log, TEXT("no sky and weather actor in the level: spawned %s"), *Sky->GetName());
	}
	else
	{
		// off: the actor goes and gives the level's old sky, light and fog actors back (the before / after of a frame-time measurement)
		for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It) { It->Destroy(); UE_LOG(LogHtsWeather, Log, TEXT("sky and weather actor removed: the level's own sky is back")); }
	}
}

bool UHtsWorldStateSubsystem::IsSkyEnabled() const
{
	const UWorld* World = GetWorld();
	if (!World) return false;
	for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It) return true;
	return false;
}

void UHtsWorldStateSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
#if !UE_BUILD_SHIPPING
	const double StepStart = bDriveLog ? FPlatformTime::Seconds() : 0.0;
#endif
	Env.Advance(DeltaTime);
	DrainEvents();
	PushAmbientToTraffic(DeltaTime);
#if !UE_BUILD_SHIPPING
	if (bDriveLog) LogStateSeconds += FPlatformTime::Seconds() - StepStart;
	LogWeatherCost(DeltaTime);
	RunScriptedCommands(DeltaTime);
#endif
}

void UHtsWorldStateSubsystem::DrainEvents()
{
	const double Now = Env.GetClock().AbsSeconds();
	HtsEnv::Event Buf[16];
	int32 N;
	while ((N = Env.PopEvents(Buf, 16)) > 0)
	{
		for (int32 I = 0; I < N; ++I)
		{
			if (Buf[I].What == HtsEnv::Event::Kind::Thunder && Buf[I].AbsTime > Now) PendingThunder.Add(Buf[I]);
			else OnEvent.Broadcast(Buf[I]);
		}
	}
	for (int32 I = PendingThunder.Num() - 1; I >= 0; --I)
	{
		if (PendingThunder[I].AbsTime > Now) continue;
		if (Now - PendingThunder[I].AbsTime < 10.0) OnEvent.Broadcast(PendingThunder[I]);   // a thunder that arrived long ago (a time jump) is not played
		PendingThunder.RemoveAtSwap(I);
	}
	if (PendingThunder.Num() > 64) PendingThunder.RemoveAt(0, PendingThunder.Num() - 64);
}

// ---- the place of a consumer ---------------------------------------------------------------------------------------------------------------

float UHtsWorldStateSubsystem::EstimateValleyDepth(const FVector& Loc) const
{
	const UWorld* World = GetWorld();
	if (!World) return 0.5f;
	const FIntPoint Cell(FMath::FloorToInt(Loc.X / 10000.0), FMath::FloorToInt(Loc.Y / 10000.0));   // 100 m game cells
	const double Now = FPlatformTime::Seconds();
	if (const TPair<float, double>* Hit = ValleyCache.Find(Cell))
		if (Now - Hit->Value < 10.0) return Hit->Key;

	// the ground round the place: a valley floor has ground that is higher on every side, a ridge lower
	constexpr int32 Points = 8;
	constexpr double RadiusCm = 25000.0;   // 250 m of the game map: the width of a valley that a road runs along
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HtsValleyDepth), false);
	double Sum = 0.0;
	int32 Hits = 0;
	for (int32 I = 0; I < Points; ++I)
	{
		const double A = 2.0 * UE_DOUBLE_PI * I / Points;
		const FVector P(Loc.X + RadiusCm * FMath::Cos(A), Loc.Y + RadiusCm * FMath::Sin(A), Loc.Z);
		FHitResult H;
		if (World->LineTraceSingleByChannel(H, P + FVector(0, 0, 100000.0), P - FVector(0, 0, 100000.0), ECC_Visibility, Params))
		{
			Sum += H.ImpactPoint.Z;
			++Hits;
		}
	}
	float Depth = 0.5f;   // nothing loaded round here: the middle
	if (Hits >= Points / 2)
	{
		const double RelativeM = (Sum / Hits - Loc.Z) * 0.01;   // game metres the ring stands above the place
		const double T = FMath::Clamp(RelativeM / 40.0, 0.0, 1.0);   // 40 game m = 400 m real of relief is a deep valley
		Depth = static_cast<float>(T * T * (3.0 - 2.0 * T));
	}
	if (ValleyCache.Num() > 512) ValleyCache.Reset();
	ValleyCache.Add(Cell, TPair<float, double>(Depth, Now));
	return Depth;
}

HtsEnv::SiteQuery UHtsWorldStateSubsystem::MakeQuery(const FVector& Loc, bool bCovered) const
{
	HtsEnv::SiteQuery Q;
	Q.AltitudeM = HtsEnv::RealAltitudeM(Loc.Z, AltitudeScale);
	Q.ValleyDepth01 = bCovered ? 0.5 : EstimateValleyDepth(Loc);
#if !UE_BUILD_SHIPPING
	if (DebugValleyOverride >= 0.f && !bCovered) Q.ValleyDepth01 = DebugValleyOverride;
#endif
	Q.XGame = Loc.X * 0.01;
	Q.YGame = Loc.Y * 0.01;
	Q.bCovered = bCovered;
	return Q;
}

// ---- control ---------------------------------------------------------------------------------------------------------------------------------

void UHtsWorldStateSubsystem::SetClockRunning(bool bRunning) { Env.bFreezeTime = !bRunning; }

void UHtsWorldStateSubsystem::SetTimeScaleX(float NewScale) { Env.SetTimeScale(NewScale); }

void UHtsWorldStateSubsystem::SetTimeOfDayHours(float Hour)
{
	HtsEnv::Clock C = Env.GetClock();
	C.SetHour(Hour);
	Env.SeekTo(C);
}

void UHtsWorldStateSubsystem::SetDateAndHour(int32 Year, int32 Month, int32 Day, float Hour)
{
	Env.SeekTo(HtsEnv::Clock::FromDate(Year, Month, Day, Hour));
}

void UHtsWorldStateSubsystem::SetWeatherSeed(int32 NewSeed)
{
	Seed = NewSeed;
	Env.SetSeed(static_cast<uint64>(static_cast<uint32>(NewSeed)));
}

bool UHtsWorldStateSubsystem::ApplyPresetByName(const FString& Name)
{
	const HtsEnv::Preset P = HtsEnv::PresetFromName(TCHAR_TO_UTF8(*Name));
	if (P == HtsEnv::Preset::Count) return false;
	Env.ApplyPreset(P);
	return true;
}

bool UHtsWorldStateSubsystem::ForceRegimeByName(const FString& Name, float Intensity)
{
	const HtsEnv::Regime R = RegimeFromName(Name);
	if (R == HtsEnv::Regime::Count) return false;
	HtsEnv::Overrides O = Env.GetOverrides();
	O.bRegime = true;
	O.Forced = R;
	O.Intensity01 = Intensity;
	Env.SetOverrides(O);
	return true;
}

void UHtsWorldStateSubsystem::ReleaseWeather()
{
	HtsEnv::Overrides O = Env.GetOverrides();
	O.bRegime = false;
	O.Intensity01 = -1.0;
	Env.SetOverrides(O);
}

void UHtsWorldStateSubsystem::SetTemperatureOffset(float DegC)
{
	HtsEnv::Overrides O = Env.GetOverrides();
	O.TempOffsetC = DegC;
	Env.SetOverrides(O);
}

void UHtsWorldStateSubsystem::SetFogBias(float Bias01)
{
	HtsEnv::Overrides O = Env.GetOverrides();
	O.FogBias = Bias01;
	Env.SetOverrides(O);
}

FString UHtsWorldStateSubsystem::GetSummary(const FVector& Where) const
{
	const HtsEnv::Clock& C = Env.GetClock();
	int32 Y, M, D;
	{
		int Yi, Mi, Di;
		C.Civil(Yi, Mi, Di);
		Y = Yi; M = Mi; D = Di;
	}
	const HtsEnv::Drivers Dr = Env.CurrentDrivers();
	const HtsEnv::Sample S = Env.SampleAt(MakeQuery(Where, false));
	const int32 Hour = static_cast<int32>(C.Hour());
	const int32 Minute = static_cast<int32>((C.Hour() - Hour) * 60.0);
	return FString::Printf(TEXT("%04d-%02d-%02d %02d:%02d%s | %s | rain %.1f mm/h snow %.2f | wet %.2f puddle %.2f snow %.0f cm ice %.2f | grip %.2f | vis %.0f m | %.1f C | wind %.1f m/s | sun %.1f deg"),
		Y, M, D, Hour, Minute, Env.bFreezeTime ? TEXT(" (frozen)") : TEXT(""), UTF8_TO_TCHAR(HtsEnv::RegimeName(Dr.Now)), S.RainMmH, S.SnowfallMmH, S.Wetness, S.Puddle, S.SnowDepthM * 100.0, S.Ice01,
		S.GripScale, S.VisibilityM, S.TempC, S.WindSpeedMs, S.SunElevDeg);
}

// ---- console (not in a shipping build) -------------------------------------------------------------------------------------------------------

#if !UE_BUILD_SHIPPING
namespace
{
	void Say(const FString& Text)
	{
		UE_LOG(LogHtsWeather, Log, TEXT("%s"), *Text);
		if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Cyan, Text);
	}

	template <class F>
	void WithState(UWorld* World, F&& Fn)
	{
		if (UHtsWorldStateSubsystem* S = UHtsWorldStateSubsystem::Get(World)) Fn(*S);
		else Say(TEXT("hts.wx: no world state in this world"));
	}

	FAutoConsoleCommandWithWorldAndArgs GWxPreset(TEXT("hts.wx.preset"), TEXT("hts.wx.preset <ClearNoon|GoldenHour|MonsoonDusk|ValleyFogDawn|SnowPass|NightHeadlights|StormInCloud|OvercastWet|StormBelowCloud (StormAfternoon = StormInCloud)>: a trailer look, the clock frozen"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { Say(Args.Num() && S.ApplyPresetByName(Args[0]) ? S.GetSummary(FVector::ZeroVector) : TEXT("hts.wx.preset: unknown preset")); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxTime(TEXT("hts.wx.time"), TEXT("hts.wx.time <hour 0-24>: jump to an hour of the day"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) S.SetTimeOfDayHours(FCString::Atof(*Args[0])); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxDate(TEXT("hts.wx.date"), TEXT("hts.wx.date <year> <month> <day> [hour]: jump to a date (the monsoon is July-September, snow above 2,000 m December-February)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) {
				if (Args.Num() >= 3) S.SetDateAndHour(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2]), Args.Num() > 3 ? FCString::Atof(*Args[3]) : S.GetTimeOfDayHours());
				Say(S.GetSummary(FVector::ZeroVector));
			});
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxSpeed(TEXT("hts.wx.speed"), TEXT("hts.wx.speed <game seconds per real second>: 1 real time, 600 a time-lapse"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) { S.SetTimeScaleX(FCString::Atof(*Args[0])); S.SetClockRunning(true); } Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxFreeze(TEXT("hts.wx.freeze"), TEXT("hts.wx.freeze [0|1]: stop (1, the default) or start (0) the clock"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { S.SetClockRunning(Args.Num() && FCString::Atoi(*Args[0]) == 0); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxSeed(TEXT("hts.wx.seed"), TEXT("hts.wx.seed <n>: the weather seed (same seed, same weather)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) S.SetWeatherSeed(FCString::Atoi(*Args[0])); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxRegime(TEXT("hts.wx.regime"), TEXT("hts.wx.regime <Clear|Fair|Cloudy|Overcast|LightRain|Rain|Storm> [intensity 0-1]: force the weather"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) {
				if (!Args.Num() || !S.ForceRegimeByName(Args[0], Args.Num() > 1 ? FCString::Atof(*Args[1]) : -1.f)) Say(TEXT("hts.wx.regime: unknown regime"));
				else Say(S.GetSummary(FVector::ZeroVector));
			});
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxAuto(TEXT("hts.wx.auto"), TEXT("hts.wx.auto: release every forced weather: the seeded weather of the climate again"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { S.ReleaseWeather(); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxCold(TEXT("hts.wx.cold"), TEXT("hts.wx.cold <deg C offset>: a cold snap (-10 brings the snow line down to the hero road)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) S.SetTemperatureOffset(FCString::Atof(*Args[0])); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxFog(TEXT("hts.wx.fog"), TEXT("hts.wx.fog <0-1>: a valley fog bank of at least this strength every morning"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) S.SetFogBias(FCString::Atof(*Args[0])); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxSky(TEXT("hts.wx.sky"), TEXT("hts.wx.sky <0|1>: remove (0) or spawn (1) the weather sky actor: 0 gives the level's own sky and lights back (frame-time before / after)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) S.SetSkyEnabled(FCString::Atoi(*Args[0]) != 0); Say(FString::Printf(TEXT("hts.wx.sky: the weather sky is %s"), S.IsSkyEnabled() ? TEXT("on") : TEXT("off"))); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxValley(TEXT("hts.wx.valley"), TEXT("hts.wx.valley <0-1|-1>: force the valley depth everywhere (1 = a valley floor where the fog collects, -1 = estimate it from the ground again)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) { if (Args.Num()) S.DebugValleyOverride = FCString::Atof(*Args[0]); Say(S.GetSummary(FVector::ZeroVector)); });
		}));
	FAutoConsoleCommandWithWorldAndArgs GWxReport(TEXT("hts.wx.report"), TEXT("hts.wx.report: one line of the weather where the first player is"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			WithState(World, [&](UHtsWorldStateSubsystem& S) {
				FVector At = FVector::ZeroVector;
				if (World && World->GetFirstPlayerController() && World->GetFirstPlayerController()->GetPawn()) At = World->GetFirstPlayerController()->GetPawn()->GetActorLocation();
				Say(S.GetSummary(At));
				for (TActorIterator<AHtsSkyWeatherActor> It(World); It; ++It) { Say(It->DebugLine()); break; }
			});
		}));
}
#endif

// ---- the traffic's light --------------------------------------------------------------------------------------------------------------------

FVector UHtsWorldStateSubsystem::PlayerLocation() const
{
	if (const UWorld* World = GetWorld())
		if (const APlayerController* PC = World->GetFirstPlayerController())
			return PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : (PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector);
	return FVector::ZeroVector;
}

float UHtsWorldStateSubsystem::GetTrafficDaylight() const
{
	const UWorld* World = GetWorld();
	const UHtsTrafficSubsystem* Traffic = World ? World->GetSubsystem<UHtsTrafficSubsystem>() : nullptr;
	return Traffic ? Traffic->GetDaylight() : -1.f;
}

void UHtsWorldStateSubsystem::PushAmbientToTraffic(float DeltaTime)
{
	// four times a second at most; SetAmbient waits for the traffic step, so it is called when the light or the fog moved, not every frame
	AmbientClock += FMath::Max(0.f, DeltaTime);
	if (AmbientClock < 0.25) return;
	UHtsTrafficSubsystem* Traffic = GetWorld() ? GetWorld()->GetSubsystem<UHtsTrafficSubsystem>() : nullptr;
	if (!Traffic) return;
	AmbientClock = 0.0;
	const HtsEnv::Look L = LookAt(PlayerLocation());
	// the wet road slows the drivers and the clock shapes the rush hours; each setter waits for the traffic step, so only a real change is pushed
	const float Wet = FMath::Clamp(static_cast<float>(L.Wetness), 0.f, 1.f), Hour = GetTimeOfDayHours();
	if (FMath::Abs(Wet - SentWetness) >= 0.05f) { Traffic->SetRoadWetness(Wet); SentWetness = Wet; }
	if (FMath::Abs(Hour - SentHour) >= 0.1f) { Traffic->SetHourOfDay(Hour); SentHour = Hour; }
	const float Daylight = static_cast<float>(HtsEnv::DaylightFromSceneLux(L.SceneLux));
	const float Visibility = FMath::IsFinite(L.VisibilityM) ? static_cast<float>(FMath::Clamp(L.VisibilityM, 1.0, 100000.0)) : 100000.f;
	// the traffic only tells fog from no fog below 300 m (headlights, slower driving): a change above that is not a change
	const float Seen = FMath::Min(Visibility, 300.f), SeenBefore = FMath::Min(SentVisibilityM, 300.f);
	if (AmbientPushes > 0 && FMath::Abs(Daylight - SentDaylight) < 0.01f && FMath::Abs(Seen - SeenBefore) < 0.05f * SeenBefore) return;
	Traffic->SetAmbient(Daylight, Visibility);
	SentDaylight = Daylight;
	SentVisibilityM = Visibility;
	++AmbientPushes;
}
