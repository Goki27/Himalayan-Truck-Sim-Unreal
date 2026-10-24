#include "HtsTrafficSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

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
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("could not read %s"), *Path);
		return false;
	}

	const std::string Utf8(TCHAR_TO_UTF8(*Text));
	TUniquePtr<RoadGraph> NewGraph = MakeUnique<RoadGraph>();
	FaultList LoadFaults;
	if (!LoadRoadGraph(Utf8, *NewGraph, LoadFaults))
	{
		const std::string First = LoadFaults.Items.empty() ? std::string("?") : LoadFaults.Items[0].Message;
		OutError = FString::Printf(TEXT("%d error(s) loading the graph, first: %s"), LoadFaults.ErrorCount, UTF8_TO_TCHAR(First.c_str()));
		return false;
	}

	TUniquePtr<Network> NewNet = MakeUnique<Network>();
	FaultList NetFaults;
	NewNet->Build(*NewGraph, NetworkOptions(), NetFaults);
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
	NewPlanner->Init(*NewNet, SParams);

	Graph = MoveTemp(NewGraph);
	Net = MoveTemp(NewNet);
	World = MoveTemp(NewWorld);
	Planner = MoveTemp(NewPlanner);
	LastStepMs_ = 0.0;

	if (CatalogueParts.IsEmpty())
	{
		CatalogueParts = HtsVehicleCatalogue::LoadParts({
			TEXT("traffic_car_hatch_a"), TEXT("traffic_car_hatch_b"), TEXT("traffic_car_hatch_c"),
			TEXT("traffic_car_suv_a"), TEXT("traffic_car_suv_b"), TEXT("traffic_car_suv_c"),
			TEXT("traffic_car_mpv_a"), TEXT("traffic_car_mpv_b"),
			TEXT("traffic_van_mini_a"), TEXT("traffic_van_cargo_a"),
			TEXT("traffic_van_panel_a"), TEXT("traffic_van_panel_b"), TEXT("traffic_van_panel_c"),
			TEXT("traffic_autorickshaw_a"), TEXT("traffic_bike_sport_a") });
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: catalogue gave %d part-mesh vehicle(s)"), CatalogueParts.Num());
	}

	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: loaded %s (%d roads, %d junctions, %d dead ends)"), *Path, RoadCount(), JunctionCount(), DeadEndCount());
	return true;
}

void UHtsTrafficSubsystem::Tick(float DeltaTime)
{
	if (bAutoStarted)
	{
		UpdateObserverFromPlayer();
		TimeSinceAutoStart += DeltaTime;
	}
	StepSimulation(DeltaTime);
}

void UHtsTrafficSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UWorld* W = GetWorld()) DestroyLeftoverTrafficActors(*W); // cleans the editor world too, the moment this code is loaded
}

void UHtsTrafficSubsystem::DestroyLeftoverTrafficActors(UWorld& InWorld)
{
	TArray<AActor*> ToDestroy;
	for (TActorIterator<AHtsTrafficVehicleActor> It(&InWorld); It; ++It) ToDestroy.Add(*It);
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(&InWorld); It; ++It) ToDestroy.Add(*It);
	for (TActorIterator<AHtsTrafficMidFarActor> It(&InWorld); It; ++It) ToDestroy.Add(*It);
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
	const FString FullPath = FPaths::IsRelative(Settings->GraphPath) ? FPaths::ProjectDir() / Settings->GraphPath : Settings->GraphPath;
	if (!LoadGraph(FullPath, LoadError))
	{
		UE_LOG(LogTemp, Error, TEXT("Hts.Traffic: auto-start could not load %s: %s"), *FullPath, *LoadError);
		return;
	}

	SetQuality(static_cast<Hts::QualityLevel>(Settings->QualityLevel));
	SetDensityScale(Settings->DensityScale);
	TierAActorRadius = Settings->TierAActorRadius;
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
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: auto-started (density scale %.2f, tier-A radius %.0f m)"), Settings->DensityScale, TierAActorRadius);
}

void UHtsTrafficSubsystem::Deinitialize()
{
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
	if (bPaused || !World.IsValid() || !Planner.IsValid()) return;

	const double Start = FPlatformTime::Seconds();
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
		bAutoSpawned = true;
	}
	World->Step(Dt);
	LastStepMs_ = (FPlatformTime::Seconds() - Start) * 1000.0;
	SyncTierAActors(static_cast<float>(Dt));
	SyncMidFarInstances();
}

void UHtsTrafficSubsystem::SetQuality(Hts::QualityLevel Level)
{
	Quality = Level;
	if (Planner.IsValid()) Planner->Params.Profile = ProfileFor(Level);
}

void UHtsTrafficSubsystem::SpawnOnHeroRoad()
{
	if (!World.IsValid() || !Planner.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic.Spawn: no graph loaded")); return; }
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

void UHtsTrafficSubsystem::ClearVehicles()
{
	for (const TPair<int32, TObjectPtr<AHtsTrafficVehicleActor>>& Pair : TierAActors)
		if (AHtsTrafficVehicleActor* Actor = Pair.Value.Get()) Actor->Destroy();
	TierAActors.Empty();

	for (const TPair<int32, TObjectPtr<AHtsTrafficPartVehicleActor>>& Pair : TierAPartActors)
		if (AHtsTrafficPartVehicleActor* Actor = Pair.Value.Get()) Actor->Destroy();
	TierAPartActors.Empty();

	if (MidFarActor) MidFarActor->ClearAllInstances();
	MidFarInstances.Empty();

	if (!World.IsValid() || !Net.IsValid()) return;
	World = MakeUnique<TrafficWorld>();
	World->Init(*Net, WorldParams());
}

void UHtsTrafficSubsystem::SyncTierAActors(float Dt)
{
	UWorld* GameWorld = GetWorld();
	if (!World.IsValid() || !GameWorld) return;

	TSet<int32> LivePartIds, LiveSkeletalIds;
	const int32 Count = World->VehicleCount();
	LivePartIds.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		const VehiclePose Pose = World->PoseOf(V);
		const FVector2D PosM(Pose.Position.X, Pose.Position.Y);
		if (FVector2D::Distance(PosM, ObserverPos) > TierAActorRadius) continue; // outside tier A: gets a cheap instanced body instead (SyncMidFarInstances)

		const VehicleCategory Category = V.Brain.Type != nullptr ? V.Brain.Type->Category : VehicleCategory::Hatchback;
		const FVector LocationCm(Pose.Position.X * 100.0, Pose.Position.Y * 100.0, Pose.Position.Z * 100.0);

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
				Actor->SetupFromCatalogue(BodyMesh, WheelMeshes, Part->HubsM);
				TierAPartActors.Add(V.Brain.Id, Actor);
				UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: part-mesh actor (%s) spawned for vehicle %d at (%.0f, %.0f), %d tier-A actors now"), *Part->Id, V.Brain.Id, Pose.Position.X, Pose.Position.Y, TierAActorCount());
			}
			Actor->DriveTo(LocationCm, static_cast<float>(Pose.Heading), static_cast<float>(Pose.Speed), Dt);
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
			Actor->DriveTo(LocationCm, static_cast<float>(Pose.Heading), static_cast<float>(Pose.Speed), Dt);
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
	// stable per vehicle id (not random each call), so one simulated vehicle keeps the same mesh for its whole life. A
	// repeated id weights the pick cheaply (no cumulative-weight table): "many Altos and Eecos, few Transits" (producer,
	// 2026-10-24) is the Van pool's 3:2:1:1:1 split below.
	static const TCHAR* HatchIds[3] = { TEXT("traffic_car_hatch_a"), TEXT("traffic_car_hatch_b"), TEXT("traffic_car_hatch_c") };
	static const TCHAR* SuvIds[3] = { TEXT("traffic_car_suv_a"), TEXT("traffic_car_suv_b"), TEXT("traffic_car_suv_c") };
	static const TCHAR* MpvIds[2] = { TEXT("traffic_car_mpv_a"), TEXT("traffic_car_mpv_b") };
	static const TCHAR* VanIds[8] = {
		TEXT("traffic_van_mini_a"), TEXT("traffic_van_mini_a"), TEXT("traffic_van_mini_a"),
		TEXT("traffic_van_cargo_a"), TEXT("traffic_van_cargo_a"),
		TEXT("traffic_van_panel_a"), TEXT("traffic_van_panel_b"), TEXT("traffic_van_panel_c") };
	static const TCHAR* ThreeWheelerIds[1] = { TEXT("traffic_autorickshaw_a") };
	static const TCHAR* BikeIds[1] = { TEXT("traffic_bike_sport_a") };

	const TCHAR* Id = nullptr;
	switch (Category)
	{
	case VehicleCategory::Hatchback: Id = HatchIds[FMath::Abs(VehicleId) % 3]; break;
	case VehicleCategory::Suv: Id = SuvIds[FMath::Abs(VehicleId) % 3]; break;
	case VehicleCategory::Mpv: Id = MpvIds[FMath::Abs(VehicleId) % 2]; break;
	case VehicleCategory::Van: Id = VanIds[FMath::Abs(VehicleId) % 8]; break;
	case VehicleCategory::ThreeWheeler: Id = ThreeWheelerIds[0]; break;
	case VehicleCategory::Motorbike:
	case VehicleCategory::Scooter: Id = BikeIds[0]; break; // only one bike asset today; a scooter rides it too until one of its own lands
	default: return nullptr; // Pickup, MiniTruck, Bus, Truck, Tanker, Tractor have no catalogue part yet: MeshForCategory's pack fallback covers them
	}
	return CatalogueParts.Find(FString(Id));
}

void UHtsTrafficSubsystem::SyncMidFarInstances()
{
	UWorld* GameWorld = GetWorld();
	if (!World.IsValid() || !GameWorld) return;

	if (!MidFarActor)
	{
		MidFarActor = GameWorld->SpawnActor<AHtsTrafficMidFarActor>(FVector::ZeroVector, FRotator::ZeroRotator, MakeTransientSpawnParams());
		if (!MidFarActor) return;
		if (UStaticMesh* M = LoadOrReport(SedanStaticMesh, TEXT("SedanStaticMesh"), LastAssetError)) MidFarActor->SedanISM->SetStaticMesh(M);
		if (UStaticMesh* M = LoadOrReport(SuvStaticMesh, TEXT("SuvStaticMesh"), LastAssetError)) MidFarActor->SuvISM->SetStaticMesh(M);
		if (UStaticMesh* M = LoadOrReport(BoxTruckStaticMesh, TEXT("BoxTruckStaticMesh"), LastAssetError)) MidFarActor->BoxTruckISM->SetStaticMesh(M);
		if (UStaticMesh* M = LoadOrReport(CampervanStaticMesh, TEXT("CampervanStaticMesh"), LastAssetError)) MidFarActor->CampervanISM->SetStaticMesh(M);
	}

	TSet<int32> LiveIds;
	const int32 Count = World->VehicleCount();
	for (int32 I = 0; I < Count; ++I)
	{
		const WorldVehicle& V = World->VehicleAt(I);
		const VehiclePose Pose = World->PoseOf(V);
		const FVector2D PosM(Pose.Position.X, Pose.Position.Y);
		if (FVector2D::Distance(PosM, ObserverPos) <= TierAActorRadius) continue; // tier A already has a real actor for this one

		const VehicleCategory MidFarCategory = V.Brain.Type != nullptr ? V.Brain.Type->Category : VehicleCategory::Hatchback;
		UInstancedStaticMeshComponent* Comp = nullptr;
		if (const FHtsCataloguePart* Part = PartForCategory(MidFarCategory, V.Brain.Id))
		{
			// one component per distinct catalogue body (a Hatchback might be any of 3 different Alto bodies), not per
			// category, body only — same shortcut as the pack categories below (no wheel animation this far out).
			Comp = MidFarActor->GetOrCreateComponent(Part->Id, LoadOrReport(Part->Body, *FString::Printf(TEXT("%s body (mid/far)"), *Part->Id), LastAssetError));
		}
		else
		{
			Comp = MidFarActor->ComponentForCategory(MidFarCategory);
		}
		if (!Comp) continue;
		LiveIds.Add(V.Brain.Id);

		const FTransform T(FRotator(0.0, FMath::RadiansToDegrees(Pose.Heading), 0.0),
			FVector(Pose.Position.X * 100.0, Pose.Position.Y * 100.0, Pose.Position.Z * 100.0));

		FHtsMidFarInstance* Existing = MidFarInstances.Find(V.Brain.Id);
		if (Existing && Existing->Component.Get() == Comp)
		{
			Comp->UpdateInstanceTransform(Existing->Index, T, true, false, true);
		}
		else
		{
			if (Existing) RemoveMidFarInstance(V.Brain.Id); // its category changed since last sync (shouldn't happen, handled anyway)
			const int32 NewIndex = Comp->AddInstance(T, true);
			MidFarInstances.Add(V.Brain.Id, FHtsMidFarInstance{ Comp, NewIndex });
		}
	}

	TArray<int32> ToRemove;
	for (const TPair<int32, FHtsMidFarInstance>& Pair : MidFarInstances)
		if (!LiveIds.Contains(Pair.Key)) ToRemove.Add(Pair.Key);
	for (int32 VehicleId : ToRemove) RemoveMidFarInstance(VehicleId);
}

void UHtsTrafficSubsystem::RemoveMidFarInstance(int32 VehicleId)
{
	FHtsMidFarInstance* Entry = MidFarInstances.Find(VehicleId);
	if (!Entry) return;
	UInstancedStaticMeshComponent* Comp = Entry->Component.Get();
	const int32 RemovedIndex = Entry->Index;
	MidFarInstances.Remove(VehicleId);
	if (!Comp) return;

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

USkeletalMesh* UHtsTrafficSubsystem::MeshForCategory(Hts::VehicleCategory Category) const
{
	// shortcut: VV2 has no two-wheeler, bus or tractor mesh — everything without a direct match falls back to the sedan,
	// which is wrong-looking but visible; swap in the Indian-specific meshes from import batch 3 as they land.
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

double UHtsTrafficSubsystem::NearestVehicleDistanceM() const
{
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
	OutNear = OutMid = OutFar = 0;
	if (!Planner.IsValid()) return;
	const SpawnStats& S = Planner->Stats();
	OutNear = S.TierCount[0];
	OutMid = S.TierCount[1];
	OutFar = S.TierCount[2];
}

void UHtsTrafficSubsystem::GetTierTargets(int32& OutNear, int32& OutMid, int32& OutFar) const
{
	OutNear = OutMid = OutFar = 0;
	if (!Planner.IsValid()) return;
	const SpawnStats& S = Planner->Stats();
	OutNear = S.TierTarget[0];
	OutMid = S.TierTarget[1];
	OutFar = S.TierTarget[2];
}
