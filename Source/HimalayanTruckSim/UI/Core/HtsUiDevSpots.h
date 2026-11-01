// The developer's jump menu, plain C++ (Docs/DRIVING.md, "Developer jump menu"; the game side is UI/HtsDevSpotMenu.cpp and is compiled out of Shipping): the test places of Data/Dev/dev_spots.json,
// checked, and what a pick does (move the truck on this map, or open the spot's map first and start the truck there). Game metres, x east, y south (the engine's axes), yaw in degrees (0 = +x).
// Tests: Tests/UiCore/Test_DevSpots.cpp (it also checks every spot of the project's file against the road of Data/Map/<map>/graph_v2.json).
#pragma once

// a developer tool: compiled out of Shipping (the standalone tests define no UE_BUILD_SHIPPING)
#if !defined(UE_BUILD_SHIPPING) || !UE_BUILD_SHIPPING

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace HtsUi
{
	struct DevSpot
	{
		std::string Id;       // letters, digits, _ and - (it travels in a level option and is typed in the console)
		std::string Name;     // the menu line
		std::string Map;      // the short name of the map (AlmoraRanikhet)
		double X = 0.0, Y = 0.0, YawDeg = 0.0;   // YawDeg in (-180, 180]
	};

	struct DevSpotFile
	{
		std::vector<DevSpot> Spots;                                  // in the file's order: the menu's order (the corridor start is the first)
		std::vector<std::pair<std::string, std::string>> Levels;    // map name -> the package of its level (/Game/...)
	};

	/** {"levels": {"<map>": "/Game/.../<map>"}, "spots": [{"id", "name", "map", "x", "y", "yaw"}]}. A spot or level that cannot be used is left out and named in Problems; the others stay. */
	DevSpotFile DevSpotsFromJson(std::string_view Text, std::vector<std::string>& Problems);

	/** The short name of a map from a package or object path, without the editor's play prefix: "/Game/Maps/UEDPIE_0_Kumaon.Kumaon" -> "Kumaon". */
	std::string DevMapShortName(std::string_view PackageOrName);
	/** The same map (short names, case ignored, as the engine does); an empty name matches nothing. */
	bool DevSameMap(std::string_view A, std::string_view B);
	/** The spot with this id (case ignored), or nullptr. */
	const DevSpot* FindDevSpot(const DevSpotFile& File, std::string_view Id);
	/** The package of a map's level, or "" when the file has none. */
	std::string DevLevelOf(const DevSpotFile& File, std::string_view Map);

	enum class DevJump : uint8_t
	{
		Teleport,      // the spot is on this map and the truck is there: move it
		OpenMap,       // open the spot's level with the spot as an option; the game mode starts the truck there
		Unavailable    // the spot's map has no level in the file and this is not that map
	};
	/** What a pick of the spot does, on the map CurrentMap (a package path or a short name; "" = no world) with or without a player truck. */
	DevJump DevJumpFor(const DevSpotFile& File, const DevSpot& Spot, std::string_view CurrentMap, bool bHaveTruck);
}
#endif
