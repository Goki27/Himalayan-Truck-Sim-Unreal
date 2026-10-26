#include "HtsInfraInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

// Railway stations: the OSM station / halt nodes, the railway lines, and the search for the place along the line where a station of the kit fits (platform parallel to the rail, on level ground,
// no road, river or house in the solid part of the footprint).

namespace HtsInfra
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;

		std::string Lower(std::string S) { for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return S; }

		bool Contains(const std::string& S, const char* Part) { return Lower(S).find(Part) != std::string::npos; }

		struct RailHit { int Line = -1; size_t Seg = 0; double T = 0, Dist = 1e18, X = 0, Y = 0, Tx = 1, Ty = 0; };

		RailHit NearestRail(const std::vector<RailLine>& Rails, double X, double Y)
		{
			RailHit H;
			for (size_t Li = 0; Li < Rails.size(); ++Li)
			{
				const auto& P = Rails[Li].P;
				for (size_t K = 0; K + 1 < P.size(); ++K)
				{
					const double Abx = P[K + 1][0] - P[K][0], Aby = P[K + 1][1] - P[K][1], L2 = Abx * Abx + Aby * Aby;
					if (L2 < 1e-12) continue;
					const double T = std::min(1.0, std::max(0.0, ((X - P[K][0]) * Abx + (Y - P[K][1]) * Aby) / L2));
					const double Qx = P[K][0] + T * Abx, Qy = P[K][1] + T * Aby, D = std::hypot(X - Qx, Y - Qy);
					if (D < H.Dist) { const double L = std::sqrt(L2); H = RailHit{ static_cast<int>(Li), K, T, D, Qx, Qy, Abx / L, Aby / L }; }
				}
			}
			return H;
		}

		/** Position and tangent of a rail line at the arc length S measured from the point (Seg, T) (negative: behind it). Clamped to the ends. */
		bool RailWalk(const RailLine& L, size_t Seg, double T, double S, double& X, double& Y, double& Tx, double& Ty, double& EndDist)
		{
			const auto& P = L.P;
			if (P.size() < 2) return false;
			size_t K = Seg; double Pos = T;
			double Remain = S;
			auto SegLen = [&](size_t I) { return std::hypot(P[I + 1][0] - P[I][0], P[I + 1][1] - P[I][1]); };
			if (Remain >= 0)
			{
				while (true)
				{
					const double Left = SegLen(K) * (1.0 - Pos);
					if (Remain <= Left || K + 2 >= P.size()) { Pos = std::min(1.0, Pos + Remain / std::max(SegLen(K), 1e-9)); break; }
					Remain -= Left; ++K; Pos = 0.0;
				}
			}
			else
			{
				Remain = -Remain;
				while (true)
				{
					const double Left = SegLen(K) * Pos;
					if (Remain <= Left || K == 0) { Pos = std::max(0.0, Pos - Remain / std::max(SegLen(K), 1e-9)); break; }
					Remain -= Left; --K; Pos = 1.0;
				}
			}
			X = P[K][0] + Pos * (P[K + 1][0] - P[K][0]); Y = P[K][1] + Pos * (P[K + 1][1] - P[K][1]);
			const double Len = SegLen(K);
			Tx = Len > 1e-9 ? (P[K + 1][0] - P[K][0]) / Len : 1.0; Ty = Len > 1e-9 ? (P[K + 1][1] - P[K][1]) / Len : 0.0;
			EndDist = 0.0;
			return true;
		}

		double ArcFromStart(const RailLine& L, size_t Seg, double T)
		{
			double A = 0.0;
			for (size_t I = 0; I < Seg; ++I) A += std::hypot(L.P[I + 1][0] - L.P[I][0], L.P[I + 1][1] - L.P[I][1]);
			return A + T * std::hypot(L.P[Seg + 1][0] - L.P[Seg][0], L.P[Seg + 1][1] - L.P[Seg][1]);
		}

		double TotalLen(const RailLine& L) { double A = 0.0; for (size_t I = 0; I + 1 < L.P.size(); ++I) A += std::hypot(L.P[I + 1][0] - L.P[I][0], L.P[I + 1][1] - L.P[I][1]); return A; }
	}

	// ================================================================================ inputs
	bool ReadStations(const std::string& PoisFile, const HtsSigns::Region& Rg, std::vector<StationNode>& Out, int& Outside, std::string& Error)
	{
		Out.clear(); Outside = 0;
		std::string Text;
		if (!HtsSigns::ReadFile(PoisFile, Text)) { Error = "cannot read " + PoisFile; return false; }
		JValue Doc;
		std::string E;
		if (!HtsSigns::ParseJson(Text.data(), Text.size(), Doc, E)) { Error = PoisFile + ": " + E; return false; }
		const JValue* Els = Doc.IsObj() ? Doc.Get("elements") : nullptr;
		if (!Els || Els->K != JValue::Kind::Arr) { Error = PoisFile + ": no 'elements' list"; return false; }
		for (const JValue& El : Els->A)
		{
			if (!El.IsObj() || El.Str("type") != "node") continue;
			const JValue* Tg = El.Get("tags");
			if (!Tg || !Tg->IsObj()) continue;
			const std::string Rw = Tg->Str("railway");
			if (Rw != "station" && Rw != "halt") continue;
			const std::string St = Tg->Str("station");
			if (St == "subway" || St == "light_rail" || St == "monorail" || St == "tram") continue;
			const double Lat = El.Num("lat", std::nan("")), Lon = El.Num("lon", std::nan(""));
			if (!std::isfinite(Lat) || !std::isfinite(Lon) || std::fabs(Lat) > 90.0 || std::fabs(Lon) > 360.0) continue;
			StationNode S;
			S.Id = HtsSigns::ToInt64(El.Num("id", -1.0));
			Rg.ToGame(Lat, Lon, S.X, S.Y);
			if (!Rg.Inside(S.X, S.Y, 150.0)) { ++Outside; continue; }
			S.Name = Tg->Str("name"); S.NameHi = Tg->Str("name:hi"); S.Tag = Rw;
			Out.push_back(S);
		}
		return true;
	}

	bool ReadRails(const std::string& RailFile, const HtsSigns::Region& Rg, std::vector<RailLine>& Out, std::string& Error)
	{
		Out.clear();
		std::string Text;
		if (!HtsSigns::ReadFile(RailFile, Text)) { Error = "cannot read " + RailFile; return false; }
		JValue Doc;
		std::string E;
		if (!HtsSigns::ParseJson(Text.data(), Text.size(), Doc, E)) { Error = RailFile + ": " + E; return false; }
		const JValue* Els = Doc.IsObj() ? Doc.Get("elements") : nullptr;
		if (!Els || Els->K != JValue::Kind::Arr) { Error = RailFile + ": no 'elements' list"; return false; }
		for (const JValue& El : Els->A)
		{
			if (!El.IsObj()) continue;
			const JValue* Tg = El.Get("tags");
			const std::string Rw = Tg ? Tg->Str("railway") : std::string();
			if (!Rw.empty() && Rw != "rail" && Rw != "narrow_gauge") continue;
			const JValue* G = El.Get("geometry");
			if (!G || G->K != JValue::Kind::Arr) continue;
			RailLine L;
			for (const JValue& P : G->A)
			{
				const double Lat = P.Num("lat", std::nan("")), Lon = P.Num("lon", std::nan(""));
				if (!std::isfinite(Lat) || !std::isfinite(Lon)) continue;
				double X, Y;
				Rg.ToGame(Lat, Lon, X, Y);
				if (std::fabs(X) > 8300.0 || std::fabs(Y) > 8300.0) continue;
				if (!L.P.empty() && std::hypot(X - L.P.back()[0], Y - L.P.back()[1]) < 0.5) continue;
				L.P.push_back({ X, Y });
			}
			if (L.P.size() >= 2) Out.push_back(std::move(L));
		}
		// OSM cuts a track into many short ways: ways that meet end to end at a node that exactly two ways share are one line (a switch, with three ways, stays a break)
		for (bool Merged = true; Merged;)
		{
			Merged = false;
			std::map<std::pair<double, double>, std::vector<std::pair<size_t, bool>>> Ends;   // end point -> (line, is the last point)
			for (size_t I = 0; I < Out.size(); ++I)
			{
				Ends[{ Out[I].P.front()[0], Out[I].P.front()[1] }].push_back({ I, false });
				Ends[{ Out[I].P.back()[0], Out[I].P.back()[1] }].push_back({ I, true });
			}
			std::vector<bool> Gone(Out.size(), false), Used(Out.size(), false);   // Used: joined in this pass (its ends changed)
			for (const auto& Ep : Ends)
			{
				if (Ep.second.size() != 2) continue;
				const size_t A = Ep.second[0].first, B = Ep.second[1].first;
				const bool AEnd = Ep.second[0].second, BEnd = Ep.second[1].second;
				if (A == B || Used[A] || Used[B]) continue;
				RailLine& LA = Out[A];
				RailLine& LB = Out[B];
				if (!AEnd) std::reverse(LA.P.begin(), LA.P.end());                       // A ends at the join
				if (BEnd) std::reverse(LB.P.begin(), LB.P.end());                        // B starts at the join
				LA.P.insert(LA.P.end(), LB.P.begin() + 1, LB.P.end());
				Gone[B] = Used[A] = Used[B] = true; Merged = true;
			}
			if (Merged)
			{
				std::vector<RailLine> Keep;
				for (size_t I = 0; I < Out.size(); ++I) if (!Gone[I]) Keep.push_back(std::move(Out[I]));
				Out = std::move(Keep);
			}
		}
		return true;
	}

	std::string StationKind(const StationNode& S, const StationRules& R)
	{
		const auto It = R.Kind.find(S.Name);
		if (It != R.Kind.end()) return It->second;
		if (S.Tag == "halt") return "halt";
		if (Contains(S.Name, "junction") || Contains(S.Name, " jn")) return "medium";
		return "halt";
	}

	// ================================================================================ the search
	namespace
	{
		struct Cand { bool Ok = false; std::string Why; double Score = 1e18, Earth = 0, Step = 0, X = 0, Y = 0, Z = 0, Psi = 0; bool Mirror = false; };

		double Median(std::vector<double> V) { if (V.empty()) return 0.0; std::sort(V.begin(), V.end()); return V[V.size() / 2]; }
	}

	bool PlanStation(const World& W, const Kit& K, const Options& O, const std::vector<RailLine>& Rails, const StationNode& S, const std::string& Kind, Station& Out, std::string& Reason)
	{
		Foot Fp;
		const std::vector<Inst> Recipe = AssembleStation(K, Kind, 0, &Fp);
		if (Recipe.empty()) { Reason = "unknown station kind '" + Kind + "'"; return false; }
		if (Rails.empty()) { Reason = "no railway lines in the data"; return false; }
		const RailHit H = NearestRail(Rails, S.X, S.Y);
		if (H.Line < 0 || H.Dist > O.StationSnapM) { char B[96]; std::snprintf(B, sizeof(B), "no rail line within %.0f m of the station node", O.StationSnapM); Reason = B; return false; }
		const RailLine& Line = Rails[static_cast<size_t>(H.Line)];
		const double Total = TotalLen(Line), Arc0 = ArcFromStart(Line, H.Seg, H.T);
		// terminus: the buffer stops go to the end of the line that is near (the kit has the dead end at +x)
		double Flip = 1.0; bool Dead = false;
		if (Kind == "terminus")
		{
			const double ToEnd = Total - Arc0, ToStart = Arc0;
			if (ToEnd <= ToStart && ToEnd < 500.0) { Flip = 1.0; Dead = true; }
			else if (ToStart < 500.0) { Flip = -1.0; Dead = true; }
		}
		// platform extent along x from the recipe, and the solid rectangle (platforms + buildings; the track extensions and the crossing are not solid)
		double Px0 = 1e9, Px1 = -1e9, Ymin = 1e9, Ymax = -1e9;
		for (const Inst& I : Recipe)
		{
			if (I.Piece.find("Platform_Side_L6") != std::string::npos) { Px0 = std::min(Px0, I.X - 3.0); Px1 = std::max(Px1, I.X + 3.0); }
		}
		if (Px0 > Px1) { Reason = "the station recipe has no platform"; return false; }
		double MinT = 0.0;
		for (const Inst& I : Recipe) if (I.Piece == "SM_HTS_Stn_Track_Stub_L6") MinT = std::min(MinT, I.Y);
		Ymin = MinT - 2.5; Ymax = Fp.Y1;                              // the solid part starts 2.5 m beyond the outermost track
		const double Sx0 = Px0 - 6.0, Sx1 = Px1 + 6.0;
		std::map<std::string, int> Why;
		Cand Best;
		double Base = 0.0;                                                  // a dead end: the buffer stops go to the end of the line
		if (Dead)
		{
			double Xbuf = 0.0; bool Have = false;
			for (const Inst& I : Recipe) if (I.Piece == "SM_HTS_Stn_Track_Buffer_Stop") { Xbuf = I.X; Have = true; break; }
			if (Have) Base = Flip > 0 ? (Total - Xbuf) - Arc0 : Xbuf - Arc0;
		}
		const int Steps = static_cast<int>(O.SearchM / 10.0);
		for (int I = 0; I <= 2 * Steps; ++I)
		{
			const int Off = (I % 2 == 0) ? I / 2 : -(I + 1) / 2;
			const double OffM = Base + Off * 10.0;                         // metres along the line from the projection of the node
			double X, Y, Tx, Ty, Ed;
			if (!RailWalk(Line, H.Seg, H.T, OffM, X, Y, Tx, Ty, Ed)) continue;
			{
				// the whole platform lies on the line: a position beyond its end would only repeat the last point (clamped) and look straight
				const double A1 = Arc0 + OffM + Flip * Px0, A2 = Arc0 + OffM + Flip * Px1;
				if (std::min(A1, A2) < -0.5 || std::max(A1, A2) > Total + 0.5) { ++Why["rail line too short"]; continue; }
			}
			// the centre of the platform is at x = 0 of the kit: when the line is walked the other way (Flip) the kit looks along the opposite direction
			const double Dx = Flip * Tx, Dy = Flip * Ty;
			const double Psi = std::atan2(Dy, Dx) * 180.0 / Pi;
			// the rail must be straight over the platform
			double Dev = 0.0;
			{
				const double C = std::cos(Psi * Pi / 180.0), Sn = std::sin(Psi * Pi / 180.0);
				for (double Xk = Sx0; Xk <= Sx1 + 1e-9; Xk += 6.0)
				{
					double Xp, Yp, Tp, Tq, E2;
					RailWalk(Line, H.Seg, H.T, OffM + Flip * Xk, Xp, Yp, Tp, Tq, E2);
					Dev = std::max(Dev, std::fabs(-(Xp - X) * Sn + (Yp - Y) * C));
				}
			}
			if (Dev > 2.5) { ++Why["rail not straight"]; continue; }
			for (const bool Mirror : { false, true })
			{
				const std::vector<std::array<double, 2>> Grid = [&]()
				{
					std::vector<std::array<double, 2>> G = RectGrid(X, Y, Psi, Sx0, Sx1, Ymin, Ymax, 6.0);
					if (Mirror)
					{
						// the mirrored kit has its +y side on the other side: the grid of the same rectangle with y flipped
						G = RectGrid(X, Y, Psi, Sx0, Sx1, -Ymax, -Ymin, 6.0);
					}
					return G;
				}();
				if (Grid.empty()) { ++Why["empty footprint"]; continue; }
				// the rail data reaches 170 m beyond the landscape edge; the ground and the level end at 8128 m
				if (std::any_of(Grid.begin(), Grid.end(), [](const std::array<double, 2>& G) { return std::fabs(G[0]) > 8128.0 - 6.0 || std::fabs(G[1]) > 8128.0 - 6.0; })) { ++Why["outside the landscape"]; continue; }
				if (OtherRoadClearance(W.Net, Grid, -1) < 3.0) { ++Why["a road in the footprint"]; continue; }
				if (W.HaveRivers && (W.Water.RiverClearanceBelow(Grid, 3.0) || W.Water.InLake(Grid))) { ++Why["river or lake"]; continue; }
				if (W.Houses.NearRect(X, Y, Psi, Sx0, Sx1, Mirror ? -Ymax : Ymin, Mirror ? -Ymin : Ymax, 3.0)) { ++Why["houses"]; continue; }
				std::vector<double> Zs;
				for (double Xk = Px0; Xk <= Px1 + 1e-9; Xk += 6.0)
				{
					double Xp, Yp, Tp, Tq, E2;
					RailWalk(Line, H.Seg, H.T, OffM + Flip * Xk, Xp, Yp, Tp, Tq, E2);
					Zs.push_back(W.Ground.At(Xp, Yp));
				}
				const double Z = Median(Zs);
				double Sum = 0.0, Mx = 0.0;
				for (const auto& P : Grid) { const double D = std::fabs(W.Ground.At(P[0], P[1]) - Z); Sum += D; Mx = std::max(Mx, D); }
				const double Earth = Sum / static_cast<double>(Grid.size());
				if (!std::isfinite(Earth) || !std::isfinite(Mx) || !std::isfinite(Z)) { ++Why["ground not finite"]; continue; }
				if (Earth > O.StationEarthworkM) { ++Why["too much earthwork"]; continue; }
				if (Mx > O.StationMaxStepM) { ++Why["a step in the ground"]; continue; }
				const double Score = Earth + 0.02 * std::fabs(Off * 10.0) + Dev + (Mirror ? 0.01 : 0.0);
				if (Score < Best.Score) { Best.Ok = true; Best.Score = Score; Best.Earth = Earth; Best.Step = Mx; Best.X = X; Best.Y = Y; Best.Z = Z; Best.Psi = Psi; Best.Mirror = Mirror; }
			}
		}
		if (!Best.Ok)
		{
			std::vector<std::pair<int, std::string>> Order;                           // every reason, the most frequent first
			for (const auto& Kv : Why) Order.push_back({ Kv.second, Kv.first });
			std::sort(Order.begin(), Order.end(), [](const auto& A, const auto& B) { return A.first != B.first ? A.first > B.first : A.second < B.second; });
			std::string List;
			for (const auto& Kv : Order) List += (List.empty() ? "" : ", ") + Kv.second + " " + std::to_string(Kv.first) + " times";
			Reason = "no place along the rail line within " + std::to_string(static_cast<int>(O.SearchM)) + " m (" + (List.empty() ? std::string("nothing tried") : List) + ")";
			return false;
		}
		Out = Station();
		Out.Name = S.Name; Out.NameHi = S.NameHi; Out.Kind = Kind; Out.NodeId = S.Id;
		Out.Id = "S" + std::to_string(S.Id);
		Out.X = Best.X; Out.Y = Best.Y; Out.Z = Best.Z; Out.PsiDeg = Best.Psi; Out.Mirror = Best.Mirror;
		Out.NodeDist = std::hypot(Best.X - S.X, Best.Y - S.Y);
		Out.Earthwork = Best.Earth; Out.MaxStep = Best.Step; Out.RailDirection = true;
		Out.Fp = Fp; Out.Solid = Foot{ Sx0, Sx1, Ymin, Ymax };
		Out.Recipe = Recipe;
		Out.Bays = static_cast<int>(std::lround((Px1 - Px0) / K.N("bay")));
		(void)Dead;
		return true;
	}
}
