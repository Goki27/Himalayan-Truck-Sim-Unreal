#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "Input/Core/HtsInpFfb.h"

using namespace HtsInp;

namespace
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Dt = 1.0 / 120.0;

	FfbInput Drive(double Sat, double Speed = 15.0)
	{
		FfbInput I;
		I.Dt = Dt; I.SpeedMs = Speed; I.SelfAligningNm = Sat; I.bEngineRunning = true; I.EngineRpm = 1200.0;
		return I;
	}
	FfbOut Settle(FfbModel& M, const FfbSettings& S, const FfbInput& I, int Steps = 240)
	{
		FfbOut O;
		for (int K = 0; K < Steps; ++K) O = M.Step(S, I);
		return O;
	}
	bool Finite(const FfbOut& O)
	{
		return std::isfinite(O.Constant) && std::isfinite(O.Spring) && std::isfinite(O.Damper) && std::isfinite(O.Road.Amp) && std::isfinite(O.Road.Hz) && std::isfinite(O.Engine.Amp)
			&& std::isfinite(O.Engine.Hz) && std::isfinite(O.PadLow) && std::isfinite(O.PadHigh);
	}
}

HTS_TEST(Ffb_RightTurnPushesTheWheelBackToTheLeft)
{
	FfbModel M;
	FfbSettings S;
	const FfbOut Right = Settle(M, S, Drive(-900.0));          // + = pulls towards a right turn, so a right turn gives a negative torque that opposes the steering
	HTS_CHECK(Right.Constant < -0.1);
	M.Reset();
	const FfbOut Left = Settle(M, S, Drive(+900.0));
	HTS_CHECK(Left.Constant > 0.1);
	HTS_CHECK_NEAR(Left.Constant, -Right.Constant, 1e-9);       // symmetric
	S.bInvert = true;
	M.Reset();
	HTS_CHECK(Settle(M, S, Drive(-900.0)).Constant > 0.1);      // a wheel that pushes the wrong way
}

HTS_TEST(Ffb_StrengthSliderScales)
{
	FfbModel M;
	FfbSettings S;
	S.Strength = 0.0;
	HTS_CHECK_NEAR(Settle(M, S, Drive(-900.0)).Constant, 0.0, 1e-12);
	S.Strength = 0.35;
	M.Reset();
	const double Half = Settle(M, S, Drive(-600.0)).Constant;
	S.Strength = 0.7;
	M.Reset();
	const double Full = Settle(M, S, Drive(-600.0)).Constant;
	HTS_CHECK_NEAR(Full, 2.0 * Half, 1e-9);
}

HTS_TEST(Ffb_ForceGrowsWithTheTorqueAndSaturatesSoftly)
{
	FfbModel M;
	FfbSettings S; S.Strength = 1.0; S.MaxForce = 0.9;
	double Prev = 0.0;
	for (double Nm = 0.0; Nm <= 1500.0; Nm += 100.0)
	{
		M.Reset();
		const double F = -Settle(M, S, Drive(-Nm)).Constant;
		HTS_CHECK(F >= Prev - 1e-9);
		Prev = F;
	}
	M.Reset();
	const FfbOut Huge = Settle(M, S, Drive(-1.0e9));
	HTS_CHECK(-Huge.Constant <= FfbHardCap + 1e-12);
	HTS_CHECK(Huge.bClipped || -Huge.Constant < FfbHardCap);
}

HTS_TEST(Ffb_SafeClampCannotBeRaisedByTheSettings)
{
	FfbSettings S; S.MaxForce = 5.0; S.Strength = 9.0; S.SelfAlign = 50.0;
	HTS_CHECK(Sanitise(S));
	HTS_CHECK(S.MaxForce <= FfbHardCap && S.Strength <= 1.0 && S.SelfAlign <= 2.0);
	FfbModel M;
	for (int K = 0; K < 600; ++K)
	{
		const FfbOut O = M.Step(S, Drive(-1.0e7));
		HTS_CHECK(std::fabs(O.Constant) <= FfbHardCap + 1e-12);
	}
	FfbSettings Low; Low.MaxForce = 0.0;
	Sanitise(Low);
	HTS_CHECK(Low.MaxForce >= 0.2);
}

HTS_TEST(Ffb_SlewLimitNeverKicksTheWheel)
{
	FfbModel M;
	FfbSettings S; S.Strength = 1.0;
	Settle(M, S, Drive(+1500.0));                               // full force to one side ...
	double Prev = M.Last();
	for (int K = 0; K < 200; ++K)                               // ... then the torque flips to the other side in one frame
	{
		const FfbOut O = M.Step(S, Drive(-1500.0));
		HTS_CHECK(std::fabs(O.Constant - Prev) <= 15.0 * Dt + 1e-9);   // the number itself, not the constant: 15 per second
		Prev = O.Constant;
	}
	HTS_CHECK(Prev < -0.3);                                     // and it gets there
}

HTS_TEST(Ffb_NaNAndInfinityGiveNoForce)
{
	FfbModel M;
	FfbSettings S;
	Settle(M, S, Drive(-900.0));
	FfbInput Bad = Drive(NaN);
	Bad.SpeedMs = NaN; Bad.EngineRpm = std::numeric_limits<double>::infinity(); Bad.RoadRoughness = NaN; Bad.Curb = NaN; Bad.ImpactMs = -std::numeric_limits<double>::infinity();
	for (int K = 0; K < 100; ++K)
	{
		const FfbOut O = M.Step(S, Bad);
		HTS_CHECK(Finite(O));
	}
	HTS_CHECK(std::fabs(M.Last()) < 0.2);                       // and the force faded, it did not hold the old value for ever
	FfbSettings BadS; BadS.Strength = NaN; BadS.MaxForce = NaN; BadS.Road = NaN;
	HTS_CHECK(Finite(M.Step(BadS, Drive(-900.0))));
}

HTS_TEST(Ffb_AStallCutsTheForce)
{
	FfbModel M;
	FfbSettings S; S.Strength = 1.0;
	Settle(M, S, Drive(-1500.0));
	FfbInput Late = Drive(-1500.0);
	Late.Dt = 0.6;                                              // the game hitched for 0.6 s
	const FfbOut O = M.Step(S, Late);
	HTS_CHECK_NEAR(O.Constant, 0.0, 1e-12);
	HTS_CHECK_NEAR(O.Road.Amp, 0.0, 1e-12);
	FfbInput Zero = Drive(-1500.0); Zero.Dt = 0.0;
	HTS_CHECK(Finite(M.Step(S, Zero)));
	FfbInput Neg = Drive(-1500.0); Neg.Dt = -1.0;
	HTS_CHECK(Finite(M.Step(S, Neg)));
}

HTS_TEST(Ffb_PauseFadesEverythingOut)
{
	FfbModel M;
	FfbSettings S;
	Settle(M, S, Drive(-1200.0));
	FfbInput P = Drive(-1200.0); P.bPaused = true; P.RoadRoughness = 1.0;
	const FfbOut O = Settle(M, S, P, 120);
	HTS_CHECK_NEAR(O.Constant, 0.0, 1e-9);
	HTS_CHECK_NEAR(O.Road.Amp, 0.0, 1e-12);
	HTS_CHECK_NEAR(O.Engine.Amp, 0.0, 1e-12);
	HTS_CHECK_NEAR(O.Spring, 0.0, 1e-12);
	HTS_CHECK_NEAR(O.PadLow + O.PadHigh, 0.0, 1e-12);
}

HTS_TEST(Ffb_DisabledGivesNoWheelEffectsButThePadStillRumbles)
{
	FfbModel M;
	FfbSettings S; S.bEnabled = false;
	FfbInput I = Drive(-1200.0); I.RoadRoughness = 0.8;
	const FfbOut O = Settle(M, S, I);
	HTS_CHECK_NEAR(O.Constant, 0.0, 1e-12);
	HTS_CHECK_NEAR(O.Spring, 0.0, 1e-12);
	HTS_CHECK_NEAR(O.Road.Amp, 0.0, 1e-12);
	HTS_CHECK(O.PadLow > 0.0);
}

HTS_TEST(Ffb_SpringCentresAtStandstillAndFadesWithSpeed)
{
	FfbModel M;
	FfbSettings S;
	const FfbOut Stop = Settle(M, S, Drive(0.0, 0.0));
	HTS_CHECK(Stop.Spring > 0.0);
	M.Reset();
	const FfbOut Fast = Settle(M, S, Drive(0.0, 20.0));
	HTS_CHECK(Fast.Spring < Stop.Spring);
	S.Spring = 0.0;
	M.Reset();
	HTS_CHECK_NEAR(Settle(M, S, Drive(0.0, 0.0)).Spring, 0.0, 1e-12);
}

HTS_TEST(Ffb_RoadRumbleNeedsRoughnessAndSpeed)
{
	FfbModel M;
	FfbSettings S;
	FfbInput I = Drive(0.0, 15.0);
	HTS_CHECK_NEAR(Settle(M, S, I).Road.Amp, 0.0, 1e-12);      // smooth road
	I.RoadRoughness = 0.5;
	const FfbOut Mid = Settle(M, S, I);
	I.RoadRoughness = 1.0;
	const FfbOut Rough = Settle(M, S, I);
	HTS_CHECK(Rough.Road.Amp > Mid.Road.Amp && Mid.Road.Amp > 0.0);
	HTS_CHECK(Rough.Road.Hz >= 15.0 && Rough.Road.Hz <= 60.0);
	I.SpeedMs = 0.0;                                            // rough road, standing still: nothing to feel
	HTS_CHECK_NEAR(Settle(M, S, I).Road.Amp, 0.0, 1e-12);
	S.Road = 0.0;
	I.SpeedMs = 15.0;
	HTS_CHECK_NEAR(Settle(M, S, I).Road.Amp, 0.0, 1e-12);
}

HTS_TEST(Ffb_EngineVibrationOnlyWhileTheEngineRuns)
{
	FfbModel M;
	FfbSettings S;
	FfbInput I = Drive(0.0, 0.0);
	const FfbOut On = Settle(M, S, I);
	HTS_CHECK(On.Engine.Amp > 0.0);
	HTS_CHECK_NEAR(On.Engine.Hz, EngineVibrationHz(1200.0), 1e-9);
	I.bEngineRunning = false;
	HTS_CHECK_NEAR(Settle(M, S, I).Engine.Amp, 0.0, 1e-12);
	HTS_CHECK_NEAR(EngineVibrationHz(600.0), 30.0, 1e-12);
	HTS_CHECK_NEAR(EngineVibrationHz(1800.0), 60.0, 1e-12);
	HTS_CHECK_NEAR(EngineVibrationHz(3000.0), 60.0, 1e-12);
	HTS_CHECK_NEAR(EngineVibrationHz(100.0), 20.0, 1e-12);
	HTS_CHECK_NEAR(EngineVibrationHz(NaN), 20.0, 1e-12);
}

HTS_TEST(Ffb_ImpactIsOnePulseThatDiesAway)
{
	FfbModel M;
	FfbSettings S; S.Strength = 1.0;
	Settle(M, S, Drive(0.0));
	FfbInput Hit = Drive(0.0); Hit.ImpactMs = 8.0;
	const FfbOut First = M.Step(S, Hit);
	double Peak = std::fabs(First.Constant);
	for (int K = 0; K < 10; ++K) Peak = std::max(Peak, std::fabs(M.Step(S, Drive(0.0)).Constant));
	HTS_CHECK(Peak > 0.05);
	const FfbOut Later = Settle(M, S, Drive(0.0), 120);
	HTS_CHECK(std::fabs(Later.Constant) < 0.02);
	HTS_CHECK(Later.PadLow < 0.02);
	FfbInput Big = Drive(0.0); Big.ImpactMs = 500.0;            // a nonsense speed is clamped
	for (int K = 0; K < 30; ++K) HTS_CHECK(std::fabs(M.Step(S, K == 0 ? Big : Drive(0.0)).Constant) <= FfbHardCap + 1e-12);
}

HTS_TEST(Ffb_PadMotorsFollowTheRoadBrakeLockAndEngine)
{
	FfbModel M;
	FfbSettings S;
	FfbInput I = Drive(0.0);
	const FfbOut Calm = Settle(M, S, I);
	I.RoadRoughness = 0.8; I.bBrakeLock = true;
	const FfbOut Rough = Settle(M, S, I);
	HTS_CHECK(Rough.PadLow > Calm.PadLow);
	HTS_CHECK(Rough.PadLow <= 1.0 && Rough.PadHigh <= 1.0);
	S.PadVibration = 0.0;
	HTS_CHECK_NEAR(Settle(M, S, I).PadLow, 0.0, 1e-12);
}

HTS_TEST(Ffb_RandomisedStaysFiniteAndInRange)
{
	uint64_t Rng = HtsTest::G.Seed;
	auto Next = [&]() { Rng = Rng * 6364136223846793005ULL + 1442695040888963407ULL; return static_cast<double>(Rng >> 11) / 9007199254740992.0; };
	for (int Run = 0; Run < 60 * HtsTest::G.Scale; ++Run)
	{
		FfbSettings S;
		S.bEnabled = Next() < 0.9; S.Strength = Next() * 3 - 1; S.SelfAlign = Next() * 5; S.Road = Next() * 2; S.Engine = Next() * 2; S.Curb = Next() * 2; S.Collision = Next() * 2;
		S.Damping = Next() * 2; S.Spring = Next() * 2; S.PadVibration = Next() * 2; S.MaxForce = Next() * 2; S.bInvert = Next() < 0.5;
		if (Next() < 0.1) S.Strength = NaN;
		FfbModel M;
		for (int K = 0; K < 300; ++K)
		{
			FfbInput I;
			I.Dt = Next() < 0.02 ? Next() * 2 - 0.5 : Dt;
			I.SpeedMs = Next() * 60 - 5; I.SelfAligningNm = (Next() - 0.5) * 1.0e5; I.EngineRpm = Next() * 4000 - 200; I.RoadRoughness = Next() * 2; I.Curb = Next() * 2; I.ImpactMs = Next() < 0.05 ? Next() * 100 : 0.0;
			I.bEngineRunning = Next() < 0.8; I.bBrakeLock = Next() < 0.1; I.bPaused = Next() < 0.05; I.bOnGround = Next() < 0.9;
			if (Next() < 0.02) I.SelfAligningNm = NaN;
			if (Next() < 0.02) I.SatRefNm = 0.0;
			const FfbOut O = M.Step(S, I);
			HTS_CHECK(Finite(O));
			HTS_CHECK(std::fabs(O.Constant) <= FfbHardCap + 1e-12);
			HTS_CHECK(O.Spring >= 0.0 && O.Spring <= 1.0 && O.Damper >= 0.0 && O.Damper <= 1.0);
			HTS_CHECK(O.Road.Amp >= 0.0 && O.Road.Amp <= 1.0 && O.Engine.Amp >= 0.0 && O.Engine.Amp <= 1.0);
			HTS_CHECK(O.PadLow >= 0.0 && O.PadLow <= 1.0 && O.PadHigh >= 0.0 && O.PadHigh <= 1.0);
		}
	}
}
