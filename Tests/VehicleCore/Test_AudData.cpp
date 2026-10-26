// The recorded engine loops measured: the firing frequency of each file (strongest low partial and the comb that fits best), so that the loops' pitch follows the engine
// (VehicleAudioLogic::LoopNativeRpm). Runs only with --set loops_dir=<folder of the WAV loops> (the files are outside the repository: assets\audio\unity_set).
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

HTS_TEST(AudData_Recorded_Loop_Firing_Frequency)
{
	const auto It = HtsTest::G.Settings.find("loops_dir");
	if (It == HtsTest::G.Settings.end()) return;
	for (const char* Name : { "EngineIdle_Loop.wav", "EngineMid_Loop.wav", "EngineRun_Loop.wav", "EngineLoad_Loop.wav" })
	{
		std::vector<float> X;
		int Fs = 0;
		if (!HtsAud::ReadWavMono(It->second + "/" + Name, X, Fs)) { std::printf("    %s: not a 16-bit PCM WAV\n", Name); continue; }
		const size_t N = 65536;
		if (X.size() < N) { std::printf("    %s: too short\n", Name); continue; }
		// average the magnitude spectra of all 65536-sample frames (half overlap)
		std::vector<double> M(N / 2, 0.0);
		int Frames = 0;
		for (size_t S = 0; S + N <= X.size(); S += N / 2, ++Frames) { const std::vector<double> F = AudTest::Spectrum(X, S, N); for (size_t I = 0; I < M.size(); ++I) M[I] += F[I]; }
		// the comb that holds the most energy: candidate fundamentals 4 .. 140 Hz in 0.05 Hz steps, scored by the energy of its first 12 partials over the energy of the band
		double BestF = 0.0, BestScore = -1.0;
		const double Df = AudTest::BinHz(Fs, N);
		for (double F0 = 4.0; F0 <= 140.0; F0 += 0.05)
		{
			double On = 0.0;
			for (int H = 1; H <= 12; ++H)
			{
				const size_t B = static_cast<size_t>(std::lround(F0 * H / Df));
				if (B + 1 >= M.size()) break;
				On += M[B] * M[B] + 0.5 * (M[B - 1] * M[B - 1] + M[B + 1] * M[B + 1]);
			}
			const double Score = On / std::sqrt(F0);      // a sub-harmonic also fits every partial: prefer the higher of equal combs
			if (Score > BestScore) { BestScore = Score; BestF = F0; }
		}
		const double Pk = AudTest::PeakHz(M, Fs, N, 15.0, 200.0);
		std::printf("    %-22s %d Hz, %.1f s, %d frames: strongest 15-200 Hz %.2f Hz, best comb %.2f Hz -> 6-cyl %.0f rpm, 4-cyl %.0f rpm\n",
			Name, Fs, X.size() / static_cast<double>(Fs), Frames, Pk, BestF, BestF * 20.0, BestF * 30.0);
	}
}
