// Test harness of the vehicle core: an analytic ground, a 6-degree-of-freedom rigid body integrated like the physics engine does (semi-implicit Euler, 1/120 s),
// and the vehicle specs of the game (KrAZ-250 family, Monal tractor) as plain structs. Nothing here needs Unreal.
#pragma once

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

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
			if (FPrev <= 0.0) { Out.Dist = 0.0; Out.Point = From; Out.Normal = NormalAt(From.X, From.Y); Out.Mu = Mu(From.X, From.Y) * SurfaceOf(Surf(From.X, From.Y)).Mu; Out.RollMul = SurfaceOf(Surf(From.X, From.Y)).RollMul; return true; }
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
	inline Spec MakeKrazSpec(bool bSlip = false)
	{
		Spec S;
		AxleSpec Front; Front.X = 3.389; Front.HalfTrack = 1.0866; Front.TyreRadius = 0.5468; Front.TyreWidth = 0.329; Front.bSteered = true; Front.MaxSteerDeg = 36.0; Front.Travel = 0.22; Front.AntiRoll = 0.8;
		AxleSpec Mid; Mid.X = -1.530; Mid.HalfTrack = 1.033; Mid.TyreRadius = 0.5461; Mid.TyreWidth = 0.677; Mid.bDriven = true; Mid.bParkingBrake = true; Mid.Travel = 0.24;
		AxleSpec Rear = Mid; Rear.X = -2.981;
		S.Axles = { Front, Mid, Rear };
		S.TyreGrip = 0.8; S.RollingResistance = 0.009; S.DragArea = 7.6;
		S.PeakTorqueNm = 1570.0; S.Horsepower = 400.0; S.bTurbo = true;
		S.IdleRpm = 600.0; S.PeakTorqueRpm = 1300.0; S.RatedRpm = 1900.0; S.RedlineRpm = 2200.0;
		S.GearRatios = { 11.2, 7.9, 5.6, 4.0, 2.9, 2.05, 1.45, 1.0, 0.75 };
		S.ReverseRatio = 11.0; S.FinalDrive = 5.11; S.DrivetrainEfficiency = 0.87; S.ShiftTime = 0.6;
		S.UpshiftRpm = 1850.0; S.UpshiftRpmLight = 1450.0; S.DownshiftRpm = 1000.0; S.ClutchEngageRpm = 850.0; S.StartGear = 1; S.GovernorKmh = 85.0;
		S.MaxBrakeDecelG = 0.40; S.BrakeApplyTime = 0.5; S.bABS = false; S.ParkingBrakeG = 0.3; S.EngineBrakeLevels = 3; S.ExhaustBrakeTorqueFraction = 0.7;
		S.SteerWheelbase = S.Axles[0].X - 0.5 * (S.Axles[1].X + S.Axles[2].X);
		S.bSlipDriveline = bSlip;
		S.bHillStartAssist = bSlip;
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

		void Init(const Spec& InSpec, double Mass, const V3& Cog, const Terrain& G, double X, double Y, double YawRad, double DropHeight = 0.12)
		{
			S = InSpec;
			Veh = std::make_unique<Vehicle>(S);
			Ground = &G;
			MassKg = Mass;
			CogLocal = Cog;
			Veh->SetMassLayout(MassKg, CogLocal);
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
			const ForceTorque FT = Veh->Step(B, In, Ground->AsFn(), Dt);
			Force = FT.Force; Torque = FT.Torque;
			const V3 F = FT.Force + V3(0, 0, -MassKg * Gravity);
			B.V += F * (Dt / MassKg);
			// angular: body-frame Euler equations with the diagonal inertia
			const V3 TauL = B.R.Unrotate(FT.Torque);
			const V3 WL = B.R.Unrotate(B.W);
			const V3 IW(Inertia.X * WL.X, Inertia.Y * WL.Y, Inertia.Z * WL.Z);
			const V3 Gyro = Cross(WL, IW);
			const V3 AlphaL((TauL.X - Gyro.X) / Inertia.X, (TauL.Y - Gyro.Y) / Inertia.Y, (TauL.Z - Gyro.Z) / Inertia.Z);
			B.W += B.R.Rotate(AlphaL) * Dt;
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
	inline void InitKraz(Rig& R, const Terrain& G, double X = 0.0, double Y = 0.0, double YawRad = 0.0, double CargoT = 0.0, double FrontShare = 0.37, bool bSlip = false)
	{
		const Spec S = MakeKrazSpec(bSlip);
		const double Kerb = 12.7;
		V3 Cog = CogFromFrontShare(S, FrontShare, 1.25);
		double Mass = Kerb * 1000.0;
		if (CargoT > 0.0)
		{
			const V3 CargoAt(-1.85, 0.0, 1.9);
			Cog = (Cog * Kerb + CargoAt * CargoT) / (Kerb + CargoT);
			Mass += CargoT * 1000.0;
		}
		R.Init(S, Mass, Cog, G, X, Y, YawRad);
	}
}
