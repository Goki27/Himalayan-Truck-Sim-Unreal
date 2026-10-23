// route_build: a driving route between two points of a road_graph.json as the "route" of Data/Generated/ue_drive_args.json (the editor's hands-free drive) - replaces the Python route builder of the scratch folder.
// The graph is read with the reader of the traffic core (Plugins/HtsTraffic/Source/HtsTrafficCore, read-only); the search is tools/RouteBuild.h (tested by Test_Route.cpp).
// Usage: route_build <road_graph.json> <x0> <y0> <x1> <y1> <out.json> [route speed m/s = 12] [log file] [max snap m = 60]
//   x, y in game metres. The start pose (x, y, yaw) of the output is the first point and the direction of the first segment, so the drive starts on the route.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "HtsGraph.h"
#include "RouteBuild.h"

int main(int Argc, char** Argv)
{
	if (Argc < 7) { std::printf("usage: route_build <road_graph.json> <x0> <y0> <x1> <y1> <out.json> [speed m/s] [log file] [max snap m]\n"); return 2; }
	std::ifstream In(Argv[1], std::ios::binary);
	if (!In) { std::printf("cannot read %s\n", Argv[1]); return 1; }
	const std::string Text((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Hts::RoadGraph G;
	Hts::FaultList Faults;
	Hts::LoadOptions Opt;
	Opt.bVerifyHash = false;
	Opt.bCheckConnectorEnds = false;
	if (!Hts::LoadRoadGraph(Text, G, Faults, Opt)) { std::printf("%s is not a readable road graph\n", Argv[1]); return 1; }

	std::vector<RouteBuild::RoadLite> Roads;
	for (const Hts::GraphRoad& R : G.Roads)
	{
		if (R.N() < 2) continue;
		RouteBuild::RoadLite L;
		L.Uid = R.Uid; L.FromJ = R.FromJ; L.ToJ = R.ToJ; L.X = R.X; L.Y = R.Y;
		Roads.push_back(std::move(L));
	}
	// the junction turns (lane 0 to lane 0 of each connector, the curve every 2.5 m): the roads stop at the edge of a junction pad, the route crosses it on the connector
	std::vector<RouteBuild::ConnLite> Conns;
	for (const Hts::GraphConnector& C : G.Connectors)
	{
		if (C.FromLane != 0 || C.ToLane != 0 || C.FromRoad < 0 || C.ToRoad < 0) continue;
		RouteBuild::ConnLite L;
		L.FromUid = G.Roads[static_cast<size_t>(C.FromRoad)].Uid; L.FromEnd = C.FromEnd; L.ToUid = G.Roads[static_cast<size_t>(C.ToRoad)].Uid; L.ToEnd = C.ToEnd;
		const int NS = std::max(2, static_cast<int>(C.Len / 2.5));
		for (int K = 0; K <= NS; ++K) { const Hts::Vec3 P = C.BezierPoint(static_cast<double>(K) / NS); L.X.push_back(P.X); L.Y.push_back(P.Y); }
		Conns.push_back(std::move(L));
	}
	const double Speed = Argc > 7 ? std::atof(Argv[7]) : 12.0;
	const std::string Log = Argc > 8 ? Argv[8] : "";
	const double MaxSnap = Argc > 9 ? std::atof(Argv[9]) : 60.0;
	const RouteBuild::RouteResult R = RouteBuild::BuildRoute(Roads, std::atof(Argv[2]), std::atof(Argv[3]), std::atof(Argv[4]), std::atof(Argv[5]), MaxSnap, Conns);
	if (!R.bOk) { std::printf("no route (the start or the end is more than %.0f m from a road, or they lie on separate islands)\n", MaxSnap); return 1; }
	const double Yaw = R.X.size() > 1 ? std::atan2(R.Y[1] - R.Y[0], R.X[1] - R.X[0]) * 180.0 / 3.14159265358979323846 : 0.0;
	std::FILE* F = std::fopen(Argv[6], "wb");
	if (!F) { std::printf("cannot write %s\n", Argv[6]); return 1; }
	std::fprintf(F, "{\"x\": %.2f, \"y\": %.2f, \"yaw\": %.1f, \"cargo\": 0.0, \"route\": [", R.X[0], R.Y[0], Yaw);
	for (size_t I = 0; I < R.X.size(); ++I) std::fprintf(F, "%s[%.2f, %.2f]", I ? ", " : "", R.X[I], R.Y[I]);
	std::fprintf(F, "], \"route_speed\": %.1f, \"route_max_s\": 900.0", Speed);
	if (!Log.empty()) std::fprintf(F, ", \"log\": \"%s\"", Log.c_str());
	std::fprintf(F, ", \"driveline\": \"slip\"}");
	std::fclose(F);
	std::printf("%zu connectors; route %.0f m through %zu roads, %zu points, start snapped %.1f m, end snapped %.1f m: %s\n", Conns.size(), R.Length, R.Uids.size(), R.X.size(), R.SnapStart, R.SnapEnd, Argv[6]);
	return 0;
}
