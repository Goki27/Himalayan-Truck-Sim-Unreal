// HtsRoadImport: editor commands that bring the baked road cells (Tools/roads/gen_roads.py -> Data/Generated/roads_cells)
// into the project: one static mesh per 256 m cell (no Nanite, no distance field, complex collision used as simple so a
// wheel ray sees exactly what is drawn), and one cell actor per mesh in a World Partition map.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HtsRoadImport.generated.h"

UCLASS()
class UHtsRoadImportLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Reads CellFolder/manifest.json + the .hrc cell files and creates (or updates) one static mesh asset per cell under
	 *  AssetFolder (SM_RoadCell_<cx>_<cy>). SlotMaterials maps the material slot names the generator uses (NH, SH, MDR,
	 *  JUNCTION, SKIRT ...) to material asset paths. bFlipWinding reverses every triangle (use it if the roads are
	 *  invisible from above). OnlyCell "" = all cells, or "cx_cy" to import one. Returns the number of meshes, -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Roads")
	static int32 ImportRoadCells(const FString& CellFolder, const FString& AssetFolder, const TMap<FString, FString>& SlotMaterials,
		bool bFlipWinding, const FString& OnlyCell);

	/** Spawns one static mesh actor per cell at the cell origin, in the outliner folder ActorFolder (earlier actors in that
	 *  folder are removed first). Returns the number of actors, -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Roads")
	static int32 SpawnRoadCellActors(const FString& CellFolder, const FString& AssetFolder, const FString& ActorFolder, const FString& OnlyCell);
};
