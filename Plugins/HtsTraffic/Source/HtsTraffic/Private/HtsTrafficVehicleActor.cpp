#include "HtsTrafficVehicleActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

namespace
{
	const FName FrontLeftBone(TEXT("Wheel_Front_Left"));
	const FName FrontRightBone(TEXT("Wheel_Front_Right"));
	const FName RearLeftBone(TEXT("Wheel_Rear_Left"));
	const FName RearRightBone(TEXT("Wheel_Rear_Right"));
}

AHtsTrafficVehicleActor::AHtsTrafficVehicleActor()
{
	PrimaryActorTick.bCanEverTick = false; // driven explicitly by the subsystem's own clock (DriveTo), not the engine tick
	Mesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetMobility(EComponentMobility::Movable);
}

void AHtsTrafficVehicleActor::SetMesh(USkeletalMesh* InMesh)
{
	if (!InMesh || !Mesh) return;
	Mesh->SetSkinnedAssetAndUpdate(InMesh);
	bHasRefPose = false;
}

void AHtsTrafficVehicleActor::DriveTo(const FVector& WorldLocationCm, float HeadingRadians, float InSpeedMs, float DeltaSeconds)
{
	SpeedMs = InSpeedMs;
	FVector SnappedLocation = WorldLocationCm;
	SnappedLocation.Z = SnapToGround(WorldLocationCm, DeltaSeconds);
	const FRotator Rotation(0.0f, FMath::RadiansToDegrees(HeadingRadians), 0.0f);
	SetActorLocationAndRotation(SnappedLocation, Rotation);

	// steering angle is not in VehiclePose: approximated from how fast the heading itself is turning (a one-track bicycle
	// model read backwards). Only meaningful once a previous heading exists and the vehicle is not near-stationary.
	if (bHasLastHeading && DeltaSeconds > KINDA_SMALL_NUMBER)
	{
		const float YawRateRadS = FMath::FindDeltaAngleRadians(LastHeadingRadians, HeadingRadians) / DeltaSeconds;
		const float AbsSpeedCmS = FMath::Max(FMath::Abs(SpeedMs) * 100.0f, 50.0f); // floor avoids a huge angle from noise near a stop
		SteerRadians = FMath::Clamp(FMath::Atan2(YawRateRadS * WheelbaseCm, AbsSpeedCmS), -MaxSteerRadians, MaxSteerRadians);
	}
	else
	{
		SteerRadians = 0.0f;
	}
	LastHeadingRadians = HeadingRadians;
	bHasLastHeading = true;

	SpinWheels(DeltaSeconds);
}

float AHtsTrafficVehicleActor::SnapToGround(const FVector& CoreLocationCm, float DeltaSeconds)
{
	LastCoreZCm = CoreLocationCm.Z;
	UWorld* World = GetWorld();
	if (!World) return CoreLocationCm.Z;

	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HtsTrafficGroundSnap), false);
	QueryParams.AddIgnoredActor(this);
	const FVector Start = CoreLocationCm + FVector(0.0, 0.0, 200.0); // 2 m up
	const FVector End = CoreLocationCm - FVector(0.0, 0.0, 400.0); // 4 m down, per the producer's spec
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	// the trace hits the road surface almost every tick, so tracking it directly (no lag) is what keeps a vehicle's wheels
	// on the ground while it drives a grade — a hill road's own Z changes continuously, and a smoothed value always trails a
	// moving target (found 2026-10-24: 7.7 cm worst gap, consistent with lag on a loaded hill section, not a one-time
	// settle-in delay). Smoothing is now only the fallback for a genuine miss, so a single bad trace still does not pop the car.
	if (bHit)
	{
		SmoothedZ = Hit.Location.Z;
	}
	else if (bHasGroundHit)
	{
		SmoothedZ = FMath::FInterpTo(SmoothedZ, CoreLocationCm.Z, DeltaSeconds, 8.0f);
	}
	else
	{
		SmoothedZ = CoreLocationCm.Z;
	}
	bHasGroundHit = true;
	return SmoothedZ;
}

void AHtsTrafficVehicleActor::SpinWheels(float DeltaSeconds)
{
	if (!Mesh) return;

	if (!bHasRefPose)
	{
		if (Mesh->GetBoneIndex(FrontLeftBone) == INDEX_NONE || Mesh->GetBoneIndex(FrontRightBone) == INDEX_NONE ||
			Mesh->GetBoneIndex(RearLeftBone) == INDEX_NONE || Mesh->GetBoneIndex(RearRightBone) == INDEX_NONE)
			return; // no wheel bones by this name: the body still drives correctly, just no wheel spin
		RefFrontLeft = Mesh->GetBoneTransformByName(FrontLeftBone, EBoneSpaces::ComponentSpace);
		RefFrontRight = Mesh->GetBoneTransformByName(FrontRightBone, EBoneSpaces::ComponentSpace);
		RefRearLeft = Mesh->GetBoneTransformByName(RearLeftBone, EBoneSpaces::ComponentSpace);
		RefRearRight = Mesh->GetBoneTransformByName(RearRightBone, EBoneSpaces::ComponentSpace);
		bHasRefPose = true;
	}

	// shortcut: rolls around the bone's own local X (forward) axis, steers around its local Z (up) axis — neither verified
	// against the real mesh (no rendered editor in this session); swap the axes here if a wheel spins or turns the wrong way.
	RollRadians += (SpeedMs * 100.0f / WheelRadiusCm) * DeltaSeconds;
	const FTransform RollT(FQuat(FVector::ForwardVector, RollRadians));
	const FTransform SteerT(FQuat(FVector::UpVector, SteerRadians));
	const FTransform FrontT = SteerT * RollT;
	Mesh->SetBoneTransformByName(FrontLeftBone, FrontT * RefFrontLeft, EBoneSpaces::ComponentSpace);
	Mesh->SetBoneTransformByName(FrontRightBone, FrontT * RefFrontRight, EBoneSpaces::ComponentSpace);
	Mesh->SetBoneTransformByName(RearLeftBone, RollT * RefRearLeft, EBoneSpaces::ComponentSpace);
	Mesh->SetBoneTransformByName(RearRightBone, RollT * RefRearRight, EBoneSpaces::ComponentSpace);
}
