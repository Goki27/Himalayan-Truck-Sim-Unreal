// Validation drives (producer's standing order 2026-10-27: "read real documentation and scientific sources and make sure everything is real life"): standard tests of real trucks reproduced in the
// core with the game's Yak (MakeGameYakSpec / InitGameYak: the catalogue spec as the game builds it, no ABS, brakes sized for the laden truck), measured the way the standard measures them and
// compared with what the regulation requires or what comparable real trucks publish. Every band names its source; the source table is Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 6.
#include "HtsTest.h"
#include "Harness.h"

#include <climits>

using namespace HtsVeh;

#define HTS_VBAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-70s %9.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	/** A truck thrown onto a level road at a speed, settled for a second in the gear given (0 = neutral, the engine disconnected), the automatic off. */
	void Rolling(Rig& R, double Kmh, int Gear)
	{
		R.In.bParkingBrake = true; R.Run(0.5); R.In.bParkingBrake = false;
		const double V = Kmh / 3.6;
		R.B.V = R.B.R.Fwd * V; R.Veh->OnTeleport(V);
		R.In.bAutomatic = false; R.In.ForceGear = Gear; R.In.Throttle = 0.0;
		R.Step(); R.In.ForceGear = INT32_MIN;
		R.Run(1.0);
	}

	struct StopRun { double V0Kmh = 0.0, Dist = 0.0, Mfdd = 0.0, PeakG = 0.0; bool bLocked = false; };

	/** A full-pedal stop from Kmh on a level road (UN R13 type-0: the engine disconnected). Distance from the pedal (the brake's build-up included, as R13 counts it); the mean fully developed
	 *  deceleration of R13 Annex 4: dm = (vb^2 - ve^2) / (25.92 (se - sb)), vb = 0.8 v0, ve = 0.1 v0 (km/h, m). */
	StopRun Stop(double Kmh, double CargoT, double Mu = 1.0)
	{
		Terrain G = FlatGround();
		G.Mu = [Mu](double, double) { return Mu; };
		Rig R;
		InitGameYak(R, G, CargoT);
		Rolling(R, Kmh, 0);
		StopRun S;
		S.V0Kmh = R.SpeedKmh();
		const V3 P0 = R.B.Origin;
		double Sb = -1.0, Se = -1.0, PrevV = R.SpeedMs();
		R.In.Brake = 1.0;
		for (int I = 0; I < 120 * 40 && R.SpeedMs() > 0.05; ++I)
		{
			R.Step();
			const double Dist = Dot(R.B.Origin - P0, R.B.R.Fwd);
			if (Sb < 0.0 && R.SpeedKmh() <= 0.8 * S.V0Kmh) Sb = Dist;
			if (Se < 0.0 && R.SpeedKmh() <= 0.1 * S.V0Kmh) Se = Dist;
			S.PeakG = std::max(S.PeakG, (PrevV - R.SpeedMs()) / R.Dt / Gravity);
			PrevV = R.SpeedMs();
			for (const WheelOut& W : R.Veh->Output().Wheels) S.bLocked |= W.bLocked && R.SpeedMs() > 3.0;
		}
		S.Dist = Dot(R.B.Origin - P0, R.B.R.Fwd);
		const double Vb = 0.8 * S.V0Kmh, Ve = 0.1 * S.V0Kmh;
		S.Mfdd = (Se > Sb && Sb >= 0.0) ? (Vb * Vb - Ve * Ve) / (25.92 * (Se - Sb)) : 0.0;
		return S;
	}

	/** The parking brake alone (engine off, neutral) on a grade, facing up (Sign +1) or down (-1): how far the truck moves in 30 s. */
	double ParkedCreep(double Grade, double CargoT, double Sign)
	{
		Terrain G = SlopedGround(Sign * Grade);
		Rig R;
		InitGameYak(R, G, CargoT);
		R.In.bParkingBrake = true; R.In.bIgnition = false; R.In.bAutomatic = false;
		R.In.ForceGear = 0; R.Step(); R.In.ForceGear = INT32_MIN;
		R.Run(3.0);
		const V3 P0 = R.B.Origin;
		R.Run(30.0);
		return (R.B.Origin - P0).Size();
	}

	struct Descent { double MeanKmh = 0.0, MaxKmh = 0.0, MeanPedal = 0.0, PeakTempC = 0.0, EndEff = 1.0; int Gear = 0; };

	/** A laden descent at a held speed: the exhaust brake at full level in the gear that keeps the engine near its rated speed (bTallestGear: the tallest gear with the engine at or over its torque
	 *  peak, where the service brake does the most), the service brake from a driver's PI rule as needed (none when bServiceAllowed is false: the endurance brake alone, R13 type-IIA). Km of road at
	 *  Grade (positive = down). The high range. */
	Descent Descend(double Grade, double Kmh, double Km, double CargoT, bool bServiceAllowed, bool bTallestGear = false)
	{
		Terrain G = SlopedGround(-Grade);
		Rig R;
		InitGameYak(R, G, CargoT);
		const double V = Kmh / 3.6;
		int Gear = 1;
		for (int K = static_cast<int>(R.S.GearRatios.size()); K >= 1; --K)
		{
			const double Rpm = V / R.S.DriveRadius * R.S.GearRatios[K - 1] * R.S.TransferHigh * R.S.FinalDrive / RpmToRad;
			if (Rpm >= (bTallestGear ? R.S.PeakTorqueRpm : 0.95 * R.S.RatedRpm)) { Gear = K; break; }
		}
		Rolling(R, Kmh, Gear);
		R.In.EngineBrakeLevel = R.S.EngineBrakeLevels;
		Descent D;
		D.Gear = Gear;
		double Integ = 0.0, SumV = 0.0, SumP = 0.0;
		int N = 0;
		const V3 P0 = R.B.Origin;
		while ((R.B.Origin - P0).Size() < Km * 1000.0 && R.Time < 3600.0)
		{
			const double Err = R.SpeedMs() - V;
			Integ = Clamp(Integ + 0.05 * Err * R.Dt, 0.0, 1.0);
			R.In.Brake = bServiceAllowed ? Clamp(0.3 * Err + Integ, 0.0, 1.0) : 0.0;
			R.Step();
			SumV += R.SpeedKmh(); SumP += R.In.Brake; ++N;
			D.MaxKmh = std::max(D.MaxKmh, R.SpeedKmh());
			D.PeakTempC = std::max(D.PeakTempC, R.Veh->Output().BrakeTempMax);
		}
		D.MeanKmh = SumV / std::max(1, N);
		D.MeanPedal = SumP / std::max(1, N);
		D.EndEff = R.Veh->Output().BrakeEffectiveness;
		return D;
	}
}

namespace
{
	struct CirclePoint { double LatG = 0.0, RoadWheelDeg = 0.0, RollDeg = 0.0; };
	struct Circle { std::vector<CirclePoint> Pts; double LimitG = 0.0; bool bLifted = false, bSlid = false; };

	/** ISO 4138 constant-radius steady-state circular driving: the truck holds a circle of Radius m (the steering closed on the yaw rate the circle asks for), the speed raised in steps; at each
	 *  steady state the lateral acceleration, the mean road-wheel angle of the steered axle and the roll angle. Stops when the inner wheels lift or the truck leaves the circle. */
	Circle CircleRun(double Radius, double CargoT, double Mu = 1.0)
	{
		Terrain G = FlatGround();
		G.Mu = [Mu](double, double) { return Mu; };
		Rig R;
		InitGameYak(R, G, CargoT);
		R.In.bParkingBrake = true; R.Run(0.5); R.In.bParkingBrake = false;
		R.B.V = R.B.R.Fwd * 4.0; R.Veh->OnTeleport(4.0);
		const double MaxDeg = R.S.Axles[0].MaxSteerDeg;
		double Steer = std::atan(R.S.SteerWheelbase / Radius) / Deg2Rad(MaxDeg), Integ = 0.0;
		Circle C;
		for (double V = 4.0; V <= 22.0; V += 1.0)
		{
			double SumG = 0.0, SumD = 0.0, SumR = 0.0;
			int N = 0;
			for (int I = 0; I < 120 * 12; ++I)
			{
				R.In.Throttle = Clamp(0.4 + 0.6 * (V - R.SpeedMs()), 0.0, 1.0);
				R.In.Brake = R.SpeedMs() > V + 0.5 ? 0.2 : 0.0;
				const double YawWant = R.SpeedMs() / Radius;
				Integ = Clamp(Integ + 0.6 * (YawWant - R.B.W.Z) * R.Dt, -1.0, 1.0);
				R.In.Steer = Clamp(Steer + 2.0 * (YawWant - R.B.W.Z) + Integ, -1.0, 1.0);
				R.Step();
				if (I >= 120 * 8)
				{
					const VehicleOut& O = R.Veh->Output();
					SumG += R.SpeedMs() * R.B.W.Z / Gravity; SumD += Rad2Deg(0.5 * (O.Wheels[0].SteerRad + O.Wheels[1].SteerRad)); SumR += R.RollDeg(); ++N;
				}
			}
			const VehicleOut& O = R.Veh->Output();
			double Inner = 1e9;
			{
				double L = 0.0, Rr = 0.0;
				for (size_t K = 0; K < O.Wheels.size(); ++K) (K % 2 == 0 ? L : Rr) += O.Wheels[K].Load;
				Inner = std::min(L, Rr);
			}
			const double PathR = R.SpeedMs() / std::max(1e-3, std::fabs(R.B.W.Z));
			C.Pts.push_back(CirclePoint{ SumG / N, SumD / N, std::fabs(SumR / N) });
			C.LimitG = std::max(C.LimitG, std::fabs(SumG / N));
			if (Inner < 0.03 * R.MassKg * Gravity / 2.0) { C.bLifted = true; break; }
			if (PathR > Radius * 1.25 || std::fabs(R.In.Steer) >= 0.999) { C.bSlid = true; break; }
		}
		return C;
	}

	/** Slope of road-wheel angle against lateral acceleration over the points under MaxG (least squares): the understeer gradient of ISO 4138 plus the kinematic part, deg / g; and the roll gradient. */
	void Gradients(const Circle& C, double MaxG, double& SteerDegPerG, double& RollDegPerG)
	{
		double Sx = 0, Sy = 0, Sxx = 0, Sxy = 0, Sr = 0; int N = 0;
		for (const CirclePoint& P : C.Pts) if (std::fabs(P.LatG) <= MaxG) { const double X = std::fabs(P.LatG); Sx += X; Sy += std::fabs(P.RoadWheelDeg); Sxx += X * X; Sxy += X * std::fabs(P.RoadWheelDeg); Sr += P.RollDeg / std::max(1e-3, X); ++N; }
		const double Den = N * Sxx - Sx * Sx;
		SteerDegPerG = std::fabs(Den) > 1e-9 ? (N * Sxy - Sx * Sy) / Den : 0.0;
		RollDegPerG = N > 0 ? Sr / N : 0.0;
	}
}

// ---- ISO 4138 constant radius (40 m): the understeer gradient (the road-wheel angle the truck needs per g over the kinematic angle) and the roll gradient, the lateral acceleration at the limit
HTS_TEST(Validation_Steady_State_Circle_ISO_4138)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		const Circle C = CircleRun(40.0, Cargo);
		double K = 0.0, Roll = 0.0;
		Gradients(C, 0.3, K, Roll);
		std::printf("    40 m circle, cargo %4.1f t: understeer gradient %.2f deg/g at the road wheels, roll gradient %.1f deg/g, limit %.2f g (%s)\n", Cargo, K, Roll, C.LimitG, C.bLifted ? "inner wheels lifted" : C.bSlid ? "left the circle" : "end of the speed range");
		if (HtsTest::G.bVerbose) for (const CirclePoint& P : C.Pts) std::printf("      %.3f g  %.2f deg  roll %.2f deg\n", P.LatG, P.RoadWheelDeg, P.RollDeg);
	}
}

// ---- a lane change: one period of a sine on the steering (2.5 s, ISO 14791 / SAE J2179 style) at 80 km/h, sized to about 0.15 g of lateral acceleration: the yaw and roll response
HTS_TEST(Validation_Lane_Change)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		double Amp = 0.03;
		for (int Pass = 0; Pass < 3; ++Pass)
		{
			Terrain G = FlatGround();
			Rig R;
			InitGameYak(R, G, Cargo);
			Rolling(R, 80.0, 8);
			R.In.bAutomatic = true;
			double PeakG = 0.0, PeakRoll = 0.0, PeakYaw = 0.0;
			const double Y0 = R.B.Origin.Y, T0 = R.Time;
			while (R.Time < T0 + 6.0)
			{
				const double T = R.Time - T0;
				R.In.Throttle = Clamp(0.5 + 0.3 * (80.0 / 3.6 - R.SpeedMs()), 0.0, 1.0);
				R.In.Steer = T < 2.5 ? Amp * std::sin(TwoPi * T / 2.5) : 0.0;
				R.Step();
				PeakG = std::max(PeakG, std::fabs(R.SpeedMs() * R.B.W.Z / Gravity));
				PeakRoll = std::max(PeakRoll, std::fabs(R.RollDeg()));
				PeakYaw = std::max(PeakYaw, std::fabs(Rad2Deg(R.B.W.Z)));
			}
			if (Pass < 2) { Amp *= 0.15 / std::max(0.01, PeakG); continue; }
			std::printf("    lane change at 80 km/h, cargo %4.1f t: steer %.3f of the lock, peak %.2f g, yaw rate %.1f deg/s, roll %.2f deg (%.1f deg/g), lateral offset %.2f m\n", Cargo, Amp, PeakG, PeakYaw, PeakRoll,
				PeakRoll / std::max(0.01, PeakG), R.B.Origin.Y - Y0);
		}
	}
}

// ---- acceleration and the steepest start, laden (the empty truck's starts: StopStart_Steep_Pull_Away_Uses_The_Peak_Of_The_Tyres)
HTS_TEST(Validation_Acceleration_And_Laden_Start)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameYak(R, G, Cargo);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		double T40 = -1.0, T60 = -1.0;
		const double T0 = R.Time;
		while (R.Time < T0 + 90.0 && T60 < 0.0) { R.Step(); if (T40 < 0.0 && R.SpeedKmh() >= 40.0) T40 = R.Time - T0; if (R.SpeedKmh() >= 60.0) T60 = R.Time - T0; }
		std::printf("    cargo %4.1f t, flat, full throttle: 0-40 km/h %.1f s, 0-60 km/h %.1f s\n", Cargo, T40, T60);
	}
	double Best = 0.0;
	for (double Grade = 0.10; Grade <= 0.45; Grade += 0.02)
	{
		Terrain G = SlopedGround(Grade);
		Rig R;
		InitGameYak(R, G, YakCargoT);
		R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		const V3 P0 = R.B.Origin;
		R.Run(20.0);
		if (Dot(R.B.Origin - P0, R.B.R.Fwd) > 5.0 && R.SpeedMs() > 0.5) Best = Grade; else break;
	}
	std::printf("    laden 24.0 t, dry asphalt, open differentials: the steepest start %.0f %%\n", Best * 100.0);
}

// ---- the KrAZ-250's own figures (AutoKrAZ catalogue, the 2022-04-12 archive of autokraz.com.ua/acat/acat_ru/info/17/216/model.html, read 2026-10-27): the Yak is that truck. The conditions of the
// catalogue's tests are not printed; Soviet control tests were run at the gross mass (24 t), which is what these drives use
HTS_TEST(Validation_Yak_Maker_Catalogue_Figures)
{
	// coast-down from 50 km/h, 700 m: neutral, level road
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameYak(R, G, 12.8);
		Rolling(R, 50.0, 0);
		const double V0 = R.SpeedKmh();
		const V3 P0 = R.B.Origin;
		while (R.SpeedKmh() > 1.0 && R.Time < 400.0) R.Step();
		const double D = Dot(R.B.Origin - P0, R.B.R.Fwd) * (50.0 / V0) * (50.0 / V0);         // scaled to exactly 50 km/h at the same deceleration law
		HTS_VBAND("coast-down from 50 km/h, 24 t (m): catalogue 700", D, 665.0, 735.0);
	}
	// the stop from 40 km/h: 17.2 m (the brake's build-up included)
	{
		const StopRun S = Stop(40.0, 12.8);
		HTS_VBAND("stop from 40 km/h, 24 t (m): within the catalogue's norm of 17.2", S.Dist * (40.0 / S.V0Kmh) * (40.0 / S.V0Kmh), 13.5, 17.2);
	}
	// the turning radius at full lock: 12 m by the outer wheel, 13 m overall
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameYak(R, G, 0.0);
		R.In.bParkingBrake = true; R.Run(0.5); R.In.bParkingBrake = false;
		R.In.Steer = 1.0;
		const double T0 = R.Time;
		std::vector<V3> Pts;
		while (R.Time < T0 + 40.0)
		{
			R.In.Throttle = Clamp(0.3 + 0.5 * (2.0 - R.SpeedMs()), 0.0, 1.0);
			R.Step();
			if (R.Time > T0 + 15.0) { const V3 Wo = R.B.Origin + R.B.R.Rotate(V3(R.S.Axles[0].X, -R.S.Axles[0].HalfTrack, 0.0)); Pts.push_back(Wo); }      // the outer front wheel of a right turn is the left one
		}
		// the radius of the circle through the outer wheel's points: the mean distance from their centroid
		V3 C;
		for (const V3& P : Pts) C += P;
		C = C * (1.0 / std::max<size_t>(1, Pts.size()));
		double Rm = 0.0;
		for (const V3& P : Pts) Rm += std::hypot(P.X - C.X, P.Y - C.Y);
		Rm /= std::max<size_t>(1, Pts.size());
		HTS_VBAND("turning radius of the outer front wheel at full lock (m): catalogue 12", Rm, 11.5, 12.5);
	}
	// 0-60 km/h: 60 s; the top speed 75 km/h (the catalogue's gearing, 0.66 x 1.23 x 8.21 = 6.66:1, turns 2100 rpm into 62-65 km/h on these tyres: the catalogue's two numbers disagree)
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameYak(R, G, 12.8);
		R.In.Brake = 1.0; R.Run(1.0); R.In.Brake = 0.0;
		R.In.Throttle = 1.0;
		double T60 = -1.0;
		const double T0 = R.Time;
		while (R.Time < T0 + 150.0) { R.Step(); if (T60 < 0.0 && R.SpeedKmh() >= 60.0) T60 = R.Time - T0; }
		HTS_VBAND("0-60 km/h at 24 t (s): catalogue 60", T60, 45.0, 75.0);
		HTS_VBAND("top speed at 24 t on the flat (km/h): catalogue 75, its gearing 62-70", R.SpeedKmh(), 60.0, 75.0);
	}
	// the steepest grade: 35 % (laden, the low range)
	{
		double Best = 0.0;
		for (double Grade = 0.25; Grade <= 0.45; Grade += 0.02)
		{
			Terrain G = SlopedGround(Grade);
			Rig R;
			InitGameYak(R, G, 12.8);
			R.In.Brake = 1.0; R.Run(1.5); R.In.Brake = 0.0;
			R.In.Throttle = 1.0;
			const V3 P0 = R.B.Origin;
			R.Run(25.0);
			if (Dot(R.B.Origin - P0, R.B.R.Fwd) > 5.0 && R.SpeedMs() > 0.3) Best = Grade; else break;
		}
		HTS_VBAND("steepest start at 24 t, dry (%): catalogue 35", Best * 100.0, 35.0, 60.0);
	}
}

// ---- UN R13 type-0 and FMVSS 121: stops at the laden and the empty mass, the engine disconnected, no ABS (the game's Yak)
HTS_TEST(Validation_Service_Brake_Stops)
{
	// UN R13 (the EU Official Journal text of 2016), Annex 4 type-0 for N3: 60 km/h, the mean fully developed deceleration at least 5.0 m/s2, laden and unladen; FMVSS 121 (49 CFR 571.121, eCFR)
	// S5.3.1 Table II: a single-unit truck stops from 60 mph in 310 ft (94.5 m) loaded, 335 ft (102.1 m) unloaded. The Yak has no ABS (the old truck): unladen, its fixed-force brakes lock wheels
	const StopRun L60 = Stop(60.0, 12.8), E60 = Stop(60.0, 0.0), L96 = Stop(96.56, 12.8), E96 = Stop(96.56, 0.0);
	std::printf("    R13 60 km/h: laden %.1f m (MFDD %.2f), empty %.1f m (MFDD %.2f%s); FMVSS 60 mph: laden %.1f m, empty %.1f m%s\n", L60.Dist, L60.Mfdd, E60.Dist, E60.Mfdd, E60.bLocked ? ", wheels locked" : "",
		L96.Dist * (96.56 / L96.V0Kmh) * (96.56 / L96.V0Kmh), E96.Dist * (96.56 / E96.V0Kmh) * (96.56 / E96.V0Kmh), E96.bLocked ? " (wheels locked)" : "");
	HTS_VBAND("R13 type-0 N3, laden 24 t, MFDD (m/s2): at least 5.0", L60.Mfdd, 5.0, 6.5);
	HTS_VBAND("R13 type-0 N3, empty 11.2 t, MFDD (m/s2): at least 5.0", E60.Mfdd, 5.0, 8.0);
	HTS_VBAND("FMVSS 121, 60 mph, laden (m): at most 94.5", L96.Dist * (96.56 / L96.V0Kmh) * (96.56 / L96.V0Kmh), 60.0, 94.5);
	HTS_VBAND("FMVSS 121, 60 mph, empty (m): at most 102.1", E96.Dist * (96.56 / E96.V0Kmh) * (96.56 / E96.V0Kmh), 40.0, 102.1);
}

// ---- UN R13 / FMVSS 121: the parking brake holds the laden truck on a grade, up and down, with the engine off
HTS_TEST(Validation_Parking_Brake_Holds_On_Grades)
{
	// UN R13 Annex 4 2.3.1: the parking brake holds the laden vehicle on 18 %; FMVSS 121 S5.6: 20 %
	for (const double Grade : { 0.18, 0.20 })
		for (const double Cargo : { 0.0, YakCargoT })
		{
			const double Up = ParkedCreep(Grade, Cargo, 1.0), Down = ParkedCreep(Grade, Cargo, -1.0);
			std::printf("    parking brake alone on %2.0f %%, cargo %4.1f t: moved %.3f m facing up, %.3f m facing down in 30 s\n", Grade * 100.0, Cargo, Up, Down);
			HTS_CHECK_MSG(Up < 0.05 && Down < 0.05, "the parking brake holds on " + HtsTest::Show(Grade * 100.0) + " % with " + HtsTest::Show(Cargo) + " t");
		}
}

// ---- UN R13 type-II (6 % for 6 km at 30 km/h, laden, the endurance brake allowed) and type-IIA (7 % for 6 km at 30 km/h with the endurance brake alone)
HTS_TEST(Validation_Descents_Type_II_And_IIA)
{
	// R13 Annex 4 1.4: a gear that keeps the engine under its maximum speed; here the tallest one with the engine over its torque peak (the KrAZ: fourth, 1470 rpm at 30 km/h; in third the flap alone holds
	// the truck at 23 km/h and the service brakes would not work at all). After type II the brakes must still give 75 % of the prescribed type-0 figure:
	// here the drums stay under the GSRS limit (260 C, where our fade starts). Type IIA (1.5): the endurance brake alone holds 30 km/h on 7 % (the KrAZ's engine drag and exhaust flap, about 580 Nm
	// at 2240 rpm, are 16 kN through third against the 13.6 kN the laden truck needs; the KrAZ itself predates R13)
	const Descent D2 = Descend(0.06, 30.0, 6.0, YakCargoT, true, true);
	std::printf("    type-II  6 %% 6 km at 30 km/h laden, exhaust brake + service: gear %d, mean %.1f km/h, max %.1f, mean pedal %.2f, drums up to %.0f C, effectiveness at the end %.2f\n", D2.Gear, D2.MeanKmh, D2.MaxKmh, D2.MeanPedal, D2.PeakTempC, D2.EndEff);
	HTS_VBAND("R13 type II: mean speed (km/h)", D2.MeanKmh, 25.0, 32.0);
	HTS_VBAND("R13 type II: drum peak (C), under the GSRS 260 C", D2.PeakTempC, 0.0, 260.0);
	HTS_VBAND("R13 type II: brake effectiveness at the end", D2.EndEff, 0.95, 1.0);
	const Descent D2a = Descend(0.07, 30.0, 6.0, YakCargoT, false);
	std::printf("    type-IIA 7 %% 6 km at 30 km/h laden, exhaust brake alone: gear %d, mean %.1f km/h, max %.1f km/h\n", D2a.Gear, D2a.MeanKmh, D2a.MaxKmh);
	HTS_VBAND("R13 type IIA, the exhaust flap alone: mean speed (km/h)", D2a.MeanKmh, 20.0, 33.0);
	HTS_VBAND("R13 type IIA: fastest (km/h)", D2a.MaxKmh, 0.0, 35.0);
}
