#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <map>
#include <string>

#include "Input/Core/HtsInpMapper.h"

using namespace HtsInp;

namespace
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Dt = 1.0 / 60.0;
	const char* const Wheel = "046d:c24f#0";
	const char* const Pedals = "044f:b66e#0";

	/** A desk of simulated devices: engine key -> raw value; a key that is erased has no device. */
	struct Desk
	{
		std::map<std::string, double> V;
		SlotTable Slots;
		Desk()
		{
			Slots.Assign(Wheel);
			Slots.Assign(Pedals);
			Set(0, 0, 0.0);
			Set(1, 0, 1.0); Set(1, 1, 1.0); Set(1, 2, 1.0);       // pedals rest at +1 (reversed)
		}
		void Set(int Slot, int Axis, double Raw) { V[AxisKey(Slot, Axis)] = Raw; }
		void Btn(int Slot, int Button, bool bDown) { V[ButtonKey(Slot, Button)] = bDown ? 1.0 : 0.0; }
		void Unplug(int Slot) { for (auto It = V.begin(); It != V.end();) { ParsedKey K; if (ParseKey(It->first, K) && K.Slot == Slot) It = V.erase(It); else ++It; } }
		Sampler Sample() { return [this](const std::string& Key, double& Out) { const auto It = V.find(Key); if (It == V.end()) return false; Out = It->second; return true; }; }
	};

	InputProfile Profile()
	{
		InputProfile P;
		AxisBinding S; S.Src = { Wheel, "Axis1" };
		P.Axes[Role::Steer] = S;
		auto Pedal = [&](Role R, int Axis)
		{
			AxisBinding B; B.Src = { Pedals, "Axis" + std::to_string(Axis + 1) }; B.Cal.Mode = AxisMode::Pedal; B.Cal.RawMin = 1.0; B.Cal.RawMax = -1.0;
			P.Axes[R] = B;
		};
		Pedal(Role::Clutch, 0); Pedal(Role::Brake, 1); Pedal(Role::Throttle, 2);
		return P;
	}

	DriveFrame Run(Mapper& M, Desk& D, const InputProfile& P, int Frames, const VehicleFeedback& F = VehicleFeedback())
	{
		DriveFrame Out;
		for (int I = 0; I < Frames; ++I) Out = M.Update(Dt, P, D.Slots, D.Sample(), F);
		return Out;
	}
}

HTS_TEST(Mapper_PedalsAndWheelReachTheFrame)
{
	Mapper M; Desk D; const InputProfile P = Profile();
	DriveFrame F = Run(M, D, P, 3);
	HTS_CHECK(F.bHasThrottle && F.bHasBrake && F.bHasClutch && F.bHasSteer);
	HTS_CHECK(!F.bHasHandbrake);
	HTS_CHECK_NEAR(F.Throttle, 0.0, 1e-9);
	HTS_CHECK_NEAR(F.Clutch, 0.0, 1e-9);
	HTS_CHECK(F.bSteerAbsolute);
	D.Set(1, 2, -1.0); D.Set(1, 0, 0.0); D.Set(0, 0, 0.5);
	F = Run(M, D, P, 1);
	HTS_CHECK(F.bActivity);
	F = Run(M, D, P, 2);
	HTS_CHECK_NEAR(F.Throttle, 1.0, 1e-9);
	HTS_CHECK_NEAR(F.Clutch, 0.5, 1e-9);
	HTS_CHECK_NEAR(F.Steer, 0.5, 1e-9);
	F = Run(M, D, P, 3);
	HTS_CHECK(!F.bActivity);                                                // nothing moved since
}

HTS_TEST(Mapper_NothingBoundGivesAnEmptyFrameSoTheKeyboardStaysInCharge)
{
	Mapper M; Desk D; InputProfile P;
	const DriveFrame F = Run(M, D, P, 5);
	HTS_CHECK(!F.bHasThrottle && !F.bHasBrake && !F.bHasClutch && !F.bHasSteer && !F.bHasHandbrake);
	HTS_CHECK(F.GearRequest == INT_MIN && F.LeverGear == INT_MIN);
	HTS_CHECK(!F.bDeviceLost);
}

HTS_TEST(Mapper_BoundToADeviceThatWasNeverPluggedInIsQuiet)
{
	Mapper M; Desk D; InputProfile P = Profile();
	AxisBinding Ghost; Ghost.Src = { "dead:beef#0", "Axis1" }; Ghost.Cal.Mode = AxisMode::Pedal;
	P.Axes[Role::Handbrake] = Ghost;
	const DriveFrame F = Run(M, D, P, 5);
	HTS_CHECK(!F.bHasHandbrake);
	HTS_CHECK(!F.bDeviceLost);                                              // never seen, so nothing was lost
}

HTS_TEST(Mapper_CombinedPedalsSplitOnOneAxis)
{
	Mapper M; Desk D; InputProfile P;
	AxisBinding C; C.Src = { Pedals, "Axis4" }; C.Cal.Mode = AxisMode::Bipolar; C.bThrottleIsPositive = true;
	P.Axes[Role::Combined] = C;
	D.Set(1, 3, 0.0);
	DriveFrame F = Run(M, D, P, 3);
	HTS_CHECK(F.bHasThrottle && F.bHasBrake);
	HTS_CHECK_NEAR(F.Throttle, 0.0, 1e-9);
	D.Set(1, 3, 0.7); F = Run(M, D, P, 3);
	HTS_CHECK_NEAR(F.Throttle, 0.7, 1e-9); HTS_CHECK_NEAR(F.Brake, 0.0, 1e-9);
	D.Set(1, 3, -0.4); F = Run(M, D, P, 3);
	HTS_CHECK_NEAR(F.Throttle, 0.0, 1e-9); HTS_CHECK_NEAR(F.Brake, 0.4, 1e-9);
	AxisBinding Th; Th.Src = { Pedals, "Axis3" }; Th.Cal.Mode = AxisMode::Pedal; Th.Cal.RawMin = 1.0; Th.Cal.RawMax = -1.0;    // a separate throttle pedal wins over the combined axis
	P.Axes[Role::Throttle] = Th;
	D.Set(1, 2, -1.0); D.Set(1, 3, -0.4);
	F = Run(M, D, P, 3);
	HTS_CHECK_NEAR(F.Throttle, 1.0, 1e-9);
	HTS_CHECK_NEAR(F.Brake, 0.4, 1e-9);
}

HTS_TEST(Mapper_SteeringUsesLockToLockAndSpeed)
{
	Mapper M; Desk D; InputProfile P = Profile();
	P.Steer.LockToLockDeg = 450.0;
	D.Set(0, 0, 0.25);
	VehicleFeedback Fb; Fb.SpeedMs = 20.0;
	DriveFrame F = Run(M, D, P, 3, Fb);
	HTS_CHECK_NEAR(F.Steer, 0.5, 1e-9);                                     // 112 degrees of a 225 degree half lock; speed sensitivity off
	P.Steer.bSpeedSensitive = true;
	F = Run(M, D, P, 3, Fb);
	HTS_CHECK_NEAR(F.Steer, 0.5 / 3.0, 1e-9);
}

HTS_TEST(Mapper_JitteringAxisDoesNotTwitch)
{
	Mapper M; Desk D; const InputProfile P = Profile();
	Run(M, D, P, 3);
	double Min = 9.0, Max = -9.0;
	for (int I = 0; I < 300; ++I)
	{
		D.Set(1, 2, 0.3 + ((I % 2) ? 0.0006 : -0.0006));                    // a pedal that wobbles by a few thousandths
		const DriveFrame F = M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback());
		if (I > 2) { Min = std::min(Min, F.Throttle); Max = std::max(Max, F.Throttle); }
	}
	HTS_CHECK(Max - Min < 1e-9);
}

HTS_TEST(Mapper_UnpluggedPedalFadesToNeutralThenTheKeyboardTakesOver)
{
	Mapper M; Desk D; const InputProfile P = Profile();
	D.Set(1, 0, -1.0);                                                       // clutch to the floor
	DriveFrame F = Run(M, D, P, 3);
	HTS_CHECK_NEAR(F.Clutch, 1.0, 1e-9);
	D.Unplug(1);                                                             // the pedal box is pulled out in the middle of a shift
	F = M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback());
	HTS_CHECK(F.bDeviceLost);
	HTS_CHECK(F.bHasClutch);                                                 // still on its way down
	HTS_CHECK(F.Clutch < 1.0 && F.Clutch > 0.9);                             // no snap: 4 per second
	int Frames = 1;
	while (F.bHasClutch && Frames < 200) { F = M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback()); ++Frames; HTS_CHECK(!F.bDeviceLost); }
	HTS_CHECK(!F.bHasClutch);
	HTS_CHECK(Frames >= 14 && Frames <= 17);                                 // 1 / 4 per second at 60 Hz
	HTS_CHECK_NEAR(F.Clutch, 0.0, 1e-9);
	HTS_CHECK(!F.bHasThrottle && !F.bHasBrake);
	HTS_CHECK(F.bHasSteer);                                                  // the wheel is still there
}

HTS_TEST(Mapper_UnpluggedWheelEasesTheSteeringBackToCentre)
{
	Mapper M; Desk D; const InputProfile P = Profile();
	D.Set(0, 0, 0.9);
	DriveFrame F = Run(M, D, P, 3);
	HTS_CHECK_NEAR(F.Steer, 0.9, 1e-9);
	D.Unplug(0);
	F = M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback());
	HTS_CHECK(F.bDeviceLost && F.bHasSteer);
	HTS_CHECK(std::fabs(F.Steer - 0.9) < 0.1);
	for (int I = 0; I < 40; ++I) F = M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback());
	HTS_CHECK(!F.bHasSteer);
	HTS_CHECK_NEAR(F.Steer, 0.0, 1e-9);
}

HTS_TEST(Mapper_ReplugRecoversAndReportsLossOnlyOnce)
{
	Mapper M; Desk D; const InputProfile P = Profile();
	Run(M, D, P, 3);
	D.Unplug(1);
	int Lost = 0;
	for (int I = 0; I < 60; ++I) if (M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback()).bDeviceLost) ++Lost;
	HTS_CHECK_EQ(Lost, 1);                                                   // one toast, not sixty
	D.Set(1, 0, 1.0); D.Set(1, 1, 1.0); D.Set(1, 2, -1.0);
	const DriveFrame F = Run(M, D, P, 3);
	HTS_CHECK(F.bHasThrottle && F.bHasBrake && F.bHasClutch);
	HTS_CHECK_NEAR(F.Throttle, 1.0, 1e-9);
	D.Unplug(1);                                                             // unplugged a second time: reported again
	Lost = 0;
	for (int I = 0; I < 60; ++I) if (M.Update(Dt, P, D.Slots, D.Sample(), VehicleFeedback()).bDeviceLost) ++Lost;
	HTS_CHECK_EQ(Lost, 1);
}

HTS_TEST(Mapper_NaNStormCountsAsLostAndRecovers)
{
	Mapper M; Desk D; const InputProfile P = Profile();
	D.Set(1, 2, -1.0);
	Run(M, D, P, 3);
	D.Set(1, 2, NaN);
	DriveFrame F = Run(M, D, P, Mapper::LostAfterBadFrames - 2);
	HTS_CHECK(F.bHasThrottle);                                               // a few bad frames: the last value is kept
	HTS_CHECK_NEAR(F.Throttle, 1.0, 1e-9);
	F = Run(M, D, P, 80);
	HTS_CHECK(!F.bHasThrottle);                                              // a whole second of NaN: lost, faded out
	HTS_CHECK_NEAR(F.Throttle, 0.0, 1e-9);
	D.Set(1, 2, -0.2);
	F = Run(M, D, P, 3);
	HTS_CHECK(F.bHasThrottle);
	HTS_CHECK_NEAR(F.Throttle, 0.6, 1e-9);
}

HTS_TEST(Mapper_ShifterRequestsTheGearOnlyWhileTruckAndLeverDisagree)
{
	Mapper M; Desk D; InputProfile P = Profile();
	P.Shifter.Cfg.Positions = 4;
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	P.Shifter.Reverse = { Wheel, "Btn5" };
	for (int I = 0; I < 5; ++I) D.Btn(0, I, false);
	VehicleFeedback Fb; Fb.CurrentGear = 0;
	DriveFrame F = Run(M, D, P, 5, Fb);
	HTS_CHECK_EQ(F.LeverGear, 0);
	HTS_CHECK(F.GearRequest == INT_MIN);                                     // lever in neutral, truck in neutral: nothing to say
	D.Btn(0, 2, true);                                                       // lever to the third gate
	F = Run(M, D, P, 4, Fb);
	HTS_CHECK_EQ(F.LeverGear, 3);
	int Requests = 0, Last = INT_MIN;
	for (int I = 0; I < 60; ++I) { F = M.Update(Dt, P, D.Slots, D.Sample(), Fb); if (F.GearRequest != INT_MIN) { ++Requests; Last = F.GearRequest; } }
	HTS_CHECK_EQ(Last, 3);
	HTS_CHECK(Requests >= 3 && Requests <= 8);                               // repeated about every 0.2 s while the driveline has not taken it
	Fb.CurrentGear = 3;                                                      // the driveline took it
	for (int I = 0; I < 30; ++I) HTS_CHECK(M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == INT_MIN);
	D.Btn(0, 2, false); D.Btn(0, 4, true);                                   // reverse
	F = Run(M, D, P, 4, Fb);
	HTS_CHECK_EQ(F.LeverGear, -1);
}

HTS_TEST(Mapper_PureRealNeedsTheClutchForTheRequest)
{
	Mapper M; Desk D; InputProfile P = Profile();
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	for (int I = 0; I < 4; ++I) D.Btn(0, I, false);
	D.Btn(0, 0, true);
	VehicleFeedback Fb; Fb.bClutchRequired = true; Fb.CurrentGear = 0;
	D.Set(1, 0, 1.0);                                                        // clutch up (reads +1 at rest)
	for (int I = 0; I < 30; ++I) HTS_CHECK(M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == INT_MIN);
	D.Set(1, 0, -1.0);                                                       // clutch down: now it is sent
	bool bSent = false;
	for (int I = 0; I < 5; ++I) bSent = bSent || M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == 1;
	HTS_CHECK(bSent);
	Fb.bClutchRequired = false;                                              // the other modes: no clutch needed
	D.Set(1, 0, 1.0);
	Mapper M2;
	bool bSent2 = false;
	for (int I = 0; I < 6; ++I) bSent2 = bSent2 || M2.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == 1;
	HTS_CHECK(bSent2);
}

HTS_TEST(Mapper_ShifterChatterNeverRequestsAGear)
{
	Mapper M; Desk D; InputProfile P = Profile();
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	for (int I = 0; I < 4; ++I) D.Btn(0, I, false);
	VehicleFeedback Fb;
	Run(M, D, P, 5, Fb);
	for (int I = 0; I < 120; ++I)
	{
		D.Btn(0, 1, I % 2 == 0);                                             // a contact that flickers every frame
		HTS_CHECK(M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == INT_MIN);
	}
}

HTS_TEST(Mapper_RangeAndSplitterSwitchesChangeTheGear)
{
	Mapper M; Desk D; InputProfile P = Profile();
	P.Shifter.Cfg.bRange = true; P.Shifter.Cfg.bSplitter = true;
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	P.Shifter.Range = { Wheel, "Btn6" }; P.Shifter.Split = { Wheel, "Btn7" };
	for (int I = 0; I < 8; ++I) D.Btn(0, I, false);
	D.Btn(0, 0, true);
	VehicleFeedback Fb;
	DriveFrame F = Run(M, D, P, 5, Fb);
	HTS_CHECK_EQ(F.LeverGear, 1);
	D.Btn(0, 6, true);
	F = Run(M, D, P, 5, Fb);
	HTS_CHECK_EQ(F.LeverGear, 2);
	D.Btn(0, 5, true);
	F = Run(M, D, P, 5, Fb);
	HTS_CHECK_EQ(F.LeverGear, 10);
}

HTS_TEST(Mapper_ShifterLostMidDriveLeavesTheGearAlone)
{
	Mapper M; Desk D; InputProfile P = Profile();
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	for (int I = 0; I < 4; ++I) D.Btn(0, I, false);
	D.Btn(0, 1, true);
	VehicleFeedback Fb; Fb.CurrentGear = 2;
	Run(M, D, P, 10, Fb);
	D.Unplug(0);                                                             // the wheel base with the shifter goes away
	for (int I = 0; I < 120; ++I)
	{
		const DriveFrame F = M.Update(Dt, P, D.Slots, D.Sample(), Fb);
		HTS_CHECK(F.GearRequest == INT_MIN);                                 // a vanished lever must not shift the truck to neutral
		HTS_CHECK(F.LeverGear == INT_MIN);
	}
}

HTS_TEST(Mapper_HostileFrameTimesAndProfiles)
{
	Mapper M; Desk D; InputProfile P = Profile();
	for (double BadDt : { 0.0, -1.0, NaN, 1.0e9 })
	{
		const DriveFrame F = M.Update(BadDt, P, D.Slots, D.Sample(), VehicleFeedback());
		HTS_CHECK(std::isfinite(F.Throttle) && std::isfinite(F.Steer) && std::isfinite(F.Clutch));
	}
	AxisBinding Bad; Bad.Src = { Wheel, "Axis2" }; Bad.Cal.RawMin = NaN; Bad.Cal.Curve = NaN; Bad.Cal.Deadzone = 77.0;
	P.Axes[Role::Handbrake] = Bad;
	D.Set(0, 1, 0.5);
	const DriveFrame F = Run(M, D, P, 3);
	HTS_CHECK(std::isfinite(F.Handbrake) && F.Handbrake >= 0.0 && F.Handbrake <= 1.0);
	Mapper Fresh;
	HTS_CHECK(!Fresh.Update(Dt, P, D.Slots, Sampler(), VehicleFeedback()).bHasThrottle);   // an empty sampler (no input system) is harmless
}

HTS_TEST(Merge_KeyboardStaysAliveNextToADevice)
{
	DriveFrame F;
	Merged R = Merge(F, 1.0, 0.0, 1.0, -1.0);                                // no device: the keyboard values pass through
	HTS_CHECK_NEAR(R.Throttle, 1.0, 0.0); HTS_CHECK_NEAR(R.Clutch, 1.0, 0.0); HTS_CHECK_NEAR(R.Steer, -1.0, 0.0);
	HTS_CHECK(!R.bSteerAbsolute);
	F.bHasThrottle = true; F.Throttle = 0.4; F.bHasBrake = true; F.Brake = 0.0; F.bHasClutch = true; F.Clutch = 0.2; F.bHasSteer = true; F.Steer = 0.3; F.bSteerAbsolute = true;
	R = Merge(F, 0.0, 0.7, 0.0, 0.0);
	HTS_CHECK_NEAR(R.Throttle, 0.4, 0.0);
	HTS_CHECK_NEAR(R.Brake, 0.7, 0.0);                                       // a key press on the brake still works
	HTS_CHECK_NEAR(R.Clutch, 0.2, 0.0);
	HTS_CHECK_NEAR(R.Steer, 0.3, 0.0);
	HTS_CHECK(R.bSteerAbsolute);
	R = Merge(F, 1.0, 0.0, 1.0, 1.0);                                        // a steering key held: the key wins and goes through the normal ramp
	HTS_CHECK_NEAR(R.Throttle, 1.0, 0.0); HTS_CHECK_NEAR(R.Clutch, 1.0, 0.0);
	HTS_CHECK_NEAR(R.Steer, 1.0, 0.0);
	HTS_CHECK(!R.bSteerAbsolute);
	R = Merge(F, NaN, NaN, NaN, NaN);                                        // garbage from the keyboard side
	HTS_CHECK(std::isfinite(R.Throttle) && std::isfinite(R.Steer) && std::isfinite(R.Clutch));
}

HTS_TEST(Mapper_RandomHostileDesksNeverLeaveTheirRanges)
{
	uint64_t Rng = HtsTest::G.Seed;
	auto Next = [&]() { Rng = Rng * 6364136223846793005ULL + 1442695040888963407ULL; return static_cast<double>(Rng >> 11) / 9007199254740992.0; };
	for (int Run = 0; Run < 30 * HtsTest::G.Scale; ++Run)
	{
		Desk D;
		InputProfile P = Profile();
		P.Steer.LockToLockDeg = 100 + Next() * 1500; P.Steer.DeviceRangeDeg = Next() * 4000; P.Steer.bSpeedSensitive = Next() < 0.5;
		for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
		Mapper M;
		for (int K = 0; K < 400; ++K)
		{
			for (int A = 0; A < 3; ++A) D.Set(1, A, Next() < 0.1 ? NaN : Next() * 6 - 3);
			D.Set(0, 0, Next() < 0.1 ? NaN : Next() * 6 - 3);
			for (int B = 0; B < 6; ++B) D.Btn(0, B, Next() < 0.4);
			if (Next() < 0.01) D.Unplug(Next() < 0.5 ? 0 : 1);
			if (Next() < 0.02) { D.Slots.Assign(Wheel); D.Slots.Assign(Pedals); D.Set(0, 0, 0.0); D.Set(1, 0, 1.0); D.Set(1, 1, 1.0); D.Set(1, 2, 1.0); }
			VehicleFeedback Fb; Fb.CurrentGear = static_cast<int>(Next() * 20) - 2; Fb.SpeedMs = Next() * 60 - 10; Fb.bClutchRequired = Next() < 0.5;
			const DriveFrame F = M.Update(Next() < 0.05 ? NaN : Dt, P, D.Slots, D.Sample(), Fb);
			HTS_CHECK(std::isfinite(F.Throttle) && F.Throttle >= 0.0 && F.Throttle <= 1.0);
			HTS_CHECK(std::isfinite(F.Brake) && F.Brake >= 0.0 && F.Brake <= 1.0);
			HTS_CHECK(std::isfinite(F.Clutch) && F.Clutch >= 0.0 && F.Clutch <= 1.0);
			HTS_CHECK(std::isfinite(F.Steer) && std::fabs(F.Steer) <= 1.0);
			HTS_CHECK(F.GearRequest == INT_MIN || (F.GearRequest >= -1 && F.GearRequest <= 8));
		}
	}
}

HTS_TEST(Mapper_PureRealRequestWaitsForTheBitePointOfTheDriveline)
{
	// the driveline refuses a gear below 0.65 of the clutch pedal and counts a grind: the mapper must not ask before 0.7
	Mapper M; Desk D; InputProfile P = Profile();
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	for (int I = 0; I < 4; ++I) D.Btn(0, I, false);
	D.Btn(0, 0, true);
	VehicleFeedback Fb; Fb.bClutchRequired = true; Fb.CurrentGear = 0;
	D.Set(1, 0, 0.0);                                                        // pedal reads 0.5 (reversed pedal: raw 0 is half way)
	for (int I = 0; I < 30; ++I) HTS_CHECK(M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == INT_MIN);
	D.Set(1, 0, -0.5);                                                       // 0.75
	bool bSent = false;
	for (int I = 0; I < 5; ++I) bSent = bSent || M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == 1;
	HTS_CHECK(bSent);
}

HTS_TEST(Mapper_PureRealNeutralNeedsNoClutch)
{
	Mapper M; Desk D; InputProfile P = Profile();
	for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ Wheel, "Btn" + std::to_string(I + 1) });
	for (int I = 0; I < 4; ++I) D.Btn(0, I, false);                         // the lever is in neutral
	VehicleFeedback Fb; Fb.bClutchRequired = true; Fb.CurrentGear = 3;     // the truck is still in third
	D.Set(1, 0, 1.0);                                                        // clutch up
	bool bSent = false;
	for (int I = 0; I < 6; ++I) bSent = bSent || M.Update(Dt, P, D.Slots, D.Sample(), Fb).GearRequest == 0;
	HTS_CHECK(bSent);                                                        // pulling out of gear needs no synchro: it goes at once
}
