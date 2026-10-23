#pragma once

#include "CoreMinimal.h"

/**
 * Stage 3b, part 5 of the C++ data pipeline: Tools/roads/structures.py. Where a road must be a bridge or a tunnel instead of an earth embankment or a canyon: kumaon_roads_pre.json (the profiles are final)
 * in, kumaon_roads.json out, in a new folder. Every road is compared with the natural ground (kumaon_base_z.npy) and the rivers (kumaon_rivers.json):
 *   viaduct   the road stands more than 12 m above the ground for 40 m or more
 *   river     the road crosses a river: a bridge over the water, so the carved bed stays open
 *   tunnel    the road runs more than 16 m below the ground for 40 m or more (class 0-2)
 *   osm       a bridge or tunnel way of the map, kept only where the clearance is real
 *   stack     a stretch that lies 5 m or more above another road (or another leg of itself) becomes a deck over it (a viaduct)
 * The road is cut into pieces at the ends of the structures (plus 8 m of approach ramp on each side); a structure piece is a bridge or a tunnel with its kind in "structure"; the arms of the pads follow
 * the piece that now holds the end of their road. The decisions, their order and the arithmetic are those of the Python code (the gate is a comparison with its output).
 *
 * The Python code copies every key of a road onto each piece (the way offset of the whole road on every piece). bPythonTags keeps that, for the comparison; without it (the default) a piece cut out of a road
 * gets its own offset along the way, as in the earlier parts.
 */
struct HTSWORLDGENCORE_API FHtsDataStructuresOptions
{
	FString RoadsFile;                    // kumaon_roads_pre.json (roads with "uid", pads with their arms)
	FString TerrainFile;                  // kumaon_base_z.npy
	FString RiversFile;                   // kumaon_rivers.json
	FString OutFolder;                    // kumaon_roads.json
	bool bPythonTags = false;
	int32 LandscapeVerts = 8129;
};

struct HTSWORLDGENCORE_API FHtsDataStructuresStats
{
	int64 RoadsIn = 0, RoadsOut = 0;
	int64 StackStretches = 0;
	double StackKm = 0.0;
	int64 Viaducts = 0, Rivers = 0, Osm = 0, Tunnels = 0;          // pieces
	double ViaductKm = 0.0, RiverKm = 0.0, OsmKm = 0.0, TunnelKm = 0.0;
	int64 Unflagged = 0;                                           // map bridge / tunnel flags without real clearance
	double SecondsRead = 0.0, SecondsStacks = 0.0, SecondsRoads = 0.0, SecondsWrite = 0.0, SecondsTotal = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsDataStructures
{
public:
	FHtsDataStructuresStats Stats;

	bool Run(const FHtsDataStructuresOptions& Options, FString& OutError);
};

namespace HtsDataStructuresTest
{
	/** The self test: a small state with a viaduct, a river crossing, a tunnel, a deck over another road, a map bridge with and without clearance, against the files of the Python code. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}
