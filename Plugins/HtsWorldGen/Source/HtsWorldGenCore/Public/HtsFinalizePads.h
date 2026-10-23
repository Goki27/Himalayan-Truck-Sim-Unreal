#pragma once

#include "CoreMinimal.h"
#include "HtsRoadBuild.h"

/**
 * Stage 3b, part 2 of the C++ data pipeline: the middle of Tools/kumaon/finalize_roads.py main(), from the state after part 1 (FinalizeRepair) up to the line before the height solve:
 *   junction nodes and their pad clusters (merge distance by road width, pads that would overlap merge, no chaining),
 *   loose road ends and links inside a pad joined to it,
 *   the arms of every pad (direction of every road leaving it; too many or too close arms: the lower-priority roads give way),
 *   every road cut back to the pad edges (curvature limited, resampled every 4 m; pads merged when the road between them is trimmed away),
 *   healing of the loose ends the pads left (they reach for a pad, another loose end, or the side of a road, which is cut there with a three-way pad),
 *   smoothing of the corners between two roads that meet at a bend, cleaning of near-duplicate points.
 * The state it leaves (roads, pads, the lines cut back to the pads) is what the height solve of part 3 starts from; the task writes a text dump of it for the comparison with the Python state
 * (floats as %.17g, arrays of floats as the CRC32 of their little endian bytes). The decisions and their order are those of the Python code (dictionary orders, stable sorts, the iteration order of a Python set).
 */
struct HTSWORLDGENCORE_API FHtsFinalizePadsOptions
{
	FString RoadsFile;                    // the roads after part 1 (5_side_roads.json of FinalizeRepair -DumpSteps, or its output)
	FString TerrainFile;                  // kumaon_base_z.npy (the new pads and the pieces cut out of a road take their height from it)
	FString DumpFile;                     // the state dump
	FString Dump3File;                    // when not empty, part 3 (heights and profiles) runs too and its state is dumped here
	FString Dump4Prefix;                  // when not empty, part 4 (clearance, overlap, late repair, islands, ...) runs too and the state after each of its six sections is dumped to <prefix>_<section>.txt
	FString OutFolder;                    // when not empty, part 4 runs too and writes kumaon_roads_pre.json and kumaon_roads_lost.json here (a new folder, never Data/Generated)
	bool bPythonTags = false;             // pieces cut out of a road copy the tags of the road, as the Python does; without: they get their own offset along the way
	int32 LandscapeVerts = 8129;          // the vertices per side of the landscape the terrain file holds (the self test uses a small one)
};

struct HTSWORLDGENCORE_API FHtsFinalizePadsStats
{
	int64 RoadsIn = 0, Nodes = 0, PadsBuilt = 0, FreeJoined = 0, LinkJoined = 0, Inside = 0, Pruned = 0, Restored = 0, PadsKept = 0;
	int64 MergedPads = 0, Swallowed = 0, Trimmed = 0, Smoothed = 0, Healed = 0, Pads = 0, TrimmedOut = 0, RoadsOut = 0, DroppedOut = 0;
	int64 HeightRoads = 0, HeightJunctions = 0, TooDeep = 0, SteepRamps = 0, Steep = 0, Sweeps = 0, HeightNodes = 0;       // part 3
	double SecondsHeights = 0.0;
	int64 Part4Roads = 0, Part4Junctions = 0;                                                                // part 4
	double SecondsPart4 = 0.0;
	double SecondsRead = 0.0, SecondsPads = 0.0, SecondsTrim = 0.0, SecondsHeal = 0.0, SecondsWrite = 0.0, SecondsTotal = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsFinalizePads
{
public:
	FHtsFinalizePadsStats Stats;

	bool Run(const FHtsFinalizePadsOptions& Options, FString& OutError);
};

namespace HtsFinalizePadsTest
{
	/** The self test: a small network that hits the rules of part 2 (star with too many arms, a road on top of another, overlapping pads, a short link, loose ends healing onto a pad / a loose end / a road side, a bend, a link inside a pad); the state is compared with the dump of the Python code. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}

/**
 * Part 4 alone (Tools/kumaon/finalize_roads.py main() after the junction list): level clearance, overlap passes, stubs, late repair (gaps, links, pad joins, T-joins), dead branches, merging of heights,
 * sideways nudge, joints, loops at one pad, islands, collapsed roads, kumaon_roads_pre.json and kumaon_roads_lost.json. The input is the state part 3 leaves, as a network file whose roads carry their
 * "uid" and that has the pad list ("junctions"); the sections dump their states for the comparison with the Python code (finalize_part4_lib.py).
 */
struct HTSWORLDGENCORE_API FHtsFinalizeLateOptions
{
	FString StateFile;                    // roads with "uid" and "junctions"
	FString Dump4Prefix;                  // <prefix>_<section>.txt after each of the six sections
	FString OutFolder;                    // kumaon_roads_pre.json, kumaon_roads_lost.json
	bool bPythonTags = false;
};

namespace HtsFinalizeLate
{
	HTSWORLDGENCORE_API bool Run(const FHtsFinalizeLateOptions& Options, FString& OutError, FHtsFinalizePadsStats* OutStats = nullptr);

	/** The self test: a small state that hits the rules of part 4 against the dumps of the Python code of the six sections. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}
