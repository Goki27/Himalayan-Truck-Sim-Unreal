#pragma once

// Unreal glue over the plain-C++ HtsTrafficCore: loads a road_graph.json, builds the network/world/spawn planner, and ticks
// them on its own clock (a tickable world subsystem, so a console-command test runs without the HtsTrafficEditor panel
// open). Everything is measured from the live ObserverPos (the editor panel feeds it the viewport camera every frame, the
// real game will feed the player): tier-A vehicles within TierAActorRadius get a real AHtsTrafficVehicleActor with a
// skeletal mesh, farther ones get a cheap instanced-mesh body (SyncMidFarInstances).

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "UObject/ObjectKey.h"
#include "HtsBudget.h"
#include "HtsContact.h"
#include "HtsModelPicker.h"
#include "HtsSignals.h"
#include "HtsRoadLocator.h"
#include "HtsWorld.h"
#include "HtsSpawn.h"
#include "HtsTrafficMidFarActor.h"
#include "HtsTrafficPartVehicleActor.h"
#include "HtsTrafficSettings.h"
#include "HtsTrafficVehicleActor.h"
#include "HtsVehicleCatalogue.h"
#include "HtsTrafficSubsystem.generated.h"

class ACameraActor;
class UHtsTrafficShellComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UAudioComponent;
class UHtsTrafficLampsComponent;
class USoundBase;

/** A traffic horn tap: the vehicle, where it is (world cm), its horn class, how long the tap lasts (s). Bound by the engine-audio session to
 *  play it its own way; while nothing is bound the subsystem plays the project's Horn_* sounds itself. */
DECLARE_MULTICAST_DELEGATE_FourParams(FHtsTrafficHornTap, int32, const FVector&, Hts::HornClass, float);

/** Where one simulated vehicle's mid/far body lives: which category's instanced component, and its slot in it. RemoveInstance
 *  swaps the last slot into a removed one, so the owning map entry for whichever vehicle held that last slot must be repointed. */
struct FHtsMidFarInstance
{
	TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
	int32 Index = INDEX_NONE;
	FTransform Last; // the transform last sent: a far instance that is not due this step (the governor's divisor, D77) keeps it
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

	/** Advances the simulation by Dt seconds of frame time (no-op when paused or not loaded): the world in fixed 50 ms steps (as many as
	 *  the time holds, at most three: a longer hitch is dropped, not replayed), the near vehicles drawn every call. Records the last
	 *  step's wall-clock cost in LastStepMs(). Called every tick automatically; exposed so a test can also step it by hand (Dt 0.05 = one step). */
	void StepSimulation(double Dt);
	/** How many fixed steps the last StepSimulation call made (0 on a frame between steps). */
	int32 StepsLastFrame() const { return StepsLastFrame_; }
	/** The last frame's cost by phase, ms: 0 planner + step (or its launch), 1 tier-A actors, 2 bodies, 3 horns and lamps, 4 mid/far. */
	const double* LastPhaseMs() const { return PhaseMs; }

	void SetQuality(Hts::QualityLevel Level);
	Hts::QualityLevel GetQuality() const { return Quality; }

	/** Multiplies the core's own per-km numbers (OnWorldBeginPlay applies UHtsTrafficSettings::DensityScale this way; a test
	 *  that wants to measure realistic in-game density calls this directly instead of going through a player-less BeginPlay). */
	void SetDensityScale(float Scale) { WaitStep(); if (Planner.IsValid()) Planner->Params.Profile.DensityScale = Scale; }

	/** The light and the weather the traffic drives in (for the sky and weather system to call): Daylight01 0 night .. 1 full day, the fog's
	 *  visibility in metres (anything large for none). It drives the headlights (each driver switches at his own level, Hts::HeadlightsByLight)
	 *  and the brain's own night and fog driving (WorldParams). Default: full day, no fog. */
	void SetAmbient(float Daylight01, float FogVisibilityM);
	/** Wet road film 0..1 (the drivers slow down, Hts::DriverEnv::Wetness) and the hour of the day for the rush-hour density curve (Hts::HourDensityFactor; negative = unknown,
	 *  then only day / night counts). For the weather system to call when they change. */
	void SetRoadWetness(float Wetness01);
	void SetHourOfDay(float Hour);
	float GetDaylight() const { return Daylight; }
	float GetFogVisibilityM() const { return FogVisibilityM; } // with GetDaylight: the light the player's lamps switch by (Hts::StepPlayerLamps)
	/** The HUD's hint for the player (PlayerReverse): a meeting that only he can end by moving his truck: where to (TargetS on Road), backing up or
	 *  pulling ahead, how far. bActive false = nothing to show. Read after the step, every frame or a few times a second. */
	/** The meeting hint as of this frame's traffic tick, read without waiting: the HUD asks every frame while the step runs on the worker, and
	 *  waiting for it there (WaitStep) cost the game thread 13 ms a frame (31 Oct, claude_temp/perf/r2/STEP4_RESULTS.md section 14). A step behind, as
	 *  everything drawn is. */
	Hts::MeetingDirector::PlayerHint GetMeetingHint() const { return MeetingHintNow; }
	/** The brain of a vehicle, or null (for tests and the inspector). */
	const Hts::WorldVehicle* FindVehicle(int32 VehicleId) const { WaitStep(); return World.IsValid() ? World->Find(VehicleId) : nullptr; }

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
	/** Logs every vehicle within RadiusM of the observer: its road, s, d, state, how far its body reaches beyond the lanes' edge, and where its actor is drawn
	 *  against its brain pose (Hts.Traffic.Dump; visual review's "a car on the dirt beside the road" reports, 31 Oct 2026). Waits for the step: a
	 *  debugging command, never for a per-frame path. Returns how many it logged. */
	int32 DumpVehicles(double RadiusM);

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
	// panel without a recompile. the store pack (VV2) meshes are only a safety net for a category without a catalogue model (none today; ApplyModelAvailability spawns none of those).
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
	int32 DeadEndCount() const { WaitStep(); return World.IsValid() ? static_cast<int32>(World->Entries().size()) : 0; }
	int32 VehicleCount() const { WaitStep(); return World.IsValid() ? World->VehicleCount() : 0; }
	double LastStepMs() const { return LastStepMs_; }

	/** So an empty screen is explained rather than silent (producer feedback): how many simulated vehicles currently have a
	 *  real tier-A actor (catalogue part-mesh or pack skeletal mesh) vs. only an instanced mid/far body, and the distance to
	 *  the nearest one from the observer. */
	int32 TierAActorCount() const { return TierAActors.Num() + TierAPartActors.Num(); }
	int32 MidFarInstanceCount() const { return MidFarInstances.Num(); }
	/** Mid/far instances not where their vehicle is (by more than ToleranceCm), or whose index is not on their component: 0 when the
	 *  bookkeeping holds. */
	int32 CountMisplacedMidFarInstances(double ToleranceCm) const;
	/** A transform a body may be drawn with: finite, within the map's reach (100 km of the origin), no zero scale. Anything else reaches
	 *  the renderer as a NaN or a precision-loss matrix (2026-10-28, an editor crash under the menu's flight). */
	static bool IsDrawableTransform(const FTransform& T);
	double NearestVehicleDistanceM() const;

	void GetTierCounts(int32& OutNear, int32& OutMid, int32& OutFar) const;
	void GetTierTargets(int32& OutNear, int32& OutMid, int32& OutFar) const;

	/** NH, SH, MDR, ODR, VIL, TRK — vehicles per km (both directions) at density scale 1; the panel's sliders bind straight to these. Null until a graph is loaded. */
	double* DensityByClass() { WaitStep(); return Planner.IsValid() ? Planner->Params.VehiclesPerKm : nullptr; }

	/** The player's horn / headlight-flash / hazards this tick, read from the player vehicle's own input state on the game
	 *  side (agreed interface, 2026-10-24, Docs/DRIVING.md "Player signals"): call once per tick, before traffic steps, e.g.
	 *  from HtsDriveGameMode::Tick using HtsVeh::PlayerSignals -- bHonking = HornHeldSeconds > 0, bHeadlightFlash = Flashes
	 *  grew since last tick (an edge, not held), bHazards = bHazards. A no-op before a graph is loaded. */
	void SetPlayerSignals(bool bHonking, bool bHeadlightFlash, bool bHazards)
	{
		WaitStep();
		if (World.IsValid()) World->SetPlayerSignals(bHonking, bHeadlightFlash, bHazards);
	}

	/** Destroys every traffic actor already in InWorld before this subsystem has spawned anything of its own this session:
	 *  a PIE world starts as a frozen duplicate of the editor world's own actors (producer, 2026-10-23: "the cars are not
	 *  moving" was exactly this), and one got saved into the Kumaon level itself. Called from Initialize (cleans the editor
	 *  world too, the moment this code is loaded) and OnWorldBeginPlay (covers the PIE-duplicate case). Public so it is
	 *  directly unit-testable without a saved level or a PIE session (Hts.Traffic.LeftoverActorsAreSwept). bOnlyFromDisk keeps
	 *  this session's own traffic and destroys only actors loaded from a level file (RF_WasLoaded): before an editor save
	 *  (HtsTrafficEditor) and before a panel spawn, when World Partition may have loaded an old saved one since Initialize. */
	void DestroyLeftoverTrafficActors(UWorld& InWorld, bool bOnlyFromDisk = false);

	/** The player's truck as the traffic sees it (TrafficWorld::SetPlayer through Hts::RoadLocator; playtest 2026-10-26: nobody called it,
	 *  a van drove inside the truck). Refreshed every step from the first player's pawn: the box of its colliding components, its velocity,
	 *  its ground height. False while the truck is on no road, or there is no truck. */
	bool HasPlayerBody() const { return bHasPlayerBody; }
	const Hts::Body& GetPlayerBody() const { return PlayerBody; }
	/** The truck's front and rear halves on the roads under them (front first; empty off the road), GetPlayerBody being their cover. */
	const std::vector<Hts::Body>& GetPlayerParts() const { return PlayerParts; }
	/** For a test without a player controller (the editor world): this actor stands in for the player's pawn. Null = the real pawn. */
	void SetPlayerActorOverride(AActor* Actor) { PlayerActorOverride = Actor; }
	/** The traffic's vehicles within RadiusM of a point, as the boxes of the player-vs-traffic contact check (UpdateBodies): the tier-A shells and the wrecks, centre, facing, half length
	 *  and half width in metres, velocity in m/s on the plane. The player's route autopilot brakes for what of them is in its path (HtsVeh::AutopilotObstacle). Game thread. */
	/** A toll plaza at a point of the map (game metres): traffic slows to SpeedMps and keeps OffsetD from the centre line round it. False while there is no road network or no road there. */
	bool AddTollZone(const FVector2D& GameM, double OffsetD, double SpeedMps);
	void GetVehicleBoxesNear(const FVector& CentreCm, double RadiusM, TArray<Hts::ContactBox>& Out) const;
	/** Tier-A vehicles whose shell blocks the player right now (UHtsTrafficShellComponent), and the wrecks physics has. */
	int32 SolidBodyCount() const { return SolidNow; }
	int32 WreckCount() const { return Wrecks.Num(); }
	/** Removes every wreck now (a new run, a test). */
	void DestroyWrecks();
	/** The near (tier-A) actor drawing this vehicle, null when it has none. */
	AActor* TierAActorOf(int32 VehicleId) const;
	/** Game-thread milliseconds of the last traffic tick: the player's body, the core step, the actors and the instances (budget 1.2 ms). */
	double LastFrameMs() const { return LastFrameMs_; }
	const Hts::RoadLocator* GetLocator() const { return Locator.Get(); }
	/** A pose on the nearest road for a truck that is off it (Backspace recovery, 16 Nov 2026): the middle of the nearest carriageway
	 *  within MaxM on the map, with the yaw along the road the way Facing points and the pitch of its grade (a one-way road's allowed way
	 *  wins). False when no road is that near, or the traffic has no world yet. Game thread. */
	bool NearestRoadPose(const FVector& WorldCm, const FVector& Facing, double MaxM, FVector& OutCm, float& OutYawDeg, float& OutPitchDeg) const;
	/** Whether vehicles of this category are spawned at all (ApplyModelAvailability), and which catalogue model a vehicle wears (null: pack mesh). */
	bool SpawnsCategory(Hts::VehicleCategory Category) const
	{
		WaitStep();
		if (!World.IsValid()) return false;
		for (const Hts::VehicleType& T : World->Types) if (T.Category == Category && (T.DayWeight > 0.0 || T.NightWeight > 0.0)) return true;
		return false;
	}
	const FHtsCataloguePart* ModelFor(Hts::VehicleCategory Category, int32 VehicleId) const { return PartForCategory(Category, VehicleId); }

	Hts::ContactRule ContactRule;

	/** The AI's horns and lamps (Hts::DriverEvent, Driver::Indicator; the hill-traffic session's horn and light language): read once per step.
	 *  A honk is a horn tap, a double honk two, a flash the headlights for a moment, an indicator blinks; only within SignalRadiusM of the
	 *  player (or the observer), at most MaxHornVoices at once, nothing for mid or far vehicles. */
	FHtsTrafficHornTap OnHornTap;
	void QueueSignal(Hts::DriverEvent::Kind Kind, int32 VehicleId);
	int32 HornTapsStarted() const { return HornTapsStarted_; }
	UHtsTrafficLampsComponent* LampsOf(int32 VehicleId) const { const TWeakObjectPtr<UHtsTrafficLampsComponent>* L = Lamps.Find(VehicleId); return L ? L->Get() : nullptr; }
	/** The simulated vehicle a tier-A actor stands for, INDEX_NONE for any other actor. */
	int32 VehicleIdOf(const AActor* Actor) const;
	float SignalRadiusM = 150.0f;
	int32 MaxHornVoices = 4;

	UPROPERTY(EditAnywhere, Category = "Hts Traffic") TSoftObjectPtr<USoundBase> HornCar = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Audio/Horn_Car.Horn_Car")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic") TSoftObjectPtr<USoundBase> HornBike = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Audio/Horn_Bike.Horn_Bike")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic") TSoftObjectPtr<USoundBase> HornSmall = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Audio/Horn_Small.Horn_Small")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic") TSoftObjectPtr<USoundBase> HornBus = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Audio/Horn_Bus.Horn_Bus")));
	UPROPERTY(EditAnywhere, Category = "Hts Traffic") TSoftObjectPtr<USoundBase> HornTruck = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/HimalayanTruckSim/Audio/Horn_Truck.Horn_Truck")));

private:
	void UpdatePlayerBody();
	/** Switches every tier-A shell between ghost and solid (Hts::UpdateSolid), hands hard-hit vehicles over to physics, ages the wrecks and
	 *  puts them into the core as obstacles so the traffic stops for them or goes round. */
	void UpdateBodies(float Dt);
	void HandOverToPhysics(int32 VehicleId, AActor* Actor, UHtsTrafficShellComponent* Shell);
	void LogCost(float Dt);
	void UpdateSignals(float Dt);
	struct FHtsHornPlay
	{
		int32 VehicleId = INDEX_NONE;
		Hts::DriverEvent::Kind Kind = Hts::DriverEvent::Kind::Honk;
		double Start = 0.0;
		int32 TapsStarted = 0;
		TWeakObjectPtr<UAudioComponent> Voice;
	};
	TArray<FHtsHornPlay> HornPlays;
	TMap<int32, double> FlashUntil;
	TMap<int32, TWeakObjectPtr<UHtsTrafficLampsComponent>> Lamps;
	double SignalClock = 0.0;
	int32 HornTapsStarted_ = 0;

	// test hooks (not in a shipping build): Data/Generated/traffic_test_args.json puts chosen vehicles next to the player and points a
	// close camera at one (the tyre and paint checks on screen), with a log. Absent file = nothing happens.
	void LoadTestArgs();
	void RunTestHooks(float Dt);
	void TestLog(const FString& Line) const;
	struct FHtsTestSpawn
	{
		float At = 0.0f;       // seconds after auto-start
		float AheadM = 20.0f;  // along the player's road, in the way it faces (negative: behind)
		FString Category;      // Hts::VehicleCategory name, e.g. "Hatchback"
		FString Part;          // optional catalogue id, e.g. "traffic_car_hatch_a"
		float SpeedMs = 0.0f;
		bool bAgainst = false; // "dir": "against": drives the other way, in its own lane (the truck's lane where the truck stands on the wrong side)
		int32 Id = INDEX_NONE;
		bool bGaveUp = false;
		// "when_road" + "when_s_min" / "when_s_max": nothing happens before the truck is on that road between those s (a place, not a time:
		// the route autopilot's pace varies, the hairpin film of 2026-10-27 take 5 was born 98 m early); the give-up clock starts there
		int32 WhenRoad = INDEX_NONE;
		float WhenSMin = -1.0e9f, WhenSMax = 1.0e9f;
		float TriggeredAt = -1.0f;
	};
	TArray<FHtsTestSpawn> TestSpawns;
	TMap<int32, FString> TestPartOverride;
	FString TestLogPath;
	bool bTestCloseup = false;
	float TestCloseupAt = 3.0f;
	FVector TestCamM = FVector(1.8, -4.2, 0.9), TestLookM = FVector(0.6, 0.0, 0.35); // vehicle frame, metres: nose +X, left -Y
	float TestClock = 0.0f, TestLogTimer = 0.0f;
	TWeakObjectPtr<ACameraActor> TestCam;
	// "audit": {"every": 1, "shot_every": 6, "shots": "<folder>"}: every tier-A body near the view in the log (its height over the ground,
	// its tilt, what the first surface from above is), and pictures: the player's own view, then a close one of the worst body in it. Works
	// with no truck (the main menu's flight over the map, the producer's "vehicles flying", 2026-10-28).
	void RunAudit(float Dt);
	bool bAudit = false;
	float AuditEvery = 1.0f, AuditShotEvery = 6.0f, AuditTimer = 0.0f, AuditShotTimer = 0.0f;
	FString AuditShotsDir;
	int32 AuditShotIndex = 0, AuditPhase = 0, AuditPhaseFrames = 0, AuditTargetId = INDEX_NONE;
	TWeakObjectPtr<AActor> AuditPrevView;

	void SyncTierAActors(float Dt);
	void SyncMidFarInstances();
	void RemoveMidFarInstance(int32 VehicleId);
	void ReportUndrawable(int32 VehicleId, const TCHAR* What, const FTransform& T);
	int32 UndrawableCount = 0;
	double UndrawableLoggedAt = -1.0e9;
	void ReportWheelOverWall(const Hts::WorldVehicle& V, int32 Wheels, double HighM);
	int32 WallWheelCount = 0;
	double WallLoggedAt = -1.0e9;
	USkeletalMesh* MeshForCategory(Hts::VehicleCategory Category) const;
	/** A catalogue.json part-mesh vehicle for this category, picked stably per vehicle id (so one simulated vehicle keeps
	 *  the same mesh for its life); false when the category has no catalogue match yet (falls back to the pack mesh). */
	const FHtsCataloguePart* PartForCategory(Hts::VehicleCategory Category, int32 VehicleId) const;
	/** Sets the spawn weight of every vehicle type to 0 that has neither a catalogue model nor a fitting pack mesh (after each TrafficWorld::Init). */
	void ApplyModelAvailability(Hts::TrafficWorld& InWorld) const;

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

	/** The world steps at a fixed pace, SimStepS (20 Hz, the brain's own rate); every frame draws the near vehicles between its last two
	 *  steps through the motion layer (Hts::MotionStep), one step late. SimCarry: the frame time not stepped yet. */
	static constexpr double SimStepS = 0.05;
	double SimCarry = 0.0;
	int32 StepsLastFrame_ = 0;
	/** One near vehicle as the motion layer draws it: the brain's last two samples and what is shown. */
	struct FMotionTrack
	{
		Hts::BrainSample Prev, Cur;
		Hts::MotionState State;
		Hts::MotionClass Class;
		bool bHasClass = false;
		double FrontAheadM = -1.0, WheelbaseM = -1.0; // the drawn model's own axles (-1: the brain's figures)
		bool bHasAxles = false;
	};
	TMap<int32, FMotionTrack> MotionTracks;
	float Daylight = 1.0f, FogVisibilityM = 100000.0f;
	float RoadWetness = 0.0f, HourOfDay = -1.0f;
	TMap<int32, uint8> LampWas; // per near vehicle, last frame: 1 headlights by the light, 2 brake lamps (their hysteresis)
	/** The game's Tick runs the world's steps on a worker: launched at the end of the traffic's own frame work, joined at the start of the
	 *  next (they run while the rest of the game frame does). The world is idle during the traffic's own work; any other caller waits for
	 *  the step first (WaitStep in every public method that reads the world, JoinStep in every one that changes it). StepSimulation by
	 *  hand (the editor tests) steps at once, on the game thread. */
	mutable UE::Tasks::FTask StepTask;
	bool bStepInFlight = false;
	std::vector<Hts::DriverEvent> TaskEvents; // the steps' events, gathered on the worker (the core keeps one step's only)
	double TaskMs = 0.0;
	int32 TaskSteps = 0;
	/** The time the near vehicles are drawn at: a step behind the newest samples, moving on with the frames, never past them. */
	double DisplayTime = -1.0;
	uint32 DrawFrame = 0; // counts the drawn frames: a far tier-A vehicle traces its ground on every third (staggered by its id)
	void WaitStep() const { if (StepTask.IsValid()) StepTask.Wait(); }
	void JoinStep();
	void FrameSimulation(double Dt, bool bAsync);
	/** Before a step, on the game thread: the planner, the first fill, the player's body. After it: the events' signals (sync), the near
	 *  vehicles' samples, the far instances. */
	void PreStep(double Dt);
	void PostStep();
	void SampleMotion();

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
	Hts::ModelPicker Picker;
	UPROPERTY()
	TMap<int32, TObjectPtr<AHtsTrafficPartVehicleActor>> TierAPartActors;

	UPROPERTY()
	TObjectPtr<AHtsTrafficMidFarActor> MidFarActor;
	TMap<int32, FHtsMidFarInstance> MidFarInstances;

	TUniquePtr<Hts::RoadLocator> Locator;
	TWeakObjectPtr<AActor> PlayerActorOverride;
	bool bHasPlayerBody = false;
	Hts::Body PlayerBody;
	std::vector<Hts::Body> PlayerParts;
	int32 PlayerHintRoad = -1;
	Hts::MeetingDirector::PlayerHint MeetingHintNow; // GetMeetingHint: set once a frame while the world is idle (FrameSimulation)
	float MeetingLogTimer = 0.f;
	FVector PlayerCentreCm = FVector::ZeroVector, PlayerVelocityCmS = FVector::ZeroVector;
	FVector PlayerFacing = FVector::ForwardVector, PlayerHalfSizeCm = FVector::ZeroVector;
	float PlayerRadiusCm = 0.0f;

	struct FHtsWreck
	{
		TWeakObjectPtr<AActor> Actor;
		float Age = 0.0f;
		float AgainstPlayer = 0.0f; // seconds it has lain at rest against the truck
	};
	TArray<FHtsWreck> Wrecks;
	bool bWreckObstacles = false;
	int32 SolidNow = 0;

	/** Source paint material -> its toned-down instance, one for every car that wears it (HtsTrafficPaint). */
	UPROPERTY()
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> PaintFixes;
	TSet<TObjectKey<UInstancedStaticMeshComponent>> PaintedInstanceComponents;

	double LastFrameMs_ = 0.0;
	double CostSumMs = 0.0, CostMaxMs = 0.0;
	double PhaseMs[6] = {}; // the last step: player body + planner + core step, tier-A actors, bodies, signals, mid/far instances, the join (events, samples, far instances)
	double PhaseSumMs[6] = {};
	double WaitMs_ = 0.0, WaitSumMs = 0.0; // the game thread's wait for the worker's step at the join: the worker's lateness, not the traffic's own cost (D75)
	// the budget governor (D77): fed the traffic's own time every frame; it slows the far instances, trims the far and mid tiers, shrinks the actor radius
	Hts::BudgetGovernor Governor;
	float ConfiguredTierARadius = 400.0f; // the setting; TierAActorRadius is this times the governor's scale while auto-started
	int32 FarSyncStep = 0;              // counts the far-instance syncs, for FarUpdateDue
	int32 CostFrames = 0;
	float CostLogTimer = 0.0f;
};
