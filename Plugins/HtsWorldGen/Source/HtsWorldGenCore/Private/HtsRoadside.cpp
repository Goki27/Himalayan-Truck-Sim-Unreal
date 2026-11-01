// Roadside stage: the placement rules (see HtsRoadside.h). Every piece gets the id of its rule and the clause of the profile; nothing stands in a lane, on a junction surface or on a deck.
#include "HtsRoadside.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <unordered_map>

namespace HtsRoadside
{
	namespace
	{
		const double RsPi = 3.14159265358979323846;
		const double LaneTolM = 0.02;     // a footprint corner this far inside a lane limit is "in the lane"
		const double FreeM = 0.1;         // design: two pieces keep this gap (footprint to footprint)
		const double InsideTolM = 0.10;   // design: the ground may rise this far over a piece's foot under its footprint (a post's buried part allows more) before it stands in the slope
		const double InsideVisM = 0.05;   // design: a piece counts as inside the ground when the ground reaches this far past its allowance (the audit's own "buried" margin; parapet blocks met it by 1-4 cm at a corner, unseen)
		const double CurveWinM = 10.0;    // chord over which curvature is measured (the corridor's C08 uses 10 m chords too)

		double RsWrap(double A) { while (A > RsPi) A -= 2 * RsPi; while (A < -RsPi) A += 2 * RsPi; return A; }
		double RsDeg(double R) { return R * 180.0 / RsPi; }

		struct Lcg { uint32_t S; explicit Lcg(uint32_t Seed) : S(Seed ? Seed : 1u) {} double Next() { S = S * 1664525u + 1013904223u; return (S >> 8) * (1.0 / 16777216.0); } };

		/** A road as continuous functions of s: position, unwrapped heading, lane limit per side. */
		struct Geo
		{
			const Road* R = nullptr;
			std::vector<double> S, Seg;        // heading per segment, unwrapped (exact on a polyline: a bend starts where its first turned segment does)
			double Len = 0;
			bool Build(const Road& Rd)
			{
				R = &Rd; S.clear(); Seg.clear();
				const size_t N = Rd.Smp.size();
				if (N < 2) return false;
				for (const Sample& Sm : Rd.Smp) S.push_back(Sm.S);
				Len = S.back() - S.front();
				if (!(Len > 0)) return false;
				Seg.resize(N - 1);
				for (size_t i = 0; i + 1 < N; ++i) Seg[i] = std::atan2(Rd.Smp[i + 1].Y - Rd.Smp[i].Y, Rd.Smp[i + 1].X - Rd.Smp[i].X);
				for (size_t i = 1; i < Seg.size(); ++i) Seg[i] = Seg[i - 1] + RsWrap(Seg[i] - Seg[i - 1]);
				return true;
			}
			size_t Idx(double Sv) const { const auto It = std::upper_bound(S.begin(), S.end(), Sv); size_t i = It == S.begin() ? 0 : static_cast<size_t>(It - S.begin()) - 1; return std::min(i, S.size() - 2); }
			double T(double Sv, size_t& i) const { Sv = std::clamp(Sv, S.front(), S.back()); i = Idx(Sv); const double D = S[i + 1] - S[i]; return D > 0 ? (Sv - S[i]) / D : 0.0; }
			void Pos(double Sv, double& X, double& Y, double& Z) const
			{
				size_t i; const double t = T(Sv, i); const Sample& A = R->Smp[i]; const Sample& B = R->Smp[i + 1];
				X = A.X + t * (B.X - A.X); Y = A.Y + t * (B.Y - A.Y); Z = A.Z + t * (B.Z - A.Z);
			}
			double Heading(double Sv) const { size_t i; T(Sv, i); return Seg[i]; }
			// the heading of the segment under s (exact on a polyline, used to set pieces square to the road)
			double SegHeading(double Sv) const { size_t i; T(Sv, i); return std::atan2(R->Smp[i + 1].Y - R->Smp[i].Y, R->Smp[i + 1].X - R->Smp[i].X); }
			double Lane(double Sv, bool bLeft) const { size_t i; const double t = T(Sv, i); return (1 - t) * R->LaneLimit(i, bLeft) + t * R->LaneLimit(i + 1, bLeft); }
			double Curv(double Sv) const
			{
				const double A = std::max(S.front(), Sv - 0.5 * CurveWinM), B = std::min(S.back(), Sv + 0.5 * CurveWinM);
				return B - A > 1e-6 ? (Heading(B) - Heading(A)) / (B - A) : 0.0;
			}
			/** A point Lat metres left (+) / right (-) of the centre line at s, square to the segment. */
			void At(double Sv, double Lat, double& X, double& Y, double& Z) const
			{
				Pos(Sv, X, Y, Z);
				const double H = SegHeading(Sv);
				X += -std::sin(H) * Lat; Y += std::cos(H) * Lat;
			}
		};

		struct Rect { double Cx, Cy, Ux, Uy, X0, X1, Y0, Y1; };   // piece frame: origin (Cx, Cy), unit +X (Ux, Uy), extents
		void Corners(const Rect& R, double (&Px)[5], double (&Py)[5])
		{
			const double Xs[5] = { R.X0, R.X1, R.X1, R.X0, 0.5 * (R.X0 + R.X1) }, Ys[5] = { R.Y0, R.Y0, R.Y1, R.Y1, 0.5 * (R.Y0 + R.Y1) };
			for (int k = 0; k < 5; ++k) { Px[k] = R.Cx + Xs[k] * R.Ux - Ys[k] * R.Uy; Py[k] = R.Cy + Xs[k] * R.Uy + Ys[k] * R.Ux; }
		}
		/** A piece that stands on the ground with all it shows above it (G3, producer 1 Nov): not a flush drain or pit, a wire, an overhead board, a hump, a barrier (its foot follows the falling ground at the formation edge: the corridor A/B set 62,693 blocks 0.1-1 m into it on the road side, short of code height, not a cut face), a culvert headwall
		 *  (built into the slope) or a parapet-top post. */
		bool Standing(const Placement& P, const KitPiece& K)
		{
			return K.Bbox[5] > 0.05 && !K.Overhead && P.Rule != "H1" && P.Rule != "P1" && P.Rule != "P2" && P.Rule != "P3" && P.Mesh.rfind("SM_HTS_Rd_Wire", 0) != 0 && P.Mesh.rfind("SM_HTS_Rd_Culvert_Head", 0) != 0 && P.Mesh != "SM_HTS_Rd_Delineator_Parapet";
		}
		Rect RectOf(const Placement& P, const KitPiece& K)
		{
			const double Yr = P.Yaw * RsPi / 180.0;
			Rect R{ P.X, P.Y, std::cos(Yr), std::sin(Yr), K.Bbox[0] * P.Sx, K.Bbox[1] * P.Sx, K.Bbox[2] * P.Sy, K.Bbox[3] * P.Sy };
			if (R.X0 > R.X1) std::swap(R.X0, R.X1);
			if (R.Y0 > R.Y1) std::swap(R.Y0, R.Y1);
			return R;
		}
		bool Overlap(const Rect& A, const Rect& B, double Gap)
		{
			// separating axis test on the two pairs of axes
			auto Proj = [](const Rect& R, double Ax, double Ay, double& Lo, double& Hi)
			{
				double Px[5], Py[5]; Corners(R, Px, Py); Lo = 1e300; Hi = -1e300;
				for (int k = 0; k < 4; ++k) { const double D = Px[k] * Ax + Py[k] * Ay; Lo = std::min(Lo, D); Hi = std::max(Hi, D); }
			};
			const double Axes[4][2] = { { A.Ux, A.Uy }, { -A.Uy, A.Ux }, { B.Ux, B.Uy }, { -B.Uy, B.Ux } };
			for (const auto& Ax : Axes)
			{
				double L0, H0, L1, H1; Proj(A, Ax[0], Ax[1], L0, H0); Proj(B, Ax[0], Ax[1], L1, H1);
				if (H0 + Gap <= L1 || H1 + Gap <= L0) return false;
			}
			return true;
		}

		using CellKey = int64_t;
		CellKey Key(int I, int J) { return (static_cast<int64_t>(I) << 32) ^ static_cast<uint32_t>(J); }
		const double CellM = 8.0;

		/** What a rule needs besides the input: the road segments in a grid (lane checks), the pieces placed so far (overlap checks), the bridge roads. */
		struct Ctx
		{
			const Input& In;
			Result& Out;
			std::vector<Geo> Geos;
			std::unordered_map<CellKey, std::vector<std::pair<int, int>>> Segs;     // road, segment
			std::unordered_map<CellKey, std::vector<int>> Pieces;
			std::unordered_map<CellKey, std::vector<int>> ZoneCells;   // zones by cell (a square holds hundreds of junction outlines)
			size_t Indexed = 0;
			std::string Note;   // appended to the clause of every piece committed while set (the as-built label)
			Ctx(const Input& I, Result& O) : In(I), Out(O)
			{
				Geos.resize(In.Roads.size());
				for (size_t r = 0; r < In.Roads.size(); ++r)
				{
					if (!Geos[r].Build(In.Roads[r])) continue;
					const Road& Rd = In.Roads[r];
					for (size_t i = 0; i + 1 < Rd.Smp.size(); ++i)
					{
						const Sample& A = Rd.Smp[i]; const Sample& B = Rd.Smp[i + 1];
						if (!std::isfinite(A.X + A.Y + B.X + B.Y)) continue;
						const double Pad = std::max({ A.Hw, A.Ml, A.Mr, B.Hw, B.Ml, B.Mr }) + 1.5;
						const int I0 = static_cast<int>(std::floor((std::min(A.X, B.X) - Pad) / CellM)), I1 = static_cast<int>(std::floor((std::max(A.X, B.X) + Pad) / CellM));
						const int J0 = static_cast<int>(std::floor((std::min(A.Y, B.Y) - Pad) / CellM)), J1 = static_cast<int>(std::floor((std::max(A.Y, B.Y) + Pad) / CellM));
						if ((I1 - I0) * static_cast<int64_t>(J1 - J0) > 10000) continue;
						for (int ci = I0; ci <= I1; ++ci) for (int cj = J0; cj <= J1; ++cj) Segs[Key(ci, cj)].push_back({ static_cast<int>(r), static_cast<int>(i) });
					}
				}
				for (size_t z = 0; z < In.Zones.size(); ++z)
				{
					const std::vector<double>& Xy = In.Zones[z].Xy;
					if (Xy.size() < 6) continue;
					double X0 = 1e300, X1 = -1e300, Y0 = 1e300, Y1 = -1e300;
					for (size_t i = 0; i + 1 < Xy.size(); i += 2) { X0 = std::min(X0, Xy[i]); X1 = std::max(X1, Xy[i]); Y0 = std::min(Y0, Xy[i + 1]); Y1 = std::max(Y1, Xy[i + 1]); }
					const int I0 = static_cast<int>(std::floor(X0 / CellM)), I1 = static_cast<int>(std::floor(X1 / CellM)), J0 = static_cast<int>(std::floor(Y0 / CellM)), J1 = static_cast<int>(std::floor(Y1 / CellM));
					if ((I1 - I0) * static_cast<int64_t>(J1 - J0) > 100000) continue;
					for (int ci = I0; ci <= I1; ++ci) for (int cj = J0; cj <= J1; ++cj) ZoneCells[Key(ci, cj)].push_back(static_cast<int>(z));
				}
				Sync();
			}
			void IndexPiece(int k)
			{
				const Placement& P = Out.P[static_cast<size_t>(k)];
				auto It = In.Kit.find(P.Mesh); if (It == In.Kit.end()) return;
				double Px[5], Py[5]; Corners(RectOf(P, It->second), Px, Py);
				double X0 = 1e300, X1 = -1e300, Y0 = 1e300, Y1 = -1e300;
				for (int c = 0; c < 4; ++c) { X0 = std::min(X0, Px[c]); X1 = std::max(X1, Px[c]); Y0 = std::min(Y0, Py[c]); Y1 = std::max(Y1, Py[c]); }
				for (int ci = static_cast<int>(std::floor(X0 / CellM)); ci <= static_cast<int>(std::floor(X1 / CellM)); ++ci)
					for (int cj = static_cast<int>(std::floor(Y0 / CellM)); cj <= static_cast<int>(std::floor(Y1 / CellM)); ++cj) Pieces[Key(ci, cj)].push_back(k);
			}
			void Sync() { while (Indexed < Out.P.size()) IndexPiece(static_cast<int>(Indexed++)); }

			/** Every placed piece whose cell lies within R of (X, Y) (a superset: callers test their own distance). */
			template <typename Fn> void ForNear(double X, double Y, double R, Fn&& F)
			{
				Sync();
				const int I0 = static_cast<int>(std::floor((X - R) / CellM)), I1 = static_cast<int>(std::floor((X + R) / CellM));
				const int J0 = static_cast<int>(std::floor((Y - R) / CellM)), J1 = static_cast<int>(std::floor((Y + R) / CellM));
				std::vector<int> Seen;
				for (int ci = I0; ci <= I1; ++ci) for (int cj = J0; cj <= J1; ++cj)
				{
					auto It = Pieces.find(Key(ci, cj)); if (It == Pieces.end()) continue;
					for (int k : It->second) { if (std::find(Seen.begin(), Seen.end(), k) != Seen.end()) continue; Seen.push_back(k); F(Out.P[static_cast<size_t>(k)]); }
				}
			}
			/** Inside the lane of any road (or on any part of a bridge / tunnel road), inside a zone. */
			bool Forbidden(double X, double Y, std::string* Why = nullptr, bool bLanesOk = false) const
			{
				auto Zc = ZoneCells.find(Key(static_cast<int>(std::floor(X / CellM)), static_cast<int>(std::floor(Y / CellM))));
				if (Zc != ZoneCells.end()) for (int z : Zc->second) if (In.Zones[static_cast<size_t>(z)].Inside(X, Y)) { if (Why) *Why = "on a " + In.Zones[static_cast<size_t>(z)].Kind; return true; }
				auto It = Segs.find(Key(static_cast<int>(std::floor(X / CellM)), static_cast<int>(std::floor(Y / CellM))));
				if (It == Segs.end() || bLanesOk) return false;
				for (const auto& [r, i] : It->second)
				{
					const Road& Rd = In.Roads[static_cast<size_t>(r)];
					const Sample& A = Rd.Smp[static_cast<size_t>(i)]; const Sample& B = Rd.Smp[static_cast<size_t>(i) + 1];
					const double Dx = B.X - A.X, Dy = B.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
					if (L2 <= 0) continue;
					const double T = std::clamp(((X - A.X) * Dx + (Y - A.Y) * Dy) / L2, 0.0, 1.0);
					const double D = std::hypot(X - (A.X + T * Dx), Y - (A.Y + T * Dy));
					const bool bLeft = (X - A.X) * (-Dy) + (Y - A.Y) * Dx >= 0;
					const double Lim = (1 - T) * Rd.LaneLimit(static_cast<size_t>(i), bLeft) + T * Rd.LaneLimit(static_cast<size_t>(i) + 1, bLeft);
					const double Extra = (Rd.Bridge || Rd.Tunnel) ? 1.0 : 0.0;   // a deck: nothing at its edge either (it has its own railing)
					if (D < Lim + Extra - LaneTolM) { if (Why) *Why = (Rd.Bridge || Rd.Tunnel) ? "on a deck" : "in a lane"; return true; }
				}
				return false;
			}
			/** In the band beyond the shoulder of a road (road I1: the hill-side drain, the valley-side parapet; IRC:52-2019 Table 6.2 note 5): only resolved roads have one. */
			bool InBand(double X, double Y) const
			{
				auto It = Segs.find(Key(static_cast<int>(std::floor(X / CellM)), static_cast<int>(std::floor(Y / CellM))));
				if (It == Segs.end()) return false;
				for (const auto& [r, i] : It->second)
				{
					const Road& Rd = In.Roads[static_cast<size_t>(r)];
					if (Rd.Band() <= 0.0 || Rd.Bridge || Rd.Tunnel) continue;
					const Sample& A = Rd.Smp[static_cast<size_t>(i)]; const Sample& B = Rd.Smp[static_cast<size_t>(i) + 1];
					const double Dx = B.X - A.X, Dy = B.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
					if (L2 <= 0) continue;
					const double T = ((X - A.X) * Dx + (Y - A.Y) * Dy) / L2;
					if (T < 0.0 || T > 1.0) continue;   // beside this segment only (a road end or a junction arm is not its band)
					const double D = std::hypot(X - (A.X + T * Dx), Y - (A.Y + T * Dy));
					const bool bLeft = (X - A.X) * (-Dy) + (Y - A.Y) * Dx >= 0;
					const double In0 = (1 - T) * Rd.LaneLimit(static_cast<size_t>(i), bLeft) + T * Rd.LaneLimit(static_cast<size_t>(i) + 1, bLeft) + Rd.Shoulder(bLeft);
					if (D > In0 + LaneTolM && D < In0 + Rd.Band() - LaneTolM) return true;
				}
				return false;
			}
			/** The road nearest to (X, Y) within Reach (no bridge or tunnel): its index, s and lateral offset (+ left of the sample order). False when none. */
			bool NearestRoad(double X, double Y, double Reach, int& Ri, double& S, double& Lat) const
			{
				double Best = Reach; Ri = -1;
				const int I0 = static_cast<int>(std::floor((X - Reach) / CellM)), I1 = static_cast<int>(std::floor((X + Reach) / CellM));
				const int J0 = static_cast<int>(std::floor((Y - Reach) / CellM)), J1 = static_cast<int>(std::floor((Y + Reach) / CellM));
				for (int ci = I0; ci <= I1; ++ci) for (int cj = J0; cj <= J1; ++cj)
				{
					auto It = Segs.find(Key(ci, cj)); if (It == Segs.end()) continue;
					for (const auto& [r, i] : It->second)
					{
						const Road& Rd = In.Roads[static_cast<size_t>(r)];
						if (Rd.Bridge || Rd.Tunnel) continue;
						const Sample& A = Rd.Smp[static_cast<size_t>(i)]; const Sample& Bs = Rd.Smp[static_cast<size_t>(i) + 1];
						const double Dx = Bs.X - A.X, Dy = Bs.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
						if (L2 <= 0) continue;
						const double T = std::clamp(((X - A.X) * Dx + (Y - A.Y) * Dy) / L2, 0.0, 1.0);
						const double D = std::hypot(X - (A.X + T * Dx), Y - (A.Y + T * Dy));
						if (D < Best) { Best = D; Ri = r; S = A.S + T * (Bs.S - A.S); Lat = ((X - A.X) * (-Dy) + (Y - A.Y) * Dx) / std::sqrt(L2); }
					}
				}
				return Ri >= 0;
			}
			/** The pieces that belong in the band: the hill drain and its catch pits, the culvert headwalls (their parapet in line with the valley parapets), the barriers, a delineator on a parapet. */
			static bool BandPiece(const Placement& P) { return P.Rule == "W2" || P.Rule == "G2" || P.Rule == "P1" || P.Rule == "P2" || P.Rule == "P3" || P.Mesh == "SM_HTS_Rd_CatchPit" || P.Mesh.rfind("SM_HTS_Rd_Culvert_Head", 0) == 0 || P.Mesh == "SM_HTS_Rd_Delineator_Parapet"; }
			/** Free footprint: no corner forbidden or (unless it belongs there) in a shoulder band, no overlap with a piece already placed (Ignore: rules whose pieces may touch it). */
			bool Free(const Placement& P, std::string* Why = nullptr, const std::string& IgnoreRule = std::string())
			{
				auto It = In.Kit.find(P.Mesh);
				if (It == In.Kit.end()) { if (Why) *Why = "no kit piece " + P.Mesh; return false; }
				const Rect Rc = RectOf(P, It->second);
				double Px[5], Py[5]; Corners(Rc, Px, Py);
				for (int k = 0; k < 5; ++k) if (Forbidden(Px[k], Py[k], Why)) return false;
				if (!BandPiece(P)) for (int k = 0; k < 5; ++k) if (InBand(Px[k], Py[k])) { if (Why) *Why = "in the shoulder band (the drain / the road's parapet)"; return false; }
				Sync();
				const int Ci = static_cast<int>(std::floor(P.X / CellM)), Cj = static_cast<int>(std::floor(P.Y / CellM));
				for (int di = -1; di <= 1; ++di) for (int dj = -1; dj <= 1; ++dj)
				{
					auto Pc = Pieces.find(Key(Ci + di, Cj + dj)); if (Pc == Pieces.end()) continue;
					for (int k : Pc->second)
					{
						const Placement& Q = Out.P[static_cast<size_t>(k)];
						if (!IgnoreRule.empty() && Q.Rule == IgnoreRule) continue;
						if (Q.Mesh.rfind("SM_HTS_Rd_Wire", 0) == 0) continue;   // a wire hangs over everything
						auto Kq = In.Kit.find(Q.Mesh); if (Kq == In.Kit.end() || Kq->second.Overhead) continue;   // an overhead board takes no room on the ground
						if (Overlap(Rc, RectOf(Q, Kq->second), FreeM)) { if (Why) *Why = "overlaps " + Q.Mesh; return false; }
					}
				}
				return true;
			}
			/** The road surface at s: the carved ground under the centre line + the seat when the input says so (road R5), else the graph's z. */
			double SurfaceZ(int Ri, double S) const
			{
				double X, Y, Z; Geos[static_cast<size_t>(Ri)].Pos(S, X, Y, Z);
				if (In.SurfaceSeatM >= 0.0 && In.Ground) { const double G = In.Ground(X, Y); if (std::isfinite(G)) return G + In.SurfaceSeatM; }
				return Z;
			}
			/** The road surface across the pavement and shoulders at s: the highest of the centre and both shoulder edges (a gantry's clearance counts over the whole width, IRC:67-2012 cl.4.7). */
			double SurfaceMax(int Ri, double S) const
			{
				double Z = SurfaceZ(Ri, S);
				const Geo& G = Geos[static_cast<size_t>(Ri)]; const Road& Rd = In.Roads[static_cast<size_t>(Ri)];
				if (In.SurfaceSeatM < 0.0 || !In.Ground) return Z;
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const bool bLeft = Sd == 0; const double L = G.Lane(S, bLeft) + Rd.Shoulder(bLeft);
					double Ex, Ey, Ez; G.At(S, bLeft ? L : -L, Ex, Ey, Ez);
					const double Gz = In.Ground(Ex, Ey);
					if (std::isfinite(Gz)) Z = std::max(Z, Gz + In.SurfaceSeatM);
				}
				return Z;
			}
			/** Lowest ground under the footprint (NaN when any sample is outside the ground). */
			double GroundMin(const Placement& P, double* Centre = nullptr) const
			{
				auto It = In.Kit.find(P.Mesh); if (It == In.Kit.end()) return NAN;
				double Px[5], Py[5]; Corners(RectOf(P, It->second), Px, Py);
				double G = 1e300;
				for (int k = 0; k < 5; ++k) { const double Z = In.Ground ? In.Ground(Px[k], Py[k]) : NAN; if (!std::isfinite(Z)) return NAN; G = std::min(G, Z); if (k == 4 && Centre) *Centre = Z; }
				return G;
			}
			/** Sets Z: at road level (code heights are above the roadway) when the buried part still reaches the ground, else lowered onto the ground; pieces whose top is at their origin
			 *  (drains, pits) sit flush with the ground. ShortM = how far the piece stands below its code height. False when there is no ground. */
			/** Sets Z: at road level (code heights are above the roadway) when the buried part still reaches the ground everywhere under the (pitched) piece, else lowered onto the
			 *  ground; pieces whose top is at their origin (drains, pits) sit flush with the ground. ShortM = how far the piece stands below its code height. False and Why when there
			 *  is no ground, or the piece would stand deeper than formation.max_drop_m under its code height (no formation: an un-carved spot). */
			bool SetZ(Placement& P, double RoadZ, const Profile& Pr, std::string& Why)
			{
				const KitPiece& K = In.Kit.at(P.Mesh);
				const Rect Rc = RectOf(P, K);
				double Px[5], Py[5]; Corners(Rc, Px, Py);
				const double Lx[5] = { Rc.X0, Rc.X1, Rc.X1, Rc.X0, 0.5 * (Rc.X0 + Rc.X1) };
				const double Tp = std::tan(P.Pitch * RsPi / 180.0);
				double Base = 1e300, Need = 1e300, Gc = NAN;
				for (int k = 0; k < 5; ++k)
				{
					const double G = In.Ground ? In.Ground(Px[k], Py[k]) : NAN;
					if (!std::isfinite(G) || !std::isfinite(RoadZ)) { Why = "no ground"; return false; }
					if (k == 4) Gc = G;
					Base = std::min(Base, G - Lx[k] * Tp);
					Need = std::min(Need, G - 0.05 - K.Bbox[4] - Lx[k] * Tp);
				}
				if (K.Bbox[5] <= 0.05) { P.Z = std::min(Gc, Need); return true; }   // flush with the ground, its bottom in the ground at every corner
				if (Base >= RoadZ)
				{
					P.Z = Base;   // the ground stands above the road here: the piece stands on it, unless the ground rises over its top somewhere (square run, R2: a terminal sank)
					if (P.Z + K.Bbox[5] < Gc - 0.05) { Why = "uneven ground would bury it"; return false; }
					return true;
				}
				P.Z = std::min(RoadZ, Need);
				P.ShortM = std::max(0.0, RoadZ - P.Z);
				if (P.Z + K.Bbox[5] < Gc - 0.05) { Why = "uneven ground would bury it"; return false; }
				if (Pr.Has("formation.max_drop_m") && P.ShortM > Pr.N("formation.max_drop_m")) { char B[96]; std::snprintf(B, sizeof(B), "no formation (the ground is %.2f m too low)", P.ShortM); Why = B; return false; }
				return true;
			}
			/** How far the ground rises into a standing piece over what it may hide (m; <= 0: clear; G3, producer 1 Nov: a chevron board stood in the rock cut): at every corner of
			 *  the (pitched) footprint the ground against the lowest part the piece shows there (a plate's bottom edge; a post's foot, which may sit in a slope as deep as its buried
			 *  part reaches, at least InsideTolM). A chevron board is a plate on posts (the kit, make_env_gap_kit.py: lower edge 1.2 m, IRC:35-2015 cl.14.3.4; one post, or two
			 *  0.25 m in from the plate ends): the plate's corners against its lower edge, the posts against their feet. Pieces that are not Standing return 0. */
			double IntoGround(const Placement& P) const
			{
				auto It = In.Kit.find(P.Mesh);
				if (It == In.Kit.end() || !In.Ground || !Standing(P, It->second)) return 0.0;
				const KitPiece& K = It->second;
				const bool bChevron = P.Mesh.rfind("SM_HTS_Rd_Chevron", 0) == 0;
				const Rect Rc = RectOf(P, K);
				double Px[5], Py[5]; Corners(Rc, Px, Py);
				const double Lx[4] = { Rc.X0, Rc.X1, Rc.X1, Rc.X0 };
				const double Tp = std::tan(P.Pitch * RsPi / 180.0), Tol = K.Bbox[4] < 0.0 ? std::max(InsideTolM, -K.Bbox[4] * P.Sz) : InsideTolM;
				const double Bottom = bChevron ? 1.2 * P.Sz : (K.Bbox[4] > 0.0 ? K.Bbox[4] * P.Sz : 0.0);
				double W = -1e300;
				for (int k = 0; k < 4; ++k) { const double G = In.Ground(Px[k], Py[k]); if (std::isfinite(G)) W = std::max(W, G - (P.Z + Bottom + Lx[k] * Tp) - (bChevron ? InsideTolM : Tol)); }
				if (bChevron)
				{
					const double Half = 0.5 * (Rc.Y1 - Rc.Y0), Yc = 0.5 * (Rc.Y0 + Rc.Y1);
					for (const double Yp : { Yc - std::max(0.0, Half - 0.25), Yc + std::max(0.0, Half - 0.25) })
					{
						const double G = In.Ground(Rc.Cx - Yp * Rc.Uy, Rc.Cy + Yp * Rc.Ux);
						if (std::isfinite(G)) W = std::max(W, G - P.Z - Tol);
					}
				}
				return W > -1e299 ? W : 0.0;
			}
			/** The height and grade of a piece: code heights above the roadway beside it, the pitch of a long piece, then SetZ when its Z is not given. False (Why) as SetZ. */
			bool Seat(Placement& P, const Profile& Pr, int Ri, double S, double RoadZ, std::string& Why)
			{
				// code heights count above the roadway beside the piece: with the carved seat that is the surface at the lane edge on its side (the formation follows the crossfall and superelevation)
				if (In.SurfaceSeatM >= 0.0 && In.Ground && Ri >= 0 && Geos[static_cast<size_t>(Ri)].R && (P.Side == 'L' || P.Side == 'R'))
				{
					const Geo& Ge = Geos[static_cast<size_t>(Ri)];
					const bool bLeft = P.Side == 'L';
					double Ex, Ey, Ez; const double L = std::max(0.0, Ge.Lane(S, bLeft) - 0.05); Ge.At(S, bLeft ? L : -L, Ex, Ey, Ez);
					const double G = In.Ground(Ex, Ey);
					if (std::isfinite(G)) RoadZ = G + In.SurfaceSeatM;
				}
				// a long piece follows the grade of the road under it
				const KitPiece& K = In.Kit.at(P.Mesh);
				if (std::fabs(K.Bbox[1] - K.Bbox[0]) >= 1.5 && Ri >= 0 && Geos[static_cast<size_t>(Ri)].R && P.Mesh.rfind("SM_HTS_Rd_Wire", 0) != 0)   // a wire is pitched pole to pole
				{
					const Geo& G = Geos[static_cast<size_t>(Ri)];
					const double Za = SurfaceZ(Ri, S - 2.0), Zb = SurfaceZ(Ri, S + 2.0);
					const double Ds = std::min(G.Len, S + 2.0) - std::max(0.0, S - 2.0);
					const double Along = std::cos((P.Yaw - RsDeg(G.SegHeading(S))) * RsPi / 180.0);   // pitch raises the yaw-forward end (scale, mirror included, applies before the rotation)
					if (Ds > 1e-6) P.Pitch = RsDeg(std::atan((Zb - Za) / Ds)) * (Along >= 0 ? 1.0 : -1.0);
					if (K.Bbox[5] <= 0.05 && In.Ground)
					{
						const double Yr = P.Yaw * RsPi / 180.0, Xm = 0.5 * (K.Bbox[2] + K.Bbox[3]);
						const double X0 = K.Bbox[0] * P.Sx, X1 = K.Bbox[1] * P.Sx;
						const double G0 = In.Ground(P.X + X0 * std::cos(Yr) - Xm * std::sin(Yr), P.Y + X0 * std::sin(Yr) + Xm * std::cos(Yr)), G1 = In.Ground(P.X + X1 * std::cos(Yr) - Xm * std::sin(Yr), P.Y + X1 * std::sin(Yr) + Xm * std::cos(Yr));
						// a drain follows the ground it is set in, but only its small undulations: within DrainTiltDeg of the road's grade (design value). Beyond that one end reached
						// up a cut face and the piece stood tilted out of it (g2_kakrighat frame, 31 Oct): it keeps the road's grade, as a lined drain is built
						const double DrainTiltDeg = 3.0;
						if (std::isfinite(G0) && std::isfinite(G1) && std::fabs(X1 - X0) > 1e-6)
						{
							const double Ground = RsDeg(std::atan((G1 - G0) / (X1 - X0)));
							if (std::fabs(Ground - P.Pitch) <= DrainTiltDeg) P.Pitch = Ground;
						}
					}
				}
				return !std::isnan(P.Z) || SetZ(P, RoadZ, Pr, Why);
			}
			bool Commit(Placement P, const std::string& RuleId, const Profile& Pr, int Ri, double S, double RoadZ, bool bCheck = true, const std::string& IgnoreRule = std::string())
			{
				P.Rule = RuleId; P.Road = Ri; P.S = S;
				auto Cl = Pr.Clause.find(RuleId); P.Clause = Cl == Pr.Clause.end() ? std::string() : Cl->second + Note;
				if (!In.Kit.count(P.Mesh)) { Out.Skips.push_back({ RuleId, "no kit piece " + P.Mesh, Ri, S }); return false; }
				if (!std::isfinite(P.X) || !std::isfinite(P.Y)) return false;
				std::string Why;
				if (bCheck && !Free(P, &Why, IgnoreRule)) { Out.Skips.push_back({ RuleId, P.Mesh + ": " + Why, Ri, S }); return false; }
				if (!Seat(P, Pr, Ri, S, RoadZ, Why)) { Out.Skips.push_back({ RuleId, P.Mesh + ": " + Why, Ri, S }); return false; }
				// nothing stands inside the ground: a board reaching into a cut face is moved (the rule tries a narrower board nearer the road) or left out
				if (const double Into = IntoGround(P); Into > InsideVisM) { char B[128]; std::snprintf(B, sizeof(B), "%s: inside the ground (the slope rises %.2f m into it)", P.Mesh.c_str(), Into); Out.Skips.push_back({ RuleId, B, Ri, S }); return false; }
				Out.P.push_back(P); ++Out.Count[RuleId];
				Sync();
				return true;
			}
		};

		/** Place builds one context for the whole run (the road grid of a square is large: built once, not per rule and road); the rule functions called on their own (tests)
		 *  build their own. Single-threaded: Place is not re-entrant. */
		Ctx* GPlaceCtx = nullptr;
		Ctx& CtxOf(const Input& In, Result& Out, std::unique_ptr<Ctx>& Hold)
		{
			if (GPlaceCtx && &GPlaceCtx->In == &In && &GPlaceCtx->Out == &Out) return *GPlaceCtx;
			Hold = std::make_unique<Ctx>(In, Out);
			return *Hold;
		}

		/** A piece whose road-facing side (-Y of the piece) has its face Off metres beyond the lane limit, on side bLeft (of the sample order), its +X along Dir (+1 sample order, -1 against). */
		Placement Beside(const Ctx& C, int Ri, double S, bool bLeft, double Off, const std::string& Mesh, int Dir = 0)
		{
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			Placement P; P.Mesh = Mesh; P.Side = bLeft ? 'L' : 'R'; P.Z = NAN;
			const KitPiece* K = C.In.Kit.count(Mesh) ? &C.In.Kit.at(Mesh) : nullptr;
			const double Y0 = K ? K->Bbox[2] : 0.0;
			const double Lat = G.Lane(S, bLeft) + Off - Y0;
			double Z; G.At(S, bLeft ? Lat : -Lat, P.X, P.Y, Z);
			// the -Y side faces the road: on the left the piece's +X runs with the samples, on the right against them
			const int D = Dir ? Dir : (bLeft ? 1 : -1);
			P.Yaw = RsDeg(G.SegHeading(S)) + (D > 0 ? 0.0 : 180.0);
			if (bLeft != (D > 0)) { P.Sx = -1.0; }   // facing the road but running the other way: mirror (only asked for by terminals)
			return P;
		}
		double RoadZAt(const Ctx& C, int Ri, double S) { return C.SurfaceZ(Ri, S); }

		/** A rule the run leaves out (Options.SkipRules): reported once per road. */
		bool Off(const Options& O, const char* RuleId, Result& Out, int Ri) { if (!O.SkipRules.count(RuleId)) return false; Out.Skips.push_back({ RuleId, "left out of this run (Options.SkipRules)", Ri, 0.0 }); return true; }

		bool Skipped(const Profile& Pr, const std::string& RuleId, const std::vector<std::string>& Keys, Result& Out, int Ri)
		{
			std::string Miss;
			if (Pr.Rule(RuleId, Keys, &Miss)) return false;
			Out.Skips.push_back({ RuleId, "profile " + Pr.Id + " does not source " + Miss, Ri, 0.0 });
			return true;
		}

		bool IsNH(const Road& R) { return R.Ref.rfind("NH", 0) == 0 || R.Highway == "trunk" || R.Highway == "motorway"; }

		/** The as-built density applies to this value: the run asks for it and the profile has the photo-observed rate. */
		bool AsBuilt(const Options& O, const Profile& Pr, const char* Key) { return O.Density == "as_built" && Pr.Has(Key); }
		const char* const AsBuiltNote = " | as-built density: photo-estimated rate (AB)";

		/** The barrier warrant at s on one side: the carved ground falls more than drop_steep_m steeper than steep_slope beyond the verge, or the fill is embankment_m high. */
		bool Warrant(const Ctx& C, const Options& O, const Profile& Pr, int Ri, double S, bool bLeft)
		{
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			if (!C.In.Ground) return false;
			const double Lane = G.Lane(S, bLeft), Probe = Pr.N("barrier.probe_m");
			double X1, Y1, Z, X2, Y2;
			G.At(S, bLeft ? Lane + O.VergeM : -(Lane + O.VergeM), X1, Y1, Z);
			G.At(S, bLeft ? Lane + O.VergeM + Probe : -(Lane + O.VergeM + Probe), X2, Y2, Z);
			const double G1 = C.In.Ground(X1, Y1), G2 = C.In.Ground(X2, Y2);
			if (!std::isfinite(G1) || !std::isfinite(G2) || !std::isfinite(Z)) return false;
			Z = C.SurfaceZ(Ri, S);   // the road surface (the graph z, or the carved seat + its depth)
			const double H = Z - G2;
			if (H >= Pr.N("barrier.embankment_m")) return true;
			return H >= Pr.N("barrier.drop_steep_m") && (G1 - G2) / Probe > Pr.N("barrier.steep_slope");
		}

		/** The edge rises at s on one side (the hill side, a cut face): the carved ground probe_m beyond the verge stands drop_steep_m or more above the road surface (Warrant
		 *  mirrored: IRC:119-2015 Table 1's 0.6 m read as a face, a design value). Delineators mark an edge that drops away, never this one (producer 1 Nov; IRC:79-2019 cl.3.7 (ii) e,
		 *  IRC:SP:48-2023 cl.10.14.1 c). False when the profile does not source the warrant's keys. */
		bool Rises(const Ctx& C, const Options& O, const Profile& Pr, int Ri, double S, bool bLeft)
		{
			if (!C.In.Ground || !Pr.Has("barrier.probe_m") || !Pr.Has("barrier.drop_steep_m") || Ri < 0 || Ri >= static_cast<int>(C.Geos.size()) || !C.Geos[static_cast<size_t>(Ri)].R) return false;
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			const double L = G.Lane(S, bLeft) + O.VergeM + Pr.N("barrier.probe_m");
			double X, Y, Z; G.At(S, bLeft ? L : -L, X, Y, Z);
			const double Gz = C.In.Ground(X, Y);
			return std::isfinite(Gz) && Gz - C.SurfaceZ(Ri, S) >= Pr.N("barrier.drop_steep_m");
		}

		/** Runs [a, b] of s where Pred holds, sampled every Step; gaps up to Join merged; runs shorter than MinLen dropped. */
		std::vector<std::pair<double, double>> Runs(double Len, double Step, double Join, double MinLen, const std::function<bool(double)>& Pred)
		{
			std::vector<std::pair<double, double>> V;
			double A = -1;
			for (double S = 0; S <= Len + 1e-9; S += Step)
			{
				const bool B = Pred(std::min(S, Len));
				if (B && A < 0) A = S;
				if (!B && A >= 0) { V.push_back({ A, S - Step }); A = -1; }
			}
			if (A >= 0) V.push_back({ A, Len });
			std::vector<std::pair<double, double>> M;
			for (const auto& R : V) { if (!M.empty() && R.first - M.back().second <= Join) M.back().second = R.second; else M.push_back(R); }
			M.erase(std::remove_if(M.begin(), M.end(), [&](const std::pair<double, double>& R) { return R.second - R.first < MinLen; }), M.end());
			return M;
		}

		/** A bend: its extent, smallest radius, turn (sample order) and whether it is a hairpin. */
		struct Bend { double B0, B1, R, Turn; bool bLeft, bHairpin; };
		std::vector<Bend> Bends(const Ctx& C, int Ri, double MaxR, double MinTurn)
		{
			const Road& Rd = C.In.Roads[static_cast<size_t>(Ri)];
			std::vector<Bend> V;
			const std::vector<Curve> All = Curves(Rd, 1e6, 0.0);
			for (const Hairpin& H : Rd.Hairpins)
			{
				Bend B{ H.S - 0.5 * H.RadiusM * H.TurnDeg * RsPi / 180.0, H.S + 0.5 * H.RadiusM * H.TurnDeg * RsPi / 180.0, H.RadiusM, H.TurnDeg, true, true };
				for (const Curve& Cv : All) if (H.S >= Cv.S0 - 1 && H.S <= Cv.S1 + 1) { B.B0 = Cv.S0; B.B1 = Cv.S1; B.bLeft = Cv.bLeftTurn; break; }
				const double Hd = C.Geos[static_cast<size_t>(Ri)].Heading(B.B1) - C.Geos[static_cast<size_t>(Ri)].Heading(B.B0);
				if (std::fabs(Hd) > 1e-6) B.bLeft = Hd > 0;
				B.B0 = std::max(B.B0, 0.0); B.B1 = std::min(B.B1, C.Geos[static_cast<size_t>(Ri)].Len);
				V.push_back(B);
			}
			for (const Curve& Cv : Curves(Rd, MaxR, MinTurn))
			{
				bool bHp = false;
				for (const Bend& B : V) if (B.bHairpin && Cv.S1 >= B.B0 && Cv.S0 <= B.B1) bHp = true;
				if (!bHp) V.push_back({ Cv.S0, Cv.S1, Cv.MinR, Cv.TurnDeg, Cv.bLeftTurn, false });
			}
			std::sort(V.begin(), V.end(), [](const Bend& A, const Bend& B) { if (A.bHairpin != B.bHairpin) return A.bHairpin; return A.B0 < B.B0; });
			return V;
		}

		bool Usable(const Ctx& C, int Ri)
		{
			const Road& Rd = C.In.Roads[static_cast<size_t>(Ri)];
			return !Rd.Bridge && !Rd.Tunnel && C.Geos[static_cast<size_t>(Ri)].R != nullptr;
		}

		/** Width taken by the hill-side drain (W2) beside the lane at s (0 where there is none): pieces on that edge stand beyond it. */
		double DrainBeside(const Ctx& C, const Profile& Pr, int Ri, double S, bool bLeft)
		{
			const Road& Rd = C.In.Roads[static_cast<size_t>(Ri)];
			if (!Pr.Rule("W2", { "drain.side_w_m", "drain.panel_m" }) || !Pr.Applies("W2", Rd.Highway)) return 0.0;
			for (const EdgeRun& E : bLeft ? Rd.EdgeL : Rd.EdgeR) if (E.Kind == "wall" && S >= E.S0 - 2.0 && S <= E.S1 + 2.0) return Pr.N("drain.side_w_m") + 0.2;   // the drain piece is 0.8 m wide
			return 0.0;
		}

		/** The shoulder by class from the profile: shoulder.* with their applies_to class lists, prefix match (trunk_link is a trunk, as the road generator reads it). */
		double ClassShoulderM(const Profile& Pr, const std::string& Highway)
		{
			for (const char* Key : { "shoulder.track_m", "shoulder.nh_sh_m", "shoulder.mdr_m" })
			{
				auto It = Pr.Classes.find(Key);
				if (!Pr.Has(Key) || It == Pr.Classes.end()) continue;
				for (const std::string& Cl : It->second) if (Highway.rfind(Cl, 0) == 0) return Pr.N(Key);
			}
			return Pr.Has("shoulder.other_m") ? Pr.N("shoulder.other_m") : 0.0;
		}
		/** The shoulder of a road on one side (graph v2 or resolved, else the class table: a test that calls one rule) and the band beyond it. */
		double ShM(const Road& Rd, const Profile& Pr, bool bLeft) { const double V = bLeft ? Rd.ShoulderL : Rd.ShoulderR; return V >= 0.0 ? V : ClassShoulderM(Pr, Rd.Highway); }
		double BdM(const Road& Rd, const Profile& Pr) { return Rd.BandM >= 0.0 ? Rd.BandM : (Pr.Has("formation.band_m") ? Pr.N("formation.band_m") : 0.0); }

		/** A W-beam stands on this edge near s: pieces go behind it (its face offset + the rail depth + the post clearance). */
		double RailBeside(Ctx& C, const Profile& Pr, int Ri, double S, bool bLeft)
		{
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			double X, Y, Z; const double L = G.Lane(S, bLeft) + 1.0; G.At(S, bLeft ? L : -L, X, Y, Z);
			bool bRail = false;
			C.ForNear(X, Y, 10.0, [&](const Placement& Q) { if (Q.Rule == "P3" && Q.Road == Ri && Q.Side == (bLeft ? 'L' : 'R') && std::fabs(Q.S - S) < 6.0) bRail = true; });
			return bRail ? std::max(Pr.N("wbeam.offset_m"), ShM(C.In.Roads[static_cast<size_t>(Ri)], Pr, bLeft)) + 0.087 + 0.3 : 0.0;
		}

		/** Where the near edge of a plate Width wide goes, from the lane limit: IRC:67-2012 cl.4.2 allows 0.6-3 m from the carriageway edge, so it stands in the earthen
		 *  shoulder when it fits there; else beyond the band (and the drain, 0.2 m wider than the band). Without a shoulder: beyond the drain or the rail, as before. */
		double NearEdge(Ctx& C, const Profile& Pr, int Ri, double S, bool bLeft, double Lateral, double Width)
		{
			const Road& Rd = C.In.Roads[static_cast<size_t>(Ri)];
			const double Sh = ShM(Rd, Pr, bLeft), Extra = std::max(DrainBeside(C, Pr, Ri, S, bLeft), RailBeside(C, Pr, Ri, S, bLeft));
			if (Sh <= 0.0) return std::max(Lateral, Extra + 0.1);
			if (RailBeside(C, Pr, Ri, S, bLeft) > 0.0) return std::max({ Lateral, Extra + 0.1, Sh + BdM(Rd, Pr) + 0.1 });   // behind the rail (it carries the sheeting), clear of its band
			if (Lateral + Width <= Sh - 0.05) return Lateral;
			return std::max(Lateral, Sh + std::max(BdM(Rd, Pr), Extra) + 0.1);
		}

		// ---- W-beam (P3) and parapets (P1 / P2) ----
		std::vector<std::pair<double, double>> WBeamRuns(Ctx& C, const Options& O, int Ri, const Profile& Pr, bool bLeft)
		{
			std::vector<std::pair<double, double>> V;
			const Road& Rd = C.In.Roads[static_cast<size_t>(Ri)];
			if (Pr.N("wbeam.nh_only") > 0 && !IsNH(Rd)) return V;
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			const double Beyond = Pr.N("wbeam.beyond_m"), MinRun = Pr.N("wbeam.min_run_m");
			std::vector<std::pair<double, std::pair<double, double>>> Cand;   // smallest radius, run
			for (const Curve& Cv : Curves(Rd, Pr.N("wbeam.curve_r_max"), 0.0))
			{
				double A = Cv.S0 - Beyond, B = Cv.S1 + Beyond;
				if (B - A < MinRun) { const double M = 0.5 * (A + B); A = M - 0.5 * MinRun; B = M + 0.5 * MinRun; }
				A = std::max(A, 0.0); B = std::min(B, G.Len);
				bool bAny = false;
				for (double S = A; S <= B && !bAny; S += 2.0) bAny = Warrant(C, O, Pr, Ri, S, bLeft);
				if (bAny) Cand.push_back({ Cv.MinR, { A, B } });
			}
			// as built: the sharpest curves keep their rail until the photo-observed share of the side is used (the others get the parapets their warrant gives)
			const bool bAb = AsBuilt(O, Pr, "asbuilt.wbeam_share");
			if (bAb) std::stable_sort(Cand.begin(), Cand.end(), [](const auto& X, const auto& Y) { return X.first < Y.first; });
			double Used = 0.0;
			for (const auto& Cd : Cand)
			{
				const double L = Cd.second.second - Cd.second.first;
				if (bAb && Used + L > Pr.N("asbuilt.wbeam_share") * G.Len) continue;
				Used += L; V.push_back(Cd.second);
			}
			std::sort(V.begin(), V.end());
			std::vector<std::pair<double, double>> M;
			for (const auto& R : V) { if (!M.empty() && R.first <= M.back().second + 4.0) M.back().second = std::max(M.back().second, R.second); else M.push_back(R); }
			return M;
		}

		void PlaceWBeam(Ctx& C, int Ri, const Profile& Pr, bool bLeft, double A, double B)
		{
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			const double Panel = Pr.N("wbeam.panel_m"), Off = std::max(Pr.N("wbeam.offset_m"), ShM(C.In.Roads[static_cast<size_t>(Ri)], Pr, bLeft));   // SP:73 cl.9.7.1 at least 0.75 m; beyond an earthen shoulder
			const int Dir = bLeft ? 1 : -1;                         // panels run so that their -Y faces the road
			double S = bLeft ? A : B;
			const double SEnd = bLeft ? B : A;
			std::vector<Placement> Panels;
			for (int Guard = 0; Guard < 100000; ++Guard)
			{
				Placement P = Beside(C, Ri, S, bLeft, Off, "SM_HTS_Rd_WBeam_L4", Dir);
				// the next post: 4 m (chord) further along the barrier line
				double S2 = S, Px = P.X, Py = P.Y;
				for (double Step = 0.25; ; S2 += Dir * Step)
				{
					if (S2 < 0.0 || S2 > G.Len) { S2 = -1e300; break; }   // the road ends: no room for this panel
					const Placement N = Beside(C, Ri, S2, bLeft, Off, "SM_HTS_Rd_WBeam_L4", Dir);
					if (std::hypot(N.X - Px, N.Y - Py) >= Panel) { Px = N.X; Py = N.Y; break; }
				}
				if (S2 < -1e299) break;
				P.Yaw = RsDeg(std::atan2(Py - P.Y, Px - P.X));
				P.Sx = 1.0;
				Panels.push_back(P); Panels.back().S = S;
				S = S2;
				if ((Dir > 0 && S >= SEnd) || (Dir < 0 && S <= SEnd)) break;   // the run is covered (the last panel may reach past its end)
			}
			if (Panels.empty()) return;
			for (Placement& P : Panels) { const double Sv = P.S; C.Commit(P, "P3", Pr, Ri, Sv, RoadZAt(C, Ri, Sv), true, "P3"); }
			// terminals: the approach end at the first post (runs back, -X), the departure end mirrored at the last post
			Placement E0 = Panels.front(); E0.Mesh = "SM_HTS_Rd_WBeam_End"; E0.Z = NAN;
			C.Commit(E0, "P3", Pr, Ri, E0.S, RoadZAt(C, Ri, E0.S), true, "P3");
			Placement E1 = Panels.back(); E1.Mesh = "SM_HTS_Rd_WBeam_End"; E1.Z = NAN; E1.Sx = -1.0;
			const double Yr = E1.Yaw * RsPi / 180.0; E1.X += Panel * std::cos(Yr); E1.Y += Panel * std::sin(Yr);
			C.Commit(E1, "P3", Pr, Ri, E1.S, RoadZAt(C, Ri, E1.S), true, "P3");
		}

		void PlaceParapets(Ctx& C, const Options& O, int Ri, const Profile& Pr, bool bLeft, const std::vector<std::pair<double, double>>& WRuns)
		{
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			const Road& Rd = C.In.Roads[static_cast<size_t>(Ri)];
			const auto InW = [&](double S) { for (const auto& W : WRuns) if (S >= W.first - 5.0 && S <= W.second + 5.0) return true; return false; };   // +-5 m: the terminals reach 4.3 m beyond the posts
			const std::vector<std::pair<double, double>> Rn = Runs(G.Len, 1.0, 5.0, Pr.N("barrier.min_run_m"), [&](double S) { return !InW(S) && Warrant(C, O, Pr, Ri, S, bLeft); });
			// the blocks: the profile's lengths in plain stone, or (ParapetPaint BW) the white-black painted 3 m block, the only length the kit paints
			if (!O.ParapetPaint.empty() && O.ParapetPaint != "BW") { C.Out.Skips.push_back({ "P2", "unknown parapet paint " + O.ParapetPaint + " (BW or none)", Ri, 0.0 }); return; }
			const std::vector<double> BwBlock{ 3.0 };
			const std::vector<double>& Blocks = O.ParapetPaint == "BW" ? BwBlock : Pr.A("parapet.block_m"); const std::vector<double>& Gap = Pr.A("parapet.gap_m");
			Lcg Rng(O.Seed ^ static_cast<uint32_t>(Rd.Way * 2654435761u) ^ (bLeft ? 0x9e3779b9u : 0x7f4a7c15u) ^ static_cast<uint32_t>((Rd.SeedKey >= 0 ? static_cast<uint32_t>(Rd.SeedKey) : static_cast<uint32_t>(Ri)) * 40503u));   // tile mode: a key every tile computes alike
			for (const auto& [A, B] : Rn)
			{
				double S = A;
				while (true)
				{
					const double L = Blocks[std::min(Blocks.size() - 1, static_cast<size_t>(Rng.Next() * Blocks.size()))];
					if (S + L > B + 1e-9) break;
					const double Sc = S + 0.5 * L;
					char Name[64]; std::snprintf(Name, sizeof(Name), "SM_HTS_Rd_Parapet_L%d%s", static_cast<int>(std::lround(L)), O.ParapetPaint == "BW" ? "_BW" : "");
					// on the inner edge of a bend a straight block's ends would reach into the lane: move it out by the sagitta
					const double K = G.Curv(Sc), Inner = (bLeft ? K : -K);
					double Sag = 0.0;
					if (Inner > 1e-6) { const double Re = std::max(1.0, 1.0 / Inner - G.Lane(Sc, bLeft)); Sag = L * L / (8.0 * Re); }
					Placement P = Beside(C, Ri, Sc, bLeft, ShM(C.In.Roads[static_cast<size_t>(Ri)], Pr, bLeft) + Sag, Name);
					C.Commit(P, "P2", Pr, Ri, Sc, RoadZAt(C, Ri, Sc));
					S += L + Gap[0] + Rng.Next() * (Gap[1] - Gap[0]);
				}
			}
		}
	}

	// ---------------- public ----------------

	double Road::LaneLimit(size_t I, bool bLeft) const
	{
		const Sample& Sm = Smp[std::min(I, Smp.size() - 1)];
		const double M = bLeft ? Sm.Ml : Sm.Mr;
		return (M > 0 && std::isfinite(M)) ? std::min(Sm.Hw, M) : Sm.Hw;
	}

	bool Zone::Inside(double X, double Y) const
	{
		const size_t N = Xy.size() / 2;
		bool bIn = false;
		for (size_t i = 0, j = N - 1; i < N; j = i++)
		{
			const double Xi = Xy[2 * i], Yi = Xy[2 * i + 1], Xj = Xy[2 * j], Yj = Xy[2 * j + 1];
			if ((Yi > Y) != (Yj > Y) && X < (Xj - Xi) * (Y - Yi) / (Yj - Yi) + Xi) bIn = !bIn;
		}
		return bIn;
	}

	std::vector<Curve> Curves(const Road& R, double MaxR, double MinTurnDeg)
	{
		std::vector<Curve> V;
		Geo G; if (!G.Build(R)) return V;
		const double K0 = 1.0 / MaxR;
		double A = -1; int Sg = 0;
		std::vector<std::pair<std::pair<double, double>, int>> Rn;
		for (double S = 0; S <= G.Len + 1e-9; S += 0.5)
		{
			const double K = G.Curv(S);
			const int Sk = std::fabs(K) >= K0 ? (K > 0 ? 1 : -1) : 0;
			if (Sk != Sg) { if (Sg != 0) Rn.push_back({ { A, S - 0.5 }, Sg }); A = S; Sg = Sk; }
		}
		if (Sg != 0) Rn.push_back({ { A, G.Len }, Sg });
		for (const auto& [Ab, Sk] : Rn)
		{
			// the 10 m chord lets the measured curvature ramp up from 5 m before a sharp bend: it crosses the threshold K0 at W (K0 / K - 1/2) from the start: take that back
			double KMax = 0; for (double S = Ab.first; S <= Ab.second + 1e-9; S += 0.5) KMax = std::max(KMax, std::fabs(G.Curv(S)));
			if (KMax <= 0) continue;
			const double Trim = std::max(0.0, CurveWinM * (0.5 - K0 / KMax));
			double S0 = Ab.first, S1 = Ab.second;
			if (S0 > 0) S0 += Trim;
			if (S1 < G.Len) S1 -= Trim;
			if (S1 <= S0) { const double M = 0.5 * (Ab.first + Ab.second); S0 = S1 = M; }
			const double Turn = G.Heading(S1) - G.Heading(S0);
			if (std::fabs(RsDeg(Turn)) < MinTurnDeg) continue;
			V.push_back({ S0, S1, 1.0 / KMax, std::fabs(RsDeg(Turn)), Sk > 0 });
		}
		return V;
	}

	void Barriers(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out) { BarrierPass(In, Opt, RoadIdx, Pr, Out, true, true); }

	void BarrierPass(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out, bool bRails, bool bParapets)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (!Usable(C, RoadIdx) || !Pr.Applies("P1", In.Roads[static_cast<size_t>(RoadIdx)].Highway) || Off(Opt, "P1", Out, RoadIdx)) return;
		const bool bP1 = !Skipped(Pr, "P1", { "barrier.drop_steep_m", "barrier.steep_slope", "barrier.embankment_m", "barrier.probe_m", "barrier.min_run_m" }, Out, RoadIdx);
		if (!bP1) return;
		const bool bP3 = !Off(Opt, "P3", Out, RoadIdx) && !Skipped(Pr, "P3", { "wbeam.curve_r_max", "wbeam.beyond_m", "wbeam.min_run_m", "wbeam.panel_m", "wbeam.offset_m", "wbeam.nh_only" }, Out, RoadIdx);
		const bool bP2 = !Off(Opt, "P2", Out, RoadIdx) && !Skipped(Pr, "P2", { "parapet.block_m", "parapet.gap_m" }, Out, RoadIdx);
		for (int Side = 0; Side < 2; ++Side)
		{
			const bool bLeft = Side == 0;
			std::vector<std::pair<double, double>> W;
			if (bP3) { W = WBeamRuns(C, Opt, RoadIdx, Pr, bLeft); C.Note = AsBuilt(Opt, Pr, "asbuilt.wbeam_share") ? AsBuiltNote : ""; if (bRails) for (const auto& R : W) PlaceWBeam(C, RoadIdx, Pr, bLeft, R.first, R.second); C.Note.clear(); }
			if (bP2 && bParapets) PlaceParapets(C, Opt, RoadIdx, Pr, bLeft, W);
		}
	}

	void Gantries(const Input& In, const Options& Opt, Result& Out)
	{
		if (In.Gantries.empty() || Off(Opt, "G2", Out, -1)) return;
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		const double MaxCamM = 50.0;   // design: a phone's GPS (5-10 m) and a photographer on the verge; farther, the photo shows another road
		for (const GantrySpec& Gs : In.Gantries)
		{
			auto Skip = [&](int Ri, double S, const std::string& Why) { Out.Skips.push_back({ "G2", "gantry " + Gs.Id + ": " + Why, Ri, S }); };
			// where the photographer stood on the way: the nearest point of its roads
			int Ri = -1; double Best = 1e300, Sc = 0;
			for (size_t r = 0; r < In.Roads.size(); ++r)
			{
				const Road& Rd = In.Roads[r];
				if (Rd.Way != Gs.Way || !C.Geos[r].R) continue;
				for (size_t i = 0; i + 1 < Rd.Smp.size(); ++i)
				{
					const Sample& A = Rd.Smp[i]; const Sample& B = Rd.Smp[i + 1];
					const double Dx = B.X - A.X, Dy = B.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
					if (L2 <= 0) continue;
					const double T = std::clamp(((Gs.X - A.X) * Dx + (Gs.Y - A.Y) * Dy) / L2, 0.0, 1.0);
					const double D = std::hypot(Gs.X - (A.X + T * Dx), Gs.Y - (A.Y + T * Dy));
					if (D < Best) { Best = D; Ri = static_cast<int>(r); Sc = A.S + T * (B.S - A.S); }
				}
			}
			if (Ri < 0) { Skip(-1, 0.0, "way " + std::to_string(Gs.Way) + " is not in the graph"); continue; }
			if (Best > MaxCamM) { Skip(Ri, Sc, "the photographer stood " + std::to_string(static_cast<int>(Best)) + " m from way " + std::to_string(Gs.Way)); continue; }
			const Geo& G = C.Geos[static_cast<size_t>(Ri)];
			const Road& Rd = In.Roads[static_cast<size_t>(Ri)];
			const double S = Sc + (Gs.bForward ? Gs.AheadM : -Gs.AheadM);
			if (S < 0.0 || S > G.Len) { Skip(Ri, S, "it would stand beyond the road's end"); continue; }
			double Cx, Cy, Cz; G.Pos(S, Cx, Cy, Cz);
			std::string Cty = In.Country ? In.Country(Cx, Cy) : Opt.DefaultCountry; if (Cty.empty()) Cty = Opt.DefaultCountry;
			auto Pit = In.Profiles.find(Cty);
			if (Pit == In.Profiles.end()) { Skip(Ri, S, "no standards profile for country " + Cty); continue; }
			const Profile& Pr = Pit->second;
			if (Skipped(Pr, "G2", { "gantry.clearance_m", "sign.lateral_m" }, Out, Ri)) continue;
			if (!In.Kit.count(Gs.BoardMesh) || !In.Kit.count(Gs.PostMesh)) { Skip(Ri, S, "no kit piece " + (In.Kit.count(Gs.BoardMesh) ? Gs.PostMesh : Gs.BoardMesh)); continue; }
			const KitPiece& Kb = In.Kit.at(Gs.BoardMesh); const KitPiece& Kp = In.Kit.at(Gs.PostMesh);
			const double Yaw = RsDeg(G.SegHeading(S)) + (Gs.bForward ? 0.0 : 180.0);   // the board's face (-X) looks at the traffic it is read by
			const double Surf = C.SurfaceMax(Ri, S);
			const double BoardZ = Surf + Pr.N("gantry.clearance_m") - Kb.Bbox[4], Top = BoardZ + Kb.Bbox[5];
			// the posts: their road-facing surface sign.lateral_m beyond the shoulder edge on each side (IRC:67-2012 cl.4.2), from the ground to just under the board's top
			std::vector<Placement> Posts; std::string Why; double Lat[2] = { 0, 0 };
			for (int Sd = 0; Sd < 2 && Why.empty(); ++Sd)
			{
				const bool bLeft = Sd == 0;
				Lat[Sd] = G.Lane(S, bLeft) + Rd.Shoulder(bLeft) + Pr.N("sign.lateral_m") + Kp.Bbox[3];
				Placement P; P.Mesh = Gs.PostMesh; P.Rule = "G2"; P.Side = bLeft ? 'L' : 'R'; P.Yaw = Yaw;
				double Z; G.At(S, bLeft ? Lat[Sd] : -Lat[Sd], P.X, P.Y, Z);
				const double Gnd = C.GroundMin(P);
				if (!std::isfinite(Gnd)) { Why = "no ground under a post"; break; }
				P.Z = Gnd;
				P.Sz = (Top - 0.05 - Gnd) / Kp.Bbox[5];   // its cap 5 cm under the board's top: hidden behind the board, as in the photo
				if (!(P.Sz > 0.5 && P.Sz < 2.0)) { char B[128]; std::snprintf(B, sizeof(B), "the ground at a post lies %.1f m under the board's top (the post would be scaled %.2f)", Top - Gnd, P.Sz); Why = B; break; }
				std::string W2; if (!C.Free(P, &W2)) { Why = "a post: " + W2; break; }
				Posts.push_back(P);
			}
			if (!Why.empty()) { Skip(Ri, S, Why + ": no gantry (never a board on one post)"); continue; }
			Placement Bd; Bd.Mesh = Gs.BoardMesh; Bd.Side = 'C'; Bd.Yaw = Yaw; Bd.Z = BoardZ;
			double Zb; G.At(S, 0.5 * (Lat[0] - Lat[1]), Bd.X, Bd.Y, Zb);   // centred between the posts
			C.Note = " | " + Gs.Id + " as photographed: " + Gs.Source;
			for (const Placement& P : Posts) C.Commit(P, "G2", Pr, Ri, S, Surf, false);
			C.Commit(Bd, "G2", Pr, Ri, S, Surf, false);
			C.Note.clear();
		}
	}

	void KmStones(const Input& In, const Options& Opt, const Chain& Ch, const Profile& Pr, Result& Out)
	{
		if (Off(Opt, "K1", Out, -1)) return;
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (Skipped(Pr, "K1", { "km.step_m", "km.fifth", "km.offset_m", "km.shift_max_m" }, Out, -1)) return;
		const bool bK2 = !Skipped(Pr, "K2", { "hm.step_m" }, Out, -1);
		const double Step = Pr.N("km.step_m"), Off = Pr.N("km.offset_m"), ShiftMax = Pr.N("km.shift_max_m");
		const int Fifth = static_cast<int>(Pr.N("km.fifth"));
		// travel distance along the chain -> (leg, s)
		struct LegAt { int RoadI; double S0, S1, D0; };
		std::vector<LegAt> Legs; double D = 0;
		std::vector<std::pair<double, double>> Elsewhere;   // tile mode: legs on roads of other tiles (Road -2) count their length, their stones are those tiles'
		for (const ChainLeg& L : Ch.Legs)
		{
			if (L.Road == -2) { Elsewhere.push_back({ D, D + std::fabs(L.S1 - L.S0) }); D += std::fabs(L.S1 - L.S0); continue; }
			if (L.Road < 0 || static_cast<size_t>(L.Road) >= In.Roads.size() || !C.Geos[static_cast<size_t>(L.Road)].R) { Out.Skips.push_back({ "K1", "chain " + Ch.Ref + ": leg to a missing road", L.Road, 0 }); continue; }
			Legs.push_back({ L.Road, L.S0, L.S1, D }); D += std::fabs(L.S1 - L.S0);
		}
		auto Away = [&](double Dv) { bool bE = false; for (const auto& E : Elsewhere) bE |= Dv >= E.first - 1e-9 && Dv <= E.second + 1e-9; if (!bE) return false; for (const LegAt& L : Legs) if (Dv >= L.D0 - ShiftMax && Dv <= L.D0 + std::fabs(L.S1 - L.S0) + ShiftMax) return false; return true; };
		const double Total = D;
		auto Locate = [&](double Dv, int& Ri, double& S, bool& bFwd) -> bool
		{
			for (const LegAt& L : Legs)
			{
				const double Len = std::fabs(L.S1 - L.S0);
				if (Dv >= L.D0 - 1e-9 && Dv <= L.D0 + Len + 1e-9) { Ri = L.RoadI; bFwd = L.S1 >= L.S0; S = L.S0 + (bFwd ? 1 : -1) * (Dv - L.D0); return true; }
			}
			return false;
		};
		auto Fmt = [](const std::string& Ref) { std::string R = Ref; for (size_t i = 0; i < R.size(); ++i) if (std::isdigit(static_cast<unsigned char>(R[i]))) { if (i > 0 && R[i - 1] != ' ') R.insert(i, " "); break; } return R; };
		auto Put = [&](double Dv, const std::string& Mesh, const std::string& RuleId, const std::string& Text, bool bSquare) -> bool
		{
			for (int k = 0; k <= 2 * static_cast<int>(ShiftMax); ++k)
			{
				const double Dd = Dv + ((k % 2) ? 1 : -1) * ((k + 1) / 2);
				if (Dd < -1e-9 || Dd > Total + 1e-9) continue;
				int Ri; double S; bool bFwd;
				if (!Locate(Dd, Ri, S, bFwd)) continue;
				const bool bLeft = bFwd;   // left of travel
				const Road& Rd = In.Roads[static_cast<size_t>(Ri)];
				bool bWall = false; for (const EdgeRun& E : (bLeft ? Rd.EdgeL : Rd.EdgeR)) if (S >= E.S0 && S <= E.S1 && E.Kind == "wall") bWall = true;
				const double Drain = (bWall && Pr.Has("drain.side_w_m")) ? Pr.N("drain.side_w_m") + 0.2 : 0.0;
				const double Sh = ShM(Rd, Pr, bLeft);
				Placement P = Beside(C, Ri, S, bLeft, Sh > 0.0 ? Sh + std::max(BdM(Rd, Pr), Drain) + Off : Off + Drain, Mesh);
				const double H = RsDeg(C.Geos[static_cast<size_t>(Ri)].SegHeading(S));
				P.Yaw = bSquare ? H + (bFwd ? 0.0 : 180.0) : H + (bLeft ? 90.0 : -90.0);
				P.Sx = 1.0;
				P.Text = Text; P.Estimated = Ch.Estimated;
				std::string Why;
				if (!C.Free(P, &Why)) continue;
				// a spot the ground refuses (a cut face beside it, G3) is tried like a blocked one: the stone steps on along the road
				const size_t Sk = Out.Skips.size();
				if (C.Commit(P, RuleId, Pr, Ri, S, RoadZAt(C, Ri, S), false)) return true;
				Out.Skips.resize(Sk);
			}
			Out.Skips.push_back({ RuleId, "chain " + Ch.Ref + ": no clear spot within " + std::to_string(ShiftMax) + " m at " + std::to_string(Dv) + " m", -1, Dv });
			return false;
		};
		const double Hm = bK2 ? Pr.N("hm.step_m") : 0.0;
		const double First = std::ceil(Ch.StartKm * 1000.0 / (bK2 ? Hm : Step) - 1e-9) * (bK2 ? Hm : Step);
		for (double Chm = First; Chm - Ch.StartKm * 1000.0 <= Total + 1e-9; Chm += (bK2 ? Hm : Step))
		{
			const double Dv = Chm - Ch.StartKm * 1000.0;
			if (Away(Dv)) continue;
			const long long Km = std::llround(std::floor(Chm / Step + 1e-9));
			const double Frac = Chm - Km * Step;
			if (Frac < 1e-6 || Step - Frac < 1e-6)
			{
				const long long K = std::llround(Chm / Step);
				std::string Mesh = "SM_HTS_Rd_KmStone_" + (Ch.Cls.empty() ? std::string("ODR") : Ch.Cls);
				if (Fifth > 0 && K % Fifth == 0 && K > 0 && Ch.Cls == "NH") Mesh = "SM_HTS_Rd_KmStone_NH_5th";
				std::string Next;
				for (const auto& [Name, PlaceKm] : Ch.Places) if (PlaceKm > static_cast<double>(K) + 1e-9) { char Buf[96]; std::snprintf(Buf, sizeof(Buf), "%s %d", Name.c_str(), static_cast<int>(std::lround(PlaceKm - static_cast<double>(K)))); Next = Buf; break; }
				Put(Dv, Mesh, "K1", Fmt(Ch.Ref) + "|" + Next + "|" + std::to_string(K), true);
			}
			else if (bK2)
			{
				const int N = static_cast<int>(std::lround(Frac / Hm)) * 2;
				Put(Dv, "SM_HTS_Rd_HmStone", "K2", std::to_string(N), false);
			}
		}
	}

	namespace
	{
		/** One sign plate on its post at s, on the left of the traffic approaching in the sample order (bFwd) or against it, facing it (IRC:67-2012 cl.4.1).
		 *  The plate edge 0.6 m from the carriageway edge in the shoulder, else beyond the band / the hill drain / the rail (cl.4.2 allows 0.6-3 m); no other plate
		 *  closer than 0.6 V on that side (cl.4.8). Skips are recorded under Rule. */
		bool PutSign(Ctx& C, const Profile& Pr, int RoadIdx, double S, bool bFwd, const std::string& Mesh, const std::string& Rule, Result& Out)
		{
			const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
			if (S < 0 || S > G.Len) { Out.Skips.push_back({ Rule, "the sign would stand beyond the road end", RoadIdx, S }); return false; }
			const double MinGap = Pr.N("sign.min_gap_per_kmh") * Pr.N("sign.speed_kmh");
			const bool bLeft = bFwd;   // left of the approaching traffic
			Placement P = Beside(C, RoadIdx, S, bLeft, 0.0, Mesh);
			const double L = G.Lane(S, bLeft) + NearEdge(C, Pr, RoadIdx, S, bLeft, Pr.N("sign.lateral_m"), 2.0 * Pr.N("sign.plate_half_m")) + Pr.N("sign.plate_half_m");
			double X, Y, Z; G.At(S, bLeft ? L : -L, X, Y, Z);
			P.X = X; P.Y = Y; P.Sx = 1.0; P.Yaw = RsDeg(G.SegHeading(S)) + (bFwd ? 0.0 : 180.0);
			bool bClose = false;
			C.ForNear(P.X, P.Y, MinGap, [&](const Placement& Q) { if (Q.Road == RoadIdx && Q.Side == P.Side && (Q.Mesh.rfind("SM_HTS_Rd_SignW_", 0) == 0 || Q.Mesh.rfind("SM_HTS_Rd_SignM_", 0) == 0) && std::hypot(Q.X - P.X, Q.Y - P.Y) < MinGap) bClose = true; });
			if (bClose) { Out.Skips.push_back({ Rule, "closer than 0.6 V to another sign", RoadIdx, S }); return false; }
			// the plate (0.6 m wide) is checked as well as its post: a post clear of a junction surface can still hold its plate over it (square run, R2)
			{ std::string PlateWhy; if (!C.Free(P, &PlateWhy, Rule)) { Out.Skips.push_back({ Rule, "sign plate: " + PlateWhy, RoadIdx, S }); return false; } }
			Placement Post = P; Post.Mesh = "SM_HTS_Rd_SignPost_H2p6";
			if (!C.Free(Post)) { std::string Why; C.Free(Post, &Why); Out.Skips.push_back({ Rule, "sign post: " + Why, RoadIdx, S }); return false; }
			{
				// the plate shares its post's height: seated first, so a plate reaching into a cut face leaves no lone post behind
				Placement Tp = Post; Tp.Rule = Rule; std::string Why;
				if (C.Seat(Tp, Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S), Why)) { Placement Pl = P; Pl.Z = Tp.Z; Pl.Rule = Rule; const double Into = C.IntoGround(Pl); if (Into > InsideVisM) { char B[128]; std::snprintf(B, sizeof(B), "sign plate: inside the ground (the slope rises %.2f m into it)", Into); Out.Skips.push_back({ Rule, B, RoadIdx, S }); return false; } }
			}
			if (!C.Commit(Post, Rule, Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S))) return false;
			P.Z = Out.P.back().Z; P.ShortM = Out.P.back().ShortM;
			return C.Commit(P, Rule, Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S), false);
		}
	}

	void WarningSigns(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (!Usable(C, RoadIdx) || !Pr.Applies("S1", In.Roads[static_cast<size_t>(RoadIdx)].Highway) || Off(Opt, "S1", Out, RoadIdx)) return;
		const bool bS1 = !Skipped(Pr, "S1", { "sign.ahead_m", "sign.lateral_m", "sign.plate_half_m", "sign.speed_kmh", "sign.min_gap_per_kmh" }, Out, RoadIdx);
		if (!bS1) return;
		const bool bS2 = !Skipped(Pr, "S2", { "curve.r_max", "curve.min_turn_deg" }, Out, RoadIdx);
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		const double Ahead = Pr.N("sign.ahead_m");
		std::vector<Bend> Bs = Bends(C, RoadIdx, bS2 ? Pr.N("curve.r_max") : 1.0, bS2 ? Pr.N("curve.min_turn_deg") : 1e9);
		// as built: hairpins first, then the sharpest curves, until the photo-observed plates per km are used
		const bool bAb = AsBuilt(Opt, Pr, "asbuilt.warn_per_km");
		const int MaxPlates = bAb ? static_cast<int>(std::floor(Pr.N("asbuilt.warn_per_km") * G.Len / 1000.0 + 1e-9)) : 1 << 30;
		if (bAb) { std::stable_sort(Bs.begin(), Bs.end(), [](const Bend& X, const Bend& Y) { if (X.bHairpin != Y.bHairpin) return X.bHairpin; return X.R < Y.R; }); C.Note = AsBuiltNote; }
		int Plates = 0;
		for (const Bend& B : Bs)
		{
			for (int Way = 0; Way < 2; ++Way)
			{
				const bool bFwd = Way == 0;
				if (Plates >= MaxPlates) { Out.Skips.push_back({ B.bHairpin ? "S1" : "S2", "as built: the photo-observed warning signs per km are used up", RoadIdx, B.B0 }); continue; }
				const double S = bFwd ? B.B0 - Ahead : B.B1 + Ahead;
				const bool bTurnLeft = bFwd ? B.bLeft : !B.bLeft;
				const std::string Mesh = std::string("SM_HTS_Rd_SignW_") + (B.bHairpin ? "Hairpin" : "Curve") + (bTurnLeft ? "L" : "R");
				if (PutSign(C, Pr, RoadIdx, S, bFwd, Mesh, B.bHairpin ? "S1" : "S2", Out)) ++Plates;
			}
		}
	}

	void MandatorySigns(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (!Usable(C, RoadIdx)) return;
		const Road& Rd = In.Roads[static_cast<size_t>(RoadIdx)];
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		// M2: OSM maxspeed. Where the limit changes across a junction the limited road gets its plate 25 m from it, facing the traffic entering it (IRC:67-2012 cl.14.9.2: at the
		// beginning and at each intersection with a road not subject to it; cl.14.9.9: 25 m). No tag, no plate: limits are never invented.
		if (Rd.MaxSpeedKmh > 0.0 && Pr.Applies("M2", Rd.Highway) && !Off(Opt, "M2", Out, RoadIdx)
			&& !Skipped(Pr, "M2", { "sign.lateral_m", "sign.plate_half_m", "sign.speed_kmh", "sign.min_gap_per_kmh", "speed.from_junction_m" }, Out, RoadIdx))
		{
			const double V = Rd.MaxSpeedKmh, D = Pr.N("speed.from_junction_m");
			for (const Junction& J : In.Junctions)
			{
				double Sj = -1.0; bool bChange = false;
				for (const auto& [Ri, Sa] : J.Arms) if (Ri == RoadIdx) Sj = Sa;
				if (Sj < 0.0) continue;
				for (const auto& [Ri, Sa] : J.Arms) if (Ri != RoadIdx && Ri >= 0 && Ri < static_cast<int>(In.Roads.size()) && std::fabs(In.Roads[static_cast<size_t>(Ri)].MaxSpeedKmh - V) > 0.5) bChange = true;
				if (!bChange) continue;
				if (std::fabs(V - 5.0 * std::round(V / 5.0)) > 0.01) { char W[128]; std::snprintf(W, sizeof(W), "maxspeed %.1f km/h is not a multiple of 5 (IRC:67-2012 cl.14.9.8)", V); Out.Skips.push_back({ "M2", W, RoadIdx, Sj }); continue; }
				char Mesh[64]; std::snprintf(Mesh, sizeof(Mesh), "SM_HTS_Rd_SignM_Speed%d", static_cast<int>(std::lround(V)));
				if (Sj > 1.0) PutSign(C, Pr, RoadIdx, Sj - D, false, Mesh, "M2", Out);
				if (Sj < G.Len - 1.0) PutSign(C, Pr, RoadIdx, Sj + D, true, Mesh, "M2", Out);
			}
		}
		if (!Pr.Applies("M1", Rd.Highway) || Off(Opt, "M1", Out, RoadIdx)) return;
		if (Skipped(Pr, "M1", { "sign.ahead_m", "sign.lateral_m", "sign.plate_half_m", "sign.speed_kmh", "sign.min_gap_per_kmh", "curve.r_max", "curve.min_turn_deg" }, Out, RoadIdx)) return;
		// M1: on each approach of a sharp curve the horn sign and, at the start of the length, overtaking prohibited (SP:48-2023 cl.10.9.3 e; the horn at hairpins cl.10.9.6),
		// 0.6 V either side of the warning sign: the horn between it and the curve, the no-overtaking sign before it
		const double Ahead = Pr.N("sign.ahead_m"), Gap = Pr.N("sign.min_gap_per_kmh") * Pr.N("sign.speed_kmh");
		std::vector<Bend> Bs = Bends(C, RoadIdx, Pr.N("curve.r_max"), Pr.N("curve.min_turn_deg"));
		const bool bAb = AsBuilt(Opt, Pr, "asbuilt.mandatory_hairpins_only") && Pr.N("asbuilt.mandatory_hairpins_only") > 0.5;
		if (bAb) { Bs.erase(std::remove_if(Bs.begin(), Bs.end(), [](const Bend& B) { return !B.bHairpin; }), Bs.end()); C.Note = AsBuiltNote; }
		for (const Bend& B : Bs)
			for (int Way = 0; Way < 2; ++Way)
			{
				const bool bFwd = Way == 0;
				const double Horn = std::max(0.0, Ahead - Gap), NoOver = Ahead + Gap;
				PutSign(C, Pr, RoadIdx, bFwd ? B.B0 - Horn : B.B1 + Horn, bFwd, "SM_HTS_Rd_SignM_Horn", "M1", Out);
				PutSign(C, Pr, RoadIdx, bFwd ? B.B0 - NoOver : B.B1 + NoOver, bFwd, "SM_HTS_Rd_SignM_NoOvertake", "M1", Out);
			}
		C.Note.clear();
	}

	void BusStops(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		const Road& Rd = In.Roads[static_cast<size_t>(RoadIdx)];
		if (!Usable(C, RoadIdx) || In.Pois.empty() || !Pr.Applies("B1", Rd.Highway) || Off(Opt, "B1", Out, RoadIdx)) return;
		if (Skipped(Pr, "B1", { "bus.stop_reach_m", "bus.village_reach_m", "bus.village_gap_m" }, Out, RoadIdx)) return;
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		// the road's box grown by the larger reach: a point outside it cannot belong to this road (the square holds ~37,000 OSM points and 641 roads)
		double Bx0 = 1e300, By0 = 1e300, Bx1 = -1e300, By1 = -1e300;
		for (const Sample& Sm : Rd.Smp) { Bx0 = std::min(Bx0, Sm.X); By0 = std::min(By0, Sm.Y); Bx1 = std::max(Bx1, Sm.X); By1 = std::max(By1, Sm.Y); }
		const double Reach = std::max(Pr.N("bus.stop_reach_m"), Pr.N("bus.village_reach_m"));
		auto InBox = [&](const Poi& P) { return P.X >= Bx0 - Reach && P.X <= Bx1 + Reach && P.Y >= By0 - Reach && P.Y <= By1 + Reach; };
		// a shelter beyond the shoulder and the band (and the hill drain), on the stop's side first, a few metres along if the spot is taken; one skip line per stop
		auto Put = [&](double S0, bool bLeft0) -> bool
		{
			const size_t Sk = Out.Skips.size();
			for (int Side = 0; Side < 2; ++Side)
				for (double Ds : { 0.0, 6.0, -6.0, 12.0, -12.0 })
				{
					const bool bLeft = Side == 0 ? bLeft0 : !bLeft0;
					const double S = S0 + Ds;
					if (S < 0.0 || S > G.Len) continue;
					const double Off = ShM(Rd, Pr, bLeft) + std::max(BdM(Rd, Pr), DrainBeside(C, Pr, RoadIdx, S, bLeft));
					if (C.Commit(Beside(C, RoadIdx, S, bLeft, Off, "SM_HTS_Rd_BusShelter"), "B1", Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S)))
					{
						Out.Skips.erase(Out.Skips.begin() + static_cast<std::ptrdiff_t>(Sk), Out.Skips.end());
						return true;
					}
				}
			if (Out.Skips.size() > Sk + 1) Out.Skips.erase(Out.Skips.begin() + static_cast<std::ptrdiff_t>(Sk), Out.Skips.end() - 1);
			return false;
		};
		// the OSM bus stops whose nearest road this is
		for (const Poi& P : In.Pois)
		{
			if (P.Kind != "bus_stop" || !InBox(P)) continue;
			int Ri; double S, Lat;
			if (!C.NearestRoad(P.X, P.Y, Pr.N("bus.stop_reach_m"), Ri, S, Lat) || Ri != RoadIdx) continue;
			Put(S, Lat >= 0.0);
		}
		// as built: a shelter for each village or hamlet near this road with no OSM stop within the gap (photo-estimated: about one per village)
		if (!AsBuilt(Opt, Pr, "asbuilt.bus_village_shelters") || Pr.N("asbuilt.bus_village_shelters") < 0.5) return;
		C.Note = AsBuiltNote;
		const double Gap = Pr.N("bus.village_gap_m");
		for (const Poi& P : In.Pois)
		{
			if ((P.Kind != "village" && P.Kind != "hamlet") || !InBox(P)) continue;
			int Ri; double S, Lat;
			if (!C.NearestRoad(P.X, P.Y, Pr.N("bus.village_reach_m"), Ri, S, Lat) || Ri != RoadIdx) continue;
			double X, Y, Z; G.At(S, 0.0, X, Y, Z);
			bool bServed = false;
			for (const Poi& Q : In.Pois) if (Q.Kind == "bus_stop" && std::hypot(Q.X - X, Q.Y - Y) < Gap) bServed = true;
			C.ForNear(X, Y, Gap, [&](const Placement& Q) { if (Q.Rule == "B1" && std::hypot(Q.X - X, Q.Y - Y) < Gap) bServed = true; });
			if (bServed) continue;
			Put(S, Lat >= 0.0);
		}
		C.Note.clear();
	}

	void Shrines(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		const Road& Rd = In.Roads[static_cast<size_t>(RoadIdx)];
		if (!Usable(C, RoadIdx) || !Pr.Applies("R1", Rd.Highway) || Off(Opt, "R1", Out, RoadIdx)) return;
		// no code asks for roadside shrines: only the as-built density places them, at the photo-observed rate
		if (!AsBuilt(Opt, Pr, "asbuilt.shrines_per_10km")) return;
		if (Skipped(Pr, "R1", { "shrine.min_gap_m", "curve.r_max", "curve.min_turn_deg" }, Out, RoadIdx)) return;
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		const int N = static_cast<int>(std::floor(Pr.N("asbuilt.shrines_per_10km") * G.Len / 10000.0 + 1e-9));
		if (N <= 0) return;
		std::vector<Bend> Bs = Bends(C, RoadIdx, Pr.N("curve.r_max"), Pr.N("curve.min_turn_deg"));
		std::stable_sort(Bs.begin(), Bs.end(), [](const Bend& X, const Bend& Y) { if (X.bHairpin != Y.bHairpin) return X.bHairpin; return X.R < Y.R; });   // hairpins, then the sharpest
		C.Note = AsBuiltNote;
		std::vector<double> Done;
		for (const Bend& B : Bs)
		{
			if (static_cast<int>(Done.size()) >= N) break;
			const double Sa = 0.5 * (B.B0 + B.B1);
			bool bClose = false; for (double D : Done) bClose |= std::fabs(D - Sa) < Pr.N("shrine.min_gap_m");
			if (bClose) continue;
			const size_t Sk = Out.Skips.size();
			const char* Mesh = Done.size() % 2 ? "SM_HTS_Rd_Shrine_Stone" : "SM_HTS_Rd_Shrine_Small";
			for (int Side = 0; Side < 2; ++Side)
			{
				const bool bLeft = Side == 0 ? B.bLeft : !B.bLeft;   // the inside of the bend first
				const double Off = ShM(Rd, Pr, bLeft) + std::max(BdM(Rd, Pr), DrainBeside(C, Pr, RoadIdx, Sa, bLeft));
				if (!C.Commit(Beside(C, RoadIdx, Sa, bLeft, Off, Mesh), "R1", Pr, RoadIdx, Sa, RoadZAt(C, RoadIdx, Sa))) continue;
				const double Sf = Sa + (bLeft ? 1.2 : -1.2);   // the flag pole beside it, downstream of the shrine's +X
				C.Commit(Beside(C, RoadIdx, Sf, bLeft, Off, "SM_HTS_Rd_Shrine_Flag"), "R1", Pr, RoadIdx, Sf, RoadZAt(C, RoadIdx, Sf));
				Done.push_back(Sa);
				break;
			}
			if (!Done.empty() && Done.back() == Sa) Out.Skips.erase(Out.Skips.begin() + static_cast<std::ptrdiff_t>(Sk), Out.Skips.end());
		}
		C.Note.clear();
	}

	void Humps(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		const Road& Rd = In.Roads[static_cast<size_t>(RoadIdx)];
		if (!Usable(C, RoadIdx) || !Pr.Applies("H1", Rd.Highway) || Off(Opt, "H1", Out, RoadIdx)) return;
		if (Skipped(Pr, "H1", { "hump.from_junction_m" }, Out, RoadIdx)) return;
		auto Major = Pr.Classes.find("hump.major");
		if (Major == Pr.Classes.end()) { Out.Skips.push_back({ "H1", "the profile names no major classes (applies_to hump.major)", RoadIdx, 0 }); return; }
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		const KitPiece* K = In.Kit.count("SM_HTS_Rd_Hump_C3p0") ? &In.Kit.at("SM_HTS_Rd_Hump_C3p0") : nullptr;
		if (!K) { Out.Skips.push_back({ "H1", "no kit piece SM_HTS_Rd_Hump_C3p0", RoadIdx, 0 }); return; }
		// IRC:99-2018 cl.4.4.1: on the village road where it meets an NH / SH, the 20 km/h hump of Table 3.1 (30 km/h or below at the junction)
		for (const Junction& J : In.Junctions)
		{
			double Sj = -1.0; bool bMajor = false;
			for (const auto& [Ri, Sa] : J.Arms) if (Ri == RoadIdx) Sj = Sa;
			if (Sj < 0.0 || (Sj > 1.0 && Sj < G.Len - 1.0)) continue;   // only where the village road ends at the junction
			for (const auto& [Ri, Sa] : J.Arms)
			{
				if (Ri == RoadIdx || Ri < 0 || Ri >= static_cast<int>(In.Roads.size())) continue;
				for (const std::string& Cl : Major->second) if (In.Roads[static_cast<size_t>(Ri)].Highway.rfind(Cl, 0) == 0) bMajor = true;
			}
			if (!bMajor) continue;
			const bool bFromStart = Sj <= 1.0;
			bool bDone = false;
			for (double D = Pr.N("hump.from_junction_m"); D <= Pr.N("hump.from_junction_m") + 15.0 + 1e-9 && !bDone; D += 2.0)   // stepped out beyond a junction surface
			{
				const double S = bFromStart ? D : G.Len - D;
				if (S < 0.0 || S > G.Len) break;
				Placement P; P.Mesh = "SM_HTS_Rd_Hump_C3p0"; P.Side = 'C';
				double Z; G.At(S, 0.0, P.X, P.Y, Z);
				P.Yaw = RsDeg(G.SegHeading(S));
				P.Sy = (G.Lane(S, true) + G.Lane(S, false)) / (K->Bbox[3] - K->Bbox[2]);   // across the whole carriageway
				P.Z = C.SurfaceZ(RoadIdx, S);
				double Px[5], Py[5]; Corners(RectOf(P, *K), Px, Py);
				std::string Why; bool bZone = false;
				for (int k = 0; k < 5; ++k) bZone |= C.Forbidden(Px[k], Py[k], &Why, true);
				if (bZone) continue;
				bDone = C.Commit(P, "H1", Pr, RoadIdx, S, P.Z, false);
			}
			if (!bDone) Out.Skips.push_back({ "H1", "no spot clear of the junction surface within 30 m", RoadIdx, Sj });
		}
	}

	void PowerLines(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		const Road& Rd = In.Roads[static_cast<size_t>(RoadIdx)];
		if (!Usable(C, RoadIdx) || In.Pois.empty() || !Pr.Applies("E1", Rd.Highway) || Off(Opt, "E1", Out, RoadIdx)) return;
		// no code asks for a distribution line: the as-built density draws the photo pattern
		if (!AsBuilt(Opt, Pr, "asbuilt.lt_line_reach_m")) return;
		if (Skipped(Pr, "E1", { "power.span_m" }, Out, RoadIdx)) return;
		const KitPiece* Kp = In.Kit.count("SM_HTS_Rd_Pole_PSC8_LT") ? &In.Kit.at("SM_HTS_Rd_Pole_PSC8_LT") : nullptr;
		const KitPiece* Kw = In.Kit.count("SM_HTS_Rd_Wire_LT_Span40") ? &In.Kit.at("SM_HTS_Rd_Wire_LT_Span40") : nullptr;
		if (!Kp || !Kw) { Out.Skips.push_back({ "E1", "no kit pole or wire", RoadIdx, 0 }); return; }
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		const double Reach = Pr.N("asbuilt.lt_line_reach_m"), Span = Pr.N("power.span_m"), WireLen = Kw->Bbox[1] - Kw->Bbox[0];
		// the settlements that can reach this road
		double Bx0 = 1e300, By0 = 1e300, Bx1 = -1e300, By1 = -1e300;
		for (const Sample& Sm : Rd.Smp) { Bx0 = std::min(Bx0, Sm.X); By0 = std::min(By0, Sm.Y); Bx1 = std::max(Bx1, Sm.X); By1 = std::max(By1, Sm.Y); }
		std::vector<const Poi*> Near;
		for (const Poi& P : In.Pois)
			if (P.Kind != "bus_stop" && P.Kind != "worship" && P.X >= Bx0 - Reach && P.X <= Bx1 + Reach && P.Y >= By0 - Reach && P.Y <= By1 + Reach) Near.push_back(&P);
		if (Near.empty()) return;
		// the hill side carries the line (the side with more cut wall), the left without one
		double WallL = 0, WallR = 0;
		for (const EdgeRun& E : Rd.EdgeL) if (E.Kind == "wall") WallL += E.S1 - E.S0;
		for (const EdgeRun& E : Rd.EdgeR) if (E.Kind == "wall") WallR += E.S1 - E.S0;
		const bool bLeft = WallR <= WallL;
		const double Sh = ShM(Rd, Pr, bLeft);
		C.Note = AsBuiltNote;
		auto Settled = [&](double S) { double X, Y, Z; G.At(S, 0.0, X, Y, Z); for (const Poi* P : Near) if (std::hypot(P->X - X, P->Y - Y) < Reach) return true; return false; };
		for (const auto& [A, Bend_] : Runs(G.Len, 5.0, Span, Span, Settled))
		{
			const Placement* Prev = nullptr; size_t PrevIdx = 0;
			for (double S0 = A; S0 <= Bend_ + 1e-6; S0 += Span)
			{
				// at the outer edge of the shoulder (as the delineators), a few metres along when the spot is taken
				bool bOk = false;
				for (double Ds : { 0.0, 3.0, -3.0, 6.0, -6.0 })
				{
					const double S = S0 + Ds;
					if (S < 0.0 || S > G.Len) continue;
					const double Off = Sh > 0.0 ? std::max(0.05, Sh - (Kp->Bbox[3] - Kp->Bbox[2]) - 0.05) : 0.3 + DrainBeside(C, Pr, RoadIdx, S, bLeft);
					if (C.Commit(Beside(C, RoadIdx, S, bLeft, Off, "SM_HTS_Rd_Pole_PSC8_LT"), "E1", Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S), true, Sh > 0.0 ? "W2" : "")) { bOk = true; break; }   // it may touch the drain's lip
				}
				if (!bOk) { Prev = nullptr; continue; }   // the line breaks here
				const size_t Idx = Out.P.size() - 1;
				if (Prev)
				{
					// the wire of this span: from the last pole to this one, the kit's 40 m span stretched to the slant length and pitched to the height difference
					const Placement& P0 = Out.P[PrevIdx]; const Placement& P1 = Out.P[Idx];
					const double Dx = P1.X - P0.X, Dy = P1.Y - P0.Y, Dh = std::hypot(Dx, Dy), Dz = P1.Z - P0.Z;
					if (Dh > 1.0 && Dh < 1.6 * Span)
					{
						Placement W; W.Mesh = "SM_HTS_Rd_Wire_LT_Span40"; W.Side = P0.Side;
						W.X = P0.X; W.Y = P0.Y; W.Z = P0.Z; W.Yaw = RsDeg(std::atan2(Dy, Dx)); W.Pitch = RsDeg(std::atan2(Dz, Dh)); W.Sx = std::hypot(Dh, Dz) / WireLen;
						C.Commit(W, "E1", Pr, RoadIdx, 0.5 * (P0.S + P1.S), W.Z, false);
					}
				}
				Prev = &Out.P[Idx]; PrevIdx = Idx;
			}
		}
		C.Note.clear();
	}

	void Chevrons(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (!Usable(C, RoadIdx) || !Pr.Applies("C1", In.Roads[static_cast<size_t>(RoadIdx)].Highway) || Off(Opt, "C1", Out, RoadIdx)) return;
		if (Skipped(Pr, "C1", { "chevron.spacing_by_r", "chevron.before_by_r", "chevron.offset_m", "chevron.double_turn_deg", "curve.r_max", "curve.min_turn_deg" }, Out, RoadIdx)) return;
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		std::vector<Bend> Bs = Bends(C, RoadIdx, Pr.N("curve.r_max"), Pr.N("curve.min_turn_deg"));
		// as built: hairpins always, and the sharpest share of the other curves; at most N per curve and direction
		const bool bAb = AsBuilt(Opt, Pr, "asbuilt.chevron_curve_share");
		int MaxEach = 1 << 30;
		if (bAb)
		{
			C.Note = AsBuiltNote;
			std::vector<Bend> Hp, Cv;
			for (const Bend& B : Bs) (B.bHairpin ? Hp : Cv).push_back(B);
			std::stable_sort(Cv.begin(), Cv.end(), [](const Bend& X, const Bend& Y) { return X.R < Y.R; });
			Cv.resize(std::min(Cv.size(), static_cast<size_t>(std::ceil(Pr.N("asbuilt.chevron_curve_share") * static_cast<double>(Cv.size()) - 1e-9))));
			Bs = Hp; Bs.insert(Bs.end(), Cv.begin(), Cv.end());
			if (Pr.Has("asbuilt.chevron_max_each")) MaxEach = static_cast<int>(Pr.N("asbuilt.chevron_max_each"));
		}
		for (const Bend& B : Bs)
		{
			const double Sp = Interp(Pr.A("chevron.spacing_by_r"), B.R), Before = Interp(Pr.A("chevron.before_by_r"), B.R);
			const bool bOuterLeft = !B.bLeft;
			// SP:48-2023 cl.10.9.3 g: triple chevron boards at hairpins, double where the deflection is over 90 deg, single otherwise
			const int Kind = B.bHairpin ? 3 : (B.Turn > Pr.N("chevron.double_turn_deg") ? 2 : 1);
			for (int Way = 0; Way < 2; ++Way)
			{
				const bool bFwd = Way == 0;
				// each direction has its own set, the two sets interleaved on the curve (back to back would share a post)
				std::vector<double> Ss;
				Ss.push_back(bFwd ? B.B0 - Before : B.B1 + Before);
				const double Start = B.B0 + (bFwd ? 0.0 : 0.5 * Sp);
				std::vector<double> On;
				for (double S = Start; S <= B.B1 + 1e-6; S += Sp) On.push_back(S);
				// at most MaxEach in the set (the lead one included): the middle of the curve keeps its chevrons
				while (static_cast<int>(On.size()) + 1 > MaxEach && On.size() > 1) { if (On.size() % 2) On.erase(On.begin()); else On.pop_back(); }
				Ss.insert(Ss.end(), On.begin(), On.end());
				const bool bArrowLeft = bFwd ? B.bLeft : !B.bLeft;
				for (double S : Ss)
				{
					if (S < 0 || S > G.Len) continue;
					// a wide board with no room (the ground falls away, a piece in the way) steps down to the narrower one: the spot keeps a chevron
					const size_t Sk = Out.Skips.size();
					bool bPlaced = false;
					for (int Kd = Kind; Kd >= 1 && !bPlaced; --Kd)
					{
						const std::string Mesh = std::string("SM_HTS_Rd_Chevron") + (Kd > 1 ? std::to_string(Kd) : std::string()) + (bArrowLeft ? "" : "_R");
						if (!In.Kit.count(Mesh)) continue;
						Placement P = Beside(C, RoadIdx, S, bOuterLeft, 0.0, Mesh);
						const KitPiece& K = In.Kit.at(Mesh);
						const double W = K.Bbox[3] - K.Bbox[2];
						double X, Y, Z; const double L = G.Lane(S, bOuterLeft) + NearEdge(C, Pr, RoadIdx, S, bOuterLeft, Pr.N("chevron.offset_m"), W) + 0.5 * W;
						G.At(S, bOuterLeft ? L : -L, X, Y, Z);
						P.X = X; P.Y = Y; P.Sx = 1.0; P.Yaw = RsDeg(G.SegHeading(S)) + (bFwd ? 0.0 : 180.0);
						bPlaced = C.Commit(P, "C1", Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S));
					}
					// the skip list keeps one line per spot: none when a board stood, else the last (narrowest) refusal
					if (bPlaced) Out.Skips.erase(Out.Skips.begin() + static_cast<std::ptrdiff_t>(Sk), Out.Skips.end());
					else if (Out.Skips.size() > Sk + 1) Out.Skips.erase(Out.Skips.begin() + static_cast<std::ptrdiff_t>(Sk), Out.Skips.end() - 1);
				}
			}
		}
	}

	void Delineators(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (!Usable(C, RoadIdx) || !Pr.Applies("D1", In.Roads[static_cast<size_t>(RoadIdx)].Highway) || Off(Opt, "D1", Out, RoadIdx)) return;
		if (Skipped(Pr, "D1", { "delineator.spacing_by_r", "delineator.r_max", "delineator.approach", "delineator.approach_max_m", "delineator.straight_m", "delineator.offset_m", "delineator.min_turn_deg" }, Out, RoadIdx)) return;
		const bool bWarrant = Pr.Rule("P1", { "barrier.drop_steep_m", "barrier.steep_slope", "barrier.embankment_m", "barrier.probe_m" });
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		auto Post = [&](double S, bool bLeft)
		{
			if (S < 0 || S > G.Len) return;
			// the hill side rises here: the cut face is its own delineation (producer 1 Nov: "on the right side makes no sense where the mountain already is")
			if (Rises(C, Opt, Pr, RoadIdx, S, bLeft)) { Out.Skips.push_back({ "D1", "the edge rises (the hill side): delineators mark the valley side, IRC:79-2019 cl.3.7 (ii) e", RoadIdx, S }); return; }
			// a parapet block on this edge within reach: the post goes on top of it (IRC:79 cl.3.6 / 3.8)
			const Placement* Best = nullptr; double BestD = 1e300;
			bool bRail = false;
			const double Sh = ShM(In.Roads[static_cast<size_t>(RoadIdx)], Pr, bLeft);
			double Qx, Qy, Qz; const double Ql = G.Lane(S, bLeft) + Sh + 0.5; G.At(S, bLeft ? Ql : -Ql, Qx, Qy, Qz);
			C.ForNear(Qx, Qy, 10.0, [&](const Placement& Q)
			{
				if (Q.Road != RoadIdx || Q.Side != (bLeft ? 'L' : 'R')) return;
				if (Q.Rule == "P3" && std::fabs(Q.S - S) < 4.5) bRail = true;
				if (Q.Rule != "P2") return;
				const double D = std::fabs(Q.S - S);
				if (D < BestD) { BestD = D; Best = &Q; }
			});
			if (bRail) return;   // the rail carries its own reflective sheeting (cl.3.6)
			if (Best && BestD <= 4.0)
			{
				const KitPiece& K = In.Kit.at(Best->Mesh);
				const double Half = 0.5 * (K.Bbox[1] - K.Bbox[0]) - 0.1;
				const double Along = std::clamp((S - Best->S) * (bLeft ? 1.0 : -1.0), -Half, Half);
				const double Yr = Best->Yaw * RsPi / 180.0;
				Placement P; P.Mesh = "SM_HTS_Rd_Delineator_Parapet"; P.Side = Best->Side; P.Yaw = Best->Yaw;
				P.X = Best->X + Along * std::cos(Yr); P.Y = Best->Y + Along * std::sin(Yr); P.Z = Best->Z + K.Bbox[5] + Along * std::tan(Best->Pitch * RsPi / 180.0); P.Pitch = Best->Pitch;
				C.Commit(P, "D1", Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S), true, "P2");
				return;
			}
			// the outer edge of the usable shoulder (cl.3.8): the post's back 0.05 m inside it; without a shoulder offset_m beyond the lane (beyond the hill drain)
			const KitPiece* Kd = In.Kit.count("SM_HTS_Rd_Delineator_Conc") ? &In.Kit.at("SM_HTS_Rd_Delineator_Conc") : nullptr;
			const double Kw = Kd ? Kd->Bbox[3] - Kd->Bbox[2] : 0.15;
			const double Od = Sh > 0.0 ? std::max(0.05, Sh - Kw - 0.05) : Pr.N("delineator.offset_m") + DrainBeside(C, Pr, RoadIdx, S, bLeft);
			C.Commit(Beside(C, RoadIdx, S, bLeft, Od, "SM_HTS_Rd_Delineator_Conc"), "D1", Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S), true, Sh > 0.0 ? "W2" : "");   // it may touch the drain's lip
		};
		// a curve's posts go on its outer edge; where that edge is the rising hill side and the inner edge falls away (a bend into a re-entrant), on the valley edge (cl.3.7 (ii) e)
		auto CurvePost = [&](double S, bool bOuterLeft) { Post(S, bWarrant && Rises(C, Opt, Pr, RoadIdx, S, bOuterLeft) && Warrant(C, Opt, Pr, RoadIdx, S, !bOuterLeft) ? !bOuterLeft : bOuterLeft); };
		std::vector<std::pair<double, double>> CurveSpans;
		for (const Curve& Cv : Curves(In.Roads[static_cast<size_t>(RoadIdx)], Pr.N("delineator.r_max"), Pr.N("delineator.min_turn_deg")))
		{
			const double Sp = Interp(Pr.A("delineator.spacing_by_r"), Cv.MinR);
			const bool bOuterLeft = !Cv.bLeftTurn;
			for (double S = Cv.S0; S <= Cv.S1 + 1e-6; S += Sp) CurvePost(S, bOuterLeft);
			double Far = 0;
			for (double F : Pr.A("delineator.approach")) { const double A = std::min(F * Sp, Pr.N("delineator.approach_max_m")); Far = std::max(Far, A); CurvePost(Cv.S0 - A, bOuterLeft); CurvePost(Cv.S1 + A, bOuterLeft); }
			CurveSpans.push_back({ Cv.S0 - Far - 1.0, Cv.S1 + Far + 1.0 });
		}
		if (!bWarrant) return;
		// straights: the valley side of a hill road (cl.3.7), every 50-70 m, the posts in pairs, one on each side (cl.3.10); as built the valley edge only (photo-estimated)
		const double Step = Pr.N("delineator.straight_m");
		const bool bOneSide = AsBuilt(Opt, Pr, "asbuilt.delineator_one_side") && Pr.N("asbuilt.delineator_one_side") > 0.5;
		for (int Side = 0; Side < 2; ++Side)
		{
			const bool bLeft = Side == 0;
			for (const auto& [A, B] : Runs(G.Len, 1.0, 5.0, 1.0, [&](double S) { for (const auto& Sp : CurveSpans) if (S >= Sp.first && S <= Sp.second) return false; return Warrant(C, Opt, Pr, RoadIdx, S, bLeft); }))
				for (double S = A + 0.5 * std::fmod(B - A, Step); S <= B + 1e-6; S += Step)
				{
					Post(S, bLeft);
					if (!bOneSide && !Warrant(C, Opt, Pr, RoadIdx, S, !bLeft)) Post(S, !bLeft);   // the partner; a warranted far side places its own posts
				}
		}
	}

	void Drainage(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out)
	{
		std::unique_ptr<Ctx> CtxHold; Ctx& C = CtxOf(In, Out, CtxHold);
		if (!Usable(C, RoadIdx)) return;
		const Geo& G = C.Geos[static_cast<size_t>(RoadIdx)];
		const Road& Rd = In.Roads[static_cast<size_t>(RoadIdx)];
		std::vector<double> Cross;
		if (!Skipped(Pr, "W1", { "drain.cross_step_m", "drain.before_hairpin_m", "drain.snap_m", "ohm.within_m" }, Out, RoadIdx) && Pr.Applies("W1", Rd.Highway))
		{
			const std::vector<double>& St = Pr.A("drain.cross_step_m");
			// as built: the photo-observed cross-drains per km (the hairpin drains of IRC:52 stay); the code: SP:48's 8-10 per km
			const bool bAb = AsBuilt(Opt, Pr, "asbuilt.culverts_per_km");
			if (bAb) C.Note = AsBuiltNote;
			const double Step = bAb ? 1000.0 / Pr.N("asbuilt.culverts_per_km") : 0.5 * (St.front() + St.back()), Snap = Pr.N("drain.snap_m");
			const auto Zs = [&](double S) { return RoadZAt(C, RoadIdx, S); };
			std::vector<double> Fixed;
			for (const Bend& B : Bends(C, RoadIdx, 1.0, 1e9)) if (B.bHairpin && B.B0 - Pr.N("drain.before_hairpin_m") >= 0) Fixed.push_back(B.B0 - Pr.N("drain.before_hairpin_m"));
			for (double S = Step; S < G.Len; S += Step)
			{
				// water collects in a sag: move to the nearest local low point of the road within the snap distance; on a steady grade stay at the spacing
				double Best = S;
				for (double D = 0.0; D <= Snap; D += 1.0)
				{
					bool bFound = false;
					for (double Sg : { S - D, S + D })
						if (Sg >= 1.0 && Sg <= G.Len - 1.0 && Zs(Sg) < Zs(Sg - 1.0) && Zs(Sg) <= Zs(Sg + 1.0)) { Best = Sg; bFound = true; break; }
					if (bFound) break;
				}
				bool bNear = false; for (double F : Fixed) if (std::fabs(F - Best) < (bAb ? 0.5 * Step : Snap)) bNear = true;
				for (double F : Cross) if (std::fabs(F - Best) < Snap) bNear = true;
				if (!bNear) Cross.push_back(Best);
			}
			for (double F : Fixed) Cross.push_back(F);
			std::sort(Cross.begin(), Cross.end());
			for (double S : Cross)
			{
				// valley side: where the ground beyond the verge is lower
				double Xl, Yl, Xr, Yr2, Z;
				G.At(S, G.Lane(S, true) + Opt.VergeM + 3.0, Xl, Yl, Z); G.At(S, -(G.Lane(S, false) + Opt.VergeM + 3.0), Xr, Yr2, Z);
				const double Gl = In.Ground ? In.Ground(Xl, Yl) : NAN, Gr = In.Ground ? In.Ground(Xr, Yr2) : NAN;
				if (!std::isfinite(Gl) || !std::isfinite(Gr)) { Out.Skips.push_back({ "W1", "no ground", RoadIdx, S }); continue; }
				const bool bValleyLeft = Gl < Gr;
				const double Rz = RoadZAt(C, RoadIdx, S);
				const double ShH = ShM(Rd, Pr, !bValleyLeft), ShV = ShM(Rd, Pr, bValleyLeft);
				// behind a W-beam the headwall (with its own parapet) stands behind the rail, and the rail carries the reflective sheeting instead of hazard markers (IRC:79 cl.3.6);
				// else at the formation edge beyond the shoulder, its parapet in line with the valley parapets (in the band)
				const double Rail = RailBeside(C, Pr, RoadIdx, S, bValleyLeft);
				Placement Hw = Beside(C, RoadIdx, S, bValleyLeft, Rail > 0 ? Rail : ShV, "SM_HTS_Rd_Culvert_Head_D1200");
				const KitPiece& K = In.Kit.at(Hw.Mesh);
				// the piece's road level is its parapet foot (0.6 m under its top): that is its code height; on a falling slope it goes down to its footing (or out, when deeper than the formation allows)
				// the headwall first: a refused headwall leaves no catch pit behind (an inlet with no outlet)
				if (!C.Commit(Hw, "W1", Pr, RoadIdx, S, Rz - (K.Bbox[5] - 0.6))) continue;
				Placement Pit = Beside(C, RoadIdx, S, !bValleyLeft, ShH, "SM_HTS_Rd_CatchPit");
				if (!C.Commit(Pit, "W1", Pr, RoadIdx, S, Rz)) continue;
				// object hazard markers before the headwall for both directions (it stands within 3 m of the edge)
				if (Rail > 0) continue;
				const double Half = 0.5 * (K.Bbox[1] - K.Bbox[0]) + 0.6;
				for (int Way = 0; Way < 2; ++Way)
				{
					const bool bFwd = Way == 0;
					const double So = S + (bFwd ? -Half : Half);
					const bool bTrafficLeft = bFwd == bValleyLeft;   // the marker stands on the traffic's left
					Placement M = Beside(C, RoadIdx, So, bValleyLeft, ShV > 0.0 ? std::max(0.05, ShV - 0.35) : 0.05, bTrafficLeft ? "SM_HTS_Rd_HazardMarker_L" : "SM_HTS_Rd_HazardMarker_R");
					M.Yaw = RsDeg(G.SegHeading(So)) + (bFwd ? 0.0 : 180.0); M.Sx = 1.0;
					C.Commit(M, "W1", Pr, RoadIdx, So, RoadZAt(C, RoadIdx, So));
				}
			}
		}
		C.Note.clear();   // the hill drain follows the code (no photo rate thins it)
		if (!Pr.Applies("W2", Rd.Highway) || Skipped(Pr, "W2", { "drain.side_w_m", "drain.panel_m" }, Out, RoadIdx)) return;
		const double Panel = Pr.N("drain.panel_m");
		for (int Side = 0; Side < 2; ++Side)
		{
			const bool bLeft = Side == 0;
			for (const EdgeRun& E : bLeft ? Rd.EdgeL : Rd.EdgeR)
			{
				if (E.Kind != "wall") continue;
				for (double S = std::max(0.0, E.S0); S + Panel <= std::min(E.S1, G.Len) + 1e-6; S += Panel)
				{
					const double Sh = ShM(Rd, Pr, bLeft);
					Placement P = Beside(C, RoadIdx, S, bLeft, Sh, "SM_HTS_Rd_Drain_L4", 1);
					P.Sx = 1.0; P.Yaw = RsDeg(G.SegHeading(S)); P.Rule = "W2";
					double X2, Y2, Z2; G.At(S + Panel, bLeft ? G.Lane(S + Panel, true) + Sh + 0.4 : -(G.Lane(S + Panel, false) + Sh + 0.4), X2, Y2, Z2);
					P.Yaw = RsDeg(std::atan2(Y2 - P.Y, X2 - P.X));
					std::string Why;
					if (!C.Free(P, &Why, "W2")) continue;   // a catch pit or a junction: the drain breaks there (its own panels touch end to end)
					C.Commit(P, "W2", Pr, RoadIdx, S, RoadZAt(C, RoadIdx, S), false);
				}
			}
		}
	}

	void ResolveShoulders(Input& In, const Options& Opt)
	{
		for (Road& R : In.Roads)
		{
			if (R.Smp.empty()) continue;
			const Sample& M = R.Smp[R.Smp.size() / 2];
			std::string Country = In.Country ? In.Country(M.X, M.Y) : Opt.DefaultCountry;
			if (Country.empty()) Country = Opt.DefaultCountry;
			auto It = In.Profiles.find(Country);
			if (It == In.Profiles.end()) continue;
			if (R.ShoulderL < 0.0) R.ShoulderL = ClassShoulderM(It->second, R.Highway);
			if (R.ShoulderR < 0.0) R.ShoulderR = ClassShoulderM(It->second, R.Highway);
			if (R.BandM < 0.0) R.BandM = It->second.Has("formation.band_m") ? It->second.N("formation.band_m") : 0.0;
		}
	}

	bool Place(const Input& In, const Options& Opt, Result& Out)
	{
		Out = Result();
		// clean copies: no road with a non-finite sample point
		Input Clean = In;
		for (Road& R : Clean.Roads)
			R.Smp.erase(std::remove_if(R.Smp.begin(), R.Smp.end(), [](const Sample& Sm) { return !std::isfinite(Sm.X) || !std::isfinite(Sm.Y) || !std::isfinite(Sm.Z) || !std::isfinite(Sm.S) || !std::isfinite(Sm.Hw); }), R.Smp.end());
		ResolveShoulders(Clean, Opt);
		auto ProfileAt = [&](double X, double Y, std::string& Country) -> const Profile*
		{
			Country = Clean.Country ? Clean.Country(X, Y) : Opt.DefaultCountry;
			if (Country.empty()) Country = Opt.DefaultCountry;
			auto It = Clean.Profiles.find(Country);
			return It == Clean.Profiles.end() ? nullptr : &It->second;
		};
		std::vector<const Profile*> RoadPr(Clean.Roads.size(), nullptr);
		for (size_t r = 0; r < Clean.Roads.size(); ++r)
		{
			const Road& R = Clean.Roads[r];
			if (R.Smp.size() < 2) { Out.Skips.push_back({ "all", "road with fewer than 2 samples", static_cast<int>(r), 0 }); continue; }
			const Sample& M = R.Smp[R.Smp.size() / 2];
			std::string Country; RoadPr[r] = ProfileAt(M.X, M.Y, Country);
			if (!RoadPr[r]) Out.Skips.push_back({ "all", "no standards profile for country " + Country, static_cast<int>(r), 0 });
		}
		const int N = static_cast<int>(Clean.Roads.size());
		for (const Placement& Fx : Clean.Fixed) { Placement P = Fx; if (P.Rule.empty()) P.Rule = "G1"; Out.P.push_back(P); }   // another stage's pieces: the rules give way to them
		const size_t NFixed = Clean.Fixed.size();
		Ctx Shared(Clean, Out);
		struct FReset { ~FReset() { GPlaceCtx = nullptr; } } Reset;
		GPlaceCtx = &Shared;
		Gantries(Clean, Opt, Out);   // the real gantries first: every rule gives way to their posts
		auto Each = [&](void (*Fn)(const Input&, const Options&, int, const Profile&, Result&)) { for (int r = 0; r < N; ++r) if (RoadPr[static_cast<size_t>(r)]) Fn(Clean, Opt, r, *RoadPr[static_cast<size_t>(r)], Out); };
		// order = priority: stones, rails, drainage, signs, chevrons, parapets, delineators (later pieces give way to earlier ones; culverts, signs and chevrons step behind a rail)
		for (const Chain& Ch : Clean.Chains)
		{
			const Profile* Pr = nullptr;
			for (const ChainLeg& L : Ch.Legs) if (L.Road >= 0 && L.Road < N && RoadPr[static_cast<size_t>(L.Road)]) { Pr = RoadPr[static_cast<size_t>(L.Road)]; break; }
			if (Pr) KmStones(Clean, Opt, Ch, *Pr, Out); else Out.Skips.push_back({ "K1", "chain " + Ch.Ref + ": no road with a profile", -1, 0 });
		}
		for (int r = 0; r < N; ++r) if (RoadPr[static_cast<size_t>(r)]) BarrierPass(Clean, Opt, r, *RoadPr[static_cast<size_t>(r)], Out, true, false);
		Each(&Drainage);
		Each(&BusStops);
		Each(&Shrines);
		Each(&Humps);
		Each(&WarningSigns);
		Each(&MandatorySigns);
		Each(&Chevrons);
		Each(&PowerLines);
		for (int r = 0; r < N; ++r) if (RoadPr[static_cast<size_t>(r)]) BarrierPass(Clean, Opt, r, *RoadPr[static_cast<size_t>(r)], Out, false, true);
		Each(&Delineators);
		Out.P.erase(Out.P.begin(), Out.P.begin() + static_cast<std::ptrdiff_t>(NFixed));   // not ours: the other stage writes its own pieces
		return true;
	}

	std::vector<std::string> Audit(const Input& InRaw, const Options& Opt, const std::vector<Placement>& P, const TileSquare* Only)
	{
		std::vector<std::string> F;
		Input In = InRaw; ResolveShoulders(In, Opt);   // the shoulder bands as Place saw them
		Result Tmp; Ctx C(In, Tmp);
		// the poles by 10 m cell: a wire's two ends are looked up there (27,000 wires on the square)
		std::unordered_map<CellKey, std::vector<size_t>> Poles;
		auto PKey = [](double X, double Y) { return Key(static_cast<int>(std::floor(X / 10.0)), static_cast<int>(std::floor(Y / 10.0))); };
		for (size_t i = 0; i < P.size(); ++i) if (P[i].Mesh.rfind("SM_HTS_Rd_Pole", 0) == 0) Poles[PKey(P[i].X, P[i].Y)].push_back(i);
		auto PoleNear = [&](double X, double Y, double R)
		{
			for (int di = -1; di <= 1; ++di) for (int dj = -1; dj <= 1; ++dj)
			{
				auto It = Poles.find(Key(static_cast<int>(std::floor(X / 10.0)) + di, static_cast<int>(std::floor(Y / 10.0)) + dj));
				if (It != Poles.end()) for (size_t i : It->second) if (std::hypot(P[i].X - X, P[i].Y - Y) < R) return true;
			}
			return false;
		};
		char Buf[256];
		for (size_t k = 0; k < P.size(); ++k)
		{
			const Placement& Q = P[k];
			if (Only && !Only->Owns(Q.X, Q.Y)) continue;
			auto It = In.Kit.find(Q.Mesh);
			if (It == In.Kit.end()) { F.push_back("piece " + std::to_string(k) + ": not in the kit: " + Q.Mesh); continue; }
			if (!std::isfinite(Q.X + Q.Y + Q.Z + Q.Yaw)) { F.push_back("piece " + std::to_string(k) + ": not finite"); continue; }
			if (Q.Rule.empty() || Q.Clause.empty()) F.push_back("piece " + std::to_string(k) + ": no rule or clause");
			double Px[5], Py[5]; Corners(RectOf(Q, It->second), Px, Py);
			std::string Why;
			if (Q.Mesh.rfind("SM_HTS_Rd_Wire", 0) == 0)
			{
				// a wire hangs from pole to pole: both ends on a pole of its line
				const double L = (It->second.Bbox[1] - It->second.Bbox[0]) * Q.Sx, Yr = Q.Yaw * RsPi / 180.0, Pt = Q.Pitch * RsPi / 180.0;
				const double Ex = Q.X + L * std::cos(Pt) * std::cos(Yr), Ey = Q.Y + L * std::cos(Pt) * std::sin(Yr);
				if (!PoleNear(Q.X, Q.Y, 0.05) || !PoleNear(Ex, Ey, 0.3)) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): wire end without a pole", k, Q.Mesh.c_str(), Q.X, Q.Y); F.push_back(Buf); }
				continue;
			}
			if (It->second.Overhead)
			{
				// over the lanes by design: no footprint, band or ground checks; its lowest edge stands the profile's clearance over the road under it (pavement and shoulders)
				auto Pit = In.Profiles.find(Opt.DefaultCountry);
				if (Q.Road < 0 || Q.Road >= static_cast<int>(In.Roads.size()) || !C.Geos[static_cast<size_t>(Q.Road)].R) { F.push_back("piece " + std::to_string(k) + " " + Q.Mesh + ": an overhead piece without its road"); continue; }
				if (Pit == In.Profiles.end() || !Pit->second.Has("gantry.clearance_m")) { F.push_back("piece " + std::to_string(k) + " " + Q.Mesh + ": no gantry.clearance_m to measure it by"); continue; }
				const double Clear = Q.Z + It->second.Bbox[4] * Q.Sz - C.SurfaceMax(Q.Road, Q.S);
				if (Clear < Pit->second.N("gantry.clearance_m") - 0.01) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): the lowest board edge is %.2f m over the road (at least %.2f)", k, Q.Mesh.c_str(), Q.X, Q.Y, Clear, Pit->second.N("gantry.clearance_m")); F.push_back(Buf); }
				continue;
			}
			const bool bHump = Q.Rule == "H1";
			for (int c = 0; c < 5; ++c) if (C.Forbidden(Px[c], Py[c], &Why, bHump)) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): %s", k, Q.Mesh.c_str(), Q.X, Q.Y, Why.c_str()); F.push_back(Buf); break; }
			if (bHump)
			{
				// across its own road, on the road surface (the carved ground is under the road, not under the hump)
				if (Q.Road < 0 || Q.Road >= static_cast<int>(In.Roads.size()) || std::fabs(Q.Z - C.SurfaceZ(Q.Road, Q.S)) > 0.02) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): not on the road surface", k, Q.Mesh.c_str(), Q.X, Q.Y); F.push_back(Buf); }
				continue;
			}
			if (!Ctx::BandPiece(Q)) for (int c = 0; c < 5; ++c) if (C.InBand(Px[c], Py[c])) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): in the shoulder band (the drain / the road's parapet)", k, Q.Mesh.c_str(), Q.X, Q.Y); F.push_back(Buf); break; }
			double Gc = NAN; const double G = C.GroundMin(Q, &Gc);
			if (!std::isfinite(G)) { F.push_back("piece " + std::to_string(k) + ": no ground under it"); continue; }
			const KitPiece& K = It->second;
			// G3 (producer 1 Nov): no piece inside the ground or a cut face; no delineator post where the hill side rises
			if (const double Into = C.IntoGround(Q); Into > InsideVisM) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): inside the ground (the slope rises %.2f m into it)", k, Q.Mesh.c_str(), Q.X, Q.Y, Into); F.push_back(Buf); }
			if ((Q.Mesh == "SM_HTS_Rd_Delineator_Conc" || Q.Mesh == "SM_HTS_Rd_Delineator_Steel") && (Q.Side == 'L' || Q.Side == 'R'))
			{
				std::string Country = In.Country ? In.Country(Q.X, Q.Y) : Opt.DefaultCountry; if (Country.empty()) Country = Opt.DefaultCountry;
				auto Pit = In.Profiles.find(Country);
				if (Pit != In.Profiles.end() && Rises(C, Opt, Pit->second, Q.Road, Q.S, Q.Side == 'L')) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): a delineator on the rising side (the hill side)", k, Q.Mesh.c_str(), Q.X, Q.Y); F.push_back(Buf); }
			}
			if (Q.Mesh == "SM_HTS_Rd_Delineator_Parapet")
			{
				bool bOn = false;
				for (const Placement& B : P)
				{
					if (B.Rule != "P2" || !In.Kit.count(B.Mesh)) continue;
					const double Yb = B.Yaw * RsPi / 180.0, Along = (Q.X - B.X) * std::cos(Yb) + (Q.Y - B.Y) * std::sin(Yb);
					const double TopZ = B.Z + In.Kit.at(B.Mesh).Bbox[5] + Along * std::tan(B.Pitch * RsPi / 180.0);
					if (std::fabs(Q.Z - TopZ) < 0.01 && std::hypot(Q.X - B.X, Q.Y - B.Y) <= 0.5 * (In.Kit.at(B.Mesh).Bbox[1] - In.Kit.at(B.Mesh).Bbox[0]) + 0.01) bOn = true;
				}
				if (!bOn) F.push_back("piece " + std::to_string(k) + ": parapet-top delineator not on a block");
				continue;
			}
			if (Q.Mesh.rfind("SM_HTS_Rd_SignW_", 0) == 0 || Q.Mesh.rfind("SM_HTS_Rd_SignM_", 0) == 0)
			{
				// a plate is modelled in its post's frame: it must share the transform of a post
				bool bPost = false;
				for (const Placement& B : P) if (B.Mesh.rfind("SM_HTS_Rd_SignPost", 0) == 0 && std::fabs(B.X - Q.X) < 0.01 && std::fabs(B.Y - Q.Y) < 0.01 && std::fabs(B.Z - Q.Z) < 0.01) bPost = true;
				if (!bPost) F.push_back("piece " + std::to_string(k) + ": sign plate without its post");
				continue;
			}
			// every corner of the (pitched) piece: its bottom in the ground, and the piece not sunk out of sight
			const Rect Rc = RectOf(Q, K);
			const double Lx[5] = { Rc.X0, Rc.X1, Rc.X1, Rc.X0, 0.5 * (Rc.X0 + Rc.X1) };
			const double Tp = std::tan(Q.Pitch * RsPi / 180.0);
			double WorstFloat = -1e300;
			for (int c = 0; c < 5; ++c) { const double Gk = In.Ground(Px[c], Py[c]); WorstFloat = std::max(WorstFloat, Q.Z + K.Bbox[4] * Q.Sz + Lx[c] * Tp - Gk); }
			if (WorstFloat > 0.02) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): floats %.2f m over the ground", k, Q.Mesh.c_str(), Q.X, Q.Y, WorstFloat); F.push_back(Buf); }
			if (K.Bbox[5] > 0.05 && Q.Z + K.Bbox[5] * Q.Sz < Gc - 0.05) { std::snprintf(Buf, sizeof(Buf), "piece %zu %s at (%.2f, %.2f): buried", k, Q.Mesh.c_str(), Q.X, Q.Y); F.push_back(Buf); }
		}
		return F;
	}
}
