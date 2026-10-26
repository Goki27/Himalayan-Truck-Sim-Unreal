// The coupling of a semi-trailer to its tractor, plain C++ (no Unreal types): the ball joint at the fifth wheel as an impulse, the weight of the trailer on the kingpin, the brake line. The game applies the joint
// in the order the tests run it (Tests/VehicleCore/Test_Coupling.cpp): both vehicles work out their force and torque; the joint is solved on the velocities the two bodies WILL have after those forces and gravity
// (PredictVelocities); the impulse goes to both bodies as a force over the step (the physics thread adds it to the Chaos bodies, FHtsVehicleSim::Couple_PT); the solver then integrates. No second integrator,
// no constraint object: the same few lines run in the harness and in the game.
#pragma once

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsVehMath.h"
#include "Vehicle/Core/HtsVehTypes.h"

namespace HtsVeh
{
	/** One body of the joint, as the solver needs it (world space, SI). */
	struct JointBody
	{
		V3 Com, V, W;                       // centre of mass, its velocity, the angular velocity
		double Mass = 1.0;
		V3 InvInertia = V3(1.0, 1.0, 1.0);  // 1 / the principal moments (kg m2) in the axes of R; 0 = a body that does not turn
		Mat3 R;                             // the principal axes in the world

		V3 InvInertiaWorld(const V3& Torque) const
		{
			const V3 L = R.Unrotate(Torque);
			return R.Rotate(V3(L.X * InvInertia.X, L.Y * InvInertia.Y, L.Z * InvInertia.Z));
		}
	};

	/** The velocities a body has after a step in which its vehicle pushes with Force and Torque (world, about the centre of mass) and gravity pulls: what the joint has to correct. The gyroscopic term of the
	 *  rotation is left out (the solver of the game does it, the difference is a few 1e-4 rad/s in a turn). */
	inline void PredictVelocities(JointBody& B, const V3& Force, const V3& Torque, double Dt)
	{
		if (!(B.Mass > 0.0)) return;
		B.V += (Force * (1.0 / B.Mass) + V3(0.0, 0.0, -Gravity)) * Dt;
		B.W += B.InvInertiaWorld(Torque) * Dt;
	}

	namespace CouplingDetail
	{
		inline bool Finite(const V3& V) { return std::isfinite(V.X) && std::isfinite(V.Y) && std::isfinite(V.Z); }
		inline bool Finite(const JointBody& B) { return Finite(B.Com) && Finite(B.V) && Finite(B.W) && Finite(B.InvInertia) && Finite(B.R.Fwd) && Finite(B.R.Right) && Finite(B.R.Up) && std::isfinite(B.Mass); }
	}

	/** The impulse (N s, world) that the joint puts on body B at its point PB, and minus that on body A at PA, so that the two points meet: the relative velocity of the points goes to the position error
	 *  x Baumgarte / Dt, the error part limited to MaxCorrectionMs (a trailer put down away from the plate, a teleport, is pulled in at 2 m/s and not thrown). Zero for a bad input (not a number, no mass,
	 *  no step) or a singular joint. A ball joint: three degrees of freedom of the two points are tied, the bodies turn freely about the hitch. */
	inline V3 SolveBallJoint(const JointBody& A, const V3& PA, const JointBody& B, const V3& PB, double Dt, double Baumgarte = 0.2, double MaxCorrectionMs = 2.0)
	{
		using namespace CouplingDetail;
		if (!(Dt > 0.0) || !std::isfinite(Dt) || !(A.Mass > 0.0) || !(B.Mass > 0.0) || !Finite(A) || !Finite(B) || !Finite(PA) || !Finite(PB)) return V3();
		const V3 RA = PA - A.Com, RB = PB - B.Com;
		const V3 UA = A.V + Cross(A.W, RA), UB = B.V + Cross(B.W, RB);
		V3 Corr = (PB - PA) * (Baumgarte / Dt);
		const double CorrLen = Corr.Size();
		if (CorrLen > MaxCorrectionMs) Corr = Corr * (MaxCorrectionMs / CorrLen);
		const V3 U = UB - UA + Corr;
		auto Map = [&](const V3& J)
		{
			return J * (1.0 / A.Mass + 1.0 / B.Mass) + Cross(B.InvInertiaWorld(Cross(RB, J)), RB) + Cross(A.InvInertiaWorld(Cross(RA, J)), RA);
		};
		const V3 C0 = Map(V3(1, 0, 0)), C1 = Map(V3(0, 1, 0)), C2 = Map(V3(0, 0, 1));
		const V3 Rhs = U * -1.0;
		const double Det = Dot(C0, Cross(C1, C2));
		if (!(std::fabs(Det) > 1e-18)) return V3();
		const V3 J(Dot(Rhs, Cross(C1, C2)) / Det, Dot(C0, Cross(Rhs, C2)) / Det, Dot(C0, Cross(C1, Rhs)) / Det);
		return Finite(J) ? J : V3();
	}

	/** The weight of a semi-trailer on its kingpin (N): the lever rule about the axle group. CogX, AxlesX and KingpinX are trailer-space x in metres (X forward), the cog and the axle group behind the kingpin
	 *  are negative; between 0 and the whole weight, 0 for a bad input. The trailer's own static loads (Vehicle::ComputeStaticLoads) take the rest. */
	inline double KingpinLoadN(double TrailerMassKg, double CogX, double AxlesX, double KingpinX = 0.0)
	{
		if (!(TrailerMassKg > 0.0) || !std::isfinite(TrailerMassKg) || !std::isfinite(CogX) || !std::isfinite(AxlesX) || !std::isfinite(KingpinX)) return 0.0;
		const double Span = KingpinX - AxlesX;
		if (!(std::fabs(Span) > 1e-6)) return 0.0;
		const double W = TrailerMassKg * Gravity;
		return std::clamp(W * (CogX - AxlesX) / Span, 0.0, W);
	}

	/** What the brake line of the lorry carries to the trailer: the tractor's service-brake demand (VehicleOut::BrakeDemand, 0..1, a bad number is a released brake) and the parking brake (the spring brakes),
	 *  and the same air over both. The trailer has no engine and no driver: no throttle, no steering, no gears. The demand, not the brake key: in the automatic's reverse that key drives the truck back (a
	 *  brake line that took the key braked the trailer against the reversing tractor, Trailer_Break_Reverse_Reset_And_Garbage). */
	inline DriverInput BrakeLine(const DriverInput& Tractor, double ServiceDemand)
	{
		DriverInput T;
		T.Brake = std::isfinite(ServiceDemand) ? std::clamp(ServiceDemand, 0.0, 1.0) : 0.0;
		T.bParkingBrake = Tractor.bParkingBrake;
		T.Wind = Tractor.Wind;
		return T;
	}
}
