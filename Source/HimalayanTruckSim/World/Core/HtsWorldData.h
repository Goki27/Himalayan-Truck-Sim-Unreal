// Data model of the world map (Data/World/world_map.json): the outline of India, the cities, the playable regions (the 309 km landscape squares of Data/Regions/regions.json) and the start areas
// (a spot on a real road of a region where a career can begin), plus the loaders and the data checks. No Unreal types: the game, the editor tools and the standalone tests (Tests/WorldCore) load the file with the same code.
// Order of every latitude / longitude pair in this file format: objects {"lat", "lon"} everywhere, except the ring points of an outline, which are GeoJSON's [lon, lat].
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "World/Core/HtsWorldGeo.h"

namespace HtsWorld
{
	using Ring = std::vector<LatLon>;

	struct Polygon
	{
		Ring Outer;
		std::vector<Ring> Holes;
	};

	struct City
	{
		std::string Name;
		LatLon Pos;
		int Population = 0;   // census 2011, rounded: only the order of the labels depends on it
		int Tier = 1;         // 1 = shown on the map of India, 2 = only when a region is zoomed in
	};

	struct Region
	{
		std::string Id, Name, Blurb;
		std::string Map;                // level package of the region's game map, e.g. /Game/HimalayanTruckSim/Maps/Kumaon
		std::string Unlock;             // rule id of progress_rules.json
		bool bPlayable = false;         // false: the map does not exist yet, the region shows "coming later" whatever the progress
		RegionFrame Frame;              // centre and scales of the region's game frame
		std::array<LatLon, 4> Corners;  // north-west, north-east, south-east, south-west
	};

	struct StartArea
	{
		std::string Id, Name, Blurb;
		std::string Region;             // region id
		std::string Unlock;             // rule id of progress_rules.json
		LatLon Pos;                     // in the game frame of its region
		double X = 0.0, Y = 0.0, Z = 0.0;   // game metres (x east, y south, z up): the spawn spot in the lane
		double YawDeg = 0.0;            // heading: 0 = east (+x), positive turns towards +y (south)
		int64_t RoadUid = -1;           // the road of the network (net_prepared.json of the run in Network) the spot lies on
		std::string RoadClass, RoadRef, Network;
		std::string Spot;               // "flat" or "hill": how level and straight the tests expect the stretch of road around the spot to be
	};

	struct WorldMap
	{
		std::string OutlineSource;      // "PLACEHOLDER", or what the outline was read from
		std::string OutlineFile;        // project-relative GeoJSON that replaces the typed placeholder when it exists
		bool bPlaceholderOutline = true;
		Lcc Projection;
		std::vector<Polygon> Outline;
		std::vector<City> Cities;
		std::vector<Region> Regions;
		std::vector<StartArea> Areas;

		/** Index of the region / area with this id, or -1. */
		int FindRegion(std::string_view Id) const;
		int FindArea(std::string_view Id) const;
	};

	/** world_map.json. False with Error (every problem found, one per line) when the file is unusable. */
	bool LoadWorldMap(std::string_view Text, WorldMap& Out, std::string& Error);

	/**
	 * The India outline of a GeoJSON text: a FeatureCollection (the Natural Earth India-point-of-view countries file: the feature whose ADM0_A3 or ISO_A3 is IND), a Feature, or a bare Polygon / MultiPolygon.
	 * Rings are [lon, lat] as GeoJSON has them.
	 */
	bool LoadGeoJsonOutline(std::string_view Text, std::vector<Polygon>& Out, std::string& Error);

	/** Replaces the typed placeholder outline by the one of a GeoJSON text; the world is not changed when the text is no usable outline of India. */
	bool ApplyOutlineFile(WorldMap& World, std::string_view GeoJsonText, std::string& Error);

	/** Problems with the data, empty when it is fine: duplicate or empty ids, unknown regions, areas outside their region, latitude / longitude that does not match game x / y, rings that are no rings. */
	std::vector<std::string> ValidateWorldMap(const WorldMap& World);
}
