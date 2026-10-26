#pragma once

// The solid body of a tier-A traffic vehicle against the player (Docs/TRAFFIC_SYSTEM.md 7.5, the fallback the doc names: kinematic until
// a hard hit, then a physics body). A box fitted to the body mesh; a ghost (no collision) far from the player, a kinematic blocker near
// it (switched by the subsystem with Hts::UpdateSolid: about 30 m or 3 s before contact, so it never appears inside the truck), and on a
// hard hit with the player (Hts::IsHardHit) the whole actor is handed to physics as a wreck. Playtest 2026-10-26: a van drove inside
// the truck because every traffic body had NoCollision.

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "HtsContact.h"
#include "HtsTrafficShellComponent.generated.h"

UCLASS(ClassGroup = "Hts Traffic")
class HTSTRAFFIC_API UHtsTrafficShellComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UHtsTrafficShellComponent();

	/** Sizes and places the box on the vehicle's own local bounds (owner space, cm). An invalid or empty box keeps a car-sized default. */
	void FitTo(const FBox& LocalBox);
	/** Ghost (false) or kinematic blocker (true). No effect on a wreck. */
	void SetSolid(bool bSolid);
	bool IsSolid() const { return bSolidNow; }

	/** This frame's kinematic velocity, cm/s, from the pose the core gave (the hit test needs it: a kinematic body has none of its own). */
	void SetKinematicVelocity(const FVector& VelocityCmS) { KinematicVelocityCmS = VelocityCmS; }
	FVector GetKinematicVelocity() const { return KinematicVelocityCmS; }

	/** Set by a hard hit with the player; the subsystem then takes the vehicle out of the simulation and calls BecomeWreck. */
	bool WantsWreck() const { return bWantsWreck; }
	bool IsWreck() const { return bWreck; }
	/** Makes this box the actor's simulated root (the old root and everything on it rides along), with the vehicle's mass and its velocity. */
	void BecomeWreck(float MassKg);

	/** The radius of the box's bounding sphere (cm) and its centre in the world: what the subsystem measures the gap to the player with. */
	float BoundingRadiusCm() const { return GetScaledBoxExtent().Size(); }

	/** The decision on one touch, separated from the engine's hit event so an automation test can drive it: Normal any length, velocities cm/s. */
	void NoteHit(const FVector& Normal, const FVector& OtherVelocityCmS, bool bOtherIsPlayer);
	/** The swept prediction (Hts::PredictHardContact) saw a crash coming: hand over to physics before the touch. */
	void RequestWreck() { if (!bWreck) bWantsWreck = true; }

	/** Touches with the player counted since the car was made (whatever they were): a Play log shows whether hit events arrive at all. */
	int32 PlayerHits() const { return PlayerHitCount; }

	Hts::ContactRule Rule;

private:
	UFUNCTION()
	void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	FVector KinematicVelocityCmS = FVector::ZeroVector;
	bool bSolidNow = false;
	bool bWantsWreck = false;
	bool bWreck = false;
	int32 PlayerHitCount = 0;
	double LastHitLogTime = -1.0e9;
};
