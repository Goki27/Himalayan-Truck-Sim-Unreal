// Exhaust smoke core (Vehicle/Core/HtsSmoke.*): every row of the situation table of Docs/Research/EXHAUST_SMOKE_REFERENCE.md section 4 is a test with its band, then the pure maths (soot law,
// steam, jet, buoyancy), the warm-up, the smoke classes, altitude, and the attempts to break it (NaN, key spam, instant gear changes, zero rpm, huge frames, the frame rate).
// The numbers of a band that are (derived) or (memory) in the research are soft: the test says what the model promises, the research says why.
#include "HtsTest.h"
#include "Vehicle/Core/HtsSmoke.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

using namespace HtsSmoke;

namespace
{
	constexpr double Dt = 1.0 / 60.0;
	constexpr double Nan = std::numeric_limits<double>::quiet_NaN();
	constexpr double Inf = std::numeric_limits<double>::infinity();

	/** A scripted drive of the smoke core: holds a state for some seconds and records what came out. */
	struct Drive
	{
		Smoke S;
		Ambient A;
		double T = 0.0;
		double PeakK = 0.0, PeakSoot = 0.0, PeakWhite = 0.0, PeakT = 0.0, MaxStep = 0.0, MaxRing = 0.0, MaxSpawn = 0.0;
		double SumK = 0.0; int N = 0;
		int Puffs = 0;
		double PrevK = 0.0;
		Out Last;

		explicit Drive(const EngineSpec& Spec = EngineSpec(), double CoolantC = 85.0, const Ambient& Amb = Ambient()) : S(Spec), A(Amb) { S.Reset(A, CoolantC); }

		void ResetStats() { PeakK = PeakSoot = PeakWhite = PeakT = MaxStep = MaxRing = MaxSpawn = SumK = 0.0; N = 0; Puffs = 0; }

		/** One frame. */
		void Step(double Rpm, double Pedal, double Boost = -1.0, bool bShift = false, bool bBrake = false, double Speed = 8.0, bool bRun = true, double Dtt = Dt)
		{
			In I;
			I.Dt = Dtt; I.Rpm = Rpm; I.Pedal = Pedal; I.Boost = Boost; I.bShifting = bShift; I.bEngineBrake = bBrake; I.SpeedMs = Speed; I.bEngineRunning = bRun;
			Last = S.Get();
			const Out& O = S.Step(I, A);
			T += Dtt;
			if (O.KTotal > PeakK) { PeakK = O.KTotal; PeakT = T; }
			PeakSoot = std::max(PeakSoot, O.KSoot);
			PeakWhite = std::max(PeakWhite, O.KWhite);
			MaxRing = std::max(MaxRing, O.Ringelmann);
			MaxSpawn = std::max(MaxSpawn, O.SpawnRate);
			MaxStep = std::max(MaxStep, std::fabs(O.KTotal - PrevK));
			PrevK = O.KTotal;
			SumK += O.KTotal; ++N;
			if (O.bStartPuff) ++Puffs;
		}

		void Hold(double Seconds, double Rpm, double Pedal, double Boost = -1.0, bool bShift = false, bool bBrake = false, double Speed = 8.0, bool bRun = true)
		{
			for (double X = 0.0; X < Seconds - 1e-9; X += Dt) Step(Rpm, Pedal, Boost, bShift, bBrake, Speed, bRun);
		}

		/** Linear ramp of the rpm over Seconds at a constant pedal. */
		void Ramp(double Seconds, double Rpm0, double Rpm1, double Pedal, double Boost = -1.0, double Speed = 8.0)
		{
			for (double X = 0.0; X < Seconds - 1e-9; X += Dt) Step(Rpm0 + (Rpm1 - Rpm0) * X / Seconds, Pedal, Boost, false, false, Speed);
		}

		const Out& O() const { return S.Get(); }
		double Mean() const { return N ? SumK / N : 0.0; }
	};

	bool Finite(const Out& O)
	{
		return std::isfinite(O.Lambda) && std::isfinite(O.KSoot) && std::isfinite(O.KWhite) && std::isfinite(O.KBlue) && std::isfinite(O.KVapour) && std::isfinite(O.KStart) && std::isfinite(O.KTotal)
			&& std::isfinite(O.Opacity0) && std::isfinite(O.Ringelmann) && std::isfinite(O.SpawnRate) && std::isfinite(O.ExitSpeedMs) && std::isfinite(O.ExitTempC) && std::isfinite(O.BuoyancyAccel)
			&& std::isfinite(O.ExhaustKgS) && std::isfinite(O.CoolantC) && std::isfinite(O.Boost) && std::isfinite(O.Tint[0]) && std::isfinite(O.Tint[1]) && std::isfinite(O.Tint[2]);
	}

	bool InRange(const Out& O)
	{
		return O.KSoot >= 0.0 && O.KWhite >= 0.0 && O.KBlue >= 0.0 && O.KVapour >= 0.0 && O.KStart >= 0.0 && O.KTotal >= 0.0 && O.KTotal <= 80.0 && O.Opacity0 >= 0.0 && O.Opacity0 <= 1.0
			&& O.Ringelmann >= 0.0 && O.Ringelmann <= 5.0 && O.SpawnRate >= 0.0 && O.SpawnRate <= 120.0 && O.ExitSpeedMs >= 0.0 && O.ExitSpeedMs <= 200.0 && O.BuoyancyAccel >= 0.0 && O.BuoyancyAccel <= 10.0
			&& O.Boost >= 0.0 && O.Boost <= 1.0 && O.Tint[0] >= 0.0 && O.Tint[0] <= 1.0 && O.Tint[1] >= 0.0 && O.Tint[1] <= 1.0 && O.Tint[2] >= 0.0 && O.Tint[2] <= 1.0;
	}

	/** The state of a truck that has been pulling at full pedal for a while: rpm and boost held. */
	void SettleFull(Drive& D, double Rpm) { D.Hold(8.0, Rpm, 1.0, 1.0); }
}

// ======================================================================= the situation table (research section 4), class 2 (the Yak)

HTS_TEST(Smoke_Idle_Warm_Is_Nearly_Invisible)
{
	Drive D;
	D.Hold(20.0, 600.0, 0.0, 0.0, false, false, 0.0);
	HTS_CHECK(D.O().KTotal >= 0.05 && D.O().KTotal <= 0.4);
	HTS_CHECK(D.O().Opacity0 < 0.06);                 // nothing a player sees from the chase camera
	HTS_CHECK(D.O().Ringelmann < 0.5);
	HTS_CHECK(!D.O().bEmitting);                      // the emitter is off: no cost, no cotton cloud at idle
	HTS_CHECK(D.O().Lambda > 4.0);                    // lots of oxygen
}

HTS_TEST(Smoke_Idle_Cold_Is_White_And_Clears_As_The_Engine_Warms)
{
	Ambient Cold; Cold.TempC = 5.0; Cold.Humidity01 = 0.6; Cold.AltitudeM = 1900.0;
	Drive D(EngineSpec(), -1.0, Cold);
	D.Step(0.0, 0.0, -1.0, false, false, 0.0, false);          // the cold engine, key off
	D.Hold(20.0, 600.0, 0.0, 0.0, false, false, 0.0);          // runs: the first seconds are the start cloud (own test), then the cold idle
	const Out C = D.O();
	HTS_CHECK(C.KWhite >= 0.8 && C.KWhite <= 2.5);
	HTS_CHECK(C.KWhite > C.KSoot * 3.0);
	HTS_CHECK(C.Tint[0] > 0.7 && C.Tint[1] > 0.7 && C.Tint[2] > 0.7);        // white
	HTS_CHECK(C.bEmitting);                                                   // visible: the white morning haze
	HTS_CHECK(C.CoolantC < 30.0);
	// the same engine once warm: the white is gone
	Drive W(EngineSpec(), 85.0, Cold);
	W.Hold(20.0, 600.0, 0.0, 0.0, false, false, 0.0);
	HTS_CHECK(W.O().KWhite < 0.05);
}

HTS_TEST(Smoke_Cruise_In_High_Gear_Is_Almost_Clean)
{
	Drive D;
	D.Hold(12.0, 1400.0, 0.35, -1.0, false, false, 17.0);        // 60 km/h, a third of the pedal: the estimated boost has settled
	HTS_CHECK(D.O().KTotal >= 0.1 && D.O().KTotal <= 0.5);
	HTS_CHECK(D.O().Lambda > 2.0);
	HTS_CHECK(D.O().Ringelmann < 0.5);
	HTS_CHECK(D.O().Opacity0 < 0.07);
}

HTS_TEST(Smoke_Climb_In_Low_Gear_Full_Pedal_Is_Dark_Grey_To_Black)
{
	Drive D;
	SettleFull(D, 1500.0);
	HTS_CHECK(D.O().KSoot >= 1.0 && D.O().KSoot <= 3.5);
	HTS_CHECK(D.O().Ringelmann >= 0.5 && D.O().Ringelmann <= 2.6);
	HTS_CHECK(D.O().Tint[0] < 0.25 && D.O().Tint[1] < 0.25 && D.O().Tint[2] < 0.25);       // dark
	HTS_CHECK(D.O().bEmitting);
	// lugging near the peak-torque speed with the boost down is worse than the same pull at the rated speed
	Drive L;
	L.Hold(8.0, 1000.0, 1.0, 0.8);
	HTS_CHECK(L.O().KSoot > D.O().KSoot);
	HTS_CHECK(L.O().KSoot <= 6.0);
}

HTS_TEST(Smoke_Hard_Launch_From_Rest_Is_A_Black_Peak_That_Fades_As_The_Boost_Builds)
{
	Drive D;
	D.Hold(2.0, 600.0, 0.0, 0.0, false, false, 0.0);
	D.ResetStats();
	D.Ramp(3.0, 700.0, 1150.0, 1.0, -1.0, 2.0);                  // full pedal, boost estimated from zero
	HTS_CHECK(D.PeakK >= 4.0 && D.PeakK <= 14.0);
	HTS_CHECK(D.PeakT - 2.0 <= 3.2);
	HTS_CHECK(D.MaxRing >= 2.0 && D.MaxRing <= 4.2);
	HTS_CHECK(D.O().Tint[0] < 0.25);                              // black
	D.Ramp(8.0, 1150.0, 1450.0, 1.0, -1.0, 8.0);
	HTS_CHECK_MSG(D.O().KTotal < 0.5 * D.PeakK, "the cloud must thin out once the turbo has spooled up");
	HTS_CHECK(D.O().KTotal >= 1.0 && D.O().KTotal <= 3.6);       // and settle at the climb's smoke, not at nothing
}

HTS_TEST(Smoke_Upshift_At_Full_Pedal_Makes_A_Small_Puff_When_The_Torque_Resumes)
{
	Drive D;
	SettleFull(D, 1500.0);
	const double Before = D.O().KTotal;
	D.ResetStats();
	D.Hold(0.5, 1500.0, 1.0, -1.0, true);                        // the torque gap: no fuel; the estimated boost runs down by about 40 %
	HTS_CHECK(D.O().KSoot < Before);                             // the smoke stops in the gap
	D.ResetStats();
	D.Ramp(1.5, 1100.0, 1250.0, 1.0, -1.0, 12.0);                // the torque is back at the new gear's lower rpm
	HTS_CHECK(D.PeakK >= 1.0 && D.PeakK <= 5.0);
	HTS_CHECK(D.PeakK > Before);                                 // a puff above the steady climb
	HTS_CHECK(D.PeakT - (D.T - 1.5) < 1.2);
}

HTS_TEST(Smoke_Engine_Brake_Descent_Is_Clean)
{
	Drive D;
	D.Hold(10.0, 1800.0, 0.0, 0.0, false, true, 12.0);           // exhaust brake, pedal up, fuel cut, rpm high
	HTS_CHECK(D.O().KSoot < 0.15);
	HTS_CHECK(D.O().KTotal < 0.25);
	HTS_CHECK(D.O().Lambda > 20.0);                              // no combustion at all
	HTS_CHECK(!D.O().bEmitting);
	// a worn engine breathes a blue trace on the overrun, a standard one none
	EngineSpec Worn; Worn.SmokeClass = 4;
	Drive W(Worn);
	W.Hold(10.0, 1800.0, 0.0, 0.0, false, true, 12.0);
	HTS_CHECK(W.O().KBlue >= 0.1 && W.O().KBlue <= 0.6);
	HTS_CHECK(W.O().Tint[2] > W.O().Tint[0]);                    // bluish
	HTS_CHECK(D.O().KBlue < 0.05);
}

HTS_TEST(Smoke_Fuel_Restart_After_Engine_Brake_Is_A_Grey_Puff_Not_A_Cloud)
{
	Drive D;
	D.Hold(10.0, 1800.0, 0.0, -1.0, false, true, 12.0);          // boost estimated: it has run down to nothing
	D.ResetStats();
	D.Hold(3.0, 1500.0, 1.0, -1.0, false, false, 12.0);
	HTS_CHECK(D.PeakK >= 0.5 && D.PeakK <= 5.0);
}

HTS_TEST(Smoke_Start_Warm_Is_A_Short_Grey_Puff_Cold_Is_A_Longer_White_Cloud)
{
	Drive Warm(EngineSpec(), 85.0);
	Warm.Step(0.0, 0.0, -1.0, false, false, 0.0, false);
	Warm.ResetStats();
	Warm.Hold(8.0, 650.0, 0.0, 0.0, false, false, 0.0);
	HTS_CHECK_EQ(Warm.Puffs, 1);
	HTS_CHECK(Warm.PeakK >= 0.4 && Warm.PeakK <= 1.6);
	HTS_CHECK(Warm.PeakT <= 2.5);

	Ambient Cold; Cold.TempC = 5.0; Cold.Humidity01 = 0.6;
	Drive C(EngineSpec(), -1.0, Cold);
	C.Step(0.0, 0.0, -1.0, false, false, 0.0, false);
	C.ResetStats();
	double Above = 0.0;
	for (double X = 0.0; X < 12.0; X += Dt) { C.Step(650.0, 0.0, 0.0, false, false, 0.0); if (C.O().KTotal > 0.5) Above += Dt; }
	HTS_CHECK_EQ(C.Puffs, 1);
	HTS_CHECK(C.PeakK >= 1.5 && C.PeakK <= 4.8);
	HTS_CHECK(C.PeakK > Warm.PeakK * 1.8);
	HTS_CHECK(Above >= 3.0);                                     // lasts: seconds, not a flash
	HTS_CHECK(C.O().Tint[0] > 0.65);                             // white
}

HTS_TEST(Smoke_Key_Off_Stops_The_Smoke_At_Once_No_Final_Cloud)
{
	Drive D;
	SettleFull(D, 1500.0);
	D.ResetStats();
	D.Hold(4.0, 0.0, 0.0, 0.0, false, false, 5.0, false);          // the fuel is cut, the engine stops
	HTS_CHECK(D.O().KTotal < 0.05);
	HTS_CHECK(!D.O().bEmitting);
	HTS_CHECK_EQ(D.Puffs, 0);
}

HTS_TEST(Smoke_Altitude_Makes_The_Full_Load_Smoke_Richer_Mechanical_Pump_More_Than_Electronic)
{
	for (int Cls : { 2, 1 })
	{
		EngineSpec Sp; Sp.SmokeClass = Cls;
		Ambient Low, High; High.AltitudeM = 2000.0;
		Drive A(Sp, 85.0, Low), B(Sp, 85.0, High);
		SettleFull(A, 1500.0); SettleFull(B, 1500.0);
		const double Ratio = B.O().KSoot / A.O().KSoot;
		if (Cls == 2) { HTS_CHECK(Ratio >= 1.5 && Ratio <= 2.8); }
		else { HTS_CHECK(Ratio >= 1.15 && Ratio <= 1.8); }
		HTS_CHECK(B.O().Lambda < A.O().Lambda);
	}
	// and more at 3000 m than at 2000 m
	Ambient H2, H3; H2.AltitudeM = 2000.0; H3.AltitudeM = 3000.0;
	Drive B2(EngineSpec(), 85.0, H2), B3(EngineSpec(), 85.0, H3);
	SettleFull(B2, 1500.0); SettleFull(B3, 1500.0);
	HTS_CHECK(B3.O().KSoot > B2.O().KSoot);
}

HTS_TEST(Smoke_Overloaded_Lugging_Climb_Is_Black)
{
	Drive D;
	D.Hold(10.0, 1050.0, 1.0, 0.5);                              // under 1.1 x the peak-torque rpm, the boost half up
	HTS_CHECK(D.O().KSoot >= 3.0 && D.O().KSoot <= 8.5);
	HTS_CHECK(D.O().Ringelmann >= 1.5);
}

// ======================================================================= the smoke classes: the era and the condition

HTS_TEST(Smoke_Classes_Are_Ordered_From_Clean_To_Smoker)
{
	double Peak[NumClasses], Steady[NumClasses];
	for (int C = 0; C < NumClasses; ++C)
	{
		EngineSpec Sp; Sp.SmokeClass = C;
		Drive D(Sp);
		D.Hold(2.0, 600.0, 0.0, 0.0, false, false, 0.0);
		D.ResetStats();
		D.Ramp(3.0, 700.0, 1150.0, 1.0, -1.0, 2.0);
		Peak[C] = D.PeakK;
		SettleFull(D, 1500.0);
		Steady[C] = D.O().KTotal;
	}
	for (int C = 1; C < NumClasses; ++C) { HTS_CHECK_MSG(Peak[C] > Peak[C - 1], "launch peak rises with the class"); HTS_CHECK_MSG(Steady[C] > Steady[C - 1] * 0.95, "steady climb rises with the class"); }
	HTS_CHECK(Peak[0] < 0.1 && Steady[0] < 0.1);                 // a BS-VI truck with a filter: nothing
	HTS_CHECK(Peak[1] >= 0.8 && Peak[1] <= 3.5);                 // BS-IV: a light grey wisp at the worst
	HTS_CHECK(Peak[2] >= 4.0 && Peak[2] <= 14.0);
	HTS_CHECK(Peak[3] >= 10.0 && Peak[3] <= 42.0);
	HTS_CHECK(Peak[4] >= 14.0 && Peak[4] <= 80.0);
	HTS_CHECK(Steady[1] >= 0.2 && Steady[1] <= 1.0);
	HTS_CHECK(Steady[2] >= 1.0 && Steady[2] <= 3.8);
	HTS_CHECK(Steady[3] >= 2.0 && Steady[3] <= 9.0);
}

HTS_TEST(Smoke_Class_Is_Clamped_And_Nonsense_Falls_Back)
{
	HTS_CHECK_EQ(std::string(ClassOf(-3).Name), std::string(ClassOf(0).Name));
	HTS_CHECK_EQ(std::string(ClassOf(99).Name), std::string(ClassOf(NumClasses - 1).Name));
	for (int C = 0; C < NumClasses; ++C) { HTS_CHECK(ClassOf(C).LambdaFull > 1.0 && ClassOf(C).LimiterQuality >= 0.0 && ClassOf(C).LimiterQuality <= 1.0 && ClassOf(C).Filter > 0.0 && ClassOf(C).Filter <= 1.0); }
	EngineSpec Sp; Sp.SmokeClass = 99;
	Drive D(Sp);
	D.Hold(2.0, 1500.0, 1.0, 1.0);
	HTS_CHECK(Finite(D.O()) && InRange(D.O()));
}

// ======================================================================= the pure maths

HTS_TEST(Smoke_Soot_Law_Matches_Its_Anchors)
{
	HTS_CHECK_NEAR(Smoke::SootK(1.7), 0.12, 0.01);
	HTS_CHECK_NEAR(Smoke::SootK(1.4), 0.89, 0.08);
	HTS_CHECK_NEAR(Smoke::SootK(1.3), 1.74, 0.15);
	HTS_CHECK_NEAR(Smoke::SootK(1.2), 3.4, 0.3);
	HTS_CHECK_NEAR(Smoke::SootK(1.1), 6.6, 0.5);
	HTS_CHECK_NEAR(Smoke::SootK(1.0), 12.9, 1.0);
	HTS_CHECK(Smoke::SootK(0.2) <= 40.0 + 1e-9);                 // capped: the densest smoke
	double Prev = 1e9;
	for (double L = 0.8; L <= 6.0; L += 0.05) { const double K = Smoke::SootK(L); HTS_CHECK(K <= Prev + 1e-12); Prev = K; }     // richer is never cleaner
	HTS_CHECK(Smoke::SootK(Nan) >= 0.0 && std::isfinite(Smoke::SootK(Nan)));
	HTS_CHECK(Smoke::SootK(Inf) >= 0.0 && Smoke::SootK(Inf) < 0.01);
	HTS_CHECK(std::isfinite(Smoke::SootK(-Inf)) && Smoke::SootK(-Inf) <= 40.0);
}

HTS_TEST(Smoke_Anchor_Free_Acceleration_Limit_Is_A_Ringelmann_One_To_Two_Plume)
{
	// the legal free-acceleration limit 2.4 m^-1 (65 HSU over 430 mm) over a 127 mm pipe: opacity 1 - exp(-0.31) = 26 %: Ringelmann 1 (20 %) to 2 (40 %)
	const double Op = 1.0 - std::exp(-2.44 * 0.127);
	HTS_CHECK(Op > 0.20 && Op < 0.40);
	HTS_CHECK_NEAR(-std::log(1.0 - 0.65) / 0.43, 2.44, 0.01);
	HTS_CHECK_NEAR(-std::log(1.0 - 0.20) / 0.127, 1.76, 0.01);   // Ringelmann 1 over the pipe
	HTS_CHECK_NEAR(-std::log(1.0 - 0.40) / 0.127, 4.02, 0.02);
}

HTS_TEST(Smoke_Air_Density_And_Pressure_Follow_The_Atmosphere)
{
	HTS_CHECK_NEAR(Smoke::AirDensityRatio(0.0), 1.0, 1e-9);
	HTS_CHECK_NEAR(Smoke::AirDensityRatio(2000.0), 0.822, 0.005);
	HTS_CHECK_NEAR(Smoke::AirDensityRatio(3000.0), 0.742, 0.005);
	HTS_CHECK_NEAR(Smoke::PressureHpa(0.0), 1013.25, 0.5);
	HTS_CHECK_NEAR(Smoke::PressureHpa(2000.0), 795.0, 6.0);
	HTS_CHECK(Smoke::AirDensityRatio(-5000.0) <= 1.5 && Smoke::AirDensityRatio(50000.0) > 0.0);          // outside the model: bounded, positive
	HTS_CHECK(std::isfinite(Smoke::AirDensityRatio(Nan)));
}

HTS_TEST(Smoke_Saturation_Mixing_Ratio_Is_The_Textbook_Curve)
{
	HTS_CHECK_NEAR(Smoke::SaturationMixingRatio(20.0, 1013.25), 0.0147, 0.0006);
	HTS_CHECK_NEAR(Smoke::SaturationMixingRatio(0.0, 1013.25), 0.00381, 0.0002);
	HTS_CHECK_NEAR(Smoke::SaturationMixingRatio(30.0, 1013.25), 0.0273, 0.001);
	HTS_CHECK(Smoke::SaturationMixingRatio(10.0, 800.0) > Smoke::SaturationMixingRatio(10.0, 1013.25));     // thinner air holds more per kilogram
	double Prev = 0.0;
	for (double T = -30.0; T <= 60.0; T += 1.0) { const double W = Smoke::SaturationMixingRatio(T, 1013.25); HTS_CHECK(W > Prev); Prev = W; }
}

HTS_TEST(Smoke_Steam_Plume_Needs_Very_Cold_Moist_Air_And_A_Cold_Engine_Needs_Less)
{
	// the mixing line of a hot, lean diesel exhaust with ambient air crosses saturation only in very cold air (the physics of the research, section 6): never above freezing
	const double P = Smoke::PressureHpa(0.0);
	for (double T : { 30.0, 20.0, 10.0, 0.0 })                       // (a cold exhaust of 60 C only comes with a lean idle, 150 C with lambda over 2.5: the combinations that exist)
		for (double Rh : { 0.3, 0.6, 1.0 })
			for (double Te : { 60.0, 150.0, 450.0 })
				{
					const double Lam = Te < 100.0 ? 5.0 : (Te < 300.0 ? 2.5 : 1.4);
					HTS_CHECK_MSG(Smoke::Condensate(T, Rh, P, Te, Lam) <= 5e-7, "no visible steam at 0 C or more");
				}
	// colder is more, damper is more, the hot full-load exhaust brings the most water
	const double Cold = Smoke::Condensate(-25.0, 0.9, P, 450.0, 1.6), Colder = Smoke::Condensate(-30.0, 0.9, P, 450.0, 1.6), Dry = Smoke::Condensate(-25.0, 0.3, P, 450.0, 1.6);
	HTS_CHECK(Cold > 0.0);
	HTS_CHECK(Colder > Cold);
	HTS_CHECK(Cold > Dry);
	HTS_CHECK(Cold > Smoke::Condensate(-25.0, 0.9, P, 150.0, 5.0));
	// a cold exhaust system (the first minutes) steams in much milder frost than a hot one
	HTS_CHECK(Smoke::Condensate(-14.0, 0.95, P, 60.0, 5.0) > 0.0);
	HTS_CHECK(Smoke::Condensate(-14.0, 0.95, P, 450.0, 1.6) <= 1e-9);
	// thin air condenses less per kilogram at the same temperature
	HTS_CHECK(Smoke::Condensate(-25.0, 0.9, Smoke::PressureHpa(3000.0), 450.0, 1.6) < Cold);
	// where it starts at full load (printed for the research file)
	double Threshold = 99.0;
	for (double T = 15.0; T > -40.0; T -= 0.5) if (Smoke::Condensate(T, 0.85, P, 450.0, 1.6) > 1e-6) { Threshold = T; break; }
	if (HtsTest::G.bVerbose) std::printf("      steam threshold at 85 %% humidity, full load: %.1f C\n", Threshold);
	HTS_CHECK(Threshold < -5.0 && Threshold > -35.0);
}

HTS_TEST(Smoke_Steam_Shows_In_The_Output_Only_In_Hard_Frost_Or_From_A_Cold_Engine)
{
	Ambient Frost; Frost.TempC = -26.0; Frost.Humidity01 = 0.9;
	Drive Hot(EngineSpec(), 85.0, Frost);
	Hot.Hold(10.0, 1500.0, 0.5, 1.0);
	HTS_CHECK(Hot.O().KVapour > 0.1);
	HTS_CHECK(Hot.O().Tint[0] > 0.5);
	// in a hard frost at idle: only the cold engine's cold exhaust steams, the warm one does not
	Ambient Mild; Mild.TempC = -24.0; Mild.Humidity01 = 0.95;
	Drive ColdEngine(EngineSpec(), -1.0, Mild);
	ColdEngine.Step(0.0, 0.0, -1.0, false, false, 0.0, false);
	ColdEngine.Hold(20.0, 650.0, 0.0, 0.0, false, false, 0.0);
	Drive WarmEngine(EngineSpec(), 85.0, Mild);
	WarmEngine.Hold(20.0, 650.0, 0.0, 0.0, false, false, 0.0);
	HTS_CHECK(ColdEngine.O().KVapour > 0.02);
	HTS_CHECK(WarmEngine.O().KVapour < 1e-6);
	Ambient Warm;
	Drive W(EngineSpec(), 85.0, Warm);
	W.Hold(10.0, 1500.0, 0.8, 1.0);
	HTS_CHECK(W.O().KVapour < 1e-6);
}

HTS_TEST(Smoke_Jet_Buoyancy_And_Briggs_Rise_Match_The_Research_Numbers)
{
	HTS_CHECK_NEAR(Smoke::JetSpeed(60.0, 0.127, 1.0), 47.2, 0.5);        // 6.2 x 60 x 0.127 / 1
	HTS_CHECK_NEAR(Smoke::JetSpeed(60.0, 0.127, 4.0), 11.8, 0.2);
	HTS_CHECK_NEAR(Smoke::JetSpeed(60.0, 0.127, 10.0), 4.7, 0.1);
	HTS_CHECK_NEAR(Smoke::JetSpeed(60.0, 0.127, 0.0), 60.0, 1e-9);       // before the core ends the jet is the exit speed
	HTS_CHECK(Smoke::JetSpeed(60.0, 0.127, 0.3) <= 60.0 + 1e-9);
	const double F = Smoke::BuoyancyFlux(60.0, 0.127, 773.15, 293.15);
	HTS_CHECK_NEAR(F, 1.47, 0.1);
	HTS_CHECK_NEAR(Smoke::BuoyancyFlux(4.7, 0.127, 423.15, 293.15), 0.0538, 0.01);
	HTS_CHECK_NEAR(Smoke::BriggsRise(1.37, 10.0, 16.7), 0.49, 0.04);     // at 60 km/h, 10 m behind: half a metre
	HTS_CHECK_NEAR(Smoke::BriggsRise(1.37, 10.0, 1.0), 8.2, 0.5);        // at a standstill in a breeze: it climbs
	HTS_CHECK(Smoke::BriggsRise(1.37, 10.0, 0.0) > 0.0 && std::isfinite(Smoke::BriggsRise(1.37, 10.0, 0.0)));
}

// ======================================================================= the exhaust stream

HTS_TEST(Smoke_Exhaust_Flow_Speed_And_Temperature_Span_From_Idle_To_Rated)
{
	Drive Idle;
	Idle.Hold(10.0, 650.0, 0.0, 0.0, false, false, 0.0);
	Drive Full;
	Full.Hold(10.0, 1800.0, 1.0, 1.0);
	HTS_CHECK(Idle.O().ExitSpeedMs >= 3.0 && Idle.O().ExitSpeedMs <= 9.0);
	HTS_CHECK(Full.O().ExitSpeedMs >= 40.0 && Full.O().ExitSpeedMs <= 85.0);
	HTS_CHECK(Idle.O().ExitTempC >= 110.0 && Idle.O().ExitTempC <= 260.0);
	HTS_CHECK(Full.O().ExitTempC >= 400.0 && Full.O().ExitTempC <= 600.0);
	HTS_CHECK(Idle.O().ExhaustKgS >= 0.03 && Idle.O().ExhaustKgS <= 0.09);
	HTS_CHECK(Full.O().ExhaustKgS >= 0.25 && Full.O().ExhaustKgS <= 0.55);
	HTS_CHECK(Full.O().BuoyancyAccel > Idle.O().BuoyancyAccel);
	HTS_CHECK(Idle.O().BuoyancyAccel >= 2.0 && Full.O().BuoyancyAccel <= 7.0);        // g x the density deficit of the hot gas
	// thinner air at altitude: less mass through the same pipe
	Ambient High; High.AltitudeM = 3000.0;
	Drive H(EngineSpec(), 85.0, High);
	H.Hold(10.0, 1800.0, 1.0, 1.0);
	HTS_CHECK(H.O().ExhaustKgS < Full.O().ExhaustKgS);
}

HTS_TEST(Smoke_Spawn_Rate_Is_Zero_When_Invisible_And_Grows_With_The_Speed_Of_The_Truck)
{
	Drive D;
	D.Hold(10.0, 600.0, 0.0, 0.0, false, false, 0.0);
	HTS_CHECK_EQ(D.O().SpawnRate, 0.0);
	Drive Slow, Fast;
	Slow.Hold(8.0, 1500.0, 1.0, 1.0, false, false, 2.0);
	Fast.Hold(8.0, 1500.0, 1.0, 1.0, false, false, 20.0);
	HTS_CHECK(Slow.O().SpawnRate >= 40.0);                  // QA 2026-10-28: 25 puffs a second left detached dots in the air; a continuous plume needs 40 and more
	HTS_CHECK(Fast.O().SpawnRate > Slow.O().SpawnRate);          // a moving truck lays its trail with more puffs per second so that there are no gaps
	HTS_CHECK(Fast.O().SpawnRate >= 80.0 && Fast.O().SpawnRate <= 120.0);
}

// ======================================================================= the engine's temperature

HTS_TEST(Smoke_Warm_Up_Under_Load_Takes_A_Few_Minutes_At_Idle_A_Quarter_Of_An_Hour)
{
	Ambient Mild; Mild.TempC = 20.0;
	Drive L(EngineSpec(), -1.0, Mild);
	double T60 = -1.0;
	for (double X = 0.0; X < 900.0; X += Dt)
	{
		L.Step(1500.0, 0.8, 1.0, false, false, 15.0);
		if (T60 < 0.0 && L.O().CoolantC >= 60.0) T60 = X;
	}
	HTS_CHECK(T60 > 120.0 && T60 < 360.0);                       // 2-6 minutes
	HTS_CHECK(L.O().CoolantC >= 75.0 && L.O().CoolantC <= 90.0); // the thermostat holds it

	Drive I(EngineSpec(), -1.0, Mild);
	double I60 = -1.0;
	for (double X = 0.0; X < 3600.0; X += 0.1)                   // idle: a coarse step is enough for a thermal state
	{
		I.Step(650.0, 0.0, 0.0, false, false, 0.0, true, 0.1);
		if (I60 < 0.0 && I.O().CoolantC >= 60.0) I60 = X;
	}
	HTS_CHECK_MSG(I60 > 600.0 && I60 < 1800.0, "idling to 60 C: 10-30 minutes");
	HTS_CHECK(I.O().CoolantC < 75.0);                            // a long idle in a mild air does not reach full temperature

	// a cold night at altitude: the same load takes longer, the engine never exceeds the thermostat's limit
	Ambient Night; Night.TempC = -2.0; Night.AltitudeM = 2000.0;
	Drive N(EngineSpec(), -1.0, Night);
	for (double X = 0.0; X < 1800.0; X += Dt) N.Step(1500.0, 1.0, 1.0, false, false, 12.0);
	HTS_CHECK(N.O().CoolantC <= 95.0 && N.O().CoolantC >= 70.0);
}

HTS_TEST(Smoke_Cold_White_Fades_Over_The_Warm_Up)
{
	Ambient Cold; Cold.TempC = 5.0;
	Drive D(EngineSpec(), -1.0, Cold);
	D.Step(0.0, 0.0, -1.0, false, false, 0.0, false);
	D.Hold(20.0, 650.0, 0.0, 0.0, false, false, 0.0);
	const double White0 = D.O().KWhite;
	for (double X = 0.0; X < 600.0; X += Dt) D.Step(1400.0, 0.5, 1.0, false, false, 12.0);       // ten minutes of driving
	HTS_CHECK(D.O().CoolantC > 60.0);
	D.Hold(20.0, 650.0, 0.0, 0.0, false, false, 0.0);
	HTS_CHECK(D.O().KWhite < 0.1 * White0);
}

// ======================================================================= break it

HTS_TEST(Smoke_Break_Foreign_Numbers_Never_Make_A_Nan_Or_An_Out_Of_Range_Value)
{
	const double Bad[] = { Nan, Inf, -Inf, -1.0, 0.0, 1e300, -1e300, 1e9, 7.0 };
	Drive D;
	for (double A : Bad)
		for (double B : Bad)
		{
			In I;
			I.Dt = 1.0 / 60.0; I.Rpm = A; I.Pedal = B; I.Boost = A; I.AltPower = B; I.SpeedMs = A; I.bEngineRunning = true; I.bShifting = (A == 0.0);
			Ambient Am; Am.TempC = B; Am.Humidity01 = A; Am.AltitudeM = B;
			const Out& O = D.S.Step(I, Am);
			HTS_CHECK_MSG(Finite(O), "finite");
			HTS_CHECK_MSG(InRange(O), "in range");
		}
	// bad time
	for (double T : { Nan, Inf, -1.0, 0.0, 1e-12, 100.0, 1e9 })
	{
		In I; I.Dt = T; I.Rpm = 1500.0; I.Pedal = 1.0; I.bEngineRunning = true;
		const Out& O = D.S.Step(I, Ambient());
		HTS_CHECK(Finite(O) && InRange(O));
	}
	// a spec with nonsense
	EngineSpec Bad2; Bad2.IdleRpm = 0.0; Bad2.RatedRpm = -5.0; Bad2.PeakTorqueNm = Nan; Bad2.TurboLag = 0.0; Bad2.PipeDiameterM = 0.0; Bad2.TurboOffTorque = 9.0; Bad2.RedlineRpm = Inf;
	Drive Z(Bad2);
	Z.Hold(5.0, 1500.0, 1.0);
	HTS_CHECK(Finite(Z.O()) && InRange(Z.O()));
	Z.Hold(5.0, 0.0, 0.0, 0.0, false, false, 0.0, false);
	HTS_CHECK(Finite(Z.O()) && InRange(Z.O()));
}

HTS_TEST(Smoke_Break_Zero_Rpm_With_The_Engine_Running_Is_Silent)
{
	Drive D;
	D.Hold(5.0, 0.0, 1.0, -1.0, false, false, 0.0, true);          // a stalled engine that still says it runs, pedal down
	HTS_CHECK(Finite(D.O()) && InRange(D.O()));
	HTS_CHECK(D.O().KTotal < 0.6);
	HTS_CHECK(D.O().ExitSpeedMs < 20.0);
}

HTS_TEST(Smoke_Break_Key_Spam_On_The_Ignition_Does_Not_Pile_Up_Clouds)
{
	Ambient Cold; Cold.TempC = 2.0;
	Drive D(EngineSpec(), -1.0, Cold);
	bool On = false;
	for (int I = 0; I < 600; ++I)                                  // ten seconds of 30 Hz key toggling
	{
		if (I % 2 == 0) On = !On;
		D.Step(On ? 650.0 : 0.0, 0.0, -1.0, false, false, 0.0, On);
	}
	HTS_CHECK(D.Puffs <= 4);                                       // a cloud needs three seconds to be a new cloud
	HTS_CHECK(D.PeakK <= 6.0);
	HTS_CHECK(Finite(D.O()) && InRange(D.O()));
}

HTS_TEST(Smoke_Break_Pedal_And_Rpm_Flicker_Every_Frame_Gives_A_Steady_Smoke_No_Strobe)
{
	Drive D;
	D.Hold(4.0, 1300.0, 0.6, 0.8);
	D.ResetStats();
	for (int I = 0; I < 600; ++I) D.Step(I % 2 ? 700.0 : 2000.0, I % 2 ? 0.0 : 1.0);            // the worst input: full swing every frame
	HTS_CHECK_MSG(D.MaxStep < 0.4, "the silencer's volume smooths what leaves the pipe: no frame-to-frame jump");
	HTS_CHECK(Finite(D.O()) && InRange(D.O()));
	// and in the player's terms: a driver tapping the pedal at 10 Hz does not make a strobe
	D.ResetStats();
	for (int I = 0; I < 600; ++I) D.Step(1500.0, (I / 3) % 2 ? 1.0 : 0.1);
	HTS_CHECK(D.MaxStep < 0.4);
}

HTS_TEST(Smoke_Break_Instant_Gear_Changes_And_Rpm_Jumps_Stay_Bounded_And_Smooth)
{
	Drive D;
	SettleFull(D, 1600.0);
	D.ResetStats();
	for (int G = 0; G < 40; ++G)
	{
		D.Hold(0.4, 1600.0, 1.0, -1.0, true);                      // a shift, 0.4 s
		D.Hold(0.6, 900.0 + 40.0 * (G % 5) * 25.0, 1.0);           // a different rpm each time
	}
	HTS_CHECK(D.PeakK <= 14.0);
	HTS_CHECK(D.MaxStep < 0.6);
	HTS_CHECK(Finite(D.O()) && InRange(D.O()));
}

HTS_TEST(Smoke_Break_The_Frame_Rate_Does_Not_Change_The_Smoke)
{
	double Peak[4], PeakT[4], End[4];
	const double Rates[4] = { 30.0, 60.0, 144.0, 240.0 };
	for (int R = 0; R < 4; ++R)
	{
		const double H = 1.0 / Rates[R];
		Drive D;
		for (double X = 0.0; X < 2.0; X += H) D.Step(600.0, 0.0, 0.0, false, false, 0.0, true, H);
		D.ResetStats(); D.T = 0.0;
		for (double X = 0.0; X < 3.0; X += H) D.Step(700.0 + 450.0 * X / 3.0, 1.0, -1.0, false, false, 2.0, true, H);
		for (double X = 0.0; X < 6.0; X += H) D.Step(1150.0 + 300.0 * X / 6.0, 1.0, -1.0, false, false, 8.0, true, H);
		Peak[R] = D.PeakK; PeakT[R] = D.PeakT; End[R] = D.O().KTotal;
	}
	for (int R = 1; R < 4; ++R)
	{
		HTS_CHECK_NEAR(Peak[R], Peak[1], 0.1 * Peak[1]);
		HTS_CHECK_NEAR(PeakT[R], PeakT[1], 0.3);
		HTS_CHECK_NEAR(End[R], End[1], 0.1 * End[1] + 0.05);
	}
}

HTS_TEST(Smoke_Break_A_Hundred_Hours_Of_Random_Driving_Never_Leaves_The_Bounds)
{
	uint64_t Seed = HtsTest::G.Seed;
	auto Rnd = [&Seed]() { Seed = Seed * 6364136223846793005ull + 1442695040888963407ull; return static_cast<double>((Seed >> 33) & 0xFFFFF) / 1048575.0; };
	Drive D;
	double Rpm = 800.0, Pedal = 0.0;
	const int Frames = 60 * 60 * 30 * HtsTest::G.Scale;                 // 30 minutes of game time (x scale)
	for (int I = 0; I < Frames; ++I)
	{
		if (I % 40 == 0) { Rpm = 500.0 + 1800.0 * Rnd(); Pedal = Rnd() < 0.3 ? 0.0 : Rnd(); }
		const bool bShift = Rnd() < 0.002, bBrake = Rnd() < 0.004, bRun = Rnd() > 0.0005;
		D.Step(Rpm, Pedal, Rnd() < 0.3 ? Rnd() : -1.0, bShift, bBrake, 30.0 * Rnd(), bRun);
		if (!Finite(D.O()) || !InRange(D.O())) { HTS_FAIL("left the bounds at frame " + std::to_string(I)); break; }
	}
	HTS_CHECK(D.O().CoolantC >= -50.0 && D.O().CoolantC <= 110.0);
}

HTS_TEST(Smoke_Break_Changing_The_Class_Or_Air_In_The_Middle_Of_A_Drive_Is_Smooth)
{
	Drive D;
	SettleFull(D, 1500.0);
	D.ResetStats();
	for (int I = 0; I < 120; ++I) { D.A.TempC = I < 60 ? 20.0 : -20.0; D.A.AltitudeM = I < 60 ? 0.0 : 4000.0; D.A.Humidity01 = I < 60 ? 0.2 : 1.0; D.Step(1500.0, 1.0, 1.0); }
	HTS_CHECK(D.MaxStep < 2.0);
	HTS_CHECK(Finite(D.O()) && InRange(D.O()));
}

// ======================================================================= traffic: no engine model, only the motion

HTS_TEST(Smoke_Traffic_Pedal_Follows_The_Load_Of_The_Motion)
{
	TrafficIn Stand;                                                      // standing
	HTS_CHECK_EQ(TrafficPedal(Stand), 0.0);
	TrafficIn Cruise; Cruise.SpeedMs = 17.0; Cruise.MassKg = 12000.0; Cruise.PowerKw = 200.0;
	HTS_CHECK(TrafficPedal(Cruise) < 0.35);
	TrafficIn Climb; Climb.SpeedMs = 5.0; Climb.GradeFrac = 0.10; Climb.MassKg = 40000.0; Climb.PowerKw = 250.0;
	HTS_CHECK(TrafficPedal(Climb) > 0.7);
	TrafficIn Brake = Cruise; Brake.AccelMs2 = -3.0;
	HTS_CHECK_EQ(TrafficPedal(Brake), 0.0);
	TrafficIn Downhill = Cruise; Downhill.GradeFrac = -0.08;
	HTS_CHECK_EQ(TrafficPedal(Downhill), 0.0);
	TrafficIn Bad; Bad.SpeedMs = Nan; Bad.AccelMs2 = Inf; Bad.GradeFrac = -Inf; Bad.MassKg = 0.0; Bad.PowerKw = Nan;
	const double Pd = TrafficPedal(Bad);
	HTS_CHECK(std::isfinite(Pd) && Pd >= 0.0 && Pd <= 1.0);
}

HTS_TEST(Smoke_Traffic_Heavy_Pulling_Away_Uphill_Smokes_And_Cruising_Does_Not)
{
	for (int Cls : { 2, 3 })
	{
		EngineSpec Sp; Sp.SmokeClass = Cls;
		Smoke S(Sp); Ambient A; S.Reset(A, 85.0);
		double Peak = 0.0;
		for (int I = 0; I < 100; ++I)                                    // 10 s at 10 Hz: pulling away on 6 % with 0.8 m/s2
		{
			TrafficIn T; T.Dt = 0.1; T.SpeedMs = std::min(8.0, 0.8 * 0.1 * I); T.AccelMs2 = T.SpeedMs < 8.0 ? 0.8 : 0.0; T.GradeFrac = 0.06; T.MassKg = 16000.0; T.PowerKw = 170.0;
			Peak = std::max(Peak, S.Step(TrafficToIn(T, Sp), A).KTotal);
		}
		if (Cls == 2) { HTS_CHECK(Peak >= 1.0 && Peak <= 14.0); } else { HTS_CHECK(Peak >= 2.0); }
		Smoke C(Sp); C.Reset(A, 85.0);
		for (int I = 0; I < 200; ++I) { TrafficIn T; T.Dt = 0.1; T.SpeedMs = 17.0; T.MassKg = 16000.0; T.PowerKw = 170.0; C.Step(TrafficToIn(T, Sp), A); }
		HTS_CHECK(C.Get().KTotal < 0.5);
		HTS_CHECK(Finite(C.Get()) && InRange(C.Get()));
	}
}

HTS_TEST(Smoke_Traffic_Step_At_Ten_Hertz_Matches_The_Step_At_Sixty)
{
	// the same drive at 0.1 s and at 1/60 s: the same smoke (traffic is stepped slowly on purpose)
	double End[2];
	for (int R = 0; R < 2; ++R)
	{
		const double H = R == 0 ? 0.1 : 1.0 / 60.0;
		EngineSpec Sp; Smoke S(Sp); Ambient A; S.Reset(A, 85.0);
		for (double X = 0.0; X < 12.0; X += H)
		{
			TrafficIn T; T.Dt = H; T.SpeedMs = 6.0; T.AccelMs2 = 0.5; T.GradeFrac = 0.08; T.MassKg = 20000.0; T.PowerKw = 180.0;
			S.Step(TrafficToIn(T, Sp), A);
		}
		End[R] = S.Get().KTotal;
	}
	HTS_CHECK_NEAR(End[0], End[1], 0.12 * End[1] + 0.05);
}

// ======================================================================= the report (printed with --verbose: the measured column of the research table, section 4)

HTS_TEST(Smoke_Report_Situation_Table)
{
	if (!HtsTest::G.bVerbose) return;
	std::printf("      %-44s %8s %8s %8s %6s  colour\n", "situation (class 2 unless named)", "peak k", "end k", "shade", "emit");
	auto Row = [](const char* Name, const Drive& D) { std::printf("      %-44s %8.2f %8.2f %8.1f %6s  %.2f %.2f %.2f\n", Name, D.PeakK, D.O().KTotal, D.MaxRing, D.O().bEmitting ? "yes" : "no", D.O().Tint[0], D.O().Tint[1], D.O().Tint[2]); };
	{ Drive D; D.Hold(20.0, 600.0, 0.0, 0.0, false, false, 0.0); D.ResetStats(); D.Hold(5.0, 600.0, 0.0, 0.0, false, false, 0.0); Row("idle, warm", D); }
	{ Ambient C; C.TempC = 5.0; C.AltitudeM = 1900.0; Drive D(EngineSpec(), -1.0, C); D.Step(0.0, 0.0, -1.0, false, false, 0.0, false); D.Hold(20.0, 600.0, 0.0, 0.0, false, false, 0.0); D.ResetStats(); D.Hold(5.0, 600.0, 0.0, 0.0, false, false, 0.0); Row("idle, cold (5 C, 1900 m)", D); }
	{ Drive D; D.Hold(12.0, 1400.0, 0.35, -1.0, false, false, 17.0); D.ResetStats(); D.Hold(5.0, 1400.0, 0.35, -1.0, false, false, 17.0); Row("cruise, high gear, 35 % pedal", D); }
	{ Drive D; SettleFull(D, 1500.0); D.ResetStats(); D.Hold(5.0, 1500.0, 1.0, 1.0); Row("climb, full pedal, 1500 rpm, full boost", D); }
	{ Drive D; D.Hold(8.0, 1000.0, 1.0, 0.8); D.ResetStats(); D.Hold(5.0, 1000.0, 1.0, 0.8); Row("lugging, full pedal, 1000 rpm", D); }
	{ Drive D; D.Hold(2.0, 600.0, 0.0, 0.0, false, false, 0.0); D.ResetStats(); D.Ramp(3.0, 700.0, 1150.0, 1.0, -1.0, 2.0); Row("hard launch (first 3 s)", D); }
	{ Drive D; SettleFull(D, 1500.0); D.Hold(0.5, 1500.0, 1.0, -1.0, true); D.ResetStats(); D.Ramp(1.5, 1100.0, 1250.0, 1.0, -1.0, 12.0); Row("upshift at full pedal (after the gap)", D); }
	{ Drive D; D.Hold(10.0, 1800.0, 0.0, 0.0, false, true, 12.0); D.ResetStats(); D.Hold(2.0, 1800.0, 0.0, 0.0, false, true, 12.0); Row("engine-brake descent", D); }
	{ Drive D; D.Hold(10.0, 1800.0, 0.0, -1.0, false, true, 12.0); D.ResetStats(); D.Hold(3.0, 1500.0, 1.0, -1.0, false, false, 12.0); Row("fuel restart after the engine brake", D); }
	{ Drive D(EngineSpec(), 85.0); D.Step(0.0, 0.0, -1.0, false, false, 0.0, false); D.ResetStats(); D.Hold(8.0, 650.0, 0.0, 0.0, false, false, 0.0); Row("start, warm", D); }
	{ Ambient C; C.TempC = 5.0; Drive D(EngineSpec(), -1.0, C); D.Step(0.0, 0.0, -1.0, false, false, 0.0, false); D.ResetStats(); D.Hold(8.0, 650.0, 0.0, 0.0, false, false, 0.0); Row("start, cold (5 C)", D); }
	for (int Cls = 0; Cls < NumClasses; ++Cls)
	{
		EngineSpec Sp; Sp.SmokeClass = Cls;
		char Name[80];
		{ Drive D(Sp); D.Hold(2.0, 600.0, 0.0, 0.0, false, false, 0.0); D.ResetStats(); D.Ramp(3.0, 700.0, 1150.0, 1.0, -1.0, 2.0); std::snprintf(Name, sizeof(Name), "class %d (%s): hard launch", Cls, ClassOf(Cls).Name); Row(Name, D); }
		{ Drive D(Sp); SettleFull(D, 1500.0); D.ResetStats(); D.Hold(5.0, 1500.0, 1.0, 1.0); std::snprintf(Name, sizeof(Name), "class %d (%s): climb", Cls, ClassOf(Cls).Name); Row(Name, D); }
	}
	for (double Alt : { 0.0, 1000.0, 2000.0, 3000.0 })
	{
		Ambient A; A.AltitudeM = Alt;
		Drive D(EngineSpec(), 85.0, A); SettleFull(D, 1500.0); D.ResetStats(); D.Hold(5.0, 1500.0, 1.0, 1.0);
		char Name[80]; std::snprintf(Name, sizeof(Name), "climb at %.0f m", Alt); Row(Name, D);
	}
}

// ---- the look of the plume of a moving truck (QA 2026-10-27: at 22 km/h the cloud sat beside the rear wheels and was a lane wide)

HTS_TEST(SmokeFx_Wake_Carries_The_Smoke_Along_With_The_Truck)
{
	HTS_CHECK_NEAR(WakeCarry(0.0), 0.0, 1e-9);                       // standing: no wake, the smoke hangs
	HTS_CHECK(WakeCarry(1.0) > 0.0 && WakeCarry(1.0) < WakeCarry(6.0));
	HTS_CHECK(WakeCarry(6.0) >= 0.3 && WakeCarry(6.0) <= 0.5);       // 22 km/h: the air beside the body moves with it at 0.3-0.5 of its speed (bluff-body wake, Hucho)
	HTS_CHECK(WakeCarry(30.0) <= 0.5);                               // never more than half: the wake does not outrun the body
	HTS_CHECK_NEAR(WakeCarry(-6.0), WakeCarry(6.0), 1e-9);           // reversing carries it just the same (the caller supplies the velocity vector)
}

HTS_TEST(SmokeFx_Stack_Mesh_Bounds_Guard)
{
	// 2026-10-28: the imported stack came in 100 times too big (a metre-wide grey cylinder taller than the truck, FBX unit): the loader checks the asset's bounds before it draws it (cm: 37 x 18 x 270)
	HTS_CHECK(StackMeshFits(37.35, 18.0, 270.0));
	HTS_CHECK(!StackMeshFits(3735.0, 1800.0, 27000.0));              // 100 times too big
	HTS_CHECK(!StackMeshFits(0.3735, 0.18, 2.7));                    // 100 times too small
	HTS_CHECK(!StackMeshFits(37.0, 18.0, 100.0));                    // wrong length: the scale would stretch it
	HTS_CHECK(!StackMeshFits(200.0, 18.0, 270.0));                   // never wider than 0.5 m
	HTS_CHECK(!StackMeshFits(Nan, 18.0, 270.0) && !StackMeshFits(37.0, Inf, 270.0) && !StackMeshFits(37.0, 18.0, -270.0));
}

HTS_TEST(SmokeFx_Night_Smoke_Is_Not_A_Glowing_Column)
{
	// 2026-10-28 night film: the puffs were pre-lit white and stayed bright at 22:00, a lit column 20 m high in the dark; the tint is scaled by the darkness of the place
	HTS_CHECK_NEAR(NightTintScale(0.0), 1.0, 1e-9);                  // day: untouched
	HTS_CHECK(NightTintScale(1.0) <= 0.06 && NightTintScale(1.0) > 0.0);   // night: nearly black, not invisible (moon, sky glow)
	double Prev = 2.0;
	for (int I = 0; I <= 20; ++I) { const double S = NightTintScale(I / 20.0); HTS_CHECK(S <= Prev + 1e-12); Prev = S; }    // darker place, darker smoke, never brighter
	HTS_CHECK(NightTintScale(0.5) > 0.2 && NightTintScale(0.5) < 0.8);      // dusk is in between
}

HTS_TEST(SmokeFx_Night_Scale_Breaks_On_Foreign_Numbers)
{
	HTS_CHECK_NEAR(NightTintScale(Nan), 1.0, 1e-9);                  // unknown light: the old look, not a black plume
	HTS_CHECK_NEAR(NightTintScale(-5.0), 1.0, 1e-9);
	HTS_CHECK(NightTintScale(5.0) <= 0.06 && NightTintScale(Inf) <= 0.06);
	HTS_CHECK(NightTintScale(-Inf) == 1.0);
}

HTS_TEST(SmokeFx_Wake_Breaks_On_Foreign_Numbers)
{
	HTS_CHECK_NEAR(WakeCarry(Nan), 0.0, 1e-9);
	HTS_CHECK(WakeCarry(Inf) <= 0.5 && WakeCarry(-Inf) <= 0.5 && WakeCarry(Inf) >= 0.0);
	HTS_CHECK(std::isfinite(WakeCarry(1e300)));
}

HTS_TEST(SmokeFx_Puff_Of_The_Yak_Does_Not_Fill_A_Lane)
{
	// the sprite is 240 cm x R(s) x scale across and R(s) ends at 1.05 m (Niagara system): the plume of a 100 mm pipe at full flow is about a metre and a half wide, not three
	const double Scale = PuffScale(0.10, 0.35);
	HTS_CHECK(Scale >= 0.6 && Scale <= 1.0);
	const double EndWidthM = 2.4 * 1.05 * Scale;
	HTS_CHECK(EndWidthM <= 2.6);                                  // producer 2026-10-28: 1.5-2.5 m after 2-3 s; the first value (3.2 m) filled a lane, 1.25 m left dots
	HTS_CHECK(EndWidthM >= 1.5);                                      // and not a pencil line either
}

HTS_TEST(SmokeFx_Puff_Scale_Follows_The_Pipe_And_The_Flow_And_Breaks_Safely)
{
	HTS_CHECK(PuffScale(0.127, 0.35) > PuffScale(0.05, 0.35));       // a wider pipe, a wider puff
	HTS_CHECK(PuffScale(0.10, 0.35) > PuffScale(0.10, 0.02));        // more flow, more puff
	HTS_CHECK(PuffScale(0.10, 5.0) <= PuffScale(0.10, 0.35) * 1.25); // the flow is capped
	for (double D : { Nan, Inf, -1.0, 0.0, 1e9 })
		for (double F : { Nan, Inf, -1.0, 0.0, 1e9 })
		{
			const double S = PuffScale(D, F);
			HTS_CHECK(std::isfinite(S) && S > 0.0 && S < 3.0);
		}
}

// ---- art direction (producer 2026-10-28: "very bad ... it looked like it was coming from the air"): the physical optical depth of a puff is far below what an eye needs; the visible one is a power law of it

HTS_TEST(SmokeFx_Visible_Tau_Is_Readable_For_A_Climb_And_Dense_For_A_Launch_And_Faint_At_Idle)
{
	const double D = 0.10;
	HTS_CHECK(VisibleTau0(0.10, D) >= 0.02 && VisibleTau0(0.10, D) <= 0.08);         // warm idle: a faint haze at most
	HTS_CHECK(VisibleTau0(1.83, D) >= 0.35 && VisibleTau0(1.83, D) <= 0.6);          // the full-load climb (k 1.83): a clearly visible grey-brown plume
	HTS_CHECK(VisibleTau0(10.0, D) >= 1.3 && VisibleTau0(10.0, D) <= 2.0);           // the turbo-lag launch: black and dense
	double Prev = 0.0;
	for (double K = 0.0; K <= 40.0; K += 0.25) { const double T = VisibleTau0(K, D); HTS_CHECK(T >= Prev - 1e-12); Prev = T; }       // never falls as the smoke gets thicker
	HTS_CHECK(VisibleTau0(40.0, D) <= 3.0);
}

HTS_TEST(SmokeFx_Visible_Tau_Breaks_On_Foreign_Numbers)
{
	for (double K : { Nan, Inf, -Inf, -5.0, 1e300 }) for (double D : { Nan, Inf, -1.0, 0.0, 1e9 })
	{
		const double T = VisibleTau0(K, D);
		HTS_CHECK(std::isfinite(T) && T >= 0.0 && T <= 3.0);
	}
}

// ---- the head 2026-10-28: warm cruise nearly invisible, the white of a cold engine light and short (a white pillar read as steam)

HTS_TEST(SmokeFx_Warm_Cruise_Is_Nearly_Invisible_And_The_Climb_Is_Not)
{
	const double D = 0.10;
	HTS_CHECK(VisibleTau0(0.3, D) <= 0.1);                           // cruise in a high gear (k 0.1-0.5)
	HTS_CHECK(VisibleTau0(0.5, D) <= 0.16);
	HTS_CHECK(VisibleTau0(1.83, D) >= 4.0 * VisibleTau0(0.3, D));    // the climb at least 4 times the cruise
}

HTS_TEST(SmokeFx_The_White_Of_A_Cold_Engine_Counts_A_Third_In_The_Picture)
{
	Out O;
	O.KSoot = 1.0; O.KWhite = 3.0; O.KBlue = 0.2; O.KVapour = 0.4; O.KStart = 2.0;
	HTS_CHECK_NEAR(VisibleK(O), 1.0 + 0.35 * 3.0 + 0.2 + 0.4 + 2.0, 1e-9);
	Out W; W.KWhite = 3.0;
	HTS_CHECK(VisibleK(W) < 1.1 && VisibleK(W) > 0.9);                // a cold idle's white (k 3) is about 1: a haze, not a pillar
	Out N; N.KSoot = Nan; N.KWhite = Inf; N.KBlue = -2.0;
	HTS_CHECK(std::isfinite(VisibleK(N)) && VisibleK(N) >= 0.0);
}
