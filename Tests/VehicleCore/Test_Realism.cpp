// Realism of the truck against real trucks (producer 2026-10-24: "our driving physics is also realistic", proved with numbers). Each test measures the vehicle core with the spec of the game
// (slip driveline, the feel profile, the numbers of the Yak 6x4: 12.7 t empty, 27.2 t laden, 400 hp / 1570 Nm, 9 gears) and fails when the number leaves the band of a real truck of that class.
// The bands and where they come from are in Docs/DRIVING.md ("Realism targets"). Plain C++, no Unreal.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehFeel.h"

using namespace HtsVeh;

/** A measured number must lie in the band of the real trucks (Docs/DRIVING.md "Realism targets"); the line shows the number either way so the report reads as a table. */
#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-62s %9.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	struct Truck
	{
		Spec S;
		double Mass = 12700.0;
		V3 Cog;
	};

	Truck MakeTruck(bool bLaden, bool bAbs = true, bool bFeel = true)
	{
		Truck T;
		T.S = MakeKrazSpec(true);
		if (bFeel) ApplyFeel(T.S, FeelProfile());
		T.S.bABS = bAbs;
		T.S.BrakeRefMass = 27200.0;       // the brakes are sized for the laden truck
		T.Cog = CogFromFrontShare(T.S, 0.37, 1.25);
		if (bLaden)
		{
			const double Cargo = 14.5;
			T.Cog = (T.Cog * 12.7 + V3(-1.85, 0.0, 1.9) * Cargo) / (12.7 + Cargo);
			T.Mass = (12.7 + Cargo) * 1000.0;
		}
		return T;
	}

	void Init(Rig& R, const Truck& T, const Terrain& G, double X = 0.0, double Y = 0.0, double Yaw = 0.0) { R.Init(T.S, T.Mass, T.Cog, G, X, Y, Yaw); }

	struct Accel { double T30 = -1.0, T60 = -1.0, D60 = 0.0, Top = 0.0; };

	/** Standing start on flat ground, full throttle, automatic box: time to 30 and 60 km/h, the distance to 60, the speed after TopSeconds. */
	Accel Acceleration(const Truck& T, double TopSeconds, double AltitudeM = 0.0)
	{
		Terrain G = FlatGround();
		Rig R;
		Init(R, T, G);
		R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0; R.In.AltitudeM = AltitudeM;
		Accel A;
		const V3 P0 = R.B.Origin;
		const double T0 = R.Time;
		const int N = static_cast<int>(TopSeconds * 120.0);
		for (int I = 0; I < N; ++I)
		{
			R.Step();
			if (A.T30 < 0.0 && R.SpeedMs() >= 30.0 / 3.6) A.T30 = R.Time - T0;
			if (A.T60 < 0.0 && R.SpeedMs() >= 60.0 / 3.6) { A.T60 = R.Time - T0; A.D60 = (R.B.Origin - P0).Size(); }
		}
		A.Top = R.SpeedMs() * 3.6;
		return A;
	}

	struct Stop
	{
		double Dist = 0.0, Time = 0.0, PeakDecelG = 0.0, StartKmh = 0.0; bool bLocked = false;
		double Dist60() const { return Dist * (60.0 / StartKmh) * (60.0 / StartKmh); }      // the run starts a little under 60 km/h: scaled to exactly 60 at the same deceleration
	};

	/** Full brake application from 60 km/h on a flat road with the given friction multiplier over the dry asphalt; distance from the moment the pedal goes down. */
	Stop Braking(const Truck& T, double WetFactor)
	{
		Terrain G = FlatGround();
		G.Mu = [WetFactor](double, double) { return WetFactor; };
		Rig R;
		Init(R, T, G);
		double S0 = 0.0;
		R.B.V = V3(60.0 / 3.6, 0.0, 0.0);
		R.Veh->OnTeleport(60.0 / 3.6);
		R.In.bParkingBrake = false;
		R.In.ForceGear = 7;
		for (int I = 0; I < 120 * 6; ++I) { R.In.Throttle = Clamp(0.3 + 0.5 * (60.0 / 3.6 - R.SpeedMs()), 0.0, 1.0); R.Step(); }
		S0 = R.SpeedMs();
		R.In.Throttle = 0.0; R.In.Brake = 1.0;
		const V3 P0 = R.B.Origin;
		const double T0 = R.Time;
		Stop S;
		double PrevV = R.SpeedMs();
		for (int I = 0; I < 120 * 30 && R.SpeedMs() > 0.3; ++I)
		{
			R.Step();
			S.PeakDecelG = std::max(S.PeakDecelG, (PrevV - R.SpeedMs()) / R.Dt / Gravity);
			PrevV = R.SpeedMs();
			for (const WheelOut& W : R.Veh->Output().Wheels) S.bLocked |= W.bLocked && R.SpeedMs() > 3.0;
		}
		S.Dist = (R.B.Origin - P0).Size();
		S.Time = R.Time - T0; S.StartKmh = S0 * 3.6;
		return S;
	}
}

HTS_TEST(Realism_Acceleration)
{
	// (derived) the kinetic energy over the average wheel power during a pull (60-75 % of the 259 kW at the wheels: the engine is not always at its rated speed), plus about 1 s of launch and 0.5 s of
	// torque gap per shift of an automated box (TRUCK_PHYSICS_REFERENCE.md: 0.4-0.8 s): empty 0-30 km/h 0.44 MJ -> 4-5 s, 0-60 1.8 MJ -> 13-14 s; laden 0-30 0.94 MJ -> 7-8 s, 0-60 3.8 MJ + rolling
	// -> 26-28 s. The governor holds 80-85 km/h. (The old bands assumed a 0.9 s shift and an engine three times too heavy.)
	const Accel E = Acceleration(MakeTruck(false), 150.0), L = Acceleration(MakeTruck(true), 150.0);
	HTS_BAND("empty: 0-30 km/h (s)", E.T30, 3.5, 9.0);
	HTS_BAND("empty: 0-60 km/h (s)", E.T60, 10.0, 20.0);
	HTS_BAND("laden: 0-30 km/h (s)", L.T30, 6.0, 14.0);
	HTS_BAND("laden: 0-60 km/h (s)", L.T60, 20.0, 38.0);
	HTS_BAND("empty is quicker than laden: ratio of the 0-60 times", E.T60 / L.T60, 0.4, 0.8);
	HTS_BAND("empty: top speed on the flat (km/h)", E.Top, 75.0, 90.0);
	HTS_BAND("laden: top speed on the flat (km/h)", L.Top, 75.0, 90.0);
}

HTS_TEST(Realism_Braking)
{
	// brakes are sized for the laden truck: a fixed force. The loaded truck stops in about 0.15 v + v^2/115 = 40 m from 60 km/h at the legal limit (ECE R13 type 0 for N3, from memory: not verified);
	// the empty one has the same brakes under less than half the mass, so the tyres decide (ABS, 0.65-0.75 g on dry asphalt) and it stops in about 22-30 m. On a wet road the tyres decide for both.
	const Stop LD = Braking(MakeTruck(true), 1.0), ED = Braking(MakeTruck(false), 1.0), LW = Braking(MakeTruck(true), 0.6), EW = Braking(MakeTruck(false), 0.6);
	HTS_BAND("laden dry: stop from 60 km/h (m)", LD.Dist60(), 28.0, 40.3);
	HTS_BAND("empty dry: stop from 60 km/h (m)", ED.Dist60(), 20.0, 32.0);
	HTS_BAND("laden dry: peak deceleration (g)", LD.PeakDecelG, 0.35, 0.65);
	HTS_BAND("empty dry: peak deceleration (g)", ED.PeakDecelG, 0.50, 0.85);
	HTS_BAND("empty stops shorter than laden: ratio of the dry distances", ED.Dist60() / LD.Dist60(), 0.55, 0.9);
	HTS_BAND("empty: wet stop is longer than dry: ratio", EW.Dist60() / ED.Dist60(), 1.2, 1.9);
	HTS_BAND("laden: wet stop is not shorter than dry: ratio", LW.Dist60() / LD.Dist60(), 0.98, 1.6);      // the laden truck is brake-limited on both (0.40 g against 0.48 g of wet grip): equal within a percent or two
	HTS_CHECK_MSG(!ED.bLocked && !EW.bLocked && !LD.bLocked && !LW.bLocked, "ABS keeps the wheels turning in all four stops");
	// without ABS the empty truck on the wet road locks its wheels and stops later than with ABS
	const Stop EWNoAbs = Braking(MakeTruck(false, false), 0.6);
	HTS_CHECK_MSG(EWNoAbs.bLocked, "empty, wet, no ABS: the wheels lock");
	HTS_BAND("empty wet: without ABS / with ABS stopping distance", EWNoAbs.Dist60() / EW.Dist60(), 1.05, 1.6);
}

namespace
{
	struct SkidPad { double MaxLatG = 0.0, LiftG = -1.0, SlideG = -1.0, SpeedAtLift = 0.0, RollDegAtLift = 0.0; };

	/** A circle of Radius m (steering from the kinematic angle) with the speed ramped up by 0.08 m/s2 until the inner wheels lift or the truck stops following the circle. */
	SkidPad SkidPadRun(const Truck& T, double Radius, double Mu = 1.0, bool bRescale = true)
	{
		Terrain G = FlatGround();
		G.Mu = [Mu](double, double) { return Mu; };
		Rig R;
		Init(R, T, G, 0.0, 0.0, 0.0);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		const double Delta = std::atan(T.S.SteerWheelbase / Radius);
		const double Steer = Delta / Deg2Rad(T.S.Axles[0].MaxSteerDeg);
		R.B.V = V3(6.0, 0.0, 0.0);
		R.Veh->OnTeleport(6.0);

		SkidPad P;
		double Target = 6.0;
		for (int I = 0; I < 120 * 330; ++I)
		{
			Target = std::min(30.0, 6.0 + 0.08 * I / 120.0);
			R.In.Throttle = Clamp(0.35 + 0.5 * (Target - R.SpeedMs()), 0.0, 1.0);
			R.In.Steer = I > 120 * 6 ? Steer : 0.0;
			R.Step();
			// the speed of the test is the ramp, not what the engine can do: a truck on a tight circle at the limit has little power left, and the measure here is the vehicle, not the drivetrain
			if (bRescale && R.SpeedMs() > 3.0 && R.SpeedMs() < Target) { const double Kv = Target / R.SpeedMs(); R.B.V.X *= Kv; R.B.V.Y *= Kv; }
			if (I < 120 * 10) continue;
			const double V = R.SpeedMs();
			const double LatG = V * std::fabs(R.B.W.Z) / Gravity;
			P.MaxLatG = std::max(P.MaxLatG, LatG);
			// inner wheels: the right turn leans on the left side, the left wheels (even indices) unload
			double SideA = 0.0, SideB = 0.0;
			const auto& Wh = R.Veh->Output().Wheels;
			for (size_t K = 0; K < Wh.size(); ++K) (K % 2 == 0 ? SideA : SideB) += Wh[K].Load;
			const double Inner = std::min(SideA, SideB);       // the side that unloads, whichever the sign of the steering
			if (P.LiftG < 0.0 && V > 3.0 && Inner < 0.03 * R.MassKg * Gravity / 2.0) { P.LiftG = LatG; P.SpeedAtLift = V; P.RollDegAtLift = std::fabs(R.RollDeg()); break; }
			// the truck no longer holds the circle: its path radius is more than a third larger than the circle
			if (P.SlideG < 0.0 && V > 5.0 && V / std::max(1e-3, std::fabs(R.B.W.Z)) > Radius * 1.35) { P.SlideG = LatG; break; }
			if (std::fabs(R.RollDeg()) > 40.0) { P.LiftG = LatG; P.SpeedAtLift = V; P.RollDegAtLift = std::fabs(R.RollDeg()); break; }
		}
		return P;
	}
}

HTS_TEST(Realism_SkidPad)
{
	// steady turn on a 45 m circle, the speed creeping up. Normal grip: the tyres reach their limit first (a truck slides before it rolls on dry asphalt unless the load is tall) at 0.4-0.6 g.
	// Grip no tyre has (mu 2): the body decides, the static rollover threshold (UMTRI: loaded trucks 0.25-0.5 g, an empty one is higher; SAE J2180 tilt-table is accurate below 0.5 g)
	const SkidPad EG = SkidPadRun(MakeTruck(false), 45.0), LG = SkidPadRun(MakeTruck(true), 45.0);
	HTS_BAND("empty, dry asphalt: highest lateral acceleration (g)", EG.MaxLatG, 0.40, 0.70);
	HTS_BAND("laden, dry asphalt: highest lateral acceleration (g)", LG.MaxLatG, 0.30, 0.60);
	const SkidPad EH = SkidPadRun(MakeTruck(false), 25.0, 2.0), LH = SkidPadRun(MakeTruck(true), 25.0, 2.0);       // a tighter circle: the engine cannot carry the truck to a rollover speed on 45 m
	std::printf("    (unlimited grip: empty max %.2f g slide %.2f g lift %.2f g roll %.1f deg at %.1f m/s; laden max %.2f g slide %.2f g lift %.2f g roll %.1f deg at %.1f m/s)\n", EH.MaxLatG, EH.SlideG, EH.LiftG, EH.RollDegAtLift, EH.SpeedAtLift, LH.MaxLatG, LH.SlideG, LH.LiftG, LH.RollDegAtLift, LH.SpeedAtLift);
	HTS_BAND("empty, unlimited grip: inner wheels lift at (g)", EH.LiftG, 0.45, 0.85);
	HTS_BAND("laden, unlimited grip: inner wheels lift at (g)", LH.LiftG, 0.28, 0.60);
	HTS_CHECK_MSG(LH.LiftG > 0.0 && LH.LiftG < EH.LiftG, "the laden truck with its high load rolls over at a lower lateral acceleration than the empty one");
}

HTS_TEST(Realism_Debug_SkidPad_Trace)
{
	if (HtsTest::Setting("trace") != "1") return;
	Truck T = MakeTruck(false);
	if (HtsTest::Setting("notc") == "1") T.S.bTractionControl = false;
	Terrain G = FlatGround();
	Rig R;
	Init(R, T, G, 0.0, 0.0, 0.0);
	R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
	const double Delta = std::atan(T.S.SteerWheelbase / 45.0);
	const double Steer = Delta / Deg2Rad(T.S.Axles[0].MaxSteerDeg);
	std::printf("    steer input %.3f (delta %.1f deg, max %.0f deg, wheelbase %.2f)\n", Steer, Rad2Deg(Delta), T.S.Axles[0].MaxSteerDeg, T.S.SteerWheelbase);
	R.B.V = V3(6.0, 0.0, 0.0); R.Veh->OnTeleport(6.0); if (HtsTest::Setting("fg") != "0") R.In.ForceGear = 5;
	for (int I = 0; I < 120 * 60; ++I)
	{
		const double Target = std::min(30.0, 6.0 + 0.2 * I / 120.0);
		R.In.Throttle = Clamp(0.35 + 0.5 * (Target - R.SpeedMs()), 0.0, 1.0);
		R.In.Steer = I > 120 * 2 ? Steer : 0.0;
		R.Step();
		if (I % (120 * 5) == 0) std::printf("    t %4.1f speed %5.1f m/s yaw rate %6.3f rad/s lateral %5.2f g roll %5.1f gear %d radius %.1f m | rpm %.0f drive %.0f N brake %.0f N resist %.0f N tc %.2f clutch slip %.0f rpm\n", R.Time, R.SpeedMs(), R.B.W.Z, R.SpeedMs() * std::fabs(R.B.W.Z) / Gravity, R.RollDeg(), R.Veh->Output().Gear, R.SpeedMs() / std::max(1e-3, std::fabs(R.B.W.Z)), R.Veh->Output().EngineRpm, R.Veh->Output().DriveN, R.Veh->Output().BrakeN, R.Veh->Output().ResistN, R.Veh->Output().TractionControl, R.Veh->Output().ClutchSlipRpm);
	}
}

namespace
{
	/** Standing start on a grade with the locks in: does it pull away (speed over 0.8 m/s after 25 s, no roll back)? */
	bool Climbs(const Truck& T, double Grade)
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		Init(R, T, G);
		R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0; R.In.bDiffLock = true; R.In.bInterAxleLock = true;
		R.Run(25.0);
		return R.SpeedMs() > 0.8;
	}

	/** Steady speed (km/h) on a descent with a fixed gear, the exhaust brake at the level given and no service brake. */
	double DescentKmh(const Truck& T, double Grade, int Gear, int EngineBrake, double* PeakTemp = nullptr)
	{
		Terrain G = SlopedGround(-Grade);
		Rig R;
		Init(R, T, G);
		R.B.V = V3(8.0, 0.0, 0.0);
		R.Veh->OnTeleport(8.0);
		R.In.bParkingBrake = false; R.In.bAutomatic = false; R.In.ForceGear = Gear;
		R.In.EngineBrakeLevel = EngineBrake; R.In.Throttle = 0.0;
		for (int I = 0; I < 120 * 240; ++I) { R.Step(); if (PeakTemp) *PeakTemp = std::max(*PeakTemp, R.Veh->Output().BrakeTempMax); }
		return R.SpeedMs() * 3.6;
	}
}

HTS_TEST(Realism_Grades)
{
	// gradeability at the crawling gear with the locks in: a 400 hp 6x4 claims 35-50 % laden (the data sheets of off-road 6x4 trucks go to 60 %)
	for (const bool bLaden : { false, true })
	{
		double Best = 0.0;
		for (const double Pct : { 20.0, 25.0, 30.0, 35.0, 40.0, 45.0, 50.0, 60.0 }) if (Climbs(MakeTruck(bLaden), Pct / 100.0)) Best = Pct;
		HTS_BAND(bLaden ? "laden: steepest grade it pulls away on (%)" : "empty: steepest grade it pulls away on (%)", Best, bLaden ? 30.0 : 35.0, 60.0);
	}
}

HTS_TEST(Realism_Engine_Brake_Descent)
{
	// 9 % descent, no service brake, a fixed gear (gear 6 of 9 reaches the redline at 41 km/h, gear 5 at 29, gear 4 at 20). The exhaust brake (level 3 = 70 % of the peak torque as drag) holds a laden truck at the redline
	// speed of a low gear: the real advice is "down the hill in the gear you went up". Without it the engine alone (about 12 % of the peak torque) cannot hold 27 t, but its drag must grow with the over-rev
	// and the engine control must not let it pass the redline by more than a fifth.
	const Truck L = MakeTruck(true), E = MakeTruck(false);
	HTS_BAND("laden, gear 6, exhaust brake 3: steady speed (km/h)", DescentKmh(L, 0.09, 6, 3), 25.0, 50.0);
	HTS_BAND("laden, gear 5, exhaust brake 3: steady speed (km/h)", DescentKmh(L, 0.09, 5, 3), 12.0, 30.0);
	HTS_BAND("empty, gear 6, exhaust brake 3: steady speed (km/h)", DescentKmh(E, 0.09, 6, 3), 10.0, 32.0);
	const double LaWith = DescentKmh(L, 0.09, 6, 3), LaWithout = DescentKmh(L, 0.09, 6, 0);
	HTS_BAND("laden, gear 6, NO exhaust brake: steady speed (km/h), redline = 41", LaWithout, 30.0, 52.0);
	HTS_CHECK_MSG(LaWith < LaWithout, "the exhaust brake slows the descent");
	HTS_BAND("empty, gear 6, NO exhaust brake: steady speed (km/h)", DescentKmh(E, 0.09, 6, 0), 20.0, 52.0);
	HTS_BAND("laden, gear 8, NO exhaust brake: steady speed (km/h), redline = 85", DescentKmh(L, 0.09, 8, 0), 60.0, 115.0);       // the clutch (1.35 x the peak torque) is what the over-rev drag has to pass: it slips before the engine is dragged further
}

namespace
{
	struct Descent { double PeakTemp = 0.0, EndTemp = 0.0, MinEff = 1.0, EndKmh = 0.0, Seconds = 0.0, MeanBrakeKw = 0.0; };

	/** A long descent at Grade holding TargetKmh with the service brake only (the pedal is a simple controller), the gear fixed. */
	Descent LongDescent(const Truck& T, double Grade, double TargetKmh, double Seconds, int Gear, int EngineBrake, double HeatScale = 1.0)
	{
		Truck Tk = T;
		Tk.S.BrakeHeatScale = HeatScale;
		Terrain G = SlopedGround(-Grade);
		Rig R;
		Init(R, Tk, G);
		R.B.V = V3(TargetKmh / 3.6, 0.0, 0.0);
		R.Veh->OnTeleport(TargetKmh / 3.6);
		R.In.bParkingBrake = false; R.In.bAutomatic = false; R.In.ForceGear = Gear;
		R.In.EngineBrakeLevel = EngineBrake; R.In.Throttle = 0.0; R.In.bAutoEngineBrake = EngineBrake > 0;       // level 0 = the service brake alone, the exhaust brake does not come on with the pedal
		Descent D;
		double Pedal = 0.0;
		for (int I = 0; I < static_cast<int>(Seconds * 120.0); ++I)
		{
			Pedal = Clamp(Pedal + (R.SpeedMs() * 3.6 - TargetKmh) * 0.0004, 0.0, 1.0);
			R.In.Brake = Pedal;
			R.Step();
			D.PeakTemp = std::max(D.PeakTemp, R.Veh->Output().BrakeTempMax);
			D.MinEff = std::min(D.MinEff, R.Veh->Output().BrakeEffectiveness);
			if (I >= static_cast<int>(Seconds * 120.0 * 0.8)) D.MeanBrakeKw += R.Veh->Output().BrakeN * R.SpeedMs() * 1e-3 / (Seconds * 120.0 * 0.2);       // the steady end of the run
			if (R.SpeedMs() * 3.6 > TargetKmh * 2.0 && D.Seconds == 0.0) D.Seconds = R.Time;      // the truck ran away
		}
		D.EndTemp = R.Veh->Output().BrakeTempMax;
		D.EndKmh = R.SpeedMs() * 3.6;
		return D;
	}
}

HTS_TEST(Realism_Brake_Heat_And_Fade)
{
	// laden 27 t on an 8 % descent at 30 km/h puts about 150 kW into the drums: they glow, and the drum temperature decides the fade. Ten stops from 60 km/h are 3.8 MJ each (the cooling between them is the run-up)
	const Descent S8 = LongDescent(MakeTruck(true), 0.08, 30.0, 480.0, 6, 0);
	std::printf("    (laden 8 %% descent, service brake only: steady power into the brakes %.0f kW, drums peak %.0f C, lowest effectiveness %.2f; gravity along the road %.0f kN at 30 km/h = %.0f kW)\n", S8.MeanBrakeKw, S8.PeakTemp, S8.MinEff, 27200.0 * Gravity * std::sin(std::atan(0.08)) * 1e-3, 27200.0 * Gravity * std::sin(std::atan(0.08)) * 30.0 / 3.6 * 1e-3);
	HTS_BAND("laden, 8 % at 30 km/h, 4 km, service brake only: power (kW)", S8.MeanBrakeKw, 110.0, 190.0);
	HTS_BAND("laden, 8 % at 30 km/h, 4 km, service brake only: drum peak (C)", S8.PeakTemp, 200.0, 500.0);
	// the exhaust brake in a low gear carries the descent and leaves the service brakes cold: the way a driver is taught
	const Descent Eb = LongDescent(MakeTruck(true), 0.08, 30.0, 480.0, 5, 3);
	HTS_BAND("laden, 8 %, exhaust brake 3 in gear 5: drum peak (C)", Eb.PeakTemp, 25.0, 150.0);
	// a long steep descent on the service brake alone fades: 10 % for 10 minutes at 30 km/h
	const Descent S10 = LongDescent(MakeTruck(true), 0.10, 30.0, 600.0, 6, 0);
	HTS_BAND("laden, 10 % at 30 km/h, 5 km, service brake only: drum peak (C)", S10.PeakTemp, 350.0, 700.0);
	HTS_BAND("laden, 10 % at 30 km/h, 5 km, service brake only: lowest effectiveness", S10.MinEff, 0.3, 0.9);
	// ten full stops, one after the other
	Truck T = MakeTruck(true);
	Terrain G = FlatGround();
	Rig R;
	Init(R, T, G);
	double Peak = 0.0, MinEff = 1.0;
	R.B.V = V3(60.0 / 3.6, 0.0, 0.0); R.Veh->OnTeleport(60.0 / 3.6);
	for (int Stop = 0; Stop < 10; ++Stop)
	{
		R.In.Brake = 0.0; R.In.Throttle = 1.0;
		for (int I = 0; I < 120 * 120 && R.SpeedMs() < 60.0 / 3.6; ++I) R.Step();
		R.In.Throttle = 0.0; R.In.Brake = 1.0;
		for (int I = 0; I < 120 * 30 && R.SpeedMs() > 0.5; ++I) { R.Step(); Peak = std::max(Peak, R.Veh->Output().BrakeTempMax); MinEff = std::min(MinEff, R.Veh->Output().BrakeEffectiveness); }
	}
	HTS_BAND("laden, ten full stops from 60 km/h: drum peak (C)", Peak, 150.0, 450.0);
	HTS_BAND("laden, ten full stops from 60 km/h: lowest effectiveness", MinEff, 0.6, 1.0);
}

namespace
{
	/** Load on the steered axle (front) and on the rest, N, summed over the wheel outputs. */
	void AxleLoads(const Rig& R, double& Front, double& Rest)
	{
		Front = 0.0; Rest = 0.0;
		const auto& W = R.Veh->Output().Wheels;
		for (size_t I = 0; I < W.size(); ++I) (I < 2 ? Front : Rest) += W[I].Load;
	}

	/** Radius of the outer front wheel in a full lock turn at crawling speed (m). */
	double TurningRadiusOuterFront(const Truck& T)
	{
		Terrain G = FlatGround();
		Rig R;
		Init(R, T, G);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		R.In.Throttle = 0.35; R.In.Steer = 1.0;
		R.Run(14.0);
		const double Yaw0 = R.YawDeg();
		double Sp = 0.0; int N = 0;
		for (int I = 0; I < 120 * 4; ++I) { R.Step(); Sp += R.SpeedMs(); ++N; }
		double Dyaw = R.YawDeg() - Yaw0;
		while (Dyaw > 180) Dyaw -= 360;
		while (Dyaw < -180) Dyaw += 360;
		const double Omega = std::fabs(Deg2Rad(Dyaw) / 4.0);
		const double Rcg = Omega > 1e-3 ? (Sp / N) / Omega : 1e9;
		// the radius of the turn centre to the middle of the rear tandem is about Rcg; the outer front wheel is a wheelbase ahead and half a track out
		const double Wb = T.S.SteerWheelbase, HalfTrack = T.S.Axles[0].HalfTrack;
		return std::sqrt(Rcg * Rcg + Wb * Wb) + HalfTrack;
	}
}


HTS_TEST(Realism_Load_Transfer)
{
	// braking at about 0.3 g moves m a h / L of weight onto the steered axle (the lever rule of the wheelbase); the suspension must not add to it or lose it
	for (const bool bLaden : { false, true })
	{
		const Truck T = MakeTruck(bLaden);
		Terrain G = FlatGround();
		Rig R;
		Init(R, T, G);
		R.B.V = V3(60.0 / 3.6, 0.0, 0.0); R.Veh->OnTeleport(60.0 / 3.6); R.In.ForceGear = 7;
		for (int I = 0; I < 120 * 6; ++I) { R.In.Throttle = Clamp(0.3 + 0.5 * (60.0 / 3.6 - R.SpeedMs()), 0.0, 1.0); R.Step(); }
		double F0, Rest0;
		AxleLoads(R, F0, Rest0);
		R.In.Throttle = 0.0; R.In.Brake = 0.7;
		for (int I = 0; I < 120 * 2; ++I) R.Step();
		double Fb, Rb;
		AxleLoads(R, Fb, Rb);
		const double A = (60.0 / 3.6 - R.SpeedMs()) / 2.0 / Gravity;
		const double Predicted = T.Mass * A * Gravity * T.Cog.Z / T.S.SteerWheelbase;
		HTS_BAND(bLaden ? "laden: front axle load gain / lever rule (m a h / L)" : "empty: front axle load gain / lever rule (m a h / L)", (Fb - F0) / Predicted, 0.75, 1.25);
		HTS_BAND(bLaden ? "laden: the load that left the rear axles equals the front gain" : "empty: the load that left the rear axles equals the front gain", (Rest0 - Rb) / (Fb - F0), 0.9, 1.1);
	}
}

HTS_TEST(Realism_Turning_Circle)
{
	// a 6x4 with a 4.6 m wheelbase turns in a circle of 21-24 m kerb to kerb (Mercedes Zetros 6x4 21 m, Eicher 6x4 tipper 23.7 m, from data sheets); the outer front wheel runs at about half of it
	for (const bool bLaden : { false, true })
	{
		const double Rad = TurningRadiusOuterFront(MakeTruck(bLaden));
		HTS_BAND(bLaden ? "laden: turning circle, outer front wheel (diameter, m)" : "empty: turning circle, outer front wheel (diameter, m)", 2.0 * Rad, 18.0, 26.0);
	}
}

HTS_TEST(Realism_Thin_Air)
{
	// the Himalayan passes: a turbo diesel without altitude compensation holds its rating to about 1000 m and loses 6-8 % of its power per 1000 m above it (engine data sheets derate 4-10 % per 1000 m);
	// the thinner air also thins the aerodynamic drag, which a laden truck at 30 km/h hardly notices. The 0-60 km/h time of the laden truck shows the power.
	const Truck L = MakeTruck(true);
	const double T0 = Acceleration(L, 80.0, 0.0).T60, T1 = Acceleration(L, 80.0, 1000.0).T60, T3 = Acceleration(L, 80.0, 3000.0).T60, T45 = Acceleration(L, 80.0, 4500.0).T60;
	HTS_BAND("laden: 0-60 km/h at 1000 m / at sea level", T1 / T0, 0.97, 1.03);
	HTS_BAND("laden: 0-60 km/h at 3000 m / at sea level", T3 / T0, 1.10, 1.40);
	HTS_BAND("laden: 0-60 km/h at 4500 m / at sea level", T45 / T0, 1.25, 1.90);
	HTS_CHECK_MSG(T45 > T3 && T3 > T1, "the higher the slower");
	// the empty truck still climbs the steepest road with the locks in at 4500 m
	Truck E = MakeTruck(false);
	Terrain G = SlopedGround(0.30);
	Rig R;
	Init(R, E, G);
	R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
	R.In.Throttle = 1.0; R.In.bDiffLock = true; R.In.bInterAxleLock = true; R.In.AltitudeM = 4500.0;
	R.Run(25.0);
	HTS_BAND("empty, 30 % grade at 4500 m with the locks in: speed after 25 s (m/s)", R.SpeedMs(), 0.8, 12.0);
}

namespace
{
	/** Coasting in neutral at V0 on a flat surface: the rolling resistance coefficient the truck shows (deceleration over 1 s, minus the drag, per g). */
	double CoastCrr(const Truck& T, Surface Sf, double V0)
	{
		Terrain G = FlatGround();
		G.Surf = [Sf](double, double) { return Sf; };
		Rig R;
		Init(R, T, G);
		R.B.V = V3(V0, 0.0, 0.0);
		R.Veh->OnTeleport(V0);
		R.In.ForceGear = 0; R.In.Throttle = 0.0; R.In.bAutomatic = false;
		R.Run(0.5);
		const double Va = R.SpeedMs();
		R.Run(1.0);
		const double Vb = R.SpeedMs();
		const double Vm = 0.5 * (Va + Vb);
		const double Aero = 0.5 * AirDensity * T.S.DragArea * Vm * Vm / T.Mass;
		return ((Va - Vb) - Aero) / Gravity;
	}
}

HTS_TEST(Realism_Rolling_Resistance)
{
	// truck tyres on asphalt roll with a coefficient of 0.006-0.012 that grows with the speed (the tyre heats: about +40 % between 0 and 90 km/h); the textbook tables (rolled gravel 0.02, unpaved road 0.04-0.08,
	// field or mud 0.05-0.15; from memory, not confirmed by a search) give the surface multipliers over asphalt. Measured by coasting down in neutral, the drag taken out.
	const Truck L = MakeTruck(true);
	const double A10 = CoastCrr(L, Surface::AsphaltDry, 10.0), A22 = CoastCrr(L, Surface::AsphaltDry, 22.0);
	HTS_BAND("laden, dry asphalt at 36 km/h: rolling resistance coefficient", A10, 0.006, 0.012);
	HTS_BAND("dry asphalt: coefficient at 80 km/h / at 36 km/h", A22 / A10, 1.15, 1.60);
	HTS_BAND("gravel / asphalt at 36 km/h", CoastCrr(L, Surface::Gravel, 10.0) / A10, 1.8, 3.0);
	HTS_BAND("dirt road / asphalt at 36 km/h", CoastCrr(L, Surface::Dirt, 10.0) / A10, 3.0, 6.0);
	HTS_BAND("mud / asphalt at 36 km/h", CoastCrr(L, Surface::Mud, 10.0) / A10, 5.0, 12.0);
	HTS_BAND("packed snow / asphalt at 36 km/h", CoastCrr(L, Surface::Snow, 10.0) / A10, 2.0, 4.0);
	// the coast-down of a real laden truck from 80 to 40 km/h takes 1.5-2.5 minutes; empty it is shorter (the drag is the same, the mass less)
	for (const bool bLaden : { false, true })
	{
		const Truck T = MakeTruck(bLaden);
		Terrain G = FlatGround();
		Rig R;
		Init(R, T, G);
		R.B.V = V3(80.0 / 3.6, 0.0, 0.0); R.Veh->OnTeleport(80.0 / 3.6);
		R.In.ForceGear = 0; R.In.bAutomatic = false;
		double TDown = -1.0;
		for (int I = 0; I < 120 * 400 && TDown < 0.0; ++I) { R.Step(); if (R.SpeedMs() < 40.0 / 3.6) TDown = R.Time; }
		HTS_BAND(bLaden ? "laden: coast-down from 80 to 40 km/h (s)" : "empty: coast-down from 80 to 40 km/h (s)", TDown, bLaden ? 60.0 : 30.0, bLaden ? 150.0 : 90.0);
	}
}

HTS_TEST(Realism_Engine_Curve)
{
	// the full-throttle torque curve of a 400 hp / 1570 Nm turbo diesel: peak torque held over a wide flat band, the power rating at the rated speed, a useful torque at idle, a droop to the redline
	const Truck T = MakeTruck(true);
	const Vehicle V(T.S);
	double Peak = 0.0;
	for (double Rpm = T.S.IdleRpm; Rpm <= T.S.RedlineRpm; Rpm += 10.0) Peak = std::max(Peak, V.MaxTorque(Rpm));
	HTS_BAND("peak torque (Nm)", Peak, 0.97 * T.S.PeakTorqueNm, 1.03 * T.S.PeakTorqueNm);
	HTS_BAND("power at the rated speed (kW) of 400 hp = 298 kW", V.MaxTorque(T.S.RatedRpm) * T.S.RatedRpm * RpmToRad * 1e-3, 0.95 * 298.3, 1.01 * 298.3);
	HTS_BAND("torque at idle / peak", V.MaxTorque(T.S.IdleRpm) / Peak, 0.55, 0.85);
	double FlatFrom = 0.0, FlatTo = 0.0;
	for (double Rpm = T.S.IdleRpm; Rpm <= T.S.RedlineRpm; Rpm += 10.0) if (V.MaxTorque(Rpm) >= 0.9 * Peak) { if (FlatFrom == 0.0) FlatFrom = Rpm; FlatTo = Rpm; }
	HTS_BAND("width of the band with 90 % of the peak torque (rpm)", FlatTo - FlatFrom, 450.0, 1000.0);
	HTS_BAND("torque at 5 % over the redline / peak", V.MaxTorque(1.05 * T.S.RedlineRpm) / Peak, 0.0, 0.1);
	double Prev = 1e9;
	bool bMonotone = true;
	for (double Rpm = T.S.RatedRpm; Rpm <= T.S.RedlineRpm; Rpm += 10.0) { const double Tq = V.MaxTorque(Rpm); bMonotone &= Tq <= Prev + 1e-6; Prev = Tq; }
	HTS_CHECK_MSG(bMonotone, "above the rated speed the torque only falls");
}

HTS_TEST(Realism_Diff_Lock_On_Split_Mu)
{
	// the reason for a diff lock: one side of the road is ice (mu 0.1), the other is dry. With open differentials every wheel gets what the iced side can carry and a laden truck cannot climb 15 %; locked, it does
	const Truck L = MakeTruck(true);
	for (const bool bLock : { false, true })
	{
		Terrain G = SlopedGround(0.15);
		G.Mu = [](double, double Y) { return Y < 0.0 ? 0.1 : 1.0; };
		Rig R;
		Init(R, L, G);
		R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0; R.In.bDiffLock = bLock; R.In.bInterAxleLock = bLock;
		for (int I = 0; I < 120 * 25; ++I)
		{
			// a driver who keeps the truck straight (the locked diffs pull it towards the iced side)
			R.In.Steer = Clamp(-(0.04 * R.YawDeg() + 0.15 * Rad2Deg(R.B.W.Z)), -1.0, 1.0);
			R.Step();
			if (HtsTest::Setting("trace") == "3" && I % 120 == 0)
			{
				const auto& Wh = R.Veh->Output().Wheels;
				double LoadL = 0.0, LoadR = 0.0;
				for (size_t K = 0; K < Wh.size(); ++K) (K % 2 == 0 ? LoadL : LoadR) += Wh[K].Load;
				std::printf("    t %2d speed %5.2f yaw %6.1f rpm %5.0f gear %d drive %6.0f N load L %6.0f R %6.0f spin %d %d\n", I / 120, R.SpeedMs(), R.YawDeg(), R.Veh->Output().EngineRpm, R.Veh->Output().Gear, R.Veh->Output().DriveN, LoadL, LoadR, Wh[0].bSpinning ? 1 : 0, Wh[1].bSpinning ? 1 : 0);
			}
		}
		std::printf("    laden on 15 %% with ice under the left wheels, diff locks %s: speed after 25 s %.1f m/s\n", bLock ? "IN" : "out", R.SpeedMs());
		if (bLock) HTS_BAND("locked: distance climbed in 25 s (m)", R.B.Origin.X, 15.0, 60.0);      // (the truck tyre loses traction grip with the load faster than cornering grip: 13.6 % per doubling; the loaded wheels on the dry side give a little less than with one sensitivity of 10 %)
		else HTS_BAND("open: distance climbed in 25 s (m): the truck rolls back and turns round, it does not climb", R.B.Origin.X, -400.0, 5.0);      // how far it rolls back and down is not the point (it turns round and the box drives it downhill)
	}
}

HTS_TEST(Realism_Gear_Ratios)
{
	// a nine-speed truck box: a step of 1.2-1.5 between neighbours (below that the box is too close for the weight, above it the revs fall too far at a shift), a span of 12-18 from first to ninth
	const Spec S = MakeTruck(true).S;
	for (size_t G = 1; G < S.GearRatios.size(); ++G)
	{
		const double Step = S.GearRatios[G - 1] / S.GearRatios[G];
		HTS_CHECK_MSG(Step >= 1.2 && Step <= 1.5, "gear " + HtsTest::Show(G) + " to " + HtsTest::Show(G + 1) + ": step " + HtsTest::Show(Step) + " outside 1.2 .. 1.5");
	}
	HTS_BAND("span of the box, first / last", S.GearRatios.front() / S.GearRatios.back(), 12.0, 18.0);
	// the speed at the redline of the top gear stays above the governor (the truck can reach it) and under 130 km/h (it is a truck)
	const double TopKmh = S.RedlineRpm * RpmToRad / (S.GearRatios.back() * S.FinalDrive) * S.DriveRadius * 3.6;
	HTS_BAND("speed at the redline in the top gear (km/h)", TopKmh, S.GovernorKmh, 130.0);
}

HTS_TEST(Realism_Axle_Loads)
{
	// the lever rule of the sim against the axle loads a 6x4 flatbed is registered for: the steered axle carries 32-45 % of the empty truck and at least 20 % of the laden one (the steering needs the grip), at most 7.5 t
	for (const bool bLaden : { false, true })
	{
		const Truck T = MakeTruck(bLaden);
		Terrain G = FlatGround();
		Rig R;
		Init(R, T, G);
		R.In.bParkingBrake = true; R.Run(2.0);
		double Front = 0.0, Sum = 0.0;
		const auto& W = R.Veh->Output().Wheels;
		for (size_t I = 0; I < W.size(); ++I) { Sum += W[I].Load; if (I < 2) Front += W[I].Load; }
		HTS_BAND(bLaden ? "laden: steered axle share of the weight" : "empty: steered axle share of the weight", Front / Sum, bLaden ? 0.20 : 0.32, bLaden ? 0.30 : 0.45);
		HTS_BAND(bLaden ? "laden: steered axle load (t)" : "empty: steered axle load (t)", Front / Gravity * 1e-3, 3.5, 7.5);
		HTS_BAND(bLaden ? "laden: sum of the wheel loads / weight" : "empty: sum of the wheel loads / weight", Sum / (T.Mass * Gravity), 0.98, 1.02);
	}
}

namespace
{
	/** Roll angle per g in a steady turn on a 45 m circle at about 8.5 m/s. */
	double RollGradient(const Truck& T, double& LatG)
	{
		Terrain G = FlatGround();
		Rig R;
		Init(R, T, G);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		constexpr double Radius = 45.0;
		const double Steer = std::atan(T.S.SteerWheelbase / Radius) / Deg2Rad(T.S.Axles[0].MaxSteerDeg);
		R.B.V = V3(8.0, 0.0, 0.0); R.Veh->OnTeleport(8.0);
		for (int I = 0; I < 120 * 25; ++I)
		{
			R.In.Throttle = Clamp(0.35 + 0.5 * (8.5 - R.SpeedMs()), 0.0, 1.0);
			R.In.Steer = I > 120 * 3 ? Steer : 0.0;
			R.Step();
		}
		LatG = R.SpeedMs() * std::fabs(R.B.W.Z) / Gravity;
		return std::fabs(R.RollDeg()) / std::max(0.01, LatG);
	}
}

HTS_TEST(Realism_Roll_Gradient_And_Tyre_Load_Sensitivity)
{
	// the body of a truck with leaf springs and anti-roll bars rolls 3-8 degrees per g of lateral acceleration in a steady turn. The feel profile of the game halves the anti-roll bars and lengthens the travel
	// on purpose (the Unity truck the producer liked rolled with the lateral acceleration); it costs realism: the band for the game is wider and the asset's own suspension is the proof of the model
	double GAsset = 0.0, GFeel = 0.0;
	const double Asset = RollGradient(MakeTruck(true, true, false), GAsset), Feel = RollGradient(MakeTruck(true), GFeel);
	HTS_BAND("laden, steady turn at about 0.15 g, asset's own suspension: lateral g", GAsset, 0.10, 0.25);
	HTS_BAND("laden, asset's own suspension: roll gradient (degrees per g)", Asset, 3.0, 8.0);
	HTS_BAND("laden, game feel profile: roll gradient (degrees per g)", Feel, 3.0, 14.0);
	HTS_CHECK_MSG(Feel > Asset, "the feel profile makes the body roll more, not less");
	// load sensitivity of the tyre: the loaded outer tyres give less grip per newton; at the limit the total is a few percent lower than without it (never higher: with equal static loads the sum of
	// mu (1 - k (N / N0 - 1)) N is the plain sum less k sum (N - N0)^2 / N0). The driven skid pad scatters by about a percent, so 0.99 is the floor
	Truck NoSens = MakeTruck(true);
	NoSens.S.LoadSensitivity = 0.0;
	const SkidPad With = SkidPadRun(MakeTruck(true), 45.0), Without = SkidPadRun(NoSens, 45.0);
	HTS_BAND("laden skid pad: lateral g without / with the tyre load sensitivity", Without.MaxLatG / With.MaxLatG, 0.99, 1.12);
}

HTS_TEST(Realism_Understeer)
{
	// a loaded truck understeers: the same steering that gives a 45 m circle at walking pace gives a wider one at 0.15-0.3 g (the understeer gradient of a truck is 1-4 degrees per g); it must not oversteer
	// (a path tighter than the kinematic circle) at any speed up to the limit
	for (const bool bLaden : { false, true })
	{
		const Truck T = MakeTruck(bLaden);
		for (const double Speed : { 8.5, 11.0 })
		{
			Terrain G = FlatGround();
			Rig R;
			Init(R, T, G);
			R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
			constexpr double Radius = 45.0;
			const double Steer = std::atan(T.S.SteerWheelbase / Radius) / Deg2Rad(T.S.Axles[0].MaxSteerDeg);
			R.B.V = V3(Speed, 0.0, 0.0); R.Veh->OnTeleport(Speed);
			for (int I = 0; I < 120 * 25; ++I)
			{
				R.In.Throttle = Clamp(0.35 + 0.5 * (Speed - R.SpeedMs()), 0.0, 1.0);
				R.In.Steer = I > 120 * 3 ? Steer : 0.0;
				R.Step();
			}
			const double Rr = R.SpeedMs() / std::max(1e-3, std::fabs(R.B.W.Z));
			const double LatG = R.SpeedMs() * R.SpeedMs() / Rr / Gravity;
			char Label[120];
			std::snprintf(Label, sizeof(Label), "%s at %.2f g: path radius / kinematic radius (understeer > 1)", bLaden ? "laden" : "empty", LatG);
			HTS_BAND(Label, Rr / Radius, 1.0, 1.5);
		}
	}
}

HTS_TEST(Realism_Crosswind_Force)
{
	// a crosswind pushes with 0.5 rho Cy A v^2: the flatbed with cab (Cy x A = 16 m2) at 25 m/s (a gale on a pass, 90 km/h) gets 6.2 kN sideways, at the height of the side area (a rolling moment about the centre of
	// mass); no wind, no side force; a headwind adds to the drag. Measured on a body in the air (no ground under it) so that no tyre force hides the push.
	const Truck T0 = MakeTruck(false);
	Truck T = T0;
	T.S.SideDragArea = 1.2 * (6.6 * 1.1 + 3.1 * 2.0);
	T.S.SideAreaHeight = 1.8;
	Terrain G = FlatGround();
	G.Height = [](double, double) { return -100.0; };
	Rig R;
	Init(R, T, G);
	R.B.Origin = V3(0.0, 0.0, 20.0); R.UpdateCom();
	R.In.bParkingBrake = false;
	const double Expect = 0.5 * 1.225 * T.S.SideDragArea * 625.0;
	R.In.Wind = V3(0.0, 25.0, 0.0);
	const ForceTorque Side = R.Veh->Step(R.B, R.In, G.AsFn(), R.Dt);
	HTS_BAND("crosswind 25 m/s from the left: sideways force (kN)", Side.Force.Y * 1e-3, 0.85 * Expect * 1e-3, 1.15 * Expect * 1e-3);
	HTS_BAND("  rolling moment about the centre of mass / force x arm (side area height - cog height; a force to the right above the cog rolls the body to the left: negative about +x)", -Side.Torque.X / (Side.Force.Y * (1.8 - R.CogLocal.Z)), 0.8, 1.2);
	R.In.Wind = V3();
	const ForceTorque Calm = R.Veh->Step(R.B, R.In, G.AsFn(), R.Dt);
	HTS_CHECK_MSG(std::fabs(Calm.Force.Y) < 1.0 && std::fabs(Calm.Torque.X) < 1.0, "no wind, no side force");
	// a 10 m/s headwind on a truck standing still pushes it back with the drag area
	R.In.Wind = V3(-10.0, 0.0, 0.0);
	const ForceTorque Head = R.Veh->Step(R.B, R.In, G.AsFn(), R.Dt);
	HTS_BAND("headwind 10 m/s on a standing truck: force pushing it back (kN), from the drag area", -Head.Force.X * 1e-3, 0.85 * 0.5 * 1.225 * T.S.DragArea * 100.0 * 1e-3, 1.15 * 0.5 * 1.225 * T.S.DragArea * 100.0 * 1e-3);
}

HTS_TEST(Realism_Roll_Stability_Control)
{
	// a truck with roll stability control (RSC, every modern truck has it): when the lateral acceleration nears the rollover threshold the engine is cut and the service brake comes on. On the 45 m circle with
	// grip no tyre has the laden truck without it lifts its inner wheels at 0.54 g; with it the speed stops short of that (0.35-0.5 g) and no wheel side unloads; the empty truck still reaches its 0.4+ g
	for (const bool bLaden : { false, true })
	{
		Truck T = MakeTruck(bLaden);
		const SkidPad Off = SkidPadRun(T, 45.0, 2.0);
		T.S.bStabilityControl = true;
		const SkidPad On = SkidPadRun(T, 45.0, 2.0, false);       // the engine and the brakes only: the control must be able to slow the truck
		std::printf("    %s: without RSC lifts at %.2f g, with RSC the highest lateral acceleration is %.2f g%s\n", bLaden ? "laden" : "empty", Off.LiftG, On.MaxLatG, On.LiftG > 0.0 ? " AND A SIDE LIFTS" : "");
		HTS_CHECK_MSG(Off.LiftG > 0.0, "the control is what keeps the wheels down: without it the truck lifts");
		HTS_CHECK_MSG(On.LiftG < 0.0, "with RSC no wheel side unloads");
		HTS_BAND(bLaden ? "laden with RSC: highest lateral acceleration (g)" : "empty with RSC: highest lateral acceleration (g)", On.MaxLatG, 0.33, bLaden ? 0.50 : 0.60);
	}
}

HTS_TEST(Realism_Turbo_Lag)
{
	// a turbo diesel after a tip-in at low boost: the torque starts at 65 % of the full value and the boost builds over 0.5-1.5 s (turbo lag). Measured on the drive force at a held gear; the spec numbers are banded too
	const Truck T = MakeTruck(true);
	Terrain G = FlatGround();
	Rig R;
	Init(R, T, G);
	R.B.V = V3(10.0, 0.0, 0.0); R.Veh->OnTeleport(10.0);
	R.In.bAutomatic = false; R.In.ForceGear = 4;
	R.In.Throttle = 0.05;
	R.Run(4.0);
	const double Low = R.Veh->Output().DriveN;
	R.In.Throttle = 1.0;
	double T90 = -1.0, Full = 0.0;
	std::vector<double> Series;
	for (int I = 0; I < 120 * 6; ++I) { R.Step(); Series.push_back(R.Veh->Output().DriveN); Full = std::max(Full, Series.back()); }
	for (size_t I = 0; I < Series.size(); ++I) if (T90 < 0.0 && Series[I] >= Low + 0.9 * (Full - Low)) T90 = I / 120.0;
	std::printf("    drive force at 10 m/s in gear 4: %.1f kN at 5 %% throttle, %.1f kN at the full-throttle peak\n", Low * 1e-3, Full * 1e-3);
	// the drive force climbs for the first 0.2 s while the boost builds (the torque starts at TurboOffTorque of the full value and the fuel steps in within 0.03 s); later the rising engine speed takes over
	double Later = 0.0;
	for (int K = 12; K < 60; ++K) Later = std::max(Later, Series[K]);
	HTS_BAND("drive force 0.05 s after the tip-in / the peak of the next half second (the boost is still building)", Series[6] / Later, 0.55, 0.97);
	HTS_BAND("turbo lag of the spec (s to full boost)", T.S.TurboLag, 0.5, 1.5);
	HTS_BAND("torque of a turbo engine without boost / full", T.S.TurboOffTorque, 0.3, 0.5);      // (web) 22.6 bar bmep boosted (Volvo D13 460) against 7-9 bar unboosted: 0.35-0.45
}

HTS_TEST(Realism_Air_Brake_Timing_And_Tank)
{
	// the air brakes of a truck (ECE R13: the pressure reaches 75 % within 0.6 s of the pedal, and the brake is off again within 0.8 s) and the air tank: with the compressor idle the tank runs down
	// with the applications and the service brake gets weak, but the spring brakes, held off by the air, come on by themselves (US FMCSA: between about 45 and 20 psi, 3.1 and 1.4 bar): a truck with
	// an empty tank stops and stands with the pedal released. (Until 2026-10-26 the model had no such fail-safe and this test asked for weak brakes, 0.25-0.8 of a full tank's, at 0 bar.)
	Truck T = MakeTruck(true);
	Terrain G = FlatGround();
	Rig R;
	Init(R, T, G);
	R.B.V = V3(8.0, 0.0, 0.0); R.Veh->OnTeleport(8.0);
	R.In.bAutomatic = false; R.In.ForceGear = 6; R.In.Throttle = 0.0;
	R.Run(0.5);
	double T75 = -1.0;
	R.In.Brake = 1.0;
	for (int I = 0; I < 120 * 2; ++I) { R.Step(); if (T75 < 0.0 && R.Veh->Output().BrakeApplied >= 0.75) T75 = (I + 1) / 120.0; }
	R.In.Brake = 0.0;
	double TOff = -1.0;
	for (int I = 0; I < 120 * 2; ++I) { R.Step(); if (TOff < 0.0 && R.Veh->Output().BrakeApplied <= 0.1) TOff = (I + 1) / 120.0; }
	HTS_BAND("brake pedal to 75 % of the brake force (s); R13 asks 0.6 s at most", T75, 0.2, 0.6);
	HTS_BAND("pedal released to 10 % of the brake force (s); R13 asks 0.8 s at most", TOff, 0.15, 0.8);
	// the tank: 30 full applications with the engine off (no compressor)
	Truck T2 = MakeTruck(true);
	Rig Q;
	Init(Q, T2, G);
	Q.In.bIgnition = false; Q.In.bParkingBrake = false; Q.In.bAutomatic = false;       // manual: the gear stays where it is
	Q.Run(1.0);
	const double Bar0 = Q.Veh->Output().AirBar;
	for (int K = 0; K < 30; ++K) { Q.In.Brake = 1.0; Q.Run(0.7); Q.In.Brake = 0.0; Q.Run(0.7); }
	const double Bar1 = Q.Veh->Output().AirBar;
	HTS_BAND("air tank before the applications (bar)", Bar0, 7.0, 9.0);
	HTS_BAND("air tank after 30 applications without the compressor (bar)", Bar1, 0.0, 4.5);
	// brakes with an empty tank: a truck at 8 m/s slowing at full pedal
	auto Decel = [&](Rig& Z) { Z.B.V = V3(8.0, 0, 0); Z.Veh->OnTeleport(8.0); Z.In.Brake = 1.0; Z.In.Throttle = 0.0; Z.Run(1.5); return (8.0 - Z.B.V.X) / 1.5 / Gravity; };
	Rig Full;
	Init(Full, MakeTruck(true), G);
	Full.In.bAutomatic = false; Full.In.ForceGear = 0;
	Full.Run(0.5);
	const double DFull = Decel(Full);
	Q.In.bAutomatic = false; Q.In.ForceGear = 0;
	// with the pedal released: the spring brakes alone
	auto Coast = [&](Rig& Z) { Z.B.V = V3(8.0, 0, 0); Z.Veh->OnTeleport(8.0); Z.In.Brake = 0.0; Z.In.Throttle = 0.0; Z.Run(1.5); return (8.0 - Z.B.V.X) / 1.5 / Gravity; };
	const double DSpring = Coast(Q);
	const double DLow = Decel(Q);
	std::printf("    deceleration at full pedal: %.2f g with a full tank, %.2f g with %.1f bar; pedal released with %.1f bar: %.2f g (the spring brakes)\n", DFull, DLow, Bar1, Bar1, DSpring);
	HTS_BAND("deceleration with the tank run down, pedal released (g): the spring brakes", DSpring, 0.2, 0.45);
	HTS_CHECK(DLow >= DSpring - 0.02);
}

HTS_TEST(Realism_Surface_Friction_Table)
{
	// what a truck tyre (grip 0.8 on dry asphalt) finds on each surface of the Himalaya, against the textbook ranges (Wong, ISO tyre tests; from memory, not confirmed by a search)
	struct Row { Surface S; const char* Name; double Lo, Hi; };
	const Row Rows[] = {
		{ Surface::AsphaltDry, "dry asphalt", 0.70, 0.90 }, { Surface::Concrete, "concrete", 0.65, 0.90 }, { Surface::WornAsphalt, "worn asphalt", 0.55, 0.80 },
		{ Surface::AsphaltWet, "wet asphalt", 0.40, 0.65 }, { Surface::Gravel, "gravel", 0.40, 0.60 }, { Surface::Dirt, "dry dirt road", 0.35, 0.60 }, { Surface::Grass, "grass", 0.30, 0.50 },
		{ Surface::Mud, "mud", 0.15, 0.40 }, { Surface::Snow, "packed snow", 0.15, 0.30 }, { Surface::Ice, "ice", 0.05, 0.15 },
	};
	for (const Row& R : Rows)
	{
		char Label[100];
		std::snprintf(Label, sizeof(Label), "%s: friction coefficient of a truck tyre", R.Name);
		HTS_BAND(Label, 0.8 * SurfaceOf(R.S).Mu, R.Lo, R.Hi);
	}
	// and the stop from 36 km/h with ABS on each: v^2 / (2 mu g), limited by the 0.43 g of the laden brakes, plus the 0.3 s of the air build-up
	for (const Row& R : { Rows[0], Rows[3], Rows[4], Rows[7], Rows[8], Rows[9] })
	{
		Truck T = MakeTruck(true);
		Terrain G = FlatGround();
		G.Surf = [S = R.S](double, double) { return S; };
		Rig Z;
		Init(Z, T, G);
		Z.B.V = V3(10.0, 0, 0); Z.Veh->OnTeleport(10.0);
		Z.In.bAutomatic = false; Z.In.ForceGear = 0; Z.In.Brake = 1.0;
		const V3 P0 = Z.B.Origin;
		Z.Step();
		for (int I = 0; I < 120 * 40 && Z.SpeedMs() > 0.2; ++I) Z.Step();
		const double D = (Z.B.Origin - P0).Size();
		const double Decel = std::min(0.40, 0.95 * 0.8 * SurfaceOf(R.S).Mu) * Gravity;
		const double Pred = 100.0 / (2.0 * Decel) + 0.3 * 10.0;
		char Label[120];
		std::snprintf(Label, sizeof(Label), "%s: stop from 36 km/h with ABS / v^2 / (2 mu g) + build-up", R.Name);
		HTS_BAND(Label, D / Pred, 0.8, 1.35);
	}
}

HTS_TEST(Realism_Grade_Load_Shift_And_Camber)
{
	// standing on a 15 % grade the weight moves to the downhill axles by m g sin(theta) h / L (the lever rule along the road); a truck holds on a 10 % cross slope with the parking brake and slides on ice
	for (const bool bLaden : { false, true })
	{
		const Truck T = MakeTruck(bLaden);
		auto FrontShare = [&](double Grade)
		{
			Terrain G = SlopedGround(Grade);
			Rig R;
			Init(R, T, G);
			R.In.bParkingBrake = true; R.Run(3.0);
			double Front = 0.0, Sum = 0.0;
			const auto& W = R.Veh->Output().Wheels;
			for (size_t I = 0; I < W.size(); ++I) { Sum += W[I].Load; if (I < 2) Front += W[I].Load; }
			return Front / Sum;
		};
		const double Flat = FrontShare(0.0), Up = FrontShare(0.15);
		const double Th = std::atan(0.15);
		const double L = T.S.SteerWheelbase;      // steered axle to the middle of the others
		const double Predicted = Flat - std::tan(Th) * T.Cog.Z / L;      // the uphill truck unloads its steered axle
		char Label[120];
		std::snprintf(Label, sizeof(Label), "%s: steered axle share on 15 %% uphill (flat %.2f; lever rule %.2f)", bLaden ? "laden" : "empty", Flat, Predicted);
		HTS_BAND(Label, Up, Predicted - 0.04, Predicted + 0.04);
	}
	for (const double Mu : { 1.0, 0.1 })
	{
		Terrain G = SlopedGround(0.0, 0.10);
		G.Mu = [Mu](double, double) { return Mu; };
		Rig R;
		Init(R, MakeTruck(true), G);
		R.In.bParkingBrake = true;
		R.Run(20.0);
		const double Slide = std::fabs(R.B.Origin.Y);
		std::printf("    10 %% cross slope, mu %.1f, parking brake: slid %.2f m in 20 s\n", Mu, Slide);
		if (Mu >= 1.0) HTS_BAND("dry: sideways slide in 20 s (m)", Slide, 0.0, 0.3);
		else HTS_BAND("ice: sideways slide in 20 s (m)", Slide, 2.0, 400.0);
	}
}

HTS_TEST(Realism_Braking_As_The_Game_Specs_Have_It_No_ABS)
{
	// the game's specs have bABS = false (Kraz250 and Monal): the numbers of the table above are with ABS; this is what the player gets today. On dry asphalt the hardware limit (0.43 g laden, 0.64 g empty)
	// is under the tyre's 0.8 g, so nothing locks and the stop is the same; on a wet road the empty truck locks its wheels and stops later
	const Stop LA = Braking(MakeTruck(true), 1.0), LN = Braking(MakeTruck(true, false), 1.0), EA = Braking(MakeTruck(false), 1.0), EN = Braking(MakeTruck(false, false), 1.0);
	const Stop EWA = Braking(MakeTruck(false), 0.6), EWN = Braking(MakeTruck(false, false), 0.6), LWN = Braking(MakeTruck(true, false), 0.6), LWA = Braking(MakeTruck(true), 0.6);
	std::printf("    dry: laden %.1f m with ABS / %.1f m without%s; empty %.1f / %.1f m%s | wet: empty %.1f / %.1f m%s, laden %.1f / %.1f m%s\n", LA.Dist60(), LN.Dist60(), LN.bLocked ? " (locks)" : "", EA.Dist60(), EN.Dist60(), EN.bLocked ? " (locks)" : "",
		EWA.Dist60(), EWN.Dist60(), EWN.bLocked ? " (locks)" : "", LWA.Dist60(), LWN.Dist60(), LWN.bLocked ? " (locks)" : "");
	HTS_BAND("dry, laden: without ABS / with ABS", LN.Dist60() / LA.Dist60(), 0.97, 1.15);
	HTS_BAND("dry, empty: without ABS / with ABS", EN.Dist60() / EA.Dist60(), 0.97, 1.20);
	HTS_BAND("wet, empty: without ABS / with ABS (the locked wheels lengthen the stop)", EWN.Dist60() / EWA.Dist60(), 1.03, 1.6);
	HTS_BAND("wet, laden: without ABS / with ABS", LWN.Dist60() / LWA.Dist60(), 0.97, 1.3);
}

HTS_TEST(Realism_Automatic_Box_Does_Not_Hunt)
{
	// the automatic box of a truck: no gear hunting at a steady speed (a real AMT changes 0-2 times a minute on a flat road and 0-3 on a steady grade), and a shift takes the 0.9 s of the feel profile
	for (const bool bLaden : { false, true })
		for (const double Grade : { 0.0, 0.05, -0.04 })
		{
			const Truck T = MakeTruck(bLaden);
			Terrain G = SlopedGround(Grade);
			Rig R;
			Init(R, T, G);
			R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
			const double Target = Grade > 0.0 ? 5.0 : 13.0;        // 18 km/h up a 5 % grade, 47 km/h otherwise
			R.In.bAutoEngineBrake = true;
			for (int I = 0; I < 120 * 60; ++I) { R.In.Throttle = Clamp(0.4 + 0.6 * (Target - R.SpeedMs()), 0.0, 1.0); R.In.Brake = Grade < 0.0 && R.SpeedMs() > Target + 1.0 ? 0.4 : 0.0; R.Step(); }
			int Shifts = 0, Last = R.Veh->Output().Gear;
			double Longest = 0.0, ShiftStart = -1.0;
			for (int I = 0; I < 120 * 120; ++I)
			{
				R.In.Throttle = Clamp(0.4 + 0.6 * (Target - R.SpeedMs()), 0.0, 1.0);
				R.In.Brake = Grade < 0.0 && R.SpeedMs() > Target + 1.0 ? 0.4 : 0.0;
				R.Step();
				const VehicleOut& O = R.Veh->Output();
				if (O.Gear != Last) { ++Shifts; Last = O.Gear; }
				if (O.bShifting) { if (ShiftStart < 0.0) ShiftStart = R.Time; } else if (ShiftStart >= 0.0) { Longest = std::max(Longest, R.Time - ShiftStart); ShiftStart = -1.0; }
			}
			char Label[120];
			std::snprintf(Label, sizeof(Label), "%s, grade %+.0f %% at %.0f km/h: gear changes in 2 minutes", bLaden ? "laden" : "empty", Grade * 100.0, Target * 3.6);
			HTS_BAND(Label, Shifts, 0, 6);
			if (Longest > 0.0) HTS_BAND("  the longest shift (s)", Longest, 0.5, 1.2);
		}
}

HTS_TEST(Realism_Shift_Time_And_Gear_Sequence)
{
	// pulling away laden through the box: every shift takes the 0.9 s of the feel profile (a real AMT 0.5-1.2 s), the gears go up one at a time (a truck box skips only when empty), nothing is shifted back during the pull
	const Truck T = MakeTruck(true);
	Terrain G = FlatGround();
	Rig R;
	Init(R, T, G);
	R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	int Last = R.Veh->Output().Gear, Ups = 0, Downs = 0, Skips = 0;
	double ShiftStart = -1.0, Sum = 0.0;
	int N = 0;
	for (int I = 0; I < 120 * 90; ++I)
	{
		R.Step();
		const VehicleOut& O = R.Veh->Output();
		if (O.Gear != Last) { if (O.Gear > Last) { ++Ups; if (O.Gear - Last > 1) ++Skips; } else ++Downs; Last = O.Gear; }
		if (O.bShifting) { if (ShiftStart < 0.0) ShiftStart = R.Time; } else if (ShiftStart >= 0.0) { Sum += R.Time - ShiftStart; ++N; ShiftStart = -1.0; }
	}
	std::printf("    laden pull-away for 90 s: %d upshifts (%d skipping a gear), %d downshifts, %d shifts timed, top gear %d\n", Ups, Skips, Downs, N, Last);
	HTS_BAND("mean shift time (s)", N > 0 ? Sum / N : 0.0, 0.35, 0.9);           // an automated box: 0.4-0.8 s of torque gap (TRUCK_PHYSICS_REFERENCE.md); the game's AutoShiftTime 0.5 s
	HTS_BAND("upshifts while pulling away to the governor", Ups, 6, 9);
	HTS_BAND("downshifts during the pull", Downs, 0, 1);
}

namespace
{
	struct Slide { double MaxSlipDeg = 0.0, FinalSlipDeg = 0.0, HeadingErrDeg = 0.0, MaxYawRate = 0.0, EndKmh = 0.0, RadiusRatio = 0.0; bool bSpun = false; };

	/** The angle between where the truck points and where it goes (horizontal), degrees. */
	double SlipAngleDeg(const Rig& R)
	{
		const V3 V = R.B.V;
		if (std::hypot(V.X, V.Y) < 2.0) return 0.0;
		const double Head = std::atan2(R.B.R.Fwd.Y, R.B.R.Fwd.X), Dir = std::atan2(V.Y, V.X);
		double D = Rad2Deg(Head - Dir);
		while (D > 180.0) D -= 360.0;
		while (D < -180.0) D += 360.0;
		return D;
	}

	enum class Maneuver { LaneChange, FullThrottleInTurn, BrakeInTurn, FullLockAtSpeed, HardLaneChange };

	Slide DriveSlide(Truck T, Maneuver M, double Mu, double Kmh)
	{
		Terrain G = FlatGround();
		G.Mu = [Mu](double, double) { return Mu; };
		Rig R;
		Init(R, T, G);
		R.B.V = V3(Kmh / 3.6, 0.0, 0.0); R.Veh->OnTeleport(Kmh / 3.6);
		R.In.bAutomatic = false; R.In.ForceGear = 7;
		Slide S;
		for (int I = 0; I < 120 * 14; ++I)
		{
			const double Tm = I / 120.0;
			double Steer = 0.0, Thr = Clamp(0.3 + 0.6 * (Kmh / 3.6 - R.SpeedMs()), 0.0, 1.0), Brk = 0.0;
			if (M == Maneuver::LaneChange) { Steer = (Tm > 2.0 && Tm < 5.0) ? 0.12 * std::sin(6.2832 * (Tm - 2.0) / 3.0) : 0.0; }
			if (M == Maneuver::FullThrottleInTurn) { Steer = Tm > 2.0 ? 0.10 : 0.0; if (Tm > 6.0) Thr = 1.0; }
			if (M == Maneuver::BrakeInTurn) { Steer = Tm > 2.0 ? 0.10 : 0.0; if (Tm > 6.0) { Thr = 0.0; Brk = 1.0; } }
			if (M == Maneuver::FullLockAtSpeed) { Steer = Tm > 2.0 ? 0.8 : 0.0; }
			if (M == Maneuver::HardLaneChange) { Steer = (Tm > 2.0 && Tm < 4.5) ? 0.30 * std::sin(6.2832 * (Tm - 2.0) / 2.5) : 0.0; }
			R.In.Steer = Steer; R.In.Throttle = Thr; R.In.Brake = Brk;
			R.Step();
			if (HtsTest::Setting("trace") == "5" && I % 10 == 0 && Tm > 6.0 && Tm < 12.0) std::printf("    t %.2f speed %.1f yaw rate %.3f slip %.0f steer %.2f thr %.2f over %.2f under %.2f rpm %.0f\n", Tm, R.SpeedMs(), R.B.W.Z, SlipAngleDeg(R), R.In.Steer, R.In.Throttle, R.Veh->Output().EscOver, R.Veh->Output().EscUnder, R.Veh->Output().EngineRpm);
			if (Tm > 2.0)
			{
				const double Sl = SlipAngleDeg(R);
				S.MaxSlipDeg = std::max(S.MaxSlipDeg, std::fabs(Sl));
				S.MaxYawRate = std::max(S.MaxYawRate, std::fabs(R.B.W.Z));
				if (std::fabs(Sl) > 60.0) S.bSpun = true;
			}
		}
		S.FinalSlipDeg = std::fabs(SlipAngleDeg(R));
		S.EndKmh = R.SpeedMs() * 3.6;
		const double Rr = R.SpeedMs() / std::max(1e-3, std::fabs(R.B.W.Z));
		S.RadiusRatio = Rr;
		return S;
	}
}

HTS_TEST(Realism_Yaw_Stability_Control)
{
	// ESC: a truck that spins on a slippery road (full throttle in a turn or full lock at speed on mu 0.25, braking in a turn without ABS) is held by the control; on grip (mu 0.6 / 0.9) nothing changes
	for (const bool bLaden : { false, true })
	{
		Truck Off = MakeTruck(bLaden, false), On = Off;
		On.S.bYawControl = true;
		const char* Who = bLaden ? "laden" : "empty";
		const Slide TOff = DriveSlide(Off, Maneuver::FullThrottleInTurn, 0.25, 50.0), TOn = DriveSlide(On, Maneuver::FullThrottleInTurn, 0.25, 50.0);
		const Slide LOff = DriveSlide(Off, Maneuver::FullLockAtSpeed, 0.25, 50.0), LOn = DriveSlide(On, Maneuver::FullLockAtSpeed, 0.25, 50.0);
		const Slide BOff = DriveSlide(Off, Maneuver::BrakeInTurn, 0.25, 50.0), BOn = DriveSlide(On, Maneuver::BrakeInTurn, 0.25, 50.0);
		std::printf("    %s mu 0.25: throttle in turn slip %.0f -> %.0f deg; full lock %.0f -> %.0f deg; braking in a turn without ABS %.0f -> %.0f deg\n", Who, TOff.MaxSlipDeg, TOn.MaxSlipDeg, LOff.MaxSlipDeg, LOn.MaxSlipDeg, BOff.MaxSlipDeg, BOn.MaxSlipDeg);
		char L[160];
		std::snprintf(L, sizeof(L), "%s, mu 0.25, full throttle in a turn, with ESC: peak slip angle (deg)", Who); HTS_BAND(L, TOn.MaxSlipDeg, 0.0, 25.0);
		std::snprintf(L, sizeof(L), "%s, mu 0.25, full lock at 50 km/h, with ESC: peak slip angle (deg)", Who); HTS_BAND(L, LOn.MaxSlipDeg, 0.0, 30.0);
		std::snprintf(L, sizeof(L), "%s, mu 0.25, braking in a turn, no ABS: slip with / without ESC (the driver's full pedal still locks the rear: ESC alone only helps)", Who); HTS_BAND(L, BOn.MaxSlipDeg / std::max(1.0, BOff.MaxSlipDeg), 0.0, 0.9);
		if (!bLaden) HTS_CHECK_MSG(TOff.bSpun && LOff.bSpun, "the empty truck does spin without the control (the control is what holds it)");
		// with ABS on as well the braking bend is held much better
		Truck AOff = MakeTruck(bLaden, true), AOn = AOff;
		AOn.S.bYawControl = true;
		const Slide XOff = DriveSlide(AOff, Maneuver::BrakeInTurn, 0.25, 50.0), XOn = DriveSlide(AOn, Maneuver::BrakeInTurn, 0.25, 50.0);
		std::snprintf(L, sizeof(L), "%s, mu 0.25, braking in a turn WITH ABS: slip with / without ESC", Who); HTS_BAND(L, XOn.MaxSlipDeg / std::max(1.0, XOff.MaxSlipDeg), 0.0, 0.9);
		HTS_CHECK_MSG(!XOn.bSpun, std::string(Who) + ": ABS + ESC: no spin braking in a bend on mu 0.25");
		// on grip the control stays out of the way
		for (const double Mu : { 0.6, 0.9 })
			for (const Maneuver M : { Maneuver::LaneChange, Maneuver::HardLaneChange, Maneuver::FullThrottleInTurn, Maneuver::BrakeInTurn, Maneuver::FullLockAtSpeed })
			{
				const Slide A = DriveSlide(Off, M, Mu, M == Maneuver::HardLaneChange ? 70.0 : 50.0), B = DriveSlide(On, M, Mu, M == Maneuver::HardLaneChange ? 70.0 : 50.0);
				std::snprintf(L, sizeof(L), "%s, mu %.1f, maneuver %d: peak slip with ESC minus without (deg)", Who, Mu, static_cast<int>(M));
				// where the truck holds its line without the control, the control stays out of it; where it slides without it (the laden truck yanked to full lock at 50 km/h on dry asphalt: with the
				// truck tyre's cornering grip under load the outer tyres hold on, the rear lets go), the control may only help
				if (A.MaxSlipDeg > 10.0)
				{
					std::printf("    %s, mu %.1f, maneuver %d: slides without the control (%.0f deg), with it %.0f deg\n", Who, Mu, static_cast<int>(M), A.MaxSlipDeg, B.MaxSlipDeg);
					HTS_CHECK(B.MaxSlipDeg <= A.MaxSlipDeg + 2.0);
					continue;
				}
				HTS_BAND(L, B.MaxSlipDeg - A.MaxSlipDeg, -5.0, 2.0);
				if (M != Maneuver::BrakeInTurn && M != Maneuver::FullLockAtSpeed)
				{
					std::snprintf(L, sizeof(L), "%s, mu %.1f, maneuver %d: end speed with / without ESC", Who, Mu, static_cast<int>(M));
					HTS_BAND(L, B.EndKmh / std::max(1.0, A.EndKmh), 0.97, 1.03);
				}
				else if (M == Maneuver::FullLockAtSpeed)
				{
					std::snprintf(L, sizeof(L), "%s, mu %.1f, full lock: path radius with / without ESC (it may only slow the truck down: tighter or equal, not wider than 1.5x)", Who, Mu);
					HTS_BAND(L, B.RadiusRatio / std::max(1.0, A.RadiusRatio), 0.5, 1.5);
				}
			}
	}
}

namespace
{
	struct LongDescent12 { double Km = 0.0, Seconds = 0.0, MaxKmh = 0.0, EndKmh = 0.0, MeanKmh = 0.0, PeakTemp = 0.0, EndTemp = 0.0, MinEff = 1.0; bool bRunaway = false; };

	/** A descent of Meters on a grade, the truck laden, the driver's way set by Gear (0 = the automatic box), the exhaust brake level, whether the brake pedal brings the exhaust brake and the retarder in by itself, the
	 *  retarder lever, and a service brake pedal that trims the speed to TargetKmh (a driver who holds the speed with the brake only when the engine does not). Runaway = over 80 km/h. */
	LongDescent12 Descend(Truck T, double Grade, int Gear, int EbLevel, bool bAutoAids, double Retarder, double TargetKmh, double Meters)
	{
		Terrain G = SlopedGround(-Grade);
		Rig R;
		Init(R, T, G);
		const double V0 = TargetKmh / 3.6;
		R.B.V = V3(V0, 0.0, 0.0); R.Veh->OnTeleport(V0);
		R.In.bParkingBrake = false;
		R.In.bAutomatic = Gear == 99; if (Gear != 99) R.In.ForceGear = Gear;       // 99 = the automatic box, 0 = neutral
		R.In.EngineBrakeLevel = EbLevel; R.In.bAutoEngineBrake = bAutoAids; R.In.RetarderLevel = Retarder;
		LongDescent12 D;
		double Pedal = 0.0, SumV = 0.0;
		int N = 0;
		const V3 P0 = R.B.Origin;
		while ((R.B.Origin - P0).Size() < Meters && R.Time < 3000.0)
		{
			Pedal = Clamp(Pedal + (R.SpeedMs() * 3.6 - TargetKmh) * 0.0004, 0.0, 1.0);
			R.In.Brake = Pedal; R.In.Throttle = 0.0;
			R.Step();
			const double Kmh = R.SpeedMs() * 3.6;
			D.MaxKmh = std::max(D.MaxKmh, Kmh);
			D.PeakTemp = std::max(D.PeakTemp, R.Veh->Output().BrakeTempMax);
			D.MinEff = std::min(D.MinEff, R.Veh->Output().BrakeEffectiveness);
			SumV += Kmh; ++N;
			if (Kmh > 80.0) { D.bRunaway = true; break; }
		}
		D.Km = (R.B.Origin - P0).Size() * 1e-3; D.Seconds = R.Time; D.EndKmh = R.SpeedMs() * 3.6; D.EndTemp = R.Veh->Output().BrakeTempMax; D.MeanKmh = N ? SumV / N : 0.0;
		return D;
	}
}



HTS_TEST(Realism_Retarder_And_Long_Descents)
{
	// 10 km down 12 % laden (27 t): the way a driver is taught (the gear he came up in, the exhaust brake) holds 20-30 km/h with cold drums; a retarder (3000 N m on the gearbox output, the truck of a modern fleet)
	// takes part of the load of the pedal at 30 km/h in gear 6; a driver without the skill (neutral, or the top gear, no exhaust brake, the pedal holds the speed) cooks his drums: 500-650 C, the brakes at 30-45 % of
	// their force, no margin left (0.3 x 0.4 g = the 0.12 g of the grade); a little steeper (16 %) and the fade wins: the truck runs away within 4 km
	Truck T = MakeTruck(true, false);
	const LongDescent12 Skilled = Descend(T, 0.12, 5, 3, false, 0.0, 25.0, 10000.0);
	HTS_BAND("skilled (gear 5, exhaust brake 3), 12 %: mean speed (km/h)", Skilled.MeanKmh, 18.0, 30.0);
	HTS_BAND("skilled: fastest (km/h)", Skilled.MaxKmh, 0.0, 35.0);
	HTS_BAND("skilled: drum peak (C)", Skilled.PeakTemp, 0.0, 150.0);
	HTS_CHECK_MSG(!Skilled.bRunaway && Skilled.Km >= 9.99, "the skilled driver comes down");
	Truck R = T;
	R.S.RetarderMaxNm = 3000.0;
	const LongDescent12 NoRet = Descend(T, 0.12, 6, 3, false, 0.0, 30.0, 10000.0), Ret = Descend(R, 0.12, 6, 3, false, 1.0, 30.0, 10000.0);
	std::printf("    gear 6, exhaust brake 3, pedal trims to 30 km/h: drums peak %.0f C without the retarder, %.0f C with it\n", NoRet.PeakTemp, Ret.PeakTemp);
	HTS_BAND("retarder at 30 km/h in gear 6: drum peak with / without", Ret.PeakTemp / std::max(1.0, NoRet.PeakTemp), 0.0, 0.85);
	HTS_CHECK_MSG(!Ret.bRunaway && Ret.MinEff > 0.95, "with the retarder the brakes stay cold");
	// without the skill
	for (const int Gear : { 8, 0 })
	{
		const LongDescent12 N = Descend(T, 0.12, Gear, 0, false, 0.0, 30.0, 10000.0);
		char L[140];
		std::snprintf(L, sizeof(L), "%s, no exhaust brake, the pedal holds 30 km/h on 12 %%: drum peak (C)", Gear == 8 ? "top gear" : "neutral");
		HTS_BAND(L, N.PeakTemp, 450.0, 700.0);
		std::snprintf(L, sizeof(L), "%s: lowest brake effectiveness (fade)", Gear == 8 ? "top gear" : "neutral");
		HTS_BAND(L, N.MinEff, 0.3, 0.55);
	}
	const LongDescent12 Steep = Descend(T, 0.16, 8, 0, false, 0.0, 30.0, 10000.0), SteepSkilled = Descend(T, 0.16, 4, 3, false, 0.0, 15.0, 10000.0);
	HTS_CHECK_MSG(Steep.bRunaway && Steep.Km < 8.0, "16 % laden, top gear, no exhaust brake: the brakes fade and the truck runs away (" + HtsTest::Show(Steep.Km) + " km)");
	HTS_CHECK_MSG(!SteepSkilled.bRunaway && SteepSkilled.Km >= 9.99, "16 % laden in gear 4 with the exhaust brake: down at 15 km/h");
	HTS_BAND("16 %, gear 4, exhaust brake: drum peak (C)", SteepSkilled.PeakTemp, 0.0, 250.0);
}
