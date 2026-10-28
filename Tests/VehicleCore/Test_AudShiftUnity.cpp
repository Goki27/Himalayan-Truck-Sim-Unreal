// The gear change as the Unity project played it (the producer, 2026-10-28 18:40: "the GEAR CHANGE audio is very bad ... in Unity the audio was good"). Unity's TruckAudio.OnGearChanged
// played qubodup's recorded gear shift (Freesound 157451, CC BY 4.0, credited) at 0.7 x the SFX slider on EVERY gear change, plus the air puff at 0.35 between forward gears; the engine's
// layers took the load to pedal x 0.4 while shifting (not in gear) and the rpm glided with the 0.08 s smoothing. No ducking, no synthesised clunk, no clutch sound. The port had muted that
// recording in the Unity mix since 429db3000 (the glue played it only for the synthesiser): the producer's "not audible". These tests pin the Unity behaviour: the clip, its level against
// the engine (the Unity reference rendered by the same state and voice), the soft dip of the shift, and that the synthesised cues stay out of the Unity mix.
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
	constexpr float SuFs = 48000.f;

	std::string SuRepo()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		return Cut == std::string::npos ? std::string("D:/HimalayanTruckSim_UE/HimalayanTruckSim") : P.substr(0, Cut);
	}
	std::string SuAudio()
	{
		const auto It = HtsTest::G.Settings.find("audio_data");
		return It != HtsTest::G.Settings.end() ? It->second : SuRepo() + "/Data/Audio";
	}
	std::string SuRead(const std::string& Path) { std::ifstream F(Path, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }

	std::shared_ptr<const UnityRecordings> SuRec()
	{
		static std::shared_ptr<UnityRecordings> R;
		static bool bDone = false;
		if (!bDone) { bDone = true; std::string Why; LoadUnityRecordings(SuAudio() + "/unity", R, Why); }
		return R;
	}

	const EngineProfile& SuYak()
	{
		static EngineProfile P;
		static bool bDone = false;
		if (!bDone)
		{
			bDone = true;
			EngineSounds S; std::string E; VehicleSpecNumbers Spec;
			ParseEngineSounds(SuRead(SuAudio() + "/engine_sounds.json"), S, E);
			if (const EngineProfile* Y = S.ForVehicle("heavy_yak")) P = *Y;
			if (ReadCatalogueSpec(SuRead(SuRepo() + "/Data/Vehicles/catalogue.json"), "heavy_yak", Spec, E)) P = ApplySpec(P, Spec);
		}
		return P;
	}

	/** One frame of a scenario: what the sim says (the AudioIn fields the Unity mix reads). */
	struct SuFrame { double Rpm = 650.0, Throttle = 0.0, Load = 0.0, Kmh = 0.0; int Gear = 0; bool bShifting = false, bAuto = true; double Clutch = 0.0; };
	using SuScript = std::function<void(double, SuFrame&)>;

	/** The Unity reference: TruckAudio as ported (UnityState + UnityVoice + UnityNoise), mono on both channels, at the Unity mix's own scale (our synth's before its -3 dB trim). */
	std::vector<float> SuUnity(double Seconds, const SuScript& Script)
	{
		UnityState U; UnityVoice V(SuRec(), SuFs); UnityNoise Nz(SuFs);
		const int PerFrame = static_cast<int>(SuFs / 60.f), Frames = static_cast<int>(Seconds * 60.0);
		std::vector<float> Out;
		Out.reserve(static_cast<size_t>(Frames) * PerFrame * 2);
		int PrevGear = 0; bool bFirst = true;
		for (int F = 0; F < Frames; ++F)
		{
			SuFrame S; Script(F / 60.0, S);
			UnityFrameIn In;
			In.Dt = 1.f / 60.f; In.Rpm = static_cast<float>(S.Rpm); In.Throttle = static_cast<float>(S.Throttle); In.EngineLoad = static_cast<float>(S.Load);
			In.bInGear = S.Gear != 0 && !S.bShifting; In.bRunning = S.Rpm > 300.0; In.SpeedKmh = static_cast<float>(S.Kmh); In.Gear = S.Gear;
			In.bShift = !bFirst && S.Gear != PrevGear; In.ShiftFrom = PrevGear; In.ShiftTo = S.Gear;
			bFirst = false; PrevGear = S.Gear;
			const UnityParams& Q = U.Update(In);
			V.Begin(Q, PerFrame); Nz.Begin(Q, In.Rpm);
			for (int I = 0; I < PerFrame; ++I) { float E = 0.f, Fx = 0.f; V.Next(E, Fx); const float X = E + Fx + Nz.Next(); Out.push_back(X); Out.push_back(X); }
		}
		return Out;
	}

	/** Our truck: the Yak through the logic and the synthesiser in the Unity style, View 2 (outside). */
	std::vector<float> SuOurs(double Seconds, const SuScript& Script, VehicleAudioLogic* KeepLogic = nullptr, std::vector<SynthParams>* Params = nullptr)
	{
		const EngineProfile& P = SuYak();
		VehicleAudioLogic L(P);
		VehicleSynth Sy(P, SuFs, false, nullptr, SuRec());
		L.bUnityStyle = Sy.HasUnity();
		const int PerFrame = static_cast<int>(SuFs / 60.f), Frames = static_cast<int>(Seconds * 60.0);
		std::vector<float> Out(static_cast<size_t>(Frames) * PerFrame * 2);
		for (int F = 0; F < Frames; ++F)
		{
			SuFrame S; Script(F / 60.0, S);
			AudioIn In;
			In.bIgnition = true; In.bParkingBrake = false; In.NumWheels = 6; In.View = 2; In.CargoFraction = 1.0;
			for (int W = 0; W < 6; ++W) { In.Wheels[W].bContact = true; In.Wheels[W].Sound = TyreSound::Asphalt; }
			In.Rpm = S.Rpm; In.Throttle = S.Throttle; In.EngineLoad = S.Load; In.SpeedMs = S.Kmh / 3.6; In.Gear = S.Gear; In.bShifting = S.bShifting; In.bAutoBox = S.bAuto; In.ClutchPedal = S.Clutch;
			const AudioOut& A = L.Update(In, 1.0 / 60.0);
			if (Params) Params->push_back(A.Synth);
			Sy.Render(Out.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, A.Synth);
		}
		if (KeepLogic) *KeepLogic = L;
		return Out;
	}

	/** K-weighted mean square over [A, B) s of an interleaved stereo signal (left channel: the mixes are mono-ish), dB. */
	double SuDb(const std::vector<float>& St, double A, double B)
	{
		AudQ::Biquad S{ 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, H{ 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
		const size_t I0 = static_cast<size_t>(std::max(0.0, A - 0.5) * SuFs), I1 = std::min(St.size() / 2, static_cast<size_t>(B * SuFs)), From = static_cast<size_t>(A * SuFs);
		double Sum = 0.0; size_t N = 0;
		for (size_t I = I0; I < I1; ++I) { const double Y = H.Run(S.Run(0.5 * (St[2 * I] + St[2 * I + 1]))); if (I >= From) { Sum += Y * Y; ++N; } }
		return 10.0 * std::log10(std::max(Sum / std::max<size_t>(1, N), 1e-30));
	}
	/** The largest 400 ms window in [A, B), dB. */
	double SuMomentary(const std::vector<float>& St, double A, double B)
	{
		double M = -300.0;
		for (double T = A; T + 0.4 <= B + 1e-9; T += 0.02) M = std::max(M, SuDb(St, T, T + 0.4));
		return M;
	}

	/** A held state with one gear change at 3.0 s (From -> To), the shift gap ShiftS long; Without: the same with no change (the difference is the change's own sound). */
	SuScript SuHeldShift(double Rpm, double Throttle, double Load, double Kmh, int From, int To, double ShiftS, bool bAuto, bool bWithShift)
	{
		return [=](double T, SuFrame& S) {
			S.Rpm = Rpm; S.Throttle = Throttle; S.Load = Load; S.Kmh = Kmh; S.bAuto = bAuto;
			S.Gear = bWithShift && T >= 3.0 ? To : From;
			S.bShifting = bWithShift && T >= 3.0 && T < 3.0 + ShiftS;
		};
	}

	/** The change's sound over the bed (the two renders' difference against the bed before it), dB. */
	double SuOverBed(const std::vector<float>& With, const std::vector<float>& Without)
	{
		std::vector<float> D(With.size());
		for (size_t I = 0; I < D.size(); ++I) D[I] = With[I] - Without[I];
		return SuMomentary(D, 2.95, 3.8) - SuDb(Without, 2.4, 2.95);
	}

	void SuWav(const char* Name, const std::vector<float>& X)
	{
		const auto It = HtsTest::G.Settings.find("audio_out");
		if (It != HtsTest::G.Settings.end()) WriteWav16(It->second + "/" + Name, X, static_cast<int>(SuFs), 2);
	}
}

HTS_TEST(AudShiftU_The_Unity_Gear_Recording_Is_In_The_Set)
{
	HTS_CHECK(std::string(UnityRecordingFile(UnityClip::Shift)) == "gear_shift_qubodup_157451.wav");
	HTS_REQUIRE(SuRec());
	const UnityClipData& C = SuRec()->Clip[static_cast<int>(UnityClip::Shift)];
	HTS_REQUIRE(C.Usable());
	const double Len = static_cast<double>(C.Mono.size()) / C.SampleRate;
	float Peak = 0.f; for (float X : C.Mono) Peak = std::max(Peak, std::fabs(X));
	std::printf("    gear_shift_qubodup_157451.wav: %.3f s at %.0f Hz, peak %.3f\n", Len, C.SampleRate, Peak);
	HTS_CHECK(Len > 0.5 && Len < 0.7);
	HTS_CHECK(Peak > 0.3f && Peak <= 1.f);
	// the credit line the CC BY licence needs (a suite run from an export without Docs/ has no file to read)
	const std::string Credits = SuRead(SuRepo() + "/Docs/CREDITS.md");
	if (Credits.empty()) std::printf("    Docs/CREDITS.md not in this tree: credit line not checked\n");
	else HTS_CHECK(Credits.find("freesound.org/people/qubodup/sounds/157451") != std::string::npos);
}

HTS_TEST(AudShiftU_Unity_State_Plays_The_Clip_On_Every_Gear_Change_And_The_Puff_Between_Forward_Gears)
{
	UnityState U;
	UnityFrameIn In; In.Dt = 1.f / 60.f; In.Rpm = 1200.f; In.bRunning = true; In.Gear = 1; In.bInGear = true;
	U.Update(In);
	struct Change { int From, To; bool bPuff; };
	for (const Change& C : { Change{ 1, 2, true }, Change{ 2, 1, true }, Change{ 1, 0, false }, Change{ 0, 1, false }, Change{ 0, -1, false }, Change{ 4, 6, true } })
	{
		const uint32_t Shift0 = U.Out().ShiftCount, Puff0 = U.Out().PuffCount;
		In.bShift = true; In.ShiftFrom = C.From; In.ShiftTo = C.To; In.Gear = C.To;
		const UnityParams& Q = U.Update(In);
		HTS_CHECK(Q.ShiftCount == Shift0 + 1);
		HTS_CHECK(std::fabs(Q.ShiftGain - 0.7f * UnitySfx) < 1e-6f);      // TruckAudio.OnGearChanged: PlayOneShot(gearShift, 0.7 x Sfx)
		HTS_CHECK((Q.PuffCount == Puff0 + 1) == C.bPuff);
		if (C.bPuff) HTS_CHECK(std::fabs(Q.PuffGain - 0.35f * UnitySfx) < 1e-6f);
		In.bShift = false;
		const uint32_t Shift1 = U.Update(In).ShiftCount;
		HTS_CHECK(Shift1 == Shift0 + 1);      // once per change
	}
}

HTS_TEST(AudShiftU_Unity_Voice_Plays_The_Recording_At_Its_Gain_Unaltered)
{
	HTS_REQUIRE(SuRec());
	UnityVoice V(SuRec(), SuFs);
	UnityParams Q;
	V.Begin(Q, 64);
	for (int I = 0; I < 64; ++I) { float E, Fx; V.Next(E, Fx); }
	Q.ShiftCount = 1; Q.ShiftGain = 0.63f;
	V.Begin(Q, 64);
	const UnityClipData& C = SuRec()->Clip[static_cast<int>(UnityClip::Shift)];
	std::vector<float> Fx;
	for (size_t I = 0; I < C.Mono.size() + 4800; ++I) { float E, F; V.Next(E, F); Fx.push_back(F); if (I % 64 == 63) V.Begin(Q, 64); }
	// sample for sample the clip x 0.63 (48 kHz clip, 48 kHz voice), then silence
	double Err = 0.0;
	for (size_t I = 0; I < C.Mono.size(); ++I) Err = std::max(Err, static_cast<double>(std::fabs(Fx[I] - 0.63f * C.Mono[I])));
	HTS_CHECK_MSG(Err < 1e-4, "the clip is altered: " + std::to_string(Err));
	float Tail = 0.f; for (size_t I = C.Mono.size() + 10; I < Fx.size(); ++I) Tail = std::max(Tail, std::fabs(Fx[I]));
	HTS_CHECK(Tail == 0.f);
}

HTS_TEST(AudShiftU_The_Gear_Change_Sits_Against_The_Engine_As_In_Unity)
{
	HTS_REQUIRE(SuRec());
	// the moments of a shift: from the idle into 1st, an upshift at a cruise, an upshift at full load on a climb (the gap has the pedal down, the load dips to pedal x 0.4)
	struct Case { const char* Name; double Rpm, Throttle, Load, Kmh; int From, To; };
	const Case Cases[] = { { "idle N->1", 650.0, 0.0, 0.0, 0.0, 0, 1 }, { "cruise 3->4", 1400.0, 0.35, 0.35, 45.0, 3, 4 }, { "climb 2->3 full", 1700.0, 1.0, 1.0, 12.0, 2, 3 } };
	std::vector<float> Wav;
	for (const Case& C : Cases)
	{
		const double U = SuOverBed(SuUnity(4.5, SuHeldShift(C.Rpm, C.Throttle, C.Load, C.Kmh, C.From, C.To, 0.5, true, true)), SuUnity(4.5, SuHeldShift(C.Rpm, C.Throttle, C.Load, C.Kmh, C.From, C.To, 0.5, true, false)));
		const auto With = SuOurs(4.5, SuHeldShift(C.Rpm, C.Throttle, C.Load, C.Kmh, C.From, C.To, 0.5, true, true));
		const double O = SuOverBed(With, SuOurs(4.5, SuHeldShift(C.Rpm, C.Throttle, C.Load, C.Kmh, C.From, C.To, 0.5, true, false)));
		float Peak = 0.f; for (float X : With) Peak = std::max(Peak, std::fabs(X));
		std::printf("    %-16s Unity %+5.1f dB  ours %+5.1f dB over the bed  peak %.2f\n", C.Name, U, O, Peak);
		HTS_CHECK_MSG(std::fabs(O - U) <= 2.0, std::string(C.Name) + ": ours " + std::to_string(O) + " vs Unity " + std::to_string(U));
		HTS_CHECK(Peak <= 0.9001f);
		Wav.insert(Wav.end(), With.begin() + static_cast<long>(2.0 * SuFs) * 2, With.end());
	}
	SuWav("shiftu_levels.wav", Wav);
}

HTS_TEST(AudShiftU_The_Shift_Gap_Dips_Like_Unity_Not_A_Torque_Cut)
{
	HTS_REQUIRE(SuRec());
	// a full-pedal shift on a climb with no gear sound (the gear stays, only the gap): Unity's layers go to pedal x 0.4, the engine keeps singing; ours dips the same within 1.5 dB
	auto Gap = [](double T, SuFrame& S) { S.Rpm = 1700.0; S.Throttle = 1.0; S.Kmh = 12.0; S.Gear = 2; S.bShifting = T >= 3.0 && T < 3.6; S.Load = S.bShifting ? 0.0 : 1.0; };
	const auto U = SuUnity(4.5, Gap), O = SuOurs(4.5, Gap);
	const double DipU = SuDb(U, 3.3, 3.6) - SuDb(U, 2.4, 2.95), DipO = SuDb(O, 3.3, 3.6) - SuDb(O, 2.4, 2.95);
	std::printf("    shift gap at full pedal: Unity %+.1f dB, ours %+.1f dB\n", DipU, DipO);
	HTS_CHECK(DipU < -0.5 && DipU > -6.0);
	HTS_CHECK_MSG(std::fabs(DipO - DipU) <= 1.5, "ours " + std::to_string(DipO) + " vs Unity " + std::to_string(DipU));
}

HTS_TEST(AudShiftU_The_Unity_Mix_Plays_No_Synthesised_Shift_Clutch_Or_Duck)
{
	HTS_REQUIRE(SuRec());
	// a driver's shift (clutch down, gear, clutch up) in the Unity style: Unity's clip and puff, none of the synthesised shift / clutch cues
	auto Manual = [](double T, SuFrame& S) {
		S.Rpm = 1400.0; S.Throttle = T > 1.0 && T < 1.4 ? 0.0 : 0.5; S.Kmh = 25.0; S.bAuto = false;
		S.Clutch = T > 1.0 && T < 1.4 ? 1.0 : 0.0; S.Gear = T >= 1.2 ? 3 : 2; S.bShifting = T >= 1.2 && T < 1.4; };
	std::vector<SynthParams> Ps;
	SuOurs(2.5, Manual, nullptr, &Ps);
	HTS_REQUIRE(!Ps.empty());
	const SynthParams& A = Ps.front(); const SynthParams& Z = Ps.back();
	HTS_CHECK(Z.Unity.ShiftCount == A.Unity.ShiftCount + 1);
	HTS_CHECK(Z.Unity.PuffCount == A.Unity.PuffCount + 1);
	for (CueKind K : { CueKind::Shift, CueKind::ShiftAuto, CueKind::ClutchDown, CueKind::ClutchUp, CueKind::Puff })
		HTS_CHECK_MSG(Z.Cues.Count[static_cast<int>(K)] == A.Cues.Count[static_cast<int>(K)], std::string(CueName(K)) + " fired in the Unity mix");
	// the synthesiser's own style keeps its cues (no Unity recordings there)
	const EngineProfile& P = SuYak();
	VehicleAudioLogic L(P);
	L.bUnityStyle = false;
	AudioIn In; In.bIgnition = true; In.bParkingBrake = false; In.Rpm = 1400.0; In.SpeedMs = 7.0; In.Gear = 2; In.bAutoBox = false;
	const uint32_t S0 = L.Update(In, 1.0 / 60.0).Synth.Cues.Count[static_cast<int>(CueKind::Shift)];
	In.Gear = 3;
	HTS_CHECK(L.Update(In, 1.0 / 60.0).Synth.Cues.Count[static_cast<int>(CueKind::Shift)] == S0 + 1);
}

HTS_TEST(AudShiftU_Break_No_Clip_A_Storm_Of_Shifts_Odd_Rates)
{
	HTS_REQUIRE(SuRec());
	// the set without the gear recording: the Unity mix still plays (the clip is a one-shot, not a layer), a shift is silent, nothing breaks
	auto NoClip = std::make_shared<UnityRecordings>(*SuRec());
	NoClip->Clip[static_cast<int>(UnityClip::Shift)] = UnityClipData();
	HTS_CHECK(NoClip->Usable());
	for (float Fs : { 8000.f, 22050.f, 44100.f, 192000.f })
		for (int Set = 0; Set < 2; ++Set)
		{
			UnityVoice V(Set == 0 ? std::shared_ptr<const UnityRecordings>(NoClip) : SuRec(), Fs);
			UnityParams Q; Q.LayerGain[0] = 1.f;
			bool bFinite = true; float Peak = 0.f;
			for (int Blk = 0; Blk < 200; ++Blk)
			{
				++Q.ShiftCount; Q.ShiftGain = Blk % 7 == 0 ? std::nanf("") : (Blk % 5 == 0 ? 1e9f : 0.63f);      // a shift every block, hostile gains
				V.Begin(Q, 64);
				for (int I = 0; I < 64; ++I) { float E, F; V.Next(E, F); bFinite = bFinite && std::isfinite(E) && std::isfinite(F); Peak = std::max(Peak, std::fabs(F)); }
			}
			HTS_CHECK(bFinite);
			HTS_CHECK(Peak <= 2.f);      // a gain is clamped to 2 like every one-shot
		}
	// our synth: a shift every frame for 3 s at full load stays under the limiter and finite
	auto Storm = [](double T, SuFrame& S) { S.Rpm = 1500.0 + 300.0 * std::sin(T * 7.0); S.Throttle = 1.0; S.Load = 1.0; S.Kmh = 20.0; S.Gear = 1 + (static_cast<int>(T * 60.0) % 6); S.bShifting = true; };
	const auto O = SuOurs(3.0, Storm);
	float Peak = 0.f; bool bFinite = true;
	for (float X : O) { Peak = std::max(Peak, std::fabs(X)); bFinite = bFinite && std::isfinite(X); }
	HTS_CHECK(bFinite);
	HTS_CHECK(Peak <= 0.9001f);
}
