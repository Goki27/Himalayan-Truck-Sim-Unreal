#pragma once

// Unreal glue over the plain-C++ HtsTrafficCore: loads a road_graph.json, builds the network/world/spawn planner, and steps
// them when asked (the HtsTrafficEditor panel drives the clock; this subsystem never ticks on its own). First version: real
// counts and step timings from the core, no vehicle actors yet — that is the milestone after the engine module itself lands.

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HtsWorld.h"
#include "HtsSpawn.h"
#include "HtsTrafficSubsystem.generated.h"

UCLASS()
class HTSTRAFFIC_API UHtsTrafficSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Loads and builds the network + world from a road_graph.json file. False (with OutError set) on any error; the previous graph, if any, is kept. */
	bool LoadGraph(const FString& Path, FString& OutError);
	bool IsLoaded() const { return World.IsValid(); }

	/** Advances the simulation by Dt seconds (no-op when paused or not loaded); records the step's wall-clock cost in LastStepMs(). */
	void StepSimulation(double Dt);

	void SetQuality(Hts::QualityLevel Level);
	Hts::QualityLevel GetQuality() const { return Quality; }

	/** Puts the whole density-driven population in at once around ObserverPos (UE world units, cm), out of sight of it. */
	void SpawnOnHeroRoad(const FVector2D& ObserverPos);
	void ClearVehicles();

	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	bool IsPaused() const { return bPaused; }

	int32 RoadCount() const { return Graph.IsValid() ? static_cast<int32>(Graph->Roads.size()) : 0; }
	int32 JunctionCount() const { return Graph.IsValid() ? static_cast<int32>(Graph->Junctions.size()) : 0; }
	int32 ComponentCount() const { return Graph.IsValid() ? static_cast<int32>(Graph->Components.size()) : 0; }
	int32 DeadEndCount() const { return World.IsValid() ? static_cast<int32>(World->Entries().size()) : 0; }
	int32 VehicleCount() const { return World.IsValid() ? World->VehicleCount() : 0; }
	double LastStepMs() const { return LastStepMs_; }

	void GetTierCounts(int32& OutNear, int32& OutMid, int32& OutFar) const;
	void GetTierTargets(int32& OutNear, int32& OutMid, int32& OutFar) const;

	/** NH, SH, MDR, ODR, VIL, TRK — vehicles per km (both directions) at density scale 1; the panel's sliders bind straight to these. Null until a graph is loaded. */
	double* DensityByClass() { return Planner.IsValid() ? Planner->Params.VehiclesPerKm : nullptr; }

private:
	TUniquePtr<Hts::RoadGraph> Graph;
	TUniquePtr<Hts::Network> Net;
	TUniquePtr<Hts::TrafficWorld> World;
	TUniquePtr<Hts::SpawnPlanner> Planner;
	Hts::QualityLevel Quality = Hts::QualityLevel::High;
	bool bPaused = true;
	double LastStepMs_ = 0.0;
};
