#ifdef _MSC_VER
#pragma float_control(precise, on)      // the numbers must come out like numpy's: no fused multiply-add, no reordering (the engine builds with fast maths otherwise)
#pragma fp_contract(off)
#endif

#include "HtsSignsNet.h"

#include "HtsSignsJson.h"
#include "HtsSignsText.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <queue>

namespace HtsSigns
{
	namespace
	{
		constexpr double kInf = std::numeric_limits<double>::infinity();
		constexpr double kPi = 3.14159265358979323846;

		double Deg(double Rad) { return Rad * (180.0 / kPi); }
		double Rad(double D) { return D * (kPi / 180.0); }

		int CellOf(double V, double Cell) { return static_cast<int>(FloorDiv(V, Cell)); }

		/** np.searchsorted(Arr, V) (side left): first index whose value is >= V. */
		size_t SearchLeft(const std::vector<double>& A, double V) { return static_cast<size_t>(std::lower_bound(A.begin(), A.end(), V) - A.begin()); }
		/** side right: first index whose value is > V. */
		size_t SearchRight(const std::vector<double>& A, double V) { return static_cast<size_t>(std::upper_bound(A.begin(), A.end(), V) - A.begin()); }
	}

	double ApexExtra(const Road& R, double X, double Y, double Z, double Half)
	{
		double E = 0.0;
		for (const std::array<double, 6>& A : R.Apex)
		{
			if (std::fabs(Z - A[2]) > 2.0) continue;
			const double Vx = X - A[0], Vy = Y - A[1], D = std::hypot(Vx, Vy);
			if (!(D > 1e-6)) continue;
			const double Cos = (Vx * A[4] + Vy * A[5]) / D;
			const double T = std::min(std::max((Cos + 0.643) / 0.643, 0.0), 1.0);           // smoothstep from -0.643 to 0 (FMath::SmoothStep)
			E = std::max(E, std::max(0.0, A[3] - D - Half) * T * T * (3.0 - 2.0 * T));
		}
		return E;
	}

	double Shoulder(int Cls)
	{
		switch (Cls)
		{
		case 0: case 1: case 2: return 1.5;
		case 3: return 1.0;
		case 4: return 0.6;
		case 5: return 0.0;
		default: return 0.6;
		}
	}

	double FloorDiv(double X, double Y)
	{
		double Mod = std::fmod(X, Y);
		double Div = (X - Mod) / Y;
		if (Mod != 0.0 && ((Y < 0.0) != (Mod < 0.0))) { Mod += Y; Div -= 1.0; }
		double Fd;
		if (Div != 0.0)
		{
			Fd = std::floor(Div);
			if (Div - Fd > 0.5) Fd += 1.0;
		}
		else Fd = std::copysign(0.0, X / Y);
		return Fd;
	}

	double Interp(double X, const std::vector<double>& D, const std::vector<double>& F)
	{
		if (X > D.back()) return F.back();
		if (X < D.front()) return F.front();
		size_t Jj = SearchRight(D, X);
		Jj = Jj == 0 ? 0 : Jj - 1;
		if (Jj >= D.size() - 1) return F.back();
		const double Slope = (F[Jj + 1] - F[Jj]) / (D[Jj + 1] - D[Jj]);
		double R = Slope * (X - D[Jj]) + F[Jj];
		if (std::isnan(R))
		{
			R = Slope * (X - D[Jj + 1]) + F[Jj + 1];
			if (std::isnan(R) && F[Jj] == F[Jj + 1]) R = F[Jj];
		}
		return R;
	}

	// ================================================================================ Net
	bool Net::Load(const std::string& File, std::string& Error)
	{
		std::string Text;
		if (!ReadFile(File, Text)) { Error = "cannot read " + File; return false; }
		return LoadText(Text, File, Error);
	}

	bool Net::LoadText(std::string& Text, const std::string& File, std::string& Error)
	{
		JValue Doc;
		if (!ParseJson(Text.data(), Text.size(), Doc, Error)) { Error = File + ": " + Error; return false; }
		Text.clear(); Text.shrink_to_fit();
		const JValue* Rs = Doc.Get("roads");
		const JValue* Js = Doc.Get("junctions");
		if (!Rs || Rs->K != JValue::Kind::Arr || !Js) { Error = File + ": no roads / junctions"; return false; }
		Roads.clear(); Index.clear(); J.clear(); Clamped = 0;
		Roads.reserve(Rs->A.size());
		for (const JValue& R : Rs->A)
		{
			Road Rd;
			Rd.Uid = static_cast<int64_t>(R.Num("uid", -1.0));
			Rd.Cls = static_cast<int>(R.Num("cls", 0.0));
			Rd.Width = R.Num("width", 0.0);
			if (!(Rd.Width >= 0.0)) { Rd.Width = 0.0; ++Clamped; }                  // a width that is negative or not a number counts as 0, one over 100 m as 100: an absurd width would make every cell of the index list the road (BuildIndex ran for hours)
			else if (Rd.Width > MAX_ROAD_WIDTH) { Rd.Width = MAX_ROAD_WIDTH; ++Clamped; }
			Rd.Struct = R.Flag("bridge") || R.Flag("tunnel");
			Rd.Ref = NormRef(R.Str("ref"));
			Rd.Name = R.Str("name");
			const JValue* Pts = R.Get("pts");
			// the points are a list of [x, y, z] rows (or an empty list): anything else would become a road without points, silently
			if (!Pts || !((Pts->K == JValue::Kind::Mat && Pts->Stride >= 2) || (Pts->K == JValue::Kind::Arr && Pts->A.empty())))
			{
				Error = File + ": road " + std::to_string(static_cast<long long>(R.Num("uid", -1.0))) + ": pts is not a list of [x, y, z] rows";
				return false;
			}
			if (Pts->K == JValue::Kind::Mat)
			{
				for (const double Cv : Pts->V) if (!(std::fabs(Cv) <= MAX_COORD)) { Error = File + ": road " + std::to_string(static_cast<long long>(R.Num("uid", -1.0))) + ": a coordinate beyond " + std::to_string(static_cast<long long>(MAX_COORD)) + " m (the map is 16,256 m wide)"; return false; }
				const size_t N = Pts->Size();
				Rd.P.resize(N);
				for (size_t I = 0; I < N; ++I)
				{
					const double* Row = &Pts->V[I * static_cast<size_t>(Pts->Stride)];
					Rd.P[I].X = Row[0]; Rd.P[I].Y = Row[1]; Rd.P[I].Z = Pts->Stride >= 3 ? Row[2] : 0.0;
				}
			}
			const JValue* Ap = R.Get("apex");
			if (Ap && Ap->K == JValue::Kind::Mat && Ap->Stride >= 6)
			{
				for (size_t I = 0; I < Ap->Size(); ++I)
				{
					const double* Row = &Ap->V[I * static_cast<size_t>(Ap->Stride)];
					bool bOk = std::fabs(Row[0]) <= MAX_COORD && std::fabs(Row[1]) <= MAX_COORD && std::isfinite(Row[2]) && Row[3] > 0.0 && Row[3] < 200.0 && std::isfinite(Row[4]) && std::isfinite(Row[5]);
					const double Dl = bOk ? std::hypot(Row[4], Row[5]) : 0.0;
					if (bOk && Dl > 1e-6) Rd.Apex.push_back({ Row[0], Row[1], Row[2], Row[3], Row[4] / Dl, Row[5] / Dl });
				}
			}
			Rd.Cum.assign(Rd.P.size() > 1 ? Rd.P.size() : 1, 0.0);
			for (size_t I = 1; I < Rd.P.size(); ++I) Rd.Cum[I] = Rd.Cum[I - 1] + std::hypot(Rd.P[I].X - Rd.P[I - 1].X, Rd.P[I].Y - Rd.P[I - 1].Y);
			Rd.Len = Rd.Cum.back();
			Index[Rd.Uid] = static_cast<int>(Roads.size());
			Roads.push_back(std::move(Rd));
		}
		J.reserve(Js->Size());
		for (const JValue& Jv : Js->A)
		{
			Junction Jn;
			Jn.X = Jv.Num("x", 0.0); Jn.Y = Jv.Num("y", 0.0); Jn.Z = Jv.Num("z", 0.0); Jn.R = Jv.Num("r", 0.0); Jn.CoreR = Jv.Num("core_r", 0.0);
			if (!(Jn.R >= 0.0)) { Jn.R = 0.0; ++Clamped; }                           // the same for the radius of a junction pad (over 300 m: 300)
			else if (Jn.R > MAX_PAD_RADIUS) { Jn.R = MAX_PAD_RADIUS; ++Clamped; }
			if (!(std::fabs(Jn.X) <= MAX_COORD) || !(std::fabs(Jn.Y) <= MAX_COORD)) { Error = File + ": a junction beyond " + std::to_string(static_cast<long long>(MAX_COORD)) + " m"; return false; }
			const JValue* Arms = Jv.Get("arms");
			if (Arms && Arms->K == JValue::Kind::Mat && Arms->Stride >= 2)
			{
				for (size_t I = 0; I < Arms->Size(); ++I)
				{
					Arm A;
					A.Uid = static_cast<int64_t>(Arms->V[I * static_cast<size_t>(Arms->Stride)]);
					A.Side = static_cast<int>(Arms->V[I * static_cast<size_t>(Arms->Stride) + 1]);
					A.Idx = RoadOfUid(A.Uid);
					if (A.Idx >= 0 && (A.Side == 0 || A.Side == 1)) Jn.Arms.push_back(A);
				}
			}
			J.push_back(std::move(Jn));
		}
		// nodes: junctions, then the free road ends
		NodeOf.assign(Roads.size(), std::array<int, 2>{ -1, -1 });
		for (size_t I = 0; I < J.size(); ++I)
			for (const Arm& A : J[I].Arms) NodeOf[static_cast<size_t>(A.Idx)][static_cast<size_t>(A.Side)] = static_cast<int>(I);
		NN = static_cast<int>(J.size());
		Free.clear();
		for (size_t U = 0; U < Roads.size(); ++U)
			for (int S = 0; S < 2; ++S)
				if (NodeOf[U][static_cast<size_t>(S)] < 0) { NodeOf[U][static_cast<size_t>(S)] = NN++; Free.emplace_back(static_cast<int>(U), S); }
		Adj.assign(static_cast<size_t>(NN), std::vector<Edge>());
		for (size_t U = 0; U < Roads.size(); ++U)
		{
			const int A = NodeOf[U][0], B = NodeOf[U][1];
			Adj[static_cast<size_t>(A)].push_back({ B, Roads[U].Len });
			Adj[static_cast<size_t>(B)].push_back({ A, Roads[U].Len });
		}
		NVirt = 0;
		return true;
	}

	void Net::ArmDir(int RoadIdx, int Side, double& Dx, double& Dy, double Dist) const
	{
		const Road& R = Roads[static_cast<size_t>(RoadIdx)];
		double Vx, Vy;
		if (R.P.empty()) { Dx = 1.0; Dy = 0.0; return; }
		if (Side == 0)
		{
			const double S = std::min(Dist, R.Len);
			int K = static_cast<int>(SearchLeft(R.Cum, S));
			K = std::min(std::max(K, 1), static_cast<int>(R.P.size()) - 1);
			Vx = R.P[static_cast<size_t>(K)].X - R.P[0].X; Vy = R.P[static_cast<size_t>(K)].Y - R.P[0].Y;
		}
		else
		{
			const double S = std::max(R.Len - Dist, 0.0);
			int K = static_cast<int>(SearchLeft(R.Cum, S));
			K = std::min(std::max(K, 0), static_cast<int>(R.P.size()) - 2);
			Vx = R.P[static_cast<size_t>(K)].X - R.P.back().X; Vy = R.P[static_cast<size_t>(K)].Y - R.P.back().Y;
		}
		const double Nv = std::hypot(Vx, Vy);
		if (Nv > 1e-6) { Dx = Vx / Nv; Dy = Vy / Nv; }
		else { Dx = 1.0; Dy = 0.0; }
	}

	int Net::InheritRefs(int& MissBefore)
	{
		auto Missing = [&]() { int N = 0; for (const Road& R : Roads) if (R.Cls <= 1 && R.Ref.empty()) ++N; return N; };
		MissBefore = Missing();
		for (int Pass = 0; Pass < 6; ++Pass)
		{
			int Changed = 0;
			for (size_t U = 0; U < Roads.size(); ++U)
			{
				Road& R = Roads[U];
				if (R.Cls > 1 || !R.Ref.empty()) continue;
				bool Have = false;
				double BestDev = 0.0;
				std::string BestRef;
				for (int Side = 0; Side < 2; ++Side)
				{
					const int N = NodeOf[U][static_cast<size_t>(Side)];
					if (N >= static_cast<int>(J.size())) continue;
					double Dvx, Dvy;
					ArmDir(static_cast<int>(U), Side, Dvx, Dvy);
					for (const Arm& A : J[static_cast<size_t>(N)].Arms)
					{
						if (A.Idx == static_cast<int>(U)) continue;
						const Road& O = Roads[static_cast<size_t>(A.Idx)];
						if (O.Ref.empty() || O.Cls > 1) continue;
						double Dwx, Dwy;
						ArmDir(A.Idx, A.Side, Dwx, Dwy);
						const double Dev = std::fabs(Deg(std::atan2(Dvx * Dwy - Dvy * Dwx, -(Dvx * Dwx + Dvy * Dwy))));
						if (!Have || Dev < BestDev) { Have = true; BestDev = Dev; BestRef = O.Ref; }
					}
				}
				if (Have && BestDev <= 70.0) { R.Ref = BestRef; ++Changed; }
			}
			if (!Changed) break;
		}
		return Missing();
	}

	void Net::BuildIndex()
	{
		Ax.clear(); Ay.clear(); Bx.clear(); By.clear(); Hh.clear(); Su.clear();
		FirstSeg.assign(Roads.size(), -1);
		for (size_t U = 0; U < Roads.size(); ++U)
		{
			const Road& R = Roads[U];
			const double Hw = R.Width * 0.5 + Shoulder(R.Cls);
			for (size_t K = 0; K + 1 < R.P.size(); ++K)
			{
				if (FirstSeg[U] < 0) FirstSeg[U] = static_cast<int>(Ax.size());
				Ax.push_back(R.P[K].X); Ay.push_back(R.P[K].Y); Bx.push_back(R.P[K + 1].X); By.push_back(R.P[K + 1].Y);
				const double Ex = R.Apex.empty() ? 0.0 : std::max(ApexExtra(R, R.P[K].X, R.P[K].Y, R.P[K].Z, Hw), ApexExtra(R, R.P[K + 1].X, R.P[K + 1].Y, R.P[K + 1].Z, Hw));
				Su.push_back(static_cast<int>(U)); Hh.push_back(Hw + Ex);          // (a widened hairpin apex is road too: no sign on it)
			}
		}
		for (size_t I = 0; I < J.size(); ++I)
		{
			Ax.push_back(J[I].X); Ay.push_back(J[I].Y); Bx.push_back(J[I].X); By.push_back(J[I].Y);
			Su.push_back(-1 - static_cast<int>(I)); Hh.push_back(std::max(J[I].R, J[I].CoreR) + 1.0);
		}
		Cells.clear();
		for (size_t K = 0; K < Ax.size(); ++K)
		{
			const double X0 = std::min(Ax[K], Bx[K]), X1 = std::max(Ax[K], Bx[K]);
			const double Y0 = std::min(Ay[K], By[K]), Y1 = std::max(Ay[K], By[K]);
			const double M = Hh[K] + 1.0;
			const int Gx0 = CellOf(X0 - M, Cell), Gx1 = CellOf(X1 + M, Cell), Gy0 = CellOf(Y0 - M, Cell), Gy1 = CellOf(Y1 + M, Cell);
			for (int Gx = Gx0; Gx <= Gx1; ++Gx)
				for (int Gy = Gy0; Gy <= Gy1; ++Gy) Cells[CellKey(Gx, Gy)].push_back(static_cast<int>(K));
		}
	}

	const std::vector<int>* Net::CellAt(int Gx, int Gy) const
	{
		const auto It = Cells.find(CellKey(Gx, Gy));
		return It == Cells.end() ? nullptr : &It->second;
	}

	std::vector<double> Net::Dijkstra(const std::vector<std::pair<int, double>>& Seeds, double Limit) const
	{
		std::vector<double> D(static_cast<size_t>(NN), kInf);
		typedef std::pair<double, int> Item;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> H;
		for (const auto& S : Seeds) H.push(Item(S.second, S.first));
		while (!H.empty())
		{
			const Item Top = H.top();
			H.pop();
			const double Dd = Top.first;
			const int N = Top.second;
			if (Dd >= D[static_cast<size_t>(N)]) continue;
			if (Limit >= 0.0 && Dd > Limit) break;
			D[static_cast<size_t>(N)] = Dd;
			for (const Edge& E : Adj[static_cast<size_t>(N)])
				if (Dd + E.L < D[static_cast<size_t>(E.To)]) H.push(Item(Dd + E.L, E.To));
		}
		return D;
	}

	void Net::BridgeGaps(double MaxGap, int MaxCls)
	{
		int Nb = 0;
		const std::vector<std::pair<int, int>> Ends = Free;
		for (const auto& End : Ends)
		{
			const int U = End.first, S = End.second;
			const Road& R = Roads[static_cast<size_t>(U)];
			if (R.Cls > MaxCls || R.P.empty()) continue;
			const int N = NodeOf[static_cast<size_t>(U)][static_cast<size_t>(S)];
			const double Px = S == 0 ? R.P.front().X : R.P.back().X, Py = S == 0 ? R.P.front().Y : R.P.back().Y;
			bool Have = false;
			double BestD = 0.0, BestT = 0.0;
			int BestTu = -1, BestK = -1;
			const int Gx = CellOf(Px, Cell), Gy = CellOf(Py, Cell);
			const int Rad2 = static_cast<int>(MaxGap / Cell) + 1;
			std::vector<int> Seen;
			for (int A = -Rad2; A <= Rad2; ++A)
				for (int B = -Rad2; B <= Rad2; ++B)
				{
					const std::vector<int>* C = CellAt(Gx + A, Gy + B);
					if (!C) continue;
					for (const int K : *C)
					{
						if (std::find(Seen.begin(), Seen.end(), K) != Seen.end()) continue;
						Seen.push_back(K);
						const int Tu = Su[static_cast<size_t>(K)];
						if (Tu < 0 || Tu == U) continue;
						if (Roads[static_cast<size_t>(Tu)].Cls > 3) continue;
						const size_t Ki = static_cast<size_t>(K);
						const double Abx = Bx[Ki] - Ax[Ki], Aby = By[Ki] - Ay[Ki];
						const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
						const double T = std::min(1.0, std::max(0.0, ((Px - Ax[Ki]) * Abx + (Py - Ay[Ki]) * Aby) / L2));
						const double Qx = Ax[Ki] + T * Abx, Qy = Ay[Ki] + T * Aby;
						const double Dd = std::hypot(Px - Qx, Py - Qy);
						if (Dd <= MaxGap && (!Have || Dd < BestD)) { Have = true; BestD = Dd; BestTu = Tu; BestK = K; BestT = T; }
					}
				}
			if (!Have) continue;
			const Road& O = Roads[static_cast<size_t>(BestTu)];
			const int First = FirstSeg[static_cast<size_t>(BestTu)];
			const size_t Ko = static_cast<size_t>(BestK - First);
			const double Arc = O.Cum[Ko] + BestT * (O.Cum[Ko + 1] - O.Cum[Ko]);
			const int Na = NodeOf[static_cast<size_t>(BestTu)][0], Nb2 = NodeOf[static_cast<size_t>(BestTu)][1];
			const double Va = BestD + Arc, Vb = BestD + O.Len - Arc;
			const std::vector<double> D = Dijkstra({ { N, 0.0 } }, 2.0 * std::max(Va, Vb) + 80.0);
			if (!(Va < 0.5 * D[static_cast<size_t>(Na)] - 20.0 || Vb < 0.5 * D[static_cast<size_t>(Nb2)] - 20.0)) continue;
			Adj[static_cast<size_t>(N)].push_back({ Na, Va }); Adj[static_cast<size_t>(Na)].push_back({ N, Va });
			Adj[static_cast<size_t>(N)].push_back({ Nb2, Vb }); Adj[static_cast<size_t>(Nb2)].push_back({ N, Vb });
			++Nb;
		}
		NVirt = Nb;
	}

	bool Net::ClearanceBelow(const std::vector<std::array<double, 2>>& Pts, double Threshold) const
	{
		if (Pts.empty()) return false;
		double Mnx = Pts[0][0], Mxx = Pts[0][0], Mny = Pts[0][1], Mxy = Pts[0][1];
		for (const auto& P : Pts) { Mnx = std::min(Mnx, P[0]); Mxx = std::max(Mxx, P[0]); Mny = std::min(Mny, P[1]); Mxy = std::max(Mxy, P[1]); }
		const double Cx = 0.5 * (Mnx + Mxx), Cy = 0.5 * (Mny + Mxy);
		const int Gx = CellOf(Cx, Cell), Gy = CellOf(Cy, Cell);
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const std::vector<int>* C = CellAt(Gx + A, Gy + B);
				if (!C) continue;
				for (const int K : *C)
				{
					const size_t Ki = static_cast<size_t>(K);
					const double Abx = Bx[Ki] - Ax[Ki], Aby = By[Ki] - Ay[Ki];
					const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
					for (const auto& P : Pts)
					{
						const double T = std::min(1.0, std::max(0.0, ((P[0] - Ax[Ki]) * Abx + (P[1] - Ay[Ki]) * Aby) / L2));
						const double Qx = Ax[Ki] + T * Abx, Qy = Ay[Ki] + T * Aby;
						if (std::hypot(P[0] - Qx, P[1] - Qy) - Hh[Ki] < Threshold) return true;
					}
				}
			}
		return false;
	}

	// ================================================================================ Ground
	bool Ground::Load(const std::string& File, std::string& Error)
	{
		std::string Bytes;
		if (!ReadFile(File, Bytes)) { Error = "cannot read " + File; return false; }
		if (Bytes.size() != static_cast<size_t>(LS_N) * static_cast<size_t>(LS_N) * 2u) { Error = File + ": not 8129 x 8129 uint16"; return false; }
		Z.resize(static_cast<size_t>(LS_N) * static_cast<size_t>(LS_N));
		std::memcpy(Z.data(), Bytes.data(), Bytes.size());
		return true;
	}

	double Ground::At(double X, double Y) const
	{
		if (Func) return Func(X, Y);
		const double Fx = (X - LS_CORNER) / LS_QUAD, Fy = (Y - LS_CORNER) / LS_QUAD;
		const long long I0 = std::min<long long>(std::max<long long>(static_cast<long long>(std::floor(Fx)), 0), LS_N - 2);
		const long long J0 = std::min<long long>(std::max<long long>(static_cast<long long>(std::floor(Fy)), 0), LS_N - 2);
		const double Tx = std::min(std::max(Fx - static_cast<double>(I0), 0.0), 1.0), Ty = std::min(std::max(Fy - static_cast<double>(J0), 0.0), 1.0);
		auto G = [&](long long Jj, long long Ii) { return 400.0 + (static_cast<double>(Z[static_cast<size_t>(Jj * LS_N + Ii)]) - 32768.0) * 160.0 / 12800.0; };
		return G(J0, I0) * (1 - Tx) * (1 - Ty) + G(J0, I0 + 1) * Tx * (1 - Ty) + G(J0 + 1, I0) * (1 - Tx) * Ty + G(J0 + 1, I0 + 1) * Tx * Ty;
	}

	// ================================================================================ Water
	bool Water::Load(const std::string& RiversFile, const std::string& LakesFile, std::string& Error)
	{
		Ax.clear(); Ay.clear(); Bx.clear(); By.clear(); Hh.clear(); Cells.clear(); Lakes.clear();
		auto Read = [&](const std::string& File, JValue& Doc) -> bool
		{
			std::string Text;
			if (!ReadFile(File, Text)) { Error = "cannot read " + File; return false; }
			std::string E;
			if (!ParseJson(Text.data(), Text.size(), Doc, E)) { Error = File + ": " + E; return false; }
			return true;
		};
		if (!RiversFile.empty())
		{
			JValue Doc;
			if (!Read(RiversFile, Doc)) return false;
			const JValue* Rs = Doc.Get("rivers");
			if (Rs && Rs->K == JValue::Kind::Arr)
				for (const JValue& R : Rs->A)
				{
					const JValue* P = R.Get("pts");
					if (!P || P->K != JValue::Kind::Mat || P->Stride < 4) continue;
					const size_t N = P->Size();
					const size_t S = static_cast<size_t>(P->Stride);
					for (size_t K = 0; K + 1 < N; ++K)
					{
						Ax.push_back(P->V[K * S]); Ay.push_back(P->V[K * S + 1]); Bx.push_back(P->V[(K + 1) * S]); By.push_back(P->V[(K + 1) * S + 1]);
						Hh.push_back(0.25 * (P->V[K * S + 3] + P->V[(K + 1) * S + 3]));
					}
				}
		}
		for (size_t K = 0; K < Ax.size(); ++K)
		{
			const double X0 = std::min(Ax[K], Bx[K]), X1 = std::max(Ax[K], Bx[K]), Y0 = std::min(Ay[K], By[K]), Y1 = std::max(Ay[K], By[K]);
			const double M = Hh[K] + 4.0;
			for (int Gx = CellOf(X0 - M, Cell); Gx <= CellOf(X1 + M, Cell); ++Gx)
				for (int Gy = CellOf(Y0 - M, Cell); Gy <= CellOf(Y1 + M, Cell); ++Gy) Cells[Net::CellKey(Gx, Gy)].push_back(static_cast<int>(K));
		}
		if (!LakesFile.empty())
		{
			JValue Doc;
			if (!Read(LakesFile, Doc)) return false;
			const JValue* Ls = Doc.Get("lakes");
			if (Ls && Ls->K == JValue::Kind::Arr)
				for (const JValue& L : Ls->A)
				{
					const JValue* P = L.Get("pts");
					if (!P || P->K != JValue::Kind::Mat || P->Stride < 2) continue;
					Lake Lk;
					const size_t N = P->Size(), S = static_cast<size_t>(P->Stride);
					double Mnx = kInf, Mxx = -kInf, Mny = kInf, Mxy = -kInf;
					for (size_t K = 0; K < N; ++K)
					{
						const double X = P->V[K * S], Y = P->V[K * S + 1];
						Lk.Poly.push_back({ X, Y });
						Mnx = std::min(Mnx, X); Mxx = std::max(Mxx, X); Mny = std::min(Mny, Y); Mxy = std::max(Mxy, Y);
					}
					Lk.X0 = Mnx - 3.0; Lk.X1 = Mxx + 3.0; Lk.Y0 = Mny - 3.0; Lk.Y1 = Mxy + 3.0;
					Lakes.push_back(std::move(Lk));
				}
		}
		return true;
	}

	double Water::RiverClearance(const std::vector<std::array<double, 2>>& Pts) const
	{
		if (Pts.empty() || Ax.empty()) return 1e9;
		double Mnx = Pts[0][0], Mxx = Pts[0][0], Mny = Pts[0][1], Mxy = Pts[0][1];
		for (const auto& P : Pts) { Mnx = std::min(Mnx, P[0]); Mxx = std::max(Mxx, P[0]); Mny = std::min(Mny, P[1]); Mxy = std::max(Mxy, P[1]); }
		const double Cx = 0.5 * (Mnx + Mxx), Cy = 0.5 * (Mny + Mxy);
		const auto It = Cells.find(Net::CellKey(CellOf(Cx, Cell), CellOf(Cy, Cell)));
		if (It == Cells.end()) return 1e9;
		double Best = 1e300;
		for (const int K : It->second)
		{
			const size_t Ki = static_cast<size_t>(K);
			const double Abx = Bx[Ki] - Ax[Ki], Aby = By[Ki] - Ay[Ki];
			const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
			for (const auto& P : Pts)
			{
				const double T = std::min(1.0, std::max(0.0, ((P[0] - Ax[Ki]) * Abx + (P[1] - Ay[Ki]) * Aby) / L2));
				const double Qx = Ax[Ki] + T * Abx, Qy = Ay[Ki] + T * Aby;
				Best = std::min(Best, std::hypot(P[0] - Qx, P[1] - Qy) - Hh[Ki]);
			}
		}
		return Best;
	}

	bool Water::RiverClearanceBelow(const std::vector<std::array<double, 2>>& Pts, double Threshold) const
	{
		if (Pts.empty() || Ax.empty()) return false;
		double Mnx = Pts[0][0], Mxx = Pts[0][0], Mny = Pts[0][1], Mxy = Pts[0][1];
		for (const auto& P : Pts) { Mnx = std::min(Mnx, P[0]); Mxx = std::max(Mxx, P[0]); Mny = std::min(Mny, P[1]); Mxy = std::max(Mxy, P[1]); }
		const double Cx = 0.5 * (Mnx + Mxx), Cy = 0.5 * (Mny + Mxy);
		const auto It = Cells.find(Net::CellKey(CellOf(Cx, Cell), CellOf(Cy, Cell)));
		if (It == Cells.end()) return false;
		for (const int K : It->second)
		{
			const size_t Ki = static_cast<size_t>(K);
			const double Abx = Bx[Ki] - Ax[Ki], Aby = By[Ki] - Ay[Ki];
			const double L2 = std::max(Abx * Abx + Aby * Aby, 1e-9);
			for (const auto& P : Pts)
			{
				const double T = std::min(1.0, std::max(0.0, ((P[0] - Ax[Ki]) * Abx + (P[1] - Ay[Ki]) * Aby) / L2));
				const double Qx = Ax[Ki] + T * Abx, Qy = Ay[Ki] + T * Aby;
				if (std::hypot(P[0] - Qx, P[1] - Qy) - Hh[Ki] < Threshold) return true;
			}
		}
		return false;
	}

	bool Water::InLake(const std::vector<std::array<double, 2>>& Pts) const
	{
		for (const Lake& Lk : Lakes)
			for (const auto& P : Pts)
			{
				const double Px = P[0], Py = P[1];
				if (!(Lk.X0 <= Px && Px <= Lk.X1 && Lk.Y0 <= Py && Py <= Lk.Y1)) continue;
				bool C = false;
				const size_t N = Lk.Poly.size();
				size_t Jj = N - 1;
				for (size_t I = 0; I < N; ++I)
				{
					const double Xi = Lk.Poly[I][0], Yi = Lk.Poly[I][1], Xj = Lk.Poly[Jj][0], Yj = Lk.Poly[Jj][1];
					if ((Yi > Py) != (Yj > Py) && Px < (Xj - Xi) * (Py - Yi) / (Yj - Yi) + Xi) C = !C;
					Jj = I;
				}
				if (C) return true;
			}
		return false;
	}

	// ================================================================================ chains
	std::vector<Piece> Walk(const Net& N, int RoadIdx, int Side0, double MaxLen, double StartArc)
	{
		std::vector<Piece> Pieces;
		double Total = 0.0;
		std::vector<std::pair<int, int>> Seen;
		int CurU = RoadIdx, CurSide = Side0;
		bool First = true;
		while (true)
		{
			const Road& R = N.Roads[static_cast<size_t>(CurU)];
			std::vector<Pt3> P = R.P;
			if (CurSide == 1) std::reverse(P.begin(), P.end());
			if (First && StartArc >= 0.0)
			{
				std::vector<double> Cum = R.Cum;
				if (CurSide == 1) { for (size_t I = 0; I < Cum.size(); ++I) Cum[I] = R.Len - R.Cum[Cum.size() - 1 - I]; }
				const size_t K = SearchLeft(Cum, StartArc);
				Pt3 X0;
				if (!P.empty())
				{
					std::vector<double> Fx(P.size()), Fy(P.size()), Fz(P.size());
					for (size_t I = 0; I < P.size(); ++I) { Fx[I] = P[I].X; Fy[I] = P[I].Y; Fz[I] = P[I].Z; }
					X0.X = Interp(StartArc, Cum, Fx); X0.Y = Interp(StartArc, Cum, Fy); X0.Z = Interp(StartArc, Cum, Fz);   // np.interp(start_arc, cum, P[:, c])
				}
				std::vector<Pt3> NP;
				NP.push_back(X0);
				if (K < P.size()) NP.insert(NP.end(), P.begin() + static_cast<std::ptrdiff_t>(K), P.end());
				P = std::move(NP);
			}
			First = false;
			if (P.size() >= 2)
			{
				Piece Pc;
				Pc.Road = CurU; Pc.Uid = R.Uid; Pc.P = P; Pc.Struct = R.Struct; Pc.Cls = R.Cls; Pc.Half = R.Width * 0.5 + Shoulder(R.Cls);
				Pieces.push_back(std::move(Pc));
				for (size_t I = 1; I < P.size(); ++I) Total += std::hypot(P[I].X - P[I - 1].X, P[I].Y - P[I - 1].Y);
			}
			if (Total >= MaxLen || std::find(Seen.begin(), Seen.end(), std::make_pair(CurU, CurSide)) != Seen.end()) break;
			Seen.emplace_back(CurU, CurSide);
			const int End = N.NodeOf[static_cast<size_t>(CurU)][static_cast<size_t>(1 - CurSide)];
			if (End >= static_cast<int>(N.J.size())) break;
			const Pt3& Last = P.back();
			const Pt3& Back = P[P.size() >= 8 ? P.size() - 8 : 0];
			double V0x = Last.X - Back.X, V0y = Last.Y - Back.Y;
			const double Nv = std::hypot(V0x, V0y);
			if (Nv < 1e-6) break;
			V0x /= Nv; V0y /= Nv;
			bool Have = false;
			int BestFirst = 0, BestU = -1, BestS = 0;
			double BestDev = 0.0;
			for (const Arm& A : N.J[static_cast<size_t>(End)].Arms)
			{
				if (A.Idx == CurU && A.Side == 1 - CurSide) continue;
				const Road& O = N.Roads[static_cast<size_t>(A.Idx)];
				if (O.Cls > std::max(R.Cls, 2)) continue;
				double Dwx, Dwy;
				N.ArmDir(A.Idx, A.Side, Dwx, Dwy);
				const double Dev = std::fabs(Deg(std::atan2(V0x * Dwy - V0y * Dwx, V0x * Dwx + V0y * Dwy)));
				const bool Same = !R.Ref.empty() && O.Ref == R.Ref;                       // the numbered route may turn at a T: follow it
				const int KeyFirst = (Same && Dev <= 140.0) ? 0 : 1;
				if (!Have || KeyFirst < BestFirst || (KeyFirst == BestFirst && Dev < BestDev)) { Have = true; BestFirst = KeyFirst; BestDev = Dev; BestU = A.Idx; BestS = A.Side; }
			}
			if (!Have || (BestFirst == 1 && BestDev > 50.0)) break;
			CurU = BestU; CurSide = BestS;
		}
		return Pieces;
	}

	Chain MakeChain(const std::vector<Piece>& Pieces, const Pt3* ExtraFirst)
	{
		std::vector<Pt3> P;
		std::vector<char> St;
		std::vector<double> Hf;
		std::vector<int64_t> Ud;
		std::vector<int> Cl;
		if (ExtraFirst) { P.push_back(*ExtraFirst); St.push_back(0); Hf.push_back(0.0); Ud.push_back(-1); Cl.push_back(0); }
		for (const Piece& Pc : Pieces)
			for (const Pt3& Q : Pc.P) { P.push_back(Q); St.push_back(Pc.Struct ? 1 : 0); Hf.push_back(Pc.Half); Ud.push_back(Pc.Uid); Cl.push_back(Pc.Cls); }
		Chain Ch;
		if (P.empty()) return Ch;
		// keep a row only when it is more than 1e-6 from the row before it (compared on the unfiltered list)
		std::vector<Pt3> P2; std::vector<char> S2; std::vector<double> H2; std::vector<int64_t> U2; std::vector<int> C2;
		for (size_t I = 0; I < P.size(); ++I)
		{
			if (I > 0 && !(std::hypot(P[I].X - P[I - 1].X, P[I].Y - P[I - 1].Y) > 1e-6)) continue;
			P2.push_back(P[I]); S2.push_back(St[I]); H2.push_back(Hf[I]); U2.push_back(Ud[I]); C2.push_back(Cl[I]);
		}
		std::vector<double> D(P2.size(), 0.0);
		for (size_t I = 1; I < P2.size(); ++I) D[I] = D[I - 1] + std::hypot(P2[I].X - P2[I - 1].X, P2[I].Y - P2[I - 1].Y);
		// resample every 2 m (the last sample at the end when it is more than 0.3 m past the last step)
		std::vector<double> S;
		if (D.back() < 1e-6) S.push_back(0.0);
		else
		{
			const double Stop = D.back() + 1e-9;
			const int Count = static_cast<int>(std::ceil(Stop / 2.0));
			for (int I = 0; I < Count; ++I) S.push_back(static_cast<double>(I) * 2.0);
			if (S.back() < D.back() - 0.3) S.push_back(D.back());
		}
		if (D.back() < 1e-6) { Ch.P.push_back(P2[0]); Ch.U.push_back(0.0); }
		else
		{
			std::vector<double> Fx(P2.size()), Fy(P2.size()), Fz(P2.size());
			for (size_t I = 0; I < P2.size(); ++I) { Fx[I] = P2[I].X; Fy[I] = P2[I].Y; Fz[I] = P2[I].Z; }
			for (const double Sv : S) { Pt3 Q; Q.X = Interp(Sv, D, Fx); Q.Y = Interp(Sv, D, Fy); Q.Z = Interp(Sv, D, Fz); Ch.P.push_back(Q); Ch.U.push_back(Sv); }
		}
		const size_t N = Ch.P.size();
		Ch.Struct.assign(N, 0); Ch.Half.assign(N, 0.0); Ch.Uid.assign(N, -1); Ch.Cls.assign(N, 0);
		for (size_t I = 0; I < N; ++I)
		{
			const size_t Idx = std::min(SearchRight(D, Ch.U[I]) == 0 ? size_t(0) : SearchRight(D, Ch.U[I]) - 1, P2.size() - 1);
			Ch.Struct[I] = S2[Idx]; Ch.Half[I] = H2[Idx]; Ch.Uid[I] = U2[Idx]; Ch.Cls[I] = C2[Idx];
		}
		// the structure flag spreads 12 m (6 samples) to both sides
		std::vector<char> Dil(N, 0);
		for (size_t I = 0; I < N; ++I)
		{
			const size_t A = I >= 6 ? I - 6 : 0, B = std::min(I + 6, N - 1);
			for (size_t K = A; K <= B; ++K) if (Ch.Struct[K]) { Dil[I] = 1; break; }
		}
		Ch.Struct = Dil;
		Ch.T.assign(N, std::array<double, 2>{ 1.0, 0.0 });
		for (size_t I = 0; I < N; ++I)
		{
			const size_t A = I >= 3 ? I - 3 : 0, B = std::min(I + 3, N - 1);
			const double Vx = Ch.P[B].X - Ch.P[A].X, Vy = Ch.P[B].Y - Ch.P[A].Y, Nv = std::hypot(Vx, Vy);
			if (Nv > 1e-6) Ch.T[I] = { Vx / Nv, Vy / Nv };
		}
		return Ch;
	}

	Chain ReverseChain(const Chain& C)
	{
		Chain R;
		const size_t N = C.P.size();
		R.P.assign(C.P.rbegin(), C.P.rend());
		R.U.resize(N); R.Struct.resize(N); R.Half.resize(N); R.T.resize(N); R.Uid.resize(N); R.Cls.resize(N);
		for (size_t I = 0; I < N; ++I)
		{
			R.U[I] = C.U.back() - C.U[N - 1 - I];
			R.Struct[I] = C.Struct[N - 1 - I];
			R.Half[I] = C.Half[N - 1 - I];
			R.Uid[I] = C.Uid[N - 1 - I];
			R.Cls[I] = C.Cls[N - 1 - I];
			R.T[I] = { -C.T[N - 1 - I][0], -C.T[N - 1 - I][1] };
		}
		return R;
	}

	// ================================================================================ placer
	void Placer::SetMouthClear(double D)
	{
		MouthD = D;
		MouthCells.clear();
		if (D <= 0.0) return;
		for (const Road& R : Nt.Roads)
			if (R.Struct && !R.P.empty())
				for (const Pt3* P : { &R.P.front(), &R.P.back() }) MouthCells[Net::CellKey(CellOf(P->X, 64.0), CellOf(P->Y, 64.0))].push_back({ P->X, P->Y });
	}

	bool Placer::NearMouth(double X, double Y) const
	{
		const int Gx = CellOf(X, 64.0), Gy = CellOf(Y, 64.0);
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const auto It = MouthCells.find(Net::CellKey(Gx + A, Gy + B));
				if (It == MouthCells.end()) continue;
				for (const auto& P : It->second) if (std::hypot(P[0] - X, P[1] - Y) < MouthD) return true;
			}
		return false;
	}

	bool Placer::TooClose(double X, double Y, double D) const
	{
		const int Gx = CellOf(X, 64.0), Gy = CellOf(Y, 64.0);
		for (int A = -1; A <= 1; ++A)
			for (int B = -1; B <= 1; ++B)
			{
				const auto It = CellP.find(Net::CellKey(Gx + A, Gy + B));
				if (It == CellP.end()) continue;
				for (const auto& P : It->second) if (std::hypot(P[0] - X, P[1] - Y) < D) return true;
			}
		return false;
	}

	void Placer::Add(double X, double Y)
	{
		Placed.push_back({ X, Y });
		CellP[Net::CellKey(CellOf(X, 64.0), CellOf(Y, 64.0))].push_back({ X, Y });
	}

	bool Placer::EvalSpot(const Chain& Ch, int I, double W, double L, int Posts, Spot& Out)
	{
		const size_t Ii = static_cast<size_t>(I);
		const double Qx = Ch.P[Ii].X, Qy = Ch.P[Ii].Y;
		const double Tx = Ch.T[Ii][0], Ty = Ch.T[Ii][1];
		const double Lx = Ty, Ly = -Tx;                                          // left of the travel direction in game axes
		const double Px = Qx + Lx * L, Py = Qy + Ly * L;
		// face: toward the traffic 60 m earlier along the road, at most MAX_TOE_DEG away from straight back along the road
		const double Bx = -Tx, By = -Ty;
		size_t Jj = SearchLeft(Ch.U, Ch.U[Ii] - 60.0);
		Jj = std::min(Jj, Ii);
		double Fx = Ch.P[Jj].X - Px, Fy = Ch.P[Jj].Y - Py;
		const double Nf = std::hypot(Fx, Fy);
		if (Nf > 1e-6) { Fx /= Nf; Fy /= Nf; } else { Fx = Bx; Fy = By; }
		const double Ang = Deg(std::atan2(Bx * Fy - By * Fx, Bx * Fx + By * Fy));
		if (std::fabs(Ang) > MAX_TOE_DEG)
		{
			const double A = Rad(std::copysign(MAX_TOE_DEG, Ang));
			Fx = Bx * std::cos(A) - By * std::sin(A);
			Fy = Bx * std::sin(A) + By * std::cos(A);
		}
		const double Rx = Fy, Ry = -Fx;                                          // board left-to-right axis as the driver sees it
		std::vector<std::array<double, 2>> Foot2;
		Foot2.reserve(27);
		std::array<double, 9> Us;
		const double Start = -W / 2, Stop = W / 2, Step = (Stop - Start) / 8.0;
		for (int K = 0; K < 9; ++K) Us[static_cast<size_t>(K)] = static_cast<double>(K) * Step + Start;
		Us[8] = Stop;
		for (int K = 0; K < 9; ++K) Foot2.push_back({ Px + Rx * Us[static_cast<size_t>(K)], Py + Ry * Us[static_cast<size_t>(K)] });
		for (int K = 0; K < 9; ++K) Foot2.push_back({ Foot2[static_cast<size_t>(K)][0] + Fx * 0.4, Foot2[static_cast<size_t>(K)][1] + Fy * 0.4 });
		for (int K = 0; K < 9; ++K) Foot2.push_back({ Foot2[static_cast<size_t>(K)][0] - Fx * 0.4, Foot2[static_cast<size_t>(K)][1] - Fy * 0.4 });
		if (Nt.ClearanceBelow(Foot2, CLEAR_EDGE + CLEAR_MARGIN)) { Fail.Add("road edge < 3 m"); return false; }
		if (MouthD > 0.0 && NearMouth(Px, Py)) { Fail.Add("bridge / tunnel mouth"); return false; }
		double Zp[2];
		int NPost;
		if (Posts == 2)
		{
			Zp[0] = Gr.At(Px + Rx * (W / 2 - POST_INSET), Py + Ry * (W / 2 - POST_INSET));
			Zp[1] = Gr.At(Px - Rx * (W / 2 - POST_INSET), Py - Ry * (W / 2 - POST_INSET));
			NPost = 2;
		}
		else { Zp[0] = Gr.At(Px, Py); Zp[1] = Zp[0]; NPost = 1; }
		double ZfMax = -kInf;
		for (const auto& P : Foot2) ZfMax = std::max(ZfMax, Gr.At(P[0], P[1]));
		const double Zr = Gr.At(Qx + Lx * (Ch.Half[Ii] + 0.3), Qy + Ly * (Ch.Half[Ii] + 0.3));
		if (Wa.RiverClearanceBelow(Foot2, WATER_CLEAR)) { Fail.Add("in a river"); return false; }
		if (Wa.InLake(Foot2)) { Fail.Add("in a lake"); return false; }
		const double ZpMax = NPost == 2 ? std::max(Zp[0], Zp[1]) : Zp[0], ZpMin = NPost == 2 ? std::min(Zp[0], Zp[1]) : Zp[0];
		if (Posts == 2 && std::fabs(Zp[0] - Zp[1]) > FOOT_DIFF_MAX) { Fail.Add("posts differ in height"); return false; }
		if (ZpMax - Zr > VERGE_ABOVE) { Fail.Add("cut face (ground above road)"); return false; }
		if (Zr - ZpMin > VERGE_BELOW) { Fail.Add("drop (ground below road)"); return false; }
		const double Z0 = ZpMin;
		if (ZfMax - Z0 > FOOT_CLEAR) { Fail.Add("ground rises into the board"); return false; }
		Out.X = Px; Out.Y = Py; Out.Z = Z0; Out.Fx = Fx; Out.Fy = Fy; Out.YawDeg = Deg(std::atan2(Fy, Fx)); Out.L = L; Out.AngDeg = Ang; Out.Zr = Zr;
		return true;
	}

	bool Placer::Search(const Chain& Ch, double URef, int Direction, double RangeLo, double RangeHi, double Range2Lo, double Range2Hi, double Pref, double W, int Posts, const std::function<bool(const Spot&)>* Accept, Spot& Out)
	{
		const double Ranges[2][2] = { { RangeLo, RangeHi }, { Range2Lo, Range2Hi } };
		const double Step = 3.0;
		for (int R = 0; R < 2; ++R)
		{
			const double Lo = Ranges[R][0], Hi = Ranges[R][1];
			std::vector<double> Ss;
			const double Delta = (Lo + Step) - Lo;
			const double Count = std::ceil((Hi + 1e-6 - Lo) / Step);
			for (int K = 0; K < static_cast<int>(Count); ++K) Ss.push_back(Lo + static_cast<double>(K) * Delta);
			std::vector<size_t> Order(Ss.size());
			for (size_t K = 0; K < Order.size(); ++K) Order[K] = K;
			std::stable_sort(Order.begin(), Order.end(), [&](size_t A, size_t B) { return std::fabs(Ss[A] - Pref) < std::fabs(Ss[B] - Pref); });
			for (const size_t Oi : Order)
			{
				const double S = Ss[Oi];
				const double U = URef + static_cast<double>(Direction) * S;
				if (U < 1.0 || U > Ch.U.back() - 1.0) { Fail.Add("chain too short"); continue; }
				// argmin |U_i - U| (the first of equal ones)
				size_t Hi2 = SearchLeft(Ch.U, U);
				size_t Idx;
				if (Hi2 == 0) Idx = 0;
				else if (Hi2 >= Ch.U.size()) Idx = Ch.U.size() - 1;
				else Idx = (std::fabs(Ch.U[Hi2 - 1] - U) <= std::fabs(Ch.U[Hi2] - U)) ? Hi2 - 1 : Hi2;
				if (Ch.Struct[Idx]) { Fail.Add("bridge / tunnel"); continue; }
				const double Lbase = Ch.Half[Idx] + CLEAR_EDGE + W * 0.5 * 0.97 + 0.2;
				for (int Dl = 0; Dl < 8; ++Dl)
				{
					Spot Sp;
					if (!EvalSpot(Ch, static_cast<int>(Idx), W, Lbase + static_cast<double>(Dl) * 0.5, Posts, Sp)) continue;
					if (TooClose(Sp.X, Sp.Y)) { Fail.Add("too close to another sign"); break; }
					if (Accept && !(*Accept)(Sp)) { Fail.Add("too many direction boards nearby"); break; }
					Sp.S = S; Sp.I = static_cast<int>(Idx);
					Out = Sp;
					return true;
				}
			}
		}
		return false;
	}

	std::string TopReason(const FailCounter& Now, const FailCounter& Before)
	{
		std::string Best;
		long long BestN = 0;
		for (const auto& It : Now.Items)
		{
			const long long D = It.second - Before.Get(It.first);
			if (D > BestN) { BestN = D; Best = It.first; }
		}
		return BestN > 0 ? Best : std::string("no candidate spot");
	}

	const char* ArrowOf(double ThetaDeg)
	{
		const double A = std::fabs(ThetaDeg);
		if (A < 22) return "U";
		if (A < 62) return ThetaDeg > 0 ? "UR" : "UL";
		return ThetaDeg > 0 ? "R" : "L";
	}
}
