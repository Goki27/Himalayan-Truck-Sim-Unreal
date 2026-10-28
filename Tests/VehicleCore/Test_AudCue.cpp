// The event cues over the engine bed (Vehicle/Core/HtsAudCue.h): the producer could not hear the gear change (2026-10-27). Every cue (the gear clunk, the clutch pedal, the clash, the stall,
// the starter, the air-brake release, the horn) must read 6-10 dB of momentary loudness (BS.1770, 400 ms) over the bed at the moment it plays, at the idle and at full load, in the cab and
// outside; the shift ducks the engine 3 dB for 0.3 s; the logic turns the sim's events (gears through neutral, the clutch pedal, StallCount, GrindCount, the pawn's Fault) into cues once
// each; and nothing breaks with hostile numbers, a storm of cues, odd sample rates or no recordings. --set audio_out=<folder> writes cue_levels.wav (every cue at the idle and at full load).
#include "AudAnalysis.h"
#include "AudQuality.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudCue.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudUnity.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float CuFs = 48000.f;

	std::string CuRepo()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		return Cut == std::string::npos ? std::string("D:/HimalayanTruckSim_UE/HimalayanTruckSim") : P.substr(0, Cut);
	}
	std::string CuAudio()
	{
		const auto It = HtsTest::G.Settings.find("audio_data");
		return It != HtsTest::G.Settings.end() ? It->second : CuRepo() + "/Data/Audio";
	}
	std::string CuRead(const std::string& Path) { std::ifstream F(Path, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

	std::shared_ptr<const UnityRecordings> CuRec()
	{
		static std::shared_ptr<UnityRecordings> R;
		static bool bDone = false;
		if (!bDone) { bDone = true; std::string Why; if (!LoadUnityRecordings(CuAudio() + "/unity", R, Why)) std::printf("    Unity recordings: %s\n", Why.c_str()); }
		return R;
	}

	const EngineProfile& CuYak()
	{
		static EngineProfile P;
		static bool bDone = false;
		if (!bDone)
		{
			bDone = true;
			EngineSounds S; std::string E; VehicleSpecNumbers Spec;
			ParseEngineSounds(CuRead(CuAudio() + "/engine_sounds.json"), S, E);
			if (const EngineProfile* Y = S.ForVehicle("heavy_yak")) P = *Y;
			if (ReadCatalogueSpec(CuRead(CuRepo() + "/Data/Vehicles/catalogue.json"), "heavy_yak", Spec, E)) P = ApplySpec(P, Spec);
		}
		return P;
	}

	/** K-weighted mean square of an interleaved stereo signal over [A, B) seconds, the two channels averaged (a mono cue on both channels compares 1:1 with BS.1770's channel sum). */
	double CuMs(const std::vector<float>& St, double A, double B)
	{
		AudQ::Biquad S[2] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 } };
		AudQ::Biquad H[2] = { { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 }, { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 } };
		const size_t I0 = static_cast<size_t>(std::max(0.0, A - 0.5) * CuFs), I1 = std::min(St.size() / 2, static_cast<size_t>(B * CuFs)), From = static_cast<size_t>(A * CuFs);
		double Sum = 0.0; size_t N = 0;
		for (size_t I = I0; I < I1; ++I)
		{
			const double L = H[0].Run(S[0].Run(St[2 * I])), R = H[1].Run(S[1].Run(St[2 * I + 1]));      // the filters settle over the half second before A
			if (I >= From) { Sum += 0.5 * (L * L + R * R); ++N; }
		}
		return N ? Sum / static_cast<double>(N) : 0.0;
	}
	/** The largest 400 ms K-weighted mean square in [A, B). */
	double CuMomentaryMax(const std::vector<float>& St, double A, double B)
	{
		double M = 0.0;
		for (double T = A; T + 0.4 <= B + 1e-9; T += 0.02) M = std::max(M, CuMs(St, T, T + 0.4));
		return M;
	}
	double CuDb(double Ms) { return 10.0 * std::log10(std::max(Ms, 1e-30)); }

	struct CuRun { std::vector<float> With, Without; };

	/** The Yak held at Rpm / Load in View through the logic and the synthesiser (Unity style), twice: with cue K started at 3.0 s and without. */
	CuRun CuRender(CueKind K, double Rpm, double Load, int View, double Seconds = 5.0)
	{
		CuRun Out;
		for (int Pass = 0; Pass < 2; ++Pass)
		{
			const EngineProfile& P = CuYak();
			VehicleAudioLogic L(P);
			VehicleSynth S(P, CuFs, false, nullptr, CuRec());
			L.bUnityStyle = S.HasUnity();
			L.Hold(Rpm, Load);
			const int PerFrame = static_cast<int>(CuFs / 60.f);
			const int Frames = static_cast<int>(Seconds * 60.0);
			std::vector<float>& Buf = Pass == 0 ? Out.With : Out.Without;
			Buf.resize(static_cast<size_t>(Frames) * PerFrame * 2);
			AudioIn In;
			In.View = View; In.bParkingBrake = false; In.bIgnition = true;
			uint32_t Extra = 0;
			for (int F = 0; F < Frames; ++F)
			{
				SynthParams Sp = L.Update(In, 1.0 / 60.0).Synth;
				if (Pass == 0 && F == 180) Extra = 1;
				Sp.Cues.Count[static_cast<int>(K)] += Extra;
				S.Render(Buf.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, Sp);
			}
		}
		return Out;
	}

	/** The cue's level over the bed in dB: the cue alone (the two renders' difference: everything else is deterministic) against the bed without it, both by momentary loudness. */
	double CuLevel(const CuRun& R, double* BedDb = nullptr)
	{
		std::vector<float> Diff(R.With.size());
		for (size_t I = 0; I < Diff.size(); ++I) Diff[I] = R.With[I] - R.Without[I];
		const double Cue = CuMomentaryMax(Diff, 2.9, 4.9), Bed = CuMs(R.Without, 2.6, 3.4);
		if (BedDb) *BedDb = CuDb(Bed);
		return CuDb(Cue) - CuDb(Bed);
	}
}

HTS_TEST(AudCue_KWeight_Is_The_Standard_At_48k_And_Measures_A_Tone)
{
	KWeight K; K.Set(48000.f);
	const double Want[10] = { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585, 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
	const float Got[10] = { K.Sb0, K.Sb1, K.Sb2, K.Sa1, K.Sa2, K.Hb0, K.Hb1, K.Hb2, K.Ha1, K.Ha2 };
	for (int I = 0; I < 10; ++I) HTS_CHECK_MSG(std::fabs(Got[I] - Want[I]) < 2e-5, "coefficient " + std::to_string(I) + ": " + std::to_string(Got[I]) + " want " + std::to_string(Want[I]));
	// a 1 kHz sine of amplitude 0.1 (-23 dBFS rms): CueLoudMs equals what AudQ::Lufs measures on it (within 0.1 dB)
	std::vector<float> Sine(static_cast<size_t>(CuFs * 2));
	for (size_t I = 0; I < Sine.size(); ++I) Sine[I] = 0.1f * std::sin(2.0f * 3.14159265f * 1000.f * static_cast<float>(I) / CuFs);
	const double Ours = -0.691 + 10.0 * std::log10(CueLoudMs(Sine, CuFs)), Ref = AudQ::Lufs(Sine, 1);
	std::printf("    1 kHz at 0.1: KWeight %.2f LUFS, AudQ %.2f LUFS\n", Ours, Ref);
	HTS_CHECK(std::fabs(Ours - Ref) < 0.1);
	// other rates: the shelf still lifts the highs by about 4 dB, the high-pass still cuts 20 Hz
	for (float Fs : { 22050.f, 44100.f, 96000.f, 192000.f })
	{
		auto Gain = [&](float Hz) { std::vector<float> X(static_cast<size_t>(Fs)); for (size_t I = 0; I < X.size(); ++I) X[I] = std::sin(2.0f * 3.14159265f * Hz * static_cast<float>(I) / Fs); return 10.0 * std::log10(CueLoudMs(X, Fs) / 0.5); };
		HTS_CHECK_MSG(std::fabs(Gain(std::min(8000.f, 0.3f * Fs)) - 4.0) < 0.8 && Gain(20.f) < -5.0 && std::fabs(Gain(1000.f)) < 0.8, "K-weighting at " + std::to_string(Fs));
	}
}

HTS_TEST(AudCue_Bank_Every_Cue_Is_Clean_And_The_Cab_Takes_The_Highs)
{
	const auto Rec = CuRec();
	HTS_REQUIRE(Rec);
	const auto B = MakeCueBank(CuFs, Rec);
	HTS_REQUIRE(B);
	for (int K = 0; K < CueKinds; ++K)
		for (int V = 0; V < 2; ++V)
		{
			const CueBank::Sound& S = B->Cue[K][V];
			const std::string Name = std::string(CueName(static_cast<CueKind>(K))) + (V ? " (cab)" : "");
			HTS_CHECK_MSG(S.Usable(), Name + " is empty");
			if (!S.Usable()) continue;
			float Peak = 0.f; double Mean = 0.0;
			for (float X : S.Mono) { HTS_CHECK(std::isfinite(X)); Peak = std::max(Peak, std::fabs(X)); Mean += X; }
			Mean /= static_cast<double>(S.Mono.size());
			HTS_CHECK_MSG(Peak <= 1.0001f && std::fabs(Peak - S.Peak) < 1e-4f, Name + " peak");
			HTS_CHECK_MSG(std::fabs(Mean) < 0.02, Name + " has DC");
			HTS_CHECK_MSG(std::fabs(S.LoudMs - CueLoudMs(S.Mono, CuFs)) < 1e-9 + 1e-6 * S.LoudMs, Name + " loudness");
			const double Sec = static_cast<double>(S.Mono.size()) / CuFs;
			HTS_CHECK_MSG(Sec > 0.08 && Sec < 6.0, Name + " lasts " + std::to_string(Sec) + " s");
		}
	for (int K = 0; K < CueKinds; ++K)
		if (B->Cue[K][0].Usable()) std::printf("    %-14s %.2f s, peak to loudness %.1f dB\n", CueName(static_cast<CueKind>(K)), static_cast<double>(B->Cue[K][0].Mono.size()) / CuFs, -10.0 * std::log10(B->Cue[K][0].LoudMs));
	// the mechanical cues are short and percussive: the shift's clunk under half a second, the clash a quarter to 0.6 s, the stall's last firings 0.6-1.6 s
	auto Sec = [&](CueKind K) { return static_cast<double>(B->Cue[static_cast<int>(K)][0].Mono.size()) / CuFs; };
	HTS_CHECK(Sec(CueKind::Shift) <= 0.55 && Sec(CueKind::ClutchDown) < 0.4 && Sec(CueKind::ClutchUp) < 0.4);
	HTS_CHECK(Sec(CueKind::Grind) > 0.25 && Sec(CueKind::Grind) < 0.6);
	HTS_CHECK(Sec(CueKind::Stall) > 0.6 && Sec(CueKind::Stall) < 1.6);
	// the clunk has its body low (60-250 Hz holds a good share), the clash is bright (most of it over 1 kHz)
	const auto& Clunk = B->Cue[static_cast<int>(CueKind::Shift)][0].Mono;
	const auto& Clash = B->Cue[static_cast<int>(CueKind::Grind)][0].Mono;
	HTS_CHECK(AudQ::BandShare(Clunk, CuFs, 60.0, 250.0) > 0.35);
	HTS_CHECK(AudQ::BandShare(Clash, CuFs, 1000.0, 8000.0) > 0.5);
	// the horn in the cab is the horn through the cab's walls: far less over 3 kHz
	const auto& HornOut = B->Cue[static_cast<int>(CueKind::Horn)][0].Mono;
	const auto& HornCab = B->Cue[static_cast<int>(CueKind::Horn)][1].Mono;
	HTS_CHECK(AudQ::BandShare(HornCab, CuFs, 3000.0, 16000.0) < 0.5 * AudQ::BandShare(HornOut, CuFs, 3000.0, 16000.0));
	HTS_CHECK(B->Starter[0].Usable() && B->Starter[1].Usable());
	// built twice: the same samples (deterministic)
	const auto B2 = MakeCueBank(CuFs, Rec);
	HTS_CHECK(B2->Cue[static_cast<int>(CueKind::Grind)][0].Mono == Clash && B2->Cue[static_cast<int>(CueKind::Stall)][0].Mono == B->Cue[static_cast<int>(CueKind::Stall)][0].Mono);
	// without the recordings: the mechanical cues stay, the recorded ones are empty (silent)
	const auto Bare = MakeCueBank(CuFs, nullptr);
	for (CueKind K : { CueKind::Shift, CueKind::ClutchDown, CueKind::ClutchUp, CueKind::Grind, CueKind::Stall }) HTS_CHECK(Bare->Cue[static_cast<int>(K)][0].Usable());
	for (CueKind K : { CueKind::Release, CueKind::Horn, CueKind::Puff }) HTS_CHECK(!Bare->Cue[static_cast<int>(K)][0].Usable());
	HTS_CHECK(!Bare->Starter[0].Usable());
}

HTS_TEST(AudCue_Every_Cue_Reads_6_To_10_dB_Over_The_Bed_Idle_And_Full_Load_Cab_And_Outside)
{
	HTS_REQUIRE(CuRec());
	const EngineProfile& P = CuYak();
	// each cue against the bed of the moment it plays: the driver is off the throttle for a shift, the clutch going down and a clash (the gap of the shift); the clutch comes up in a
	// launch; a stall lugs at full load; the horn and the release come at any load. Every cue also at the idle, outside and in the cab
	struct State { const char* Name; double Rpm, Load; };
	const State Idle{ "idle", P.IdleRpm, 0.0 }, Coast15{ "1500 coast", 1500.0, 0.0 }, Coast19{ "1900 coast", 1900.0, 0.0 }, Launch{ "1100 launch 0.5", 1100.0, 0.5 },
	            Lug{ "650 lugging 1.0", 650.0, 1.0 }, Full{ "1500 full load", 1500.0, 1.0 };
	struct Case { CueKind K; std::vector<State> At; };
	const Case Cases[] = { { CueKind::Shift, { Idle, Coast15, Coast19 } }, { CueKind::ClutchDown, { Idle, Coast15, Coast19 } }, { CueKind::Grind, { Idle, Coast15, Coast19 } },
	                       { CueKind::ClutchUp, { Idle, Launch } }, { CueKind::Stall, { Idle, Lug } }, { CueKind::Release, { Idle, Coast19, Full } }, { CueKind::Horn, { Idle, Coast19, Full } } };
	std::vector<float> Wav;
	for (const Case& C : Cases)
		for (const State& St : C.At)
			for (int View : { 2, 1 })
			{
				const CuRun R = CuRender(C.K, St.Rpm, St.Load, View);
				double Bed = 0.0;
				const double Lv = CuLevel(R, &Bed);
				float Peak = 0.f; for (float X : R.With) Peak = std::max(Peak, std::fabs(X));
				std::printf("    %-14s %-16s %-7s bed %6.1f dB  cue %+5.1f dB over it  peak %.2f\n", CueName(C.K), St.Name, View == 1 ? "cab" : "outside", Bed, Lv, Peak);
				HTS_CHECK_MSG(Lv >= 6.0 && Lv <= 10.0, std::string(CueName(C.K)) + " at " + St.Name + (View == 1 ? " cab: " : " outside: ") + std::to_string(Lv) + " dB over the bed");
				HTS_CHECK(Peak <= 0.9001f);
				if (View == 2) Wav.insert(Wav.end(), R.With.begin() + static_cast<long>(2.5 * CuFs) * 2, R.With.end());
			}
	// the worst case, a mechanical cue over a full-load bed outside (a clutch kicked at full throttle): the bed makes room under the limiter, the cue keeps its level
	for (CueKind K : { CueKind::Shift, CueKind::ClutchDown, CueKind::ClutchUp, CueKind::Grind })
	{
		const double Lv = CuLevel(CuRender(K, 1500.0, 1.0, 2));
		std::printf("    %-14s at 1500 full load outside (worst case): %+5.1f dB over the bed\n", CueName(K), Lv);
		HTS_CHECK(Lv >= 6.0 && Lv <= 10.0);
	}
	const auto It = HtsTest::G.Settings.find("audio_out");
	if (It != HtsTest::G.Settings.end()) WriteWav16(It->second + "/cue_levels.wav", Wav, static_cast<int>(CuFs), 2);
}

HTS_TEST(AudCue_The_Starter_Reads_Over_The_Idle_And_A_Dead_Truck_Horn_Over_The_Floor)
{
	const auto Rec = CuRec();
	HTS_REQUIRE(Rec);
	const EngineProfile& P = CuYak();
	// cranking (no engine bed yet): the starter is set against the idle floor, so it reads 6-10 dB over the idle that follows
	VehicleAudioLogic L(P);
	VehicleSynth S(P, CuFs, false, nullptr, Rec);
	L.bUnityStyle = true;
	const int PerFrame = static_cast<int>(CuFs / 60.f);
	std::vector<float> D(static_cast<size_t>(60 * 9) * PerFrame * 2);
	for (int F = 0; F < 60 * 9; ++F)
	{
		const double T = F / 60.0;
		AudioIn In; In.bParkingBrake = true; In.bIgnition = true; In.bStarter = T > 0.5 && T < 2.5;
		In.Rpm = T < 0.5 ? 0.0 : (T < 2.0 ? 170.0 : P.IdleRpm);
		S.Render(D.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, L.Update(In, 1.0 / 60.0).Synth);
	}
	const double Crank = CuDb(CuMs(D, 0.9, 1.9)), Idle = CuDb(CuMs(D, 6.0, 8.5));
	std::printf("    cranking %.1f dB, idle %.1f dB: the starter %+.1f dB over the idle\n", Crank, Idle, Crank - Idle);
	HTS_CHECK_MSG(Crank - Idle >= 5.0 && Crank - Idle <= 10.0, "the starter is not over the idle: " + std::to_string(Crank - Idle));
	// the idle floor constants are the Unity idle's bed (outside, cab) within 2 dB
	for (int View : { 2, 1 })
	{
		const CuRun R = CuRender(CueKind::Horn, P.IdleRpm, 0.0, View);
		const double G = DistanceGain(ViewMixOf(2).DistanceM, 10.0, 600.0);
		const double Bed = CuMs(R.Without, 2.6, 3.4), Want = View == 1 ? CueIdleBedMsCab : CueIdleBedMsOutside * G * G;
		std::printf("    idle bed view %d: %.3g (constant %.3g, %+.1f dB)\n", View, Bed, Want, CuDb(Bed) - CuDb(Want));
		HTS_CHECK(std::fabs(CuDb(Bed) - CuDb(Want)) < 2.0);
	}
	// a dead truck (ignition off, nothing turning): the horn still reads over the idle floor
	VehicleAudioLogic L2(P);
	VehicleSynth S2(P, CuFs, false, nullptr, Rec);
	L2.bUnityStyle = true;
	std::vector<float> H(static_cast<size_t>(60 * 4) * PerFrame * 2);
	for (int F = 0; F < 60 * 4; ++F)
	{
		AudioIn In; In.bParkingBrake = true;
		if (F == 60) L2.Horn();
		S2.Render(H.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, L2.Update(In, 1.0 / 60.0).Synth);
	}
	const double G = DistanceGain(ViewMixOf(2).DistanceM, 10.0, 600.0);
	const double HornDb = CuDb(CuMomentaryMax(H, 1.0, 3.6)) - CuDb(CueIdleBedMsOutside * G * G);
	std::printf("    horn at a dead truck: %+.1f dB over the idle floor\n", HornDb);
	HTS_CHECK(HornDb >= 6.0 && HornDb <= 10.5);
}

HTS_TEST(AudCue_The_Shift_Ducks_The_Engine_3_dB_For_0_3_s_Smoothly)
{
	CueBus B(MakeCueBank(CuFs, nullptr), CuFs);
	HTS_REQUIRE(B.Usable());
	CueParams Q;
	B.Begin(Q, 32, 0.f, 1.f);
	for (int I = 0; I < 32; ++I) { HTS_CHECK(B.Duck() == 1.f); B.Next(0.01f, 0.01f); }
	++Q.Count[static_cast<int>(CueKind::Shift)];
	std::vector<float> G;
	for (int Blk = 0; Blk < static_cast<int>(0.6f * CuFs / 32.f); ++Blk)
	{
		B.Begin(Q, 32, 0.f, 1.f);
		for (int I = 0; I < 32; ++I) { G.push_back(B.Duck()); B.Next(0.01f, 0.01f); }
	}
	auto At = [&](double S) { return 20.0 * std::log10(G[static_cast<size_t>(S * CuFs)]); };
	std::printf("    duck: %.2f dB at 0.05 s, %.2f dB at 0.25 s, %.2f dB at 0.45 s\n", At(0.05), At(0.25), At(0.45));
	HTS_CHECK(std::fabs(At(0.05) + 3.0) < 0.3 && std::fabs(At(0.25) + 3.0) < 0.3);
	HTS_CHECK(std::fabs(At(0.45)) < 0.05);
	float Step = 0.f; for (size_t I = 1; I < G.size(); ++I) Step = std::max(Step, std::fabs(G[I] - G[I - 1]));
	HTS_CHECK_MSG(Step < 0.002f, "the duck steps: " + std::to_string(Step));       // ramps of at least 10 ms: no click
	// the other cues do not duck
	CueBus B2(MakeCueBank(CuFs, nullptr), CuFs);
	CueParams Q2; B2.Begin(Q2, 32, 0.f, 1.f); for (int I = 0; I < 32; ++I) B2.Next(0.01f, 0.01f);
	++Q2.Count[static_cast<int>(CueKind::Grind)];
	B2.Begin(Q2, 32, 0.f, 1.f);
	float Min = 1.f; for (int I = 0; I < 4800; ++I) { Min = std::min(Min, B2.Duck()); B2.Next(0.01f, 0.01f); if (I % 32 == 31) B2.Begin(Q2, 32, 0.f, 1.f); }
	HTS_CHECK(Min == 1.f);
}

HTS_TEST(AudCue_Logic_Turns_The_Sims_Events_Into_One_Cue_Each)
{
	VehicleAudioLogic L(CuYak());
	L.bUnityStyle = false;      // the synthesiser's own style: the gear and clutch cues are its (the Unity mix plays Unity's recorded gear change: Test_AudShiftUnity)
	AudioIn In; In.bIgnition = true; In.Rpm = 900.0; In.bParkingBrake = false; In.SpeedMs = 5.0; In.bAutoBox = false;      // the driver's gearbox (the automatic's change is ShiftAuto: Test_AudLoad)
	auto C = [&](CueKind K) { return L.Out().Synth.Cues.Count[static_cast<int>(K)]; };
	auto Run = [&](double Seconds) { for (int F = 0; F < static_cast<int>(Seconds * 60.0); ++F) L.Update(In, 1.0 / 60.0); };
	In.Gear = 2; Run(1.0);
	const uint32_t S0 = C(CueKind::Shift), P0 = L.Out().Synth.Unity.PuffCount;
	// 2 -> neutral -> 3 (a manual shift through the gate): one clunk when 3 goes in, the forward shift's puff with it
	In.Gear = 0; Run(0.3); In.Gear = 3; Run(0.5);
	HTS_CHECK(C(CueKind::Shift) == S0 + 1);
	HTS_CHECK(L.Out().Synth.Unity.PuffCount == P0 + 1);
	// a direct 3 -> 4: one more; 4 -> 4: none; neutral -> 1 at a standstill: one (engaging a gear clunks too)
	In.Gear = 4; Run(0.5); HTS_CHECK(C(CueKind::Shift) == S0 + 2);
	Run(0.5); HTS_CHECK(C(CueKind::Shift) == S0 + 2);
	In.SpeedMs = 0.0; In.Gear = 0; Run(0.5); In.Gear = 1; Run(0.5); HTS_CHECK(C(CueKind::Shift) == S0 + 3);
	// the clutch pedal: to the floor once, back up once; trembling around 0.9 does not repeat
	const uint32_t D0 = C(CueKind::ClutchDown), U0 = C(CueKind::ClutchUp);
	for (double Pd : { 0.2, 0.5, 0.8, 0.95, 1.0, 0.88, 0.97, 0.9, 1.0 }) { In.ClutchPedal = Pd; Run(0.05); }
	HTS_CHECK(C(CueKind::ClutchDown) == D0 + 1 && C(CueKind::ClutchUp) == U0);
	for (double Pd : { 0.6, 0.3, 0.1, 0.02, 0.0, 0.08, 0.01 }) { In.ClutchPedal = Pd; Run(0.05); }
	HTS_CHECK(C(CueKind::ClutchUp) == U0 + 1 && C(CueKind::ClutchDown) == D0 + 1);
	// the sim's stall and clash counters: a change is one cue; Fault() in the same moment as a GrindCount step is the same clash
	const uint32_t St0 = C(CueKind::Stall), G0 = C(CueKind::Grind);
	In.StallCount = 1; Run(0.2); HTS_CHECK(C(CueKind::Stall) == St0 + 1);
	In.GrindCount = 1; L.Grind(); Run(0.2); HTS_CHECK(C(CueKind::Grind) == G0 + 1);
	L.Grind(); Run(0.5); HTS_CHECK(C(CueKind::Grind) == G0 + 2);
	In.GrindCount = 3; Run(0.5); HTS_CHECK(C(CueKind::Grind) == G0 + 3);       // two refusals in one frame: one clash
	// the horn and the brakes' release (the Unity mix's events) are cues too
	const uint32_t H0 = C(CueKind::Horn), R0 = C(CueKind::Release);
	L.Horn(); Run(0.2); HTS_CHECK(C(CueKind::Horn) == H0 + 1);
	In.Brake = 0.8; Run(0.5); In.Brake = 0.0; Run(0.3); HTS_CHECK(C(CueKind::Release) == R0 + 1);
	// the parking valve both ways (the journey's Space): the dump at 0 dB, the fill 1.5 dB softer (still 6.5 over the bed)
	In.bParkingBrake = true; Run(0.3);
	HTS_CHECK(C(CueKind::Release) == R0 + 2 && L.Out().Synth.Cues.TrimDb[static_cast<int>(CueKind::Release)] == 0.f);
	In.bParkingBrake = false; Run(0.3);
	HTS_CHECK(C(CueKind::Release) == R0 + 3 && L.Out().Synth.Cues.TrimDb[static_cast<int>(CueKind::Release)] == -1.5f);
	// the compressor's governor cuts out and the dryer purges (ETS2's air_cutoff): the release cue 2 dB softer, once per fill
	In.AirBar = 7.0; Run(0.5); In.AirBar = 8.0; Run(0.5);
	HTS_CHECK(C(CueKind::Release) == R0 + 4 && L.Out().Synth.Cues.TrimDb[static_cast<int>(CueKind::Release)] == -2.f);
	Run(1.0); HTS_CHECK(C(CueKind::Release) == R0 + 4);
	// the starter loop while cranking, only in the Unity style
	In.bStarter = false; In.Rpm = 0.0; In.bIgnition = true;
	VehicleAudioLogic L2(CuYak()); L2.bUnityStyle = true;
	VehicleAudioLogic L3(CuYak());
	for (int F = 0; F < 90; ++F) { if (F == 30) { In.bStarter = true; In.Rpm = 170.0; } L2.Update(In, 1.0 / 60.0); L3.Update(In, 1.0 / 60.0); }
	std::printf("    cranking: the starter cue %.2f\n", L2.Out().Synth.Cues.Starter);
	HTS_CHECK(L2.Out().Synth.Cues.Starter > 0.9f && L2.Out().Synth.Cues.bRecorded);
	HTS_CHECK(!L3.Out().Synth.Cues.bRecorded);
}

HTS_TEST(AudCue_Logic_First_Frame_And_A_New_Sim_Play_Nothing)
{
	// the counters as they are on the first frame (a truck spawned with 4 stalls behind it), and a counter that falls (a new sim): taken as they are, no cue
	VehicleAudioLogic L(CuYak());
	AudioIn In; In.bIgnition = true; In.Rpm = 700.0; In.StallCount = 4; In.GrindCount = 9; In.Gear = 3; In.ClutchPedal = 1.0;
	for (int F = 0; F < 30; ++F) L.Update(In, 1.0 / 60.0);
	const CueParams& C = L.Out().Synth.Cues;
	HTS_CHECK(C.Count[static_cast<int>(CueKind::Stall)] == 0 && C.Count[static_cast<int>(CueKind::Grind)] == 0 && C.Count[static_cast<int>(CueKind::Shift)] == 0);
	HTS_CHECK(C.Count[static_cast<int>(CueKind::ClutchDown)] == 0);
	In.StallCount = 0; In.GrindCount = 0;
	for (int F = 0; F < 30; ++F) L.Update(In, 1.0 / 60.0);
	HTS_CHECK(L.Out().Synth.Cues.Count[static_cast<int>(CueKind::Stall)] == 0 && L.Out().Synth.Cues.Count[static_cast<int>(CueKind::Grind)] == 0);
	In.StallCount = 1;
	for (int F = 0; F < 30; ++F) L.Update(In, 1.0 / 60.0);
	HTS_CHECK(L.Out().Synth.Cues.Count[static_cast<int>(CueKind::Stall)] == 1);
}

HTS_TEST(AudCue_Break_Hostile_Numbers_A_Storm_Odd_Rates_No_Bank)
{
	const auto Rec = CuRec();
	// hostile params: NaN trims and starter, counters that jump by thousands: one cue each, finite output, the limiter's 0.9
	const EngineProfile& P = CuYak();
	VehicleSynth S(P, CuFs, false, nullptr, Rec);
	VehicleAudioLogic L(P); L.bUnityStyle = S.HasUnity(); L.Hold(1500.0, 1.0);
	AudioIn In; In.bIgnition = true;
	const int PerFrame = 800;
	std::vector<float> Buf(PerFrame * 2);
	float Peak = 0.f; bool bFinite = true;
	auto Go = [&](const SynthParams& Sp) { S.Render(Buf.data(), PerFrame, Sp); for (float X : Buf) { bFinite = bFinite && std::isfinite(X); Peak = std::max(Peak, std::fabs(X)); } };
	for (int F = 0; F < 120; ++F)
	{
		SynthParams Sp = L.Update(In, 1.0 / 60.0).Synth;
		for (int K = 0; K < CueKinds; ++K) { Sp.Cues.Count[K] = static_cast<uint32_t>(F * 1000 + K); Sp.Cues.TrimDb[K] = F % 3 ? std::nanf("") : (F % 2 ? 1e30f : -1e30f); }
		Sp.Cues.Starter = F % 2 ? std::nanf("") : 1e9f;
		Go(Sp);
	}
	std::printf("    a storm of every cue every frame for 2 s: peak %.2f, limited frames %llu\n", Peak, static_cast<unsigned long long>(S.LimitedFrames()));
	HTS_CHECK(bFinite && Peak <= 0.9001f);
	// the bus never plays more than its voices
	CueBus B(MakeCueBank(CuFs, Rec), CuFs);
	CueParams Q;
	int MaxPlaying = 0;
	for (int Blk = 0; Blk < 200; ++Blk) { for (int K = 0; K < CueKinds; ++K) ++Q.Count[K]; B.Begin(Q, 32, 0.5f, 1.f); for (int I = 0; I < 32; ++I) B.Next(0.02f, 0.02f); MaxPlaying = std::max(MaxPlaying, B.Playing()); }
	HTS_CHECK(MaxPlaying <= CueBus::MaxVoices && MaxPlaying > 0);
	// odd sample rates build a bank whose cues last as long
	for (float Fs : { 8000.f, 22050.f, 192000.f })
	{
		const auto Bk = MakeCueBank(Fs, Rec);
		const double Sec = static_cast<double>(Bk->Cue[static_cast<int>(CueKind::Stall)][0].Mono.size()) / Fs;
		HTS_CHECK_MSG(Bk->Cue[static_cast<int>(CueKind::Shift)][0].Usable() && Sec > 0.6 && Sec < 1.6, "bank at " + std::to_string(Fs));
		if (Rec) HTS_CHECK(Bk->Cue[static_cast<int>(CueKind::Horn)][0].Usable());
	}
	// no bank: a light traffic voice and a bus without one stay silent and never crash
	CueBus None(nullptr, CuFs);
	HTS_CHECK(!None.Usable());
	None.Begin(Q, 32, 0.f, 1.f);
	HTS_CHECK(None.Next(0.1f, 0.1f) == 0.f && None.Duck() == 1.f);
	VehicleSynth Light(P, CuFs, true);
	SynthParams Sp; Sp.Cues.Count[0] = 5; Sp.Rpm = 800.f;
	std::vector<float> Lb(1600);
	Light.Render(Lb.data(), 800, Sp);
	for (float X : Lb) HTS_CHECK(std::isfinite(X));
	// a silent bed and a NaN bed (a filter upstream broke): the bus stays finite and keeps the floor
	CueBus B3(MakeCueBank(CuFs, nullptr), CuFs);
	CueParams Q3; B3.Begin(Q3, 32, 0.f, 1.f);
	for (int I = 0; I < 4800; ++I) B3.Next(I % 7 ? 0.f : std::nanf(""), 0.f);
	++Q3.Count[static_cast<int>(CueKind::Shift)]; B3.Begin(Q3, 32, 0.f, 1.f);
	float Pk = 0.f; for (int I = 0; I < 9600; ++I) { const float X = B3.Next(0.f, 0.f); HTS_CHECK(std::isfinite(X)); Pk = std::max(Pk, std::fabs(X)); if (I % 32 == 31) B3.Begin(Q3, 32, 0.f, 1.f); }
	HTS_CHECK(Pk > 0.001f && std::isfinite(B3.BedMs()));
}

HTS_TEST(AudCue_Cost_Of_The_Bus_Is_Small)
{
	const auto Bank = MakeCueBank(CuFs, CuRec());
	float Sink = 0.f;
	double Ms = 1e9;
	for (int Try = 0; Try < 3; ++Try)      // the best of three: other work on the machine only ever adds time
	{
		CueBus B(Bank, CuFs);
		CueParams Q;
		const auto T0 = std::chrono::steady_clock::now();
		for (int Blk = 0; Blk < static_cast<int>(CuFs / 32.f); ++Blk)
		{
			if (Blk % 40 == 0) for (int K = 0; K < CueKinds; ++K) ++Q.Count[K];
			B.Begin(Q, 32, 0.f, 1.f);
			for (int I = 0; I < 32; ++I) { Sink += B.Duck(); Sink += B.Next(0.02f, -0.02f); }
		}
		Ms = std::min(Ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count());
	}
	std::printf("    the cue bus: %.2f ms per second of audio with its voices busy (%.1f)\n", Ms, Sink);
	HTS_CHECK(Ms < 5.0);
}

HTS_TEST(AudCue_Journey_Timeline_Every_Cue_Once_At_Its_Second)
{
	// the journey test's keys (claude_temp/out/journey_args.json, Pure real): clutch down 1.0, the key 1.5-4.8 (it catches about 1 s into the crank), the parking brake off 5.5,
	// first gear 6.0, the clutch up 9.0 with the throttle from 8.0, shifts at 16.2 / 22.2 / 28.2 with the clutch, the horn 30.0, a downshift 34.2, off the throttle 38, brakes 38.5-42
	const auto Rec = CuRec();
	HTS_REQUIRE(Rec);
	const EngineProfile& P = CuYak();
	VehicleAudioLogic L(P);
	VehicleSynth S(P, CuFs, false, nullptr, Rec);
	L.bUnityStyle = true;
	const int PerFrame = static_cast<int>(CuFs / 60.f);
	std::vector<float> Out(static_cast<size_t>(60 * 44) * PerFrame * 2);
	uint32_t Seen[CueKinds] = {};
	std::vector<std::pair<double, CueKind>> Fired;
	std::vector<double> UShifts;
	uint32_t SeenUShift = 0;
	double Pedal = 0.0, Rpm = 0.0, Speed = 0.0;
	int Gear = 0;
	bool bHornDone = false;
	for (int F = 0; F < 60 * 44; ++F)
	{
		const double T = F / 60.0, Dt = 1.0 / 60.0;
		const bool bClutchKey = (T >= 1.0 && T < 9.0) || (T >= 16.0 && T < 16.8) || (T >= 22.0 && T < 22.8) || (T >= 28.0 && T < 28.8) || (T >= 34.0 && T < 34.8);
		Pedal = bClutchKey ? std::min(1.0, Pedal + Dt / 0.2) : std::max(0.0, Pedal - Dt / 0.3);
		if (T >= 6.0 && Gear == 0) Gear = 1;
		for (double At : { 16.2, 22.2, 28.2 }) if (T >= At && T < At + Dt) ++Gear;
		if (T >= 34.2 && T < 34.2 + Dt) --Gear;
		const bool bStarter = T >= 1.5 && T < 4.8 && Rpm < P.IdleRpm * 0.9;
		const double Throttle = T >= 8.0 && T < 38.0 && Pedal < 0.6 ? 0.8 : 0.0;
		const double Brake = T >= 38.5 && T < 42.0 ? 0.8 : 0.0;
		if (bStarter) Rpm = T < 2.5 ? 170.0 : P.IdleRpm;
		else if (Rpm > 0.0) Rpm = Gear > 0 && Pedal < 0.6 ? std::min(1900.0, P.IdleRpm + 900.0 * Throttle * std::fmod(T - 8.0, 6.0) / 6.0 + 300.0) : P.IdleRpm;
		Speed = std::max(0.0, Speed + Dt * (Throttle * 0.8 - Brake * 3.0));
		AudioIn In;
		In.bIgnition = T >= 1.5; In.bStarter = bStarter; In.Rpm = Rpm; In.Throttle = Throttle; In.Gear = Gear; In.SpeedMs = Speed; In.ClutchPedal = Pedal; In.bAutoBox = false;
		In.bParkingBrake = T < 5.5; In.Brake = Brake; In.View = 1;
		if (T >= 30.0 && !bHornDone) { L.Horn(); bHornDone = true; }
		const SynthParams& Sp = L.Update(In, Dt).Synth;
		for (int K = 0; K < CueKinds; ++K) if (Sp.Cues.Count[K] != Seen[K]) { Seen[K] = Sp.Cues.Count[K]; Fired.push_back({ T, static_cast<CueKind>(K) }); }
		if (Sp.Unity.ShiftCount != SeenUShift) { if (F > 0) UShifts.push_back(T); SeenUShift = Sp.Unity.ShiftCount; }      // the Unity mix's gear change (its voice, not a cue)
		S.Render(Out.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, Sp);
	}
	for (const auto& Fc : Fired) std::printf("    %5.2f s  %s\n", Fc.first, CueName(Fc.second));
	auto Near = [&](CueKind K, double At) { for (const auto& Fc : Fired) if (Fc.second == K && std::fabs(Fc.first - At) < 0.7) return true; return false; };
	auto NearU = [&](double At) { for (double T : UShifts) if (std::fabs(T - At) < 0.7) return true; return false; };
	HTS_CHECK(Near(CueKind::Release, 5.5));
	// the gear changes are the Unity mix's own (its recording, once each); it had no clutch or synthesised clunk
	for (double At : { 6.0, 16.2, 22.2, 28.2, 34.2 }) HTS_CHECK_MSG(NearU(At), "the shift at " + std::to_string(At));
	HTS_CHECK(UShifts.size() == 5);
	for (CueKind K : { CueKind::Shift, CueKind::ShiftAuto, CueKind::ClutchDown, CueKind::ClutchUp }) for (const auto& Fc : Fired) HTS_CHECK_MSG(Fc.second != K, std::string(CueName(K)) + " in the Unity mix");
	HTS_CHECK(Near(CueKind::Horn, 30.0));
	HTS_CHECK(Near(CueKind::Release, 42.0));
	// the starter cranks loud (7 dB over the idle floor), the mix never clips
	float Peak = 0.f; for (float X : Out) Peak = std::max(Peak, std::fabs(X));
	std::printf("    cranking %.1f dB, the settled idle %.1f dB, peak %.2f\n", CuDb(CuMs(Out, 1.7, 2.4)), CuDb(CuMs(Out, 6.5, 7.8)), Peak);
	HTS_CHECK(CuDb(CuMs(Out, 1.7, 2.4)) > CuDb(CuMs(Out, 6.5, 7.8)) + 4.0);
	HTS_CHECK(Peak <= 0.9001f);
	const auto It = HtsTest::G.Settings.find("audio_out");
	if (It != HtsTest::G.Settings.end()) WriteWav16(It->second + "/journey_cues.wav", Out, static_cast<int>(CuFs), 2);
}
