// The look of the mini map (Vehicle/Core/HtsVehMapStyle.h). Producer 2026-10-27: the mini map is "easy but not attractive": restyle it ETS2 / GPS-like (dark rounded panel with a thin frame, roads with casing,
// highways thicker and orange, small roads grey, the job route a bright thick line with arrow chevrons, a vehicle arrow with a glow, distance chip, scale bar, smooth rotation, optional tilt).
// The pure parts: the road palette and widths, clipping to the rectangular panel, the scale bar, the chevrons along the route, the smooth heading, the tilt. No Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehMapStyle.h"

#include <cmath>

using namespace HtsVeh::MapStyle;
using HtsVeh::Cluster::P2;

namespace
{
	const double Nan = std::nan("");
	double Lum(const Rgb& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; }
}

HTS_TEST(MapStyle_Roads_Have_A_Casing_Darker_Than_Their_Fill_And_Rank_By_Class)
{
	for (int Cls = 0; Cls <= 5; ++Cls)
	{
		const RoadLook L = RoadLookFor(Cls);
		HTS_CHECK(L.WidthScale > 0.0);
		if (L.bCasing) HTS_CHECK(Lum(L.Casing) < Lum(L.Fill) * 0.7);              // the outline reads as an outline
	}
	// highways orange, thickest; the small roads grey and thin, no casing; classes never get thinner as they rank higher
	const RoadLook H = RoadLookFor(0), Minor = RoadLookFor(5);
	HTS_CHECK(H.Fill.R > 0.9 && H.Fill.G > 0.45 && H.Fill.G < 0.75 && H.Fill.B < 0.3);
	HTS_CHECK(std::fabs(Minor.Fill.R - Minor.Fill.G) < 0.08 && std::fabs(Minor.Fill.G - Minor.Fill.B) < 0.12);
	HTS_CHECK(!Minor.bCasing && H.bCasing);
	for (int Cls = 1; Cls <= 5; ++Cls) HTS_CHECK(RoadLookFor(Cls - 1).WidthScale >= RoadLookFor(Cls).WidthScale);
	HTS_CHECK(H.WidthScale >= 1.5 * Minor.WidthScale);
	// a class out of range or bad: the smallest look, never a crash
	HTS_CHECK(RoadLookFor(-3).WidthScale > 0.0 && RoadLookFor(99).WidthScale == Minor.WidthScale);
	// the route is brighter than every road, and not orange
	const Rgb Route = RouteColour();
	for (int Cls = 0; Cls <= 5; ++Cls) HTS_CHECK(Lum(Route) > Lum(RoadLookFor(Cls).Fill) - 0.05 || Route.B > RoadLookFor(Cls).Fill.B + 0.3);
	HTS_CHECK(Route.B > 0.8 && Route.R < 0.4);                                    // cyan
	HTS_CHECK(Lum(RouteCasing()) < Lum(Route) * 0.6);
}

HTS_TEST(MapStyle_Clip_To_The_Panel_Rectangle)
{
	P2 A, B;
	// fully inside
	HTS_REQUIRE(ClipToRect(P2{ 10, 10 }, P2{ 90, 40 }, 0, 0, 100, 50, A, B));
	HTS_CHECK(A.X == 10 && B.X == 90 && B.Y == 40);
	// crossing the right edge
	HTS_REQUIRE(ClipToRect(P2{ 50, 25 }, P2{ 150, 25 }, 0, 0, 100, 50, A, B));
	HTS_CHECK_NEAR(A.X, 50.0, 1e-9); HTS_CHECK_NEAR(B.X, 100.0, 1e-9); HTS_CHECK_NEAR(B.Y, 25.0, 1e-9);
	// through the whole panel, diagonal
	HTS_REQUIRE(ClipToRect(P2{ -50, -25 }, P2{ 150, 75 }, 0, 0, 100, 50, A, B));
	HTS_CHECK_NEAR(A.X, 0.0, 1e-9); HTS_CHECK_NEAR(A.Y, 0.0, 1e-9); HTS_CHECK_NEAR(B.X, 100.0, 1e-9); HTS_CHECK_NEAR(B.Y, 50.0, 1e-9);
	// outside, parallel outside, touching nothing
	HTS_CHECK(!ClipToRect(P2{ 110, 10 }, P2{ 200, 40 }, 0, 0, 100, 50, A, B));
	HTS_CHECK(!ClipToRect(P2{ -10, 60 }, P2{ 110, 60 }, 0, 0, 100, 50, A, B));
	HTS_CHECK(!ClipToRect(P2{ 120, -50 }, P2{ 120, 100 }, 0, 0, 100, 50, A, B));
	// a point (zero length) inside / outside, bad numbers, an empty rectangle
	HTS_CHECK(ClipToRect(P2{ 5, 5 }, P2{ 5, 5 }, 0, 0, 100, 50, A, B));
	HTS_CHECK(!ClipToRect(P2{ 500, 5 }, P2{ 500, 5 }, 0, 0, 100, 50, A, B));
	HTS_CHECK(!ClipToRect(P2{ Nan, 5 }, P2{ 5, 5 }, 0, 0, 100, 50, A, B));
	HTS_CHECK(!ClipToRect(P2{ 5, 5 }, P2{ 6, 6 }, 0, 0, 0, 50, A, B));
	// the clipped ends always lie inside the rectangle (random segments)
	unsigned S = 12345u;
	auto Rnd = [&S]() { S = S * 1664525u + 1013904223u; return (S >> 8) / 16777216.0 * 400.0 - 150.0; };
	for (int I = 0; I < 5000; ++I)
		if (ClipToRect(P2{ Rnd(), Rnd() }, P2{ Rnd(), Rnd() }, 0, 0, 100, 50, A, B))
			HTS_CHECK(A.X >= -1e-9 && A.X <= 100 + 1e-9 && B.X >= -1e-9 && B.X <= 100 + 1e-9 && A.Y >= -1e-9 && A.Y <= 50 + 1e-9 && B.Y >= -1e-9 && B.Y <= 50 + 1e-9);
}

HTS_TEST(MapStyle_Scale_Bar_Is_A_Round_Length_That_Fits)
{
	// 100 m radius over 110 px: 1.1 px per metre; the bar may be 90 px wide
	ScaleBar B = ScaleBarFor(1.1, 90.0);
	HTS_CHECK(B.LengthM == 50.0 && B.Px > 50.0 && B.Px <= 90.0);
	B = ScaleBarFor(0.11, 90.0);                                                  // zoomed out: 500 m = 55 px
	HTS_CHECK(B.LengthM == 500.0);
	B = ScaleBarFor(0.011, 90.0);
	HTS_CHECK(B.LengthM == 5000.0 || B.LengthM == 2000.0);
	HTS_CHECK(B.Label == "5 km" || B.Label == "2 km");
	HTS_CHECK(ScaleBarFor(1.1, 90.0).Label == "50 m");
	// the bar never exceeds the room, for every zoom from 5 m to 20 km
	for (double Ppm = 40.0; Ppm > 0.004; Ppm *= 0.93)
	{
		const ScaleBar X = ScaleBarFor(Ppm, 90.0);
		HTS_CHECK(X.Px <= 90.0 + 1e-9 && X.Px > 0.0 && X.LengthM > 0.0);
		HTS_CHECK_NEAR(X.Px, X.LengthM * Ppm, 1e-9);
	}
	// bad input: no bar
	HTS_CHECK(ScaleBarFor(Nan, 90.0).LengthM == 0.0 && ScaleBarFor(0.0, 90.0).LengthM == 0.0 && ScaleBarFor(1.0, 0.0).LengthM == 0.0);
}

HTS_TEST(MapStyle_Chevrons_Run_Along_The_Route_Evenly_And_Point_The_Way)
{
	// a straight route to the right, 200 px long, a chevron every 40 px
	const std::vector<P2> Line = { P2{ 0, 100 }, P2{ 200, 100 } };
	std::vector<Chevron> C = ChevronsAlong(Line, 40.0, 0.0, 100);
	HTS_REQUIRE(C.size() >= 4 && C.size() <= 6);
	for (size_t I = 0; I < C.size(); ++I)
	{
		HTS_CHECK_NEAR(C[I].Y, 100.0, 1e-9);
		HTS_CHECK_NEAR(C[I].AngleRad, 0.0, 1e-9);                                  // pointing to the right (the direction of the route)
		if (I) HTS_CHECK_NEAR(C[I].X - C[I - 1].X, 40.0, 1e-9);
	}
	// the phase moves them along (the flow of the arrows), and they wrap, not jump
	const std::vector<Chevron> D = ChevronsAlong(Line, 40.0, 10.0, 100);
	HTS_REQUIRE(!D.empty());
	HTS_CHECK_NEAR(D[0].X - C[0].X, 10.0, 1e-9);
	HTS_CHECK_NEAR(std::fabs(ChevronsAlong(Line, 40.0, 40.0, 100)[0].X - C[0].X), 0.0, 1e-9);
	// a corner: the angle follows each segment
	const std::vector<P2> Corner = { P2{ 0, 0 }, P2{ 100, 0 }, P2{ 100, 100 } };
	const std::vector<Chevron> K = ChevronsAlong(Corner, 30.0, 0.0, 100);
	bool bRight = false, bDown = false;
	for (const Chevron& X : K) { if (std::fabs(X.AngleRad) < 1e-9) bRight = true; if (std::fabs(X.AngleRad - 1.5707963267948966) < 1e-9) bDown = true; }
	HTS_CHECK(bRight && bDown);
	// the count is capped, degenerate routes and bad numbers give none
	HTS_CHECK(ChevronsAlong(Line, 1.0, 0.0, 10).size() == 10);
	HTS_CHECK(ChevronsAlong(Line, 0.0, 0.0, 10).empty());
	HTS_CHECK(ChevronsAlong(Line, Nan, 0.0, 10).empty());
	HTS_CHECK(ChevronsAlong({ P2{ 5, 5 } }, 40.0, 0.0, 10).empty());
	HTS_CHECK(ChevronsAlong({ P2{ 5, 5 }, P2{ 5, 5 } }, 40.0, 0.0, 10).empty());
	HTS_CHECK(ChevronsAlong({ P2{ 0, 0 }, P2{ Nan, 5 } }, 40.0, 0.0, 10).empty());
}

HTS_TEST(MapStyle_Heading_Turns_Smoothly_The_Short_Way_Round)
{
	HeadingFilter F;
	F.Reset(350.0);
	// the truck turns from 350 to 10 degrees: 20 degrees through north, not 340 the other way
	double Prev = 350.0, Max = 0.0;
	for (int I = 0; I < 90; ++I)
	{
		const double H = F.Update(10.0, 1.0 / 60.0);
		double Step = H - Prev;
		while (Step > 180.0) Step -= 360.0;
		while (Step < -180.0) Step += 360.0;
		HTS_CHECK(Step >= -1e-9);                                                    // always the same way
		Max = std::fmax(Max, Step);
		Prev = H;
	}
	HTS_CHECK(Max < 6.0);                                                            // smooth, no jump
	double Rem = std::fmod(Prev - 10.0 + 540.0, 360.0) - 180.0;
	HTS_CHECK(std::fabs(Rem) < 0.5);                                                 // arrived within 1.5 s
	// the output stays in 0..360, bad input changes nothing
	HTS_CHECK(F.Value() >= 0.0 && F.Value() < 360.0);
	const double Before = F.Value();
	F.Update(Nan, 1.0 / 60.0);
	HTS_CHECK_NEAR(F.Value(), Before, 1e-9);
	F.Update(10.0, Nan);
	HTS_CHECK_NEAR(F.Value(), Before, 1e-9);
	// the frame rate does not matter
	HeadingFilter A, B;
	A.Reset(0.0); B.Reset(0.0);
	for (int I = 0; I < 30; ++I) A.Update(90.0, 1.0 / 60.0);
	for (int I = 0; I < 72; ++I) B.Update(90.0, 1.0 / 144.0);
	HTS_CHECK_NEAR(A.Value(), B.Value(), 0.2);
}

HTS_TEST(MapStyle_Tilt_Squashes_The_Map_Toward_The_Horizon_And_Is_Off_By_Default)
{
	HTS_CHECK_NEAR(TiltY(100.0, 300.0, 1.0), 100.0, 1e-12);                          // no tilt: nothing changes
	HTS_CHECK_NEAR(TiltY(100.0, 300.0, 0.7), 300.0 + (100.0 - 300.0) * 0.7, 1e-12);   // ahead of the vehicle (up the screen): pulled in
	HTS_CHECK_NEAR(TiltY(300.0, 300.0, 0.7), 300.0, 1e-12);                          // the vehicle stays where it is
	HTS_CHECK(TiltFactor(false) == 1.0 && TiltFactor(true) > 0.5 && TiltFactor(true) < 0.9);
	HTS_CHECK(std::isfinite(TiltY(Nan, 300.0, 0.7)) == false);
}
