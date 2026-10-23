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

	/**
	 * Force of one tyre. MuN = friction coefficient x load (N). Kappa = (wheel speed x radius - ground speed) / reference speed; TanAlpha = lateral patch speed / reference speed
	 * (+ = the patch moves to the right). The lateral force opposes TanAlpha.
	 */
	inline TyreForce EvalTyre(const TyreParams& P, double MuN, double Kappa, double TanAlpha)
	{
		TyreForce Out;
		if (MuN <= 0.0) return Out;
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
		const double F = MuN * G;
		Out.Fx = F * Sx / S;
		Out.Fy = -F * Sy / S;
		// d(Fx)/d(kappa): F(s) sx/s with s = hypot(sx, sy)
		const double FSlope = MuN * TyreGSlope(S, C);
		Out.DFxDKappa = (FSlope * Cx2 + (F / S) * Cy2) / P.PeakSlipLong;
		return Out;
	}
}
