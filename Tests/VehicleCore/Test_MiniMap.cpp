// The mini map of the drive HUD (Vehicle/Core/HtsVehMiniMap.h): the world-to-map transform (heading up), the zoom curve (150 m standing, 600 m at 60 km/h), clipping to the round map, the north
// marker and the edge arrow of a far destination, the key (tap = show / hide, hold = the big map), the compact road file (round trip, damaged files), the spatial query, the road simplifier and
// the route of a job over the road graph. Producer 2026-10-27: "the mini map is also not there". Pure C++, no Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehMiniMap.h"

#include <algorithm>
#include <random>

using namespace HtsVeh::MiniMap;
using HtsVeh::Cluster::P2;
using HtsVeh::Cluster::Rect;

namespace
{
	const double Nan = std::nan("");
	const double Inf = HUGE_VAL;
	const double kKmh60 = 60.0 / 3.6;

	View MakeView(double X, double Y, double Heading, double RadiusM = 100.0)
	{
		View V;
		V.Px = X; V.Py = Y; V.HeadingDeg = Heading; V.RadiusM = RadiusM;
		V.Cx = 200.0; V.Cy = 300.0; V.RadiusPx = 100.0;                  // 1 px per metre at a radius of 100 m
		return V;
	}
}

// ---- transform --------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(MiniMap_Heading_Up_Ahead_Is_Up_And_Right_Is_Right)
{
	const View V = MakeView(1000.0, 2000.0, 0.0);                                   // heading +X (yaw 0)
	P2 Ahead = WorldToMap(V, 1050.0, 2000.0);
	HTS_CHECK_NEAR(Ahead.X, 200.0, 1e-9); HTS_CHECK_NEAR(Ahead.Y, 250.0, 1e-9);     // 50 m ahead: straight up (smaller y), 50 px
	P2 Right = WorldToMap(V, 1000.0, 2040.0);                                        // +Y is the right of a vehicle heading +X (Unreal: X forward, Y right)
	HTS_CHECK_NEAR(Right.X, 240.0, 1e-9); HTS_CHECK_NEAR(Right.Y, 300.0, 1e-9);
	P2 Behind = WorldToMap(V, 940.0, 2000.0);
	HTS_CHECK_NEAR(Behind.X, 200.0, 1e-9); HTS_CHECK_NEAR(Behind.Y, 360.0, 1e-9);
	P2 Me = WorldToMap(V, 1000.0, 2000.0);
	HTS_CHECK_NEAR(Me.X, 200.0, 1e-9); HTS_CHECK_NEAR(Me.Y, 300.0, 1e-9);           // the player is the centre
	// heading +Y (yaw 90): what is ahead is +Y, and it is still up
	const View W = MakeView(1000.0, 2000.0, 90.0);
	P2 A2 = WorldToMap(W, 1000.0, 2050.0);
	HTS_CHECK_NEAR(A2.X, 200.0, 1e-9); HTS_CHECK_NEAR(A2.Y, 250.0, 1e-9);
	P2 R2 = WorldToMap(W, 960.0, 2000.0);                                            // the right of a vehicle heading +Y is -X
	HTS_CHECK_NEAR(R2.X, 240.0, 1e-9); HTS_CHECK_NEAR(R2.Y, 300.0, 1e-9);
	// yaw 180 and -90
	P2 A3 = WorldToMap(MakeView(0, 0, 180.0), -30.0, 0.0);
	HTS_CHECK_NEAR(A3.X, 200.0, 1e-9); HTS_CHECK_NEAR(A3.Y, 270.0, 1e-9);
	P2 A4 = WorldToMap(MakeView(0, 0, -90.0), 0.0, -30.0);
	HTS_CHECK_NEAR(A4.X, 200.0, 1e-9); HTS_CHECK_NEAR(A4.Y, 270.0, 1e-9);
}

HTS_TEST(MiniMap_Scale_Follows_The_Radius_And_The_Transform_Round_Trips)
{
	const View V = MakeView(500.0, -300.0, 37.0, 300.0);                            // 300 m across 100 px: 1/3 px per metre
	P2 P = WorldToMap(V, 500.0 + 300.0 * std::cos(37.0 * 3.14159265358979 / 180.0), -300.0 + 300.0 * std::sin(37.0 * 3.14159265358979 / 180.0));
	HTS_CHECK_NEAR(P.X, 200.0, 1e-6); HTS_CHECK_NEAR(P.Y, 200.0, 1e-6);              // 300 m ahead is the top of the ring (100 px up)
	std::mt19937 Rng(7);
	std::uniform_real_distribution<double> U(-2000.0, 2000.0);
	for (int I = 0; I < 1000; ++I)
	{
		const double X = U(Rng), Y = U(Rng);
		const P2 M = WorldToMap(V, X, Y);
		const P2 B = MapToWorld(V, M.X, M.Y);
		HTS_CHECK_NEAR(B.X, X, 1e-6); HTS_CHECK_NEAR(B.Y, Y, 1e-6);
	}
	// every distance is preserved up to the scale (no skew)
	const P2 A = WorldToMap(V, 0, 0), B = WorldToMap(V, 300.0, 400.0);
	HTS_CHECK_NEAR(std::sqrt((B.X - A.X) * (B.X - A.X) + (B.Y - A.Y) * (B.Y - A.Y)), 500.0 * 100.0 / 300.0, 1e-6);
	// bad numbers: the view is unusable, the points go to the centre, never NaN
	View Bad = V; Bad.RadiusM = 0.0;
	const P2 Q = WorldToMap(Bad, 10.0, 10.0);
	HTS_CHECK(std::isfinite(Q.X) && std::isfinite(Q.Y));
	Bad = V; Bad.HeadingDeg = Nan;
	const P2 Q2 = WorldToMap(Bad, 10.0, 10.0);
	HTS_CHECK(std::isfinite(Q2.X) && std::isfinite(Q2.Y));
}

// ---- zoom -------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(MiniMap_Zoom_Widens_With_Speed_150_To_600_Metres)
{
	HTS_CHECK_NEAR(ZoomRadiusM(0.0), 150.0, 1e-9);
	HTS_CHECK_NEAR(ZoomRadiusM(kKmh60), 600.0, 1e-6);
	HTS_CHECK_NEAR(ZoomRadiusM(-kKmh60), 600.0, 1e-6);                              // reversing zooms like driving forward
	const double Mid = ZoomRadiusM(30.0 / 3.6);
	HTS_CHECK(Mid > 150.0 && Mid < 600.0);
	double Prev = 0.0;
	for (int I = 0; I <= 400; ++I) { const double R = ZoomRadiusM(I * 0.1); HTS_CHECK(R >= Prev - 1e-12); Prev = R; }
	HTS_CHECK_NEAR(ZoomRadiusM(80.0), 600.0, 1e-9);                                  // faster than 60 km/h: it stops widening (a map of the whole sky is no map)
	HTS_CHECK_NEAR(ZoomRadiusM(Nan), 150.0, 1e-9);
	HTS_CHECK_NEAR(ZoomRadiusM(Inf), 600.0, 1e-9);
}

HTS_TEST(MiniMap_Zoom_Filter_Is_Smooth_Critically_Damped_And_Frame_Rate_Independent)
{
	ZoomFilter F;
	F.Reset(150.0);
	double Prev = 150.0;
	for (int I = 0; I < 600; ++I)
	{
		const double V = F.Update(600.0, 1.0 / 60.0);
		HTS_CHECK(V >= Prev - 1e-9 && V <= 600.0 + 1e-9);                            // widens monotonically, never past the target
		HTS_CHECK(V - Prev < 25.0);                                                  // no jump
		Prev = V;
	}
	HTS_CHECK_NEAR(Prev, 600.0, 1.0);
	auto Run = [](int N) { ZoomFilter G; G.Reset(150.0); double V = 0.0; for (int I = 0; I < N; ++I) V = G.Update(600.0, 1.0 / N); return V; };       // one second in N steps
	HTS_CHECK_NEAR(Run(30), Run(144), 0.5);
	HTS_CHECK_NEAR(Run(60), Run(10), 1.0);
	// bad input never explodes
	ZoomFilter B; B.Reset(150.0);
	for (double Dt : { Nan, -1.0, 0.0, 1e9, Inf }) { const double V = B.Update(300.0, Dt); HTS_CHECK(std::isfinite(V) && V >= 150.0 - 1e-9 && V <= 300.0 + 1e-9); }
	HTS_CHECK(std::isfinite(B.Update(Nan, 0.016)));
}

// ---- clipping ---------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(MiniMap_Clip_To_The_Round_Map)
{
	P2 A, B;
	// inside: unchanged
	HTS_CHECK(ClipToCircle(P2{ 190, 290 }, P2{ 210, 310 }, 200, 300, 100, A, B));
	HTS_CHECK_NEAR(A.X, 190, 1e-9); HTS_CHECK_NEAR(B.Y, 310, 1e-9);
	// outside, not crossing: nothing
	HTS_CHECK(!ClipToCircle(P2{ 0, 0 }, P2{ 50, 10 }, 200, 300, 100, A, B));
	HTS_CHECK(!ClipToCircle(P2{ 400, 100 }, P2{ 500, 120 }, 200, 300, 100, A, B));
	// crossing through the middle: both ends cut at the ring
	HTS_CHECK(ClipToCircle(P2{ 0, 300 }, P2{ 400, 300 }, 200, 300, 100, A, B));
	HTS_CHECK_NEAR(A.X, 100, 1e-9); HTS_CHECK_NEAR(B.X, 300, 1e-9);
	HTS_CHECK_NEAR(A.Y, 300, 1e-9); HTS_CHECK_NEAR(B.Y, 300, 1e-9);
	// one end inside: the other is cut
	HTS_CHECK(ClipToCircle(P2{ 200, 300 }, P2{ 500, 300 }, 200, 300, 100, A, B));
	HTS_CHECK_NEAR(A.X, 200, 1e-9); HTS_CHECK_NEAR(B.X, 300, 1e-9);
	// the reverse direction gives the same cut, in the order given
	HTS_CHECK(ClipToCircle(P2{ 500, 300 }, P2{ 200, 300 }, 200, 300, 100, A, B));
	HTS_CHECK_NEAR(A.X, 300, 1e-9); HTS_CHECK_NEAR(B.X, 200, 1e-9);
	// a chord: both ends on the ring
	HTS_CHECK(ClipToCircle(P2{ 100, 200 }, P2{ 300, 200 }, 200, 300, 100, A, B));
	HTS_CHECK_NEAR(A.X, 200, 1e-6);                                                    // tangent at the top: a single point, kept
	// a zero-length segment inside / outside
	HTS_CHECK(ClipToCircle(P2{ 200, 300 }, P2{ 200, 300 }, 200, 300, 100, A, B));
	HTS_CHECK(!ClipToCircle(P2{ 0, 0 }, P2{ 0, 0 }, 200, 300, 100, A, B));
	// every clipped end is inside the circle (within rounding), random segments
	std::mt19937 Rng(3);
	std::uniform_real_distribution<double> U(-300.0, 700.0);
	int Kept = 0;
	for (int I = 0; I < 5000; ++I)
	{
		const P2 P{ U(Rng), U(Rng) }, Q{ U(Rng), U(Rng) };
		if (!ClipToCircle(P, Q, 200, 300, 100, A, B)) continue;
		++Kept;
		for (const P2& E : { A, B }) HTS_CHECK(std::sqrt((E.X - 200) * (E.X - 200) + (E.Y - 300) * (E.Y - 300)) <= 100.0 + 1e-6);
	}
	HTS_CHECK(Kept > 100);
	// bad numbers: no segment
	HTS_CHECK(!ClipToCircle(P2{ Nan, 0 }, P2{ 1, 1 }, 200, 300, 100, A, B));
	HTS_CHECK(!ClipToCircle(P2{ 0, 0 }, P2{ 1, 1 }, 200, 300, 0, A, B));
	HTS_CHECK(!ClipToCircle(P2{ 0, 0 }, P2{ Inf, 1 }, 200, 300, 100, A, B));
}

HTS_TEST(MiniMap_North_Marker_And_Edge_Arrow)
{
	// heading +X: the world's +Y (north in the game's map) is on the right of the screen
	const View V = MakeView(0, 0, 0.0);
	const P2 N = NorthMarker(V, 100.0);
	HTS_CHECK_NEAR(N.X, 300.0, 1e-9); HTS_CHECK_NEAR(N.Y, 300.0, 1e-9);
	// heading +Y: north is straight ahead, the top of the ring
	const P2 N2 = NorthMarker(MakeView(0, 0, 90.0), 100.0);
	HTS_CHECK_NEAR(N2.X, 200.0, 1e-9); HTS_CHECK_NEAR(N2.Y, 200.0, 1e-9);
	// heading -Y: south is ahead, north is at the bottom
	const P2 N3 = NorthMarker(MakeView(0, 0, -90.0), 100.0);
	HTS_CHECK_NEAR(N3.X, 200.0, 1e-9); HTS_CHECK_NEAR(N3.Y, 400.0, 1e-9);
	// the marker is always on the ring
	for (int H = -180; H <= 180; H += 15)
	{
		const P2 M = NorthMarker(MakeView(5, 5, H), 90.0);
		HTS_CHECK_NEAR(std::sqrt((M.X - 200) * (M.X - 200) + (M.Y - 300) * (M.Y - 300)), 90.0, 1e-9);
	}
	// a destination inside the map is where it is, outside it sits on the ring in its direction
	bool bInside = false;
	P2 D = EdgePoint(V, 50.0, 0.0, 90.0, bInside);
	HTS_CHECK(bInside); HTS_CHECK_NEAR(D.Y, 250.0, 1e-9);
	D = EdgePoint(V, 1000.0, 0.0, 90.0, bInside);                                     // 1 km ahead
	HTS_CHECK(!bInside); HTS_CHECK_NEAR(D.X, 200.0, 1e-9); HTS_CHECK_NEAR(D.Y, 210.0, 1e-9);
	D = EdgePoint(V, 0.0, 5000.0, 90.0, bInside);                                     // 5 km to the right
	HTS_CHECK(!bInside); HTS_CHECK_NEAR(D.X, 290.0, 1e-9); HTS_CHECK_NEAR(D.Y, 300.0, 1e-9);
	D = EdgePoint(V, Nan, 0.0, 90.0, bInside);
	HTS_CHECK(std::isfinite(D.X) && std::isfinite(D.Y));
}

// ---- the key ---------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(MiniMap_Key_Tap_Toggles_Hold_Shows_The_Big_Map)
{
	MapKey K;
	HTS_CHECK(K.bVisible && !K.bBig);                                                  // visible from the start
	// a tap of 0.1 s: hides it on release
	K.Update(true, 0.05); K.Update(true, 0.05); HTS_CHECK(K.bVisible && !K.bBig);
	K.Update(false, 0.016);
	HTS_CHECK(!K.bVisible && !K.bBig);
	// another tap: shows it again
	K.Update(true, 0.05); K.Update(false, 0.016);
	HTS_CHECK(K.bVisible);
	// a hold of 0.6 s: the big map while the key is down, then back to the mini map, and the visibility does not toggle
	for (int I = 0; I < 40; ++I) K.Update(true, 0.016);
	HTS_CHECK(K.bBig);
	K.Update(false, 0.016);
	HTS_CHECK(!K.bBig && K.bVisible);
	// a hold while the map is hidden still shows the big map (and it goes away on release)
	K.Update(true, 0.05); K.Update(false, 0.016);
	HTS_CHECK(!K.bVisible);
	for (int I = 0; I < 40; ++I) K.Update(true, 0.016);
	HTS_CHECK(K.bBig);
	K.Update(false, 0.016);
	HTS_CHECK(!K.bBig && !K.bVisible);
	// bad frame times never toggle or crash
	MapKey B;
	for (double Dt : { Nan, -1.0, 0.0, 1e9, Inf }) { B.Update(true, Dt); B.Update(false, Dt); }
	HTS_CHECK(std::isfinite(B.HeldS));
}

// ---- the road file ------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace
{
	Road MakeRoad(int Cls, int FromJ, int ToJ, std::initializer_list<std::pair<double, double>> Pts)
	{
		Road R;
		R.Cls = static_cast<uint8_t>(Cls); R.WidthM = 7; R.FromJ = FromJ; R.ToJ = ToJ;
		double Len = 0.0, Px = 0.0, Py = 0.0; bool bFirst = true;
		for (const auto& P : Pts)
		{
			R.X.push_back(static_cast<float>(P.first)); R.Y.push_back(static_cast<float>(P.second));
			if (!bFirst) Len += std::sqrt((P.first - Px) * (P.first - Px) + (P.second - Py) * (P.second - Py));
			Px = P.first; Py = P.second; bFirst = false;
		}
		R.LengthM = static_cast<float>(Len);
		return R;
	}

	Data Triangle()
	{
		// J0 --R0-- J1 --R1-- J2, and a longer way round R2 from J0 to J2 over (100, 100)
		Data D;
		D.Roads.push_back(MakeRoad(1, 0, 1, { { 0, 0 }, { 50, 0 }, { 100, 0 } }));
		D.Roads.push_back(MakeRoad(1, 1, 2, { { 100, 0 }, { 150, 0 }, { 200, 0 } }));
		D.Roads.push_back(MakeRoad(2, 0, 2, { { 0, 0 }, { 100, 100 }, { 200, 0 } }));
		D.Roads.push_back(MakeRoad(3, 5, 6, { { 5000, 5000 }, { 5100, 5000 } }));                     // an island
		D.BuildIndex();
		return D;
	}
}

HTS_TEST(MiniMap_Road_File_Round_Trips)
{
	const Data D = Triangle();
	const std::string Bytes = Serialize(D);
	HTS_CHECK(Bytes.size() > 16);
	Data E;
	std::string Err;
	HTS_REQUIRE(Parse(reinterpret_cast<const unsigned char*>(Bytes.data()), Bytes.size(), E, Err));
	HTS_REQUIRE(E.Roads.size() == D.Roads.size());
	for (size_t I = 0; I < D.Roads.size(); ++I)
	{
		HTS_CHECK_EQ(E.Roads[I].Cls, D.Roads[I].Cls);
		HTS_CHECK_EQ(E.Roads[I].FromJ, D.Roads[I].FromJ);
		HTS_CHECK_EQ(E.Roads[I].ToJ, D.Roads[I].ToJ);
		HTS_CHECK(E.Roads[I].X == D.Roads[I].X && E.Roads[I].Y == D.Roads[I].Y);
		HTS_CHECK_NEAR(E.Roads[I].LengthM, D.Roads[I].LengthM, 1e-3);
	}
	HTS_CHECK_EQ(Serialize(E), Bytes);                                                  // and again
}

HTS_TEST(MiniMap_Road_File_Damaged_Files_Fail_Cleanly)
{
	const std::string Bytes = Serialize(Triangle());
	Data E; std::string Err;
	auto P = [&](const std::string& S) { return Parse(reinterpret_cast<const unsigned char*>(S.data()), S.size(), E, Err); };
	HTS_CHECK(!P(std::string()));                                                         // empty
	HTS_CHECK(!P(Bytes.substr(0, 3)));                                                    // shorter than the header
	HTS_CHECK(!P(Bytes.substr(0, Bytes.size() - 1)));                                     // one byte short
	for (size_t Cut = 0; Cut < Bytes.size(); Cut += 7) HTS_CHECK(!P(Bytes.substr(0, Cut)) || Cut == Bytes.size());   // every truncation: no crash, no accept
	std::string Bad = Bytes; Bad[0] = 'X';
	HTS_CHECK(!P(Bad));                                                                   // wrong magic
	Bad = Bytes; Bad[4] = static_cast<char>(0xFF); Bad[5] = static_cast<char>(0xFF); Bad[6] = static_cast<char>(0xFF); Bad[7] = static_cast<char>(0x7F);
	HTS_CHECK(!P(Bad));                                                                   // an absurd road count: refused before anything is allocated for it
	Bad = Bytes + "x";
	HTS_CHECK(!P(Bad));                                                                   // trailing bytes: not our file
	// random garbage of any length never crashes
	std::mt19937 Rng(11);
	for (int I = 0; I < 300; ++I)
	{
		std::string G(Rng() % 400, '\0');
		for (char& C : G) C = static_cast<char>(Rng());
		HTS_CHECK(!P(G));
	}
	// a file with a NaN coordinate is refused
	Data N = Triangle(); N.Roads[0].X[1] = static_cast<float>(Nan);
	const std::string NB = Serialize(N);
	HTS_CHECK(!P(NB));
}

HTS_TEST(MiniMap_Query_Finds_Exactly_The_Roads_Near_A_Point)
{
	std::mt19937 Rng(5);
	std::uniform_real_distribution<double> U(0.0, 5000.0), L(-300.0, 300.0);
	Data D;
	for (int I = 0; I < 400; ++I)
	{
		const double X = U(Rng), Y = U(Rng);
		D.Roads.push_back(MakeRoad(1, I, I + 1, { { X, Y }, { X + L(Rng), Y + L(Rng) }, { X + L(Rng), Y + L(Rng) } }));
	}
	D.BuildIndex();
	for (int Trial = 0; Trial < 60; ++Trial)
	{
		const double Cx = U(Rng), Cy = U(Rng), R = 150.0 + Trial * 10.0;
		std::vector<int> Got;
		D.Query(Cx, Cy, R, Got);
		std::sort(Got.begin(), Got.end());
		HTS_CHECK(std::adjacent_find(Got.begin(), Got.end()) == Got.end());                      // no road twice
		// every road with a point inside the circle must be in the answer (the answer may contain more: a road whose cell touches the circle)
		for (size_t I = 0; I < D.Roads.size(); ++I)
		{
			bool bNear = false;
			for (size_t K = 0; K < D.Roads[I].X.size(); ++K)
			{
				const double Dx = D.Roads[I].X[K] - Cx, Dy = D.Roads[I].Y[K] - Cy;
				if (Dx * Dx + Dy * Dy <= R * R) bNear = true;
			}
			if (bNear) HTS_CHECK(std::binary_search(Got.begin(), Got.end(), static_cast<int>(I)));
		}
		// and nothing far away comes back (more than a cell plus the road's reach from the circle)
		for (int Idx : Got)
		{
			double Best = 1e18;
			for (size_t K = 0; K < D.Roads[Idx].X.size(); ++K) Best = std::fmin(Best, std::hypot(D.Roads[Idx].X[K] - Cx, D.Roads[Idx].Y[K] - Cy));
			HTS_CHECK(Best < R + 2.0 * Data::CellM + 700.0);
		}
	}
	std::vector<int> None;
	D.Query(Nan, 0.0, 100.0, None); HTS_CHECK(None.empty());
	D.Query(0.0, 0.0, Nan, None); HTS_CHECK(None.empty());
	D.Query(0.0, 0.0, -5.0, None); HTS_CHECK(None.empty());
	D.Query(1e12, 1e12, 100.0, None); HTS_CHECK(None.empty());
	D.Query(0.0, 0.0, 1e12, None); HTS_CHECK(None.size() <= D.Roads.size());                      // an absurd radius is capped, not a loop over 10^24 cells
}

HTS_TEST(MiniMap_Simplifier_Keeps_The_Shape_Within_The_Tolerance)
{
	// a hairpin sampled every 2.5 m: the simplified line stays within 1.5 m of it and keeps the corner
	std::vector<P2> Pts;
	for (int I = 0; I <= 40; ++I) Pts.push_back(P2{ 2.5 * I, 0.0 });                      // straight 100 m
	for (int I = 1; I <= 20; ++I) { const double A = 3.14159265 * I / 20.0; Pts.push_back(P2{ 100.0 + 15.0 * std::sin(A), 15.0 - 15.0 * std::cos(A) }); }   // a half circle of radius 15 m
	for (int I = 1; I <= 40; ++I) Pts.push_back(P2{ 100.0 - 2.5 * I, 30.0 });             // straight back
	const std::vector<size_t> Keep = Simplify(Pts, 1.5);
	HTS_REQUIRE(Keep.size() >= 2);
	HTS_CHECK_EQ(Keep.front(), static_cast<size_t>(0));
	HTS_CHECK_EQ(Keep.back(), Pts.size() - 1);
	HTS_CHECK(Keep.size() < Pts.size() / 2);                                               // it actually thins out
	for (size_t I = 1; I < Keep.size(); ++I) HTS_CHECK(Keep[I] > Keep[I - 1]);
	// every dropped point is within the tolerance of the simplified line
	for (size_t I = 0; I < Pts.size(); ++I)
	{
		double Best = 1e18;
		for (size_t K = 0; K + 1 < Keep.size(); ++K)
		{
			const P2& A = Pts[Keep[K]]; const P2& B = Pts[Keep[K + 1]];
			const double Dx = B.X - A.X, Dy = B.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
			double T = L2 > 0 ? ((Pts[I].X - A.X) * Dx + (Pts[I].Y - A.Y) * Dy) / L2 : 0.0;
			T = std::fmax(0.0, std::fmin(1.0, T));
			Best = std::fmin(Best, std::hypot(Pts[I].X - (A.X + T * Dx), Pts[I].Y - (A.Y + T * Dy)));
		}
		HTS_CHECK(Best <= 1.5 + 1e-9);
	}
	// degenerate inputs
	HTS_CHECK(Simplify({}, 1.0).empty());
	HTS_CHECK_EQ(Simplify({ P2{ 1, 1 } }, 1.0).size(), static_cast<size_t>(1));
	HTS_CHECK_EQ(Simplify({ P2{ 1, 1 }, P2{ 1, 1 } }, 1.0).size(), static_cast<size_t>(2));          // the end points stay
	HTS_CHECK(Simplify(Pts, 0.0).size() >= 22 && Simplify(Pts, 0.0).size() <= Pts.size());        // tolerance 0: every point that bends the line stays, collinear ones may go
	std::vector<P2> Line;
	for (int I = 0; I < 100000; ++I) Line.push_back(P2{ I * 1.0, 0.0 });
	HTS_CHECK_EQ(Simplify(Line, 1.0).size(), static_cast<size_t>(2));                                   // a long straight line is its two ends (and no stack overflow)
}

HTS_TEST(MiniMap_Class_Limit_Drops_Minor_Roads_When_Zoomed_Out)
{
	HTS_CHECK(ClassLimitForRadius(150.0) >= ClassLimitForRadius(600.0));
	HTS_CHECK(ClassLimitForRadius(150.0) >= 6);                                              // zoomed in: everything
	HTS_CHECK(ClassLimitForRadius(600.0) < ClassLimitForRadius(150.0));
	HTS_CHECK(ClassLimitForRadius(Nan) == ClassLimitForRadius(150.0));
	int Prev = 99;
	for (int R = 100; R <= 1500; R += 50) { const int C = ClassLimitForRadius(R); HTS_CHECK(C <= Prev); Prev = C; }
}

// ---- the route of a job ------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(MiniMap_Route_Takes_The_Shortest_Way_Over_The_Roads)
{
	const Data D = Triangle();
	const RouteResult R = FindRoute(D, P2{ 10, 2 }, P2{ 190, -5 }, 250.0);
	HTS_REQUIRE(R.bOk);
	HTS_CHECK(R.Pts.size() >= 5);
	HTS_CHECK_NEAR(R.LengthM, 180.0, 1.0);                                                    // along R0 and R1, not over the 283 m way round
	HTS_CHECK_NEAR(R.Pts.front().X, 10.0, 1e-6); HTS_CHECK_NEAR(R.Pts.front().Y, 0.0, 1e-6);   // starts on the road under the truck
	HTS_CHECK_NEAR(R.Pts.back().X, 190.0, 1e-6); HTS_CHECK_NEAR(R.Pts.back().Y, 0.0, 1e-6);
	for (size_t I = 1; I < R.Pts.size(); ++I) HTS_CHECK(std::hypot(R.Pts[I].X - R.Pts[I - 1].X, R.Pts[I].Y - R.Pts[I - 1].Y) < 120.0);      // continuous
	// the other way round gives the same length
	const RouteResult B = FindRoute(D, P2{ 190, -5 }, P2{ 10, 2 }, 250.0);
	HTS_REQUIRE(B.bOk);
	HTS_CHECK_NEAR(B.LengthM, R.LengthM, 1e-6);
	// on one road: the stretch between the two points
	const RouteResult S = FindRoute(D, P2{ 20, 3 }, P2{ 80, -3 }, 250.0);
	HTS_REQUIRE(S.bOk);
	HTS_CHECK_NEAR(S.LengthM, 60.0, 1.0);
	// from the middle of R2 (the long way) to J1: it takes R2's end, then R1 backwards
	const RouteResult M = FindRoute(D, P2{ 150, 50 }, P2{ 100, 0 }, 250.0);
	HTS_REQUIRE(M.bOk);
	HTS_CHECK(M.LengthM > 70.0 && M.LengthM < 200.0);
}

HTS_TEST(MiniMap_Route_Refuses_What_It_Cannot_Do)
{
	const Data D = Triangle();
	HTS_CHECK(!FindRoute(D, P2{ 10, 5 }, P2{ 5050, 5000 }, 250.0).bOk);                        // another component
	HTS_CHECK(!FindRoute(D, P2{ 10, 5000 }, P2{ 190, 0 }, 250.0).bOk);                         // the start is not near a road
	HTS_CHECK(!FindRoute(D, P2{ 10, 0 }, P2{ 190, 3000 }, 250.0).bOk);
	HTS_CHECK(!FindRoute(D, P2{ Nan, 0 }, P2{ 190, 0 }, 250.0).bOk);
	HTS_CHECK(!FindRoute(D, P2{ 10, 0 }, P2{ 190, 0 }, Nan).bOk);
	HTS_CHECK(!FindRoute(Data(), P2{ 10, 0 }, P2{ 190, 0 }, 250.0).bOk);                       // an empty map
	// start == end: a route of length 0, still ok (the truck is at the destination)
	const RouteResult Z = FindRoute(D, P2{ 50, 0 }, P2{ 50, 0 }, 250.0);
	HTS_CHECK(Z.bOk && Z.LengthM < 1e-6);
}

HTS_TEST(MiniMap_Route_On_A_Larger_Grid_Is_Fast_And_Connected)
{
	// 60 x 60 junctions, 100 m apart: 7080 roads; a corner to corner route is 11,800 m
	Data D;
	const int N = 60;
	auto Id = [&](int X, int Y) { return Y * N + X; };
	for (int Y = 0; Y < N; ++Y) for (int X = 0; X < N; ++X)
	{
		if (X + 1 < N) D.Roads.push_back(MakeRoad(1, Id(X, Y), Id(X + 1, Y), { { X * 100.0, Y * 100.0 }, { X * 100.0 + 100.0, Y * 100.0 } }));
		if (Y + 1 < N) D.Roads.push_back(MakeRoad(1, Id(X, Y), Id(X, Y + 1), { { X * 100.0, Y * 100.0 }, { X * 100.0, Y * 100.0 + 100.0 } }));
	}
	D.BuildIndex();
	const RouteResult R = FindRoute(D, P2{ 2, 1 }, P2{ 5898, 5899 }, 250.0);
	HTS_REQUIRE(R.bOk);
	HTS_CHECK_NEAR(R.LengthM, 5896.0 + 5900.0, 3.0);                                         // Manhattan distance between the two snapped points
	HTS_CHECK(R.Pts.size() > 100);
}

// ---- the real file (skipped when it has not been built: run_minimap_build.bat) ----------------------------------------------------------------------------------------------------------

#include <chrono>
#include <fstream>
#include <iterator>

HTS_TEST(MiniMap_The_Real_Road_File_Loads_Queries_And_Routes_The_Hero_Road)
{
	std::string Path = __FILE__;
	Path = Path.substr(0, Path.find_last_of("/\\")) + "/../../Data/Map/minimap_roads.bin";
	std::ifstream In(Path, std::ios::binary);
	if (!In) { std::printf("    (no %s: skipped)\n", Path.c_str()); return; }
	const std::string Bytes((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Data D; std::string Err;
	const auto T0 = std::chrono::steady_clock::now();
	HTS_REQUIRE(Parse(reinterpret_cast<const unsigned char*>(Bytes.data()), Bytes.size(), D, Err));
	const double LoadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
	std::printf("    %zu roads, %.1f MB, loaded and indexed in %.0f ms\n", D.Roads.size(), Bytes.size() / 1048576.0, LoadMs);
	HTS_CHECK(D.Roads.size() > 20000);
	HTS_CHECK(Bytes.size() < 8u * 1048576u);                                              // small enough to commit
	// the hero road start (Kathgodam): roads of several classes round it, quickly
	std::vector<int> Near;
	const auto T1 = std::chrono::steady_clock::now();
	for (int I = 0; I < 100; ++I) D.Query(1237.17, 4006.02, 450.0, Near);
	const double QueryMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T1).count() / 100.0;
	std::printf("    query of a 450 m circle: %zu roads, %.3f ms\n", Near.size(), QueryMs);
	HTS_CHECK(Near.size() >= 3);
	HTS_CHECK(QueryMs < 1.0);
	// the route of the hero road (the autopilot route is 1,259 m from (1237, 4006) to (796, 3255)): about that long, found in a blink
	const auto T2 = std::chrono::steady_clock::now();
	const RouteResult R = FindRoute(D, P2{ 1237.17, 4006.02 }, P2{ 796.28, 3254.60 }, 250.0);
	const double RouteMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T2).count();
	std::printf("    hero route: ok %d, %.0f m, %zu points, %.1f ms\n", R.bOk ? 1 : 0, R.LengthM, R.Pts.size(), RouteMs);
	HTS_REQUIRE(R.bOk);
	HTS_CHECK(R.LengthM > 900.0 && R.LengthM < 1700.0);
	HTS_CHECK(RouteMs < 500.0);
}

HTS_TEST(MiniMap_Key_Presses_Behind_A_Front_End_Screen_Are_Dropped)
{
	// a screen of the front end over the drive (the world map, the pause menu) owns the keys: the HUD cancels the map key, so a Tab that is down or released behind it changes nothing
	MapKey K;
	K.Update(true, 0.05);                                           // Tab goes down just before the menu opens
	K.Cancel();                                                     // the menu is up: the HUD does not read keys
	K.Update(false, 0.016);                                         // released afterwards: it is not a tap
	HTS_CHECK(K.bVisible && !K.bBig);
	// a hold that was showing the big map: gone at once, nothing toggled
	for (int I = 0; I < 40; ++I) K.Update(true, 0.016);
	HTS_CHECK(K.bBig);
	K.Cancel();
	HTS_CHECK(!K.bBig && K.bVisible);
	K.Update(false, 0.016);
	HTS_CHECK(K.bVisible && !K.bBig);
	// cancelling is idempotent and a real tap afterwards still works
	K.Cancel(); K.Cancel();
	K.Update(true, 0.05); K.Update(false, 0.016);
	HTS_CHECK(!K.bVisible);
}

// ---- the file of each map (the 1:1 corridor has its own; head approval 30 Oct 2026): picked by the loaded map's name, never a path from it
HTS_TEST(MiniMap_The_Road_File_Of_A_Map_Is_Picked_By_Its_Name)
{
	HTS_CHECK(FileForMap("Kumaon") == "minimap_roads.bin");                                  // the Kumaon file keeps its name
	HTS_CHECK(FileForMap("AlmoraRanikhet") == "minimap_roads_AlmoraRanikhet.bin");
	HTS_CHECK(FileForMap("Corridor_2").size() > 0);
	HTS_CHECK(FileForMap("").empty());                                                        // no name: no minimap (the HUD logs it)
	HTS_CHECK(FileForMap("../Kumaon").empty());                                               // a name never becomes a path
	HTS_CHECK(FileForMap("a b").empty());
	HTS_CHECK(FileForMap(std::string(65, 'A')).empty());
}

HTS_TEST(MiniMap_The_Corridor_Road_File_Reads_With_The_Game_Reader)
{
	// written by the WorldGen plugin (-Task=CorridorBuild -Roads, HtsCorridorRoads::MinimapBytes): the same layout, read here by the game's own Parse
	std::string Path = __FILE__;
	Path = Path.substr(0, Path.find_last_of("/\\")) + "/../../Data/Map/" + FileForMap("AlmoraRanikhet");
	std::ifstream In(Path, std::ios::binary);
	if (!In) { std::printf("    (no %s: skipped)\n", Path.c_str()); return; }
	const std::string Bytes((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	Data D; std::string Err;
	HTS_REQUIRE(Parse(reinterpret_cast<const unsigned char*>(Bytes.data()), Bytes.size(), D, Err));
	std::printf("    %zu corridor roads, %.2f MB\n", D.Roads.size(), Bytes.size() / 1048576.0);
	HTS_CHECK(D.Roads.size() > 100);
	std::vector<int> Near;
	D.Query(10733.2, 4678.5, 100.0, Near);                                                     // the route start of the corridor (world metres: x east, y south)
	HTS_CHECK(!Near.empty());
	int MaxCls = 0;
	for (const Road& R : D.Roads) MaxCls = std::max<int>(MaxCls, R.Cls);
	HTS_CHECK(MaxCls <= 5);
}

HTS_TEST(MiniMap_Remaining_Distance_Follows_The_Road_Not_The_Straight_Line)
{
	const std::vector<P2> Pts{ { 0, 0 }, { 100, 0 }, { 100, 100 }, { 0, 100 } };      // a U: 300 m by road, 100 m straight
	HTS_CHECK(std::fabs(RemainingM(Pts, 0, 0) - 300.0) < 1e-9);
	HTS_CHECK(std::fabs(RemainingM(Pts, 100, 50) - 150.0) < 1e-9);
	HTS_CHECK(std::fabs(RemainingM(Pts, 50, -10) - 260.0) < 1e-9);                              // 10 m beside the road: the way back to it counts
	HTS_CHECK(std::fabs(RemainingM(Pts, 0, 100)) < 1e-9);
	HTS_CHECK(RemainingM({}, 0, 0) < 0.0);
	HTS_CHECK(std::fabs(RemainingM({ { 3, 4 } }, 0, 0) - 5.0) < 1e-9);
	HTS_CHECK(RemainingM(Pts, std::nan(""), 0) < 0.0);
	HTS_CHECK(std::fabs(RemainingM({ { 0, 0 }, { 0, 0 }, { 10, 0 } }, 0, 0) - 10.0) < 1e-9);    // a doubled point
}
