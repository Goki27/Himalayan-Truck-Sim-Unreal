// The engine body from recordings (Vehicle/Core/HtsAudGrain.h): the cut finds the firings of a recording, the grain engine plays one grain per firing so the rhythm follows the rpm while
// the recorded resonances stay put (content resampled by at most 15 %), the level holds over the rpm range, two banks blend per firing without combing, and hostile input is refused.
// The signals are made here: a firing is a decaying 120 Hz body, a 900 Hz ring and a 2 ms knock of noise (an exhaust pulse in miniature), so every expectation is known exactly.
#include "AudAnalysis.h"
#include "AudQuality.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudGrain.h"

#include <algorithm>
#include <cstdio>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float GrFs = 48000.f;
	constexpr double GrPi = 3.14159265358979323846;

	/** Seconds of a firing train at FiringHz: each firing a 120 Hz body (decay 12 ms) and a RingHz ring (decay 4 ms), amplitudes +-10 %, a little noise. Onsets (samples) into OnsetsOut. */
	std::vector<float> GrTrain(double FiringHz, double Seconds, double RingHz = 900.0, uint32_t Seed = 7, std::vector<double>* OnsetsOut = nullptr, double DelayMs = 0.0)
	{
		const size_t N = static_cast<size_t>(Seconds * GrFs);
		std::vector<float> X(N, 0.f);
		uint32_t R = Seed;
		auto Rnd = [&R]() { R ^= R << 13; R ^= R >> 17; R ^= R << 5; return static_cast<double>(R >> 8) / 16777216.0; };
		const double Period = GrFs / FiringHz;
		for (double On = 0.37 * Period + DelayMs * 0.001 * GrFs; On < static_cast<double>(N); On += Period)
		{
			if (OnsetsOut) OnsetsOut->push_back(On);
			const double A = 0.3 * (0.9 + 0.2 * Rnd());
			const size_t S0 = static_cast<size_t>(std::ceil(On));
			for (size_t I = S0; I < std::min(N, S0 + static_cast<size_t>(0.06 * GrFs)); ++I)
			{
				const double T = (static_cast<double>(I) - On) / GrFs;
				const double Knock = 0.25 * std::exp(-T / 0.002) * (2.0 * Rnd() - 1.0);      // the combustion's broadband knock
				X[I] += static_cast<float>(A * (std::exp(-T / 0.012) * std::sin(2.0 * GrPi * 120.0 * T) + 0.5 * std::exp(-T / 0.004) * std::sin(2.0 * GrPi * RingHz * T) + Knock));
			}
		}
		for (float& V : X) V += static_cast<float>(0.002 * (2.0 * Rnd() - 1.0));
		return X;
	}

	std::shared_ptr<GrainSet> GrSet(std::initializer_list<std::pair<double, double>> HzLoad, double RingHz = 900.0)
	{
		auto S = std::make_shared<GrainSet>();
		for (const auto& [Hz, Load] : HzLoad)
		{
			GrainBank B; std::string Why;
			HTS_CHECK_MSG(BuildGrainBank(GrTrain(Hz, 4.0, RingHz), GrFs, Hz * 1.1, Load, "b", B, Why), Why);
			S->Banks.push_back(std::move(B));
		}
		return S;
	}

	/** Seconds of the engine firing at FiringHz (one Fire per interval, sub-sample exact), Load, Amp 1. */
	std::vector<float> GrPlay(GrainEngine& E, double FiringHz, double Seconds, double Load = 0.0)
	{
		const size_t N = static_cast<size_t>(Seconds * GrFs);
		std::vector<float> Y(N);
		const double Period = GrFs / FiringHz;
		double Next = 0.0;
		for (size_t I = 0; I < N; ++I)
		{
			while (Next < static_cast<double>(I) + 1.0) { E.Fire(std::max(0.0, Next - static_cast<double>(I)), FiringHz, Load, 1.f); Next += Period; }
			Y[I] = E.Next();
		}
		return Y;
	}

	/** The strongest periodicity of the pulse envelope (rectified, low-passed at 300 Hz), Hz, between Lo and Hi. */
	double GrPulseHz(const std::vector<float>& X, double Lo, double Hi)
	{
		std::vector<double> Env(X.size());
		const double A = 1.0 - std::exp(-2.0 * GrPi * 300.0 / GrFs);
		double E1 = 0.0, E2 = 0.0, Mean = 0.0;
		for (size_t I = 0; I < X.size(); ++I) { E1 += A * (std::fabs(X[I]) - E1); E2 += A * (E1 - E2); Env[I] = E2; Mean += E2; }
		Mean /= static_cast<double>(X.size());
		for (double& V : Env) V -= Mean;
		const int LoLag = static_cast<int>(GrFs / Hi), HiLag = static_cast<int>(GrFs / Lo);
		double Best = -1e30; int BestLag = 0;
		for (int L = LoLag; L <= HiLag; ++L)
		{
			double C = 0.0;
			for (size_t I = 0; I + static_cast<size_t>(L) < Env.size(); I += 2) C += Env[I] * Env[I + static_cast<size_t>(L)];
			if (C > Best) { Best = C; BestLag = L; }
		}
		return BestLag ? GrFs / BestLag : 0.0;
	}

	double GrRms(const std::vector<float>& X, size_t From = 0) { return AudTest::Rms(X, From, X.size() - From); }
}

HTS_TEST(AudGrain_Cut_Finds_The_Firing_Frequency_And_Every_Firing)
{
	std::vector<double> On;
	const std::vector<float> X = GrTrain(41.8, 4.0, 900.0, 7, &On);
	GrainBank B; std::string Why;
	HTS_REQUIRE(BuildGrainBank(X, GrFs, 46.0, 0.0, "idle", B, Why));
	HTS_CHECK_MSG(std::fabs(B.FiringHz - 41.8) < 0.4, std::to_string(B.FiringHz));
	HTS_CHECK_NEAR(B.PeriodSamples, GrFs / 41.8, 0.01 * GrFs / 41.8);
	HTS_CHECK_MSG(B.Epochs.size() + 4 >= On.size() && B.Epochs.size() <= On.size(), std::to_string(B.Epochs.size()) + " epochs for " + std::to_string(On.size()) + " firings");
	// every epoch sits at the same place of its firing (the grains then overlap in phase): the offset to the nearest onset varies by less than 0.3 ms
	std::vector<double> Off;
	for (double Ep : B.Epochs)
	{
		double Best = 1e30;
		for (double O : On) if (std::fabs(Ep - O) < std::fabs(Best)) Best = Ep - O;
		Off.push_back(Best);
	}
	double M = 0.0; for (double V : Off) M += V; M /= static_cast<double>(Off.size());
	double S = 0.0; for (double V : Off) S += (V - M) * (V - M); S = std::sqrt(S / static_cast<double>(Off.size()));
	HTS_CHECK_MSG(S < 0.0003 * GrFs, "epoch jitter " + std::to_string(S / GrFs * 1000.0) + " ms");
	for (size_t K = 1; K < B.Epochs.size(); ++K) HTS_CHECK(B.Epochs[K] > B.Epochs[K - 1]);
	HTS_CHECK(B.Epochs.front() >= B.PeriodSamples && B.Epochs.back() + B.PeriodSamples <= static_cast<double>(B.Pcm.size()));
	HTS_CHECK_NEAR(GrRms(B.Pcm), 0.1, 0.005);
}

HTS_TEST(AudGrain_Cut_Leaves_Out_Bumps_And_Dropouts)
{
	// a knock on the microphone (four firings 4x too loud) and a dropout (three nearly silent): a sound designer would not use them, nor does the cut
	std::vector<double> On;
	std::vector<float> X = GrTrain(41.8, 6.0, 900.0, 7, &On);
	const double P = GrFs / 41.8;
	auto Scale = [&](size_t Firing, float G) { for (size_t I = static_cast<size_t>(On[Firing] - 0.3 * P); I < static_cast<size_t>(On[Firing] + 0.7 * P) && I < X.size(); ++I) X[I] *= G; };
	for (size_t K : { 60, 61, 62, 63 }) Scale(K, 4.f);
	for (size_t K : { 150, 151, 152 }) Scale(K, 0.02f);
	GrainBank B; std::string Why;
	HTS_REQUIRE(BuildGrainBank(X, GrFs, 44.0, 0.0, "bumpy", B, Why));
	for (double Ep : B.Epochs)
		for (size_t K : { 60, 61, 62, 63, 150, 151, 152 }) HTS_CHECK_MSG(std::fabs(Ep - On[K]) > 0.4 * P, "firing " + std::to_string(K) + " kept");
	HTS_CHECK_MSG(B.Epochs.size() + 12 >= On.size(), std::to_string(B.Epochs.size()) + " of " + std::to_string(On.size()) + ": the cut left out more than the bad ones");
	// the order stays: the epochs still ascend, and the rhythm measurement is not thrown by the bump
	for (size_t K = 1; K < B.Epochs.size(); ++K) HTS_CHECK(B.Epochs[K] > B.Epochs[K - 1]);
	HTS_CHECK_MSG(std::fabs(B.FiringHz - 41.8) < 0.4, std::to_string(B.FiringHz));
}

HTS_TEST(AudGrain_Cut_Refuses_What_Is_Not_A_Steady_Engine)
{
	GrainBank B; std::string Why;
	HTS_CHECK(!BuildGrainBank({}, GrFs, 40.0, 0.0, "x", B, Why) && !Why.empty());
	HTS_CHECK(!BuildGrainBank(GrTrain(40.0, 0.2), GrFs, 40.0, 0.0, "x", B, Why));                    // 8 firings
	HTS_CHECK(!BuildGrainBank(std::vector<float>(48000 * 3, 0.f), GrFs, 40.0, 0.0, "x", B, Why));    // silent
	std::vector<float> Nan = GrTrain(40.0, 3.0); Nan[1000] = std::numeric_limits<float>::quiet_NaN();
	HTS_CHECK(!BuildGrainBank(Nan, GrFs, 40.0, 0.0, "x", B, Why));
	for (double Bad : { 0.0, -40.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), 5000.0 })
		HTS_CHECK(!BuildGrainBank(GrTrain(40.0, 3.0), GrFs, Bad, 0.0, "x", B, Why));
	for (float BadFs : { 0.f, -48000.f, std::numeric_limits<float>::quiet_NaN() })
		HTS_CHECK(!BuildGrainBank(GrTrain(40.0, 3.0), BadFs, 40.0, 0.0, "x", B, Why));
	std::vector<float> Noise(48000 * 3); uint32_t R = 9;
	for (float& V : Noise) { R ^= R << 13; R ^= R >> 17; R ^= R << 5; V = static_cast<float>(R >> 8) / 16777216.f - 0.5f; }
	HTS_CHECK_MSG(!BuildGrainBank(Noise, GrFs, 40.0, 0.0, "x", B, Why), "white noise has no firings");
	HTS_CHECK_MSG(!BuildGrainBank(GrTrain(40.0, 3.0), GrFs, 80.0, 0.0, "x", B, Why), "a guess 2x off is not near the recording");
}

HTS_TEST(AudGrain_Rhythm_Follows_The_Firing_From_Idle_To_The_Governor)
{
	auto S = GrSet({ { 42.0, 0.0 } });
	for (double Hz : { 32.0, 42.0, 70.0, 110.0, 160.0 })
	{
		GrainEngine E(S, GrFs, 3);
		const std::vector<float> Y = GrPlay(E, Hz, 2.0);
		const double Got = GrPulseHz(std::vector<float>(Y.begin() + 9600, Y.end()), 0.6 * Hz, 1.6 * Hz);
		HTS_CHECK_MSG(std::fabs(Got / Hz - 1.0) < 0.03, "fired at " + std::to_string(Hz) + " Hz, heard " + std::to_string(Got));
	}
}

HTS_TEST(AudGrain_Never_Resamples_A_Grain_Beyond_15_Percent)
{
	auto S = GrSet({ { 42.0, 0.0 }, { 90.0, 1.0 } });
	GrainEngine E(S, GrFs, 3);
	for (double Hz = 15.0; Hz < 300.0; Hz *= 1.2) GrPlay(E, Hz, 0.15, Hz > 60.0 ? 1.0 : 0.3);
	HTS_CHECK_MSG(E.PitchDevSeen() <= GrainEngine::MaxPitchDev + 1e-9, std::to_string(E.PitchDevSeen()));
	HTS_CHECK(E.PitchDevSeen() > 0.1);      // it did resample where it had to
}

HTS_TEST(AudGrain_The_Resonance_Stays_Where_The_Exhaust_Put_It)
{
	// a pitched loop at double speed moves the 900 Hz ring to 1800 Hz; the grains keep it within 15 %
	auto S = GrSet({ { 42.0, 0.0 } }, 900.0);
	GrainEngine E(S, GrFs, 3);
	const std::vector<float> Y = GrPlay(E, 84.0, 3.0);
	const auto M = AudTest::Spectrum(Y, 4800, 65536);
	const double Ring = AudTest::PeakHz(M, GrFs, 65536, 500.0, 2500.0);
	HTS_CHECK_MSG(Ring > 900.0 * 0.85 && Ring < 900.0 * 1.16, "ring at " + std::to_string(Ring) + " Hz");
	// and the harmonics sit on the new firing frequency
	HTS_CHECK_MSG(AudTest::HarmonicShare(M, GrFs, 65536, 84.0, 1200.0, 0.05) > 0.5, std::to_string(AudTest::HarmonicShare(M, GrFs, 65536, 84.0, 1200.0, 0.05)));
}

HTS_TEST(AudGrain_The_Level_Holds_Over_The_Rpm_Range)
{
	auto S = GrSet({ { 42.0, 0.0 } });
	std::vector<double> Db;
	for (double Hz : { 36.0, 42.0, 60.0, 100.0, 150.0 })
	{
		GrainEngine E(S, GrFs, 3);
		Db.push_back(AudTest::Db(GrRms(GrPlay(E, Hz, 2.0), 9600)));
	}
	const auto [Lo, Hi] = std::minmax_element(Db.begin(), Db.end());
	HTS_CHECK_MSG(*Hi - *Lo < 4.0, "level spread " + std::to_string(*Hi - *Lo) + " dB");
}

HTS_TEST(AudGrain_Two_Loads_Blend_Without_Combing)
{
	// the worst case: the on-load recording is the off-load one 3 ms later in its file. Mixed as two loops they comb; blended per firing they do not
	auto S = std::make_shared<GrainSet>();
	GrainBank A, B; std::string Why;
	HTS_REQUIRE(BuildGrainBank(GrTrain(42.0, 4.0, 900.0, 7), GrFs, 44.0, 0.0, "off", A, Why));
	HTS_REQUIRE(BuildGrainBank(GrTrain(42.0, 4.0, 900.0, 7, nullptr, 3.0), GrFs, 44.0, 1.0, "on", B, Why));
	S->Banks = { A, B };
	GrainEngine E(S, GrFs, 3);
	const std::vector<float> Y = GrPlay(E, 42.0, 3.0, 0.5);
	const double Blend = AudQ::CombScore(std::vector<float>(Y.begin() + 4800, Y.end()), GrFs, 42.0);
	GrainEngine E1(S, GrFs, 3);
	const double One = AudQ::CombScore(GrPlay(E1, 42.0, 3.0, 0.0), GrFs, 42.0);
	// the metric itself: the two recordings as a plain mix
	std::vector<float> Mix = GrTrain(42.0, 3.0, 900.0, 7);
	const std::vector<float> Late = GrTrain(42.0, 3.0, 900.0, 7, nullptr, 3.0);
	for (size_t I = 0; I < Mix.size(); ++I) Mix[I] += Late[I];
	const double Plain = AudQ::CombScore(Mix, GrFs, 42.0);
	if (HtsTest::G.bVerbose) std::printf("%s\n", ("comb score: blend " + std::to_string(Blend) + ", one bank " + std::to_string(One) + ", plain mix " + std::to_string(Plain)).c_str());
	HTS_CHECK_MSG(Plain > 8.0, "the metric must see a comb: " + std::to_string(Plain));
	HTS_CHECK_MSG(Blend < 0.6 * Plain && Blend < One + 1.5, "blend comb " + std::to_string(Blend) + " (one bank " + std::to_string(One) + ", plain mix " + std::to_string(Plain) + ")");
}

HTS_TEST(AudGrain_Load_Picks_The_Bank)
{
	// off-load rings at 900 Hz, on-load at 1500 Hz: the load decides which one is heard
	auto S = std::make_shared<GrainSet>();
	GrainBank A, B; std::string Why;
	HTS_REQUIRE(BuildGrainBank(GrTrain(42.0, 4.0, 900.0), GrFs, 44.0, 0.0, "off", A, Why));
	HTS_REQUIRE(BuildGrainBank(GrTrain(42.0, 4.0, 1500.0), GrFs, 44.0, 1.0, "on", B, Why));
	S->Banks = { A, B };
	auto Ring = [&](double Load) { GrainEngine E(S, GrFs, 3); const auto Y = GrPlay(E, 42.0, 2.0, Load); const auto M = AudTest::Spectrum(Y, 4800, 65536);
		return AudTest::BandEnergy(M, GrFs, 65536, 1300, 1700) / std::max(1e-30, AudTest::BandEnergy(M, GrFs, 65536, 750, 1050)); };
	HTS_CHECK_MSG(Ring(0.0) < 0.1, std::to_string(Ring(0.0)));
	HTS_CHECK_MSG(Ring(1.0) > 10.0, std::to_string(Ring(1.0)));
	const double Half = Ring(0.5);
	HTS_CHECK_MSG(Half > 0.2 && Half < 5.0, std::to_string(Half));
}

HTS_TEST(AudGrain_Silence_Without_Firings_And_After_The_Last)
{
	auto S = GrSet({ { 42.0, 0.0 } });
	GrainEngine E(S, GrFs, 3);
	for (int I = 0; I < 4800; ++I) HTS_CHECK(E.Next() == 0.f);
	E.Fire(0.0, 42.0, 0.0, 1.f);
	float Peak = 0.f;
	for (int I = 0; I < 4800; ++I) Peak = std::max(Peak, std::fabs(E.Next()));
	HTS_CHECK(Peak > 0.01f);
	for (int I = 0; I < 480; ++I) HTS_CHECK(E.Next() == 0.f);       // a grain lasts two intervals at most (48 ms at 42 Hz), long gone after 100 ms
}

HTS_TEST(AudGrain_A_Grain_Starts_And_Ends_Without_A_Click)
{
	auto S = GrSet({ { 42.0, 0.0 } });
	GrainEngine E(S, GrFs, 3);
	E.Fire(0.0, 42.0, 0.0, 1.f);
	std::vector<float> Y(4800);
	for (float& V : Y) V = E.Next();
	HTS_CHECK_MSG(std::fabs(Y[0]) < 0.002f && std::fabs(Y[1]) < 0.004f, std::to_string(Y[0]));       // the window opens from zero
	float LastNz = 0.f;
	for (float V : Y) if (V != 0.f) LastNz = V;
	HTS_CHECK_MSG(std::fabs(LastNz) < 0.002f, std::to_string(LastNz));                                // and closes to zero
}

HTS_TEST(AudGrain_Hostile_Input_Neither_Crashes_Nor_Sounds)
{
	{
		GrainEngine Null(nullptr, GrFs, 1);
		HTS_CHECK(!Null.Usable());
		Null.Fire(0.0, 40.0, 0.0, 1.f);
		for (int I = 0; I < 100; ++I) HTS_CHECK(Null.Next() == 0.f);
		GrainEngine Empty(std::make_shared<GrainSet>(), GrFs, 1);
		HTS_CHECK(!Empty.Usable());
		Empty.Fire(0.0, 40.0, 0.0, 1.f);
		HTS_CHECK(Empty.Next() == 0.f);
	}
	auto S = GrSet({ { 42.0, 0.0 } });
	GrainEngine E(S, GrFs, 3);
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (double D : { Nan, Inf, -5.0, 1e12 }) E.Fire(D, 42.0, 0.0, 1.f);
	for (double Hz : { Nan, Inf, 0.0, -42.0, 1e9 }) E.Fire(0.0, Hz, 0.0, 1.f);
	for (double L : { Nan, -3.0, 7.0 }) E.Fire(0.0, 42.0, L, 1.f);
	for (float A : { std::numeric_limits<float>::quiet_NaN(), -1.f, 1e30f }) E.Fire(0.0, 42.0, 0.0, A);
	for (int K = 0; K < 200; ++K) E.Fire(0.0, 42.0, 0.0, 1.f);         // far more at once than it holds
	HTS_CHECK(E.GrainsDropped() > 0);
	float Peak = 0.f;
	for (int I = 0; I < 48000; ++I) { const float V = E.Next(); HTS_REQUIRE(std::isfinite(V)); Peak = std::max(Peak, std::fabs(V)); }
	HTS_CHECK_MSG(Peak < 40.f, std::to_string(Peak));                  // 32 grains at amp 1 at most (an amp above 4 is clamped)
	for (int I = 0; I < 9600; ++I) HTS_CHECK(E.Next() == 0.f);         // a delay of 1e12 samples was clamped, not kept
}

HTS_TEST(AudGrain_Break_Other_Rates_One_Load_And_A_Ten_Minute_File)
{
	// a 44.1 kHz recording played at 48 kHz, and a 48 kHz one played at 22.05 and 96 kHz: the rhythm and the ring stay where they belong
	{
		std::vector<float> X = GrTrain(42.0, 4.0);
		std::vector<float> Y(static_cast<size_t>(X.size() * 44100.0 / GrFs));
		for (size_t I = 0; I < Y.size(); ++I) { const double P = I * GrFs / 44100.0; const size_t A = static_cast<size_t>(P); Y[I] = A + 1 < X.size() ? static_cast<float>(X[A] + (X[A + 1] - X[A]) * (P - A)) : 0.f; }
		auto S = std::make_shared<GrainSet>();
		GrainBank B; std::string Why;
		HTS_REQUIRE(BuildGrainBank(Y, 44100.f, 45.0, 0.0, "cd", B, Why));
		HTS_CHECK_MSG(std::fabs(B.FiringHz - 42.0) < 0.4, std::to_string(B.FiringHz));
		S->Banks.push_back(B);
		GrainEngine E(S, GrFs, 3);
		const std::vector<float> Out = GrPlay(E, 60.0, 2.0);
		HTS_CHECK_MSG(std::fabs(GrPulseHz(std::vector<float>(Out.begin() + 9600, Out.end()), 40.0, 90.0) / 60.0 - 1.0) < 0.03, "44.1 kHz bank at 48 kHz");
		const auto M = AudTest::Spectrum(Out, 4800, 65536);
		const double Ring = AudTest::PeakHz(M, GrFs, 65536, 500.0, 2500.0);
		HTS_CHECK_MSG(Ring > 900.0 * 0.85 && Ring < 900.0 * 1.16, "ring at " + std::to_string(Ring));
	}
	for (float Out : { 22050.f, 96000.f })
	{
		auto S = GrSet({ { 42.0, 0.0 } });
		GrainEngine E(S, Out, 3);
		std::vector<float> Y(static_cast<size_t>(2.0 * Out));
		double Next = 0.0;
		for (size_t I = 0; I < Y.size(); ++I) { while (Next < I + 1.0) { E.Fire(std::max(0.0, Next - I), 60.0, 0.0, 1.f); Next += Out / 60.0; } Y[I] = E.Next(); }
		HTS_CHECK_MSG(AudTest::Rms(Y, Y.size() / 4, Y.size() / 2) > 0.03, std::to_string(Out) + " Hz output silent");
		HTS_CHECK(E.PitchDevSeen() <= GrainEngine::MaxPitchDev + 1e-9);
	}
	// a set with an on-load recording only: it serves the idle too
	{
		auto S = GrSet({ { 42.0, 1.0 } });
		GrainEngine E(S, GrFs, 3);
		HTS_CHECK(AudTest::Rms(GrPlay(E, 42.0, 1.0, 0.0), 4800, 40000) > 0.03);
	}
	// ten minutes of recording: only the first 20 s are cut (the cut runs once when a truck loads; it must not hold the game for long)
	{
		const std::vector<float> Long = GrTrain(42.0, 600.0);
		GrainBank B; std::string Why;
		const auto T0 = std::chrono::steady_clock::now();
		HTS_REQUIRE(BuildGrainBank(Long, GrFs, 45.0, 0.0, "long", B, Why));
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		HTS_CHECK_MSG(B.Pcm.size() <= static_cast<size_t>(MaxCutSeconds * GrFs), std::to_string(B.Pcm.size()));
		HTS_CHECK_MSG(Ms < 1000.0, std::to_string(Ms) + " ms to cut");
		if (HtsTest::G.bVerbose) std::printf("    cutting the start of a ten minute file: %.0f ms, %zu firings\n", Ms, B.Epochs.size());
	}
}

HTS_TEST(AudGrain_Same_Seed_Same_Sound)
{
	auto S = GrSet({ { 42.0, 0.0 }, { 42.0, 1.0 } });
	GrainEngine A(S, GrFs, 5), B(S, GrFs, 5), C(S, GrFs, 6);
	const auto Ya = GrPlay(A, 55.0, 1.0, 0.4), Yb = GrPlay(B, 55.0, 1.0, 0.4), Yc = GrPlay(C, 55.0, 1.0, 0.4);
	HTS_CHECK(Ya == Yb);
	HTS_CHECK(Ya != Yc);
}
