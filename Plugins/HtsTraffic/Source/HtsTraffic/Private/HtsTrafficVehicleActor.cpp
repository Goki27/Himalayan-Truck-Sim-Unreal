#include "HtsTrafficVehicleActor.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HtsTrafficGround.h"
#include "HtsTrafficShellComponent.h"
#include "HtsWheelFit.h"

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

	// steering angle is not in VehiclePose: read from how fast the heading turns through a one-track model (Hts::SteerFromTurn, the signed
	// speed: right in reverse too), with the wheelbase measured from the rig's wheel bones
	if (bHasLastHeading && DeltaSeconds > KINDA_SMALL_NUMBER)
	{
		const double YawRate = FMath::FindDeltaAngleRadians(LastHeadingRadians, HeadingRadians) / DeltaSeconds;
		SteerRadians = static_cast<float>(Hts::SteerFromTurn(YawRate, SpeedMs, WheelbaseCm * 0.01, MaxSteerRadians));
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

	// 2 m up, 4 m down (the producer's spec), then once 8 m up and 12 m down when that finds nothing (HtsTrafficGround)
	float HitZ = 0.0f;
	// a hit far off the core's own road height is a wall's or parapet's top, not the road (Hts::FitWheels' MaxStep): a miss
	const bool bHit = HtsTrafficGround::Trace(World, CoreLocationCm, this, HitZ) && FMath::Abs(HitZ - CoreLocationCm.Z) <= 45.0f;

	// the trace hits the road surface almost every tick, so tracking it directly (no lag) is what keeps a vehicle's wheels
	// on the ground while it drives a grade — a hill road's own Z changes continuously, and a smoothed value always trails a
	// moving target (found 2026-10-24: 7.7 cm worst gap, consistent with lag on a loaded hill section, not a one-time
	// settle-in delay). Smoothing is now only the fallback for a genuine miss, so a single bad trace still does not pop the car.
	if (bHit)
	{
		SmoothedZ = HitZ;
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
		// measured from the rig, not one guess for every pack mesh: the wheel bones sit at the hubs, the mesh's ground is z 0
		const float Measured = static_cast<float>((RefFrontLeft.GetLocation().Z + RefRearLeft.GetLocation().Z) * 0.5);
		if (Measured > 5.0f) WheelRadiusCm = Measured;
		const float Base = static_cast<float>(RefFrontLeft.GetLocation().X - RefRearLeft.GetLocation().X);
		if (FMath::Abs(Base) > 50.0f) WheelbaseCm = FMath::Abs(Base);
		bHasRefPose = true;
	}

	// rolls about the vehicle's own lateral axis (component Y) and steers about its up axis (component Z), through each bone's own
	// pivot, whatever axes the bone itself carries. The first version rolled about the bone's local X, never checked on screen: on a
	// rig whose wheel bones carry the component's axes that is the forward axis, a wheel turning like a propeller (producer, 2026-10-26:
	// the tyres look wrong). Checked by Hts.Traffic.WheelAxes.
	RollRadians = static_cast<float>(Hts::RollStep(RollRadians, SpeedMs, WheelRadiusCm * 0.01, DeltaSeconds)); // wrapped: no drift on a long drive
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
