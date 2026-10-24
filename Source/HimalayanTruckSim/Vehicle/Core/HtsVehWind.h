// A small deterministic wind for the Himalaya, plain C++ (no Unreal types): the wind vector at a place, an altitude and a time. The mean speed grows with the altitude (calm in a valley, strong on a high pass),
// the exposure of the place (a ridge or a pass against a sheltered bend) scales it further, and gusts ride on it: a sum of sines over periods of 2-30 s with a von Karman-like falling spectrum, travelling with the mean
// wind (frozen turbulence: a truck that drives into a gust meets it earlier), their strength set by a turbulence intensity that is higher on exposed high ground. A seed makes it repeatable; a region scale makes
// Ladakh windier than Uttarakhand. The direction wanders slowly around a prevailing direction. Reference numbers in Docs/DRIVING.md (Himalayan passes: mean 8-12 m/s, gusts to 20-25 m/s: memory).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Vehicle/Core/HtsVehMath.h"

namespace HtsVeh
{
	struct WindParams
	{
		uint32_t Seed = 1;
		double RegionScale = 1.0;            // x the mean speed: 1 = Uttarakhand, about 1.4 for the Ladakh plateau
		double PrevailingToDeg = 90.0;       // the direction the wind blows TOWARDS in game axes: 0 = +X (east), 90 = +Y (south)
		double WanderDeg = 35.0;             // the direction wanders by this much around the prevailing one, over minutes
		double TurbulenceSheltered = 0.20;   // sigma of the gusts / the mean speed in a valley
		double TurbulenceExposed = 0.32;     // and on an exposed pass
	};

	class WindField
	{
	public:
		static constexpr int Components = 10;

		explicit WindField(const WindParams& InP = WindParams()) : P(InP)
		{
			for (int K = 0; K < Components; ++K)
			{
				const double T = static_cast<double>(K) / (Components - 1);
				Freq[K] = 0.033 * std::pow(15.0, T);                          // 0.033 Hz (30 s) to 0.5 Hz (2 s)
				AmpU[K] = std::pow(Freq[K], -5.0 / 6.0);                      // a falling spectrum (-5/3 in power)
				AmpV[K] = AmpU[K];
				PhU[K] = 6.283185307179586 * Unit(K * 3 + 1);
				PhV[K] = 6.283185307179586 * Unit(K * 3 + 2);
				PhD[K] = 6.283185307179586 * Unit(K * 3 + 3 + 100);
			}
			double Su = 0.0;
			for (int K = 0; K < Components; ++K) Su += 0.5 * AmpU[K] * AmpU[K];
			Norm = 1.0 / std::sqrt(Su);                                       // unit variance
		}

		/** The mean speed (m/s) at an altitude (m above sea level, real) and an exposure 0..1 (0 sheltered bend, 1 exposed ridge or pass; -1 = from the altitude alone): the base of the altitude bands times the
		 *  exposure (0.5 sheltered .. 1.5 exposed) times the region. */
		double MeanSpeed(double AltitudeM, double Exposure = -1.0) const
		{
			const double A = Finite(AltitudeM, 1500.0);
			static const double Alt[] = { 0.0, 1000.0, 2500.0, 4000.0, 5500.0 };
			static const double Spd[] = { 1.5, 2.2, 4.0, 6.0, 9.0 };            // the base wind of an average exposure at each altitude
			double Base = Spd[4];
			if (A <= Alt[0]) Base = Spd[0];
			else for (int I = 0; I < 4; ++I) if (A <= Alt[I + 1]) { const double T = (A - Alt[I]) / (Alt[I + 1] - Alt[I]); Base = Spd[I] + (Spd[I + 1] - Spd[I]) * T; break; }
			const double E = Exposure < 0.0 ? Smooth(1500.0, 4500.0, A) : std::clamp(Finite(Exposure, 0.5), 0.0, 1.0);
			return Base * (0.5 + 1.0 * E) * std::clamp(Finite(P.RegionScale, 1.0), 0.0, 5.0);
		}

		/** The wind vector (world, m/s, horizontal) at (X, Y) game metres, the real altitude, an exposure (-1 = from the altitude) and the time in seconds. Always finite, never above 45 m/s. */
		V3 WindAt(double X, double Y, double AltitudeM, double Exposure, double TimeS) const
		{
			const double Xs = Finite(X, 0.0), Ys = Finite(Y, 0.0);
			const double T = std::fmod(Finite(TimeS, 0.0), 86400.0 * 30.0);
			const double Mean = MeanSpeed(AltitudeM, Exposure);
			const double E = Exposure < 0.0 ? Smooth(1500.0, 4500.0, Finite(AltitudeM, 1500.0)) : std::clamp(Finite(Exposure, 0.5), 0.0, 1.0);
			const double Ti = P.TurbulenceSheltered + (P.TurbulenceExposed - P.TurbulenceSheltered) * E;
			// the direction: the prevailing one plus a slow wander (periods of 3-20 minutes)
			double Wander = 0.0;
			static const double Pd[] = { 1200.0, 410.0, 190.0 };
			for (int K = 0; K < 3; ++K) Wander += std::sin(6.283185307179586 * T / Pd[K] + PhD[K]) / 3.0;
			const double Dir = Deg2Rad(Finite(P.PrevailingToDeg, 90.0) + P.WanderDeg * Wander * 1.5);
			const V3 Along(std::cos(Dir), std::sin(Dir), 0.0), Across(-std::sin(Dir), std::cos(Dir), 0.0);
			// frozen turbulence: the gusts travel with the mean wind, so the phase follows (t - s / U) along the wind
			const double S = Xs * Along.X + Ys * Along.Y;
			const double Travel = S / std::max(1.0, Mean);
			double U = 0.0, V = 0.0;
			for (int K = 0; K < Components; ++K)
			{
				const double W = 6.283185307179586 * Freq[K] * (T - Travel);
				U += AmpU[K] * std::cos(W + PhU[K]);
				V += AmpV[K] * std::cos(W * 1.13 + PhV[K]);
			}
			const double Sigma = Ti * Mean;
			const double Speed = std::max(0.0, Mean + Sigma * Norm * U);
			const double Lateral = 0.7 * Sigma * Norm * V;
			V3 Out = Along * Speed + Across * Lateral;
			const double L = std::hypot(Out.X, Out.Y);
			if (L > 45.0) Out = Out * (45.0 / L);
			if (!(std::isfinite(Out.X) && std::isfinite(Out.Y))) return V3();
			return Out;
		}

		const WindParams& Params() const { return P; }

	private:
		WindParams P;
		double Freq[Components], AmpU[Components], AmpV[Components], PhU[Components], PhV[Components], PhD[Components];
		double Norm = 1.0;

		static double Finite(double V, double Def) { return std::isfinite(V) ? V : Def; }
		static double Smooth(double A, double B, double X) { const double T = std::clamp((X - A) / (B - A), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }

		/** A repeatable number in 0..1 from the seed and an index (an integer hash). */
		double Unit(int Index) const
		{
			uint32_t H = P.Seed * 2654435761u + static_cast<uint32_t>(Index) * 40503u + 0x9E3779B9u;
			H ^= H >> 16; H *= 0x7feb352du; H ^= H >> 15; H *= 0x846ca68bu; H ^= H >> 16;
			return static_cast<double>(H >> 8) / static_cast<double>(1u << 24);
		}
	};
}
