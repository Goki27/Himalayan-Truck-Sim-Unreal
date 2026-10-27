#pragma once

// Holds one instanced static mesh component per vehicle category for mid/far traffic (outside HtsTrafficSubsystem's
// TierAActorRadius): cheap to draw in numbers, no wheel animation (shortcut — see TRAFFIC_TIERS.md D43: a tier must not
// change what's visible, so this is only safe because a body that far away does not read a still wheel as wrong; revisit
// if a mid-tier vehicle is ever close enough for a player to notice).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HtsVehicle.h"
#include "HtsTrafficMidFarActor.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

UCLASS(Transient) // never saved, whatever spawns it: no level and no World Partition actor file (2026-10-27: four were in the Kumaon level)
class HTSTRAFFIC_API AHtsTrafficMidFarActor : public AActor
{
	GENERATED_BODY()

public:
	AHtsTrafficMidFarActor();

	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic") TObjectPtr<UInstancedStaticMeshComponent> SedanISM;
	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic") TObjectPtr<UInstancedStaticMeshComponent> SuvISM;
	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic") TObjectPtr<UInstancedStaticMeshComponent> BoxTruckISM;
	UPROPERTY(VisibleAnywhere, Category = "Hts Traffic") TObjectPtr<UInstancedStaticMeshComponent> CampervanISM;

	/** Same category->mesh fallback as AHtsTrafficVehicleActor's tier-A pick (VV2 has no two-wheeler/bus/tractor mesh). */
	UInstancedStaticMeshComponent* ComponentForCategory(Hts::VehicleCategory Category) const;

	/** For the catalogue (Indian) vehicles, which need one component per distinct body mesh, not per category (a Hatchback
	 *  might be any of 3 different Alto bodies) — body only, same as the four above, created on first use and cached by Key
	 *  (the catalogue id). Mesh may be null only if Key is already known (returns the existing component); null with an
	 *  unknown Key returns null, logged nowhere here since the caller (UHtsTrafficSubsystem) already reports a load failure. */
	UInstancedStaticMeshComponent* GetOrCreateComponent(const FString& Key, UStaticMesh* Mesh);

	/** Clears every instance from every component, the four fixed ones and any dynamic (catalogue) ones created so far. */
	void ClearAllInstances();

private:
	UPROPERTY()
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> DynamicComponents;
};
