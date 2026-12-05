// Data model of the world map (Data/World/world_map.json): the outline of India and its neighbours, the cities, the playable regions (the 309 km landscape squares of Data/Regions/regions.json) and the start areas
// (a town of a region with the spot on a real road where the career begins), plus the loaders and the data checks. No Unreal types: the game, the editor tools and the standalone tests (Tests/WorldCore) load the files with the same code.
// Order of every latitude / longitude pair in this file format: objects {"lat", "lon"} everywhere; GeoJSON files have their own [lon, lat].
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
		std::string Drive;              // one line for the pin: what you drive there
		std::string Region;             // region id
		std::string Unlock;             // rule id of progress_rules.json
		LatLon Pos;                     // the town: where the pin stands
		double X = 0.0, Y = 0.0, Z = 0.0;   // game metres (x east, y south, z up): the spawn spot in the lane of a road in or at the town
		double YawDeg = 0.0;            // heading: 0 = east (+x), positive turns towards +y (south)
		int64_t RoadUid = -1;           // the road of the network (net_prepared.json of the run in Network) the spot lies on
		std::string RoadClass, RoadRef, Network;
		std::string Spot;               // "flat", "town" or "hill": how level and straight the tests expect the stretch of road around the spot to be
		double HScale = 0.0, VScale = 0.0;   // R1 (31 Oct 2026): the compression of the MAP the spot lies on (the Kumaon 1:19 network: 19 / 10), 0 = the world's; FrameOf reads the spot with it
		bool bPin = true;               // R1d: drawn as a pin on the world map; false = a variant of a pinned town's start (the 1:1 corridor's Almora beside the Kumaon one): listed, not pinned
		std::string Map;                // the level of this start when it is not the region's (the 1:1 corridor), empty = the region's
		double FrameLat = 0.0, FrameLon = 0.0;   // R1d: the map's game origin when it is not the region's centre (the 1:1 corridor map: its grid origin), 0 = the region's
	};

	/** The land of a country around India, drawn faint for orientation (its lines are the ones of the Natural Earth India point-of-view file). */
	struct CountryPolygons
	{
		std::string Name;
		std::vector<Polygon> Polys;
	};

	/** The view the map opens with: the middle of the start areas of this region, this many times as close as the view of the whole of India. */
	struct HomeView
	{
		std::string Region;
		double Zoom = 1.0;
	};

	/** A start spot has to be in or at its town: no farther than this (real km) from the pin. */
	constexpr double MaxSpawnFromPinKm = 6.0;

	struct WorldMap
	{
		std::string OutlineSource;      // where the outline comes from
		std::string OutlineFile;        // project-relative GeoJSON with India and its neighbours (a cut of the Natural Earth India point-of-view file)
		std::string OutlineCountry = "India";
		std::string OutlineCredit;      // shown on the map: "Made with Natural Earth"
		std::vector<std::string> NeighbourNames;
		std::vector<std::string> Credits;
		HomeView Home;
		Lcc Projection;
		std::vector<Polygon> Outline;               // India (LoadOutline)
		std::vector<CountryPolygons> Neighbours;    // the countries of NeighbourNames (LoadOutline)
		std::vector<City> Cities;
		std::vector<Region> Regions;
		std::vector<StartArea> Areas;

		/** Index of the region / area with this id, or -1. */
	/** The frame a start area's spot is read with: its region's centre and half extent, the area's own scales when it names them (a Kumaon 1:19 spot in a 1:1 world). */
	RegionFrame FrameOf(const StartArea& A) const;
		int FindRegion(std::string_view Id) const;
		int FindArea(std::string_view Id) const;
		/** The level package a start area is driven on, empty for an unknown area. */
		std::string LevelOf(std::string_view AreaId) const;
		/** The region whose frame the level is in for a career started at SelectedArea, -1 for any other level: another level's coordinates are another frame. */
		int RegionOfLevel(std::string_view Package, std::string_view SelectedArea) const;
		/** The saved position was taken on the level of the chosen start (old saves carry no level: the region's). */
		bool LastPositionFits(const struct ProgressState& P) const;
	};

	/** world_map.json (without the outline polygons: LoadOutline reads those). False with Error (every problem found, one per line) when the file is unusable. */
	bool LoadWorldMap(std::string_view Text, WorldMap& Out, std::string& Error);

	/**
	 * The polygons of the named countries of a GeoJSON FeatureCollection (Natural Earth: the feature whose property ADMIN, or else NAME, is the name; a Polygon or a MultiPolygon). Rings are [lon, lat] as GeoJSON has them.
	 * False when a name is not in the file or a polygon cannot be read.
	 */
	bool LoadGeoJsonCountries(std::string_view Text, const std::vector<std::string>& Names, std::vector<CountryPolygons>& Out, std::string& Error);

	/** Reads India (OutlineCountry) and its neighbours (NeighbourNames) from the GeoJSON text of OutlineFile into the world; the world is not changed when the text is no usable outline of India. */
	bool LoadOutline(WorldMap& World, std::string_view GeoJsonText, std::string& Error);

	/** Problems with the data, empty when it is fine: duplicate or empty ids, unknown regions, a pin or a spot outside its region, a spot far from its town, rings that are no rings (the outline is checked by ValidateOutline). */
	std::vector<std::string> ValidateWorldMap(const WorldMap& World);
	/** Problems with the outline: no polygon, a ring of fewer than three points, points outside the globe, a land that does not look like India. */
	std::vector<std::string> ValidateOutline(const WorldMap& World);
}
