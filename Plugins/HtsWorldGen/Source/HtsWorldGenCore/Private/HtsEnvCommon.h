#pragma once

#include "CoreMinimal.h"

#include <cmath>
#include <cstdint>

/** The small numeric helpers of the environment generators: the random numbers of numpy, the counter hash of build_forest.py, value noise, smooth steps, bilinear reads. */
// the results must be the ones of numpy: every float operation rounds as written (the engine builds with /fp:fast, which reorders sums and fuses multiplications); the pragma has to sit here, a pragma in the
// .cpp after the includes does not reach the inline helpers defined in this header
#if defined(_MSC_VER)
#pragma float_control(precise, on, push)
#endif

namespace HtsEnv
{
	/**
	 * numpy.random.default_rng(Seed).random(): SeedSequence(Seed) mixes the seed into four 32 bit words (hashmix, mix), generate_state(4, uint64) turns them into the PCG64 state and increment,
	 * the generator is PCG64 (128 bit LCG, XSL-RR output), a double is (next >> 11) / 2^53. The glade noise of the biome has to be the noise of build_biome.py, so the generator has to be this one.
	 */
	class FPcg64
	{
	public:
		explicit FPcg64(uint32 Seed)
		{
			constexpr uint32 InitA = 0x43b0d7e5u, MultA = 0x931e8875u, InitB = 0x8b51f9ddu, MultB = 0x58f38dedu, MixL = 0xca01f9ddu, MixR = 0x4973f715u;
			uint32 Pool[4];
			uint32 HashConst = InitA;
			auto HashMix = [&HashConst](uint32 V) { V ^= HashConst; HashConst *= MultA; V *= HashConst; V ^= V >> 16; return V; };
			auto Mix = [](uint32 X, uint32 Y) { uint32 R = MixL * X - MixR * Y; R ^= R >> 16; return R; };
			for (int32 I = 0; I < 4; ++I) Pool[I] = HashMix(I == 0 ? Seed : 0u);               // the entropy is [Seed]; the rest of the pool is hashed zeros
			for (int32 S = 0; S < 4; ++S) for (int32 D = 0; D < 4; ++D) if (S != D) Pool[D] = Mix(Pool[D], HashMix(Pool[S]));
			uint32 Words[8];
			HashConst = InitB;
			for (int32 I = 0; I < 8; ++I) { uint32 V = Pool[I % 4]; V ^= HashConst; HashConst *= MultB; V *= HashConst; V ^= V >> 16; Words[I] = V; }
			uint64 Val[4];
			for (int32 I = 0; I < 4; ++I) Val[I] = static_cast<uint64>(Words[2 * I]) | (static_cast<uint64>(Words[2 * I + 1]) << 32);
			// pcg64_set_seed(state, seed = Val[0..1] (high, low), inc = Val[2..3] (high, low))
			IncHi = (Val[2] << 1) | (Val[3] >> 63); IncLo = (Val[3] << 1) | 1u;
			StHi = 0; StLo = 0;
			Step();
			Add128(Val[0], Val[1]);
			Step();
		}

		uint64 NextU64()
		{
			Step();
			const uint64 X = StHi ^ StLo;
			const uint32 Rot = static_cast<uint32>(StHi >> 58);
			return Rot == 0 ? X : (X >> Rot) | (X << (64 - Rot));
		}

		double NextDouble() { return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0); }

	private:
		uint64 StHi = 0, StLo = 0, IncHi = 0, IncLo = 0;

		void Add128(uint64 Hi, uint64 Lo) { const uint64 L = StLo + Lo; StHi += Hi + (L < StLo ? 1u : 0u); StLo = L; }

		static uint64 MulHi64(uint64 A, uint64 B)
		{
			const uint64 A0 = A & 0xffffffffu, A1 = A >> 32, B0 = B & 0xffffffffu, B1 = B >> 32;
			const uint64 P00 = A0 * B0, P01 = A0 * B1, P10 = A1 * B0, P11 = A1 * B1;
			const uint64 Mid = (P00 >> 32) + (P01 & 0xffffffffu) + (P10 & 0xffffffffu);
			return P11 + (P01 >> 32) + (P10 >> 32) + (Mid >> 32);
		}

		/** state = state * 47026247687942121848144207491837523525 + inc (mod 2^128): the default multiplier of PCG, high word 2549297995355413924, low word 4865540595714422341. */
		void Step()
		{
			constexpr uint64 MulHi = 2549297995355413924ull, MulLo = 4865540595714422341ull;
			const uint64 Lo = StLo * MulLo;
			const uint64 Hi = MulHi64(StLo, MulLo) + StLo * MulHi + StHi * MulLo;
			StLo = Lo; StHi = Hi;
			Add128(IncHi, IncLo);
		}
	};

	/** build_forest.py hrand: uniform [0, 1) from integer cell coordinates; the same cell always gets the same number whatever band it is computed in. */
	inline double HRand(int64 I, int64 J, int64 Salt)
	{
		uint64 X = (static_cast<uint64>(I) * 0x9E3779B97F4A7C15ull) ^ (static_cast<uint64>(J) * 0xC2B2AE3D27D4EB4Full) ^ (static_cast<uint64>(Salt) * 0x165667B19E3779F9ull);
		X ^= X >> 33; X *= 0xFF51AFD7ED558CCDull;
		X ^= X >> 33; X *= 0xC4CEB9FE1A85EC53ull;
		X ^= X >> 33;
		return static_cast<double>(X >> 11) * (1.0 / 9007199254740992.0);
	}

	/** Smooth value noise 0..1 at a feature size of ScaleM (lattice hashed from its integer coordinates). */
	inline double VNoise(double X, double Y, double ScaleM, int64 Salt)
	{
		const double U = X / ScaleM, V = Y / ScaleM;
		const int64 I0 = static_cast<int64>(std::floor(U)), J0 = static_cast<int64>(std::floor(V));
		double FU = U - static_cast<double>(I0), FV = V - static_cast<double>(J0);
		FU = FU * FU * (3.0 - 2.0 * FU); FV = FV * FV * (3.0 - 2.0 * FV);
		const double A = HRand(I0, J0, Salt), B = HRand(I0 + 1, J0, Salt), C = HRand(I0, J0 + 1, Salt), D = HRand(I0 + 1, J0 + 1, Salt);
		return (A * (1.0 - FU) + B * FU) * (1.0 - FV) + (C * (1.0 - FU) + D * FU) * FV;
	}

	inline double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
	inline double SmoothStep(double X, double A, double B) { const double T = Clamp01((X - A) / (B - A)); return T * T * (3.0 - 2.0 * T); }

	/** img (H rows, W columns) at pixel coordinates U (x) and V (y), pixel centres at integers, clamped to the image; float32 like numpy. */
	template <typename T>
	inline float Bilinear(const T* Img, int32 W, int32 H, double U, double V)
	{
		U = U < 0.0 ? 0.0 : (U > W - 1.001 ? W - 1.001 : U);
		V = V < 0.0 ? 0.0 : (V > H - 1.001 ? H - 1.001 : V);
		const int32 I0 = static_cast<int32>(U), J0 = static_cast<int32>(V);
		const float FU = static_cast<float>(U - I0), FV = static_cast<float>(V - J0);
		const int64 R0 = static_cast<int64>(J0) * W, R1 = R0 + W;
		const float A = static_cast<float>(Img[R0 + I0]), B = static_cast<float>(Img[R0 + I0 + 1]), C = static_cast<float>(Img[R1 + I0]), D = static_cast<float>(Img[R1 + I0 + 1]);
		return (A * (1.0f - FU) + B * FU) * (1.0f - FV) + (C * (1.0f - FU) + D * FU) * FV;
	}

	/** numpy.gradient(z, cell) of a float32 image of N x N: central differences inside, one sided at the edges; Gy along the rows, Gx along the columns. */
	inline void Gradient(const TArray<float>& Z, int32 N, double Cell, TArray<float>& Gy, TArray<float>& Gx)
	{
		Gy.SetNumUninitialized(static_cast<int64>(N) * N);
		Gx.SetNumUninitialized(static_cast<int64>(N) * N);
		const float C1 = static_cast<float>(Cell), C2 = static_cast<float>(2.0 * Cell);
		for (int32 R = 0; R < N; ++R)
		{
			for (int32 C = 0; C < N; ++C)
			{
				const int64 I = static_cast<int64>(R) * N + C;
				Gy[I] = R == 0 ? (Z[I + N] - Z[I]) / C1 : (R == N - 1 ? (Z[I] - Z[I - N]) / C1 : (Z[I + N] - Z[I - N]) / C2);
				Gx[I] = C == 0 ? (Z[I + 1] - Z[I]) / C1 : (C == N - 1 ? (Z[I] - Z[I - 1]) / C1 : (Z[I + 1] - Z[I - 1]) / C2);
			}
		}
	}

	/** Python round() to an integer for a double: half to even, like numpy.round. */
	inline int32 RoundEven(double X) { return static_cast<int32>(FMath::Clamp(std::nearbyint(X), -2e9, 2e9)); }

	/** int(x) of Python: truncates toward zero. Clamped (Python would raise on NaN and grow a long integer): a coordinate far outside the map or not a number lands outside the texture. */
	inline int32 Trunc(double X) { return static_cast<int32>(FMath::Clamp(X, -2e9, 2e9)); }

	/** A segment that a stamping walk may follow: finite and shorter than 100 km (a longer one is not a road of this map). */
	inline bool SaneSegment(double Ax, double Ay, double Bx, double By) { return std::hypot(Bx - Ax, By - Ay) < 1e5; }

	/**
	 * Greedy independent set of the accepted cells of a Rows x Cols grid: of two accepted trees whose crown circles (centre X, Y, radius Rad) overlap, the one with the higher priority stays; rounds until nothing
	 * changes (at most 40). Only the eight neighbouring cells are compared: with the jitter of the forest grid trees two cells apart cannot touch.
	 */
	void Thin(int32 Rows, int32 Cols, const TArray<uint8>& Acc, const TArray<double>& X, const TArray<double>& Y, const TArray<double>& Rad, const TArray<double>& Pri, TArray<uint8>& Kept);

	// polyline helpers of Tools/kumaon/build_roads.py (the river and lake builders use them): the same arithmetic as numpy
	/** Douglas-Peucker: the points whose distance from the chord is over Tol stay (plus both ends). */
	TArray<FVector2d> DouglasPeucker(const TArray<FVector2d>& P, double Tol);
	/** Corner cutting: every segment (a, b) becomes 0.75a + 0.25b and 0.25a + 0.75b, the ends stay; N rounds (stops under 3 points). */
	TArray<FVector2d> Chaikin(const TArray<FVector2d>& P, int32 Rounds);
	/** Equal steps along the line (numpy.linspace over the cumulative length, numpy.interp); OutS gets the distances. At least 2 points. */
	TArray<FVector2d> Resample(const TArray<FVector2d>& P, double Step, TArray<double>& OutS);
	/** numpy.percentile (linear interpolation) of values, Q in percent. */
	double Percentile(TArray<double> V, double Q);
}

#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
