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
	// QA 2026-10-28 (mirrorsfix/02.png): the tiles were the truck's own cargo side and black. The yaw signs were swapped: in the engine a yaw of 158 degrees looks back and toward +Y (RIGHT), so the LEFT mirror looked
	// inward at the truck and the right one too. Outward = away from the truck centre: the left mirror (-Y) looks toward -Y, the right one toward +Y, both toward -X (back).
	const double Pi = 3.14159265358979323846;
	for (const bool bLeft : { true, false })
	{
		const double Yaw = LookYawDeg(bLeft) * Pi / 180.0;                               // Unreal: 0 = +X (forward), 90 = +Y (right)
		const double Dx = std::cos(Yaw), Dy = std::sin(Yaw);
		HTS_CHECK_MSG(Dx < -0.9, "looks back");
		HTS_CHECK_MSG(bLeft ? Dy < -0.1 : Dy > 0.1, bLeft ? "the left mirror looks toward -Y (outward)" : "the right mirror looks toward +Y (outward)");
		HTS_CHECK_NEAR(std::fabs(std::atan2(std::fabs(Dy), -Dx)) * 180.0 / Pi, OutwardDeg, 1e-9);        // by exactly OutwardDeg
	}
	HTS_CHECK(OutwardDeg >= 8.0 && OutwardDeg <= 20.0);                                  // QA 2026-10-28: at 8 degrees the truck's own dark side filled 55 % of each tile
	HTS_CHECK(FovDeg >= 30.0 && FovDeg <= 60.0);
	HTS_CHECK(Width >= 256 && Width <= 384 && Height >= 160 && Height <= 384);          // the head's 256-384 px
}

HTS_TEST(Mirrors_Docked_Tiles_Sit_At_The_Side_Edges_Clear_Of_The_Other_Panels)
{
	// QA 2026-10-28: at the default cab view the models' mirror housings are outside the picture (89 degrees), so no mirror was seen at all. The fallback: a tile at each side edge, the lower half of the picture,
	// clear of the cargo panel (top right) and the mini map (bottom left)
	const double Sizes[][2] = { { 1920, 1080 }, { 2560, 1440 }, { 1280, 720 }, { 3440, 1440 }, { 1920, 1200 }, { 1024, 768 }, { 800, 600 }, { 3840, 2160 } };
	for (const auto& S : Sizes)
	{
		const double W = S[0], H = S[1];
		Rect L, R;
		HTS_REQUIRE(DockedTile(true, W, H, L));
		HTS_REQUIRE(DockedTile(false, W, H, R));
		for (const Rect& T : { L, R })
		{
			HTS_CHECK(T.X0 >= 0.0 && T.Y0 >= 0.0 && T.X1 <= W && T.Y1 <= H);
			HTS_CHECK_NEAR((T.X1 - T.X0) / (T.Y1 - T.Y0), static_cast<double>(Width) / Height, 0.01);          // the render target's shape: no stretching
			HTS_CHECK(T.X1 - T.X0 >= MinSidePx && T.Y1 - T.Y0 >= MinSidePx);
			HTS_CHECK(T.X1 - T.X0 <= MaxScreenShare * W);
			HTS_CHECK(T.Y0 >= 0.3 * H && T.Y1 <= 0.72 * H);                                                      // not on the cargo panel, not on the mini map or the key help
		}
		HTS_CHECK(L.X0 < 0.03 * W && R.X1 > 0.97 * W && L.X1 < 0.5 * W && R.X0 > 0.5 * W);                    // at the two edges
		HTS_CHECK_NEAR(L.X0, W - R.X1, 1e-9);                                                                  // symmetric
		HTS_CHECK_NEAR(L.Y0, R.Y0, 1e-9);
		HTS_CHECK_NEAR(L.X1 - L.X0, R.X1 - R.X0, 1e-9);
	}
	// the same call twice gives the same tile
	Rect A, B;
	HTS_CHECK(DockedTile(true, 1920, 1080, A) && DockedTile(true, 1920, 1080, B));
	HTS_CHECK(A.X0 == B.X0 && A.Y0 == B.Y0 && A.X1 == B.X1 && A.Y1 == B.Y1);
}

HTS_TEST(Mirrors_Docked_Tile_Breaks_Gracefully)
{
	Rect T;
	HTS_CHECK(!DockedTile(true, 0.0, 1080.0, T));
	HTS_CHECK(!DockedTile(true, 1920.0, -5.0, T));
	HTS_CHECK(!DockedTile(false, Nan, 1080.0, T));
	HTS_CHECK(!DockedTile(false, 1920.0, Nan, T));
	HTS_CHECK(!DockedTile(true, INFINITY, 1080.0, T));
	HTS_CHECK(!DockedTile(true, 100.0, 60.0, T));                                       // a window too small for a 24 px mirror
	HTS_CHECK(DockedTile(true, 16000.0, 9000.0, T));                                    // a huge one still works, inside the screen
	HTS_CHECK(T.X1 <= 16000.0 && T.Y1 <= 9000.0);
	HTS_CHECK(DockedTile(true, 7680.0, 800.0, T) && T.Y1 <= 800.0);                    // an absurdly wide screen: the height rules
}

HTS_TEST(Mirrors_Capture_Pose_Keeps_The_Trucks_Own_Side_Out_Of_The_Picture)
{
	// QA 2026-10-28 (9.webp, the first filmed tiles): the camera sat in the housing looking 8 degrees outward with a 45 degree field: the dark side of the truck behind the cab filled 55 % of each tile
	// and the road was a sliver. The camera now sits further out and looks further out; the body side (a plane parallel to the truck, LateralM from the camera, BodyLengthM long behind it) may fill 25 % at most
	// of the picture for every lateral distance a mirror arm can have and for every body length from a short rigid truck to a tractor with its trailer
	HTS_CHECK(CaptureOffsetM >= 0.2 && CaptureOffsetM <= 0.6);
	HTS_CHECK(CapturePitchDeg <= 0.0 && CapturePitchDeg >= -6.0);                         // a little down: more road than sky
	HTS_CHECK(BodyShareOfView(8.0, 45.0, 0.40, 6.0) > 0.2);                                  // the old pose: a big part of the tile was body (the model says 24 %, the picture showed 55 %: the real surfaces are rougher than the plane, so the new pose clears the plane completely)
	for (const double Housing : { 0.2, 0.3, 0.4, 0.6, 0.8 })                             // the housing's own lateral distance from the body side
		for (const double Len : { 4.0, 6.0, 9.0, 14.0 })
		{
			const double Share = BodyShareOfView(OutwardDeg, FovDeg, Housing + CaptureOffsetM, Len);
			HTS_CHECK_MSG(Share <= 0.25, "body share " + HtsTest::Show(Share) + " at housing " + HtsTest::Show(Housing) + " m, body " + HtsTest::Show(Len) + " m");
		}
	// the left and right poses are mirror images: the offset goes outward (left = -Y, right = +Y of the vehicle), the yaw is symmetric
	HTS_CHECK_NEAR(CaptureOffsetY(true), -CaptureOffsetM, 1e-12);
	HTS_CHECK_NEAR(CaptureOffsetY(false), CaptureOffsetM, 1e-12);
	HTS_CHECK_NEAR(LookYawDeg(true) + LookYawDeg(false), 0.0, 1e-9);
	// the function itself: nothing for a bad number, never outside 0 .. 1, grows as the camera looks less outward
	HTS_CHECK(BodyShareOfView(Nan, 45.0, 0.5, 6.0) == 0.0 && BodyShareOfView(18.0, 0.0, 0.5, 6.0) == 0.0 && BodyShareOfView(18.0, 45.0, 0.5, 0.0) == 0.0);
	HTS_CHECK(BodyShareOfView(-40.0, 45.0, 0.5, 6.0) <= 1.0 && BodyShareOfView(-40.0, 45.0, 0.5, 6.0) >= 0.9);   // looking along the body
	HTS_CHECK(BodyShareOfView(0.0, 45.0, 0.5, 6.0) > BodyShareOfView(10.0, 45.0, 0.5, 6.0));
	HTS_CHECK(BodyShareOfView(40.0, 45.0, 0.5, 6.0) == 0.0);
}
