// A roadside prop that breaks when a vehicle hits it, the way the mechanics of the hit say (World/Core/HtsDestruct.*, Data/Destruct/props.json, Docs/DESTRUCTION_PLAN.md).
// Loose props let the vehicle through and break by the energy of the hit; fixed props (barrier, tree, boulder) stay solid and the vehicle simply stops against them.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HtsBreakableProp.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UPrimitiveComponent;

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsBreakableProp : public AActor
{
	GENERATED_BODY()
public:
	AHtsBreakableProp();

	/** Id in Data/Destruct/props.json (crate_stack, tea_stall, ...). */
	UPROPERTY(EditAnywhere, Category = "Destruction") FName PropId;
	/** The intact model. */
	UPROPERTY(EditAnywhere, Category = "Destruction") TObjectPtr<UStaticMesh> IntactMesh;
	/** The pre-fractured pieces from Blender (Tools/blender/fracture), in the order p01..pNN, each with its pivot at its own centre, placed in the intact model's frame. */
	UPROPERTY(EditAnywhere, Category = "Destruction") TArray<TObjectPtr<UStaticMesh>> PieceMeshes;
	/** Where each piece sits relative to the actor (cm), from the fracture export; the same order as PieceMeshes. */
	UPROPERTY(EditAnywhere, Category = "Destruction") TArray<FVector> PieceOffsets;

	/** Test and tools entry: a vehicle of this mass (kg) closes on the prop at this speed (m/s) along Dir (unit, from the vehicle to the prop). Returns true if anything happened. */
	bool ApplyHit(double ImpactorMassKg, double ClosingSpeedMs, const FVector& Dir, UPrimitiveComponent* Impactor);
	/** Never breaks or moves (a house, a barrier, a boulder); known once it has begun play. */
	bool IsFixed() const { return bFixedProp; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	void LoadAssetsById();

private:
	UFUNCTION() void OnOverlap(UPrimitiveComponent* Self, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Intact;
	bool bBroken = false;
	bool bFixedProp = false;
};
