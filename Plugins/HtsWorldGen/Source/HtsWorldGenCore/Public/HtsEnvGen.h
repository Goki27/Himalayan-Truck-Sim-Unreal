#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsGuard.h"
#include "HtsRoadNetwork.h"

/**
 * The environment data of a map, in C++ (producer, 2026-10-24: "no py, always use c++"). Port of Tools/kumaon/build_biome.py, build_ground.py, build_forest.py and build_rocks.py (and r16_to_npy.py: the heights are
 * read from the r16 files directly).
 *
 *   Biome   RGBA texture over the landscape (row 0 = north): R conifer, G broadleaf, B undergrowth, A allowed (0 on roads, pads, earthworks, cliffs, high ground).
 *   Ground  RGBA texture: R distance from the road edge, G farmland, B built-up, A bare ground and road cuts.
 *   Forest  baked tree positions, one file per 2 km block {mesh: [[x, y, z, yaw, sx, sy, sz], ...]}.
 *   Rocks   cliff faces, boulders and medium rocks, same file layout.
 *
 * Everything is deterministic (cells hash their own coordinates; the glade noise of the biome uses the generator of numpy, so the result is the one of the Python tools). The numbers of the Python tools stay:
 * the thresholds, the species tables, the thinning, the bands of 300 rows. Switches of the Python tools that nobody used (HTS_SLOPE_MODE=game, HTS_CARVE_TREES=0, HTS_DEAD_TREES=1) and the RoadBuilder geometry
 * branch of build_biome.py are not ported.
 */

/** An 8-bit image, row 0 = north. */
struct HTSWORLDGENCORE_API FHtsEnvImage
{
	int32 W = 0, H = 0, C = 4;
	TArray<uint8> Px;

	void Init(int32 InW, int32 InH, int32 InC) { W = InW; H = InH; C = InC; Px.Init(0, static_cast<int32>(static_cast<int64>(W) * H * C)); }
	uint8 At(int32 X, int32 Y, int32 Ch) const { return Px[static_cast<int32>((static_cast<int64>(Y) * W + X) * C + Ch)]; }
	void Set(int32 X, int32 Y, int32 Ch, uint8 V) { Px[static_cast<int32>((static_cast<int64>(Y) * W + X) * C + Ch)] = V; }
};

/** The carved ground of a run and the natural ground (raw 16 bit r16 files, Geo.LandscapeVerts squared, row 0 = north). */
struct HTSWORLDGENCORE_API FHtsEnvTerrain
{
	FHtsGeoRef Geo;
	TArray<uint16> Carved;                 // raw 16 bit values of the carved landscape
	TArray<float> Base;                    // the natural ground in game metres (kumaon_base_z.npy of the data step, not quantised like the r16: the cut and fill of the carve are read against it)

	bool Load(const FString& CarvedR16, const FString& BaseFile, FString& OutError);          // BaseFile: kumaon_base_z.npy, or an r16
	double Z(double V) const { return Geo.LandscapeActorZM + (static_cast<double>(V) - 32768.0) * Geo.LandscapeZScale / 128.0 / 100.0; }
};

struct FHtsEnvPlace { double X = 0.0, Y = 0.0; bool bHq = false; int32 Importance = 3; };
struct FHtsEnvLandmark { double X = 0.0, Y = 0.0, R = 0.0; };

/** The vector and raster layers the generators read (all optional except the roads). */
struct HTSWORLDGENCORE_API FHtsEnvLayers
{
	int32 Res = 4096;                              // texels per side of the biome and ground textures
	FHtsRoadNetwork Roads;                         // the prepared network of the run
	TArray<FHtsEnvPlace> Places;
	TArray<uint8> LandCover;                       // Res x Res classes (build_landcover.py: 1 forest, 2 scrub, 3 7 none, 4 farm, 5 built-up, 6 bare); empty: unmapped
	TArray<TArray<FVector4d>> Rivers;              // x, y, z, width
	TArray<TArray<FVector2d>> Lakes;
	bool bHasLakes = false;                        // a lake file was read: the shore grows by one texel
	TArray<FVector2d> Houses;                      // village houses: stay free of trees and rocks
	TArray<FHtsEnvLandmark> Landmarks;

	/** Reads the files that exist; Gen = Data/Generated/<region>, Regions = Data/Regions/<region>. A file that exists and cannot be read is an error. */
	bool LoadAll(const FString& RoadsFile, const FString& Gen, const FString& VillagesFile, FString& OutError);
	static bool LoadNpyU8(const FString& File, int32 Res, TArray<uint8>& Out, FString& OutError);
};

struct FHtsForestOptions
{
	double CellM = 6.0;
	double BlockM = 2000.0;
	double ConiferPerHa = 190.0;                    // stems per hectare in full conifer forest (before the overlap thinning)
	double BroadleafPerHa = 150.0;
	int32 BandRows = 300;
	bool bHimalayanSpecies = true;                 // deodar and Himalayan hemlock take part of the pines and spruces (HtsEnvGen::DeodarShare / HemlockShare); false = the first forest of 2026-10-24 tree for tree
};

struct FHtsRockOptions
{
	double BlockM = 2000.0;
	double BigPerHa = 6.0;                          // cliff faces and large boulders per hectare of full rock terrain
	double SmallPerKm = 34.0;                       // boulders per kilometre of verge side
};

/** What a forest or rock run made: the instances by block and the counts. */
struct HTSWORLDGENCORE_API FHtsEnvInstances
{
	TMap<FIntPoint, FHtsInstanceFile> Blocks;       // key: block i, j
	TMap<FString, int64> PerMesh;
	int64 Total = 0;
	TArray<uint16> Hist;                            // forest only: trees per 4 x 4 texels, two layers (conifer, broadleaf), (Res / 4)^2 each

	/** One upright instance (x, y, z, yaw, s, s, s; rounded to two decimals) into the block that holds it; Half = half the landscape extent. */
	void Add(const FString& Mesh, double X, double Y, double Z, double Yaw, double S, double BlockM, double Half);
};

/** A river as a spline of the valley floor: x, y, z (water surface) and width per point, game metres. */
struct FHtsRiver
{
	FString Name;
	double Width = 0.0;
	TArray<FVector4d> Pts;
};

/** A lake: the shore ring (open), the water level, the depth the carve cuts. */
struct FHtsLake
{
	FString Name;
	double Z = 0.0, Depth = 0.0, AreaHa = 0.0;
	TArray<FVector2d> Pts;
};

/** A place of the map from an OpenStreetMap node (kumaon_places.json): where, how important, what the sign kit may call it. */
struct FHtsPlace
{
	FString Id, Name, Type;
	int32 Importance = 3;                    // 1 city or over 100,000, 2 town or over 5,000, 3 village, 4 hamlet / isolated dwelling / peak / pass
	double Lat = 0.0, Lon = 0.0, AltM = FLT_MAX;     // AltM: FLT_MAX = not given
	int64 Population = 0;
	double X = 0.0, Y = 0.0, Z = 0.0;        // game metres, z = the ground
	bool bHq = false;                        // district headquarters
};

/** Where a landmark (a temple) stands: set back from a road on a terrace that the carve flattens. */
struct FHtsLandmarkPlacement
{
	FString Name, Model, Road;
	double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0, R = 0.0, RoadDist = 0.0;
};

/** A land cover polygon in texel coordinates of the Res x Res raster (row 0 = north). */
struct FHtsLandPoly
{
	int32 Class = 0;
	TArray<FVector2d> Px;
};

class HTSWORLDGENCORE_API FHtsEnvGen
{
public:
	/**
	 * Places (port of Tools/kumaon/build_places.py): the place nodes of the OpenStreetMap extract in game coordinates with their importance, the ground height and the district headquarters.
	 * CleanPlaceName: the spelling noise out of a name (a census code at the end, diacritics on a Latin name, an all-lower-case start); names in Devanagari, Arabic, Tibetan or Chinese are left alone.
	 */
	static FString CleanPlaceName(const FString& Name);
	static bool BuildPlaces(const FString& PlacesJson, const FHtsGeoRef& Geo, const TArray<float>& GroundZ, TArray<FHtsPlace>& Out, FString& OutError);
	static bool SavePlacesJson(const TArray<FHtsPlace>& Places, const FString& File, FString& OutError);

	/**
	 * Landmarks (port of Tools/kumaon/place_landmarks.py and build_landmark_sites.py): the sites of Data/Regions/<region>/landmarks.json (lat / lon) become game positions, and each landmark gets the place
	 * beside a road where its flat terrace (radius + 3.2 m) stays 3 m or more clear of every road verge, with the least earthwork and as close to the real site as that allows.
	 */
	static bool LoadLandmarkSites(const FString& LandmarksJson, const FHtsGeoRef& Geo, TArray<TPair<FString, FVector2d>>& Sites, TMap<FString, FString>& Models, TArray<FString>& Outside, FString& OutError);
	static bool PlaceLandmarks(const TArray<TPair<FString, FVector2d>>& Sites, const TMap<FString, FString>& Models, const FHtsRoadNetwork& Roads, const FHtsGeoRef& Geo, const TArray<float>& BaseZ,
		TArray<FHtsLandmarkPlacement>& Out, TArray<FString>& Log, FString& OutError);
	/** Smallest gap (m) between the terrace of a landmark of radius R at (X, Y) and the verge of any road; negative: the terrace covers a road. */
	static double LandmarkClearance(const FHtsRoadNetwork& Roads, double X, double Y, double R);
	/** The same for many landmarks (x, y, r): the road grid is built once. */
	static TArray<double> LandmarkClearances(const FHtsRoadNetwork& Roads, const TArray<FVector3d>& Xyr);
	static bool SaveLandmarkSites(const TArray<TPair<FString, FVector2d>>& Sites, const TMap<FString, FString>& Models, const FString& SitesFile, const FString& ModelsFile, FString& OutError);
	static bool SaveLandmarkPlacements(const TArray<FHtsLandmarkPlacement>& Placed, const FString& File, FString& OutError);
	static bool LoadLandmarkPlacements(const FString& File, TArray<FHtsLandmarkPlacement>& Out, FString& OutError);

	/**
	 * Rivers and lakes of the OpenStreetMap water file (ports of Tools/kumaon/build_rivers.py and build_lakes.py): named rivers cut at the landscape border, compressed to game space, smoothed and laid in the
	 * valley floor of the natural ground (BaseZ, Geo.LandscapeVerts squared, game metres); closed water ways of at least one hectare real with the water level at the 15th percentile of the shore.
	 * The area of interest is the landscape square of the region (the district outlines of the Kumaon map are not used).
	 */
	static bool BuildRivers(const FString& WaterJson, const FHtsGeoRef& Geo, const TArray<float>& BaseZ, TArray<FHtsRiver>& Out, FString& OutError);
	static bool BuildLakes(const FString& WaterJson, const FHtsGeoRef& Geo, const TArray<float>& BaseZ, TArray<FHtsLake>& Out, FString& OutError);
	/** The files in the layout of json.dump of the Python tools (kumaon_rivers.json, kumaon_lakes.json). */
	static bool SaveRiversJson(const TArray<FHtsRiver>& Rivers, const FString& File, FString& OutError);
	static bool SaveLakesJson(const TArray<FHtsLake>& Lakes, const FString& File, FString& OutError);

	/**
	 * Land cover raster (port of Tools/kumaon/build_landcover.py): landcover.json of the OpenStreetMap extract (elements with tags and a closed geometry of lat / lon) -> polygons in texels.
	 * Classes: 0 not mapped, 1 forest / wood, 2 scrub / heath, 3 grass / meadow / park, 4 farmland / orchard, 5 built-up, 6 bare rock / scree / sand / quarry, 7 wetland.
	 */
	static bool LoadLandCover(const FString& File, const FHtsGeoRef& Geo, int32 Res, TArray<FHtsLandPoly>& Out, FString& OutError);
	/** Paints the polygons in the order grass, scrub, farmland, forest, wetland, bare, built-up (built-up land and bare rock win), the large ones of a class first. Img: Res x Res classes. */
	static void PaintLandCover(const TArray<FHtsLandPoly>& Polys, int32 Res, TArray<uint8>& Img);
	/** A numpy .npy file (version 1.0) of a Res x Res uint8 raster, C order. */
	static bool SaveNpyU8(const FString& File, int32 Res, const TArray<uint8>& Img, FString& OutError);
	/** A numpy .npy file (version 1.0) of a Rows x Cols array, C order, little endian; Descr is the numpy type text ('|u1', '<f4'). Data is Bytes long (checked against the shape and the type size by the callers). */
	static bool SaveNpy(const FString& File, const TCHAR* Descr, int32 Rows, int32 Cols, const void* Data, int64 Bytes, FString& OutError);

	static bool Biome(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, FHtsEnvImage& Out, FString& Report, FString& OutError);
	static bool Ground(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, FHtsEnvImage& Out, FString& Report, FString& OutError);

	/** The texels (Res x Res, 1 = blocked) that stay free of trees and rocks: rivers with their banks, lakes with their shore, houses, landmarks. */
	static void BlockedMask(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, TArray<uint8>& Mask);

	static bool Forest(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, const FHtsEnvImage& Biome, const FHtsForestOptions& Opt, FHtsEnvInstances& Out, FString& OutError);
	/** Share of the pines and spruces that become deodar (CO_Deodar_*) / Himalayan hemlock (CO_Hemlock_*) at a real altitude in metres and an aspect (northness: +1 faces north, -1 south, 0 level). 0 for a NaN input. */
	static double DeodarShare(double AltM, double Northness);
	static double HemlockShare(double AltM, double Northness);
	/** Big = cliff faces and large boulders, Small = medium rocks and groups. */
	static bool Rocks(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, const FHtsEnvImage& Ground, const FHtsRockOptions& Opt, FHtsEnvInstances& Big, FHtsEnvInstances& Small, FString& OutError);

	/** The instance file of one block in the layout of the Python tools (compact: two decimals, trailing zeros dropped). */
	static bool SaveBlock(const FHtsInstanceFile& File, const FString& Path, FString& OutError);
};

namespace HtsEnvTest
{
	/** Unit tests of the generators on small synthetic maps and break attempts; returns false when a check failed. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}
