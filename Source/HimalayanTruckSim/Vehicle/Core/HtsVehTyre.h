// Tyre force of the vehicle core: one normalised slip curve for both directions (combined slip by direction, as the TMeasy tyre of Chrono does it), plus its slope for the
// implicit wheel solve. Plain C++. Slips are normalised by the slip of the peak force (sx = kappa / kappa_peak, sy = tan(alpha) / tan(alpha_peak)), the force magnitude is
// F = mu N g(s) with g(s) = sin(C atan(tan(pi/2C) s)): g(1) = 1 (peak), g -> sin(C pi/2) for a sliding tyre (0.71 for C = 1.5); the force points along the slip vector.
// Truck set (Chrono GuessTruck80Par, mu 0.8): initial slope about 17.8 N per N and per unit slip ratio longitudinally (peak at 11 % slip), 7.4 laterally (peak at 18 degrees);
// this curve with C = 1.5, kappa_peak 0.11, tan(alpha_peak) 0.315 gives 19 and 6.6 at mu 0.8.
#pragma once

#include <cmath>

#include "Vehicle/Core/HtsVehMath.h"

namespace HtsVeh
{
	struct TyreParams
	{
		double PeakSlipLong = 0.11;   // slip ratio of the peak longitudinal force
		double PeakSlipLat = 0.315;   // tan(slip angle) of the peak lateral force
		double CLong = 1.5, CLat = 1.5;
	};

	struct TyreForce
	{
		double Fx = 0.0;              // N, along the wheel heading, + = pushes the vehicle forward
		double Fy = 0.0;              // N, across the wheel, + = pushes the vehicle to the right
		double DFxDKappa = 0.0;       // N per unit slip ratio (tangent, can be negative past the peak)
		double S = 0.0;               // normalised slip magnitude (1 = peak)
	};

	/** The slip curve g(s) for a shape C, and its slope. */
	inline double TyreG(double S, double C)
	{
		const double Bn = std::tan(Pi / (2.0 * C));
		return std::sin(C * std::atan(Bn * S));
	}

	inline double TyreGSlope(double S, double C)
	{
		const double Bn = std::tan(Pi / (2.0 * C));
		const double X = Bn * S;
		return C * Bn / (1.0 + X * X) * std::cos(C * std::atan(X));
	}

	/** The peak friction of a tyre at a load N against its static load N0: mu falls as the load grows, K per doubling (bounded to 0.5 .. 1.3 of the base). A truck tyre loses grip along the wheel
	 *  faster than across it (TMeasy truck set: K 0.136 along, 0.043 across; TRUCK_PHYSICS_REFERENCE.md). */
	inline double GripAtLoad(double Base, double K, double N, double N0)
	{
		if (!(N0 > 0.0) || !std::isfinite(N)) return Base;
		return Base * Clamp(1.0 - K * (N / N0 - 1.0), 0.5, 1.3);
	}

	/** The lateral relaxation length at a share of the static load: about one wheel radius at half load, growing with the load (the cornering stiffness grows faster than the carcass's). */
	inline double RelaxationAt(double Sigma0, double LoadRatio)
	{
		if (!std::isfinite(LoadRatio)) return Sigma0;
		return Sigma0 * std::pow(Clamp(LoadRatio, 0.3, 3.0), 0.6);
	}

	/**
	 * Force of one tyre. MuNx / MuNy = friction coefficient x load (N) along and across the wheel: the force of a slip direction is limited by the ellipse of the two (TMeasy). Kappa = (wheel speed x
	 * radius - ground speed) / reference speed; TanAlpha = lateral patch speed / reference speed (+ = the patch moves to the right). The lateral force opposes TanAlpha.
	 */
	inline TyreForce EvalTyre(const TyreParams& P, double MuNx, double MuNy, double Kappa, double TanAlpha)
	{
		TyreForce Out;
		if (!(MuNx > 0.0) || !(MuNy > 0.0)) return Out;
		const double MuN = MuNx;
		const double Sx = Kappa / P.PeakSlipLong;
		const double Sy = TanAlpha / P.PeakSlipLat;
		const double S = std::sqrt(Sx * Sx + Sy * Sy);
		Out.S = S;
		const double InitSlope = [&] { const double Bn = std::tan(Pi / (2.0 * P.CLong)); return MuN * P.CLong * Bn; }();
		if (S < 1e-9)
		{
			Out.DFxDKappa = InitSlope / P.PeakSlipLong;
			return Out;
		}
		const double Cx2 = Sx * Sx / (S * S), Cy2 = 1.0 - Cx2;
		const double C = P.CLong * Cx2 + P.CLat * Cy2;
		const double G = TyreG(S, C);
		const double MuDir = 1.0 / std::sqrt(Cx2 / (MuNx * MuNx) + Cy2 / (MuNy * MuNy));         // the ellipse of the two limits in the direction of the slip
		const double F = MuDir * G;
		Out.Fx = F * Sx / S;
		Out.Fy = -F * Sy / S;
		// d(Fx)/d(kappa): F(s) sx/s with s = hypot(sx, sy) (the change of the ellipse's limit with the direction is left out: it is the slope of the implicit solve, a few percent off at most)
		const double FSlope = MuDir * TyreGSlope(S, C);
		Out.DFxDKappa = (FSlope * Cx2 + (F / S) * Cy2) / P.PeakSlipLong;
		return Out;
	}

	/** The same limit in both directions (the friction circle). */
	inline TyreForce EvalTyre(const TyreParams& P, double MuN, double Kappa, double TanAlpha) { return EvalTyre(P, MuN, MuN, Kappa, TanAlpha); }
}
