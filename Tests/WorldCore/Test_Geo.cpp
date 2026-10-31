#include "HtsTest.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

#include "World/Core/HtsWorldGeo.h"

using namespace HtsWorld;

namespace
{
	double TriCross(const Vec2& A, const Vec2& B, const Vec2& C)
	{
		return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
	}

	/** Area covered by the triangles; counts the triangles that are not counter-clockwise in Bad. */
	double TriangleArea(const std::vector<Vec2>& Ring, const std::vector<uint32_t>& Tri, int& Bad)
	{
		double A = 0.0;
		Bad = 0;
		for (size_t I = 0; I + 2 < Tri.size(); I += 3)
		{
			const double C = TriCross(Ring[Tri[I]], Ring[Tri[I + 1]], Ring[Tri[I + 2]]);
			if (!(C > 0.0)) ++Bad;
			A += 0.5 * C;
		}
		return A;
	}

	std::vector<Vec2> Square() { return { Vec2(0, 0), Vec2(10, 0), Vec2(10, 10), Vec2(0, 10) }; }
	std::vector<Vec2> LShape() { return { Vec2(0, 0), Vec2(10, 0), Vec2(10, 4), Vec2(4, 4), Vec2(4, 10), Vec2(0, 10) }; }
}

/** R1 (31 Oct 2026): the region square's half extent is a real distance of the frame (world_map.json half_extent_m), the same at 1:1 and 1:19: 154,432 m north of 29.95 N is
 *  31.346639 N (110,574 m per degree), east of 79.3 E at that latitude 80.901087 E; Contains answers in game metres (real metres over HScale). */
HTS_TEST(Geo_RegionFrameHalfExtent)
{
	const RegionFrame One{ 29.95, 79.3, 1.0, 1.0, 154432.0 };
	const std::array<LatLon, 4> C = One.Corners();
	HTS_CHECK_NEAR(C[1].Lat, 31.346639, 2e-6);
	HTS_CHECK_NEAR(C[1].Lon, 80.901087, 2e-6);
	HTS_CHECK_NEAR(C[2].Lat, 28.553361, 2e-6);
	HTS_CHECK_NEAR(C[0].Lon, 77.698913, 2e-6);
	HTS_CHECK(One.Contains(154432.0, -154432.0));
	HTS_CHECK(!One.Contains(154433.0, 0.0));
	const RegionFrame Old{ 29.95, 79.3, 19.0, 10.0, 154432.0 };
	const std::array<LatLon, 4> D = Old.Corners();
	for (size_t K = 0; K < 4; ++K) { HTS_CHECK_NEAR(D[K].Lat, C[K].Lat, 1e-9); HTS_CHECK_NEAR(D[K].Lon, C[K].Lon, 1e-9); }
	HTS_CHECK(Old.Contains(8128.0, 8128.0));
	HTS_CHECK(!Old.Contains(8129.0, 0.0));
	const RegionFrame Small{ 29.95, 79.3, 1.0, 1.0, 16256.0 };      // a region of one tile
	HTS_CHECK_NEAR(Small.Corners()[1].Lat, 29.95 + 16256.0 / 110574.0, 1e-9);
}

HTS_TEST(Geo_LccOriginIsZeroAndNorthIsUp)
{
	const Lcc P;
	const Vec2 O = P.Forward(LatLon{ 24.0, 80.0 });
	HTS_CHECK_NEAR(O.X, 0.0, 1e-6);
	HTS_CHECK_NEAR(O.Y, 0.0, 1e-6);
	for (double Lat = 8.0; Lat <= 36.0; Lat += 4.0) HTS_CHECK_NEAR(P.Forward(LatLon{ Lat, 80.0 }).X, 0.0, 1e-6);   // the central meridian is a vertical line
	const Vec2 Delhi = P.Forward(LatLon{ 28.6139, 77.2090 });
	const Vec2 Chennai = P.Forward(LatLon{ 13.0827, 80.2707 });
	const Vec2 Kolkata = P.Forward(LatLon{ 22.5726, 88.3639 });
	HTS_CHECK(Delhi.Y > Chennai.Y);
	HTS_CHECK(Kolkata.X > Delhi.X);
	HTS_CHECK(Delhi.X < 0.0);
	// meridians converge towards the north: a degree of longitude is narrower at 35 N than at 10 N
	const double Wide = (P.Forward(LatLon{ 10.0, 81.0 }) - P.Forward(LatLon{ 10.0, 80.0 })).Size();
	const double Narrow = (P.Forward(LatLon{ 35.0, 81.0 }) - P.Forward(LatLon{ 35.0, 80.0 })).Size();
	HTS_CHECK(Narrow < Wide * 0.85);
}

HTS_TEST(Geo_LccRoundTrip)
{
	const Lcc P;
	for (double Lat = 5.0; Lat <= 40.0; Lat += 1.25)
		for (double Lon = 62.0; Lon <= 102.0; Lon += 1.25)
		{
			const LatLon Back = P.Inverse(P.Forward(LatLon{ Lat, Lon }));
			HTS_CHECK_NEAR(Back.Lat, Lat, 1e-9);
			HTS_CHECK_NEAR(Back.Lon, Lon, 1e-9);
		}
	const Lcc Tangent(30.0, 78.0, 30.0, 30.0);   // one standard parallel
	for (double Lat = 10.0; Lat <= 40.0; Lat += 3.0)
		for (double Lon = 70.0; Lon <= 90.0; Lon += 3.0)
		{
			const LatLon Back = Tangent.Inverse(Tangent.Forward(LatLon{ Lat, Lon }));
			HTS_CHECK_NEAR(Back.Lat, Lat, 1e-9);
			HTS_CHECK_NEAR(Back.Lon, Lon, 1e-9);
		}
}

HTS_TEST(Geo_LccScaleIsTrueOnTheStandardParallelsAndCloseElsewhere)
{
	const Lcc P;
	for (const double Lat : { 12.472955, 35.172805 })
	{
		const double Step = 0.001;
		const double Plane = (P.Forward(LatLon{ Lat, 80.0 + Step }) - P.Forward(LatLon{ Lat, 80.0 })).Size();
		const double Truth = EarthRadiusM * std::cos(ToRad(Lat)) * ToRad(Step);
		HTS_CHECK_NEAR(Plane / Truth, 1.0, 1e-4);
	}
	struct Pair { LatLon A, B; };
	const Pair Pairs[] = {
		{ { 28.6139, 77.2090 }, { 19.0760, 72.8777 } },   // Delhi - Mumbai
		{ { 28.6139, 77.2090 }, { 22.5726, 88.3639 } },   // Delhi - Kolkata
		{ { 13.0827, 80.2707 }, { 22.5726, 88.3639 } },   // Chennai - Kolkata
		{ { 34.1526, 77.5771 }, { 8.0883, 77.5385 } },    // Leh - Kanyakumari
		{ { 30.3165, 78.0322 }, { 29.2183, 79.5130 } },   // Dehradun - Haldwani
	};
	for (const Pair& Pr : Pairs)
	{
		const double Plane = (P.Forward(Pr.A) - P.Forward(Pr.B)).Size() / 1000.0;
		const double Truth = DistanceKm(Pr.A, Pr.B);
		HTS_CHECK_NEAR(Plane / Truth, 1.0, 0.03);
	}
}

HTS_TEST(Geo_DistanceKm)
{
	HTS_CHECK_NEAR(DistanceKm(LatLon{ 0, 0 }, LatLon{ 0, 1 }), EarthRadiusM * ToRad(1.0) / 1000.0, 1e-6);
	HTS_CHECK_NEAR(DistanceKm(LatLon{ 28.6139, 77.2090 }, LatLon{ 19.0760, 72.8777 }), 1148.0, 4.0);   // Delhi - Mumbai, about 1150 km as the crow flies
	HTS_CHECK_NEAR(DistanceKm(LatLon{ 10, 20 }, LatLon{ 10, 20 }), 0.0, 1e-9);
}

HTS_TEST(Geo_RegionFrameIsTheFormulaOfTheTask)
{
	// lat = 29.95 - y * 19 / 110574, lon = 79.3 + x * 19 / (111320 cos 29.95 deg)
	const RegionFrame F{ 29.95, 79.3, 19.0, 10.0 };
	for (const Vec2 P : { Vec2(0, 0), Vec2(1081.0, 4258.0), Vec2(-6436.0, -2133.0), Vec2(8128.0, 8128.0), Vec2(-8128.0, 8128.0) })
	{
		const double Lat = 29.95 - P.Y * 19.0 / 110574.0;
		const double Lon = 79.3 + P.X * 19.0 / (111320.0 * std::cos(29.95 * Pi / 180.0));
		const LatLon L = F.ToLatLon(P.X, P.Y);
		HTS_CHECK_NEAR(L.Lat, Lat, 1e-12);
		HTS_CHECK_NEAR(L.Lon, Lon, 1e-12);
	}
	HTS_CHECK_NEAR(F.AltitudeM(32.5), 325.0, 1e-9);
}

HTS_TEST(Geo_RegionFrameRoundTrip)
{
	std::mt19937_64 Rng(HtsTest::G.Seed);
	std::uniform_real_distribution<double> U(-8128.0, 8128.0);
	std::uniform_real_distribution<double> Lat(20.0, 36.0), Lon(70.0, 90.0);
	for (int I = 0; I < 2000 * HtsTest::G.Scale; ++I)
	{
		const RegionFrame F{ Lat(Rng), Lon(Rng), 19.0, 10.0 };
		const double X = U(Rng), Y = U(Rng);
		const Vec2 Back = F.ToGame(F.ToLatLon(X, Y));
		HTS_CHECK_NEAR(Back.X, X, 1e-6);
		HTS_CHECK_NEAR(Back.Y, Y, 1e-6);
	}
}

HTS_TEST(Geo_RegionCornersAreTheLandscapeSquare)
{
	const RegionFrame F{ 29.95, 79.3, 19.0, 10.0 };
	const std::array<LatLon, 4> C = F.Corners();
	// order: north-west, north-east, south-east, south-west
	HTS_CHECK(C[0].Lat > F.Lat0 && C[1].Lat > F.Lat0 && C[2].Lat < F.Lat0 && C[3].Lat < F.Lat0);
	HTS_CHECK(C[0].Lon < F.Lon0 && C[3].Lon < F.Lon0 && C[1].Lon > F.Lon0 && C[2].Lon > F.Lon0);
	HTS_CHECK_NEAR(C[0].Lat, C[1].Lat, 1e-12);
	HTS_CHECK_NEAR(C[0].Lon, C[3].Lon, 1e-12);
	// the square is 8129 vertices of 2 m = 16,256 game m = 308.9 real km on a side, centred on the centre
	HTS_CHECK_NEAR((C[0].Lat - C[3].Lat) * RegionFrame::MetresPerDegLat / 1000.0, 2.0 * 8128.0 * 19.0 / 1000.0, 1e-6);
	HTS_CHECK_NEAR((C[1].Lon - C[0].Lon) * F.MetresPerDegLon() / 1000.0, 308.864, 1e-3);
	HTS_CHECK_NEAR((C[0].Lat + C[3].Lat) / 2.0, F.Lat0, 1e-12);
	// the note of regions.json: 28.55-31.35 N for Uttarakhand
	HTS_CHECK_NEAR(C[3].Lat, 28.553, 1e-3);
	HTS_CHECK_NEAR(C[0].Lat, 31.347, 1e-3);
	HTS_CHECK(F.Contains(8128.0, -8128.0));
	HTS_CHECK(!F.Contains(8128.5, 0.0));
	HTS_CHECK(!F.Contains(0.0, -8129.0));
}

HTS_TEST(Geo_BearingOfYaw)
{
	HTS_CHECK_NEAR(BearingOfYaw(0.0), 90.0, 1e-9);     // +x is east
	HTS_CHECK_NEAR(BearingOfYaw(90.0), 180.0, 1e-9);   // +y is south
	HTS_CHECK_NEAR(BearingOfYaw(180.0), 270.0, 1e-9);
	HTS_CHECK_NEAR(BearingOfYaw(-90.0), 0.0, 1e-9);    // north
	HTS_CHECK_NEAR(BearingOfYaw(270.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(BearingOfYaw(-176.0), 274.0, 1e-9); // west, a little to the north
}

HTS_TEST(Geo_RingAreaAndInside)
{
	HTS_CHECK_NEAR(SignedArea(Square()), 100.0, 1e-12);
	std::vector<Vec2> Cw = Square();
	std::reverse(Cw.begin(), Cw.end());
	HTS_CHECK_NEAR(SignedArea(Cw), -100.0, 1e-12);
	HTS_CHECK_NEAR(SignedArea(LShape()), 64.0, 1e-12);
	std::vector<Vec2> Closed = LShape();
	Closed.push_back(Closed.front());
	HTS_CHECK_NEAR(SignedArea(Closed), 64.0, 1e-12);   // a repeated last point changes nothing

	HTS_CHECK(PointInRing(Square(), Vec2(2, 2)));
	HTS_CHECK(!PointInRing(Square(), Vec2(-1, 5)));
	HTS_CHECK(!PointInRing(Square(), Vec2(5, 11)));
	HTS_CHECK(PointInRing(LShape(), Vec2(2, 2)));
	HTS_CHECK(PointInRing(LShape(), Vec2(2, 8)));
	HTS_CHECK(PointInRing(LShape(), Vec2(8, 2)));
	HTS_CHECK(!PointInRing(LShape(), Vec2(8, 8)));     // in the notch
	HTS_CHECK(PointInRing(Cw, Vec2(5, 5)));            // the winding does not matter
	HTS_CHECK(!PointInRing(std::vector<Vec2>(), Vec2(0, 0)));
	HTS_CHECK(!PointInRing(std::vector<Vec2>{ Vec2(1, 1) }, Vec2(1, 1)));

	HTS_CHECK_NEAR(DistanceToRing(Square(), Vec2(5, -3)), 3.0, 1e-12);
	HTS_CHECK_NEAR(DistanceToRing(Square(), Vec2(5, 5)), 5.0, 1e-12);
	HTS_CHECK_NEAR(DistanceToRing(Square(), Vec2(13, 14)), 5.0, 1e-12);   // beyond a corner
	HTS_CHECK_NEAR(DistanceToRing(LShape(), Vec2(8, 8)), 4.0, 1e-12);
	HTS_CHECK(DistanceToRing(std::vector<Vec2>(), Vec2(0, 0)) > 1e200);
}

HTS_TEST(Geo_TriangulateSimpleShapes)
{
	int Bad = 0;
	std::vector<Vec2> R = Square();
	std::vector<uint32_t> T = Triangulate(R);
	HTS_CHECK_EQ(T.size(), size_t(6));
	HTS_CHECK_NEAR(TriangleArea(R, T, Bad), 100.0, 1e-9);
	HTS_CHECK_EQ(Bad, 0);

	R = LShape();
	T = Triangulate(R);
	HTS_CHECK_EQ(T.size(), size_t(12));
	HTS_CHECK_NEAR(TriangleArea(R, T, Bad), 64.0, 1e-9);
	HTS_CHECK_EQ(Bad, 0);

	R = Square();
	std::reverse(R.begin(), R.end());   // clockwise in, counter-clockwise triangles out
	T = Triangulate(R);
	HTS_CHECK_EQ(T.size(), size_t(6));
	HTS_CHECK_NEAR(TriangleArea(R, T, Bad), 100.0, 1e-9);
	HTS_CHECK_EQ(Bad, 0);

	R = LShape();
	R.push_back(R.front());   // a closed ring
	T = Triangulate(R);
	HTS_CHECK_EQ(T.size(), size_t(12));
	for (const uint32_t I : T) HTS_CHECK(I < 6);

	// extra corners on the edges: no area is lost, no triangle is upside down
	R = { Vec2(0, 0), Vec2(5, 0), Vec2(10, 0), Vec2(10, 5), Vec2(10, 10), Vec2(5, 10), Vec2(0, 10), Vec2(0, 5) };
	T = Triangulate(R);
	HTS_CHECK_NEAR(TriangleArea(R, T, Bad), 100.0, 1e-9);
	HTS_CHECK_EQ(Bad, 0);

	HTS_CHECK(Triangulate(std::vector<Vec2>()).empty());
	HTS_CHECK(Triangulate(std::vector<Vec2>{ Vec2(0, 0), Vec2(1, 1) }).empty());
	HTS_CHECK(Triangulate(std::vector<Vec2>{ Vec2(0, 0), Vec2(1, 1), Vec2(2, 2) }).empty());   // no area
	HTS_CHECK(Triangulate(std::vector<Vec2>{ Vec2(0, 0), Vec2(1, 1), Vec2(0, 0) }).empty());
}

HTS_TEST(Geo_TriangulateBowTieDoesNotHang)
{
	const std::vector<Vec2> Bow = { Vec2(0, 0), Vec2(10, 10), Vec2(10, 0), Vec2(0, 10) };
	const std::vector<uint32_t> T = Triangulate(Bow);
	HTS_CHECK(T.size() % 3 == 0);
}

HTS_TEST(Geo_TriangulateComb)
{
	for (const int Teeth : { 1, 3, 10, 60 })
	{
		const double K = Teeth;
		std::vector<Vec2> R = { Vec2(0, 0), Vec2(2 * K + 1, 0) };
		for (int I = Teeth; I >= 0; --I)
		{
			const double X = 2.0 * I;
			R.push_back(Vec2(X + 1, 3));
			R.push_back(Vec2(X, 3));
			if (I > 0)
			{
				R.push_back(Vec2(X, 1));
				R.push_back(Vec2(X - 1, 1));
			}
		}
		const double Area = (2 * K + 1) + 2 * (K + 1);
		HTS_CHECK_NEAR(SignedArea(R), Area, 1e-9);
		int Bad = 0;
		const std::vector<uint32_t> T = Triangulate(R);
		HTS_CHECK_NEAR(TriangleArea(R, T, Bad), Area, 1e-9);
		HTS_CHECK_EQ(Bad, 0);
	}
}

HTS_TEST(Geo_TriangulateRandomStars)
{
	std::mt19937_64 Rng(HtsTest::G.Seed);
	for (int Round = 0; Round < 60 * HtsTest::G.Scale; ++Round)
	{
		const int N = 3 + static_cast<int>(Rng() % 600);
		std::uniform_real_distribution<double> Ang(0.0, 2.0 * Pi), Rad(0.15, 1.0);
		std::vector<double> A(static_cast<size_t>(N));
		for (double& V : A) V = Ang(Rng);
		std::sort(A.begin(), A.end());
		double MaxGap = A.front() + 2.0 * Pi - A.back();
		for (size_t I = 1; I < A.size(); ++I) MaxGap = std::max(MaxGap, A[I] - A[I - 1]);
		if (MaxGap > Pi - 0.1) continue;   // the middle must lie inside, or the ring is not simple
		std::vector<Vec2> R;
		for (const double V : A)
		{
			const double Rr = Rad(Rng);
			R.push_back(Vec2(Rr * std::cos(V) * 1000.0 + 5000.0, Rr * std::sin(V) * 1000.0 - 300.0));   // star-shaped around the middle: always a simple ring
		}
		const double Area = SignedArea(R);
		if (Area < 1.0) continue;   // fewer than three directions spread around the middle: no area
		int Bad = 0;
		const std::vector<uint32_t> T = Triangulate(R);
		HTS_CHECK_MSG(!T.empty(), "no triangles for a simple ring of " + std::to_string(N) + " corners");
		HTS_CHECK_NEAR(TriangleArea(R, T, Bad) / Area, 1.0, 1e-9);
		HTS_CHECK_EQ(Bad, 0);
	}
}

HTS_TEST(Geo_TriangulateBigRingIsFast)
{
	// a coastline-sized ring: 6000 jagged corners around a centre
	std::mt19937_64 Rng(HtsTest::G.Seed + 5);
	std::uniform_real_distribution<double> Rad(0.8, 1.0);
	std::vector<Vec2> R;
	const int N = 6000;
	for (int I = 0; I < N; ++I)
	{
		const double A = 2.0 * Pi * I / N;
		const double Rr = Rad(Rng) * 1.0e6;
		R.push_back(Vec2(Rr * std::cos(A), Rr * std::sin(A)));
	}
	int Bad = 0;
	const std::vector<uint32_t> T = Triangulate(R);
	HTS_CHECK_EQ(T.size(), size_t(3 * (N - 2)));
	HTS_CHECK_NEAR(TriangleArea(R, T, Bad) / SignedArea(R), 1.0, 1e-9);
	HTS_CHECK_EQ(Bad, 0);
}

HTS_TEST(Geo_MapViewMapsBothWays)
{
	MapView V;
	V.Centre = Vec2(1.0e6, 2.0e6);
	V.PixelsPerMetre = 3.0e-4;
	V.ScreenCentre = Vec2(640, 360);
	HTS_CHECK_NEAR(V.ToScreen(V.Centre).X, 640.0, 1e-9);
	HTS_CHECK_NEAR(V.ToScreen(V.Centre).Y, 360.0, 1e-9);
	HTS_CHECK(V.ToScreen(Vec2(1.0e6, 2.5e6)).Y < 360.0);   // north is up: a larger plane Y is a smaller pixel Y
	HTS_CHECK(V.ToScreen(Vec2(1.5e6, 2.0e6)).X > 640.0);
	std::mt19937_64 Rng(HtsTest::G.Seed);
	std::uniform_real_distribution<double> U(-3.0e6, 3.0e6);
	for (int I = 0; I < 200; ++I)
	{
		const Vec2 P(U(Rng), U(Rng));
		const Vec2 Back = V.ToPlane(V.ToScreen(P));
		HTS_CHECK_NEAR(Back.X, P.X, 1e-6);
		HTS_CHECK_NEAR(Back.Y, P.Y, 1e-6);
	}
}

HTS_TEST(Geo_MapViewBlend)
{
	MapView A, B;
	A.Centre = Vec2(0, 0);
	A.PixelsPerMetre = 1.0e-4;
	A.ScreenCentre = Vec2(500, 400);
	B.Centre = Vec2(3.0e5, -2.0e5);
	B.PixelsPerMetre = 1.1e-3;
	B.ScreenCentre = Vec2(500, 400);
	const MapView S = MapView::Blend(A, B, 0.0), E = MapView::Blend(A, B, 1.0);
	HTS_CHECK_NEAR(S.Centre.X, A.Centre.X, 1e-9);
	HTS_CHECK_NEAR(S.PixelsPerMetre, A.PixelsPerMetre, 1e-15);
	HTS_CHECK_NEAR(E.Centre.X, B.Centre.X, 1e-6);
	HTS_CHECK_NEAR(E.Centre.Y, B.Centre.Y, 1e-6);
	HTS_CHECK_NEAR(E.PixelsPerMetre, B.PixelsPerMetre, 1e-12);
	HTS_CHECK_NEAR(MapView::Blend(A, B, 0.5).PixelsPerMetre, std::sqrt(A.PixelsPerMetre * B.PixelsPerMetre), 1e-12);   // a steady zoom: the same factor every instant

	// the point the zoom heads for slides to the middle of the screen without swinging: its distance to the middle falls steadily
	double Prev = 1e300;
	for (int I = 0; I <= 50; ++I)
	{
		const MapView M = MapView::Blend(A, B, I / 50.0);
		const double D = (M.ToScreen(B.Centre) - M.ScreenCentre).Size();
		HTS_CHECK_MSG(D <= Prev + 1e-9, "the target moves away from the middle at step " + std::to_string(I));
		Prev = D;
	}
	HTS_CHECK_NEAR(Prev, 0.0, 1e-6);

	// equal scales: a plain slide
	B.PixelsPerMetre = A.PixelsPerMetre;
	HTS_CHECK_NEAR(MapView::Blend(A, B, 0.25).Centre.X, 0.25 * B.Centre.X, 1e-6);
}

namespace
{
	/** A coast: a ring around the origin whose radius wiggles at several scales (star-shaped, so it never crosses itself). */
	std::vector<Vec2> WigglyCoast(size_t Count, std::mt19937_64& Rng, double Radius = 1.0e6)
	{
		std::uniform_real_distribution<double> Noise(-1.0, 1.0);
		std::vector<Vec2> R;
		for (size_t I = 0; I < Count; ++I)
		{
			const double A = 2.0 * Pi * static_cast<double>(I) / static_cast<double>(Count);
			const double Rr = Radius * (1.0 + 0.20 * std::sin(3.0 * A) + 0.06 * std::sin(17.0 * A + 1.0) + 0.02 * std::sin(61.0 * A) + 0.01 * Noise(Rng));
			R.push_back(Vec2(Rr * std::cos(A), Rr * std::sin(A)));
		}
		return R;
	}
}

HTS_TEST(Geo_SimplifyKeepsTheShapeWithinTheTolerance)
{
	std::mt19937_64 Rng(HtsTest::G.Seed + 11);
	const std::vector<Vec2> Coast = WigglyCoast(4000, Rng);
	for (const double Tol : { 500.0, 3000.0, 20000.0 })
	{
		const std::vector<Vec2> S = SimplifyRing(Coast, Tol);
		HTS_CHECK_MSG(S.size() >= 4 && S.size() <= Coast.size() && (Tol < 5000.0 || S.size() < Coast.size() / 2), "tolerance " + std::to_string(Tol) + " leaves " + std::to_string(S.size()) + " of 4000 corners");
		// every corner of the data is within the tolerance of the simplified ring, and the simplified ring keeps its corners from the data
		for (const Vec2& P : Coast) HTS_CHECK(DistanceToRing(S, P) <= Tol * (1.0 + 1e-9));
		for (const Vec2& P : S)
			HTS_CHECK(std::any_of(Coast.begin(), Coast.end(), [&P](const Vec2& Q) { return Q.X == P.X && Q.Y == P.Y; }));
		// the land does not change by more than the strip of the tolerance along the whole coast
		double Perimeter = 0.0;
		for (size_t I = 0; I < Coast.size(); ++I) Perimeter += (Coast[(I + 1) % Coast.size()] - Coast[I]).Size();
		HTS_CHECK(std::fabs(SignedArea(S) - SignedArea(Coast)) <= Perimeter * Tol);
		HTS_CHECK(SignedArea(S) > 0.0);   // the winding is kept
	}
	// no tolerance, no change; a closing corner that repeats the first is dropped
	std::vector<Vec2> Closed = Coast;
	Closed.push_back(Closed.front());
	HTS_CHECK_EQ(SimplifyRing(Closed, 0.0).size(), Coast.size());
	HTS_CHECK_EQ(SimplifyRing(Closed, 1.0e-9).size(), Coast.size());
	// small rings stay as they are
	const std::vector<Vec2> Tiny = { Vec2(0, 0), Vec2(10, 0), Vec2(10, 10), Vec2(0, 10) };
	HTS_CHECK_EQ(SimplifyRing(Tiny, 1.0e9).size(), size_t(4));
}

HTS_TEST(Geo_AnIslandSmallerThanTheToleranceIsNotLost)
{
	// 20 corners within 100 m, simplified with a tolerance of 27 km: still a ring of at least four corners (the island stays on the map as a speck)
	std::vector<Vec2> Island;
	for (int I = 0; I < 20; ++I) Island.push_back(Vec2(50.0 * std::cos(2.0 * Pi * I / 20.0), 50.0 * std::sin(2.0 * Pi * I / 20.0)));
	const std::vector<Vec2> S = SimplifyRing(Island, 27000.0);
	HTS_CHECK(S.size() >= 4);
	HTS_CHECK(!Triangulate(S).empty());
}

#ifdef __SANITIZE_ADDRESS__
constexpr double CoastBudgetMs = 3000.0;   // the address sanitizer makes the code 2 to 3 times slower; that run looks for memory errors, not for speed
#else
constexpr double CoastBudgetMs = 400.0;
#endif

HTS_TEST(Geo_TriangulateACoastlineInMilliseconds)
{
	std::mt19937_64 Rng(HtsTest::G.Seed + 12);
	for (const size_t Count : { size_t(2000), size_t(8000), size_t(40000) })
	{
		const std::vector<Vec2> Coast = WigglyCoast(Count, Rng);
		const auto T0 = std::chrono::steady_clock::now();
		const std::vector<uint32_t> T = Triangulate(Coast);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		int Bad = 0;
		HTS_CHECK_EQ(T.size(), 3 * (Count - 2));
		HTS_CHECK_NEAR(TriangleArea(Coast, T, Bad) / SignedArea(Coast), 1.0, 1e-9);
		HTS_CHECK_EQ(Bad, 0);
		HTS_CHECK_MSG(Ms < CoastBudgetMs, std::to_string(Count) + " corners took " + std::to_string(Ms) + " ms");
	}
}

HTS_TEST(Geo_TriangulateAPinchedRing)
{
	// two squares that touch in one corner: a ring that visits the touching point twice. It has no area problem, so it fills; the two halves are covered.
	const std::vector<Vec2> Pinched = { Vec2(0, 0), Vec2(10, 0), Vec2(10, 10), Vec2(20, 10), Vec2(20, 20), Vec2(10, 20), Vec2(10, 10), Vec2(0, 10) };
	int Bad = 0;
	const std::vector<uint32_t> T = Triangulate(Pinched);
	HTS_CHECK(!T.empty());
	HTS_CHECK_NEAR(TriangleArea(Pinched, T, Bad), 200.0, 1e-9);
	HTS_CHECK_EQ(Bad, 0);
}
