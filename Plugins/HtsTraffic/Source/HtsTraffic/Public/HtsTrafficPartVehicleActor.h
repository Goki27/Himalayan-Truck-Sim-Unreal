#pragma once

// A Tier-A traffic vehicle built from a catalogue.json "part" entry: a Body static mesh plus however many separate wheel
// static meshes the real vehicle has (2 for a bike, 3 for an auto-rickshaw, 4 for a car or van — HtsVehicleCatalogue),
// instead of AHtsTrafficVehicleActor's one bone-skinned pack mesh. Real hub positions mean the wheel radius, wheelbase and
// track are measured from the catalogue, not guessed; wheel components are created at runtime in SetupFromCatalogue (the
// count is not known until then), not as fixed CreateDefaultSubobject members. Each wheel is a pivot (a USceneComponent
// placed at the hub) with the mesh attached at -hub, so the mesh renders at its baked position but rotating the pivot
// spins it in place around its own axle — the "offset the mesh by -hub" the asset note describes.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HtsVehicleCatalogue.h"
#include "HtsWheelFit.h"
#include "HtsTrafficPartVehicleActor.generated.h"

class UHtsTrafficShellComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class HTSTRAFFIC_API AHtsTrafficPartVehicleActor : public AActor
{
	GENERATED_BODY()

public:
	AHtsTrafficPartVehicleActor();

	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic")
	TObjectPtr<UStaticMeshComponent> Body;

	/** The solid body against the player (a ghost until the subsystem switches it on), fitted to the body mesh in SetupFromCatalogue. */
	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic")
	TObjectPtr<UHtsTrafficShellComponent> Shell;

	/** Creates one pivot + mesh component per entry (replacing any previous ones). BodyMesh may be null (logged, the body
	 *  is just invisible); a null WheelMesh entry drops that one wheel's visible mesh (logged) but keeps its pivot for the
	 *  wheelbase/track measurement. HubM is vehicle-space metres (nose +X, left -Y, ground z 0), same order as WheelMesh,
	 *  matching HtsVehicleCatalogue. WheelMesh and HubM must be the same length. */
	void SetupFromCatalogue(UStaticMesh* BodyMesh, const TArray<UStaticMesh*>& WheelMesh, const TArray<FVector>& HubM, const FHtsWheelRig& Rig = FHtsWheelRig());

	/** WorldLocationCm/HeadingRadians: this tick's pose from the core. SpeedMs is signed (negative while reversing). */
	void DriveTo(const FVector& WorldLocationCm, float HeadingRadians, float SpeedMs, float DeltaSeconds);

	int32 GetWheelCount() const { return WheelMeshComp.Num(); }
	/** Null for an out-of-range index. For the automation test (Hts.Traffic.SpawnSmoke) to confirm every wheel got a mesh and a real hub position. */
	const UStaticMeshComponent* GetWheelMesh(int32 Index) const { return WheelMeshComp.IsValidIndex(Index) ? WheelMeshComp[Index].Get() : nullptr; }
	const USceneComponent* GetWheelPivot(int32 Index) const { return WheelPivot.IsValidIndex(Index) ? WheelPivot[Index].Get() : nullptr; }

	/** The worst (largest) distance, cm, the last SnapToGround found between the core's own ground assumption and the
	 *  traced surface under a wheel — 0 before the first snap. For the automation test (producer, 2026-10-23: within 5 cm). */
	float WorstGroundGapCm() const { return WorstGroundGapCm_; }

	float GetRollDegrees() const { return FMath::RadiansToDegrees(RollRadians); }
	float GetSteerDegrees() const { return FMath::RadiansToDegrees(SteerRadians); }
	bool IsFrontWheel(int32 Index) const { return bIsFrontWheel.IsValidIndex(Index) && bIsFrontWheel[Index]; }
	/** A wheel's own radius (cm, measured from its tyre mesh) and its suspension right now (cm, up from rest). */
	float GetWheelRadiusCm(int32 Index) const { return RadiusCm.IsValidIndex(Index) ? RadiusCm[Index] : WheelRadiusCm; }
	float GetWheelTravelCm(int32 Index) const { return Index >= 0 && static_cast<size_t>(Index) < FitState.Offset.size() ? static_cast<float>(FitState.Offset[static_cast<size_t>(Index)] * 100.0) : 0.0f; }
	float GetWheelRollRadians(int32 Index) const { return WheelRoll.IsValidIndex(Index) ? WheelRoll[Index] : RollRadians; }
	float GetSteerRadians() const { return SteerRadians; }
	const FHtsWheelRig& GetRig() const { return Rig; }

private:
	void SpinWheels(float DeltaSeconds);
	/** Traces down from each wheel hub (world position derived from CoreLocationCm/HeadingRadians, not the actor's current
	 *  transform, since this runs before the actor is moved) to find pitch and roll from the real surface instead of
	 *  guessing flat ground; body Z is the average of the hits. All three are smoothed so a momentary miss does not pop the
	 *  car. Roll is skipped (stays 0) when the wheels share one Y (a bike, or an auto-rickshaw's single front wheel line),
	 *  since there is no left/right pair to measure it from. */
	void SnapToGround(const FVector& CoreLocationCm, float HeadingRadians, float DeltaSeconds, FVector& OutLocationCm, FRotator& OutExtraRotation);

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> WheelPivot;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> WheelMeshComp;
	TArray<FVector> HubCm;
	/** True for a wheel within 5 cm of the front-most hub's X (steering only ever applies to those). */
	TArray<bool> bIsFrontWheel;

	// measured from the hub positions at setup, not guessed (hub Z is a wheel's own radius: the catalogue's rigging
	// convention has the wheel touching ground z 0, hub height above it = radius).
	float WheelRadiusCm = 33.0f;
	/** Each wheel's own radius (its hub height) and roll angle: a road roller's two drums, a lorry's front and rear tyres differ. */
	TArray<float> RadiusCm;
	TArray<float> WheelRoll;
	float WheelbaseCm = 270.0f;
	float TrackCm = 150.0f;

	float SpeedMs = 0.0f;
	float RollRadians = 0.0f;
	float SteerRadians = 0.0f;
	float LastHeadingRadians = 0.0f;
	bool bHasLastHeading = false;

	FHtsWheelRig Rig;
	Hts::WheelFitState FitState; // the body on the ground and each wheel's suspension (Hts::FitWheels)
	float WorstGroundGapCm_ = 0.0f;
};
