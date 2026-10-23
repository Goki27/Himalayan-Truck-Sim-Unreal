#pragma once

#include "HtsCoreTypes.h"

namespace Hts
{
	/**
	 * Small deterministic generator, PCG-XSH-RR 64/32 (M. E. O'Neill, 2014, public algorithm): the same seed gives the same
	 * sequence on every platform and compiler, which the tests, the soak runs and the saved scenarios rely on.
	 */
	class Rng
	{
	public:
		Rng() { Seed(0x853c49e6748fea9bULL, 0xda3e39cb94b95bdbULL); }
		explicit Rng(uint64_t InSeed, uint64_t InStream = 1) { Seed(InSeed, InStream); }

		void Seed(uint64_t InSeed, uint64_t InStream = 1)
		{
			State = 0;
			Inc = (InStream << 1u) | 1u;
			NextU32();
			State += InSeed;
			NextU32();
			bHaveSpare = false;
			Spare = 0.0;
		}

		uint32_t NextU32()
		{
			const uint64_t Old = State;
			State = Old * 6364136223846793005ULL + Inc;
			const uint32_t XorShifted = static_cast<uint32_t>(((Old >> 18u) ^ Old) >> 27u);
			const uint32_t Rot = static_cast<uint32_t>(Old >> 59u);
			return (XorShifted >> Rot) | (XorShifted << ((0u - Rot) & 31u));
		}

		/** Uniform in [0, 1) with 53 random bits. */
		double NextDouble()
		{
			const uint32_t A = NextU32() >> 5u;
			const uint32_t B = NextU32() >> 6u;
			return (static_cast<double>(A) * 67108864.0 + static_cast<double>(B)) * (1.0 / 9007199254740992.0);
		}

		/** Uniform in [Lo, Hi). A reversed or empty range returns Lo. */
		double Range(double Lo, double Hi)
		{
			if (!(Hi > Lo)) return Lo;
			return Lo + (Hi - Lo) * NextDouble();
		}

		/** Uniform integer in [Lo, Hi], both included, without modulo bias. A reversed range returns Lo. */
		int RangeInt(int Lo, int Hi)
		{
			if (Hi <= Lo) return Lo;
			const uint32_t Span = static_cast<uint32_t>(static_cast<int64_t>(Hi) - static_cast<int64_t>(Lo) + 1);
			if (Span == 0u) return static_cast<int>(NextU32());
			const uint32_t Threshold = (0u - Span) % Span;
			for (;;)
			{
				const uint32_t R = NextU32();
				if (R >= Threshold) return static_cast<int>(static_cast<int64_t>(Lo) + static_cast<int64_t>(R % Span));
			}
		}

		/** True with probability P; P <= 0 never, P >= 1 always (and NaN never). */
		bool Chance(double P)
		{
			if (!(P > 0.0)) return false;
			if (P >= 1.0) return true;
			return NextDouble() < P;
		}

		/** Standard normal (mean 0, deviation 1), Marsaglia polar method; always finite. */
		double Gaussian()
		{
			if (bHaveSpare)
			{
				bHaveSpare = false;
				return Spare;
			}
			double U, V, S;
			do
			{
				U = NextDouble() * 2.0 - 1.0;
				V = NextDouble() * 2.0 - 1.0;
				S = U * U + V * V;
			} while (S >= 1.0 || S < 1e-300);
			const double F = std::sqrt(-2.0 * std::log(S) / S);
			Spare = V * F;
			bHaveSpare = true;
			return U * F;
		}

		/** A new generator whose sequence does not overlap this one in practice; this one advances by two draws. */
		Rng Split()
		{
			const uint64_t A = NextU32();
			const uint64_t B = NextU32();
			return Rng((A << 32u) | B, (B << 17u) ^ A ^ 0x9e3779b97f4a7c15ULL);
		}

	private:
		uint64_t State = 0;
		uint64_t Inc = 1;
		bool bHaveSpare = false;
		double Spare = 0.0;
	};

	/** FNV-1a 64 bit; used for the hash of the road graph file and for cheap stable ids. */
	inline uint64_t Fnv1a64(const char* Data, size_t Size, uint64_t Hash = 14695981039346656037ULL)
	{
		for (size_t I = 0; I < Size; ++I)
		{
			Hash ^= static_cast<uint64_t>(static_cast<unsigned char>(Data[I]));
			Hash *= 1099511628211ULL;
		}
		return Hash;
	}
}
