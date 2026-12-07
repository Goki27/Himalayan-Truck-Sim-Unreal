// Fixtures placed at runtime from data (Data/Map/<Map>/fixtures.json): the fuel stations of the kit (Data/Fuel/fuel_kit.json variants) and the breakable props (Data/Destruct).
// Pure C++: reading the files and the maths of a station's pieces from the kit frame (x along the island row, +y toward the road, Unreal mirrors y: engine local = (x, -y, z), yaw = -yaw)
// to the world (game metres, x east, y south, yaw degrees as in Unreal).
#pragma once

#include <array>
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
		double FillM = 0, PadX = 0, PadY = 0;  // fuel: the deepest drop under the pad and the pad's size (0: stands on level ground)
		std::vector<std::array<double, 6>> Drive;   // fuel: the driveway as rows from the road's edge (x y z) to the pad's front (x y z), in order along the front
	};

	struct Placed { std::string Mesh; double X = 0, Y = 0, Z = 0, Yaw = 0, Sx = 1, Sy = 1, Sz = 1, Pitch = 0; };

	bool LoadKit(const std::string& Text, Kit& Out, std::string& Problem);
	bool LoadSites(const std::string& Text, std::vector<Site>& Out, std::string& Problem);
	/** An instance file of a placement stage: {mesh: rows of x y z yaw sx sy sz [pitch]} in game metres (the toll plaza). */	
	bool LoadInstances(const std::string& Text, std::vector<Placed>& Out, std::string& Problem);
	/** The stone retaining wall round a station whose pad stands over a drop; empty on level ground or for unusable numbers. */
	std::vector<Placed> Platform(const Site& S);
	struct Ramp { std::vector<double> Pos, Uv; std::vector<int> Index; };   // x y z per vertex (game metres), u v, triangles wound for Unreal
	/** The concrete ramp from the road to the pad with its side skirts; empty when the rows are unusable. */
	Ramp Driveway(const Site& S);
	struct Light { double X = 0, Y = 0, Z = 0, Lumens = 0; };
	/** The lights of a station at night, shining down: two under each canopy bay, one in each lamp post's head. */
	std::vector<Light> NightLights(const Site& S, const std::vector<KitPiece>& Pieces);
	struct Area { double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0; };
	/** The ground that must stay free of grass: pad and driveway, grown by the margin. */
	Area Cleared(const Site& S, double MarginM);
	/** True on the pad or the driveway: nothing of the roadside furniture may stand there. */
	bool OnForecourt(const Site& S, double X, double Y);
	/** The pieces of a station in the world. */
	std::vector<Placed> Layout(const Site& S, const std::vector<KitPiece>& Pieces);
}
