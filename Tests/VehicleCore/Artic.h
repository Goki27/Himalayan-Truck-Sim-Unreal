// A test bed for the articulated lorry: the Monal tractor and the 13.6 m box semi-trailer, two rigid bodies of the harness joined by a ball joint at the fifth wheel (the core's SolveBallJoint:
// an impulse with position correction). The core vehicles are the real ones. Two orders of a step: the test bed's (each body integrates, the joint corrects the velocities, the positions move) and the
// game's (bGameOrder: both vehicles compute, the joint solves on the predicted velocities and goes in as a force, both integrate: FHtsVehicleSim::Couple_PT). Plain C++, no Unreal.
#pragma once

#include "Harness.h"
#include "Vehicle/Core/HtsVehCoupling.h"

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
		bool bGameOrder = false;                   // the step in the order of the game's physics thread (see Step)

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
			Tractor.Veh->SetExternalLoad(KingpinLoadN(TrailerMassKg, TrailerCog.X, -0.5 * (9.8113 + 11.0142)), FifthLocal.X);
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
			const DriverInput Line = BrakeLine(Tractor.In, Tractor.Veh->Output().BrakeDemand);     // the brake line: the trailer gets the tractor's brake demand (of its last step), the spring brakes and the same air
			Trailer.In.Brake = Line.Brake; Trailer.In.bParkingBrake = Line.bParkingBrake; Trailer.In.Throttle = Line.Throttle; Trailer.In.Wind = Line.Wind;
			if (bGameOrder)
			{
				Tractor.ComputeForces();
				Trailer.ComputeForces();
				const double Dt = Tractor.Dt;
				JointBody A = BodyOf(Tractor), B = BodyOf(Trailer);
				PredictVelocities(A, Tractor.Force, Tractor.Torque, Dt);
				PredictVelocities(B, Trailer.Force, Trailer.Torque, Dt);
				const V3 PA = FifthWorld(), PB = KingpinWorld();
				const V3 J = SolveBallJoint(A, PA, B, PB, Dt, Baumgarte);
				const V3 F = J * (1.0 / Dt);                     // the impulse as a force over the step, on the trailer at the kingpin and back on the tractor at the plate
				Trailer.ExtraForce = F; Trailer.ExtraTorque = Cross(PB - Trailer.B.Com, F);
				Tractor.ExtraForce = F * -1.0; Tractor.ExtraTorque = Cross(PA - Tractor.B.Com, F * -1.0);
				LastImpulse = J;
				Tractor.IntegrateVelocities();
				Trailer.IntegrateVelocities();
			}
			else
			{
				Tractor.StepVelocities();
				Trailer.StepVelocities();
				SolveJoint();
			}
			Tractor.StepPositions();
			Trailer.StepPositions();
		}

		void Run(double Seconds) { const int N = static_cast<int>(Seconds / Tractor.Dt + 0.5); for (int I = 0; I < N; ++I) Step(); }

	private:
		/** A harness body as the joint sees it. */
		static JointBody BodyOf(const Rig& R)
		{
			JointBody B;
			B.Com = R.B.Com; B.V = R.B.V; B.W = R.B.W; B.Mass = R.MassKg; B.R = R.B.R;
			B.InvInertia = V3(1.0 / R.Inertia.X, 1.0 / R.Inertia.Y, 1.0 / R.Inertia.Z);
			return B;
		}

		void SolveJoint()
		{
			const double Dt = Tractor.Dt;
			const double MA = Tractor.MassKg, MB = Trailer.MassKg;
			const V3 PA = FifthWorld(), PB = KingpinWorld();
			const V3 RA = PA - Tractor.B.Com, RB = PB - Trailer.B.Com;
			const V3 J = SolveBallJoint(BodyOf(Tractor), PA, BodyOf(Trailer), PB, Dt, Baumgarte);
			Trailer.B.V += J * (1.0 / MB);
			Trailer.B.W += Trailer.InvInertiaWorld(Cross(RB, J));
			Tractor.B.V -= J * (1.0 / MA);
			Tractor.B.W -= Tractor.InvInertiaWorld(Cross(RA, J));
			LastImpulse = J;
		}
	};
}
