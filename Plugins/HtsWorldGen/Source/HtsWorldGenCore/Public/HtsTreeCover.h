#pragma once

#include "CoreMinimal.h"
#include "HtsGeodesy.h"

/** Tree cover of the 1:1 corridor from a land-cover map: ESA WorldCover 10 m 2021 v200 (CC BY 4.0), class 10 = tree cover. Reads only the part of a tile that is needed (no GDAL). */
namespace HtsTreeCover
{
	/** A window of a north-up 8-bit class map in geographic coordinates. Row 0 = north; pixel (col, row) starts at lon Lon0 + col * DegX, lat Lat0 - row * DegY. */
	struct FClassMap
	{
		double Lon0 = 0.0, Lat0 = 0.0, DegX = 0.0, DegY = 0.0;
		int32 W = 0, H = 0;
		TArray<uint8> Class;

		/** The class at (lat, lon); false outside the window. */
		bool At(double LatDeg, double LonDeg, uint8& OutClass) const
		{
			const double C = (LonDeg - Lon0) / DegX, R = (Lat0 - LatDeg) / DegY;
			if (!(C >= 0.0 && R >= 0.0 && C < W && R < H) || Class.Num() != int64(W) * H) return false;
			OutClass = Class[int32(R) * W + int32(C)];
			return true;
		}
	};

	/** The pixels covering the box, from a classic little-endian tiled GeoTIFF with one 8-bit band, deflate or none, no predictor (the WorldCover tiles). Anything else, or a box not
	 *  wholly inside the file, is refused with the reason. */
	HTSWORLDGENCORE_API bool ReadGeoTiffWindow(const FString& Path, double LatMin, double LatMax, double LonMin, double LonMax, FClassMap& Out, FString& OutError);

	/** The lat / lon box of a square of the grid (X0 west edge, Y0 north edge, metres). */
	HTSWORLDGENCORE_API void SquareBox(const HtsGeodesy::FTransverseMercator& Grid, double X0, double Y0, double SideM, double& LatMin, double& LatMax, double& LonMin, double& LonMax);

	/** The share of TreeClass in each of Size x Size texels of the square, 0..255, row 0 = north, from Sub x Sub samples per texel. A sample outside the map is an error. */
	HTSWORLDGENCORE_API bool BuildCover(const FClassMap& Map, const HtsGeodesy::FTransverseMercator& Grid, double X0, double Y0, double SideM, int32 Size, int32 Sub, uint8 TreeClass, TArray<uint8>& Out, FString& OutError);
}
