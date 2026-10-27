// The boom arm of one toll lane (Docs/TOLL_SYSTEM.md): the arm mesh of the toll kit with its pivot at the hinge, lying across the lane when closed (solid for the truck) and turning up about the lane's travel axis when it opens.
// The plaza controller (Toll/Core) decides the angle; UHtsTollSubsystem spawns one of these per lane while the player is near and sets it every tick. No arm lives in the level data: the stage writes the hinge and the heading into the manifest.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Toll/Core/HtsTollPlaza.h"
#include "HtsTollBarrierActor.generated.h"

class USceneComponent;
class UBoxComponent;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class HIMALAYANTRUCKSIM_API AHtsTollBarrierActor : public AActor
{
	GENERATED_BODY()

public:
	AHtsTollBarrierActor();

	/** Puts the actor at the hinge with the closed heading and loads the arm mesh (the solid box is fitted to it). False (the actor is left as it is) when the mesh is not in the project. */
	bool Setup(const HtsToll::Barrier& Barrier);
	/** The hinge and the heading, and which way about the travel axis lifts the arm (found from the solid box); Setup does this after the mesh is loaded, the tests do it without a mesh. */
	void Place(const HtsToll::Barrier& Barrier);
	/** 0 = lying across the lane, 85 = up. The collision turns with the mesh. */
	void SetArmDeg(float Deg);
	float GetArmDeg() const { return ArmDeg; }
	/** The highest point of the arm mesh in world space, metres (the proof that "up" is up). */
	double ArmTopZM() const;
	UStaticMeshComponent* GetArm() const { return Arm; }
	/** What stops a physics body: the kit mesh has no simple collision shape, and a physics body (the truck) does not collide with the triangles of a mesh, only with simple shapes. */
	UBoxComponent* GetSolid() const { return Solid; }

private:
	UPROPERTY() TObjectPtr<USceneComponent> Hinge;                // at the hinge, with the closed heading of the arm
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Arm;             // turns about the hinge
	UPROPERTY() TObjectPtr<UBoxComponent> Solid;                  // follows the arm: the box of the arm that the truck hits
	float ArmDeg = 0.f;
	float LiftSign = 1.f;                  // which way about the travel axis lifts this mesh (it depends on how the FBX import mirrored it): found from the mesh itself in Setup
};
