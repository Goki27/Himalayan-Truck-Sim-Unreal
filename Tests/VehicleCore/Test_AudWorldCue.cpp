// The world's machine sounds (Vehicle/Core/HtsAudWorldCue.h): the toll barrier's motor spins up, runs until it is stopped and ends on a clunk (or stops itself), the receipt beeps high, the
// refusal buzzes low, the booth hums on the 100 Hz of 50 Hz mains and fades on and off; hostile rates, triggers and buffers. --set audio_out=<dir> writes toll_sounds.wav.
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudWav.h"
#include "Vehicle/Core/HtsAudWorldCue.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float WcFs = 48000.f;

	std::vector<float> WcRun(WorldCueSynth& S, double Seconds)
	{
		std::vector<float> Out(static_cast<size_t>(Seconds * WcFs));
		for (size_t F = 0; F < Out.size(); F += 480) S.Render(Out.data() + F, static_cast<int>(std::min<size_t>(480, Out.size() - F)));
		return Out;
	}

	double WcPeak(const std::vector<float>& X, size_t A = 0, size_t B = SIZE_MAX)
	{
		double P = 0.0;
		for (size_t I = A; I < std::min(B, X.size()); ++I) P = std::max(P, static_cast<double>(std::fabs(X[I])));
		return P;
	}
}

HTS_TEST(AudWorld_Barrier_Motor_Spins_Up_Runs_And_Clunks_To_A_Stop)
{
	WorldCueSynth S(WcFs, 1);
	HTS_CHECK(!S.Active());
	S.Trigger(WorldSound::MotorUp);
	HTS_CHECK(S.Active() && S.MotorRunning());
	const std::vector<float> Run = WcRun(S, 2.5);
	// spin-up: the whine's pitch climbs over the first few tenths of a second
	const size_t N = 4096;
	const double Early = AudTest::PeakHz(AudTest::Spectrum(Run, 1200, N), WcFs, N, 150.0, 2500.0);
	const double Steady = AudTest::PeakHz(AudTest::Spectrum(Run, static_cast<size_t>(1.5 * WcFs), N), WcFs, N, 150.0, 2500.0);
	HTS_CHECK_MSG(Steady > 1.2 * Early, std::to_string(Early) + " Hz -> " + std::to_string(Steady) + " Hz");
	HTS_CHECK(AudTest::Rms(Run, static_cast<size_t>(1.5 * WcFs), 24000) > 0.01);
	S.Trigger(WorldSound::MotorStop);
	HTS_CHECK(!S.MotorRunning());
	const std::vector<float> Stop = WcRun(S, 1.0);
	// the clunk: a hard low knock right after the stop, then silence
	HTS_CHECK(WcPeak(Stop, 0, 4800) > 1.5 * AudTest::Rms(Run, static_cast<size_t>(1.5 * WcFs), 24000));
	HTS_CHECK(AudTest::BandEnergy(AudTest::Spectrum(Stop, 0, 4096), WcFs, 4096, 50.0, 300.0) > 0.0);
	HTS_CHECK(WcPeak(Stop, 36000) < 1e-3);
	HTS_CHECK(!S.Active());
}

HTS_TEST(AudWorld_A_Motor_Nobody_Stops_Stops_Itself)
{
	WorldCueSynth S(WcFs, 2);
	S.Trigger(WorldSound::MotorDown);
	WcRun(S, WorldCueSynth::MaxMotorSeconds + 1.5);
	HTS_CHECK(!S.MotorRunning() && !S.Active());
	// a new direction while running keeps one motor going, no second clunk in between
	S.Trigger(WorldSound::MotorUp);
	WcRun(S, 1.0);
	S.Trigger(WorldSound::MotorDown);
	const std::vector<float> X = WcRun(S, 0.5);
	HTS_CHECK(S.MotorRunning() && AudTest::Rms(X, 0, X.size()) > 0.005);
}

HTS_TEST(AudWorld_Receipt_Beeps_High_Refusal_Buzzes_Low)
{
	WorldCueSynth R(WcFs, 3), D(WcFs, 3);
	R.Trigger(WorldSound::Receipt);
	D.Trigger(WorldSound::Denied);
	const std::vector<float> Rx = WcRun(R, 2.0), Dx = WcRun(D, 2.0);
	HTS_CHECK(!R.Active() && !D.Active());                     // both are over within 2 s
	const size_t N = 16384;
	const std::vector<double> Rm = AudTest::Spectrum(Rx, 0, N * 4 < Rx.size() ? N * 4 : N), Dm = AudTest::Spectrum(Dx, 0, N);
	const size_t Nr = N * 4 < Rx.size() ? N * 4 : N;
	HTS_CHECK(AudTest::BandEnergy(Rm, WcFs, Nr, 2000.0, 4000.0) > AudTest::BandEnergy(Rm, WcFs, Nr, 50.0, 1000.0));
	HTS_CHECK(AudTest::BandEnergy(Dm, WcFs, N, 100.0, 900.0) > 2.0 * AudTest::BandEnergy(Dm, WcFs, N, 2000.0, 8000.0));
	HTS_CHECK(WcPeak(Rx) > 0.05 && WcPeak(Dx) > 0.05);
}

HTS_TEST(AudWorld_Booth_Hums_On_Mains_And_Fades)
{
	WorldCueSynth S(WcFs, 4);
	S.Trigger(WorldSound::BoothOn);
	S.Trigger(WorldSound::BoothOn);                            // twice is harmless
	const std::vector<float> X = WcRun(S, 3.0);
	const size_t N = 65536;
	const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
	HTS_CHECK(AudTest::BandEnergy(M, WcFs, N, 98.0, 102.0) > 0.2 * AudTest::BandEnergy(M, WcFs, N, 60.0, 400.0));   // the transformer's 100 Hz leads the low band
	HTS_CHECK(AudTest::Rms(X, 0, 2400) < AudTest::Rms(X, X.size() - 24000, 24000));   // it fades in
	const double On = AudTest::Rms(X, X.size() - 24000, 24000);
	HTS_CHECK(On > 0.003 && On < 0.05);                        // a quiet bed, not a machine room
	S.Trigger(WorldSound::BoothOff);
	const std::vector<float> Off = WcRun(S, 1.5);
	HTS_CHECK(AudTest::Rms(Off, 0, 1200) > 0.3 * On);         // no cut
	HTS_CHECK(WcPeak(Off, Off.size() - 4800) == 0.0 && !S.Active());
}

HTS_TEST(AudWorld_Break_Hostile_Rates_Triggers_And_Buffers)
{
	const float Rates[] = { 8000.f, 44100.f, 192000.f, 0.f, -1.f, std::nanf(""), INFINITY };
	std::vector<float> Buf(1024);
	for (float Rt : Rates)
	{
		WorldCueSynth S(Rt, 5);
		HTS_CHECK(std::isfinite(S.SampleRate()) && S.SampleRate() >= 8000.f && S.SampleRate() <= 192000.f);
		bool bOk = true;
		for (int B = 0; B < 400; ++B)
		{
			S.Trigger(static_cast<WorldSound>(B % 10));          // past Count too: ignored
			S.Render(Buf.data(), 1024);
			for (float V : Buf) bOk = bOk && std::isfinite(V) && std::fabs(V) <= 1.f;
		}
		HTS_CHECK_MSG(bOk, "rate " + std::to_string(Rt));
		S.Render(Buf.data(), 0);
		S.Render(Buf.data(), -3);
		S.Render(nullptr, 64);
	}
	WorldCueSynth Q(WcFs, 6);
	Q.Trigger(static_cast<WorldSound>(200));
	HTS_CHECK(!Q.Active());
	Q.Trigger(WorldSound::MotorStop);                          // a stop with no motor: nothing, no clunk out of nowhere
	Q.Trigger(WorldSound::BoothOff);
	HTS_CHECK(!Q.Active());
}

HTS_TEST(AudWorld_Listening_File)
{
	const auto Out = HtsTest::G.Settings.find("audio_out");
	if (Out == HtsTest::G.Settings.end()) return;
	WorldCueSynth S(WcFs, 1);
	std::vector<float> All;
	auto Run = [&](double Sec) { const std::vector<float> X = WcRun(S, Sec); All.insert(All.end(), X.begin(), X.end()); };
	S.Trigger(WorldSound::BoothOn); Run(2.0);
	S.Trigger(WorldSound::Receipt); Run(1.5);
	S.Trigger(WorldSound::MotorUp); Run(2.2);
	S.Trigger(WorldSound::MotorStop); Run(3.0);
	S.Trigger(WorldSound::MotorDown); Run(2.2);
	S.Trigger(WorldSound::MotorStop); Run(1.5);
	S.Trigger(WorldSound::Denied); Run(1.5);
	S.Trigger(WorldSound::BoothOff); Run(1.5);
	std::vector<float> Stereo(All.size() * 2);
	for (size_t I = 0; I < All.size(); ++I) Stereo[2 * I] = Stereo[2 * I + 1] = All[I];
	WriteWav16(Out->second + "/toll_sounds.wav", Stereo, static_cast<int>(WcFs), 2);
	std::printf("    wrote %s/toll_sounds.wav\n", Out->second.c_str());
}
