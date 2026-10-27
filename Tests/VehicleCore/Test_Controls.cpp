// The control table of the truck (Vehicle/Core/HtsVehControls.h): no key is used by two actions, every action has a label and a help text, the parked keys are reserved, and the markdown
// of the table for Docs/DRIVING.md can be printed (run_tests.bat --filter Controls --verbose --set md=1).
#include "HtsTest.h"
#include <map>
#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/Core/HtsVehView.h"

using namespace HtsVeh;

HTS_TEST(Controls_No_Key_Is_Used_Twice)
{
	const std::vector<std::string> C = Collisions();
	for (const std::string& S : C) std::printf("    collision: %s\n", S.c_str());
	HTS_CHECK(C.empty());
}

HTS_TEST(Controls_Every_Action_Is_In_The_Table_With_Words)
{
	for (int I = 0; I < static_cast<int>(Action::Count); ++I)
	{
		const Binding* B = Find(static_cast<Action>(I));
		HTS_CHECK(B != nullptr);
		if (!B) continue;
		HTS_CHECK(B->Help && *B->Help);
		HTS_CHECK(B->KeyLabel && *B->KeyLabel);
		HTS_CHECK(B->Key1 || B->Key2 || B->Pad);
	}
	// the parked actions keep their keys but have no gamepad button
	for (Action A : { Action::Headlights, Action::HighBeam, Action::IndicatorLeft, Action::IndicatorRight, Action::Hazards, Action::Wipers })
	{
		const Binding* B = Find(A);
		HTS_CHECK(B && std::string(B->Group) == "reserved" && B->Key1);
	}
}

HTS_TEST(Controls_Gamepad_Reaches_Every_Drive_Action)
{
	// the gamepad parity the producer asked for: horn, ignition, shifts, exhaust brake, diff lock, camera, map and pause are on buttons
	for (Action A : { Action::Throttle, Action::Brake, Action::SteerRight, Action::ParkingBrake, Action::ReverseToggle, Action::GearboxMode, Action::ShiftUp, Action::ShiftDown, Action::ExhaustBrake,
		Action::DiffLock, Action::Horn, Action::Ignition, Action::CameraToggle, Action::LookBack, Action::Look, Action::ResetUpright, Action::WorldMap, Action::Pause })
	{
		const Binding* B = Find(A);
		HTS_CHECK(B && B->Pad && *B->Pad);
	}
	std::printf("    keyboard help: %s\n", HelpLine(false, "drive").c_str());
	std::printf("    gamepad help:  %s\n", HelpLine(true, "drive").c_str());
	if (HtsTest::Setting("md") == "1") std::printf("%s", MarkdownTable().c_str());
}

HTS_TEST(Controls_Engine_Start_On_E_Gears_On_Left_Shift_And_Left_Ctrl)
{
	// producer 2026-10-24: E starts / stops the engine; the gears moved to the mouse wheel and the keys , . ; R stays reverse; K and Q are free in the game
	const Binding* Ign = Find(Action::Ignition);
	HTS_REQUIRE(Ign && Ign->Key1);
	HTS_CHECK_EQ(std::string(Ign->Key1), std::string("E"));
	const Binding* Up = Find(Action::ShiftUp);
	const Binding* Down = Find(Action::ShiftDown);
	HTS_REQUIRE(Up && Down && Up->Key1 && Down->Key1);
	HTS_CHECK_EQ(std::string(Up->Key1), std::string("LeftShift"));
	HTS_CHECK(Up->Key2 == nullptr);                                                  // the wheel and PageUp are gone (producer): one key each
	HTS_CHECK_EQ(std::string(Down->Key1), std::string("LeftControl"));
	HTS_CHECK(Down->Key2 == nullptr);
	const Binding* Rev = Find(Action::ReverseToggle);
	HTS_CHECK(Rev && std::string(Rev->Key1) == "R");
	for (int I = 0; I < static_cast<int>(Action::Count); ++I)
	{
		const Binding* B = Find(static_cast<Action>(I));
		if (!B || std::string(B->Group) == "pause") continue;
		// K was free until the high beam moved there (2026-10-27, G became the transfer range); Q is the clutch since the producer order of 2026-10-27 (evening)
		for (const char* K : { B->Key1, B->Key2 }) { HTS_CHECK(!K || std::string(K) != "K" || B->Id == Action::HighBeam); HTS_CHECK(!K || std::string(K) != "Q" || B->Id == Action::Clutch); }
	}
}

// ---- gamepad key contexts and the transfer range (2026-10-27) -------------------------------------------------------------------------------------------------------------------------

namespace
{
	Binding Row(Action Id, const char* Group, const char* Key1, const char* Pad, const char* PadContext = nullptr)
	{
		return Binding{ Id, Group, Key1, nullptr, Pad, "x", "y", "help", PadContext };
	}
}

HTS_TEST(Controls_Two_Actions_In_The_Same_Context_Cannot_Share_A_Key)
{
	// the same keyboard key twice: a collision
	HTS_CHECK(!Collisions({ Row(Action::Throttle, "drive", "W", nullptr), Row(Action::Brake, "drive", "W", nullptr) }).empty());
	// the same pad key twice, no context on either: a collision
	HTS_CHECK(!Collisions({ Row(Action::Throttle, "drive", "W", "Gamepad_DPad_Up"), Row(Action::Brake, "drive", "S", "Gamepad_DPad_Up") }).empty());
	// the same pad key twice, both "auto": a collision
	HTS_CHECK(!Collisions({ Row(Action::Throttle, "drive", "W", "Gamepad_DPad_Up", "auto"), Row(Action::Brake, "drive", "S", "Gamepad_DPad_Up", "auto") }).empty());
	// the same pad key, one without a context (live always) and one "auto": a collision
	HTS_CHECK(!Collisions({ Row(Action::Throttle, "drive", "W", "Gamepad_DPad_Up"), Row(Action::Brake, "drive", "S", "Gamepad_DPad_Up", "auto") }).empty());
	// the same pad key in two DIFFERENT contexts is the one allowed overlap
	HTS_CHECK(Collisions({ Row(Action::Throttle, "drive", "W", "Gamepad_DPad_Up", "manual"), Row(Action::Brake, "drive", "S", "Gamepad_DPad_Up", "auto") }).empty());
	// the context belongs to the pad key only: the same KEYBOARD key twice collides whatever the contexts
	HTS_CHECK(!Collisions({ Row(Action::Throttle, "drive", "W", "Gamepad_DPad_Up", "manual"), Row(Action::Brake, "drive", "W", "Gamepad_DPad_Down", "auto") }).empty());
	// the pause context stays apart from the game, as before
	HTS_CHECK(Collisions({ Row(Action::Throttle, "drive", "R", nullptr), Row(Action::PauseRestart, "pause", "R", nullptr) }).empty());
}

HTS_TEST(Controls_Only_The_Shift_And_Range_Pad_Keys_Overlap_In_The_Real_Table)
{
	// the real table has exactly two overlaps: D-pad up / down are the manual shifts and the automatic range switch; the left bumper is the clutch (manual) and the exhaust brake (automatic)
	std::map<std::string, int> Users;
	for (const Binding& B : Bindings()) if (B.Pad && std::string(B.Group) != "pause") ++Users[B.Pad];
	int Overlaps = 0;
	for (const auto& U : Users) if (U.second > 1) { ++Overlaps; HTS_CHECK(U.first == "Gamepad_DPad_Up" || U.first == "Gamepad_DPad_Down" || U.first == "Gamepad_LeftShoulder"); }
	HTS_CHECK_EQ(Overlaps, 3);
	const Binding* Up = Find(Action::ShiftUp);
	const Binding* Down = Find(Action::ShiftDown);
	const Binding* High = Find(Action::RangeHigh);
	const Binding* Low = Find(Action::RangeLow);
	HTS_REQUIRE(Up && Down && High && Low);
	HTS_CHECK_EQ(std::string(Up->Pad), std::string("Gamepad_DPad_Up"));
	HTS_CHECK_EQ(std::string(Down->Pad), std::string("Gamepad_DPad_Down"));
	HTS_CHECK_EQ(std::string(High->Pad), std::string("Gamepad_DPad_Up"));
	HTS_CHECK_EQ(std::string(Low->Pad), std::string("Gamepad_DPad_Down"));
	HTS_CHECK_EQ(std::string(Up->PadContext), std::string("manual"));
	HTS_CHECK_EQ(std::string(Down->PadContext), std::string("manual"));
	HTS_CHECK_EQ(std::string(High->PadContext), std::string("auto"));
	HTS_CHECK_EQ(std::string(Low->PadContext), std::string("auto"));
	// the keyboard mapping of the shifts is unchanged
	HTS_CHECK_EQ(std::string(Up->Key1), std::string("LeftShift"));
	HTS_CHECK(Up->Key2 == nullptr);                                                  // the wheel and PageUp are gone (producer): one key each
	HTS_CHECK_EQ(std::string(Down->Key1), std::string("LeftControl"));
	HTS_CHECK(Down->Key2 == nullptr);
	HTS_CHECK(Collisions().empty());
}

HTS_TEST(Controls_G_Toggles_The_Transfer_Range_And_The_High_Beam_Moved_To_K)
{
	const Binding* Range = Find(Action::RangeToggle);
	const Binding* Beam = Find(Action::HighBeam);
	HTS_REQUIRE(Range && Beam && Range->Key1 && Beam->Key1);
	HTS_CHECK_EQ(std::string(Range->Key1), std::string("G"));
	HTS_CHECK_EQ(std::string(Range->Group), std::string("drive"));
	HTS_CHECK_EQ(std::string(Beam->Key1), std::string("K"));         // the signal id (Action::HighBeam, the traffic's headlight signal) is unchanged: only the key moved
	HTS_CHECK_EQ(std::string(Beam->KeyLabel), std::string("K"));
	// G is used by nothing else
	int Users = 0;
	for (const Binding& B : Bindings()) for (const char* K : { B.Key1, B.Key2 }) if (K && std::string(K) == "G" && std::string(B.Group) != "pause") ++Users;
	HTS_CHECK_EQ(Users, 1);
	// the range actions have words in the table and the gamepad can reach range high and low
	for (Action A : { Action::RangeToggle, Action::RangeHigh, Action::RangeLow }) { const Binding* B = Find(A); HTS_CHECK(B && B->Help && *B->Help && B->KeyLabel && *B->KeyLabel); }
}

HTS_TEST(Controls_A_Pad_Context_Is_Live_Only_In_Its_Gearbox_Mode)
{
	HTS_CHECK(PadContextLive(nullptr, true) && PadContextLive(nullptr, false));          // no context: always live
	HTS_CHECK(PadContextLive("auto", true) && !PadContextLive("auto", false));
	HTS_CHECK(!PadContextLive("manual", true) && PadContextLive("manual", false));
	HTS_CHECK(PadContextLive("something else", true));                                   // an unknown context never silences a key
	// D-pad up in either mode reaches exactly one of the two actions
	for (bool bAuto : { true, false })
	{
		int Live = 0;
		for (Action A : { Action::ShiftUp, Action::RangeHigh }) { const Binding* B = Find(A); HTS_REQUIRE(B); if (PadContextLive(B->PadContext, bAuto)) ++Live; }
		HTS_CHECK_EQ(Live, 1);
		Live = 0;
		for (Action A : { Action::ShiftDown, Action::RangeLow }) { const Binding* B = Find(A); HTS_REQUIRE(B); if (PadContextLive(B->PadContext, bAuto)) ++Live; }
		HTS_CHECK_EQ(Live, 1);
	}
}

HTS_TEST(Controls_Mini_Map_Key_Is_Tab_M_Stays_The_World_Map)
{
	// 2026-10-27: tap Tab shows / hides the mini map, hold Tab shows the big one; M is the world map (and the pad's View button), so the mini map does not take it
	const Binding* Map = Find(Action::MiniMap);
	const Binding* World = Find(Action::WorldMap);
	HTS_REQUIRE(Map && World && Map->Key1 && World->Key1);
	HTS_CHECK_EQ(std::string(Map->Key1), std::string("Tab"));
	HTS_CHECK_EQ(std::string(World->Key1), std::string("M"));
	HTS_CHECK_EQ(std::string(Map->KeyLabel), std::string("Tab"));
	HTS_CHECK(Map->Help && std::string(Map->Help).find("mini map") != std::string::npos);
	HTS_CHECK(Collisions().empty());
	int Users = 0;
	for (const Binding& B : Bindings()) for (const char* K : { B.Key1, B.Key2 }) if (K && std::string(K) == "Tab") ++Users;
	HTS_CHECK_EQ(Users, 1);
	HTS_CHECK_EQ(HtsVeh::ViewOfAction(Action::MiniMap), 0);                                     // not one of the seven camera views
}

HTS_TEST(Controls_Clutch_Is_Q_Shifts_On_Shift_And_Ctrl_The_Exhaust_Brake_Is_J)
{
	// producer 2026-10-27: the clutch on Left Shift held (the left hand rests on WASD, the shifts are the mouse wheel), the pad's left bumper in the manual gearbox; the exhaust brake gives way
	const Binding* Cl = Find(Action::Clutch);
	HTS_REQUIRE(Cl && Cl->Key1 && Cl->Pad && Cl->PadContext);
	HTS_CHECK_EQ(std::string(Cl->Key1), std::string("Q"));
	HTS_CHECK_EQ(std::string(Cl->Pad), std::string("Gamepad_LeftShoulder"));
	HTS_CHECK_EQ(std::string(Cl->PadContext), std::string("manual"));
	HTS_CHECK_EQ(std::string(Cl->Group), std::string("drive"));
	const Binding* Ex = Find(Action::ExhaustBrake);
	HTS_REQUIRE(Ex && Ex->Key1 && Ex->Pad && Ex->PadContext);
	HTS_CHECK_EQ(std::string(Ex->Key1), std::string("J"));
	HTS_CHECK_EQ(std::string(Ex->Pad), std::string("Gamepad_LeftShoulder"));               // the same bumper, the other gearbox mode
	HTS_CHECK_EQ(std::string(Ex->PadContext), std::string("auto"));
	HTS_CHECK(Collisions().empty());
	// the start key is a hold now: the help says so
	const Binding* Ign = Find(Action::Ignition);
	HTS_REQUIRE(Ign && Ign->Help);
	HTS_CHECK(std::string(Ign->Help).find("hold") != std::string::npos);
}
