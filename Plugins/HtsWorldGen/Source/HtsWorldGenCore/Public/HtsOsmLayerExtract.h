#pragma once

#include "CoreMinimal.h"

/**
 * The layers of a map other than the roads, cut out of OpenStreetMap .osm.pbf files (the rest of Tools/osm/pbf_extract.py in C++, same elements in the same order, same bytes): in the layout of the Overpass
 * "out geom" answers the older tools read ({"elements": [...]}):
 *   water.json      ways with waterway = river / canal, natural = water / glacier, water = lake / reservoir / pond / river, and the outer rings of the lake and reservoir multipolygons as closed ways with a negative id
 *   landcover.json  closed ways with landuse, natural (wood, scrub ...) or leisure land, and the rings of the land cover multipolygons (negative ids)
 *   places.json     nodes with place = city .. isolated_dwelling, natural = peak / saddle, mountain_pass = yes
 *   pois.json       the other points of interest (bus stops, amenities, tourism, railway stations, towers)
 *   rail.json       ways with railway = rail or narrow_gauge, in the layout of water.json (the infrastructure stage, Docs/TOLL_AND_STATION.md, puts the railway stations along them)
 *   buildings.npz   one entry per building way: lat, lon (the mean of its nodes), area (m2, float32), kind (0 house or unknown, 1 apartments / commercial / industrial, 2 religious)
 *   admin.json      the boundary = administrative relations of admin level 4-6 with a wanted name, with the geometry of their member ways (no clipping: a district is whole)
 * Four scans of each file: the relations, the ways of the relations, the nodes (those inside the box, those the relation ways need, the points of interest), the ways. Several files are merged in the order given;
 * a way that lies in two files is written once, the first file wins.
 */
struct HTSWORLDGENCORE_API FHtsOsmLayerOptions
{
	TArray<FString> PbfFiles;
	double South = -90.0, West = -180.0, North = 90.0, East = 180.0;   // a way is kept when one of its nodes lies inside this box, a node when it lies inside
	TArray<FString> AdminNames;                                        // names of the admin relations wanted (districts and states of the region); empty: no admin.json content
	FString OutFolder;
	int32 BatchBlobs = 96;                                             // blobs read and decoded together
	int32 MaxBlobs = 0;                                                // per file and scan; 0 = all (a test reads only the first blocks)
};

struct HTSWORLDGENCORE_API FHtsOsmLayerStats
{
	int64 Water = 0, WaterLakes = 0, Land = 0, LandRings = 0, Buildings = 0, Places = 0, Pois = 0, AdminRelations = 0, Rail = 0;
	int64 NodesKept = 0, BoundaryWays = 0, Blobs = 0, BadBlobs = 0;
	double Seconds = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsOsmLayerExtractor
{
public:
	/** Runs the extraction and writes the files into OutFolder. Returns false (and says why) when a file cannot be read or written. */
	static bool Run(const FHtsOsmLayerOptions& Options, FHtsOsmLayerStats& Stats, FString& OutError);

	/** The names, the box and the files of a region of regions.json (districts + states, download_bbox, pbf); the files are looked up as <PbfFolder>/<name>.osm.pbf. */
	static bool LoadRegion(const FString& RegionsFile, const FString& RegionId, const FString& PbfFolder, FHtsOsmLayerOptions& InOutOptions, FString& OutError);
};
