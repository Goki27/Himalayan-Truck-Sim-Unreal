#pragma once

#include "CoreMinimal.h"
#include "HtsAcceptance.h"
#include "HtsCarver.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsQuality.h"
#include "HtsRoadNetwork.h"

/**
 * The buildings stage of the world generator (producer, 2026-10-21: "make the homes and the market at the right place where they actually are in the map, we already have the road data so it will not let
 * them come into the road"). Houses, shops and market stalls are set down along the roads of the places of the map with the real footprints of their meshes:
 *   - nothing stands on a carriageway, its shoulder, a junction surface, a bridge or a tunnel mouth, in a river or a lake, on a landmark terrace or on the cut and fill faces the road carve made;
 *   - no two buildings overlap (oriented rectangles, separating axis test), the ground under a building is level enough for its kind;
 *   - the front faces the road it stands at, the size, the proportions, the wall colour and the neighbours vary so that a street never repeats itself;
 *   - the number of buildings follows the type and the size of the place (population, mapped buildings of OpenStreetMap, commercial points of interest); markets are rows of shops where the real
 *     marketplaces are.
 * The audit re-checks the result with its own code (FHtsBuildingAudit) and reports every offender with its position, like the road audit does.
 */

enum class EHtsBuildingKind : uint8
{
	House,
	Shop,
	Stall,
};

/** One kind of building the placer can set down. The footprint is the bounds of the mesh (measured in the editor), so what the placer keeps clear is what the player sees. */
struct HTSWORLDGENCORE_API FHtsBuildingKit
{
	FString Mesh;                        // static mesh name, also the key of the instance file
	FString Asset;                       // asset path the importer loads (/Game/...), empty: the importer's default folder + Mesh
	EHtsBuildingKind Kind = EHtsBuildingKind::House;
	double HalfX = 4.0;                  // footprint half extent along the front (m at scale 1); the pivot is the bottom centre of the footprint
	double HalfY = 4.0;                  // footprint half extent in depth; the front of the mesh looks along +Y at yaw 0
	double Height = 5.0;
	double FrontYawDeg = 0.0;            // added to the yaw when the mesh front is not +Y
	double WeightHill = 1.0;             // share among the kits of its kind in the hills / on the plains (real altitude below PlainAltitudeM)
	double WeightPlain = 1.0;
	double ScaleMin = 0.92, ScaleMax = 1.12;   // overall size
	double AspectJitter = 0.05;          // width and depth vary independently by up to this fraction
	double MaxRangeM = 1.4;              // kits without a terrace: highest allowed difference of ground height under the footprint
	bool bTerrace = true;               // the plugin flattens a shelf under the building (house + PadM all round), blending back into the slope; false: the building stands on ground that is level already (stalls at the road edge)
	double MaxCutM = 3.0;               // with a terrace: the deepest cut or fill the shelf may need (half the height difference under the footprint at most)
	double SetbackMinM = 0.2, SetbackMaxM = 3.0;   // gap between the front and the road edge beyond the safety gap of the road
	double MaxOffsetM = 20.0;            // how far beyond the setback the building may be pushed back to find room (stalls stand at the road edge: small)
	double CullM = 900.0;                // distance beyond which the importer hides the instances of this kit
	int32 WallMode = 0;                  // for the material: 0 pale walls take the colour, 1 the blue / green walls change hue, 2 untouched
	TArray<FLinearColor> Tints;          // wall colours (linear) the instances choose from; empty: white
	TArray<float> HueShifts;             // hue turns (-0.5 .. 0.5) for WallMode 1; empty: none
};

/** A place of the map (OpenStreetMap place=*): where the buildings of a village, a town or a city stand. */
struct HTSWORLDGENCORE_API FHtsBuildingPlace
{
	FString Id;
	FString Name;
	FString Type;                        // city, town, suburb, village, hamlet, isolated_dwelling, locality
	double X = 0.0, Y = 0.0, Z = 0.0;
	int32 Population = 0;
	int32 Importance = 4;                // 1 city ... 4 smallest
	int32 OsmBuildings = 0;              // buildings OpenStreetMap maps near the place (real metres): a hint how big it really is
	int32 Commercial = 0;                // shops, banks, hotels, restaurants, fuel stations ... near the place
};

/** A point of interest: marketplaces become rows of shops. */
struct HTSWORLDGENCORE_API FHtsBuildingPoi
{
	FString Kind;                        // marketplace, ...
	FString Name;
	double X = 0.0, Y = 0.0;
};

/** How a type of place is built up. */
struct HTSWORLDGENCORE_API FHtsSettlementSpec
{
	double RadiusM = 100.0;              // the buildings stand within this distance of the centre (game metres)
	int32 MinBuildings = 2;
	int32 MaxBuildings = 40;
	double ShopShare = 0.2;              // share of shops among the buildings on main roads
	double MarketRadiusM = 0.0;          // round the centre: shops stand in rows (a bazaar street)
	int32 OsmFull = 60;                  // mapped buildings that make the place as big as MaxBuildings
	int32 MaxClass = 5;                  // the least important road class that carries buildings
};

struct HTSWORLDGENCORE_API FHtsBuildingOptions
{
	int32 Seed = 7;
	double Density = 1.0;                // multiplies the number of buildings of every place (a quality level may lower it)
	int32 MaxPerPlace = 520;
	double RoadGapM = 3.5;               // clearance between a building with a terrace and the edge (carriageway + shoulder) of any road: the shelf (PadM) must stay clear of the road with 0.6 m to spare
	double LightRoadGapM = 1.4;          // the same for a kit without a terrace (a stall at the road edge)
	double StructureGapM = 6.0;          // ... of a bridge or a tunnel
	double PadGapM = 3.5;                // ... of a junction surface (the shelf of a house must stay clear of it with 0.6 m to spare)
	double BuildingGapM = 1.2;           // between two buildings
	double RowGapM = 0.4;                // between two shops of a market row
	double WaterGapM = 3.5;
	double LandmarkGapM = 6.0;
	double MaxCarveM = 0.4;              // the carve may not have changed the ground under a building (and 1 m round it) by more than this: no cut or fill faces
	double OffsetStepM = 1.5;            // the building is pushed back from the road in steps of this
	double StationStepM = 5.0;           // candidate stations along the roads of a place (limited by the segment length of the data)
	double PlainAltitudeM = 600.0;       // real altitude below which the plains houses belong (game z * 10)
	double SinkM = 0.05;                 // the floor lies this far below the shelf (no terrace: below the lowest ground of the footprint)
	bool bTerraces = true;               // flatten a shelf under every building (off: buildings stand on level ground only)
	// the hill towns (real altitude over PlainAltitudeM): stepped terraces. Houses climb the slope row on row behind the houses along the road, each row on a shelf of its own held by a stone wall.
	double HillCutFactor = 1.8;          // a house in the hills may need a cut or fill this many times deeper than the plains (MaxCutM of its kit x this)
	double HillBoost = 1.3;              // hill places ask for this many more buildings than the plains (the size hints of OpenStreetMap undercount the dense old towns)
	double HillSlope = 0.22;             // a place whose ground falls at least this much (mean over its area: about 12 degrees) counts as hilly whatever its altitude (Srinagar lies at 550 m on a river terrace and a hill)
	bool bRows = true;                   // set houses behind and beside the houses along the road (hill places only)
	int32 MaxRows = 3;                   // rows behind the road row
	double RowStepM = 2.2;               // gap between a row and the next (a flight of steps) on top of BuildingGapM
	double MaxRearM = 38.0;              // the farthest a row house may stand from the nearest road (footpaths and stairs reach that far)
	bool bWalls = true;                  // stone retaining walls along the shelves that need a cut or fill of WallMinM or more
	double WallMinM = 1.2;
	double WallMaxM = 3.4;               // the wall is at most this high (a deeper cut keeps its bank above the wall)
	double PadM = 2.9;                   // the shelf is flat this far beyond the footprint: the ground is a grid of 2 m, a footprint corner reads vertices up to 2 x 1.41 m away (diagonal of one quad)
	double BlendMinM = 0.6;              // the shelf blends back into the slope over at least this ...
	double BlendMaxM = 3.0;              // ... and at most this (a deeper cut needs a longer bank)
	double CoupleZTolM = 0.10;           // two buildings whose shelves meet must have the same floor height within this
	double YawJitterDeg = 3.0;
	double EdgeM = 10.0;                 // keep this far from the edge of the landscape
	TMap<FString, FHtsSettlementSpec> Settlement;

	FHtsBuildingOptions();
	/** -BuildSeed= -BuildDensity= -BuildRoadGap= -BuildMaxCarve= -BuildBuildingGap= -BuildNoTerraces */
	void ParseParams(const FString& Params);
};

struct HTSWORLDGENCORE_API FHtsBuildingInputs
{
	FHtsGeoRef Geo;                                // the landscape of the ground (size and corner)
	const FHtsRoadNetwork* Net = nullptr;          // the prepared network of the road run
	const FHtsCarveInputs* Water = nullptr;        // lakes, rivers, landmarks (optional)
	const FHtsHeightField* Ground = nullptr;       // the carved ground
	const FHtsHeightField* Natural = nullptr;      // the natural ground (optional: without it the cut and fill rule is off)
	TArray<FHtsBuildingKit> Kits;
	TArray<FHtsBuildingPlace> Places;
	TArray<FHtsBuildingPoi> Pois;

	/** The six buildings of the producer's Indian pack with their measured footprints. */
	static TArray<FHtsBuildingKit> DefaultKits();

	bool LoadKits(const FString& File, FString& OutError);
	bool LoadPlaces(const FString& File, FString& OutError);
	bool LoadPois(const FString& File, FString& OutError);
};

struct HTSWORLDGENCORE_API FHtsBuildingInstance
{
	int32 Kit = 0;
	int32 Place = -1;
	int32 Road = -1;                     // uid of the road it fronts
	int32 Tier = 1;                      // 0 core (always built), 1 fill, 2 detail: what a lower quality level drops first
	double X = 0.0, Y = 0.0, Z = 0.0;    // pivot: the middle of the footprint, on the floor
	double YawDeg = 0.0;
	double Sx = 1.0, Sy = 1.0, Sz = 1.0;
	bool bTerrace = false;               // a shelf is flattened under it
	double ShelfZ = 0.0;                 // the height of the shelf (the floor lies SinkM below it)
	float BlendM = 0.0f;                 // how far the shelf blends back into the slope beyond its flat part
	FLinearColor Tint = FLinearColor::White;
	float HueShift = 0.f;
	float Bright = 1.f;
	float Age = 0.f;                     // 0 new .. 1 weathered (the material darkens and dirties the walls)
};

struct HTSWORLDGENCORE_API FHtsBuildingStats
{
	int32 Places = 0;                    // places of a type that gets buildings
	int32 PlacesWithRoad = 0;
	int32 PlacesWithBuildings = 0;
	int32 PlacesShort = 0;               // got fewer than half of the buildings they asked for
	int32 Wanted = 0;
	int32 Placed = 0;
	int32 Candidates = 0;                // spots tried
	int32 RejOverlap = 0, RejRoad = 0, RejPad = 0, RejWater = 0, RejLandmark = 0, RejSlope = 0, RejCarve = 0, RejEdge = 0, RejCouple = 0;
	int32 Terraced = 0;                  // buildings that needed more than a few centimetres of cut or fill under them
	int32 Rows = 0;                      // buildings set behind or beside the houses along the road (stepped terraces of the hill towns)
	int32 WallRuns = 0;                  // retaining walls
	double WallM = 0.0;                  // their length
	int32 Markets = 0;                   // market zones
	TArray<int32> PerKit;
	double Seconds = 0.0;

	FString ToString() const;
};

struct HTSWORLDGENCORE_API FHtsBuildingResult
{
	TArray<FHtsBuildingInstance> Instances;
	FHtsBuildingStats Stats;
	TSharedPtr<FHtsMeshCells> Walls;           // the retaining walls of the terraces (slot ROCK), cells like the road furniture; null when none
	TSharedPtr<FHtsHeightField> FinalGround;   // the ground of the input with the shelves flattened (what the landscape is made from); the same ground when no building needed one
	FHtsQualityReport Quality;           // notes: places that got fewer buildings than they asked for and why; the audit adds its offenders
	FHtsAcceptanceReport Acceptance;     // H01 ... (FHtsBuildingAudit::Run)

	/** {mesh: [[x, y, z, yaw, sx, sy, sz, r, g, b, hue, bright, age, tier], ...]}: the first seven numbers are the format of HtsMapBuildLibrary.SpawnInstancedPerCell. */
	bool WriteInstancesJson(const TArray<FHtsBuildingKit>& Kits, const FString& File, FString& OutError) const;
	bool WriteReportJson(const TArray<FHtsBuildingKit>& Kits, const FString& File) const;
};

class HTSWORLDGENCORE_API FHtsBuildingPlacer
{
public:
	/** Sets the buildings down. Progress (0..1) is called now and then; it returns false to cancel. */
	static bool Place(const FHtsBuildingInputs& In, const FHtsBuildingOptions& Opt, FHtsBuildingResult& Out, FString& OutError, TFunction<bool(double)> Progress = nullptr);
};

class HTSWORLDGENCORE_API FHtsBuildingAudit
{
public:
	/** Checks the result with code of its own (no spatial index of the placer): tests H01 ... go to Out.Acceptance, every offender to Out.Quality. */
	static void Run(const FHtsBuildingInputs& In, const FHtsBuildingOptions& Opt, FHtsBuildingResult& Out);

	/** The footprint rectangle of an instance: centre, angle (radians) and half extents along the rectangle's own axes. */
	static void Footprint(const FHtsBuildingKit& Kit, const FHtsBuildingInstance& I, double& Cx, double& Cy, double& AngRad, double& Hu, double& Hv);

	/** Distance between a segment and an oriented rectangle (0 when they touch): exposed for the self test of the geometry. */
	static double SegmentRectDistance(double Cx, double Cy, double AngRad, double Hu, double Hv, double Ax, double Ay, double Bx, double By);
	/** Separation of two oriented rectangles along the best separating axis (negative: they overlap, by that depth). */
	static double RectGap(double Ax, double Ay, double AAng, double AHu, double AHv, double Bx, double By, double BAng, double BHu, double BHv);
};
