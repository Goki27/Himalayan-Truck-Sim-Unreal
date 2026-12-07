#include "HtsTrafficSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Components/AudioComponent.h"
#include "HtsGraphV2.h"
#include "HtsTrafficGround.h"
#include "HtsTrafficLampsComponent.h"
#include "HtsLamps.h"
#include "HtsTrafficPaint.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UnrealClient.h"
#include "HtsTrafficShellComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace Hts;

namespace
{
	/** Never saved into the level — a traffic actor exists only at runtime (producer, 2026-10-23: one was found saved in the Kumaon level). */
	FActorSpawnParameters MakeTransientSpawnParams()
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		return Params;
	}

	/** Loads a soft mesh reference, or logs and records why not (producer feedback: a bad path must not just show nothing). */
	template<typename T>
	T* LoadOrReport(const TSoftObjectPtr<T>& SoftRef, const TCHAR* FieldName, FString& OutLastAssetError)
	{
		T* Loaded = SoftRef.LoadSynchronous();
		if (!Loaded)
		{
			OutLastAssetError = FString::Printf(TEXT("%s did not load: %s"), FieldName, *SoftRef.ToSoftObjectPath().ToString());
			UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: %s"), *OutLastAssetError);
		}
		return Loaded;
	}
}

bool UHtsTrafficSubsystem::LoadGraph(const FString& Path, FString& OutError)
{
	JoinStep(); // never under a step still running on the old world
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("could not read %s"), *Path);
		return false;
	}

	const std::string Utf8(TCHAR_TO_UTF8(*Text));
	TUniquePtr<RoadGraph> NewGraph = MakeUnique<RoadGraph>();
	FaultList LoadFaults;
	// the 1:1 corridor's lane graph v2 (road's CorridorBuild): read with its terrain.json beside it, which gives the level's frame
	bool bLoaded = false;
	if (FPaths::GetCleanFilename(Path).Equals(TEXT("graph_v2.json"), ESearchCase::IgnoreCase))
	{
		FString TerrainText;
		const FString TerrainPath = FPaths::GetPath(Path) / TEXT("terrain.json");
		if (!FFileHelper::LoadFileToString(TerrainText, *TerrainPath))
		{
			OutError = FString::Printf(TEXT("could not read %s (the corridor's frame)"), *TerrainPath);
			return false;
		}
		GraphV2Frame Frame;
		std::string FrameError;
		if (!FrameFromTerrainJson(std::string(TCHAR_TO_UTF8(*TerrainText)), Frame, FrameError))
		{
			OutError = FString::Printf(TEXT("%s: %s"), *TerrainPath, UTF8_TO_TCHAR(FrameError.c_str()));
			return false;
		}
		GraphV2Stats V2;
		bLoaded = LoadGraphV2(Utf8, Frame, *NewGraph, LoadFaults, &V2);
		if (bLoaded)
			UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: corridor graph %s: %d ways -> %d roads, %d junctions, %d joints, %d narrower than 5.4 m, %d steep (frame off %.1f, %.1f)"), *Path, V2.Ways,
				V2.Roads, V2.Junctions, V2.Joints, V2.NarrowWays, V2.SteepRoads, Frame.OffX, Frame.OffY);
	}
	else
		bLoaded = LoadRoadGraph(Utf8, *NewGraph, LoadFaults);
	if (!bLoaded)
	{
		const std::string First = LoadFaults.Items.empty() ? std::string("?") : LoadFaults.Items[0].Message;
		OutError = FString::Printf(TEXT("%d error(s) loading the graph, first: %s"), LoadFaults.ErrorCount, UTF8_TO_TCHAR(First.c_str()));
		return false;
	}

	TUniquePtr<Network> NewNet = MakeUnique<Network>();
	FaultList NetFaults;
	NetworkOptions NetOptions;
	// D75: the graph's usable verges are bushes 0.45 m below the drawn road; the AI yields and passes on the carriageway only (lane, shoulder, lay-by)
	NetOptions.Places.VergeUsableMax = 0.0;
	// D76: the traffic drives on the graph's line, the strip's true centre. A level whose road cells predate the marking fix (d63ebcd81) paints the
	// SH centre line 0.55 m to the left of +s; the switch for that case is NetOptions.ClassLateralOffset[1] = -0.55 (built and tested, off: the
	// main chat re-bakes the cells instead)
	NewNet->Build(*NewGraph, NetOptions, NetFaults);
	if (NetFaults.ErrorCount > 0)
	{
		const std::string First = NetFaults.Items.empty() ? std::string("?") : NetFaults.Items[0].Message;
		OutError = FString::Printf(TEXT("%d error(s) building the network, first: %s"), NetFaults.ErrorCount, UTF8_TO_TCHAR(First.c_str()));
		return false;
	}

	TUniquePtr<TrafficWorld> NewWorld = MakeUnique<TrafficWorld>();
	NewWorld->Init(*NewNet, WorldParams());

	TUniquePtr<SpawnPlanner> NewPlanner = MakeUnique<SpawnPlanner>();
	SpawnParams SParams;
	SParams.Profile = ProfileFor(Quality);
	SParams.VisibleSpawnLimit = 450.0; // D78: the view cone keeps spawns out of the player's face, not off the whole highway ahead
	// the towns of the places file beside the graph make their roads busier (D74); no file, no hotspot
	{
		FString PlacesText;
		const FString PlacesPath = FPaths::GetPath(Path) / TEXT("kumaon_places.json");
		if (FFileHelper::LoadFileToString(PlacesText, *PlacesPath))
		{
			const std::string PlacesUtf8(TCHAR_TO_UTF8(*PlacesText));
			const int Towns = LoadTownHotspots(std::string_view(PlacesUtf8), SParams.Hotspots);
			UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: %d town hotspot(s) from %s"), Towns, *PlacesPath);
		}
	}
	SParams.HourOfDay = HourOfDay;
	NewPlanner->Init(*NewNet, SParams);

	TUniquePtr<RoadLocator> NewLocator = MakeUnique<RoadLocator>();
	NewLocator->Build(*NewNet); // 0.08 s on the whole Uttarakhand graph (147,000 roads and junction paths)

	DestroyWrecks();
	Graph = MoveTemp(NewGraph);
	Net = MoveTemp(NewNet);
	World = MoveTemp(NewWorld);
	Planner = MoveTemp(NewPlanner);
	Locator = MoveTemp(NewLocator);
	MotionTracks.Empty(); // a new world: its vehicles are new
	SimCarry = 0.0;
	DisplayTime = -1.0;
	LampWas.Empty();
	SetAmbient(Daylight, FogVisibilityM); // the new world drives in the same light
	bHasPlayerBody = false;
	PlayerHintRoad = -1;
	LastStepMs_ = 0.0;

	if (CatalogueParts.IsEmpty())
	{
		// every traffic model of the catalogue, by its role and weight (2026-10-26: a fixed list of ids never showed the 12 models added since)
		CatalogueParts = HtsVehicleCatalogue::LoadTrafficParts();
		std::vector<CatalogueModel> Models;
		for (const TPair<FString, FHtsCataloguePart>& P : CatalogueParts)
			Models.push_back(CatalogueModel{ TCHAR_TO_UTF8(*P.Key), TCHAR_TO_UTF8(*P.Value.Role), TCHAR_TO_UTF8(*P.Value.TrafficRole), P.Value.Weight });
		std::sort(Models.begin(), Models.end(), [](const CatalogueModel& A, const CatalogueModel& B) { return A.Id < B.Id; }); // the same picks every run
		Picker.Build(Models);
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: catalogue gave %d traffic model(s)"), CatalogueParts.Num());
	}
	ApplyModelAvailability(*World);

	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: loaded %s (%d roads, %d junctions, %d dead ends)"), *Path, RoadCount(), JunctionCount(), DeadEndCount());
	return true;
}

namespace
{
	/** False when this object was allocated for an older layout of the class than this code (a split build: the header saved while a build ran,
	 *  the generated class size from before it, 28 Oct 14:17: Play crashed writing a member past the object). Logged once; nothing runs. */
	bool HtsSubsystemLayoutMatches(const UObject& Self)
	{
		const bool bOk = Self.GetClass()->GetPropertiesSize() >= static_cast<int32>(sizeof(UHtsTrafficSubsystem));
		static bool bLogged = false;
		if (!bOk && !bLogged)
		{
			bLogged = true;
			UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: the traffic subsystem was built from two versions of its header (class size %d, code %d): traffic is off; rebuild with no edits in flight"),
				Self.GetClass()->GetPropertiesSize(), static_cast<int32>(sizeof(UHtsTrafficSubsystem)));
		}
		return bOk;
	}
}

void UHtsTrafficSubsystem::Tick(float DeltaTime)
{
	if (!HtsSubsystemLayoutMatches(*this)) return;
	const double Start = FPlatformTime::Seconds();
	JoinStep(); // the step launched at the end of the last frame: its results first, the world is idle from here to the launch below
	if (bAutoStarted)
	{
		UpdateObserverFromPlayer();
		TimeSinceAutoStart += DeltaTime;
		RunTestHooks(DeltaTime);
	}
	FrameSimulation(DeltaTime, true);
	LastFrameMs_ = (FPlatformTime::Seconds() - Start) * 1000.0;
	if (bAutoStarted && !bPaused)
	{
		// the governor (D77) reads the traffic's own time and moves its levers: the far instances' step divisor, the planner's far and mid caps, the actor radius
		double OwnMs = 0.0;
		for (double P : PhaseMs) OwnMs += P;
		Governor.Update(OwnMs, 2.0, DeltaTime);
		if (Planner.IsValid()) for (int32 T = 0; T < 3; ++T) Planner->Params.TierScale[T] = Governor.TierScale()[T];
		TierAActorRadius = ConfiguredTierARadius * static_cast<float>(Governor.ActorRadiusScale());
		LogCost(DeltaTime);
	}
}

void UHtsTrafficSubsystem::LogCost(float Dt)
{
	// the producer's budget for the traffic on the game thread is 2.0 ms a frame at the hero road (D74, was 1.2 before the motion layer took the
	// step off the game thread): one readable line every 10 s, the average and the worst frame of the window; "tier-A" is the count within
	// TierAActorRadius of the player, the traffic he can see. The budget is judged on the traffic's OWN time (the phases); the wait for the
	// worker is the step arriving late (a cold run with the shaders compiling: 5-6 ms steps, 1.8 ms of waiting), not work of this thread (D75)
	CostSumMs += LastFrameMs_;
	WaitSumMs += WaitMs_;
	for (int32 P = 0; P < 6; ++P) PhaseSumMs[P] += PhaseMs[P];
	CostMaxMs = FMath::Max(CostMaxMs, LastFrameMs_);
	++CostFrames;
	CostLogTimer += Dt;
	if (CostLogTimer < 10.0f) return;
	const double N = FMath::Max(1, CostFrames);
	double OwnMs = 0.0;
	for (double S : PhaseSumMs) OwnMs += S / N;
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Cost: game thread %.3f ms average = traffic's own %.3f + waiting for the worker %.3f (budget 2.0 ms on its own; %.3f ms worst over %d frames; core step %.3f ms last) | %d vehicles, %d tier-A, %d solid, %d wreck(s) | governor: far instances every %d step(s), far tier x%.2f, mid x%.2f, actor radius %.0f m | player %s"),
		CostSumMs / N, OwnMs, WaitSumMs / N, CostMaxMs, CostFrames, LastStepMs_, VehicleCount(), TierAActorCount(), SolidNow, Wrecks.Num(),
		Governor.FarUpdateDivisor(), Governor.TierScale()[2], Governor.TierScale()[1], TierAActorRadius,
		bHasPlayerBody ? *FString::Printf(TEXT("on road %d s %.1f d %.2f dir %d v %.1f (%.1f x %.1f m)"), PlayerBody.Road, PlayerBody.S, PlayerBody.D, PlayerBody.Dir, PlayerBody.VAlong, PlayerBody.HalfLen * 2.0, PlayerBody.HalfWidth * 2.0) : TEXT("not on a road"));
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Cost by phase (average ms): planner + core step %.3f, tier-A actors %.3f, bodies %.3f, horns and lamps %.3f, mid/far instances %.3f, join (events, samples, far instances) %.3f"),
		PhaseSumMs[0] / N, PhaseSumMs[1] / N, PhaseSumMs[2] / N, PhaseSumMs[3] / N, PhaseSumMs[4] / N, PhaseSumMs[5] / N);
	for (double& S : PhaseSumMs) S = 0.0;
	CostSumMs = CostMaxMs = WaitSumMs = 0.0;
	CostFrames = 0;
	CostLogTimer = 0.0f;
}

void UHtsTrafficSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UWorld* W = GetWorld()) DestroyLeftoverTrafficActors(*W); // cleans the editor world too, the moment this code is loaded
}

void UHtsTrafficSubsystem::DestroyLeftoverTrafficActors(UWorld& InWorld, bool bOnlyFromDisk)
{
	TArray<AActor*> ToDestroy;
	for (TActorIterator<AHtsTrafficVehicleActor> It(&InWorld); It; ++It) ToDestroy.Add(*It);
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(&InWorld); It; ++It) ToDestroy.Add(*It);
	for (TActorIterator<AHtsTrafficMidFarActor> It(&InWorld); It; ++It) ToDestroy.Add(*It);
	// not RF_Transient: UCLASS(Transient) gives every instance that flag, loaded ones too
	if (bOnlyFromDisk) ToDestroy.RemoveAll([](const AActor* A) { return !A->HasAnyFlags(RF_WasLoaded); });
	for (AActor* Actor : ToDestroy) Actor->Destroy();
	if (ToDestroy.Num() > 0)
		UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: destroyed %d leftover traffic actor(s) already in the world (editor-saved, or a PIE duplicate of the editor world's own)"), ToDestroy.Num());
}

void UHtsTrafficSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	DestroyLeftoverTrafficActors(InWorld); // covers the PIE-duplicate case: the editor world's own actors arrive already present

	const UHtsTrafficSettings* Settings = GetDefault<UHtsTrafficSettings>();
	if (!Settings->bTrafficEnabled) return;
	if (!InWorld.GetFirstPlayerController()) return; // no local player: a dedicated server, or a test world with nobody in it

	FString LoadError;
	// GraphPath is normally project-relative (its default and what the refresh writes), but an absolute path (e.g. a
	// staging copy outside the project, for testing a new graph before the day's refresh lands it in place) also
	// works as-is -- switching which graph the editor loads is then always a settings change, never a code change.
	FString FullPath = FPaths::IsRelative(Settings->GraphPath) ? FPaths::ProjectDir() / Settings->GraphPath : Settings->GraphPath;
	// a map with a lane graph of its own drives on it (the 1:1 corridor AlmoraRanikhet: Data/Map/AlmoraRanikhet/graph_v2.json + terrain.json, the
	// minimap's per-map rule); every other map on GraphPath
	{
		const FString MapName = UWorld::RemovePIEPrefix(InWorld.GetMapName());
		bool bPlainName = !MapName.IsEmpty() && MapName.Len() <= 64;
		for (const TCHAR Ch : MapName) bPlainName &= FChar::IsAlnum(Ch) || Ch == TEXT('_');
		const FString MapGraph = FPaths::ProjectDir() / TEXT("Data/Map") / MapName / TEXT("graph_v2.json");
		if (bPlainName && FPaths::FileExists(MapGraph)) FullPath = MapGraph;
	}
	if (!LoadGraph(FullPath, LoadError))
	{
		UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: auto-start could not load %s: %s"), *FullPath, *LoadError);
		return;
	}

	SetQuality(static_cast<Hts::QualityLevel>(Settings->QualityLevel));
	SetDensityScale(Settings->DensityScale);
	ConfiguredTierARadius = Settings->TierAActorRadius;
	TierAActorRadius = ConfiguredTierARadius;
	Governor.Init();
	FarSyncStep = 0;
	// the editor test tightens these to TestRingInnerM so a click shows cars right away; the game must never do that —
	// 150 m is the real-game inner spawn distance (producer, 2026-10-24, after a vehicle spawned 3 m ahead of the player).
	if (Planner.IsValid())
	{
		Planner->Params.RingInner = 150.0;
		Planner->Params.PrefillInner = 150.0;
	}
	bAutoStarted = true;
	bAutoSpawned = false;
	TimeSinceAutoStart = 0.0f;
	SetPaused(false);
	LoadTestArgs();
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: auto-started (density scale %.2f, tier-A radius %.0f m)"), Settings->DensityScale, TierAActorRadius);
}

void UHtsTrafficSubsystem::Deinitialize()
{
	JoinStep(); // a step on a worker holds this subsystem: never torn down under it
	ClearVehicles();
	Super::Deinitialize();
}

void UHtsTrafficSubsystem::UpdateObserverFromPlayer()
{
	UWorld* GameWorld = GetWorld();
	APlayerController* PC = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr;
	if (!PC) return;

	FVector Loc;
	if (APawn* Pawn = PC->GetPawn()) Loc = Pawn->GetActorLocation();
	else if (PC->PlayerCameraManager) Loc = PC->PlayerCameraManager->GetCameraLocation();
	else return;

	ObserverPos = FVector2D(Loc.X / 100.0, Loc.Y / 100.0);
}

std::function<bool(const Hts::Vec2&)> UHtsTrafficSubsystem::MakeCameraVisibilityCheck() const
{
	UWorld* GameWorld = GetWorld();
	APlayerController* PC = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr;
	APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager : nullptr;
	if (!Cam) return nullptr;

	const FVector CamLoc = Cam->GetCameraLocation();
	const FVector CamFwd = Cam->GetCameraRotation().Vector();
	const float HalfAngleCos = FMath::Cos(FMath::DegreesToRadians(GetDefault<UHtsTrafficSettings>()->ViewConeHalfAngleDeg));

	return [CamLoc, CamFwd, HalfAngleCos](const Vec2& P) -> bool
	{
		const FVector WorldP(P.X * 100.0, P.Y * 100.0, CamLoc.Z);
		const FVector ToP = (WorldP - CamLoc).GetSafeNormal();
		return FVector::DotProduct(ToP, CamFwd) > HalfAngleCos;
	};
}

std::function<bool(const Hts::Vec2&)> UHtsTrafficSubsystem::MakeStartupExclusionCheck() const
{
	UWorld* GameWorld = GetWorld();
	APlayerController* PC = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr;
	if (!PC) return nullptr;

	FVector PlayerLoc;
	FVector PlayerForward;
	if (APawn* Pawn = PC->GetPawn())
	{
		PlayerLoc = Pawn->GetActorLocation();
		PlayerForward = Pawn->GetActorForwardVector();
	}
	else if (PC->PlayerCameraManager)
	{
		PlayerLoc = PC->PlayerCameraManager->GetCameraLocation();
		PlayerForward = PC->PlayerCameraManager->GetCameraRotation().Vector();
	}
	else
	{
		return nullptr;
	}

	const FVector2D PlayerLocM(PlayerLoc.X / 100.0, PlayerLoc.Y / 100.0);
	const FVector2D PlayerForwardM(PlayerForward.X, PlayerForward.Y);

	return [PlayerLocM, PlayerForwardM](const Vec2& P) -> bool
	{
		const FVector2D ToP = FVector2D(P.X, P.Y) - PlayerLocM;
		if (ToP.SizeSquared() > 300.0 * 300.0) return false;
		return FVector2D::DotProduct(ToP.GetSafeNormal(), PlayerForwardM) > 0.0; // the whole forward half, deliberately wider than the view cone above
	};
}

void UHtsTrafficSubsystem::StepSimulation(double Dt)
{
	if (!HtsSubsystemLayoutMatches(*this)) return;
	JoinStep();
	FrameSimulation(Dt, false);
}

void UHtsTrafficSubsystem::FrameSimulation(double Dt, bool bAsync)
{
	if (bPaused || !World.IsValid() || !Planner.IsValid()) return;
	if (!(Dt >= 0.0)) Dt = 0.0;

	// the world at its own fixed pace (as GTA and ETS2 traffic do), as many steps as this frame's time holds; a hitch longer than three
	// steps is dropped, not replayed in one frame
	SimCarry = FMath::Min(SimCarry + FMath::Min(Dt, 0.25), 3.0 * SimStepS + 1e-9);
	int32 Steps = 0;
	while (SimCarry >= SimStepS - 1e-9 && Steps < 3)
	{
		SimCarry = FMath::Max(0.0, SimCarry - SimStepS);
		++Steps;
	}
	StepsLastFrame_ = Steps;
	const double Start = FPlatformTime::Seconds();
	if (!bAsync)
		for (int32 I = 0; I < Steps; ++I)
		{
			PreStep(SimStepS);
			World->Step(SimStepS);
			for (const DriverEvent& E : World->Events) QueueSignal(E.What, E.AgentId); // the core keeps this step's events only: read once per step
			PostStep();
		}
	PhaseMs[0] = (FPlatformTime::Seconds() - Start) * 1000.0; // 0 on a frame between steps: the per-frame average is the real cost
	if (!bAsync && Steps > 0) LastStepMs_ = PhaseMs[0] / Steps;

	// the time the near vehicles are drawn at: a step behind the newest samples, moving on with the frames, never past them
	DisplayTime = DisplayTime < 0.0 ? World->Now() - SimStepS : DisplayTime + Dt;
	DisplayTime = FMath::Clamp(DisplayTime, World->Now() - 2.0 * SimStepS, World->Now());

	// every frame: the near vehicles drawn between the last two steps, their bodies, their lamps; the far ones only move with the steps
	// (shortcut: mid/far instances at 20 Hz, beyond TierAActorRadius a step of under a metre is not seen; upgrade if a long view shows it)
	double T = FPlatformTime::Seconds();
	const auto Lap = [&](int32 Phase) { const double Now = FPlatformTime::Seconds(); PhaseMs[Phase] = (Now - T) * 1000.0; T = Now; };
	SyncTierAActors(static_cast<float>(Dt));
	Lap(1);
	UpdateBodies(static_cast<float>(Dt));
	Lap(2);
	UpdateSignals(static_cast<float>(Dt));
	Lap(3);
	Lap(4);
	MeetingHintNow = World->MeetingHint(); // the world is idle here (joined at Tick, this frame's sync steps done): the HUD reads this copy without waiting
#if !UE_BUILD_SHIPPING
	// what the meeting director thinks of a queue standing in front of the player (6 Dec 2026 playtest: nobody gave way and nobody said why)
	MeetingLogTimer += static_cast<float>(Dt);
	if (MeetingLogTimer >= 5.f && !World->Director().Meetings().empty())
	{
		MeetingLogTimer = 0.f;
		FString Ms;
		for (const Hts::MeetingDirector::Meeting& M : World->Director().Meetings()) Ms += FString::Printf(TEXT(" #%d road %d A%d/B%d gap %.0f width %.1f need %.1f %s %s |"), M.Id, M.Road, static_cast<int32>(M.ColA.size()), static_cast<int32>(M.ColB.size()), M.Gap, M.Width, M.Need, M.bBlocked ? TEXT("BLOCKED") : TEXT(""), UTF8_TO_TCHAR(M.Why.c_str()));
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Meetings:%s hint %s"), *Ms, World->MeetingHint().bActive ? (World->MeetingHint().bWait ? TEXT("wait") : TEXT("move")) : TEXT("none"));
	}
#endif

	// the game: the steps this frame's time owes, on a worker, while the rest of the game frame runs (joined at the next Tick)
	if (bAsync && Steps > 0)
	{
		const double T0 = FPlatformTime::Seconds();
		PreStep(Steps * SimStepS);
		TaskSteps = Steps;
		TaskEvents.clear();
		bStepInFlight = true;
		Hts::TrafficWorld* W = World.Get();
		StepTask = UE::Tasks::Launch(UE_SOURCE_LOCATION, [this, W, Steps]()
		{
			const double S0 = FPlatformTime::Seconds();
			for (int32 I = 0; I < Steps; ++I)
			{
				W->Step(SimStepS);
				TaskEvents.insert(TaskEvents.end(), W->Events.begin(), W->Events.end());
			}
			TaskMs = (FPlatformTime::Seconds() - S0) * 1000.0;
		});
		PhaseMs[0] += (FPlatformTime::Seconds() - T0) * 1000.0; // the planner and the launch: the step itself is off the game thread
	}
}

void UHtsTrafficSubsystem::JoinStep()
{
	const double W0 = FPlatformTime::Seconds();
	WaitStep();
	const double W1 = FPlatformTime::Seconds();
	WaitMs_ = (W1 - W0) * 1000.0;
	PhaseMs[5] = 0.0;
	if (!bStepInFlight) return;
	bStepInFlight = false;
	StepTask = UE::Tasks::FTask();
	for (const DriverEvent& E : TaskEvents) QueueSignal(E.What, E.AgentId);
	TaskEvents.clear();
	if (TaskSteps > 0) LastStepMs_ = TaskMs / TaskSteps;
	if (World.IsValid()) PostStep();
	PhaseMs[5] = (FPlatformTime::Seconds() - W1) * 1000.0;
}

void UHtsTrafficSubsystem::PreStep(double Dt)
{
	// the live observer (editor: the viewport camera; the game: the player), so the planner spawns/despawns around wherever
	// the tester actually is, not just once at a fixed point (the bug the producer hit — see ObserverPos's own comment).
	const std::vector<SpawnObserver> Observers{ SpawnObserver{ Vec2(ObserverPos.X, ObserverPos.Y), Vec2(0.0, 0.0) } };
	// the game keeps a spawn or despawn out of the player's forward view (D43); the editor test has no player camera to
	// check against, so it relies on the ring/radius distances alone, as before. For the first 10 s after auto-start, a
	// second, wider check (the whole forward half within 300 m, not just the view cone) is OR'd in: the player must never
	// see something appear or vanish right in their path the moment traffic turns on (producer, 2026-10-24).
	std::function<bool(const Vec2&)> IsVisible = nullptr;
	if (bAutoStarted)
	{
		IsVisible = MakeCameraVisibilityCheck();
		if (TimeSinceAutoStart < 10.0f)
		{
			std::function<bool(const Vec2&)> CameraCheck = IsVisible;
			std::function<bool(const Vec2&)> StartupCheck = MakeStartupExclusionCheck();
			IsVisible = [CameraCheck, StartupCheck](const Vec2& P)
			{
				return (CameraCheck && CameraCheck(P)) || (StartupCheck && StartupCheck(P));
			};
		}
	}
	Planner->Update(*World, Observers, Dt, IsVisible);
	if (bAutoStarted && !bAutoSpawned)
	{
		PrefillAwayFromObserver(150.0); // the game's own first fill, same mechanism as the editor's Spawn button, plus the 120 m safety net
		// the welcome set (D74): 3-5 vehicles within 300 m on the player's own road, ahead and behind, in plain view, so the first minute of a drive
		// shows traffic (the fill above keeps 150 m and the forward half within 300 m empty on purpose, and the producer drove off into nothing)
		const int Welcomed = Planner->Welcome(*World, Observers[0], -1, 4, 300.0, 60.0);
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: welcome set of %d vehicle(s) within 300 m of (%.0f, %.0f)"), Welcomed, ObserverPos.X, ObserverPos.Y);
		bAutoSpawned = true;
	}
	UpdatePlayerBody(); // before the step: every driver reads the truck where it is now
}

void UHtsTrafficSubsystem::PostStep()
{
	SampleMotion();
	// shortcut: mid/far instances move with the steps (20 Hz): beyond TierAActorRadius a step of under a metre is not seen; upgrade if a
	// long view shows it
	SyncMidFarInstances();
}

void UHtsTrafficSubsystem::SampleMotion()
{
	// the near vehicles' brain samples for the motion layer (a little beyond tier A, so a vehicle coming into it already has two)
	TSet<int32> Seen;
	const int32 Count = World->VehicleCount();
	const double Reach = TierAActorRadius + 50.0;
	for (int32 I = 0; I < Count; ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		if (V.bRemove) continue; // handed over (a wreck) or despawned: it leaves at the next step, no actor or body until then
		const VehiclePose Pose = World->PoseOf(V);
		if (FVector2D::Distance(FVector2D(Pose.Position.X, Pose.Position.Y), ObserverPos) > Reach || V.Brain.Type == nullptr) continue;
		Seen.Add(V.Brain.Id);
		FMotionTrack& T = MotionTracks.FindOrAdd(V.Brain.Id);
		if (!T.bHasClass)
		{
			T.Class = MotionClassOf(*V.Brain.Type);
			T.bHasClass = true;
		}
		// the drawn model's own axles (its catalogue hubs) from the first sample on, so nothing moves when its actor appears; the brain's
		// figures for a vehicle no model draws
		if (!T.bHasAxles)
		{
			if (const FHtsCataloguePart* Part = PartForCategory(V.Brain.Type->Category, V.Brain.Id))
			{
				AHtsTrafficPartVehicleActor::MotionAxlesOf(Part->HubsM, Part->Rig, T.FrontAheadM, T.WheelbaseM);
				T.Class.MaxSteerDeg = Part->Rig.MaxSteerDeg; // one lock for the geometry and the drawn wheels: the rig file's
			}
			T.bHasAxles = true;
		}
		T.Prev = T.Cur;
		T.Cur = SampleOf(*World, V, T.FrontAheadM, T.WheelbaseM);
		if (!T.Prev.bValid) T.Prev = OneStepBefore(T.Cur, SimStepS); // a first sample: drawn moving at once
		LinkSamples(T.Prev, T.Cur);
	}
	for (auto It = MotionTracks.CreateIterator(); It; ++It) if (!Seen.Contains(It.Key())) It.RemoveCurrent();
}

bool UHtsTrafficSubsystem::NearestRoadPose(const FVector& WorldCm, const FVector& Facing, double MaxM, FVector& OutCm, float& OutYawDeg, float& OutPitchDeg) const
{
	if (!World.IsValid() || !Locator.IsValid()) return false;
	RoadLocation Loc;
	Vec3 Pos;
	if (!Locator->Nearest(Vec3(WorldCm.X * 0.01, WorldCm.Y * 0.01, WorldCm.Z * 0.01), MaxM, Loc, Pos)) return false;
	double YawRad = 0.0, PitchRad = 0.0;
	if (!Locator->NearestRoadHeading(Loc.Road, Loc.S, Vec2(Facing.X, Facing.Y), YawRad, PitchRad)) return false;
	OutCm = FVector(Pos.X * 100.0, Pos.Y * 100.0, Pos.Z * 100.0);
	OutYawDeg = static_cast<float>(FMath::RadiansToDegrees(YawRad));
	OutPitchDeg = static_cast<float>(FMath::RadiansToDegrees(PitchRad));
	return true;
}

void UHtsTrafficSubsystem::UpdatePlayerBody()
{
	bHasPlayerBody = false;
	if (!World.IsValid() || !Locator.IsValid()) return;
	AActor* PlayerActor = PlayerActorOverride.Get();
	if (!PlayerActor && bAutoStarted)
	{
		UWorld* GameWorld = GetWorld();
		APlayerController* PC = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr;
		PlayerActor = PC ? PC->GetPawn() : nullptr;
	}
	if (!PlayerActor)
	{
		World->ClearPlayer();
		return;
	}

	// the box of the colliding parts (hull, cab, load bed: what a car would hit), in the truck's own frame, every frame: a pawn rebuilds
	// its boxes when its vehicle changes, and a dozen components cost microseconds
	const FBox Local = PlayerActor->CalculateComponentsBoundingBoxInLocalSpace(false);
	if (!Local.IsValid || Local.ContainsNaN())
	{
		World->ClearPlayer();
		return;
	}
	const FTransform T = PlayerActor->GetActorTransform();
	const FVector Extent = Local.GetExtent() * T.GetScale3D().GetAbs();
	PlayerCentreCm = T.TransformPosition(Local.GetCenter());
	const FVector GroundCm = T.TransformPosition(FVector(Local.GetCenter().X, Local.GetCenter().Y, Local.Min.Z));
	PlayerVelocityCmS = PlayerActor->GetVelocity();
	PlayerRadiusCm = static_cast<float>(Extent.Size());
	const FVector Forward = T.GetUnitAxis(EAxis::X);
	PlayerFacing = Forward;
	PlayerHalfSizeCm = Extent;

	// the truck as its front and rear halves, each on the road under it (D79: one box turned against the road made it a 5-10.5 m wall in a
	// hairpin); the core takes both (D80: the scans ahead and beside see each half, the meeting director and junction control their cover);
	// PlayerBody is their cover for the logs and the shells
	Body B;
	if (Locator->MakePlayerParts(Vec2(PlayerCentreCm.X * 0.01, PlayerCentreCm.Y * 0.01), GroundCm.Z * 0.01, Vec2(Forward.X, Forward.Y),
			Vec2(PlayerVelocityCmS.X * 0.01, PlayerVelocityCmS.Y * 0.01), Extent.X * 0.01, Extent.Y * 0.01, PlayerHintRoad, PlayerParts) > 0 &&
		Locator->MergePlayerParts(PlayerParts, B))
	{
		World->SetPlayerParts(PlayerParts);
		PlayerBody = B;
		PlayerHintRoad = B.Road;
		bHasPlayerBody = true;
	}
	else
	{
		World->ClearPlayer(); // off the road (a field, a yard): the traffic keeps no stale truck on the road it left
	}
}

void UHtsTrafficSubsystem::UpdateBodies(float Dt)
{
	if (!World.IsValid()) return;

	// ghost or solid: about 30 m or 3 s before contact with the truck (Docs/TRAFFIC_SYSTEM.md 7.5), never inside it; and the swept contact
	// prediction of the same section: a crash seen coming a few frames ahead hands the car to physics before the touch, so the truck meets a
	// body with a mass and shoves it, instead of a kinematic wall that stops it dead (Play, 2026-10-26: 16 m/s to 3 m/s on a rickshaw)
	SolidNow = 0;
	const auto ToM = [](const FVector& Cm) { return Vec3(Cm.X * 0.01, Cm.Y * 0.01, Cm.Z * 0.01); };
	const ContactBox PlayerBox{ Vec2(PlayerCentreCm.X * 0.01, PlayerCentreCm.Y * 0.01), Vec2(PlayerFacing.X, PlayerFacing.Y), PlayerHalfSizeCm.X * 0.01, PlayerHalfSizeCm.Y * 0.01,
		Vec2(PlayerVelocityCmS.X * 0.01, PlayerVelocityCmS.Y * 0.01), PlayerCentreCm.Z * 0.01, PlayerHalfSizeCm.Z * 0.01 }; // with its height: a car under the deck or on the switchback below is no contact
	const double Horizon = FMath::Max(3.0 * Dt, 0.1); // a few frames
	const auto Gate = [&](UHtsTrafficShellComponent* Shell)
	{
		if (!Shell || Shell->IsWreck()) return;
		bool bSolid = false;
		if (bHasPlayerBody)
		{
			const FVector C = Shell->GetComponentLocation();
			const double Gap = (FVector::Distance(C, PlayerCentreCm) - PlayerRadiusCm - Shell->BoundingRadiusCm()) * 0.01;
			const double Closing = ClosingSpeed(ToM(PlayerCentreCm), ToM(PlayerVelocityCmS), ToM(C), ToM(Shell->GetKinematicVelocity()));
			bSolid = UpdateSolid(Shell->IsSolid(), Gap, Closing, ContactRule);
			if (bSolid)
			{
				const FVector F = Shell->GetForwardVector(), Ext = Shell->GetScaledBoxExtent(), V = Shell->GetKinematicVelocity();
				const ContactBox CarBox{ Vec2(C.X * 0.01, C.Y * 0.01), Vec2(F.X, F.Y), Ext.X * 0.01, Ext.Y * 0.01, Vec2(V.X * 0.01, V.Y * 0.01), C.Z * 0.01, Ext.Z * 0.01 };
				if (PredictHardContact(PlayerBox, CarBox, Horizon, ContactRule))
				{
					Shell->RequestWreck();
					UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: a crash with the player seen coming on %s (player %.1f m/s, car %.1f m/s, gap %.2f m): handed over to physics"),
						Shell->GetOwner() ? *Shell->GetOwner()->GetName() : TEXT("?"), PlayerVelocityCmS.Size() * 0.01, V.Size() * 0.01, Gap);
				}
			}
		}
		Shell->Rule = ContactRule;
		Shell->SetSolid(bSolid);
		SolidNow += bSolid ? 1 : 0;
	};
	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors) if (Pair.Value) Gate(Pair.Value->Shell);
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors) if (Pair.Value) Gate(Pair.Value->Shell);

	// crashes (a hit event, or the prediction above): those vehicles leave the simulation and belong to physics from now on
	struct FHandover { int32 Id; AActor* Actor; UHtsTrafficShellComponent* Shell; };
	TArray<FHandover> Handovers;
	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors)
		if (AHtsTrafficPartVehicleActor* A = Pair.Value.Get()) if (A->Shell && A->Shell->WantsWreck()) Handovers.Add({ Pair.Key, A, A->Shell });
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors)
		if (AHtsTrafficVehicleActor* A = Pair.Value.Get()) if (A->Shell && A->Shell->WantsWreck()) Handovers.Add({ Pair.Key, A, A->Shell });
	for (const FHandover& H : Handovers) HandOverToPhysics(H.Id, H.Actor, H.Shell);

	// wrecks: an obstacle for the traffic while they lie on a road; cleared once out of sight after 30 s, after two minutes in any case
	if (Wrecks.Num() == 0 && !bWreckObstacles) return;
	World->ClearObstacles();
	const std::function<bool(const Vec2&)> Visible = MakeCameraVisibilityCheck();
	for (int32 I = Wrecks.Num() - 1; I >= 0; --I)
	{
		FHtsWreck& W = Wrecks[I];
		AActor* A = W.Actor.Get();
		if (!A) { Wrecks.RemoveAt(I); continue; }
		W.Age += Dt;
		const FVector P = A->GetActorLocation(); // the shell is the root of a wreck: this is the box centre
		const bool bSeen = Visible && Visible(Vec2(P.X * 0.01, P.Y * 0.01)) && FVector::Dist2D(P, PlayerCentreCm) < 30000.0;
		const UHtsTrafficShellComponent* Shell = Cast<UHtsTrafficShellComponent>(A->GetRootComponent());
		const FVector Extent = Shell ? Shell->GetScaledBoxExtent() : FVector(200.0, 85.0, 75.0);
		const FVector F = A->GetActorForwardVector();
		// a wreck never stays heaped against the truck (28 Oct): at rest within a metre of it (or on it) for 2 s, it goes, seen or not
		ContactBox Near = PlayerBox;
		Near.HalfLen += 1.0;
		Near.HalfWidth += 1.0;
		Near.HalfHeight += 1.0; // one lying on the cab too
		const ContactBox Mine{ Vec2(P.X * 0.01, P.Y * 0.01), Vec2(F.X, F.Y), Extent.X * 0.01, Extent.Y * 0.01, Vec2(0.0, 0.0), P.Z * 0.01, Extent.Z * 0.01 };
		const bool bAtRest = Shell && Shell->GetPhysicsLinearVelocity().Size() < 50.0;
		W.AgainstPlayer = bHasPlayerBody && bAtRest && BoxesOverlap(Near, Mine) ? W.AgainstPlayer + Dt : 0.0f;
		if ((W.Age > 30.0f && !bSeen) || W.Age > 120.0f || W.AgainstPlayer > 2.0f)
		{
			if (W.AgainstPlayer > 2.0f) UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: a wreck at rest against the truck removed after %.1f s (%s)"), W.Age, *A->GetName());
			A->Destroy();
			Wrecks.RemoveAt(I);
			continue;
		}
		Body B;
		if (Locator.IsValid() && Locator->MakePlayerBody(Vec2(P.X * 0.01, P.Y * 0.01), (P.Z - Extent.Z) * 0.01, Vec2(F.X, F.Y), Vec2(0.0, 0.0), Extent.X * 0.01, Extent.Y * 0.01, -1, B))
		{
			B.bIsPlayer = false;
			World->AddObstacle(B);
		}
	}
	bWreckObstacles = Wrecks.Num() > 0;
}

void UHtsTrafficSubsystem::HandOverToPhysics(int32 VehicleId, AActor* Actor, UHtsTrafficShellComponent* Shell)
{
	const WorldVehicle* V = World.IsValid() ? World->Find(VehicleId) : nullptr;
	const float MassKg = V && V->Brain.Type ? static_cast<float>(V->Brain.Type->MassKg) : 1200.0f;
	TierAPartActors.Remove(VehicleId);
	TierAActors.Remove(VehicleId);
	if (World.IsValid() && V) World->Remove(VehicleId);
	Shell->BecomeWreck(MassKg);
	Wrecks.Add(FHtsWreck{ Actor, 0.0f });
	TestLog(FString::Printf(TEXT("WRECK t %.2f vehicle %d mass %.0f kg at %.1f %.1f, %d wreck(s)"), TestClock, VehicleId, MassKg, Actor->GetActorLocation().X * 0.01, Actor->GetActorLocation().Y * 0.01, Wrecks.Num()));
}

void UHtsTrafficSubsystem::DestroyWrecks()
{
	for (const FHtsWreck& W : Wrecks) if (AActor* A = W.Actor.Get()) A->Destroy();
	Wrecks.Empty();
	if (bWreckObstacles && World.IsValid()) World->ClearObstacles();
	bWreckObstacles = false;
}

void UHtsTrafficSubsystem::SetQuality(Hts::QualityLevel Level)
{
	JoinStep();
	Quality = Level;
	if (Planner.IsValid()) Planner->Params.Profile = ProfileFor(Level);
}

void UHtsTrafficSubsystem::SpawnOnHeroRoad()
{
	JoinStep();
	if (!World.IsValid() || !Planner.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Spawn: no graph loaded")); return; }
	if (UWorld* W = GetWorld()) DestroyLeftoverTrafficActors(*W, true); // a saved one World Partition loaded since Initialize
	// an editor test needs cars close to the camera right away, not only 150 m+ out (the shipped RingInner/PrefillInner are
	// sized for the real game, where "out of sight" — not a short ring — is what keeps a spawn invisible).
	Planner->Params.RingInner = TestRingInnerM;
	Planner->Params.PrefillInner = TestRingInnerM;
	const std::vector<SpawnObserver> Observers{ SpawnObserver{ Vec2(ObserverPos.X, ObserverPos.Y), Vec2(0.0, 0.0) } };
	Planner->Prefill(*World, Observers);
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Spawn: %d vehicles around (%.0f, %.0f)"), VehicleCount(), ObserverPos.X, ObserverPos.Y);
}

void UHtsTrafficSubsystem::PrefillAwayFromObserver(double InnerRingM)
{
	JoinStep();
	if (!World.IsValid() || !Planner.IsValid()) return;

	Planner->Params.RingInner = InnerRingM;
	Planner->Params.PrefillInner = InnerRingM;
	const std::vector<SpawnObserver> Observers{ SpawnObserver{ Vec2(ObserverPos.X, ObserverPos.Y), Vec2(0.0, 0.0) } };
	const std::function<bool(const Vec2&)> IsVisible = bAutoStarted ? MakeCameraVisibilityCheck() : nullptr;
	Planner->Prefill(*World, Observers, IsVisible);

	// safety net: never trust the ring alone — remove anything that still ended up within 120 m of the observer (producer,
	// 2026-10-24: a white SUV spawned 3 m ahead of the player despite the ring).
	TArray<int32> TooCloseIds;
	const int32 Count = World->VehicleCount();
	for (int32 I = 0; I < Count; ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		const VehiclePose Pose = World->PoseOf(V);
		if (FVector2D::Distance(FVector2D(Pose.Position.X, Pose.Position.Y), ObserverPos) < 120.0) TooCloseIds.Add(V.Brain.Id);
	}
	for (int32 Id : TooCloseIds) World->Remove(Id);
	if (TooCloseIds.Num() > 0)
		UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: removed %d vehicle(s) spawned within 120 m of the observer"), TooCloseIds.Num());
}

int32 UHtsTrafficSubsystem::DumpVehicles(double RadiusM)
{
	JoinStep();
	if (!World.IsValid() || !Net.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Dump: no traffic world")); return 0; }
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Dump: observer (%.1f, %.1f), radius %.0f m, %d vehicles in the world"), ObserverPos.X, ObserverPos.Y, RadiusM, World->VehicleCount());
	int32 Logged = 0;
	for (int32 I = 0; I < World->VehicleCount(); ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		const Driver& D = V.Brain;
		const VehiclePose Pose = World->PoseOf(V);
		if (FVector2D::Distance(FVector2D(Pose.Position.X, Pose.Position.Y), ObserverPos) > RadiusM) continue;
		const bool bJunction = Net->IsConnectorRoad(D.RoadId);
		const Road& R = Net->RoadOf(D.RoadId);
		const double Hw = R.HalfWidth(D.S);
		const GraphRoad* G = bJunction ? nullptr : &Net->GraphRoadOf(D.RoadId);
		FString Drawn = TEXT("no actor (mid/far instance)");
		const AActor* A = nullptr;
		if (const TObjectPtr<AHtsTrafficPartVehicleActor>* P = TierAPartActors.Find(D.Id)) A = P->Get();
		else if (const TObjectPtr<AHtsTrafficVehicleActor>* S = TierAActors.Find(D.Id)) A = S->Get();
		if (A != nullptr)
		{
			const FVector L = A->GetActorLocation() / 100.0;
			Drawn = FString::Printf(TEXT("actor (%.1f, %.1f, %.1f), %.2f m from the brain pose in plan"), L.X, L.Y, L.Z, FVector2D::Distance(FVector2D(L.X, L.Y), FVector2D(Pose.Position.X, Pose.Position.Y)));
		}
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Dump: id %d %s | road %d %s cls %d | s %.1f d %+.2f dir %+d v %.1f %s | hw %.2f body half width %.2f beyond the edge %+.2f m | brain (%.1f, %.1f, %.1f) | %s"),
			D.Id, D.Type ? UTF8_TO_TCHAR(D.Type->Name.c_str()) : TEXT("?"), D.RoadId, bJunction ? TEXT("(junction path)") : UTF8_TO_TCHAR(G->Key.c_str()), G ? G->Cls : -1, D.S, D.D, D.Dir, D.V,
			UTF8_TO_TCHAR(ToString(D.State)), Hw, D.HalfWidth(), FMath::Abs(D.D) + D.HalfWidth() - Hw, Pose.Position.X, Pose.Position.Y, Pose.Position.Z, *Drawn);
		++Logged;
	}
	return Logged;
}

void UHtsTrafficSubsystem::ClearVehicles()
{
	JoinStep();
	DestroyWrecks();
	for (FHtsHornPlay& P : HornPlays) if (UAudioComponent* V = P.Voice.Get()) V->Stop();
	HornPlays.Empty();
	FlashUntil.Empty();
	Lamps.Empty();
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors)
		if (AHtsTrafficVehicleActor* Actor = Pair.Value.Get()) Actor->Destroy();
	TierAActors.Empty();

	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors)
		if (AHtsTrafficPartVehicleActor* Actor = Pair.Value.Get()) Actor->Destroy();
	TierAPartActors.Empty();

	if (MidFarActor) MidFarActor->ClearAllInstances();
	MidFarInstances.Empty();
	MotionTracks.Empty(); // vehicle ids start again with the new world below
	SimCarry = 0.0;
	DisplayTime = -1.0;

	if (!World.IsValid() || !Net.IsValid()) return;
	World = MakeUnique<TrafficWorld>();
	World->Init(*Net, WorldParams());
	ApplyModelAvailability(*World);
	LampWas.Empty();
	SetAmbient(Daylight, FogVisibilityM);
	World->Params.Wetness = RoadWetness;
}

void UHtsTrafficSubsystem::SyncTierAActors(float Dt)
{
	UWorld* GameWorld = GetWorld();
	if (!World.IsValid() || !GameWorld) return;

	TSet<int32> LivePartIds, LiveSkeletalIds;
	++DrawFrame;
	const int32 Count = World->VehicleCount();
	LivePartIds.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		if (V.bRemove) continue; // handed over (a wreck) or despawned: it leaves at the next step, no actor or body until then
		const VehiclePose Pose = World->PoseOf(V);
		const FVector2D PosM(Pose.Position.X, Pose.Position.Y);
		if (FVector2D::Distance(PosM, ObserverPos) > TierAActorRadius) continue; // outside tier A: gets a cheap instanced body instead (SyncMidFarInstances)

		const VehicleCategory Category = V.Brain.Type != nullptr ? V.Brain.Type->Category : VehicleCategory::Hatchback;
		const FVector LocationCm(Pose.Position.X * 100.0, Pose.Position.Y * 100.0, Pose.Position.Z * 100.0);
		if (!IsDrawableTransform(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Pose.Heading), 0.0), LocationCm)))
		{
			ReportUndrawable(V.Brain.Id, TEXT("tier-A actor (brain pose)"), FTransform(FRotator::ZeroRotator, LocationCm));
			LivePartIds.Add(V.Brain.Id); // keeps its actor where it last was, rather than a NaN; a new one is not made
			LiveSkeletalIds.Add(V.Brain.Id);
			continue;
		}
		// what to show: the motion layer between the brain's last two steps (one step late), else the brain's own pose (a vehicle that has
		// no samples yet: its first frame)
		FMotionTrack* Track = MotionTracks.Find(V.Brain.Id);
		Hts::ShownPose Shown;
		Hts::BrainSample Sample;
		bool bShown = Track && Track->Cur.bValid;
		if (bShown)
		{
			Sample = Hts::Interpolate(Track->Prev, Track->Cur, DisplayTime);
			const double L = Track->WheelbaseM > 0.0 ? Track->WheelbaseM : 1.2 * V.Brain.HalfLen();
			Shown = Hts::MotionStep(Sample, L, Track->Class, static_cast<unsigned>(V.Brain.Id), Dt, Track->State);
			const FTransform ShownT(FRotator(FMath::RadiansToDegrees(Shown.Pitch), FMath::RadiansToDegrees(Shown.Yaw), FMath::RadiansToDegrees(Shown.Roll + Shown.Lean)),
				FVector(Shown.FrontAxle.X * 100.0, Shown.FrontAxle.Y * 100.0, Sample.FrontTarget.Z * 100.0));
			if (!IsDrawableTransform(ShownT) || !FMath::IsFinite(Shown.Centre.X) || !FMath::IsFinite(Shown.Centre.Y) || !FMath::IsFinite(Shown.Steer) || !FMath::IsFinite(Sample.Speed))
			{
				ReportUndrawable(V.Brain.Id, TEXT("tier-A actor (motion layer)"), ShownT);
				bShown = false; // the brain's own pose, which passed the check above
			}
		}

		if (const FHtsCataloguePart* Part = PartForCategory(Category, V.Brain.Id))
		{
			LivePartIds.Add(V.Brain.Id);
			TObjectPtr<AHtsTrafficPartVehicleActor>* Existing = TierAPartActors.Find(V.Brain.Id);
			AHtsTrafficPartVehicleActor* Actor = Existing ? Existing->Get() : nullptr;
			if (!Actor)
			{
				Actor = GameWorld->SpawnActor<AHtsTrafficPartVehicleActor>(FVector::ZeroVector, FRotator::ZeroRotator, MakeTransientSpawnParams());
				if (!Actor) continue;
				UStaticMesh* BodyMesh = LoadOrReport(Part->Body, *FString::Printf(TEXT("%s body"), *Part->Id), LastAssetError);
				TArray<UStaticMesh*> WheelMeshes;
				WheelMeshes.Reserve(Part->WheelMeshes.Num());
				for (int32 W = 0; W < Part->WheelMeshes.Num(); ++W) WheelMeshes.Add(LoadOrReport(Part->WheelMeshes[W], *FString::Printf(TEXT("%s wheel %d"), *Part->Id, W), LastAssetError));
				Actor->SetupFromCatalogue(BodyMesh, WheelMeshes, Part->HubsM, Part->Rig);
				if (WearsCarPaint(Category)) HtsTrafficPaint::Apply(Actor->Body, BodyMesh, PaintFixes);
				TierAPartActors.Add(V.Brain.Id, Actor);
				UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: part-mesh actor (%s) spawned for vehicle %d at (%.0f, %.0f), %d tier-A actors now"), *Part->Id, V.Brain.Id, Pose.Position.X, Pose.Position.Y, TierAActorCount());
			}
			// the road under its wheels: traced every frame within 60 m of the camera, every third frame further out (in between carried on
			// along its grade, Hts::GroundAhead): the traces were most of the drawing's cost
			// and its wheels turned every frame within 150 m, every third further out (a wheel's spin is not seen there)
			const double Seen = FVector2D::Distance(PosM, ObserverPos);
			const uint32 Turn = (DrawFrame + static_cast<uint32>(V.Brain.Id)) % 3u;
			if (bShown) Actor->DriveShown(Shown, Sample.FrontTarget.Z, static_cast<float>(Sample.Speed), Dt, Seen < 60.0 || Turn == 0u, Seen < 150.0 || Turn == 1u, Sample.Grade);
			else Actor->DriveTo(LocationCm, static_cast<float>(Pose.Heading), static_cast<float>(Pose.Speed), Dt);
			if (Actor->GetWheelsOffRoad() > 0 && Actor->GetHighestOffRoadM() > 0.5) ReportWheelOverWall(V, Actor->GetWheelsOffRoad(), Actor->GetHighestOffRoadM());
		}
		else
		{
			LiveSkeletalIds.Add(V.Brain.Id);
			TObjectPtr<AHtsTrafficVehicleActor>* Existing = TierAActors.Find(V.Brain.Id);
			AHtsTrafficVehicleActor* Actor = Existing ? Existing->Get() : nullptr;
			if (!Actor)
			{
				Actor = GameWorld->SpawnActor<AHtsTrafficVehicleActor>(FVector::ZeroVector, FRotator::ZeroRotator, MakeTransientSpawnParams());
				if (!Actor) continue;
				Actor->SetMesh(MeshForCategory(Category));
				TierAActors.Add(V.Brain.Id, Actor);
				UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: pack-mesh actor spawned for vehicle %d at (%.0f, %.0f), %d tier-A actors now"), V.Brain.Id, Pose.Position.X, Pose.Position.Y, TierAActorCount());
			}
			if (bShown) Actor->DriveTo(FVector(Shown.Centre.X * 100.0, Shown.Centre.Y * 100.0, Sample.FrontTarget.Z * 100.0), static_cast<float>(Shown.Yaw), static_cast<float>(Sample.Speed), Dt);
			else Actor->DriveTo(LocationCm, static_cast<float>(Pose.Heading), static_cast<float>(Pose.Speed), Dt);
		}
	}

	for (auto It = TierAPartActors.CreateIterator(); It; ++It)
	{
		if (LivePartIds.Contains(It.Key())) continue;
		if (AHtsTrafficPartVehicleActor* Actor = It.Value().Get()) Actor->Destroy();
		It.RemoveCurrent();
	}
	for (auto It = TierAActors.CreateIterator(); It; ++It)
	{
		if (LiveSkeletalIds.Contains(It.Key())) continue;
		if (AHtsTrafficVehicleActor* Actor = It.Value().Get()) Actor->Destroy();
		It.RemoveCurrent();
	}
}

const FHtsCataloguePart* UHtsTrafficSubsystem::PartForCategory(Hts::VehicleCategory Category, int32 VehicleId) const
{
	if (const FString* Forced = TestPartOverride.Find(VehicleId)) // a test car asked for one model (traffic_test_args.json)
		if (const FHtsCataloguePart* P = CatalogueParts.Find(*Forced)) return P;
	// by the catalogue's weights, stable for the vehicle's whole life (Hts::ModelPicker); null: the category has no model (ApplyModelAvailability spawns none of it)
	const CatalogueModel* M = Picker.Pick(Category, VehicleId);
	return M ? CatalogueParts.Find(FString(UTF8_TO_TCHAR(M->Id.c_str()))) : nullptr;
}

void UHtsTrafficSubsystem::ApplyModelAvailability(Hts::TrafficWorld& InWorld) const
{
	// a vehicle with no rigged catalogue model is not spawned at all rather than shown as something else. The store pack's vehicles
	// (VehicleVarietyVol2: a sedan, an SUV, a US box truck, a campervan) are no longer a fallback (producer, 2026-10-26: "they move
	// wrongly"; and a campervan or a US box truck on a Kumaon hill road is not believable, ENGINEERING_RULES rule 11); the only catalogue
	// bike has weight 0 on purpose (maker names in its textures)
	FString Off;
	for (VehicleType& T : InWorld.Types)
	{
		if (Picker.Has(T.Category)) continue;
		T.DayWeight = T.NightWeight = 0.0;
		Off += (Off.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(UTF8_TO_TCHAR(T.Name.c_str()));
	}
	if (!Off.IsEmpty()) UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: not spawned, no model to show them with: %s"), *Off);
}

void UHtsTrafficSubsystem::SyncMidFarInstances()
{
	UWorld* GameWorld = GetWorld();
	if (!World.IsValid() || !GameWorld) return;

	if (MidFarActor && !IsValid(MidFarActor)) // destroyed under us (the leftover sweep, a level change): its components and indices are gone too
	{
		UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: the mid/far instance holder was destroyed; %d instance(s) made again"), MidFarInstances.Num());
		MidFarActor = nullptr;
		MidFarInstances.Empty();
		PaintedInstanceComponents.Empty();
	}
	if (!MidFarActor)
	{
		MidFarActor = GameWorld->SpawnActor<AHtsTrafficMidFarActor>(FVector::ZeroVector, FRotator::ZeroRotator, MakeTransientSpawnParams());
		if (!MidFarActor) return;
		if (UStaticMesh* M = LoadOrReport(SedanStaticMesh, TEXT("SedanStaticMesh"), LastAssetError)) MidFarActor->SedanISM->SetStaticMesh(M);
		if (UStaticMesh* M = LoadOrReport(SuvStaticMesh, TEXT("SuvStaticMesh"), LastAssetError)) MidFarActor->SuvISM->SetStaticMesh(M);
		if (UStaticMesh* M = LoadOrReport(BoxTruckStaticMesh, TEXT("BoxTruckStaticMesh"), LastAssetError)) MidFarActor->BoxTruckISM->SetStaticMesh(M);
		if (UStaticMesh* M = LoadOrReport(CampervanStaticMesh, TEXT("CampervanStaticMesh"), LastAssetError)) MidFarActor->CampervanISM->SetStaticMesh(M);
	}

	// what each far vehicle wants this step, then the removals, then the updates and additions: a component's pending changes must never
	// hold an update of an index a removal later moves (2026-10-28, an editor crash in an instance update during the menu's flight)
	struct FWanted { int32 Id; UInstancedStaticMeshComponent* Comp; FTransform T; double Dist; };
	TArray<FWanted> Wanted;
	TSet<int32> LiveIds;
	const int32 Count = World->VehicleCount();
	for (int32 I = 0; I < Count; ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		if (V.bRemove) continue; // handed over (a wreck) or despawned: it leaves at the next step, no actor or body until then
		const VehiclePose Pose = World->PoseOf(V);
		const FVector2D PosM(Pose.Position.X, Pose.Position.Y);
		const double Dist = FVector2D::Distance(PosM, ObserverPos);
		if (Dist <= TierAActorRadius) continue; // tier A already has a real actor for this one

		const VehicleCategory MidFarCategory = V.Brain.Type != nullptr ? V.Brain.Type->Category : VehicleCategory::Hatchback;
		UInstancedStaticMeshComponent* Comp = nullptr;
		if (const FHtsCataloguePart* Part = PartForCategory(MidFarCategory, V.Brain.Id))
		{
			// one component per distinct catalogue body (a Hatchback might be any of 3 different Alto bodies), not per
			// category, body only — same shortcut as the pack categories below (no wheel animation this far out).
			Comp = MidFarActor->GetOrCreateComponent(Part->Id, LoadOrReport(Part->Body, *FString::Printf(TEXT("%s body (mid/far)"), *Part->Id), LastAssetError));
			if (Comp && WearsCarPaint(MidFarCategory) && !PaintedInstanceComponents.Contains(Comp))
			{
				HtsTrafficPaint::Apply(Comp, Comp->GetStaticMesh(), PaintFixes); // the same paint from afar as close up
				PaintedInstanceComponents.Add(Comp);
			}
		}
		else
		{
			Comp = MidFarActor->ComponentForCategory(MidFarCategory);
		}
		if (!Comp) continue;

		const FTransform T(FRotator(0.0, FMath::RadiansToDegrees(Pose.Heading), 0.0),
			FVector(Pose.Position.X * 100.0, Pose.Position.Y * 100.0, Pose.Position.Z * 100.0));
		if (!IsDrawableTransform(T)) { ReportUndrawable(V.Brain.Id, TEXT("mid/far instance"), T); continue; } // no body this step: never a NaN to the renderer
		LiveIds.Add(V.Brain.Id);
		Wanted.Add({ V.Brain.Id, Comp, T, Dist });
	}

	TArray<int32> ToRemove;
	for (const TPair<int32, FHtsMidFarInstance>& Pair : MidFarInstances)
		if (!LiveIds.Contains(Pair.Key)) ToRemove.Add(Pair.Key);
	for (const FWanted& W : Wanted) // its body changed (shouldn't happen, handled anyway), or its index is gone from its component
		if (const FHtsMidFarInstance* E = MidFarInstances.Find(W.Id))
			if (E->Component.Get() != W.Comp || !W.Comp->IsValidInstance(E->Index)) ToRemove.Add(W.Id);
	for (int32 VehicleId : ToRemove) RemoveMidFarInstance(VehicleId);

	// D77 (2026-10-28): one engine call per vehicle per step (UpdateInstanceTransform, each marking the render state dirty) cost 5 ms a frame with 330 far
	// instances; now a vehicle beyond twice the actor radius moves only when the governor's divisor says so (FarUpdateDue: one in N a step, each once in N
	// steps; within that reach every step), and each component gets ONE batch update of all its instances.
	// 2026-10-30 (perf step 4): the batch no longer marks the render state dirty. The engine already sends each changed instance to the renderer
	// (PrimitiveInstanceDataManager::TransformChanged); the dirty flag rebuilt every touched component's scene proxy 20 times a second, re-caching its
	// mesh draw commands (~1.6 ms of worker time a frame in the packaged trace, claude_temp/perf/r2/RESULTS.md section 4.4)
	++FarSyncStep;
	const int32 Divisor = Governor.FarUpdateDivisor();
	const double EveryStepWithin = 2.0 * TierAActorRadius;
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (const FWanted& W : Wanted)
	{
		if (FHtsMidFarInstance* E = MidFarInstances.Find(W.Id))
		{
			if (W.Dist > EveryStepWithin && !Hts::FarUpdateDue(W.Id, FarSyncStep, Divisor)) continue; // keeps the transform it has until its turn
			E->Last = W.T;
			Touched.Add(W.Comp);
		}
		else
		{
			MidFarInstances.Add(W.Id, FHtsMidFarInstance{ W.Comp, W.Comp->AddInstance(W.T, true), W.T });
		}
	}
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Batches;
	for (UInstancedStaticMeshComponent* Comp : Touched) Batches.Add(Comp).SetNum(Comp->GetInstanceCount());
	for (const TPair<int32, FHtsMidFarInstance>& Pair : MidFarInstances)
	{
		TArray<FTransform>* Arr = Batches.Find(Pair.Value.Component.Get());
		if (Arr && Arr->IsValidIndex(Pair.Value.Index)) (*Arr)[Pair.Value.Index] = Pair.Value.Last;
	}
	for (TPair<UInstancedStaticMeshComponent*, TArray<FTransform>>& B : Batches)
		if (B.Value.Num() > 0) B.Key->BatchUpdateInstancesTransforms(0, B.Value, true, false, true);
}

void UHtsTrafficSubsystem::ReportWheelOverWall(const Hts::WorldVehicle& V, int32 Wheels, double HighM)
{
	// a wheel traced a wall's or parapet's top (not taken as ground, Hts::FitWheels): the brain's line put the body past the road's edge. Its
	// road, s, d and the edge there, for the brain's own edge line (the parapet's face stands 0.30 m past the surface; at most every 2 s)
	++WallWheelCount;
	const double Now = FPlatformTime::Seconds();
	if (Now - WallLoggedAt < 2.0) return;
	WallLoggedAt = Now;
	const bool bRoad = Net.IsValid() && V.Brain.RoadId >= 0 && V.Brain.RoadId < Net->RoadCount();
	const double Hw = bRoad ? Net->RoadOf(V.Brain.RoadId).HalfWidth(V.Brain.S) : -1.0;
	const double Bay = bRoad ? (V.Brain.Dir > 0 ? Net->RoadOf(V.Brain.RoadId).BayLeftAt(V.Brain.S) : Net->RoadOf(V.Brain.RoadId).BayRightAt(V.Brain.S)) : -1.0;
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: vehicle %d has %d wheel(s) over a wall (%.2f m up), not taken as ground: road %d s %.1f d %.2f dir %d half width %.2f, its edge's bay %.2f, body half width %.2f, state %d; %d so far"),
		V.Brain.Id, Wheels, HighM, V.Brain.RoadId, V.Brain.S, V.Brain.D, V.Brain.Dir, Hw, Bay, V.Brain.HalfWidth(), static_cast<int32>(V.Brain.State), WallWheelCount);
}

void UHtsTrafficSubsystem::ReportUndrawable(int32 VehicleId, const TCHAR* What, const FTransform& T)
{
	// at most one line every 2 s, with how many were held back since the last one: the culprit's id, kind and numbers for the next run
	++UndrawableCount;
	const double Now = FPlatformTime::Seconds();
	if (Now - UndrawableLoggedAt < 2.0) return;
	UndrawableLoggedAt = Now;
	const FVector P = T.GetLocation(), S = T.GetScale3D();
	const FQuat Q = T.GetRotation();
	UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: vehicle %d %s not drawn this step, broken transform (place %s, scale %s, rotation %s); %d held back so far"),
		VehicleId, What, *P.ToString(), *S.ToString(), *Q.ToString(), UndrawableCount);
}

void UHtsTrafficSubsystem::RemoveMidFarInstance(int32 VehicleId)
{
	FHtsMidFarInstance* Entry = MidFarInstances.Find(VehicleId);
	if (!Entry) return;
	UInstancedStaticMeshComponent* Comp = Entry->Component.Get();
	const int32 RemovedIndex = Entry->Index;
	MidFarInstances.Remove(VehicleId);
	if (!Comp || !Comp->IsValidInstance(RemovedIndex)) return; // nothing of it left to remove (and nobody to move into its place)

	const int32 LastIndex = Comp->GetInstanceCount() - 1;
	Comp->RemoveInstance(RemovedIndex);
	if (RemovedIndex == LastIndex) return; // nothing was swapped into its place

	// RemoveInstance swapped the last slot into the removed one: whoever held LastIndex on this component is now at RemovedIndex
	for (TPair<int32, FHtsMidFarInstance>& Pair : MidFarInstances)
	{
		if (Pair.Value.Component.Get() == Comp && Pair.Value.Index == LastIndex)
		{
			Pair.Value.Index = RemovedIndex;
			break;
		}
	}
}

int32 UHtsTrafficSubsystem::CountMisplacedMidFarInstances(double ToleranceCm) const
{
	WaitStep();
	int32 Bad = 0;
	for (const TPair<int32, FHtsMidFarInstance>& Pair : MidFarInstances)
	{
		const UInstancedStaticMeshComponent* Comp = Pair.Value.Component.Get();
		const WorldVehicle* V = World.IsValid() ? World->Find(Pair.Key) : nullptr;
		FTransform T;
		if (!Comp || !V || !Comp->GetInstanceTransform(Pair.Value.Index, T, true)) { ++Bad; continue; }
		const VehiclePose Pose = World->PoseOf(*V);
		if (FVector::Dist(T.GetLocation(), FVector(Pose.Position.X * 100.0, Pose.Position.Y * 100.0, Pose.Position.Z * 100.0)) > ToleranceCm) ++Bad;
	}
	return Bad;
}

bool UHtsTrafficSubsystem::IsDrawableTransform(const FTransform& T)
{
	const FVector P = T.GetLocation(), S = T.GetScale3D();
	const FQuat Q = T.GetRotation();
	if (P.ContainsNaN() || S.ContainsNaN() || Q.ContainsNaN() || !FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z)) return false;
	return P.GetAbsMax() < 1.0e7 && FMath::Abs(S.X) > 1e-3 && FMath::Abs(S.Y) > 1e-3 && FMath::Abs(S.Z) > 1e-3;
}

USkeletalMesh* UHtsTrafficSubsystem::MeshForCategory(Hts::VehicleCategory Category) const
{
	// the store pack's meshes: reached only for a category with no catalogue model, and ApplyModelAvailability spawns none of those (checked 2026-10-28:
	// every category of the traffic table has at least one rigged model), so this is a safety net, not a look the player sees.
	switch (Category)
	{
	case VehicleCategory::Suv:
	case VehicleCategory::Pickup:
		return LoadOrReport(SuvMesh, TEXT("SuvMesh"), LastAssetError);
	case VehicleCategory::MiniTruck:
	case VehicleCategory::Truck:
	case VehicleCategory::Tanker:
	case VehicleCategory::Bus:
		return LoadOrReport(BoxTruckMesh, TEXT("BoxTruckMesh"), LastAssetError);
	case VehicleCategory::Tractor:
		return LoadOrReport(CampervanMesh, TEXT("CampervanMesh"), LastAssetError);
	case VehicleCategory::Hatchback:
	case VehicleCategory::Motorbike:
	case VehicleCategory::Scooter:
	default:
		return LoadOrReport(SedanMesh, TEXT("SedanMesh"), LastAssetError);
	}
}

bool UHtsTrafficSubsystem::AddTollZone(const FVector2D& GameM, double OffsetD, double SpeedMps)
{
	WaitStep();
	if (!Net.IsValid()) return false;
	LaneZone Z;
	Z.OffsetD = OffsetD;
	Z.SpeedMps = SpeedMps;
	const int Road = Net->AddLaneZone(Vec2(GameM.X, GameM.Y), Z);
	UE_LOG(LogTemp, Log, TEXT("traffic: toll zone at %.0f, %.0f on road %d"), GameM.X, GameM.Y, Road);
	return Road >= 0;
}

void UHtsTrafficSubsystem::GetVehicleBoxesNear(const FVector& CentreCm, double RadiusM, TArray<ContactBox>& Out) const
{
	Out.Reset();
	const double R2 = FMath::Square(RadiusM * 100.0);
	const auto Add = [&](const UHtsTrafficShellComponent* Shell, const FVector& VelocityCmS, int32 Id)
	{
		const FVector C = Shell->GetComponentLocation();
		if (FVector::DistSquared2D(C, CentreCm) > R2) return;
		const FVector F = Shell->GetForwardVector().GetSafeNormal2D(), Ext = Shell->GetScaledBoxExtent();
		Out.Add(ContactBox{ Vec2(C.X * 0.01, C.Y * 0.01), Vec2(F.X, F.Y), Ext.X * 0.01, Ext.Y * 0.01, Vec2(VelocityCmS.X * 0.01, VelocityCmS.Y * 0.01), 0.0, 0.0, Id });
	};
	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors) if (Pair.Value && Pair.Value->Shell) Add(Pair.Value->Shell, Pair.Value->Shell->GetKinematicVelocity(), Pair.Key + 1);
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors) if (Pair.Value && Pair.Value->Shell) Add(Pair.Value->Shell, Pair.Value->Shell->GetKinematicVelocity(), Pair.Key + 1);
	for (const FHtsWreck& W : Wrecks)                          // physics has them: the shell is the root, the actor's velocity is the body's
		if (const AActor* A = W.Actor.Get())
			if (const UHtsTrafficShellComponent* Shell = Cast<UHtsTrafficShellComponent>(A->GetRootComponent())) Add(Shell, A->GetVelocity(), static_cast<int32>(A->GetUniqueID()));
}

double UHtsTrafficSubsystem::NearestVehicleDistanceM() const
{
	WaitStep();
	if (!World.IsValid()) return -1.0;
	double Best = -1.0;
	const int32 Count = World->VehicleCount();
	for (int32 I = 0; I < Count; ++I)
	{
		const VehiclePose Pose = World->PoseOf(World->VehicleAt(I));
		const double D = FVector2D::Distance(FVector2D(Pose.Position.X, Pose.Position.Y), ObserverPos);
		if (Best < 0.0 || D < Best) Best = D;
	}
	return Best;
}

void UHtsTrafficSubsystem::GetTierCounts(int32& OutNear, int32& OutMid, int32& OutFar) const
{
	WaitStep();
	OutNear = OutMid = OutFar = 0;
	if (!Planner.IsValid()) return;
	const SpawnStats& S = Planner->Stats();
	OutNear = S.TierCount[0];
	OutMid = S.TierCount[1];
	OutFar = S.TierCount[2];
}

void UHtsTrafficSubsystem::GetTierTargets(int32& OutNear, int32& OutMid, int32& OutFar) const
{
	WaitStep();
	OutNear = OutMid = OutFar = 0;
	if (!Planner.IsValid()) return;
	const SpawnStats& S = Planner->Stats();
	OutNear = S.TierTarget[0];
	OutMid = S.TierTarget[1];
	OutFar = S.TierTarget[2];
}

// ---- test hooks -------------------------------------------------------------------------------------------------------------------

namespace
{
	bool CategoryFromName(const FString& Name, VehicleCategory& Out)
	{
		static const TCHAR* Names[] = { TEXT("Hatchback"), TEXT("Suv"), TEXT("Pickup"), TEXT("MiniTruck"), TEXT("Bus"), TEXT("Truck"), TEXT("Tanker"),
			TEXT("Motorbike"), TEXT("Scooter"), TEXT("Tractor"), TEXT("ThreeWheeler"), TEXT("Mpv"), TEXT("Van") }; // Hts::VehicleCategory order
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I)
			if (Name.Equals(Names[I], ESearchCase::IgnoreCase)) { Out = static_cast<VehicleCategory>(I); return true; }
		return false;
	}

	bool ReadVector(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Field, A) || A->Num() < 3) return false;
		Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		return true;
	}
}

void UHtsTrafficSubsystem::LoadTestArgs()
{
	TestSpawns.Reset();
	TestPartOverride.Reset();
	TestLogPath.Reset();
	bTestCloseup = false;
	TestClock = TestLogTimer = 0.0f;
#if !UE_BUILD_SHIPPING
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Generated/traffic_test_args.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) return; // the normal case: no test
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Test: %s is not valid JSON, ignored"), *Path);
		return;
	}
	Root->TryGetStringField(TEXT("log"), TestLogPath);
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (Root->TryGetArrayField(TEXT("spawn"), Rows))
	{
		for (const TSharedPtr<FJsonValue>& Row : *Rows)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if (!Row.IsValid() || !Row->TryGetObject(O)) continue;
			FHtsTestSpawn S;
			double N = 0.0;
			if ((*O)->TryGetNumberField(TEXT("at"), N)) S.At = static_cast<float>(N);
			if ((*O)->TryGetNumberField(TEXT("ahead_m"), N)) S.AheadM = static_cast<float>(N);
			if ((*O)->TryGetNumberField(TEXT("speed"), N)) S.SpeedMs = static_cast<float>(FMath::Clamp(N, 0.0, 30.0));
			if ((*O)->TryGetNumberField(TEXT("when_road"), N)) S.WhenRoad = static_cast<int32>(N);
			if ((*O)->TryGetNumberField(TEXT("when_s_min"), N)) S.WhenSMin = static_cast<float>(N);
			if ((*O)->TryGetNumberField(TEXT("when_s_max"), N)) S.WhenSMax = static_cast<float>(N);
			(*O)->TryGetStringField(TEXT("category"), S.Category);
			(*O)->TryGetStringField(TEXT("part"), S.Part);
			FString Dir;
			S.bAgainst = (*O)->TryGetStringField(TEXT("dir"), Dir) && Dir.Equals(TEXT("against"), ESearchCase::IgnoreCase);
			TestSpawns.Add(S);
		}
	}
	const TSharedPtr<FJsonObject>* Close = nullptr;
	if (Root->TryGetObjectField(TEXT("closeup"), Close))
	{
		bTestCloseup = true;
		double N = 0.0;
		if ((*Close)->TryGetNumberField(TEXT("at"), N)) TestCloseupAt = static_cast<float>(N);
		ReadVector(*Close, TEXT("cam"), TestCamM);
		ReadVector(*Close, TEXT("look"), TestLookM);
	}
	bAudit = false;
	AuditTimer = AuditShotTimer = 0.0f;
	AuditShotIndex = AuditPhase = AuditPhaseFrames = 0;
	const TSharedPtr<FJsonObject>* Audit = nullptr;
	if (Root->TryGetObjectField(TEXT("audit"), Audit))
	{
		bAudit = true;
		double N = 0.0;
		if ((*Audit)->TryGetNumberField(TEXT("every"), N)) AuditEvery = static_cast<float>(FMath::Max(N, 0.1));
		if ((*Audit)->TryGetNumberField(TEXT("shot_every"), N)) AuditShotEvery = static_cast<float>(FMath::Max(N, 1.0));
		(*Audit)->TryGetStringField(TEXT("shots"), AuditShotsDir);
	}
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Test: %s: %d test vehicle(s), close camera %s, log %s"), *Path, TestSpawns.Num(), bTestCloseup ? TEXT("on") : TEXT("off"), *TestLogPath);
	TestLog(FString::Printf(TEXT("TEST START %d test vehicle(s), close camera %s"), TestSpawns.Num(), bTestCloseup ? TEXT("on") : TEXT("off")));
#endif
}

void UHtsTrafficSubsystem::TestLog(const FString& Line) const
{
	if (TestLogPath.IsEmpty()) return;
	FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *TestLogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void UHtsTrafficSubsystem::RunTestHooks(float Dt)
{
#if !UE_BUILD_SHIPPING
	if (TestSpawns.Num() == 0 && !bTestCloseup && !bAudit) return;
	TestClock += Dt;
	UWorld* GameWorld = GetWorld();
	if (!GameWorld || !World.IsValid() || !Net.IsValid()) return;
	if (bAudit) RunAudit(Dt);
	if (TestSpawns.Num() == 0 && !bTestCloseup) return;

	// the test vehicles: on the truck's own road, driving the way it faces, AheadM along it (negative: behind)
	for (FHtsTestSpawn& S : TestSpawns)
	{
		if (S.Id != INDEX_NONE || S.bGaveUp || TestClock < S.At || !bAutoSpawned) continue;
		// a place trigger waits, without a clock, for the truck to be on that road between those s
		if (S.WhenRoad != INDEX_NONE && S.TriggeredAt < 0.0f)
		{
			if (!bHasPlayerBody || PlayerBody.Road != S.WhenRoad || PlayerBody.S < S.WhenSMin || PlayerBody.S > S.WhenSMax) continue;
			S.TriggeredAt = TestClock;
			TestLog(FString::Printf(TEXT("TRIGGER t %.2f %s: the truck is on road %d at s %.1f"), TestClock, *S.Category, PlayerBody.Road, PlayerBody.S));
		}
		const bool bLate = TestClock > (S.TriggeredAt >= 0.0f ? S.TriggeredAt : S.At) + 15.0f;
		if (!bHasPlayerBody)
		{
			if (bLate) { S.bGaveUp = true; TestLog(FString::Printf(TEXT("GAVE UP t %.2f %s: the truck is on no road"), TestClock, *S.Category)); }
			continue;
		}
		VehicleCategory Cat = VehicleCategory::Hatchback;
		int TypeIndex = -1, PersIndex = 0;
		if (CategoryFromName(S.Category, Cat))
			for (size_t I = 0; I < World->Types.size() && TypeIndex < 0; ++I) if (World->Types[I].Category == Cat) TypeIndex = static_cast<int>(I);
		for (size_t I = 0; I < World->Personalities.size(); ++I) if (World->Personalities[I].Name == "Normal") PersIndex = static_cast<int>(I);
		if (TypeIndex < 0)
		{
			S.bGaveUp = true;
			TestLog(FString::Printf(TEXT("GAVE UP t %.2f: no vehicle type of category '%s'"), TestClock, *S.Category));
			continue;
		}
		const double Len = Net->RoadOf(PlayerBody.Road).Length();
		const double At = PlayerBody.S + PlayerBody.Dir * S.AheadM;
		const int Id = (At > 3.0 && At < Len - 3.0) ? World->Spawn(PlayerBody.Road, S.bAgainst ? -PlayerBody.Dir : PlayerBody.Dir, At, TypeIndex, PersIndex, S.SpeedMs) : -1;
		if (Id > 0)
		{
			S.Id = Id;
			if (!S.Part.IsEmpty()) TestPartOverride.Add(Id, S.Part);
			TestLog(FString::Printf(TEXT("SPAWN t %.2f vehicle %d %s %s on road %d s %.1f dir %d speed %.1f (truck at s %.1f)"), TestClock, Id, *S.Category, *S.Part, PlayerBody.Road, At, PlayerBody.Dir, S.SpeedMs, PlayerBody.S));
		}
		else if (bLate)
		{
			S.bGaveUp = true;
			TestLog(FString::Printf(TEXT("GAVE UP t %.2f %s: no free place at s %.1f of road %d (length %.1f)"), TestClock, *S.Category, At, PlayerBody.Road, Len));
		}
	}

	// the close camera: the newest test vehicle that has an actor, else the nearest part-mesh vehicle within 80 m of the truck
	AActor* Target = nullptr;
	int32 TargetId = INDEX_NONE;
	for (int32 I = TestSpawns.Num() - 1; I >= 0 && !Target; --I)
	{
		const int32 Id = TestSpawns[I].Id;
		if (Id == INDEX_NONE) continue;
		if (const TObjectPtr<AHtsTrafficPartVehicleActor>* P = TierAPartActors.Find(Id)) Target = P->Get();
		else if (const TObjectPtr<AHtsTrafficVehicleActor>* K = TierAActors.Find(Id)) Target = K->Get();
		if (Target) TargetId = Id;
	}
	if (!Target)
	{
		double Best = 8000.0;
		for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors)
		{
			if (!Pair.Value) continue;
			const double D = FVector::Dist(Pair.Value->GetActorLocation(), PlayerCentreCm);
			if (D < Best) { Best = D; Target = Pair.Value.Get(); TargetId = Pair.Key; }
		}
	}
	APlayerController* PC = GameWorld->GetFirstPlayerController();
	if (bTestCloseup && TestClock >= TestCloseupAt && Target && PC)
	{
		if (!TestCam.IsValid())
		{
			if (ACameraActor* Cam = GameWorld->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, MakeTransientSpawnParams()))
			{
				Cam->GetCameraComponent()->SetFieldOfView(55.0f);
				Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
				TestCam = Cam;
			}
		}
		if (ACameraActor* Cam = TestCam.Get())
		{
			const FTransform Car(FRotator(0.0, Target->GetActorRotation().Yaw, 0.0), Target->GetActorLocation());
			const FVector CamPos = Car.TransformPosition(TestCamM * 100.0), Look = Car.TransformPosition(TestLookM * 100.0);
			Cam->SetActorLocationAndRotation(CamPos, (Look - CamPos).Rotation());
			if (PC->GetViewTarget() != Cam) PC->SetViewTarget(Cam);
		}
	}

	TestLogTimer += Dt;
	if (TestLogTimer < 0.5f) return;
	TestLogTimer = 0.0f;
	TestLog(FString::Printf(TEXT("TRAFFIC t %.2f player %s | solid %d wrecks %d | frame %.3f ms core %.3f ms | vehicles %d tier-A %d"), TestClock,
		bHasPlayerBody ? *FString::Printf(TEXT("road %d s %.1f d %.2f dir %d v %.2f box %.1f x %.1f"), PlayerBody.Road, PlayerBody.S, PlayerBody.D, PlayerBody.Dir, PlayerBody.VAlong, PlayerBody.HalfLen * 2.0, PlayerBody.HalfWidth * 2.0) : TEXT("off road"),
		SolidNow, Wrecks.Num(), LastFrameMs_, LastStepMs_, VehicleCount(), TierAActorCount()));
	for (const FHtsTestSpawn& S : TestSpawns)
	{
		if (S.Id == INDEX_NONE) continue;
		const WorldVehicle* V = World->Find(S.Id);
		const AHtsTrafficPartVehicleActor* Part = TierAPartActors.FindRef(S.Id);
		const AHtsTrafficVehicleActor* Pack = TierAActors.FindRef(S.Id);
		const UHtsTrafficShellComponent* Shell = Part ? Part->Shell.Get() : (Pack ? Pack->Shell.Get() : nullptr);
		const double Gap = Shell ? (FVector::Distance(Shell->GetComponentLocation(), PlayerCentreCm) - PlayerRadiusCm - Shell->BoundingRadiusCm()) * 0.01 : -1.0;
		const FString Sim = V ? FString::Printf(TEXT("road %d s %.1f d %.2f v %.2f %s"), V->Brain.RoadId, V->Brain.S, V->Brain.D, V->Brain.V, *FString::Printf(TEXT("state %d"), static_cast<int32>(V->Brain.State))) : FString(TEXT("gone from the simulation"));
		TestLog(FString::Printf(TEXT("TCAR t %.2f vehicle %d %s %s | %s | actor %s roll %.0f deg steer %.1f deg | gap to truck %.1f m solid %d%s"), TestClock, S.Id, *S.Category, *S.Part, *Sim,
			Part ? TEXT("part-mesh") : (Pack ? TEXT("pack-mesh") : TEXT("none")), Part ? Part->GetRollDegrees() : (Pack ? Pack->GetRollDegrees() : 0.0f), Part ? Part->GetSteerDegrees() : (Pack ? Pack->GetSteerDegrees() : 0.0f),
			Gap, Shell && Shell->IsSolid() ? 1 : 0, S.Id == TargetId ? TEXT(" (camera)") : TEXT("")));
	}
#endif
}

void UHtsTrafficSubsystem::RunAudit(float Dt)
{
#if !UE_BUILD_SHIPPING
	UWorld* GameWorld = GetWorld();
	APlayerController* PC = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr;
	APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager : nullptr;
	if (!Cam) return;
	const FVector CamLoc = Cam->GetCameraLocation();
	const FVector CamFwd = Cam->GetCameraRotation().Vector();

	// the pictures: the view the player sees, then for a few frames a close camera on the worst body in it, then the view back
	AActor* Target = TierAActorOf(AuditTargetId);
	if (AuditPhase == 1 && Target)
	{
		if (!TestCam.IsValid())
			if (ACameraActor* C = GameWorld->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, MakeTransientSpawnParams()))
			{
				C->GetCameraComponent()->SetFieldOfView(55.0f);
				C->GetCameraComponent()->SetConstraintAspectRatio(false);
				TestCam = C;
			}
		if (ACameraActor* C = TestCam.Get())
		{
			const FVector Ext = Target->GetComponentsBoundingBox().GetExtent();
			const FTransform Car(FRotator(0.0, Target->GetActorRotation().Yaw, 0.0), Target->GetActorLocation());
			const FVector At = Car.TransformPosition(FVector(1.2 * Ext.X, -(1.6 * Ext.X + 150.0), 0.8 * Ext.Z + 120.0));
			C->SetActorLocationAndRotation(At, (Target->GetActorLocation() + FVector(0.0, 0.0, 0.4 * Ext.Z) - At).Rotation());
			if (PC->GetViewTarget() != C) { AuditPrevView = PC->GetViewTarget(); PC->SetViewTarget(C); }
			if (++AuditPhaseFrames == 4)
				FScreenshotRequest::RequestScreenshot(AuditShotsDir / FString::Printf(TEXT("close_%03d_v%d.png"), AuditShotIndex, AuditTargetId), false, false);
			if (AuditPhaseFrames >= 6) AuditPhase = 2;
		}
		else AuditPhase = 2;
	}
	else if (AuditPhase >= 1)
	{
		if (AuditPrevView.IsValid() && PC->GetViewTarget() != AuditPrevView.Get()) PC->SetViewTarget(AuditPrevView.Get());
		AuditPhase = AuditPhaseFrames = 0;
		++AuditShotIndex;
	}

	AuditTimer += Dt;
	AuditShotTimer += Dt;
	if (AuditTimer < AuditEvery) return;
	AuditTimer = 0.0f;

	// every body within 200 m of the view or in trouble: its height over the ground under it (a fair trace), its tilt, the first surface
	// from 2 m above its origin (the old wheel rule), and the core's own height
	int32 Seen = 0, High = 0, Sunk = 0, Tilted = 0, NoGround = 0;
	double WorstScore = 0.0;
	int32 Worst = INDEX_NONE;
	const auto Check = [&](int32 Id, AActor* A, const TCHAR* Kind)
	{
		const WorldVehicle* V = World->Find(Id);
		if (!A || !V) return;
		const VehiclePose Pose = World->PoseOf(*V);
		const FVector P = A->GetActorLocation();
		const FRotator R = A->GetActorRotation();
		const double Dist = FVector::Dist(P, CamLoc) * 0.01;
		const bool bInView = FVector::DotProduct((P - CamLoc).GetSafeNormal(), CamFwd) > 0.7;
		float GroundZ = 0.0f;
		const bool bGround = HtsTrafficGround::Trace(GameWorld, P + FVector(0.0, 0.0, 60.0), A, GroundZ);
		const double Over = bGround ? (P.Z - GroundZ) * 0.01 : 0.0;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsTrafficAudit), false);
		Q.AddIgnoredActor(A);
		FHitResult First;
		const bool bFirst = GameWorld->LineTraceSingleByChannel(First, P + FVector(0.0, 0.0, 260.0), P - FVector(0.0, 0.0, 400.0), ECC_Visibility, Q);
		const bool bHigh = bGround && Over > 0.4, bSunk = bGround && Over < -0.25, bTilt = FMath::Abs(R.Pitch) > 15.0 || FMath::Abs(R.Roll) > 15.0;
		const bool bTrouble = bHigh || bSunk || bTilt || !bGround;
		if (!bTrouble && (!bInView || Dist > 200.0)) return;
		Seen += bInView ? 1 : 0;
		High += bHigh ? 1 : 0;
		Sunk += bSunk ? 1 : 0;
		Tilted += bTilt ? 1 : 0;
		NoGround += bGround ? 0 : 1;
		const double Score = (bInView && Dist < 150.0) ? FMath::Abs(Over) + (bTilt ? 1.0 : 0.0) + (bGround ? 0.0 : 2.0) + 0.001 * (150.0 - Dist) : 0.0;
		if (Score > WorstScore) { WorstScore = Score; Worst = Id; }
		TestLog(FString::Printf(TEXT("AUDIT t %.1f vehicle %d %s %s | %.0f m from the view%s | over the ground %s | pitch %.1f roll %.1f | core z %.2f, body z %.2f | first from above: %s | road %d s %.1f d %.2f v %.1f state %d%s%s%s%s"),
			TestClock, Id, Kind, V->Brain.Type ? *FString(V->Brain.Type->Name.c_str()) : TEXT("?"), Dist, bInView ? TEXT(" (in view)") : TEXT(""),
			bGround ? *FString::Printf(TEXT("%.2f m"), Over) : TEXT("NONE"), R.Pitch, R.Roll, Pose.Position.Z, P.Z * 0.01,
			bFirst ? *FString::Printf(TEXT("%s at %.2f m"), First.GetActor() ? *First.GetActor()->GetClass()->GetName() : TEXT("?"), (First.Location.Z - P.Z) * 0.01) : TEXT("nothing"),
			V->Brain.RoadId, V->Brain.S, V->Brain.D, V->Brain.V, static_cast<int32>(V->Brain.State),
			bHigh ? TEXT(" HIGH") : TEXT(""), bSunk ? TEXT(" SUNK") : TEXT(""), bTilt ? TEXT(" TILT") : TEXT(""), bGround ? TEXT("") : TEXT(" NOGROUND")));
	};
	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors) Check(Pair.Key, Pair.Value.Get(), TEXT("part"));
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors) Check(Pair.Key, Pair.Value.Get(), TEXT("pack"));
	TestLog(FString::Printf(TEXT("AUDITSUM t %.1f view (%.0f, %.0f, %.0f) m | %d vehicles, %d tier-A | %d in view near | high %d sunk %d tilted %d no ground %d | worst %d"),
		TestClock, CamLoc.X * 0.01, CamLoc.Y * 0.01, CamLoc.Z * 0.01, VehicleCount(), TierAActorCount(), Seen, High, Sunk, Tilted, NoGround, Worst));

	if (!AuditShotsDir.IsEmpty() && AuditPhase == 0 && AuditShotTimer >= AuditShotEvery)
	{
		AuditShotTimer = 0.0f;
		FScreenshotRequest::RequestScreenshot(AuditShotsDir / FString::Printf(TEXT("view_%03d.png"), AuditShotIndex), false, false);
		AuditTargetId = Worst;
		AuditPhase = 1;
		TestLog(FString::Printf(TEXT("SHOT %d view, then close on vehicle %d"), AuditShotIndex, Worst));
	}
#endif
}

// ---- horns and lamps --------------------------------------------------------------------------------------------------------------

AActor* UHtsTrafficSubsystem::TierAActorOf(int32 VehicleId) const
{
	if (const TObjectPtr<AHtsTrafficPartVehicleActor>* P = TierAPartActors.Find(VehicleId)) return P->Get();
	if (const TObjectPtr<AHtsTrafficVehicleActor>* K = TierAActors.Find(VehicleId)) return K->Get();
	return nullptr;
}

int32 UHtsTrafficSubsystem::VehicleIdOf(const AActor* Actor) const
{
	if (!Actor) return INDEX_NONE;
	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors) if (Pair.Value.Get() == Actor) return Pair.Key;
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors) if (Pair.Value.Get() == Actor) return Pair.Key;
	return INDEX_NONE;
}

void UHtsTrafficSubsystem::QueueSignal(DriverEvent::Kind Kind, int32 VehicleId)
{
	AActor* A = TierAActorOf(VehicleId);
	if (!A) return; // mid and far vehicles signal to nobody
	const FVector Ear = bHasPlayerBody ? PlayerCentreCm : FVector(ObserverPos.X * 100.0, ObserverPos.Y * 100.0, A->GetActorLocation().Z);
	if (FVector::Dist(A->GetActorLocation(), Ear) > SignalRadiusM * 100.0) return;
	const SignalShape Shape = ShapeOf(Kind);
	if (Shape.LampSeconds > 0.0) FlashUntil.Add(VehicleId, SignalClock + Shape.LampSeconds);
	if (Shape.Taps <= 0 || HornPlays.Num() >= MaxHornVoices) return; // a crowd of horns is a few horns
	for (const FHtsHornPlay& P : HornPlays) if (P.VehicleId == VehicleId) return; // one horn per vehicle at a time
	FHtsHornPlay P;
	P.VehicleId = VehicleId;
	P.Kind = Kind;
	P.Start = SignalClock;
	HornPlays.Add(P);
}

void UHtsTrafficSubsystem::UpdateSignals(float Dt)
{
	if (!World.IsValid()) return;
	SignalClock += Dt; // the core's events are queued once per step (FrameSimulation, JoinStep)

	// the horn taps
	for (int32 I = HornPlays.Num() - 1; I >= 0; --I)
	{
		FHtsHornPlay& P = HornPlays[I];
		AActor* A = TierAActorOf(P.VehicleId);
		const SignalShape Shape = ShapeOf(P.Kind);
		const double At = SignalClock - P.Start;
		UAudioComponent* Voice = P.Voice.Get();
		const bool bOn = A != nullptr && HornOn(Shape, At);
		if (!bOn && Voice) { Voice->Stop(); P.Voice.Reset(); }
		if (!A || At > SignalLength(Shape)) { HornPlays.RemoveAt(I); continue; }
		const int32 Tap = static_cast<int32>(At / (Shape.TapSeconds + Shape.GapSeconds));
		if (!bOn || P.TapsStarted > Tap) continue;
		++P.TapsStarted;
		++HornTapsStarted_;
		const WorldVehicle* V = World->Find(P.VehicleId);
		const HornClass Class = HornClassOf(V && V->Brain.Type ? V->Brain.Type->Category : VehicleCategory::Hatchback);
		const FVector At3 = A->GetActorLocation() + FVector(0.0, 0.0, 80.0);
		if (OnHornTap.IsBound()) { OnHornTap.Broadcast(P.VehicleId, At3, Class, static_cast<float>(Shape.TapSeconds)); continue; }
		const TSoftObjectPtr<USoundBase>& Ref = Class == HornClass::Bike ? HornBike : Class == HornClass::Small ? HornSmall : Class == HornClass::Bus ? HornBus : Class == HornClass::Truck ? HornTruck : HornCar;
		if (USoundBase* Sound = Ref.LoadSynchronous())
			P.Voice = UGameplayStatics::SpawnSoundAtLocation(this, Sound, At3); // null without an audio device (a headless run): counted all the same
	}

	// the lamps of the near vehicles: a flash, the indicators
	for (auto It = FlashUntil.CreateIterator(); It; ++It) if (It.Value() < SignalClock - 1.0) It.RemoveCurrent();
	const FVector Ear = bHasPlayerBody ? PlayerCentreCm : FVector(ObserverPos.X * 100.0, ObserverPos.Y * 100.0, 0.0);
	const auto Drive = [&](int32 Id, AActor* A, UHtsTrafficShellComponent* Shell)
	{
		if (!A || !Shell) return;
		TWeakObjectPtr<UHtsTrafficLampsComponent>* Known = Lamps.Find(Id);
		UHtsTrafficLampsComponent* L = Known ? Known->Get() : nullptr;
		const bool bNear = FVector::Dist2D(A->GetActorLocation(), Ear) <= SignalRadiusM * 100.0;
		const WorldVehicle* V = World->Find(Id);
		const bool bFlash = bNear && FlashUntil.FindRef(Id) > SignalClock;
		const int32 Side = bNear && V ? V->Brain.Indicator : 0;
		// the headlights by the light (each driver at his own level), the brake lamps from the brain's braking (not from its speed)
		const uint8 Was = LampWas.FindRef(Id);
		const bool bHeadLight = bNear && HeadlightsByLight(Daylight, FogVisibilityM, static_cast<unsigned>(Id), (Was & 1) != 0);
		const bool bBrake = bNear && V && BrakeLampOn(V->Brain.LastA, V->Brain.V, (Was & 2) != 0);
		LampWas.Add(Id, static_cast<uint8>((bHeadLight ? 1 : 0) | (bBrake ? 2 : 0)));
		if (!L && !bFlash && Side == 0 && !bHeadLight && !bBrake) return; // by day, most vehicles never get a lamp component
		if (!L)
		{
			L = NewObject<UHtsTrafficLampsComponent>(A, NAME_None, RF_Transient);
			L->SetupAttachment(Shell);
			L->RegisterComponent();
			L->FitTo(Shell->GetUnscaledBoxExtent());
			Lamps.Add(Id, L);
		}
		L->SetState(bFlash || bHeadLight, Side, IndicatorLampOn(SignalClock + 0.37 * (Id % 7)), bBrake); // vehicles do not all blink in step
	};
	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors) if (Pair.Value) Drive(Pair.Key, Pair.Value.Get(), Pair.Value->Shell);
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors) if (Pair.Value) Drive(Pair.Key, Pair.Value.Get(), Pair.Value->Shell);
	for (auto It = Lamps.CreateIterator(); It; ++It) if (!It.Value().IsValid()) It.RemoveCurrent(); // its actor went
	for (auto It = LampWas.CreateIterator(); It; ++It) if (!TierAActorOf(It.Key())) It.RemoveCurrent();

	// real beams for the nearest lit vehicles only (Hts::MaxTrafficBeamVehicles, two spots each, no shadows: the budget); a flash is the main beam
	TArray<TPair<double, int32>> LitNear;
	for (const TPair<int32, TWeakObjectPtr<UHtsTrafficLampsComponent>>& Pair : Lamps)
	{
		const UHtsTrafficLampsComponent* L = Pair.Value.Get();
		if (L && L->HeadlightsOn()) LitNear.Emplace(FVector::DistSquared2D(L->GetComponentLocation(), Ear), Pair.Key);
	}
	LitNear.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	const double TrafficCutoff = DippedBeam(0.8).AimDownDeg; // a car's lamps about 0.8 m up (R48 6.2.6.1.2)
	for (int32 I = 0; I < LitNear.Num(); ++I)
		if (UHtsTrafficLampsComponent* L = Lamps.FindRef(LitNear[I].Value).Get())
			L->SetBeam(I < Hts::MaxTrafficBeamVehicles, FlashUntil.FindRef(LitNear[I].Value) > SignalClock, TrafficCutoff);
	for (const TPair<int32, TWeakObjectPtr<UHtsTrafficLampsComponent>>& Pair : Lamps)
		if (UHtsTrafficLampsComponent* L = Pair.Value.Get()) if (!L->HeadlightsOn() && L->BeamOn()) L->SetBeam(false, false, TrafficCutoff);
}

void UHtsTrafficSubsystem::SetRoadWetness(float Wetness01)
{
	JoinStep();
	RoadWetness = FMath::IsFinite(Wetness01) ? FMath::Clamp(Wetness01, 0.0f, 1.0f) : 0.0f;
	if (World.IsValid()) World->Params.Wetness = RoadWetness;
}

void UHtsTrafficSubsystem::SetHourOfDay(float Hour)
{
	JoinStep();
	HourOfDay = FMath::IsFinite(Hour) && Hour >= 0.0f ? FMath::Fmod(Hour, 24.0f) : -1.0f;
	if (Planner.IsValid()) Planner->Params.HourOfDay = HourOfDay;
}

void UHtsTrafficSubsystem::SetAmbient(float Daylight01, float InFogVisibilityM)
{
	JoinStep();
	Daylight = FMath::IsFinite(Daylight01) ? FMath::Clamp(Daylight01, 0.0f, 1.0f) : 1.0f;
	FogVisibilityM = FMath::IsFinite(InFogVisibilityM) ? FMath::Max(1.0f, InFogVisibilityM) : 100000.0f;
	if (!World.IsValid()) return;
	// the brain drives slower at night and in fog (DriverEnv): night below a fifth of the daylight, fog below 300 m (as the headlights)
	World->Params.bNight = Daylight < 0.2f;
	World->Params.bFog = FogVisibilityM < 300.0f;
	World->Params.FogVisibilityM = FMath::Min(FogVisibilityM, 300.0f);
}
