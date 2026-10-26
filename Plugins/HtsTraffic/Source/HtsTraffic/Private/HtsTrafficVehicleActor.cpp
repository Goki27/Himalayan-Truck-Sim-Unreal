#include "HtsTrafficVehicleActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HtsTrafficShellComponent.h"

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
	Shell = CreateDefaultSubobject<UHtsTrafficShellComponent>(TEXT("Shell"));
	Shell->SetupAttachment(Mesh);
}

void AHtsTrafficVehicleActor::SetMesh(USkeletalMesh* InMesh)
{
	if (!InMesh || !Mesh) return;
	Mesh->SetSkinnedAssetAndUpdate(InMesh);
	Shell->FitTo(InMesh->GetBounds().GetBox());
	bHasRefPose = false;
}

void AHtsTrafficVehicleActor::DriveTo(const FVector& WorldLocationCm, float HeadingRadians, float InSpeedMs, float DeltaSeconds)
{
	SpeedMs = InSpeedMs;
	if (Shell->IsWreck()) return; // physics has it now; the subsystem no longer drives it
	Shell->SetKinematicVelocity(FVector(FMath::Cos(HeadingRadians), FMath::Sin(HeadingRadians), 0.0) * (InSpeedMs * 100.0));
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

	// rolls about the vehicle's own lateral axis (component Y) and steers about its up axis (component Z), through each bone's own
	// pivot, whatever axes the bone itself carries. The first version rolled about the bone's local X, never checked on screen: on a
	// rig whose wheel bones carry the component's axes that is the forward axis, a wheel turning like a propeller (producer, 2026-10-26:
	// the tyres look wrong). Checked by Hts.Traffic.WheelAxes.
	RollRadians += (SpeedMs * 100.0f / WheelRadiusCm) * DeltaSeconds;
	const FQuat Roll(FVector::RightVector, RollRadians);
	const FQuat Steer(FVector::UpVector, SteerRadians);
	Mesh->SetBoneTransformByName(FrontLeftBone, PosedWheel(RefFrontLeft, Steer * Roll), EBoneSpaces::ComponentSpace);
	Mesh->SetBoneTransformByName(FrontRightBone, PosedWheel(RefFrontRight, Steer * Roll), EBoneSpaces::ComponentSpace);
	Mesh->SetBoneTransformByName(RearLeftBone, PosedWheel(RefRearLeft, Roll), EBoneSpaces::ComponentSpace);
	Mesh->SetBoneTransformByName(RearRightBone, PosedWheel(RefRearRight, Roll), EBoneSpaces::ComponentSpace);
}

FTransform AHtsTrafficVehicleActor::PosedWheel(const FTransform& RefComponentSpace, const FQuat& ComponentRotation)
{
	FTransform Out = RefComponentSpace; // the pivot stays where the rig put it: the wheel turns in place
	Out.SetRotation(ComponentRotation * RefComponentSpace.GetRotation());
	return Out;
}
