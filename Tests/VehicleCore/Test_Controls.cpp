// The control table of the truck (Vehicle/Core/HtsVehControls.h): no key is used by two actions, every action has a label and a help text, the parked keys are reserved, and the markdown
// of the table for Docs/DRIVING.md can be printed (run_tests.bat --filter Controls --verbose --set md=1).
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehControls.h"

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
