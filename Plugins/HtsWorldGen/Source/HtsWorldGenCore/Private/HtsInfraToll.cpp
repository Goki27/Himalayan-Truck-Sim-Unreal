#include "HtsInfraInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

// Toll plazas: the toll nodes of the OSM controls, joined into sites, and the search for the place on the road where a plaza of the toll kit fits: a straight, nearly level piece of road with nothing else near.
// The plaza REPLACES the clear lanes of the road by lanes that lead through the booths (the lane paths of the manifest are for the traffic AI); the road mesh stays under the aprons.

namespace HtsInfra
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double CoreHalfX = 24.0;         // the paved core of the plaza (aprons end at x = +-18)
		constexpr double EdgeMarginM = 3.0;        // the footprint is this much wider than the aprons
		constexpr double RoadSinkM = 0.45;         // the carved ground lies this far under the road surface

		std::string Fmt(const char* F, double A = 0, double B = 0, double C = 0)
		{
			char Buf[256];
			std::snprintf(Buf, sizeof(Buf), F, A, B, C);
			return Buf;
		}

		struct Dsu
		{
			std::vector<int> P;
			explicit Dsu(size_t N) : P(N) { std::iota(P.begin(), P.end(), 0); }
			int Find(int X) { while (P[static_cast<size_t>(X)] != X) { P[static_cast<size_t>(X)] = P[static_cast<size_t>(P[static_cast<size_t>(X)])]; X = P[static_cast<size_t>(X)]; } return X; }
			void Join(int A, int B) { A = Find(A); B = Find(B); if (A != B) P[static_cast<size_t>(std::max(A, B))] = std::min(A, B); }
		};
	}

	// ================================================================================ the toll nodes
	bool ReadTollNodes(const std::string& ControlsFile, const HtsSigns::Region& Rg, std::vector<TollNode>& Out, int& Outside, int& Invalid, std::string& Error)
	{
		Out.clear(); Outside = 0; Invalid = 0;
		std::string Text;
		if (!HtsSigns::ReadFile(ControlsFile, Text)) { Error = "cannot read the controls file " + ControlsFile; return false; }
		JValue Doc;
		std::string E;
		if (!HtsSigns::ParseJson(Text.data(), Text.size(), Doc, E)) { Error = ControlsFile + ": " + E; return false; }
		const JValue* Cs = Doc.IsObj() ? Doc.Get("controls") : nullptr;
		if (!Cs || Cs->K != JValue::Kind::Arr) { Error = ControlsFile + ": no 'controls' list"; return false; }
		for (const JValue& C : Cs->A)
		{
			if (!C.IsObj() || C.Str("kind") != "toll") continue;
			const double Lat = C.Num("lat", std::nan("")), Lon = C.Num("lon", std::nan(""));
			if (!std::isfinite(Lat) || !std::isfinite(Lon) || std::fabs(Lat) > 90.0 || std::fabs(Lon) > 360.0) { ++Invalid; continue; }
			TollNode N;
			N.Id = HtsSigns::ToInt64(C.Num("id", -1.0));
			Rg.ToGame(Lat, Lon, N.X, N.Y);
			if (!Rg.Inside(N.X, N.Y, 60.0)) { ++Outside; continue; }
			if (const JValue* Tg = C.Get("tags")) N.Name = Tg->Str("name");
			Out.push_back(N);
		}
		return true;
	}

	std::vector<TollSite> ClusterTolls(std::vector<TollNode> Nodes, double ClusterM)
	{
		std::sort(Nodes.begin(), Nodes.end(), [](const TollNode& A, const TollNode& B) { return A.Id < B.Id; });
		Dsu D(Nodes.size());
		for (size_t I = 0; I < Nodes.size(); ++I)
			for (size_t J = I + 1; J < Nodes.size(); ++J)
				if (std::hypot(Nodes[I].X - Nodes[J].X, Nodes[I].Y - Nodes[J].Y) < ClusterM) D.Join(static_cast<int>(I), static_cast<int>(J));
		std::vector<TollSite> Out;
		std::map<int, size_t> Of;
		for (size_t I = 0; I < Nodes.size(); ++I)
		{
			const int R = D.Find(static_cast<int>(I));
			auto It = Of.find(R);
			if (It == Of.end()) { It = Of.emplace(R, Out.size()).first; Out.emplace_back(); }
			TollSite& S = Out[It->second];
			S.Ids.push_back(Nodes[I].Id);
			S.X += Nodes[I].X; S.Y += Nodes[I].Y;
			if (S.Name.empty()) S.Name = Nodes[I].Name;
		}
		for (TollSite& S : Out)
		{
			S.X /= static_cast<double>(S.Ids.size()); S.Y /= static_cast<double>(S.Ids.size());
			S.Id = "T" + std::to_string(S.Ids.front());
		}
		return Out;
	}


	// ================================================================================ the search
	namespace
	{
		struct Eval
		{
			bool Ok = false;
			std::string Why;
			double Score = 1e18, Bend = 0, Dev = 0, Grade = 0, Planar = 0, Earthwork = 0;
			double X = 0, Y = 0, Z = 0, Psi = 0;
			int Road = -1;
		};

		/** Half width of the paved funnel at kit x (the same arithmetic as the recipe). */
		double Edge(double X, double RoadHalf, double Half, double Fl)
		{
			if (!(Fl > 0.5)) return RoadHalf;
			const double Ax = std::fabs(X);
			return RoadHalf + (Half - RoadHalf) * std::min(1.0, std::max(0.0, (-Ax + 18.0 + Fl) / Fl));
		}

		/** The plaza at the arc S of the corridor: bend, straightness, level, other roads, water, houses, earthwork. */
		Eval Evaluate(const World& W, const Options& O, const RoadChain& Rc, double S, double Half, double RoadHalf, double Fl)
		{
			Eval Ev;
			const Poly& R = Rc.P;
			const double Lc = 18.0 + Fl + 16.0;                          // the funnel and the approach furniture (gate at the start of the funnel + 12 m)
			const double Lg = 18.0 + Fl + 4.0;                           // the geometry that must follow the road: the aprons and the funnel
			if (S - Lc < 0.0 || S + Lc > R.Len()) { Ev.Why = "road too short"; return Ev; }
			// no bridge or tunnel anywhere in the corridor
			{
				const size_t I0 = static_cast<size_t>(std::max(0.0, (S - Lg) / 2.0)), I1 = std::min(R.Struct.size() - 1, static_cast<size_t>((S + Lg) / 2.0) + 1);
				for (size_t I = I0; I <= I1; ++I) if (R.Struct[I]) { Ev.Why = "bridge or tunnel"; return Ev; }
			}
			double X, Y, Z, Tx, Ty;
			R.At(S, X, Y, Z, Tx, Ty);
			double X1, Y1, Z1, X2, Y2, Z2, Ux, Uy;
			R.At(S - 9.0, X1, Y1, Z1, Ux, Uy); R.At(S + 9.0, X2, Y2, Z2, Ux, Uy);
			const double Psi = std::atan2(Y2 - Y1, X2 - X1);
			const double C = std::cos(Psi), Sn = std::sin(Psi);
			double Xa, Ya, Za, Xb, Yb, Zb;
			R.At(S - Lg, Xa, Ya, Za, Ux, Uy); R.At(S + Lg, Xb, Yb, Zb, Ux, Uy);
			const double Ha = std::atan2(Y - Ya, X - Xa), Hb = std::atan2(Yb - Y, Xb - X);
			double Dh = std::fabs(Hb - Ha) * 180.0 / Pi;
			if (Dh > 180.0) Dh = 360.0 - Dh;
			Ev.Bend = Dh;
			if (Dh > O.MaxBendDeg) { Ev.Why = "road bends"; return Ev; }
			double Dev = 0.0, Planar = 0.0, Lip = 0.0;
			const double G = (Z2 - Z1) / std::max(1e-6, std::hypot(X2 - X1, Y2 - Y1));
			double Xp, Yp, Zp;
			for (double Sp = S - Lg; Sp <= S + Lg + 1e-9; Sp += 3.0)
			{
				R.At(Sp, Xp, Yp, Zp, Ux, Uy);
				const double U = (Xp - X) * C + (Yp - Y) * Sn, V = -(Xp - X) * Sn + (Yp - Y) * C;
				Dev = std::max(Dev, std::fabs(V));
				if (std::fabs(U) <= 36.0) Planar = std::max(Planar, std::fabs(Zp - (Z + G * U)));
				if (std::fabs(U) <= 18.0) Lip = std::max(Lip, std::fabs(Zp - Z));                       // the aprons are flat at the plaza level
			}
			Ev.Dev = Dev; Ev.Planar = Planar;
			if (Dev > O.MaxDevM) { Ev.Why = "road not straight"; return Ev; }
			double Xf, Yf, Zf, Xr, Yr, Zr;
			R.At(S - 18.0, Xf, Yf, Zf, Ux, Uy); R.At(S + 18.0, Xr, Yr, Zr, Ux, Uy);
			Ev.Grade = std::fabs(Zr - Zf) / 36.0;
			if (Ev.Grade > O.MaxGrade) { Ev.Why = "too steep"; return Ev; }
			if (Planar > O.PlanarM) { Ev.Why = "road surface not level"; return Ev; }
			if (Lip > O.LipM) { Ev.Why = "road not level under the aprons"; return Ev; }
			Ev.X = X; Ev.Y = Y; Ev.Z = Z; Ev.Psi = Psi * 180.0 / Pi;
			{
				double A, D;
				const int Idx = R.Nearest(X, Y, A, D) ? R.Road[std::min(R.Road.size() - 1, static_cast<size_t>(A / 2.0 + 0.5))] : -1;
				Ev.Road = Idx;
			}
			std::vector<std::array<double, 2>> Pts = RectGrid(X, Y, Ev.Psi, -CoreHalfX, CoreHalfX, -(Half + EdgeMarginM), Half + EdgeMarginM, 4.0);
			for (double Xk = CoreHalfX; Xk <= 18.0 + Fl + 1e-9; Xk += 6.0)
				for (const double Sgn : { -1.0, 1.0 })
					for (const double Side : { -1.0, 1.0 })
					{
						const double Yk = -Side * (Edge(Sgn * Xk, RoadHalf, Half, Fl) + EdgeMarginM);
						Pts.push_back({ X + Sgn * Xk * C - Yk * Sn, Y + Sgn * Xk * Sn + Yk * C });
					}
			if (OtherRoadClearance(W.Net, Pts, Rc) < O.OtherRoadM) { Ev.Why = "another road or a junction too near"; return Ev; }
			if (W.HaveRivers && (W.Water.RiverClearanceBelow(Pts, O.WaterM) || W.Water.InLake(Pts))) { Ev.Why = "river or lake"; return Ev; }
			if (W.Houses.NearRect(X, Y, Ev.Psi, -18.0 - Fl, 18.0 + Fl, -(Half + EdgeMarginM), Half + EdgeMarginM, O.HouseClearM)) { Ev.Why = "houses"; return Ev; }
			double Sum = 0.0;
			const std::vector<std::array<double, 2>> Core = RectGrid(X, Y, Ev.Psi, -CoreHalfX, CoreHalfX, -(Half + EdgeMarginM), Half + EdgeMarginM, 4.0);
			for (const auto& P : Core) Sum += std::fabs(W.Ground.At(P[0], P[1]) - (Z - RoadSinkM));
			Ev.Earthwork = Core.empty() ? 0.0 : Sum / static_cast<double>(Core.size());
			if (!std::isfinite(Ev.Earthwork)) { Ev.Why = "ground not finite"; return Ev; }
			if (Ev.Earthwork > O.MaxEarthworkM) { Ev.Why = "too much earthwork"; return Ev; }
			Ev.Ok = true;
			Ev.Score = Ev.Earthwork + 0.3 * Ev.Bend + 100.0 * Ev.Grade + 2.0 * Ev.Dev;
			return Ev;
		}
	}

	bool PlanToll(const World& W, const Kit& K, const Options& O, const TollSite& S, TollPlaza& Out, std::string& Reason)
	{
		const HtsSigns::Net& N = W.Net;
		// the road: the non-structure road nearest to the node within SnapM, NH before SH before the rest (an 8 m bonus per class step)
		int Best = -1;
		double BestScore = 1e18, BestArc = 0.0;
		const int Gx = static_cast<int>(std::floor(S.X / HtsSigns::Net::Cell)), Gy = static_cast<int>(std::floor(S.Y / HtsSigns::Net::Cell));
		std::set<int> Seen;
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
				if (!C) continue;
				for (const int Kk : *C)
				{
					const int Ri = N.Su[static_cast<size_t>(Kk)];
					if (Ri < 0 || Seen.count(Ri)) continue;
					Seen.insert(Ri);
					const HtsSigns::Road& R = N.Roads[static_cast<size_t>(Ri)];
					if (R.Struct) continue;
					double Arc, Dist;
					if (!NearestOnRoad(R, S.X, S.Y, Arc, Dist) || Dist > O.SnapM) continue;
					const double Score = Dist + 8.0 * R.Cls;
					if (Score < BestScore) { BestScore = Score; Best = Ri; BestArc = Arc; }
				}
			}
		if (Best < 0) { Reason = "no road within " + Fmt("%.0f", O.SnapM) + " m of the toll node"; return false; }
		const HtsSigns::Road& R0 = N.Roads[static_cast<size_t>(Best)];
		const double P = K.N("pitch"), FlKit = K.N("funnel_len");
		const double Lc = 18.0 + FlKit + 16.0;
		RoadChain Rc;
		if (!BuildRoadChain(N, Best, BestArc, O.SearchM + Lc + 20.0, Rc)) { Reason = "the road has no usable shape"; return false; }
		const int Lanes = LanesForWidth(R0.Width, O.MinLaneM, O.MaxLanes);
		const double Half = Lanes * P / 2.0, RoadHalf = R0.Width / 2.0;
		std::map<std::string, int> Why;
		Eval Win; double WinS = 0.0;
		const int Steps = static_cast<int>(O.SearchM / O.StepM);
		double Fl = FlKit;
		for (const double FlTry : { FlKit, 24.0, 12.0, 0.0 })                        // a shorter funnel where the road is straight for less than the full corridor
		{
		if (FlTry > FlKit) continue;
		Fl = FlTry;
		for (int I = 0; I <= 2 * Steps; ++I)
		{
			const int Off = (I % 2 == 0) ? I / 2 : -(I + 1) / 2;
			const double Sc = Rc.U0 + Off * O.StepM;
			if (Sc < 0.0 || Sc > Rc.P.Len()) { ++Why["road too short"]; continue; }
			const Eval Ev = Evaluate(W, O, Rc, Sc, Half, RoadHalf, Fl);
			if (!Ev.Ok) { ++Why[Ev.Why]; continue; }
			if (Ev.Road < 0 || LanesForWidth(N.Roads[static_cast<size_t>(Ev.Road)].Width, O.MinLaneM, O.MaxLanes) != Lanes) { ++Why["road width changes"]; continue; }
			const double Score = Ev.Score + 0.01 * std::fabs(Off * O.StepM);
			if (Score < Win.Score) { Win = Ev; Win.Score = Score; WinS = Sc; }
		}
		if (Win.Ok) break;
		}
		if (!Win.Ok)
		{
			std::vector<std::pair<int, std::string>> Sorted;
			for (const auto& Kv : Why) Sorted.push_back({ Kv.second, Kv.first });
			std::sort(Sorted.begin(), Sorted.end(), [](const auto& A, const auto& B) { return A.first > B.first; });
			std::string Top; int N1 = 0;
			if (!Sorted.empty()) { N1 = Sorted[0].first; Top = Sorted[0].second; }
			for (size_t Q = 1; Q < Sorted.size() && Q < 4; ++Q) Top += ", " + Sorted[Q].second + " " + std::to_string(Sorted[Q].first);
			char Info[160];
			std::snprintf(Info, sizeof(Info), "road class %d, %.1f m wide, corridor %.0f m long", R0.Cls, R0.Width, Rc.P.Len());
			Reason = "no place on road " + std::to_string(static_cast<long long>(R0.Uid)) + " within " + Fmt("%.0f", O.SearchM) + " m (" + (Top.empty() ? std::string("nothing tried") : Top + " at " + std::to_string(N1) + " of " + std::to_string(2 * Steps + 1) + " places") + "; " + Info + ")";
			return false;
		}

		const HtsSigns::Road& Rw = N.Roads[static_cast<size_t>(Win.Road >= 0 ? Win.Road : Best)];
		Out = TollPlaza();
		Out.Id = S.Id; Out.NodeIds = S.Ids; Out.Name = S.Name;
		Out.X = Win.X; Out.Y = Win.Y; Out.Z = Win.Z; Out.PsiDeg = Win.Psi;
		Out.RoadUid = Rw.Uid; Out.Ref = Rw.Ref; Out.Cls = Rw.Cls; Out.RoadWidth = Rw.Width; Out.Lanes = Lanes;
		if (Lanes >= 4) Out.Doubles.insert(Lanes / 2);
		Out.NodeDist = std::hypot(Win.X - S.X, Win.Y - S.Y);
		Out.Earthwork = Win.Earthwork; Out.GradePct = Win.Grade * 100.0; Out.BendDeg = Win.Bend;
		Out.Width = Lanes * P + K.N("island");
		Out.FunnelM = Fl;
		Out.Recipe = AssembleToll(K, Lanes, RoadHalf, Out.Doubles, true, Fl);
		{
			// the pavement pieces of the approach (rumble strips and the hump, 26 to 46 m from the booths) must lie on the road itself: a road that is straight enough for the
			// booths may have bent 1 m away from the straight kit line by then, and a strip beside the pavement floats over the grass (first Play at a plaza, 2026-10-27)
			Frame F; F.X = Out.X; F.Y = Out.Y; F.Z = Out.Z; F.PsiDeg = Out.PsiDeg;
			const double Slack = 0.35, StripHalf = 2.0;                       // the pieces are 4.0 m wide (W4p0); the paved width is the road, wider inside the funnel
			std::vector<Inst> Kept;
			for (const Inst& I : Out.Recipe)
			{
				const bool Paved = I.Piece.find("RumbleStrip") != std::string::npos || I.Piece.find("SpeedHump") != std::string::npos;
				if (!Paved) { Kept.push_back(I); continue; }
				double Wx, Wy, Rx, Ry, Rz, Tx, Ty;
				KitToWorld(F, I.X, I.Y, Wx, Wy);
				Rc.P.At(std::min(std::max(WinS + I.X, 0.0), Rc.P.Len()), Rx, Ry, Rz, Tx, Ty);
				const double Lat = std::fabs(-(Wx - Rx) * Ty + (Wy - Ry) * Tx);
				if (Lat + StripHalf <= Edge(I.X, RoadHalf, Half, Fl) + Slack) Kept.push_back(I);
			}
			Out.Recipe = std::move(Kept);
		}
		// lane paths for the traffic AI: lane k of the plaza, from the funnel start to the funnel end, in travel order; y blends from the lane position of the road to the lane of the plaza
		const double Xe = 18.0;
		for (int Kk = 0; Kk < Lanes; ++Kk)
		{
			LanePath L;
			L.Id = Kk;
			const double Yc = (Kk - (Lanes - 1) / 2.0) * P;
			const double YRoad = (Kk - (Lanes - 1) / 2.0) * (R0.Width / Lanes);
			L.Dir = Yc >= -1e-9 ? 1 : -1;
			L.Type = LaneType(Kk, Lanes);
			L.StopX = (L.Type == "ETC") ? 0.0 : -1.5;
			L.SpeedKmh = (L.Type == "ETC") ? 20.0 : 5.0;
			const double Fb = std::max(Fl, 6.0);                                  // the lanes join the road over at least 6 m
			for (double Xk = -(Xe + Fb); Xk <= Xe + Fb + 1e-9; Xk += 4.0)
			{
				const double T = std::min(1.0, std::max(0.0, (-std::fabs(Xk) + Xe + Fb) / Fb));
				const double Ysm = T * T * (3.0 - 2.0 * T);
				L.Pts.push_back({ Xk, YRoad + (Yc - YRoad) * Ysm, 0.0 });
			}
			if (L.Dir < 0) std::reverse(L.Pts.begin(), L.Pts.end());
			Out.LanePaths.push_back(std::move(L));
		}
		return true;
	}
}
