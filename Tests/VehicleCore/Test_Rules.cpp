// Rules of the slip driveline that only a model with wheel states, brake heat and an air tank can show. Each test prints the numbers it saw.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	void Settle(Rig& R, double Seconds = 3.0) { R.In.bParkingBrake = true; R.Run(Seconds); R.In.bParkingBrake = false; }
	bool Finite(const Rig& R) { return std::isfinite(R.B.Com.X) && std::isfinite(R.B.V.Size()) && std::isfinite(R.B.W.Size()) && std::isfinite(R.Veh->Output().EngineRpm); }

	/** A KrAZ rig with the slip driveline and a spec tweak. */
	void InitWith(Rig& R, const Terrain& G, const std::function<void(Spec&)>& Tweak, double X = 0.0, double Y = 0.0, double Yaw = 0.0, double CargoT = 0.0)
	{
		Spec S = MakeYakSpec(true);
		if (Tweak) Tweak(S);
		V3 Cog = YakCog(S);
		double Mass = YakMassKg();
		if (CargoT > 0.0)
		{
			Cog = (Cog * YakKerbT + YakCargoAt() * CargoT) / (YakKerbT + CargoT);
			Mass += CargoT * 1000.0;
		}
		R.Init(S, Mass, Cog, G, X, Y, Yaw);
	}

	bool AnyLocked(const Rig& R) { for (const WheelOut& W : R.Veh->Output().Wheels) if (W.bLocked) return true; return false; }
}

HTS_TEST(Rule_Wheelspin_OnIce)
{
	Terrain G = FlatGround();
	G.Mu = [](double, double) { return 0.15; };
	Rig R;
	InitWith(R, G, nullptr);
	Settle(R, 2.0);
	R.In.Throttle = 1.0;
	bool bSpun = false;
	double MaxRpm = 0.0;
	for (int I = 0; I < 120 * 6; ++I) { R.Step(); bSpun |= R.Veh->Output().bWheelspin; MaxRpm = std::max(MaxRpm, R.Veh->Output().EngineRpm); }
	const double V = R.SpeedMs();
	const double Bound = 0.15 * Gravity * 6.0 * 1.3;
	std::printf("    ice (mu 0.15), full throttle 6 s: %.1f m/s (traction limit ~%.1f), wheelspin %s, max engine rpm %.0f\n", V, 0.15 * Gravity * 6.0, bSpun ? "yes" : "no", MaxRpm);
	HTS_CHECK(Finite(R));
	HTS_CHECK(bSpun);
	HTS_CHECK(V > 0.5 && V < Bound);
	HTS_CHECK(MaxRpm < R.S.RedlineRpm + 150.0);
}

HTS_TEST(Rule_SplitMu_DiffLock)
{
	double Speed[2] = { 0, 0 };
	for (int Lock = 0; Lock < 2; ++Lock)
	{
		Terrain G = SlopedGround(0.15);
		G.Mu = [](double, double Y) { return Y < 0.0 ? 0.10 : 0.80; };       // left wheels on ice, right wheels dry
		Rig R;
		InitWith(R, G, nullptr);
		Settle(R, 2.0);
		R.In.Throttle = 1.0;
		R.In.bDiffLock = Lock == 1;
		R.In.bInterAxleLock = Lock == 1;
		// a driver who keeps the truck straight (the locked tandem pulls it towards the iced side) and eases the pedal while the wheels spin: this spec has no traction control, and the empty KrAZ
		// (60 % of 11.2 t on the tandem on 15 %) has 23.5 kN of grip at the tyres' peak against the 17.6 kN of the grade, but only about that much once they spin
		double Pedal = 1.0;
		for (int I = 0; I < 120 * 12; ++I)
		{
			R.In.Steer = Clamp(-(0.04 * R.YawDeg() + 0.15 * Rad2Deg(R.B.W.Z)), -1.0, 1.0);
			bool bSpin = false;
			for (const WheelOut& W : R.Veh->Output().Wheels) bSpin |= W.bSpinning;
			Pedal = Clamp(Pedal + (bSpin ? -1.5 : 0.8) * R.Dt, 0.3, 1.0);
			R.In.Throttle = Pedal;
			R.Step();
			if (HtsTest::Setting("trace") == "7" && I % 60 == 0)
			{
				const VehicleOut& O = R.Veh->Output();
				std::printf("    lock %d t %4.1f x %6.2f speed %5.2f yaw %6.1f gear %d rpm %5.0f drive %6.0f resist %6.0f clutch slip %5.0f tc %.2f spin %d%d%d%d%d%d loads %5.0f %5.0f %5.0f %5.0f %5.0f %5.0f\n", Lock, R.Time, R.B.Origin.X, R.SpeedMs(),
					R.YawDeg(), O.Gear, O.EngineRpm, O.DriveN, O.ResistN, O.ClutchSlipRpm, O.TractionControl, O.Wheels[0].bSpinning, O.Wheels[1].bSpinning, O.Wheels[2].bSpinning, O.Wheels[3].bSpinning, O.Wheels[4].bSpinning, O.Wheels[5].bSpinning,
					O.Wheels[0].Load, O.Wheels[1].Load, O.Wheels[2].Load, O.Wheels[3].Load, O.Wheels[4].Load, O.Wheels[5].Load);
			}
		}
		Speed[Lock] = R.B.Origin.X;       // the way up the grade (an open truck that rolls back and turns round drives downhill forward)
		HTS_CHECK(Finite(R));
	}
	std::printf("    split friction on a 15 %% climb, 12 s: open differentials %.1f m up the grade, locked %.1f m\n", Speed[0], Speed[1]);
	HTS_CHECK(Speed[1] > Speed[0] + 5.0);
	HTS_CHECK(Speed[1] > 5.0);
}

HTS_TEST(Rule_ABS_vs_Lock)
{
	double Dist[2] = { 0, 0 };
	double LockedShare[2] = { 0, 0 };
	for (int Abs = 0; Abs < 2; ++Abs)
	{
		Terrain G = FlatGround();
		G.Mu = [](double, double) { return 0.45; };
		Rig R;
		InitWith(R, G, [&](Spec& S) { S.bABS = Abs == 1; S.BrakeApplyTime = 0.2; });
		Settle(R, 2.0);
		R.In.Throttle = 1.0;
		while (R.SpeedMs() < 14.0 && R.Time < 60.0) R.Step();
		R.In.Throttle = 0.0; R.In.Brake = 1.0;
		const V3 P0 = R.B.Origin;
		const double T0 = R.Time;
		int Steps = 0, LockedSteps = 0;
		while (R.SpeedMs() > 3.0 && R.Time < T0 + 20.0) { R.Step(); ++Steps; LockedSteps += AnyLocked(R) ? 1 : 0; }
		LockedShare[Abs] = Steps > 0 ? static_cast<double>(LockedSteps) / Steps : 0.0;
		while (R.SpeedMs() > 0.3 && R.Time < T0 + 20.0) R.Step();
		Dist[Abs] = (R.B.Origin - P0).Size();
		HTS_CHECK(Finite(R));
	}
	std::printf("    full braking from 14 m/s on wet road (mu 0.45): without ABS %.1f m (a wheel locked %.0f %% of the time), with ABS %.1f m (%.0f %%)\n", Dist[0], 100 * LockedShare[0], Dist[1], 100 * LockedShare[1]);
	HTS_CHECK(LockedShare[0] > 0.15);
	HTS_CHECK(LockedShare[1] < 0.2);
	HTS_CHECK(Dist[1] < Dist[0] * 0.98);
	HTS_CHECK(Dist[1] > 14.0 * 14.0 / (2.0 * 0.45 * Gravity) * 0.8);        // not shorter than physics allows (v^2 / 2 mu g, with a margin)
}

HTS_TEST(Rule_EngineBrake_Descent)
{
	Terrain G = SlopedGround(-0.10);
	Rig R;
	InitWith(R, G, nullptr);
	Settle(R, 2.0);
	R.In.bAutomatic = false;
	R.In.ForceGear = 3;
	R.In.EngineBrakeLevel = 3;
	R.In.bAutoEngineBrake = false;
	R.Step();
	R.In.ForceGear = INT32_MIN;
	R.Run(50.0);
	const double V = R.SpeedMs() * 3.6;
	std::printf("    10 %% descent, third gear, exhaust brake at level 3, no service brake: %.1f km/h after 50 s, engine %.0f rpm\n", V, R.Veh->Output().EngineRpm);
	HTS_CHECK(Finite(R));
	HTS_CHECK(V > 5.0 && V < 45.0);
	HTS_CHECK(R.Veh->Output().EngineRpm < R.S.RedlineRpm + 100.0);
}

HTS_TEST(Rule_BrakeFade_LongDescent)
{
	Terrain G = SlopedGround(-0.10);
	Rig R;
	InitWith(R, G, nullptr, 0, 0, 0, YakCargoT);
	Settle(R, 2.0);
	R.In.bAutomatic = false;
	R.In.ForceGear = 6;                                    // too tall for the slope: the service brake has to do the work
	R.In.EngineBrakeLevel = 0;
	R.In.bAutoEngineBrake = false;
	R.Step();
	R.In.ForceGear = INT32_MIN;
	R.In.Throttle = 1.0;
	while (R.SpeedMs() < 9.0 && R.Time < 60.0) R.Step();
	R.In.Throttle = 0.0;
	// the driver holds 9 m/s with the brake pedal alone (a slow integrator, and a little of the speed error itself: with the air's first-order lag (2026-10-28) a pure integrator swung 6-12 m/s): the
	// pedal he needs shows the fade
	double Pedal = 0.25, Pedal10 = 0.0, Pedal240 = 0.0, T240 = 0.0, E240 = 1.0, Vmin = 99, Vmax = 0;
	for (int I = 0; I < 120 * 400; ++I)
	{
		R.In.Brake = Clamp(Pedal + 0.05 * (R.SpeedMs() - 9.0), 0.0, 1.0);
		R.Step();
		Pedal = Clamp(Pedal + (R.SpeedMs() - 9.0) * 0.02 / 120.0, 0.0, 1.0);
		if (I == 120 * 10) Pedal10 = Pedal;
		if (I > 120 * 20) { Vmin = std::min(Vmin, R.SpeedMs()); Vmax = std::max(Vmax, R.SpeedMs()); }
	}
	Pedal240 = Pedal; T240 = R.Veh->Output().BrakeTempMax; E240 = R.Veh->Output().BrakeEffectiveness;
	const VehicleOut& O = R.Veh->Output();
	std::printf("    laden 10 %% descent, gear 6, 9 m/s held with the service brake: pedal %.2f at 10 s, %.2f at 400 s; drums %.0f C, effectiveness %.2f, speed %.1f-%.1f m/s, air %.1f bar\n", Pedal10, Pedal240, T240, E240, Vmin, Vmax, O.AirBar);
	HTS_CHECK(Finite(R));
	HTS_CHECK(T240 > 300.0);
	HTS_CHECK(E240 < 0.85);
	HTS_CHECK(Pedal240 > Pedal10 * 1.2);                   // he has to press harder as the drums heat
	HTS_CHECK(O.AirBar > 3.0);
}

HTS_TEST(Rule_Air_Pumping)
{
	Terrain G = FlatGround();
	Rig R;
	InitWith(R, G, [](Spec& S) { S.AirCompressorBarPerSec = 0.0; });
	R.In.bAutomatic = false;
	Settle(R, 1.0);
	const double Air0 = R.Veh->Output().AirBar;
	for (int K = 0; K < 14; ++K)
	{
		R.In.Brake = 1.0; R.Run(0.5);
		R.In.Brake = 0.0; R.Run(0.5);
	}
	const double Air1 = R.Veh->Output().AirBar;
	std::printf("    14 full brake applications without the compressor: tank %.1f -> %.1f bar\n", Air0, Air1);
	HTS_CHECK(Air1 < Air0 - 3.0);
	HTS_CHECK(Air1 >= 0.0);
	// the compressor fills it again
	Rig R2;
	InitWith(R2, G, nullptr);
	R2.In.bAutomatic = false;
	R2.In.bParkingBrake = true;
	for (int K = 0; K < 14; ++K) { R2.In.Brake = 1.0; R2.Run(0.5); R2.In.Brake = 0.0; R2.Run(0.5); }
	const double Low = R2.Veh->Output().AirBar;
	R2.Run(30.0);
	HTS_CHECK(R2.Veh->Output().AirBar > Low);
}

HTS_TEST(Rule_HillStart_Assist_Stops_Rollback)
{
	// pulling away on 30 % with 8 t on board: without the assist the truck rolls back while the clutch bites; with it the service brake holds until the drive force carries the load
	double Back[2] = {};
	for (int Assist = 0; Assist < 2; ++Assist)
	{
		Terrain G = SlopedGround(0.30);
		Rig R;
		InitWith(R, G, [Assist](Spec& S) { S.bHillStartAssist = Assist != 0; }, 0.0, 0.0, 0.0, 8.0);
		Settle(R, 3.0);
		R.In.Throttle = 1.0;
		const double X0 = R.B.Origin.X;
		double MinX = X0;
		for (int I = 0; I < 120 * 8; ++I) { R.Step(); MinX = std::min(MinX, R.B.Origin.X); }
		Back[Assist] = X0 - MinX;
		HTS_CHECK(Finite(R));
		if (Assist) HTS_CHECK(R.SpeedKmh() > 1.0);
	}
	std::printf("    pulling away on 30 %% with 8 t: rolled back %.2f m without the assist, %.2f m with it\n", Back[0], Back[1]);
	HTS_CHECK(Back[1] < 0.25);
	HTS_CHECK(Back[1] < Back[0]);
}

HTS_TEST(Rule_DiffLocks_Cost_Turning)
{
	// locked differentials force the left and right wheels to turn together: in a full-lock turn the tyres scrub, so the truck turns wider (the felt cost of the locks, as in SnowRunner)
	double Radius[2] = {}, Speed[2] = {};
	for (int Lock = 0; Lock < 2; ++Lock)
	{
		Terrain G = FlatGround();
		Rig R;
		InitWith(R, G, nullptr);
		Settle(R, 2.0);
		R.In.Steer = 1.0;
		R.In.bDiffLock = R.In.bInterAxleLock = Lock != 0;
		auto Hold = [&R]() { R.In.Throttle = Clamp(0.35 + 0.4 * (3.0 - R.SpeedMs()), 0.0, 1.0); R.Step(); };
		for (int I = 0; I < 120 * 16; ++I) Hold();
		const double Yaw0 = R.YawDeg();
		double Sp = 0.0; int N = 0;
		for (int I = 0; I < 120 * 4; ++I) { Hold(); Sp += R.SpeedMs(); ++N; }
		double Dyaw = R.YawDeg() - Yaw0;
		while (Dyaw > 180) Dyaw -= 360;
		while (Dyaw < -180) Dyaw += 360;
		const double Omega = std::fabs(Deg2Rad(Dyaw)) / 4.0;
		Speed[Lock] = Sp / N;
		Radius[Lock] = Omega > 1e-3 ? Speed[Lock] / Omega : 1e9;
		HTS_CHECK(Finite(R));
	}
	std::printf("    full lock turn: open differentials %.1f m/s radius %.1f m, locked %.1f m/s radius %.1f m\n", Speed[0], Radius[0], Speed[1], Radius[1]);
	HTS_CHECK(Radius[1] > Radius[0] * 1.03);
}

HTS_TEST(Rule_TractionControl_Acts_On_Spinning_Wheels)
{
	// an empty truck pulling away on 18 % with the tyres at mu 0.5, open differentials, the pedal flat: the wheels spin; the traction control cuts the throttle (it must act, and must not make the truck slower)
	double Dist[2] = {}, Slip[2] = {}, MinTc[2] = { 1.0, 1.0 };
	for (int Tc = 0; Tc < 2; ++Tc)
	{
		Terrain G = SlopedGround(0.18);
		G.Mu = [](double, double) { return 0.5; };
		Rig R;
		InitWith(R, G, [Tc](Spec& S) { S.bTractionControl = Tc != 0; });
		Settle(R, 3.0);
		R.In.Throttle = 1.0;
		const double X0 = R.B.Origin.X;
		double SlipMax = 0.0;
		for (int I = 0; I < 120 * 12; ++I)
		{
			R.Step();
			SlipMax = std::max(SlipMax, R.Veh->Output().DrivenSlip);
			MinTc[Tc] = std::min(MinTc[Tc], R.Veh->Output().TractionControl);
		}
		Dist[Tc] = R.B.Origin.X - X0;
		Slip[Tc] = SlipMax;
		HTS_CHECK(Finite(R));
	}
	std::printf("    18 %% slope, mu 0.5, open diffs, pedal flat for 12 s: without the traction control %.1f m (wheels up to %.1f m/s over the ground), with it %.1f m (%.1f m/s, throttle cut to %.0f %%)\n", Dist[0], Slip[0], Dist[1], Slip[1], 100.0 * MinTc[1]);
	HTS_CHECK(MinTc[0] > 0.99);
	HTS_CHECK(MinTc[1] < 0.9);
	HTS_CHECK(Dist[1] > Dist[0] - 1.0);
}

HTS_TEST(Rule_Ignition_Off_Stops_The_Engine_And_The_Starter_Restarts_It)
{
	// in neutral on flat ground: ignition off, the engine runs down to a stop; ignition on, the starter brings it to the idle
	Terrain G = FlatGround();
	Rig R;
	InitWith(R, G, nullptr);
	Settle(R, 2.0);
	R.In.ForceGear = 0;
	R.Run(1.0);
	const double RpmOn = R.Veh->Output().EngineRpm;
	R.In.bIgnition = false;
	R.Run(5.0);
	const double RpmOff = R.Veh->Output().EngineRpm;
	R.In.bIgnition = true;
	R.Run(3.0);
	const double RpmRestart = R.Veh->Output().EngineRpm;
	std::printf("    neutral: idle %.0f rpm, 5 s after the ignition was cut %.0f rpm, 3 s after it was switched on %.0f rpm\n", RpmOn, RpmOff, RpmRestart);
	HTS_CHECK(RpmOn > 500.0);
	HTS_CHECK(RpmOff < 60.0);
	HTS_CHECK(RpmRestart > 500.0 && RpmRestart < 900.0);
	HTS_CHECK(Finite(R));
}

HTS_TEST(Rule_Starter_Cranks_Without_Fuel_Then_The_Engine_Catches)
{
	// the E key: from a dead engine the starter cranks it (no fuel, 1.5 s: it reaches about half the idle and stays there), then the fuel comes on and the idle governor takes it to the idle
	Terrain G = FlatGround();
	Rig R;
	InitWith(R, G, nullptr);
	Settle(R, 1.0);
	R.In.ForceGear = 0;
	R.In.bIgnition = false;
	R.Run(8.0);
	const double RpmDead = R.Veh->Output().EngineRpm;
	R.In.bStarter = true;
	R.Run(1.5);
	const double RpmCrank = R.Veh->Output().EngineRpm;
	R.In.bStarter = false;
	R.In.bIgnition = true;
	R.Run(2.0);
	const double RpmIdle = R.Veh->Output().EngineRpm;
	std::printf("    dead %.0f rpm, cranking %.0f rpm, 2 s after the fuel came on %.0f rpm\n", RpmDead, RpmCrank, RpmIdle);
	HTS_CHECK(RpmDead < 30.0);
	HTS_CHECK(RpmCrank > 150.0 && RpmCrank < 450.0);
	HTS_CHECK(RpmIdle > 500.0 && RpmIdle < 800.0);
	HTS_CHECK(Finite(R));
}

HTS_TEST(Rule_Truck_Drives_Away_After_A_Cold_Start_In_Gear)
{
	// the game: the engine is off at the level start with the gearbox already in first, E cranks it, the pedal goes down: the truck must pull away (producer's editor test 2026-10-24: it did not move)
	Terrain G = FlatGround();
	Rig R;
	InitWith(R, G, nullptr);
	R.In.bIgnition = false;
	R.In.bParkingBrake = true;
	R.Run(6.0);
	R.In.bStarter = true;
	R.Run(1.5);
	R.In.bStarter = false;
	R.In.bIgnition = true;
	R.Run(2.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	R.Run(8.0);
	std::printf("    cold start: gear %d, rpm %.0f, speed %.1f m/s after 8 s of full throttle\n", R.Veh->Output().Gear, R.Veh->Output().EngineRpm, R.SpeedMs());
	HTS_CHECK(R.SpeedMs() > 3.0);
}

HTS_TEST(Rule_BrakeHeatScale_Multiplies_The_Heat)
{
	// the same laden descent with the brakes on: the drums heat in proportion to Spec::BrakeHeatScale (the map's 1:10 vertical scale is made up for with 10 where wanted)
	double Rise[2] = {};
	for (int Hs = 0; Hs < 2; ++Hs)
	{
		Terrain G = SlopedGround(-0.08);
		Rig R;
		InitWith(R, G, [Hs](Spec& S) { S.BrakeHeatScale = Hs ? 4.0 : 1.0; }, 0.0, 0.0, 0.0, YakCargoT);
		Settle(R, 2.0);
		R.B.V = R.B.R.Fwd * 8.0;
		R.In.Brake = 0.25;
		R.In.Throttle = 0.0;
		R.Run(20.0);
		Rise[Hs] = R.Veh->Output().BrakeTempMax - 25.0;
	}
	std::printf("    brakes held 20 s on a 8 %% descent with 12.8 t: drums +%.0f C at scale 1, +%.0f C at scale 4\n", Rise[0], Rise[1]);
	HTS_CHECK(Rise[0] > 2.0);
	HTS_CHECK(Rise[1] > 3.0 * Rise[0]);
}
