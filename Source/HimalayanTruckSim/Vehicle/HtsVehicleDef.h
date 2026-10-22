// UHtsVehicleDef: one vehicle of the game as a data asset (art + tuning + camera + licence), and UHtsVehicleCatalogue: the list of all of them.
// The player trucks, the tractor and the traffic cars / vans / auto-rickshaw / bike all come from here; the pawn (AHtsTruckPawn) builds itself from a def,
// traffic reads the same defs. Numbers (axles, engine, gearbox ...) are in the UHtsVehicleSpec the def points at; art numbers are here.
// Vehicle space everywhere: X forward, Y right, Z up, metres, origin on the ground under the vehicle at rest.
// Art frame: the meshes of the Unity export (trucks) are modelled facing +Y with the left side at +X, so ArtYawDeg is -90 for them; the Indian
// cars / vans of Tools/blender/prepare_assets.py have their own yaw (checked in the showroom, Maps/Showroom). A mesh is put at ArtOffset with that yaw.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HtsVehicleDef.generated.h"

class UStaticMesh;
class UHtsVehicleSpec;

UENUM(BlueprintType)
enum class EHtsVehicleRole : uint8
{
	PlayerTruck     UMETA(ToolTip = "Rigid truck the player can buy and drive (full cab)."),
	Tractor         UMETA(ToolTip = "Tractor unit that pulls a semi-trailer."),
	Trailer         UMETA(ToolTip = "Semi-trailer."),
	TrafficCar      UMETA(ToolTip = "Car, SUV, MPV: traffic only."),
	TrafficVan      UMETA(ToolTip = "Van, minibus, pickup: traffic only."),
	TrafficTruck    UMETA(ToolTip = "Lorry / tempo: traffic only."),
	TrafficBus      UMETA(ToolTip = "Bus: traffic (and the later bus career)."),
	ThreeWheeler    UMETA(ToolTip = "Auto-rickshaw."),
	TwoWheeler      UMETA(ToolTip = "Motorbike, scooter."),
};

/** One wheel's art: the mesh keeps its pivot at the model origin, the geometry sits at the hub (ArtHub), so the pawn pulls it back to turn it around the hub. */
USTRUCT(BlueprintType)
struct FHtsWheelArt
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wheel")
	TSoftObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wheel", meta = (ToolTip = "Lower detail of the same tyre (optional)."))
	TSoftObjectPtr<UStaticMesh> MeshLod1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wheel")
	TSoftObjectPtr<UStaticMesh> MeshLod2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wheel", meta = (Units = "m", ToolTip = "Hub centre in vehicle space (X forward, Y right, Z up) where the modelled tyre sits."))
	FVector ArtHub = FVector::ZeroVector;
};

/** A part of the model that is separate from the body (steering wheel, mirror, gauge needle) and keeps the model's origin. */
USTRUCT(BlueprintType)
struct FHtsVehiclePart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Part")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Part")
	TSoftObjectPtr<UStaticMesh> Mesh;
};

UCLASS(BlueprintType)
class HIMALAYANTRUCKSIM_API UHtsVehicleDef : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General", meta = (ToolTip = "Stable id (saves, jobs, traffic tables), e.g. heavy_kraz250. Never shown to the player."))
	FName VehicleId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General", meta = (ToolTip = "Player-visible name: fictional, never a real maker or model."))
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General")
	EHtsVehicleRole Role = EHtsVehicleRole::PlayerTruck;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General", meta = (ToolTip = "0 light .. 3 articulated (the shop tiers of the Unity game)."))
	int32 Tier = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General", meta = (ToolTip = "True when the pawn can drive it (it has a Spec and the rig: Tyre_xx at the hubs)."))
	bool bDrivable = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "General", meta = (ToolTip = "Relative frequency in normal traffic (0 = never)."))
	float TrafficWeight = 0.f;

	/** Tuning numbers (axles, tyres, engine, gearbox, brakes). Empty for vehicles without a sim (traffic cars). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tuning")
	TSoftObjectPtr<UHtsVehicleSpec> Spec;

	// ---------------------------------------------------------------- art
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UStaticMesh> Body;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UStaticMesh> BodyLod1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UStaticMesh> BodyLod2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art", meta = (Units = "deg", ToolTip = "Yaw that turns the modelled mesh to vehicle space (nose on +X). -90 for the Unity-export trucks."))
	float ArtYawDeg = -90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art", meta = (Units = "m", ToolTip = "Where the model origin sits in vehicle space."))
	FVector ArtOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art", meta = (ToolTip = "Wheels in sim order: axle 0 left, axle 0 right, axle 1 left, ..."))
	TArray<FHtsWheelArt> Wheels;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art", meta = (ToolTip = "Separate parts that stay with the body: steering wheel, mirrors, gauges."))
	TArray<FHtsVehiclePart> Parts;

	// ---------------------------------------------------------------- cameras (vehicle space, m)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (Units = "m", ToolTip = "Driver's eye (cockpit view)."))
	FVector CameraEye = FVector(2.f, -0.5f, 2.4f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (Units = "m", ToolTip = "Bonnet camera."))
	FVector CameraHood = FVector(2.6f, 0.f, 3.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (Units = "m", ToolTip = "Chase camera: pivot height over the ground."))
	float ChasePivotHeight = 2.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (Units = "m", ToolTip = "Chase camera: distance behind the pivot."))
	float ChaseDistance = 14.5f;

	// ---------------------------------------------------------------- facts for the catalogue and the traffic side
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Facts", meta = (Units = "m", ToolTip = "Length, width, height of the model (X, Y, Z of vehicle space)."))
	FVector SizeM = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Facts")
	int32 TrianglesLod0 = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Facts")
	int32 MaterialSlots = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Facts", meta = (MultiLine = true, ToolTip = "Where the model comes from and how it was prepared."))
	FString Source;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Facts", meta = (MultiLine = true, ToolTip = "Licence / credit line, open issues (brand marks, materials)."))
	FString Notes;

	/** Loads the spec (null when the vehicle has none). */
	UHtsVehicleSpec* LoadSpec() const;
};

UCLASS(BlueprintType)
class HIMALAYANTRUCKSIM_API UHtsVehicleCatalogue : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalogue")
	TArray<TSoftObjectPtr<UHtsVehicleDef>> Vehicles;

	/** The def with this id (loads it), null when there is none. */
	UFUNCTION(BlueprintCallable, Category = "Catalogue")
	UHtsVehicleDef* Find(FName VehicleId) const;

	/** Every def of a role (loads them). */
	UFUNCTION(BlueprintCallable, Category = "Catalogue")
	TArray<UHtsVehicleDef*> FindByRole(EHtsVehicleRole Role) const;

	/** The project's catalogue asset (/Game/HimalayanTruckSim/Vehicles/VehicleCatalogue). */
	static UHtsVehicleCatalogue* Get();
};
