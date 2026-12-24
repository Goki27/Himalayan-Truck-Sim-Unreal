#pragma once

#include "CoreMinimal.h"
#include "HtsCorridor.h"
#include "HtsCorridorRoads.h"
#include "HtsEnvGen.h"

/** Trees of the 1:1 corridor (plan A3, 7 Dec 2026): the Kumaon placer (FHtsEnvGen::Forest: species, spacing, glades) fed with the corridor's terrain, the satellite tree cover and the
 *  ground-use layer, so that no trunk stands near a carriageway or in a built-up patch. */
namespace HtsCorridorTrees
{
	/** No trunk closer than this to a carriageway edge, m. Measured on the placed meshes (7 Dec): at 3 m the low pine branches reach into the truck space, the furthest from a trunk at 4.4 m. */
	constexpr double ClearM = 4.5;

	/** Metres from the nearest carriageway edge (negative on the road, 28 = that far or more) at a game position; false outside the layer. */
	HTSWORLDGENCORE_API bool RoadDistanceM(const HtsCorridorRoads::FGroundUse& Ground, double GameX, double GameY, double& OutM);

	/** Where no tree may stand: (x, y, radius) in game metres from the map's fixtures.json (fuel pads, roadside props). False on anything that does not read, so a forest is never
	 *  planted through a station by accident. */
	HTSWORLDGENCORE_API bool KeepOutFromSites(const FString& Json, TArray<FVector>& Out, FString& OutError);

	/** Adds the keep-out circles of the water of the level files (water_rivers.json, water_lakes.json: game metres): no trunk in a bed or a lake. False on a file that does not read. */
	HTSWORLDGENCORE_API bool KeepOutFromWater(const FString& RiversJson, const FString& LakesJson, TArray<FVector>& Out, FString& OutError);

	/** The trees inside Box (game metres: x east, y south). Heights = the square's r16; Cover = CoverSize^2 tree share 0..255, row 0 = north (HtsTreeCover::BuildCover).
	 *  Out holds game positions. */
	HTSWORLDGENCORE_API bool Place(const HtsCorridor::FTerrain& Terrain, const TArray<uint16>& Heights, const TArray<uint8>& Cover, int32 CoverSize, const HtsCorridorRoads::FGroundUse& Ground,
		const FBox2d& Box, const TArray<FVector>& KeepOut, FHtsEnvInstances& Out, FString& OutError);
}
