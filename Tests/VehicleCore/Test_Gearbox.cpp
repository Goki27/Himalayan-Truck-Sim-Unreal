// The automatic gearbox, the climb and the pull-away of the game's Yak 6x4 (MakeGameYakSpec: the spec as the game builds it). The editor playtest of 2026-10-26 (PLAYTEST_REPORT_2026-10-26.txt) found:
// uphill 7-18 km/h at full throttle on 10-15 %, the box hunting 3-4-1-2-5-1 on a steady climb, first gear held at the redline, at a stop one gear at a time with no drive in between (6 -> 1 in 4.5 s),
// the hill-start hold reading the drive force before it was computed, and full brake + full throttle climbing. Real numbers: Docs/Research/TRUCK_PHYSICS_REFERENCE.md.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	struct Track
	{
		int Up = 0, Down = 0, Reversals = 0;          // reversals: a shift the other way within 4 s of the last one
		int LastDir = 0;
		double LastShiftT = -100.0;
		int PrevGear = 0;
		double MinRpmInGear = 1e9;                    // the clutch closed, no shift running (a stall shows here)
		double MaxRpm = 0.0;
		void Tick(const Rig& R, double FromT = 0.0)
		{
			const VehicleOut& O = R.Veh->Output();
			if (PrevGear > 0 && O.Gear > 0 && O.Gear != PrevGear && R.Time >= FromT)
			{
				const int Dir = O.Gear > PrevGear ? 1 : -1;
				(Dir > 0 ? Up : Down)++;
				if (LastDir != 0 && Dir != LastDir && R.Time - LastShiftT < 4.0) ++Reversals;
				LastDir = Dir; LastShiftT = R.Time;
			}
			PrevGear = O.Gear;
			if (R.Time >= FromT && O.Gear > 0 && !O.bShifting && std::fabs(O.ClutchSlipRpm) < 50.0) MinRpmInGear = std::min(MinRpmInGear, O.EngineRpm);
			MaxRpm = std::max(MaxRpm, O.EngineRpm);
		}
	};

	void Line(const Rig& R)
	{
		const VehicleOut& O = R.Veh->Output();
		std::printf("      t %5.1f v %5.1f km/h gear %d%s rpm %4.0f drive %6.0f resist %6.0f slip %5.0f brake %5.0f\n", R.Time, R.SpeedKmh(), O.Gear, O.bShifting ? "*" : " ", O.EngineRpm, O.DriveN, O.ResistN, O.ClutchSlipRpm, O.BrakeN);
	}
}

// ---- full throttle from a standing start up a long 12 % grade (the hero road has 11.7 % on average and 10-15 % for long stretches: the map's 1:10 vertical scale doubles the real grades).
// (derived, the KrAZ-250: 176 kW, 883 Nm, gears 5.26 / 2.90 / 1.52 / 1.00 / 0.66 x 1.23 (high) or 2.28 (low) x 8.21, 0.85 driveline, 0.546 m tyres; the redline 2275 rpm is 8.8 km/h in first, 16 in
// second, 30 in third). The empty Yak needs 11.2 t x g x (0.119 + 0.012) = 14.4 kN on 12 %: third gives 19 kN at the rated speed, fourth 14 kN at the torque peak: it climbs in third at 28-30 km/h.
// Laden 24 t needs 30.8 kN: second gives 36 kN, but from a standstill the box does not make the 1-2 shift on the climb (it would land at 810 rpm with 0.1 m/s2 to spare: a driver does not shift a
// KrAZ there either): first at its 8.8 km/h; arriving at the climb in second it holds 14-16 km/h (the main chat's "laden 12 % about 12-15 km/h"). A 40 t overload needs 51 kN: first in the low range at
// about 4.6 km/h (first high would give 66 kN at the rated speed, the box picks the low range for the start and keeps it)
HTS_TEST(Gearbox_Full_Throttle_Climb_12pct_Empty_Laden_And_40t)
{
	struct Case { double CargoT, MinKmh, MaxKmh; const char* Name; double ArriveKmh; };
	for (const Case& C : { Case{ 0.0, 24.0, 34.0, "empty 11.2 t", 0.0 }, Case{ YakCargoT, 7.0, 16.5, "laden 24.0 t", 0.0 }, Case{ YakCargoT, 12.0, 16.5, "laden, arrives", 15.0 },
		Case{ 40.0 - YakKerbT, 3.5, 9.5, "overload 40 t", 0.0 } })
	{
		Terrain G = SlopedGround(0.12);
		Rig R;
		InitGameYak(R, G, C.CargoT);
		if (C.ArriveKmh > 0.0) { R.In.bParkingBrake = false; R.In.Throttle = 1.0; R.B.V = V3(C.ArriveKmh / 3.6, 0.0, 0.0); R.Veh->OnTeleport(C.ArriveKmh / 3.6); R.Run(2.0); }       // OnTeleport puts in the gear for the speed
		else { R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false; }
		R.In.Throttle = 1.0;
		Track T;
		double SumKmh = 0.0; int N = 0;
		double MinRpmSteady = 1e9, MaxRpmSteady = 0.0;
		for (int I = 0; I < 120 * 90; ++I)
		{
			R.Step();
			T.Tick(R, 2.0 + 25.0);
			const VehicleOut& O = R.Veh->Output();
			if (R.Time > 2.0 + 60.0) { SumKmh += R.SpeedKmh(); ++N; if (!O.bShifting) { MinRpmSteady = std::min(MinRpmSteady, O.EngineRpm); MaxRpmSteady = std::max(MaxRpmSteady, O.EngineRpm); } }
			if (HtsTest::G.bVerbose && I % 240 == 0) Line(R);
		}
		const double Kmh = SumKmh / std::max(1, N);
		std::printf("    %-14s 12 %% full throttle: %.1f km/h over the last 30 s (band %.0f-%.0f) in gear %d at %.0f-%.0f rpm; after 25 s: up %d, down %d, reversals %d, lowest rpm in gear %.0f\n",
			C.Name, Kmh, C.MinKmh, C.MaxKmh, R.Veh->Output().Gear, MinRpmSteady, MaxRpmSteady, T.Up, T.Down, T.Reversals, T.MinRpmInGear);
		HTS_CHECK(Kmh >= C.MinKmh && Kmh <= C.MaxKmh);
		HTS_CHECK_EQ(T.Reversals, 0);
		HTS_CHECK(T.Up + T.Down <= 2);
		HTS_CHECK(MinRpmSteady > R.S.PeakTorqueRpm * 0.85);          // the right gear: the engine works between the torque peak and the rated speed, not lugging
		HTS_CHECK(MaxRpmSteady <= R.S.RedlineRpm + 20.0);
	}
}

// ---- a driver who holds a speed on a climb with a varying pedal (the autopilot, a player with a keyboard): the box must not hunt. The driver wants a speed the KrAZ can hold in one gear (empty 25 km/h,
// laden 15 km/h; on 15 % the empty truck in second, 14 km/h, the laden one in first, 7 km/h: 24 t x g x 0.161 = 38 kN is more than second's 36 kN) and moves the pedal by a PI rule with the noise of a
// hand on a key (+- 0.15 at 1.3 Hz)
HTS_TEST(Gearbox_No_Hunting_When_A_Driver_Holds_Speed_On_A_Climb)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		for (const double Grade : { 0.06, 0.10, 0.15 })
		{
			Terrain G = SlopedGround(Grade);
			Rig R;
			InitGameYak(R, G, Cargo);
			R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
			const double Want = (Grade > 0.12 ? (Cargo > 0.0 ? 7.0 : 14.0) : (Cargo > 0.0 ? 15.0 : 25.0)) / 3.6;
			double Integ = 0.3;
			Track T;
			double SumErr = 0.0; int N = 0;
			for (int I = 0; I < 120 * 90; ++I)
			{
				const double Err = Want - R.SpeedMs();
				Integ = Clamp(Integ + 0.08 * Err * R.Dt, 0.0, 1.0);
				R.In.Throttle = Clamp(0.5 * Err + Integ + 0.15 * std::sin(TwoPi * 1.3 * R.Time), 0.0, 1.0);
				R.Step();
				T.Tick(R, 30.0);
				if (R.Time > 30.0) { SumErr += std::fabs(Err); ++N; }
			}
			std::printf("    cargo %4.1f t, %2.0f %%, driver holds %2.0f km/h: after 30 s up %d down %d reversals %d, mean speed error %.2f km/h, gear %d at %.0f rpm\n", Cargo, Grade * 100.0, Want * 3.6,
				T.Up, T.Down, T.Reversals, SumErr / std::max(1, N) * 3.6, R.Veh->Output().Gear, R.Veh->Output().EngineRpm);
			HTS_CHECK_EQ(T.Reversals, 0);
			HTS_CHECK(T.Up + T.Down <= 2);
			HTS_CHECK(SumErr / std::max(1, N) * 3.6 < 2.5);
		}
	}
}

// ---- braking to a stop: a real automated box skips down to the gear that suits the speed and is in the pull-away gear when the truck stands (the clutch is open at a standstill, the gear goes in
// at once); the playtest box went 6 -> 1 one gear at a time, 0.9 s each. Then the pull-away must not need a shift in the first metres
HTS_TEST(Gearbox_Braking_To_A_Stop_Skips_Down_And_Stands_In_The_Pull_Away_Gear)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameYak(R, G, Cargo);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		while (R.SpeedKmh() < 55.0 && R.Time < 90.0) R.Step();
		R.In.Throttle = 0.0;
		R.In.Brake = 0.45;
		Track T;
		T.PrevGear = R.Veh->Output().Gear;
		const int GearAtBrake = T.PrevGear;
		double StoppedAt = -1.0;
		while (R.Time < 200.0)
		{
			R.Step();
			T.Tick(R);
			if (StoppedAt < 0.0 && std::fabs(R.SpeedMs()) < 0.05) StoppedAt = R.Time;
			if (StoppedAt > 0.0 && R.Time > StoppedAt + 0.3) break;     // 0.3 s at the standstill on the brake (since 2026-10-26 only a second press selects reverse)
		}
		R.In.Brake = 0.0;
		const int GearAtStop = R.Veh->Output().Gear;
		// pull away on the flat: no shift until the clutch has closed
		R.In.Throttle = 1.0;
		const double T0 = R.Time;
		Track L;
		L.PrevGear = GearAtStop;
		double FirstShiftT = -1.0;
		while (R.Time < T0 + 6.0) { R.Step(); L.Tick(R); if (FirstShiftT < 0.0 && L.Up + L.Down > 0) FirstShiftT = R.Time - T0; }
		std::printf("    cargo %4.1f t: braked from 55 km/h in gear %d, %d downshifts to the stop, gear %d at the standstill; pull-away: first shift after %.1f s, %.1f km/h after 6 s\n", Cargo, GearAtBrake, T.Down, GearAtStop,
			FirstShiftT, R.SpeedKmh());
		HTS_CHECK(T.Down <= 3);
		HTS_CHECK(GearAtStop >= 1 && GearAtStop <= 3);
		HTS_CHECK_EQ(L.Down, 0);
		HTS_CHECK(R.SpeedKmh() > 10.0);
	}
}

// ---- the pull-away gear follows the load and the grade (a real automated box picks its starting gear from the estimated mass and the slope): a heavy truck on a grade starts low, an empty one on the
// flat higher; it must never stall or roll back, and the clutch must close within a few seconds
HTS_TEST(Gearbox_Pull_Away_Gear_By_Load_And_Grade)
{
	struct Case { double CargoT, Grade; };
	int GearEmptyFlat = 0, GearLadenSteep = 0;
	for (const Case& C : { Case{ 0.0, 0.0 }, Case{ 0.0, 0.12 }, Case{ YakCargoT, 0.0 }, Case{ YakCargoT, 0.12 }, Case{ YakCargoT, 0.20 }, Case{ 27.3, 0.15 } })
	{
		Terrain G = SlopedGround(C.Grade);
		Rig R;
		InitGameYak(R, G, C.CargoT);
		R.In.bParkingBrake = false;
		R.In.Brake = 1.0;
		R.Run(0.3);                                // stands on the service brake (the gear is chosen at the standstill)
		const V3 P0 = R.B.Origin;
		R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		const int Gear0 = R.Veh->Output().Gear;
		double MinFwd = 0.0, ClutchClosedAt = -1.0;
		Track T;
		T.PrevGear = Gear0;
		const double T0 = R.Time;
		while (R.Time < T0 + 8.0)
		{
			R.Step();
			T.Tick(R);
			MinFwd = std::min(MinFwd, Dot(R.B.Origin - P0, R.B.R.Fwd));
			const VehicleOut& O = R.Veh->Output();
			if (ClutchClosedAt < 0.0 && O.Gear > 0 && std::fabs(O.ClutchSlipRpm) < 30.0 && R.SpeedMs() > 0.3) ClutchClosedAt = R.Time - T0;
		}
		std::printf("    cargo %4.1f t on %2.0f %%: pull-away gear %d, the clutch closed after %.1f s, roll-back %.3f m, %.1f km/h after 8 s, lowest rpm in gear %.0f\n", C.CargoT, C.Grade * 100.0, Gear0,
			ClutchClosedAt, -MinFwd, R.SpeedKmh(), T.MinRpmInGear);
		if (C.CargoT == 0.0 && C.Grade == 0.0) GearEmptyFlat = Gear0;
		if (C.CargoT == YakCargoT && C.Grade == 0.20) GearLadenSteep = Gear0;
		HTS_CHECK(-MinFwd < 0.10);
		HTS_CHECK(ClutchClosedAt > 0.0 && ClutchClosedAt < 4.0);
		HTS_CHECK(T.MinRpmInGear > 0.85 * R.S.IdleRpm);
		HTS_CHECK(R.SpeedKmh() > 4.0);
	}
	HTS_CHECK(GearEmptyFlat > GearLadenSteep);
}

// ---- the hill-start hold (c): it held the service brake until the drive force carried the load, but read the drive force before the slip driveline had computed it (0 there), so it let go only at
// 1 m/s or after 4 s, and the drive pulled through the brake. It must let go as soon as the clutch carries the load: no roll-back, no fight
HTS_TEST(HillHold_Lets_Go_When_The_Drive_Carries_The_Load)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		for (const double Grade : { 0.08, 0.15 })
		{
			Terrain G = SlopedGround(Grade);
			Rig R;
			InitGameYak(R, G, Cargo);
			R.In.bParkingBrake = true;
			R.Run(1.0);
			const bool bService = Grade < 0.1;   // 8 %: the driver stands on the service brake, 15 %: on the parking brake
			if (bService) { R.In.bParkingBrake = false; R.In.Brake = 1.0; R.Run(0.3); }
			const V3 P0 = R.B.Origin;
			R.In.bParkingBrake = false;
			R.In.Brake = 0.0;
			R.In.Throttle = 1.0;
			double HoldT = 0.0, MinFwd = 0.0, FightT = 0.0;
			const double T0 = R.Time;
			while (R.Time < T0 + 6.0)
			{
				R.Step();
				const VehicleOut& O = R.Veh->Output();
				if (O.bHillHold) HoldT += R.Dt;
				if (O.bHillHold && O.DriveN > 1.3 * std::max(1.0, O.ResistN)) FightT += R.Dt;      // held while the drive already carries the load with a margin
				MinFwd = std::min(MinFwd, Dot(R.B.Origin - P0, R.B.R.Fwd));
			}
			std::printf("    cargo %4.1f t on %2.0f %%: hold on %.2f s (of it %.2f s against a drive that carries the load), roll-back %.3f m, %.1f km/h after 6 s\n", Cargo, Grade * 100.0, HoldT, FightT, -MinFwd, R.SpeedKmh());
			HTS_CHECK(HoldT < 2.0);
			HTS_CHECK(FightT < 0.25);
			HTS_CHECK(-MinFwd < 0.05);
		}
	}
}

// ---- (f) full brake and full throttle together: a truck must not drive through its own service brake (the brake hardware is sized for the laden truck; an automated box opens the clutch / the engine
// control cuts the torque while the service brake is applied hard). The playtest: the empty Yak's 0.40 g brake (50 kN) lost to first gear (143 kN) and climbed 12 % at 7 km/h
HTS_TEST(Brakes_Full_Brake_Holds_Against_Full_Throttle)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		for (const double Grade : { 0.0, 0.12 })
		{
			Terrain G = SlopedGround(Grade);
			Rig R;
			InitGameYak(R, G, Cargo);
			R.In.bParkingBrake = true;
			R.Run(1.0);
			const V3 P0 = R.B.Origin;
			R.In.bParkingBrake = false;
			R.In.Brake = 1.0;
			R.In.Throttle = 1.0;             // both at once
			R.Run(10.0);
			const double Moved = Dot(R.B.Origin - P0, R.B.R.Fwd);
			// and from a roll: 5 m/s, then both pedals
			Rig R2;
			InitGameYak(R2, G, Cargo);
			R2.In.bParkingBrake = false;
			R2.In.Throttle = 1.0;
			while (R2.SpeedMs() < 5.0 && R2.Time < 40.0) R2.Step();
			R2.In.Brake = 1.0;
			R2.Run(8.0);
			std::printf("    cargo %4.1f t on %2.0f %%: standing with both pedals down 10 s moved %.3f m; rolling at 5 m/s then both pedals: %.2f m/s after 8 s\n", Cargo, Grade * 100.0, Moved, R2.SpeedMs());
			HTS_CHECK(std::fabs(Moved) < 0.15);
			HTS_CHECK(std::fabs(R2.SpeedMs()) < 0.3);
		}
	}
}
