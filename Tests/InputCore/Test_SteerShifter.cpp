#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "Input/Core/HtsInpShifter.h"
#include "Input/Core/HtsInpSteer.h"

using namespace HtsInp;

namespace
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
}

HTS_TEST(Steer_FullRangeMapsToFullLockWhenLockToLockEqualsTheDevice)
{
	SteerConfig C;
	HTS_CHECK_NEAR(WheelToSteer(C, 0.0, 0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(WheelToSteer(C, 0.5, 0.0), 0.5, 1e-12);
	HTS_CHECK_NEAR(WheelToSteer(C, -1.0, 30.0), -1.0, 1e-12);   // speed sensitivity is off for wheels by default
}

HTS_TEST(Steer_ShorterLockToLockSaturatesEarly)
{
	SteerConfig C; C.LockToLockDeg = 540.0; C.DeviceRangeDeg = 900.0;
	HTS_CHECK_NEAR(WheelToSteer(C, 0.3, 0.0), 0.5, 1e-12);      // 135 degrees of 270
	HTS_CHECK_NEAR(WheelToSteer(C, 0.6, 0.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(WheelToSteer(C, 1.0, 0.0), 1.0, 1e-12);      // clamped, never above full lock
	HTS_CHECK_NEAR(WheelToSteer(C, -1.0, 0.0), -1.0, 1e-12);
	C.LockToLockDeg = 1080.0;
	HTS_CHECK_NEAR(WheelToSteer(C, 1.0, 0.0), 450.0 / 540.0, 1e-12);   // a longer lock to lock never reaches full lock on a 900 degree wheel
}

HTS_TEST(Steer_SpeedSensitivityIsTheKeyboardCurve)
{
	HTS_CHECK_NEAR(SpeedScale(0.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(SpeedScale(5.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(SpeedScale(20.0), 1.0 / 3.0, 1e-12);
	HTS_CHECK_NEAR(SpeedScale(60.0), 1.0 / 3.0, 1e-12);
	double Prev = 1.0;
	for (double V = 5.0; V <= 20.0; V += 0.25) { const double S = SpeedScale(V); HTS_CHECK(S <= Prev + 1e-12); Prev = S; }
	SteerConfig C; C.bSpeedSensitive = true;
	HTS_CHECK_NEAR(WheelToSteer(C, 1.0, 20.0), 1.0 / 3.0, 1e-12);
	HTS_CHECK_NEAR(WheelToSteer(C, -0.6, 0.0), -0.6, 1e-12);
}

HTS_TEST(Steer_HostileInput)
{
	SteerConfig C;
	HTS_CHECK_NEAR(WheelToSteer(C, NaN, 0.0), 0.0, 0.0);
	HTS_CHECK_NEAR(WheelToSteer(C, 0.5, NaN), 0.5, 1e-12);
	C.bSpeedSensitive = true;
	HTS_CHECK_NEAR(WheelToSteer(C, 0.5, NaN), 0.5, 1e-12);
	HTS_CHECK_NEAR(WheelToSteer(C, 0.5, -10.0), 0.5, 1e-12);
	SteerConfig Bad; Bad.LockToLockDeg = 0.0; Bad.DeviceRangeDeg = NaN;                 // would divide by zero
	const double V = WheelToSteer(Bad, 0.5, 0.0);
	HTS_CHECK(std::isfinite(V) && std::fabs(V) <= 1.0);
}

HTS_TEST(Steer_SanitiseLimits)
{
	SteerConfig C; C.LockToLockDeg = 50.0; C.DeviceRangeDeg = 10.0;
	HTS_CHECK(Sanitise(C));
	HTS_CHECK_NEAR(C.LockToLockDeg, 180.0, 0.0);
	HTS_CHECK_NEAR(C.DeviceRangeDeg, 90.0, 0.0);
	C.LockToLockDeg = 5000.0; C.DeviceRangeDeg = 99999.0;
	Sanitise(C);
	HTS_CHECK_NEAR(C.LockToLockDeg, 1080.0, 0.0);
	HTS_CHECK_NEAR(C.DeviceRangeDeg, 2520.0, 0.0);
	C.LockToLockDeg = NaN;
	HTS_CHECK(Sanitise(C));
	HTS_CHECK_NEAR(C.LockToLockDeg, 900.0, 0.0);
	HTS_CHECK(!Sanitise(C));
}

HTS_TEST(Shifter_GearNumbers)
{
	ShifterConfig C; C.Positions = 4;
	HTS_CHECK_EQ(GearCount(C), 4);
	HTS_CHECK_EQ(GearNumber(C, 1, false, false), 1);
	HTS_CHECK_EQ(GearNumber(C, 4, false, false), 4);
	HTS_CHECK_EQ(GearNumber(C, 0, false, false), 0);            // outside the gates = neutral
	HTS_CHECK_EQ(GearNumber(C, 5, false, false), 0);
	C.bRange = true;
	HTS_CHECK_EQ(GearCount(C), 8);
	HTS_CHECK_EQ(GearNumber(C, 1, true, false), 5);
	HTS_CHECK_EQ(GearNumber(C, 4, true, false), 8);
	C.bSplitter = true;
	HTS_CHECK_EQ(GearCount(C), 16);
	HTS_CHECK_EQ(GearNumber(C, 1, false, false), 1);
	HTS_CHECK_EQ(GearNumber(C, 1, false, true), 2);
	HTS_CHECK_EQ(GearNumber(C, 4, false, true), 8);
	HTS_CHECK_EQ(GearNumber(C, 1, true, false), 9);
	HTS_CHECK_EQ(GearNumber(C, 4, true, true), 16);
	C.bRange = false;                                           // a switch the lever does not have is ignored
	HTS_CHECK_EQ(GearNumber(C, 1, true, false), 1);
	std::vector<bool> Seen(17, false);                          // every gear 1..16 comes out exactly once
	C.bRange = true;
	for (int P = 1; P <= 4; ++P) for (int R = 0; R < 2; ++R) for (int S = 0; S < 2; ++S) { const int G = GearNumber(C, P, R != 0, S != 0); HTS_REQUIRE(G >= 1 && G <= 16); HTS_CHECK(!Seen[static_cast<size_t>(G)]); Seen[static_cast<size_t>(G)] = true; }
}

HTS_TEST(Shifter_SanitiseKeepsTheGateCountSane)
{
	ShifterConfig C; C.Positions = 0;
	HTS_CHECK(Sanitise(C));
	HTS_CHECK_EQ(C.Positions, 1);
	C.Positions = 99;
	Sanitise(C);
	HTS_CHECK_EQ(C.Positions, 8);
	HTS_CHECK(!Sanitise(C));
}

namespace
{
	ShifterRead Lever(int Gate, bool bRev = false)
	{
		ShifterRead R;
		R.Gates.assign(4, false);
		if (Gate >= 1 && Gate <= 4) R.Gates[static_cast<size_t>(Gate - 1)] = true;
		R.bReverse = bRev;
		return R;
	}
	void Hold(ShifterTracker& T, const ShifterConfig& C, const ShifterRead& R, int Frames)
	{
		for (int I = 0; I < Frames; ++I) T.Update(1.0 / 60.0, C, R);
	}
}

HTS_TEST(Shifter_TrackerReadsTheLever)
{
	ShifterConfig C;
	ShifterTracker T;
	Hold(T, C, Lever(0), 5);
	HTS_CHECK_EQ(T.Gear(), 0);
	Hold(T, C, Lever(3), 5);
	HTS_CHECK_EQ(T.Gear(), 3);
	Hold(T, C, Lever(0, true), 5);
	HTS_CHECK_EQ(T.Gear(), -1);                                 // reverse
	Hold(T, C, Lever(2), 5);
	HTS_CHECK_EQ(T.Gear(), 2);
	ShifterRead R = Lever(2); R.bRangeHigh = true;              // no range on this lever: ignored
	Hold(T, C, R, 5);
	HTS_CHECK_EQ(T.Gear(), 2);
	C.bRange = true;
	Hold(T, C, R, 5);
	HTS_CHECK_EQ(T.Gear(), 6);
}

HTS_TEST(Shifter_ChatterOfOneFrameIsIgnored)
{
	ShifterConfig C;
	ShifterTracker T;
	Hold(T, C, Lever(2), 5);
	T.Update(1.0 / 60.0, C, Lever(3));                          // one frame of another gate
	Hold(T, C, Lever(2), 5);
	HTS_CHECK_EQ(T.Gear(), 2);
	T.Update(1.0 / 60.0, C, Lever(0));                          // a contact that lets go for one frame
	T.Update(1.0 / 60.0, C, Lever(2));
	HTS_CHECK_EQ(T.Gear(), 2);
}

HTS_TEST(Shifter_TwoGatesAtOnceIsNeutralAndInvalid)
{
	ShifterConfig C;
	ShifterTracker T;
	Hold(T, C, Lever(2), 5);
	ShifterRead R = Lever(2);
	R.Gates[2] = true;
	Hold(T, C, R, 5);
	HTS_CHECK_EQ(T.Gear(), 0);
	HTS_CHECK(T.bInvalid());
	Hold(T, C, Lever(2), 5);
	HTS_CHECK_EQ(T.Gear(), 2);
	HTS_CHECK(!T.bInvalid());
	R = Lever(2, true);                                         // a gate and reverse together
	Hold(T, C, R, 5);
	HTS_CHECK_EQ(T.Gear(), 0);
}

HTS_TEST(Shifter_ShortOrWrongSizedReadDoesNotCrash)
{
	ShifterConfig C;
	ShifterTracker T;
	ShifterRead R;                                              // no gates at all
	Hold(T, C, R, 5);
	HTS_CHECK_EQ(T.Gear(), 0);
	R.Gates.assign(40, true);                                   // far more gates than the config has: everything pressed
	Hold(T, C, R, 5);
	HTS_CHECK_EQ(T.Gear(), 0);
	T.Update(NaN, C, Lever(1));                                 // a bad frame time
	T.Update(-5.0, C, Lever(1));
	HTS_CHECK(T.Gear() == 0 || T.Gear() == 1);
}
