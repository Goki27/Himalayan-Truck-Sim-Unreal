// minimap_build: the compact road file of the mini map (Data/Map/minimap_roads.bin) from a road_graph.json. Every road of the graph is thinned (Douglas-Peucker, 1.5 m) and written with its class,
// width, junctions and length, so that the game reads one small file at run time (Vehicle/Core/HtsVehMiniMap.h) and needs neither the 185 MB graph nor an editor tool. The graph reader is the
// traffic core's (Plugins/HtsTraffic/Source/HtsTrafficCore, read-only).
// Usage: minimap_build <road_graph.json> <out.bin> [tolerance m = 1.5] [max class = 5]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "HtsGraph.h"
#include "Vehicle/Core/HtsVehMiniMap.h"

int main(int Argc, char** Argv)
{
	if (Argc < 3) { std::printf("usage: minimap_build <road_graph.json> <out.bin> [tolerance m] [max class]\n"); return 2; }
	const double Tol = Argc > 3 ? std::atof(Argv[3]) : 1.5;
	const int MaxCls = Argc > 4 ? std::atoi(Argv[4]) : 5;
	std::ifstream In(Argv[1], std::ios::binary);
	if (!In) { std::printf("cannot read %s\n", Argv[1]); return 1; }
	const std::string Text((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Hts::RoadGraph G;
	Hts::FaultList Faults;
	Hts::LoadOptions Opt;
	Opt.bVerifyHash = false;
	Opt.bCheckConnectorEnds = false;
	if (!Hts::LoadRoadGraph(Text, G, Faults, Opt)) { std::printf("%s is not a readable road graph\n", Argv[1]); return 1; }

	HtsVeh::MiniMap::Data D;
	size_t PointsIn = 0, PointsOut = 0;
	for (const Hts::GraphRoad& R : G.Roads)
	{
		if (R.N() < 2 || R.Cls > MaxCls) continue;
		std::vector<HtsVeh::Cluster::P2> Pts;
		Pts.reserve(static_cast<size_t>(R.N()));
		for (int I = 0; I < R.N(); ++I) Pts.push_back(HtsVeh::Cluster::P2{ R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)] });
		const std::vector<size_t> Keep = HtsVeh::MiniMap::Simplify(Pts, Tol);
		if (Keep.size() < 2) continue;
		HtsVeh::MiniMap::Road M;
		M.Cls = static_cast<uint8_t>(std::min(R.Cls, 255));
		M.WidthM = static_cast<uint8_t>(std::min(255.0, std::max(1.0, std::round(R.Width))));
		M.FromJ = R.FromJ; M.ToJ = R.ToJ;
		M.LengthM = static_cast<float>(R.Length());
		for (size_t K : Keep) { M.X.push_back(static_cast<float>(Pts[K].X)); M.Y.push_back(static_cast<float>(Pts[K].Y)); }
		PointsIn += Pts.size(); PointsOut += Keep.size();
		D.Roads.push_back(std::move(M));
	}
	const std::string Bytes = HtsVeh::MiniMap::Serialize(D);
	std::FILE* F = std::fopen(Argv[2], "wb");
	if (!F) { std::printf("cannot write %s\n", Argv[2]); return 1; }
	std::fwrite(Bytes.data(), 1, Bytes.size(), F);
	std::fclose(F);
	// read it back the way the game does
	HtsVeh::MiniMap::Data Back; std::string Err;
	if (!HtsVeh::MiniMap::Parse(reinterpret_cast<const unsigned char*>(Bytes.data()), Bytes.size(), Back, Err)) { std::printf("the file written does not read back: %s\n", Err.c_str()); return 1; }
	int Count[8] = {};
	for (const HtsVeh::MiniMap::Road& R : Back.Roads) ++Count[std::min<int>(R.Cls, 7)];
	std::printf("%zu roads (of %zu), %zu points of %zu (%.0f %%), %.1f MB; per class NH %d SH %d MDR %d ODR %d VIL %d TRK %d\n", Back.Roads.size(), G.Roads.size(), PointsOut, PointsIn,
		PointsIn ? 100.0 * PointsOut / PointsIn : 0.0, Bytes.size() / 1048576.0, Count[0], Count[1], Count[2], Count[3], Count[4], Count[5]);
	return 0;
}
