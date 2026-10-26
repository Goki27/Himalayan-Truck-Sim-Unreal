#pragma once

// Loads the part-mesh traffic vehicles (a Body static mesh plus named wheel meshes at catalogue hub positions) from
// Data/Vehicles/catalogue.json. Wheel count varies by vehicle (2 for a bike, 3 for an auto-rickshaw, 4 for a car or van);
// one-mesh vehicles (the VehicleVarietyVol2 pack) are AHtsTrafficVehicleActor's own fallback, not read from here.

#include "CoreMinimal.h"

class UStaticMesh;

/** How the traffic moves one model's wheels (Data/Vehicles/traffic_wheel_rigs.json): the axle in the model's frame, the lock, the suspension,
 *  and, only when given, the steered wheels and the radii (otherwise the front-most hubs and each tyre mesh's own measured radius). */
struct FHtsWheelRig
{
	FVector SpinAxis = FVector(0.0, 1.0, 0.0);
	float MaxSteerDeg = 35.0f;
	float TravelM = 0.08f;
	TArray<int32> Front;
	TArray<float> RadiusM;
};

struct FHtsCataloguePart
{
	FString Id;
	TSoftObjectPtr<UStaticMesh> Body;
	/** Same length and order as HubsM. */
	TArray<TSoftObjectPtr<UStaticMesh>> WheelMeshes;
	/** Vehicle-space metres (nose +X, left -Y, ground z 0): where each wheel's own pivot sits. */
	TArray<FVector> HubsM;
	/** From the catalogue entry: "role", "traffic_role", "traffic_weight" (the share in the spawn mix of its category; 0 = never drawn). */
	FString Role, TrafficRole;
	double Weight = 0.0;
	/** Filled by LoadTrafficParts from traffic_wheel_rigs.json: the defaults, then the traffic role's, then this model's own corrections. */
	FHtsWheelRig Rig;
};

namespace HtsVehicleCatalogue
{
	/** Reads Data/Vehicles/catalogue.json (project-relative) and returns the part-mesh entries whose id is in WantedIds,
	 *  keyed by id. An id that is missing or has no body/wheels is simply absent from the result (logged), never a crash —
	 *  the caller falls back to the pack mesh for it. */
	HTSTRAFFIC_API TMap<FString, FHtsCataloguePart> LoadParts(const TArray<FString>& WantedIds);

	/** Every traffic entry (one with a "traffic_role") of Data/Vehicles/catalogue.json, or of Json when given: the models the traffic
	 *  dresses its vehicles in. An entry without a body or wheels, or (bCheckAssets) whose body or a wheel mesh does not exist, is left out
	 *  (logged). An entry of weight 0 is read but never drawn (Hts::ModelPicker). */
	HTSTRAFFIC_API TMap<FString, FHtsCataloguePart> LoadTrafficParts(const FString* Json = nullptr, bool bCheckAssets = true);

	/** Fills each part's Rig from Data/Vehicles/traffic_wheel_rigs.json (or from RigsJson when given). A missing or broken file leaves the
	 *  built-in defaults (logged); an unknown spin axis keeps +Y (logged). */
	HTSTRAFFIC_API void ApplyWheelRigs(TMap<FString, FHtsCataloguePart>& Parts, const FString* RigsJson = nullptr);
}
