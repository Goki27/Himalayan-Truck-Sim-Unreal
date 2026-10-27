// The player's truck with its engine body from recordings (Data/Audio/engine_sounds.json "grain_sets", Vehicle/Core/HtsAudGrain.h) through the logic and the synthesiser as the game runs them:
// the checks a listener makes by ear, as numbers. Loudness (BS.1770: idle about -26 LUFS, full load about -14 outside), the firing's body (60-250 Hz, harmonics on rpm / 60 x cylinders / 2),
// no comb (phasing), no zipper when the rpm moves, no click, no clipping, no grain resampled beyond 15 %, the cab muffled and booming at low rpm, the start (crank, catch, idle) and the
// stop (a fade, no cut). --set audio_out=<folder> --set loops_dir=<assets\audio\unity_set> writes the A/B listening files (old: synthesis + pitched loops; new: grains) of the idle, a
// 1500 rpm pull, the redline, the gear shifts and a hill climb, with their numbers. --set audio_data=<folder> reads engine_sounds.json and the grains from there (default Data/Audio).
#include "AudAnalysis.h"
#include "AudQuality.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudGrain.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudOffline.h"
#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float GeFs = 48000.f;

	std::string GeRepo()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		return Cut == std::string::npos ? std::string("D:/HimalayanTruckSim_UE/HimalayanTruckSim") : P.substr(0, Cut);
	}

	std::string GeAudioDir()
	{
		const auto It = HtsTest::G.Settings.find("audio_data");
		return It != HtsTest::G.Settings.end() ? It->second : GeRepo() + "/Data/Audio";
	}

	std::string GeRead(const std::string& Path)
	{
		std::ifstream F(Path, std::ios::binary);
		std::stringstream S; S << F.rdbuf();
		return S.str();
	}

	const EngineSounds& GeSounds()
	{
		static EngineSounds S;
		static bool bDone = false;
		if (!bDone)
		{
			std::string Error;
			if (!ParseEngineSounds(GeRead(GeAudioDir() + "/engine_sounds.json"), S, Error)) std::printf("    engine_sounds.json: %s\n", Error.c_str());
			bDone = true;
		}
		return S;
	}

	/** A player truck's profile with its catalogue spec (idle, governor, gears), and its grains. */
	struct GeTruck { std::string Id; EngineProfile P; std::shared_ptr<GrainSet> Grains; VehicleSpecNumbers Spec; };

	const GeTruck& GeGet(const std::string& VehicleId)
	{
		static std::map<std::string, GeTruck> Cache;
		auto It = Cache.find(VehicleId);
		if (It != Cache.end()) return It->second;
		GeTruck T;
		T.Id = VehicleId;
		const EngineSounds& S = GeSounds();
		const EngineProfile* P = S.ForVehicle(VehicleId);
		std::string Error;
		if (ReadCatalogueSpec(GeRead(GeRepo() + "/Data/Vehicles/catalogue.json"), VehicleId, T.Spec, Error) && P) T.P = ApplySpec(*P, T.Spec);
		else { std::printf("    %s: %s\n", VehicleId.c_str(), Error.c_str()); if (P) T.P = *P; }
		std::string ProfileId;
		for (size_t I = 0; I < S.VehicleIds.size(); ++I) if (S.VehicleIds[I] == VehicleId) ProfileId = S.VehicleProfiles[I];
		if (const GrainSetSpec* G = S.GrainsOf(ProfileId))
			if (!LoadGrainSet(*G, GeAudioDir(), T.Grains, Error)) std::printf("    grains of %s: %s\n", VehicleId.c_str(), Error.c_str());
		return Cache.emplace(VehicleId, std::move(T)).first->second;
	}

	const char* GeTrucks[] = { "heavy_yak", "heavy_markhor", "artic_monal" };

	double GeFiringHz(const EngineProfile& P, double Rpm) { return Rpm / 60.0 * P.Cylinders / 2.0; }

	std::vector<float> GeSlice(const std::vector<float>& St, double From, double To)
	{
		const size_t A = std::min(St.size(), 2 * static_cast<size_t>(From * GeFs)), B = std::min(St.size(), 2 * static_cast<size_t>(To * GeFs));
		return std::vector<float>(St.begin() + static_cast<long>(A), St.begin() + static_cast<long>(B));
	}

	float GePeak(const std::vector<float>& X) { float M = 0.f; for (float V : X) M = std::max(M, std::fabs(V)); return M; }
}

HTS_TEST(AudGrainEngine_Data_The_Player_Trucks_Play_Recorded_Firings)
{
	const EngineSounds& S = GeSounds();
	HTS_REQUIRE(!S.GrainSets.empty());
	for (const GrainSetSpec& G : S.GrainSets)
	{
		std::shared_ptr<GrainSet> Set; std::string Why;
		HTS_CHECK_MSG(LoadGrainSet(G, GeAudioDir(), Set, Why), Why);
		if (!Set) continue;
		HTS_CHECK_EQ(Set->Banks.size(), G.Banks.size());
		for (size_t K = 0; K < Set->Banks.size() && K < G.Banks.size(); ++K)
		{
			HTS_CHECK_MSG(std::fabs(Set->Banks[K].FiringHz / G.Banks[K].FiringHz - 1.0) < 0.03, G.Banks[K].File + " measures " + std::to_string(Set->Banks[K].FiringHz) + " Hz");
			HTS_CHECK_MSG(Set->Banks[K].Epochs.size() >= 100, G.Banks[K].File + ": " + std::to_string(Set->Banks[K].Epochs.size()) + " firings");
		}
		bool bOff = false, bOn = false;
		for (const GrainBankSpec& B : G.Banks) (B.Load < 0.5 ? bOff : bOn) = true;
		HTS_CHECK_MSG(bOff && bOn, G.Id + " needs an off-load and an on-load recording");
	}
	for (const char* Id : GeTrucks)
	{
		const GeTruck& T = GeGet(Id);
		HTS_CHECK_MSG(T.Grains != nullptr, std::string(Id) + " has no grains");
		VehicleSynth Syn(T.P, GeFs, false, T.Grains);
		HTS_CHECK_MSG(Syn.UsesGrains(), Id);
		VehicleSynth Light(T.P, GeFs, true, T.Grains);
		HTS_CHECK_MSG(!Light.UsesGrains(), "a traffic voice stays synthesised");
	}
}

HTS_TEST(AudGrainEngine_Loudness_Idle_About_Minus_26_Full_Load_About_Minus_14)
{
	for (const char* Id : GeTrucks)
	{
		const GeTruck& T = GeGet(Id);
		HTS_REQUIRE(T.Grains);
		const double Idle = AudQ::Lufs(RenderHold(T.P, T.P.IdleRpm, 0.0, 6.0, GeFs, 2, T.Grains), 2, static_cast<size_t>(GeFs));
		const double Full = AudQ::Lufs(RenderHold(T.P, 0.8 * T.P.GovernorRpm, 1.0, 6.0, GeFs, 2, T.Grains), 2, static_cast<size_t>(GeFs));
		std::printf("    %-14s outside: idle %.1f LUFS, full load at %.0f rpm %.1f LUFS\n", Id, Idle, 0.8 * T.P.GovernorRpm, Full);
		// +-3 dB: the trucks differ as engines do (the six idles at 30 firings a second, the V8 at 43, the V10 at 54: K-weighting counts the lower ones less)
		HTS_CHECK_MSG(Idle > -29.0 && Idle < -23.0, std::string(Id) + " idle " + std::to_string(Idle));
		HTS_CHECK_MSG(Full > -17.0 && Full < -11.0, std::string(Id) + " full load " + std::to_string(Full));
		HTS_CHECK_MSG(Full - Idle > 9.0 && Full - Idle < 18.0, std::string(Id) + " idle to full load " + std::to_string(Full - Idle) + " dB");
	}
}

HTS_TEST(AudGrainEngine_The_Body_Of_A_Diesel_Firing_Harmonics_And_Low_End)
{
	for (const char* Id : GeTrucks)
	{
		const GeTruck& T = GeGet(Id);
		HTS_REQUIRE(T.Grains);
		const double Rpm = std::min(1500.0, 0.75 * T.P.GovernorRpm);
		const std::vector<float> M = AudQ::Mono(GeSlice(RenderHold(T.P, Rpm, 1.0, 4.0, GeFs, 2, T.Grains), 1.0, 4.0));
		const double F = GeFiringHz(T.P, Rpm);
		const auto Sp = AudTest::Spectrum(M, 0, 131072);
		// the on-load recording itself scores 0.41 (combustion noise between the lines): the render must sit on its firing frequency, and clearly not on one 13 % away
		const double Share = AudTest::HarmonicShare(Sp, GeFs, 131072, F, 1000.0, 0.04);
		const double Off = AudTest::HarmonicShare(Sp, GeFs, 131072, 1.13 * F, 1000.0, 0.04);
		const double Low = AudQ::BandShare(M, GeFs, 60.0, 250.0);
		const double Peak = AudTest::PeakHz(Sp, GeFs, 131072, 0.6 * F, 2.4 * F);
		std::printf("    %-14s %4.0f rpm: firing %.1f Hz, strongest %.1f Hz, harmonic share %.2f (13 %% off %.2f), 60-250 Hz %.2f\n", Id, Rpm, F, Peak, Share, Off, Low);
		HTS_CHECK_MSG(Share > 0.25 && Share > 1.5 * Off, std::string(Id) + " harmonics off the firing frequency: " + std::to_string(Share) + " vs " + std::to_string(Off));
		HTS_CHECK_MSG(Low > 0.3, std::string(Id) + " no body: " + std::to_string(Low));
		const double K = Peak / F;
		HTS_CHECK_MSG(std::fabs(K - std::round(K)) < 0.06, std::string(Id) + " strongest low line " + std::to_string(Peak) + " Hz is not a firing harmonic");
	}
}

HTS_TEST(AudGrainEngine_No_Comb_No_Click_No_Clip_No_Grain_Pitched_Beyond_15_Percent)
{
	for (const char* Id : GeTrucks)
	{
		const GeTruck& T = GeGet(Id);
		HTS_REQUIRE(T.Grains);
		for (const auto& [Rpm, Load] : std::vector<std::pair<double, double>>{ { T.P.IdleRpm, 0.0 }, { 1200.0, 1.0 }, { T.P.GovernorRpm, 1.0 }, { 0.7 * T.P.GovernorRpm, 0.0 } })
			for (int View : { 1, 2 })
			{
				const std::vector<float> St = GeSlice(RenderHold(T.P, Rpm, Load, 3.0, GeFs, View, T.Grains), 0.5, 3.0);
				const std::vector<float> M = AudQ::Mono(St);
				const double Comb = AudQ::CombScore(M, GeFs, GeFiringHz(T.P, Rpm));
				const double Step = AudQ::WorstStepOverRms(M, GeFs);
				const std::string What = std::string(Id) + " " + std::to_string(static_cast<int>(Rpm)) + " rpm load " + std::to_string(Load) + " view " + std::to_string(View);
				HTS_CHECK_MSG(Comb < 8.0, What + ": comb " + std::to_string(Comb));
				HTS_CHECK_MSG(Step < 3.0, What + ": click " + std::to_string(Step));
				HTS_CHECK_MSG(GePeak(St) < 0.9f, What + ": peak " + std::to_string(GePeak(St)));
				if (HtsTest::G.bVerbose) std::printf("    %s: comb %.2f click %.2f peak %.2f\n", What.c_str(), Comb, Step, GePeak(St));
			}
		// the whole drive: the synthesiser's own peak before its limiter, and the grains' resampling
		VehicleAudioLogic L(T.P);
		VehicleSynth S(T.P, GeFs, false, T.Grains);
		L.RecordedMix = 0.0;
		std::vector<float> Buf(800 * 2);
		const int Frames = 60 * 12;
		for (int F = 0; F < Frames; ++F)
		{
			AudioIn In; In.bIgnition = true; In.bParkingBrake = false; In.View = F < 360 ? 2 : 1; In.Gear = 2; In.SpeedMs = 8.0;
			In.Throttle = (F / 90) % 2 ? 1.0 : 0.0;
			In.Rpm = T.P.IdleRpm + (T.P.GovernorRpm - T.P.IdleRpm) * (0.5 + 0.5 * std::sin(F / 37.0));
			S.Render(Buf.data(), 800, L.Update(In, 1.0 / 60.0).Synth);
		}
		HTS_CHECK_MSG(S.GrainPitchDev() <= GrainEngine::MaxPitchDev + 1e-9, std::string(Id) + " grain resampled by " + std::to_string(S.GrainPitchDev()));
		const double Busy = static_cast<double>(S.LimitedFrames()) / (Frames * 800.0);
		if (HtsTest::G.bVerbose) std::printf("    %s: the limiter took more than 1 dB on %.3f %% of the drive\n", Id, 100.0 * Busy);
		HTS_CHECK_MSG(Busy < 0.005, std::string(Id) + " the mix is too hot: the limiter works on " + std::to_string(100.0 * Busy) + " % of it");
	}
}

HTS_TEST(AudGrainEngine_No_Zipper_When_The_Rpm_Moves)
{
	// a fast rev, the rpm stepping at the game's 60 frames a second: no burst of highs over a steady hold's (a stepped gain or pitch zips at the frame rate)
	const GeTruck& T = GeGet("heavy_yak");
	HTS_REQUIRE(T.Grains);
	VehicleAudioLogic L(T.P);
	VehicleSynth S(T.P, GeFs, false, T.Grains);
	L.RecordedMix = 0.0;
	std::vector<float> Out, Buf(800 * 2);
	for (int F = 0; F < 60 * 6; ++F)
	{
		AudioIn In; In.bIgnition = true; In.bParkingBrake = false; In.View = 2;
		const double T01 = std::fmod(F / 60.0, 2.0) / 2.0;
		In.Rpm = T.P.IdleRpm + (T.P.GovernorRpm - T.P.IdleRpm) * (T01 < 0.5 ? 2.0 * T01 : 2.0 - 2.0 * T01);
		In.Throttle = T01 < 0.5 ? 1.0 : 0.0;
		S.Render(Buf.data(), 800, L.Update(In, 1.0 / 60.0).Synth);
		Out.insert(Out.end(), Buf.begin(), Buf.end());
	}
	const std::vector<float> Rev = AudQ::Mono(GeSlice(Out, 1.0, 6.0));
	const std::vector<float> Hold = AudQ::Mono(GeSlice(RenderHold(T.P, 0.5 * (T.P.IdleRpm + T.P.GovernorRpm), 1.0, 4.0, GeFs, 2, T.Grains), 1.0, 4.0));
	const double RevHi = AudQ::HighDb(Rev, GeFs, 8000.0) - 10.0 * std::log10(std::max(1e-30, AudTest::Rms(Rev, 0, Rev.size()) * AudTest::Rms(Rev, 0, Rev.size())));
	const double HoldHi = AudQ::HighDb(Hold, GeFs, 8000.0) - 10.0 * std::log10(std::max(1e-30, AudTest::Rms(Hold, 0, Hold.size()) * AudTest::Rms(Hold, 0, Hold.size())));
	const double Step = AudQ::WorstStepOverRms(Rev, GeFs);
	std::printf("    rev: highs above 8 kHz %.1f dB under the level (steady %.1f), worst step %.2f x rms\n", -RevHi, -HoldHi, Step);
	HTS_CHECK_MSG(RevHi < HoldHi + 3.0, "zipper: " + std::to_string(RevHi) + " vs " + std::to_string(HoldHi));
	HTS_CHECK_MSG(Step < 3.0, "click in the rev: " + std::to_string(Step));
}

HTS_TEST(AudGrainEngine_Inside_The_Cab_Muffled_And_Booming_Low)
{
	for (const char* Id : GeTrucks)
	{
		const GeTruck& T = GeGet(Id);
		HTS_REQUIRE(T.Grains);
		const std::vector<float> Out = AudQ::Mono(GeSlice(RenderHold(T.P, 1500.0, 1.0, 3.0, GeFs, 2, T.Grains), 1.0, 3.0));
		const std::vector<float> In = AudQ::Mono(GeSlice(RenderHold(T.P, 1500.0, 1.0, 3.0, GeFs, 1, T.Grains), 1.0, 3.0));
		const double TiltOut = AudQ::BandShare(Out, GeFs, 2000.0, 16000.0), TiltIn = AudQ::BandShare(In, GeFs, 2000.0, 16000.0);
		std::printf("    %-14s above 2 kHz: outside %.1f dB, cab %.1f dB of the energy\n", Id, AudTest::Db(std::sqrt(TiltOut)), AudTest::Db(std::sqrt(TiltIn)));
		HTS_CHECK_MSG(TiltIn < TiltOut * 0.1, std::string(Id) + ": the cab must take 10 dB more of the highs off");
		const std::vector<float> IdleIn = AudQ::Mono(GeSlice(RenderHold(T.P, T.P.IdleRpm, 0.0, 3.0, GeFs, 1, T.Grains), 1.0, 3.0));
		HTS_CHECK_MSG(AudQ::BandShare(IdleIn, GeFs, 20.0, 250.0) > 0.6, std::string(Id) + ": the idle in the cab is a low boom");
	}
}

HTS_TEST(AudGrainEngine_Starts_With_Crank_Catch_Idle_And_Fades_At_Key_Off)
{
	const GeTruck& T = GeGet("heavy_yak");
	HTS_REQUIRE(T.Grains);
	// RenderDrive: key on at 1 s, the starter 1.0-2.4 s (cranking, catch at 2 s), idle, ... key off at 44 s
	const std::vector<float> D = RenderDrive(T.P, GeFs, T.Grains);
	auto Db = [&](double A, double B) { const std::vector<float> X = AudQ::Mono(GeSlice(D, A, B)); return AudTest::Db(AudTest::Rms(X, 0, X.size())); };
	const double Silent = Db(0.2, 0.9), Crank = Db(1.2, 1.9), Idle = Db(3.0, 4.0);
	std::printf("    key on %.1f dB, cranking %.1f dB, idle %.1f dB\n", Silent, Crank, Idle);
	HTS_CHECK_MSG(Silent < -70.0, std::to_string(Silent));
	HTS_CHECK_MSG(Crank > -45.0 && Crank < Idle, "the starter is heard and quieter than the running engine");
	HTS_CHECK_MSG(AudQ::WorstStepOverRms(AudQ::Mono(GeSlice(D, 1.0, 4.0)), GeFs) < 4.0, "the catch clicks");
	// key off at 44 s (the drive drops its rpm to 0 in about 0.3 s, faster than any flywheel): the sound still runs down, in 300 ms steps never more than 12 dB at once while it is
	// audible, and is silent 2 s after the key. 300 ms windows: the lumpy idle of the recording swings 9 dB from one 50 ms to the next by itself, a cut is 20 dB and more at once
	const double Before = Db(43.6, 44.0);
	double Prev = Before;
	bool bCut = false;
	for (double A = 44.0; A < 46.4; A += 0.3) { const double V = Db(A, A + 0.3); if (HtsTest::G.bVerbose) std::printf("    %.1f s %.1f dB\n", A, V); if (V < Prev - 12.0 && Prev > Before - 40.0) bCut = true; Prev = V; }
	HTS_CHECK_MSG(!bCut, "the engine is cut, not faded");
	HTS_CHECK_MSG(Db(44.3, 44.6) > Before - 18.0, "gone at once: " + std::to_string(Db(44.3, 44.6)) + " dB after " + std::to_string(Before));
	HTS_CHECK_MSG(Db(45.9, 46.0) < Idle - 30.0, "still sounding 2 s after the key: " + std::to_string(Db(45.9, 46.0)));
}

HTS_TEST(AudGrainEngine_Bad_Grain_Data_Falls_Back_To_The_Synthesiser)
{
	// a set whose file is not there: refused as a whole; the synthesiser then plays its own engine
	GrainSetSpec Missing{ "missing", { GrainBankSpec{ "grains/not_here.wav", 42.0, 0.0 } } };
	std::shared_ptr<GrainSet> Set; std::string Why;
	HTS_CHECK(!LoadGrainSet(Missing, GeAudioDir(), Set, Why) && !Set && !Why.empty());
	const GeTruck& T = GeGet("heavy_yak");
	VehicleSynth S(T.P, GeFs, false, Set);
	HTS_CHECK(!S.UsesGrains());
	const std::vector<float> X = RenderHold(T.P, 1200.0, 1.0, 1.0, GeFs, 2, Set);
	HTS_CHECK(AudTest::Rms(X, 0, X.size()) > 0.01);
	// broken files where the data says a recording is: cut short, 24-bit, not a WAV at all, empty. Refused, nothing read past the end (ASan run)
	{
		namespace fs = std::filesystem;
		const fs::path Dir = fs::temp_directory_path() / "hts_grain_bad";
		fs::create_directories(Dir / "grains");
		std::vector<float> Good(48000 * 3);
		for (size_t I = 0; I < Good.size(); ++I) Good[I] = static_cast<float>(0.3 * std::sin(I * 0.02) * (std::fmod(I / 1142.86, 1.0) < 0.2 ? 1.0 : 0.1));
		HTS_REQUIRE(WriteWav16((Dir / "grains" / "good.wav").string(), Good, 48000, 1));
		const std::string Bytes = GeRead((Dir / "grains" / "good.wav").string());
		auto Put = [&](const char* Name, const std::string& B) { std::ofstream F(Dir / "grains" / Name, std::ios::binary); F << B; };
		Put("short.wav", Bytes.substr(0, 60));
		std::string B24 = Bytes; B24[34] = 24; Put("bits24.wav", B24);                      // bits per sample 24
		std::string Big = Bytes; Big[40] = '\xff'; Big[41] = '\xff'; Big[42] = '\xff'; Big[43] = '\x7f'; Put("lies.wav", Big);   // a data chunk far longer than the file
		Put("text.wav", "this is not a recording");
		Put("empty.wav", "");
		for (const char* Name : { "short.wav", "bits24.wav", "lies.wav", "text.wav", "empty.wav" })
		{
			const GrainSetSpec Bad{ "bad", { GrainBankSpec{ std::string("grains/") + Name, 42.0, 0.0 } } };
			std::shared_ptr<GrainSet> Got; std::string W;
			HTS_CHECK_MSG(!LoadGrainSet(Bad, Dir.string(), Got, W) && !Got, std::string(Name) + " was taken");
		}
		const GrainSetSpec Ok{ "ok", { GrainBankSpec{ "grains/good.wav", 42.0, 0.0 } } };
		std::shared_ptr<GrainSet> Got; std::string W;
		HTS_CHECK_MSG(LoadGrainSet(Ok, Dir.string(), Got, W), "the control file: " + W);
		std::error_code Ec;
		fs::remove_all(Dir, Ec);
	}
	// the data itself: paths that leave Data/Audio, odd names, numbers out of range, a profile naming a set that is not there
	auto Refused = [](const std::string& Sets, const std::string& Grains = "heavy") {
		const std::string J = "{\"default\":\"p\",\"grain_sets\":" + Sets + ",\"profiles\":[{\"id\":\"p\",\"grains\":\"" + Grains + "\"}]}";
		EngineSounds S; std::string E;
		return !ParseEngineSounds(J, S, E) && !E.empty();
	};
	auto Set1 = [](const std::string& Bank) { return "[{\"id\":\"heavy\",\"banks\":[" + Bank + "]}]"; };
	HTS_CHECK(Refused(Set1("{\"file\":\"../secret.wav\",\"firing_hz\":42,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"/etc/a.wav\",\"firing_hz\":42,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"C:/a.wav\",\"firing_hz\":42,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains\\\\a.wav\",\"firing_hz\":42,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains/a.mp3\",\"firing_hz\":42,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains/A.wav\",\"firing_hz\":42,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains/a.wav\",\"firing_hz\":0,\"load\":0}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains/a.wav\",\"firing_hz\":42,\"load\":2}")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains/a.wav\",\"firing_hz\":42,\"load\":0,\"gain\":3}")));
	HTS_CHECK(Refused(Set1("")));
	HTS_CHECK(Refused(Set1("{\"file\":\"grains/a.wav\",\"firing_hz\":42,\"load\":0}"), "nothing"));
	HTS_CHECK(Refused("[{\"id\":\"heavy\",\"banks\":[{\"file\":\"grains/a.wav\",\"firing_hz\":42,\"load\":0}]},{\"id\":\"heavy\",\"banks\":[{\"file\":\"grains/a.wav\",\"firing_hz\":42,\"load\":0}]}]"));
	EngineSounds Ok; std::string E;
	HTS_CHECK_MSG(ParseEngineSounds("{\"default\":\"p\",\"grain_sets\":" + Set1("{\"file\":\"grains/a-1.wav\",\"firing_hz\":42,\"load\":0}") + ",\"profiles\":[{\"id\":\"p\",\"grains\":\"heavy\"}]}", Ok, E), E);
	HTS_CHECK(Ok.GrainsOf("p") && Ok.GrainsOf("p")->Banks.size() == 1 && !Ok.GrainsOf("q"));
}

HTS_TEST(AudGrainEngine_Cost_Per_Second_Of_Audio_And_At_Load)
{
	// the audio thread: the full truck with grains against the synthesiser alone (same params, the dearest mix); the game thread: cutting the set when a truck loads
	const GeTruck& T = GeGet("heavy_markhor");
	HTS_REQUIRE(T.Grains);
	SynthParams Q;
	Q.Rpm = 2200.f; Q.Fire = 1.f; Q.Fuel = 0.6f; Q.EngineGain = 1.f; Q.Master = 1.f; Q.DistanceGain = 1.f;
	for (float& G : Q.Tyre) G = 0.3f;
	Q.TyreHz = 600.f; Q.Wind = 0.4f; Q.WindHz = 900.f; Q.Rain = 0.4f; Q.Rattle = 0.3f; Q.Boost = 0.7f; Q.Interior = 0.5f;
	auto Cost = [&](std::shared_ptr<const GrainSet> G) {
		VehicleSynth S(T.P, GeFs, false, G);
		std::vector<float> Buf(2 * 512);
		double Best = 1e9;
		for (int Rep = 0; Rep < 3; ++Rep)
		{
			const auto T0 = std::chrono::steady_clock::now();
			for (int I = 0; I < 94; ++I) S.Render(Buf.data(), 512, Q);
			Best = std::min(Best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count());
		}
		return Best;
	};
	const double With = Cost(T.Grains), Without = Cost(nullptr);
	const auto T0 = std::chrono::steady_clock::now();
	std::shared_ptr<GrainSet> Fresh; std::string Why;
	HTS_REQUIRE(LoadGrainSet(*GeSounds().GrainsOf("diesel_v10_aircooled_a"), GeAudioDir(), Fresh, Why));
	const double LoadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
	std::printf("    a V10 at 2200 rpm: %.2f ms of CPU per second of audio with grains, %.2f without; reading and cutting the set %.0f ms\n", With, Without, LoadMs);
#if !defined(__SANITIZE_ADDRESS__)
	HTS_CHECK_MSG(With < 60.0, "under 6 % of a core");
	HTS_CHECK_MSG(LoadMs < 1000.0, "the cut holds the truck's loading " + std::to_string(LoadMs) + " ms");      // 0.28 s alone, 0.43 s while the whole suite runs: once per set when a truck loads
#endif
}

HTS_TEST(AudGrainEngine_AB_Listening_Files)
{
	const auto Out = HtsTest::G.Settings.find("audio_out");
	const auto Dir = HtsTest::G.Settings.find("loops_dir");
	if (Out == HtsTest::G.Settings.end() || Dir == HtsTest::G.Settings.end()) return;
	OfflineRecordings Rec;
	const char* LoopNames[4] = { "EngineIdle_Loop.wav", "EngineMid_Loop.wav", "EngineRun_Loop.wav", "EngineLoad_Loop.wav" };
	for (int I = 0; I < 4; ++I) ReadWavMono(Dir->second + "/" + LoopNames[I], Rec.Loop[I].Mono, Rec.Loop[I].SampleRate);
	ReadWavMono(Dir->second + "/Starter_PV3S_Loop.wav", Rec.StarterLoop.Mono, Rec.StarterLoop.SampleRate);
	ReadWavMono(Dir->second + "/AirPuff.wav", Rec.Puff.Mono, Rec.Puff.SampleRate);
	ReadWavMono(Dir->second + "/AirRelease.wav", Rec.Release.Mono, Rec.Release.SampleRate);
	ReadWavMono(Dir->second + "/ReverseBeeper_Loop.wav", Rec.Beeper.Mono, Rec.Beeper.SampleRate);
	ReadWavMono(Dir->second + "/Horn_Truck.wav", Rec.Horn.Mono, Rec.Horn.SampleRate);
	ReadWavMono(Dir->second + "/raw/gear_shift_qubodup_157451.wav", Rec.Click.Mono, Rec.Click.SampleRate);
	const GeTruck& T = GeGet("heavy_yak");
	HTS_REQUIRE(T.Grains);
	// old: the synthesiser and the four pitched loops at 0.35 (as the game played until now); new: the recorded firings
	const std::vector<float> OldDrive = RenderHighlight(T.P, GeFs, &Rec, HighlightScript::Yak, nullptr, &T.Spec);
	const std::vector<float> NewDrive = RenderHighlight(T.P, GeFs, &Rec, HighlightScript::Yak, nullptr, &T.Spec, T.Grains);
	struct Clip { const char* Name; std::vector<float> Old, New; double FiringRpm; };
	const double Gov = T.P.GovernorRpm;
	auto HoldOld = [&](double Rpm, double Load, double S, int View) { VehicleAudioLogic L(T.P); return RenderHold(T.P, Rpm, Load, S, GeFs, View); };
	std::vector<Clip> Clips;
	Clips.push_back({ "idle", HoldOld(T.P.IdleRpm, 0.0, 10.0, 2), RenderHold(T.P, T.P.IdleRpm, 0.0, 10.0, GeFs, 2, T.Grains), T.P.IdleRpm });
	Clips.push_back({ "pull_1500", HoldOld(1500.0, 1.0, 8.0, 2), RenderHold(T.P, 1500.0, 1.0, 8.0, GeFs, 2, T.Grains), 1500.0 });
	Clips.push_back({ "redline", HoldOld(Gov, 1.0, 6.0, 2), RenderHold(T.P, Gov, 1.0, 6.0, GeFs, 2, T.Grains), Gov });
	Clips.push_back({ "gear_shifts", GeSlice(OldDrive, 8.0, 27.0), GeSlice(NewDrive, 8.0, 27.0), 1500.0 });
	Clips.push_back({ "hill_climb_cab", GeSlice(OldDrive, 33.0, 43.0), GeSlice(NewDrive, 33.0, 43.0), 1300.0 });
	Clips.push_back({ "start_and_drive", OldDrive, NewDrive, 1500.0 });
	std::printf("    %-16s %-4s %7s %6s %6s %7s %6s %6s\n", "clip", "", "LUFS", "comb", "click", "60-250", ">2kHz", "peak");
	for (const Clip& C : Clips)
		for (int K = 0; K < 2; ++K)
		{
			const std::vector<float>& St = K ? C.New : C.Old;
			const std::vector<float> M = AudQ::Mono(St);
			std::printf("    %-16s %-4s %7.1f %6.2f %6.2f %7.2f %6.2f %6.2f\n", C.Name, K ? "new" : "old", AudQ::Lufs(St, 2), AudQ::CombScore(M, GeFs, GeFiringHz(T.P, C.FiringRpm)),
				AudQ::WorstStepOverRms(M, GeFs), AudQ::BandShare(M, GeFs, 60.0, 250.0), AudQ::BandShare(M, GeFs, 2000.0, 20000.0), GePeak(St));
			WriteWav16(Out->second + "/" + C.Name + (K ? "_B_new.wav" : "_A_old.wav"), St, static_cast<int>(GeFs), 2);
		}
}
