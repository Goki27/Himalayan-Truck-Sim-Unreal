// The far terrain in the game: the coarse real-height mesh out to the horizon (Data/Map/<Map>/far_terrain.bin, baked by -Task=FarTerrain; World/Core/HtsFarTerrain.h builds it), laid round the
// corridor's own landscape. It stops the sky atmosphere's planet showing as a flat blue sea where the level has no ground. No collision, no shadows: a backdrop, never ground to drive on.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HtsFarTerrainSubsystem.generated.h"

class UProceduralMeshComponent;

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsFarTerrainSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	bool IsBuilt() const { return bBuilt; }

private:
	UPROPERTY(Transient) TObjectPtr<AActor> Host;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mesh;
	bool bBuilt = false;
};
