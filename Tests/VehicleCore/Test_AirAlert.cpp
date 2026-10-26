// The air-brake warnings of the HUD (Vehicle/Core/HtsVehAlerts.h): LOW AIR below 4.1 bar (60 psi, amber, flashing slowly, with the pressure and a buzzer hook) and SPRING BRAKES ON below 3.1 bar
// (45 psi, red, steady: the fail-safe brakes of the truck come on there, Core/HtsVehVehicle.cpp). Hysteresis so that a pressure that wobbles round a threshold does not flicker; bad numbers never
// raise a false alarm. Studio head's order 2026-10-27, from the truck-physics session's spring brakes.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehAlerts.h"

using namespace HtsVeh;

namespace
{
	AirAlert::Out Step(AirAlert& A, double Bar, double Dt = 0.05) { return A.Update(Bar, Dt); }
}

HTS_TEST(AirAlert_Quiet_With_A_Full_Tank)
{
	AirAlert A;
	for (int I = 0; I < 100; ++I)
	{
		const AirAlert::Out O = Step(A, 8.0);
		HTS_CHECK(!O.bLow && !O.bSpring && !O.bBuzzer && O.BuzzerEdge == 0);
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

HTS_TEST(AirAlert_Spring_Brakes_Indicator_Comes_At_3_1_Bar_And_Goes_At_3_5)
{
	AirAlert A;
	HTS_CHECK(!Step(A, 3.2).bSpring);
	HTS_CHECK(!Step(A, 3.1).bSpring);
	const AirAlert::Out O = Step(A, 3.09);
	HTS_CHECK(O.bSpring);
	HTS_CHECK(O.bLow);                                              // under 3.1 the air is also low: both are shown
	HTS_CHECK(Step(A, 3.4).bSpring);
	HTS_CHECK(!Step(A, 3.5).bSpring);
	HTS_CHECK(Step(A, 3.5).bLow);                                   // the springs are off again, the air is still low
}

HTS_TEST(AirAlert_Pressure_Wobbling_Round_A_Threshold_Does_Not_Flicker)
{
	for (double Centre : { Air::LowOnBar, Air::SpringOnBar })
	{
		AirAlert A;
		int Changes = 0;
		bool Prev = false;
		for (int I = 0; I < 2000; ++I)
		{
			const double Bar = Centre + ((I % 2) ? 0.05 : -0.05) + 0.02 * std::sin(I * 0.37);          // a compressor and a brake pedal at once
			const AirAlert::Out O = Step(A, Bar, 0.01);
			const bool Now = Centre == Air::LowOnBar ? O.bLow : O.bSpring;
			if (I > 0 && Now != Prev) ++Changes;
			Prev = Now;
		}
		HTS_CHECK(Changes <= 1);                                    // it came on once and stayed
	}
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

HTS_TEST(AirAlert_Spring_Brakes_Indicator_Is_Steady_Not_Flashing)
{
	AirAlert A;
	for (int I = 0; I < 500; ++I)
	{
		const AirAlert::Out O = Step(A, 2.0, 0.01);
		HTS_CHECK(O.bSpring);
		HTS_CHECK(O.bSpringVisible);
	}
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
	const std::vector<Alert> L = AirLines(Step(A, 2.46), 2.46);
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
	for (const char* K : { Air::LowKey, Air::SpringKey, Prompt::EngineOffKey, Prompt::StartingKey, Prompt::HandbrakeKey })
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
	for (int I = 0; I < 50; ++I) { const AirAlert::Out O = Step(A, Nan); HTS_CHECK(!O.bLow && !O.bSpring && O.BuzzerEdge == 0); }
	HTS_CHECK(!Step(A, Inf).bLow);
	HTS_CHECK(!Step(A, 1e300).bLow);
	// ... and an alarm that is on stays on through a NaN, without a second buzzer event
	AirAlert B;
	HTS_CHECK(Step(B, 3.0).bSpring);
	const AirAlert::Out N = Step(B, Nan);
	HTS_CHECK(N.bSpring && N.bLow && N.BuzzerEdge == 0);
	// a negative pressure is an empty tank: spring brakes on
	AirAlert C;
	HTS_CHECK(Step(C, -5.0).bSpring);
	// a bad time step (NaN, negative, huge) neither crashes nor freezes the flash
	AirAlert D;
	Step(D, 3.0);
	for (double Dt : { Nan, -1.0, 0.0, 1e9, 1e-12 }) { const AirAlert::Out O = D.Update(3.0, Dt); HTS_CHECK(O.bLow); }
	// the lines of a bad pressure
	HTS_CHECK(AirLines(Step(D, 3.0), Nan).size() == 2);             // the text never prints "nan": it prints what the state says
	for (const Alert& L : AirLines(Step(D, 3.0), Nan)) HTS_CHECK(L.English.find("nan") == std::string::npos && L.English.find("inf") == std::string::npos);
}

HTS_TEST(AirAlert_A_Truck_Loaded_With_A_Low_Tank_Alarms_At_Once_And_Reset_Clears)
{
	AirAlert A;
	const AirAlert::Out O = Step(A, 2.0);                           // a saved game or a trailer joint can start low
	HTS_CHECK(O.bLow && O.bSpring && O.BuzzerEdge == 1);
	A.Reset();
	const AirAlert::Out Q = Step(A, 8.0);
	HTS_CHECK(!Q.bLow && !Q.bSpring && Q.BuzzerEdge == 0);
}

HTS_TEST(AirAlert_Thresholds_Are_Ordered_Like_The_Physics)
{
	// Core/HtsVehVehicle.cpp: the spring brakes come on between 3.1 bar (45 psi, they start) and 1.4 bar (20 psi, fully on); the warning must come first, at 4.1 bar (60 psi)
	HTS_CHECK_NEAR(Air::SpringOnBar, 3.1, 1e-12);
	HTS_CHECK_NEAR(Air::LowOnBar, 4.1, 1e-12);
	HTS_CHECK(Air::LowOnBar - Air::SpringOnBar >= 0.8);               // room to react before the brakes act
	HTS_CHECK(Air::LowOffBar > Air::LowOnBar && Air::SpringOffBar > Air::SpringOnBar);
	HTS_CHECK(Air::SpringOffBar < Air::LowOnBar);                      // the spring hysteresis never reaches over the warning
}

HTS_TEST(AirAlert_Prompts_Carry_Keys_And_The_Key_Label_As_Argument)
{
	const DrivePrompt P = MakePrompt(EngineView::Off, true, false);
	HTS_CHECK_EQ(P.EngineKey, std::string(Prompt::EngineOffKey));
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
