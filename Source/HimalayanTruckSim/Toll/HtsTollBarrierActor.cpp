#include "Toll/HtsTollBarrierActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"

namespace
{
	const TCHAR* ArmMeshPath = TEXT("/Game/HimalayanTruckSim/Roads/Toll/SM_HTS_Toll_Boom_Arm_L4p4.SM_HTS_Toll_Boom_Arm_L4p4");
}

AHtsTollBarrierActor::AHtsTollBarrierActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	SetRootComponent(Hinge);
	Arm = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Hinge);
	Arm->SetMobility(EComponentMobility::Movable);
	Arm->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);       // a closed arm stops the truck; the traffic's bodies do not collide with anything (their shells are off), so no AI vehicle can get stuck at it
	Arm->SetGenerateOverlapEvents(false);
	Arm->bReceivesDecals = false;
	SetCanBeDamaged(false);
}

bool AHtsTollBarrierActor::Setup(const HtsToll::Barrier& B)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, ArmMeshPath);
	if (!Mesh) return false;
	Arm->SetStaticMesh(Mesh);
	SetActorLocationAndRotation(FVector(B.X * 100.0, B.Y * 100.0, B.Z * 100.0), FRotator(0.0, B.YawDeg, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	// which way lifts: turn the arm 85 degrees both ways and keep the direction that takes the mesh higher
	double Best = -1e30;
	for (const float Sign : { 1.f, -1.f })
	{
		Arm->SetRelativeRotation(FRotator(0.f, 0.f, Sign * 85.f), false, nullptr, ETeleportType::TeleportPhysics);
		Arm->UpdateBounds();
		const double Top = Arm->Bounds.Origin.Z + Arm->Bounds.BoxExtent.Z;
		if (Top > Best) { Best = Top; LiftSign = Sign; }
	}
	SetArmDeg(0.f);
	return true;
}

void AHtsTollBarrierActor::SetArmDeg(float Deg)
{
	if (!FMath::IsFinite(Deg)) return;
	ArmDeg = FMath::Clamp(Deg, 0.f, 90.f);
	Arm->SetRelativeRotation(FRotator(0.f, 0.f, LiftSign * ArmDeg), false, nullptr, ETeleportType::None);
}

double AHtsTollBarrierActor::ArmTopZM() const
{
	Arm->UpdateBounds();
	return (Arm->Bounds.Origin.Z + Arm->Bounds.BoxExtent.Z) * 0.01;
}
