// The engine's sound follows its LOAD, not only its speed (the producer, 2026-10-28: "on a steep climb it sounds like a car cruising in D6 at 23 km/h"): the engine's torque share from
// the drive force at the wheels (HtsAud::TractiveLoad), the logic's load and strain from it and the grade, a loaded engine louder, harsher, whining and rattling; the gear shift as a
// torque break with a soft synchro and clunk (manual) or a smooth engagement (automatic); the engine brake's bark on a descent. --set audio_out=<folder> writes the five listening
// files (idle, climb in 2nd at 12 km/h laden, a shift up, a shift down, cruise at 50 km/h).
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
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float LdFs = 48000.f;

	std::string LdRepo()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		return Cut == std::string::npos ? std::string("D:/HimalayanTruckSim_UE/HimalayanTruckSim") : P.substr(0, Cut);
	}
	std::string LdAudio()
	{
		const auto It = HtsTest::G.Settings.find("audio_data");
		return It != HtsTest::G.Settings.end() ? It->second : LdRepo() + "/Data/Audio";
	}
	std::string LdRead(const std::string& Path) { std::ifstream F(Path, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

	std::shared_ptr<const UnityRecordings> LdRec()
	{
		static std::shared_ptr<UnityRecordings> R;
		static bool bDone = false;
		if (!bDone) { bDone = true; std::string Why; LoadUnityRecordings(LdAudio() + "/unity", R, Why); }
		return R;
	}

	struct LdTruck { EngineProfile P; VehicleSpecNumbers Spec; };
	const LdTruck& LdYak()
	{
		static LdTruck T;
		static bool bDone = false;
		if (!bDone)
		{
			bDone = true;
			EngineSounds S; std::string E;
			ParseEngineSounds(LdRead(LdAudio() + "/engine_sounds.json"), S, E);
			if (const EngineProfile* Y = S.ForVehicle("heavy_yak")) T.P = *Y;
			if (ReadCatalogueSpec(LdRead(LdRepo() + "/Data/Vehicles/catalogue.json"), "heavy_yak", T.Spec, E)) T.P = ApplySpec(T.P, T.Spec);
		}
		return T;
	}

	/** The Yak through the logic and the synthesiser (Unity style) for Seconds, the frame's AudioIn from Script(t). */
	std::vector<float> LdRender(double Seconds, const std::function<void(double, AudioIn&)>& Script, std::vector<float>* LoadTrace = nullptr)
	{
		const LdTruck& T = LdYak();
		VehicleAudioLogic L(T.P);
		VehicleSynth S(T.P, LdFs, false, nullptr, LdRec());
		L.bUnityStyle = S.HasUnity();
		const int PerFrame = static_cast<int>(LdFs / 60.f);
		const int Frames = static_cast<int>(Seconds * 60.0);
		std::vector<float> Out(static_cast<size_t>(Frames) * PerFrame * 2);
		for (int F = 0; F < Frames; ++F)
		{
			AudioIn In;
			In.bIgnition = true; In.bParkingBrake = false; In.NumWheels = 6;
			for (int W = 0; W < 6; ++W) { In.Wheels[W].bContact = true; In.Wheels[W].Sound = TyreSound::Asphalt; }
			Script(F / 60.0, In);
			const AudioOut& A = L.Update(In, 1.0 / 60.0);
			if (LoadTrace) LoadTrace->push_back(static_cast<float>(A.Load));
			S.Render(Out.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, A.Synth);
		}
		return Out;
	}

	/** A steady state: Rpm, the engine's torque share Load (the sim's), the throttle, speed, gear, grade, view. */
	std::vector<float> LdHold(double Rpm, double Load, double Throttle, double SpeedMs, int Gear, double GradePct, int View, double Seconds = 6.0)
	{
		return LdRender(Seconds, [&](double, AudioIn& In) {
			In.Rpm = Rpm; In.EngineLoad = Load; In.Throttle = Throttle; In.SpeedMs = SpeedMs; In.Gear = Gear; In.GradePct = GradePct; In.View = View; In.CargoFraction = 1.0;
			In.bAutoBox = true; });
	}

	std::vector<float> LdSlice(const std::vector<float>& St, double A, double B)
	{
		const size_t I = std::min(St.size(), 2 * static_cast<size_t>(A * LdFs)), J = std::min(St.size(), 2 * static_cast<size_t>(B * LdFs));
		return std::vector<float>(St.begin() + static_cast<long>(I), St.begin() + static_cast<long>(J));
	}
	double LdLufs(const std::vector<float>& St, double A, double B) { return AudQ::Lufs(LdSlice(St, A, B), 2); }
	/** The K-weighted mean square over [A, B) in dB (short windows: no gating). */
	double LdMsDb(const std::vector<float>& St, double A, double B)
	{
		AudQ::Biquad S{ 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, H{ 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
		const auto M = AudQ::Mono(St);
		const size_t I0 = static_cast<size_t>(std::max(0.0, A - 0.5) * LdFs), I1 = std::min(M.size(), static_cast<size_t>(B * LdFs)), From = static_cast<size_t>(A * LdFs);
		double Sum = 0.0; size_t N = 0;
		for (size_t I = I0; I < I1; ++I) { const double Y = H.Run(S.Run(M[I])); if (I >= From) { Sum += Y * Y; ++N; } }
		return 10.0 * std::log10(std::max(Sum / std::max<size_t>(1, N), 1e-30));
	}
	void LdWav(const char* Name, const std::vector<float>& X)
	{
		const auto It = HtsTest::G.Settings.find("audio_out");
		if (It != HtsTest::G.Settings.end()) WriteWav16(It->second + "/" + Name, X, static_cast<int>(LdFs), 2);
	}
}

HTS_TEST(AudLoad_Tractive_Load_Is_The_Engines_Torque_Share)
{
	const VehicleSpecNumbers& S = LdYak().Spec;
	HTS_REQUIRE(S.GearRatios.size() >= 2 && S.FinalDrive > 0.0 && S.TyreRadiusM > 0.0 && S.PeakTorqueNm > 0.0 && S.DrivetrainEfficiency > 0.0);
	// the drive force the full peak torque makes in 2nd gear at the peak-torque speed: load 1; half of it: 0.5
	const double Ratio = S.GearRatios[1] * S.FinalDrive * (S.TransferHigh > 0.0 ? S.TransferHigh : 1.0);
	const double FullN = S.PeakTorqueNm * Ratio * S.DrivetrainEfficiency / S.TyreRadiusM;
	HTS_CHECK(std::fabs(TractiveLoad(S, FullN, 2, false, S.PeakTorqueRpm) - 1.0) < 0.01);
	HTS_CHECK(std::fabs(TractiveLoad(S, 0.5 * FullN, 2, false, S.PeakTorqueRpm) - 0.5) < 0.01);
	// the curve: at the idle a diesel makes about 75 % of its peak torque, so the same force there is more of what it can (capped at 1)
	HTS_CHECK(TractiveLoad(S, 0.7 * FullN, 2, false, S.IdleRpm) > 0.9);
	// low range multiplies the ratio: the same force is less of the engine
	if (S.TransferLow > 1.0) HTS_CHECK(std::fabs(TractiveLoad(S, FullN, 2, true, S.PeakTorqueRpm) - (S.TransferHigh > 0.0 ? S.TransferHigh : 1.0) / S.TransferLow) < 0.01);
	// the engine braking (a negative force) is no load; neutral, reverse without a ratio, a gear past the box, broken numbers: unknown (-1)
	HTS_CHECK(TractiveLoad(S, -5000.0, 2, false, 1500.0) == 0.0);
	HTS_CHECK(TractiveLoad(S, FullN, 0, false, 1500.0) < 0.0);
	HTS_CHECK(TractiveLoad(S, FullN, 99, false, 1500.0) < 0.0);
	HTS_CHECK(TractiveLoad(S, std::nan(""), 2, false, 1500.0) < 0.0);
	HTS_CHECK(TractiveLoad(S, FullN, 2, false, std::nan("")) < 0.0);
	VehicleSpecNumbers Empty;
	HTS_CHECK(TractiveLoad(Empty, FullN, 2, false, 1500.0) < 0.0);
}

HTS_TEST(AudLoad_Logic_Load_Follows_The_Engine_Not_The_Pedal_And_The_Grade_Strains)
{
	const EngineProfile& P = LdYak().P;
	auto Settle = [&](double Load, double Throttle, double Grade, bool bShifting) {
		VehicleAudioLogic L(P);
		AudioIn In; In.bIgnition = true; In.Rpm = 1500.0; In.EngineLoad = Load; In.Throttle = Throttle; In.GradePct = Grade; In.Gear = 2; In.SpeedMs = 3.3; In.bShifting = bShifting;
		for (int F = 0; F < 120; ++F) L.Update(In, 1.0 / 60.0);
		return L.Out();
	};
	// the sim says the engine gives 90 % of its torque on a climb with the pedal at 30 %: the sound's load is the engine's
	HTS_CHECK(std::fabs(Settle(0.9, 0.3, 0.0, false).Load - 0.9) < 0.05);
	// no load from the sim (-1): the pedal as before
	HTS_CHECK(std::fabs(Settle(-1.0, 0.6, 0.0, false).Load - 0.6) < 0.05);
	// the shift's gap: no torque, whatever the numbers
	HTS_CHECK(Settle(0.9, 1.0, 0.0, true).Load < 0.05);
	// strain: full load strains more than light; a 12 % climb strains more than the flat at the same load
	const float Light = Settle(0.2, 0.2, 0.0, false).Synth.Strain, Full = Settle(1.0, 1.0, 0.0, false).Synth.Strain, Climb = Settle(1.0, 1.0, 12.0, false).Synth.Strain;
	std::printf("    strain: light %.2f, full %.2f, full on 12 %% %.2f\n", Light, Full, Climb);
	HTS_CHECK(Full > Light + 0.4f && Climb > Full + 0.05f && Climb <= 1.f);
}

HTS_TEST(AudLoad_A_Loaded_Engine_Is_Louder_Harsher_At_The_Same_Rpm)
{
	HTS_REQUIRE(LdRec());
	for (int View : { 2, 1 })
	{
		const auto Light = LdHold(1400.0, 0.15, 0.15, 8.0, 4, 0.0, View), Full = LdHold(1400.0, 1.0, 1.0, 8.0, 4, 0.0, View);
		const double DL = LdLufs(Full, 2.0, 6.0) - LdLufs(Light, 2.0, 6.0);
		const auto ML = AudQ::Mono(LdSlice(Light, 2.0, 6.0)), MF = AudQ::Mono(LdSlice(Full, 2.0, 6.0));
		// harsh: more of the knock's band (outside 1.5-6 kHz; in the cab 2-6 kHz: the knock through the firewall over the cab's muffled engine)
		const double Lo = View == 1 ? 2000.0 : 1500.0, Hi = 6000.0;
		const double HfL = AudQ::BandShare(ML, LdFs, Lo, Hi), HfF = AudQ::BandShare(MF, LdFs, Lo, Hi);
		std::printf("    1400 rpm %s: light %.1f LUFS, full %.1f LUFS (%+.1f dB); share %.1f-%.1f kHz light %.3f, full %.3f\n", View == 1 ? "cab" : "outside", LdLufs(Light, 2.0, 6.0),
			LdLufs(Full, 2.0, 6.0), DL, Lo / 1000.0, Hi / 1000.0, HfL, HfF);
		HTS_CHECK_MSG(DL >= 6.0, "the load is not heard: " + std::to_string(DL) + " dB");
		HTS_CHECK_MSG(HfF > 1.5 * HfL, "a loaded engine is not harsher");
		float Peak = 0.f; for (float X : Full) Peak = std::max(Peak, std::fabs(X));
		HTS_CHECK(Peak <= 0.9001f);
	}
}

HTS_TEST(AudLoad_Climb_In_Second_Is_Loud_And_Strained_Cruise_Is_Not)
{
	HTS_REQUIRE(LdRec());
	const LdTruck& T = LdYak();
	// the climb: 2nd gear at 12 km/h laden on 12 %, the engine at its rpm for that speed, full torque; the cruise: 50 km/h in a high gear at 30 % on the flat
	const double Ratio2 = T.Spec.GearRatios.size() > 1 ? T.Spec.GearRatios[1] * T.Spec.FinalDrive : 30.0;
	const double ClimbRpm = std::clamp((12.0 / 3.6) / T.Spec.TyreRadiusM * Ratio2 * 60.0 / (2.0 * 3.14159265), 900.0, 2100.0);
	const int Top = static_cast<int>(T.Spec.GearRatios.size());
	const auto Idle = LdHold(T.P.IdleRpm, 0.05, 0.0, 0.0, 0, 0.0, 2);
	const auto Climb = LdHold(ClimbRpm, 1.0, 1.0, 12.0 / 3.6, 2, 12.0, 2), ClimbCab = LdHold(ClimbRpm, 1.0, 1.0, 12.0 / 3.6, 2, 12.0, 1);
	const auto Cruise = LdHold(1300.0, 0.3, 0.3, 50.0 / 3.6, std::max(1, Top - 2), 0.0, 2), CruiseCab = LdHold(1300.0, 0.3, 0.3, 50.0 / 3.6, std::max(1, Top - 2), 0.0, 1);
	const double LC = LdLufs(Climb, 2.0, 6.0), LR = LdLufs(Cruise, 2.0, 6.0), LCc = LdLufs(ClimbCab, 2.0, 6.0), LRc = LdLufs(CruiseCab, 2.0, 6.0);
	std::printf("    climb 2nd at 12 km/h (%.0f rpm): %.1f LUFS outside, %.1f cab; cruise 50 km/h: %.1f outside, %.1f cab; idle %.1f\n", ClimbRpm, LC, LCc, LR, LRc, LdLufs(Idle, 2.0, 6.0));
	HTS_CHECK_MSG(LC >= LR + 6.0 && LCc >= LRc + 6.0, "the climb is not loud against the cruise");
	// the turbo whines on the climb: a tone 2-5 kHz stands over the band around it
	const auto M = AudQ::Mono(LdSlice(Climb, 2.0, 6.0));
	const double Tone = AudQ::BandShare(M, LdFs, 2000.0, 5000.0), Cr = AudQ::BandShare(AudQ::Mono(LdSlice(Cruise, 2.0, 6.0)), LdFs, 2000.0, 5000.0);
	std::printf("    share 2-5 kHz: climb %.3f, cruise %.3f\n", Tone, Cr);
	HTS_CHECK(Tone > 1.5 * Cr);
	LdWav("load_idle.wav", Idle);
	LdWav("load_climb_2nd_12kmh_laden.wav", Climb);
	LdWav("load_climb_2nd_12kmh_laden_cab.wav", ClimbCab);
	LdWav("load_cruise_50kmh.wav", Cruise);
}

HTS_TEST(AudLoad_Shift_Cue_Manual_Soft_Synchro_And_Clunk_Automatic_Smooth)
{
	const auto B = MakeCueBank(LdFs, nullptr);
	const CueBank::Sound& Man = B->Cue[static_cast<int>(CueKind::Shift)][0];
	const CueBank::Sound& Auto = B->Cue[static_cast<int>(CueKind::ShiftAuto)][0];
	HTS_REQUIRE(Man.Usable() && Auto.Usable());
	auto Plr = [](const CueBank::Sound& S) { return 20.0 * std::log10(S.Peak) - 10.0 * std::log10(S.LoudMs); };
	std::printf("    peak to loudness: manual %.1f dB, automatic %.1f dB\n", Plr(Man), Plr(Auto));
	HTS_CHECK(Plr(Man) <= 9.0 && Plr(Auto) <= 8.0);
	// the manual: the synchro's whirr first (600-2000 Hz in the first 0.15 s), the clunk after it; the clunk's peak is not the whirr's start
	const std::vector<float> Head(Man.Mono.begin(), Man.Mono.begin() + static_cast<long>(0.15 * LdFs));
	HTS_CHECK(AudQ::BandShare(Head, LdFs, 600.0, 2000.0) > 0.3);
	size_t PeakAt = 0; for (size_t I = 0; I < Man.Mono.size(); ++I) if (std::fabs(Man.Mono[I]) > std::fabs(Man.Mono[PeakAt])) PeakAt = I;
	HTS_CHECK(static_cast<double>(PeakAt) / LdFs > 0.12);
	// the automatic has no sharp edge: its 1 ms rms envelope takes at least 5 ms from 10 % to 90 % of its peak (the manual's clunk is a struck part: faster)
	auto Rise = [](const std::vector<float>& X) {
		std::vector<double> E;
		for (size_t I = 0; I + 48 <= X.size(); I += 48) { double S = 0.0; for (size_t K = I; K < I + 48; ++K) S += X[K] * X[K]; E.push_back(std::sqrt(S / 48.0)); }
		const double Pk = *std::max_element(E.begin(), E.end());
		size_t A = 0, B = 0;
		while (A < E.size() && E[A] < 0.1 * Pk) ++A;
		while (B < E.size() && E[B] < 0.9 * Pk) ++B;
		return static_cast<double>(B - A);      // ms
	};
	std::printf("    rise 10-90 %%: automatic %.0f ms, manual %.0f ms\n", Rise(Auto.Mono), Rise(Man.Mono));
	HTS_CHECK(Rise(Auto.Mono) >= 5.0);
	// the two are different sounds
	HTS_CHECK(Man.Mono.size() != Auto.Mono.size() || Man.Mono != Auto.Mono);
	// the logic picks by the gearbox: the automatic's gear change is the smooth cue
	VehicleAudioLogic L(LdYak().P);
	AudioIn In; In.bIgnition = true; In.Rpm = 1200.0; In.Gear = 3; In.SpeedMs = 8.0; In.bAutoBox = true;
	for (int F = 0; F < 30; ++F) L.Update(In, 1.0 / 60.0);
	In.Gear = 4; for (int F = 0; F < 30; ++F) L.Update(In, 1.0 / 60.0);
	HTS_CHECK(L.Out().Synth.Cues.Count[static_cast<int>(CueKind::ShiftAuto)] == 1 && L.Out().Synth.Cues.Count[static_cast<int>(CueKind::Shift)] == 0);
	In.bAutoBox = false; In.Gear = 5; for (int F = 0; F < 30; ++F) L.Update(In, 1.0 / 60.0);
	HTS_CHECK(L.Out().Synth.Cues.Count[static_cast<int>(CueKind::Shift)] == 1);
}

HTS_TEST(AudLoad_A_Shift_Dips_Like_Unity_Without_A_Click)
{
	HTS_REQUIRE(LdRec());
	// the automatic's upshift on a pull: 1800 rpm at full load, the gap 0.4 s (no torque, the rpm falls to 1300), then 1300 at full load; the downshift: 1200 -> 1700
	auto Shift = [&](double From, double To, int G0, int G1, bool bAuto) {
		return LdRender(5.0, [=](double T, AudioIn& In) {
			const bool bGap = T >= 2.5 && T < 2.9;
			In.Rpm = T < 2.5 ? From : (bGap ? From + (To - From) * (T - 2.5) / 0.4 : To);
			In.Gear = T < 2.7 ? G0 : G1; In.bShifting = bGap; In.bAutoBox = bAuto;
			In.EngineLoad = bGap ? 0.0 : 1.0; In.Throttle = bAuto || !bGap ? 1.0 : 0.0; In.SpeedMs = 8.0; In.View = 1; In.CargoFraction = 1.0; });
	};
	const auto Up = Shift(1800.0, 1300.0, 3, 4, true), Down = Shift(1200.0, 1700.0, 4, 3, true), UpMan = Shift(1800.0, 1300.0, 3, 4, false);
	const double Before = LdMsDb(Up, 2.0, 2.5), Gap = LdMsDb(Up, 2.58, 2.69);      // the gap before the new gear goes in (2.7 s: its cue)
	std::printf("    upshift (cab): before %.1f dB, in the gap %.1f dB (%+.1f), after %.1f dB\n", Before, Gap, Gap - Before, LdMsDb(Up, 3.4, 4.4));
	// the Unity mix's dip (its layers take the load to pedal x 0.4 while not in gear: Test_AudShiftUnity), heard but no hard cut
	HTS_CHECK_MSG(Gap <= Before - 1.0 && Gap >= Before - 6.0, "the shift's dip: " + std::to_string(Gap - Before));
	for (const auto* X : { &Up, &Down, &UpMan })
	{
		HTS_CHECK(AudQ::WorstStepOverRms(AudQ::Mono(LdSlice(*X, 2.0, 4.0)), LdFs) < 6.0);
		float Peak = 0.f; for (float V : *X) Peak = std::max(Peak, std::fabs(V));
		HTS_CHECK(Peak <= 0.9001f);
	}
	LdWav("shift_up_auto.wav", Up);
	LdWav("shift_down_auto.wav", Down);
	LdWav("shift_up_manual.wav", UpMan);
}

HTS_TEST(AudLoad_The_Engine_Brake_Barks_On_A_Descent)
{
	HTS_REQUIRE(LdRec());
	const EngineProfile& P = LdYak().P;
	auto Descent = [&](bool bBrake, int View) {
		return LdRender(5.0, [=](double, AudioIn& In) { In.Rpm = 1800.0; In.EngineLoad = 0.0; In.Throttle = 0.0; In.bEngineBrake = bBrake; In.Gear = 4; In.SpeedMs = 12.0;
			In.GradePct = -8.0; In.View = View; });
	};
	for (int View : { 2, 1 })
	{
		const auto On = Descent(true, View), Off = Descent(false, View);
		const double D = LdLufs(On, 1.5, 5.0) - LdLufs(Off, 1.5, 5.0);
		// the bark comes at the firing rate: the envelope's spectrum peaks there
		const double FiringHz = 1800.0 / 60.0 * P.Cylinders / 2.0;
		const auto M = AudQ::Mono(LdSlice(On, 1.5, 5.0));
		std::vector<float> Env(M.size());
		float E = 0.f; const float A = 1.f - std::exp(-1.f / (0.002f * LdFs));
		for (size_t I = 0; I < M.size(); ++I) { E += A * (std::fabs(M[I]) - E); Env[I] = E; }
		double Mean = 0.0; for (float V : Env) Mean += V; Mean /= Env.size(); for (float& V : Env) V -= static_cast<float>(Mean);
		const double AtFiring = AudQ::BandShare(Env, LdFs, FiringHz * 0.9, FiringHz * 1.1), Near = AudQ::BandShare(Env, LdFs, FiringHz * 1.25, FiringHz * 1.45);
		std::printf("    engine brake at 1800 rpm %s: %+.1f dB over the coast; envelope at the firing rate %.3f, beside it %.3f\n", View == 1 ? "cab" : "outside", D, AtFiring, Near);
		HTS_CHECK_MSG(D >= 4.0, "the engine brake is not heard");
		HTS_CHECK(AtFiring > 2.0 * Near);
		if (View == 2) LdWav("engine_brake_descent.wav", On);
	}
}
