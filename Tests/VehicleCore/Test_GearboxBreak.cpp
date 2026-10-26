// Trying to break the automated box, the clutch, the hill hold and the locks of 2026-10-26: random pedals (stamped, held, both at once), random lock switching, random grades from a 20 % descent
// to a 30 % climb, loads from empty to 40 t, frame-time spikes. Nothing may go non-finite, the gear stays in range, the box may not chatter (more than one shift a second on average), the engine may not
// be driven far past its redline by the box, and a truck asked to stand on its brake stands.
#include "HtsTest.h"
#include "Harness.h"

#include <random>

using namespace HtsVeh;

HTS_TEST(GearboxBreak_Random_Pedals_Grades_Loads_And_Spikes)
{
	std::mt19937_64 Rng(HtsTest::G.Seed);
	std::uniform_real_distribution<double> U(0.0, 1.0);
	const int Episodes = 40 * HtsTest::G.Scale;
	int Bad = 0, MaxShiftsPerMin = 0;
	double MaxRpmRatio = 0.0;
	for (int E = 0; E < Episodes; ++E)
	{
		const double Grade = -0.20 + 0.50 * U(Rng), Cargo = 27.3 * U(Rng);
		Terrain G = SlopedGround(Grade, 0.06 * (U(Rng) - 0.5));
		Rig R;
		InitGameYak(R, G, Cargo);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		int Shifts = 0, PrevGear = R.Veh->Output().Gear;
		bool bFinite = true;
		const double T0 = R.Time;
		double NextChange = 0.0;
		while (R.Time < T0 + 30.0)
		{
			if (R.Time - T0 >= NextChange)
			{
				const double P = U(Rng);
				R.In.Throttle = P < 0.3 ? 0.0 : (P < 0.6 ? 1.0 : U(Rng));
				R.In.Brake = U(Rng) < 0.25 ? (U(Rng) < 0.5 ? 1.0 : U(Rng)) : 0.0;
				R.In.bDiffLock = U(Rng) < 0.2; R.In.bInterAxleLock = U(Rng) < 0.2;
				R.In.bParkingBrake = U(Rng) < 0.05;
				NextChange += 0.2 + 3.0 * U(Rng);
			}
			R.Dt = U(Rng) < 0.01 ? 1.0 / 30.0 : 1.0 / 120.0;          // now and then a long frame
			R.Step();
			const VehicleOut& O = R.Veh->Output();
			if (!std::isfinite(O.EngineRpm) || !std::isfinite(O.SpeedMs) || !std::isfinite(R.B.Com.X) || !std::isfinite(O.DriveN)) { bFinite = false; break; }
			if (O.Gear != PrevGear) { ++Shifts; PrevGear = O.Gear; }
			HTS_CHECK(O.Gear >= -1 && O.Gear <= static_cast<int32_t>(R.S.GearRatios.size()));
			if (Grade > -0.05 && O.EngineRpm / R.S.RedlineRpm > MaxRpmRatio)      // on a steep descent the overrun may push the engine (the overspeed protection holds it)
			{
				MaxRpmRatio = O.EngineRpm / R.S.RedlineRpm;
				if (MaxRpmRatio > 1.15) std::printf("      over-rev %.2f: grade %.3f cargo %.1f t gear %d speed %.2f thr %.2f brk %.2f park %d slip %.0f shifting %d\n", MaxRpmRatio, Grade, Cargo, O.Gear, O.SpeedMs, R.In.Throttle, R.In.Brake, R.In.bParkingBrake ? 1 : 0, O.ClutchSlipRpm, O.bShifting ? 1 : 0);
			}
		}
		R.Dt = 1.0 / 120.0;
		MaxShiftsPerMin = std::max(MaxShiftsPerMin, Shifts * 2);
		if (!bFinite) ++Bad;
		HTS_CHECK_MSG(bFinite, "a non-finite state on grade " + HtsTest::Show(Grade) + " with " + HtsTest::Show(Cargo) + " t");
		HTS_CHECK_MSG(Shifts <= 30, "the box chatters: " + HtsTest::Show(Shifts) + " shifts in 30 s on grade " + HtsTest::Show(Grade) + " with " + HtsTest::Show(Cargo) + " t");
		// then both pedals released and the parking brake on: it must stand where it can (the parking brake holds 18 % with a laden truck by law)
		if (bFinite && std::fabs(Grade) < 0.15)
		{
			// both pedals off and the parking brake on, as a player parks (the random pedals may have selected reverse with a second press at a standstill, and in reverse that pedal drives the
			// truck back: the first version of this test "braked" a reversing truck backwards down the grade)
			// The wait reads the whole velocity, not the speed along the body: a truck that spun on the descent (no ABS, the random full pedal locks the wheels) slides sideways with no speed
			// along its body (seed 424242: 6.4 m "creep" that was the end of such a slide)
			R.In.Throttle = 0.0; R.In.Brake = 0.0; R.In.bParkingBrake = true;
			for (int K = 0; K < 120 * 40 && R.B.V.Size() > 0.05; ++K) R.Step();        // from 90 km/h down a 15 % slope the spring brake (0.3 g against 0.15 g) takes about 17 s
			R.Run(0.5);
			const V3 P0 = R.B.Origin;
			R.Run(4.0);
			const VehicleOut& Ov = R.Veh->Output();
			HTS_CHECK_MSG((R.B.Origin - P0).Size() < 0.2, "the truck creeps on its parking brake on grade " + HtsTest::Show(Grade) + " with " + HtsTest::Show(Cargo) + " t: " + HtsTest::Show((R.B.Origin - P0).Size()) + " m; gear " + HtsTest::Show(Ov.Gear) + ", speed " + HtsTest::Show(Ov.SpeedMs) + ", yaw " + HtsTest::Show(R.YawDeg()) + ", roll " + HtsTest::Show(R.RollDeg()) + ", grounded " + HtsTest::Show(Ov.GroundedWheels) + ", locks " + HtsTest::Show(R.In.bDiffLock));
		}
	}
	std::printf("    %d random episodes of 30 s: %d non-finite, at most %d shifts a minute, engine at most %.2f x the redline (not on steep descents)\n", Episodes, Bad, MaxShiftsPerMin, MaxRpmRatio);
	HTS_CHECK(MaxRpmRatio < 1.15);
}

// ---- the descent hold of the upshift (a light pedal downhill lands only clear of the brake's downshift band) must not trap the box: a light pedal on 8 % down, empty and laden, from 15 km/h for a minute,
// the truck gathering speed: the box goes up as the revs rise; the engine runs past its redline only in the top gear (laden with no brake the KrAZ runs away on 8 %: 81 km/h at 2550 rpm, the
// engine and the flap cannot hold 24 t there, as on the real truck: the driver has to brake)
HTS_TEST(GearboxBreak_Descent_Hold_Does_Not_Trap_The_Box)
{
	for (const double Cargo : { 0.0, YakCargoT })
		for (const double Pedal : { 0.15, 0.35 })
		{
			Terrain G = SlopedGround(-0.08);
			Rig R;
			InitGameYak(R, G, Cargo);
			R.In.bParkingBrake = false; R.In.Throttle = Pedal;
			R.B.V = V3(15.0 / 3.6, 0.0, 0.0); R.Veh->OnTeleport(15.0 / 3.6);
			double MaxRpm = 0.0;
			bool bOverRevBelowTop = false;
			int MaxGear = 0;
			for (int I = 0; I < 120 * 60; ++I)
			{
				R.Step();
				const VehicleOut& O = R.Veh->Output();
				MaxRpm = std::max(MaxRpm, O.EngineRpm); MaxGear = std::max(MaxGear, O.Gear);
				bOverRevBelowTop |= O.EngineRpm > 1.05 * R.S.RedlineRpm && O.Gear < static_cast<int32_t>(R.S.GearRatios.size()) && !O.bShifting;
			}
			std::printf("    8 %% down, %.1f t, pedal %.2f: %.0f km/h after 60 s in gear %d (highest %d), engine at most %.0f rpm\n", Cargo, Pedal, R.SpeedKmh(), R.Veh->Output().Gear, MaxGear, MaxRpm);
			HTS_CHECK_MSG(!bOverRevBelowTop, "the engine past its redline in a gear below the top: the box held it down");
			HTS_CHECK_MSG(R.SpeedKmh() < 40.0 || R.Veh->Output().Gear >= 4, "fast downhill in a low gear: " + HtsTest::Show(R.SpeedKmh()) + " km/h in gear " + HtsTest::Show(R.Veh->Output().Gear));
		}
}
