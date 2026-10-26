// Small maths of the environment core (HtsEnv): finite-safe clamps, smooth steps and a stateless hash. No Unreal types, doubles, SI units; angles in degrees at every interface.
// Everything in HtsEnv is a pure function of (seed, time, place) wherever possible, so a trailer shot replays exactly and a Sequencer scrub can jump to any time.
#pragma once

#include <cmath>
#include <cstdint>

namespace HtsEnv
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double TwoPi = 2.0 * Pi;

	inline double Rad(double Deg) { return Deg * (Pi / 180.0); }
	inline double Deg(double Radians) { return Radians * (180.0 / Pi); }

	/** V, or Fallback when V is NaN or infinite. Every public entry point of the core passes foreign numbers through this. */
	inline double Finite(double V, double Fallback) { return std::isfinite(V) ? V : Fallback; }

	/** V clamped to [Lo, Hi]; NaN gives Lo. */
	inline double Clamp(double V, double Lo, double Hi) { return !(V > Lo) ? Lo : (V < Hi ? V : Hi); }
	inline double Clamp01(double V) { return Clamp(V, 0.0, 1.0); }

	inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }

	/** 0 at or below E0, 1 at or above E1, smooth (3t^2 - 2t^3) between. E0 == E1 is a step. */
	inline double Smooth(double E0, double E1, double X)
	{
		if (!(E1 > E0)) return X >= E1 ? 1.0 : 0.0;
		const double T = Clamp01((X - E0) / (E1 - E0));
		return T * T * (3.0 - 2.0 * T);
	}

	/** Angle in degrees wrapped to [0, 360). */
	inline double Wrap360(double D)
	{
		D = std::fmod(Finite(D, 0.0), 360.0);
		return D < 0.0 ? D + 360.0 : D;
	}

	/** splitmix64 finaliser: a good 64-bit scrambler. */
	inline uint64_t Mix64(uint64_t X)
	{
		X += 0x9E3779B97F4A7C15ull;
		X = (X ^ (X >> 30)) * 0xBF58476D1CE4E5B9ull;
		X = (X ^ (X >> 27)) * 0x94D049BB133111EBull;
		return X ^ (X >> 31);
	}

	/** A hash of a seed and up to two integers (a block, a day, a purpose tag). */
	inline uint64_t Hash(uint64_t Seed, uint64_t A, uint64_t B = 0)
	{
		return Mix64(Mix64(Mix64(Seed) ^ (A * 0xD6E8FEB86659FD93ull)) ^ (B * 0xA0761D6478BD642Full));
	}

	/** The top 53 bits as a double in [0, 1). */
	inline double Unit(uint64_t H) { return static_cast<double>(H >> 11) * (1.0 / 9007199254740992.0); }

	/** Smooth 1-D value noise in [0, 1]: random values on a grid of Period seconds, joined by smoothsteps. Same seed, same stream, same value. */
	inline double ValueNoise(uint64_t Seed, uint64_t Stream, double TimeS, double PeriodS)
	{
		const double T = Finite(TimeS, 0.0) / (PeriodS > 1e-6 ? PeriodS : 1.0);
		const double F = std::floor(T);
		const int64_t K = static_cast<int64_t>(F);
		const double A = Unit(Hash(Seed, static_cast<uint64_t>(K), Stream));
		const double B = Unit(Hash(Seed, static_cast<uint64_t>(K + 1), Stream));
		const double U = T - F;
		return Lerp(A, B, U * U * (3.0 - 2.0 * U));
	}
}
