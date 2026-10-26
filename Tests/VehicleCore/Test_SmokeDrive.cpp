// The smoke core on the real vehicle core: the game's Yak 6x4 (MakeGameYakSpec) driven through the harness, its rpm, gear, pedal and shifts fed to HtsSmoke the way the pawn does it.
// These are the integration tests of the exhaust smoke: a hard launch up a grade, a long climb, a cruise in the top gear, an exhaust-brake descent, the shifts, the altitude.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsSmoke.h"

using namespace HtsVeh;

namespace
{
	HtsSmoke::EngineSpec SmokeSpecOf(const Spec& S, int SmokeClass)
	{
		HtsSmoke::EngineSpec E;
		E.SmokeClass = SmokeClass;
		E.bTurbo = S.bTurbo;
		E.IdleRpm = S.IdleRpm; E.PeakTorqueRpm = S.PeakTorqueRpm; E.RatedRpm = S.RatedRpm; E.RedlineRpm = S.RedlineRpm;
		E.PeakTorqueNm = S.PeakTorqueNm; E.TurboOffTorque = S.TurboOffTorque; E.TurboLag = S.TurboLag;
		E.AltitudeFullPowerM = S.AltitudeFullPowerM; E.AltitudePowerLossPerKm = S.AltitudePowerLossPerKm;
		return E;
	}

	struct SmokeRun
	{
		Rig R;
		Terrain G;
		std::unique_ptr<HtsSmoke::Smoke> Sm;
		HtsSmoke::Ambient Amb;
		double SinceSmoke = 0.0;
		double PeakK = 0.0, PeakT = 0.0, PeakSoot = 0.0;
		int Shifts = 0;
		bool bWasShifting = false;

		SmokeRun(double Slope, double CargoT, int SmokeClass = 2, double AltitudeM = 0.0) : G(SlopedGround(Slope))
		{
			InitGameYak(R, G, CargoT);
			Sm = std::make_unique<HtsSmoke::Smoke>(SmokeSpecOf(R.S, SmokeClass));
			Amb.AltitudeM = AltitudeM;
			Sm->Reset(Amb, 85.0);                        // a warm engine: the cold start is not what these tests are about
			R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
			R.In.AltitudeM = AltitudeM;
		}

		void Step()
		{
			R.In.AltitudeM = Amb.AltitudeM;
			R.Step();
			SinceSmoke += R.Dt;
			if (SinceSmoke >= 1.0 / 60.0 - 1e-9)
			{
				const VehicleOut& O = R.Veh->Output();
				HtsSmoke::In I;
				I.Dt = SinceSmoke; SinceSmoke = 0.0;
				I.bEngineRunning = R.In.bIgnition;
				I.Rpm = O.EngineRpm;
				I.Pedal = R.In.Throttle * O.TractionControl;
				I.bShifting = O.bShifting;
				I.bEngineBrake = O.bEngineBrake;
				I.SpeedMs = O.SpeedMs;
				const HtsSmoke::Out& Out = Sm->Step(I, Amb);
				if (Out.KTotal > PeakK) { PeakK = Out.KTotal; PeakT = R.Time; }
				PeakSoot = std::max(PeakSoot, Out.KSoot);
				if (O.bShifting && !bWasShifting) ++Shifts;
				bWasShifting = O.bShifting;
			}
		}

		void Run(double Seconds) { const double T1 = R.Time + Seconds; while (R.Time < T1) Step(); }
		const HtsSmoke::Out& O() const { return Sm->Get(); }
	};
}

HTS_TEST(SmokeDrive_Laden_Yak_Pulling_Away_Up_A_12_Percent_Grade_Smokes_Black_Then_Settles)
{
	SmokeRun D(0.12, 14.5);
	D.R.In.Throttle = 1.0;
	D.Run(8.0);
	const double LaunchPeak = D.PeakK;
	const double LaunchMax = D.O().Ringelmann;
	if (HtsTest::G.bVerbose) std::printf("      launch: peak k %.1f at t %.1f s, gear %d rpm %.0f speed %.1f km/h\n", D.PeakK, D.PeakT - 2.0, D.R.Veh->Output().Gear, D.R.Veh->Output().EngineRpm, D.R.SpeedKmh());
	HTS_CHECK_MSG(LaunchPeak >= 3.0 && LaunchPeak <= 16.0, "a loaded 6x4 at full pedal from rest: black");
	D.Run(30.0);
	double Sum = 0.0; int N = 0;
	for (int I = 0; I < 60 * 30; ++I) { D.Step(); }
	for (int I = 0; I < 60 * 30; ++I) { D.Step(); Sum += D.O().KSoot; ++N; }
	const double Climb = Sum / N;
	if (HtsTest::G.bVerbose) std::printf("      climb 68-98 s: mean k %.2f, gear %d rpm %.0f speed %.1f km/h boost est %.2f\n", Climb, D.R.Veh->Output().Gear, D.R.Veh->Output().EngineRpm, D.R.SpeedKmh(), D.O().Boost);
	HTS_CHECK(Climb >= 0.8 && Climb <= 4.5);
	HTS_CHECK(Climb < LaunchPeak);
	HTS_CHECK(D.O().Tint[0] < 0.3);
	(void)LaunchMax;
}

HTS_TEST(SmokeDrive_Cruise_In_A_High_Gear_On_The_Flat_Is_Almost_Clean)
{
	SmokeRun D(0.0, 5.0);
	D.R.In.Throttle = 0.7;
	D.Run(40.0);                                                  // up to speed
	D.R.In.Throttle = 0.25;
	D.Run(30.0);
	if (HtsTest::G.bVerbose) std::printf("      cruise: %.1f km/h gear %d rpm %.0f k %.2f\n", D.R.SpeedKmh(), D.R.Veh->Output().Gear, D.R.Veh->Output().EngineRpm, D.O().KTotal);
	HTS_CHECK(D.R.Veh->Output().Gear >= 5);
	HTS_CHECK(D.O().KTotal <= 0.5);
	HTS_CHECK(!D.O().bEmitting || D.O().Opacity0 < 0.06);
	HTS_CHECK(D.O().Ringelmann < 0.5);
}

HTS_TEST(SmokeDrive_Exhaust_Brake_Descent_Is_Clean)
{
	SmokeRun D(-0.08, 14.5);
	D.R.In.Throttle = 0.0;
	D.R.In.EngineBrakeLevel = 3;
	D.Run(10.0);
	D.R.B.V = D.R.B.R.Fwd * 14.0;                                  // rolling at 50 km/h: the descent has begun
	D.Run(50.0);
	if (HtsTest::G.bVerbose) std::printf("      descent: %.1f km/h gear %d rpm %.0f engine brake %d k %.3f\n", D.R.SpeedKmh(), D.R.Veh->Output().Gear, D.R.Veh->Output().EngineRpm, D.R.Veh->Output().bEngineBrake ? 1 : 0, D.O().KTotal);
	HTS_CHECK(D.O().KTotal < 0.25);
	HTS_CHECK(!D.O().bEmitting);
}

HTS_TEST(SmokeDrive_Low_Gear_Pull_Smokes_More_Than_The_Same_Truck_Cruising)
{
	SmokeRun Hill(0.12, 14.5), Flat(0.0, 14.5);
	Hill.R.In.Throttle = 1.0; Flat.R.In.Throttle = 0.7;
	Hill.Run(60.0); Flat.Run(40.0);
	Flat.R.In.Throttle = 0.25;
	Flat.Run(30.0);
	HTS_CHECK(Hill.O().KSoot > 4.0 * Flat.O().KSoot);
}

HTS_TEST(SmokeDrive_A_Climb_Smokes_More_At_2000_M_Than_At_The_Valley)
{
	SmokeRun Low(0.10, 14.5, 2, 0.0), High(0.10, 14.5, 2, 2000.0);
	Low.R.In.Throttle = 1.0; High.R.In.Throttle = 1.0;
	Low.Run(70.0); High.Run(70.0);
	double SumL = 0.0, SumH = 0.0;
	for (int I = 0; I < 60 * 20; ++I) { Low.Step(); High.Step(); SumL += Low.O().KSoot; SumH += High.O().KSoot; }
	if (HtsTest::G.bVerbose) std::printf("      climb at 0 m: mean k %.2f (%.1f km/h), at 2000 m: %.2f (%.1f km/h)\n", SumL / 1200.0, Low.R.SpeedKmh(), SumH / 1200.0, High.R.SpeedKmh());
	HTS_CHECK(SumH > 1.2 * SumL);
}

HTS_TEST(SmokeDrive_Every_Smoke_Class_Is_Ordered_On_The_Same_Climb)
{
	double Mean[HtsSmoke::NumClasses];
	for (int C = 0; C < HtsSmoke::NumClasses; ++C)
	{
		SmokeRun D(0.12, 14.5, C);
		D.R.In.Throttle = 1.0;
		D.Run(60.0);
		double Sum = 0.0;
		for (int I = 0; I < 60 * 15; ++I) { D.Step(); Sum += D.O().KTotal; }
		Mean[C] = Sum / 900.0;
	}
	for (int C = 1; C < HtsSmoke::NumClasses; ++C) HTS_CHECK(Mean[C] > Mean[C - 1]);
	HTS_CHECK(Mean[0] < 0.1);
}
