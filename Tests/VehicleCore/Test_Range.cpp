// The transfer-range indicator of the HUD (Vehicle/Core/HtsVehRange.h): "H" / "L" next to the gear (amber when L), the short message LOW RANGE when the automatic box selects the low range by itself
// for a steep start, and the refusal message when the driver asks for a change while the truck rolls. Studio head's order 2026-10-27 (the Yak becomes the KrAZ class with a 2-speed transfer case).
// The logic is plain C++ and does not read the sim: the pawn feeds it the range the sim reports.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehRange.h"
#include "Vehicle/Core/HtsVehTypes.h"

using namespace HtsVeh;

namespace
{
	RangeIndicator::Out Step(RangeIndicator& R, bool bLow, bool bAuto = false, double Dt = 0.05) { return R.Update(bLow, bAuto, Dt); }
}

HTS_TEST(Range_Starts_In_High_Range_And_Says_Nothing)
{
	RangeIndicator R;
	for (int I = 0; I < 50; ++I)
	{
		const RangeIndicator::Out O = Step(R, false);
		HTS_CHECK(!O.bLow && O.Letter == 'H' && !O.bAmber && !O.bAutoMessage && !O.bRefusedMessage);
	}
}

HTS_TEST(Range_Low_Shows_L_In_Amber_After_The_Debounce)
{
	RangeIndicator R;
	Step(R, false);
	// the letter follows a real change (stable for 0.15 s), not the first frame of it
	RangeIndicator::Out O = Step(R, true, false, 0.05);
	HTS_CHECK(O.Letter == 'H');
	O = Step(R, true, false, 0.05);
	HTS_CHECK(O.Letter == 'H');
	O = Step(R, true, false, 0.06);
	HTS_CHECK(O.Letter == 'L' && O.bLow && O.bAmber);
	// back to high the same way
	for (int I = 0; I < 2; ++I) O = Step(R, false, false, 0.05);
	HTS_CHECK(O.Letter == 'L');
	O = Step(R, false, false, 0.06);
	HTS_CHECK(O.Letter == 'H' && !O.bAmber);
}

HTS_TEST(Range_First_Reading_Is_Shown_At_Once)
{
	// a truck loaded in low range: no 0.15 s of a wrong letter at the start
	RangeIndicator R;
	const RangeIndicator::Out O = Step(R, true, false, 0.016);
	HTS_CHECK(O.Letter == 'L' && O.bAmber);
}

HTS_TEST(Range_A_Flickering_Report_Does_Not_Flicker_The_Letter)
{
	RangeIndicator R;
	Step(R, false);
	int Changes = 0;
	char Prev = 'H';
	for (int I = 0; I < 2000; ++I)
	{
		const RangeIndicator::Out O = Step(R, (I % 2) == 0, false, 0.01);                // the sim flips every step (a bad shift between two ranges)
		if (O.Letter != Prev) ++Changes;
		Prev = O.Letter;
	}
	HTS_CHECK_EQ(Changes, 0);
}

HTS_TEST(Range_Auto_Low_Range_Shows_The_Message_Once_For_Three_Seconds)
{
	RangeIndicator R;
	Step(R, false);
	RangeIndicator::Out O = Step(R, true, true, 0.05);
	HTS_CHECK(O.bAutoMessage);                                       // the moment the box selects it
	double Shown = 0.0;
	int Starts = 0;
	bool Prev = O.bAutoMessage;
	if (Prev) ++Starts;
	for (int I = 0; I < 800; ++I)                                    // 8 s of staying in low range
	{
		O = Step(R, true, true, 0.01);
		if (O.bAutoMessage) Shown += 0.01;
		if (O.bAutoMessage && !Prev) ++Starts;
		Prev = O.bAutoMessage;
	}
	std::printf("    LOW RANGE message: %.2f s shown (plus the first step), %d start(s)\n", Shown, Starts);
	HTS_CHECK(Shown > 2.8 && Shown < 3.2);
	HTS_CHECK_EQ(Starts, 1);
}

HTS_TEST(Range_Driver_Chosen_Low_Range_Has_No_Auto_Message)
{
	RangeIndicator R;
	Step(R, false);
	for (int I = 0; I < 100; ++I) HTS_CHECK(!Step(R, true, false, 0.05).bAutoMessage);
}

HTS_TEST(Range_Auto_Message_Does_Not_Come_Back_While_It_Is_Showing_Or_Right_After)
{
	RangeIndicator R;
	Step(R, false);
	int Starts = 0;
	bool Prev = false;
	for (int I = 0; I < 2000; ++I)                                   // the sim's auto flag flutters at 100 Hz for 20 s
	{
		const RangeIndicator::Out O = Step(R, true, (I % 2) == 0, 0.01);
		if (O.bAutoMessage && !Prev) ++Starts;
		Prev = O.bAutoMessage;
	}
	HTS_CHECK(Starts <= 7);                                          // at most one message per 3 s: a message, not a strobe
}

HTS_TEST(Range_Change_Is_Allowed_Only_At_A_Stop)
{
	HTS_CHECK(RangeIndicator::MayToggle(0.0));
	HTS_CHECK(RangeIndicator::MayToggle(0.4));
	HTS_CHECK(RangeIndicator::MayToggle(-0.4));                      // rolling back slowly counts as a stop
	HTS_CHECK(!RangeIndicator::MayToggle(0.5));
	HTS_CHECK(!RangeIndicator::MayToggle(-3.0));
	HTS_CHECK(!RangeIndicator::MayToggle(20.0));
}

HTS_TEST(Range_Refused_Request_Shows_A_Message_For_Two_Seconds)
{
	RangeIndicator R;
	Step(R, false);
	HTS_CHECK(!R.Request(8.0));                                      // 29 km/h: no
	double Shown = 0.0;
	for (int I = 0; I < 400; ++I) { if (Step(R, false, false, 0.01).bRefusedMessage) Shown += 0.01; }
	std::printf("    refusal message: %.2f s\n", Shown);
	HTS_CHECK(Shown > 1.8 && Shown < 2.2);
	HTS_CHECK(R.Request(0.0));                                       // at a stop it is accepted and says nothing
	HTS_CHECK(!Step(R, false, false, 0.05).bRefusedMessage);
}

HTS_TEST(Range_Strings_Keys_And_English_Fallbacks)
{
	HTS_CHECK_EQ(std::string(Range::LabelKey), std::string("hud.range"));
	HTS_CHECK_EQ(std::string(Range::HighKey), std::string("hud.range.high"));
	HTS_CHECK_EQ(std::string(Range::LowKey), std::string("hud.range.low"));
	HTS_CHECK_EQ(std::string(Range::AutoKey), std::string("hud.range.low_auto"));
	HTS_CHECK_EQ(std::string(Range::RefusedKey), std::string("hud.range.stop_first"));
	HTS_CHECK_EQ(std::string(Range::AutoEnglish), std::string("LOW RANGE"));
	HTS_CHECK_EQ(std::string(Range::RefusedEnglish), std::string("STOP TO CHANGE RANGE"));
	for (const char* K : { Range::LabelKey, Range::HighKey, Range::LowKey, Range::AutoKey, Range::RefusedKey })
	{
		const std::string S = K;
		HTS_CHECK(S.rfind("hud.", 0) == 0);
		for (char C : S) HTS_CHECK((C >= 'a' && C <= 'z') || C == '.' || C == '_');
	}
}

HTS_TEST(Range_Break_Attempt_Bad_Numbers_And_Odd_Order)
{
	const double Nan = std::nan(""), Inf = HUGE_VAL;
	RangeIndicator R;
	// a NaN speed is not a stop: no change allowed, no crash
	HTS_CHECK(!RangeIndicator::MayToggle(Nan));
	HTS_CHECK(!RangeIndicator::MayToggle(Inf));
	HTS_CHECK(!R.Request(Nan));
	// bad time steps count as no time and never freeze or crash
	for (double Dt : { Nan, -1.0, 0.0, 1e9, 1e-12 }) { const RangeIndicator::Out O = R.Update(true, true, Dt); HTS_CHECK(O.Letter == 'H' || O.Letter == 'L'); }
	// an auto flag without the low range is a contradiction: no message
	RangeIndicator Q;
	HTS_CHECK(!Step(Q, false, true).bAutoMessage);
	// a request storm (a key held down) keeps one message, not a pile
	RangeIndicator S;
	int Starts = 0; bool Prev = false;
	for (int I = 0; I < 1000; ++I)
	{
		S.Request(10.0);
		const RangeIndicator::Out O = Step(S, false, false, 0.01);
		if (O.bRefusedMessage && !Prev) ++Starts;
		Prev = O.bRefusedMessage;
	}
	HTS_CHECK_EQ(Starts, 1);                                         // it stays up while the key is held, it does not blink
	R.Reset();
	HTS_CHECK(Step(R, false).Letter == 'H');
}

HTS_TEST(Range_The_Sim_Refusal_Flag_Shows_The_Message_And_The_Speed_Limit_Is_The_Physics_One)
{
	// the physics session's output (VehicleOut::bRangeRefused, true for 0.25 s after a refused request) drives the message; it stays up 2 s after the last true
	RangeIndicator R;
	R.Update(false, false, 0.05, false);
	double Shown = 0.0;
	for (int I = 0; I < 25; ++I) { if (R.Update(false, false, 0.01, true).bRefusedMessage) Shown += 0.01; }          // 0.25 s of the flag
	for (int I = 0; I < 400; ++I) { if (R.Update(false, false, 0.01, false).bRefusedMessage) Shown += 0.01; }
	std::printf("    refusal message from the sim flag: %.2f s\n", Shown);
	HTS_CHECK(Shown > 2.1 && Shown < 2.5);
	// the flag false says nothing
	RangeIndicator Q;
	for (int I = 0; I < 100; ++I) HTS_CHECK(!Q.Update(false, false, 0.05, false).bRefusedMessage);
	// the speed under which a change is allowed is the core's number, not a copy that can drift
	HTS_CHECK_NEAR(Range::StopSpeedMs, HtsVeh::TransferRange::ShiftMaxMs, 1e-12);
}
