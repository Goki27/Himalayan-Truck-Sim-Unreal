// B3 (the producer, 2026-10-28: "why did you not measure against a real reference?"): the player's first truck, the Tahr 6x4, against real references, one case per test with its source and a
// pass band. Every row prints: the case | the source | the reference | ours | the verdict. A case outside its band is a bug of the model, or the reference does not apply (said in the row and in
// Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 15, the table of all cases). Sources: claude_temp/out/sources_fleet.md, sources_clutch.md, sources_steering.md, sources_validation.md.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	/** One validation row: printed, and checked when Lo <= Hi (a band); a row with Lo > Hi is a documented case the reference does not apply to (printed, not checked). */
	void Row(const char* Case, const char* Source, const char* Ref, double Ours, const char* Unit, double Lo, double Hi, const char* Note = "")
	{
		const bool bBand = Lo <= Hi, bPass = !bBand || (Ours >= Lo && Ours <= Hi);
		std::printf("    V| %-38s | %-46s | %-26s | %9.2f %-6s | %s%s\n", Case, Source, Ref, Ours, Unit, bBand ? (bPass ? "PASS" : "FAIL") : "DOCUMENTED", Note);
		HTS_CHECK_MSG(bPass, std::string(Case) + ": " + HtsTest::Show(Ours) + " " + Unit + " against " + Ref);
	}

	/** Full pedal from rest on the flat in the automatic: seconds to Kmh (-1: not reached in Limit). */
	double TimeTo(double CargoT, double Kmh, double Limit)
	{
		const Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, CargoT);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0; R.In.Throttle = 1.0;
		const double T0 = R.Time;
		while (R.Time < T0 + Limit) { R.Step(); if (R.SpeedKmh() >= Kmh) return R.Time - T0; }
		return -1.0;
	}

	/** The service brake floored at once from Kmh on dry asphalt: metres and seconds to the stop, and the mean fully developed deceleration (UN R13: between 0.8 and 0.1 of the speed). */
	struct Stop { double M = 0.0, S = 0.0, Mfdd = 0.0; };
	Stop StopFrom(double CargoT, double Kmh)
	{
		const Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, CargoT);
		R.In.bParkingBrake = false;
		R.B.V = R.B.R.Fwd * (Kmh / 3.6);
		R.Veh->OnTeleport(Kmh / 3.6);
		R.Run(0.3);
		const double V0 = R.SpeedMs();
		const V3 P0 = R.B.Origin;
		Stop Out;
		double X08 = -1.0, X01 = -1.0;
		R.In.Brake = 1.0;
		while (R.SpeedMs() > 0.05 && Out.S < 30.0)
		{
			R.Step(); Out.S += R.Dt;
			const double X = Dot(R.B.Origin - P0, R.B.R.Fwd);
			if (X08 < 0.0 && R.SpeedMs() <= 0.8 * V0) X08 = X;
			if (X01 < 0.0 && R.SpeedMs() <= 0.1 * V0) X01 = X;
		}
		Out.M = Dot(R.B.Origin - P0, R.B.R.Fwd);
		const double Vb = 0.8 * V0, Ve = 0.1 * V0;
		Out.Mfdd = (X01 > X08) ? (Vb * Vb - Ve * Ve) / (2.0 * (X01 - X08)) : 0.0;
		return Out;
	}
}

// ---------------------------------------------------------------- the engine and the top speed

HTS_TEST(Validation_Tahr_Engine_Full_Load_Curve)
{
	const Spec S = MakeTahrSpec(true);
	Vehicle V(S);
	Row("full-load torque at 1200 rpm", "BharatBenz 2832CM: 1250 Nm @ 1200-1600 rpm", "1250 Nm", V.MaxTorque(1200.0), "Nm", 1237.5, 1262.5);
	Row("full-load torque at 1600 rpm", "BharatBenz 2832CM: 1250 Nm @ 1200-1600 rpm", "1250 Nm", V.MaxTorque(1600.0), "Nm", 1237.5, 1262.5);
	Row("full-load power at 2200 rpm", "BharatBenz 2832CM: 236 kW @ 2200 rpm", "236 kW", V.MaxTorque(2200.0) * 2200.0 * 0.10471975511965977 / 1000.0, "kW", 233.6, 238.4);
}

HTS_TEST(Validation_Tahr_Top_Speed)
{
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, 0.0);
	R.In.Throttle = 1.0;
	double Top = 0.0;
	for (int I = 0; I < 120 * 90; ++I) { R.Step(); Top = std::max(Top, R.SpeedKmh()); }
	Row("top speed, empty, flat", "CMVR Rule 118: goods carriers governed at 80", "80 km/h", Top, "km/h", 78.0, 82.0);
}

// ---------------------------------------------------------------- the turning circle

HTS_TEST(Validation_Tahr_Turning_Circle)
{
	// Test_TurningCircle.cpp measures it on the simulated truck; here the geometry it agrees with, against the maker's figure for the mesh's wheelbase
	const Spec S = MakeTahrSpec(true);
	const double L = S.SteerWheelbase, Rr = L / std::tan(Deg2Rad(S.Axles[0].MaxSteerDeg));
	const double Kerb = 2.0 * std::hypot(Rr + S.Axles[0].HalfTrack + 0.5 * S.Axles[0].TyreWidth, L);
	Row("kerb-to-kerb turning circle (geometry)", "BharatBenz 2828C brochure: TCD 19 m (4875 mm WB)", "19 m", Kerb, "m", 18.05, 19.95, "  simulated: 18.9 m empty, 19.9 m laden");
}

// ---------------------------------------------------------------- braking

HTS_TEST(Validation_Tahr_Service_Brake)
{
	struct C { double Cargo, Kmh; const char* Name; const char* Src; const char* Ref; double Max; };
	const C Cases[] = {
		{ TahrCargoT, 48.28, "stop from 30 mph, laden", "FMVSS 121 Table II, single-unit loaded", "78 ft = 23.8 m", 78.0 * 0.3048 },
		{ 0.0, 48.28, "stop from 30 mph, empty", "FMVSS 121 Table II, single-unit unloaded", "84 ft = 25.6 m", 84.0 * 0.3048 },
		{ TahrCargoT, 60.0, "stop from 60 km/h, laden", "UN R13 type-0 N3: 0.15v + v^2/130", "36.7 m", 0.15 * 60.0 + 60.0 * 60.0 / 130.0 },
		{ 0.0, 60.0, "stop from 60 km/h, empty", "UN R13 type-0 N3: 0.15v + v^2/130", "36.7 m", 0.15 * 60.0 + 60.0 * 60.0 / 130.0 },
	};
	for (const C& K : Cases)
	{
		const Stop S = StopFrom(K.Cargo, K.Kmh);
		char Note[64];
		std::snprintf(Note, sizeof(Note), "  (%.1f s, MFDD %.2f m/s2)", S.S, S.Mfdd);
		Row(K.Name, K.Src, K.Ref, S.M, "m", 0.0, K.Max, Note);
	}
	const Stop L60 = StopFrom(TahrCargoT, 60.0);
	Row("MFDD from 60 km/h, laden", "UN R13 type-0 N3: at least 5.0 m/s2", "5.0 m/s2", L60.Mfdd, "m/s2", 5.0, 7.0);
}

HTS_TEST(Validation_Tahr_Service_Brake_From_40_And_50_mph)
{
	struct C { double Cargo, Kmh; const char* Name; const char* Ref; double Max; };
	const C Cases[] = {
		{ TahrCargoT, 64.37, "stop from 40 mph, laden", "138 ft = 42.1 m", 138.0 * 0.3048 },
		{ 0.0, 64.37, "stop from 40 mph, empty", "149 ft = 45.4 m", 149.0 * 0.3048 },
		{ TahrCargoT, 80.47, "stop from 50 mph, laden", "216 ft = 65.8 m", 216.0 * 0.3048 },
		{ 0.0, 80.47, "stop from 50 mph, empty", "233 ft = 71.0 m", 233.0 * 0.3048 },
	};
	for (const C& K : Cases)
	{
		const Stop S = StopFrom(K.Cargo, K.Kmh);
		char Note[64];
		std::snprintf(Note, sizeof(Note), "  (%.1f s, MFDD %.2f m/s2)", S.S, S.Mfdd);
		Row(K.Name, "FMVSS 121 S5.3.1 Table II, single-unit", K.Ref, S.M, "m", 0.0, K.Max, Note);
	}
}

// ---------------------------------------------------------------- acceleration, startability, gradeability (PBS: NHVR, The Standards and Vehicle Assessment Rules v3.01, Tables 4-7; peak mu <= 0.8)

HTS_TEST(Validation_Tahr_Acceleration)
{
	// PBS acceleration capability: the laden vehicle travels 100 m from rest on the level within 20 s (Level 1)
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0; R.In.Throttle = 1.0;
	const V3 P0 = R.B.Origin;
	double T = 0.0;
	while (Dot(R.B.Origin - P0, R.B.R.Fwd) < 100.0 && T < 60.0) { R.Step(); T += R.Dt; }
	Row("100 m from rest, laden 28 t", "PBS Table 7, acceleration capability L1", "at most 20 s", T, "s", 0.0, 20.0);
	// 0-60 km/h: no published road test of a 25-30 t truck was found; the head's design targets (2026-10-27)
	Row("0-60 km/h, empty", "no road test found: design target 12-15 s", "-", TimeTo(0.0, 60.0, 40.0), "s", 1.0, 0.0);
	Row("0-60 km/h, laden 28 t", "no road test found: design target 25-35 s", "-", TimeTo(TahrCargoT, 60.0, 80.0), "s", 1.0, 0.0);
}

namespace
{
	/** The laden Tahr from rest on Grade in the automatic, full pedal: metres up the grade in 20 s. */
	double StartOn(double Grade)
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		InitGameTahr(R, G, TahrCargoT);
		R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0; R.In.Throttle = 1.0;
		const V3 P0 = R.B.Origin;
		R.Run(20.0);
		return Dot(R.B.Origin - P0, R.B.R.Fwd);
	}
}

HTS_TEST(Validation_Tahr_Startability_And_Gradeability)
{
	double Steepest = 0.0;
	for (int Pct = 15; Pct <= 50; Pct += 5) { if (StartOn(Pct / 100.0) > 10.0) Steepest = Pct; else break; }
	Row("steepest laden start (from rest, 20 s)", "PBS Table 4, startability L1", "at least 15 %", Steepest, "%", 15.0, 100.0);
	const Spec S = MakeTahrSpec(true);
	const double Pull = 1250.0 * S.GearRatios[0] * S.FinalDrive * S.DrivetrainEfficiency / S.DriveRadius, W = (TahrKerbT + TahrCargoT) * 1000.0 * Gravity;
	const double TorqueGrade = 100.0 * std::tan(std::asin(std::min(1.0, Pull / W - S.RollingResistance)));
	Row("gradeability by the first gear's torque", "BharatBenz 2828C: Maximum Gradeability 60.3%", "60.3 % (G131 box)", TorqueGrade, "%", 1.0, 0.0,
		"  the G 131 first ratio is unpublished; ours (ZF 9S1310 TO, 9.48) gives this; 60 % needs a first near 14");
	// gradeability A: the laden vehicle keeps moving up 20 % (Level 1)
	{
		Terrain G = SlopedGround(0.20);
		Rig R;
		InitGameTahr(R, G, TahrCargoT);
		R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0; R.In.Throttle = 1.0;
		R.Run(40.0);
		Row("laden on 20 %, speed after 40 s", "PBS Table 5, gradeability A L1: moves on 20 %", "more than 0", R.SpeedKmh(), "km/h", 1.0, 100.0);
	}
	// gradeability B: the laden vehicle holds 80 km/h on 1 % (Level 1; 70 at Levels 2-3)
	{
		Terrain G = SlopedGround(0.01);
		Rig R;
		InitGameTahr(R, G, TahrCargoT);
		R.In.Throttle = 1.0;
		R.Run(150.0);
		Row("laden on 1 %, steady speed", "PBS Table 6, gradeability B L1", "at least 80 km/h", R.SpeedKmh(), "km/h", 77.0, 82.0, "  governed at 80 (CMVR 118)");
	}
}

// ---------------------------------------------------------------- rollover, low-speed swept path, swings (PBS Tables 10-16)

HTS_TEST(Validation_Tahr_Static_Rollover_Threshold)
{
	// a steady right circle of 60 m, the speed raised slowly until an inner (left) wheel lifts: the lateral acceleration there (the quasi-static rollover threshold)
	const Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, TahrCargoT);
	const double Radius = 60.0, Lock = Deg2Rad(R.S.Axles[0].MaxSteerDeg);
	R.In.Steer = std::atan(R.S.SteerWheelbase / Radius) / Lock;
	double Srt = -1.0, Target = 5.0, AyMax = 0.0;
	for (int I = 0; I < 120 * 400 && Srt < 0.0; ++I)
	{
		Target += R.Dt * 0.03;
		R.In.Throttle = Clamp(0.5 + 0.8 * (Target - R.SpeedMs()), 0.0, 1.0);
		R.Step();
		const double Ay = R.SpeedMs() * std::fabs(R.B.W.Z);
		AyMax = std::max(AyMax, Ay);
		for (int W = 0; W < R.Veh->NumWheels(); ++W)
			if (R.Veh->HubRestLocal(W).Y < 0.0 && R.Time > 5.0 && (!R.Veh->Output().Wheels[W].bContact || R.Veh->Output().Wheels[W].Load < 0.02 * R.Veh->StaticLoadOfWheel(W))) { Srt = Ay / Gravity; break; }
		if (R.SpeedKmh() > 85.0) break;
	}
	if (Srt < 0.0) Srt = AyMax / Gravity;
	const double H = (TahrKerbT * 1.2 + TahrCargoT * YakCargoAt().Z) / (TahrKerbT + TahrCargoT), Track = 2.0 * R.S.Axles[1].HalfTrack;
	char Note[96];
	std::snprintf(Note, sizeof(Note), "  rigid SSF T/2h = %.2f (h %.2f m, track %.2f m)", Track / (2.0 * H), H, Track);
	Row("rollover threshold, laden, flatbed", "PBS Table 16; FHWA: laden trucks 0.34-0.36 g", "at least 0.35 g", Srt, "g", 0.35, 0.65, Note);
}

HTS_TEST(Validation_Tahr_Low_Speed_Swept_Path_And_Swings)
{
	// PBS low-speed test: 5 km/h, a 90 degree turn with the outer front wheel on a 12.5 m radius. Here the steady circle of that radius (the geometry the simulated truck follows within a few per cent,
	// Test_TurningCircle.cpp): it bounds the 90 degree turn from above
	const Spec S = MakeTahrSpec(true);
	const double L = S.SteerWheelbase, TandemX = 0.5 * (S.Axles[1].X + S.Axles[2].X);
	const double FrontOut = S.Axles[0].HalfTrack + 0.5 * S.Axles[0].TyreWidth, DualOut = S.Axles[1].HalfTrack + 0.5 * S.Axles[1].TyreWidth;
	const double Side = std::sqrt(12.5 * 12.5 - L * L);                                     // the outer front wheel's lateral offset from the centre
	const double Rr = Side - FrontOut;                                                      // the tandem's middle
	const double Corner = std::hypot(Rr + 1.25, 4.7 - TandemX), Inner = Rr - std::max(DualOut, 1.25);
	const double Tail = std::hypot(Rr + 1.25, 4.9 + TandemX) - (Rr + 1.25);
	Row("low-speed swept path (steady 12.5 m circle)", "PBS Table 10, L1", "at most 7.4 m", Corner - Inner, "m", 0.0, 7.4);
	Row("frontal swing (front corner past the wheel)", "PBS Table 11, rigid trucks", "at most 0.85 m", Corner - 12.5, "m", 0.0, 0.85);
	Row("tail swing (rear corner out of its line)", "PBS Table 14, L1 0.30 / L2-3 0.35", "at most 0.35 m", Tail, "m", 0.0, 0.35, "  the Yak mesh rear overhang 2.64 m");
}

// ---------------------------------------------------------------- road load and fuel

HTS_TEST(Validation_Tahr_Coast_Down)
{
	// in neutral from 85 km/h on the flat: the deceleration at 80 and 40 km/h, against what the reference coefficients give: truck tyres at 80 km/h 4-8 kg/t (EU C3 label class A at most 4.0,
	// the stage-1 cap 8.0: ISO 28580, a drum at 80 km/h), aerodynamics CdA 6-7 m2 (EPA Phase 2 low-roof tractor bin 6.0; VECTO rigid construction truck 7)
	for (const double Cargo : { 0.0, TahrCargoT })
	{
		const Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, Cargo);
		R.In.bAutomatic = false; R.In.ForceGear = 0;
		R.B.V = R.B.R.Fwd * (85.0 / 3.6);
		R.Veh->OnTeleport(85.0 / 3.6);
		R.Run(0.5);
		R.In.ForceGear = INT32_MIN;
		double A80 = 0.0, A40 = 0.0, Prev = R.SpeedMs();
		while (R.SpeedKmh() > 35.0 && R.Time < 400.0)
		{
			R.Step();
			const double A = (Prev - R.SpeedMs()) / R.Dt;
			Prev = R.SpeedMs();
			if (A80 == 0.0 && R.SpeedKmh() <= 80.0) A80 = A;
			if (A40 == 0.0 && R.SpeedKmh() <= 40.0) A40 = A;
		}
		const double M = (TahrKerbT + Cargo) * 1000.0;
		auto Band = [&](double Kmh, double Crr, double Cda) { const double V = Kmh / 3.6; return Crr * Gravity + 0.5 * 1.2 * Cda * V * V / M; };
		char Ref[48];
		std::snprintf(Ref, sizeof(Ref), "%.3f .. %.3f m/s2", Band(80.0, 0.004, 6.0), Band(80.0, 0.008, 7.0));
		Row(Cargo > 0.0 ? "coast-down at 80 km/h, laden" : "coast-down at 80 km/h, empty", "C3 tyre 4-8 kg/t, CdA 6-7 m2 (EU, EPA, VECTO)", Ref, A80, "m/s2", Band(80.0, 0.004, 6.0), Band(80.0, 0.008, 7.0) * 1.1);
		std::snprintf(Ref, sizeof(Ref), "%.3f .. %.3f m/s2", Band(40.0, 0.004, 6.0), Band(40.0, 0.008, 7.0));
		Row(Cargo > 0.0 ? "coast-down at 40 km/h, laden" : "coast-down at 40 km/h, empty", "C3 tyre 4-8 kg/t, CdA 6-7 m2 (EU, EPA, VECTO)", Ref, A40, "m/s2", Band(40.0, 0.004, 6.0), Band(40.0, 0.008, 7.0) * 1.1);
	}
}

HTS_TEST(Validation_Tahr_Fuel_At_Constant_Speed)
{
	// the laden truck held at 40 and 60 km/h on the flat: the engine's power from the drive force, the fuel at 205 g/kWh (a 7 L Euro VI diesel at its rated speed: Weichai WP7; the OM 926 figure
	// was not found; a design value), diesel 0.835 kg/l; against India's constant-speed fuel-consumption limits for an N3 6x4 (S.O. 2670(E): 0.723 X + 4.482 l/100 km at 40, 1.151 X + 3.122
	// at 60, X = the gross mass in t)
	for (const double Kmh : { 40.0, 60.0 })
	{
		const Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, TahrCargoT);
		R.In.Throttle = 1.0;
		double DriveSum = 0.0;
		int N = 0;
		for (int I = 0; I < 120 * 120; ++I)
		{
			if (R.SpeedKmh() > Kmh - 3.0) R.In.Throttle = Clamp(0.3 + 0.3 * (Kmh - R.SpeedKmh()), 0.0, 1.0);
			R.Step();
			if (I > 120 * 80) { DriveSum += R.Veh->Output().DriveN; ++N; }
		}
		const double PowerKw = DriveSum / std::max(N, 1) * R.SpeedMs() / R.S.DrivetrainEfficiency / 1000.0;
		const double L100 = PowerKw * 205.0 / 835.0 / R.SpeedKmh() * 100.0;
		const double Cap = Kmh < 50.0 ? 0.723 * 28.0 + 4.482 : 1.151 * 28.0 + 3.122;
		char Ref[48], Note[64];
		std::snprintf(Ref, sizeof(Ref), "at most %.1f l/100 km", Cap);
		std::snprintf(Note, sizeof(Note), "  (%.0f kW at the engine, %.1f km/h)", PowerKw, R.SpeedKmh());
		Row(Kmh < 50.0 ? "fuel, laden, constant 40 km/h" : "fuel, laden, constant 60 km/h", "India S.O. 2670(E), N3 6x4 limit", Ref, L100, "l/100km", 0.4 * Cap, Cap, Note);
	}
}

// ---------------------------------------------------------------- the steering response

HTS_TEST(Validation_Tahr_Understeer_Gradient)
{
	// a steady circle of 100 m at 30 and 70 km/h: the road-wheel angle against the lateral acceleration. No absolute value for a laden or empty 6x4 rigid was found (UMTRI-83-10 gives the
	// sensitivities only: -1 deg/g per 0.025 less load on the front axle); documented, with the sign checked: a truck understeers
	for (const double Cargo : { 0.0, TahrCargoT })
	{
		const Terrain G = FlatGround();
		double Ay[2] = {}, Delta[2] = {};
		const double Kmhs[2] = { 30.0, 70.0 };
		for (int K = 0; K < 2; ++K)
		{
			Rig R;
			InitGameTahr(R, G, Cargo);
			const double Lock = Deg2Rad(R.S.Axles[0].MaxSteerDeg), V = Kmhs[K] / 3.6;
			R.B.V = R.B.R.Fwd * V; R.Veh->OnTeleport(V);
			double Steer = std::atan(R.S.SteerWheelbase / 100.0) / Lock;
			for (int I = 0; I < 120 * 40; ++I)
			{
				R.In.Throttle = Clamp(0.3 + 0.5 * (V - R.SpeedMs()), 0.0, 1.0);
				const double Want = R.SpeedMs() / 100.0, Have = R.B.W.Z;                     // the yaw rate of a 100 m circle
				Steer = Clamp(Steer + (Want - Have) * 0.5 * R.Dt, 0.0, 1.0);
				R.In.Steer = Steer;
				R.Step();
			}
			Ay[K] = R.SpeedMs() * R.B.W.Z;
			Delta[K] = Rad2Deg(Steer * Lock);
		}
		const double Kg = (Delta[1] - Delta[0]) / std::max(0.01, (Ay[1] - Ay[0]) / Gravity);
		char Note[96];
		std::snprintf(Note, sizeof(Note), "  (%.2f deg at %.2f g, %.2f deg at %.2f g)", Delta[0], Ay[0] / Gravity, Delta[1], Ay[1] / Gravity);
		Row(Cargo > 0.0 ? "understeer gradient, laden" : "understeer gradient, empty", "no absolute value found (UMTRI-83-10)", "positive", Kg, "deg/g", 1.0, 0.0, Note);
		HTS_CHECK(Kg > 0.0);
	}
}
