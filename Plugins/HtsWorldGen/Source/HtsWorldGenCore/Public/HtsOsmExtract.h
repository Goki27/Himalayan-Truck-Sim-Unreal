#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/**
 * Step 1 of the C++ data pipeline (replaces the road and traffic-control part of Tools/osm/pbf_extract.py): cuts the roads and the traffic control nodes of a region out of OpenStreetMap .osm.pbf files.
 *
 *  roads.json     every way with a highway tag the generator knows (motorway ... service, track, path, footway except sidewalks and crossings, links) with its tags and the nodes of it that lie inside the box,
 *                 in the layout of the Overpass "out geom" answers the older tools read ({"elements": [{"type": "way", "id", "tags", "geometry": [{"lat", "lon"}]}]}). The tags are those the Python extractor keeps
 *                 plus the ones the lane graph needs (access of goods vehicles, weight and height limits, speed per direction, lanes per direction, direction of signs, barriers, crossings).
 *  controls.json  the traffic control nodes inside the box: signals, stop, give way, pedestrian crossing, traffic calming, toll booth, gate, level crossing, speed camera, each with its position, the direction
 *                 the sign applies to and the ids of the roads that carry the node ({"controls": [{"id", "lat", "lon", "kind", "dir", "ways", "tags"}]}); the lane graph stage snaps them to the graph.
 *
 * Several files are merged in the order given; a way that lies in two files (a border road) is written once, the first file wins. Same input, same bytes (every parallel loop writes into slots fixed in advance).
 */
namespace HtsOsm
{
	enum class EControl : uint8 { Signals = 0, Stop, GiveWay, Crossing, Calming, Toll, Gate, LevelCrossing, Camera, Count };

	HTSWORLDGENCORE_API const char* ControlName(EControl Kind);
}

struct HTSWORLDGENCORE_API FHtsOsmExtractOptions
{
	TArray<FString> PbfFiles;
	double South = -90.0, West = -180.0, North = 90.0, East = 180.0;   // a way is kept when one of its nodes lies inside this box, a control node when it lies inside
	int32 MaxBlobs = 0;                                                // per file; 0 = all (a test reads only the first blocks)
	int32 BatchBlobs = 96;                                             // blobs read and decoded together
	bool bRoads = true;
	bool bControls = true;
	FString RoadsFile;                                                 // written when not empty
	FString ControlsFile;                                              // written when not empty
};

struct HTSWORLDGENCORE_API FHtsOsmExtractStats
{
	int64 Blobs = 0;
	int64 NodesInBox = 0;
	int64 PlainNodes = 0;                  // nodes stored outside the dense layout (none in a Geofabrik extract; they are not read)
	int64 RoadWays = 0;                    // ways of the file that are roads and have a node inside the box
	int64 RoadWaysWritten = 0;
	int64 RoadWaysDuplicate = 0;           // already written from an earlier file
	int64 RoadPoints = 0;
	int32 ControlsByKind[static_cast<int32>(HtsOsm::EControl::Count)] = {};
	int32 ControlsWithWays = 0;
	int32 ControlsDuplicate = 0;
	int32 BadBlobs = 0;
	double SecondsNodes = 0.0, SecondsWays = 0.0, SecondsTotal = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsOsmExtractor
{
public:
	/** Runs the extraction and writes the files named in the options. Returns false (and says why) when a file cannot be read or written. */
	static bool Run(const FHtsOsmExtractOptions& Options, FHtsOsmExtractStats& Stats, FString& OutError);
};

/** What a comparison of two roads.json files found. */
struct HTSWORLDGENCORE_API FHtsOsmCompareResult
{
	int64 ReferenceWays = 0, CandidateWays = 0;
	int64 Common = 0;                      // ways in both files
	int64 OnlyInCandidate = 0;
	int64 OnlyInReference = 0;             // ways of the reference with a node inside the box that the candidate lacks
	int64 TagDiffs = 0;                    // a tag of the reference that the candidate lacks or has with another value, or tags in another order
	int64 GeometryDiffs = 0;               // the nodes inside the box differ (count, order, position)
	int64 OrderDiffs = 0;                  // ways of both files that come in another order
	int64 ExtraTagKeys = 0;                // ways whose candidate has tags the reference has no key for (the tags the lane graph needs)
	TArray<FString> Examples;              // the first faults

	bool IsSame() const { return OnlyInCandidate == 0 && OnlyInReference == 0 && TagDiffs == 0 && GeometryDiffs == 0 && OrderDiffs == 0; }
	FString ToString() const;
};

namespace HtsOsm
{
	/** Compares a roads.json of the Python extractor (Reference) with one of this extractor (Candidate) inside a box: the same ways, the same tags (the candidate may have more keys), the same nodes inside the box in the same order. */
	HTSWORLDGENCORE_API bool CompareRoads(const FString& Reference, const FString& Candidate, double South, double West, double North, double East, FHtsOsmCompareResult& Out, FString& OutError);

	/** Reads the controls.json of the extractor (latitude / longitude) and writes the one the lane graph stage reads (game metres: x east, y south, same fields). Returns the number of controls in OutCount. */
	HTSWORLDGENCORE_API bool ControlsToGameMetres(const FString& InFile, const FString& OutFile, const FHtsGeoRef& Geo, int32& OutCount, FString& OutError);

	/** Writes small .osm.pbf files of known content (dense nodes with offsets and granularity, ways, a zlib blob and a raw blob, a second file with a duplicate way), reads them with the extractor and checks every number. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}
