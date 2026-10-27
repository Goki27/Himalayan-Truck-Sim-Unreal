#pragma once

// Objective quality measures of a rendered sound for the audio tests (the checks a listener would make by ear): loudness after ITU-R BS.1770-4 (K-weighting, 400 ms gated blocks),
// comb filtering (a sharp peak of the real cepstrum: the periodic ripple that a copy of the sound a few ms later leaves on the spectrum), zipper noise (high-frequency bursts when a
// parameter steps), clicks (a jump far above the local level), the spectrum's low body. Plain C++, slow and simple (tests only).

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "AudAnalysis.h"

namespace AudQ
{
	constexpr double QPi = 3.14159265358979323846;

	/** A biquad (direct form I). */
	struct Biquad
	{
		double B0, B1, B2, A1, A2, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
		double Run(double X) { const double Y = B0 * X + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2; X2 = X1; X1 = X; Y2 = Y1; Y1 = Y; return Y; }
	};

	/** Integrated loudness in LUFS of an interleaved stereo (Channels 2) or mono signal at 48 kHz: BS.1770-4 K-weighting (the standard's 48 kHz coefficients), 400 ms blocks with 75 %
	 *  overlap, the absolute gate at -70 LUFS and the relative gate 10 LU under the ungated level. -inf (-200) for silence. */
	inline double Lufs(const std::vector<float>& X, int Channels, size_t FromFrame = 0, size_t ToFrame = SIZE_MAX)
	{
		const size_t Frames = std::min(X.size() / static_cast<size_t>(Channels), ToFrame);
		std::vector<std::vector<double>> Z(static_cast<size_t>(Channels));
		for (int C = 0; C < Channels; ++C)
		{
			Biquad Shelf{ 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 };
			Biquad Hp{ 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
			Z[static_cast<size_t>(C)].resize(Frames > FromFrame ? Frames - FromFrame : 0);
			for (size_t I = FromFrame; I < Frames; ++I) { const double Y = Hp.Run(Shelf.Run(X[I * static_cast<size_t>(Channels) + static_cast<size_t>(C)])); Z[static_cast<size_t>(C)][I - FromFrame] = Y * Y; }
		}
		const size_t N = Z[0].size(), Blk = 19200, Hop = 4800;
		if (N < Blk) return -200.0;
		std::vector<double> Bl;
		for (size_t S = 0; S + Blk <= N; S += Hop)
		{
			double Sum = 0.0;
			for (int C = 0; C < Channels; ++C) for (size_t I = S; I < S + Blk; ++I) Sum += Z[static_cast<size_t>(C)][I];
			Bl.push_back(Sum / static_cast<double>(Blk));
		}
		auto Loud = [](double Ms) { return -0.691 + 10.0 * std::log10(std::max(Ms, 1e-30)); };
		double Sum = 0.0; int Cnt = 0;
		for (double B : Bl) if (Loud(B) > -70.0) { Sum += B; ++Cnt; }
		if (!Cnt) return -200.0;
		const double Rel = Loud(Sum / Cnt) - 10.0;
		Sum = 0.0; Cnt = 0;
		for (double B : Bl) if (Loud(B) > -70.0 && Loud(B) > Rel) { Sum += B; ++Cnt; }
		return Cnt ? Loud(Sum / Cnt) : -200.0;
	}

	/** Comb score: the real cepstrum of the averaged log power spectrum (4096-point Hann frames), its largest value at quefrencies 0.5-8 ms (away from the multiples of the firing interval
	 *  by +-5 %, where an engine's own harmonics sit) over the rms of that range. A delayed copy of the sound mixed in leaves one sharp peak (scores well above 8); a clean engine, a
	 *  resonance, noise stay near 4. Mono, Fs. */
	inline double CombScore(const std::vector<float>& X, double Fs, double FiringHz)
	{
		const size_t N = 4096;
		std::vector<double> Pow(N, 0.0);
		int Frames = 0;
		for (size_t S = 0; S + N <= X.size(); S += N / 2)
		{
			std::vector<std::complex<double>> A(N);
			for (size_t I = 0; I < N; ++I) A[I] = X[S + I] * (0.5 - 0.5 * std::cos(2.0 * QPi * static_cast<double>(I) / static_cast<double>(N - 1)));
			AudTest::Fft(A);
			for (size_t I = 0; I < N; ++I) Pow[I] += std::norm(A[I]);
			++Frames;
		}
		if (!Frames) return 0.0;
		double Floor = 0.0;
		for (double P : Pow) Floor = std::max(Floor, P);
		// the envelope through the harmonic peaks (a sliding maximum one firing interval wide): the firing's own comb of harmonics goes, the ripple a delayed copy leaves on them stays
		const int Half = std::max(1, static_cast<int>(std::lround(0.5 * std::max(FiringHz, 1.0) / (Fs / static_cast<double>(N)))));
		std::vector<double> Env(N);
		for (int I = 0; I < static_cast<int>(N / 2); ++I)
		{
			double M = 0.0;
			for (int K = std::max(0, I - Half); K <= std::min(static_cast<int>(N / 2) - 1, I + Half); ++K) M = std::max(M, Pow[static_cast<size_t>(K)]);
			Env[static_cast<size_t>(I)] = M;
			if (I > 0) Env[N - static_cast<size_t>(I)] = M;
		}
		Env[N / 2] = Env[N / 2 - 1];
		std::vector<std::complex<double>> C(N);
		for (size_t I = 0; I < N; ++I) C[I] = std::log(Env[I] + 1e-9 * Floor);
		AudTest::Fft(C);      // forward again: the cepstrum of a real even sequence, up to scale and order
		const double Period = FiringHz > 0.0 ? Fs / FiringHz : 1e30;
		std::vector<double> V;
		double Top = 0.0;
		for (size_t Q = static_cast<size_t>(0.0005 * Fs); Q <= static_cast<size_t>(0.008 * Fs) && Q < N / 2; ++Q)
		{
			const double K = static_cast<double>(Q) / Period;
			if (std::round(K) >= 1.0 && std::fabs(K - std::round(K)) < 0.05 * std::round(K)) continue;
			const double M = std::abs(C[Q]);
			V.push_back(M);
			Top = std::max(Top, M);
		}
		double Sq = 0.0;
		for (double M : V) Sq += M * M;
		return V.empty() ? 0.0 : Top / std::sqrt(Sq / static_cast<double>(V.size()));
	}

	/** Mono mix of an interleaved stereo signal. */
	inline std::vector<float> Mono(const std::vector<float>& St)
	{
		std::vector<float> M(St.size() / 2);
		for (size_t I = 0; I < M.size(); ++I) M[I] = 0.5f * (St[2 * I] + St[2 * I + 1]);
		return M;
	}

	/** Energy above Hz (one-pole high-pass, twice) in dB relative to full scale, over the whole signal. */
	inline double HighDb(const std::vector<float>& X, double Fs, double Hz)
	{
		const double A = std::exp(-2.0 * QPi * Hz / Fs);
		double L1 = 0.0, L2 = 0.0, Sq = 0.0;
		for (float V : X) { L1 = A * L1 + (1.0 - A) * V; L2 = A * L2 + (1.0 - A) * L1; const double H = V - L2; Sq += H * H; }
		return 10.0 * std::log10(std::max(Sq / std::max<size_t>(1, X.size()), 1e-30));
	}

	/** The worst click: the largest sample-to-sample step over the rms of the 10 ms around it (a smooth signal's steps stay within a few times its rms x 2 pi f / Fs). */
	inline double WorstStepOverRms(const std::vector<float>& X, double Fs)
	{
		const size_t W = static_cast<size_t>(0.005 * Fs);
		double Worst = 0.0;
		for (size_t I = W + 1; I + W < X.size(); I += 1)
		{
			const double Step = std::fabs(static_cast<double>(X[I]) - X[I - 1]);
			if (Step < 1e-6) continue;
			if (Step < Worst * 1e-3) continue;
			double Sq = 0.0;
			for (size_t K = I - W; K < I + W; K += 4) Sq += static_cast<double>(X[K]) * X[K];
			const double Rms = std::sqrt(Sq / static_cast<double>(W / 2));
			Worst = std::max(Worst, Step / std::max(Rms, 1e-4));
		}
		return Worst;
	}

	/** Share of the energy between Lo and Hi Hz (Hann spectrum over the whole signal, power-of-two length). */
	inline double BandShare(const std::vector<float>& X, double Fs, double Lo, double Hi)
	{
		size_t N = 1; while (N * 2 <= X.size()) N *= 2;
		const auto M = AudTest::Spectrum(X, 0, N);
		return AudTest::BandEnergy(M, Fs, N, Lo, Hi) / std::max(AudTest::BandEnergy(M, Fs, N, 20.0, Fs / 2.0), 1e-30);
	}
}
