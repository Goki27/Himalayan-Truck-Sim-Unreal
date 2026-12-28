// Test harness of the vehicle core: an analytic ground, a 6-degree-of-freedom rigid body integrated like the physics engine does (semi-implicit Euler, 1/120 s),
// and the vehicle specs of the game (KrAZ-250 family, Monal tractor) as plain structs. Nothing here needs Unreal.
#pragma once

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsVehGrip.h"
#include "Vehicle/Core/HtsVehSurface.h"
#include "Vehicle/Core/HtsVehVehicle.h"

namespace HtsVeh
{
	// ------------------------------------------------------------------------------------------------ ground
	struct Terrain
	{
		virtual ~Terrain() = default;
		std::function<double(double, double)> Height = [](double, double) { return 0.0; };
		std::function<double(double, double)> Mu = [](double, double) { return 1.0; };        // extra friction multiplier on top of the surface
		std::function<Surface(double, double)> Surf = [](double, double) { return Surface::AsphaltDry; };
		std::function<GripEnv(double, double)> Weather;       // when set, the grip of a hit is the game's: GripOf(Surf, Weather) through ApplyGrip (Mu above is then ignored)

		void Finish(double X, double Y, GroundHit& Out) const
		{
			if (Weather) ApplyGrip(Out, Surf(X, Y), Weather(X, Y));
		}

		virtual V3 NormalAt(double X, double Y) const
		{
			constexpr double E = 0.05;
			const double Dx = (Height(X + E, Y) - Height(X - E, Y)) / (2 * E);
			const double Dy = (Height(X, Y + E) - Height(X, Y - E)) / (2 * E);
			return V3(-Dx, -Dy, 1.0).Normalized();
		}

		/** First hit of the segment From -> To with the surface (the segment is a near-vertical suspension trace). */
		virtual bool Ray(const V3& From, const V3& To, GroundHit& Out) const
		{
			const V3 D = To - From;
			auto F = [&](double T) { const V3 P = From + D * T; return P.Z - Height(P.X, P.Y); };
			constexpr int Steps = 24;
			double Prev = 0.0, FPrev = F(0.0);
			if (FPrev <= 0.0) { Out.Dist = 0.0; Out.Point = From; Out.Normal = NormalAt(From.X, From.Y); Out.Mu = Mu(From.X, From.Y) * SurfaceOf(Surf(From.X, From.Y)).Mu; Out.RollMul = SurfaceOf(Surf(From.X, From.Y)).RollMul; Out.Surface = static_cast<int32_t>(Surf(From.X, From.Y)); Finish(From.X, From.Y, Out); return true; }
			for (int I = 1; I <= Steps; ++I)
			{
				const double T = static_cast<double>(I) / Steps;
				const double FT = F(T);
				if (FT <= 0.0)
				{
					double Lo = Prev, Hi = T;
					for (int K = 0; K < 30; ++K) { const double M = 0.5 * (Lo + Hi); if (F(M) > 0.0) Lo = M; else Hi = M; }
					const V3 P = From + D * Hi;
					Out.Dist = D.Size() * Hi;
					Out.Point = V3(P.X, P.Y, Height(P.X, P.Y));
					Out.Normal = NormalAt(P.X, P.Y);
					Out.Mu = Mu(P.X, P.Y) * SurfaceOf(Surf(P.X, P.Y)).Mu;
					Out.RollMul = SurfaceOf(Surf(P.X, P.Y)).RollMul;
					Out.Surface = static_cast<int32_t>(Surf(P.X, P.Y));
					Finish(P.X, P.Y, Out);
					return true;
				}
				Prev = T; FPrev = FT;
			}
			return false;
		}

		GroundFn AsFn() const { return [this](const V3& A, const V3& B, GroundHit& H) { return Ray(A, B, H); }; }
	};

	inline Terrain FlatGround() { return Terrain(); }

	/** A plane climbing Slope (rise / run) along +X, with a cross slope (rise per metre along +Y). */
	inline Terrain SlopedGround(double Slope, double Cross = 0.0)
	{
		Terrain T;
		T.Height = [Slope, Cross](double X, double Y) { return Slope * X + Cross * Y; };
		return T;
	}

	// ------------------------------------------------------------------------------------------------ specs of the game vehicles (plain copies of Data/Vehicles/catalogue.json)
	// The Yak is the real KrAZ-250 (since 2026-10-27, the producer's "make sure everything is real life"): AutoKrAZ catalogue (the 2022-04-12 archive of autokraz.com.ua/acat/acat_ru/info/17/216/model.html):
	// YaMZ-238M2 naturally aspirated V8, 176 kW (240 hp) at 2100 rpm, 883 Nm at 1250-1450; YaMZ-236N 5-speed 5.26 / 2.90 / 1.52 / 1.00 / 0.66, R 5.48; transfer high 1.23, low 2.28; final drive 8.21;
	// 75 km/h. The rest, and every design value: Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 6 (the source table)
	inline Spec MakeYakSpec(bool bSlip = false)
	{
		Spec S;
		AxleSpec Front; Front.X = 3.389; Front.HalfTrack = 1.0866; Front.TyreRadius = 0.5468; Front.TyreWidth = 0.329; Front.bSteered = true; Front.MaxSteerDeg = 30.7; Front.Travel = 0.22; Front.AntiRoll = 0.8;
		AxleSpec Mid; Mid.X = -1.530; Mid.HalfTrack = 1.033; Mid.TyreRadius = 0.5461; Mid.TyreWidth = 0.677; Mid.bDriven = true; Mid.bParkingBrake = true; Mid.Travel = 0.24;
		AxleSpec Rear = Mid; Rear.X = -2.981;
		S.Axles = { Front, Mid, Rear };
		S.TyreGrip = 0.8; S.RollingResistance = 0.012; S.DragArea = 6.0;
		S.PeakTorqueNm = 883.0; S.Horsepower = 240.0; S.bTurbo = false;
		S.IdleRpm = 600.0; S.PeakTorqueRpm = 1250.0; S.RatedRpm = 2100.0; S.RedlineRpm = 2275.0;
		S.EngineInertia = 3.8;
		S.FrictionTorqueFraction = 0.30;    // motoring drag 265 Nm at the rated speed: FHWA GSRS (FHWA-RD-79-116 eq. 23) 73 hp at 1900 rpm for the engines of 1980 = 274 Nm
		S.AltitudeFullPowerM = 0.0; S.AltitudePowerLossPerKm = 0.10;       // a naturally aspirated diesel loses power with the air density from sea level up
		S.GearRatios = { 5.26, 2.90, 1.52, 1.00, 0.66 };
		S.ReverseRatio = 5.48; S.FinalDrive = 8.21; S.TransferHigh = 1.23; S.TransferLow = 2.28; S.DrivetrainEfficiency = 0.85; S.ShiftTime = 0.6;
		S.UpshiftRpm = 1950.0; S.UpshiftRpmLight = 1500.0; S.DownshiftRpm = 1100.0; S.ClutchEngageRpm = 850.0; S.StartGear = 1; S.GovernorKmh = 75.0;
		S.MaxBrakeDecelG = 0.52; S.BrakeApplyTime = 0.45; S.bABS = false; S.ParkingBrakeG = 0.3; S.EngineBrakeLevels = 1; S.ExhaustBrakeTorqueFraction = 0.36;
		S.BrakeLoadSensing = 0.0;           // no load-sensing valve on the old truck (a design value: not in the catalogue)
		S.SteerWheelbase = S.Axles[0].X - 0.5 * (S.Axles[1].X + S.Axles[2].X);
		S.bSlipDriveline = bSlip;
		S.bHillStartAssist = bSlip;
		return S;
	}

	/** The player's first truck, the Tahr 6x4 (catalogue heavy_tahr, D-TRUCK1): a modern Indian-market 28 t rigid of the BS-VI class on the Yak flatbed (its axles and tyres). Primary sources
	 *  (claude_temp/out/sources_fleet.md): BharatBenz 2832CM's OM 926, 236 kW at 2200 rpm, 1250 Nm at 1200-1600, a 9-speed synchromesh, 28,000 kg (S38); the 2828C's 5.375 axle and ABS (S18);
	 *  ZF 9 S 1310 TO's 9.48-0.75, R 8.97 (S40), the on-road overdrive box, the nine spaced evenly (derived: the G 131's own are not published); the inner lock 44 deg from the 2828C's 15.5 m
	 *  turning circle at 4275 mm (derived). The launch box (9 S 1317 TD, 14.10-1.00) was tried: its crawler first ends at 6.5 km/h and the laden truck stayed in it on 20 %.
	 *  Design values: the turbo's 0.35 s (a variable-geometry turbo), the engine's 2.1 kg m2 (3.9 x 1250 / 2300), its 15 % motoring drag, the 0.55 g of the brakes (R13 type-0 asks 0.51). */
	inline Spec MakeTahrSpec(bool bSlip = true)
	{
		Spec S;
		AxleSpec Front; Front.X = 3.3894; Front.HalfTrack = 1.0866; Front.TyreRadius = 0.5468; Front.TyreWidth = 0.329; Front.bSteered = true; Front.MaxSteerDeg = 44.0; Front.Travel = 0.22; Front.AntiRoll = 0.8;
		AxleSpec Mid; Mid.X = -1.5305; Mid.HalfTrack = 0.930; Mid.TyreRadius = 0.5461; Mid.TyreWidth = 0.635; Mid.bDriven = true; Mid.bParkingBrake = true; Mid.Travel = 0.24;
		AxleSpec Rear = Mid; Rear.X = -2.9813;
		S.Axles = { Front, Mid, Rear };
		S.TyreGrip = 0.8; S.RollingResistance = 0.006; S.DragArea = 6.0;          // rolling: Wong 0.006-0.010 for truck tyres on concrete, the low end of a modern radial: 8.2 kg/t at 80 km/h with the speed gain (EU C3 stage-1 cap 8.0, ISO 28580; B3 coast-down)
		S.PeakTorqueNm = 1250.0; S.Horsepower = 236.0 / 0.7457; S.bTurbo = true; S.TurboLag = 0.35; S.TurboOffTorque = 0.4;
		S.IdleRpm = 600.0; S.PeakTorqueRpm = 1200.0; S.RatedRpm = 2200.0; S.RedlineRpm = 2400.0;
		S.EngineInertia = 2.1; S.FrictionTorqueFraction = 0.15; S.RevUpTime = 1.0;
		S.AltitudeFullPowerM = 1000.0; S.AltitudePowerLossPerKm = 0.05;
		S.GearRatios = { 9.48, 6.90, 5.03, 3.66, 2.67, 1.94, 1.41, 1.03, 0.75 };
		S.ReverseRatio = 8.97; S.FinalDrive = 5.375; S.TransferHigh = 1.0; S.TransferLow = 0.0; S.DrivetrainEfficiency = 0.88; S.ShiftTime = 0.6;
		S.UpshiftRpm = 1900.0; S.UpshiftRpmLight = 1400.0; S.DownshiftRpm = 1100.0; S.ClutchEngageRpm = 1100.0; S.StartGear = 2; S.GovernorKmh = 80.0;
		S.AutoShiftTime = 0.35;
		S.MaxBrakeDecelG = 0.55; S.BrakeApplyTime = 0.45; S.bABS = true; S.ParkingBrakeG = 0.3; S.EngineBrakeLevels = 2; S.ExhaustBrakeTorqueFraction = 0.45;
		S.SteerWheelbase = S.Axles[0].X - 0.5 * (S.Axles[1].X + S.Axles[2].X);
		S.bSlipDriveline = bSlip;
		S.bHillStartAssist = bSlip;
		return S;
	}

	/** The Monal 6x4 day cab tractor of the game (HtsVehicleSpec.cpp MakeMonal6x4), fifth wheel at (-3.1, 0, 1.39), 9.1 t. */
	inline Spec MakeMonalSpec(bool bSlip = true)
	{
		Spec S;
		AxleSpec Front; Front.X = 3.096; Front.HalfTrack = 1.0628; Front.TyreRadius = 0.5479; Front.TyreWidth = 0.383; Front.bSteered = true; Front.MaxSteerDeg = 38.0; Front.Travel = 0.22; Front.AntiRoll = 0.8;
		AxleSpec Mid; Mid.X = -2.297; Mid.HalfTrack = 0.997; Mid.TyreRadius = 0.5479; Mid.TyreWidth = 0.672; Mid.bDriven = true; Mid.bParkingBrake = true; Mid.Travel = 0.24;
		AxleSpec Rear = Mid; Rear.X = -3.707;
		S.Axles = { Front, Mid, Rear };
		S.TyreGrip = 0.8; S.RollingResistance = 0.008; S.DragArea = 8.5;
		S.PeakTorqueNm = 2305.0; S.Horsepower = 475.0; S.bTurbo = true;
		S.IdleRpm = 600.0; S.PeakTorqueRpm = 1000.0; S.RatedRpm = 1700.0; S.RedlineRpm = 2100.0;       // the Cat CT13 (Cat's CT680 page): 475 hp at 1700 rpm, 2304 Nm at 1000 rpm
		S.GearRatios = { 12.57, 8.38, 6.22, 4.57, 3.4, 2.46, 2.0, 1.83, 1.48, 1.34, 1.09, 1.0, 0.82 };
		S.ReverseRatio = 12.08; S.FinalDrive = 4.1; S.DrivetrainEfficiency = 0.88; S.ShiftTime = 1.0;
		S.UpshiftRpm = 1700.0; S.UpshiftRpmLight = 1350.0; S.DownshiftRpm = 1050.0; S.ClutchEngageRpm = 900.0; S.StartGear = 2; S.GovernorKmh = 80.0;
		S.MaxBrakeDecelG = 0.43; S.BrakeApplyTime = 0.45; S.bABS = true; S.ParkingBrakeG = 0.3; S.EngineBrakeLevels = 3; S.ExhaustBrakeTorqueFraction = 0.75;       // ABS: FMVSS 121 and UN R13 5.2.1.22
		S.BrakeRefMass = 9100.0;
		S.SideDragArea = 1.2 * (8.3 * 0.7 + 4.0 * 2.3); S.SideAreaHeight = 1.9;
		S.SteerWheelbase = S.Axles[0].X - 0.5 * (S.Axles[1].X + S.Axles[2].X);
		S.bSlipDriveline = bSlip;
		S.bHillStartAssist = bSlip;
		return S;
	}

	/** The 13.6 m box semi-trailer of the game (MakeBox136): tandem at -9.81 / -11.01, kingpin at the origin, no engine (the legacy wheel model), brakes sized for 7.4 t + 24 t. */
	inline Spec MakeBoxTrailerSpec()
	{
		Spec S;
		S.bHasEngine = false;
		AxleSpec A1; A1.X = -9.8113; A1.HalfTrack = 0.8054; A1.TyreRadius = 0.5403; A1.TyreWidth = 0.574; A1.bParkingBrake = true; A1.Travel = 0.22; A1.DampingBump = 0.3; A1.DampingRebound = 0.45; A1.AntiRoll = 1.0;
		AxleSpec A2 = A1; A2.X = -11.0142;
		S.Axles = { A1, A2 };
		S.TyreGrip = 0.8; S.RollingResistance = 0.007; S.DragArea = 2.0;
		S.MaxBrakeDecelG = 0.45; S.BrakeApplyTime = 0.6; S.ParkingBrakeG = 0.3;
		S.BrakeRefMass = 31400.0;
		S.SideDragArea = 1.2 * 13.8 * 2.8; S.SideAreaHeight = 1.26 + 1.4;
		S.Kingpin = V3(0.0, 0.0, 1.26);
		S.SteerWheelbase = 5.0;
		S.bSlipDriveline = false;
		return S;
	}

	/** The Yak 6x4 as the game builds it (FHtsVehicleSim::ToCoreSpec on the catalogue entry heavy_yak with the UPROPERTY defaults): slip driveline, traction control and hill-start hold on (assists
	 *  of the game's automatic: the real KrAZ-250 had neither, a design value), the feel profile over the asset's axles, brakes sized for the gross mass (24 t: kerb 11.2 + 12.8 of cargo) with no
	 *  load-sensing valve, the side area of the body and cab boxes. */
	inline Spec MakeGameYakSpec()
	{
		Spec S = MakeYakSpec(true);
		S.bTractionControl = true;
		S.bHillStartAssist = true;
		S.BrakeRefMass = 24000.0;           // the gross mass of the catalogue
		const double A1 = 6.159 * 2.311, A2 = 2.85 * 1.771;
		S.SideDragArea = 1.2 * (A1 + A2);
		S.SideAreaHeight = (A1 * 2.106 + A2 * 1.885) / (A1 + A2);
		ApplyFeel(S, FeelProfile());
		return S;
	}

	/** Centre of gravity (vehicle space) of a 3-axle truck from the share of the weight on the steer axle (lever rule, as the sim computes the loads). */
	inline V3 CogFromFrontShare(const Spec& S, double FrontShare, double Height)
	{
		const double XA = S.Axles[0].X;
		double XB = 0.0;
		for (size_t I = 1; I < S.Axles.size(); ++I) XB += S.Axles[I].X;
		XB /= static_cast<double>(S.Axles.size() - 1);
		return V3(XB + FrontShare * (XA - XB), 0.0, Height);
	}

	// the Yak = the KrAZ-250 (AutoKrAZ catalogue): chassis 9.2 t with 4.58 t on the front axle, gross 24.0 t with 6.0 t on it (25 %); the flatbed body (about 2 t, a design value) sits over the tandem: kerb 11.2 t
	// with 43.6 % on the front axle; 12.8 t of cargo centred at x -1.76 m, 2.0 m up gives the catalogue's 25 % at the gross mass (and a laden centre of gravity 1.65 m up)
	constexpr double YakKerbT = 11.2, YakCargoT = 12.8, YakFrontShare = 0.436;
	// the Tahr: 28,000 kg gross (S38); the kerb of a 28 t Indian 6x4 rigid with a flatbed is not published: 9.5 t, 45 % on the steer axle of a cab-over (design values); the cargo on the same flatbed
	constexpr double TahrKerbT = 9.5, TahrCargoT = 18.5, TahrFrontShare = 0.45;
	inline V3 YakCargoAt() { return V3(-1.764, 0.0, 2.0); }
	/** The Yak's centre of gravity with this much cargo (tonnes; over 12.8 t is an overload the tests may ask for). */
	inline V3 YakCog(const Spec& S, double CargoT = 0.0)
	{
		const V3 Empty = CogFromFrontShare(S, YakFrontShare, 1.25);
		return CargoT > 0.0 ? (Empty * YakKerbT + YakCargoAt() * CargoT) / (YakKerbT + CargoT) : Empty;
	}
	inline double YakMassKg(double CargoT = 0.0) { return (YakKerbT + std::max(0.0, CargoT)) * 1000.0; }

	// ------------------------------------------------------------------------------------------------ rigid body + vehicle
	struct Rig
	{
		Spec S;
		std::unique_ptr<Vehicle> Veh;
		const Terrain* Ground = nullptr;
		double MassKg = 12700.0;
		V3 CogLocal = V3(0, 0, 1.25);
		V3 Inertia = V3(0, 0, 0);          // roll (x), pitch (y), yaw (z) moments, kg m^2, body axes
		BodyState B;
		DriverInput In;
		double Time = 0.0;
		double Dt = 1.0 / 120.0;
		V3 Force, Torque;                  // last step, for tests
		V3 ExtraForce, ExtraTorque;        // a joint's force and torque for the next integration (world, torque about the Com)

		void Init(const Spec& InSpec, double Mass, const V3& Cog, const Terrain& G, double X, double Y, double YawRad, double DropHeight = 0.12)
		{
			S = InSpec;
			Veh = std::make_unique<Vehicle>(S);
			Ground = &G;
			MassKg = Mass - UnsprungTotalKg(S);       // wheel hop: the wheels are their own masses, the body is what is left
			CogLocal = Cog;
			Veh->SetMassLayout(Mass, CogLocal);        // the layout knows the total
			// a box-like inertia of a 9 m x 2.5 m x 3 m vehicle
			Inertia = V3(MassKg * (2.5 * 2.5 + 3.0 * 3.0) / 12.0 * 1.2, MassKg * (9.0 * 9.0 + 3.0 * 3.0) / 12.0, MassKg * (9.0 * 9.0 + 2.5 * 2.5) / 12.0);
			// aligned to the ground under it
			const V3 N = G.NormalAt(X, Y);
			Mat3 R;
			const V3 HeadWorld(std::cos(YawRad), std::sin(YawRad), 0.0);
			R.Up = N;
			R.Fwd = ProjectOnPlane(HeadWorld, N).Normalized();
			R.Right = Cross(R.Up, R.Fwd).Normalized();
			B.R = R;
			B.Origin = V3(X, Y, G.Height(X, Y)) + N * DropHeight;
			B.Mass = MassKg;
			B.V = V3(); B.W = V3();
			UpdateCom();
			In = DriverInput();
			In.bParkingBrake = false;
			Time = 0.0;
		}

		void UpdateCom() { B.Com = B.Origin + B.R.Rotate(CogLocal); }

		/** One physics step: the vehicle's force and torque, gravity, semi-implicit Euler. */
		void Step()
		{
			StepVelocities();
			StepPositions();
		}

		/** The first half of a step: the vehicle's force and torque, gravity, the new velocities (a joint between two rigs corrects them before the positions move). */
		void StepVelocities()
		{
			ComputeForces();
			IntegrateVelocities();
		}

		/** The vehicle's force and torque of this step (Force, Torque). The game's order for a coupled pair: both vehicles compute, the joint solves on the predicted velocities, then both integrate. */
		void ComputeForces()
		{
			const ForceTorque FT = Veh->Step(B, In, Ground->AsFn(), Dt);
			Force = FT.Force; Torque = FT.Torque;
		}

		/** Gravity, the vehicle's force and torque and the extra force and torque of a joint (world, about the Com; cleared here) change the velocities. */
		void IntegrateVelocities()
		{
			const V3 F = Force + ExtraForce + V3(0, 0, -MassKg * Gravity);
			B.V += F * (Dt / MassKg);
			// angular: body-frame Euler equations with the diagonal inertia
			const V3 TauL = B.R.Unrotate(Torque + ExtraTorque);
			ExtraForce = V3(); ExtraTorque = V3();
			const V3 WL = B.R.Unrotate(B.W);
			const V3 IW(Inertia.X * WL.X, Inertia.Y * WL.Y, Inertia.Z * WL.Z);
			const V3 Gyro = Cross(WL, IW);
			const V3 AlphaL((TauL.X - Gyro.X) / Inertia.X, (TauL.Y - Gyro.Y) / Inertia.Y, (TauL.Z - Gyro.Z) / Inertia.Z);
			B.W += B.R.Rotate(AlphaL) * Dt;
		}

		/** Inverse inertia applied to a world vector (the diagonal body-axes inertia). */
		V3 InvInertiaWorld(const V3& W) const
		{
			const V3 L = B.R.Unrotate(W);
			return B.R.Rotate(V3(L.X / Inertia.X, L.Y / Inertia.Y, L.Z / Inertia.Z));
		}

		/** The second half of a step: the positions and the orientation move with the (corrected) velocities. */
		void StepPositions()
		{
			B.Com += B.V * Dt;
			const double Ang = B.W.Size() * Dt;
			if (Ang > 1e-12)
			{
				const V3 Ax = B.W.Normalized();
				const double C = std::cos(Ang), Sn = std::sin(Ang);
				auto Rot = [&](const V3& Vv) { return Vv * C + Cross(Ax, Vv) * Sn + Ax * (Dot(Ax, Vv) * (1.0 - C)); };
				B.R.Fwd = Rot(B.R.Fwd); B.R.Right = Rot(B.R.Right); B.R.Up = Rot(B.R.Up);
				B.R.Orthonormalize();
			}
			B.Origin = B.Com - B.R.Rotate(CogLocal);
			Time += Dt;
		}

		void Run(double Seconds) { const int N = static_cast<int>(Seconds / Dt + 0.5); for (int I = 0; I < N; ++I) Step(); }

		double SpeedKmh() const { return Veh->Output().SpeedMs * 3.6; }
		/** Speed along the ground heading in m/s (horizontal projection is not used: the output's speed is along the body). */
		double SpeedMs() const { return Veh->Output().SpeedMs; }
		double YawDeg() const { double Y, P, R; B.R.ToYawPitchRoll(Y, P, R); return Rad2Deg(Y); }
		double PitchDeg() const { double Y, P, R; B.R.ToYawPitchRoll(Y, P, R); return Rad2Deg(P); }
		double RollDeg() const { double Y, P, R; B.R.ToYawPitchRoll(Y, P, R); return Rad2Deg(R); }
	};

	/** The KrAZ flatbed rig of the game, empty or with cargo (tonnes). */
	inline void InitYak(Rig& R, const Terrain& G, double X = 0.0, double Y = 0.0, double YawRad = 0.0, double CargoT = 0.0, double FrontShare = YakFrontShare, bool bSlip = false)
	{
		const Spec S = MakeYakSpec(bSlip);
		V3 Cog = CogFromFrontShare(S, FrontShare, 1.25);
		if (CargoT > 0.0) Cog = (Cog * YakKerbT + YakCargoAt() * CargoT) / (YakKerbT + CargoT);
		R.Init(S, YakMassKg(CargoT), Cog, G, X, Y, YawRad);
	}

	/** The game's Yak (MakeGameYakSpec) with cargo (tonnes; over 12.8 t is an overload the tests may ask for), the cargo's centre at x -1.76, z 2.0 as the catalogue's laden centre of gravity. */
	/** The game's Tahr (heavy_tahr, as FHtsVehicleSim::ToCoreSpec builds it: the feel profile, traction control, the hill-start hold, brakes sized for the 28 t gross) with cargo (tonnes). */
	inline void InitGameTahr(Rig& R, const Terrain& G, double CargoT = 0.0, double X = 0.0, double Y = 0.0, double YawRad = 0.0)
	{
		Spec S = MakeTahrSpec(true);
		S.bTractionControl = true;
		S.bHillStartAssist = true;
		S.BrakeRefMass = (TahrKerbT + TahrCargoT) * 1000.0;
		const double A1 = 6.159 * 2.311, A2 = 2.85 * 1.771;           // the Yak flatbed's body and cab boxes
		S.SideDragArea = 1.2 * (A1 + A2);
		S.SideAreaHeight = (A1 * 2.106 + A2 * 1.885) / (A1 + A2);
		ApplyFeel(S, FeelProfile());
		const V3 Empty = CogFromFrontShare(S, TahrFrontShare, 1.2);
		const V3 Cog = CargoT > 0.0 ? (Empty * TahrKerbT + YakCargoAt() * CargoT) / (TahrKerbT + CargoT) : Empty;
		R.Init(S, (TahrKerbT + std::max(0.0, CargoT)) * 1000.0, Cog, G, X, Y, YawRad);
	}

	inline void InitGameYak(Rig& R, const Terrain& G, double CargoT = 0.0, double X = 0.0, double Y = 0.0, double YawRad = 0.0)
	{
		const Spec S = MakeGameYakSpec();
		R.Init(S, YakMassKg(CargoT), YakCog(S, CargoT), G, X, Y, YawRad);
	}
}
