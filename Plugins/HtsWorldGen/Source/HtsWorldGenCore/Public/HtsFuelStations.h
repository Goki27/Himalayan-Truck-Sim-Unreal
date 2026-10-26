#pragma once

#include "CoreMinimal.h"

#include "HtsGeoRef.h"
#include "HtsRoadNetwork.h"

/**
 * Fuel stations of the map: where the OpenStreetMap says amenity=fuel, one station of the kit (Data/Fuel/fuel_kit.json, Tools/blender/make_fuel_station_kit.py) is put BESIDE the nearest road: the
 * front edge of its pad faces the road at a fixed set-back, the pad is clear of every road (no lane is ever covered), it stands level with the road (the carve stage flattens discs there, the forest is
 * cleared round them) and every station is a record for the economy and the UI (position, bays, price multiplier). Docs/FUEL_STATION.md, research: Docs/Research/FUEL_STATION_REFERENCE.md.
 *
 * Frames: the kit frame is metres with x along the island row, +y = the FRONT (toward the road), z up. Unreal mirrors y when the FBX is imported, so the engine local point of a kit point (kx, ky)
 * is (kx, -ky) and the yaw of a station is the one that turns the engine -Y axis toward the road: world = origin + (cos t * kx + sin t * ky, sin t * kx - cos t * ky).
 */
struct FHtsFuelSite
{
	int64 OsmId = 0;
	double X = 0.0, Y = 0.0;         // game metres
	double Lat = 0.0, Lon = 0.0;
};

/** One piece of a variant: its mesh name (/Game/HimalayanTruckSim/FuelStation/<Piece>) and where it stands in the kit frame (yaw in degrees about z, kit sense). */
struct FHtsFuelPiece
{
	FString Piece;
	double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0;
};

/** The extents of one variant of the kit in the kit frame and its pieces (the editor tool ImportFuelStations places them). */
struct FHtsFuelVariant
{
	FString Name;                    // "town_4"
	FString Kind;                    // "town" | "highway" | "hill"
	int32 Bays = 0;
	double XMin = 0.0, XMax = 0.0;   // the pad along the road
	double Rear = 0.0, Front = 0.0;  // the pad across: rear < 0 < front (the front edge faces the road)
	TArray<FHtsFuelPiece> Pieces;
};

struct FHtsFuelKit
{
	TMap<FString, FHtsFuelVariant> Variants;
};

struct FHtsFuelStation
{
	FString Id;                      // "FS_<osm id>"
	FString Variant, Kind;
	int32 Bays = 0;
	int64 OsmId = 0;
	double X = 0.0, Y = 0.0, Z = 0.0;    // the origin of the kit frame, game metres, z = the level of the road
	double Yaw = 0.0;                    // degrees, Unreal (+X = 0, +Y = 90)
	double XMin = 0.0, XMax = 0.0, Rear = 0.0, Front = 0.0;   // the pad in the kit frame (copied from the variant)
	FString Road;                        // the road's ref ("" when it has none)
	int32 RoadUid = -1, RoadClass = -1;
	double RoadDist = 0.0;               // from the real site (the OSM node) to the pad centre
	double Gap = 0.0;                    // the smallest gap between a flat disc of the pad and the verge of any road, m
	int32 Side = 1;                      // +1: left of the road's direction of travel on the polyline, -1 right
	double RealAltM = 0.0;
	double PriceMultiplier = 1.0;
	double Lat = 0.0, Lon = 0.0;
};

class HTSWORLDGENCORE_API FHtsFuel
{
public:
	/** Metres of ground between the verge of a road and the front edge of a pad. */
	static constexpr double SetbackM = 4.0;
	/** The pad is covered by flat discs of this radius on a grid of CellM (the carve stage adds 3.2 m to the radius of a disc). */
	static constexpr double DiscR = 2.0;
	static constexpr double CellM = 6.0;
	static constexpr double FlatExtraM = 1.0 + 2.2;
	/** Mean difference between the ground and the road level over the pad that is still accepted (m). */
	static constexpr double MaxEarthworkM = 4.5;

	/** amenity=fuel nodes of an OSM extract (elements with type "node") inside the landscape (60 m from the edge); Outside counts the others. */
	static bool LoadSites(const FString& PoisJson, const FHtsGeoRef& Geo, TArray<FHtsFuelSite>& Sites, int32& Outside, FString& OutError);

	/** The variants of Data/Fuel/fuel_kit.json ("variants": { name: { kind, bays, x_min, x_max, rear_m, front_m } }). */
	static bool LoadKit(const FString& KitJson, FHtsFuelKit& Kit, FString& OutError);

	/** The centres of the flat discs that cover a station's pad (game metres). */
	static void PadDiscs(const FHtsFuelStation& S, TArray<FVector2d>& Centres);

	/** World position of a kit point of a station. */
	static FVector2d ToWorld(const FHtsFuelStation& S, double Kx, double Ky);

	/** Smallest gap between the flat discs of a station and the verge of any road of the network (negative: a road is covered). */
	static double PadClearance(const FHtsRoadNetwork& Roads, const FHtsFuelStation& S);

	static bool Place(const TArray<FHtsFuelSite>& Sites, const FHtsFuelKit& Kit, const FHtsRoadNetwork& Roads, const FHtsGeoRef& Geo, const TArray<float>& BaseZ,
		TArray<FHtsFuelStation>& Out, TArray<FString>& Log, FString& OutError);

	/** fuel_stations.json: the records (the editor tool places the kit from them, the economy and the UI read them). */
	static bool SaveStations(const TArray<FHtsFuelStation>& Stations, const FString& File, FString& OutError);
	static bool LoadStations(const FString& File, TArray<FHtsFuelStation>& Out, FString& OutError);

	/** fuel_pads.json: one entry per flat disc in the schema of landmark_placements.json (name, model, x, y, z, yaw, r, road, road_dist): the carve stage and the forest stage read it like the landmarks. */
	static bool SavePads(const TArray<FHtsFuelStation>& Stations, const FString& File, FString& OutError);
};
