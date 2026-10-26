// The offline mix of the recorded layers (Vehicle/Core/HtsAudOffline.h): a sample voice that plays a recording like the game's audio components do (pitch by resampling, ramped gain,
// the sample low-pass), and the 60 s highlight of the heavy truck for the producer's ear: the synthesiser and, when the files are given, our own recordings on top.
// --set loops_dir=<assets\audio\unity_set> --set audio_out=<folder> writes highlight_heavy6.wav (hybrid) and highlight_heavy6_synth_only.wav.
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudOffline.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float OfFs = 48000.f;

	Recording Sine(double Hz, double Seconds, int Rate)
	{
		Recording R;
		R.SampleRate = Rate;
		R.Mono.resize(static_cast<size_t>(Seconds * Rate));
		for (size_t I = 0; I < R.Mono.size(); ++I) R.Mono[I] = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * Hz * static_cast<double>(I) / Rate));
		return R;
	}

	std::vector<float> Left(const std::vector<float>& Stereo)
	{
		std::vector<float> L(Stereo.size() / 2);
		for (size_t I = 0; I < L.size(); ++I) L[I] = Stereo[2 * I];
		return L;
	}

	double SegRms(const std::vector<float>& Stereo, double A, double B)
	{
		double S = 0.0;
		size_t N = 0;
		for (size_t I = static_cast<size_t>(A * OfFs) * 2; I < static_cast<size_t>(B * OfFs) * 2 && I < Stereo.size(); I += 2) { S += static_cast<double>(Stereo[I]) * Stereo[I]; ++N; }
		return N ? std::sqrt(S / static_cast<double>(N)) : 0.0;
	}
}

HTS_TEST(AudOffline_SampleVoice_Plays_A_Recording_At_Its_Pitch)
{
	const Recording R = Sine(200.0, 1.0, 44100);                // a recording at another rate than the mix
	for (float Pitch : { 1.f, 1.5f, 0.75f })
	{
		SampleVoice V;
		V.Start(&R, true, 1.f, Pitch);
		std::vector<float> Out(2 * 48000, 0.f);
		V.MixInto(Out.data(), 48000, OfFs);
		const std::vector<float> L = Left(Out);
		const size_t N = 16384;
		const double Pk = AudTest::PeakHz(AudTest::Spectrum(L, L.size() - N, N), OfFs, N, 50.0, 1000.0);
		HTS_CHECK_NEAR(Pk, 200.0 * Pitch, 2.0);
		HTS_CHECK(std::fabs(L[0]) < 0.05f);                     // the gain starts from silence (ramped, no click)
		HTS_CHECK(V.Playing());                                  // a loop goes on
	}
	// a one-shot ends after its length / pitch and leaves silence
	SampleVoice Once;
	Once.Start(&R, false, 1.f, 2.f);
	std::vector<float> Out(2 * 48000, 0.f);
	Once.MixInto(Out.data(), 48000, OfFs);
	HTS_CHECK(!Once.Playing());
	HTS_CHECK(AudTest::Rms(Left(Out), 30000, 10000) < 1e-6);       // 0.5 s of sound, then nothing
	HTS_CHECK(AudTest::Rms(Left(Out), 2000, 10000) > 0.1);
}

HTS_TEST(AudOffline_SampleVoice_Lowpass_And_Gain)
{
	const Recording R = Sine(6000.0, 1.0, 48000);
	SampleVoice Open, Dull, Quiet;
	Open.Start(&R, true, 1.f, 1.f); Dull.Start(&R, true, 1.f, 1.f); Quiet.Start(&R, true, 0.25f, 1.f);
	Dull.Set(1.f, 1.f, 1500.f);
	std::vector<float> A(2 * 24000, 0.f), B(2 * 24000, 0.f), C(2 * 24000, 0.f);
	Open.MixInto(A.data(), 24000, OfFs); Dull.MixInto(B.data(), 24000, OfFs); Quiet.MixInto(C.data(), 24000, OfFs);
	const double Ra = AudTest::Rms(Left(A), 12000, 12000), Rb = AudTest::Rms(Left(B), 12000, 12000), Rc = AudTest::Rms(Left(C), 12000, 12000);
	HTS_CHECK_MSG(Rb < 0.15 * Ra, "the cab low-pass takes a 6 kHz tone down by more than 16 dB");
	HTS_CHECK_NEAR(Rc / Ra, 0.25, 0.02);
	// mixing adds to what is in the buffer
	std::vector<float> D(2 * 24000, 0.25f);
	SampleVoice Silent;
	Silent.MixInto(D.data(), 24000, OfFs);
	HTS_CHECK(D[1000] == 0.25f);
}

HTS_TEST(AudOffline_SampleVoice_Survives_Garbage)
{
	Recording Empty, Broken;
	Broken.Mono = { 0.1f, 0.2f };
	Broken.SampleRate = 0;
	const Recording Ok = Sine(300.0, 0.1, 48000);
	std::vector<float> Out(2 * 4800, 0.f);
	const Recording* const Cases[] = { nullptr, &Empty, &Broken, &Ok };
	for (const Recording* R : Cases)
	{
		SampleVoice V;
		V.Start(R, true, std::nanf(""), INFINITY);
		V.Set(INFINITY, std::nanf(""), -5.f);
		V.MixInto(Out.data(), 4800, OfFs);
		V.MixInto(nullptr, 4800, OfFs);
		V.MixInto(Out.data(), -1, std::nanf(""));
	}
	bool bFinite = true;
	for (float X : Out) bFinite = bFinite && std::isfinite(X) && std::fabs(X) <= 4.f;
	HTS_CHECK(bFinite);
}

HTS_TEST(AudOffline_Highlight_Is_60_Seconds_And_Tells_The_Story)
{
	const EngineProfile P = MakeHeavy6();
	const std::vector<float> Synth = RenderHighlight(P, OfFs, nullptr);
	HTS_REQUIRE(Synth.size() == static_cast<size_t>(60 * OfFs) * 2);
	float Mx = 0.f;
	bool bFinite = true;
	for (float V : Synth) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite);
	HTS_CHECK(Mx <= 1.f);
	HTS_CHECK(SegRms(Synth, 0.0, 0.9) < 1e-4);                  // key off
	HTS_CHECK(SegRms(Synth, 4.0, 7.5) > 1e-3);                  // idle
	HTS_CHECK(SegRms(Synth, 12.0, 20.0) > 2.0 * SegRms(Synth, 4.0, 7.5));   // pulling away under full load
	HTS_CHECK(SegRms(Synth, 59.0, 60.0) < 0.2 * SegRms(Synth, 4.0, 7.5));  // key off at the end

	// with recordings on top (test tones here; the real files when loops_dir is given) the mix changes and still never clips
	OfflineRecordings Fake;
	for (int I = 0; I < 4; ++I) Fake.Loop[I] = Sine(60.0 + 20.0 * I, 2.0, 44100);
	Fake.StarterLoop = Sine(400.0, 0.5, 44100); Fake.Puff = Sine(3000.0, 0.4, 44100); Fake.Release = Sine(2500.0, 0.8, 44100);
	Fake.Click = Sine(1500.0, 0.05, 44100); Fake.Beeper = Sine(1200.0, 1.0, 44100); Fake.Horn = Sine(420.0, 1.5, 44100);
	const std::vector<float> Hybrid = RenderHighlight(P, OfFs, &Fake);
	HTS_REQUIRE(Hybrid.size() == Synth.size());
	HTS_CHECK(Hybrid != Synth);
	Mx = 0.f;
	for (float V : Hybrid) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite);
	HTS_CHECK(Mx <= 1.f);
	HTS_CHECK(SegRms(Hybrid, 0.0, 0.9) < 1e-4);                 // the recordings respect the key too

	// the real files: the producer's listening material
	const auto Dir = HtsTest::G.Settings.find("loops_dir");
	const auto Out = HtsTest::G.Settings.find("audio_out");
	if (Dir == HtsTest::G.Settings.end() || Out == HtsTest::G.Settings.end()) return;
	OfflineRecordings Real;
	const char* LoopNames[4] = { "EngineIdle_Loop.wav", "EngineMid_Loop.wav", "EngineRun_Loop.wav", "EngineLoad_Loop.wav" };
	int Loaded = 0;
	auto Load = [&](Recording& R, const std::string& File) { if (ReadWavMono(Dir->second + "/" + File, R.Mono, R.SampleRate)) ++Loaded; else std::printf("    could not read %s\n", File.c_str()); };
	for (int I = 0; I < 4; ++I) Load(Real.Loop[I], LoopNames[I]);
	Load(Real.StarterLoop, "Starter_PV3S_Loop.wav"); Load(Real.Puff, "AirPuff.wav"); Load(Real.Release, "AirRelease.wav");
	Load(Real.Beeper, "ReverseBeeper_Loop.wav"); Load(Real.Horn, "Horn_Truck.wav"); Load(Real.Click, "raw/gear_shift_qubodup_157451.wav");
	std::printf("    %d of 10 recordings loaded\n", Loaded);
	const std::vector<float> Real60 = RenderHighlight(P, OfFs, &Real);
	Mx = 0.f;
	for (float V : Real60) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite && Mx <= 1.f);
	{
		// a click is a sample step far above the music's own: the largest step of each 50 ms window against the 99th percentile of all steps
		std::vector<float> Steps;
		for (size_t I = 2; I < Real60.size(); I += 2) Steps.push_back(std::fabs(Real60[I] - Real60[I - 2]));
		std::vector<float> Sorted = Steps;
		std::nth_element(Sorted.begin(), Sorted.begin() + static_cast<long>(Sorted.size() * 99 / 100), Sorted.end());
		const float P99 = Sorted[Sorted.size() * 99 / 100];
		float Worst = 0.f;
		size_t WorstAt = 0;
		for (size_t I = 0; I < Steps.size(); ++I) if (Steps[I] > Worst) { Worst = Steps[I]; WorstAt = I; }
		std::printf("    hybrid highlight: largest sample step %.4f at %.3f s, 99th percentile %.4f (ratio %.1f)\n", Worst, WorstAt / OfFs, P99, Worst / std::max(P99, 1e-9f));
		HTS_CHECK_MSG(Worst < 12.f * P99, "no click in the hybrid highlight");
	}
	if (WriteWav16(Out->second + "/highlight_heavy6.wav", Real60, static_cast<int>(OfFs), 2)) std::printf("    wrote %s/highlight_heavy6.wav\n", Out->second.c_str());
	if (WriteWav16(Out->second + "/highlight_heavy6_synth_only.wav", Synth, static_cast<int>(OfFs), 2)) std::printf("    wrote %s/highlight_heavy6_synth_only.wav\n", Out->second.c_str());
	if (HtsTest::G.bVerbose)
		for (double T = 0.0; T < 60.0; T += 3.0)
			std::printf("    %4.0f s  hybrid rms %6.1f dBFS   synth only %6.1f dBFS\n", T, AudTest::Db(SegRms(Real60, T, T + 3.0)), AudTest::Db(SegRms(Synth, T, T + 3.0)));
}
