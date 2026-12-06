// The driver's HUD prompts, the short key list and the default chase camera (Vehicle/Core/HtsVehView.h). Producer playtest 2026-10-26: the truck starts with the engine off and the parking
// brake on, nothing on the screen said so ("the game is broken"); the key help lines were unreadable at 1080p; the chase camera was close and high and never showed a wheel.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehView.h"

using namespace HtsVeh;

namespace
{
	bool Has(const std::string& S, const char* Part) { return S.find(Part) != std::string::npos; }
}

HTS_TEST(HudView_Engine_Off_And_Handbrake_On_Both_Prompt_At_The_Start)
{
	// the state of the first frame of the game
	const DrivePrompt P = MakePrompt(EngineView::Off, true, false);
	HTS_CHECK_EQ(P.Engine, std::string("ENGINE OFF - HOLD E to start"));
	HTS_CHECK_EQ(P.Brake, std::string("HANDBRAKE ON - press Space"));
	HTS_CHECK(P.Any());
}

HTS_TEST(HudView_Prompts_Disappear_When_The_Engine_Runs_And_The_Brake_Is_Off)
{
	const DrivePrompt P = MakePrompt(EngineView::Running, false, false);
	HTS_CHECK(P.Engine.empty());
	HTS_CHECK(P.Brake.empty());
	HTS_CHECK(!P.Any());
	// the pad too
	HTS_CHECK(!MakePrompt(EngineView::Running, false, true).Any());
}

HTS_TEST(HudView_Each_Prompt_Follows_Its_Own_State)
{
	// engine running, brake still on (the driver did not touch the pedal yet): only the brake prompt
	const DrivePrompt A = MakePrompt(EngineView::Running, true, false);
	HTS_CHECK(A.Engine.empty());
	HTS_CHECK(Has(A.Brake, "HANDBRAKE ON"));
	// brake off, engine off (the driver released it first): only the engine prompt
	const DrivePrompt B = MakePrompt(EngineView::Off, false, false);
	HTS_CHECK(Has(B.Engine, "ENGINE OFF"));
	HTS_CHECK(B.Brake.empty());
	// the starter is turning: "STARTING", no "press E" (a second press would stop the engine again)
	const DrivePrompt C = MakePrompt(EngineView::Cranking, false, false);
	HTS_CHECK(Has(C.Engine, "STARTING"));
	HTS_CHECK(!Has(C.Engine, "press"));
}

HTS_TEST(HudView_Prompts_Name_The_Key_Of_The_Table_Not_A_Hard_Coded_One)
{
	const Binding* Ign = Find(Action::Ignition);
	const Binding* Park = Find(Action::ParkingBrake);
	HTS_REQUIRE(Ign && Park);
	const DrivePrompt Pad = MakePrompt(EngineView::Off, true, true);
	HTS_CHECK(Has(Pad.Engine, Ign->PadLabel));
	HTS_CHECK(Has(Pad.Brake, Park->PadLabel));
	HTS_CHECK(!Has(Pad.Engine, " E"));              // the keyboard letter is not shown to a gamepad driver
	const DrivePrompt Kb = MakePrompt(EngineView::Off, true, false);
	HTS_CHECK(Has(Kb.Engine, Ign->KeyLabel));
	HTS_CHECK(Has(Kb.Brake, Park->KeyLabel));
}

HTS_TEST(HudView_Compact_Help_Is_Short_And_Has_The_Keys_Of_A_First_Drive)
{
	const std::string Kb = HelpCompact(false);
	const std::string Pad = HelpCompact(true);
	std::printf("    keyboard: %s\n    gamepad:  %s\n", Kb.c_str(), Pad.c_str());
	// short enough for ONE line at a readable size on 1920 px (about 100 characters at 18 px)
	HTS_CHECK(Kb.size() <= 130);
	HTS_CHECK(Pad.size() <= 150);
	// the manual gearbox is the default (producer 2026-10-27): the gear keys belong on the first line (scan 2026-10-28: a new player could not know that Shift and Ctrl change gear)
	for (const char* K : { "W throttle", "S brake", "A / D steer", "Space handbrake", "E engine", "Shift / Ctrl gears", "C camera", "T gearbox", "Esc pause" }) HTS_CHECK(Has(Kb, K));
	for (const char* K : { "RT throttle", "LT brake", "left stick steer", "X handbrake", "D-pad left engine", "D-pad up / down gears", "Y camera", "Menu pause" }) HTS_CHECK(Has(Pad, K));
	// every shown key is a real label of the table
	for (Action A : { Action::Throttle, Action::Brake, Action::ParkingBrake, Action::Ignition, Action::CameraToggle, Action::GearboxMode, Action::Pause })
	{
		const Binding* B = Find(A);
		HTS_REQUIRE(B);
		const std::string First = FirstLabel(B->KeyLabel);
		HTS_CHECK(!First.empty() && Has(Kb, First.c_str()));
	}
}

HTS_TEST(HudView_First_Label_Takes_The_First_Of_Several_Keys)
{
	HTS_CHECK_EQ(FirstLabel("W / Up"), std::string("W"));
	HTS_CHECK_EQ(FirstLabel("Esc / P"), std::string("Esc"));
	HTS_CHECK_EQ(FirstLabel("D-pad left"), std::string("D-pad left"));
	HTS_CHECK_EQ(FirstLabel(""), std::string(""));
	HTS_CHECK_EQ(FirstLabel(nullptr), std::string(""));
}

// ---- chase camera -------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace
{
	// the Yak 6x4 flatbed (catalogue.json): the vehicle origin is at the front of the cab's box, X forward, Z up, metres; the whole truck, the body box that hides things behind it, a rear wheel
	constexpr double kFront = 4.2, kRear = -5.4, kHalfWidth = 1.5, kHeight = 3.3;
	constexpr double kBodyX0 = -4.877, kBodyX1 = 1.283, kBodyY = 1.406, kBodyZ0 = 0.95;           // BodyBoxCentre -1.796 / 2.106, size 6.159 / 2.812 / 2.311
	constexpr double kAspect = 16.0 / 9.0;

	Vec3 Cam() { return ChaseCameraPosition(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg); }

	// the segment camera -> P meets the lower part of the body box (the box above z 0.95 m, the bed of the truck)? slab test
	bool HiddenByBody(const Vec3& C, const Vec3& P)
	{
		double T0 = 0.0, T1 = 1.0;
		const double Lo[3] = { kBodyX0, -kBodyY, kBodyZ0 }, Hi[3] = { kBodyX1, kBodyY, 3.26 };
		const double O[3] = { C.X, C.Y, C.Z }, D[3] = { P.X - C.X, P.Y - C.Y, P.Z - C.Z };
		for (int I = 0; I < 3; ++I)
		{
			if (std::fabs(D[I]) < 1e-9) { if (O[I] < Lo[I] || O[I] > Hi[I]) return false; continue; }
			double A = (Lo[I] - O[I]) / D[I], B = (Hi[I] - O[I]) / D[I];
			if (A > B) std::swap(A, B);
			T0 = std::fmax(T0, A); T1 = std::fmin(T1, B);
			if (T0 > T1) return false;
		}
		return true;
	}
}

HTS_TEST(HudView_Chase_Camera_Shows_The_Whole_Truck_With_Room_Round_It)
{
	const Vec3 C = Cam();
	for (double X : { kFront, kRear }) for (double Y : { -kHalfWidth, kHalfWidth }) for (double Z : { 0.0, kHeight })
		HTS_CHECK(InView(C, Chase::PitchDeg, Vec3{ X, Y, Z }, Chase::FovDeg, kAspect, 0.12));        // 12 % of the frame free at every edge
	// the truck fills a good part of the frame width, not a speck: the rear of the truck spans 12 .. 40 % of the width
	const double W = ApparentWidthFraction(C, Chase::PitchDeg, kRear, kHalfWidth, kHeight * 0.5, Chase::FovDeg);
	std::printf("    camera %.1f m back, %.2f m up: rear of the truck = %.0f %% of the frame width\n", Chase::DistanceM, C.Z, W * 100.0);
	HTS_CHECK(W > 0.12 && W < 0.40);
}

HTS_TEST(HudView_Chase_Camera_Is_Lower_And_Further_Back_Than_The_Old_One)
{
	// before (playtest 2026-10-26): 14.5 m behind a pivot 2.8 m up, pitched 11 degrees down = a camera 5.6 m high, looking at the top of the tarp
	const Vec3 Old = ChaseCameraPosition(14.5, 2.8, 11.0);
	const Vec3 C = Cam();
	HTS_CHECK(Old.Z > 5.5);
	HTS_CHECK(C.Z < Old.Z - 1.5);
	HTS_CHECK(C.Z >= 1.8);                        // not on the road: the truck and the guard rails still let the driver see ahead
	HTS_CHECK(-C.X >= 14.0);
}

HTS_TEST(HudView_Chase_Camera_Sees_The_Rear_Tyres_Under_The_Bed)
{
	const Vec3 C = Cam();
	const Vec3 Tyre{ -2.98, 1.2, 0.5 };           // the outer face of the right rear tyre, hub height
	HTS_CHECK(InView(C, Chase::PitchDeg, Tyre, Chase::FovDeg, kAspect, 0.0));
	HTS_CHECK(!HiddenByBody(C, Tyre));
	HTS_CHECK(!HiddenByBody(C, Vec3{ -2.98, -1.2, 0.5 }));
	// the self-check of the test itself: the old camera (high) looked over the bed and saw no tyre
	HTS_CHECK(HiddenByBody(ChaseCameraPosition(14.5, 2.8, 11.0), Tyre));
}

HTS_TEST(HudView_Camera_Maths_Self_Check)
{
	// pitch 0, camera 10 m behind the origin at 2 m: the origin is straight ahead, a point 10 m to the side at the origin's depth is 45 degrees off
	const Vec3 C = ChaseCameraPosition(10.0, 2.0, 0.0);
	HTS_CHECK_NEAR(C.X, -10.0, 1e-9);
	HTS_CHECK_NEAR(C.Z, 2.0, 1e-9);
	HTS_CHECK(InView(C, 0.0, Vec3{ 0, 0, 2 }, 90.0, 1.0, 0.0));
	HTS_CHECK(InView(C, 0.0, Vec3{ 0, 9, 2 }, 90.0, 1.0, 0.0));
	HTS_CHECK(!InView(C, 0.0, Vec3{ 0, 11, 2 }, 90.0, 1.0, 0.0));
	HTS_CHECK(!InView(C, 0.0, Vec3{ -20, 0, 2 }, 90.0, 1.0, 0.0));         // behind the camera
	// pitched down 45 degrees the camera looks at the ground below it
	const Vec3 D = ChaseCameraPosition(10.0, 2.0, 45.0);
	HTS_CHECK(InView(D, 45.0, Vec3{ D.X + 5, 0, D.Z - 5 }, 60.0, 1.0, 0.0));
	HTS_CHECK(!InView(D, 45.0, Vec3{ D.X + 5, 0, D.Z + 5 }, 60.0, 1.0, 0.0));
}

// ---- the ready-to-drive start (producer, 2026-10-27: "keys not working" = the truck starts engine off + handbrake on, W does nothing until E and Space) ----

#include "Vehicle/Core/HtsVehFeel.h"

HTS_TEST(HudView_Ready_To_Drive_Start_Needs_No_Key_And_Says_Nothing_Alarming)
{
	for (const bool bCrank : { true, false })
	{
		const ReadyStart R = ReadyToDriveState(bCrank);
		HTS_CHECK(!R.bParkingBrake);
		HTS_CHECK(!R.bAutomatic);                                                            // the player starts with the manual gearbox (producer 2026-10-27), first gear in
		HTS_CHECK(!R.bReverse);
		const DrivePrompt P = MakePrompt(R.Engine, R.bParkingBrake, false);
		HTS_CHECK(P.Brake.empty() && P.BrakeKey.empty());                                   // no HANDBRAKE ON
		HTS_CHECK(!Has(P.Engine, "OFF"));                                                   // no ENGINE OFF
		HTS_CHECK(P.EngineKey != Prompt::EngineOffKey);
		HTS_CHECK(bCrank ? R.Engine == EngineView::Cranking : R.Engine == EngineView::Running);
		if (!bCrank) HTS_CHECK(!P.Any());                                                    // an instant start: nothing on the screen at all
	}
	HTS_CHECK_EQ(MakePrompt(ReadyToDriveState(true).Engine, false, false).Engine, std::string("STARTING ..."));
}

HTS_TEST(HudView_Ready_To_Drive_Crank_Is_Short_And_Ends_With_The_Engine_Running)
{
	HTS_CHECK(ReadyStart::CrankSeconds >= 0.3 && ReadyStart::CrankSeconds <= 1.5);          // long enough to hear the starter, short enough that W is not dead for long
	EngineStarter E;
	E.CrankSeconds = ReadyStart::CrankSeconds;
	const ReadyStart R = ReadyToDriveState(true);
	E.S = R.Engine == EngineView::Cranking ? EngineStarter::State::Cranking : EngineStarter::State::Running;
	E.T = 0.0;
	HTS_CHECK(E.Starter() && !E.Ignition());
	for (int I = 0; I < 120 && !E.Ignition(); ++I) E.Update(1.0 / 60.0);
	HTS_CHECK(E.Ignition() && !E.Starter());
	// and the instant start is running at once
	HTS_CHECK(ReadyToDriveState(false).Engine == EngineView::Running);
}

HTS_TEST(HudView_The_Old_Cold_Start_Still_Prompts)
{
	// the test drives and the key tests keep the old start: engine off, handbrake on
	const DrivePrompt P = MakePrompt(EngineView::Off, true, false);
	HTS_CHECK(!P.Engine.empty() && !P.Brake.empty());
}

// ---- the cab view has its own gauges (QA 2026-10-27: the round overlay dials sat on top of the cab's instruments)

HTS_TEST(HudView_Cab_View_Hides_The_Overlay_Dials_And_Keeps_A_Small_Chip)
{
	const HudShape Cab = HudShapeFor(1, false);
	HTS_CHECK(!Cab.bDials && Cab.bCabChip);
	for (int V : { 2, 3, 4, 5, 6 }) { const HudShape S = HudShapeFor(V, false); HTS_CHECK(!S.bDials && S.bCabChip); }          // producer 6 Dec: no big round dials in any view, the small speed chip instead
	const HudShape Min = HudShapeFor(2, true);                                                                                   // the minimal HUD setting has its own readout
	HTS_CHECK(!Min.bDials && !Min.bCabChip);
	const HudShape MinCab = HudShapeFor(1, true);
	HTS_CHECK(!MinCab.bDials && !MinCab.bCabChip);
	const HudShape Bad = HudShapeFor(-5, false);
	HTS_CHECK(Bad.bDials && !Bad.bCabChip);
}

// ---- the hold-to-start ignition (producer 2026-10-27): the prompts say HOLD, name the clutch, say when the engine did not catch and show a hold to stop ----

HTS_TEST(HudView_Ignition_Prompts_Say_Hold_Name_The_Clutch_And_The_Failed_Catch)
{
	using Ignition::Hint;
	const Binding* Ign = Find(Action::Ignition);
	const Binding* Clutch = Find(Action::Clutch);
	HTS_REQUIRE(Ign && Clutch);
	const DrivePrompt Hold = MakePrompt(EngineView::Off, false, false, Hint::HoldToStart);
	HTS_CHECK(Has(Hold.Engine, "HOLD E to start"));
	HTS_CHECK_EQ(Hold.EngineKey, std::string(Prompt::EngineHoldKey));
	const DrivePrompt NeedClutch = MakePrompt(EngineView::Off, false, false, Hint::ClutchRequired);
	HTS_CHECK(Has(NeedClutch.Engine, "clutch") && Has(NeedClutch.Engine, "(Q)") && Has(NeedClutch.Engine, "HOLD E"));
	HTS_CHECK_EQ(NeedClutch.EngineKey, std::string(Prompt::EngineClutchKey));
	HTS_CHECK_EQ(NeedClutch.EngineArg, std::string("E"));
	HTS_CHECK_EQ(NeedClutch.EngineArg2, std::string("Q"));
	const DrivePrompt Pad = MakePrompt(EngineView::Off, false, true, Hint::ClutchRequired);
	HTS_CHECK(Has(Pad.Engine, "LB") && Has(Pad.Engine, Ign->PadLabel));                                       // the pad buttons (the clutch without its "(hold)")
	HTS_CHECK(Has(Pad.EngineArg2, "LB"));
	const DrivePrompt Fail = MakePrompt(EngineView::Off, false, false, Hint::DidNotCatch);
	HTS_CHECK(Has(Fail.Engine, "did not catch") && Has(Fail.Engine, "E"));
	HTS_CHECK_EQ(Fail.EngineKey, std::string(Prompt::EngineNoCatchKey));
	// a stall (Pure real: the sim killed the engine): the words say what to do, with the clutch and start labels of the table
	const DrivePrompt Stall = MakePrompt(EngineView::Off, false, false, Hint::Stalled);
	HTS_CHECK(Has(Stall.Engine, "STALLED") && Has(Stall.Engine, "(Q)") && Has(Stall.Engine, "HOLD E") && Has(Stall.Engine, "restart"));
	HTS_CHECK_EQ(Stall.EngineKey, std::string(Prompt::EngineStalledKey));
	HTS_CHECK_EQ(Stall.EngineArg, std::string("E"));
	HTS_CHECK_EQ(Stall.EngineArg2, std::string("Q"));
	HTS_CHECK(Has(MakePrompt(EngineView::Off, false, true, Hint::Stalled).EngineArg2, "LB"));
	HTS_CHECK(MakePrompt(EngineView::Running, false, false, Hint::Stalled).Engine.empty());                    // a running engine says nothing about a stall
	HTS_CHECK(Has(MakePrompt(EngineView::Cranking, false, false, Hint::Stalled).Engine, "STARTING"));          // the restart is on its way
	// cranking: STARTING whatever the hint says
	HTS_CHECK(Has(MakePrompt(EngineView::Cranking, false, false, Hint::Cranking).Engine, "STARTING"));
	// running: nothing, until the hold to stop is on its way
	HTS_CHECK(MakePrompt(EngineView::Running, false, false, Hint::None, 0.0).Engine.empty());
	HTS_CHECK(MakePrompt(EngineView::Running, false, false, Hint::None, 0.1).Engine.empty());              // a tap shows nothing
	const DrivePrompt Stopping = MakePrompt(EngineView::Running, false, false, Hint::None, 0.4);
	HTS_CHECK(Has(Stopping.Engine, "STOPPING"));
	HTS_CHECK_EQ(Stopping.EngineKey, std::string(Prompt::EngineStoppingKey));
	// the old three-argument call still means: engine off, the hold prompt
	HTS_CHECK(Has(MakePrompt(EngineView::Off, true, false).Engine, "HOLD E"));
}
