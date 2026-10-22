// UHtsVillageTierHISM: the instanced mesh of one kind of building in one quality tier of a cell (the buildings stage of the world generator sorts every building into a tier: 0 core, 1 fill, 2 detail).
// A lower quality level leaves the higher tiers out: the player's settings decide, no data layers are needed and World Partition streaming stays as it is.
//   hts.VillageQuality  -1 (default): follows sg.ViewDistanceQuality (0 low .. 3 epic); 0: core only; 1: core + fill; 2 and more: all three tiers.
// The tiers only act in a game world: the editor shows everything.
#pragma once

#include "CoreMinimal.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "HtsVillageTier.generated.h"

UCLASS(ClassGroup = (Hts), meta = (BlueprintSpawnableComponent))
class HIMALAYANTRUCKSIM_API UHtsVillageTierHISM : public UHierarchicalInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	/** 0 core (always shown), 1 fill, 2 detail. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Village", meta = (ClampMin = "0", ClampMax = "2"))
	int32 Tier = 1;

	virtual void OnRegister() override;
	virtual void OnUnregister() override;

	/** The quality level in force (0 low .. 3 epic): hts.VillageQuality, or the view distance quality of the scalability settings. */
	static int32 CurrentQuality();

	/** Shows or hides every live tier component for the quality level in force (the console variable sink calls it). */
	static void ApplyAll();

private:
	void Apply();
};
