#pragma once

// Unreal glue over the plain-C++ HtsTrafficCore: loads a road_graph.json, builds the network/world/spawn planner, and ticks
// them on its own clock (a tickable world subsystem, so a console-command test runs without the HtsTrafficEditor panel
// open). Everything is measured from the live ObserverPos (the editor panel feeds it the viewport camera every frame, the
// real game will feed the player): tier-A vehicles within TierAActorRadius get a real AHtsTrafficVehicleActor with a
// skeletal mesh, farther ones get a cheap instanced-mesh body (SyncMidFarInstances).

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HtsWorld.h"
#include "HtsSpawn.h"
#include "HtsTrafficMidFarActor.h"
#include "HtsTrafficPartVehicleActor.h"
#include "HtsTrafficSettings.h"
#include "HtsTrafficVehicleActor.h"
#include "HtsVehicleCatalogue.h"
#include "HtsTrafficSubsystem.generated.h"

class UInstancedStaticMeshComponent;

/** Where one simulated vehicle's mid/far body lives: which category's instanced component, and its slot in it. RemoveInstance
 *  swaps the last slot into a removed one, so the owning map entry for whichever vehicle held that last slot must be repointed. */
struct FHtsMidFarInstance
{
	TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
	int32 Index = INDEX_NONE;
};

UCLASS()
class HTSTRAFFIC_API UHtsTrafficSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsTrafficSubsystem, STATGROUP_Tickables); }
	virtual bool IsTickableInEditor() const override { return true; } // runs in the editor world, not only in PIE

	// UWorldSubsystem: the game-side auto-start (producer, 2026-10-23: "when I press Play there should be traffic by
	// default", the panel is a developer tool only). Does nothing when UHtsTrafficSettings::bTrafficEnabled is off or the
	// world has no local player (a dedicated server, or a test world with nobody in it).
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Loads and builds the network + world from a road_graph.json file. False (with OutError set) on any error; the previous graph, if any, is kept. */
	bool LoadGraph(const FString& Path, FString& OutError);
	bool IsLoaded() const { return World.IsValid(); }

	/** Advances the simulation by Dt seconds (no-op when paused or not loaded); records the step's wall-clock cost in LastStepMs(). Called every tick automatically; exposed so a test can also step it by hand. */
	void StepSimulation(double Dt);

	void SetQuality(Hts::QualityLevel Level);
	Hts::QualityLevel GetQuality() const { return Quality; }

	/** Multiplies the core's own per-km numbers (OnWorldBeginPlay applies UHtsTrafficSettings::DensityScale this way; a test
	 *  that wants to measure realistic in-game density calls this directly instead of going through a player-less BeginPlay). */
	void SetDensityScale(float Scale) { if (Planner.IsValid()) Planner->Params.Profile.DensityScale = Scale; }

	/** The live observer point (game metres): what the density, the spawn ring and TierAActorRadius are all measured from.
	 *  Fed every frame by the editor panel from the active viewport camera, so traffic appears wherever the tester looks
	 *  instead of only near a fixed point (the bug the producer hit: a fixed spawn point far from the camera, with only a
	 *  150-250 m wide visible ring, could show nothing at all). The real game will feed the player's own position instead. */
	void SetObserverPos(const FVector2D& PosM) { ObserverPos = PosM; }
	FVector2D GetObserverPos() const { return ObserverPos; }

	/** Puts the whole density-driven population in at once around the current observer, out of sight of it — tightened to
	 *  TestRingInnerM..TierAActorRadius for an editor test (the shipped RingInner/PrefillInner are for the real game, where
	 *  "out of sight" does the work instead of a short ring). */
	void SpawnOnHeroRoad();
	void ClearVehicles();

	/** Prefills the population at least InnerRingM from the current observer, then removes anything the ring still let
	 *  through within 120 m — a vehicle must never appear right in the player's face the moment traffic turns on (producer,
	 *  2026-10-24: a white SUV spawned 3 m ahead of the player). OnWorldBeginPlay calls this with 150 m; exposed as its own
	 *  method so a test can call it directly with ObserverPos set to a chosen spawn point, without a real player controller. */
	void PrefillAwayFromObserver(double InnerRingM);

	/** Metres from the smallest wheel radius for the editor's spawn-test ring (point (a) of the producer's feedback: cars
	 *  must appear close to wherever the camera is, not only 150 m+ away). */
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	float TestRingInnerM = 25.0f;

	/** Non-empty when a mesh path failed to load (LoadSynchronous returned null): which property and the path tried. The panel shows this in red instead of silently showing no cars. Mutable: set from MeshForCategory, which stays const for its callers. */
	mutable FString LastAssetError;

	// Mesh per vehicle category (Docs/VEHICLE_INVENTORY.md): editable so a wrong guessed path can be fixed in the Details
	// panel without a recompile. VV2 has no two-wheeler, bus or tractor mesh yet; MeshForCategory() falls back to the sedan.
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<USkeletalMesh> SedanMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_Sedan_01a.SK_Sedan_01a")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<USkeletalMesh> SuvMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_SUV_01a.SK_SUV_01a")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<USkeletalMesh> BoxTruckMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_BoxTruck_01a.SK_BoxTruck_01a")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<USkeletalMesh> CampervanMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Skeletons/SK_CamperVan_01a.SK_CamperVan_01a")));

	/** Vehicles within this many metres of the observer get a real Tier-A actor; farther ones get a cheap instanced-mesh body (SyncMidFarInstances). 400 m is an editor-test width wide enough to reliably show a few cars on an 8/km NH; the real game's number belongs to the quality profile, not here. */
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	float TierAActorRadius = 400.0f;

	// Static-mesh twin of the tier-A skeletal meshes, for the mid/far instanced bodies (no wheel animation there — shortcut,
	// see HtsTrafficMidFarActor.h).
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<UStaticMesh> SedanStaticMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Meshes/SM_Sedan_01a.SM_Sedan_01a")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<UStaticMesh> SuvStaticMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Meshes/SM_SUV_01a.SM_SUV_01a")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<UStaticMesh> BoxTruckStaticMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Meshes/SM_BoxTruck_01a.SM_BoxTruck_01a")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic")
	TSoftObjectPtr<UStaticMesh> CampervanStaticMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/VehicleVarietyVol2/Meshes/SM_Campervan_01a.SM_Campervan_01a")));

	const Hts::RoadGraph* GetGraph() const { return Graph.Get(); }

	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	bool IsPaused() const { return bPaused; }

	int32 RoadCount() const { return Graph.IsValid() ? static_cast<int32>(Graph->Roads.size()) : 0; }
	int32 JunctionCount() const { return Graph.IsValid() ? static_cast<int32>(Graph->Junctions.size()) : 0; }
	int32 ComponentCount() const { return Graph.IsValid() ? static_cast<int32>(Graph->Components.size()) : 0; }
	int32 DeadEndCount() const { return World.IsValid() ? static_cast<int32>(World->Entries().size()) : 0; }
	int32 VehicleCount() const { return World.IsValid() ? World->VehicleCount() : 0; }
	double LastStepMs() const { return LastStepMs_; }

	/** So an empty screen is explained rather than silent (producer feedback): how many simulated vehicles currently have a
	 *  real tier-A actor (catalogue part-mesh or pack skeletal mesh) vs. only an instanced mid/far body, and the distance to
	 *  the nearest one from the observer. */
	int32 TierAActorCount() const { return TierAActors.Num() + TierAPartActors.Num(); }
	int32 MidFarInstanceCount() const { return MidFarInstances.Num(); }
	double NearestVehicleDistanceM() const;

	void GetTierCounts(int32& OutNear, int32& OutMid, int32& OutFar) const;
	void GetTierTargets(int32& OutNear, int32& OutMid, int32& OutFar) const;

	/** NH, SH, MDR, ODR, VIL, TRK — vehicles per km (both directions) at density scale 1; the panel's sliders bind straight to these. Null until a graph is loaded. */
	double* DensityByClass() { return Planner.IsValid() ? Planner->Params.VehiclesPerKm : nullptr; }

	/** The player's horn / headlight-flash / hazards this tick, read from the player vehicle's own input state on the game
	 *  side (agreed interface, 2026-10-24, Docs/DRIVING.md "Player signals"): call once per tick, before traffic steps, e.g.
	 *  from HtsDriveGameMode::Tick using HtsVeh::PlayerSignals -- bHonking = HornHeldSeconds > 0, bHeadlightFlash = Flashes
	 *  grew since last tick (an edge, not held), bHazards = bHazards. A no-op before a graph is loaded. */
	void SetPlayerSignals(bool bHonking, bool bHeadlightFlash, bool bHazards)
	{
		if (World.IsValid()) World->SetPlayerSignals(bHonking, bHeadlightFlash, bHazards);
	}

	/** Destroys every traffic actor already in InWorld before this subsystem has spawned anything of its own this session:
	 *  a PIE world starts as a frozen duplicate of the editor world's own actors (producer, 2026-10-23: "the cars are not
	 *  moving" was exactly this), and one got saved into the Kumaon level itself. Called from Initialize (cleans the editor
	 *  world too, the moment this code is loaded) and OnWorldBeginPlay (covers the PIE-duplicate case). Public so it is
	 *  directly unit-testable without a saved level or a PIE session (Hts.Traffic.LeftoverActorsAreSwept). */
	void DestroyLeftoverTrafficActors(UWorld& InWorld);

private:
	void SyncTierAActors(float Dt);
	void SyncMidFarInstances();
	void RemoveMidFarInstance(int32 VehicleId);
	USkeletalMesh* MeshForCategory(Hts::VehicleCategory Category) const;
	/** A catalogue.json part-mesh vehicle for this category, picked stably per vehicle id (so one simulated vehicle keeps
	 *  the same mesh for its life); false when the category has no catalogue match yet (falls back to the pack mesh). */
	const FHtsCataloguePart* PartForCategory(Hts::VehicleCategory Category, int32 VehicleId) const;

	/** ObserverPos from the first player's pawn (or its camera, if it has no pawn yet); a no-op without one. */
	void UpdateObserverFromPlayer();
	/** A cheap "roughly in the player's forward view" test (a dot product against UHtsTrafficSettings::ViewConeHalfAngleDeg,
	 *  not a real frustum — see Hts.Traffic.ActorsVisible's own note on why) for the game's spawn/despawn IsVisible callback,
	 *  so "nothing the player can see may be fake" (D43) holds for auto-start too. Null (no gating) without a player camera. */
	std::function<bool(const Hts::Vec2&)> MakeCameraVisibilityCheck() const;
	/** True for any point within 300 m and in front of the player's own heading (the full forward half, not a narrow cone —
	 *  deliberately wider than MakeCameraVisibilityCheck's view cone). OR'd into IsVisible for TimeSinceAutoStart's first
	 *  10 s only: the player must never see something appear or vanish right in their path the moment traffic turns on
	 *  (producer, 2026-10-24: a vehicle spawned 3 m ahead of the player). Null without a player pawn or camera. */
	std::function<bool(const Hts::Vec2&)> MakeStartupExclusionCheck() const;

	TUniquePtr<Hts::RoadGraph> Graph;
	TUniquePtr<Hts::Network> Net;
	TUniquePtr<Hts::TrafficWorld> World;
	TUniquePtr<Hts::SpawnPlanner> Planner;
	Hts::QualityLevel Quality = Hts::QualityLevel::High;
	bool bPaused = true;
	double LastStepMs_ = 0.0;
	FVector2D ObserverPos = FVector2D::ZeroVector;

	/** Set by OnWorldBeginPlay when the game auto-starts traffic; switches StepSimulation to the real-game spawn rule
	 *  (150 m RingInner/PrefillInner, the view-cone IsVisible check, the first-10-seconds forward exclusion) instead of the
	 *  editor test's tightened ring. */
	bool bAutoStarted = false;
	bool bAutoSpawned = false;
	float TimeSinceAutoStart = 0.0f;

	UPROPERTY()
	TMap<int32, TObjectPtr<AHtsTrafficVehicleActor>> TierAActors;

	/** Loaded once (LoadGraph) from Data/Vehicles/catalogue.json: the part-mesh vehicles whose id PartForCategory knows about. */
	TMap<FString, FHtsCataloguePart> CatalogueParts;
	UPROPERTY()
	TMap<int32, TObjectPtr<AHtsTrafficPartVehicleActor>> TierAPartActors;

	UPROPERTY()
	TObjectPtr<AHtsTrafficMidFarActor> MidFarActor;
	TMap<int32, FHtsMidFarInstance> MidFarInstances;
};
