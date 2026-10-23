#pragma once

// What the sign stage plans with, shared by the generator (HtsSignsGen.cpp) and the audit (HtsSignsAudit.cpp): places attached to the network, the destinations of a junction approach (Planner),
// and the inputs that both stages read (Context / Prepare). C++ port of the middle of Tools/roads/gen_sign_manifest.py. Plain C++ (no engine types).

#include "HtsSigns.h"
#include "HtsSignsGraph.h"
#include "HtsSignsInput.h"
#include "HtsSignsKit.h"
#include "HtsSignsNet.h"
#include "HtsSignsText.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace HtsSigns
{
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kInf = std::numeric_limits<double>::infinity();
	inline double Deg(double R) { return R * (180.0 / kPi); }

	constexpr double CLS_PEN[4] = { 0.0, 3.0, 8.0, 25.0 };      // attaching a place to a road: distance + this penalty per class (the better road wins within a few metres)

	// ================================================================================ places on the network
	struct Att
	{
		int Pi = 0;                      // index in the candidate list
		int Road = -1;                   // road index the place hangs on
		double Arc = 0.0, Delta = 0.0;   // position along that road, distance to it (at most 60)
		int Imp = 0;
		std::string HiKey;               // Hindi word key, empty = none
	};

	struct Stamp
	{
		std::vector<uint32_t> V;
		uint32_t Gen = 0;
		explicit Stamp(size_t N) : V(N, 0) {}
		void Next() { ++Gen; }
		bool Seen(int K) { if (V[static_cast<size_t>(K)] == Gen) return true; V[static_cast<size_t>(K)] = Gen; return false; }
	};

	struct Near { bool Ok = false; double D = 0.0; int Road = -1; double Arc = 0.0; };

	inline double ArcOf(const Net& N, int RoadIdx, int K, double T)
	{
		const Road& R = N.Roads[static_cast<size_t>(RoadIdx)];
		const size_t Ko = static_cast<size_t>(K - N.FirstSeg[static_cast<size_t>(RoadIdx)]);
		return R.Cum[Ko] + T * (R.Cum[Ko + 1] - R.Cum[Ko]);
	}

	/** nearest_on_roads: the closest point on a road of class <= ClsMax within Rad. */
	inline Near NearestOnRoads(const Net& N, Stamp& St, double X, double Y, double Rad, int ClsMax)
	{
		Near Best;
		const int Gx = static_cast<int>(FloorDiv(X, Net::Cell)), Gy = static_cast<int>(FloorDiv(Y, Net::Cell));
		const int Rr = static_cast<int>(FloorDiv(Rad, Net::Cell)) + 1;
		St.Next();
		for (int A = -Rr; A <= Rr; ++A)
			for (int B = -Rr; B <= Rr; ++B)
			{
				const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
				if (!C) continue;
				for (const int K : *C)
				{
					if (St.Seen(K)) continue;
					const int U = N.Su[static_cast<size_t>(K)];
					if (U < 0 || N.Roads[static_cast<size_t>(U)].Cls > ClsMax) continue;
					const size_t Ki = static_cast<size_t>(K);
					const double Abx = N.Bx[Ki] - N.Ax[Ki], Aby = N.By[Ki] - N.Ay[Ki];
					const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
					const double T = std::min(1.0, std::max(0.0, ((X - N.Ax[Ki]) * Abx + (Y - N.Ay[Ki]) * Aby) / L2));
					const double Dd = std::hypot(X - (N.Ax[Ki] + T * Abx), Y - (N.Ay[Ki] + T * Aby));
					if (Dd <= Rad && (!Best.Ok || Dd < Best.D)) { Best.Ok = true; Best.D = Dd; Best.Road = U; Best.Arc = ArcOf(N, U, K, T); }
				}
			}
		return Best;
	}

	/** attach_places: every candidate place hangs on the best road within Rad (distance + a penalty per class); returns the ones that found a road. */
	inline std::vector<Att> AttachPlaces(const Net& N, Stamp& St, const std::vector<Place>& Cand, double Rad)
	{
		std::vector<Att> Out;
		for (size_t Pi = 0; Pi < Cand.size(); ++Pi)
		{
			const double X = Cand[Pi].X, Y = Cand[Pi].Y;
			bool Have = false;
			double BestSc = 0.0, BestDd = 0.0, BestT = 0.0;
			int BestU = -1, BestK = -1;
			const int Gx = static_cast<int>(FloorDiv(X, Net::Cell)), Gy = static_cast<int>(FloorDiv(Y, Net::Cell));
			const int Rr = static_cast<int>(FloorDiv(Rad, Net::Cell)) + 1;
			St.Next();
			for (int A = -Rr; A <= Rr; ++A)
				for (int B = -Rr; B <= Rr; ++B)
				{
					const std::vector<int>* C = N.CellAt(Gx + A, Gy + B);
					if (!C) continue;
					for (const int K : *C)
					{
						if (St.Seen(K)) continue;
						const int U = N.Su[static_cast<size_t>(K)];
						if (U < 0) continue;
						const Road& R = N.Roads[static_cast<size_t>(U)];
						if (R.Cls > 3) continue;
						const size_t Ki = static_cast<size_t>(K);
						const double Abx = N.Bx[Ki] - N.Ax[Ki], Aby = N.By[Ki] - N.Ay[Ki];
						const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
						const double T = std::min(1.0, std::max(0.0, ((X - N.Ax[Ki]) * Abx + (Y - N.Ay[Ki]) * Aby) / L2));
						const double Dd = std::hypot(X - (N.Ax[Ki] + T * Abx), Y - (N.Ay[Ki] + T * Aby));
						const double Sc = Dd + CLS_PEN[R.Cls];
						if (Dd <= Rad && (!Have || Sc < BestSc)) { Have = true; BestSc = Sc; BestDd = Dd; BestU = U; BestK = K; BestT = T; }
					}
				}
			if (!Have) continue;
			Att A;
			A.Pi = static_cast<int>(Pi); A.Road = BestU; A.Arc = ArcOf(N, BestU, BestK, BestT); A.Delta = std::min(BestDd, 60.0); A.Imp = Cand[Pi].Importance;
			Out.push_back(A);
		}
		return Out;
	}

	// ================================================================================ destinations of a junction approach
	struct Chosen
	{
		int Pi = 0;                      // index in the attached list
		std::string Name;
		int Imp = 0;
		double Dist = 0.0;               // from the junction (float32 numbers like the reference)
		Arm Exit;
		double Theta = 0.0;
		std::string Arrow;
	};

	struct Planner
	{
		const Net& N;
		const std::vector<Att>& At;
		const std::vector<Place>& Cand;
		int P = 0;
		std::vector<float> DmT;          // [node * P + place]: distance from the place to the node, float32 like the reference
		std::vector<int> Imp;
		std::unordered_map<int, std::vector<int>> RoadPlaces;
		std::unordered_map<int64_t, std::array<double, 2>> ArmCache;
		int MinMain = 1;
		double MaxTurnDeg = 180.0;           // an exit that leaves more than this far back along the approach is not announced (the reference lists it: 180)
		long long TurnedBack = 0;            // exits dropped for that
		std::string Why;

		Planner(const Net& Nt, const std::vector<Att>& A, const std::vector<Place>& C) : N(Nt), At(A), Cand(C) {}

		const std::string& NameOf(int Pi) const { return Cand[static_cast<size_t>(At[static_cast<size_t>(Pi)].Pi)].Name; }

		void Build()
		{
			P = static_cast<int>(At.size());
			DmT.assign(static_cast<size_t>(N.NN) * static_cast<size_t>(P), std::numeric_limits<float>::infinity());
			for (int Pi = 0; Pi < P; ++Pi)
			{
				const Att& A = At[static_cast<size_t>(Pi)];
				const Road& R = N.Roads[static_cast<size_t>(A.Road)];
				const std::vector<std::pair<int, double>> Seeds = { { N.NodeOf[static_cast<size_t>(A.Road)][0], A.Arc + A.Delta }, { N.NodeOf[static_cast<size_t>(A.Road)][1], R.Len - A.Arc + A.Delta } };
				const std::vector<double> D = N.Dijkstra(Seeds);
				for (size_t Node = 0; Node < D.size(); ++Node) DmT[Node * static_cast<size_t>(P) + static_cast<size_t>(Pi)] = static_cast<float>(D[Node]);
				Imp.push_back(A.Imp);
				RoadPlaces[A.Road].push_back(Pi);
			}
		}

		std::array<double, 2> ArmDirOf(const Arm& A)
		{
			const int64_t Key = static_cast<int64_t>(A.Idx) * 2 + A.Side;
			const auto It = ArmCache.find(Key);
			if (It != ArmCache.end()) return It->second;
			double Dx, Dy;
			N.ArmDir(A.Idx, A.Side, Dx, Dy);
			ArmCache[Key] = { Dx, Dy };
			return { Dx, Dy };
		}

		/** Via[arm * P + place] = distance from junction J to the place leaving through that arm. */
		void JunctionMatrix(int J, std::vector<float>& Via)
		{
			const std::vector<Arm>& Arms = N.J[static_cast<size_t>(J)].Arms;
			Via.assign(Arms.size() * static_cast<size_t>(P), std::numeric_limits<float>::infinity());
			for (size_t Ai = 0; Ai < Arms.size(); ++Ai)
			{
				const Arm& A = Arms[Ai];
				const Road& R = N.Roads[static_cast<size_t>(A.Idx)];
				const size_t Node = static_cast<size_t>(N.NodeOf[static_cast<size_t>(A.Idx)][static_cast<size_t>(1 - A.Side)]);
				const float Len = static_cast<float>(R.Len);
				for (int Pi = 0; Pi < P; ++Pi) Via[Ai * static_cast<size_t>(P) + static_cast<size_t>(Pi)] = Len + DmT[Node * static_cast<size_t>(P) + static_cast<size_t>(Pi)];
				const auto It = RoadPlaces.find(A.Idx);
				if (It == RoadPlaces.end()) continue;
				for (const int Pi : It->second)
				{
					const Att& At2 = At[static_cast<size_t>(Pi)];
					Via[Ai * static_cast<size_t>(P) + static_cast<size_t>(Pi)] = static_cast<float>((A.Side == 0 ? At2.Arc : R.Len - At2.Arc) + At2.Delta);
				}
			}
		}

		/** Lines of the board for the approach arm Ia of junction J; empty (and Why set) when there is no board. */
		std::vector<Chosen> Plan(int J, int Ia, const std::vector<float>& Via, int DestImpMax = 3)
		{
			Why.clear();
			const std::vector<Arm>& Arms = N.J[static_cast<size_t>(J)].Arms;
			if (P == 0) { Why = "no destination place attached to the network"; return {}; }
			std::vector<int> Best(static_cast<size_t>(P), 0);
			std::vector<float> Bd(static_cast<size_t>(P), 0.0f);
			for (int Pi = 0; Pi < P; ++Pi)
			{
				int Bi = 0;
				float Bv = Via[static_cast<size_t>(Pi)];
				for (size_t Ai = 1; Ai < Arms.size(); ++Ai) { const float V = Via[Ai * static_cast<size_t>(P) + static_cast<size_t>(Pi)]; if (V < Bv) { Bv = V; Bi = static_cast<int>(Ai); } }
				Best[static_cast<size_t>(Pi)] = Bi; Bd[static_cast<size_t>(Pi)] = Bv;
			}
			const std::array<double, 2> Ta0 = ArmDirOf(Arms[static_cast<size_t>(Ia)]);
			const double Ta[2] = { -Ta0[0], -Ta0[1] };
			std::vector<Chosen> Prim, Far;
			for (int Ei = 0; Ei < static_cast<int>(Arms.size()); ++Ei)
			{
				if (Ei == Ia) continue;
				std::vector<int> Idx;
				for (int Pi = 0; Pi < P; ++Pi)
					if (Best[static_cast<size_t>(Pi)] == Ei && std::isfinite(Bd[static_cast<size_t>(Pi)]) && Imp[static_cast<size_t>(Pi)] <= DestImpMax) Idx.push_back(Pi);
				if (Idx.empty()) continue;
				std::stable_sort(Idx.begin(), Idx.end(), [&](int A, int B) { return Bd[static_cast<size_t>(A)] < Bd[static_cast<size_t>(B)]; });
				const std::array<double, 2> Te = ArmDirOf(Arms[static_cast<size_t>(Ei)]);
				const double Theta = Deg(std::atan2(Ta[0] * Te[1] - Ta[1] * Te[0], Ta[0] * Te[0] + Ta[1] * Te[1]));
				if (std::fabs(Theta) > MaxTurnDeg) { ++TurnedBack; continue; }
				int P1 = -1;
				for (const int I : Idx) if (Imp[static_cast<size_t>(I)] <= 2) { P1 = I; break; }
				if (P1 < 0) for (const int I : Idx) if (Imp[static_cast<size_t>(I)] == 3) { P1 = I; break; }
				if (P1 < 0) continue;
				Chosen C1;
				C1.Pi = P1; C1.Name = NameOf(P1); C1.Imp = Imp[static_cast<size_t>(P1)]; C1.Dist = static_cast<double>(Bd[static_cast<size_t>(P1)]); C1.Exit = Arms[static_cast<size_t>(Ei)]; C1.Theta = Theta;
				Prim.push_back(C1);
				const float Thr = static_cast<float>(1.35) * Bd[static_cast<size_t>(P1)];          // numpy: a float32 scalar times a Python float stays float32
				int P2 = -1;
				for (const int I : Idx) if (Imp[static_cast<size_t>(I)] == 1 && Bd[static_cast<size_t>(I)] >= Thr && NameOf(I) != NameOf(P1)) { P2 = I; break; }
				if (P2 >= 0)
				{
					Chosen C2;
					C2.Pi = P2; C2.Name = NameOf(P2); C2.Imp = 1; C2.Dist = static_cast<double>(Bd[static_cast<size_t>(P2)]); C2.Exit = Arms[static_cast<size_t>(Ei)]; C2.Theta = Theta;
					Far.push_back(C2);
				}
			}
			if (Prim.empty()) { Why = "no exit reaches a destination place"; return {}; }
			std::vector<Chosen> Kept;
			for (const Chosen& C : Prim) if (N.Roads[static_cast<size_t>(C.Exit.Idx)].Cls <= 2 || C.Imp <= 2) Kept.push_back(C);
			Prim = Kept;
			int Main = 0;
			for (const Chosen& C : Prim) if (N.Roads[static_cast<size_t>(C.Exit.Idx)].Cls <= 2) ++Main;
			if (Main < MinMain || Prim.size() < 2)
			{
				Why = "fewer than " + std::to_string(MinMain) + " NH / SH / MDR exits (or fewer than two exits) reach a destination";
				return {};
			}
			std::stable_sort(Prim.begin(), Prim.end(), [](const Chosen& A, const Chosen& B) { return A.Imp < B.Imp || (A.Imp == B.Imp && A.Dist < B.Dist); });
			std::vector<size_t> ChosenIdx;
			for (size_t I = 0; I < Prim.size() && I < 3; ++I) ChosenIdx.push_back(I);
			int Ahead = -1;
			for (size_t I = 0; I < Prim.size(); ++I) if (std::fabs(Prim[I].Theta) < 22) { Ahead = static_cast<int>(I); break; }
			if (Ahead >= 0 && std::find(ChosenIdx.begin(), ChosenIdx.end(), static_cast<size_t>(Ahead)) == ChosenIdx.end())
			{
				std::vector<size_t> N2 = { static_cast<size_t>(Ahead) };
				for (size_t I = 0; I < ChosenIdx.size() && I < 2; ++I) N2.push_back(ChosenIdx[I]);
				ChosenIdx = N2;
			}
			std::vector<Chosen> Ch;
			for (const size_t I : ChosenIdx) Ch.push_back(Prim[I]);
			if (Ch.size() < 3)
			{
				std::vector<Arm> Ex;
				for (const Chosen& C : Ch) Ex.push_back(C.Exit);
				auto InEx = [&](const Arm& A) { for (const Arm& E : Ex) if (E.Idx == A.Idx && E.Side == A.Side) return true; return false; };
				std::stable_sort(Far.begin(), Far.end(), [&](const Chosen& A, const Chosen& B) { return (InEx(A.Exit) ? A.Dist : 1e9) < (InEx(B.Exit) ? B.Dist : 1e9); });
				for (const Chosen& D : Far)
				{
					if (Ch.size() >= 3) break;
					bool NameUsed = false;
					for (const Chosen& C : Ch) if (C.Name == D.Name) NameUsed = true;
					if (!NameUsed && InEx(D.Exit)) Ch.push_back(D);
				}
			}
			for (Chosen& C : Ch) C.Arrow = ArrowOf(C.Theta);
			std::stable_sort(Ch.begin(), Ch.end(), [](const Chosen& A, const Chosen& B) { return A.Theta < B.Theta || (A.Theta == B.Theta && A.Dist < B.Dist); });
			return Ch;
		}
	};

	/** False when the road end of an arm is not at its junction (more than 1.5 x the pad radius, at least 40 m, away): a chain from the junction centre would jump over a gap with no road. */
	inline bool ArmOk(const Net& N, int J, const Arm& A)
	{
		const Junction& Jn = N.J[static_cast<size_t>(J)];
		const Road& R = N.Roads[static_cast<size_t>(A.Idx)];
		if (R.P.empty()) return false;
		const Pt3& P = A.Side == 0 ? R.P.front() : R.P.back();
		return std::hypot(P.X - Jn.X, P.Y - Jn.Y) <= std::max(1.5 * Jn.R, 40.0);
	}

	/** The lane graph lets a vehicle go from the approach arm onto the exit arm (a connector exists) and the movement does not contradict the arrow (L / UL not onto a right turn, R / UR not onto a left turn).
	    Why: what is wrong, empty when it is fine. */
	inline bool GraphMovementOk(const RoadGraphIndex& G, const Net& N, const Junction& Jn, const Arm& Appr, const Arm& Exit, const std::string& Arrow, std::string* Why = nullptr)
	{
		const int Ga = G.RoadOfUid(Appr.Uid), Ge = G.RoadOfUid(Exit.Uid);
		const int Gj = Ga >= 0 ? G.FindJunction(Jn.X, Jn.Y, Ga, Appr.Side) : -1;
		if (Ga < 0 || Ge < 0 || Gj < 0) { if (Why) *Why = "the approach or the named arm is not in the lane graph"; return false; }
		const uint32_t Mv = G.Movements(Gj, Ga, Appr.Side, Ge, Exit.Side);
		if (!Mv) { if (Why) *Why = "no connector from the approach to the named arm"; return false; }
		const uint32_t Ahead = RoadGraphIndex::Straight | RoadGraphIndex::Diverge | RoadGraphIndex::Merge | RoadGraphIndex::UTurn;
		if ((Arrow == "L" || Arrow == "UL") && !(Mv & (RoadGraphIndex::Left | Ahead))) { if (Why) *Why = "shows " + Arrow + " but the connector turns right"; return false; }
		if ((Arrow == "R" || Arrow == "UR") && !(Mv & (RoadGraphIndex::Right | Ahead))) { if (Why) *Why = "shows " + Arrow + " but the connector turns left"; return false; }
		(void)N;
		return true;
	}

	/** The kit entry of a Hindi word from the outline cache (word_entry of the reference): the mesh name and the ink extent along the board (px at em 100 -> m, 4 decimals). */
	inline bool KitWordFromCache(const std::string& Key, const JValue& W, KitWord& Out)
	{
		double Mn = std::numeric_limits<double>::infinity(), Mx = -std::numeric_limits<double>::infinity();
		bool Any = false;
		auto Scan = [&](const JValue& L)
		{
			if (L.K != JValue::Kind::Mat) return;
			for (size_t I = 0; I < L.Size(); ++I) { const double X = L.V[I * static_cast<size_t>(L.Stride)]; Mn = std::min(Mn, X); Mx = std::max(Mx, X); Any = true; }
		};
		if (const JValue* Loops = W.Get("loops"))
		{
			if (Loops->K == JValue::Kind::Mat) Scan(*Loops);
			else for (const JValue& L : Loops->A) Scan(L);
		}
		Out.Mesh = "SM_HTS_SignWord_hi_" + Key;
		Out.InkL = Any ? RoundN(Mn / 100.0, 4) : 0.0; Out.InkR = Any ? RoundN(Mx / 100.0, 4) : 0.0;
		return true;
	}

	/** Everything the sign stage reads, loaded once: region, places on the network, network (with refs and bridged free ends), ground and water. */
	struct Context
	{
		Region Rg;
		Overrides Ov;
		std::vector<Place> Places, Cand;     // all places with a Latin name; the destinations (importance <= 3)
		Net N;
		std::vector<Att> At;                 // the destinations that hang on a road
		int Near100 = 0;                     // of them within 100 m of a road
		Ground G;
		Water W;
	};

	/** Loads the inputs of Opt (not the kit, not the Hindi words). False and Error when one is missing. */
	bool Prepare(const Options& Opt, Context& C, const LogFn& Log, std::string& Error);

	struct JValue;
	class RoadGraphIndex;
	/** The acceptance tests GT01-GT08 of a gantry manifest document (HtsSignsGantryAudit.cpp). Obstacles: building centres (legs keep 7 m from them), null: none. */
	void AuditGantriesDoc(const Context& C, Planner& Pn, const JValue& SignsDoc, const JValue& GantryDoc, const std::vector<std::array<double, 2>>* Obstacles, double BetweenR, double Spacing, AuditReport& R);
	/** The acceptance tests SG01-SG10 of a manifest document (HtsSignsAudit.cpp); Pn is built on C.At. With a lane graph SG11 as well. */
	void AuditSigns(const Context& C, Planner& Pn, const JValue& Manifest, AuditReport& Out, const RoadGraphIndex* Graph = nullptr);
}
