// The numbered camera views of the truck (Vehicle/Core/HtsVehView.h, keys in HtsVehControls.h): keys 1 .. 7 select a view, C (gamepad Y) goes to the next one and wraps, a view change shows a small
// label for 2 seconds and blends in 0.3 s, the cinematic view hides the HUD, and the default parameters of every view show what the view is for (truck in frame, wheels in the side view).
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehView.h"

using namespace HtsVeh;

namespace
{
	const Action kViewActions[7] = { Action::View1, Action::View2, Action::View3, Action::View4, Action::View5, Action::View6, Action::View7 };
	const char* kDigitKeys[7] = { "One", "Two", "Three", "Four", "Five", "Six", "Seven" };

	// the Yak 6x4 flatbed corners (vehicle space, X forward): the whole truck
	bool WholeTruckInView(const Vec3& Cam, const Vec3& Target, double HFovDeg, double Margin)
	{
		for (double X : { 4.2, -5.4 }) for (double Y : { -1.5, 1.5 }) for (double Z : { 0.0, 3.3 })
			if (!InViewAimed(Cam, Target, Vec3{ X, Y, Z }, HFovDeg, 16.0 / 9.0, Margin)) return false;
		return true;
	}
	Vec3 ArmCam(const Views::Arm& A) { const Vec3 C = ChaseCameraPosition(A.DistanceM, A.PivotHeightM, A.PitchDeg); return Vec3{ C.X + A.PivotX, C.Y, C.Z }; }
	Vec3 ArmTarget(const Views::Arm& A)       // where the arm looks: straight along the arm's own direction
	{
		const Vec3 C = ArmCam(A);
		const double P = A.PitchDeg * 3.14159265358979323846 / 180.0;
		return Vec3{ C.X + std::cos(P) * 50.0, C.Y, C.Z - std::sin(P) * 50.0 };
	}
}

HTS_TEST(Views_Number_Keys_Map_To_Views_1_To_7)
{
	for (int I = 0; I < 7; ++I)
	{
		const Binding* B = Find(kViewActions[I]);
		HTS_REQUIRE(B);
		HTS_CHECK_EQ(std::string(B->Key1), std::string(kDigitKeys[I]));
		HTS_CHECK(std::string(B->Group) == "view");
		HTS_CHECK_EQ(ViewOfAction(kViewActions[I]), I + 1);
		HTS_CHECK(B->Help && *B->Help);
	}
	// the other actions select no view; C is "next", not a number
	HTS_CHECK_EQ(ViewOfAction(Action::CameraToggle), 0);
	HTS_CHECK_EQ(ViewOfAction(Action::Throttle), 0);
	HTS_CHECK_EQ(ViewOfAction(Action::Pause), 0);
}

HTS_TEST(Views_No_Key_Collides_With_The_New_Number_Keys)
{
	const std::vector<std::string> C = Collisions();
	for (const std::string& S : C) std::printf("    collision: %s\n", S.c_str());
	HTS_CHECK(C.empty());
	// the pause menu has no number keys (a view key must not restart the level)
	for (const Binding& B : Bindings()) if (std::string(B.Group) == "pause") for (const char* K : { B.Key1, B.Key2 }) for (const char* D : kDigitKeys) HTS_CHECK(!K || std::string(K) != D);
}

HTS_TEST(Views_Next_View_Wraps_Around_And_Repairs_Bad_Values)
{
	HTS_CHECK_EQ(NextView(1), 2);
	HTS_CHECK_EQ(NextView(2), 3);
	HTS_CHECK_EQ(NextView(6), 7);
	HTS_CHECK_EQ(NextView(7), 1);                            // wrap-around
	HTS_CHECK_EQ(NextView(0), DefaultView);                  // a bad index goes to the default, never out of 1 .. 7
	HTS_CHECK_EQ(NextView(8), DefaultView);
	HTS_CHECK_EQ(NextView(-3), DefaultView);
	int V = 1;
	for (int I = 0; I < ViewCount; ++I) V = NextView(V);
	HTS_CHECK_EQ(V, 1);                                      // seven steps = a full round
	HTS_CHECK_EQ(DefaultView, 2);                            // the game starts in the improved chase view
}

HTS_TEST(Views_Gamepad_Y_Is_Next_View_And_Nothing_Else_Uses_It)
{
	const Binding* C = Find(Action::CameraToggle);
	HTS_REQUIRE(C && C->Pad);
	HTS_CHECK_EQ(std::string(C->Pad), std::string("Gamepad_FaceButton_Top"));
	HTS_CHECK_EQ(std::string(C->PadLabel), std::string("Y"));
	HTS_CHECK_EQ(std::string(C->Key1), std::string("C"));
	HTS_CHECK(std::string(C->Help).find("next view") != std::string::npos);
	int Users = 0;
	for (const Binding& B : Bindings()) if (B.Pad && std::string(B.Pad) == "Gamepad_FaceButton_Top" && std::string(B.Group) != "pause") ++Users;
	HTS_CHECK_EQ(Users, 1);
	// no other gamepad key is spent on the views ("reserve nothing else")
	for (Action A : kViewActions) { const Binding* B = Find(A); HTS_CHECK(B && !B->Pad); }
}

HTS_TEST(Views_Names_And_Label_Text)
{
	HTS_CHECK_EQ(ViewLabel(3), std::string("view 3 / 7   chase far"));
	HTS_CHECK_EQ(ViewLabel(1), std::string("view 1 / 7   driver's eye"));
	HTS_CHECK_EQ(ViewLabel(7), std::string("view 7 / 7   cinematic"));
	for (int V = 1; V <= 7; ++V) HTS_CHECK(!ViewLabel(V).empty());
	HTS_CHECK(ViewLabel(0).empty());
	HTS_CHECK(ViewLabel(8).empty());
}

HTS_TEST(Views_Label_Shows_For_Two_Seconds_Only)
{
	HTS_CHECK(ViewLabelVisible(0.0));
	HTS_CHECK(ViewLabelVisible(1.99));
	HTS_CHECK(!ViewLabelVisible(2.0));
	HTS_CHECK(!ViewLabelVisible(60.0));
	HTS_CHECK(!ViewLabelVisible(-1.0));                       // "never changed" is a negative age: no label at the start
}

HTS_TEST(Views_Only_The_Cinematic_View_Hides_The_Hud)
{
	for (int V = 1; V <= 6; ++V) HTS_CHECK(ViewShowsHud(V));
	HTS_CHECK(!ViewShowsHud(7));
	HTS_CHECK(ViewShowsHud(0));                               // a bad index never blanks the screen
}

HTS_TEST(Views_Blend_Is_A_Smooth_Short_Ramp_Not_A_Cut)
{
	HTS_CHECK_NEAR(BlendWeight(0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(BlendWeight(0.15), 0.5, 1e-12);
	HTS_CHECK_NEAR(BlendWeight(Views::BlendS), 1.0, 1e-12);
	HTS_CHECK_NEAR(Views::BlendS, 0.3, 1e-12);
	HTS_CHECK_NEAR(BlendWeight(5.0), 1.0, 1e-12);            // clamped
	HTS_CHECK_NEAR(BlendWeight(-1.0), 0.0, 1e-12);
	double Prev = -1.0;
	for (int I = 0; I <= 30; ++I) { const double W = BlendWeight(I * 0.01); HTS_CHECK(W >= Prev); Prev = W; }
	HTS_CHECK(BlendWeight(0.01) < 0.01);                      // eases in: no jump in the first frame
	HTS_CHECK_NEAR(BlendWeight(0.0, 0.0), 1.0, 1e-12);       // a zero duration is a cut, not a division by zero
}

HTS_TEST(Views_Defaults_Chase_Far_Is_Higher_And_Further_Than_Near_And_Shows_The_Whole_Truck)
{
	const Vec3 Near = ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);
	const Vec3 Far = ArmCam(Views::ChaseFar);
	HTS_CHECK(-Far.X > -Near.X + 5.0);
	HTS_CHECK(Far.Z > Near.Z + 1.0);
	HTS_CHECK(WholeTruckInView(Far, ArmTarget(Views::ChaseFar), Views::ChaseFar.FovDeg, 0.10));
	std::printf("    chase far: %.1f m back, %.1f m up\n", -Far.X, Far.Z);
}

HTS_TEST(Views_Defaults_Orbit_Starts_Round_The_Middle_Of_The_Truck)
{
	const Vec3 C = ArmCam(Views::Orbit);
	HTS_CHECK(WholeTruckInView(C, ArmTarget(Views::Orbit), Views::Orbit.FovDeg, 0.05));
	HTS_CHECK(Views::Orbit.PivotX < 0.0 && Views::Orbit.PivotX > -2.0);       // the middle of a 9.6 m truck whose origin is at the cab: slightly behind the origin
	HTS_CHECK(Views::Orbit.DistanceM < Views::ChaseFar.DistanceM);
}

HTS_TEST(Views_Defaults_Hood_View_Is_Low_In_Front_And_Wide)
{
	HTS_CHECK(Views::HoodPos.X >= 4.2);                      // at or ahead of the front of the truck
	HTS_CHECK(Views::HoodPos.Z < 1.5);                       // low
	HTS_CHECK(Views::HoodFovDeg >= 80.0);                    // wide
	HTS_CHECK_NEAR(Views::HoodPos.Y, 0.0, 1e-9);
}

HTS_TEST(Views_Defaults_Side_View_Shows_The_Front_Left_Tyre_And_The_Cab)
{
	const Vec3 C = Views::SidePos, T = Views::SideTarget;
	HTS_CHECK(C.Y < -2.0);                                   // on the left of the cab (the left side is -Y; the left front hub of the catalogue is at y -1.087)
	const Vec3 Hub{ 3.389, -1.087, 0.547 };
	HTS_CHECK(InViewAimed(C, T, Hub, Views::SideFovDeg, 16.0 / 9.0, 0.30));       // the tyre is well inside the frame
	HTS_CHECK(InViewAimed(C, T, Vec3{ 3.389, -1.4, 0.0 }, Views::SideFovDeg, 16.0 / 9.0, 0.10));       // its ground contact too
	HTS_CHECK(InViewAimed(C, T, Vec3{ 2.0, -1.25, 2.4 }, Views::SideFovDeg, 16.0 / 9.0, 0.10));        // and the cab above it
	const double Dist = std::sqrt((C.X - Hub.X) * (C.X - Hub.X) + (C.Y - Hub.Y) * (C.Y - Hub.Y) + (C.Z - Hub.Z) * (C.Z - Hub.Z));
	HTS_CHECK(Dist < 6.0);                                   // near the wheels
}

HTS_TEST(Views_Cinematic_Keeps_The_Whole_Truck_In_Frame_For_The_Whole_Orbit)
{
	const Vec3 Target = Views::CineTarget;
	double MinZ = 1e9, MaxZ = -1e9;
	for (int I = 0; I <= 200; ++I)
	{
		const double T = Views::CinePeriodS * I / 200.0;
		const Vec3 Off = CinematicOffset(T);
		const Vec3 C{ Target.X + Off.X, Target.Y + Off.Y, Target.Z + Off.Z };
		HTS_CHECK(WholeTruckInView(C, Target, Views::CineFovDeg, 0.05));
		HTS_CHECK_NEAR(std::sqrt(Off.X * Off.X + Off.Y * Off.Y), Views::CineRadiusM, 1e-9);        // a circle: a steady distance
		MinZ = std::fmin(MinZ, C.Z); MaxZ = std::fmax(MaxZ, C.Z);
	}
	HTS_CHECK(MinZ > 1.2);                                    // never on or in the road
	HTS_CHECK(MaxZ - MinZ > 0.5);                             // and the height moves, so it is a fly-by and not a turntable
	// it starts behind the truck and is continuous over the period (a loop without a jump)
	const Vec3 A = CinematicOffset(0.0), B = CinematicOffset(Views::CinePeriodS);
	HTS_CHECK(A.X < 0.0);
	HTS_CHECK_NEAR(A.X, B.X, 1e-6); HTS_CHECK_NEAR(A.Y, B.Y, 1e-6); HTS_CHECK_NEAR(A.Z, B.Z, 1e-6);
	// slow: the camera moves at walking-to-jogging pace round the truck
	const Vec3 P0 = CinematicOffset(10.0), P1 = CinematicOffset(11.0);
	HTS_CHECK(std::sqrt((P1.X - P0.X) * (P1.X - P0.X) + (P1.Y - P0.Y) * (P1.Y - P0.Y)) < 4.0);        // m per second
}

HTS_TEST(Views_Aimed_View_Maths_Self_Check)
{
	const Vec3 C{ -10, 0, 2 }, T{ 0, 0, 2 };
	HTS_CHECK(InViewAimed(C, T, Vec3{ 0, 0, 2 }, 90.0, 1.0, 0.0));
	HTS_CHECK(InViewAimed(C, T, Vec3{ 0, 9, 2 }, 90.0, 1.0, 0.0));
	HTS_CHECK(!InViewAimed(C, T, Vec3{ 0, 11, 2 }, 90.0, 1.0, 0.0));
	HTS_CHECK(!InViewAimed(C, T, Vec3{ 0, 0, 13 }, 90.0, 1.0, 0.0));        // too high
	HTS_CHECK(!InViewAimed(C, T, Vec3{ -20, 0, 2 }, 90.0, 1.0, 0.0));       // behind the camera
	HTS_CHECK(!InViewAimed(C, C, Vec3{ 0, 0, 2 }, 90.0, 1.0, 0.0));         // a camera aimed at itself sees nothing (no NaN)
	HTS_CHECK(InViewAimed(Vec3{ 0, 0, 8 }, Vec3{ 0, 0, 0 }, Vec3{ 1, 1, 0 }, 90.0, 1.0, 0.0));         // straight down: the "up" axis is degenerate, the answer must still be right
	HTS_CHECK(!InViewAimed(Vec3{ 0, 0, 8 }, Vec3{ 0, 0, 0 }, Vec3{ 20, 0, 0 }, 90.0, 1.0, 0.0));
}

HTS_TEST(Views_Break_Attempt_Nan_And_Huge_Times_Never_Give_A_Bad_Blend_Or_Label)
{
	// found by trying to break the view code: a NaN frame time gave a NaN blend weight (a NaN camera = a black screen); now it is the start of the blend
	const double Nan = std::nan("");
	HTS_CHECK_NEAR(BlendWeight(Nan), 0.0, 1e-12);
	HTS_CHECK_NEAR(BlendWeight(1e300), 1.0, 1e-12);
	HTS_CHECK_NEAR(BlendWeight(-1e300), 0.0, 1e-12);
	HTS_CHECK(!ViewLabelVisible(Nan));
	HTS_CHECK_EQ(NextView(2147483647), DefaultView);
	HTS_CHECK_EQ(NextView(-2147483647 - 1), DefaultView);
	// a spam of next-view presses from any start stays in 1 .. 7 and visits every view
	int V = 3; bool Seen[8] = {};
	for (int I = 0; I < 1000; ++I) { V = NextView(V); HTS_CHECK(V >= 1 && V <= 7); Seen[V] = true; }
	for (int I = 1; I <= 7; ++I) HTS_CHECK(Seen[I]);
	// the prompt with the starter turning and the brake on: both say something, neither tells the driver to press E again
	const DrivePrompt P = MakePrompt(EngineView::Cranking, true, false);
	HTS_CHECK(P.Engine.find("press E") == std::string::npos);
	HTS_CHECK(!P.Brake.empty());
}

// ETS2-gap study 2026-12-06: the chase camera slides back as the truck speeds up, so the road ahead opens out (a rig at 80 km/h needs more room than at a crawl) and the
// slide is smoothed frame-rate independently. Numbers are DESIGN VALUES (our 16 m arm: 0 m below 20 km/h, +2 m from 70 km/h); judge them in frames next to real photos.
HTS_TEST(Views_ChaseSpeedPullBack_RampsWithSpeedAndIgnoresDirectionAndJunk)
{
	HTS_CHECK(ChaseSpeedPullBackM(0.0) == 0.0);
	HTS_CHECK(ChaseSpeedPullBackM(19.0 / 3.6) == 0.0);
	HTS_CHECK(std::fabs(ChaseSpeedPullBackM(70.0 / 3.6) - Chase::PullBackMaxM) < 1e-9);
	HTS_CHECK(std::fabs(ChaseSpeedPullBackM(200.0 / 3.6) - Chase::PullBackMaxM) < 1e-9);
	const double Mid = ChaseSpeedPullBackM(45.0 / 3.6);
	HTS_CHECK_MSG(Mid > 0.3 * Chase::PullBackMaxM && Mid < 0.7 * Chase::PullBackMaxM, "mid " + HtsTest::Show(Mid));
	HTS_CHECK(std::fabs(ChaseSpeedPullBackM(-45.0 / 3.6) - Mid) < 1e-12);      // reversing pulls back the same
	HTS_CHECK(ChaseSpeedPullBackM(std::nan("")) == 0.0);
	HTS_CHECK(ChaseSpeedPullBackM(1e30) == Chase::PullBackMaxM);
}

HTS_TEST(Views_ExpSmooth_IsFrameRateIndependentAndNeverOvershoots)
{
	// one 1/30 s step must equal two 1/60 s steps; a huge or negative step and NaN stay inside [from, to]
	const double A = ExpSmooth(0.0, 1.0, 3.0, 1.0 / 30.0);
	double B = ExpSmooth(0.0, 1.0, 3.0, 1.0 / 60.0);
	B = ExpSmooth(B, 1.0, 3.0, 1.0 / 60.0);
	HTS_CHECK_MSG(std::fabs(A - B) < 1e-12, "30 vs 2x60 fps: " + HtsTest::Show(A) + " / " + HtsTest::Show(B));
	HTS_CHECK(ExpSmooth(0.0, 1.0, 3.0, 1000.0) <= 1.0 && ExpSmooth(0.0, 1.0, 3.0, 1000.0) > 0.999);
	HTS_CHECK(ExpSmooth(0.2, 1.0, 3.0, -1.0) == 0.2);
	HTS_CHECK(ExpSmooth(0.2, 1.0, 3.0, std::nan("")) == 0.2);
	HTS_CHECK(ExpSmooth(0.2, std::nan(""), 3.0, 0.1) == 0.2);
	// a rate of 3 closes about 95 % of the gap in one second
	HTS_CHECK_MSG(std::fabs(ExpSmooth(0.0, 1.0, 3.0, 1.0) - 0.95) < 0.01, "1 s: " + HtsTest::Show(ExpSmooth(0.0, 1.0, 3.0, 1.0)));
}
