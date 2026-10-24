#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/** SRTM tiles of a box of whole degrees as one grid: row 0 is the north edge (LatMax), column 0 the west edge (LonMin), 3600 samples per degree, metres. */
struct HTSWORLDGENCORE_API FHtsDemMosaic
{
	int32 LatMin = 0, LatMax = 0, LonMin = 0, LonMax = 0;
	int32 Rows = 0, Cols = 0;
	int32 Voids = 0;                    // samples below -1000 m that were filled from the left along their row
	TArray<int16> Grid;
};

/**
 * The terrain of a map: real elevation compressed to game heights (Tools/kumaon/build_heightmap.py in C++, same numbers: float32 where numpy computes in float32, the ridged detail of numpy's own
 * random numbers). Output of a run: kumaon_base.r16 (uint16, row 0 = north), kumaon_base_z.npy (float32 game heights), kumaon_base.json (the numbers of the map). The preview picture of the old tool is
 * not made: nothing reads it.
 */
class HTSWORLDGENCORE_API FHtsTerrainGen
{
public:
	/** SRTM 1 arcsecond tile of one degree: 3601 x 3601 big endian int16. */
	static constexpr int32 TileSize = 3601;

	/** numpy.random.default_rng(Seed).standard_normal(Count), bit for bit (the ziggurat of numpy on its PCG64 stream): the detail of the terrain draws from it, the tests check it against numpy. */
	static void StandardNormals(uint32 Seed, int32 Count, TArray<double>& Out);

	/** Reads the tiles N<lat>E<lon>.hgt.gz of the box (northern, eastern hemisphere) from the folder into one grid. Names the tile that is missing or not a tile. */
	static bool LoadMosaic(const FString& DemFolder, int32 LatMin, int32 LatMax, int32 LonMin, int32 LonMax, FHtsDemMosaic& Out, FString& OutError);

	/** Bilinear heights of the mosaic at the landscape vertices, divided by the vertical scale: game metres (float32), row 0 = north. */
	static void SampleLandscape(const FHtsDemMosaic& Mosaic, const FHtsGeoRef& Geo, TArray<float>& OutZ);

	/** Adds the ridged fractal detail at 8-256 m wavelengths (steep ground only: flat valleys and towns stay as they are); the same seed gives the same world. */
	static void AddDetail(const FHtsGeoRef& Geo, TArray<float>& Z, uint32 Seed = 1919);

	/** Game heights -> Unreal landscape values; Clipped counts the vertices at 0 or 65535. A height that is not a number becomes 0 (and counts as clipped). */
	static void ToU16(const FHtsGeoRef& Geo, const TArray<float>& Z, TArray<uint16>& OutU16, int64& OutClipped);

	/** The region box of regions.json (download_bbox, rounded outwards to whole degrees): the tiles a map needs. */
	static bool LoadRegionBox(const FString& RegionsFile, const FString& RegionId, int32& OutLatMin, int32& OutLatMax, int32& OutLonMin, int32& OutLonMax, FString& OutError);

	/** The whole step: tiles -> heights -> detail -> files in Out. Report gets the numbers of the run. */
	static bool Build(const FString& DemFolder, const FString& OutFolder, const FHtsGeoRef& Geo, int32 LatMin, int32 LatMax, int32 LonMin, int32 LonMax, FString& OutReport, FString& OutError);
};
