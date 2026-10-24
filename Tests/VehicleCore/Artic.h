// A test bed for the articulated lorry: the Monal tractor and the 13.6 m box semi-trailer, two rigid bodies of the harness joined by a ball joint at the fifth wheel (a sequential impulse
// with position correction, like the physics constraint the game will use). The core vehicles are the real ones; only the joint is the harness's. Plain C++, no Unreal.
#pragma once

#include "Harness.h"

namespace HtsVeh
{
	struct Artic
	{
		Rig Tractor, Trailer;
		V3 FifthLocal = V3(-3.1, 0.0, 1.39);       // tractor space
		V3 KingpinLocal = V3(0.0, 0.0, 1.26);      // trailer space
		double Baumgarte = 0.2;
		V3 LastImpulse;                            // N s of the last step: the force at the fifth wheel is this over the time step
		double TrailerMassKg = 0.0;
		bool bRsc = false;                         // the tractor has roll stability control; RscG is the trailer-aware lateral acceleration it holds
		bool bEsc = false;                         // the tractor has yaw stability control
		double RscG = 0.17;

		/** Tractor at X, Y facing YawRad, the trailer hitched behind it with CargoT tonnes (0..24) of cargo at the cog height of the spec (1.76 m empty, 2.36 m full). */
		void Init(const Terrain& G, double X, double Y, double YawRad, double CargoT, bool bAbsTractor = false, bool bAbsTrailer = false)
		{
			Spec St = MakeMonalSpec(true);
			St.bABS = bAbsTractor;
			St.bStabilityControl = bRsc; St.RscLatG = RscG;
			St.bYawControl = bEsc;
			Spec Sl = MakeBoxTrailerSpec();
			Sl.bABS = bAbsTrailer;
			const double TractorKg = 9100.0;
			const V3 TractorCog(0.66, 0.0, 1.15);
			Tractor.Init(St, TractorKg, TractorCog, G, X, Y, YawRad);

			const double Share = Clamp(CargoT / 24.0, 0.0, 1.0);
			TrailerMassKg = 7400.0 + CargoT * 1000.0;
			const V3 TrailerCog(Lerp(-10.41 * 0.6, -10.41 * 0.55, Share), 0.0, Lerp(1.26 + 0.5, 1.26 + 1.1, Share));
			// the kingpin sits on the fifth wheel: the trailer origin is on the ground under it
			const V3 P = FifthWorld();
			Trailer.Init(Sl, TrailerMassKg, TrailerCog, G, P.X, P.Y, YawRad, P.Z - KingpinLocal.Z - G.Height(P.X, P.Y));
			// a 13.6 m x 2.55 m x 2.8 m box with the cargo in it
			const double L = 13.6, W = 2.55, H = 2.8;
			Trailer.Inertia = V3(TrailerMassKg * (W * W + H * H) / 12.0, TrailerMassKg * (L * L + H * H) / 12.0, TrailerMassKg * (L * L + W * W) / 12.0);
			// the weight of the trailer on the kingpin by the lever rule: the tractor's springs are sized for it
			const double XAxles = -0.5 * (9.8113 + 11.0142);
			const double KingpinN = TrailerMassKg * Gravity * (XAxles - TrailerCog.X) / XAxles;
			Tractor.Veh->SetExternalLoad(KingpinN, FifthLocal.X);
			Tractor.In.bParkingBrake = false;
			Trailer.In.bParkingBrake = false;
		}

		V3 FifthWorld() const { return Tractor.B.Origin + Tractor.B.R.Rotate(FifthLocal); }
		V3 KingpinWorld() const { return Trailer.B.Origin + Trailer.B.R.Rotate(KingpinLocal); }
		double JointGap() const { return (KingpinWorld() - FifthWorld()).Size(); }

		/** Trailer yaw minus tractor yaw, degrees, -180..180 (+ = the trailer points to the right of the tractor). */
		double ArticulationDeg() const
		{
			double D = Trailer.YawDeg() - Tractor.YawDeg();
			while (D > 180.0) D -= 360.0;
			while (D < -180.0) D += 360.0;
			return D;
		}

		/** The middle of the trailer's axle group in the world. */
		V3 TrailerAxlesWorld() const { return Trailer.B.Origin + Trailer.B.R.Rotate(V3(-0.5 * (9.8113 + 11.0142), 0.0, 0.0)); }
		/** The middle of the tractor's drive tandem. */
		V3 TractorTandemWorld() const { return Tractor.B.Origin + Tractor.B.R.Rotate(V3(-0.5 * (2.297 + 3.707), 0.0, 0.0)); }

		void Step()
		{
			Trailer.In.Brake = Tractor.In.Brake;                // the brake line: the trailer gets the tractor's pedal
			Trailer.In.bParkingBrake = Tractor.In.bParkingBrake;
			Trailer.In.Throttle = 0.0;
			Trailer.In.Wind = Tractor.In.Wind;                  // the same air over both
			Tractor.StepVelocities();
			Trailer.StepVelocities();
			SolveJoint();
			Tractor.StepPositions();
			Trailer.StepPositions();
		}

		void Run(double Seconds) { const int N = static_cast<int>(Seconds / Tractor.Dt + 0.5); for (int I = 0; I < N; ++I) Step(); }

	private:
		void SolveJoint()
		{
			const double Dt = Tractor.Dt;
			const double MA = Tractor.MassKg, MB = Trailer.MassKg;
			const V3 PA = FifthWorld(), PB = KingpinWorld();
			const V3 RA = PA - Tractor.B.Com, RB = PB - Trailer.B.Com;
			const V3 UA = Tractor.B.V + Cross(Tractor.B.W, RA), UB = Trailer.B.V + Cross(Trailer.B.W, RB);
			const V3 U = UB - UA + (PB - PA) * (Baumgarte / Dt);
			auto Map = [&](const V3& J)
			{
				return J * (1.0 / MA + 1.0 / MB) + Cross(Trailer.InvInertiaWorld(Cross(RB, J)), RB) + Cross(Tractor.InvInertiaWorld(Cross(RA, J)), RA);
			};
			const V3 C0 = Map(V3(1, 0, 0)), C1 = Map(V3(0, 1, 0)), C2 = Map(V3(0, 0, 1));
			const V3 B = U * -1.0;
			const double Det = Dot(C0, Cross(C1, C2));
			if (std::fabs(Det) < 1e-18) return;
			const V3 J(Dot(B, Cross(C1, C2)) / Det, Dot(C0, Cross(B, C2)) / Det, Dot(C0, Cross(C1, B)) / Det);
			Trailer.B.V += J * (1.0 / MB);
			Trailer.B.W += Trailer.InvInertiaWorld(Cross(RB, J));
			Tractor.B.V -= J * (1.0 / MA);
			Tractor.B.W -= Tractor.InvInertiaWorld(Cross(RA, J));
			LastImpulse = J;
		}
	};
}
