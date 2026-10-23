// lane_export: exports the driving lanes of a road_graph.json (Docs/ROAD_GRAPH_SCHEMA.md) as the compact binary file of the lane drive harness (LaneDriveMain.cpp, LaneDrive.h ReadLanes).
// Replaces the former Python exporter (the output is byte-identical); the graph is read with the reader of the traffic core (Plugins/HtsTraffic/Source/HtsTrafficCore, used read-only).
// One record per direction of every road: the centre line of the lane next to the left kerb of that direction (traffic keeps left), stations as the file has them (2-3 m apart), in the order of travel.
// Usage: lane_export <road_graph.json> <out.hln> [max lanes, 0 = all]
// File (little endian): 'HLN1', int32 lanes; per lane: int32 road uid, int32 cls, int32 structure (0 none 1 bridge 2 tunnel 3 viaduct 4 river 5 ford), int32 direction (+1 / -1), float32 speed km/h,
// float32 lane width, int32 key length + key bytes, int32 n, then 13 float32 arrays of n values: x y z eL eR vL vR bL bR dL dR curv grade
// (eL / eR: distance from the lane centre to the drivable edge on the left / right OF TRAVEL, vL / vR: usable verge beyond it, bL / bR: what lies beyond (0 open, 1 wall, 2 cut, 3 drop),
// dL / dR: drop height, curv: signed curvature in the direction of travel (+ right), grade: dz/ds in the direction of travel).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "HtsGraph.h"

namespace
{
	struct LaneRec
	{
		int32_t Uid = 0, Cls = 0, Structure = 0, Dir = 1;
		float SpeedKmh = 50.f, LaneWidth = 3.f;
		std::string Key;
		std::vector<float> C[13];
	};

	template <class T>
	double At(const std::vector<T>& V, int I) { return I < static_cast<int>(V.size()) ? static_cast<double>(V[I]) : 0.0; }

	template <class T>
	void Put(std::FILE* F, const T& V) { std::fwrite(&V, sizeof(T), 1, F); }
}

int main(int Argc, char** Argv)
{
	if (Argc < 3) { std::printf("usage: lane_export <road_graph.json> <out.hln> [max lanes, 0 = all]\n"); return 2; }
	const size_t Limit = Argc > 3 ? static_cast<size_t>(std::atoll(Argv[3])) : 0;
	std::ifstream In(Argv[1], std::ios::binary);
	if (!In) { std::printf("cannot read %s\n", Argv[1]); return 1; }
	const std::string Text((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Hts::RoadGraph G;
	Hts::FaultList Faults;
	Hts::LoadOptions Opt;
	Opt.bVerifyHash = false;
	Opt.bCheckConnectorEnds = false;
	if (!Hts::LoadRoadGraph(Text, G, Faults, Opt)) { std::printf("%s is not a readable road graph\n", Argv[1]); return 1; }

	std::vector<LaneRec> Lanes;
	for (const Hts::GraphRoad& R : G.Roads)
	{
		const int N = R.N();
		if (N < 3) continue;
		int LF = R.LanesFwd, LB = R.LanesBwd;
		if (R.OneWay == 1) LB = 0;
		if (R.OneWay == -1) LF = 0;
		const int NL = std::max(1, LF + LB);
		for (const int Dir : { 1, -1 })
		{
			if ((Dir == 1 && LF == 0) || (Dir == -1 && LB == 0)) continue;
			LaneRec L;
			L.Uid = R.Uid; L.Cls = R.Cls; L.Structure = static_cast<int32_t>(R.Structure); L.Dir = Dir;
			L.SpeedKmh = R.SpeedKmh > 0.0 ? static_cast<float>(R.SpeedKmh) : 50.f;
			L.Key = R.Key;
			for (std::vector<float>& C : L.C) C.assign(N, 0.f);
			double LwSum = 0.0;
			for (int K = 0; K < N; ++K)
			{
				const int I = Dir == 1 ? K : N - 1 - K;                               // the stations in the order of travel
				const double Hw = R.Hw[I], Lw = 2.0 * Hw / NL;
				LwSum += Lw;
				// lane 0 next to the left edge of the direction of increasing s; the way back: the lane next to the right edge of the reference frame = the left kerb of the way back
				const double D = Dir == 1 ? Hw - Lw * 0.5 : -Hw + Lw * 0.5;
				const double Lx = std::sin(R.Hdg[I]), Ly = -std::cos(R.Hdg[I]);       // left of the direction of increasing s
				L.C[0][K] = static_cast<float>(R.X[I] + D * Lx);
				L.C[1][K] = static_cast<float>(R.Y[I] + D * Ly);
				L.C[2][K] = static_cast<float>(R.Z[I]);
				if (Dir == 1)
				{
					L.C[3][K] = static_cast<float>(At(R.El, I) - D); L.C[4][K] = static_cast<float>(At(R.Er, I) + D);
					L.C[5][K] = static_cast<float>(At(R.Vl, I)); L.C[6][K] = static_cast<float>(At(R.Vr, I));
					L.C[7][K] = static_cast<float>(At(R.Bl, I)); L.C[8][K] = static_cast<float>(At(R.Br, I));
					L.C[9][K] = static_cast<float>(At(R.Dl, I)); L.C[10][K] = static_cast<float>(At(R.Dr, I));
					L.C[11][K] = static_cast<float>(At(R.Curv, I)); L.C[12][K] = static_cast<float>(At(R.Grade, I));
				}
				else
				{
					L.C[3][K] = static_cast<float>(At(R.Er, I) + D); L.C[4][K] = static_cast<float>(At(R.El, I) - D);   // left of travel is the right of the reference frame
					L.C[5][K] = static_cast<float>(At(R.Vr, I)); L.C[6][K] = static_cast<float>(At(R.Vl, I));
					L.C[7][K] = static_cast<float>(At(R.Br, I)); L.C[8][K] = static_cast<float>(At(R.Bl, I));
					L.C[9][K] = static_cast<float>(At(R.Dr, I)); L.C[10][K] = static_cast<float>(At(R.Dl, I));
					L.C[11][K] = static_cast<float>(-At(R.Curv, I)); L.C[12][K] = static_cast<float>(-At(R.Grade, I));
				}
			}
			L.LaneWidth = static_cast<float>(LwSum / N);
			Lanes.push_back(std::move(L));
		}
		if (Limit && Lanes.size() >= Limit) break;
	}

	std::FILE* F = std::fopen(Argv[2], "wb");
	if (!F) { std::printf("cannot write %s\n", Argv[2]); return 1; }
	std::fwrite("HLN1", 1, 4, F);
	Put<int32_t>(F, static_cast<int32_t>(Lanes.size()));
	size_t Stations = 0;
	for (const LaneRec& L : Lanes)
	{
		Put<int32_t>(F, L.Uid); Put<int32_t>(F, L.Cls); Put<int32_t>(F, L.Structure); Put<int32_t>(F, L.Dir);
		Put<float>(F, L.SpeedKmh); Put<float>(F, L.LaneWidth);
		Put<int32_t>(F, static_cast<int32_t>(L.Key.size()));
		if (!L.Key.empty()) std::fwrite(L.Key.data(), 1, L.Key.size(), F);
		Put<int32_t>(F, static_cast<int32_t>(L.C[0].size()));
		for (const std::vector<float>& C : L.C) std::fwrite(C.data(), sizeof(float), C.size(), F);
		Stations += L.C[0].size();
	}
	std::fclose(F);
	std::printf("wrote %s: %zu lanes, %zu stations\n", Argv[2], Lanes.size(), Stations);
	return 0;
}
