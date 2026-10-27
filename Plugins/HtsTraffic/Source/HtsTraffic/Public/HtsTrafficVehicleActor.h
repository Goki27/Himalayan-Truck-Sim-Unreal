#pragma once

// A Tier-A traffic vehicle: a poseable-mesh actor driven every tick from the plain-C++ core's pose. No physics, no Chaos —
// position and rotation are set directly from HtsTrafficCore's kinematic state; wheel bones are rolled from distance
// travelled. HtsTrafficCore's VehiclePose carries no steering angle, so the front wheels' turn is approximated from the
// heading's own rate of change (a one-track bicycle model read backwards: steer = atan(yaw_rate * wheelbase / speed)) —
// an engine-side estimate, not a core change, since the core has no reason to know about a visible steering wheel angle.
// A poseable mesh component (not a plain skeletal mesh component) is what Unreal gives bone-by-name transform overrides to.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HtsTrafficVehicleActor.generated.h"

class UHtsTrafficShellComponent;
class UPoseableMeshComponent;
class USkeletalMesh;

UCLASS(Transient) // never saved, whatever spawns it: no level and no World Partition actor file (2026-10-27: four were in the Kumaon level)
class HTSTRAFFIC_API AHtsTrafficVehicleActor : public AActor
{
	GENERATED_BODY()

public:
	AHtsTrafficVehicleActor();

	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic")
	TObjectPtr<UPoseableMeshComponent> Mesh;

	/** The solid body against the player (a ghost until the subsystem switches it on), fitted to the mesh in SetMesh. */
	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic")
	TObjectPtr<UHtsTrafficShellComponent> Shell;

	void SetMesh(USkeletalMesh* InMesh);
	/** WorldLocationCm/HeadingRadians: this tick's pose from the core, already converted to UE units. SpeedMs is signed (negative while reversing). */
	void DriveTo(const FVector& WorldLocationCm, float HeadingRadians, float SpeedMs, float DeltaSeconds);

	/** How far the last ground trace put this actor below (+) or above (-) the core's own Z, cm; 0 until the first successful
	 *  trace. Mid/far instances (no trace of their own) apply the tier-A average of this instead of the raw core Z. */
	float LastGroundOffsetCm() const { return bHasGroundHit ? SmoothedZ - LastCoreZCm : 0.0f; }

	/** A wheel bone's component-space pose turned by ComponentRotation (a rotation in the vehicle's own axes) about the bone's own pivot. */
	static FTransform PosedWheel(const FTransform& RefComponentSpace, const FQuat& ComponentRotation);

	float GetRollDegrees() const { return FMath::RadiansToDegrees(RollRadians); }
	float GetSteerDegrees() const { return FMath::RadiansToDegrees(SteerRadians); }

private:
	void SpinWheels(float DeltaSeconds);
	/** Downward line trace at the actor's own X/Y to find the real road surface (the core's own Z can disagree with the
	 *  rendered mesh by tens of cm — producer, 2026-10-23); smoothed so a momentary miss does not pop the car. */
	float SnapToGround(const FVector& CoreLocationCm, float DeltaSeconds);

	// measured per mesh from its wheel bones the first time the wheels turn (SpinWheels): the bone height is the radius (the mesh's
	// ground is z 0), the front-to-rear bone spread the wheelbase; these are only the values before that. (The pack's vehicles are no
	// longer spawned by the traffic since 2026-10-26, see UHtsTrafficSubsystem::ApplyModelAvailability; they stay correct if used.)
	float WheelRadiusCm = 33.0f;
	float WheelbaseCm = 270.0f;
	static constexpr float MaxSteerRadians = 0.61f; // ~35 degrees

	float SpeedMs = 0.0f;
	float RollRadians = 0.0f;
	float SteerRadians = 0.0f;
	float LastHeadingRadians = 0.0f;
	bool bHasLastHeading = false;
	bool bHasRefPose = false;
	FTransform RefFrontLeft, RefFrontRight, RefRearLeft, RefRearRight;

	float SmoothedZ = 0.0f;
	float LastCoreZCm = 0.0f;
	bool bHasGroundHit = false;
};
