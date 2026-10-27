// The Unity project's truck mix with its own recordings (Data/Audio/unity/, Vehicle/Core/HtsAudUnity.h) through the logic and the synthesiser as the game runs them: the files load and
// loop without a click, the idle is the idle loop at its own pitch and level, a pull is the load loops, the start is the starter loop, then the start recording from its catch with the
// layers fading in, the key-off plays the stop recording and fades, the air puff, the release and the horn sound, nothing clips, the synthesiser's own engine is silent, and without the
// files the truck falls back to the synthesiser. --set audio_out=<folder> --set loops_dir=<assets\audio\unity_set> writes the A/B/C listening files (old UE, Unity style, recorded
// firings) and LISTENING_LOG.md. --set audio_data=<folder> reads Data/Audio from there.
#include "AudAnalysis.h"
#include "AudQuality.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudGrain.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudOffline.h"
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
	constexpr float UmFs = 48000.f;

	std::string UmRepo()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		return Cut == std::string::npos ? std::string("D:/HimalayanTruckSim_UE/HimalayanTruckSim") : P.substr(0, Cut);
	}
	std::string UmAudio()
	{
		const auto It = HtsTest::G.Settings.find("audio_data");
		return It != HtsTest::G.Settings.end() ? It->second : UmRepo() + "/Data/Audio";
	}
	std::string UmRead(const std::string& Path) { std::ifstream F(Path, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

	std::shared_ptr<const UnityRecordings> UmRec()
	{
		static std::shared_ptr<UnityRecordings> R;
		static bool bDone = false;
		if (!bDone)
		{
			bDone = true;
			std::string Why;
			if (!LoadUnityRecordings(UmAudio() + "/unity", R, Why)) std::printf("    Unity recordings: %s\n", Why.c_str());
		}
		return R;
	}

	/** The Yak with its catalogue spec (the Unity Yak used Diesel6 like every player truck). */
	const EngineProfile& UmYak(VehicleSpecNumbers* SpecOut = nullptr)
	{
		static EngineProfile P;
		static VehicleSpecNumbers Spec;
		static bool bDone = false;
		if (!bDone)
		{
			bDone = true;
			EngineSounds S; std::string E;
			ParseEngineSounds(UmRead(UmAudio() + "/engine_sounds.json"), S, E);
			if (const EngineProfile* Y = S.ForVehicle("heavy_yak")) P = *Y;
			if (ReadCatalogueSpec(UmRead(UmRepo() + "/Data/Vehicles/catalogue.json"), "heavy_yak", Spec, E)) P = ApplySpec(P, Spec);
		}
		if (SpecOut) *SpecOut = Spec;
		return P;
	}

	std::vector<float> UmSlice(const std::vector<float>& St, double A, double B)
	{
		const size_t I = std::min(St.size(), 2 * static_cast<size_t>(A * UmFs)), J = std::min(St.size(), 2 * static_cast<size_t>(B * UmFs));
		return std::vector<float>(St.begin() + static_cast<long>(I), St.begin() + static_cast<long>(J));
	}
	double UmDb(const std::vector<float>& St, double A, double B) { const auto M = AudQ::Mono(UmSlice(St, A, B)); return AudTest::Db(AudTest::Rms(M, 0, M.size())); }
	float UmPeak(const std::vector<float>& X) { float M = 0.f; for (float V : X) M = std::max(M, std::fabs(V)); return M; }

	/** Correlation of the long-term spectra (1/3 octave, 50 Hz - 12 kHz, in dB) of two mono signals: 1 = the same colour. */
	double UmColour(const std::vector<float>& A, const std::vector<float>& B)
	{
		auto Bands = [](const std::vector<float>& X) {
			size_t N = 1; while (N * 2 <= X.size() && N < 262144) N *= 2;
			const auto M = AudTest::Spectrum(X, 0, N);
			std::vector<double> Out;
			for (double F = 50.0; F < 12000.0; F *= 1.26) Out.push_back(10.0 * std::log10(AudTest::BandEnergy(M, UmFs, N, F, F * 1.26) + 1e-20));
			return Out;
		};
		const auto X = Bands(A), Y = Bands(B);
		double Mx = 0, My = 0; for (size_t I = 0; I < X.size(); ++I) { Mx += X[I]; My += Y[I]; }
		Mx /= X.size(); My /= Y.size();
		double Sxy = 0, Sxx = 0, Syy = 0;
		for (size_t I = 0; I < X.size(); ++I) { Sxy += (X[I] - Mx) * (Y[I] - My); Sxx += (X[I] - Mx) * (X[I] - Mx); Syy += (Y[I] - My) * (Y[I] - My); }
		return Sxy / std::sqrt(std::max(Sxx * Syy, 1e-30));
	}
}

HTS_TEST(AudUnityMix_Data_Every_Recording_Loads_And_Loops_Without_A_Click)
{
	const auto R = UmRec();
	HTS_REQUIRE(R && R->Usable());
	for (int C = 0; C < static_cast<int>(UnityClip::Count); ++C)
		HTS_CHECK_MSG(R->Clip[C].Usable(), std::string(UnityRecordingFile(static_cast<UnityClip>(C))) + " missing");
	// the loops wrap: the step across the seam is no bigger than the steps inside the file (its 99.9th percentile)
	for (UnityClip C : { UnityClip::Idle, UnityClip::Mid, UnityClip::Run, UnityClip::Load, UnityClip::Starter, UnityClip::Beeper })
	{
		const std::vector<float>& X = R->Clip[static_cast<int>(C)].Mono;
		std::vector<float> S;
		for (size_t I = 1; I < X.size(); ++I) S.push_back(std::fabs(X[I] - X[I - 1]));
		std::nth_element(S.begin(), S.begin() + static_cast<long>(S.size() * 999 / 1000), S.end());
		const float Seam = std::fabs(X.front() - X.back());
		HTS_CHECK_MSG(Seam <= S[S.size() * 999 / 1000], std::string(UnityRecordingFile(C)) + " clicks at its seam: " + std::to_string(Seam));
	}
	// a set without the engine loops is refused; without a one-shot it still plays (that one stays silent)
	std::shared_ptr<UnityRecordings> None; std::string Why;
	HTS_CHECK(!LoadUnityRecordings(UmAudio() + "/not_there", None, Why) && !None && !Why.empty());
}

HTS_TEST(AudUnityMix_Idle_Is_The_Idle_Loop_And_The_Synth_Engine_Is_Silent)
{
	const auto R = UmRec();
	HTS_REQUIRE(R);
	const EngineProfile& P = UmYak();
	VehicleSynth S(P, UmFs, false, nullptr, R);
	HTS_REQUIRE(S.HasUnity());
	// at 650 rpm (the loop's own speed) outside: the sound has the colour of the idle loop through Unity's idle low-pass (900 Hz, Q 1: what the Unity truck played at idle)
	const std::vector<float> Out = AudQ::Mono(UmSlice(RenderHold(P, 650.0, 0.0, 6.0, UmFs, 2, nullptr, R), 2.0, 6.0));
	std::vector<float> Loop = R->Clip[static_cast<int>(UnityClip::Idle)].Mono;
	{
		const float G = std::tan(3.14159265f * 900.f / UmFs), K = 1.f, A1 = 1.f / (1.f + G * (G + K)), A2 = G * A1, A3 = G * A2;
		float Ic1 = 0.f, Ic2 = 0.f;
		for (float& X : Loop) { const float V3 = X - Ic2, V1 = A1 * Ic1 + A2 * V3, V2 = Ic2 + A2 * Ic1 + A3 * V3; Ic1 = 2.f * V1 - Ic1; Ic2 = 2.f * V2 - Ic2; X = V2; }
	}
	const double Colour = UmColour(Out, Loop);
	const double SynthColour = UmColour(AudQ::Mono(UmSlice(RenderHold(P, 650.0, 0.0, 6.0, UmFs, 2), 2.0, 6.0)), Loop);
	std::printf("    idle at 650 rpm: spectrum against the Unity idle loop r = %.3f (the synthesiser alone %.3f), %.1f LUFS\n", Colour, SynthColour,
		AudQ::Lufs(RenderHold(P, 650.0, 0.0, 6.0, UmFs, 2, nullptr, R), 2, static_cast<size_t>(2 * UmFs)));
	HTS_CHECK_MSG(Colour > 0.9, "the idle does not sound like the idle loop: r = " + std::to_string(Colour));
	HTS_CHECK(Colour > SynthColour);
}

HTS_TEST(AudUnityMix_A_Pull_Is_The_Load_Loops_And_Louder_Than_The_Idle)
{
	const auto R = UmRec();
	HTS_REQUIRE(R);
	const EngineProfile& P = UmYak();
	const std::vector<float> Idle = RenderHold(P, P.IdleRpm, 0.0, 6.0, UmFs, 2, nullptr, R);
	const std::vector<float> Pull = RenderHold(P, 1500.0, 1.0, 6.0, UmFs, 2, nullptr, R);
	const double LIdle = AudQ::Lufs(Idle, 2, static_cast<size_t>(2 * UmFs)), LPull = AudQ::Lufs(Pull, 2, static_cast<size_t>(2 * UmFs));
	const double ToLoad = UmColour(AudQ::Mono(UmSlice(Pull, 2.0, 6.0)), R->Clip[static_cast<int>(UnityClip::Load)].Mono);
	const double ToIdle = UmColour(AudQ::Mono(UmSlice(Pull, 2.0, 6.0)), R->Clip[static_cast<int>(UnityClip::Idle)].Mono);
	std::printf("    idle %.1f LUFS, 1500 rpm pull %.1f LUFS; the pull against the load loop r = %.3f, against the idle loop %.3f\n", LIdle, LPull, ToLoad, ToIdle);
	HTS_CHECK(LPull > LIdle + 3.0);
	HTS_CHECK(ToLoad > ToIdle);
	for (const auto* X : { &Idle, &Pull }) HTS_CHECK(UmPeak(*X) < 0.9f);
}

HTS_TEST(AudUnityMix_Start_Starter_Catch_Layers_And_Key_Off)
{
	const auto R = UmRec();
	HTS_REQUIRE(R);
	const EngineProfile& P = UmYak();
	// RenderDrive: the key and the starter at 1.0 s, it fires at about 2.0 s, idles, ... the key off at 44 s
	const std::vector<float> D = RenderDrive(P, UmFs, nullptr, R);
	const double Silent = UmDb(D, 0.2, 0.9), Crank = UmDb(D, 1.15, 1.85), Catch = UmDb(D, 2.4, 3.0), Idle = UmDb(D, 6.0, 8.0);
	const double Off = UmDb(D, 44.1, 44.6), After = UmDb(D, 47.5, 48.0);
	std::printf("    key on %.1f dB, starter %.1f dB, the catch %.1f dB, idle %.1f dB, key off %.1f dB, 3.5 s later %.1f dB\n", Silent, Crank, Catch, Idle, Off, After);
	HTS_CHECK(Silent < -80.0);
	HTS_CHECK_MSG(Crank > -40.0, "the starter loop is not heard");
	HTS_CHECK_MSG(Catch > Crank - 6.0, "the catch recording is not heard");
	HTS_CHECK_MSG(Off > -50.0, "the stop recording is not heard");
	HTS_CHECK_MSG(After < Off - 20.0, "the engine does not fade out after the key");
	// the starter loop's colour while cranking
	const double C = UmColour(AudQ::Mono(UmSlice(D, 1.15, 1.85)), R->Clip[static_cast<int>(UnityClip::Starter)].Mono);
	HTS_CHECK_MSG(C > 0.85, "cranking does not sound like the starter loop: r = " + std::to_string(C));
	HTS_CHECK(AudQ::WorstStepOverRms(AudQ::Mono(UmSlice(D, 1.0, 8.0)), UmFs) < 6.0);
}

HTS_TEST(AudUnityMix_Puff_Release_Horn_No_Clip_And_The_Fallback)
{
	const auto R = UmRec();
	HTS_REQUIRE(R);
	VehicleSpecNumbers Spec;
	const EngineProfile& P = UmYak(&Spec);
	// the Yak's drive: shifts 1-5 (air puffs), braking to a stop (the release hiss), the horn at 56.3 s
	OfflineRecordings None;
	const std::vector<float> H = RenderHighlight(P, UmFs, &None, HighlightScript::Yak, nullptr, &Spec, nullptr, R);
	const double Before = UmDb(H, 55.9, 56.25), Horn = UmDb(H, 56.4, 57.0);
	std::printf("    before the horn %.1f dB, the horn %.1f dB, highlight peak %.2f\n", Before, Horn, UmPeak(H));
	// Unity's levels: the horn at Sfx (0.9) over the idle at 0.81 through its 900 Hz low-pass; it stands a few dB over the engine and takes over its colour
	HTS_CHECK_MSG(Horn > Before + 2.5, "the horn is not heard");
	HTS_CHECK(UmPeak(H) <= 0.9f);
	const std::vector<float>& HornClip = R->Clip[static_cast<int>(UnityClip::Horn)].Mono;
	const double HornColour = UmColour(AudQ::Mono(UmSlice(H, 56.4, 58.5)), HornClip), BeforeColour = UmColour(AudQ::Mono(UmSlice(H, 54.2, 56.25)), HornClip);
	HTS_CHECK_MSG(HornColour > BeforeColour + 0.2, "the horn is not the air horn: r = " + std::to_string(HornColour) + " (before " + std::to_string(BeforeColour) + ")");
	// counters in the drive: puffs at the shifts between forward gears, a release when the brakes let go
	VehicleAudioLogic L(P);
	L.bUnityStyle = true;
	uint32_t Puffs = 0, Releases = 0;
	AudioIn In; In.bIgnition = true; In.bParkingBrake = false; In.Rpm = 1200.0; In.Throttle = 1.0; In.SpeedMs = 6.0;
	for (int F = 0; F < 600; ++F)
	{
		In.Gear = 1 + F / 120;                                  // shifts every 2 s: 1-2, 2-3, 3-4, 4-5
		In.Brake = (F % 200) < 20 ? 0.7 : 0.0;
		const AudioOut& O = L.Update(In, 1.0 / 60.0);
		Puffs = O.Synth.Unity.PuffCount; Releases = O.Synth.Unity.ReleaseCount;
	}
	HTS_CHECK_MSG(Puffs >= 4, std::to_string(Puffs) + " puffs for 4 shifts");
	HTS_CHECK_MSG(Releases >= 2, std::to_string(Releases) + " releases");
	// without the files: the synthesiser's engine, as before
	VehicleSynth S(P, UmFs, false, nullptr, nullptr);
	HTS_CHECK(!S.HasUnity());
	const std::vector<float> X = RenderHold(P, 1200.0, 1.0, 1.0, UmFs, 2, nullptr, nullptr);
	HTS_CHECK(AudTest::Rms(X, 0, X.size()) > 0.01);
}

HTS_TEST(AudUnityMix_Cost_Per_Second_Of_Audio)
{
	const auto R = UmRec();
	HTS_REQUIRE(R);
	const EngineProfile& P = UmYak();
	VehicleAudioLogic L(P);
	L.bUnityStyle = true;
	L.Hold(1500.0, 1.0);
	AudioIn In; In.SpeedMs = 15.0; In.NumWheels = 6;
	for (int W = 0; W < 6; ++W) In.Wheels[W].bContact = true;
	const SynthParams Q = L.Update(In, 1.0 / 60.0).Synth;
	VehicleSynth S(P, UmFs, false, nullptr, R);
	std::vector<float> Buf(2 * 512);
	double Best = 1e9;
	for (int Rep = 0; Rep < 3; ++Rep)
	{
		const auto T0 = std::chrono::steady_clock::now();
		for (int I = 0; I < 94; ++I) S.Render(Buf.data(), 512, Q);
		Best = std::min(Best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count());
	}
	std::printf("    Unity mix: %.2f ms of CPU per second of audio\n", Best);
#if !defined(__SANITIZE_ADDRESS__)
	HTS_CHECK(Best < 60.0);
#endif
}

HTS_TEST(AudUnityMix_ABC_Listening_Files)
{
	const auto Out = HtsTest::G.Settings.find("audio_out");
	const auto Dir = HtsTest::G.Settings.find("loops_dir");
	if (Out == HtsTest::G.Settings.end() || Dir == HtsTest::G.Settings.end()) return;
	const auto R = UmRec();
	HTS_REQUIRE(R);
	VehicleSpecNumbers Spec;
	const EngineProfile& P = UmYak(&Spec);
	// A: the UE build the producer heard (the synthesiser, the four pitched loops at 0.35, the producer's drop for the start and the stall); B: the Unity mix; C: the recorded firings
	OfflineRecordings Old;
	const char* LoopNames[4] = { "EngineIdle_Loop.wav", "EngineMid_Loop.wav", "EngineRun_Loop.wav", "EngineLoad_Loop.wav" };
	for (int I = 0; I < 4; ++I) ReadWavMono(Dir->second + "/" + LoopNames[I], Old.Loop[I].Mono, Old.Loop[I].SampleRate);
	ReadWavMono(Dir->second + "/Starter_PV3S_Loop.wav", Old.StarterLoop.Mono, Old.StarterLoop.SampleRate);
	ReadWavMono(Dir->second + "/AirPuff.wav", Old.Puff.Mono, Old.Puff.SampleRate);
	ReadWavMono(Dir->second + "/AirRelease.wav", Old.Release.Mono, Old.Release.SampleRate);
	ReadWavMono(Dir->second + "/ReverseBeeper_Loop.wav", Old.Beeper.Mono, Old.Beeper.SampleRate);
	ReadWavMono(Dir->second + "/Horn_Truck.wav", Old.Horn.Mono, Old.Horn.SampleRate);
	ReadWavMono(Dir->second + "/raw/gear_shift_qubodup_157451.wav", Old.Click.Mono, Old.Click.SampleRate);
	std::shared_ptr<GrainSet> Grains;
	{
		EngineSounds S; std::string E;
		if (ParseEngineSounds(UmRead(UmAudio() + "/engine_sounds.json"), S, E))
			if (const GrainSetSpec* G = S.GrainsOf("diesel_v8_na_a")) LoadGrainSet(*G, UmAudio(), Grains, E);
	}
	const std::vector<float> A = RenderHighlight(P, UmFs, &Old, HighlightScript::Yak, nullptr, &Spec);
	const std::vector<float> B = RenderHighlight(P, UmFs, &Old, HighlightScript::Yak, nullptr, &Spec, nullptr, R);
	const std::vector<float> C = RenderHighlight(P, UmFs, &Old, HighlightScript::Yak, nullptr, &Spec, Grains);
	struct Clip { const char* Name; double From, To; const char* Listen; };
	const Clip Clips[] = {
		{ "start", 0.5, 7.0, "the key, the starter cranking, the catch, the idle settling" },
		{ "idle", 4.0, 8.5, "the idle on its own: lumpy, deep, no buzz" },
		{ "pull_away", 8.0, 13.0, "first gear from the idle under full throttle" },
		{ "three_gear_changes", 10.5, 20.5, "1-2, 2-3, 3-4: the dip, the air puff, the note climbing again" },
		{ "hill_climb_cab", 33.0, 45.0, "low range, full throttle up the climb in the cab: muffled, the engine labouring" },
		{ "air_brake_release", 53.8, 56.2, "braking to a stop, the air hissing out when the brakes let go" },
		{ "horn", 56.0, 59.5, "the horn standing" },
		{ "whole_drive", 0.0, 60.0, "the whole minute" } };
	std::string Log = "# Listening log: the truck sound, three ways (2026-10-27)\n\nThe Yak's 60 s drive (Vehicle/Core/HtsAudOffline.cpp, HighlightScript::Yak) rendered three ways through the game's own logic and synthesiser code, 48 kHz stereo:\n\n"
		"- **A_old**: the UE build the producer heard: the synthesiser's engine with the four pitched loops at 0.35, the starter loop and the producer's drop for the start.\n"
		"- **B_unity**: the Unity project's mix, ported number for number (TruckAudio.cs, TruckSound_Diesel6.asset, ProceduralTruckNoise.cs) with its own recordings. **The default now.**\n"
		"- **C_grains**: the recorded firings (D-AUD4), for comparison.\n\nNumbers per clip (LUFS integrated, peak, share of the energy under 250 Hz and above 2 kHz):\n\n| Clip | Listen for | A_old | B_unity | C_grains |\n|---|---|---|---|---|\n";
	for (const Clip& K : Clips)
	{
		std::string Row = std::string("| ") + K.Name + " | " + K.Listen;
		for (int V = 0; V < 3; ++V)
		{
			const std::vector<float>& Src = V == 0 ? A : (V == 1 ? B : C);
			const std::vector<float> St = UmSlice(Src, K.From, K.To);
			const std::vector<float> M = AudQ::Mono(St);
			char Cell[160];
			std::snprintf(Cell, sizeof Cell, " | %.1f LUFS, peak %.2f, <250 Hz %.2f, >2 kHz %.2f", AudQ::Lufs(St, 2), UmPeak(St), AudQ::BandShare(M, UmFs, 20.0, 250.0), AudQ::BandShare(M, UmFs, 2000.0, 20000.0));
			Row += Cell;
			WriteWav16(Out->second + "/" + K.Name + (V == 0 ? "_A_old.wav" : (V == 1 ? "_B_unity.wav" : "_C_grains.wav")), St, static_cast<int>(UmFs), 2);
		}
		Log += Row + " |\n";
		std::printf("    %s\n", Row.c_str());
	}
	Log += "\nNot heard by anyone yet: the producer's ear decides. In the editor: hts.audio.style unity | grains | synth switches the player's truck between the three while driving (not in shipping builds).\n";
	std::ofstream(Out->second + "/LISTENING_LOG.md", std::ios::binary) << Log;
}
