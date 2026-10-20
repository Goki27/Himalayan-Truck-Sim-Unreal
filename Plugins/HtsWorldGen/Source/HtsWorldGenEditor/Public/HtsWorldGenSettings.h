#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "HtsNetworkOps.h"
#include "HtsWorldGenSettings.generated.h"

/**
 * Project Settings > Plugins > Hts World Generator: the options an artist moves without touching code. They are read by every generator run (Hts.WorldGen.BuildRoads, the headless Generate task);
 * the command line of the headless task overrides them (-WidthScale=1.2 -WidthExtra=0.3 -TruckWidth=2.8 -PassGap=0.3). Regenerate the roads after changing a value.
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Hts World Generator"))
class HTSWORLDGENEDITOR_API UHtsWorldGenSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UHtsWorldGenSettings();

	/** The map the generator works on: a name from Data/Regions/regions.json ("kumaon" is the first map, "uttarakhand" the whole state). It sets the geographic centre and the folder Data/Generated/<region> the inputs are looked for in. */
	UPROPERTY(Config, EditAnywhere, Category = "Inputs")
	FString Region = TEXT("kumaon");

	/** The road network of the map (the JSON the road pipeline writes). Empty: Data/Generated/<region>/kumaon_roads.json. */
	UPROPERTY(Config, EditAnywhere, Category = "Inputs", meta = (FilePathFilter = "json"))
	FFilePath NetworkFile;

	/** The natural ground (raw 16 bit heightmap). Empty: Data/Generated/<region>/kumaon_base.r16. */
	UPROPERTY(Config, EditAnywhere, Category = "Inputs", meta = (FilePathFilter = "r16"))
	FFilePath BaseHeightmap;

	/** The folder with the lakes and rivers (kumaon_lakes.json, kumaon_rivers.json ...). Empty: Data/Generated/<region>. */
	UPROPERTY(Config, EditAnywhere, Category = "Inputs")
	FDirectoryPath InputsDirectory;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** The road width slider: 1.0 = the table below (two trucks can pass on every road). 1.2 makes every minimum 20 % wider, 0.9 makes it narrower. Roads that are wider in the data keep their width. */
	UPROPERTY(Config, EditAnywhere, Category = "Road width", meta = (ClampMin = "0.6", ClampMax = "2.0", UIMin = "0.8", UIMax = "1.6"))
	float RoadWidthScale = 1.0f;

	/** Metres added to the carriageway of every road, on top of the table and the slider. */
	UPROPERTY(Config, EditAnywhere, Category = "Road width", meta = (ClampMin = "-1.0", ClampMax = "4.0", UIMin = "-0.5", UIMax = "2.0", Units = "m"))
	float ExtraCarriagewayM = 0.0f;

	/** The widest truck that drives on the roads. The plugin reports every road where two of them cannot pass each other (acceptance test N18) and every bend that squeezes a road below that (N19). */
	UPROPERTY(Config, EditAnywhere, Category = "Road width", meta = (ClampMin = "2.0", ClampMax = "4.0", Units = "m"))
	float TruckWidthM = 2.65f;

	/** Room that is left when two trucks pass each other (between them and to the edges, in all). 0.1 m is a very close pass, 0.5 m a comfortable one. */
	UPROPERTY(Config, EditAnywhere, Category = "Road width", meta = (ClampMin = "0.0", ClampMax = "2.0", Units = "m"))
	float PassGapM = 0.1f;

	/** Carriageway of a national highway (class 0); the paved shoulders come on top. */
	UPROPERTY(Config, EditAnywhere, Category = "Road width|Minimum carriageway", meta = (DisplayName = "National highway (NH)", ClampMin = "2.5", ClampMax = "14.0", Units = "m"))
	float MinNhM = 7.2f;

	/** Carriageway of a state highway (class 1). */
	UPROPERTY(Config, EditAnywhere, Category = "Road width|Minimum carriageway", meta = (DisplayName = "State highway (SH)", ClampMin = "2.5", ClampMax = "14.0", Units = "m"))
	float MinShM = 6.6f;

	/** Carriageway of a major district road (class 2). */
	UPROPERTY(Config, EditAnywhere, Category = "Road width|Minimum carriageway", meta = (DisplayName = "Major district road (MDR)", ClampMin = "2.5", ClampMax = "14.0", Units = "m"))
	float MinMdrM = 6.0f;

	/** Carriageway of an other district road (class 3, the brown roads). */
	UPROPERTY(Config, EditAnywhere, Category = "Road width|Minimum carriageway", meta = (DisplayName = "Other district road (ODR)", ClampMin = "2.5", ClampMax = "14.0", Units = "m"))
	float MinOdrM = 5.6f;

	/** Carriageway of a village road (class 4, the gravel roads). */
	UPROPERTY(Config, EditAnywhere, Category = "Road width|Minimum carriageway", meta = (DisplayName = "Village road (VIL)", ClampMin = "2.5", ClampMax = "14.0", Units = "m"))
	float MinVilM = 5.4f;

	/** Carriageway of a track (class 5): one lane, the trucks use it one at a time. */
	UPROPERTY(Config, EditAnywhere, Category = "Road width|Minimum carriageway", meta = (DisplayName = "Track (TRK)", ClampMin = "2.5", ClampMax = "14.0", Units = "m"))
	float MinTrkM = 4.4f;

	/** Copies the settings into the width options of the mesher. */
	void ApplyTo(FHtsWidthOptions& Out) const;

	/** The folder the inputs of the region are looked for in. */
	FString GeneratedFolder() const;

	/** The geographic centre of the region (from Data/Regions/regions.json); false when the region is not listed. */
	bool RegionCentre(double& OutLat, double& OutLon) const;
};
