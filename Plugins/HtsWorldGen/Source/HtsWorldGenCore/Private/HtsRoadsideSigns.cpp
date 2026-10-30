// G1: the roadside stage's adapter to the sign stage (HtsSigns): graph v2 as its network file.
#include "HtsRoadside.h"
#include "HtsSignsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace HtsRoadside
{
	int SignsClass(const std::string& Highway)
	{
		// HtsRoadClasses.cpp's table (shortcut: duplicated as plain C++ for the engine-free core; keep the two in step)
		std::string H = Highway; const size_t L = H.find("_link"); if (L != std::string::npos) H.erase(L, 5);
		if (H == "trunk" || H == "motorway") return 0;
		if (H == "primary") return 1;
		if (H == "secondary") return 2;
		if (H == "tertiary") return 3;
		if (H == "unclassified" || H == "residential" || H == "living_street" || H == "road") return 4;
		if (H == "track" || H == "service") return 5;
		return -1;
	}

	namespace
	{
		void SnNum(std::string& O, double V) { char B[32]; std::snprintf(B, sizeof(B), "%.3f", V); O += B; }
		/** The point of road Rd at distance S along it (samples linear). */
		void SnAt(const Road& Rd, double S, double& X, double& Y, double& Z)
		{
			size_t i = 0; while (i + 2 < Rd.Smp.size() && Rd.Smp[i + 1].S < S) ++i;
			const Sample& A = Rd.Smp[i]; const Sample& B = Rd.Smp[i + 1];
			const double T = B.S > A.S ? std::clamp((S - A.S) / (B.S - A.S), 0.0, 1.0) : 0.0;
			X = A.X + T * (B.X - A.X); Y = A.Y + T * (B.Y - A.Y); Z = A.Z + T * (B.Z - A.Z);
		}
	}

	std::string SignsNetJson(const Graph& G, const std::vector<Zone>& Zones)
	{
		// every road cut where a junction arm meets it mid-way (more than 1 m from both ends)
		const size_t N = G.Roads.size();
		std::vector<std::vector<double>> Cuts(N);
		for (const Junction& J : G.Junctions)
			for (const auto& [Ri, S] : J.Arms)
				if (Ri >= 0 && static_cast<size_t>(Ri) < N && G.Roads[static_cast<size_t>(Ri)].Smp.size() >= 2)
				{
					const Road& Rd = G.Roads[static_cast<size_t>(Ri)];
					if (S > Rd.Smp.front().S + 1.0 && S < Rd.Smp.back().S - 1.0) Cuts[static_cast<size_t>(Ri)].push_back(S);
				}
		std::string O = "{\"note\": \"graph v2 as the sign stage's network (env-gap G1): game frame x east, y south, metres\", \"roads\": [";
		std::vector<std::vector<std::pair<double, int>>> Pieces(N);   // per road: (start s, uid) of each piece
		int Uid = 0; bool bFirst = true;
		for (size_t r = 0; r < N; ++r)
		{
			const Road& Rd = G.Roads[r];
			if (Rd.Smp.size() < 2) continue;
			std::vector<double>& C = Cuts[r]; std::sort(C.begin(), C.end()); C.erase(std::unique(C.begin(), C.end(), [](double A, double B) { return std::fabs(A - B) < 0.5; }), C.end());
			std::vector<double> Bounds = { Rd.Smp.front().S }; Bounds.insert(Bounds.end(), C.begin(), C.end()); Bounds.push_back(Rd.Smp.back().S);
			double Hw = 0; for (const Sample& Sm : Rd.Smp) Hw = std::max(Hw, Sm.Hw);
			for (size_t k = 0; k + 1 < Bounds.size(); ++k)
			{
				const double S0 = Bounds[k], S1 = Bounds[k + 1];
				Pieces[r].push_back({ S0, Uid });
				O += bFirst ? "\n" : ",\n"; bFirst = false;
				O += "{\"uid\": " + std::to_string(Uid) + ", \"way\": " + std::to_string(static_cast<long long>(Rd.Way)) + ", \"cls\": " + std::to_string(std::max(0, SignsClass(Rd.Highway)));
				O += ", \"width\": "; SnNum(O, 2.0 * Hw);
				O += ", \"ref\": "; HtsSigns::AppendString(O, Rd.Ref);
				if (Rd.Bridge) O += ", \"bridge\": true";
				if (Rd.Tunnel) O += ", \"tunnel\": true";
				O += ", \"pts\": [";
				double X, Y, Z; SnAt(Rd, S0, X, Y, Z);
				O += "["; SnNum(O, X); O += ", "; SnNum(O, -Y); O += ", "; SnNum(O, Z); O += "]";
				for (const Sample& Sm : Rd.Smp) if (Sm.S > S0 + 0.05 && Sm.S < S1 - 0.05) { O += ", ["; SnNum(O, Sm.X); O += ", "; SnNum(O, -Sm.Y); O += ", "; SnNum(O, Sm.Z); O += "]"; }
				SnAt(Rd, S1, X, Y, Z);
				O += ", ["; SnNum(O, X); O += ", "; SnNum(O, -Y); O += ", "; SnNum(O, Z); O += "]]}";
				++Uid;
			}
		}
		O += "\n], \"junctions\": [";
		bFirst = true;
		for (const Junction& J : G.Junctions)
		{
			std::vector<std::pair<int, int>> Arms;   // uid, side (0 start, 1 end)
			double MaxHw = 0, Z = 0;
			for (const auto& [Ri, S] : J.Arms)
			{
				if (Ri < 0 || static_cast<size_t>(Ri) >= N || Pieces[static_cast<size_t>(Ri)].empty()) continue;
				const Road& Rd = G.Roads[static_cast<size_t>(Ri)];
				const std::vector<std::pair<double, int>>& Pc = Pieces[static_cast<size_t>(Ri)];
				for (const Sample& Sm : Rd.Smp) MaxHw = std::max(MaxHw, Sm.Hw);
				double X, Y; SnAt(Rd, S, X, Y, Z);
				if (S <= Rd.Smp.front().S + 1.0) Arms.push_back({ Pc.front().second, 0 });
				else if (S >= Rd.Smp.back().S - 1.0) Arms.push_back({ Pc.back().second, 1 });
				else for (size_t k = 1; k < Pc.size(); ++k) if (std::fabs(Pc[k].first - S) < 0.5) { Arms.push_back({ Pc[k - 1].second, 1 }); Arms.push_back({ Pc[k].second, 0 }); }
			}
			if (Arms.empty()) continue;
			// the radius of the junction surface round it (its farthest outline point), else the widest arm + 3 m
			double R = MaxHw + 3.0;
			for (const Zone& Zn : Zones)
				if (Zn.Kind == "junction" && Zn.Inside(J.X, J.Y))
				{
					double Rm = 0; for (size_t i = 0; i + 1 < Zn.Xy.size(); i += 2) Rm = std::max(Rm, std::hypot(Zn.Xy[i] - J.X, Zn.Xy[i + 1] - J.Y));
					R = Rm; break;
				}
			O += bFirst ? "\n" : ",\n"; bFirst = false;
			O += "{\"node\": " + std::to_string(static_cast<long long>(J.Node)) + ", \"x\": "; SnNum(O, J.X); O += ", \"y\": "; SnNum(O, -J.Y); O += ", \"z\": "; SnNum(O, Z);
			O += ", \"r\": "; SnNum(O, R); O += ", \"core_r\": "; SnNum(O, MaxHw); O += ", \"arms\": [";
			for (size_t a = 0; a < Arms.size(); ++a) O += (a ? ", [" : "[") + std::to_string(Arms[a].first) + ", " + std::to_string(Arms[a].second) + "]";
			O += "]}";
		}
		O += "\n]}\n";
		return O;
	}
}
