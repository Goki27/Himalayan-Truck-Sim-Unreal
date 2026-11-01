#include "HtsGraphV2.h"

#include "HtsJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>

namespace Hts
{
	namespace
	{
		using Json::Document;
		using Json::Value;

		std::string GvNum(double V)
		{
			char B[48];
			std::snprintf(B, sizeof(B), "%.3f", V);
			return B;
		}

		std::string GvIdx(const char* Name, size_t I) { return std::string(Name) + "[" + std::to_string(I) + "]"; }

		/** The world builder's class of an OSM highway value (HtsRoadClasses.cpp table, "_link" stripped): 0 NH .. 5 TRK; anything else TRK. */
		int GvClassOf(std::string Highway)
		{
			const size_t L = Highway.find("_link");
			if (L != std::string::npos) Highway.erase(L, 5);
			if (Highway == "trunk" || Highway == "motorway") return 0;
			if (Highway == "primary") return 1;
			if (Highway == "secondary") return 2;
			if (Highway == "tertiary") return 3;
			if (Highway == "unclassified" || Highway == "residential" || Highway == "living_street" || Highway == "road") return 4;
			return 5;
		}

		// the world builder's N14 speed table (HtsRoadGraph.h FHtsRoadGraphOptions): km/h by class, hill = mean |grade| above 3 %, decks / tunnels capped
		constexpr double GvHillGrade = 0.03;
		constexpr double GvHillKmh[6] = { 50, 45, 40, 30, 25, 15 };
		constexpr double GvPlainKmh[6] = { 70, 60, 50, 40, 30, 20 };
		constexpr double GvBridgeCapKmh = 40.0, GvTunnelCapKmh = 50.0;
		constexpr double GvMinHw = 0.25;      // the v1 reader's smallest half width (a mesh that pinches shut keeps 25 cm: nothing drives there, as N14)
		constexpr double GvWindowM = 3.0;     // heading, curvature and grade over +-3 m (N14's grade window)
		constexpr double GvMaxCurv = 0.95;    // under the v1 reader's sharp-curve warning (1 / m)

		/** One way of the file in the game frame, one entry per sample. */
		struct GvWay
		{
			long long Id = 0;
			std::string Highway, Ref, Name;
			double WidthM = 0.0;
			int LanesTag = 0;
			bool bOneWay = false, bBridge = false, bTunnel = false;
			int MaxSpeed = 0;
			std::vector<double> S, X, Y, Z, Hw, Gl, Gr, Hdg, Curv, Grade;
			struct Run { double S0, S1; uint8_t Kind; };
			std::vector<Run> EdgeL, EdgeR;
			double Length() const { return S.back(); }
		};

		/** Index of the segment [I, I+1] that holds s (clamped). */
		size_t GvSeg(const std::vector<double>& S, double At)
		{
			if (At <= S.front()) return 0;
			if (At >= S.back()) return S.size() - 2;
			const size_t Hi = static_cast<size_t>(std::upper_bound(S.begin(), S.end(), At) - S.begin());
			return std::min(Hi - 1, S.size() - 2);
		}

		double GvAt(const GvWay& W, const std::vector<double>& V, double At)
		{
			const size_t I = GvSeg(W.S, At);
			const double T = Clamp01((At - W.S[I]) / std::max(1e-12, W.S[I + 1] - W.S[I]));
			return Lerp(V[I], V[I + 1], T);
		}

		Vec2 GvPos(const GvWay& W, double At) { return Vec2(GvAt(W, W.X, At), GvAt(W, W.Y, At)); }

		uint8_t GvKindAt(const std::vector<GvWay::Run>& Runs, double At)
		{
			for (const GvWay::Run& R : Runs)
				if (At >= R.S0 - 1e-6 && At <= R.S1 + 1e-6) return R.Kind;
			return static_cast<uint8_t>(Beyond::Open);
		}

		/** Heading, curvature and grade of every sample from the game-frame line (+-GvWindowM). */
		void GvDerive(GvWay& W)
		{
			const size_t N = W.S.size();
			const double L = W.Length();
			W.Hdg.resize(N);
			W.Curv.resize(N);
			W.Grade.resize(N);
			auto HdgAt = [&](double At) {
				const double A = Clamp(At - 0.5 * GvWindowM, 0.0, L), B = Clamp(At + 0.5 * GvWindowM, 0.0, L);
				const Vec2 D = GvPos(W, B) - GvPos(W, A);
				if (D.Length() > 1e-9) return std::atan2(D.Y, D.X);
				const size_t I = GvSeg(W.S, At);
				return std::atan2(W.Y[I + 1] - W.Y[I], W.X[I + 1] - W.X[I]);
			};
			for (size_t K = 0; K < N; ++K) W.Hdg[K] = HdgAt(W.S[K]);
			for (size_t K = 0; K < N; ++K)
			{
				const double A = Clamp(W.S[K] - GvWindowM, 0.0, L), B = Clamp(W.S[K] + GvWindowM, 0.0, L);
				W.Curv[K] = B - A > 1e-6 ? Clamp(AngleDelta(HdgAt(B), HdgAt(A)) / (B - A), -GvMaxCurv, GvMaxCurv) : 0.0;
				W.Grade[K] = B - A > 1e-6 ? Clamp((GvAt(W, W.Z, B) - GvAt(W, W.Z, A)) / (B - A), -1.4, 1.4) : 0.0;
			}
		}

		uint8_t GvEdgeKind(const std::string& K)
		{
			if (K == "wall" || K == "structure") return static_cast<uint8_t>(Beyond::Wall); // a bridge's parapet, a tunnel's wall
			if (K == "drop") return static_cast<uint8_t>(Beyond::Drop);
			return static_cast<uint8_t>(Beyond::Open); // open, unknown
		}

		/** A piece of a way between two cuts: [A, B] of the way's s, the node (index into the file's junctions) at each end or -1. */
		struct GvPiece
		{
			int Way = -1;
			double A = 0.0, B = 0.0;
			int NodeA = -1, NodeB = -1;
			double StepA = 0.0, StepB = 0.0;
			int Road = -1;
		};

		struct GvArm
		{
			int Piece = -1;
			int End = 0;   // 0 the piece's start, 1 its end
			double Away = 0.0;
			double Hw = 0.0;
			int Cls = 5;
		};

		void GvSight(GraphRoad& R, const GraphV2Options& O)
		{
			const int N = R.N();
			R.Sf.assign(static_cast<size_t>(N), 0.0);
			R.Sb.assign(static_cast<size_t>(N), 0.0);
			if (N < 2) return;
			// the stations every ~4 m are enough for a sight line (the proxy is coarse by design); the rest copy their neighbour
			std::vector<int> Keep{ 0 };
			for (int I = 1; I < N; ++I)
				if (R.S[static_cast<size_t>(I)] - R.S[static_cast<size_t>(Keep.back())] >= 4.0 || I == N - 1) Keep.push_back(I);
			const int M = static_cast<int>(Keep.size());
			auto Sight = [&](int From, int Step) {
				const int I = Keep[static_cast<size_t>(From)];
				const Vec2 Pa(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]);
				double Best = 0.0;
				for (int Jk = From + Step; Jk >= 0 && Jk < M; Jk += Step)
				{
					const int J = Keep[static_cast<size_t>(Jk)];
					const double Along = std::fabs(R.S[static_cast<size_t>(J)] - R.S[static_cast<size_t>(I)]);
					if (Along > O.SightCapM) { Best = O.SightCapM; break; }
					const Vec2 Pj(R.X[static_cast<size_t>(J)], R.Y[static_cast<size_t>(J)]);
					const Vec2 C = Pj - Pa;
					const double Cl = C.Length();
					bool bClear = true;
					if (Cl > 1e-6)
					{
						const Vec2 Left(C.Y / Cl, -C.X / Cl); // left of the chord in the game frame (y south): d positive to the left
						const bool bForward = Step > 0;
						for (int Kk = From + Step; Kk != Jk && bClear; Kk += Step)
						{
							const size_t K = static_cast<size_t>(Keep[static_cast<size_t>(Kk)]);
							const double Off = (Vec2(R.X[K], R.Y[K]) - Pa).Dot(Left);
							// the road bulges to one side of the chord: the inside of the bend is the other side, relative to the road's +s
							const bool bInsideIsRightOfS = bForward ? Off > 0.0 : Off < 0.0;
							const uint8_t Kind = bInsideIsRightOfS ? R.Br[K] : R.Bl[K];
							const double Room = R.Hw[K] + (Kind == static_cast<uint8_t>(Beyond::Wall) ? O.SightWallM : O.SightOpenM);
							if (std::fabs(Off) > Room) bClear = false;
						}
					}
					if (!bClear) break;
					Best = Along;
				}
				return Best;
			};
			std::vector<double> F(static_cast<size_t>(M)), B(static_cast<size_t>(M));
			for (int K = 0; K < M; ++K)
			{
				F[static_cast<size_t>(K)] = Sight(K, 1);
				B[static_cast<size_t>(K)] = Sight(K, -1);
			}
			for (int K = 0, I = 0; I < N; ++I)
			{
				while (K + 1 < M && Keep[static_cast<size_t>(K + 1)] <= I) ++K;
				const double Back = R.S[static_cast<size_t>(I)] - R.S[static_cast<size_t>(Keep[static_cast<size_t>(K)])];
				R.Sf[static_cast<size_t>(I)] = Max(0.0, F[static_cast<size_t>(K)] - Back);
				R.Sb[static_cast<size_t>(I)] = Min(O.SightCapM, B[static_cast<size_t>(K)] + Back);
			}
		}

		Vec2 GvLanePoint(const GraphRoad& R, int End, bool bArriving, int Lane)
		{
			const int Station = End == 0 ? 0 : R.N() - 1;
			const bool bForward = bArriving ? (End == 1) : (End == 0);
			return R.PointAt(Station, R.LaneCenterD(Station, bForward, Lane));
		}

		double GvTravelHeading(const GraphRoad& R, int End, bool bArriving)
		{
			const double H = R.Hdg[static_cast<size_t>(End == 0 ? 0 : R.N() - 1)];
			const bool bForward = bArriving ? (End == 1) : (End == 0);
			return bForward ? H : AngleDelta(H + Pi, 0.0);
		}

		int GvLanesArriving(const GraphRoad& R, int End) { return End == 1 ? R.LanesFwd : R.LanesBwd; }
		int GvLanesLeaving(const GraphRoad& R, int End) { return End == 0 ? R.LanesFwd : R.LanesBwd; }

		void GvSampleConnector(const GraphConnector& C, int Count, std::vector<Vec2>& Pts, std::vector<double>& S)
		{
			Pts.clear();
			S.clear();
			double Acc = 0.0;
			for (int I = 0; I <= Count; ++I)
			{
				const Vec2 P = C.BezierPoint(static_cast<double>(I) / Count).XY();
				if (I > 0) Acc += (P - Pts.back()).Length();
				Pts.push_back(P);
				S.push_back(Acc);
			}
		}

		bool GvSegCross(Vec2 A, Vec2 B, Vec2 C, Vec2 D, double& TA, double& TB)
		{
			const Vec2 R = B - A, Sv = D - C;
			const double Den = R.Cross(Sv);
			if (std::fabs(Den) < 1e-12) return false;
			const Vec2 Q = C - A;
			TA = Q.Cross(Sv) / Den;
			TB = Q.Cross(R) / Den;
			return TA >= 0.0 && TA <= 1.0 && TB >= 0.0 && TB <= 1.0;
		}

		/** Conflicts between the connectors [First, Last) of one junction (the same rules as the test builders' AddJunction: diverge, merge, crossing). */
		void GvConflicts(RoadGraph& G, size_t First, size_t Last)
		{
			std::vector<std::vector<Vec2>> P(Last - First);
			std::vector<std::vector<double>> S(Last - First);
			for (size_t I = First; I < Last; ++I) GvSampleConnector(G.Connectors[I], 48, P[I - First], S[I - First]);
			for (size_t I = First; I < Last; ++I)
				for (size_t K = I + 1; K < Last; ++K)
				{
					GraphConnector& CI = G.Connectors[I];
					GraphConnector& CK = G.Connectors[K];
					GraphConflict X, Y;
					X.Other = static_cast<int>(K);
					Y.Other = static_cast<int>(I);
					if (CI.FromRoad == CK.FromRoad && CI.FromEnd == CK.FromEnd && CI.FromLane == CK.FromLane)
						X.Kind = Y.Kind = ConflictKind::Diverge;
					else if (CI.ToRoad == CK.ToRoad && CI.ToEnd == CK.ToEnd && CI.ToLane == CK.ToLane)
					{
						X.Kind = Y.Kind = ConflictKind::Merge;
						X.S = Y.So = CI.Len;
						X.So = Y.S = CK.Len;
					}
					else
					{
						const std::vector<Vec2>& PA = P[I - First];
						const std::vector<Vec2>& PB = P[K - First];
						bool bFound = false;
						for (size_t A = 0; A + 1 < PA.size() && !bFound; ++A)
							for (size_t B = 0; B + 1 < PB.size() && !bFound; ++B)
							{
								double TA = 0.0, TB = 0.0;
								if (GvSegCross(PA[A], PA[A + 1], PB[B], PB[B + 1], TA, TB))
								{
									X.Kind = Y.Kind = ConflictKind::Cross;
									X.S = Y.So = Min(CI.Len, S[I - First][A] + TA * (S[I - First][A + 1] - S[I - First][A]));
									X.So = Y.S = Min(CK.Len, S[K - First][B] + TB * (S[K - First][B + 1] - S[K - First][B]));
									bFound = true;
								}
							}
						if (!bFound) continue;
					}
					CI.Conflicts.push_back(X);
					CK.Conflicts.push_back(Y);
				}
		}

		bool GvNumber(const Document& D, const Value& Obj, const char* Key, double& Out)
		{
			const Value* V = D.Find(Obj, Key);
			if (V == nullptr || !D.IsNumber(*V)) return false;
			Out = V->Num;
			return true;
		}

		bool GvTruthy(const Document& D, const Value* V)
		{
			if (V == nullptr) return false;
			if (D.IsBool(*V)) return V->Num != 0.0;
			if (D.IsString(*V)) { const std::string& T = D.Text(*V); return T == "yes" || T == "true" || T == "1"; }
			return false;
		}

		int GvIntText(const Document& D, const Value* V)
		{
			if (V == nullptr) return 0;
			if (D.IsNumber(*V)) return static_cast<int>(V->Num);
			if (D.IsString(*V)) return std::atoi(D.Text(*V).c_str());
			return 0;
		}

		/** Parses the ways; false (with faults) on any error. */
		bool GvReadWays(const Document& D, const Value& Roads, std::vector<GvWay>& Ways, FaultList& F, int& Narrowed, int& Duplicates)
		{
			const size_t N = D.Size(Roads);
			Ways.resize(N);
			for (size_t I = 0; I < N; ++I)
			{
				const std::string P = GvIdx("roads", I);
				const Value& R = D.Item(Roads, I);
				if (!D.IsObject(R)) { F.Error("bad_type", P, "is not an object"); return false; }
				GvWay& W = Ways[I];
				double Id = 0.0;
				if (GvNumber(D, R, "way", Id)) W.Id = static_cast<long long>(Id);
				if (const Value* H = D.Find(R, "highway")) W.Highway = D.Text(*H);
				const Value* Tags = D.Find(R, "tags");
				if (Tags && D.IsObject(*Tags))
				{
					if (const Value* Rf = D.Find(*Tags, "ref")) W.Ref = D.Text(*Rf);
					if (const Value* Nm = D.Find(*Tags, "name")) W.Name = D.Text(*Nm);
					W.MaxSpeed = GvIntText(D, D.Find(*Tags, "maxspeed"));
					W.LanesTag = GvIntText(D, D.Find(*Tags, "lanes"));
				}
				if (W.LanesTag <= 0) W.LanesTag = GvIntText(D, D.Find(R, "lanes"));
				if (const Value* Wd = D.Find(R, "width")) GvNumber(D, *Wd, "final_m", W.WidthM);
				W.bOneWay = GvTruthy(D, D.Find(R, "oneway"));
				W.bBridge = GvTruthy(D, D.Find(R, "bridge"));
				W.bTunnel = GvTruthy(D, D.Find(R, "tunnel"));
				const Value* Samples = D.Find(R, "samples");
				if (Samples == nullptr) { F.Error("missing_key", P, "has no samples"); return false; }
				if (!D.IsItemArray(*Samples) || D.Size(*Samples) < 2) { F.Error("bad_length", P + ".samples", "needs two samples or more"); return false; }
				const size_t Ns = D.Size(*Samples);
				for (size_t K = 0; K < Ns; ++K)
				{
					const Value& Sv = D.Item(*Samples, K);
					const std::vector<double>& V = D.Numbers(Sv);
					if (!D.IsNumberArray(Sv) || V.size() < 8 || V.size() > 10) { F.Error("bad_length", GvIdx((P + ".samples").c_str(), K), "a sample is [s, x, y, z, hw, curv, ml, mr] or with gl, gr"); return false; }
					for (double X : V)
						if (!IsFinite(X) || std::fabs(X) > 1.0e7) { F.Error("range", GvIdx((P + ".samples").c_str(), K), "a number out of range"); return false; }
					if (!(V[4] > 0.0) || V[4] > 25.0 || V[6] < 0.0 || V[7] < 0.0) { F.Error("range", GvIdx((P + ".samples").c_str(), K), "hw must be in (0, 25] and ml / mr not negative"); return false; }
					if (!W.S.empty() && V[0] <= W.S.back() + 1e-3 && V[0] >= W.S.back() - 1e-3)
					{
						// the same station twice (road's writer repeats the station where two pieces of a way join, 1 mm apart): one station, the narrower lanes
						W.Hw.back() = Max(GvMinHw, Min(W.Hw.back(), Min(V[4], Min(V[6], V[7]))));
						++Duplicates;
						continue;
					}
					if (!W.S.empty() && !(V[0] > W.S.back())) { F.Error("not_increasing", GvIdx((P + ".samples").c_str(), K), "s does not increase"); return false; }
					W.S.push_back(V[0]);
					W.X.push_back(V[1]);  // the level's metres (Unreal x east, y south) = (grid x, -grid y): road's game frame plus its offset (HtsCorridorRoads.h)
					W.Y.push_back(-V[2]);
					W.Z.push_back(V[3]);
					W.Hw.push_back(Max(GvMinHw, Min(V[4], Min(V[6], V[7]))));
					W.Gl.push_back(V.size() >= 10 ? V[8] : 0.0);
					W.Gr.push_back(V.size() >= 10 ? V[9] : 0.0);
					if (V[4] - W.Hw.back() > 0.01) ++Narrowed;
				}
				if (W.S.size() < 2) { F.Error("bad_length", P + ".samples", "needs two different stations or more"); return false; }
				const double S0 = W.S.front();
				for (double& Sk : W.S) Sk -= S0; // the reader's roads start at s 0
				for (int Side = 0; Side < 2; ++Side)
				{
					const Value* E = D.Find(R, Side == 0 ? "edge_l" : "edge_r");
					if (E == nullptr || !D.IsItemArray(*E)) continue;
					for (size_t K = 0; K < D.Size(*E); ++K)
					{
						const Value& Run = D.Item(*E, K);
						if (!D.IsItemArray(Run) || D.Size(Run) < 3) continue;
						const Value& A = D.Item(Run, 0);
						const Value& B = D.Item(Run, 1);
						if (!D.IsNumber(A) || !D.IsNumber(B)) continue;
						(Side == 0 ? W.EdgeL : W.EdgeR).push_back({ A.Num - S0, B.Num - S0, GvEdgeKind(D.Text(D.Item(Run, 2))) });
					}
				}
				GvDerive(W);
			}
			return true;
		}

		/** Builds the road of a piece from the way's stations in [A + StepA, B - StepB]. */
		void GvMakeRoad(const GvWay& W, const GvPiece& Pc, int Uid, const GraphV2Options& O, GraphRoad& R)
		{
			const double A = Pc.A + Pc.StepA, B = Pc.B - Pc.StepB;
			R.Uid = Uid;
			char Key[64];
			std::snprintf(Key, sizeof(Key), "%lld.%d@%.1f", W.Id, Pc.Way, Pc.A); // way . record of the file @ s: one OSM way can fill several records
			R.Key = Key;
			R.Ref = W.Ref;
			R.Name = W.Name;
			R.Cls = GvClassOf(W.Highway);
			R.Structure = W.bTunnel ? StructureKind::Tunnel : W.bBridge ? StructureKind::Bridge : StructureKind::None;
			// lanes as N14's LaneCounts: a one-way road has its lanes one way (the lanes tag, at most 3); a two-way road one lane each way unless it has 4 or more
			if (W.bOneWay)
			{
				R.OneWay = 1;
				R.LanesFwd = W.LanesTag >= 2 ? std::min(W.LanesTag, 3) : 1;
				R.LanesBwd = 0;
			}
			else
			{
				R.OneWay = 0;
				R.LanesFwd = R.LanesBwd = W.LanesTag >= 4 ? W.LanesTag / 2 : 1;
			}
			std::vector<double> At{ A };
			for (double Sk : W.S)
				if (Sk > A + 1e-3 && Sk < B - 1e-3) At.push_back(Sk);
			At.push_back(B);
			const size_t N = At.size();
			for (std::vector<double>* V : { &R.S, &R.X, &R.Y, &R.Z, &R.Hdg, &R.Curv, &R.Grade, &R.Hw, &R.El, &R.Er, &R.Vl, &R.Vr, &R.Dl, &R.Dr }) V->resize(N);
			R.Bl.resize(N);
			R.Br.resize(N);
			for (size_t K = 0; K < N; ++K)
			{
				const double S = At[K];
				const size_t I = GvSeg(W.S, S);
				const double T = Clamp01((S - W.S[I]) / std::max(1e-12, W.S[I + 1] - W.S[I]));
				R.S[K] = S - A;
				R.X[K] = Lerp(W.X[I], W.X[I + 1], T);
				R.Y[K] = Lerp(W.Y[I], W.Y[I + 1], T);
				R.Z[K] = Lerp(W.Z[I], W.Z[I + 1], T);
				R.Hdg[K] = AngleDelta(W.Hdg[I] + AngleDelta(W.Hdg[I + 1], W.Hdg[I]) * T, 0.0);
				R.Curv[K] = Lerp(W.Curv[I], W.Curv[I + 1], T);
				R.Grade[K] = Lerp(W.Grade[I], W.Grade[I + 1], T);
				R.Hw[K] = Lerp(W.Hw[I], W.Hw[I + 1], T);
				R.El[K] = R.Er[K] = R.Hw[K]; // the corridor builds no paved shoulder: the drivable surface is the lanes
				R.Bl[K] = GvKindAt(W.EdgeL, S);
				R.Br[K] = GvKindAt(W.EdgeR, S);
				R.Vl[K] = R.Bl[K] == static_cast<uint8_t>(Beyond::Open) ? O.OpenVergeM : 0.0;
				R.Vr[K] = R.Br[K] == static_cast<uint8_t>(Beyond::Open) ? O.OpenVergeM : 0.0;
				R.Dl[K] = R.Bl[K] == static_cast<uint8_t>(Beyond::Drop) ? Max(0.0, -Lerp(W.Gl[I], W.Gl[I + 1], T)) : 0.0;
				R.Dr[K] = R.Br[K] == static_cast<uint8_t>(Beyond::Drop) ? Max(0.0, -Lerp(W.Gr[I], W.Gr[I + 1], T)) : 0.0;
			}
			double SumHw = 0.0, SumAbsGrade = 0.0;
			for (size_t K = 0; K < N; ++K) { SumHw += R.Hw[K]; SumAbsGrade += std::fabs(R.Grade[K]); }
			R.Width = 2.0 * SumHw / static_cast<double>(N);
			const int C = ClampInt(R.Cls, 0, 5);
			double V = SumAbsGrade / static_cast<double>(N) > GvHillGrade ? GvHillKmh[C] : GvPlainKmh[C];
			if (W.MaxSpeed > 0) V = Clamp(static_cast<double>(W.MaxSpeed), 5.0, 200.0);
			if (R.Structure == StructureKind::Tunnel) V = Min(V, GvTunnelCapKmh);
			else if (R.Structure == StructureKind::Bridge) V = Min(V, GvBridgeCapKmh);
			R.SpeedKmh = V;
			GvSight(R, O);
		}
	}

	bool FrameFromTerrainJson(std::string_view Text, GraphV2Frame& Out, std::string& OutError)
	{
		Document D;
		Json::ParseError E;
		if (!D.Parse(Text, E)) { OutError = E.ToString(); return false; }
		if (!D.IsObject(D.Root)) { OutError = "not an object"; return false; }
		double Verts = 0.0, Quad = 0.0, X0 = 0.0, Y0 = 0.0;
		if (!GvNumber(D, D.Root, "verts", Verts) || !GvNumber(D, D.Root, "quad_m", Quad) || !GvNumber(D, D.Root, "x0_m", X0) || !GvNumber(D, D.Root, "y0_m", Y0))
		{
			OutError = "needs verts, quad_m, x0_m and y0_m";
			return false;
		}
		if (!(Verts >= 2.0 && Verts <= 100000.0) || !(Quad > 0.0 && Quad <= 1000.0) || std::fabs(X0) > 1.0e7 || std::fabs(Y0) > 1.0e7)
		{
			OutError = "verts, quad_m, x0_m or y0_m out of range";
			return false;
		}
		const double Half = 0.5 * (Verts - 1.0) * Quad;
		Out.OffX = X0 + Half;
		Out.OffY = -Y0 + Half;
		return true;
	}

	bool LoadGraphV2(std::string_view Text, const GraphV2Frame& /*Frame: the stations need no offset (the level's metres), the caller logs it*/, RoadGraph& Out, FaultList& Faults, GraphV2Stats* OutStats, const GraphV2Options& O)
	{
		Out.Clear();
		GraphV2Stats St;
		Document D;
		{
			Json::ParseError E;
			Json::ParseOptions Po;
			Po.bAllowMixedArrays = true; // the edge runs are [s0, s1, "kind", slope]
			if (!D.Parse(Text, E, Po)) { Faults.Error("parse", "", E.ToString()); return false; }
		}
		if (!D.IsObject(D.Root)) { Faults.Error("bad_type", "", "the file is not a JSON object"); return false; }
		double Schema = 0.0;
		if (!GvNumber(D, D.Root, "schema", Schema)) { Faults.Error("missing_key", "schema", "no schema number"); return false; }
		if (Schema != 2.0) { Faults.Error("unsupported_version", "schema", "schema " + GvNum(Schema) + ", this reader reads 2"); return false; }
		const Value* RoadsV = D.Find(D.Root, "roads");
		if (RoadsV == nullptr) { Faults.Error("missing_key", "roads", "no roads"); return false; }
		if (!D.IsItemArray(*RoadsV) || D.Size(*RoadsV) == 0) { Faults.Error("empty", "roads", "no road in the file"); return false; }

		std::vector<GvWay> Ways;
		if (!GvReadWays(D, *RoadsV, Ways, Faults, St.NarrowedStations, St.DuplicateStations)) return false;
		St.Ways = static_cast<int>(Ways.size());
		for (const GvWay& W : Ways) St.NarrowWays += W.WidthM < 5.4 ? 1 : 0;

		// ---- the cuts: every node a way shares, at its s (snapped to the way's ends)
		std::vector<std::vector<std::pair<double, int>>> Cuts(Ways.size()); // per way: (s, node)
		const Value* NodesV = D.Find(D.Root, "junctions");
		const size_t NodeCount = NodesV != nullptr && D.IsItemArray(*NodesV) ? D.Size(*NodesV) : 0;
		std::vector<Vec3> NodeAt(NodeCount, Vec3(0.0, 0.0, 0.0));
		for (size_t Nd = 0; Nd < NodeCount; ++Nd)
		{
			const Value& Node = D.Item(*NodesV, Nd);
			const Value* List = D.IsObject(Node) ? D.Find(Node, "roads") : nullptr;
			if (List == nullptr || !D.IsItemArray(*List)) { Faults.Error("bad_type", GvIdx("junctions", Nd), "needs a roads list"); return false; }
			for (size_t K = 0; K < D.Size(*List); ++K)
			{
				const Value& E = D.Item(*List, K);
				double Rd = -1.0, S = -1.0;
				const std::string P = GvIdx("junctions", Nd) + "." + GvIdx("roads", K);
				if (!D.IsObject(E) || !GvNumber(D, E, "road", Rd) || !GvNumber(D, E, "s", S)) { Faults.Error("missing_key", P, "needs road and s"); return false; }
				if (!(Rd >= 0.0 && Rd < static_cast<double>(Ways.size())) || Rd != std::floor(Rd)) { Faults.Error("range", P, "road " + GvNum(Rd) + " is not in the file"); return false; }
				const GvWay& W = Ways[static_cast<size_t>(Rd)];
				// the file's s is the way's own chainage (its first sample's s is 0 in road's writer; GvReadWays moved it there too)
				if (!(S >= -O.EndSnapM && S <= W.Length() + O.EndSnapM)) { Faults.Error("range", P, "s " + GvNum(S) + " is off the road (length " + GvNum(W.Length()) + ")"); return false; }
				const double Sc = S <= O.EndSnapM ? 0.0 : S >= W.Length() - O.EndSnapM ? W.Length() : S;
				Cuts[static_cast<size_t>(Rd)].push_back({ Sc, static_cast<int>(Nd) });
				const Vec2 P2 = GvPos(W, Sc);
				NodeAt[Nd] = Vec3(P2.X, P2.Y, GvAt(W, W.Z, Sc));
			}
		}

		// ---- pieces between cuts
		std::vector<GvPiece> Pieces;
		for (size_t Wi = 0; Wi < Ways.size(); ++Wi)
		{
			std::vector<std::pair<double, int>>& C = Cuts[Wi];
			std::sort(C.begin(), C.end());
			const double L = Ways[Wi].Length();
			std::vector<std::pair<double, int>> Marks;
			if (C.empty() || C.front().first > 0.0) Marks.push_back({ 0.0, -1 });
			for (const auto& Cut : C)
				if (Marks.empty() || Cut.first > Marks.back().first + 1e-6) Marks.push_back(Cut);
				else if (Marks.back().second < 0) Marks.back().second = Cut.second; // a node on the free start
			if (Marks.back().first < L - 1e-6) Marks.push_back({ L, -1 });
			for (size_t K = 0; K + 1 < Marks.size(); ++K)
			{
				GvPiece Pc;
				Pc.Way = static_cast<int>(Wi);
				Pc.A = Marks[K].first;
				Pc.B = Marks[K + 1].first;
				Pc.NodeA = Marks[K].second;
				Pc.NodeB = Marks[K + 1].second;
				Pieces.push_back(Pc);
			}
		}

		// ---- arms at the nodes, and how far each steps back
		std::vector<std::vector<GvArm>> Arms(NodeCount);
		for (size_t P = 0; P < Pieces.size(); ++P)
		{
			const GvPiece& Pc = Pieces[P];
			const GvWay& W = Ways[static_cast<size_t>(Pc.Way)];
			const double In = Min(5.0, 0.5 * (Pc.B - Pc.A));
			for (int End = 0; End < 2; ++End)
			{
				const int Nd = End == 0 ? Pc.NodeA : Pc.NodeB;
				if (Nd < 0) continue;
				GvArm A;
				A.Piece = static_cast<int>(P);
				A.End = End;
				const double S0 = End == 0 ? Pc.A : Pc.B, S1 = End == 0 ? Pc.A + In : Pc.B - In;
				const Vec2 D2 = GvPos(W, S1) - GvPos(W, S0);
				A.Away = std::atan2(D2.Y, D2.X);
				A.Hw = GvAt(W, W.Hw, S0);
				A.Cls = GvClassOf(W.Highway);
				Arms[static_cast<size_t>(Nd)].push_back(A);
			}
		}
		for (size_t Nd = 0; Nd < NodeCount; ++Nd)
		{
			std::vector<GvArm>& As = Arms[Nd];
			if (As.size() < 2) continue;
			for (size_t I = 0; I < As.size(); ++I)
			{
				double Step = O.JointStepM;
				if (As.size() >= 3)
				{
					// where the carriageway edges of this arm and its two angular neighbours part: (b + a cos t) / sin t along this arm
					double MaxHw = 0.0, Need = 0.0;
					for (const GvArm& B : As) MaxHw = Max(MaxHw, B.Hw);
					for (size_t K = 0; K < As.size(); ++K)
					{
						if (K == I) continue;
						const double T = std::fabs(AngleDelta(As[K].Away, As[I].Away));
						if (T > 150.0 * Pi / 180.0) continue; // nearly straight across: the two carriageways do not overlap at the node
						const double Sn = std::sin(T);
						Need = Max(Need, Sn > 1e-3 ? (As[K].Hw + As[I].Hw * std::cos(T)) / Sn : O.JunctionMaxR);
					}
					Step = Clamp(Max(Need, MaxHw) + O.JunctionPadM, 0.0, O.JunctionMaxR);
				}
				GvPiece& Pc = Pieces[static_cast<size_t>(As[I].Piece)];
				Step = Min(Step, O.MaxStepShare * (Pc.B - Pc.A));
				(As[I].End == 0 ? Pc.StepA : Pc.StepB) = Step;
			}
		}

		// ---- the roads
		RoadGraph G;
		G.Version = 1;
		G.Region = "corridor";
		G.Run = "graph_v2";
		G.DriveSide = "left";
		for (size_t P = 0; P < Pieces.size(); ++P)
		{
			Pieces[P].Road = static_cast<int>(G.Roads.size());
			G.Roads.emplace_back();
			GvMakeRoad(Ways[static_cast<size_t>(Pieces[P].Way)], Pieces[P], static_cast<int>(P) + 1, O, G.Roads.back());
			const GraphRoad& R = G.Roads.back();
			for (size_t K = 0; K < static_cast<size_t>(R.N()); ++K)
				if (std::fabs(R.Grade[K]) > O.SteepGrade) { ++St.SteepRoads; break; }
		}

		// ---- junctions, joints, connectors
		for (size_t Nd = 0; Nd < NodeCount; ++Nd)
		{
			const std::vector<GvArm>& As = Arms[Nd];
			if (As.size() < 2) continue;
			const int JIndex = static_cast<int>(G.Junctions.size());
			GraphJunction J;
			J.X = NodeAt[Nd].X;
			J.Y = NodeAt[Nd].Y;
			J.Z = NodeAt[Nd].Z;
			J.Kind = As.size() == 2 ? JunctionKind::Joint : As.size() == 3 ? JunctionKind::T : As.size() == 4 ? JunctionKind::X : JunctionKind::N;
			J.Control = ControlKind::Priority;
			(As.size() == 2 ? St.Joints : St.Junctions) += 1;
			// the main road through: the pair of arms of the best class, then the straightest; its two arms have priority, the others give way
			size_t MainA = 0, MainB = 1;
			if (As.size() >= 3)
			{
				double Best = -1e18;
				for (size_t A = 0; A < As.size(); ++A)
					for (size_t B = A + 1; B < As.size(); ++B)
					{
						const double Score = -100.0 * std::max(As[A].Cls, As[B].Cls) - 10.0 * (As[A].Cls + As[B].Cls) + std::fabs(AngleDelta(As[A].Away, As[B].Away));
						if (Score > Best) { Best = Score; MainA = A; MainB = B; }
					}
			}
			double R = 0.0;
			for (size_t A = 0; A < As.size(); ++A)
			{
				const GvPiece& Pc = Pieces[static_cast<size_t>(As[A].Piece)];
				GraphRoad& Rd = G.Roads[static_cast<size_t>(Pc.Road)];
				(As[A].End == 0 ? Rd.FromJ : Rd.ToJ) = JIndex;
				GraphArm Arm;
				Arm.Road = Pc.Road;
				Arm.End = As[A].End;
				Arm.Width = Rd.Width;
				const bool bMain = As.size() < 3 || A == MainA || A == MainB;
				Arm.Rank = bMain ? 0 : 1;
				Arm.Control = bMain ? ControlKind::Priority : ControlKind::GiveWay;
				Arm.Hdg = GvTravelHeading(Rd, Arm.End, true);
				J.Arms.push_back(Arm);
				R = Max(R, As[A].End == 0 ? Pc.StepA : Pc.StepB);
			}
			J.R = Max(R, 0.5);
			for (int I = 0; I < 12; ++I)
			{
				const double An = -2.0 * Pi * I / 12.0;
				J.Outline.push_back(Vec2(J.X + J.R * std::cos(An), J.Y + J.R * std::sin(An)));
			}
			G.Junctions.push_back(J);
			const size_t First = G.Connectors.size();
			for (size_t A = 0; A < J.Arms.size(); ++A)
				for (size_t B = 0; B < J.Arms.size(); ++B)
				{
					if (A == B) continue;
					const GraphArm& Fa = J.Arms[A];
					const GraphArm& Tb = J.Arms[B];
					const GraphRoad& RA = G.Roads[static_cast<size_t>(Fa.Road)];
					const GraphRoad& RB = G.Roads[static_cast<size_t>(Tb.Road)];
					const int In = GvLanesArriving(RA, Fa.End), Outn = GvLanesLeaving(RB, Tb.End);
					if (In < 1 || Outn < 1) continue;
					const double HIn = GvTravelHeading(RA, Fa.End, true), HOut = GvTravelHeading(RB, Tb.End, false);
					const double Turn = AngleDelta(HOut, HIn); // positive turns right
					ConnectorKind Kind = ConnectorKind::Straight;
					if (std::fabs(Turn) > 2.8) Kind = ConnectorKind::UTurn;
					else if (Turn > 0.5) Kind = ConnectorKind::Right;
					else if (Turn < -0.5) Kind = ConnectorKind::Left;
					if (Kind == ConnectorKind::UTurn && J.Arms.size() >= 3) continue; // no U-turn through a junction (a joint folding back on itself keeps its way on)
					for (int Lane = 0; Lane < In; ++Lane)
					{
						GraphConnector C;
						C.J = JIndex;
						C.FromRoad = Fa.Road;
						C.FromEnd = Fa.End;
						C.FromLane = Lane;
						C.ToRoad = Tb.Road;
						C.ToEnd = Tb.End;
						C.ToLane = std::min(Lane, Outn - 1);
						C.Kind = Kind;
						const Vec2 P0 = GvLanePoint(RA, C.FromEnd, true, C.FromLane);
						const Vec2 P3 = GvLanePoint(RB, C.ToEnd, false, C.ToLane);
						const double H = Max(0.2, 0.38 * (P3 - P0).Length());
						const Vec2 P1 = P0 + DirOfHeading(HIn) * H;
						const Vec2 P2 = P3 - DirOfHeading(HOut) * H;
						const double Z0 = RA.Z[static_cast<size_t>(C.FromEnd == 0 ? 0 : RA.N() - 1)];
						const double Z3 = RB.Z[static_cast<size_t>(C.ToEnd == 0 ? 0 : RB.N() - 1)];
						const double Bez[12] = { P0.X, P0.Y, Z0, P1.X, P1.Y, Lerp(Z0, Z3, 1.0 / 3.0), P2.X, P2.Y, Lerp(Z0, Z3, 2.0 / 3.0), P3.X, P3.Y, Z3 };
						std::copy(Bez, Bez + 12, C.Bez);
						std::vector<Vec2> Pts;
						std::vector<double> S;
						GvSampleConnector(C, 32, Pts, S);
						C.Len = Max(0.05, S.back());
						C.VmaxKmh = Kind == ConnectorKind::Straight ? Min(RA.SpeedKmh, RB.SpeedKmh) : Min(20.0, Min(RA.SpeedKmh, RB.SpeedKmh));
						C.Rank = Fa.Rank + (Kind == ConnectorKind::Right ? 1 : 0); // drive on the left: the right turn crosses the oncoming lane
						G.Connectors.push_back(C);
					}
				}
			GvConflicts(G, First, G.Connectors.size());
		}

		// ---- components (roads joined through junctions) and their spawn flag
		{
			std::vector<int> Up(G.Roads.size());
			std::iota(Up.begin(), Up.end(), 0);
			auto Find = [&](int X) { while (Up[static_cast<size_t>(X)] != X) X = Up[static_cast<size_t>(X)] = Up[static_cast<size_t>(Up[static_cast<size_t>(X)])]; return X; };
			for (const GraphJunction& J : G.Junctions)
				for (size_t A = 1; A < J.Arms.size(); ++A) Up[static_cast<size_t>(Find(J.Arms[A].Road))] = Find(J.Arms[0].Road);
			std::vector<int> CompOf(G.Roads.size(), -1);
			for (size_t R = 0; R < G.Roads.size(); ++R)
			{
				const int Root = Find(static_cast<int>(R));
				if (CompOf[static_cast<size_t>(Root)] < 0)
				{
					CompOf[static_cast<size_t>(Root)] = static_cast<int>(G.Components.size());
					G.Components.emplace_back();
				}
				const int C = CompOf[static_cast<size_t>(Root)];
				G.Roads[R].Comp = C;
				G.Components[static_cast<size_t>(C)].Roads.push_back(static_cast<int>(R));
				G.Components[static_cast<size_t>(C)].Length += G.Roads[R].Length();
			}
			for (GraphComponent& C : G.Components) C.bSpawn = C.Length >= O.SpawnComponentMinM;
		}

		// ---- through the v1 writer and reader: the same checks as road_graph.json
		St.Roads = static_cast<int>(G.Roads.size());
		for (const GraphRoad& R : G.Roads) St.FreeEnds += (R.FromJ < 0 ? 1 : 0) + (R.ToJ < 0 ? 1 : 0);
		const std::string V1 = WriteRoadGraph(G);
		if (!LoadRoadGraph(V1, Out, Faults))
		{
			Out.Clear();
			return false;
		}
		if (OutStats) *OutStats = St;
		return true;
	}
}
