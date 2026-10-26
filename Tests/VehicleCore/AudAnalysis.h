#pragma once

// Signal analysis for the audio tests: a radix-2 FFT, a Hann-windowed magnitude spectrum, band energies and the harmonic score that tells whether a signal's partials sit on a given
// fundamental. Plain C++, slow and simple on purpose (tests only).

#include <cmath>
#include <complex>
#include <vector>

namespace AudTest
{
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
			const double Ang = -2.0 * 3.14159265358979323846 / static_cast<double>(Len);
			const std::complex<double> W(std::cos(Ang), std::sin(Ang));
			for (size_t I = 0; I < N; I += Len)
			{
				std::complex<double> Wk(1.0, 0.0);
				for (size_t K = 0; K < Len / 2; ++K)
				{
					const std::complex<double> U = A[I + K], V = A[I + K + Len / 2] * Wk;
					A[I + K] = U + V;
					A[I + K + Len / 2] = U - V;
					Wk *= W;
				}
			}
		}
	}

	/** Magnitude spectrum (N/2 bins) of N samples from Start (N a power of two), Hann window. */
	inline std::vector<double> Spectrum(const std::vector<float>& X, size_t Start, size_t N)
	{
		std::vector<std::complex<double>> A(N);
		for (size_t I = 0; I < N; ++I)
		{
			const double W = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(I) / static_cast<double>(N - 1));
			A[I] = (Start + I < X.size() ? static_cast<double>(X[Start + I]) : 0.0) * W;
		}
		Fft(A);
		std::vector<double> M(N / 2);
		for (size_t I = 0; I < N / 2; ++I) M[I] = std::abs(A[I]);
		return M;
	}

	inline double BinHz(double Fs, size_t N) { return Fs / static_cast<double>(N); }

	/** Energy (sum of squared magnitudes) between Lo and Hi Hz. */
	inline double BandEnergy(const std::vector<double>& M, double Fs, size_t N, double Lo, double Hi)
	{
		double E = 0.0;
		const double Df = BinHz(Fs, N);
		for (size_t I = 0; I < M.size(); ++I)
		{
			const double F = static_cast<double>(I) * Df;
			if (F >= Lo && F < Hi) E += M[I] * M[I];
		}
		return E;
	}

	/** Energy within +-Tol (relative) of the multiples of F0 up to MaxHz, against all energy from 0.5 F0 to MaxHz: 1 = every partial on the harmonic comb. */
	inline double HarmonicShare(const std::vector<double>& M, double Fs, size_t N, double F0, double MaxHz, double Tol = 0.04)
	{
		double On = 0.0, All = 0.0;
		const double Df = BinHz(Fs, N);
		for (size_t I = 0; I < M.size(); ++I)
		{
			const double F = static_cast<double>(I) * Df;
			if (F < 0.5 * F0 || F > MaxHz) continue;
			const double E = M[I] * M[I];
			All += E;
			const double H = F / F0;
			const double Near = std::fabs(H - std::round(H));
			if (std::round(H) >= 1.0 && Near * F0 <= std::max(Tol * F0, 1.5 * Df)) On += E;
		}
		return All > 0.0 ? On / All : 0.0;
	}

	/** The frequency of the strongest bin between Lo and Hi Hz, refined by a parabola through its neighbours. */
	inline double PeakHz(const std::vector<double>& M, double Fs, size_t N, double Lo, double Hi)
	{
		const double Df = BinHz(Fs, N);
		size_t Best = 0;
		double BestM = -1.0;
		for (size_t I = 1; I + 1 < M.size(); ++I)
		{
			const double F = static_cast<double>(I) * Df;
			if (F < Lo || F > Hi) continue;
			if (M[I] > BestM) { BestM = M[I]; Best = I; }
		}
		if (Best == 0) return 0.0;
		const double A = M[Best - 1], B = M[Best], C = M[Best + 1];
		const double D = (A - 2.0 * B + C);
		const double Off = std::fabs(D) > 1e-12 ? 0.5 * (A - C) / D : 0.0;
		return (static_cast<double>(Best) + Off) * Df;
	}

	inline double Rms(const std::vector<float>& X, size_t Start, size_t N)
	{
		double S = 0.0;
		size_t Cnt = 0;
		for (size_t I = Start; I < Start + N && I < X.size(); ++I) { S += static_cast<double>(X[I]) * X[I]; ++Cnt; }
		return Cnt ? std::sqrt(S / static_cast<double>(Cnt)) : 0.0;
	}

	inline double Db(double Ratio) { return 20.0 * std::log10(std::max(Ratio, 1e-12)); }
}
