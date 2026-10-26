#pragma once

// Stand-ins of the project's vehicle data assets (UHtsVehicleSpec / UHtsVehicleDef / UHtsVehicleCatalogue live in the game module, which the plugin cannot link against and the private build copy does
// not contain): the same property names and types for the part of them the tests need. UHtsLevelTools::CreateVehicleAssets works on UClass pointers by reflection, so the tests run it on these.
// Tests: Hts.LevelTools.VehicleAssets (HtsLevelToolsTests.inc).

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "HtsVehicleAssetsTestTypes.generated.h"

class UStaticMesh;

UENUM()
enum class EHtsTestVehicleRole : uint8
{
	PlayerTruck,
	Tractor,
	TrafficCar,
};

USTRUCT()
struct FHtsTestAxle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float X = 0.f;
	UPROPERTY(EditAnywhere) float HalfTrack = 0.f;
	UPROPERTY(EditAnywhere) bool bSteered = false;
	UPROPERTY(EditAnywhere) bool bDriven = false;
};

UCLASS()
class UHtsTestVehicleSpec : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FText DisplayName;
	UPROPERTY(EditAnywhere) bool bHasEngine = true;
	UPROPERTY(EditAnywhere) float KerbTonnes = 0.f;
	UPROPERTY(EditAnywhere) FVector BodyBoxSize = FVector::ZeroVector;
	UPROPERTY(EditAnywhere) TArray<FHtsTestAxle> Axles;
	UPROPERTY(EditAnywhere) float PeakTorqueNm = 0.f;
	UPROPERTY(EditAnywhere) int32 StartGear = 2;
};

USTRUCT()
struct FHtsTestWheelArt
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> MeshLod1;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> MeshLod2;
	UPROPERTY(EditAnywhere) FVector ArtHub = FVector::ZeroVector;
};

USTRUCT()
struct FHtsTestPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FName Name;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> Mesh;
};

UCLASS()
class UHtsTestVehicleDef : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FName VehicleId;
	UPROPERTY(EditAnywhere) FText DisplayName;
	UPROPERTY(EditAnywhere) FText Description;
	UPROPERTY(EditAnywhere) EHtsTestVehicleRole Role = EHtsTestVehicleRole::PlayerTruck;
	UPROPERTY(EditAnywhere) int32 Tier = 2;
	UPROPERTY(EditAnywhere) bool bDrivable = true;
	UPROPERTY(EditAnywhere) float TrafficWeight = 0.f;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UHtsTestVehicleSpec> Spec;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> Body;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> BodyLod1;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UStaticMesh> BodyLod2;
	UPROPERTY(EditAnywhere) float ArtYawDeg = -90.f;
	UPROPERTY(EditAnywhere) TArray<FHtsTestWheelArt> Wheels;
	UPROPERTY(EditAnywhere) TArray<FHtsTestPart> Parts;
	UPROPERTY(EditAnywhere) FVector CameraEye = FVector(2.0, -0.5, 2.4);
	UPROPERTY(EditAnywhere) FVector CameraHood = FVector(2.6, 0.0, 3.0);
	UPROPERTY(EditAnywhere) FVector SizeM = FVector::ZeroVector;
	UPROPERTY(EditAnywhere) int32 TrianglesLod0 = 0;
	UPROPERTY(EditAnywhere) int32 MaterialSlots = 0;
	UPROPERTY(EditAnywhere) FString Source;
	UPROPERTY(EditAnywhere) FString Notes;
};

UCLASS()
class UHtsTestVehicleCatalogue : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TArray<TSoftObjectPtr<UHtsTestVehicleDef>> Vehicles;
};
