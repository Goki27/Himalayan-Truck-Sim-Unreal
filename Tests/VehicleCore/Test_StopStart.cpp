// Standing, pulling away and changing direction with the game's automated box (the game's Yak, MakeGameYakSpec), from the editor drives of 2026-10-26 (PLAYTEST_REPORT_2026-10-26.txt rounds 2 and 3,
// claude_temp/logs/physics_drive.log):
// (1) a script that held the brake (throttle 0, brake 1) reversed the truck at about 8 km/h in R: the automatic's rule "the brake held 0.4 s at a stop selects reverse and the pedals swap" turned the
//     held brake into a full reverse pedal. The producer's keys: S brakes, from rest the truck stays; a SECOND press of S at the standstill selects reverse.
// (2) the truck stood at 0 km/h in 5th with the pedal flat: the box put in the pull-away gear only with the pedal up.
// (3) stops on 13-27 % at full throttle with "wheelspin / traction control" at 0 km/h: the traction control let the wheels slide far past the peak of the tyre curve at a standstill (its window was
//     sized in m/s for speed) and the tyres pulled with their sliding force, 0.77 of the peak.
#include "HtsTest.h"
#include "Harness.h"

#include <climits>

using namespace HtsVeh;

namespace
{
	/** Gear and shift state together: a gear counts as in once its shift has finished. */
	bool InGear(const Rig& R, bool bReverse) { const VehicleOut& O = R.Veh->Output(); return !O.bShifting && (bReverse ? O.Gear < 0 : O.Gear > 0); }
}

// ---- (1) the brake held from rest: the truck stands in a forward gear on the flat and on grades both ways, empty and laden; put down with the brake already held (the drive-arguments script) or
// parked first and then held on the service brake
HTS_TEST(StopStart_Brake_Held_From_Rest_Stands_In_A_Forward_Gear)
{
	int Cases = 0, Bad = 0;
	double WorstMoved = 0.0;
	for (const double Cargo : { 0.0, YakCargoT })
		for (const double Grade : { -0.12, -0.07, 0.0, 0.07, 0.12, 0.18 })
			for (const bool bFromPark : { false, true })
			{
				Terrain G = SlopedGround(Grade);
				Rig R;
				InitGameYak(R, G, Cargo);
				R.In.Throttle = 0.0;
				if (bFromPark) { R.In.bParkingBrake = true; R.Run(1.0); }
				R.In.bParkingBrake = false;
				R.In.Brake = 1.0;
				int MinGear = 99;
				for (int I = 0; I < 120; ++I) { R.Step(); MinGear = std::min(MinGear, R.Veh->Output().Gear); }
				const V3 P0 = R.B.Origin;
				for (int I = 0; I < 120 * 10; ++I) { R.Step(); MinGear = std::min(MinGear, R.Veh->Output().Gear); }
				const double Moved = (R.B.Origin - P0).Size();
				WorstMoved = std::max(WorstMoved, Moved);
				++Cases;
				const bool bOk = Moved < 0.05 && MinGear > 0 && std::fabs(R.SpeedMs()) < 0.05;
				if (!bOk) ++Bad;
				HTS_CHECK_MSG(bOk, "brake held from rest on " + HtsTest::Show(Grade * 100.0) + " % with " + HtsTest::Show(Cargo) + " t (" + (bFromPark ? "from the parking brake" : "put down") + "): moved " +
					HtsTest::Show(Moved) + " m in 10 s, lowest gear " + HtsTest::Show(MinGear) + ", speed " + HtsTest::Show(R.SpeedMs()));
			}
	std::printf("    brake held 11 s from rest, %d cases (-12 .. 18 %%, empty and laden, put down or from the parking brake): %d moved or went into reverse, worst %.3f m\n", Cases, Bad, WorstMoved);
}

// ---- (1) the second press: braked to a stop and held, the truck stays in its forward gear; released (the truck stays: the hill hold on a grade) and pressed again, reverse goes in and S drives
// the truck back. In reverse W brakes: held into the stop it keeps braking (the truck stands in reverse), released and pressed again it selects the forward gear
HTS_TEST(StopStart_Second_Press_Of_The_Brake_At_A_Stop_Selects_Reverse)
{
	for (const double Grade : { 0.0, 0.07, -0.07 })
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		InitGameYak(R, G, 0.0);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		while (R.SpeedMs() < 3.0 && R.Time < 30.0) R.Step();
		R.In.Throttle = 0.0; R.In.Brake = 1.0;
		while (std::fabs(R.SpeedMs()) > 0.05 && R.Time < 60.0) R.Step();
		const V3 PStop = R.B.Origin;
		bool bLeftForward = false;
		for (int I = 0; I < 120 * 2; ++I) { R.Step(); bLeftForward |= !(R.Veh->Output().Gear > 0); }
		const double MovedHeld = (R.B.Origin - PStop).Size();
		// released for half a second, then pressed again and held
		R.In.Brake = 0.0;
		for (int I = 0; I < 60; ++I) { R.Step(); bLeftForward |= !(R.Veh->Output().Gear > 0); }
		const double MovedReleased = (R.B.Origin - PStop).Size();
		R.In.Brake = 1.0;
		const double T0 = R.Time;
		double TRev = -1.0, MovedBeforeRev = 0.0;
		while (R.Time < T0 + 8.0)
		{
			R.Step();
			if (TRev < 0.0 && InGear(R, true)) { TRev = R.Time - T0; MovedBeforeRev = (R.B.Origin - PStop).Size(); }
		}
		const double BackSpeed = R.SpeedMs();
		std::printf("    %3.0f %%: braked to a stop, held 2 s: moved %.3f m, %s; released 0.5 s: moved %.3f m; pressed again: reverse after %.2f s (moved %.3f m before), %.1f m/s after 8 s\n", Grade * 100.0,
			MovedHeld, bLeftForward ? "LEFT the forward gear" : "still in a forward gear", MovedReleased, TRev, MovedBeforeRev, BackSpeed);
		HTS_CHECK(!bLeftForward);
		HTS_CHECK(MovedHeld < 0.05);
		HTS_CHECK(MovedReleased < 0.05);
		HTS_CHECK(TRev > 0.3 && TRev < 1.5);
		HTS_CHECK(MovedBeforeRev < 0.05);
		HTS_CHECK(BackSpeed < -1.0);
		if (Grade != 0.0) continue;
		// on the flat: W brakes the reversing truck to a stop and stays down: the truck stands in reverse; a fresh press of W at the standstill selects the forward gear
		R.In.Brake = 0.0; R.In.Throttle = 1.0;
		while (std::fabs(R.SpeedMs()) > 0.05 && R.Time < T0 + 30.0) R.Step();
		const V3 PStop2 = R.B.Origin;
		bool bLeftReverse = false;
		for (int I = 0; I < 120 * 2; ++I) { R.Step(); bLeftReverse |= !(R.Veh->Output().Gear < 0); }
		const double MovedHeldW = (R.B.Origin - PStop2).Size();
		R.In.Throttle = 0.0; R.Run(0.3);
		R.In.Throttle = 1.0;
		const double T1 = R.Time;
		double TFwd = -1.0;
		while (R.Time < T1 + 5.0) { R.Step(); if (TFwd < 0.0 && InGear(R, false)) TFwd = R.Time - T1; }
		std::printf("        reverse, W held into the stop 2 s: moved %.3f m, %s; W pressed again: a forward gear after %.2f s, %.1f m/s after 5 s\n", MovedHeldW,
			bLeftReverse ? "LEFT reverse" : "still in reverse", TFwd, R.SpeedMs());
		HTS_CHECK(!bLeftReverse);
		HTS_CHECK(MovedHeldW < 0.05);
		HTS_CHECK(TFwd > 0.0 && TFwd < 1.0);
		HTS_CHECK(R.SpeedMs() > 0.5);
	}
}

// ---- (1) from rest, the first press of S only brakes (the producer: "from rest on a slope the truck must stay"); quick double taps and a press with the throttle down change nothing
HTS_TEST(StopStart_First_Press_From_Rest_Only_Brakes)
{
	for (const double Grade : { 0.0, 0.12 })
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		InitGameYak(R, G, 0.0);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		R.In.Brake = 1.0;
		const V3 P0 = R.B.Origin;
		bool bRev = false;
		for (int I = 0; I < 120 * 3; ++I) { R.Step(); bRev |= R.Veh->Output().Gear < 0; }
		// a tap (0.1 s, too short to count as the second press) and both pedals at once
		R.In.Brake = 0.0; R.Run(0.2);
		R.In.Brake = 1.0; for (int I = 0; I < 12; ++I) { R.Step(); bRev |= R.Veh->Output().Gear < 0; }
		R.In.Brake = 0.0; R.Run(0.2);
		R.In.Brake = 1.0; R.In.Throttle = 1.0; for (int I = 0; I < 120 * 2; ++I) { R.Step(); bRev |= R.Veh->Output().Gear < 0; }
		std::printf("    %3.0f %%: first press from rest 3 s, a 0.1 s tap, then both pedals 2 s: %s, moved %.3f m\n", Grade * 100.0, bRev ? "REVERSE went in" : "no reverse", (R.B.Origin - P0).Size());
		HTS_CHECK(!bRev);
		HTS_CHECK((R.B.Origin - P0).Size() < 0.15);
	}
}

// ---- (2) stopped in a tall gear with the pedal flat (round 2: gear 5 at 0 km/h, 950 rpm): the box puts in the pull-away gear at once, the clutch closes and the truck pulls away; traction control on
HTS_TEST(StopStart_Stopped_In_A_Tall_Gear_With_The_Pedal_Down_Pulls_Away)
{
	for (const double Cargo : { 0.0, YakCargoT })
		for (const double Grade : { 0.01, 0.04, 0.08 })
		{
			Terrain G = SlopedGround(Grade);
			Rig R;
			InitGameYak(R, G, Cargo);
			R.In.bParkingBrake = true; R.Run(1.0);
			R.In.Throttle = 1.0;                       // the pedal is down when the truck stands in 5th (with the pedal up the box changes to the pull-away gear at once)
			R.In.ForceGear = 5; R.Step(); R.In.ForceGear = INT32_MIN;
			const V3 P0 = R.B.Origin;
			R.In.bParkingBrake = false;
			double TLaunchGear = -1.0, ClutchClosedAt = -1.0, MinFwd = 0.0;
			int LaunchGear = 0;
			const double T0 = R.Time;
			while (R.Time < T0 + 8.0)
			{
				R.Step();
				const VehicleOut& O = R.Veh->Output();
				if (TLaunchGear < 0.0 && !O.bShifting && O.Gear > 0 && O.Gear <= 3) { TLaunchGear = R.Time - T0; LaunchGear = O.Gear; }
				if (ClutchClosedAt < 0.0 && O.Gear > 0 && std::fabs(O.ClutchSlipRpm) < 30.0 && R.SpeedMs() > 0.3) ClutchClosedAt = R.Time - T0;
				MinFwd = std::min(MinFwd, Dot(R.B.Origin - P0, R.B.R.Fwd));
			}
			std::printf("    cargo %4.1f t on %2.0f %%, standing in gear 5 with the pedal flat: gear %d after %.2f s, the clutch closed after %.1f s, roll-back %.3f m, %.1f km/h after 8 s\n", Cargo, Grade * 100.0,
				LaunchGear, TLaunchGear, ClutchClosedAt, -MinFwd, R.SpeedKmh());
			HTS_CHECK(TLaunchGear >= 0.0 && TLaunchGear < 1.0);
			HTS_CHECK(ClutchClosedAt > 0.0 && ClutchClosedAt < 4.0);
			HTS_CHECK(-MinFwd < 0.10);
			HTS_CHECK(R.SpeedKmh() > 5.0);
		}
}

// ---- (3) pulling away on steep grades with the traction control: the truck must pull away wherever the tyres' peak force carries the load with a margin, and must not where it does not.
// The peak: the tyre grip (0.8) x the surface (1.0 dry asphalt, 0.6 gravel) x the loads of the driven wheels standing on the grade; the need: the weight along the grade + rolling (0.009).
// (derived) the empty Yak's tandem carries about 63 % of 12.7 t plus the transfer of the climb: on dry asphalt the tyres carry about 50 %, on gravel about 30 %. The editor drive (12.7 t intended)
// stood on 27 % with its wheels sliding at 1.5 m/s: 46 kN of drive, the sliding force of 76 kN of driven load
HTS_TEST(StopStart_Steep_Pull_Away_Uses_The_Peak_Of_The_Tyres)
{
	int Wrong = 0;
	for (const double Mu : { 1.0, 0.6 })
	{
		std::printf("    surface %.1f (grip %.2f): grade need/peak result\n", Mu, 0.8 * Mu);
		for (double Grade = 0.14; Grade <= 0.56; Grade += 0.02)
		{
			Terrain G = SlopedGround(Grade);
			G.Mu = [Mu](double, double) { return Mu; };
			Rig R;
			InitGameYak(R, G, 0.0);
			R.In.bParkingBrake = false; R.In.Brake = 1.0; R.Run(1.5);           // on the service brake (0.4 g of the laden truck): the spring brake holds 0.3 g, not 36 %
			double Peak = 0.0;
			const VehicleOut& O0 = R.Veh->Output();
			for (size_t I = 0; I < O0.Wheels.size(); ++I) if (R.S.Axles[I / 2].bDriven) Peak += R.S.TyreGrip * Mu * O0.Wheels[I].Load;
			const double Th = std::atan(Grade);
			const double Need = R.MassKg * Gravity * (std::sin(Th) + R.S.RollingResistance * std::cos(Th));
			const V3 P0 = R.B.Origin;
			R.In.Brake = 0.0;
			R.In.Throttle = 1.0;
			double MinTc = 1.0, SpinStill = 0.0, MaxFwd = 0.0;
			const double T0 = R.Time;
			while (R.Time < T0 + 15.0)
			{
				R.Step();
				const VehicleOut& O = R.Veh->Output();
				MinTc = std::min(MinTc, O.TractionControl);
				if (O.bWheelspin && std::fabs(O.SpeedMs) < 0.5) SpinStill += R.Dt;
				MaxFwd = std::max(MaxFwd, Dot(R.B.Origin - P0, R.B.R.Fwd));
			}
			const double Fwd = Dot(R.B.Origin - P0, R.B.R.Fwd);
			const bool bClimbs = Fwd > 5.0 && R.SpeedMs() > 0.5;
			const double Ratio = Need / Peak;
			std::printf("      %2.0f %% %.2f %s (%.1f m in 15 s, %.1f m/s, traction control down to %.2f, wheelspin at a standstill %.1f s)\n", Grade * 100.0, Ratio, bClimbs ? "climbs" : "STAYS", Fwd,
				R.SpeedMs(), MinTc, SpinStill);
			if (Ratio < 0.90 && !bClimbs) { ++Wrong; HTS_FAIL("does not pull away on " + HtsTest::Show(Grade * 100.0) + " % at surface " + HtsTest::Show(Mu) + " with the need at " + HtsTest::Show(Ratio) + " of the peak"); }
			if (Ratio > 1.05 && bClimbs) { ++Wrong; HTS_FAIL("climbs " + HtsTest::Show(Grade * 100.0) + " % at surface " + HtsTest::Show(Mu) + " with the need at " + HtsTest::Show(Ratio) + " of the peak: more grip than the tyres have"); }
			if (Ratio > 1.15) break;
		}
	}
	HTS_CHECK_EQ(Wrong, 0);
}

// ---- trying to break the above: a brake pedal that chatters across the press thresholds at a standstill (a worn switch, a twitchy foot, a frame-time spike in the middle), a NaN pedal; ice and a sudden
// ice patch at full throttle with the traction control; a saw-tooth road (flat / 30 % every 20 m) at full pedal for the re-launch upshift. Nothing may go non-finite, a chattering pedal must not reverse a
// standing truck, the engine stays under its redline, the box does not chatter, the truck does not roll back on the saw-tooth
HTS_TEST(StopStart_Break_Chatter_Ice_And_Sawtooth)
{
	auto Finite = [](const Rig& R) { const VehicleOut& O = R.Veh->Output(); return std::isfinite(O.EngineRpm) && std::isfinite(O.SpeedMs) && std::isfinite(R.B.Com.X) && std::isfinite(O.DriveN) && std::isfinite(O.TractionControl); };
	// (a) the brake pedal at 60 Hz between 0.04 and 0.51 (every step a "release" and a "press"), 1/30 s frames now and then, then a NaN pedal: a standing truck does not reverse or move
	for (const double Grade : { 0.0, 0.12 })
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		InitGameYak(R, G, 0.0);
		R.In.Brake = 1.0; R.Run(1.0);
		const V3 P0 = R.B.Origin;
		bool bRev = false, bFin = true;
		for (int I = 0; I < 120 * 10; ++I)
		{
			R.In.Brake = (I / 2) % 2 ? 0.51 : 0.04;
			if (I == 600) R.In.Brake = std::nan("");
			R.Dt = I % 97 == 0 ? 1.0 / 30.0 : 1.0 / 120.0;
			R.Step();
			bRev |= R.Veh->Output().Gear < 0;
			bFin &= Finite(R);
		}
		R.Dt = 1.0 / 120.0;
		std::printf("    %2.0f %%: brake chattering 0.04 / 0.51 at 60 Hz for 10 s with frame spikes and a NaN: %s, moved %.3f m\n", Grade * 100.0, bRev ? "REVERSE went in" : "no reverse", (R.B.Origin - P0).Size());
		HTS_CHECK(bFin);
		HTS_CHECK(!bRev);
		HTS_CHECK((R.B.Origin - P0).Size() < 0.10);
	}
	// (b) full throttle from rest on ice (mu 0.1) on the flat and on 8 %, and (c) on asphalt into a 10 m ice patch at 8 m/s and out again
	{
		double MaxRpmRatio = 0.0;
		bool bFin = true;
		for (const double Grade : { 0.0, 0.08 })
		{
			Terrain G = SlopedGround(Grade);
			G.Mu = [](double, double) { return 0.1; };
			Rig R;
			InitGameYak(R, G, 0.0);
			R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
			R.In.Throttle = 1.0;
			for (int I = 0; I < 120 * 15; ++I) { R.Dt = I % 53 == 0 ? 1.0 / 30.0 : 1.0 / 120.0; R.Step(); bFin &= Finite(R); MaxRpmRatio = std::max(MaxRpmRatio, R.Veh->Output().EngineRpm / R.S.RedlineRpm); }
			std::printf("    ice %2.0f %%, full throttle 15 s: %.2f m/s, traction control %.2f, engine at most %.2f x the redline\n", Grade * 100.0, R.SpeedMs(), R.Veh->Output().TractionControl, MaxRpmRatio);
		}
		Terrain G = FlatGround();
		G.Mu = [](double X, double) { return X > 60.0 && X < 70.0 ? 0.1 : 1.0; };
		Rig R;
		InitGameYak(R, G, 0.0);
		R.In.Throttle = 1.0;
		double MinTc = 1.0, VBefore = 0.0;
		while (R.B.Origin.X < 120.0 && R.Time < 60.0) { R.Step(); bFin &= Finite(R); if (R.B.Origin.X < 60.0) VBefore = R.SpeedMs(); MinTc = std::min(MinTc, R.Veh->Output().TractionControl); MaxRpmRatio = std::max(MaxRpmRatio, R.Veh->Output().EngineRpm / R.S.RedlineRpm); }
		std::printf("    asphalt - 10 m of ice - asphalt at full throttle: %.1f m/s before the ice, %.1f m/s at 120 m, traction control down to %.2f\n", VBefore, R.SpeedMs(), MinTc);
		HTS_CHECK(bFin);
		HTS_CHECK(MaxRpmRatio < 1.05);
		HTS_CHECK(R.SpeedMs() > VBefore);
	}
	// (e) the saw-tooth: 20 m flat, 20 m of 30 %, again and again, empty and laden, full pedal: no chatter, no roll-back, no stall
	for (const double Cargo : { 0.0, YakCargoT })
	{
		Terrain G;
		G.Height = [](double X, double) { const double P = std::fmod(std::max(0.0, X), 40.0); return 6.0 * std::floor(std::max(0.0, X) / 40.0) + (P < 20.0 ? 0.0 : 0.30 * (P - 20.0)); };
		Rig R;
		InitGameYak(R, G, Cargo);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		int Shifts = 0, Prev = R.Veh->Output().Gear;
		double MaxBack = 0.0, MaxX = R.B.Origin.X, MinRpm = 1e9;
		bool bFin = true;
		while (R.Time < 60.0)
		{
			R.Step();
			const VehicleOut& O = R.Veh->Output();
			bFin &= Finite(R);
			if (O.Gear != Prev) { ++Shifts; Prev = O.Gear; }
			if (HtsTest::G.bVerbose && Cargo > 0.0 && (static_cast<int>(R.Time * 120.0) % 15) == 0 && R.Time < 25.0)
				std::printf("      t %5.2f x %6.2f v %5.2f gear %d%s rpm %4.0f clutch %5.0f drive %6.0f brake %6.0f hold %d grade %4.1f\n", R.Time, R.B.Origin.X, R.SpeedMs(), O.Gear, O.bShifting ? "*" : " ", O.EngineRpm, O.ClutchSlipRpm,
					O.DriveN, O.BrakeN, O.bHillHold ? 1 : 0, O.GradePct);
			MaxX = std::max(MaxX, R.B.Origin.X);
			if (MaxX - R.B.Origin.X > MaxBack) { MaxBack = MaxX - R.B.Origin.X; if (HtsTest::G.bVerbose && MaxBack > 0.3) std::printf("      roll-back %.2f m at t %.2f x %.1f gear %d%s v %.2f hold %d brake %.0f\n", MaxBack, R.Time, R.B.Origin.X, O.Gear, O.bShifting ? "*" : " ", O.SpeedMs, O.bHillHold ? 1 : 0, O.BrakeN); }
			if (O.Gear > 0 && !O.bShifting && std::fabs(O.ClutchSlipRpm) < 30.0 && R.Time > 3.0) MinRpm = std::min(MinRpm, O.EngineRpm);
		}
		std::printf("    saw-tooth flat / 30 %% every 20 m, cargo %4.1f t, full pedal 60 s: %.0f m, %d shifts, rolled back at most %.2f m, lowest rpm in gear %.0f\n", Cargo, R.B.Origin.X, Shifts, MaxBack, MinRpm);
		HTS_CHECK(bFin);
		HTS_CHECK(Shifts <= 60);
		HTS_CHECK(MaxBack < 0.3);
		HTS_CHECK(MinRpm > 0.85 * R.S.IdleRpm);
	}
}

// ---- the spring brakes in the output (the HUD reads them, not the tank pressure): the parking switch, the low-air application, and the force. A spring brake's force is fixed by its chamber and
// spring (sized, like the service brake, for the laden truck), so an empty truck parks on grades where its tyres are the limit; it was 0.3 g of whatever mass the truck had (the empty Yak slid down 33 %)
HTS_TEST(SpringBrake_Output_And_Fixed_Force)
{
	Terrain Flat = FlatGround();
	{
		Rig R;
		InitGameYak(R, Flat, 0.0);
		R.Run(1.0);
		HTS_CHECK(R.Veh->Output().SpringBrakeShare == 0.0 && !R.Veh->Output().bSpringBrakeOn && !R.Veh->Output().bParkingBrake);
		R.In.bParkingBrake = true; R.Run(0.2);
		HTS_CHECK(R.Veh->Output().SpringBrakeShare == 1.0 && R.Veh->Output().bSpringBrakeOn && R.Veh->Output().bParkingBrake);
	}
	{
		// the tank pumped down with the engine off: the springs come on by themselves while the switch stays off
		Rig R;
		InitGameYak(R, Flat, 0.0);
		R.In.bIgnition = false; R.In.bAutomatic = false;
		R.Run(0.5);
		HTS_CHECK(R.Veh->Output().AirBar > 7.0 && R.Veh->Output().SpringBrakeShare == 0.0);
		for (int K = 0; K < 40 && R.Veh->Output().AirBar > 1.0; ++K) { R.In.Brake = 1.0; R.Run(0.3); R.In.Brake = 0.0; R.Run(0.3); }
		const VehicleOut& O = R.Veh->Output();
		std::printf("    tank pumped to %.1f bar with the engine off: spring brake share %.2f, on %d, switch %d\n", O.AirBar, O.SpringBrakeShare, O.bSpringBrakeOn ? 1 : 0, O.bParkingBrake ? 1 : 0);
		HTS_CHECK(O.AirBar < 1.4 && O.SpringBrakeShare > 0.99 && O.bSpringBrakeOn && !O.bParkingBrake);
	}
	// the fixed force: the empty truck stands on 35 % on its spring brakes (the tandem's grip is the limit: about 0.5 g of the truck), the laden one on 25 %
	for (const auto& C : { std::pair<double, double>{ 0.0, 0.35 }, std::pair<double, double>{ YakCargoT, 0.25 } })
	{
		Terrain G = SlopedGround(C.second);
		Rig R;
		InitGameYak(R, G, C.first);
		R.In.bParkingBrake = true; R.In.bIgnition = false; R.In.bAutomatic = false;
		R.Run(3.0);
		const V3 P0 = R.B.Origin;
		R.Run(20.0);
		std::printf("    spring brakes alone, cargo %4.1f t on %2.0f %%: moved %.3f m in 20 s\n", C.first, C.second * 100.0, (R.B.Origin - P0).Size());
		HTS_CHECK((R.B.Origin - P0).Size() < 0.05);
	}
}

// a trace of one steep start (--filter Debug_Steep --set steep=0.36 [--set mu=1 --set cargo=0 --set secs=6]); not part of the regular run unless the setting is given
HTS_TEST(Debug_Steep_Start_Trace)
{
	if (HtsTest::Setting("steep").empty()) return;
	const double Grade = std::atof(HtsTest::Setting("steep").c_str()), Mu = std::atof(HtsTest::Setting("mu", "1").c_str());
	Terrain G = SlopedGround(Grade);
	G.Mu = [Mu](double, double) { return Mu; };
	Rig R;
	InitGameYak(R, G, std::atof(HtsTest::Setting("cargo", "0").c_str()));
	R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
	R.In.Throttle = 1.0;
	const double Secs = std::atof(HtsTest::Setting("secs", "6").c_str());
	const V3 P0 = R.B.Origin;
	std::vector<double> Ang(R.Veh->Output().Wheels.size());
	for (size_t W = 0; W < Ang.size(); ++W) Ang[W] = R.Veh->Output().Wheels[W].SpinAngle;
	for (int I = 0; I < static_cast<int>(Secs * 20.0); ++I)
	{
		R.Run(0.05);
		const VehicleOut& O = R.Veh->Output();
		std::printf("    t %5.2f x %6.2f v %5.2f gear %2d%s rpm %4.0f clutch %5.0f drive %6.0f brake %6.0f tc %.2f hold %d spin %d slip %.2f | rim m/s / load", R.Time, Dot(R.B.Origin - P0, R.B.R.Fwd), R.SpeedMs(), O.Gear,
			O.bShifting ? "*" : " ", O.EngineRpm, O.ClutchSlipRpm, O.DriveN, O.BrakeN, O.TractionControl, O.bHillHold ? 1 : 0, O.bWheelspin ? 1 : 0, O.DrivenSlip);
		for (size_t W = 2; W < O.Wheels.size(); ++W) { std::printf(" %.2f/%.0fk", (O.Wheels[W].SpinAngle - Ang[W]) / 0.05 * R.S.Axles[W / 2].TyreRadius, O.Wheels[W].Load / 1000.0); }
		for (size_t W = 0; W < Ang.size(); ++W) Ang[W] = O.Wheels[W].SpinAngle;
		std::printf("\n");
	}
}

// ---- the editor's physics body: the collision boxes welded to the hull add their own mass (Unreal gives a welded box (volume x density)^0.75: the Yak's body, cab and low boxes 4.2 t), so the hull's
// override must be the target less what the welded boxes add. The editor drive of 2026-10-26 carried 167 kN on its wheels standing on the flat: 17.0 t for a 12.7 t truck
HTS_TEST(BodyMass_Hull_Override_Leaves_Room_For_The_Welded_Boxes)
{
	HTS_CHECK_NEAR(HullMassForTotal(12700.0, 16920.0, 12700.0), 8480.0, 1.0);          // the Yak: 4.22 t of welded boxes
	HTS_CHECK_NEAR(HullMassForTotal(12700.0, 12700.0, 12700.0), 12700.0, 1e-6);        // nothing welded
	HTS_CHECK_NEAR(HullMassForTotal(12700.0, 12000.0, 12700.0), 12700.0, 1e-6);        // a total under the hull's own (no welded mass to take off)
	HTS_CHECK_NEAR(HullMassForTotal(4000.0, 14000.0, 4000.0), 1000.0, 1e-6);           // welded boxes heavier than the truck: the hull keeps a quarter (the caller reports the total)
	HTS_CHECK_NEAR(HullMassForTotal(12700.0, std::nan(""), 12700.0), 12700.0, 1e-6);   // a broken reading: the target
	HTS_CHECK_NEAR(HullMassForTotal(12700.0, 16920.0, std::nan("")), 12700.0, 1e-6);
	HTS_CHECK(HullMassForTotal(-5.0, 100.0, 1.0) >= 1.0);                              // a target of nothing: the smallest body the physics takes
}
