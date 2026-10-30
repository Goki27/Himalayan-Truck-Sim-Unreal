#pragma once

#include "CoreMinimal.h"

/**
 * Source snapshot of the OpenStreetMap data of one box for the real-scale corridor (producer directive of 2026-10-29, Part 5). Unlike ExtractOsm (which feeds the 19:1 chain), it keeps:
 *  - every tag of a road way, as mapped (no keep list): width, lanes, surface, smoothness, tracktype, incline, maxspeed, access, hgv, maxheight, maxweight, oneway, bridge, tunnel, lit, ...;
 *  - the version and timestamp of every way and node (the width record names the version its value came from);
 *  - every tagged node in the box (street lamps, bus stops, barriers, crossings, places, amenities), with all its tags;
 *  - the nodes of the kept ways (all refs of a way are kept; refs outside the box have no position);
 *  - per file: name, size, modification time and the OSMHeader's replication timestamp and writing program.
 * Nothing is derived here: the build stage derives, and keeps derived values apart from these.
 */
struct HTSWORLDGENCORE_API FHtsOsmTagList
{
	TArray<FString> Keys, Values;
	const FString* Find(const TCHAR* Key) const;
	TMap<FString, FString> ToMap() const;
	int32 Num() const { return Keys.Num(); }
};

struct HTSWORLDGENCORE_API FHtsOsmNodeRec
{
	int64 Id = 0;
	double Lat = 0.0, Lon = 0.0;
	int32 Version = 0;
	int64 Timestamp = 0;              // seconds since 1970 (UTC), 0 = unknown
	FHtsOsmTagList Tags;
};

struct HTSWORLDGENCORE_API FHtsOsmWayRec
{
	int64 Id = 0;
	int32 Version = 0;
	int64 Timestamp = 0;
	TArray<int64> Refs;
	FHtsOsmTagList Tags;
};

/** A water multipolygon (natural=water, water=*, landuse=reservoir/basin, waterway=riverbank): its way members in order with their roles; node and relation members are not kept. */
struct HTSWORLDGENCORE_API FHtsOsmRelRec
{
	int64 Id = 0;
	int32 Version = 0;
	int64 Timestamp = 0;
	TArray<int64> Ways;
	TArray<FString> Roles;            // per way: outer, inner, or as mapped
	FHtsOsmTagList Tags;
};

struct HTSWORLDGENCORE_API FHtsOsmFileMeta
{
	FString Path;
	int64 Size = 0;
	FString Modified;                 // file modification time (UTC, ISO 8601)
	int64 ReplicationTimestamp = 0;   // OSMHeader osmosis_replication_timestamp (seconds), 0 when the header has none
	FString WritingProgram;
};

struct HTSWORLDGENCORE_API FHtsCorridorOsm
{
	double South = 0, West = 0, North = 0, East = 0;
	TArray<FHtsOsmFileMeta> Files;
	TArray<FHtsOsmNodeRec> Nodes;     // sorted by id
	TArray<FHtsOsmWayRec> Ways;       // sorted by id
	TArray<FHtsOsmRelRec> Relations;  // water multipolygons with a way member in the box, sorted by id
	int64 DuplicateWays = 0, DuplicateNodes = 0, BadBlobs = 0;

	/** Index of a node by id, INDEX_NONE when not in the snapshot (outside the box). */
	int32 FindNode(int64 Id) const;

	/** Reads the files (in order; a way or node already read from an earlier file is skipped and counted) for the box. Ways with a highway tag and a node in the box are kept, the water of the box (every waterway, water areas, water multipolygons with their untagged members, read in a second pass) and the power lines. */
	static bool Extract(const TArray<FString>& PbfFiles, double South, double West, double North, double East, FHtsCorridorOsm& Out, FString& OutError);

	bool SaveJson(const FString& File, FString& OutError) const;
	static bool LoadJson(const FString& File, FHtsCorridorOsm& Out, FString& OutError);
};
