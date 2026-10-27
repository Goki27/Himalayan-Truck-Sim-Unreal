// Real road distances between places from the generated road network, plain C++ (Docs/UI_SYSTEM.md, section jobs). The tool Debug_BuildRoutes of Tests/UiCore reads Data/Generated/<region>/road_graph.json (the file the traffic system reads, Docs/ROAD_GRAPH_SCHEMA.md),
// puts every freight place on the nearest road point, runs a shortest-path search over the junctions and writes Data/Jobs/routes.json: the kilometres (real: the map is 1:19), the climb and the descent (real metres: the heights are 1:10) and the steepest grade of each pair of places that the roads join.
// Shortcuts (marked): roads are taken as two-way (one-way roads are ignored), the steepest grade is the steepest of the whole roads on the way, not of the part driven.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Jobs/Core/HtsJobsData.h"

namespace HtsJobs
{
	struct RoadGraph
	{
		struct Road
		{
			int FromJ = -1, ToJ = -1;
			int Cls = 4;                         // road class of the road graph: 0 trunk (NH) .. 4 minor (the atlas draws 0 to 2)
			std::vector<double> S, X, Y, Z;      // game metres along the road, position and height of each station
			std::vector<double> CumUp, CumDown;  // game metres of climb and descent from the start of the road to each station
			double MaxGrade = 0.0;               // steepest |dz/ds| of the road in the game's units
		};
		std::vector<Road> Roads;
		int Junctions = 0;
	};

	/** Reads the roads of a road_graph.json (the lengths of the arrays, the junction indices and the numbers are checked; a fault gives false with a message, never a crash). Only what the router needs is read. */
	bool LoadRoadGraph(std::string_view Text, RoadGraph& Out, std::string& Error);

	struct Snap
	{
		int Road = -1;
		int Station = -1;
		double DistM = 1e18;   // game metres from the point to the station
		bool IsValid() const { return Road >= 0; }
	};

	/** The road station nearest to a point (game metres), at most MaxDistM away; an invalid Snap when there is none. */
	Snap SnapToRoad(const RoadGraph& G, double X, double Y, double MaxDistM);

	struct PathCost
	{
		bool bFound = false;
		double LengthM = 0.0, UpM = 0.0, DownM = 0.0, MaxGrade = 0.0;   // game units
	};

	/** The shortest road path from one road point to each of the others (a target that cannot be reached has bFound false). One search for all targets. */
	std::vector<PathCost> ShortestPaths(const RoadGraph& G, const Snap& From, const std::vector<Snap>& To);

	/** A path in game units as a route between two places in real units: kilometres = game metres x h_scale / 1000, metres of climb = game metres x v_scale, the grade in percent of the real slope. */
	Route ToRealRoute(const std::string& A, const std::string& B, const PathCost& P, double HScale, double VScale);
}
