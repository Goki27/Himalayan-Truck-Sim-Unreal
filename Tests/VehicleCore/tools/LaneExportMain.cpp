// lane_export: exports the driving lanes of a road_graph.json (Docs/ROAD_GRAPH_SCHEMA.md) as the compact binary file of the lane drive harness (LaneDriveMain.cpp, LaneDrive.h ReadLanes).
// Replaces the former Python exporter (the output is byte-identical); the graph is read with the reader of the traffic core (Plugins/HtsTraffic/Source/HtsTrafficCore, used read-only).
// Roads: one record per direction of every road: the centre line of the lane next to the left kerb of that direction (traffic keeps left), stations as the file has them (2-3 m apart), in the order of travel.
// Connectors (--connectors): one record per junction turn of the graph: Lead m of the lane the traffic comes on, the Bezier of the connector, Lead m of the lane it leaves on, so that the lane drive
// passes every turn the way a truck would (only turns of more than MinTurn degrees, only from lane 0 to lane 0).
// Usage: lane_export <road_graph.json> <out.hln> [max lanes, 0 = all]
//        lane_export <road_graph.json> <out.hln> --connectors [MinTurn degrees = 60] [Lead m = 30]
// File (little endian): 'HLN1', int32 lanes; per lane: int32 road uid, int32 cls, int32 structure (0 none 1 bridge 2 tunnel 3 viaduct 4 river 5 ford), int32 direction (+1 / -1), float32 speed km/h,
// float32 lane width, int32 key length + key bytes, int32 n, then 13 float32 arrays of n values: x y z eL eR vL vR bL bR dL dR curv grade
// (eL / eR: distance from the lane centre to the drivable edge on the left / right OF TRAVEL, vL / vR: usable verge beyond it, bL / bR: what lies beyond (0 open, 1 wall, 2 cut, 3 drop),
// dL / dR: drop height, curv: signed curvature in the direction of travel (+ right), grade: dz/ds in the direction of travel). Connector records have the edges only (the rest is 0).
// Connector records get the uid 1000000 + their number in the graph and the key "CONN j<junction> <from road key>><to road key>".
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "HtsGraph.h"

namespace
{
	constexpr double Pi = 3.14159265358979323846;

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

	/** Station K of a lane record from station I of a road; bFwd: the lane runs with increasing s (its left is the left of the reference frame), D: lateral offset of the lane centre (left positive). */
	void Station(LaneRec& L, int K, const Hts::GraphRoad& R, int I, bool bFwd, double D)
	{
		const double Lx = std::sin(R.Hdg[I]), Ly = -std::cos(R.Hdg[I]);       // left of the direction of increasing s
		L.C[0][K] = static_cast<float>(R.X[I] + D * Lx);
		L.C[1][K] = static_cast<float>(R.Y[I] + D * Ly);
		L.C[2][K] = static_cast<float>(R.Z[I]);
		if (bFwd)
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

	/** The stations of a road within Lead m of one end, in the order of travel towards (bToEnd) / away from that end. bEnd: 1 = the end of the road, 0 = its start. */
	std::vector<int> Stretch(const Hts::GraphRoad& R, int End, bool bArriving, double Lead)
	{
		const int N = R.N();
		std::vector<int> Idx;
		if (End == 1) { for (int I = N - 1; I >= 0 && R.S[N - 1] - R.S[I] <= Lead; --I) Idx.push_back(I); }    // from the end backwards
		else { for (int I = 0; I < N && R.S[I] - R.S[0] <= Lead; ++I) Idx.push_back(I); }                       // from the start forwards
		// Idx now runs away from the junction; arriving traffic goes the other way round
		if (bArriving) std::reverse(Idx.begin(), Idx.end());
		return Idx;
	}

	int ExportConnectors(const Hts::RoadGraph& G, std::vector<LaneRec>& Lanes, double MinTurnDeg, double Lead)
	{
		int Skipped = 0;
		for (size_t Ci = 0; Ci < G.Connectors.size(); ++Ci)
		{
			const Hts::GraphConnector& C = G.Connectors[Ci];
			if (C.FromLane != 0 || C.ToLane != 0) continue;
			const Hts::GraphRoad& From = G.Roads[static_cast<size_t>(C.FromRoad)];
			const Hts::GraphRoad& To = G.Roads[static_cast<size_t>(C.ToRoad)];
			if (From.N() < 2 || To.N() < 2) { ++Skipped; continue; }
			// the turn: the heading of the Bezier at its two ends
			const Hts::Vec3 P0 = C.BezierPoint(0.0), P1 = C.BezierPoint(0.04), P2 = C.BezierPoint(0.96), P3 = C.BezierPoint(1.0);
			double Turn = std::atan2(P3.Y - P2.Y, P3.X - P2.X) - std::atan2(P1.Y - P0.Y, P1.X - P0.X);
			while (Turn > Pi) Turn -= 2.0 * Pi;
			while (Turn < -Pi) Turn += 2.0 * Pi;
			if (std::fabs(Turn) * 180.0 / Pi < MinTurnDeg) continue;
			const bool bFromFwd = C.FromEnd == 1;      // arriving at the end of a road: on its lanes of increasing s
			const bool bToFwd = C.ToEnd == 0;          // leaving from the start of a road: on its lanes of increasing s
			const std::vector<int> A = Stretch(From, C.FromEnd, true, Lead);
			const std::vector<int> B = Stretch(To, C.ToEnd, false, Lead);
			const int NS = std::max(2, static_cast<int>(C.Len / 2.5));
			const int NA = static_cast<int>(A.size()), NB = static_cast<int>(B.size());
			const int Total = NA + (NS - 1) + NB;
			LaneRec L;
			L.Uid = static_cast<int32_t>(1000000 + Ci); L.Cls = From.Cls; L.Structure = 0; L.Dir = 1;
			L.SpeedKmh = C.VmaxKmh > 0.0 ? static_cast<float>(C.VmaxKmh) : 20.f;
			L.LaneWidth = static_cast<float>(From.LaneWidthAt(A.empty() ? 0 : A.back()));
			L.Key = "CONN j" + std::to_string(C.J) + " " + From.Key + ">" + To.Key;
			for (std::vector<float>& Col : L.C) Col.assign(Total, 0.f);
			for (int K = 0; K < NA; ++K) Station(L, K, From, A[K], bFromFwd, From.LaneCenterD(A[K], bFromFwd, C.FromLane));
			for (int K = 0; K < NB; ++K) Station(L, NA + NS - 1 + K, To, B[K], bToFwd, To.LaneCenterD(B[K], bToFwd, C.ToLane));
			// the drivable edges across the turn: from the last station before it to the first one after it
			const float EL0 = L.C[3][NA - 1], ER0 = L.C[4][NA - 1], EL1 = L.C[3][NA + NS - 1], ER1 = L.C[4][NA + NS - 1];
			for (int J = 1; J < NS; ++J)
			{
				const double T = static_cast<double>(J) / NS;
				const Hts::Vec3 P = C.BezierPoint(T);
				const int K = NA + J - 1;
				L.C[0][K] = static_cast<float>(P.X); L.C[1][K] = static_cast<float>(P.Y); L.C[2][K] = static_cast<float>(P.Z);
				L.C[3][K] = static_cast<float>(EL0 + (EL1 - EL0) * T); L.C[4][K] = static_cast<float>(ER0 + (ER1 - ER0) * T);
			}
			// the grade along the record (the harness does not use it, the reports do)
			for (int K = 1; K < Total; ++K)
			{
				const double Ds = std::hypot(static_cast<double>(L.C[0][K] - L.C[0][K - 1]), static_cast<double>(L.C[1][K] - L.C[1][K - 1]));
				L.C[12][K] = Ds > 0.05 ? static_cast<float>((L.C[2][K] - L.C[2][K - 1]) / Ds) : 0.f;
			}
			if (Total > 1) L.C[12][0] = L.C[12][1];
			Lanes.push_back(std::move(L));
		}
		return Skipped;
	}
}

int main(int Argc, char** Argv)
{
	if (Argc < 3) { std::printf("usage: lane_export <road_graph.json> <out.hln> [max lanes, 0 = all]\n       lane_export <road_graph.json> <out.hln> --connectors [MinTurn degrees = 60] [Lead m = 30]\n"); return 2; }
	const bool bConnectors = Argc > 3 && std::strcmp(Argv[3], "--connectors") == 0;
	const size_t Limit = (!bConnectors && Argc > 3) ? static_cast<size_t>(std::atoll(Argv[3])) : 0;
	const double MinTurn = bConnectors && Argc > 4 ? std::atof(Argv[4]) : 60.0, Lead = bConnectors && Argc > 5 ? std::atof(Argv[5]) : 30.0;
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
	if (bConnectors)
	{
		const int Skipped = ExportConnectors(G, Lanes, MinTurn, Lead);
		std::printf("%zu junction turns of more than %.0f degrees (%d skipped: a road end without stations)\n", Lanes.size(), MinTurn, Skipped);
	}
	else
	{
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
					Station(L, K, R, I, Dir == 1, Dir == 1 ? Hw - Lw * 0.5 : -Hw + Lw * 0.5);
				}
				L.LaneWidth = static_cast<float>(LwSum / N);
				Lanes.push_back(std::move(L));
			}
			if (Limit && Lanes.size() >= Limit) break;
		}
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
