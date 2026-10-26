// hero_export: turns the "route" of a drive arguments file (Data/Generated/ue_drive_args.json, made by route_build) into a one-lane file of the lane drive harness (LaneDrive.h ReadLanes), with the
// heights, drivable edges and verges of the road graph under it, so that the route the editor drives can be driven offline through the vehicle core by the same autopilot (Test_HeroRoute.cpp).
// Every route point takes the height and the edges of the nearest station segment of a road (or the nearest point of a junction connector, which has heights but no edges: the edges of the
// nearest road go on across it). The graph is read with the reader of the traffic core (Plugins/HtsTraffic/Source/HtsTrafficCore, read-only).
// Usage: hero_export <road_graph.json> <drive_args.json> <out.hln> [key]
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
	template <class T>
	void Put(std::FILE* F, const T& V) { std::fwrite(&V, sizeof(T), 1, F); }

	/** The [[x, y], ...] list after "route" in the arguments file. */
	bool ReadRoute(const std::string& Text, std::vector<double>& X, std::vector<double>& Y)
	{
		size_t P = Text.find("\"route\"");
		if (P == std::string::npos) return false;
		P = Text.find('[', P);
		if (P == std::string::npos) return false;
		++P;
		int Depth = 1;
		std::vector<double> Nums;
		while (P < Text.size() && Depth > 0)
		{
			const char C = Text[P];
			if (C == '[') { ++Depth; ++P; }
			else if (C == ']') { --Depth; ++P; }
			else if (C == '-' || C == '.' || (C >= '0' && C <= '9')) { char* End = nullptr; Nums.push_back(std::strtod(Text.c_str() + P, &End)); P = static_cast<size_t>(End - Text.c_str()); }
			else ++P;
		}
		if (Nums.size() < 4 || Nums.size() % 2 != 0) return false;
		for (size_t I = 0; I < Nums.size(); I += 2) { X.push_back(Nums[I]); Y.push_back(Nums[I + 1]); }
		return true;
	}

	struct Near
	{
		double D = 1e30, Z = 0.0, EL = 3.5, ER = 3.5, VL = 0.0, VR = 0.0, BL = 0.0, BR = 0.0, DL = 0.0, DR = 0.0;
		int Cls = 1, Structure = 0;
		double Hx = 1.0, Hy = 0.0;      // the road's direction of increasing s there
	};
}

int main(int Argc, char** Argv)
{
	if (Argc < 4) { std::printf("usage: hero_export <road_graph.json> <drive_args.json> <out.hln> [key]\n"); return 2; }
	std::ifstream In(Argv[1], std::ios::binary);
	if (!In) { std::printf("cannot read %s\n", Argv[1]); return 1; }
	const std::string Text((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Hts::RoadGraph G;
	Hts::FaultList Faults;
	Hts::LoadOptions Opt;
	Opt.bVerifyHash = false;
	Opt.bCheckConnectorEnds = false;
	if (!Hts::LoadRoadGraph(Text, G, Faults, Opt)) { std::printf("%s is not a readable road graph\n", Argv[1]); return 1; }
	std::ifstream InA(Argv[2], std::ios::binary);
	const std::string Args((std::istreambuf_iterator<char>(InA)), std::istreambuf_iterator<char>());
	std::vector<double> RX, RY;
	if (!ReadRoute(Args, RX, RY)) { std::printf("%s has no route\n", Argv[2]); return 1; }
	double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
	for (size_t I = 0; I < RX.size(); ++I) { MinX = std::min(MinX, RX[I]); MaxX = std::max(MaxX, RX[I]); MinY = std::min(MinY, RY[I]); MaxY = std::max(MaxY, RY[I]); }
	constexpr double Pad = 40.0;
	auto InBox = [&](double X, double Y) { return X > MinX - Pad && X < MaxX + Pad && Y > MinY - Pad && Y < MaxY + Pad; };

	// the roads and the connectors near the route
	std::vector<const Hts::GraphRoad*> Roads;
	for (const Hts::GraphRoad& R : G.Roads)
	{
		bool bNear = false;
		for (int I = 0; I < R.N() && !bNear; ++I) bNear = InBox(R.X[I], R.Y[I]);
		if (bNear && R.N() >= 2) Roads.push_back(&R);
	}
	struct Poly { std::vector<double> X, Y, Z; };
	// the junction pads near the route: the level makes each a flat polygon, so the ground a truck can use across a junction is the whole pad, not the width of one road
	struct JPad { double X, Y, R; };
	std::vector<JPad> Pads;
	for (const Hts::GraphJunction& J : G.Junctions) if (InBox(J.X, J.Y) && J.R > 0.5) Pads.push_back(JPad{ J.X, J.Y, J.R });
	std::vector<Poly> Conns;
	for (const Hts::GraphConnector& C : G.Connectors)
	{
		if (C.FromLane != 0 || C.ToLane != 0) continue;
		const Hts::Vec3 P0 = C.BezierPoint(0.0);
		if (!InBox(P0.X, P0.Y)) continue;
		Poly Pl;
		const int NS = std::max(2, static_cast<int>(C.Len / 1.0));
		for (int K = 0; K <= NS; ++K) { const Hts::Vec3 P = C.BezierPoint(static_cast<double>(K) / NS); Pl.X.push_back(P.X); Pl.Y.push_back(P.Y); Pl.Z.push_back(P.Z); }
		Conns.push_back(std::move(Pl));
	}

	const size_t N = RX.size();
	std::vector<float> C[13];
	for (std::vector<float>& Col : C) Col.assign(N, 0.f);
	int OnConn = 0, OnPad = 0, Far = 0, ClsOut = 1, StructOut = 0;
	double WorstD = 0.0;
	for (size_t I = 0; I < N; ++I)
	{
		const double Px = RX[I], Py = RY[I];
		Near Rd;
		for (const Hts::GraphRoad* R : Roads)
		{
			for (int K = 0; K + 1 < R->N(); ++K)
			{
				const double Ax = R->X[K], Ay = R->Y[K], Dx = R->X[K + 1] - Ax, Dy = R->Y[K + 1] - Ay;
				const double L2 = std::max(Dx * Dx + Dy * Dy, 1e-9);
				const double T = std::clamp(((Px - Ax) * Dx + (Py - Ay) * Dy) / L2, 0.0, 1.0);
				const double D = std::hypot(Px - (Ax + Dx * T), Py - (Ay + Dy * T));
				if (D >= Rd.D) continue;
				auto Lerp = [&](const std::vector<double>& V) { return V.size() > static_cast<size_t>(K + 1) ? V[K] + (V[K + 1] - V[K]) * T : 0.0; };
				auto Pick = [&](const std::vector<uint8_t>& V) { return V.size() > static_cast<size_t>(K) ? static_cast<double>(V[T < 0.5 ? K : K + 1]) : 0.0; };
				Rd.D = D; Rd.Z = Lerp(R->Z); Rd.EL = Lerp(R->El); Rd.ER = Lerp(R->Er); Rd.VL = Lerp(R->Vl); Rd.VR = Lerp(R->Vr); Rd.DL = Lerp(R->Dl); Rd.DR = Lerp(R->Dr);
				Rd.BL = Pick(R->Bl); Rd.BR = Pick(R->Br);
				Rd.Cls = R->Cls; Rd.Structure = static_cast<int>(R->Structure);
				const double Ls = std::sqrt(L2); Rd.Hx = Dx / Ls; Rd.Hy = Dy / Ls;
			}
		}
		double Z = Rd.Z, DBest = Rd.D;
		for (const Poly& Pl : Conns)
		{
			for (size_t K = 0; K + 1 < Pl.X.size(); ++K)
			{
				const double Ax = Pl.X[K], Ay = Pl.Y[K], Dx = Pl.X[K + 1] - Ax, Dy = Pl.Y[K + 1] - Ay;
				const double L2 = std::max(Dx * Dx + Dy * Dy, 1e-9);
				const double T = std::clamp(((Px - Ax) * Dx + (Py - Ay) * Dy) / L2, 0.0, 1.0);
				const double D = std::hypot(Px - (Ax + Dx * T), Py - (Ay + Dy * T));
				if (D < DBest - 0.05) { DBest = D; Z = Pl.Z[K] + (Pl.Z[K + 1] - Pl.Z[K]) * T; }
			}
		}
		if (DBest < Rd.D) ++OnConn;
		if (DBest > 1.0) ++Far;
		WorstD = std::max(WorstD, DBest);
		// the direction of travel against the road's: the left of travel is the road's left when they agree
		const size_t A = I + 1 < N ? I : I - 1;
		const double Tx = RX[A + 1] - RX[A], Ty = RY[A + 1] - RY[A];
		const bool bSame = Tx * Rd.Hx + Ty * Rd.Hy >= 0.0;
		C[0][I] = static_cast<float>(Px); C[1][I] = static_cast<float>(Py); C[2][I] = static_cast<float>(Z);
		C[3][I] = static_cast<float>(bSame ? Rd.EL : Rd.ER); C[4][I] = static_cast<float>(bSame ? Rd.ER : Rd.EL);
		C[5][I] = static_cast<float>(bSame ? Rd.VL : Rd.VR); C[6][I] = static_cast<float>(bSame ? Rd.VR : Rd.VL);
		C[7][I] = static_cast<float>(bSame ? Rd.BL : Rd.BR); C[8][I] = static_cast<float>(bSame ? Rd.BR : Rd.BL);
		C[9][I] = static_cast<float>(bSame ? Rd.DL : Rd.DR); C[10][I] = static_cast<float>(bSame ? Rd.DR : Rd.DL);
		for (const JPad& Pd : Pads)
		{
			const double Dc = std::hypot(Px - Pd.X, Py - Pd.Y);
			if (Dc >= Pd.R) continue;
			const float W = static_cast<float>(Pd.R - Dc + std::max(Rd.EL, Rd.ER));
			C[3][I] = std::max(C[3][I], W); C[4][I] = std::max(C[4][I], W);
			++OnPad;
			break;
		}
		if (I == 0) { ClsOut = Rd.Cls; StructOut = 0; }
	}
	// curvature and grade along the route
	for (size_t I = 1; I + 1 < N; ++I)
	{
		const double H0 = std::atan2(RY[I] - RY[I - 1], RX[I] - RX[I - 1]), H1 = std::atan2(RY[I + 1] - RY[I], RX[I + 1] - RX[I]);
		double D = H1 - H0;
		while (D > 3.14159265358979) D -= 6.28318530717959;
		while (D < -3.14159265358979) D += 6.28318530717959;
		const double Ds = 0.5 * (std::hypot(RX[I] - RX[I - 1], RY[I] - RY[I - 1]) + std::hypot(RX[I + 1] - RX[I], RY[I + 1] - RY[I]));
		C[11][I] = Ds > 0.05 ? static_cast<float>(-D / Ds) : 0.f;       // + = right
	}
	for (size_t I = 1; I < N; ++I)
	{
		const double Ds = std::hypot(RX[I] - RX[I - 1], RY[I] - RY[I - 1]);
		C[12][I] = Ds > 0.05 ? static_cast<float>((C[2][I] - C[2][I - 1]) / Ds) : 0.f;
	}
	if (N > 1) C[12][0] = C[12][1];

	std::FILE* F = std::fopen(Argv[3], "wb");
	if (!F) { std::printf("cannot write %s\n", Argv[3]); return 1; }
	std::fwrite("HLN1", 1, 4, F);
	Put(F, static_cast<int32_t>(1));
	Put(F, static_cast<int32_t>(900000)); Put(F, static_cast<int32_t>(ClsOut)); Put(F, static_cast<int32_t>(StructOut)); Put(F, static_cast<int32_t>(1));
	Put(F, 40.f); Put(F, 3.5f);
	const std::string Key = Argc > 4 ? Argv[4] : "HERO";
	Put(F, static_cast<int32_t>(Key.size()));
	std::fwrite(Key.data(), 1, Key.size(), F);
	Put(F, static_cast<int32_t>(N));
	for (const std::vector<float>& Col : C) std::fwrite(Col.data(), 4, N, F);
	std::fclose(F);
	double Len = 0.0, Rise = 0.0, MaxGrade = 0.0;
	for (size_t I = 1; I < N; ++I) { Len += std::hypot(RX[I] - RX[I - 1], RY[I] - RY[I - 1]); Rise += std::max(0.0, double(C[2][I] - C[2][I - 1])); MaxGrade = std::max(MaxGrade, std::fabs(double(C[12][I]))); }
	std::printf("%zu route points, %.0f m, climbs %.0f m (%.1f to %.1f), steepest station step %.0f %%; %d points nearest a connector, %d on a junction pad, %d more than 1 m from any road (worst %.1f m); %zu roads and %zu connectors near: %s\n",
		N, Len, Rise, double(C[2][0]), double(C[2][N - 1]), MaxGrade * 100.0, OnConn, OnPad, Far, WorstD, Roads.size(), Conns.size(), Argv[3]);
	return 0;
}
