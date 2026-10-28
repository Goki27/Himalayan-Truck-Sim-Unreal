#include "HtsTrafficShellComponent.h"

#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"

UHtsTrafficShellComponent::UHtsTrafficShellComponent()
{
	SetMobility(EComponentMobility::Movable);
	InitBoxExtent(FVector(200.0, 85.0, 75.0)); // a hatchback until FitTo (SetBoxExtent would build a body setup, which a constructor must not)
	SetRelativeLocation(FVector(0.0, 0.0, 75.0));
	SetHiddenInGame(true);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CanCharacterStepUpOn = ECB_No;
	SetCollisionObjectType(ECC_Vehicle);
	// only the player's truck and loose physics bodies are blocked: the traces (ground snap of every car, the truck's wheel rays, the
	// camera) use Visibility / Camera and pass through, two kinematic cars never resolve against each other anyway, and the ground is
	// WorldStatic, which only a wreck needs (BecomeWreck)
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetSimulatePhysics(false);
	SetNotifyRigidBodyCollision(true);
	OnComponentHit.AddDynamic(this, &UHtsTrafficShellComponent::HandleHit);
}

void UHtsTrafficShellComponent::FitTo(const FBox& LocalBox)
{
	if (!LocalBox.IsValid || LocalBox.GetExtent().GetMin() < 1.0 || LocalBox.ContainsNaN()) return; // keep the default rather than a zero or broken box
	SetBoxExtent(LocalBox.GetExtent(), false);
	SetRelativeLocation(LocalBox.GetCenter());
}

void UHtsTrafficShellComponent::SetSolid(bool bSolid)
{
	if (bWreck || bSolid == bSolidNow) return;
	bSolidNow = bSolid;
	SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void UHtsTrafficShellComponent::NoteHit(const FVector& Normal, const FVector& OtherVelocityCmS, bool bOtherIsPlayer)
{
	if (!bOtherIsPlayer || bWreck) return;
	++PlayerHitCount;
	if (bWantsWreck) return;
	const Hts::Vec3 N(Normal.X, Normal.Y, Normal.Z);
	const Hts::Vec3 Mine(KinematicVelocityCmS.X * 0.01, KinematicVelocityCmS.Y * 0.01, KinematicVelocityCmS.Z * 0.01);
	const Hts::Vec3 Theirs(OtherVelocityCmS.X * 0.01, OtherVelocityCmS.Y * 0.01, OtherVelocityCmS.Z * 0.01);
	const bool bHard = Hts::IsHardHit(N, Theirs, Mine, Rule);
	const double Now = FPlatformTime::Seconds();
	if (Now - LastHitLogTime > 1.0) // a contact reports every physics step: once a second is enough to see it in a Play log
	{
		LastHitLogTime = Now;
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: %s touched by the player (normal %s, player %.1f m/s, car %.1f m/s): %s"), GetOwner() ? *GetOwner()->GetName() : TEXT("?"),
			*Normal.GetSafeNormal().ToCompactString(), OtherVelocityCmS.Size() * 0.01, KinematicVelocityCmS.Size() * 0.01, bHard ? TEXT("a crash") : TEXT("a touch"));
	}
	if (!bHard) return;
	bWantsWreck = true;
	UE_LOG(LogTemp, Display, TEXT("Hts.Traffic: hard hit with the player on %s (player %.1f m/s, car %.1f m/s): handed over to physics"),
		GetOwner() ? *GetOwner()->GetName() : TEXT("?"), OtherVelocityCmS.Size() * 0.01, KinematicVelocityCmS.Size() * 0.01);
}

void UHtsTrafficShellComponent::HandleHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector, const FHitResult& Hit)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	const bool bPlayer = Pawn != nullptr && Pawn->IsPlayerControlled();
	const FVector OtherVelocity = OtherComp != nullptr ? OtherComp->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	NoteHit(Hit.ImpactNormal, OtherVelocity, bPlayer);
}

void UHtsTrafficShellComponent::BecomeWreck(float MassKg)
{
	if (bWreck) return;
	AActor* Owner = GetOwner();
	if (!Owner) return;
	bWreck = true;
	bSolidNow = true;
	USceneComponent* OldRoot = Owner->GetRootComponent();
	if (OldRoot != this)
	{
		// the body mesh and the wheels hang under the old root: this box becomes the root and the old root rides on it, so the whole
		// vehicle moves with the simulated box
		DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Owner->SetRootComponent(this);
		if (OldRoot) OldRoot->AttachToComponent(this, FAttachmentTransformRules::KeepWorldTransform);
	}
	SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SetMassOverrideInKg(NAME_None, FMath::Clamp(MassKg, 80.0f, 40000.0f), true);
	// a body that begins inside the truck's (the prediction hands it over a few frames before the touch) is eased out, never popped out at the
	// project's depenetration speed (28 Oct: a lorry launched over the cab came to rest upside down); a vehicle's mass sits low in its box
	// (the box holds the roof: the centre of mass 30 % of the half height down) and it does not spin on: no roll from a nudge on a grade
	if (FBodyInstance* Body = GetBodyInstance()) Body->SetMaxDepenetrationVelocity(50.0f);
	SetAngularDamping(0.5f);
	SetSimulatePhysics(true);
	SetCenterOfMass(FVector(0.0, 0.0, -0.3 * GetUnscaledBoxExtent().Z));
	SetPhysicsLinearVelocity(KinematicVelocityCmS);
}
