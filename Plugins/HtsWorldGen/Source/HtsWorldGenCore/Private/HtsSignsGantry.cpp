#ifdef _MSC_VER
#pragma float_control(precise, on)
#pragma fp_contract(off)
#endif

// The placement rules and the road chain of the overhead gantries: C++ port of Tools/roads/gantry_core.py (the reference). The numbers come out like numpy's: pairwise sums, linspace, mod with the sign of the divisor.

#include "HtsSignsGantry.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace HtsSigns
{
	namespace Gantry
	{
		namespace
		{
			constexpr double kPi = 3.14159265358979323846;
			double Deg(double R) { return R * (180.0 / kPi); }
			constexpr double kInfG = std::numeric_limits<double>::infinity();

			/** _pt_seg of the reference: distance of a point to a segment. */
			double PtSeg(double Px, double Py, double S0x, double S0y, double S1x, double S1y)
			{
				const double Sx = S1x - S0x, Sy = S1y - S0y;
				const double L2 = std::max(Sx * Sx + Sy * Sy, 1e-12);
				const double T = std::min(1.0, std::max(0.0, ((Px - S0x) * Sx + (Py - S0y) * Sy) / L2));
				const double Qx = S0x + T * Sx, Qy = S0y + T * Sy;
				return std::hypot(Px - Qx, Py - Qy);
			}

			int64_t Cell(double V) { return static_cast<int64_t>(FloorDiv(V, 64.0)); }
		}

		double NpSum(const double* A, size_t N)
		{
			if (N < 8)
			{
				double Res = 0.0;
				for (size_t I = 0; I < N; ++I) Res += A[I];
				return Res;
			}
			if (N <= 128)
			{
				double R[8];
				for (int J = 0; J < 8; ++J) R[J] = A[J];
				size_t I = 8;
				for (; I < N - (N % 8); I += 8) for (int J = 0; J < 8; ++J) R[J] += A[I + static_cast<size_t>(J)];
				double Res = ((R[0] + R[1]) + (R[2] + R[3])) + ((R[4] + R[5]) + (R[6] + R[7]));
				for (; I < N; ++I) Res += A[I];
				return Res;
			}
			size_t N2 = N / 2;
			N2 -= N2 % 8;
			return NpSum(A, N2) + NpSum(A + N2, N - N2);
		}

		double PyMod(double X, double Y)
		{
			double Mod = std::fmod(X, Y);
			if (Mod != 0.0 && ((Y < 0.0) != (Mod < 0.0))) Mod += Y;
			return Mod;
		}

		std::vector<double> LinSpace(double Start, double Stop, int Num)
		{
			std::vector<double> Y(static_cast<size_t>(std::max(Num, 0)));
			if (Num <= 0) return Y;
			if (Num == 1) { Y[0] = Start; return Y; }
			const double Step = (Stop - Start) / static_cast<double>(Num - 1);
			for (int I = 0; I < Num; ++I) Y[static_cast<size_t>(I)] = static_cast<double>(I) * Step + Start;
			Y.back() = Stop;
			return Y;
		}

		double SpanFor(double Half)
		{
			return std::ceil(2.0 * (Half + LEG_OFFSET) / SPAN_STEP - 1e-9) * SPAN_STEP;
		}

		double SegSegDist(const double P[2], const double Q[2], const double A[2], const double B[2])
		{
			const double D1x = Q[0] - P[0], D1y = Q[1] - P[1];
			const double D2x = B[0] - A[0], D2y = B[1] - A[1];
			auto Cross = [](double Ux, double Uy, double Vx, double Vy) { return Ux * Vy - Uy * Vx; };
			const double O1 = Cross(D1x, D1y, A[0] - P[0], A[1] - P[1]), O2 = Cross(D1x, D1y, B[0] - P[0], B[1] - P[1]);
			const double O3 = Cross(D2x, D2y, P[0] - A[0], P[1] - A[1]), O4 = Cross(D2x, D2y, Q[0] - A[0], Q[1] - A[1]);
			if (O1 * O2 < 0.0 && O3 * O4 < 0.0) return 0.0;
			const double Da = PtSeg(A[0], A[1], P[0], P[1], Q[0], Q[1]), Db = PtSeg(B[0], B[1], P[0], P[1], Q[0], Q[1]);
			const double Dp = PtSeg(P[0], P[1], A[0], A[1], B[0], B[1]), Dq = PtSeg(Q[0], Q[1], A[0], A[1], B[0], B[1]);
			return std::min(std::min(Da, Db), std::min(Dp, Dq));
		}

		double DistPtSeg(double X, double Y, const double P[2], const double Q[2])
		{
			const double Dx = Q[0] - P[0], Dy = Q[1] - P[1];
			const double L2 = std::max(Dx * Dx + Dy * Dy, 1e-12);
			const double T = std::min(1.0, std::max(0.0, ((X - P[0]) * Dx + (Y - P[1]) * Dy) / L2));
			return std::hypot(X - (P[0] + T * Dx), Y - (P[1] + T * Dy));
		}

		XYChain::XYChain(const Chain& Ch) : C(&Ch)
		{
			X.reserve(Ch.P.size()); Y.reserve(Ch.P.size()); Z.reserve(Ch.P.size());
			for (const Pt3& P : Ch.P) { X.push_back(P.X); Y.push_back(P.Y); Z.push_back(P.Z); }
		}

		std::array<double, 2> XYChain::At(double U) const { return { Interp(U, C->U, X), Interp(U, C->U, Y) }; }

		double TurnDeg(const XYChain& G, double U0, double Length, int Parts)
		{
			const std::vector<double> Us = LinSpace(U0 - Length / 2, U0 + Length / 2, Parts + 1);
			std::vector<std::array<double, 2>> Pts;
			for (const double U : Us) Pts.push_back(G.At(U));
			std::vector<double> H;
			for (size_t I = 0; I + 1 < Pts.size(); ++I) H.push_back(Deg(std::atan2(Pts[I + 1][1] - Pts[I][1], Pts[I + 1][0] - Pts[I][0])));
			double Best = 0.0;
			bool First = true;
			for (const double A : H)
				for (const double B : H)
				{
					const double Dh = std::fabs(PyMod(A - B + 180.0, 360.0) - 180.0);
					if (First || Dh > Best) { Best = Dh; First = false; }
				}
			return Best;
		}

		EndIndex::EndIndex(const Net& N)
		{
			for (int Side = 0; Side < 2; ++Side)
				for (size_t U = 0; U < N.Roads.size(); ++U)
				{
					const Road& R = N.Roads[U];
					if (R.Cls > 1 || R.P.empty()) continue;
					const Pt3& P = Side == 0 ? R.P.front() : R.P.back();
					Xy.push_back({ P.X, P.Y });
					Ids.emplace_back(static_cast<int>(U), Side);
				}
		}

		namespace
		{
			double PieceLength(const Piece& Pc)
			{
				std::vector<double> L;
				for (size_t I = 1; I < Pc.P.size(); ++I) L.push_back(std::hypot(Pc.P[I].X - Pc.P[I - 1].X, Pc.P[I].Y - Pc.P[I - 1].Y));
				return NpSum(L.data(), L.size());
			}
		}

		std::vector<Piece> ExtendedWalk(const Net& N, const EndIndex& E, const Arm& A, double MaxLen)
		{
			std::vector<Piece> Pieces = Walk(N, A.Idx, A.Side, MaxLen);
			if (Pieces.empty()) return Pieces;
			double Total = 0.0;
			for (const Piece& Pc : Pieces) Total += PieceLength(Pc);
			std::unordered_set<int> Used;
			for (const Piece& Pc : Pieces) Used.insert(Pc.Road);
			while (Total < MaxLen)
			{
				const std::vector<Pt3>& P = Pieces.back().P;
				if (P.size() < 2) break;
				const double Ex = P.back().X, Ey = P.back().Y;
				const size_t K8 = P.size() >= 8 ? P.size() - 8 : 0;
				double V0x = Ex - P[K8].X, V0y = Ey - P[K8].Y;
				const double N0 = std::hypot(V0x, V0y);
				if (N0 < 1e-6) break;
				V0x /= N0; V0y /= N0;
				bool Have = false;
				double BestDev = 0.0;
				int BestU = -1, BestS = 0;
				for (size_t K = 0; K < E.Xy.size(); ++K)
				{
					if (!(std::hypot(E.Xy[K][0] - Ex, E.Xy[K][1] - Ey) < TOUCH_M)) continue;
					const int U2 = E.Ids[K].first, S2 = E.Ids[K].second;
					if (Used.count(U2)) continue;
					double Dwx, Dwy;
					N.ArmDir(U2, S2, Dwx, Dwy);
					const double Dev = std::fabs(Deg(std::atan2(V0x * Dwy - V0y * Dwx, V0x * Dwx + V0y * Dwy)));
					if (Dev <= 40.0 && (!Have || Dev < BestDev)) { Have = true; BestDev = Dev; BestU = U2; BestS = S2; }
				}
				if (!Have) break;
				const std::vector<Piece> More = Walk(N, BestU, BestS, MaxLen - Total);
				if (More.empty()) break;
				for (const Piece& Pc : More) { Pieces.push_back(Pc); Used.insert(Pc.Road); Total += PieceLength(Pc); }
			}
			return Pieces;
		}

		Chain BuildChain(const Net& N, const EndIndex& E, int J, const Arm& A, double MaxLen)
		{
			const Junction& Jn = N.J[static_cast<size_t>(J)];
			const std::vector<Piece> Pieces = ExtendedWalk(N, E, A, MaxLen);
			if (Pieces.empty()) return Chain();
			const Pt3 Jc{ Jn.X, Jn.Y, Jn.Z };
			return ReverseChain(MakeChain(Pieces, &Jc));
		}

		double JunctionSize(const Net& N, int J)
		{
			double S = 0.0;
			for (const Arm& A : N.J[static_cast<size_t>(J)].Arms)
			{
				const int C = N.Roads[static_cast<size_t>(A.Idx)].Cls;
				S += C == 0 ? 3.0 : (C == 1 ? 2.0 : (C == 2 ? 1.0 : 0.5));
			}
			return S;
		}

		// ================================================================================ the placer
		Placer::Placer(const Net& N, const Ground& G, const std::vector<SignPos>& S, const Water& W) : Nt(N), Gr(G), Wa(W), Signs(S)
		{
			StructSeg.resize(N.Su.size());
			for (size_t K = 0; K < N.Su.size(); ++K) StructSeg[K] = (N.Su[K] >= 0 && N.Roads[static_cast<size_t>(N.Su[K])].Struct) ? 1 : 0;
		}

		void Placer::SetObstacles(const std::vector<std::array<double, 2>>& Xy, double Radius)
		{
			ObstR = Radius; Obst = Xy; ObstCells.clear(); HaveObst = true;
			for (size_t K = 0; K < Xy.size(); ++K) ObstCells[Net::CellKey(static_cast<int>(Cell(Xy[K][0])), static_cast<int>(Cell(Xy[K][1])))].push_back(static_cast<int>(K));
		}

		bool Placer::NearObstacle(const std::vector<std::array<double, 2>>& Pts) const
		{
			double Cx = 0.0, Cy = 0.0;
			for (const auto& P : Pts) { Cx += P[0]; Cy += P[1]; }
			Cx /= static_cast<double>(Pts.size()); Cy /= static_cast<double>(Pts.size());
			const int Gx = static_cast<int>(Cell(Cx)), Gy = static_cast<int>(Cell(Cy));
			for (int A = -1; A <= 1; ++A)
				for (int B = -1; B <= 1; ++B)
				{
					const auto It = ObstCells.find(Net::CellKey(Gx + A, Gy + B));
					if (It == ObstCells.end()) continue;
					for (const int K : It->second)
						for (const auto& P : Pts) if (std::hypot(Obst[static_cast<size_t>(K)][0] - P[0], Obst[static_cast<size_t>(K)][1] - P[1]) < ObstR) return true;
				}
			return false;
		}

		bool Placer::BigJunctionBetween(const XYChain& G, double Ui)
		{
			if (BigFor != BetweenR)
			{
				Big.clear(); BigR.clear();
				for (const Junction& J : Nt.J) if (J.Arms.size() >= 3 && J.R >= BetweenR) { Big.push_back({ J.X, J.Y }); BigR.push_back(J.R); }
				BigFor = BetweenR;
			}
			if (Big.empty()) return false;
			const Chain& Ch = *G.C;
			std::vector<std::array<double, 2>> Wp;
			for (size_t K = 0; K < Ch.U.size(); ++K) if (Ch.U[K] >= Ui) Wp.push_back({ Ch.P[K].X, Ch.P[K].Y });
			if (Wp.size() < 2) return false;
			double Lox = Wp[0][0], Loy = Wp[0][1], Hix = Wp[0][0], Hiy = Wp[0][1];
			for (const auto& P : Wp) { Lox = std::min(Lox, P[0]); Loy = std::min(Loy, P[1]); Hix = std::max(Hix, P[0]); Hiy = std::max(Hiy, P[1]); }
			Lox -= 30.0; Loy -= 30.0; Hix += 30.0; Hiy += 30.0;
			const double Ex = Ch.P.back().X, Ey = Ch.P.back().Y;
			for (size_t K = 0; K < Big.size(); ++K)
			{
				const double Cx = Big[K][0], Cy = Big[K][1];
				if (!(Cx >= Lox && Cx <= Hix && Cy >= Loy && Cy <= Hiy)) continue;
				if (!(std::hypot(Cx - Ex, Cy - Ey) > BETWEEN_SKIP)) continue;
				double D = kInfG;
				for (size_t S = 0; S + 1 < Wp.size(); ++S) D = std::min(D, PtSeg(Cx, Cy, Wp[S][0], Wp[S][1], Wp[S + 1][0], Wp[S + 1][1]));
				if (D <= BigR[K] + 4.0) return true;
			}
			return false;
		}

		bool Placer::LosClear(const XYChain& G, double Ui, const double Q[2], const double Left[2], double Half) const
		{
			const Chain& Ch = *G.C;
			const double Width = 2.0 * (Half - 1.5);
			const double Lane = (Width >= 10.0 ? 0.375 : 0.25) * Width;
			const double C0 = Width >= 10.0 ? -Width / 4.0 : 0.0;
			const double Tgt[2] = { Q[0] + (-Left[0]) * C0, Q[1] + (-Left[1]) * C0 };
			const double Zc = Gr.At(Q[0], Q[1]);
			const double Ztgt = Zc + BOARD_BOTTOM + 0.5;
			const double Ue = Ui - LOS_BACK;
			const auto A = G.At(Ue - 5.0), B = G.At(Ue + 5.0);
			const double Vx = B[0] - A[0], Vy = B[1] - A[1], N = std::hypot(Vx, Vy);
			if (N < 1e-6) return false;
			const double Tx = Vx / N, Ty = Vy / N;
			const auto At0 = G.At(Ue);
			const double Pe[2] = { At0[0] + Ty * Lane, At0[1] + (-Tx) * Lane };
			const double Ze = Interp(Ue, Ch.U, G.Z) + H_CAR_EYE;
			const double D = std::hypot(Tgt[0] - Pe[0], Tgt[1] - Pe[1]);
			const int M = std::max(static_cast<int>(D / 2.0), 2);
			const std::vector<double> F = LinSpace(0.0, 1.0, M + 1);
			for (size_t K = 1; K + 1 < F.size(); ++K)
			{
				const double Xs = Pe[0] + (Tgt[0] - Pe[0]) * F[K], Ys = Pe[1] + (Tgt[1] - Pe[1]) * F[K];
				const double Zl = Ze + (Ztgt - Ze) * F[K];
				if (!(Gr.At(Xs, Ys) + 0.5 <= Zl)) return false;
			}
			return true;
		}

		bool Placer::Eval(const XYChain& G, int I, Spot& Out)
		{
			const Chain& Ch = *G.C;
			const size_t Ii = static_cast<size_t>(I);
			const double Q[2] = { Ch.P[Ii].X, Ch.P[Ii].Y };
			const double Ui = Ch.U[Ii];
			if (Ch.Struct[Ii]) { Fail.Add("bridge / tunnel"); return false; }
			if (Ch.Cls[Ii] > 1) { Fail.Add("road class below SH"); return false; }
			const auto A = G.At(Ui - 10.0), B = G.At(Ui + 10.0);
			const double Vx = B[0] - A[0], Vy = B[1] - A[1], Nv = std::hypot(Vx, Vy);
			const double T[2] = { Nv > 1e-6 ? Vx / Nv : Ch.T[Ii][0], Nv > 1e-6 ? Vy / Nv : Ch.T[Ii][1] };
			const double Left[2] = { T[1], -T[0] };
			const double Half = Ch.Half[Ii];
			const double S = SpanFor(Half);
			const double Trn = TurnDeg(G, Ui);
			if (Trn >= STRAIGHT_PLACE) { Fail.Add("road bends (>= 13 deg over 40 m)"); return false; }
			if (Ui < UPSTREAM_MIN) { Fail.Add("road ends < 150 m behind the gantry"); return false; }
			if (BetweenR >= 0.0 && BigJunctionBetween(G, Ui)) { Fail.Add("another big junction between the gantry and its junction"); return false; }
			{
				const auto A0 = G.At(Ui - 120.0), B0 = G.At(Ui - 40.0);
				const double Wx = B0[0] - A0[0], Wy = B0[1] - A0[1], Nn = std::hypot(Wx, Wy);
				bool Hidden = Nn < 1e-6;
				if (!Hidden) { const double Dot = (Wx / Nn) * T[0] + (Wy / Nn) * T[1]; Hidden = Deg(std::acos(std::min(1.0, std::max(-1.0, Dot)))) > SIGHT_DEG; }
				if (Hidden) { Fail.Add("bend within 120 m before the gantry (hidden)"); return false; }
			}
			if (!LosClear(G, Ui, Q, Left, Half)) { Fail.Add("terrain hides the boards from 80 m before"); return false; }
			const double PL[2] = { Q[0] + Left[0] * (S / 2), Q[1] + Left[1] * (S / 2) };
			const double PR[2] = { Q[0] - Left[0] * (S / 2), Q[1] - Left[1] * (S / 2) };
			std::vector<std::array<double, 2>> FL, FR;
			for (int Sx = -1; Sx <= 1; ++Sx)
				for (int Sy = -1; Sy <= 1; ++Sy)
				{
					const double Ox = Sx * LEG_HALF, Oy = Sy * LEG_HALF;
					FL.push_back({ PL[0] + Ox * T[0] + Oy * Left[0], PL[1] + Ox * T[1] + Oy * Left[1] });
					FR.push_back({ PR[0] + Ox * T[0] + Oy * Left[0], PR[1] + Ox * T[1] + Oy * Left[1] });
				}
			{
				std::vector<std::array<double, 2>> Both = FL;
				Both.insert(Both.end(), FR.begin(), FR.end());
				if (Nt.ClearanceBelow(Both, CLEAR_EDGE_LEG)) { Fail.Add("leg within 3 m of a road edge"); return false; }
			}
			// the segments around the span: structures, other roads, pads
			const double Cx = 0.5 * (PL[0] + PR[0]), Cy = 0.5 * (PL[1] + PR[1]);
			std::vector<int> Idx;
			{
				const int Gx = static_cast<int>(FloorDiv(Cx, Net::Cell)), Gy = static_cast<int>(FloorDiv(Cy, Net::Cell));
				const int R = static_cast<int>(FloorDiv(S / 2 + STRUCT_CLEAR + 30.0, Net::Cell)) + 1;
				for (int Aa = -R; Aa <= R; ++Aa)
					for (int Bb = -R; Bb <= R; ++Bb)
					{
						const std::vector<int>* V = Nt.CellAt(Gx + Aa, Gy + Bb);
						if (V) Idx.insert(Idx.end(), V->begin(), V->end());
					}
				std::sort(Idx.begin(), Idx.end());
				Idx.erase(std::unique(Idx.begin(), Idx.end()), Idx.end());
			}
			auto SegA = [&](int K, double* Out2) { Out2[0] = Nt.Ax[static_cast<size_t>(K)]; Out2[1] = Nt.Ay[static_cast<size_t>(K)]; };
			auto SegB = [&](int K, double* Out2) { Out2[0] = Nt.Bx[static_cast<size_t>(K)]; Out2[1] = Nt.By[static_cast<size_t>(K)]; };
			for (const int K : Idx)
			{
				if (!StructSeg[static_cast<size_t>(K)]) continue;
				double Sa[2], Sb[2];
				SegA(K, Sa); SegB(K, Sb);
				if (SegSegDist(PL, PR, Sa, Sb) < STRUCT_CLEAR) { Fail.Add("within 12 m of a bridge / tunnel"); return false; }
			}
			if (!Idx.empty())
			{
				std::unordered_set<int64_t> OwnUids;
				std::vector<std::array<double, 2>> Wp;
				for (size_t K = 0; K < Ch.U.size(); ++K)
					if (Ch.U[K] >= Ui - 90.0 && Ch.U[K] <= Ui + 90.0)
					{
						if (Ch.Uid[K] >= 0) OwnUids.insert(Ch.Uid[K]);
						Wp.push_back({ Ch.P[K].X, Ch.P[K].Y });
					}
				int Best = -1;
				double BestD = kInfG;
				for (const int K : Idx)
				{
					const int U = Nt.Su[static_cast<size_t>(K)];
					const double Mx = 0.5 * (Nt.Ax[static_cast<size_t>(K)] + Nt.Bx[static_cast<size_t>(K)]), My = 0.5 * (Nt.Ay[static_cast<size_t>(K)] + Nt.By[static_cast<size_t>(K)]);
					if (U >= 0 && OwnUids.count(Nt.Roads[static_cast<size_t>(U)].Uid))
					{
						double Mn = kInfG;
						for (const auto& P : Wp) Mn = std::min(Mn, std::hypot(P[0] - Mx, P[1] - My));
						if (Mn <= 2.5) continue;                                              // the carriageway under the span itself
					}
					double Sa[2], Sb[2];
					SegA(K, Sa); SegB(K, Sb);
					const double D = SegSegDist(PL, PR, Sa, Sb) - Nt.Hh[static_cast<size_t>(K)];
					if (Best < 0 || D < BestD) { Best = K; BestD = D; }
				}
				if (Best >= 0 && BestD < OTHER_CLEAR) { Fail.Add(Nt.Su[static_cast<size_t>(Best)] < 0 ? "other junction pad within 15 m" : "other road within 15 m"); return false; }
			}
			if (!Signs.empty())
			{
				double Mn = kInfG;
				for (const SignPos& Sp : Signs) Mn = std::min(Mn, DistPtSeg(Sp.X, Sp.Y, PL, PR) - Sp.HalfW);
				if (Mn < OTHER_CLEAR) { Fail.Add("other sign within 15 m"); return false; }
			}
			// water
			{
				const std::vector<std::array<double, 2>> One = { { Q[0], Q[1] } };
				const double Rr = Wa.RiverClearance(One);
				const double Rv = std::min(Wa.RiverClearance(FL), Wa.RiverClearance(FR));
				if (Rv < std::min(WATER_CLEAR, Rr + 0.5)) { Fail.Add("leg in a river"); return false; }
				if (Wa.InLake(FL) || Wa.InLake(FR)) { Fail.Add("leg in a lake"); return false; }
			}
			if (HaveObst && (NearObstacle(FL) || NearObstacle(FR))) { Fail.Add("leg near a building"); return false; }
			// ground: legs on the carved ground, not in a cut face, not on a drop
			const double Zc = Gr.At(Q[0], Q[1]);
			double Zl[2];
			for (int Leg = 0; Leg < 2; ++Leg)
			{
				const std::vector<std::array<double, 2>>& Fc = Leg == 0 ? FL : FR;
				const double Sgn = Leg == 0 ? 1.0 : -1.0;
				double Zf[9];
				for (size_t K = 0; K < 9; ++K) Zf[K] = Gr.At(Fc[K][0], Fc[K][1]);
				const double Ze = Gr.At(Q[0] + Left[0] * Sgn * (Half + 0.3), Q[1] + Left[1] * Sgn * (Half + 0.3));
				const double Zmax = *std::max_element(Zf, Zf + 9), Zmin = *std::min_element(Zf, Zf + 9);
				if (Zmax - Zmin > LEG_RING) { Fail.Add("ground uneven under a leg"); return false; }
				if (Zmax - Ze > VERGE_ABOVE) { Fail.Add("leg in a cut face (ground above road)"); return false; }
				if (Ze - Zmin > VERGE_BELOW) { Fail.Add("leg on a drop (ground below road)"); return false; }
				if (Zc - Zmin > LEG_SINK - LEG_BURY) { Fail.Add("leg too far below the pivot"); return false; }
				Zl[Leg] = NpSum(Zf, 9) / 9.0;
			}
			if (std::fabs(Zl[0] - Zl[1]) > FOOT_DIFF_MAX) { Fail.Add("legs differ in height"); return false; }
			Out = Spot();
			Out.X = Q[0]; Out.Y = Q[1]; Out.Z = Zc; Out.ZRoad = Ch.P[Ii].Z; Out.Yaw = Deg(std::atan2(-T[1], -T[0])); Out.S = S; Out.Half = Half;
			Out.T = { T[0], T[1] }; Out.Left = { Left[0], Left[1] }; Out.PL = { PL[0], PL[1] }; Out.PR = { PR[0], PR[1] };
			Out.ZL = Zl[0]; Out.ZR = Zl[1]; Out.I = I; Out.U = Ui; Out.Turn = Trn; Out.Uid = Ch.Uid[Ii];
			return true;
		}

		bool Placer::Search(const XYChain& G, Spot& Out)
		{
			const Chain& Ch = *G.C;
			bool Have = false;
			const double Lo = AHEAD_LO, Hi = AHEAD_HI, Step = 2.0;
			const int Count = static_cast<int>(std::ceil((Hi + 1e-6 - Lo) / Step));
			for (int K = 0; K < Count; ++K)
			{
				const double Sv = Lo + static_cast<double>(K) * Step;
				const double U = Ch.U.back() - Sv;
				if (U < 22.0) { Fail.Add("chain too short"); continue; }
				size_t I = 0;
				for (size_t K2 = 1; K2 < Ch.U.size(); ++K2) if (std::fabs(Ch.U[K2] - U) < std::fabs(Ch.U[I] - U)) I = K2;      // argmin: the first of equal ones
				Spot Sp;
				if (!Eval(G, static_cast<int>(I), Sp)) continue;
				bool Close = false;
				for (const auto& P : Placed) if (std::hypot(Sp.X - P[0], Sp.Y - P[1]) < Spacing) { Close = true; break; }
				if (Close) { Fail.Add("too close to another gantry"); continue; }
				Sp.Before = Ch.U.back() - Ch.U[I];
				Sp.Cost = std::fabs(Sp.Before - AHEAD_PREF) / 30.0 + Sp.Turn / 3.0;
				if (!Have || Sp.Cost < Out.Cost) { Out = Sp; Have = true; }
			}
			return Have;
		}
	}
}
