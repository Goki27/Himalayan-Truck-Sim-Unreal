// The automatic gearbox on a climb (the producer, 2026-10-28, a cab picture: "D6 AUTOMATIC at 23 km/h on a steep hairpin climb"; the head: "on a steep climb a loaded truck must hold a LOW gear at high
// rpm (loud) and never upshift under load"): a truck AMT's shift map keeps the engine in its power band on a climb at a heavy pedal and goes up only into a gear that still pulls the truck up the grade
// with a reserve (Volvo I-Shift / ZF TraXon performance mode; the tractive-force reserve: Naunheimer et al., Automotive Transmissions, ch. 4 and 7). The Tahr (Test_FirstTruck.cpp).
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

#define HTS_ABAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-66s %8.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_)); } while (false)

namespace
{
	/** Flat for FlatM, then a steady climb of Grade along +X (a smooth start over 20 m). */
	Terrain FlatThenClimb(double FlatM, double Grade)
	{
		Terrain T;
		T.Height = [FlatM, Grade](double X, double) { const double D = X - FlatM; return D <= 0.0 ? 0.0 : D < 20.0 ? Grade * D * D / 40.0 : Grade * (D - 10.0); };
		return T;
	}

	struct ClimbRun { double Kmh = 0.0, MinRpm = 1e9, MaxRpm = 0.0; int Gear = 0, Shifts = 0; };

	/** Full pedal from rest; the last WindowS seconds of the run (on the climb): the mean speed, the engine's range, the gear, the shifts. Mode Manual + FixedGear > 0: that gear held. */
	ClimbRun Climb(const Terrain& G, double CargoT, double RunS, double WindowS, int FixedGear = 0)
	{
		Rig R;
		InitGameTahr(R, G, CargoT);
		if (FixedGear > 0) { ApplyTransmission(R.In, TransmissionMode::Manual); R.In.ForceGear = FixedGear; }
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0; R.In.ForceGear = INT32_MIN;
		R.In.Throttle = 1.0;
		ClimbRun Out;
		double Sum = 0.0;
		int N = 0, PrevGear = R.Veh->Output().Gear;
		const double T0 = R.Time;
		while (R.Time < T0 + RunS)
		{
			R.Step();
			const VehicleOut& O = R.Veh->Output();
			if (R.Time < T0 + RunS - WindowS) { PrevGear = O.Gear; continue; }
			Sum += R.SpeedKmh(); ++N;
			if (!O.bShifting) { Out.MinRpm = std::min(Out.MinRpm, O.EngineRpm); Out.MaxRpm = std::max(Out.MaxRpm, O.EngineRpm); }
			if (O.Gear != PrevGear) ++Out.Shifts;
			PrevGear = O.Gear;
			Out.Gear = O.Gear;
		}
		Out.Kmh = Sum / std::max(N, 1);
		return Out;
	}

	/** The fastest steady climb any one gear holds at full pedal (the gear a good driver would pick). */
	double BestFixedGear(const Terrain& G, double CargoT, double RunS, double WindowS, int& BestGear)
	{
		double Best = 0.0;
		for (int Gear = 1; Gear <= 9; ++Gear) { const ClimbRun C = Climb(G, CargoT, RunS, WindowS, Gear); if (C.Kmh > Best) { Best = C.Kmh; BestGear = Gear; } }
		return Best;
	}
}

// the producer's picture: an empty truck at full pedal up a steep climb after a run-up. A car-like map lugs it in a tall gear near 1150 rpm; a truck's holds the power band
HTS_TEST(AutoClimb_Empty_On_14pct_Holds_The_Power_Band)
{
	const Terrain G = FlatThenClimb(150.0, 0.14);
	const ClimbRun A = Climb(G, 0.0, 70.0, 20.0);
	int BestGear = 0;
	const double Best = BestFixedGear(G, 0.0, 70.0, 20.0, BestGear);
	std::printf("    empty, 14 %% after a run-up, automatic: %.1f km/h in gear %d, %.0f .. %.0f rpm, %d shifts in the last 20 s; best single gear %d holds %.1f km/h\n", A.Kmh, A.Gear, A.MinRpm, A.MaxRpm,
		A.Shifts, BestGear, Best);
	HTS_ABAND("lowest engine speed on the climb (rpm): the power band from 1450", A.MinRpm, 1450.0, 2450.0);
	HTS_CHECK(A.Shifts <= 1);
	HTS_ABAND("the automatic's climbing speed / the best single gear's", A.Kmh / std::max(0.1, Best), 0.95, 1.05);
}

HTS_TEST(AutoClimb_Laden_On_10pct_Holds_The_Power_Band)
{
	const Terrain G = FlatThenClimb(150.0, 0.10);
	const ClimbRun A = Climb(G, TahrCargoT, 90.0, 25.0);
	int BestGear = 0;
	const double Best = BestFixedGear(G, TahrCargoT, 90.0, 25.0, BestGear);
	std::printf("    laden 28 t, 10 %% after a run-up, automatic: %.1f km/h in gear %d, %.0f .. %.0f rpm, %d shifts in the last 25 s; best single gear %d holds %.1f km/h\n", A.Kmh, A.Gear, A.MinRpm, A.MaxRpm,
		A.Shifts, BestGear, Best);
	HTS_ABAND("lowest engine speed on the climb (rpm): the power band from 1450", A.MinRpm, 1450.0, 2450.0);
	HTS_CHECK(A.Shifts <= 1);
	HTS_ABAND("the automatic's climbing speed / the best single gear's", A.Kmh / std::max(0.1, Best), 0.95, 1.05);
}

// on the flat the box stays economical: it still shifts up at the light-load speeds (no power band without a load)
HTS_TEST(AutoClimb_Flat_Cruise_Stays_Economical)
{
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, 0.0);
	R.In.Throttle = 1.0;
	R.Run(25.0);
	R.In.Throttle = 0.35;
	R.Run(30.0);
	const VehicleOut& O = R.Veh->Output();
	std::printf("    empty, flat, 35 %% pedal after a run-up: %.1f km/h, gear %d, %.0f rpm\n", R.SpeedKmh(), O.Gear, O.EngineRpm);
	HTS_CHECK(O.Gear >= 8);
	HTS_CHECK(O.EngineRpm < 1800.0);
}

namespace
{
	/** A pedal script on a climb: Pedal(t) from rest; the last WindowS seconds' speed, engine range and shifts. */
	template <typename F>
	ClimbRun ClimbWith(const Terrain& G, double CargoT, double RunS, double WindowS, F Pedal)
	{
		Rig R;
		InitGameTahr(R, G, CargoT);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
		ClimbRun Out;
		double Sum = 0.0;
		int N = 0, PrevGear = R.Veh->Output().Gear;
		const double T0 = R.Time;
		while (R.Time < T0 + RunS)
		{
			R.In.Throttle = Pedal(R.Time - T0);
			R.Step();
			const VehicleOut& O = R.Veh->Output();
			if (R.Time < T0 + RunS - WindowS) { PrevGear = O.Gear; continue; }
			Sum += R.SpeedKmh(); ++N;
			if (!O.bShifting) { Out.MinRpm = std::min(Out.MinRpm, O.EngineRpm); Out.MaxRpm = std::max(Out.MaxRpm, O.EngineRpm); }
			if (O.Gear != PrevGear) ++Out.Shifts;
			PrevGear = O.Gear;
			Out.Gear = O.Gear;
		}
		Out.Kmh = Sum / std::max(N, 1);
		return Out;
	}
}

// part pedal up a steep climb: the box must not go up into a gear that cannot hold the grade at that pedal (the truck would lug and slow); it keeps the engine up in a lower gear (louder, as a real one)
HTS_TEST(AutoClimb_Laden_On_12pct_At_Part_Pedal_Never_Lugs)
{
	const Terrain G = FlatThenClimb(100.0, 0.12);
	const ClimbRun A = ClimbWith(G, TahrCargoT, 80.0, 25.0, [](double) { return 0.6; });
	std::printf("    laden 28 t, 12 %%, 60 %% pedal: %.1f km/h in gear %d, %.0f .. %.0f rpm, %d shifts in the last 25 s\n", A.Kmh, A.Gear, A.MinRpm, A.MaxRpm, A.Shifts);
	HTS_ABAND("lowest engine speed on the climb at 60 % pedal (rpm)", A.MinRpm, 1300.0, 2450.0);
	HTS_CHECK(A.Shifts <= 1);
}

// the producer's hairpin: a run-up at full pedal, the pedal lifted to a third for the bend (the box must not go up under the lift on the climb), then floored again out of it
HTS_TEST(AutoClimb_Empty_Hairpin_Lift_Then_Floor_Comes_Back_Down)
{
	const Terrain G = FlatThenClimb(100.0, 0.14);
	int BestGear = 0;
	const double Best = BestFixedGear(G, 0.0, 70.0, 20.0, BestGear);
	Rig R;
	InitGameTahr(R, G, 0.0);
	R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
	const double T0 = R.Time;
	double MinRpm = 1e9, Back = -1.0;
	int Shifts = 0, PrevGear = R.Veh->Output().Gear, GearAtFloor = 0;
	while (R.Time < T0 + 80.0)
	{
		const double T = R.Time - T0;
		R.In.Throttle = (T > 25.0 && T < 31.0) ? 0.3 : 1.0;
		R.Step();
		const VehicleOut& O = R.Veh->Output();
		if (GearAtFloor == 0 && T >= 31.0) GearAtFloor = O.Gear;
		if (T > 36.0) { if (!O.bShifting) MinRpm = std::min(MinRpm, O.EngineRpm); if (O.Gear != PrevGear) ++Shifts; }
		if (T > 31.0 && Back < 0.0 && R.SpeedKmh() >= 0.9 * Best) Back = T - 31.0;           // 90 %: the last of the speed comes slowly at full power on 14 % whatever the gear
		PrevGear = O.Gear;
	}
	std::printf("    empty, 14 %%, lifted to 30 %% at 25-31 s (gear %d at the floor), floored: back to 90 %% of the best gear's %.1f km/h after %.1f s, engine from 5 s after the floor %.0f rpm at least, %d shifts\n",
		GearAtFloor, Best, Back, MinRpm, Shifts);
	HTS_ABAND("engine speed from 5 s after the floor (rpm): the power band from 1450", MinRpm, 1450.0, 2450.0);
	HTS_ABAND("back to 90 % of the best gear's climbing speed after the floor (s)", Back, 0.0, 30.0);
	HTS_CHECK(Shifts <= 3);
}

// the flags the HUD draws next to the gear (VehicleOut::bGradeHold, bKickdown): HOLD while the grade refuses an upshift, KICKDOWN for a second after a kickdown; nothing on the flat
HTS_TEST(AutoClimb_Hold_And_Kickdown_Flags)
{
	{
		Rig R;
		const Terrain G = FlatThenClimb(100.0, 0.12);
		InitGameTahr(R, G, TahrCargoT);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0; R.In.Throttle = 0.6;
		R.Run(55.0);
		int Hold = 0;
		for (int I = 0; I < 120 * 25; ++I) { R.Step(); Hold += R.Veh->Output().bGradeHold ? 1 : 0; }
		std::printf("    laden 12 %%, 60 %% pedal, 2nd at %.0f rpm: HOLD shown %.0f %% of 25 s\n", R.Veh->Output().EngineRpm, 100.0 * Hold / (120.0 * 25.0));
		HTS_CHECK(Hold > 120 * 20);
		ApplyTransmission(R.In, TransmissionMode::Manual);
		R.Run(0.1);
		HTS_CHECK(!R.Veh->Output().bGradeHold && !R.Veh->Output().bKickdown);                // the driver's box shows neither
	}
	{
		Rig R;
		const Terrain G = FlatThenClimb(100.0, 0.14);
		InitGameTahr(R, G, 0.0);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
		bool bKick = false;
		for (double T = 0.0; T < 45.0; T += R.Dt) { R.In.Throttle = (T > 25.0 && T < 31.0) ? 0.3 : 1.0; R.Step(); if (T > 31.0 && T < 40.0) bKick = bKick || R.Veh->Output().bKickdown; }
		HTS_CHECK(bKick);
	}
	{
		Rig R;
		const Terrain Flat = FlatGround();
		InitGameTahr(R, Flat, 0.0);
		R.In.Throttle = 1.0;
		bool bAny = false;
		for (int I = 0; I < 120 * 25; ++I) { R.Step(); bAny = bAny || R.Veh->Output().bGradeHold; }
		R.In.Throttle = 0.35;
		for (int I = 0; I < 120 * 20; ++I) { R.Step(); bAny = bAny || R.Veh->Output().bGradeHold; }
		HTS_CHECK(!bAny);
	}
}
