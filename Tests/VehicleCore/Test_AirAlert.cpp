// The air-brake warnings of the HUD (Vehicle/Core/HtsVehAlerts.h): LOW AIR below 4.1 bar (60 psi, amber, flashing slowly, with the pressure and a buzzer hook) and the spring-brake indicator,
// which follows the sim's own outputs (bSpringBrakeOn, SpringBrakeShare, bParkingBrake: the physics session's spring brakes, 3.1 .. 1.4 bar): red SPRING BRAKES ON when the air has applied them,
// amber SPRING BRAKES nn % while they are coming on. Hysteresis so that a pressure that wobbles round a threshold does not flicker; bad numbers never raise a false alarm.
// Studio head's order 2026-10-27.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehAlerts.h"

using namespace HtsVeh;

namespace
{
	AirAlert::Out Step(AirAlert& A, double Bar, double Dt = 0.05, double Share = 0.0, bool bOn = false, bool bSwitch = false) { return A.Update(Bar, Dt, SpringIn{ Share, bOn, bSwitch }); }
}

HTS_TEST(AirAlert_Quiet_With_A_Full_Tank)
{
	AirAlert A;
	for (int I = 0; I < 100; ++I)
	{
		const AirAlert::Out O = Step(A, 8.0);
		HTS_CHECK(!O.bLow && !O.bSpring && !O.bSpringPartial && !O.bBuzzer && O.BuzzerEdge == 0);
	}
	HTS_CHECK(AirLines(Step(A, 8.0), 8.0).empty());
}

HTS_TEST(AirAlert_Low_Air_Comes_At_4_1_Bar_And_Goes_At_4_5)
{
	AirAlert A;
	HTS_CHECK(!Step(A, 4.2).bLow);
	HTS_CHECK(!Step(A, 4.1).bLow);                                  // 4.1 is not below 4.1
	HTS_CHECK(Step(A, 4.09).bLow);
	HTS_CHECK(Step(A, 4.3).bLow);                                   // it stays until the pressure is back well above (no flicker)
	HTS_CHECK(Step(A, 4.49).bLow);
	HTS_CHECK(!Step(A, 4.5).bLow);
	HTS_CHECK(!Step(A, 4.2).bLow);                                  // and it does not come back until the pressure falls under 4.1 again
}

HTS_TEST(AirAlert_Spring_Brakes_Indicator_Follows_The_Sim_Not_A_Pressure_Guess)
{
	// the air alone, at any pressure, never raises the spring indicator: only the sim's output does
	AirAlert A;
	HTS_CHECK(!Step(A, 2.0).bSpring);
	HTS_CHECK(!Step(A, 0.0).bSpringPartial);
	// the sim says: the springs hold, from low air, the switch of the driver off
	const AirAlert::Out O = Step(A, 2.0, 0.05, 1.0, true, false);
	HTS_CHECK(O.bSpring && !O.bSpringPartial);
	HTS_CHECK(O.bLow);                                              // the air is low too: both lines
	// the springs let go again when the air is back (share back to 0)
	const AirAlert::Out Q = Step(A, 6.0, 0.05, 0.0, false, false);
	HTS_CHECK(!Q.bSpring && !Q.bSpringPartial);
}

HTS_TEST(AirAlert_The_Parking_Brake_Switch_Is_Not_Announced_Twice)
{
	// the parking-brake switch holds the springs too (bSpringBrakeOn is true): that is "HANDBRAKE ON - press Space", not a red SPRING BRAKES ON
	AirAlert A;
	const AirAlert::Out O = Step(A, 8.0, 0.05, 1.0, true, true);
	HTS_CHECK(!O.bSpring && !O.bSpringPartial);
	// the switch on while the air is low: still no red line (the prompt says it), the low air is shown
	const AirAlert::Out P = Step(A, 3.0, 0.05, 1.0, true, true);
	HTS_CHECK(!P.bSpring && P.bLow);
	// the driver lets the switch go with the air still low: the springs stay on, now from the air: red
	const AirAlert::Out Q = Step(A, 3.0, 0.05, 1.0, true, false);
	HTS_CHECK(Q.bSpring);
}

HTS_TEST(AirAlert_Partial_Application_Shows_Amber_With_The_Percentage)
{
	AirAlert A;
	HTS_CHECK(!Step(A, 3.1, 0.05, 0.0).bSpringPartial);
	HTS_CHECK(!Step(A, 3.05, 0.05, 0.03).bSpringPartial);           // a hair of share is not shown
	const AirAlert::Out O = Step(A, 2.9, 0.05, 0.12);
	HTS_CHECK(O.bSpringPartial && !O.bSpring);
	HTS_CHECK_EQ(O.SpringPercent, 12);
	const AirAlert::Out Q = Step(A, 2.2, 0.05, 0.6, true, false);   // over a half the sim says "on": red replaces amber
	HTS_CHECK(Q.bSpring && !Q.bSpringPartial);
	// the lines
	AirAlert B;
	const std::vector<Alert> L = AirLines(Step(B, 2.9, 0.05, 0.4, false, false), 2.9);
	HTS_REQUIRE(L.size() == 2);
	HTS_CHECK_EQ(L[1].English, std::string("SPRING BRAKES 40 %"));
	HTS_CHECK_EQ(L[1].Key, std::string("hud.air.spring_part"));
	HTS_REQUIRE(L[1].Args.size() == 1);
	HTS_CHECK_EQ(L[1].Args[0], std::string("40"));
	HTS_CHECK(L[1].Kind == AlertKind::Amber && !L[1].bFlashes);
}

HTS_TEST(AirAlert_Spring_Lines_Do_Not_Flicker_When_The_Share_Wobbles)
{
	// the share rises smoothly with falling pressure; a compressor and a pedal make it wobble round the edges
	for (double Centre : { 0.05, 0.5 })
	{
		AirAlert A;
		int Changes = 0;
		bool Prev = false;
		for (int I = 0; I < 2000; ++I)
		{
			const double Share = Centre + ((I % 2) ? 0.012 : -0.012) + 0.005 * std::sin(I * 0.37);
			const bool bOn = Share > 0.5;                            // the sim: "on" over a half
			const AirAlert::Out O = Step(A, 2.5, 0.01, Share, bOn, false);
			const bool Now = O.bSpring || O.bSpringPartial;
			if (I > 0 && Now != Prev) ++Changes;
			Prev = Now;
		}
		HTS_CHECK(Changes <= 1);
	}
	// the red line over the 0.5 edge
	AirAlert B;
	int Flips = 0;
	bool PrevRed = false;
	for (int I = 0; I < 2000; ++I)
	{
		const double Share = 0.5 + ((I % 2) ? 0.02 : -0.02);
		const AirAlert::Out O = Step(B, 2.5, 0.01, Share, Share > 0.5, false);
		if (I > 0 && O.bSpring != PrevRed) ++Flips;
		PrevRed = O.bSpring;
	}
	HTS_CHECK(Flips <= 1);
}

HTS_TEST(AirAlert_Pressure_Wobbling_Round_The_Low_Air_Threshold_Does_Not_Flicker)
{
	AirAlert A;
	int Changes = 0;
	bool Prev = false;
	for (int I = 0; I < 2000; ++I)
	{
		const double Bar = Air::LowOnBar + ((I % 2) ? 0.05 : -0.05) + 0.02 * std::sin(I * 0.37);          // a compressor and a brake pedal at once
		const AirAlert::Out O = Step(A, Bar, 0.01);
		if (I > 0 && O.bLow != Prev) ++Changes;
		Prev = O.bLow;
	}
	HTS_CHECK(Changes <= 1);                                        // it came on once and stayed
}

HTS_TEST(AirAlert_Low_Air_Flashes_Slowly_And_Starts_Visible)
{
	AirAlert A;
	const AirAlert::Out First = Step(A, 3.9, 0.016);
	HTS_CHECK(First.bLow && First.bFlashOn);                        // the first frame of the warning is visible, not the dark half of a cycle
	int OnFrames = 0, Frames = 0, Flips = 0;
	bool Prev = true;
	for (int I = 0; I < 1200; ++I)                                  // 12 s at 100 Hz
	{
		const AirAlert::Out O = Step(A, 3.9, 0.01);
		OnFrames += O.bFlashOn ? 1 : 0; ++Frames;
		if (O.bFlashOn != Prev) ++Flips;
		Prev = O.bFlashOn;
	}
	const double Duty = static_cast<double>(OnFrames) / Frames;
	std::printf("    flash: period %.2f s, %d flips in 12 s, duty %.2f\n", Air::FlashPeriodS, Flips, Duty);
	HTS_CHECK(Duty > 0.5 && Duty < 0.8);
	HTS_CHECK(Flips >= 18 && Flips <= 22);                          // 10 cycles of 1.2 s in 12 s, two flips each: slow (under 1 Hz), never a strobe
	HTS_CHECK(Air::FlashPeriodS >= 1.0);
}

HTS_TEST(AirAlert_Buzzer_Event_Once_On_And_Once_Off)
{
	AirAlert A;
	int On = 0, Off = 0;
	auto Count = [&](const AirAlert::Out& O) { if (O.BuzzerEdge > 0) ++On; if (O.BuzzerEdge < 0) ++Off; };
	for (double Bar : { 8.0, 6.0, 4.5, 4.0, 3.9, 3.0, 2.0, 3.0, 4.0, 4.3, 4.6, 5.0, 8.0 })
	{
		for (int I = 0; I < 20; ++I) { const AirAlert::Out O = Step(A, Bar); Count(O); HTS_CHECK(O.bBuzzer == O.bLow); }
	}
	HTS_CHECK_EQ(On, 1);
	HTS_CHECK_EQ(Off, 1);
	HTS_CHECK(std::string(Air::BuzzerEvent).size() > 4);
	HTS_CHECK(std::string(Air::BuzzerEvent).find("air") != std::string::npos);
}

HTS_TEST(AirAlert_Lines_For_Low_Air_Only)
{
	AirAlert A;
	const std::vector<Alert> L = AirLines(Step(A, 3.84), 3.84);
	HTS_REQUIRE(L.size() == 1);
	HTS_CHECK_EQ(L[0].English, std::string("LOW AIR 3.8 bar"));
	HTS_CHECK_EQ(L[0].Key, std::string("hud.air.low"));
	HTS_REQUIRE(L[0].Args.size() == 1);
	HTS_CHECK_EQ(L[0].Args[0], std::string("3.8"));
	HTS_CHECK(L[0].Kind == AlertKind::Amber);
	HTS_CHECK(L[0].bFlashes);
}

HTS_TEST(AirAlert_Lines_For_Spring_Brakes_Come_After_Low_Air_In_Red)
{
	AirAlert A;
	const std::vector<Alert> L = AirLines(Step(A, 2.46, 0.05, 0.9, true, false), 2.46);
	HTS_REQUIRE(L.size() == 2);
	HTS_CHECK_EQ(L[0].English, std::string("LOW AIR 2.5 bar"));
	HTS_CHECK_EQ(L[1].English, std::string("SPRING BRAKES ON"));
	HTS_CHECK_EQ(L[1].Key, std::string("hud.air.spring"));
	HTS_CHECK(L[1].Args.empty());
	HTS_CHECK(L[1].Kind == AlertKind::Red);
	HTS_CHECK(!L[1].bFlashes);
}

HTS_TEST(AirAlert_Every_Key_Has_A_Dotted_Lower_Case_Name_Like_The_UI_Table)
{
	for (const char* K : { Air::LowKey, Air::SpringKey, Air::SpringPartKey, Prompt::EngineOffKey, Prompt::StartingKey, Prompt::HandbrakeKey })
	{
		const std::string S = K;
		HTS_CHECK(S.rfind("hud.", 0) == 0);
		for (char C : S) HTS_CHECK((C >= 'a' && C <= 'z') || C == '.' || C == '_' || (C >= '0' && C <= '9'));
	}
}

HTS_TEST(AirAlert_Break_Attempt_Bad_Numbers_Never_Raise_A_False_Alarm)
{
	const double Nan = std::nan(""), Inf = HUGE_VAL;
	AirAlert A;
	// a NaN pressure (a sim that has not stepped yet) holds the state: quiet stays quiet
	for (int I = 0; I < 50; ++I) { const AirAlert::Out O = Step(A, Nan, 0.05, Nan); HTS_CHECK(!O.bLow && !O.bSpring && !O.bSpringPartial && O.BuzzerEdge == 0); }
	HTS_CHECK(!Step(A, Inf).bLow);
	HTS_CHECK(!Step(A, 1e300).bLow);
	HTS_CHECK(!Step(A, 8.0, 0.05, Inf).bSpringPartial);             // an infinite share is a bad number, not 100 %
	HTS_CHECK(!Step(A, 8.0, 0.05, -3.0).bSpringPartial);
	// ... and an alarm that is on stays on through a NaN, without a second buzzer event
	AirAlert B;
	HTS_CHECK(Step(B, 3.0, 0.05, 1.0, true, false).bSpring);
	const AirAlert::Out N = Step(B, Nan, 0.05, Nan, true, false);
	HTS_CHECK(N.bSpring && N.bLow && N.BuzzerEdge == 0);
	// a negative pressure is an empty tank
	AirAlert C;
	HTS_CHECK(Step(C, -5.0).bLow);
	// a bad time step (NaN, negative, huge) neither crashes nor freezes the flash
	AirAlert D;
	Step(D, 3.0, 0.05, 1.0, true, false);
	for (double Dt : { Nan, -1.0, 0.0, 1e9, 1e-12 }) { const AirAlert::Out O = D.Update(3.0, Dt, SpringIn{ 1.0, true, false }); HTS_CHECK(O.bLow && O.bSpring); }
	// the lines of a bad pressure never print "nan" or "inf"
	for (const Alert& L : AirLines(Step(D, 3.0, 0.05, 1.0, true, false), Nan)) HTS_CHECK(L.English.find("nan") == std::string::npos && L.English.find("inf") == std::string::npos);
	HTS_CHECK(AirLines(Step(D, 3.0, 0.05, 1.0, true, false), Nan).size() == 2);
}

HTS_TEST(AirAlert_A_Truck_Loaded_With_A_Low_Tank_Alarms_At_Once_And_Reset_Clears)
{
	AirAlert A;
	const AirAlert::Out O = Step(A, 2.0, 0.05, 1.0, true, false);     // a saved game or a trailer joint can start low
	HTS_CHECK(O.bLow && O.bSpring && O.BuzzerEdge == 1);
	A.Reset();
	const AirAlert::Out Q = Step(A, 8.0);
	HTS_CHECK(!Q.bLow && !Q.bSpring && Q.BuzzerEdge == 0);
}

HTS_TEST(AirAlert_Warning_Comes_Before_The_Spring_Brakes_Start)
{
	// Core/HtsVehVehicle.cpp: the spring brakes start to come on at 3.1 bar (45 psi) and are fully on at 1.4 bar (20 psi); the warning must come first, at 4.1 bar (60 psi)
	HTS_CHECK_NEAR(Air::LowOnBar, 4.1, 1e-12);
	HTS_CHECK(Air::LowOnBar - 3.1 >= 0.8);                           // room to react before the brakes act
	HTS_CHECK(Air::LowOffBar > Air::LowOnBar);
}

HTS_TEST(AirAlert_Prompts_Carry_Keys_And_The_Key_Label_As_Argument)
{
	const DrivePrompt P = MakePrompt(EngineView::Off, true, false);
	HTS_CHECK_EQ(P.EngineKey, std::string(Prompt::EngineHoldKey));
	HTS_CHECK_EQ(P.EngineArg, std::string("E"));
	HTS_CHECK_EQ(P.BrakeKey, std::string(Prompt::HandbrakeKey));
	HTS_CHECK_EQ(P.BrakeArg, std::string("Space"));
	const DrivePrompt Pad = MakePrompt(EngineView::Off, true, true);
	HTS_CHECK_EQ(Pad.EngineArg, std::string("D-pad left"));
	HTS_CHECK_EQ(Pad.BrakeArg, std::string("X"));
	const DrivePrompt S = MakePrompt(EngineView::Cranking, false, false);
	HTS_CHECK_EQ(S.EngineKey, std::string(Prompt::StartingKey));
	HTS_CHECK(S.EngineArg.empty());
	const DrivePrompt Q = MakePrompt(EngineView::Running, false, false);
	HTS_CHECK(Q.EngineKey.empty() && Q.BrakeKey.empty());
}
