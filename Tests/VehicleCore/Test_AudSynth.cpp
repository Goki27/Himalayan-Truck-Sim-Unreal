// The vehicle synthesiser (Vehicle/Core/HtsAudSynth.h), measured with a spectrum: the engine's partials sit on the firing comb of its rpm, a sweep follows the rpm with no jump in level,
// a parameter jump does not click, the cab takes the highs, the output never clips, the same seed renders the same samples. The offline renders go to --set audio_out=<folder> as WAV.
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudOffline.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float Fs = 48000.f;

	SynthParams Engine(float Rpm, float Fuel, float Fire = 1.f)
	{
		SynthParams P;
		P.Rpm = Rpm; P.Fuel = Fuel; P.Fire = Fire; P.EngineGain = 0.8f; P.Master = 1.f; P.DistanceGain = 1.f;
		return P;
	}

	/** Renders Seconds of the params that Fn gives for each 10 ms (time in s); returns the left channel (and the stereo in Stereo when asked). */
	std::vector<float> Render(VehicleSynth& S, double Seconds, const std::function<SynthParams(double)>& Fn, std::vector<float>* Stereo = nullptr)
	{
		const int Chunk = 480;
		const int Chunks = static_cast<int>(Seconds * Fs / Chunk);
		std::vector<float> L, Buf(2 * Chunk);
		L.reserve(static_cast<size_t>(Chunks) * Chunk);
		for (int C = 0; C < Chunks; ++C)
		{
			S.Render(Buf.data(), Chunk, Fn(C * Chunk / static_cast<double>(Fs)));
			for (int I = 0; I < Chunk; ++I) L.push_back(Buf[2 * I]);
			if (Stereo) Stereo->insert(Stereo->end(), Buf.begin(), Buf.end());
		}
		return L;
	}

	double FireHz(const EngineProfile& P, double Rpm) { return Rpm / 60.0 * P.Cylinders / 2.0; }

	void MaybeWrite(const char* Name, const std::vector<float>& Stereo)
	{
		const auto It = HtsTest::G.Settings.find("audio_out");
		if (It == HtsTest::G.Settings.end()) return;
		const std::string Path = It->second + "/" + Name;
		if (WriteWav16(Path, Stereo, static_cast<int>(Fs), 2)) std::printf("    wrote %s\n", Path.c_str());
		else std::printf("    could not write %s\n", Path.c_str());
	}
}

HTS_TEST(AudSynth_Engine_Partials_Sit_On_The_Firing_Comb)
{
	for (const EngineProfile& P : { MakeHeavy6(), MakeMedium4() })
	{
		for (float Rpm : { 650.f, 1200.f, 1800.f, 2300.f })
		{
			VehicleSynth S(P, Fs);
			const std::vector<float> X = Render(S, 1.5, [&](double) { return Engine(Rpm, 0.6f); });
			const size_t N = 32768;                                    // 1.46 Hz bins
			const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
			// the half orders (the cylinder-to-cylinder differences) are part of a real engine: the comb is the crank cycle rpm/120, its strong teeth the firing orders
			const double Cycle = Rpm / 120.0;
			const double Share = AudTest::HarmonicShare(M, Fs, N, Cycle, 1500.0, 0.03);
			HTS_CHECK_MSG(Share > 0.85, "partials on the crank-cycle comb at " + std::to_string(Rpm) + " rpm, " + std::to_string(P.Cylinders) + " cyl: share " + std::to_string(Share));
			// and the firing frequency band carries more than the half orders around it
			const double F = FireHz(P, Rpm);
			const double Df = AudTest::BinHz(Fs, N);
			const double OnFire = AudTest::BandEnergy(M, Fs, N, F - 2 * Df, F + 2 * Df);
			const double HalfBelow = AudTest::BandEnergy(M, Fs, N, F - Cycle - 2 * Df, F - Cycle + 2 * Df);
			HTS_CHECK_MSG(OnFire > 2.0 * HalfBelow, "firing order dominates its neighbour at " + std::to_string(Rpm) + " rpm");
			if (HtsTest::G.bVerbose) std::printf("    %d cyl %5.0f rpm: %.1f %% of 0.5-1500 Hz energy on the crank-cycle comb, firing order %.1f dB over its lower half order\n", P.Cylinders, Rpm, 100.0 * Share, 10.0 * std::log10(OnFire / std::max(HalfBelow, 1e-30)));
		}
	}
}

HTS_TEST(AudSynth_Sweep_Follows_The_Rpm_Without_Jumps)
{
	const EngineProfile P = MakeHeavy6();
	VehicleSynth S(P, Fs);
	const double T = 12.0;
	auto RpmAt = [&](double Tm) { return P.IdleRpm + (P.GovernorRpm - P.IdleRpm) * std::min(1.0, Tm / T); };
	std::vector<float> Stereo;
	const std::vector<float> X = Render(S, T, [&](double Tm) { return Engine(static_cast<float>(RpmAt(Tm)), 0.7f); }, &Stereo);
	MaybeWrite("sweep_heavy6.wav", Stereo);
	// the firing frequency tracked in 4096-sample frames (85 ms): the strongest peak near the predicted one sits on it
	const size_t N = 8192;
	int Frames = 0, OnTrack = 0;
	double PrevRms = 0.0, WorstJumpDb = 0.0;
	for (size_t Start = 0; Start + N < X.size(); Start += N / 2)
	{
		const double Tm = (Start + N / 2) / static_cast<double>(Fs);
		const double F = FireHz(P, RpmAt(Tm));
		const std::vector<double> M = AudTest::Spectrum(X, Start, N);
		const double Pk = AudTest::PeakHz(M, Fs, N, F * 0.85, F * 1.15);
		++Frames;
		if (std::fabs(Pk - F) / F < 0.03) ++OnTrack;
		const double R = AudTest::Rms(X, Start, N / 2);
		if (PrevRms > 0.0 && Start > N) WorstJumpDb = std::max(WorstJumpDb, std::fabs(AudTest::Db(R / PrevRms)));
		PrevRms = R;
	}
	HTS_CHECK_MSG(OnTrack >= Frames * 9 / 10, "frames whose firing peak follows the rpm: " + std::to_string(OnTrack) + " / " + std::to_string(Frames));
	HTS_CHECK_MSG(WorstJumpDb < 3.0, "worst level jump between 85 ms frames " + std::to_string(WorstJumpDb) + " dB");
	if (HtsTest::G.bVerbose) std::printf("    sweep: %d / %d frames on track, worst level step %.2f dB\n", OnTrack, Frames, WorstJumpDb);
}

HTS_TEST(AudSynth_A_Parameter_Jump_Does_Not_Click)
{
	VehicleSynth S(MakeHeavy6(), Fs);
	// steady engine, then everything jumps at once: gain 0 -> 1, rpm 700 -> 2000 (a shift's instant), the tyres on (the cab blend is the logic's 0.3 s ramp, not a jump)
	const std::vector<float> X = Render(S, 2.0, [](double Tm) {
		SynthParams P = Engine(Tm < 1.0 ? 700.f : 2000.f, Tm < 1.0 ? 0.2f : 1.f);
		P.EngineGain = Tm < 1.0 ? 0.05f : 1.f;
		P.Tyre[0] = Tm < 1.0 ? 0.f : 1.f; P.TyreHz = 600.f;
		return P;
	});
	// a click is a sample step much larger than the signal's own steps: compare the largest first difference around the jump with the 99.9th percentile of the second after it
	auto MaxStep = [&](size_t A, size_t B) { double Mx = 0.0; for (size_t I = A + 1; I < B; ++I) Mx = std::max(Mx, std::fabs(static_cast<double>(X[I]) - X[I - 1])); return Mx; };
	const size_t J = static_cast<size_t>(Fs);
	const double AtJump = MaxStep(J - 64, J + 256);
	std::vector<double> Steps;
	for (size_t I = J + 4800; I < J + 43200; ++I) Steps.push_back(std::fabs(static_cast<double>(X[I]) - X[I - 1]));
	std::sort(Steps.begin(), Steps.end());
	const double Typical = Steps[Steps.size() * 999 / 1000];
	HTS_CHECK_MSG(AtJump <= Typical * 1.5 + 1e-4, "step at the jump " + std::to_string(AtJump) + " against the loud engine's own " + std::to_string(Typical));
}

HTS_TEST(AudSynth_The_Cab_Takes_The_Highs_And_Adds_The_Drone)
{
	const EngineProfile P = MakeHeavy6();
	auto Measure = [&](float Interior, double& High, double& Low) {
		VehicleSynth S(P, Fs);
		const std::vector<float> X = Render(S, 1.5, [&](double) { SynthParams Q = Engine(1500.f, 0.9f); Q.Interior = Interior; Q.Wind = 0.5f; Q.WindHz = 1500.f; Q.Tyre[0] = 0.5f; Q.TyreHz = 700.f; return Q; });
		const size_t N = 16384;
		const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
		High = AudTest::BandEnergy(M, Fs, N, 3000.0, 12000.0);
		Low = AudTest::BandEnergy(M, Fs, N, 40.0, 250.0);
	};
	double HiOut, LoOut, HiIn, LoIn;
	Measure(0.f, HiOut, LoOut);
	Measure(1.f, HiIn, LoIn);
	const double HighDrop = 10.0 * std::log10(HiOut / std::max(HiIn, 1e-30));
	HTS_CHECK_MSG(HighDrop > 12.0, "the cab takes " + std::to_string(HighDrop) + " dB above 3 kHz");
	HTS_CHECK_MSG(LoIn / HiIn > 4.0 * LoOut / HiOut, "inside, the lows dominate");
}

HTS_TEST(AudSynth_Never_Clips_Or_Produces_NaN)
{
	const EngineProfile P = MakeHeavy6();
	VehicleSynth S(P, Fs);
	// everything at once at its loudest
	std::vector<float> Stereo;
	Render(S, 3.0, [](double Tm) {
		SynthParams Q = Engine(2600.f, 1.f);
		Q.EngineGain = 1.f; Q.EngineBrake = Tm > 1.5 ? 1.f : 0.f; Q.Boost = 1.f; Q.GearWhineHz = 1200.f; Q.GearWhineGain = 1.f; Q.RetarderGain = 1.f; Q.RetarderHz = 900.f;
		Q.StarterGain = 1.f; Q.StarterHz = 400.f;
		for (float& G : Q.Tyre) G = 1.f;
		Q.TyreHz = 800.f; Q.Skid = 1.f; Q.Wind = 1.f; Q.WindHz = 3000.f; Q.Rain = 1.f; Q.Rattle = 1.f; Q.Creak = 1.f; Q.Squeal = 1.f; Q.JingleGain = 1.f;
		Q.AirHissCount = static_cast<uint32_t>(Tm * 10); Q.AirHissGain = 1.f; Q.AirHissSeconds = 1.f;
		Q.ThumpCount = static_cast<uint32_t>(Tm * 7); Q.ThumpGain = 1.f; Q.BlowOffCount = static_cast<uint32_t>(Tm * 2);
		Q.ThunderCount = static_cast<uint32_t>(Tm); Q.ThunderGain = 1.f; Q.ThunderLowpassHz = 9000.f;
		return Q;
	}, &Stereo);
	float Mx = 0.f;
	bool bFinite = true;
	for (float V : Stereo) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite);
	HTS_CHECK_MSG(Mx <= 1.0f, "peak " + std::to_string(Mx));
	MaybeWrite("everything_at_once.wav", Stereo);
}

HTS_TEST(AudSynth_Garbage_Params_Give_Silence_Not_NaN)
{
	VehicleSynth S(MakeHeavy6(), Fs);
	const float Nan = std::nanf(""), Inf = INFINITY;
	std::vector<float> Stereo;
	Render(S, 1.0, [&](double Tm) {
		SynthParams Q;
		const int K = static_cast<int>(Tm * 100) % 4;
		const float Bad = K == 0 ? Nan : (K == 1 ? Inf : (K == 2 ? -Inf : -1e30f));
		Q.Rpm = Bad; Q.Fuel = Bad; Q.Fire = Bad; Q.Rough = Bad; Q.EngineGain = Bad; Q.EngineBrake = Bad; Q.Boost = Bad; Q.GearWhineHz = Bad; Q.GearWhineGain = Bad;
		Q.RetarderHz = Bad; Q.RetarderGain = Bad; Q.StarterGain = Bad; Q.StarterHz = Bad; for (float& G : Q.Tyre) G = Bad;
		Q.TyreHz = Bad; Q.Skid = Bad; Q.SkidHz = Bad; Q.Wind = Bad; Q.WindHz = Bad; Q.Rain = Bad; Q.Rattle = Bad; Q.Creak = Bad; Q.CreakHz = Bad; Q.Squeal = Bad; Q.SquealHz = Bad;
		Q.Interior = Bad; Q.DistanceGain = Bad; Q.AirLowpassHz = Bad; Q.Master = Bad; Q.JingleGain = Bad; Q.AirHissGain = Bad; Q.AirHissSeconds = Bad; Q.AirHissCount = 3;
		Q.ThumpGain = Bad; Q.ThumpCount = 5; Q.ThunderGain = Bad; Q.ThunderLowpassHz = Bad; Q.ThunderCount = 9;
		return Q;
	}, &Stereo);
	bool bFinite = true;
	float Mx = 0.f;
	for (float V : Stereo) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite);
	HTS_CHECK(Mx <= 1.f);
	// and it recovers: a normal engine after the garbage is heard
	const std::vector<float> After = Render(S, 1.0, [](double) { return Engine(900.f, 0.5f); });
	HTS_CHECK(AudTest::Rms(After, After.size() / 2, After.size() / 2) > 1e-3);
}

HTS_TEST(AudSynth_Same_Seed_Same_Samples_And_Two_Profiles_Differ)
{
	auto Once = [](const EngineProfile& P) { VehicleSynth S(P, Fs); return Render(S, 0.5, [](double) { return Engine(1100.f, 0.5f); }); };
	const std::vector<float> A = Once(MakeHeavy6()), B = Once(MakeHeavy6()), C = Once(MakeMedium4());
	HTS_CHECK(A == B);
	HTS_CHECK(A != C);
}

HTS_TEST(AudSynth_Engine_Brake_And_Overrun_Change_The_Character)
{
	const EngineProfile P = MakeHeavy6();
	auto HighShare = [&](float Fuel, float Fire, float Brake) {
		VehicleSynth S(P, Fs);
		const std::vector<float> X = Render(S, 1.5, [&](double) { SynthParams Q = Engine(1800.f, Fuel, Fire); Q.EngineBrake = Brake; return Q; });
		const size_t N = 16384;
		const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
		return std::make_pair(AudTest::BandEnergy(M, Fs, N, 20.0, 20000.0), AudTest::BandEnergy(M, Fs, N, 600.0, 4000.0) / AudTest::BandEnergy(M, Fs, N, 20.0, 20000.0));
	};
	const auto Load = HighShare(1.f, 1.f, 0.f), Coast = HighShare(0.f, 0.f, 0.f), Brake = HighShare(0.f, 0.f, 1.f);
	HTS_CHECK_MSG(Coast.first < 0.5 * Load.first, "coasting is quieter than pulling");
	HTS_CHECK_MSG(Brake.first > 2.0 * Coast.first, "the exhaust brake is louder than a plain coast");
	HTS_CHECK_MSG(Brake.second > Coast.second, "and rougher (more 0.6-4 kHz)");
}

HTS_TEST(AudSynth_Turbo_Whistle_Rises_With_Boost)
{
	const EngineProfile P = MakeHeavy6();
	auto Peak = [&](float Boost) {
		VehicleSynth S(P, Fs);
		const std::vector<float> X = Render(S, 1.0, [&](double) { SynthParams Q = Engine(1600.f, 1.f); Q.Boost = Boost; Q.EngineGain = 0.05f; return Q; });
		const size_t N = 16384;
		const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
		return AudTest::PeakHz(M, Fs, N, 600.0, 6000.0);
	};
	const double Low = Peak(0.3f), High = Peak(1.0f);
	HTS_CHECK_MSG(High > Low * 1.3, "whistle " + std::to_string(Low) + " -> " + std::to_string(High) + " Hz");
	HTS_CHECK_NEAR(High, P.TurboWhineHz, P.TurboWhineHz * 0.08);
}

HTS_TEST(AudSynth_Cost_Of_A_Full_Truck_Per_Second_Of_Audio)
{
	VehicleSynth S(MakeHeavy6(), Fs);
	SynthParams Q = Engine(1500.f, 0.8f);
	for (float& G : Q.Tyre) G = 0.3f;
	Q.TyreHz = 600.f; Q.Wind = 0.4f; Q.WindHz = 900.f; Q.Rain = 0.4f; Q.Rattle = 0.3f; Q.Boost = 0.7f; Q.GearWhineGain = 0.2f; Q.GearWhineHz = 700.f; Q.Interior = 0.5f;   // both mixes: the dearest case
	std::vector<float> Buf(2 * 512);
	double Best = 1e9;
	for (int Rep = 0; Rep < 3; ++Rep)
	{
		const auto T0 = std::chrono::steady_clock::now();
		for (int I = 0; I < 94; ++I) S.Render(Buf.data(), 512, Q);    // 1.0 s
		Best = std::min(Best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count());
	}
	std::printf("    full truck synth: %.2f ms of CPU per second of audio (%.2f %% of one core)\n", Best, Best / 10.0);
#if !defined(__SANITIZE_ADDRESS__)          // the sanitizer build is unoptimised: its timings mean nothing
	HTS_CHECK_MSG(Best < 60.0, "under 6 % of a core");
#endif
	VehicleSynth Light(MakeMedium4(), Fs, true);
	const auto T1 = std::chrono::steady_clock::now();
	for (int I = 0; I < 94; ++I) Light.Render(Buf.data(), 512, Q);
	const double Lt = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T1).count();
	std::printf("    light traffic voice: %.2f ms per second of audio\n", Lt);
#if !defined(__SANITIZE_ADDRESS__)
	HTS_CHECK(Lt < Best);
#endif
}

HTS_TEST(AudSynth_Offline_Scenario_Through_The_Logic)
{
	// the whole chain as the game runs it (HtsAudOffline.h RenderDrive): start, idle, pull away, shifts, a climb under load, the cab view, a lift and the exhaust brake down a hill on
	// gravel, a stop, reverse with the alert, key off. Both engines; the WAVs are the listening material.
	for (int Prof = 0; Prof < 2; ++Prof)
	{
		const std::vector<float> Stereo = RenderDrive(Prof == 0 ? MakeHeavy6() : MakeMedium4(), Fs);
		float Mx = 0.f;
		bool bFinite = true;
		for (float V : Stereo) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
		HTS_CHECK(bFinite);
		HTS_CHECK(Mx <= 1.f);
		HTS_CHECK(Mx > 0.05f);
		// silence before the key, the engine after it
		auto SegRms = [&](double A, double B) { double S = 0.0; size_t N = 0; for (size_t I = static_cast<size_t>(A * Fs) * 2; I < static_cast<size_t>(B * Fs) * 2 && I < Stereo.size(); I += 2) { S += Stereo[I] * Stereo[I]; ++N; } return N ? std::sqrt(S / N) : 0.0; };
		HTS_CHECK(SegRms(0.0, 0.9) < 1e-4);
		HTS_CHECK(SegRms(3.0, 4.0) > 1e-3);
		HTS_CHECK(SegRms(10.0, 18.0) > 2.0 * SegRms(3.0, 4.0));          // pulling is louder than the idle
		HTS_CHECK(SegRms(45.0, 46.0) < 0.2 * SegRms(3.0, 4.0));          // key off: quiet
		const std::string Name = Prof == 0 ? "scenario_heavy6.wav" : "scenario_medium4.wav";
		MaybeWrite(Name.c_str(), Stereo);
		if (HtsTest::G.bVerbose && Prof == 0)
		{
			// the level of each 2 s of the drive (left channel), for the listening notes and the mix
			for (size_t Seg = 0; Seg + 2 * 96000 <= Stereo.size(); Seg += 2 * 96000)
			{
				double Sum = 0.0, Pk = 0.0;
				for (size_t I = Seg; I < Seg + 2 * 96000; I += 2) { Sum += Stereo[I] * Stereo[I]; Pk = std::max(Pk, static_cast<double>(std::fabs(Stereo[I]))); }
				std::printf("    %4.0f s  rms %6.1f dBFS  peak %6.1f dBFS\n", Seg / 96000.0, AudTest::Db(std::sqrt(Sum / 96000.0)), AudTest::Db(Pk));
			}
		}
	}
	MaybeWrite("hold_heavy6_1500_full_cab.wav", RenderHold(MakeHeavy6(), 1500.0, 1.0, 4.0, Fs, 1));
	MaybeWrite("hold_heavy6_1500_full_out.wav", RenderHold(MakeHeavy6(), 1500.0, 1.0, 4.0, Fs, 2));
	MaybeWrite("sweep_medium4.wav", RenderSweep(MakeMedium4(), 12.0, Fs));
}
