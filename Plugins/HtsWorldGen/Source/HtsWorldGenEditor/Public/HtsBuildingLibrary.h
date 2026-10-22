#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HtsBuildingLibrary.generated.h"

/**
 * Brings the result of the buildings stage into the open level: one actor per cell and quality tier, one hierarchical instanced mesh per kind of building, the wall colour of every instance in its
 * custom data (r, g, b, hue shift, brightness, age: the village material reads them). The actors are saved with the level (World Partition streams them by cell); the folder of the outliner is
 * Villages/Core, Villages/Fill and Villages/Detail so that the tiers can be put on data layers a lower quality level leaves out.
 */
UCLASS()
class HTSWORLDGENEDITOR_API UHtsBuildingLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Reads the instance file (villages_instances.json) and the kit file (building_kits.json: asset paths and draw distances; empty or missing: the six buildings of the Indian pack) and spawns the
	 *  instanced actors in the open level. The loaded actors of the folder are removed first. Returns the number of instances, -1 on an error. */
	UFUNCTION(BlueprintCallable, Category = "HtsWorldGen")
	static int32 ImportBuildings(const FString& InstanceFile, const FString& KitFile, const FString& Folder, float CellSizeM);
};

/** The same import with a progress dialog (the panel and the console command). */
struct HTSWORLDGENEDITOR_API FHtsBuildingImporter
{
	static int32 Import(const FString& InstanceFile, const FString& KitFile, const FString& Folder, double CellSizeM, FString& OutError);
};
