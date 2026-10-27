// The cab mirrors (Vehicle/Core/HtsVehMirrors.h). Producer hand test 2026-10-27: the cab view needs side mirrors with real-time reflections. The pure part: which mirrors are on screen and where their tile goes
// (the projected glass), how often each is rendered (20 Hz, one render per frame at most, only while it is on screen: the budget is under 1 ms), and where the capture camera looks. No Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehMirrors.h"

#include <cmath>

using namespace HtsVeh::Mirrors;

namespace
{
	const double Nan = std::nan("");
}

HTS_TEST(Mirrors_Tile_Is_The_Projected_Glass_Inset_And_Kept_On_Screen)
{
	// a mirror at 300..400 x 200..320 px on a 1920 x 1080 screen
	const Pt P[4] = { { 300, 200 }, { 400, 200 }, { 400, 320 }, { 300, 320 } };
	Rect R;
	HTS_REQUIRE(TileFor(P, 4, 1920, 1080, R));
	HTS_CHECK(R.X0 > 300 && R.X1 < 400 && R.Y0 > 200 && R.Y1 < 320);                 // inset: the housing stays around the glass
	HTS_CHECK_NEAR((R.X0 + R.X1) * 0.5, 350.0, 1e-9);
	HTS_CHECK_NEAR((R.Y0 + R.Y1) * 0.5, 260.0, 1e-9);
	// off the screen, behind the camera (NaN), too small, too big: no tile
	const Pt Off[4] = { { -500, 200 }, { -400, 200 }, { -400, 320 }, { -500, 320 } };
	HTS_CHECK(!TileFor(Off, 4, 1920, 1080, R));
	const Pt Behind[4] = { { Nan, Nan }, { 400, 200 }, { 400, 320 }, { 300, 320 } };
	HTS_CHECK(!TileFor(Behind, 4, 1920, 1080, R));
	const Pt Tiny[4] = { { 300, 200 }, { 310, 200 }, { 310, 210 }, { 300, 210 } };
	HTS_CHECK(!TileFor(Tiny, 4, 1920, 1080, R));
	const Pt Huge[4] = { { 0, 0 }, { 1900, 0 }, { 1900, 1000 }, { 0, 1000 } };         // the eye is inside the housing: not a mirror
	HTS_CHECK(!TileFor(Huge, 4, 1920, 1080, R));
	// half off the edge: clipped to the screen, still shown
	const Pt Edge[4] = { { 1850, 200 }, { 1990, 200 }, { 1990, 360 }, { 1850, 360 } };
	HTS_REQUIRE(TileFor(Edge, 4, 1920, 1080, R));
	HTS_CHECK(R.X1 <= 1920.0 && R.X0 >= 0.0);
	HTS_CHECK(!TileFor(P, 0, 1920, 1080, R));
	HTS_CHECK(!TileFor(P, 4, 0, 0, R));
}

HTS_TEST(Mirrors_Scheduler_Renders_Twenty_Hertz_One_Per_Frame_Only_What_Is_Visible)
{
	Scheduler S;
	int Count[2] = { 0, 0 };
	const bool Vis[2] = { true, true };
	for (int I = 0; I < 600; ++I)                                                       // 10 s at 60 Hz
	{
		const int K = S.Next(1.0 / 60.0, Vis, 2);
		if (K >= 0) ++Count[K];
	}
	HTS_CHECK(Count[0] >= 190 && Count[0] <= 215);                                      // 20 Hz each
	HTS_CHECK(Count[1] >= 190 && Count[1] <= 215);
	HTS_CHECK(std::abs(Count[0] - Count[1]) <= 2);                                      // fair
	// one mirror hidden: it is never rendered, the other still 20 Hz
	Scheduler H;
	const bool One[2] = { true, false };
	int A = 0, B = 0;
	for (int I = 0; I < 600; ++I) { const int K = H.Next(1.0 / 60.0, One, 2); if (K == 0) ++A; if (K == 1) ++B; }
	HTS_CHECK(B == 0 && A >= 190 && A <= 215);
	// none visible: nothing, and a mirror that comes into view is rendered at once
	Scheduler N;
	const bool None[2] = { false, false };
	for (int I = 0; I < 120; ++I) HTS_CHECK(N.Next(1.0 / 60.0, None, 2) == -1);
	HTS_CHECK(N.Next(1.0 / 60.0, One, 2) == 0);
	// frame rate: at 144 Hz still 20 Hz each
	Scheduler Fast;
	int C = 0;
	for (int I = 0; I < 1440; ++I) if (Fast.Next(1.0 / 144.0, Vis, 2) >= 0) ++C;
	HTS_CHECK(C >= 380 && C <= 430);
	// bad numbers
	Scheduler Bad;
	HTS_CHECK(Bad.Next(Nan, Vis, 2) == -1);
	HTS_CHECK(Bad.Next(-1.0, Vis, 2) == -1);
	HTS_CHECK(Bad.Next(0.016, Vis, 0) == -1);
	HTS_CHECK(Bad.Next(0.016, nullptr, 2) == -1);
	HTS_CHECK(Bad.Next(100.0, Vis, 2) >= 0);                                            // a hitch: renders, once
}

HTS_TEST(Mirrors_Capture_Looks_Back_And_A_Little_Outward)
{
	HTS_CHECK_NEAR(LookYawDeg(true), 180.0 - OutwardDeg, 1e-12);
	HTS_CHECK_NEAR(LookYawDeg(false), -180.0 + OutwardDeg, 1e-12);
	HTS_CHECK(OutwardDeg >= 5.0 && OutwardDeg <= 15.0);
	HTS_CHECK(FovDeg >= 30.0 && FovDeg <= 60.0);
	HTS_CHECK(Width >= 256 && Width <= 384 && Height >= 160 && Height <= 384);          // the head's 256-384 px
}
