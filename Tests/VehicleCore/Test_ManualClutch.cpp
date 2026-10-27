// The driver's clutch on the manual gearbox (D-CLUTCH1; the head for the producer, 2026-10-27: "make sure those gear changes are REAL like in the real world: if you release the clutch too early the
// vehicle stops / the engine stalls"). The player's first truck, the Tahr 6x4 (Test_FirstTruck.cpp), with DriverInput::bClutchPedal: the pedal alone couples the engine (Vehicle/Core/HtsVehClutch.h).
// The numbers and their sources: Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 10.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehClutch.h"
#include "Vehicle/Core/HtsVehFeel.h"
#include "Vehicle/Core/HtsVehIgnition.h"

using namespace HtsVeh;

#define HTS_CBAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-62s %9.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_)); } while (false)

namespace
{
	/** The Tahr on the ground with its engine idling, the driver's clutch on the floor, in neutral, the parking brake on (a truck about to move off). */
	void ReadyTahr(Rig& R, const Terrain& G, double CargoT, double YawRad = 0.0)
	{
		InitGameTahr(R, G, CargoT, 0.0, 0.0, YawRad);
		R.In.bAutomatic = false; R.In.bClutchPedal = true; R.In.Clutch = 1.0; R.In.bParkingBrake = true; R.In.ForceGear = 0;
		R.Run(0.5);
		R.In.ForceGear = INT32_MIN;
		R.Run(2.0);
	}

	/** The Tahr rolling at Kmh in Gear along its heading, the engine at idle, the clutch on the floor. */
	void RollingTahr(Rig& R, const Terrain& G, double CargoT, double Kmh, int Gear)
	{
		ReadyTahr(R, G, CargoT);
		R.In.bParkingBrake = false;
		R.B.V = R.B.R.Fwd * (Kmh / 3.6);
		R.Veh->OnTeleport(Kmh / 3.6);
		R.In.ForceGear = Gear;
		R.Step();
		R.In.ForceGear = INT32_MIN;
	}

	/** One shift request (+1 up, -1 down) for one step, as the pawn passes a key press. */
	void Ask(Rig& R, int Dir) { R.In.ShiftRequest = Dir; R.Step(); R.In.ShiftRequest = 0; }

	/** The clutch key: held for HoldS (from the pedal at the top), then let go; the rig runs on until AfterS after the release. Throttle stays as set. Returns the lowest engine rpm while it ran. */
	double KeyClutch(Rig& R, double HoldS, double AfterS)
	{
		Clutch::Pedal P(R.In.Clutch);
		double MinRpm = 1e9;
		const int NHold = static_cast<int>(HoldS / R.Dt + 0.5), NAfter = static_cast<int>(AfterS / R.Dt + 0.5);
		for (int I = 0; I < NHold + NAfter; ++I)
		{
			R.In.Clutch = P.Step(I < NHold, -1.0, R.Dt);
			R.Step();
			MinRpm = std::min(MinRpm, R.Veh->Output().EngineRpm);
		}
		return MinRpm;
	}
}

// ---------------------------------------------------------------- the pedal (unit)

HTS_TEST(ManualClutch_Pedal_Curve_Free_Play_Bite_And_Open)
{
	HTS_CHECK_NEAR(Clutch::Engagement(0.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Clutch::Engagement(Clutch::FullBelow), 1.0, 1e-12);                 // the free play
	HTS_CHECK_NEAR(Clutch::Engagement(Clutch::BiteAt), 0.0, 1e-12);                    // the bite: 40 % of the travel above the floor (the head: 35-45 %)
	HTS_CHECK_NEAR(Clutch::Engagement(1.0), 0.0, 1e-12);
	HTS_CBAND("bite point, share of the travel above the floor", 1.0 - Clutch::BiteAt, 0.35, 0.45);
	double Last = 2.0;
	for (int I = 0; I <= 100; ++I) { const double E = Clutch::Engagement(I / 100.0); HTS_CHECK(E <= Last + 1e-12 && E >= 0.0 && E <= 1.0); Last = E; }       // falls as the pedal goes down
	HTS_CHECK(Clutch::FreeFrom > Clutch::BiteAt);                                        // a gear goes in only past the bite
	HTS_CHECK_NEAR(Clutch::Engagement(std::nan("")), 1.0, 1e-12);                       // hostile: a pedal that is not a number is up
	HTS_CHECK_NEAR(Clutch::Engagement(-5.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(Clutch::Engagement(7.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(Clutch::StallRpm(600.0), 450.0, 1e-9);                                // the head's diesel truck: 450 rpm
	HTS_CHECK_NEAR(Clutch::FrictionShare(25.0, 0.0), 1.0, 1e-12);
	HTS_CHECK(Clutch::FrictionShare(500.0, 0.0) < 0.65 && Clutch::FrictionShare(25.0, 1.0) < 0.55);   // a burnt, glazed facing carries less
	HTS_CHECK(std::isfinite(Clutch::FrictionShare(std::nan(""), std::nan(""))));
}

HTS_TEST(ManualClutch_Keyboard_Pedal_Down_Quick_And_Controlled_Release)
{
	const double Dt = 1.0 / 120.0;
	auto TimeTo = [&](Clutch::Pedal& P, bool bKey, double Target, bool bAbove)
	{
		double T = 0.0;
		for (int I = 0; I < 1000; ++I) { const double X = P.Step(bKey, -1.0, Dt); T += Dt; if (bAbove ? X >= Target - 1e-9 : X <= Target + 1e-9) return T; }
		return -1.0;
	};
	Clutch::Pedal P;
	HTS_CBAND("key down: pedal to the floor (s), the head's 0.15-0.3", TimeTo(P, true, 1.0, true), 0.15, 0.3);
	// a tap: the quick release
	Clutch::Pedal Q;
	for (int I = 0; I < 12; ++I) Q.Step(true, -1.0, Dt);                               // 0.1 s: a tap
	const double Peak = Q.Position();
	HTS_CBAND("a tap, then the quick release to the top (s), scaled to the full travel", TimeTo(Q, false, 0.0, false) / std::max(0.01, Peak), 0.28, 0.35);
	// a hold: the controlled release, slow through the bite zone
	Clutch::Pedal C;
	for (int I = 0; I < 120; ++I) C.Step(true, -1.0, Dt);
	double T = 0.0, InBite = 0.0;
	while (C.Position() > 0.0 && T < 5.0) { C.Step(false, -1.0, Dt); T += Dt; if (C.Position() < Clutch::BiteAt && C.Position() > Clutch::FullBelow) InBite += Dt; }
	HTS_CBAND("held, then the controlled release to the top (s), the head's 0.3-0.6", T, 0.55, 0.65);
	HTS_CBAND("... of which in the bite zone (s)", InBite, 0.4, 0.5);
	// an analogue pedal (a pad trigger) is the position itself
	HTS_CHECK_NEAR(C.Step(false, 0.4, Dt), 0.4, 1e-12);
	HTS_CHECK_NEAR(C.Step(true, 3.0, Dt), 1.0, 1e-12);
	// hostile: frame times and values that are not numbers change nothing; a huge frame is cut to a quarter second
	const double Before = C.Position();
	HTS_CHECK_NEAR(C.Step(true, std::nan(""), std::nan("")), Before, 1e-12);
	HTS_CHECK_NEAR(C.Step(true, -1.0, -1.0), Before, 1e-12);
	HTS_CHECK_NEAR(C.Step(true, -1.0, 0.0), Before, 1e-12);
	const double X = C.Step(true, std::nan(""), 1e9);
	HTS_CHECK(X >= 0.0 && X <= 1.0);
}

// ---------------------------------------------------------------- moving off and stalling (the Tahr, its real clutch)

// the head's test: a smooth start on 12 % laden in first with a half-clutch does not stall. The driver (a pad's pedal): half throttle, the pedal up to the bite in 0.3 s, through the bite over 2.5 s,
// the parking brake off as the pedal comes up (the hill-start aid holds the truck until the drive carries it)
HTS_TEST(ManualClutch_Smooth_Start_12pct_Laden_In_First_With_Half_Clutch)
{
	Terrain G = SlopedGround(0.12);
	Rig R;
	ReadyTahr(R, G, TahrCargoT);
	Ask(R, +1);
	R.Run(0.6);
	HTS_CHECK(R.Veh->Output().Gear == 1);
	const V3 P0 = R.B.Origin;
	const double T0C = R.Veh->Output().ClutchTempC;
	R.In.Throttle = 0.5; R.In.bParkingBrake = false;
	double MinRpm = 1e9, T = 0.0;
	const int Stalls0 = R.Veh->Output().StallCount;
	while (T < 12.0)
	{
		R.In.Clutch = T < 0.3 ? Lerp(1.0, Clutch::BiteAt + 0.02, T / 0.3) : T < 2.8 ? Lerp(Clutch::BiteAt + 0.02, Clutch::FullBelow, (T - 0.3) / 2.5) : std::max(0.0, Clutch::FullBelow - (T - 2.8));
		R.Step(); T += R.Dt;
		MinRpm = std::min(MinRpm, R.Veh->Output().EngineRpm);
	}
	const VehicleOut& O = R.Veh->Output();
	const double Moved = Dot(R.B.Origin - P0, R.B.R.Fwd);
	const double HeatKJ = (O.ClutchTempC - T0C) * Clutch::HeatCapJK / 1000.0;
	std::printf("    laden 28 t on 12 %%, first, half clutch 2.5 s: moved %.1f m in 12 s, %.1f km/h, lowest %.0f rpm, launch heat %.0f kJ (+%.1f K)\n", Moved, R.SpeedKmh(), MinRpm, HeatKJ, O.ClutchTempC - T0C);
	HTS_CHECK(O.StallCount == Stalls0);
	HTS_CHECK(O.bEngineRunning);
	HTS_CBAND("lowest engine rpm on the way (rpm), stall at 450", MinRpm, 455.0, 2400.0);
	HTS_CHECK(Moved > 5.0);
	HTS_CBAND("launch heat of the clutch (kJ): 111 kJ for 40 t on 10 % (ITU), launches capped at 200 (Volvo)", HeatKJ, 50.0, 200.0);
}

// the same start from the keyboard: the controlled release (the key held, then let go) with the throttle down moves off; with no throttle the engine stalls
HTS_TEST(ManualClutch_Keyboard_Start_12pct_Laden_First_Needs_Throttle)
{
	Terrain G = SlopedGround(0.12);
	Rig A, B;
	for (Rig* R : { &A, &B })
	{
		ReadyTahr(*R, G, TahrCargoT);
		Ask(*R, +1);
		R->Run(0.6);
		R->In.bParkingBrake = false;
	}
	A.In.Throttle = 0.7;
	const V3 PA = A.B.Origin;
	const double MinA = KeyClutch(A, 1.5, 8.0);
	B.In.Throttle = 0.0;
	const double MinB = KeyClutch(B, 1.5, 4.0);
	std::printf("    keyboard, controlled release, first, laden 12 %%: throttle 0.7 moved %.1f m (lowest %.0f rpm, stalls %d); no throttle: lowest %.0f rpm, stalls %d\n",
		Dot(A.B.Origin - PA, A.B.R.Fwd), MinA, A.Veh->Output().StallCount, MinB, B.Veh->Output().StallCount);
	HTS_CHECK(A.Veh->Output().StallCount == 0);
	HTS_CHECK(Dot(A.B.Origin - PA, A.B.R.Fwd) > 3.0);
	HTS_CHECK(B.Veh->Output().StallCount == 1);
}

// the head's stall test: third gear at 5 km/h, laden, on a grade, the clutch let out quickly at idle: the engine cannot pull it and stalls; the stall is reported once; the engine stays dead
HTS_TEST(ManualClutch_Third_At_5kmh_Laden_On_A_Grade_Quick_Release_Stalls_Once)
{
	Terrain G = SlopedGround(0.12);
	Rig R;
	RollingTahr(R, G, TahrCargoT, 5.0, 3);
	const double MinRpm = KeyClutch(R, 0.1, 3.0);
	const VehicleOut& O = R.Veh->Output();
	std::printf("    3rd at 5 km/h, laden, 12 %%, quick release at idle: stalls %d, lowest %.0f rpm, now %.0f rpm, running %d\n", O.StallCount, MinRpm, O.EngineRpm, O.bEngineRunning ? 1 : 0);
	HTS_CHECK(O.StallCount == 1);
	HTS_CHECK(!O.bEngineRunning && O.bStalled);

	R.Run(5.0);
	HTS_CHECK(R.Veh->Output().StallCount == 1);                                       // "engine stalled" fires once
	HTS_CHECK(R.Veh->Output().EngineRpm < 200.0);                                     // the ignition still on does not bring it back: only the starter does
	// the same release in first: the engine pulls it (1235 rpm at 5 km/h)
	Rig F;
	RollingTahr(F, G, TahrCargoT, 5.0, 1);
	F.In.Throttle = 0.3;
	KeyClutch(F, 0.1, 3.0);
	HTS_CHECK(F.Veh->Output().StallCount == 0);
}

// from a standstill on the flat: third gear, quick release at idle stalls (the engine's flywheel cannot bring 28 t to speed); first with a controlled release and a little throttle moves off
HTS_TEST(ManualClutch_Standstill_Third_Stalls_First_Moves_Off)
{
	const Terrain G = FlatGround();
	Rig A, B;
	ReadyTahr(A, G, TahrCargoT);
	A.In.ForceGear = 3; A.Step(); A.In.ForceGear = INT32_MIN; A.In.bParkingBrake = false;

	KeyClutch(A, 0.1, 3.0);
	HTS_CHECK(A.Veh->Output().StallCount == 1);
	ReadyTahr(B, G, TahrCargoT);
	B.In.ForceGear = 1; B.Step(); B.In.ForceGear = INT32_MIN; B.In.bParkingBrake = false;
	B.In.Throttle = 0.5;
	const double MinRpm = KeyClutch(B, 1.0, 6.0);
	std::printf("    flat, laden: 3rd quick release stalls %d; 1st controlled release at half throttle stalls %d, lowest %.0f rpm, %.1f km/h\n", A.Veh->Output().StallCount, B.Veh->Output().StallCount, MinRpm, B.SpeedKmh());
	HTS_CHECK(B.Veh->Output().StallCount == 0);
	HTS_CHECK(B.SpeedKmh() > 3.0);
}

// the parking brake on and the clutch let out in a high gear: the engine stalls and the truck stays
HTS_TEST(ManualClutch_Parking_Brake_On_Clutch_Out_In_Gear_Stalls)
{
	const Terrain G = FlatGround();
	Rig R;
	ReadyTahr(R, G, TahrCargoT);
	R.In.ForceGear = 3; R.Step(); R.In.ForceGear = INT32_MIN;
	const V3 P0 = R.B.Origin;

	KeyClutch(R, 0.1, 3.0);
	HTS_CHECK(R.Veh->Output().StallCount == 1);
	HTS_CHECK((R.B.Origin - P0).Size() < 0.5);
}

// a stall and the restart: the starter (with the clutch down) brings it back; the catch is not a second stall
HTS_TEST(ManualClutch_Restart_After_A_Stall_Needs_The_Starter)
{
	const Terrain G = FlatGround();
	Rig R;
	ReadyTahr(R, G, TahrCargoT);
	R.In.ForceGear = 3; R.Step(); R.In.ForceGear = INT32_MIN; R.In.bParkingBrake = false;

	KeyClutch(R, 0.1, 2.0);
	HTS_CHECK(R.Veh->Output().StallCount == 1);
	R.In.Clutch = 1.0; R.In.bIgnition = false; R.Run(0.5);                             // the pawn turns the key off on the stall
	R.In.bStarter = true; R.Run(1.6);                                                 // hold E with the clutch down: the starter cranks
	R.In.bStarter = false; R.In.bIgnition = true; R.Run(2.0);                         // it catches
	const VehicleOut& O = R.Veh->Output();
	std::printf("    restart: %.0f rpm, running %d, stalls %d\n", O.EngineRpm, O.bEngineRunning ? 1 : 0, O.StallCount);
	HTS_CHECK(O.bEngineRunning && !O.bStalled);
	HTS_CHECK(O.EngineRpm > 0.9 * R.S.IdleRpm);
	HTS_CHECK(O.StallCount == 1);
}

// ---------------------------------------------------------------- shifting

// without the clutch the gears clash: refused and counted; half a pedal still drags: refused; past the bite the synchroniser puts the gear in within 0.3-0.5 s
HTS_TEST(ManualClutch_Shift_Without_The_Clutch_Grinds_With_It_Synchronises)
{
	const Terrain G = FlatGround();
	Rig R;
	RollingTahr(R, G, 0.0, 12.0, 3);
	R.In.Clutch = 0.0; R.In.Throttle = 0.4;
	R.Run(0.5);
	Ask(R, +1);
	HTS_CHECK(R.Veh->Output().Gear == 3 && R.Veh->Output().GrindCount == 1);
	R.In.Clutch = 0.4;                                                                // half way down: the clutch still carries torque
	R.Run(0.2);
	Ask(R, +1);
	HTS_CHECK(R.Veh->Output().Gear == 3 && R.Veh->Output().GrindCount == 2);
	R.In.Clutch = 1.0;
	R.Run(0.1);
	Ask(R, +1);
	double T = 0.0;
	while (R.Veh->Output().bShifting && T < 2.0) { R.Step(); T += R.Dt; }
	HTS_CHECK(R.Veh->Output().Gear == 4 && R.Veh->Output().GrindCount == 2);
	HTS_CBAND("synchroniser: the gear is in after (s)", T + R.Dt, 0.3, 0.5);
	// during the shift the engine is the driver's: the throttle revs it, no fuel cut, no automatic rev matching
	Rig F;
	RollingTahr(F, G, 0.0, 12.0, 3);
	F.In.Clutch = 1.0; F.In.Throttle = 1.0;
	F.Run(0.1);
	const double Rpm0 = F.Veh->Output().EngineRpm;
	Ask(F, +1);
	F.Run(0.3);
	HTS_CHECK(F.Veh->Output().bShifting);
	HTS_CHECK(F.Veh->Output().EngineRpm > Rpm0 + 150.0);
	// the automatic needs no clutch: no grind
	Rig A;
	RollingTahr(A, G, 0.0, 12.0, 3);
	A.In.bAutomatic = true; A.In.Clutch = 0.0;
	Ask(A, +1);
	HTS_CHECK(A.Veh->Output().GrindCount == 0);
	// reverse has no synchroniser: asked for while the truck rolls, it clashes
	Rig B;
	RollingTahr(B, G, 0.0, 8.0, 0);
	B.In.Clutch = 1.0;
	Ask(B, -1);
	HTS_CHECK(B.Veh->Output().Gear == 0 && B.Veh->Output().GrindCount == 1);
}

// the clutch let out after a shift: the jolt grows with the speed difference the clutch has to take up (the engine at idle against the speed of the new gear)
HTS_TEST(ManualClutch_Release_Jolt_Grows_With_The_Rpm_Mismatch)
{
	const Terrain G = FlatGround();
	auto Jolt = [&](double WaitS, double& MismatchRpm)
	{
		Rig R;
		RollingTahr(R, G, 0.0, 25.0, 4);
		R.In.Clutch = 0.0; R.In.Throttle = 0.3;
		R.Run(1.0);
		R.In.Clutch = 1.0; R.In.Throttle = 0.0;
		R.Run(0.2);
		Ask(R, +1);
		R.Run(0.45 + WaitS);
		const double BoxRpm = R.SpeedKmh() / 3.6 / R.S.DriveRadius * std::fabs(R.Veh->Ratio(5)) / RpmToRad;
		MismatchRpm = R.Veh->Output().EngineRpm - BoxRpm;
		double Base = 0.0;
		for (int I = 0; I < 12; ++I) { R.Step(); Base += R.Veh->Output().AccelLocal.X / 12.0; }
		double Peak = 0.0;
		Clutch::Pedal P(R.In.Clutch);
		for (int I = 0; I < 6; ++I) P.Step(true, -1.0, R.Dt);
		for (int I = 0; I < 120; ++I) { R.In.Clutch = P.Step(false, -1.0, R.Dt); R.Step(); Peak = std::max(Peak, std::fabs(R.Veh->Output().AccelLocal.X - Base)); }
		return Peak;
	};
	double MSmall = 0.0, MBig = 0.0;
	const double Small = Jolt(0.0, MSmall), Big = Jolt(2.5, MBig);
	std::printf("    4th to 5th at 25 km/h, empty, quick release: mismatch %.0f rpm -> jolt %.2f m/s2; mismatch %.0f rpm -> jolt %.2f m/s2\n", MSmall, Small, MBig, Big);
	HTS_CHECK(std::fabs(MBig) > std::fabs(MSmall) + 300.0);
	HTS_CHECK(Big > 1.5 * Small);
	HTS_CBAND("jolt of the big mismatch (m/s2)", Big, 1.0, 8.0);
}

// over-speed: the clutch down and the throttle flat, the engine stays at its redline (fuel cut, no damage); a downshift far too low let out quickly: the wheels drive the engine past it, the warning
// and the damage; the automatic refuses that downshift
HTS_TEST(ManualClutch_Over_Rev_Fuel_Cut_And_Damage_On_A_Downshift_Too_Low)
{
	const Terrain G = FlatGround();
	Rig Free;
	ReadyTahr(Free, G, 0.0);
	Free.In.Throttle = 1.0;
	Free.Run(4.0);
	HTS_CBAND("free revs, clutch down, full throttle (rpm): the redline 2400", Free.Veh->Output().EngineRpm, 2250.0, 2470.0);
	HTS_CHECK(Free.Veh->Output().EngineDamage == 0.0);
	Rig R;
	RollingTahr(R, G, TahrCargoT, 40.0, 6);
	R.In.Clutch = 1.0;
	R.Run(0.2);
	Ask(R, -1); R.Run(0.5);
	Ask(R, -1); R.Run(0.5);
	HTS_CHECK(R.Veh->Output().Gear == 4);
	double MaxRpm = 0.0;
	bool bWarn = false;
	Clutch::Pedal P;
	for (int I = 0; I < 6; ++I) P.Step(true, -1.0, R.Dt);
	for (int I = 0; I < 240; ++I) { R.In.Clutch = P.Step(false, -1.0, R.Dt); R.Step(); MaxRpm = std::max(MaxRpm, R.Veh->Output().EngineRpm); bWarn = bWarn || R.Veh->Output().bOverRev; }
	std::printf("    6th to 4th at 40 km/h laden, quick release: up to %.0f rpm, damage %.3f\n", MaxRpm, R.Veh->Output().EngineDamage);
	HTS_CHECK(bWarn);
	HTS_CHECK(MaxRpm > Clutch::DamageFraction * R.S.RedlineRpm);
	HTS_CHECK(R.Veh->Output().EngineDamage > 0.0 && R.Veh->Output().EngineDamage <= 1.0);
	Rig A;
	RollingTahr(A, G, 0.0, 40.0, 6);
	A.In.bAutomatic = true;
	Ask(A, -1); A.Run(0.6);
	Ask(A, -1); A.Run(0.6);
	HTS_CHECK(A.Veh->Output().Gear >= 5);
}

// ---------------------------------------------------------------- heat

// held on a grade on the clutch: the facing heats, smokes, fades and at last glazes for good; it cools again with the clutch in
HTS_TEST(ManualClutch_Slipping_Too_Long_Smokes_Fades_And_Glazes)
{
	Terrain G = SlopedGround(0.12);
	Rig R;
	ReadyTahr(R, G, TahrCargoT);
	Ask(R, +1);
	R.Run(0.6);
	R.In.bParkingBrake = false; R.In.Throttle = 0.6;
	// the driver holds the truck still on the bite: the pedal follows the truck's speed
	double T = 0.0, SmokeAt = -1.0;
	double Pedal = 0.5;
	while (T < 240.0 && R.Veh->Output().ClutchWear <= 0.0)
	{
		Pedal = Clamp(Pedal + R.Dt * 0.6 * R.Veh->Output().SpeedMs, Clutch::FullBelow, 1.0);
		R.In.Clutch = Pedal;
		R.Step(); T += R.Dt;
		if (SmokeAt < 0.0 && R.Veh->Output().bClutchSmoke) SmokeAt = T;
	}
	const VehicleOut& O = R.Veh->Output();
	std::printf("    held on the clutch, laden 12 %%: smoke after %.0f s, glaze after %.0f s, %.0f C, slip %.0f kW\n", SmokeAt, T, O.ClutchTempC, O.ClutchSlipKW);
	HTS_CHECK(O.StallCount == 0);
	HTS_CBAND("held on the bite: the smoke after (s)", SmokeAt, 20.0, 180.0);
	HTS_CHECK(O.ClutchWear > 0.0);
	// it cools with the clutch in
	R.In.Clutch = 1.0; R.In.Throttle = 0.0; R.In.bParkingBrake = true;
	const double Hot = R.Veh->Output().ClutchTempC;
	R.Run(60.0);
	HTS_CHECK(R.Veh->Output().ClutchTempC < Hot - 20.0);
	HTS_CHECK(R.Veh->Output().ClutchWear <= 1.0);
}

// ---------------------------------------------------------------- the engine off

// the engine off, in gear, the clutch up, the brakes off, pointing down a grade: the truck rolls, the dead engine brakes it a little (more in first than in top)
HTS_TEST(ManualClutch_Engine_Off_In_Gear_Rolls_Down_A_Grade)
{
	Terrain G = SlopedGround(0.12);
	auto Roll = [&](int Gear)
	{
		Rig R;
		InitGameTahr(R, G, TahrCargoT, 0.0, 0.0, Pi);
		R.In.bAutomatic = false; R.In.bClutchPedal = true; R.In.bIgnition = false; R.In.Clutch = 0.0; R.In.bParkingBrake = true; R.In.ForceGear = Gear;
		R.Run(1.0);
		R.In.ForceGear = INT32_MIN; R.In.bParkingBrake = false;
		R.Run(3.5);                                                                   // the hill-start aid holds a truck in gear 3 s
		const V3 P0 = R.B.Origin;
		R.Run(10.0);
		return Dot(R.B.Origin - P0, R.B.R.Fwd);
	};
	const double N = Roll(0), Top = Roll(9), First = Roll(1);
	std::printf("    engine off, laden, down 12 %% for 10 s: neutral %.1f m, 9th %.1f m, 1st %.1f m\n", N, Top, First);
	HTS_CHECK(Top > 5.0);
	HTS_CHECK(N > Top && Top > First);
	HTS_CHECK(First > 0.5);
}

// ---------------------------------------------------------------- the automatic and the tests' held gears keep their own clutch

HTS_TEST(ManualClutch_The_Automatic_Ignores_The_Pedal_And_Never_Stalls)
{
	const Terrain G = FlatGround();
	Rig A, B;
	for (Rig* R : { &A, &B })
	{
		InitGameTahr(*R, G, TahrCargoT);
		R->In.bAutomatic = true; R->In.bClutchPedal = true; R->In.Throttle = 0.6;
		R->Run(10.0);
		R->In.Throttle = 0.0; R->In.Brake = 0.6;
		R->Run(8.0);
		R->In.Brake = 0.0; R->In.Throttle = 0.6;
	}
	for (int I = 0; I < 1200; ++I) { B.In.Clutch = (I / 30) % 2 ? 1.0 : 0.3; A.Step(); B.Step(); }
	HTS_CHECK_NEAR(A.SpeedKmh(), B.SpeedKmh(), 0.3);
	HTS_CHECK(A.Veh->Output().StallCount == 0 && B.Veh->Output().StallCount == 0);
	HTS_CHECK(B.Veh->Output().bEngineRunning);
}

// ---------------------------------------------------------------- break it

HTS_TEST(ManualClutch_Hostile_Pedal_Shift_And_Key_Spam)
{
	Terrain G = SlopedGround(0.08);
	Rig R;
	ReadyTahr(R, G, TahrCargoT);
	R.In.bParkingBrake = false;
	uint32_t Seed = 20261027u;
	auto Rnd = [&]() { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / 16777216.0; };
	const int Failures0 = HtsTest::G.Failures;
	const double Bad[] = { std::nan(""), 1e300, -1e300, -3.0, 4.0, std::numeric_limits<double>::infinity() };
	for (int I = 0; I < 120 * 40; ++I)
	{
		R.In.Clutch = (I % 97 == 0) ? Bad[(I / 97) % 6] : Rnd();
		R.In.Throttle = Rnd();
		R.In.Brake = Rnd() < 0.1 ? Rnd() : 0.0;
		R.In.ShiftRequest = Rnd() < 0.05 ? (Rnd() < 0.5 ? -1 : 1) : 0;
		R.In.bIgnition = Rnd() > 0.01;
		R.In.bStarter = Rnd() < 0.02;
		R.Step();
		const VehicleOut& O = R.Veh->Output();
		HTS_CHECK(std::isfinite(O.EngineRpm) && O.EngineRpm >= 0.0 && std::isfinite(O.SpeedMs) && std::isfinite(O.DriveN));
		HTS_CHECK(std::isfinite(O.ClutchTempC) && O.ClutchTempC > -50.0 && O.ClutchTempC < 2000.0);
		HTS_CHECK(O.EngineDamage >= 0.0 && O.EngineDamage <= 1.0 && O.ClutchWear >= 0.0 && O.ClutchWear <= 1.0);
		HTS_CHECK(O.Gear >= -1 && O.Gear <= static_cast<int>(R.S.GearRatios.size()));
		if (HtsTest::G.Failures > Failures0) break;
	}
	std::printf("    40 s of random pedal, throttle, shifts and key: %d stalls, %d grinds, %.0f C, damage %.3f\n", R.Veh->Output().StallCount, R.Veh->Output().GrindCount, R.Veh->Output().ClutchTempC, R.Veh->Output().EngineDamage);
}

// ---------------------------------------------------------------- integration: the keys through the pedal, the start sequence, the gearbox and the truck (the pawn's order of calls)

HTS_TEST(ManualClutch_Integration_Keys_Start_Move_Off_Shift_Stall_Restart)
{
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	R.In.bAutomatic = false; R.In.bClutchPedal = true; R.In.bIgnition = false; R.In.bParkingBrake = true;
	R.In.ForceGear = 0; R.Step(); R.In.ForceGear = INT32_MIN;
	EngineStarter Engine;
	Ignition::Sequence Seq;
	Clutch::Pedal Pedal;
	int StallsSeen = 0, Grinds = 0;
	Ignition::Hint LastHint = Ignition::Hint::None;
	// the key script: [from s, to s) per key, as a drive-argument key run
	struct Key { double From, To; } ClutchK[] = { { 0.5, 6.0 }, { 13.0, 13.25 }, { 20.0, 26.0 }, { 30.0, 36.0 } }, EK[] = { { 1.0, 3.6 }, { 30.5, 33.0 } }, WK[] = { { 5.5, 13.0 }, { 13.6, 20.0 }, { 33.5, 40.0 } };
	const double UpAt[] = { 4.0, 13.15 }, DownAt[] = { 34.0 };       // shifts while the clutch key is held (13.15: within a tap, the pedal already past the bite)
	auto Held = [](const Key* K, int N, double T) { for (int I = 0; I < N; ++I) if (T >= K[I].From && T < K[I].To) return true; return false; };
	double T = 0.0, SpeedAt12 = 0.0, SpeedAt19 = 0.0;
	int GearAt12 = 0, GearAt19 = 0;
	bool bStallSeen = false;
	while (T < 40.0)
	{
		const double Dt = R.Dt;
		const bool bClutchKey = Held(ClutchK, 4, T), bE = Held(EK, 2, T);
		// the pawn's ReadDriverInput: the pedal, the throttle, the shift with the gearbox's own check
		R.In.Clutch = Pedal.Step(bClutchKey, -1.0, Dt);
		R.In.Throttle = Held(WK, 3, T) ? 0.6 : 0.0;
		R.In.Brake = (T >= 20.0 && T < 30.0) ? 0.8 : 0.0;           // brakes to a stop at 20 s with the clutch down (no stall), stays on the brake and lets the clutch out in gear at 26 s: the stall
		R.In.ShiftRequest = 0;
		for (double S : UpAt) if (T < S && T + Dt >= S) R.In.ShiftRequest = 1;
		for (double S : DownAt) if (T < S && T + Dt >= S) R.In.ShiftRequest = -1;
		if (T >= 6.0) R.In.bParkingBrake = false;
		// the pawn's UpdateEngine: the start sequence, a stall from the sim turns the key off
		Engine.Update(Dt);
		if (R.Veh->Output().StallCount != StallsSeen) { StallsSeen = R.Veh->Output().StallCount; Engine.S = EngineStarter::State::Off; bStallSeen = true; }
		Ignition::In I;
		I.Dt = Dt; I.bKeyDown = bE; I.bClutchOk = R.In.Clutch >= Clutch::FreeFrom;
		I.State = Engine.Ignition() ? EngineView::Running : (Engine.Starter() ? EngineView::Cranking : EngineView::Off);
		I.AmbientC = 20.0; I.Roll = 0.9;
		const Ignition::Out O = Seq.Update(I);
		LastHint = O.Hint;
		if (O.Action == Ignition::Act::BeginCrank) { Engine.S = EngineStarter::State::Cranking; Engine.T = 0.0; Engine.CrankSeconds = O.CrankNeededS; }
		else if (O.Action == Ignition::Act::Cancel || O.Action == Ignition::Act::Stop) Engine.S = EngineStarter::State::Off;
		R.In.bStarter = Engine.Starter(); R.In.bIgnition = Engine.Ignition();
		R.Step(); T += Dt;
		Grinds = R.Veh->Output().GrindCount;
		if (GearAt12 == 0 && T >= 12.0) { GearAt12 = R.Veh->Output().Gear; SpeedAt12 = R.SpeedKmh(); }
		if (GearAt19 == 0 && T >= 19.0) { GearAt19 = R.Veh->Output().Gear; SpeedAt19 = R.SpeedKmh(); }
		if (T < 26.0 && T + Dt >= 26.0) HTS_CHECK(R.Veh->Output().StallCount == 0);
	}
	const VehicleOut& O = R.Veh->Output();
	std::printf("    keys: 12 s gear %d at %.1f km/h; 19 s gear %d at %.1f km/h; stalls %d (seen %d), grinds %d, at 40 s gear %d %.1f km/h running %d\n", GearAt12, SpeedAt12, GearAt19, SpeedAt19, O.StallCount,
		bStallSeen ? 1 : 0, Grinds, O.Gear, R.SpeedKmh(), O.bEngineRunning ? 1 : 0);
	HTS_CHECK(GearAt12 == 1 && SpeedAt12 > 4.0);                                     // started at 1-3.6 s with the clutch down, first at 4 s, the clutch out at 6 s with the throttle: moving
	HTS_CHECK(GearAt19 == 2 && SpeedAt19 > SpeedAt12);                               // the tap and the shift at 13 s: second
	HTS_CHECK(O.StallCount == 1 && bStallSeen);                                      // the clutch let out at 26 s against the brake in gear: the stall, once
	HTS_CHECK(Grinds == 0);
	HTS_CHECK(O.bEngineRunning && O.Gear == 1 && R.SpeedKmh() > 2.0);                 // the restart with the clutch down at 30.5 s, first at 34 s, the clutch out at 36 s: moving again
	HTS_CHECK(LastHint == Ignition::Hint::None);
}

// ---------------------------------------------------------------- the three transmission modes (the head for the producer, 2026-10-27: Automatic, Manual = the driver's keys with an automated clutch,
// PureReal = the driver's clutch); the setting gameplay.gearbox_mode and the HUD's T use the same order

HTS_TEST(Transmission_Modes_Map_To_The_Driver_Input)
{
	HTS_CHECK(static_cast<int>(TransmissionMode::Automatic) == 0 && static_cast<int>(TransmissionMode::Manual) == 1 && static_cast<int>(TransmissionMode::PureReal) == 2);
	DriverInput In;
	In.Clutch = 0.8;
	ApplyTransmission(In, TransmissionMode::PureReal);
	HTS_CHECK(!In.bAutomatic && In.bClutchPedal && In.Clutch == 0.8);
	HTS_CHECK(TransmissionOf(In) == TransmissionMode::PureReal);
	ApplyTransmission(In, TransmissionMode::Manual);
	HTS_CHECK(!In.bAutomatic && !In.bClutchPedal && In.Clutch == 0.0);                // the pedal is let up outside PureReal
	HTS_CHECK(TransmissionOf(In) == TransmissionMode::Manual);
	ApplyTransmission(In, TransmissionMode::Automatic);
	HTS_CHECK(In.bAutomatic && !In.bClutchPedal && TransmissionOf(In) == TransmissionMode::Automatic);
	ApplyTransmission(In, static_cast<TransmissionMode>(7));                          // hostile: a value from a broken setting is the player's default, Manual
	HTS_CHECK(TransmissionOf(In) == TransmissionMode::Manual);
	ApplyTransmission(In, static_cast<TransmissionMode>(-3));
	HTS_CHECK(TransmissionOf(In) == TransmissionMode::Manual);
}

// the head's Manual test: 200 random up / down shift scripts never stall, never grind, never damage the engine; the automated clutch shifts in the AMT's time (0.3-0.5 s)
HTS_TEST(Transmission_Manual_200_Random_Shift_Scripts_Never_Stall_Or_Grind)
{
	uint32_t Seed = 4242u;
	auto Rnd = [&]() { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / 16777216.0; };
	const Terrain Flat = FlatGround();
	const Terrain Hill = SlopedGround(0.06);
	double MinRpm = 1e9, MaxRpm = 0.0, GapMin = 1e9, GapMax = 0.0;
	int Shifts = 0, Stalls = 0, Grinds = 0;
	double Damage = 0.0;
	for (int Script = 0; Script < 200; ++Script)
	{
		Rig R;
		InitGameTahr(R, (Script % 2) ? Hill : Flat, (Script % 4) < 2 ? 0.0 : TahrCargoT);
		ApplyTransmission(R.In, TransmissionMode::Manual);
		R.In.ForceGear = 1; R.Run(2.0); R.In.ForceGear = INT32_MIN;          // the engine has caught, first gear in
		double NextShift = 0.5 + 1.5 * Rnd(), NextPedal = 0.0, T = 0.0, ShiftT = -1.0;
		int Gear0 = R.Veh->Output().Gear;
		while (T < 15.0)
		{
			if (T >= NextPedal) { R.In.Throttle = Rnd() < 0.8 ? Rnd() : 0.0; R.In.Brake = Rnd() < 0.15 ? Rnd() : 0.0; NextPedal = T + 0.5 + 2.0 * Rnd(); }
			R.In.ShiftRequest = 0;
			if (T >= NextShift) { R.In.ShiftRequest = Rnd() < 0.6 ? 1 : -1; NextShift = T + 0.4 + 2.1 * Rnd(); }
			R.Step(); T += R.Dt;
			const VehicleOut& O = R.Veh->Output();
			MinRpm = std::min(MinRpm, O.EngineRpm); MaxRpm = std::max(MaxRpm, O.EngineRpm);
			if (O.Gear != Gear0 && O.Gear > 0 && Gear0 > 0) { ++Shifts; ShiftT = 0.0; }
			if (ShiftT >= 0.0) { if (O.bShifting) ShiftT += R.Dt; else { GapMin = std::min(GapMin, ShiftT + R.Dt); GapMax = std::max(GapMax, ShiftT + R.Dt); ShiftT = -1.0; } }
			Gear0 = O.Gear;
		}
		Stalls += R.Veh->Output().StallCount; Grinds += R.Veh->Output().GrindCount; Damage = std::max(Damage, R.Veh->Output().EngineDamage);
		HTS_CHECK(R.Veh->Output().bEngineRunning);
	}
	std::printf("    Manual, 200 scripts x 15 s (empty / laden, flat / 6 %%): %d shifts, %d stalls, %d grinds, engine %.0f .. %.0f rpm, damage %.3f, shift gap %.2f .. %.2f s\n", Shifts, Stalls, Grinds, MinRpm,
		MaxRpm, Damage, GapMin, GapMax);
	HTS_CHECK(Shifts > 400);
	HTS_CHECK(Stalls == 0 && Grinds == 0 && Damage == 0.0);
	HTS_CBAND("lowest engine rpm in Manual (rpm): never under the stall speed 450", MinRpm, 455.0, 2400.0);
	HTS_CBAND("Manual shift gap, shortest (s): the head's 0.3-0.5", GapMin, 0.3, 0.5);
	HTS_CBAND("Manual shift gap, longest (s)", GapMax, 0.3, 0.5);
}

// the H-shifter of PureReal (DriverInput::GearRequest, the input-devices session): out to neutral always goes at once; into a gear needs the clutch (else a clash); reverse only at a walk
HTS_TEST(Transmission_PureReal_H_Shifter_Gear_Request)
{
	const Terrain G = FlatGround();
	Rig R;
	RollingTahr(R, G, 0.0, 12.0, 3);
	R.In.Clutch = 0.0; R.In.Throttle = 0.3;
	R.Run(0.5);
	auto Lever = [&](int To) { R.In.GearRequest = To; R.Step(); R.In.GearRequest = INT32_MIN; };
	Lever(0);
	HTS_CHECK(R.Veh->Output().Gear == 0 && !R.Veh->Output().bShifting && R.Veh->Output().GrindCount == 0);      // pulled out of gear: no clutch needed
	Lever(4);
	HTS_CHECK(R.Veh->Output().Gear == 0 && R.Veh->Output().GrindCount == 1);                                    // into a gear without the clutch: a clash
	R.In.Clutch = 1.0; R.Run(0.1);
	Lever(4);
	R.Run(0.45);
	HTS_CHECK(R.Veh->Output().Gear == 4 && !R.Veh->Output().bShifting && R.Veh->Output().GrindCount == 1);
	Lever(0); Lever(-1);
	HTS_CHECK(R.Veh->Output().Gear == 0 && R.Veh->Output().GrindCount == 2);                                    // reverse at 12 km/h: a clash
	Lever(99);
	HTS_CHECK(R.Veh->Output().Gear == static_cast<int>(R.S.GearRatios.size()));                                 // hostile: a gate past the top is the top gear
	// at a standstill reverse goes in with the clutch
	Rig S;
	ReadyTahr(S, G, 0.0);
	S.In.GearRequest = -1; S.Step(); S.In.GearRequest = INT32_MIN;
	S.Run(0.5);
	HTS_CHECK(S.Veh->Output().Gear == -1 && S.Veh->Output().GrindCount == 0);
	// Manual and Automatic ignore the lever
	Rig M;
	RollingTahr(M, G, 0.0, 12.0, 3);
	ApplyTransmission(M.In, TransmissionMode::Manual);
	M.In.GearRequest = 5; M.Step(); M.In.GearRequest = INT32_MIN;
	M.Run(0.6);
	HTS_CHECK(M.Veh->Output().Gear == 3 && M.Veh->Output().GrindCount == 0);
}

// the surface under each wheel (WheelOut::Surface, for the wheel's road rumble): the ground's id in contact, -1 off the ground
HTS_TEST(Transmission_Wheel_Surface_Id)
{
	Terrain G = FlatGround();
	G.Surf = [](double X, double) { return X > 0.0 ? Surface::Gravel : Surface::AsphaltDry; };
	Rig R;
	InitGameTahr(R, G, 0.0, -0.5);
	R.Run(1.0);
	int Front = -2, Rear = -2;
	for (int I = 0; I < R.Veh->NumWheels(); ++I)
	{
		const WheelOut& W = R.Veh->Output().Wheels[I];
		HTS_CHECK(W.bContact);
		if (R.Veh->HubRestLocal(I).X > 0.0) Front = W.Surface; else Rear = W.Surface;
	}
	HTS_CHECK(Front == static_cast<int>(Surface::Gravel) && Rear == static_cast<int>(Surface::AsphaltDry));
}
