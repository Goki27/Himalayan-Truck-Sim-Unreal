// Acceptance tests of the signs (SG01-SG10): every board of a manifest measured against the FINAL road network and ground, with code that does not use the placer's search. A manifest that was planned
// on older roads (the producer's case: roads changed after the signs were made) fails here before it reaches the map. Docs/ROAD_SIGNS.md lists the tests.

#include "HtsSigns.h"

#include "HtsSignsGraph.h"
#include "HtsSignsInput.h"
#include "HtsSignsJson.h"
#include "HtsSignsNet.h"
#include "HtsSignsPlan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <unordered_set>

namespace HtsSigns
{
	namespace
	{
		constexpr double kBig = std::numeric_limits<double>::infinity();
		constexpr double TURN_BACK_DEG = 150.0;           // a line that names an arm turning back more than this is a U-turn, which no arrow of the kit announces
		double Radians(double D) { return D * (3.14159265358979323846 / 180.0); }

		/** The first offenders of a test, for the log. */
		struct Offenders
		{
			long long Count = 0;
			std::vector<std::string> First;
			void Add(const std::string& What) { ++Count; if (First.size() < 200) First.push_back(What); }
			std::string Text() const { std::string T; for (size_t I = 0; I < First.size() && I < 5; ++I) { if (!T.empty()) T += "; "; T += First[I]; } return T; }
		};

		double SegDist(const Net& N, size_t K, double X, double Y)
		{
			const double Abx = N.Bx[K] - N.Ax[K], Aby = N.By[K] - N.Ay[K];
			const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
			const double T = std::min(1.0, std::max(0.0, ((X - N.Ax[K]) * Abx + (Y - N.Ay[K]) * Aby) / L2));
			return std::hypot(X - (N.Ax[K] + T * Abx), Y - (N.Ay[K] + T * Aby));
		}

		/** Smallest (distance to a segment axis - its half width incl. shoulder; junction pads are discs) over the segments around a point, StructOnly: bridges and tunnels only. */
		double Clearance(const Net& N, double X, double Y, bool StructOnly)
		{
			const int Gx = static_cast<int>(FloorDiv(X, Net::Cell)), Gy = static_cast<int>(FloorDiv(Y, Net::Cell));
			double Best = kBig;
			for (int A = -1; A <= 1; ++A)
				for (int B = -1; B <= 1; ++B)
				{
					const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
					if (!C) continue;
					for (const int K : *C)
					{
						const int U = N.Su[static_cast<size_t>(K)];
						if (StructOnly && (U < 0 || !N.Roads[static_cast<size_t>(U)].Struct)) continue;
						Best = std::min(Best, SegDist(N, static_cast<size_t>(K), X, Y) - N.Hh[static_cast<size_t>(K)]);
					}
				}
			return Best;
		}

		/** Distance from a point to the centre line of the nearest road (Allowed: only these road indices). */
		double RoadDist(const Net& N, double X, double Y, const std::unordered_set<int>* Allowed)
		{
			const int Gx = static_cast<int>(FloorDiv(X, Net::Cell)), Gy = static_cast<int>(FloorDiv(Y, Net::Cell));
			double Best = kBig;
			for (int A = -2; A <= 2; ++A)
				for (int B = -2; B <= 2; ++B)
				{
					const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
					if (!C) continue;
					for (const int K : *C)
					{
						const int U = N.Su[static_cast<size_t>(K)];
						if (U < 0 || (Allowed && !Allowed->count(U))) continue;
						Best = std::min(Best, SegDist(N, static_cast<size_t>(K), X, Y));
					}
				}
			return Best;
		}

		/** The 27 footprint points of a board (the placer's rule: 9 along the board, the middle row and 0.4 m in front of and behind it). */
		std::vector<std::array<double, 2>> Footprint(double Px, double Py, double YawDeg, double W)
		{
			const double Fx = std::cos(Radians(YawDeg)), Fy = std::sin(Radians(YawDeg));
			const double Rx = Fy, Ry = -Fx;
			std::vector<std::array<double, 2>> Out;
			for (int Row = -1; Row <= 1; ++Row)
				for (int K = 0; K < 9; ++K)
				{
					const double U = -W / 2 + (W / 8.0) * static_cast<double>(K);
					Out.push_back({ Px + Rx * U + Fx * 0.4 * Row, Py + Ry * U + Fy * 0.4 * Row });
				}
			return Out;
		}

		std::string Where(const JValue& S) { char B[96]; std::snprintf(B, sizeof(B), " (%.0f, %.0f)", S.Num("x", 0), S.Num("y", 0)); return S.Str("id") + B; }

		void Add(AuditReport& R, const char* Id, const char* Name, double Value, double Limit, const char* Unit, bool Critical, const Offenders* Ex)
		{
			AuditTest T;
			T.Id = Id; T.Name = Name; T.Value = Value; T.Limit = Limit; T.Unit = Unit; T.Critical = Critical; T.Pass = Value <= Limit;
			if (Ex && !T.Pass) { T.Examples = Ex->Text(); T.Offenders = Ex->First; }
			R.Tests.push_back(std::move(T));
		}
	}

	int AuditReport::Failed() const { int N = 0; for (const AuditTest& T : Tests) N += T.Pass ? 0 : 1; return N; }
	int AuditReport::CriticalFailed() const { int N = 0; for (const AuditTest& T : Tests) N += (!T.Pass && T.Critical) ? 1 : 0; return N; }

	void AuditSigns(const Context& C, Planner& Pn, const JValue& Manifest, AuditReport& R, const RoadGraphIndex* Graph)
	{
		const Net& N = C.N;
		const JValue* Signs = Manifest.Get("signs");
		R = AuditReport();
		if (!Signs) return;
		R.Signs = static_cast<int>(Signs->A.size());
		std::unordered_map<int64_t, int> AtOfPlace;
		for (size_t I = 0; I < C.At.size(); ++I) AtOfPlace[C.Cand[static_cast<size_t>(C.At[I].Pi)].Id] = static_cast<int>(I);
		std::vector<std::array<double, 2>> Mouths;                                  // the two ends of every bridge and tunnel
		for (const Road& Rd : N.Roads)
			if (Rd.Struct && !Rd.P.empty()) { Mouths.push_back({ Rd.P.front().X, Rd.P.front().Y }); Mouths.push_back({ Rd.P.back().X, Rd.P.back().Y }); }

		Offenders OnRoad, TightEdge, OnDeck, Floating, Buried, WrongRoad, WrongFace, WrongArm, WrongArrow, NearMouth, GraphBad, TurnsBack;
		long long GraphLines = 0;
		long long Lines = 0, Dir = 0;
		double MinClear = kBig, MinMouth = kBig;
		long long Mouth25 = 0, Mouth50 = 0;
		std::vector<float> Via;
		for (const JValue& S : Signs->A)
		{
			const std::string Type = S.Str("type");
			const double X = S.Num("x", 0), Y = S.Num("y", 0), Z = S.Num("z", 0), Yaw = S.Num("yaw_deg", 0), W = S.Num("w", 1.0);
			const std::vector<std::array<double, 2>> Foot = Footprint(X, Y, Yaw, W);
			// in a lane / on a shoulder or a junction surface; the clearance the placer promised
			double Clear = kBig, OnStruct = kBig;
			for (const auto& P : Foot) { Clear = std::min(Clear, Clearance(N, P[0], P[1], false)); OnStruct = std::min(OnStruct, Clearance(N, P[0], P[1], true)); }
			MinClear = std::min(MinClear, Clear);
			if (Clear < 0.0) OnRoad.Add(Where(S) + " clearance " + std::to_string(Clear).substr(0, 5) + " m");
			if (Clear < CLEAR_EDGE - 0.05) TightEdge.Add(Where(S) + " clearance " + std::to_string(Clear).substr(0, 5) + " m");
			if (OnStruct < 1.0) OnDeck.Add(Where(S) + " " + std::to_string(OnStruct).substr(0, 5) + " m from a bridge or tunnel carriageway");
			// floating / buried: the posts and the footprint against the ground that is there now
			const double Fx = std::cos(Radians(Yaw)), Fy = std::sin(Radians(Yaw)), Rx = Fy, Ry = -Fx;
			std::vector<std::array<double, 2>> Posts;
			if (Type == "route") Posts.push_back({ X, Y });
			else { Posts.push_back({ X + Rx * (W / 2 - POST_INSET), Y + Ry * (W / 2 - POST_INSET) }); Posts.push_back({ X - Rx * (W / 2 - POST_INSET), Y - Ry * (W / 2 - POST_INSET) }); }
			double Gap = -kBig;
			for (const auto& P : Posts) Gap = std::max(Gap, (Z - POST_SINK) - C.G.At(P[0], P[1]));           // > 0: the post ends above the ground
			if (Gap > 0.05) Floating.Add(Where(S) + " post ends " + std::to_string(Gap).substr(0, 5) + " m above the ground");
			double Rise = -kBig;
			for (const auto& P : Foot) Rise = std::max(Rise, C.G.At(P[0], P[1]) - Z);
			if (Rise > FOOT_CLEAR + 0.05) Buried.Add(Where(S) + " ground " + std::to_string(Rise).substr(0, 5) + " m above the foot");
			// beside a bridge or tunnel mouth
			double Mouth = kBig;
			for (const auto& M : Mouths) Mouth = std::min(Mouth, std::hypot(M[0] - X, M[1] - Y));
			MinMouth = std::min(MinMouth, Mouth);
			if (Mouth <= 25.0) ++Mouth25;
			if (Mouth <= 50.0) ++Mouth50;
			if (Mouth <= 12.0) NearMouth.Add(Where(S) + " " + std::to_string(Mouth).substr(0, 5) + " m from a mouth");
			// beside the right road: the nearest carriageway is the road the board belongs to (or what it continues into)
			std::unordered_set<int> Allowed;
			Chain ArmChain;                                                        // dir boards: the approach, ending at the junction centre
			int Ia = -1, J = -1;
			const int64_t Uid = static_cast<int64_t>(S.Num("road", -1));
			if (Type == "dir")
			{
				++Dir;
				// the arm it serves: one of the two ends of its road that meets a junction (the junction number of the manifest is only valid on the network it was planned on); a road that
				// leaves and returns to the same junction has two arms: the board stands on the one whose chain passes it at the planned distance
				const int Ri = N.RoadOfUid(Uid);
				if (Ri < 0) { WrongRoad.Add(Where(S) + " road " + std::to_string(Uid) + " does not exist"); continue; }
				double BestScore = kBig;
				int BestNamed = -1;
				for (int Side = 0; Side < 2; ++Side)
				{
					const int Jc0 = N.NodeOf[static_cast<size_t>(Ri)][static_cast<size_t>(Side)];
					if (Jc0 >= static_cast<int>(N.J.size())) continue;
					const Junction& Jn0 = N.J[static_cast<size_t>(Jc0)];
					int Ai = -1;
					for (size_t K = 0; K < Jn0.Arms.size(); ++K) if (Jn0.Arms[K].Idx == Ri && Jn0.Arms[K].Side == Side) { Ai = static_cast<int>(K); break; }
					if (Ai < 0) continue;
					const Pt3 Jc{ Jn0.X, Jn0.Y, Jn0.Z };
					const std::vector<Piece> Pieces = Walk(N, Ri, Side, 320.0);
					Chain Cand = ReverseChain(MakeChain(Pieces, &Jc));
					// ranked by: how many of the lines name an arm of this junction, then how well the board fits the chain (planned lateral distance, facing the oncoming traffic)
					double Score = kBig;
					if (!Cand.P.empty())
					{
						const double Target = Cand.U.back() - S.Num("before_m", 0.0);
						size_t K = 0;
						for (size_t I = 1; I < Cand.U.size(); ++I) if (std::fabs(Cand.U[I] - Target) < std::fabs(Cand.U[K] - Target)) K = I;
						const double Face = std::acos(std::min(1.0, std::max(-1.0, -(std::cos(Radians(Yaw)) * Cand.T[K][0] + std::sin(Radians(Yaw)) * Cand.T[K][1])))) * (180.0 / 3.14159265358979323846);
						Score = std::fabs(std::hypot(Cand.P[K].X - X, Cand.P[K].Y - Y) - S.Num("lateral_m", 0.0)) + 0.1 * Face;
					}
					int Named = 0;
					if (const JValue* Ds = S.Get("dests"))
						for (const JValue& D : Ds->A)
						{
							const JValue* Ex = D.Get("exit");
							if (!Ex) continue;
							const double EU = Ex->K == JValue::Kind::Nums && Ex->V.size() >= 2 ? Ex->V[0] : (Ex->K == JValue::Kind::Arr && Ex->A.size() >= 2 ? Ex->A[0].N : -1.0);
							const double ES = Ex->K == JValue::Kind::Nums && Ex->V.size() >= 2 ? Ex->V[1] : (Ex->K == JValue::Kind::Arr && Ex->A.size() >= 2 ? Ex->A[1].N : -1.0);
							for (const Arm& A : Jn0.Arms) if (A.Uid == static_cast<int64_t>(EU) && A.Side == static_cast<int>(ES)) { ++Named; break; }
						}
					if (Ia < 0 || Named > BestNamed || (Named == BestNamed && Score < BestScore))
					{
						J = Jc0; Ia = Ai; BestScore = Score; BestNamed = Named; ArmChain = std::move(Cand);
						Allowed.clear();
						for (const Piece& Pc : Pieces) Allowed.insert(Pc.Road);
					}
				}
				if (Ia < 0) { WrongRoad.Add(Where(S) + " road " + std::to_string(Uid) + " does not end at a junction any more"); continue; }
			}
			else
			{
				const int Ri = N.RoadOfUid(Uid);
				if (Ri < 0) { WrongRoad.Add(Where(S) + " road " + std::to_string(Uid) + " does not exist"); continue; }
				// town and route boards stand on the road or 700 m of network from it (the placement walks on through straight ends, from a point in mid-road: which way it turns at a junction depends on that point)
				const std::vector<double> Dn = N.Dijkstra({ { N.NodeOf[static_cast<size_t>(Ri)][0], 0.0 }, { N.NodeOf[static_cast<size_t>(Ri)][1], 0.0 } }, 700.0);
				for (size_t U = 0; U < N.Roads.size(); ++U)
					if (std::min(Dn[static_cast<size_t>(N.NodeOf[U][0])], Dn[static_cast<size_t>(N.NodeOf[U][1])]) <= 700.0) Allowed.insert(static_cast<int>(U));
				Allowed.insert(Ri);
			}
			// the board stands where it was planned relative to its road: at the planned lateral distance from it (another road may run closer, on the far side of the verge)
			const double Lat = S.Num("lateral_m", 0.0), Mine = RoadDist(N, X, Y, &Allowed);
			if (Mine > Lat + 4.0) { WrongRoad.Add(Where(S) + " is " + std::to_string(Mine).substr(0, 5) + " m from road " + std::to_string(Uid) + " (planned " + std::to_string(Lat).substr(0, 5) + " m)"); continue; }
			if (Type != "dir") continue;
			// facing the oncoming traffic: the face is within the toe-in of the road's direction (back along the approach)
			const Junction& Jn = N.J[static_cast<size_t>(J)];
			const Arm& Appr = Jn.Arms[static_cast<size_t>(Ia)];
			{
				const Chain& Ch = ArmChain;
				// the chain sample the board was planned at: before_m back from the junction
				if (!Ch.P.empty())
				{
					const double Target = Ch.U.back() - S.Num("before_m", 0.0);
					size_t K = 0;
					for (size_t I = 1; I < Ch.U.size(); ++I) if (std::fabs(Ch.U[I] - Target) < std::fabs(Ch.U[K] - Target)) K = I;
					const double Bx = -Ch.T[K][0], By = -Ch.T[K][1];
					const double Ang = std::acos(std::min(1.0, std::max(-1.0, Fx * Bx + Fy * By))) * (180.0 / 3.14159265358979323846);
					if (Ang > MAX_TOE_DEG + 1.0) WrongFace.Add(Where(S) + " faces " + std::to_string(Ang).substr(0, 5) + " deg off the road");
				}
			}
			// every line names an arm of the junction along which its place is reached (shortest way), and its arrow is the turn onto that arm
			Pn.JunctionMatrix(J, Via);
			const size_t Na = Jn.Arms.size();
			const JValue* Dests = S.Get("dests");
			double Ta[2];
			{
				double Dx, Dy;
				N.ArmDir(Appr.Idx, Appr.Side, Dx, Dy);
				Ta[0] = -Dx; Ta[1] = -Dy;
			}
			if (Dests)
				for (const JValue& D : Dests->A)
				{
					++Lines;
					const std::string Name = D.Str("name");
					const JValue* Ex = D.Get("exit");
					int Ei = -1;
					double ExUid = -1.0, ExSide = -1.0;                         // [road uid, end]: a parsed file holds it as a number list, a document made by Run as an array of values
					if (Ex && Ex->K == JValue::Kind::Nums && Ex->V.size() >= 2) { ExUid = Ex->V[0]; ExSide = Ex->V[1]; }
					else if (Ex && Ex->K == JValue::Kind::Arr && Ex->A.size() >= 2) { ExUid = Ex->A[0].N; ExSide = Ex->A[1].N; }
					for (size_t Ai = 0; Ai < Na; ++Ai) if (Jn.Arms[Ai].Uid == static_cast<int64_t>(ExUid) && Jn.Arms[Ai].Side == static_cast<int>(ExSide)) { Ei = static_cast<int>(Ai); break; }
					if (Ei < 0) { WrongArm.Add(Where(S) + " '" + Name + "' names an arm that is not at the junction"); continue; }
					if (Ei == Ia) { WrongArm.Add(Where(S) + " '" + Name + "' names the road the board stands on"); continue; }
					const auto It = AtOfPlace.find(static_cast<int64_t>(D.Num("place", -1)));
					if (It == AtOfPlace.end()) { WrongArm.Add(Where(S) + " '" + Name + "' is not on the network any more"); continue; }
					double Best = kBig;
					for (size_t Ai = 0; Ai < Na; ++Ai) Best = std::min(Best, static_cast<double>(Via[Ai * static_cast<size_t>(Pn.P) + static_cast<size_t>(It->second)]));
					const double ViaMine = static_cast<double>(Via[static_cast<size_t>(Ei) * static_cast<size_t>(Pn.P) + static_cast<size_t>(It->second)]);
					if (!std::isfinite(ViaMine)) WrongArm.Add(Where(S) + " '" + Name + "' cannot be reached along its arm");
					else if (ViaMine > Best + 1.0) WrongArm.Add(Where(S) + " '" + Name + "' is " + std::to_string(ViaMine - Best).substr(0, 6) + " m shorter along another arm");
					double Dx, Dy;
					N.ArmDir(Jn.Arms[static_cast<size_t>(Ei)].Idx, Jn.Arms[static_cast<size_t>(Ei)].Side, Dx, Dy);
					const double Theta = Deg(std::atan2(Ta[0] * Dy - Ta[1] * Dx, Ta[0] * Dx + Ta[1] * Dy));
					if (std::fabs(Theta) > TURN_BACK_DEG) TurnsBack.Add(Where(S) + " '" + Name + "' names an arm that leaves " + std::to_string(std::fabs(Theta)).substr(0, 5) + " deg back along the approach");
					if (D.Str("arrow") != ArrowOf(Theta)) WrongArrow.Add(Where(S) + " '" + Name + "' shows " + D.Str("arrow") + ", the arm turns " + std::to_string(Theta).substr(0, 6) + " deg (" + ArrowOf(Theta) + ")");
					if (Graph)
					{
						// the lane graph: the approach and the named arm are roads of the graph, a connector leads from the one to the other, and its kind does not contradict the arrow
						++GraphLines;
						std::string GWhy;
						if (!GraphMovementOk(*Graph, N, Jn, Appr, Jn.Arms[static_cast<size_t>(Ei)], D.Str("arrow"), &GWhy)) GraphBad.Add(Where(S) + " '" + Name + "': " + GWhy);
					}
				}
		}
		Add(R, "SG01", "no board stands in a lane, on a shoulder or on a junction surface", static_cast<double>(OnRoad.Count), 0, "boards", true, &OnRoad);
		Add(R, "SG02", "every board keeps the edge clearance it was planned with (3 m)", static_cast<double>(TightEdge.Count), 0, "boards", false, &TightEdge);
		Add(R, "SG03", "no board stands on a bridge deck or in a tunnel", static_cast<double>(OnDeck.Count), 0, "boards", true, &OnDeck);
		Add(R, "SG04", "no board floats: the posts end in the ground that is there now", static_cast<double>(Floating.Count), 0, "boards", true, &Floating);
		Add(R, "SG05", "the ground does not rise into a board (at most 1.3 m above its foot)", static_cast<double>(Buried.Count), 0, "boards", false, &Buried);
		Add(R, "SG06", "every board stands beside the road it belongs to (the arm it serves) and its junction exists", static_cast<double>(WrongRoad.Count), 0, "boards", true, &WrongRoad);
		Add(R, "SG07", "every direction board faces the oncoming traffic of its road", static_cast<double>(WrongFace.Count), 0, "boards", false, &WrongFace);
		Add(R, "SG08", "every line of a direction board names an arm along which its place is reached by the shortest way", static_cast<double>(WrongArm.Count), 0, "lines", true, &WrongArm);
		Add(R, "SG09", "every arrow is the turn onto the arm its line names", static_cast<double>(WrongArrow.Count), 0, "lines", true, &WrongArrow);
		Add(R, "SG10", "no board within 12 m of a bridge or tunnel mouth", static_cast<double>(NearMouth.Count), 0, "boards", true, &NearMouth);
		Add(R, "SG12", "no line names an arm that turns back more than 150 degrees along the approach (a U-turn)", static_cast<double>(TurnsBack.Count), 0, "lines", true, &TurnsBack);
		if (Graph) Add(R, "SG11", "every line's arm is a movement of the lane graph (a connector from the approach to it) that agrees with the arrow", static_cast<double>(GraphBad.Count), 0, "lines", false, &GraphBad);
		R.Metrics.emplace_back("direction boards", static_cast<double>(Dir));
		R.Metrics.emplace_back("direction board lines", static_cast<double>(Lines));
		R.Metrics.emplace_back("boards within 25 m of a bridge or tunnel mouth", static_cast<double>(Mouth25));
		R.Metrics.emplace_back("boards within 50 m of a bridge or tunnel mouth", static_cast<double>(Mouth50));
		R.Metrics.emplace_back("nearest board to a mouth (m)", std::isfinite(MinMouth) ? MinMouth : -1.0);
		R.Metrics.emplace_back("smallest edge clearance of a board (m)", std::isfinite(MinClear) ? MinClear : -1.0);
	}

	std::string AuditJson(const AuditReport& R)
	{
		JValue Doc = JValue::Object();
		Doc.Add("signs", JValue::Int(R.Signs));
		JValue Tests = JValue::Array();
		for (const AuditTest& T : R.Tests)
		{
			JValue O = JValue::Object();
			O.Add("id", JValue::Text(T.Id)); O.Add("name", JValue::Text(T.Name)); O.Add("value", JValue::Dbl(T.Value)); O.Add("limit", JValue::Dbl(T.Limit)); O.Add("unit", JValue::Text(T.Unit));
			O.Add("pass", JValue::Bool(T.Pass)); O.Add("critical", JValue::Bool(T.Critical)); O.Add("examples", JValue::Text(T.Examples));
			JValue Off = JValue::Array();
			for (const std::string& L : T.Offenders) Off.Push(JValue::Text(L));
			O.Add("offenders", std::move(Off));
			Tests.Push(std::move(O));
		}
		Doc.Add("tests", std::move(Tests));
		JValue Met = JValue::Object();
		for (const auto& M : R.Metrics) Met.Add(M.first.c_str(), JValue::Dbl(M.second));
		Doc.Add("metrics", std::move(Met));
		std::string Out;
		Serialize(Doc, Out, false);
		return Out;
	}

	std::string AuditTable(const AuditReport& R)
	{
		std::string Out;
		char B[256];
		for (const AuditTest& T : R.Tests)
		{
			std::snprintf(B, sizeof(B), "%-5s %-4s %s: %.0f %s (limit %.0f)%s\n", T.Id.c_str(), T.Pass ? "ok" : (T.Critical ? "FAIL" : "warn"), T.Name.c_str(), T.Value, T.Unit.c_str(), T.Limit, T.Pass || T.Examples.empty() ? "" : (" -- " + T.Examples).c_str());
			Out += B;
		}
		for (const auto& M : R.Metrics) { std::snprintf(B, sizeof(B), "      %s: %.1f\n", M.first.c_str(), M.second); Out += B; }
		return Out;
	}

	bool Audit(const Options& Opt, const std::string& ManifestFile, AuditReport& Out, const LogFn& LogIn)
	{
		const LogFn Log = LogIn ? LogIn : LogFn([](const std::string&) {});
		std::string Text, Err;
		JValue Manifest;
		if (!ReadFile(ManifestFile, Text) || !ParseJson(Text.data(), Text.size(), Manifest, Err)) { Log("ERROR: cannot read " + ManifestFile + " " + Err); return false; }
		Context C;
		if (!Prepare(Opt, C, Log, Err)) { Log("ERROR: " + Err); return false; }
		Planner Pn(C.N, C.At, C.Cand);
		Pn.Build();
		RoadGraphIndex Graph;
		if (!Opt.GraphFile.empty())
		{
			if (!Graph.Load(Opt.GraphFile, Err)) { Log("ERROR: " + Err); return false; }
			Log("lane graph: " + std::to_string(Graph.JunctionCount()) + " junctions, " + std::to_string(Graph.ConnectorCount()) + " connectors");
		}
		AuditSigns(C, Pn, Manifest, Out, Opt.GraphFile.empty() ? nullptr : &Graph);
		return true;
	}

	bool AuditText(const AuditInputs& In, const std::string& ManifestJson, AuditReport& Out, std::string& Error)
	{
		JValue Manifest;
		if (!ParseJson(ManifestJson.data(), ManifestJson.size(), Manifest, Error)) return false;
		Context C;
		std::string Net = In.NetJson;
		if (!C.N.LoadText(Net, "network", Error)) return false;
		C.N.BuildIndex();
		C.N.BridgeGaps(90.0, 2);
		for (const AuditInputs::PlaceIn& P : In.Places)
		{
			Place Pl;
			Pl.Id = P.Id; Pl.Name = P.Name; Pl.X = P.X; Pl.Y = P.Y; Pl.Importance = P.Importance; Pl.Type = "town";
			if (P.Importance <= 3) C.Cand.push_back(Pl);
			C.Places.push_back(std::move(Pl));
		}
		Stamp St(C.N.Ax.size());
		C.At = AttachPlaces(C.N, St, C.Cand, 160.0);
		if (In.Ground) C.G.SetFunction(In.Ground);
		Planner Pn(C.N, C.At, C.Cand);
		Pn.Build();
		AuditSigns(C, Pn, Manifest, Out);
		return true;
	}
}
