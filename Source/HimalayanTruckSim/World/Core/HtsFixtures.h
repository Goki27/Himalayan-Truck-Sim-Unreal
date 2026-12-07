// Fixtures placed at runtime from data (Data/Map/<Map>/fixtures.json): the fuel stations of the kit (Data/Fuel/fuel_kit.json variants) and the breakable props (Data/Destruct).
// Pure C++: reading the files and the maths of a station's pieces from the kit frame (x along the island row, +y toward the road, Unreal mirrors y: engine local = (x, -y, z), yaw = -yaw)
// to the world (game metres, x east, y south, yaw degrees as in Unreal).
#pragma once

#include <map>
#include <string>
#include <vector>

namespace HtsFixtures
{
	struct KitPiece { std::string Mesh; double X = 0, Y = 0, Z = 0, Yaw = 0; };
	using Kit = std::map<std::string, std::vector<KitPiece>>;   // variant -> pieces

	struct Site
	{
		std::string Kind;      // "fuel" | "prop"
		std::string Id, Name;
		std::string Group;     // sites of one group are alternatives: the first that fits is placed, the rest dropped
		std::string Variant;   // fuel: a kit variant; prop: the props.json id
		double X = 0, Y = 0, Z = 0, Yaw = 0;   // game metres / degrees; Z in metres above sea level
		double RoadDistM = 0, GapM = 0;        // fuel: origin to the road's centre line, pad front edge to the road's verge (checked by the tests)
		double Frontm = 0;
	};

	struct Placed { std::string Mesh; double X = 0, Y = 0, Z = 0, Yaw = 0, Sx = 1, Sy = 1, Sz = 1, Pitch = 0; };

	bool LoadKit(const std::string& Text, Kit& Out, std::string& Problem);
	bool LoadSites(const std::string& Text, std::vector<Site>& Out, std::string& Problem);
	/** An instance file of a placement stage: {mesh: rows of x y z yaw sx sy sz [pitch]} in game metres (the toll plaza). */	
	bool LoadInstances(const std::string& Text, std::vector<Placed>& Out, std::string& Problem);
	/** The pieces of a station in the world. */
	std::vector<Placed> Layout(const Site& S, const std::vector<KitPiece>& Pieces);
}
