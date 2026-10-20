#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"
#include "HtsStrip.h"

/**
 * Junction surfaces with the engine's geometry tools (no hand-made fans): the pad is the union of the roads that run into it (each road's centre line from its end row to the pad centre,
 * swept by the road's half width) and a core disc, rounded off with a morphological close (the kerb returns; a wedge between two roads that leave side by side is filled up to twice the radius),
 * cut back where it would spill over a road strip beyond its end row, and triangulated (constrained Delaunay) with points on the seam rows, along the arms and on a coarse grid. Heights and
 * material colours come from the arms; the seams to the strips are exact. Same method as the Python/Geometry Script prototype (build 33 + GS), now pure C++.
 */
class HTSWORLDGENCORE_API FHtsPadBuilder
{
public:
	/** Builds the pad of every junction in `Junctions` (the network's pads plus any extra pad the mesher asks for, e.g. a sharp corner between two roads). OutCovered gets (road index << 1 | atStart)
	 *  of every arm that ended up inside a built pad: those ends need no tip or cap. */
	static void BuildAll(const FHtsRoadNetwork& Net, const TArray<FHtsJunction>& Junctions, const FHtsGeoRef& Geo, const TArray<FHtsStrip>& Strips, const TArray<double>& CutStart, const TArray<double>& CutEnd,
		const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& Stats, TSet<uint64>& OutCovered, TArray<FHtsPadHull>* OutHulls = nullptr);
};
