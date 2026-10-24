// Rough roads for the test harness: an ISO 8608 road profile (the power spectral density of the height Gd(n) = Gd(n0) (n / n0)^-2 with n0 = 0.1 cycles per metre, the road classes A-H by Gd(n0)), made as a
// sum of sines with random phases (a different profile under the left and the right wheels), and the ISO 2631-1 frequency weighting of a vertical acceleration for the ride numbers.
// Plain C++, no Unreal.
#pragma once

#include "Harness.h"

#include <complex>

namespace HtsVeh
{
	/** Road class by the PSD at n0 = 0.1 /m, in m^3 (ISO 8608 class limits, the geometric middle of each class): A 16e-6, B 64e-6, C 256e-6, D 1024e-6, E 4096e-6, F 16384e-6. */
	inline double Iso8608Gd(char Class)
	{
		switch (Class)
		{
		case 'A': return 16e-6;
		case 'B': return 64e-6;
		case 'C': return 256e-6;
		case 'D': return 1024e-6;
		case 'E': return 4096e-6;
		default: return 16384e-6;
		}
	}

	struct RoughProfile
	{
		static constexpr int N = 160;
		double Amp[2][N], Freq[2][N], Phase[2][N];        // per track (0 left, 1 right): amplitude (m), spatial frequency (cycles per metre), phase
		mutable std::vector<double> Table[2];

		RoughProfile(double Gd0, unsigned Seed = 4242)
		{
			unsigned S = Seed;
			auto Rnd = [&S]() { S = S * 1664525u + 1013904223u; return static_cast<double>(S >> 8) / static_cast<double>(1u << 24); };
			const double N0 = 0.1, NMin = 0.02, NMax = 4.0;
			const double Dn = (NMax - NMin) / N;
			for (int T = 0; T < 2; ++T)
				for (int I = 0; I < N; ++I)
				{
					const double Fq = NMin + (I + 0.5) * Dn;
					const double Gd = Gd0 * (N0 / Fq) * (N0 / Fq);       // m^3
					Amp[T][I] = std::sqrt(2.0 * Gd * Dn);
					Freq[T][I] = Fq;
					Phase[T][I] = 6.283185307 * Rnd();
				}
		}

		/** The exact sum of sines (slow: 160 cosines). */
		double HeightExact(int Track, double X) const
		{
			double H = 0.0;
			for (int I = 0; I < N; ++I) H += Amp[Track][I] * std::cos(6.283185307 * Freq[Track][I] * X + Phase[Track][I]);
			return H;
		}

		/** The profile from a table of 2 cm steps over the first 700 m (built on first use), linear in between; beyond it the exact sum. */
		double Height(int Track, double X) const
		{
			constexpr double Step = 0.02;
			constexpr int Count = 35000;
			if (Table[Track].empty()) { Table[Track].resize(Count + 1); for (int I = 0; I <= Count; ++I) Table[Track][I] = HeightExact(Track, I * Step); }
			if (X < 0.0 || X >= Count * Step) return HeightExact(Track, X);
			const double U = X / Step;
			const int I = static_cast<int>(U);
			const double F = U - I;
			return Table[Track][I] * (1.0 - F) + Table[Track][I + 1] * F;
		}

		/** The ground height under (X, Y): the left track for Y < -0.6 m, the right for Y > 0.6 m, blended between. The profile fades in over the first 40 m so that the truck starts on flat ground. */
		double At(double X, double Y) const
		{
			const double T = std::clamp(0.5 + Y / 1.2, 0.0, 1.0);
			const double Fade = std::clamp((X - 10.0) / 40.0, 0.0, 1.0);
			return Fade * ((1.0 - T) * Height(0, X) + T * Height(1, X));
		}
	};

	inline Terrain MakeRoughTerrain(const RoughProfile& P)
	{
		Terrain G;
		G.Height = [&P](double X, double Y) { return P.At(X, Y); };
		return G;
	}

	/** A cobblestone road: setts of 0.1 m with joints 12 mm deep between them (narrow grooves every 0.1 m along and across). */
	inline Terrain MakeCobbleTerrain()
	{
		Terrain G;
		G.Height = [](double X, double Y)
		{
			const double Fade = std::clamp((X - 10.0) / 20.0, 0.0, 1.0);
			auto Groove = [](double U) { const double C = 0.5 * (1.0 + std::cos(6.283185307 * U / 0.10)); const double C2 = C * C, C4 = C2 * C2; return C4 * C2; };
			return -Fade * 0.012 * std::max(Groove(X), Groove(Y));
		};
		return G;
	}

	/** The ISO 2631-1 weighting Wk of a vertical acceleration at a frequency (Hz): band limiting and the seat's sensitivity, from the table of the standard (third octave centres, linear in between). */
	inline double WeightWk(double F)
	{
		static const double Fq[] = { 0.5, 0.63, 0.8, 1.0, 1.25, 1.6, 2.0, 2.5, 3.15, 4.0, 5.0, 6.3, 8.0, 10.0, 12.5, 16.0, 20.0, 25.0, 31.5, 40.0, 50.0, 63.0, 80.0 };
		static const double W[] = { 0.418, 0.459, 0.477, 0.482, 0.484, 0.494, 0.531, 0.631, 0.804, 0.967, 1.039, 1.054, 1.036, 0.988, 0.902, 0.768, 0.636, 0.513, 0.405, 0.314, 0.246, 0.186, 0.132 };
		if (F < 0.5) return 0.418 * (F / 0.5) * (F / 0.5);
		if (F >= 80.0) return 0.132 * (80.0 / F) * (80.0 / F);
		for (int I = 0; I < 22; ++I) if (F <= Fq[I + 1]) { const double T = (F - Fq[I]) / (Fq[I + 1] - Fq[I]); return W[I] + (W[I + 1] - W[I]) * T; }
		return 0.0;
	}

	/** An in-place radix-2 FFT (the length is a power of two). */
	inline void Fft(std::vector<std::complex<double>>& A)
	{
		const size_t N = A.size();
		for (size_t I = 1, J = 0; I < N; ++I)
		{
			size_t Bit = N >> 1;
			for (; J & Bit; Bit >>= 1) J ^= Bit;
			J ^= Bit;
			if (I < J) std::swap(A[I], A[J]);
		}
		for (size_t Len = 2; Len <= N; Len <<= 1)
		{
			const double Ang = -6.283185307179586 / static_cast<double>(Len);
			const std::complex<double> Wl(std::cos(Ang), std::sin(Ang));
			for (size_t I = 0; I < N; I += Len)
			{
				std::complex<double> W(1.0, 0.0);
				for (size_t K = 0; K < Len / 2; ++K)
				{
					const std::complex<double> U = A[I + K], V = A[I + K + Len / 2] * W;
					A[I + K] = U + V; A[I + K + Len / 2] = U - V;
					W *= Wl;
				}
			}
		}
	}

	/** The mean-square of a series split by frequency: Power[k] belongs to the line k at k Rate / M Hz (the mean is removed, a Hann window against the leakage, zero padded to M, a power of two). */
	struct Spectrum
	{
		std::vector<double> Power;
		double Df = 0.0;
	};

	inline Spectrum PowerSpectrum(const std::vector<double>& X, double Rate)
	{
		Spectrum S;
		const size_t N = X.size();
		if (N < 16) return S;
		size_t M = 1;
		while (M < N) M <<= 1;
		double Mean = 0.0;
		for (double V : X) Mean += V;
		Mean /= static_cast<double>(N);
		std::vector<std::complex<double>> A(M, std::complex<double>(0.0, 0.0));
		double SumW2 = 0.0;
		for (size_t I = 0; I < N; ++I) { const double W = 0.5 * (1.0 - std::cos(6.283185307179586 * (I + 0.5) / static_cast<double>(N))); A[I] = (X[I] - Mean) * W; SumW2 += W * W; }
		Fft(A);
		S.Power.assign(M / 2, 0.0);
		for (size_t K = 1; K < M / 2; ++K) S.Power[K] = 2.0 * std::norm(A[K]) / (static_cast<double>(M) * SumW2);
		S.Df = Rate / static_cast<double>(M);
		return S;
	}

	/** Weighted (ISO 2631-1 Wk) and unweighted RMS of a series sampled at Rate Hz. */
	struct RmsResult { double Unweighted = 0.0, Weighted = 0.0; };

	inline RmsResult RmsWk(const std::vector<double>& X, double Rate)
	{
		RmsResult R;
		const Spectrum S = PowerSpectrum(X, Rate);
		double Sum = 0.0, SumW = 0.0;
		for (size_t K = 1; K < S.Power.size(); ++K) { const double W = WeightWk(static_cast<double>(K) * S.Df); Sum += S.Power[K]; SumW += S.Power[K] * W * W; }
		R.Unweighted = std::sqrt(Sum);
		R.Weighted = std::sqrt(SumW);
		return R;
	}

	/** The line of the strongest power between Lo and Hi Hz. */
	inline double DominantFrequency(const std::vector<double>& X, double Rate, double Lo, double Hi)
	{
		const Spectrum S = PowerSpectrum(X, Rate);
		double Best = 0.0, BestF = 0.0;
		for (size_t K = 1; K < S.Power.size(); ++K)
		{
			const double F = static_cast<double>(K) * S.Df;
			if (F >= Lo && F <= Hi && S.Power[K] > Best) { Best = S.Power[K]; BestF = F; }
		}
		return BestF;
	}

	/** The rms of the part of a series between Lo and Hi Hz. */
	inline double BandRms(const std::vector<double>& X, double Rate, double Lo, double Hi)
	{
		const Spectrum S = PowerSpectrum(X, Rate);
		double Sum = 0.0;
		for (size_t K = 1; K < S.Power.size(); ++K) { const double F = static_cast<double>(K) * S.Df; if (F >= Lo && F <= Hi) Sum += S.Power[K]; }
		return std::sqrt(Sum);
	}
}
