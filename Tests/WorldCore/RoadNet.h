#pragma once

// The prepared road network of a generator run (net_prepared.json: roads {uid, cls, width, pts [[x, y, z] ...]} and junctions {x, y, z, r, arms}, game metres, x east, y south, z up)
// as the tests need it: which road lies where, which roads form one network (the main component), and whether a stretch of road is a fair place to put a truck down.
// Used by the start area tests and by the Debug_PickStart finder. Not part of the game.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#include "World/Core/HtsWorldGeo.h"
#include "World/Core/HtsWorldJson.h"

namespace HtsWorldTest
{
	using HtsWorld::Vec2;

	inline const char* ClassName(int Cls)
	{
		static const char* Names[] = { "NH", "SH", "MDR", "ODR", "VIL", "TRK" };
		return Cls >= 0 && Cls < 6 ? Names[Cls] : "?";
	}

	struct Pt
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
	};

	struct NetRoad
	{
		int64_t Uid = -1;
		int Cls = 0;
		double Width = 0.0;
		bool bDual = false, bBridge = false, bTunnel = false, bRoundabout = false;
		std::string Ref;
		std::vector<Pt> P;
		std::vector<double> S;   // distance along the road at every point (game metres)
		double Length() const { return S.empty() ? 0.0 : S.back(); }
		/** Distance of the middle of the lane a truck keeps (India drives on the left) to the left of the road's centre line when it travels along the road: the outer lane of a dual carriageway, one lane of a two-way road. Same rule as the gantry tool. */
		double LaneOffset() const { return (bDual ? 0.375 : 0.25) * Width; }
	};

	struct NetJunction
	{
		double X = 0.0, Y = 0.0, Z = 0.0, R = 0.0;   // centre and pad radius
		std::vector<int64_t> Arms;                   // uids of the roads that meet here
	};

	/** A point on a road: the road, the distance along it, the point, its heading (unit vector) and height. */
	struct OnRoad
	{
		int Road = -1;
		double S = 0.0;
		Vec2 At;
		Vec2 Dir;
		double Z = 0.0;
		double Dist = 1e300;   // distance of the query point to At
	};

	class RoadNet
	{
	public:
		std::vector<NetRoad> Roads;
		std::vector<NetJunction> Junctions;
		std::unordered_map<int64_t, int> ByUid;
		std::vector<int> Comp;        // per road: component number
		std::vector<double> CompKm;   // per component: game kilometres of road
		int Main = -1;                // the component with the most road

		bool Load(const std::string& Text, std::string& Error)
		{
			HtsWorld::Json J;
			if (!HtsWorld::ParseJson(Text, J, Error)) return false;
			const HtsWorld::Json* R = J.Find("roads");
			const HtsWorld::Json* Jn = J.Find("junctions");
			if (!R || !Jn)
			{
				Error = "no roads or junctions in the network file";
				return false;
			}
			Roads.reserve(R->Items.size());
			for (const HtsWorld::Json& Item : R->Items)
			{
				NetRoad Road;
				Road.Uid = static_cast<int64_t>(Item.NumberOr("uid", -1));
				Road.Cls = static_cast<int>(Item.NumberOr("cls", 0));
				Road.Width = Item.NumberOr("width", 0.0);
				Road.bDual = Item.BoolOr("dual", false);
				Road.bBridge = Item.BoolOr("bridge", false);
				Road.bTunnel = Item.BoolOr("tunnel", false);
				Road.bRoundabout = Item.BoolOr("roundabout", false);
				Road.Ref = Item.StringOr("ref");
				const HtsWorld::Json* Pts = Item.Find("pts");
				if (!Pts || Pts->Items.size() < 2) continue;
				double Run = 0.0;
				for (const HtsWorld::Json& Pj : Pts->Items)
				{
					Pt P{ Pj.NumberAt(0), Pj.NumberAt(1), Pj.NumberAt(2) };
					if (!Road.P.empty()) Run += std::hypot(P.X - Road.P.back().X, P.Y - Road.P.back().Y);
					Road.P.push_back(P);
					Road.S.push_back(Run);
				}
				ByUid[Road.Uid] = static_cast<int>(Roads.size());
				Roads.push_back(std::move(Road));
			}
			for (const HtsWorld::Json& Item : Jn->Items)
			{
				NetJunction Junction;
				Junction.X = Item.NumberOr("x", 0.0);
				Junction.Y = Item.NumberOr("y", 0.0);
				Junction.Z = Item.NumberOr("z", 0.0);
				Junction.R = Item.NumberOr("r", 0.0);
				if (const HtsWorld::Json* Arms = Item.Find("arms"))
					for (const HtsWorld::Json& A : Arms->Items) Junction.Arms.push_back(static_cast<int64_t>(A.NumberAt(0, -1)));
				Junctions.push_back(std::move(Junction));
			}
			BuildComponents();
			BuildGrids();
			return !Roads.empty();
		}

		/** The road point nearest to (X, Y) within MaxDist, Road = -1 when there is none. */
		OnRoad Nearest(double X, double Y, double MaxDist) const
		{
			OnRoad Best;
			const int Reach = static_cast<int>(std::ceil(MaxDist / Cell));
			const int Cx = Cell0(X), Cy = Cell0(Y);
			for (int Dy = -Reach; Dy <= Reach; ++Dy)
				for (int Dx = -Reach; Dx <= Reach; ++Dx)
				{
					const auto It = SegGrid.find(Key(Cx + Dx, Cy + Dy));
					if (It == SegGrid.end()) continue;
					for (const uint64_t Packed : It->second)
					{
						const int Ri = static_cast<int>(Packed >> 32), Si = static_cast<int>(Packed & 0xFFFFFFFFu);
						const OnRoad O = Project(Ri, Si, X, Y);
						if (O.Dist < Best.Dist && O.Dist <= MaxDist) Best = O;
					}
				}
			return Best;
		}

		/** Distance from (X, Y) to the nearest road other than the one given (road index) and to the nearest junction pad edge (centre distance minus its radius). */
		double NearestOtherRoad(double X, double Y, int Skip, double MaxDist) const
		{
			double Best = 1e300;
			const int Reach = static_cast<int>(std::ceil(MaxDist / Cell));
			const int Cx = Cell0(X), Cy = Cell0(Y);
			for (int Dy = -Reach; Dy <= Reach; ++Dy)
				for (int Dx = -Reach; Dx <= Reach; ++Dx)
				{
					const auto It = SegGrid.find(Key(Cx + Dx, Cy + Dy));
					if (It == SegGrid.end()) continue;
					for (const uint64_t Packed : It->second)
					{
						const int Ri = static_cast<int>(Packed >> 32), Si = static_cast<int>(Packed & 0xFFFFFFFFu);
						if (Ri == Skip) continue;
						Best = std::min(Best, Project(Ri, Si, X, Y).Dist);
					}
				}
			return Best;
		}

		double NearestJunctionEdge(double X, double Y, double MaxDist) const
		{
			double Best = 1e300;
			const int Reach = static_cast<int>(std::ceil((MaxDist + 80.0) / Cell));   // pads are up to 80 m in radius
			const int Cx = Cell0(X), Cy = Cell0(Y);
			for (int Dy = -Reach; Dy <= Reach; ++Dy)
				for (int Dx = -Reach; Dx <= Reach; ++Dx)
				{
					const auto It = JunGrid.find(Key(Cx + Dx, Cy + Dy));
					if (It == JunGrid.end()) continue;
					for (const int Ji : It->second)
					{
						const NetJunction& J = Junctions[static_cast<size_t>(Ji)];
						Best = std::min(Best, std::hypot(J.X - X, J.Y - Y) - J.R);
					}
				}
			return Best;
		}

		/** Point at distance S along road Ri (clamped to the road). */
		OnRoad At(int Ri, double S) const
		{
			const NetRoad& R = Roads[static_cast<size_t>(Ri)];
			OnRoad O;
			O.Road = Ri;
			S = std::clamp(S, 0.0, R.Length());
			size_t I = static_cast<size_t>(std::upper_bound(R.S.begin(), R.S.end(), S) - R.S.begin());
			I = std::clamp<size_t>(I, 1, R.P.size() - 1);
			const Pt& A = R.P[I - 1];
			const Pt& B = R.P[I];
			const double L = R.S[I] - R.S[I - 1];
			const double T = L > 1e-9 ? (S - R.S[I - 1]) / L : 0.0;
			O.S = S;
			O.At = Vec2(A.X + (B.X - A.X) * T, A.Y + (B.Y - A.Y) * T);
			O.Z = A.Z + (B.Z - A.Z) * T;
			O.Dir = L > 1e-9 ? Vec2((B.X - A.X) / L, (B.Y - A.Y) / L) : Vec2(1, 0);
			return O;
		}

	private:
		static constexpr double Cell = 64.0;
		static int Cell0(double V) { return static_cast<int>(std::floor(V / Cell)); }
		static int64_t Key(int Cx, int Cy) { return (static_cast<int64_t>(Cx) + 100000) * 400000 + (static_cast<int64_t>(Cy) + 100000); }

		OnRoad Project(int Ri, int Si, double X, double Y) const
		{
			const NetRoad& R = Roads[static_cast<size_t>(Ri)];
			const Pt& A = R.P[static_cast<size_t>(Si)];
			const Pt& B = R.P[static_cast<size_t>(Si) + 1];
			const double Dx = B.X - A.X, Dy = B.Y - A.Y;
			const double L2 = Dx * Dx + Dy * Dy;
			double T = L2 > 1e-12 ? ((X - A.X) * Dx + (Y - A.Y) * Dy) / L2 : 0.0;
			T = std::clamp(T, 0.0, 1.0);
			OnRoad O;
			O.Road = Ri;
			const double L = std::sqrt(L2);
			O.S = R.S[static_cast<size_t>(Si)] + L * T;
			O.At = Vec2(A.X + Dx * T, A.Y + Dy * T);
			O.Z = A.Z + (B.Z - A.Z) * T;
			O.Dir = L > 1e-9 ? Vec2(Dx / L, Dy / L) : Vec2(1, 0);
			O.Dist = std::hypot(O.At.X - X, O.At.Y - Y);
			return O;
		}

		void BuildGrids()
		{
			for (size_t Ri = 0; Ri < Roads.size(); ++Ri)
			{
				const NetRoad& R = Roads[Ri];
				for (size_t Si = 0; Si + 1 < R.P.size(); ++Si)
				{
					const int X0 = Cell0(std::min(R.P[Si].X, R.P[Si + 1].X)), X1 = Cell0(std::max(R.P[Si].X, R.P[Si + 1].X));
					const int Y0 = Cell0(std::min(R.P[Si].Y, R.P[Si + 1].Y)), Y1 = Cell0(std::max(R.P[Si].Y, R.P[Si + 1].Y));
					for (int Cy = Y0; Cy <= Y1; ++Cy)
						for (int Cx = X0; Cx <= X1; ++Cx) SegGrid[Key(Cx, Cy)].push_back((static_cast<uint64_t>(Ri) << 32) | static_cast<uint64_t>(Si));
				}
			}
			for (size_t Ji = 0; Ji < Junctions.size(); ++Ji) JunGrid[Key(Cell0(Junctions[Ji].X), Cell0(Junctions[Ji].Y))].push_back(static_cast<int>(Ji));
		}

		/** Roads that meet in one junction are one network (the rule of Tools/region/connectivity.py). */
		void BuildComponents()
		{
			std::vector<int> Parent(Roads.size());
			for (size_t I = 0; I < Parent.size(); ++I) Parent[I] = static_cast<int>(I);
			auto Find = [&](int A) {
				while (Parent[static_cast<size_t>(A)] != A)
				{
					Parent[static_cast<size_t>(A)] = Parent[static_cast<size_t>(Parent[static_cast<size_t>(A)])];
					A = Parent[static_cast<size_t>(A)];
				}
				return A;
			};
			for (const NetJunction& J : Junctions)
			{
				int First = -1;
				for (const int64_t Uid : J.Arms)
				{
					const auto It = ByUid.find(Uid);
					if (It == ByUid.end()) continue;
					if (First < 0) First = It->second;
					else Parent[static_cast<size_t>(Find(It->second))] = Find(First);
				}
			}
			Comp.assign(Roads.size(), -1);
			std::unordered_map<int, int> Number;
			for (size_t I = 0; I < Roads.size(); ++I)
			{
				const int Root = Find(static_cast<int>(I));
				const auto It = Number.try_emplace(Root, static_cast<int>(Number.size())).first;
				Comp[I] = It->second;
			}
			CompKm.assign(Number.size(), 0.0);
			for (size_t I = 0; I < Roads.size(); ++I) CompKm[static_cast<size_t>(Comp[I])] += Roads[I].Length() / 1000.0;
			Main = CompKm.empty() ? -1 : static_cast<int>(std::max_element(CompKm.begin(), CompKm.end()) - CompKm.begin());
		}

		std::unordered_map<int64_t, std::vector<uint64_t>> SegGrid;
		std::unordered_map<int64_t, std::vector<int>> JunGrid;
	};

	/** What makes a stretch of road a fair place to put a truck down (game metres and degrees). The default is the flat start; Town() and Hill() are for areas in the mountains, where a long straight flat stretch hardly exists. */
	struct StretchLimits
	{
		double Half = 25.0;           // the stretch reaches this far along the road on both sides of the spot (a truck with a trailer is 18 m)
		double MaxTurnDeg = 6.0;      // the heading anywhere in the stretch differs from the heading at the spot by at most this much
		double MaxGradePct = 3.5;     // game slope (z and xy are both game metres), measured over 10 m
		double JunctionClear = 14.0;  // distance of every point of the stretch to the edge of any junction pad
		double OtherRoadClear = 10.0; // distance of every point of the stretch to any other road
		double MinWidth = 6.5;

		static StretchLimits Flat() { return StretchLimits(); }
		/** In or at a hill town: a short straight piece is all there is (a 24 m stretch). */
		static StretchLimits Town()
		{
			StretchLimits L;
			L.Half = 12.0;
			L.MaxTurnDeg = 8.0;
			L.MaxGradePct = 4.0;
			L.JunctionClear = 12.0;
			L.OtherRoadClear = 8.0;
			L.MinWidth = 6.5;
			return L;
		}
		static StretchLimits Hill()
		{
			StretchLimits L;
			L.Half = 20.0;
			L.MaxTurnDeg = 12.0;
			L.MaxGradePct = 7.0;
			L.JunctionClear = 12.0;
			L.OtherRoadClear = 8.0;
			L.MinWidth = 5.5;
			return L;
		}
		/** The limits a start area is held to: the spot word of world_map.json ("flat", "town" or "hill"). */
		static StretchLimits ForSpot(const std::string& Spot) { return Spot == "hill" ? Hill() : Spot == "town" ? Town() : Flat(); }
	};

	struct StretchResult
	{
		bool bOk = false;
		std::string Why;
		double TurnDeg = 0.0, GradePct = 0.0, JunctionEdge = 1e300, OtherRoad = 1e300;
	};

	inline StretchResult EvaluateStretch(const RoadNet& Net, int Ri, double S, const StretchLimits& L = StretchLimits())
	{
		StretchResult Res;
		const NetRoad& R = Net.Roads[static_cast<size_t>(Ri)];
		auto No = [&](const char* Why) { Res.Why = Why; return Res; };
		if (R.bBridge) return No("a bridge");
		if (R.bTunnel) return No("a tunnel");
		if (R.bRoundabout) return No("a roundabout");
		if (R.Width < L.MinWidth) return No("too narrow");
		if (S - L.Half < 0.0 || S + L.Half > R.Length()) return No("too near the end of its road");
		const OnRoad Spot = Net.At(Ri, S);
		double PrevS = S - L.Half;
		double Prev = Net.At(Ri, PrevS).Z;
		for (double D = -L.Half; D <= L.Half + 1e-9; D += 5.0)
		{
			const OnRoad P = Net.At(Ri, S + D);
			const double Cos = std::clamp(P.Dir.X * Spot.Dir.X + P.Dir.Y * Spot.Dir.Y, -1.0, 1.0);
			Res.TurnDeg = std::max(Res.TurnDeg, HtsWorld::ToDeg(std::acos(Cos)));
			if (S + D - PrevS >= 10.0 - 1e-9)
			{
				Res.GradePct = std::max(Res.GradePct, std::fabs(P.Z - Prev) / (S + D - PrevS) * 100.0);
				Prev = P.Z;
				PrevS = S + D;
			}
			Res.JunctionEdge = std::min(Res.JunctionEdge, Net.NearestJunctionEdge(P.At.X, P.At.Y, L.JunctionClear + 5.0));
			Res.OtherRoad = std::min(Res.OtherRoad, Net.NearestOtherRoad(P.At.X, P.At.Y, Ri, L.OtherRoadClear + 1.0));
		}
		if (Res.TurnDeg > L.MaxTurnDeg) return No("not straight");
		if (Res.GradePct > L.MaxGradePct) return No("not flat");
		if (Res.JunctionEdge < L.JunctionClear) return No("a junction is near");
		if (Res.OtherRoad < L.OtherRoadClear) return No("another road is near");
		Res.bOk = true;
		return Res;
	}
}
