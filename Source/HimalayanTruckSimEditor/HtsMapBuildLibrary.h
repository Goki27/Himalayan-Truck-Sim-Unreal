// HtsMapBuildLibrary: editor commands the map pipeline (Tools/kumaon/*.py) calls from editor Python:
// unreal.HtsMapBuildLibrary.new_partitioned_map(...), create_landscape_from_raw(...).
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HtsMapBuildLibrary.generated.h"

class UMaterialInterface;

UCLASS()
class UHtsMapBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Opens a new empty World Partition map and saves it at AssetPath (e.g. /Game/Maps/Kumaon). */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static bool NewPartitionedMap(const FString& AssetPath);

	/** Creates a landscape in the open map from a raw little-endian uint16 heightmap (Size x Size, row 0 = -Y edge).
	 *  CornerLocation is vertex (0, 0) in cm; Scale is cm per quad (X, Y) and the height scale (Z, 100 = +-256 m).
	 *  Returns the landscape's path name, or an error text starting with "ERROR". */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static FString CreateLandscapeFromRaw(const FString& RawFile, int32 Size, int32 QuadsPerSection, int32 SectionsPerComponent,
		FVector Scale, FVector CornerLocation, int32 GridSizeComponents, UMaterialInterface* Material);

	/** Spawns one AHtsRoad per road in the pipeline's kumaon_roads.json (game metres; x east, y south, z surface).
	 *  Existing AHtsRoad actors are removed first. Returns the number of roads, or -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 BuildRoadsFromJson(const FString& JsonFile, UMaterialInterface* RoadMaterial, UMaterialInterface* ShoulderMaterial);
};
