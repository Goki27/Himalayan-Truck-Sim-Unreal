// The mini map of the drive HUD in plain C++ (Tests/VehicleCore, Test_MiniMap.cpp): the heading-up transform, the zoom with speed, clipping to the round map, the north marker, the key (tap =
// show / hide, hold = the big map), the compact road file (made from road_graph.json by Tests/VehicleCore/tools/MiniMapBuildMain.cpp, read at run time without any editor tool), the spatial query,
// the road simplifier and the route of a job over the road graph. The HUD (Vehicle/HtsDriveHud.cpp) only draws what is decided here. Coordinates are game metres (x east, y north, Unreal x forward /
// y right at heading 0); the screen is in pixels with y running down.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

#include "Vehicle/Core/HtsVehCluster.h"

namespace HtsVeh
{
	namespace MiniMap
	{
		using Cluster::P2;

		// ---------------------------------------------------------------- the view
		/** Where the player is, which way he looks, how many metres the map radius shows and where the round map is on the screen. */
		struct View
		{
			double Px = 0, Py = 0, HeadingDeg = 0;
			double RadiusM = 150.0;
			double Cx = 0, Cy = 0, RadiusPx = 100.0;
		};

		namespace Detail
		{
			inline double Scale(const View& V) { return std::isfinite(V.RadiusM) && V.RadiusM > 0.0 && std::isfinite(V.RadiusPx) ? V.RadiusPx / V.RadiusM : 0.0; }
			inline void SinCos(double HeadingDeg, double& S, double& C)
			{
				const double A = (std::isfinite(HeadingDeg) ? HeadingDeg : 0.0) * 3.14159265358979323846 / 180.0;
				S = std::sin(A); C = std::cos(A);
			}
		}

		/** The world point on the map: the player in the centre, what is ahead up (the heading-up map), what is to his right on the right. A bad number lands on the centre, never NaN. */
		inline P2 WorldToMap(const View& V, double X, double Y)
		{
			const double K = Detail::Scale(V);
			if (!std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(V.Px) || !std::isfinite(V.Py)) return P2{ V.Cx, V.Cy };
			double S, C;
			Detail::SinCos(V.HeadingDeg, S, C);
			const double Dx = X - V.Px, Dy = Y - V.Py;
			const double Fwd = Dx * C + Dy * S, Right = -Dx * S + Dy * C;
			return P2{ V.Cx + Right * K, V.Cy - Fwd * K };
		}

		inline P2 MapToWorld(const View& V, double Sx, double Sy)
		{
			const double K = Detail::Scale(V);
			if (!(K > 0.0) || !std::isfinite(Sx) || !std::isfinite(Sy)) return P2{ V.Px, V.Py };
			double S, C;
			Detail::SinCos(V.HeadingDeg, S, C);
			const double Right = (Sx - V.Cx) / K, Fwd = (V.Cy - Sy) / K;
			return P2{ V.Px + Fwd * C - Right * S, V.Py + Fwd * S + Right * C };
		}

		// ---------------------------------------------------------------- zoom
		constexpr double ZoomMinM = 150.0, ZoomMaxM = 600.0, ZoomFullSpeedMs = 60.0 / 3.6;

		/** The map radius in metres for a speed: 150 m standing, 600 m at 60 km/h and over, in between linear; a bad speed is standing. */
		inline double ZoomRadiusM(double SpeedMs)
		{
			if (std::isnan(SpeedMs)) return ZoomMinM;
			const double A = std::fabs(SpeedMs);
			const double T = A >= ZoomFullSpeedMs ? 1.0 : A / ZoomFullSpeedMs;
			return ZoomMinM + (ZoomMaxM - ZoomMinM) * T;
		}

		/** The zoom follows its target critically damped (about a second): the map breathes, it does not jump. */
		class ZoomFilter
		{
		public:
			ZoomFilter() : F(3.0) {}
			void Reset(double Radius) { F.Reset(Radius); }
			double Update(double Target, double Dt) { return F.Update(Target, Dt); }
		private:
			Cluster::NeedleFilter F;
		};

		// ---------------------------------------------------------------- clipping and markers
		/** The part of the segment AB inside the circle; false when none. Ends that are inside stay, ends that are outside are cut at the ring. A number that is not finite gives false. */
		inline bool ClipToCircle(const P2& A, const P2& B, double Cx, double Cy, double R, P2& OutA, P2& OutB)
		{
			for (double V : { A.X, A.Y, B.X, B.Y, Cx, Cy, R }) if (!std::isfinite(V)) return false;
			if (!(R > 0.0)) return false;
			const double Dx = B.X - A.X, Dy = B.Y - A.Y, Fx = A.X - Cx, Fy = A.Y - Cy;
			const double Q = Dx * Dx + Dy * Dy, C = Fx * Fx + Fy * Fy - R * R;
			if (Q < 1e-18) { if (C > 0.0) return false; OutA = A; OutB = B; return true; }
			const double Bq = 2.0 * (Fx * Dx + Fy * Dy);
			double Disc = Bq * Bq - 4.0 * Q * C;
			if (Disc < 0.0) { if (Disc > -1e-9 * (Bq * Bq + 1.0)) Disc = 0.0; else return false; }
			const double Sq = std::sqrt(Disc);
			const double T1 = (-Bq - Sq) / (2.0 * Q), T2 = (-Bq + Sq) / (2.0 * Q);
			if (T2 < 0.0 || T1 > 1.0) return false;
			const double Ta = T1 < 0.0 ? 0.0 : T1, Tb = T2 > 1.0 ? 1.0 : T2;
			OutA = P2{ A.X + Dx * Ta, A.Y + Dy * Ta };
			OutB = P2{ A.X + Dx * Tb, A.Y + Dy * Tb };
			return true;
		}

		/** Where the world's +Y (north in the game's map) points on the ring of the map. */
		inline P2 NorthMarker(const View& V, double RingPx)
		{
			double S, C;
			Detail::SinCos(V.HeadingDeg, S, C);
			const double Ring = std::isfinite(RingPx) ? RingPx : 0.0;
			return P2{ V.Cx + C * Ring, V.Cy - S * Ring };                  // +Y: forward = sin, right = cos
		}

		/** A point of the world on the map if it is inside the ring, else on the ring in its direction (the arrow of a far destination). */
		inline P2 EdgePoint(const View& V, double X, double Y, double RingPx, bool& bInside)
		{
			const P2 P = WorldToMap(V, X, Y);
			const double Dx = P.X - V.Cx, Dy = P.Y - V.Cy, D = std::sqrt(Dx * Dx + Dy * Dy);
			const bool bBad = !std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(RingPx);
			bInside = !bBad && D <= RingPx;
			if (bBad || D <= RingPx || D < 1e-9) return bBad ? P2{ V.Cx, V.Cy } : P;
			return P2{ V.Cx + Dx * RingPx / D, V.Cy + Dy * RingPx / D };
		}

		// ---------------------------------------------------------------- the key
		/** The map key: a tap (under 0.35 s) shows / hides the map, a hold shows the big map while the key is down. */
		struct MapKey
		{
			bool bVisible = true, bBig = false;
			double HeldS = 0.0;
			void Update(bool bDown, double Dt)
			{
				if (!std::isfinite(Dt) || Dt < 0.0) Dt = 0.0;
				if (Dt > 1.0) Dt = 1.0;
				if (bDown)
				{
					if (!bWasDown) HeldS = 0.0;
					HeldS += Dt;
					bBig = HeldS >= 0.35;
				}
				else
				{
					if (bWasDown && HeldS < 0.35) bVisible = !bVisible;
					bBig = false;
					HeldS = 0.0;
				}
				bWasDown = bDown;
			}
			/** The map key was pressed behind a screen that owns the input (the world map, the pause menu): forget the press, so that releasing it later is not a tap and a hold is not a big map. */
			void Cancel() { bWasDown = false; bBig = false; HeldS = 0.0; }
		private:
			bool bWasDown = false;
		};

		// ---------------------------------------------------------------- the road data
		struct Road
		{
			uint8_t Cls = 0;                 // road class of the road graph (0 = the main roads)
			uint8_t WidthM = 6;
			int32_t FromJ = -1, ToJ = -1;    // junctions of the road graph
			float LengthM = 0.f;
			std::vector<float> X, Y;         // the simplified polyline, game metres
		};

		struct Data
		{
			static constexpr double CellM = 256.0;
			std::vector<Road> Roads;
			std::unordered_map<int64_t, std::vector<int32_t>> Grid;
			std::unordered_map<int32_t, std::vector<int32_t>> Adj;          // junction -> the roads that start or end there (for the route)

			static int64_t Key(int64_t Ix, int64_t Iy) { return ((Ix + 524288) << 20) | ((Iy + 524288) & 0xFFFFF); }

			/** The grid of cells (256 m) that holds, per cell, the roads that have a segment in it. */
			void BuildIndex()
			{
				Grid.clear();
				Adj.clear();
				for (size_t I = 0; I < Roads.size(); ++I) { Adj[Roads[I].FromJ].push_back(static_cast<int32_t>(I)); if (Roads[I].ToJ != Roads[I].FromJ) Adj[Roads[I].ToJ].push_back(static_cast<int32_t>(I)); }
				for (size_t I = 0; I < Roads.size(); ++I)
				{
					const Road& R = Roads[I];
					for (size_t K = 0; K + 1 < R.X.size(); ++K)
					{
						const double X0 = std::fmin(R.X[K], R.X[K + 1]), X1 = std::fmax(R.X[K], R.X[K + 1]), Y0 = std::fmin(R.Y[K], R.Y[K + 1]), Y1 = std::fmax(R.Y[K], R.Y[K + 1]);
						if (!(std::fabs(X0) < 1e8 && std::fabs(X1) < 1e8 && std::fabs(Y0) < 1e8 && std::fabs(Y1) < 1e8)) continue;
						for (int64_t Ix = static_cast<int64_t>(std::floor(X0 / CellM)); Ix <= static_cast<int64_t>(std::floor(X1 / CellM)); ++Ix)
							for (int64_t Iy = static_cast<int64_t>(std::floor(Y0 / CellM)); Iy <= static_cast<int64_t>(std::floor(Y1 / CellM)); ++Iy)
							{
								std::vector<int32_t>& V = Grid[Key(Ix, Iy)];
								if (V.empty() || V.back() != static_cast<int32_t>(I)) V.push_back(static_cast<int32_t>(I));
							}
					}
				}
			}

			/** The roads that may be inside the circle (the answer can hold roads whose cell only touches it); radius capped at 20 km; nothing for a bad number. */
			void Query(double Cx, double Cy, double R, std::vector<int>& Out) const
			{
				Out.clear();
				if (!std::isfinite(Cx) || !std::isfinite(Cy) || !std::isfinite(R) || !(R > 0.0) || std::fabs(Cx) > 1e8 || std::fabs(Cy) > 1e8) return;
				if (R > 20000.0) R = 20000.0;
				for (int64_t Ix = static_cast<int64_t>(std::floor((Cx - R) / CellM)); Ix <= static_cast<int64_t>(std::floor((Cx + R) / CellM)); ++Ix)
					for (int64_t Iy = static_cast<int64_t>(std::floor((Cy - R) / CellM)); Iy <= static_cast<int64_t>(std::floor((Cy + R) / CellM)); ++Iy)
					{
						const auto It = Grid.find(Key(Ix, Iy));
						if (It == Grid.end()) continue;
						for (int32_t Id : It->second) Out.push_back(Id);
					}
				std::sort(Out.begin(), Out.end());
				Out.erase(std::unique(Out.begin(), Out.end()), Out.end());
			}
		};

		namespace Detail
		{
			template <class T> inline void Put(std::string& S, const T& V) { S.append(reinterpret_cast<const char*>(&V), sizeof(T)); }
			template <class T> inline bool Get(const unsigned char*& P, const unsigned char* End, T& V)
			{
				if (static_cast<size_t>(End - P) < sizeof(T)) return false;
				std::memcpy(&V, P, sizeof(T)); P += sizeof(T);
				return true;
			}
		}

		/** The road file of a map in Data/Map/, by the loaded map's short name: Kumaon keeps minimap_roads.bin, any other map minimap_roads_<name>.bin (the 1:1 corridor's comes from
		 *  -Task=CorridorBuild -Roads); "" (no minimap) for an empty name or one that is not 1-64 letters, digits or _ (a name never becomes a path). */
		inline std::string FileForMap(const std::string& MapName)
		{
			if (MapName.empty() || MapName.size() > 64) return std::string();
			for (const char Ch : MapName) if (!((Ch >= 'A' && Ch <= 'Z') || (Ch >= 'a' && Ch <= 'z') || (Ch >= '0' && Ch <= '9') || Ch == '_')) return std::string();
			return MapName == "Kumaon" ? std::string("minimap_roads.bin") : "minimap_roads_" + MapName + ".bin";
		}

		/** The road file: "HMM1", the road count, per road (class, width, from, to, length, point count, x y floats). Little endian. */
		inline std::string Serialize(const Data& D)
		{
			std::string S("HMM1", 4);
			Detail::Put(S, static_cast<uint32_t>(D.Roads.size()));
			for (const Road& R : D.Roads)
			{
				Detail::Put(S, R.Cls); Detail::Put(S, R.WidthM); Detail::Put(S, R.FromJ); Detail::Put(S, R.ToJ); Detail::Put(S, R.LengthM);
				Detail::Put(S, static_cast<uint32_t>(R.X.size()));
				for (size_t I = 0; I < R.X.size(); ++I) { Detail::Put(S, R.X[I]); Detail::Put(S, R.Y[I]); }
			}
			return S;
		}

		/** Reads the road file; false with Err for anything that is not exactly such a file (no allocation before the counts are checked against the size). */
		inline bool Parse(const unsigned char* Bytes, size_t Size, Data& Out, std::string& Err)
		{
			Out = Data();
			const unsigned char* P = Bytes;
			const unsigned char* End = Bytes + Size;
			if (!Bytes || Size < 8 || std::memcmp(P, "HMM1", 4) != 0) { Err = "not a mini map road file"; return false; }
			P += 4;
			uint32_t N = 0;
			Detail::Get(P, End, N);
			const size_t MinRoad = 1 + 1 + 4 + 4 + 4 + 4 + 16;
			if (static_cast<uint64_t>(N) * MinRoad > static_cast<uint64_t>(End - P)) { Err = "the road count does not fit the file"; return false; }
			Out.Roads.reserve(N);
			for (uint32_t I = 0; I < N; ++I)
			{
				Road R; uint32_t NP = 0;
				if (!Detail::Get(P, End, R.Cls) || !Detail::Get(P, End, R.WidthM) || !Detail::Get(P, End, R.FromJ) || !Detail::Get(P, End, R.ToJ) || !Detail::Get(P, End, R.LengthM) || !Detail::Get(P, End, NP)) { Err = "truncated road"; return false; }
				if (NP < 2 || static_cast<uint64_t>(NP) * 8 > static_cast<uint64_t>(End - P) || !std::isfinite(R.LengthM)) { Err = "bad point count"; return false; }
				R.X.resize(NP); R.Y.resize(NP);
				for (uint32_t K = 0; K < NP; ++K)
				{
					Detail::Get(P, End, R.X[K]); Detail::Get(P, End, R.Y[K]);
					if (!std::isfinite(R.X[K]) || !std::isfinite(R.Y[K])) { Err = "a coordinate is not a number"; return false; }
				}
				Out.Roads.push_back(std::move(R));
			}
			if (P != End) { Err = "bytes after the last road"; Out = Data(); return false; }
			Out.BuildIndex();
			return true;
		}

		// ---------------------------------------------------------------- simplifying
		/** Douglas-Peucker: the indices of the points to keep so that no dropped point is farther than Tol metres from the simplified line; the ends always stay. Iterative (no deep recursion). */
		inline std::vector<size_t> Simplify(const std::vector<P2>& Pts, double Tol)
		{
			std::vector<size_t> Keep;
			if (Pts.empty()) return Keep;
			if (Pts.size() == 1) { Keep.push_back(0); return Keep; }
			if (!std::isfinite(Tol) || Tol < 0.0) Tol = 0.0;
			std::vector<char> Mark(Pts.size(), 0);
			Mark[0] = Mark[Pts.size() - 1] = 1;
			std::vector<std::pair<size_t, size_t>> Stack;
			Stack.push_back({ 0, Pts.size() - 1 });
			while (!Stack.empty())
			{
				const auto [A, B] = Stack.back();
				Stack.pop_back();
				if (B <= A + 1) continue;
				const double Dx = Pts[B].X - Pts[A].X, Dy = Pts[B].Y - Pts[A].Y, L2 = Dx * Dx + Dy * Dy;
				double Best = -1.0; size_t At = A;
				for (size_t I = A + 1; I < B; ++I)
				{
					double T = L2 > 0.0 ? ((Pts[I].X - Pts[A].X) * Dx + (Pts[I].Y - Pts[A].Y) * Dy) / L2 : 0.0;
					T = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
					const double D = std::hypot(Pts[I].X - (Pts[A].X + T * Dx), Pts[I].Y - (Pts[A].Y + T * Dy));
					if (D > Best) { Best = D; At = I; }
				}
				if (Best > Tol) { Mark[At] = 1; Stack.push_back({ A, At }); Stack.push_back({ At, B }); }
			}
			for (size_t I = 0; I < Mark.size(); ++I) if (Mark[I]) Keep.push_back(I);
			return Keep;
		}

		/** The highest road class drawn at a map radius: everything when zoomed in, only the main roads when zoomed out (fewer lines, a clear picture). */
		inline int ClassLimitForRadius(double RadiusM)
		{
			if (!std::isfinite(RadiusM) || RadiusM <= 220.0) return 99;         // classes of the road graph: 0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK
			if (RadiusM <= 420.0) return 4;
			if (RadiusM <= 750.0) return 3;
			return 2;
		}

		// ---------------------------------------------------------------- the route of a job
		struct RouteResult { bool bOk = false; std::vector<P2> Pts; double LengthM = 0.0; };

		namespace Detail
		{
			struct Snap { int Road = -1; size_t Seg = 0; double T = 0, Dist = 1e18, Along = 0; P2 At; };

			inline double SegLen(const Road& R, size_t K) { return std::hypot(static_cast<double>(R.X[K + 1]) - R.X[K], static_cast<double>(R.Y[K + 1]) - R.Y[K]); }

			inline bool SnapTo(const Data& D, const P2& P, double MaxM, Snap& Out)
			{
				std::vector<int> Near;
				D.Query(P.X, P.Y, MaxM, Near);
				Out = Snap();
				for (int Id : Near)
				{
					const Road& R = D.Roads[static_cast<size_t>(Id)];
					double Acc = 0.0;
					for (size_t K = 0; K + 1 < R.X.size(); ++K)
					{
						const double Ax = R.X[K], Ay = R.Y[K], Dx = R.X[K + 1] - Ax, Dy = R.Y[K + 1] - Ay, L2 = Dx * Dx + Dy * Dy;
						double T = L2 > 0.0 ? ((P.X - Ax) * Dx + (P.Y - Ay) * Dy) / L2 : 0.0;
						T = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
						const double Qx = Ax + T * Dx, Qy = Ay + T * Dy, Dist = std::hypot(P.X - Qx, P.Y - Qy);
						if (Dist < Out.Dist) { Out.Road = Id; Out.Seg = K; Out.T = T; Out.Dist = Dist; Out.Along = Acc + T * std::sqrt(L2); Out.At = P2{ Qx, Qy }; }
						Acc += std::sqrt(L2);
					}
				}
				return Out.Road >= 0 && Out.Dist <= MaxM;
			}

			/** The polyline of a road between two arc-length positions (From to To, either order), with the exact snapped ends. */
			inline void Slice(const Road& R, const Snap* A, const Snap* B, bool bAtStartA, bool bAtEndB, double SA, double SB, std::vector<P2>& Out)
			{
				(void)A; (void)B; (void)bAtStartA; (void)bAtEndB;
				// cumulative lengths
				std::vector<double> Cum(R.X.size(), 0.0);
				for (size_t K = 0; K + 1 < R.X.size(); ++K) Cum[K + 1] = Cum[K] + SegLen(R, K);
				auto At = [&](double S) -> P2
				{
					if (S <= 0.0) return P2{ R.X.front(), R.Y.front() };
					if (S >= Cum.back()) return P2{ R.X.back(), R.Y.back() };
					size_t K = static_cast<size_t>(std::upper_bound(Cum.begin(), Cum.end(), S) - Cum.begin()) - 1;
					const double L = Cum[K + 1] - Cum[K], T = L > 0.0 ? (S - Cum[K]) / L : 0.0;
					return P2{ R.X[K] + T * (R.X[K + 1] - R.X[K]), R.Y[K] + T * (R.Y[K + 1] - R.Y[K]) };
				};
				std::vector<P2> Tmp;
				const double Lo = std::fmin(SA, SB), Hi = std::fmax(SA, SB);
				Tmp.push_back(At(Lo));
				for (size_t K = 0; K < R.X.size(); ++K) if (Cum[K] > Lo + 1e-9 && Cum[K] < Hi - 1e-9) Tmp.push_back(P2{ R.X[K], R.Y[K] });
				Tmp.push_back(At(Hi));
				if (SA > SB) std::reverse(Tmp.begin(), Tmp.end());
				for (const P2& P : Tmp) Out.push_back(P);
			}
		}

		/** Metres still to drive along a route polyline from (X, Y): the way to its nearest point plus the rest of the line; -1 without a route.
		 *  shortcut: the nearest segment of the whole line, so two loops of a switchback can swap; follow progress along the line if the number is seen to jump. */
		inline double RemainingM(const std::vector<P2>& Pts, double X, double Y)
		{
			if (Pts.empty() || !std::isfinite(X) || !std::isfinite(Y)) return -1.0;
			if (Pts.size() == 1) return std::hypot(Pts[0].X - X, Pts[0].Y - Y);
			double Best = std::numeric_limits<double>::max(), Rest = -1.0, After = 0.0;
			for (size_t I = Pts.size() - 1; I-- > 0;)
			{
				const double Dx = Pts[I + 1].X - Pts[I].X, Dy = Pts[I + 1].Y - Pts[I].Y, Q = Dx * Dx + Dy * Dy, Len = std::sqrt(Q);
				const double T = Q > 0.0 ? std::min(1.0, std::max(0.0, ((X - Pts[I].X) * Dx + (Y - Pts[I].Y) * Dy) / Q)) : 0.0;
				const double Off = std::hypot(Pts[I].X + Dx * T - X, Pts[I].Y + Dy * T - Y);
				if (Off < Best) { Best = Off; Rest = Off + (1.0 - T) * Len + After; }
				After += Len;
			}
			return Rest;
		}

		/** The route from one point to another over the roads: snaps both to the nearest road (within SnapMaxM), runs Dijkstra over the junctions and returns the polyline and its length. bOk false when a
		 *  point is not near a road or the two are not connected. One-way rules are ignored (a map, not a navigator). */
		inline RouteResult FindRoute(const Data& D, const P2& From, const P2& To, double SnapMaxM)
		{
			RouteResult Res;
			for (double V : { From.X, From.Y, To.X, To.Y, SnapMaxM }) if (!std::isfinite(V)) return Res;
			if (!(SnapMaxM > 0.0) || D.Roads.empty()) return Res;
			Detail::Snap A, B;
			if (!Detail::SnapTo(D, From, SnapMaxM, A) || !Detail::SnapTo(D, To, SnapMaxM, B)) return Res;
			const Road& RA = D.Roads[static_cast<size_t>(A.Road)];
			const Road& RB = D.Roads[static_cast<size_t>(B.Road)];
			auto RoadLen = [](const Road& R) { double L = 0.0; for (size_t K = 0; K + 1 < R.X.size(); ++K) L += Detail::SegLen(R, K); return L; };
			const double LA = RoadLen(RA), LB = RoadLen(RB);

const auto& Adj = D.Adj;                                         // the junction graph (built with the index)
			std::unordered_map<int32_t, double> Dist;
			std::unordered_map<int32_t, int32_t> Via;                       // junction -> the road it was reached by
			using QE = std::pair<double, int32_t>;
			std::priority_queue<QE, std::vector<QE>, std::greater<QE>> Pq;
			auto Relax = [&](int32_t J, double C, int32_t Road)
			{
				const auto It = Dist.find(J);
				if (It != Dist.end() && It->second <= C) return;
				Dist[J] = C; Via[J] = Road; Pq.push({ C, J });
			};
			Relax(RA.FromJ, A.Along, -1);
			Relax(RA.ToJ, LA - A.Along, -2);
			bool bSettledF = false, bSettledT = false;
			while (!Pq.empty())
			{
				const auto [C, J] = Pq.top(); Pq.pop();
				if (C > Dist[J]) continue;
				if (J == RB.FromJ) bSettledF = true;
				if (J == RB.ToJ) bSettledT = true;
				if (bSettledF && bSettledT) break;                               // both ways in to the end road are known
				const auto It = Adj.find(J);
				if (It == Adj.end()) continue;
				for (int32_t Id : It->second)
				{
					const Road& R = D.Roads[static_cast<size_t>(Id)];
					const double L = R.LengthM > 0.f ? R.LengthM : RoadLen(R);
					const int32_t Other = R.FromJ == J ? R.ToJ : R.FromJ;
					Relax(Other, C + L, Id);
				}
			}
			// the best way in to the end road
			double Best = 1e18; int Mode = -1;                                // 0 = via RB.FromJ, 1 = via RB.ToJ, 2 = direct on one road
			const auto F = Dist.find(RB.FromJ), T = Dist.find(RB.ToJ);
			if (F != Dist.end() && F->second + B.Along < Best) { Best = F->second + B.Along; Mode = 0; }
			if (T != Dist.end() && T->second + (LB - B.Along) < Best) { Best = T->second + (LB - B.Along); Mode = 1; }
			if (A.Road == B.Road && std::fabs(A.Along - B.Along) <= Best) { Best = std::fabs(A.Along - B.Along); Mode = 2; }
			if (Mode < 0) return Res;

			std::vector<P2> Pts;
			if (Mode == 2) Detail::Slice(RA, &A, &B, false, false, A.Along, B.Along, Pts);
			else
			{
				// the way back from the end road's junction to the start road
				std::vector<std::pair<int32_t, int32_t>> Chain;                   // (road, the junction it was entered from) from the end backwards
				int32_t J = Mode == 0 ? RB.FromJ : RB.ToJ;
				int Guard = 0;
				while (Guard++ < 4000000)
				{
					const int32_t V = Via[J];
					if (V < 0) break;
					const Road& R = D.Roads[static_cast<size_t>(V)];
					const int32_t Prev = R.FromJ == J ? R.ToJ : R.FromJ;
					Chain.push_back({ V, Prev });
					J = Prev;
				}
				// J is now the junction of the start road where the search began (Via -1 = its from end, -2 = its to end)
				const bool bStartAtFrom = Via[J] == -1;
				Detail::Slice(RA, &A, &B, false, false, A.Along, bStartAtFrom ? 0.0 : LA, Pts);
				for (size_t K = Chain.size(); K-- > 0;)
				{
					const Road& R = D.Roads[static_cast<size_t>(Chain[K].first)];
					const double L = RoadLen(R);
					const bool bForward = R.FromJ == Chain[K].second;               // entered at its from end: runs forwards
					std::vector<P2> Seg;
					Detail::Slice(R, nullptr, nullptr, false, false, bForward ? 0.0 : L, bForward ? L : 0.0, Seg);
					for (const P2& P : Seg) Pts.push_back(P);
				}
				std::vector<P2> Last;
				Detail::Slice(RB, &A, &B, false, false, Mode == 0 ? 0.0 : LB, B.Along, Last);
				for (const P2& P : Last) Pts.push_back(P);
			}
			// drop doubled points, add up the length
			std::vector<P2> Clean;
			for (const P2& P : Pts) if (Clean.empty() || std::hypot(P.X - Clean.back().X, P.Y - Clean.back().Y) > 1e-9) Clean.push_back(P);
			if (Clean.empty()) Clean.push_back(Pts.empty() ? A.At : Pts.front());
			double Len = 0.0;
			for (size_t I = 1; I < Clean.size(); ++I) Len += std::hypot(Clean[I].X - Clean[I - 1].X, Clean[I].Y - Clean[I - 1].Y);
			Res.bOk = true; Res.Pts = std::move(Clean); Res.LengthM = Len;
			return Res;
		}
	}
}
