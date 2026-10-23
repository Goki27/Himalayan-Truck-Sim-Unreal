#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "HtsBuildings.h"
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

	// ------------------------------------------------------------------------------------------------ structures

	/** Deep cuts become tunnels: where the natural ground lies this far over a trunk, state or district road for 40 m or more, the stretch is built as a tunnel (the hill stays over it) instead of a rock face tens of metres high. Off: only the bridges and tunnels of the data. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures")
	bool bPlanTerrainTunnels = true;

	/** A cut deeper than this at the centre of the road wants a tunnel. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures", meta = (EditCondition = "bPlanTerrainTunnels", ClampMin = "8.0", ClampMax = "60.0", Units = "m"))
	float TunnelEnterCutM = 12.0f;

	/** The tunnel reaches out to where the cut is only this deep: the portals stand in cuttings of this depth (the headwall is about 9 m high, so not less than 9). */
	UPROPERTY(Config, EditAnywhere, Category = "Structures", meta = (EditCondition = "bPlanTerrainTunnels", ClampMin = "9.0", ClampMax = "30.0", Units = "m"))
	float TunnelExitCutM = 10.0f;

	/** A deep cut shorter than this stays a cutting. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures", meta = (EditCondition = "bPlanTerrainTunnels", ClampMin = "20.0", ClampMax = "400.0", Units = "m"))
	float TunnelMinLengthM = 24.0f;

	/** A bridge or tunnel that ends in the open is joined to the road beyond it (a road of its own that starts at the end of the structure). Off: such ends stay and are reported (N07). */
	UPROPERTY(Config, EditAnywhere, Category = "Structures")
	bool bLinkDeckEnds = true;

	/** How far the end of a bridge or tunnel looks for the road beyond it. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures", meta = (EditCondition = "bLinkDeckEnds", ClampMin = "10.0", ClampMax = "300.0", Units = "m"))
	float DeckLinkReachM = 70.0f;

	/** Under every bridge deck the ground is cut open to this clearance (metres under the deck surface at the middle of the deck; the river bed stays where it is deeper). Without the opening the first and last 6 m of a bridge fill the valley under any deck shorter than about 40 m and the deck lies on a dam. 0: off. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (ClampMin = "0.0", ClampMax = "8.0", Units = "m"))
	float BridgeClearanceM = 3.5f;

	/** Bridges of OpenStreetMap (osm_bridges.json, made by Tools/roads/osm_bridges.py): every bridge of the data that is long enough becomes a deck on the nearest road of its class. Off: only the bridges the road pipeline kept (about 7 % of the bridges of OpenStreetMap). */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges")
	bool bOsmBridges = true;

	/** An OpenStreetMap bridge shorter than this (real metres) is a drain or a culvert, not a deck. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (EditCondition = "bOsmBridges", ClampMin = "5.0", ClampMax = "500.0", Units = "m"))
	float OsmBridgeMinRealM = 20.0f;

	/** The road lies at most this far (game metres) from the middle of the bridge in the data: the 1:19 squeeze moves roads by tens of metres. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (EditCondition = "bOsmBridges", ClampMin = "5.0", ClampMax = "100.0", Units = "m"))
	float OsmBridgeSnapM = 40.0f;

	/** Shortest deck of a national highway (game metres): a real 20 m bridge is 1 m long at 1:19, a deck has to be long enough to be seen. */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (EditCondition = "bOsmBridges", ClampMin = "6.0", ClampMax = "80.0", Units = "m"))
	float OsmDeckMinNhM = 28.0f;

	/** Shortest deck of a state highway (game metres). */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (EditCondition = "bOsmBridges", ClampMin = "6.0", ClampMax = "80.0", Units = "m"))
	float OsmDeckMinShM = 24.0f;

	/** Shortest deck of a major or other district road (game metres). */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (EditCondition = "bOsmBridges", ClampMin = "6.0", ClampMax = "80.0", Units = "m"))
	float OsmDeckMinDistrictM = 20.0f;

	/** Shortest deck of a village road or a track (game metres). */
	UPROPERTY(Config, EditAnywhere, Category = "Structures|Bridges", meta = (EditCondition = "bOsmBridges", ClampMin = "6.0", ClampMax = "80.0", Units = "m"))
	float OsmDeckMinVillageM = 16.0f;

	// ------------------------------------------------------------------------------------------------ buildings

	/** The places of the region with their size hints (building_places.json). Empty: Data/Regions/<region>/building_places.json. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Inputs", meta = (FilePathFilter = "json"))
	FFilePath BuildingPlaces;

	/** The buildings: footprints, colours, weights (building_kits.json). Empty: Data/Regions/<region>/building_kits.json, and without that file the six buildings of the Indian pack. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Inputs", meta = (FilePathFilter = "json"))
	FFilePath BuildingKits;

	/** Marketplaces of OpenStreetMap (building_pois.json): shops stand in rows there. Empty: Data/Regions/<region>/building_pois.json, optional. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Inputs", meta = (FilePathFilter = "json"))
	FFilePath BuildingPois;

	/** The prepared network of the road run the buildings keep clear of. Empty: Data/Generated/<region>/kumaon_roads_prepared.json. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Inputs", meta = (FilePathFilter = "json"))
	FFilePath BuildingNetwork;

	/** The carved ground of the road run the buildings stand on (16 bit raw). Empty: Saved/HtsWorldGen/kumaon_carved_cpp.r16, what Generate roads writes. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Inputs", meta = (FilePathFilter = "r16"))
	FFilePath BuildingGround;

	/** The instance file the level import reads. Empty: Data/Regions/<region>/villages_instances.json. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Output", meta = (FilePathFilter = "json"))
	FFilePath BuildingsOutput;

	/** Number of buildings of every place: 1.0 is the full map, a quality level may ask for less. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings", meta = (ClampMin = "0.05", ClampMax = "2.0", UIMin = "0.25", UIMax = "1.5"))
	float BuildingDensity = 1.0f;

	/** The same seed gives the same buildings; another seed gives another village. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings")
	int32 BuildingSeed = 7;

	/** Clearance between a building and the edge of a road (carriageway and shoulder). */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Clearances", meta = (ClampMin = "0.5", ClampMax = "8.0", Units = "m"))
	float BuildingRoadGapM = 1.4f;

	/** Clearance between two buildings. */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Clearances", meta = (ClampMin = "0.2", ClampMax = "6.0", Units = "m"))
	float BuildingGapM = 1.2f;

	/** The road carve may have changed the ground under a building by at most this much (no buildings on cut and fill faces). */
	UPROPERTY(Config, EditAnywhere, Category = "Buildings|Clearances", meta = (ClampMin = "0.05", ClampMax = "3.0", Units = "m"))
	float BuildingMaxCarveM = 0.4f;

	/** Where "Create project zip" (panel) writes the archive. Empty: the folder "zips" next to the project folder. */
	UPROPERTY(Config, EditAnywhere, Category = "Project zip")
	FDirectoryPath ZipFolder;

	/** Also zip the built code (the Binaries folders of the project and the plugins). Off: the team builds it again from the sources, which are always in. */
	UPROPERTY(Config, EditAnywhere, Category = "Project zip")
	bool bZipIncludeBinaries = false;

	/** Also zip the .git folder (history and the LFS store: many GB). */
	UPROPERTY(Config, EditAnywhere, Category = "Project zip")
	bool bZipIncludeGit = false;

	/** Also zip the Saved folder (logs, autosaves, crash dumps). */
	UPROPERTY(Config, EditAnywhere, Category = "Project zip")
	bool bZipIncludeSaved = false;

	/** No compression: much faster, and the asset files are compressed already (the zip is a little bigger). */
	UPROPERTY(Config, EditAnywhere, Category = "Project zip")
	bool bZipStoreOnly = false;

	/** The folder of the region in Data/Regions. */
	FString RegionsFolder() const;

	/** Copies the building settings into the options of the placer. */
	void ApplyTo(FHtsBuildingOptions& Out) const;

	/** Copies the settings into the width options of the mesher. */
	void ApplyTo(FHtsWidthOptions& Out) const;

	/** The tunnel planner and the links of bridge / tunnel ends (Structures). */
	void ApplyTo(FHtsTunnelPlanOptions& Out) const;
	void ApplyTo(FHtsLinkOptions& Out) const;
	/** The decks of OpenStreetMap bridges and the opening under every deck. */
	void ApplyTo(FHtsOsmBridgeOptions& Out) const;
	void ApplyTo(FHtsCarveOptions& Out) const;

	/** The folder the inputs of the region are looked for in. */
	FString GeneratedFolder() const;

	/** The geographic centre of the region (from Data/Regions/regions.json); false when the region is not listed. */
	bool RegionCentre(double& OutLat, double& OutLon) const;
};
