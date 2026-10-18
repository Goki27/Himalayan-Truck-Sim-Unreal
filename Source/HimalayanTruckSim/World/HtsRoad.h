// HtsRoad: one road between two junctions of the Kumaon network. Holds the centre line (points sampled every few
// metres, z = road surface) and builds the carriageway + shoulders as a mesh with collision. Created by the map
// pipeline (Tools/kumaon -> UHtsMapBuildLibrary::BuildRoadsFromJson); an artist can edit Points and widths and the
// mesh rebuilds. Later passes add markings, parapets, drains and bridges.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HtsRoad.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsRoad : public AActor
{
	GENERATED_BODY()

public:
	AHtsRoad();

	UPROPERTY(EditAnywhere, Category = "Road", meta = (ToolTip = "Centre line in actor space (cm), z = road surface."))
	TArray<FVector> Points;

	UPROPERTY(EditAnywhere, Category = "Road", meta = (Units = "m", ToolTip = "Carriageway width (all lanes)."))
	float WidthM = 5.5f;

	UPROPERTY(EditAnywhere, Category = "Road", meta = (Units = "m"))
	float ShoulderM = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Road", meta = (ToolTip = "0 national highway, 1 state highway / major district road, 2 other district road."))
	int32 RoadClass = 1;

	UPROPERTY(EditAnywhere, Category = "Road")
	FString Ref;

	UPROPERTY(EditAnywhere, Category = "Road")
	FString RoadName;

	UPROPERTY(EditAnywhere, Category = "Road", meta = (ToolTip = "Real length of this road (m), for distances shown and paid."))
	float RealLengthM = 0.f;

	UPROPERTY(EditAnywhere, Category = "Road", meta = (ToolTip = "A junction: a flat paved disc at the actor origin instead of a road along Points."))
	bool bJunctionPad = false;

	UPROPERTY(EditAnywhere, Category = "Road", meta = (Units = "m", EditCondition = "bJunctionPad"))
	float PadRadiusM = 6.f;

	UPROPERTY(EditAnywhere, Category = "Road")
	TObjectPtr<UMaterialInterface> RoadMaterial;

	UPROPERTY(EditAnywhere, Category = "Road")
	TObjectPtr<UMaterialInterface> ShoulderMaterial;

	/** Rebuilds the mesh from Points. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Road")
	void Rebuild();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

private:
	void BuildPad();

	UPROPERTY(VisibleAnywhere, Category = "Road")
	TObjectPtr<UProceduralMeshComponent> Mesh;
};
