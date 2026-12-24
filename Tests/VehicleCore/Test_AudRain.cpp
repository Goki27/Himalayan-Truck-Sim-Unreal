// Tests of the recorded rain and storm sound (Vehicle/Core/HtsAudRain.h): the sourced numbers, the WAV reader and the bank, the game-thread logic (levels, cab, wipers, splashes,
// pass-bys, thunder), the audio-thread voice, the break cases (missing files, no rain, 400 -> 0 mm/h, pause, view switch) and, with the real files, an offline render of a storm.
#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "AudQuality.h"
#include "Vehicle/Core/HtsAudRain.h"
#include "Vehicle/Core/HtsAudWav.h"

using namespace HtsAud;
using namespace HtsAud::RainPhys;

namespace
{
	/** A 16-bit PCM WAV in memory: white noise at Rms (or a click at PeakAt s when Rms is 0). */
	std::vector<uint8_t> RtWav(double Seconds, int Channels, int Rate = 48000, double Rms = 0.1, double PeakAt = -1.0, int Bits = 16)
	{
		const size_t Frames = static_cast<size_t>(Seconds * Rate);
		std::vector<uint8_t> B;
		auto P32 = [&](uint32_t V) { for (int I = 0; I < 4; ++I) B.push_back(uint8_t(V >> (8 * I))); };
		auto P16 = [&](uint32_t V) { B.push_back(uint8_t(V)); B.push_back(uint8_t(V >> 8)); };
		const uint32_t Data = static_cast<uint32_t>(Frames * size_t(Channels) * 2);
		B.insert(B.end(), { 'R', 'I', 'F', 'F' }); P32(36 + Data); B.insert(B.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' }); P32(16); P16(1); P16(uint32_t(Channels)); P32(uint32_t(Rate));
		P32(uint32_t(Rate * Channels * 2)); P16(uint32_t(Channels * 2)); P16(uint32_t(Bits)); B.insert(B.end(), { 'd', 'a', 't', 'a' }); P32(Data);
		std::mt19937 Rng(1234u + uint32_t(Frames));
		std::normal_distribution<double> N(0.0, Rms > 0 ? Rms : 1e-9);
		for (size_t F = 0; F < Frames; ++F)
			for (int C = 0; C < Channels; ++C)
			{
				double V = Rms > 0 ? N(Rng) : 0.0;
				const double T = double(F) / Rate;
				if (PeakAt >= 0 && std::fabs(T - PeakAt) < 0.02) V += 0.8 * std::sin(2 * 3.14159 * 200 * T);
				P16(uint32_t(uint16_t(int16_t(std::lround(std::clamp(V, -1.0, 1.0) * 32767)))));
			}
		return B;
	}

	/** A bank of synthetic clips (every file, or all but the ones named in Missing). Pass-bys and thunders carry a loud moment at 2 s / 0.5 s. */
	RainFileReader RtReader(std::vector<std::string> Missing = {})
	{
		return [Missing](const std::string& File, std::vector<uint8_t>& Bytes)
		{
			if (std::find(Missing.begin(), Missing.end(), File) != Missing.end()) return false;
			if (File.rfind("wet_pass", 0) == 0) Bytes = RtWav(5.0, 2, 48000, 0.01, 2.0);
			else if (File.rfind("thunder", 0) == 0) Bytes = RtWav(4.0, 2, 48000, 0.01, 0.5);
			else if (File.rfind("wiper", 0) == 0) Bytes = RtWav(1.51, 2, 48000, 0.05);
			else if (File == "puddle_splash.wav") Bytes = RtWav(1.0, 2, 48000, 0.05);
			else Bytes = RtWav(3.0, File == "rain_windscreen.wav" ? 1 : 2, 48000, 0.1);
			return true;
		};
	}

	std::shared_ptr<const RainBank> RtBank()
	{
		static std::shared_ptr<RainBank> B;
		if (!B) { std::string Why; LoadRainBank(RtReader(), B, Why); }
		return B;
	}

	double RtDb(double G) { return 20.0 * std::log10(std::max(G, 1e-12)); }

	RainIn RtIn(double MmH, double Interior = 0.0, double Speed = 0.0)
	{
		RainIn In;
		In.Dt = 1.0 / 60.0; In.RainMmH = MmH; In.Wetness = MmH > 0 ? 1.0 : 0.0; In.Puddle = MmH > 10 ? 0.6 : 0.0; In.Interior01 = Interior; In.SpeedMs = Speed;
		return In;
	}

	const RainParams& RtSettle(RainLogic& L, const RainIn& In, double Seconds = 8.0)
	{
		for (double T = 0; T < Seconds; T += In.Dt) L.Update(In);
		return L.Out();
	}

	/** The voice's level (dB of the stereo mean square) over Seconds with P held. */
	double RtRenderDb(RainVoice& V, const RainParams& P, double Seconds, float Fs = 48000.f)
	{
		const int Block = 512;
		std::vector<float> Buf(Block * 2);
		double Sq = 0; size_t N = 0;
		for (int I = 0; I < int(Seconds * Fs / Block); ++I)
		{
			V.Render(Buf.data(), Block, P);
			for (float S : Buf) { Sq += double(S) * S; ++N; }
		}
		return 10 * std::log10(Sq / double(std::max<size_t>(N, 1)) + 1e-30);
	}

	std::string RtRainDir()
	{
		auto It = HtsTest::G.Settings.find("rain_dir");
		if (It != HtsTest::G.Settings.end()) return It->second;
		std::string F = __FILE__;                                     // Tests/VehicleCore/Test_AudRain.cpp -> Data/AudioWeather
		const size_t P = F.find_last_of("/\\");
		return F.substr(0, P) + "/../../Data/AudioWeather";
	}

	RainFileReader RtDiskReader(const std::string& Dir)
	{
		return [Dir](const std::string& File, std::vector<uint8_t>& Bytes)
		{
			std::FILE* F = HtsAud::OpenFile(Dir + "/" + File, "rb");
			if (!F) return false;
			uint8_t Buf[65536]; size_t N;
			Bytes.clear();
			while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Bytes.insert(Bytes.end(), Buf, Buf + N);
			std::fclose(F);
			return true;
		};
	}
}

// ------------------------------------------------------------------------------------------------ the sourced numbers

HTS_TEST(Rain_Phys_ClassesAreTheWmoOnes)
{
	HTS_CHECK(ClassOf(0.0) == RainClass::None);
	HTS_CHECK(ClassOf(-3.0) == RainClass::None);
	HTS_CHECK(ClassOf(std::nan("")) == RainClass::None);
	HTS_CHECK(ClassOf(0.2) == RainClass::Light);
	HTS_CHECK(ClassOf(2.49) == RainClass::Light);
	HTS_CHECK(ClassOf(2.5) == RainClass::Moderate);
	HTS_CHECK(ClassOf(9.99) == RainClass::Moderate);
	HTS_CHECK(ClassOf(10.0) == RainClass::Heavy);
	HTS_CHECK(ClassOf(50.0) == RainClass::Heavy);
	HTS_CHECK(ClassOf(50.1) == RainClass::Violent);
}

HTS_TEST(Rain_Phys_EnergyFollowsBrownFoster)
{
	HTS_CHECK_NEAR(UnitEnergyMJ(0.0), 0.29 * 0.28, 1e-9);
	HTS_CHECK_NEAR(UnitEnergyMJ(10.0), 0.29 * (1 - 0.72 * std::exp(-0.5)), 1e-9);
	HTS_CHECK(UnitEnergyMJ(400.0) < 0.29 + 1e-12);
	HTS_CHECK_NEAR(EnergyFluxDb(50.0, 50.0), 0.0, 1e-9);
	// 1 mm/h: 1 x 0.0914 against 50 x 0.2729 -> -21.7 dB
	HTS_CHECK_NEAR(EnergyFluxDb(1.0, 50.0), 10 * std::log10(1.0 * UnitEnergyMJ(1.0) / (50.0 * UnitEnergyMJ(50.0))), 1e-9);
	HTS_CHECK(EnergyFluxDb(1.0, 50.0) < -21.0 && EnergyFluxDb(1.0, 50.0) > -22.5);
	HTS_CHECK_EQ(EnergyFluxDb(0.0, 50.0), -120.0);
	HTS_CHECK_EQ(EnergyFluxDb(std::nan(""), 50.0), -120.0);
	HTS_CHECK_NEAR(EnergyFluxDb(400.0, 50.0), 6.0, 1e-9);            // the design cap
	double Prev = -1e9;
	for (double R = 0.1; R <= 400.0; R *= 1.1) { HTS_REQUIRE(EnergyFluxDb(R, 50.0) >= Prev - 1e-12); Prev = EnergyFluxDb(R, 50.0); }
}

HTS_TEST(Rain_Phys_SoundAndAirAreTheTextbookOnes)
{
	HTS_CHECK_NEAR(SoundSpeedMs(0.0), 331.3, 1e-9);
	HTS_CHECK_NEAR(SoundSpeedMs(20.0), 343.2, 0.1);
	HTS_CHECK(SoundSpeedMs(-30.0) < SoundSpeedMs(30.0));
	HTS_CHECK(std::isfinite(SoundSpeedMs(std::nan(""))) && SoundSpeedMs(-400.0) > 200.0);
	// ISO 9613-2 table 2, 20 C 70 %
	const double Hz[8] = { 63, 125, 250, 500, 1000, 2000, 4000, 8000 }, A[8] = { 0.1, 0.3, 1.1, 2.8, 5.0, 9.0, 22.9, 76.6 };
	for (int I = 0; I < 8; ++I) HTS_CHECK_NEAR(AirAbsorptionDbPerKm(Hz[I]), A[I], 1e-6);
	double Prev = 0;
	for (double F = 20; F < 20000; F *= 1.05) { HTS_REQUIRE(AirAbsorptionDbPerKm(F) >= Prev - 1e-12); Prev = AirAbsorptionDbPerKm(F); }
	// the crack limit is the 30 dB loss of the 4 kHz band
	HTS_CHECK_NEAR(CrackMaxM, 30.0 / 22.9 * 1000.0, 15.0);
	HTS_CHECK_NEAR(ThunderSpreadDb(2000.0, 1000.0), -20 * std::log10(2.0), 1e-9);
	HTS_CHECK_NEAR(ThunderSpreadDb(10.0, 1000.0), 6.0, 1e-9);
	HTS_CHECK(ThunderCornerHz(500.0, 1000.0) >= 19999.0);                              // nearer than the recording: no extra air
	HTS_CHECK(ThunderCornerHz(3000.0, 1000.0) < ThunderCornerHz(1500.0, 1000.0));
	// 6 dB over 9 km of extra air -> 0.67 dB/km: between 125 and 250 Hz
	HTS_CHECK(ThunderCornerHz(10000.0, 1000.0) > 125.0 && ThunderCornerHz(10000.0, 1000.0) < 250.0);
	HTS_CHECK(std::isfinite(ThunderCornerHz(std::nan(""), 1000.0)) && std::isfinite(ThunderSpreadDb(-5.0, 1000.0)));
}

HTS_TEST(Rain_Phys_WipersMeetFmvss104)
{
	const double Lo = WiperCyclesPerMin(WiperMode::Low, 5.0), Hi = WiperCyclesPerMin(WiperMode::High, 5.0);
	HTS_CHECK(Lo >= 20.0 && Hi >= 45.0 && Hi - Lo >= 15.0);
	HTS_CHECK_EQ(WiperCyclesPerMin(WiperMode::Off, 30.0), 0.0);
	HTS_CHECK_EQ(WiperCyclesPerMin(WiperMode::Auto, 0.0), 0.0);
	HTS_CHECK_NEAR(WiperCyclesPerMin(WiperMode::Auto, 1.0), WiperCyclesPerMin(WiperMode::Intermittent, 1.0), 1e-9);
	HTS_CHECK_NEAR(WiperCyclesPerMin(WiperMode::Auto, 5.0), Lo, 1e-9);
	HTS_CHECK_NEAR(WiperCyclesPerMin(WiperMode::Auto, 30.0), Hi, 1e-9);
	HTS_CHECK(WiperCyclesPerMin(WiperMode::Intermittent, 0.0) > 0.0 && WiperCyclesPerMin(WiperMode::Intermittent, 0.0) < Lo);   // switched on by hand, it wipes a dry screen
	HTS_CHECK_NEAR(WiperRecordedCpm, 39.7, 0.1);
}

HTS_TEST(Rain_Phys_WindscreenCatchesMoreRainAtSpeed)
{
	HTS_CHECK(WindscreenPowerRatio(0.0) < 1.0 && WindscreenPowerRatio(0.0) > 0.1);
	HTS_CHECK(WindscreenPowerRatio(5.0) > WindscreenPowerRatio(0.0));
	HTS_CHECK(WindscreenPowerRatio(15.0) > WindscreenPowerRatio(5.0));
	// 15 m/s: 15 (15^2 + 6.49^2) / 6.49^3 = 14.6 -> under the +12 dB cap
	HTS_CHECK_NEAR(WindscreenPowerRatio(15.0), 15.0 * (225.0 + DropSpeedMs * DropSpeedMs) / (DropSpeedMs * DropSpeedMs * DropSpeedMs), 1e-6);
	HTS_CHECK_NEAR(10 * std::log10(WindscreenPowerRatio(40.0)), 12.0, 1e-9);
	HTS_CHECK_NEAR(WindscreenPowerRatio(-15.0), WindscreenPowerRatio(15.0), 1e-12);   // reversing into the rain
	HTS_CHECK(std::isfinite(WindscreenPowerRatio(std::nan(""))));
	// mass law: 5 mm glass (12.5 kg/m2) at 1 kHz = 34.9 dB
	HTS_CHECK_NEAR(MassLawTlDb(12.5, 1000.0), 20 * std::log10(12500.0) - 47.0, 1e-9);
}

HTS_TEST(Rain_Phys_ClosestApproach)
{
	// 100 m ahead, 3 m to the right, closing at 20 m/s
	HTS_CHECK_NEAR(TimeToClosestS(100.0, 3.0, -20.0, 0.0), 5.0, 1e-9);
	HTS_CHECK_NEAR(MissDistanceM(100.0, 3.0, -20.0, 0.0), 3.0, 1e-9);
	HTS_CHECK(TimeToClosestS(100.0, 3.0, 20.0, 0.0) < 0.0);                           // moving away
	HTS_CHECK(TimeToClosestS(10.0, 0.0, 0.0, 0.0) < 0.0);                             // not moving: never closer
	HTS_CHECK_NEAR(MissDistanceM(10.0, 0.0, 0.0, 0.0), 10.0, 1e-9);
	HTS_CHECK(std::isfinite(TimeToClosestS(std::nan(""), 0, 1, 0)));
}

HTS_TEST(Rain_Phys_IntensityWeightsAreEqualPower)
{
	const Weights3 Z = IntensityWeights(0.0);
	HTS_CHECK_EQ(Z.Light + Z.Steady + Z.Downpour, 0.0);
	for (double R = 0.05; R <= 400.0; R *= 1.07)
	{
		const Weights3 W = IntensityWeights(R);
		HTS_REQUIRE(std::fabs(W.Light * W.Light + W.Steady * W.Steady + W.Downpour * W.Downpour - 1.0) < 1e-9);
		HTS_REQUIRE(W.Light >= 0 && W.Steady >= 0 && W.Downpour >= 0);
	}
	HTS_CHECK(IntensityWeights(0.7).Light > 0.99);
	HTS_CHECK(IntensityWeights(5.0).Steady > 0.99);
	HTS_CHECK(IntensityWeights(25.0).Downpour > 0.99);
	HTS_CHECK(IntensityWeights(2.0).Light > 0.1 && IntensityWeights(2.0).Steady > 0.1);
	for (double R = 0.1; R < 100.0; R *= 1.01)                                         // no step a listener would hear: 1 % more rain moves a weight by less than 0.02
		HTS_REQUIRE(std::fabs(IntensityWeights(R * 1.01).Downpour - IntensityWeights(R).Downpour) < 0.02 && std::fabs(IntensityWeights(R * 1.01).Light - IntensityWeights(R).Light) < 0.02);
}

// ------------------------------------------------------------------------------------------------ files

HTS_TEST(Rain_Wav_ReadsMonoAndStereoAndRefusesTheRest)
{
	RainClipData C; std::string Why;
	auto B = RtWav(1.0, 2);
	HTS_CHECK(ParseRainWav(B.data(), B.size(), C, Why));
	HTS_CHECK_EQ(C.Channels, 2);
	HTS_CHECK_EQ(C.Frames(), size_t(48000));
	HTS_CHECK(C.Usable());
	B = RtWav(1.0, 1, 44100);
	HTS_CHECK(ParseRainWav(B.data(), B.size(), C, Why) && C.Channels == 1 && C.SampleRate == 44100.f);
	B = RtWav(1.0, 2, 48000, 0.0, 0.6);
	HTS_CHECK(ParseRainWav(B.data(), B.size(), C, Why));
	HTS_CHECK_NEAR(C.PeakS, 0.6, 0.05);                                                // the loud moment is found
	auto Bad = RtWav(1.0, 2); Bad.resize(30);
	HTS_CHECK(!ParseRainWav(Bad.data(), Bad.size(), C, Why) && !Why.empty());           // truncated header
	auto Cut = RtWav(1.0, 2); Cut.resize(Cut.size() / 2);
	HTS_CHECK(ParseRainWav(Cut.data(), Cut.size(), C, Why));                            // a truncated data chunk keeps what is there
	HTS_CHECK(C.Frames() < 48000 && C.Frames() > 20000);
	auto Six = RtWav(0.5, 6);
	HTS_CHECK(!ParseRainWav(Six.data(), Six.size(), C, Why));                           // 5.1 is refused
	auto Eight = RtWav(0.5, 2, 48000, 0.1, -1.0, 8);
	HTS_CHECK(!ParseRainWav(Eight.data(), Eight.size(), C, Why));
	std::vector<uint8_t> Junk(5000, 0x5A);
	HTS_CHECK(!ParseRainWav(Junk.data(), Junk.size(), C, Why));
	HTS_CHECK(!ParseRainWav(nullptr, 0, C, Why));
	auto Empty = RtWav(0.0, 2);
	HTS_CHECK(!ParseRainWav(Empty.data(), Empty.size(), C, Why));
}

HTS_TEST(Rain_Bank_MissingFilesAreNamed)
{
	std::shared_ptr<RainBank> B; std::string Why;
	HTS_CHECK(LoadRainBank(RtReader(), B, Why));
	HTS_CHECK(B && B->Usable());
	HTS_CHECK(Why.empty());
	HTS_CHECK(LoadRainBank(RtReader({ "wiper_2.wav", "stream.wav" }), B, Why));         // a missing one-shot or extra loop: usable, named
	HTS_CHECK(B->Usable() && Why.find("wiper_2.wav") != std::string::npos && Why.find("stream.wav") != std::string::npos);
	HTS_CHECK(!LoadRainBank(RtReader({ "rain_ext_downpour.wav" }), B, Why));            // a missing exterior loop: the recorded rain cannot play
	HTS_CHECK(Why.find("rain_ext_downpour.wav") != std::string::npos);
	HTS_CHECK(!LoadRainBank(nullptr, B, Why));
	for (int I = 0; I < RainClipCount; ++I)
	{
		HTS_REQUIRE(RainClipFile(RainClip(I)) != nullptr && std::strlen(RainClipFile(RainClip(I))) > 4);
		HTS_REQUIRE(RainClipLufs(RainClip(I)) < -20.f && RainClipLufs(RainClip(I)) > -32.f);
	}
	HTS_CHECK(RainClipFile(RainClip::Count) == nullptr);
}

// ------------------------------------------------------------------------------------------------ logic

HTS_TEST(Rain_Logic_NoRainNoSound)
{
	RainLogic L(RtBank());
	const RainParams& P = RtSettle(L, RtIn(0.0, 0.0, 15.0), 10.0);
	for (int I = 0; I < RainLoopCount; ++I) HTS_REQUIRE(P.Loop[I] == 0.f);
	HTS_CHECK_EQ(P.LastSerial, 0u);
	HTS_CHECK_EQ(L.WiperCycles(), 0);
}

HTS_TEST(Rain_Logic_IntensityPicksTheLoopAndTheLevelFollowsTheEnergy)
{
	RainLogic L(RtBank());
	const int Li = int(RainClip::ExtLight), St = int(RainClip::ExtSteady), Dp = int(RainClip::ExtDownpour);
	RainParams A = RtSettle(L, RtIn(0.7));
	HTS_CHECK(A.Loop[Li] > 0.f && A.Loop[St] < 0.01f * A.Loop[Li] && A.Loop[Dp] == 0.f);
	RainParams B = RtSettle(L, RtIn(5.0));
	HTS_CHECK(B.Loop[St] > 0.f && B.Loop[Li] < 0.01f * B.Loop[St]);
	RainParams C = RtSettle(L, RtIn(25.0));
	HTS_CHECK(C.Loop[Dp] > 0.f && C.Loop[St] < 0.01f * C.Loop[Dp]);
	// the bed's loudness at the listener = the reference + the energy flux (files' own loudness taken out)
	auto BedLufs = [](const RainParams& P)
	{
		double Pow = 0;
		for (RainClip K : { RainClip::ExtLight, RainClip::ExtSteady, RainClip::ExtDownpour })
			Pow += std::pow(10.0, (RtDb(P.Loop[int(K)]) + RainClipLufs(K)) / 10.0);
		return 10 * std::log10(Pow);
	};
	HTS_CHECK_NEAR(BedLufs(C) - BedLufs(A), EnergyFluxDb(25.0, 50.0) - EnergyFluxDb(0.7, 50.0), 0.3);
	HTS_CHECK_NEAR(BedLufs(B) - BedLufs(A), EnergyFluxDb(5.0, 50.0) - EnergyFluxDb(0.7, 50.0), 0.3);
	RainParams E = RtSettle(L, RtIn(50.0));
	RainParams D = RtSettle(L, RtIn(400.0));
	HTS_CHECK(BedLufs(D) > BedLufs(E) && BedLufs(D) - BedLufs(E) < 6.0 + 1e-6);         // a cloudburst is louder than the 50 mm/h reference, within the cap
	for (float G : D.Loop) HTS_REQUIRE(std::isfinite(G) && G >= 0.f && G < 8.f);
}

HTS_TEST(Rain_Logic_TheCabMufflesTheOutsideAndTheRoofDrums)
{
	RainLogic Out(RtBank()), Cab(RtBank());
	const RainParams& O = RtSettle(Out, RtIn(20.0, 0.0));
	const RainParams& C = RtSettle(Cab, RtIn(20.0, 1.0));
	const int Dp = int(RainClip::ExtDownpour), Roof = int(RainClip::CabRoof), Scr = int(RainClip::Windscreen);
	HTS_CHECK(O.ExtLowpassHz > 15000.f);
	HTS_CHECK(C.ExtLowpassHz < 2000.f);
	HTS_CHECK_NEAR(RtDb(C.Loop[Dp]) - RtDb(O.Loop[Dp]), -18.0, 0.5);                 // the cab's insulation (design value)
	HTS_CHECK(C.Loop[Roof] > 4.f * O.Loop[Roof]);                                      // the roof is the cab's sound
	HTS_CHECK(C.Loop[Scr] > 0.f);
	// windscreen louder at speed
	RainLogic Fast(RtBank());
	const RainParams& F = RtSettle(Fast, RtIn(20.0, 1.0, 15.0));
	HTS_CHECK(F.Loop[Scr] > 2.f * C.Loop[Scr]);
	// a tunnel: no rain on the roof, the outside far away
	RainIn T = RtIn(20.0, 1.0); T.bCovered = true;
	RainLogic Tun(RtBank());
	const RainParams& U = RtSettle(Tun, T);
	HTS_CHECK(U.Loop[Roof] < 1e-4f && U.Loop[Scr] < 1e-4f);
	HTS_CHECK(U.Loop[Dp] < 0.15f * C.Loop[Dp]);
}

HTS_TEST(Rain_Logic_PlaceVoicesFollowTheirInputs)
{
	RainIn In = RtIn(8.0); In.bTarp = true; In.Foliage01 = 1.0; In.Village01 = 1.0; In.StreamM = 5.0; In.Puddle = 1.0; In.SpeedMs = 15.0;
	RainLogic A(RtBank());
	const RainParams& P = RtSettle(A, In, 60.0);
	for (RainClip K : { RainClip::Tarp, RainClip::LeavesHeavy, RainClip::Gutter, RainClip::Stream, RainClip::Puddles, RainClip::Spray }) HTS_CHECK(P.Loop[int(K)] > 0.f);
	RainIn None = RtIn(8.0);
	RainLogic B(RtBank());
	const RainParams& Q = RtSettle(B, None, 60.0);
	for (RainClip K : { RainClip::Tarp, RainClip::LeavesHeavy, RainClip::LeavesLight, RainClip::Gutter, RainClip::Stream, RainClip::Puddles, RainClip::Spray }) HTS_CHECK_EQ(Q.Loop[int(K)], 0.f);
	// the stream runs in dry weather too; the gutter runs on for a while after the rain (runoff)
	RainIn Dry = RtIn(0.0); Dry.StreamM = 5.0; Dry.Village01 = 1.0;
	A.Update(Dry);
	RtSettle(A, Dry, 2.0);
	HTS_CHECK(A.Out().Loop[int(RainClip::Stream)] > 0.f);
	HTS_CHECK(A.Out().Loop[int(RainClip::Gutter)] > 0.f);
	RtSettle(A, Dry, 300.0);
	HTS_CHECK(A.Out().Loop[int(RainClip::Gutter)] < 1e-3f);
	// spray needs speed
	RainIn Slow = In; Slow.SpeedMs = 0.0;
	RainLogic C(RtBank());
	HTS_CHECK_EQ(RtSettle(C, Slow, 10.0).Loop[int(RainClip::Spray)], 0.f);
}

HTS_TEST(Rain_Logic_WipersRunAtTheirRate)
{
	RainLogic L(RtBank(), 7u);
	RainIn In = RtIn(30.0, 1.0);
	RtSettle(L, In, 60.0);
	HTS_CHECK(std::abs(L.WiperCycles() - int(WiperCyclesPerMin(WiperMode::High, 30.0))) <= 1);
	const RainShot& S = L.Out().Shots[(L.Out().LastSerial - 1) % RainShotRing];
	HTS_CHECK(S.Clip >= int(RainClip::Wiper1) && S.Clip <= int(RainClip::Wiper3));
	HTS_CHECK_NEAR(S.Rate, WiperCyclesPerMin(WiperMode::High, 30.0) / WiperRecordedCpm, 1e-4);
	HTS_CHECK(S.bInterior);
	RainLogic Lo(RtBank());
	RtSettle(Lo, RtIn(5.0, 1.0), 60.0);
	HTS_CHECK(std::abs(Lo.WiperCycles() - int(WiperCyclesPerMin(WiperMode::Low, 5.0))) <= 1);
	RainLogic Int(RtBank());
	RtSettle(Int, RtIn(1.0, 1.0), 60.0);
	HTS_CHECK(std::abs(Int.WiperCycles() - int(WiperCyclesPerMin(WiperMode::Intermittent, 1.0))) <= 1);
	RainIn Off = RtIn(30.0, 1.0); Off.Wipers = WiperMode::Off;
	RainLogic O(RtBank());
	RtSettle(O, Off, 30.0);
	HTS_CHECK_EQ(O.WiperCycles(), 0);
	// the rain stops: the wipers finish the cycle and park
	RainLogic P(RtBank());
	RtSettle(P, RtIn(30.0, 1.0), 10.0);
	const int Before = P.WiperCycles();
	RtSettle(P, RtIn(0.0, 1.0), 20.0);
	HTS_CHECK(P.WiperCycles() <= Before + 1);
}

HTS_TEST(Rain_Logic_SplashesComeWithPuddlesAndSpeed)
{
	RainIn In = RtIn(20.0); In.Puddle = 1.0; In.SpeedMs = 15.0;
	RainLogic L(RtBank(), 3u);
	RtSettle(L, In, 120.0);
	// expected 0.04 splashes per metre of puddled road (design): 15 m/s x 120 s x 0.04 = 72
	HTS_CHECK(L.Splashes() > 45 && L.Splashes() < 100);
	RainIn NoP = In; NoP.Puddle = 0.0;
	RainLogic M(RtBank());
	RtSettle(M, NoP, 60.0);
	HTS_CHECK_EQ(M.Splashes(), 0);
	RainIn Stop = In; Stop.SpeedMs = 0.0;
	RainLogic N(RtBank());
	RtSettle(N, Stop, 60.0);
	HTS_CHECK_EQ(N.Splashes(), 0);
}

HTS_TEST(Rain_Logic_WetPassByIsTimedToTheClosestMoment)
{
	RainLogic L(RtBank(), 5u);
	RainIn In = RtIn(10.0); In.Dt = 0.01;
	RainCar C; C.Id = 42; C.X = 120.0; C.Y = -3.5; C.Vx = -30.0;                       // oncoming at 108 km/h relative, passes on the left
	double ShotAt = -1.0; int Clip = -1; float Pan = 0.f;
	for (double T = 0; T < 8.0; T += In.Dt)
	{
		const uint32_t Before = L.Out().LastSerial;
		L.Update(In, { C });
		if (L.Out().LastSerial != Before)
		{
			const RainShot& S = L.Out().Shots[(L.Out().LastSerial - 1) % RainShotRing];
			if (S.Clip >= int(RainClip::Pass1) && S.Clip <= int(RainClip::Pass3) && ShotAt < 0) { ShotAt = L.Clock(); Clip = S.Clip; Pan = S.Pan; }
		}
		C.X += C.Vx * In.Dt;
	}
	HTS_REQUIRE(ShotAt > 0.0);
	// the clip's loud moment (2 s into the synthetic clips) lands on the closest approach: 120 / 30 = 4 s
	HTS_CHECK_NEAR(ShotAt + RtBank()->Clip[Clip].PeakS, 4.0, 0.1);
	HTS_CHECK(Pan < -0.2f);
	HTS_CHECK_EQ(L.PassBys(), 1);                                                      // once per car
	// dry road, a far car, a slow one: nothing
	auto Count = [](RainIn I, RainCar K)
	{
		RainLogic Q(RtBank());
		for (double T = 0; T < 8.0; T += I.Dt) { Q.Update(I, { K }); K.X += K.Vx * I.Dt; K.Y += K.Vy * I.Dt; }
		return Q.PassBys();
	};
	RainIn Dry = In; Dry.Wetness = 0.0; Dry.RainMmH = 0.0;
	HTS_CHECK_EQ(Count(Dry, RainCar{ 1, 120.0, -3.5, -30.0, 0.0 }), 0);
	HTS_CHECK_EQ(Count(In, RainCar{ 2, 120.0, -40.0, -30.0, 0.0 }), 0);
	HTS_CHECK_EQ(Count(In, RainCar{ 3, 20.0, -3.5, -3.0, 0.0 }), 0);
	HTS_CHECK_EQ(Count(In, RainCar{ 4, -60.0, 3.5, 25.0, 0.0 }), 1);                   // an overtaking car from behind
}

HTS_TEST(Rain_Logic_ThunderArrivesAtTheSpeedOfSound)
{
	RainLogic L(RtBank(), 9u);
	RainIn In = RtIn(20.0); In.Dt = 0.01; In.TempC = 20.0; In.Wipers = WiperMode::Off;
	L.Update(In);
	L.Thunder(686.0, 90.0);                                                            // 2 s away, on the right
	L.Thunder(8000.0, -90.0);
	double CrackAt = -1, RumbleAt = -1; RainShot Crack, Rumble;
	const double T0 = L.Clock();
	for (double T = 0; T < 30.0; T += In.Dt)
	{
		const uint32_t Before = L.Out().LastSerial;
		L.Update(In);
		for (uint32_t S = Before + 1; S <= L.Out().LastSerial; ++S)
		{
			const RainShot& Sh = L.Out().Shots[(S - 1) % RainShotRing];
			if (Sh.Clip >= int(RainClip::Crack1) && Sh.Clip <= int(RainClip::Crack3)) { CrackAt = L.Clock() - T0; Crack = Sh; }
			if (Sh.Clip >= int(RainClip::Rumble1) && Sh.Clip <= int(RainClip::Rumble3)) { RumbleAt = L.Clock() - T0; Rumble = Sh; }
		}
	}
	HTS_CHECK_NEAR(CrackAt, 686.0 / SoundSpeedMs(20.0), 0.03);
	HTS_CHECK_NEAR(RumbleAt, 8000.0 / SoundSpeedMs(20.0), 0.03);
	HTS_CHECK(Crack.Pan > 0.5f && Rumble.Pan < -0.5f);
	HTS_CHECK(Crack.Gain > Rumble.Gain);
	HTS_CHECK(Rumble.LowpassHz < 2000.f && Crack.LowpassHz > 10000.f);
	HTS_CHECK_EQ(L.PendingThunders(), 0);
	// a storm of flashes: at most 6 wait, the farthest gives way
	for (int I = 0; I < 20; ++I) L.Thunder(1000.0 + 500.0 * I);
	HTS_CHECK_EQ(L.PendingThunders(), 6);
	L.Thunder(400.0);
	HTS_CHECK_EQ(L.PendingThunders(), 6);
	L.Thunder(std::nan("")); L.Thunder(-50.0); L.Thunder(std::numeric_limits<double>::infinity());
	HTS_CHECK_EQ(L.PendingThunders(), 6);
}

// ------------------------------------------------------------------------------------------------ breaking it

HTS_TEST(Rain_Break_SuddenStopFadesWithoutAStep)
{
	RainLogic L(RtBank());
	RainIn In = RtIn(400.0, 0.0, 20.0); In.Puddle = 1.0;
	RtSettle(L, In, 10.0);
	RainParams Prev = L.Out();
	In.RainMmH = 0.0; In.Wetness = 1.0;
	double WorstStep = 0.0;
	for (double T = 0; T < 6.0; T += In.Dt)
	{
		const RainParams& P = L.Update(In);
		for (int I = 0; I < RainLoopCount; ++I) WorstStep = std::max(WorstStep, double(std::fabs(P.Loop[I] - Prev.Loop[I])));
		Prev = P;
	}
	HTS_CHECK(WorstStep < 0.08);                                                       // per 1/60 s frame; the voice ramps inside the block too
	for (RainClip K : { RainClip::ExtLight, RainClip::ExtSteady, RainClip::ExtDownpour, RainClip::CabRoof, RainClip::Windscreen }) HTS_CHECK(Prev.Loop[int(K)] < 1e-3f);
}

HTS_TEST(Rain_Break_PauseAndBadNumbersChangeNothing)
{
	RainLogic L(RtBank());
	RtSettle(L, RtIn(20.0, 1.0), 5.0);
	const RainParams Before = L.Out();
	const double Clock = L.Clock();
	RainIn P = RtIn(20.0, 1.0);
	P.Dt = 0.0; L.Update(P);
	P.Dt = -1.0; L.Update(P);
	P.Dt = std::nan(""); L.Update(P);
	HTS_CHECK_EQ(L.Clock(), Clock);
	for (int I = 0; I < RainLoopCount; ++I) HTS_REQUIRE(L.Out().Loop[I] == Before.Loop[I]);
	HTS_CHECK_EQ(L.Out().LastSerial, Before.LastSerial);
	RainIn Junk = RtIn(std::nan(""), std::nan(""), std::numeric_limits<double>::infinity());
	Junk.Puddle = -5; Junk.Foliage01 = 1e9; Junk.TempC = std::nan("");
	for (int I = 0; I < 120; ++I) L.Update(Junk, { RainCar{ 1, std::nan(""), 0.0, -1e300, 0.0 } });
	for (float G : L.Out().Loop) HTS_REQUIRE(std::isfinite(G) && G >= 0.f && G < 8.f);
	HTS_CHECK(std::isfinite(L.Out().ExtLowpassHz));
	RainLogic NoBank(nullptr);
	RtSettle(NoBank, RtIn(20.0, 1.0, 15.0), 10.0);                                    // no recordings: nothing to time against, nothing breaks
	HTS_CHECK(std::isfinite(NoBank.Out().Loop[0]));
}

HTS_TEST(Rain_Break_ViewSwitchMidLoopIsSmooth)
{
	RainLogic L(RtBank());
	RainVoice V(RtBank(), 48000.f);
	RainIn In = RtIn(20.0, 0.0);
	RtSettle(L, In, 5.0);
	std::vector<float> Buf(800 * 2), All;
	for (int F = 0; F < 240; ++F)                                                      // 4 s, the view flips to the cab at 1 s and back at 2.5 s, the vehicle logic's blend (0.25 s)
	{
		const double T = F / 60.0;
		const double Target = (T >= 1.0 && T < 2.5) ? 1.0 : 0.0;
		In.Interior01 += std::clamp(Target - In.Interior01, -In.Dt / 0.25, In.Dt / 0.25);
		V.Render(Buf.data(), 800, L.Update(In));
		All.insert(All.end(), Buf.begin(), Buf.end());
	}
	// no block jumps: the 20 ms level never steps more than 6 dB
	double Prev = 0; double Worst = 0;
	for (size_t S = 0; S + 1920 <= All.size(); S += 1920)
	{
		double Q = 0; for (size_t I = S; I < S + 1920; ++I) Q += double(All[I]) * All[I];
		const double Db = 10 * std::log10(Q / 1920 + 1e-20);
		if (S > 0) Worst = std::max(Worst, std::fabs(Db - Prev));
		Prev = Db;
	}
	HTS_CHECK(Worst < 6.0);
	for (float S : All) HTS_REQUIRE(std::isfinite(S) && std::fabs(S) <= 1.0f);
}

// ------------------------------------------------------------------------------------------------ voice

HTS_TEST(Rain_Voice_SilentAtZeroAndFollowsTheGain)
{
	RainVoice V(RtBank(), 48000.f, 3u);
	RainParams P;
	std::vector<float> Buf(1024);
	V.Render(Buf.data(), 512, P);
	for (float S : Buf) HTS_REQUIRE(S == 0.f);
	P.Loop[int(RainClip::ExtSteady)] = 1.f;
	RtRenderDb(V, P, 0.2);                                                             // the ramp in
	const double Db1 = RtRenderDb(V, P, 2.0);
	HTS_CHECK_NEAR(Db1, 20 * std::log10(0.1), 0.5);                                    // the synthetic clip's own level (0.1 rms)
	P.Loop[int(RainClip::ExtSteady)] = 0.5f;
	RtRenderDb(V, P, 0.2);
	HTS_CHECK_NEAR(RtRenderDb(V, P, 2.0) - Db1, -6.02, 0.5);
	P.Master = 0.f;
	RtRenderDb(V, P, 0.2);
	HTS_CHECK(RtRenderDb(V, P, 0.5) < -100.0);
	RainVoice W(nullptr, 48000.f);                                                     // no bank: silence, no crash
	P.Master = 1.f;
	W.Render(Buf.data(), 512, P);
	for (float S : Buf) HTS_REQUIRE(S == 0.f);
	RainVoice Odd(RtBank(), 44100.f);                                                  // another device rate: linear interpolation dulls white noise by up to 1.8 dB (rare device rate)
	HTS_CHECK_NEAR(RtRenderDb(Odd, P, 2.0, 44100.f), Db1 - 6.02, 2.0);
}

HTS_TEST(Rain_Voice_LoopsWrapWithoutAClick)
{
	// a 3 s clip played 3 times: the 1 ms steps at the wraps are no bigger than anywhere else
	auto Sine = []
	{
		std::shared_ptr<RainBank> B; std::string Why;
		LoadRainBank(RtReader(), B, Why);
		RainClipData& C = B->Clip[int(RainClip::ExtLight)];
		for (size_t F = 0; F < C.Frames(); ++F)                                         // a whole number of cycles over the clip: a seamless loop
			for (int K = 0; K < 2; ++K) C.Pcm[F * 2 + size_t(K)] = int16_t(std::lround(10000.0 * std::sin(2 * 3.14159265358979 * 100.0 * double(F) / 48000.0)));
		return std::shared_ptr<const RainBank>(B);
	}();
	RainVoice V(Sine, 48000.f);
	RainParams P; P.Loop[int(RainClip::ExtLight)] = 1.f;
	std::vector<float> Buf(480 * 2), All;
	for (int I = 0; I < 1000; ++I) { V.Render(Buf.data(), 480, P); All.insert(All.end(), Buf.begin(), Buf.end()); }
	double Worst = 0;
	for (size_t I = 2 * 48000; I + 2 < All.size(); I += 2) Worst = std::max(Worst, double(std::fabs(All[I + 2] - All[I])));
	HTS_CHECK(Worst < 2 * 3.14159 * 100.0 / 48000.0 * 10000.0 / 32768.0 * 1.05);
}

HTS_TEST(Rain_Voice_ShotsPlayOutAndTheRingNeverOverflows)
{
	RainVoice V(RtBank(), 48000.f);
	RainParams P;
	for (int I = 0; I < 20; ++I)                                                       // 20 shots in one frame: the last 8 are kept
	{
		RainShot& S = P.Shots[I % RainShotRing];
		S = RainShot{ uint32_t(I + 1), int(RainClip::Splash), 0.5f, 0.f, 20000.f, 1.f, false };
		P.LastSerial = uint32_t(I + 1);
	}
	std::vector<float> Buf(1024);
	V.Render(Buf.data(), 512, P);
	HTS_CHECK(V.ActiveShots() <= RainShotRing && V.ActiveShots() > 0);
	for (int I = 0; I < 200; ++I) V.Render(Buf.data(), 512, P);                        // 2.1 s: the 1 s splashes are over, nothing restarts
	HTS_CHECK_EQ(V.ActiveShots(), 0);
	RainParams Q = P;                                                                  // a shot of a clip the bank lacks, a broken clip index
	Q.Shots[0] = RainShot{ 100, 999, 1.f, 0.f, 20000.f, 1.f, false };
	Q.Shots[1] = RainShot{ 101, -7, 1.f, 0.f, 20000.f, 1.f, false };
	Q.LastSerial = 101;
	V.Render(Buf.data(), 512, Q);
	HTS_CHECK_EQ(V.ActiveShots(), 0);
	for (float S : Buf) HTS_REQUIRE(std::isfinite(S));
}

// ------------------------------------------------------------------------------------------------ the real files

HTS_TEST(Rain_Data_TheFilesAreThereAndMatchTheirLevels)
{
	const std::string Dir = RtRainDir();
	std::shared_ptr<RainBank> B; std::string Why;
	const bool bOk = LoadRainBank(RtDiskReader(Dir), B, Why);
	if (!bOk && Why.find("rain_ext_light.wav") != std::string::npos && HtsTest::G.Settings.count("rain_dir") == 0)
	{
		HTS_FAIL("Data/AudioWeather is missing: " + Why);
		return;
	}
	HTS_REQUIRE(bOk);
	HTS_CHECK_MSG(Why.empty(), Why);
	for (int I = 0; I < RainClipCount; ++I)
	{
		const RainClipData& C = B->Clip[I];
		HTS_REQUIRE(C.Usable());
		HTS_CHECK_EQ(C.SampleRate, 48000.f);
		std::vector<float> X(C.Pcm.size());
		for (size_t K = 0; K < X.size(); ++K) X[K] = C.Pcm[K] / 32768.f;
		if (C.Frames() < 48000) continue;                                              // shorter than the 400 ms blocks need for a stable reading
		const double L = AudQ::Lufs(X, C.Channels);
		HTS_CHECK_MSG(std::fabs(L - RainClipLufs(RainClip(I))) < 0.6, std::string(RainClipFile(RainClip(I))) + " measures " + std::to_string(L));
	}
}

HTS_TEST(Rain_Integration_AStormRenderedWithTheRealFiles)
{
	// clear -> drizzle -> steady -> downpour with thunder and traffic -> a cloudburst -> sudden stop; cab view in the middle; wipers on auto; at speed then stopped.
	std::shared_ptr<RainBank> B; std::string Why;
	if (!LoadRainBank(RtDiskReader(RtRainDir()), B, Why)) { HTS_FAIL("no recordings: " + Why); return; }
	std::shared_ptr<const RainBank> Bank = B;
	RainLogic L(Bank, 11u);
	RainVoice V(Bank, 48000.f, 11u);
	const double Fps = 60.0;
	const int Per = 800;
	std::vector<float> Buf(Per * 2), All;
	RainIn In; In.Dt = 1.0 / Fps; In.TempC = 18.0; In.bTarp = true; In.Foliage01 = 0.5;
	RainCar Car{ 7, 400.0, -3.5, -28.0, 0.0 };
	auto Seg = [](double T) { return T < 5 ? 0.0 : T < 15 ? 0.8 : T < 25 ? 5.0 : T < 40 ? 25.0 : T < 45 ? 400.0 : 0.0; };
	for (double T = 0; T < 55.0; T += In.Dt)
	{
		In.RainMmH = Seg(T);
		In.Wetness = std::min(1.0, In.Wetness + (In.RainMmH > 0 ? In.Dt / 20.0 : 0.0));
		In.Puddle = In.RainMmH > 10 ? std::min(1.0, In.Puddle + In.Dt / 10.0) : In.Puddle;
		In.SpeedMs = T < 35 ? 15.0 : 0.0;
		const double Target = (T >= 25 && T < 35) ? 1.0 : 0.0;
		In.Interior01 += std::clamp(Target - In.Interior01, -In.Dt / 0.25, In.Dt / 0.25);
		if (std::fabs(T - 26.0) < In.Dt / 2) L.Thunder(900.0, 40.0);                    // heard at 28.6 s, over before 49 s
		if (std::fabs(T - 30.0) < In.Dt / 2) L.Thunder(4000.0, -60.0);                   // heard at 41.7 s, over before 51 s
		std::vector<RainCar> Cars;
		if (T >= 18.0) { Cars.push_back(Car); Car.X += Car.Vx * In.Dt; }
		V.Render(Buf.data(), Per, L.Update(In, Cars));
		All.insert(All.end(), Buf.begin(), Buf.end());
	}
	auto Lu = [&](double A, double Bs) { return AudQ::Lufs(All, 2, size_t(A * 48000), size_t(Bs * 48000)); };
	const double Clear = Lu(0.5, 4.5), Drizzle = Lu(7, 14), Steady = Lu(17, 24), Cab = Lu(26.5, 29.5), Out = Lu(36, 39.5), Burst = Lu(41, 44.5), After = Lu(51.5, 55);
	HTS_CHECK(Clear < -100.0);
	HTS_CHECK(Drizzle < Steady && Steady < Out && Out < Burst);
	HTS_CHECK(Burst - Out <= 6.0 - EnergyFluxDb(25.0, 50.0) + 1.0);                     // the cap (+6 dB over 50 mm/h) plus 25 -> 50 mm/h, 1 dB for the other voices
	HTS_CHECK(Cab > -60.0);                                                             // the cab is not silent: roof, screen, wipers
	HTS_CHECK(After < Out - 15.0);
	HTS_CHECK(L.WiperCycles() > 10 && L.PassBys() == 1 && L.Splashes() >= 1);             // puddles fill from 25 s, the truck stops at 35 s: about 3 splashes expected
	float Pk = 0; for (float S : All) { HTS_REQUIRE(std::isfinite(S)); Pk = std::max(Pk, std::fabs(S)); }
	HTS_CHECK(Pk < 1.0f);
	if (HtsTest::G.bVerbose || HtsTest::G.Settings.count("audio_out"))
		std::printf("    storm LUFS: clear %.1f drizzle %.1f steady %.1f cab %.1f downpour %.1f burst %.1f after %.1f peak %.2f wipes %d splashes %d\n", Clear, Drizzle, Steady, Cab, Out, Burst, After, Pk, L.WiperCycles(), L.Splashes());
	auto It = HtsTest::G.Settings.find("audio_out");
	if (It != HtsTest::G.Settings.end()) HTS_CHECK(WriteWav16(It->second + "/rain_storm.wav", All, 48000, 2));
}

HTS_TEST(Rain_Phys_TreesAddTheirRainWithSpreading)
{
	// each tree is an incoherent source: powers add, each falls with (Ref / d)^2; a dozen trees at 20 m is the full patter (design)
	HTS_CHECK_NEAR(12.0 * FoliageTreePower(20.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(FoliageTreePower(40.0), FoliageTreePower(20.0) / 4.0, 1e-12);
	HTS_CHECK_NEAR(FoliageTreePower(2.0), FoliageTreePower(5.0), 1e-12);         // under a tree's crown: no nearer than 5 m
	HTS_CHECK_EQ(FoliageTreePower(FoliageMaxM + 1.0), 0.0);
	HTS_CHECK_EQ(FoliageTreePower(std::nan("")), 0.0);
	HTS_CHECK_EQ(FoliageTreePower(-3.0), FoliageTreePower(5.0));
	// the forest of run E: a hundred trees 80-150 m from the road is heard, about a quarter of the full patter
	double Sum = 0.0;
	for (int I = 0; I < 100; ++I) Sum += FoliageTreePower(80.0 + 0.7 * I);
	HTS_CHECK(Foliage01(Sum) > 0.15 && Foliage01(Sum) < 0.4);
	HTS_CHECK_EQ(Foliage01(5.0), 1.0);
	HTS_CHECK_EQ(Foliage01(-1.0), 0.0);
	HTS_CHECK_EQ(Foliage01(std::nan("")), 0.0);
	double Prev = 1e9;
	for (double D = 0.0; D <= FoliageMaxM; D += 1.0) { HTS_REQUIRE(FoliageTreePower(D) <= Prev + 1e-15); Prev = FoliageTreePower(D); }
}

// ------------------------------------------------------------------------------------------------ the river (producer, 24 Dec: "the sound of water is very loud")

HTS_TEST(Rain_Stream_FallsLikeALineSourceAndEnds)
{
	HTS_CHECK_NEAR(StreamGain(StreamFullM), 1.0, 1e-12);
	HTS_CHECK_NEAR(RtDb(StreamGain(20.0)), -3.01, 0.01);                                // a line of incoherent sources: 3 dB per doubling
	HTS_CHECK_NEAR(RtDb(StreamGain(40.0)), -6.02, 0.01);
	HTS_CHECK_EQ(StreamGain(StreamGoneM), 0.0);
	double Prev = 2.0;
	for (double D = -5.0; D <= 200.0; D += 0.25)                                       // never louder farther away, no step (0.5 dB at most per 0.25 m until it is 20 dB down)
	{
		const double G = StreamGain(D);
		HTS_REQUIRE(G >= 0.0 && G <= 1.0 && G <= Prev + 1e-12);
		if (Prev <= 1.0 && G > 0.1) HTS_REQUIRE(RtDb(Prev) - RtDb(G) < 0.5);
		Prev = G;
	}
	for (double Bad : { std::nan(""), std::numeric_limits<double>::infinity(), 1e300 }) HTS_CHECK_EQ(StreamGain(Bad), 0.0);
	HTS_CHECK_EQ(StreamGain(-std::numeric_limits<double>::infinity()), 1.0);
}

HTS_TEST(Rain_Stream_ComesFromItsSide)
{
	HTS_CHECK_NEAR(StreamPan(40.0, 90.0), StreamMaxPan, 1e-12);
	HTS_CHECK_NEAR(StreamPan(40.0, -90.0), -StreamMaxPan, 1e-12);
	HTS_CHECK_NEAR(StreamPan(40.0, 270.0), -StreamMaxPan, 1e-9);
	HTS_CHECK_NEAR(StreamPan(40.0, 0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(StreamPan(40.0, 180.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(StreamPan(0.0, 90.0), 0.0, 1e-12);                                   // on the bridge the water is all around
	for (double Bad : { std::nan(""), std::numeric_limits<double>::infinity() })
	{
		HTS_CHECK(std::isfinite(StreamPan(Bad, 90.0)) && std::fabs(StreamPan(Bad, 90.0)) <= StreamMaxPan);
		HTS_CHECK_EQ(StreamPan(40.0, Bad), 0.0);
	}
}

HTS_TEST(Rain_Stream_AJumpOfTheNearestPointGlides)
{
	RainLogic L(RtBank());
	RainIn In = RtIn(0.0); In.StreamM = 30.0; In.StreamAzDeg = -90.0;
	RtSettle(L, In, 3.0);
	HTS_CHECK_NEAR(L.Out().StreamPan, -StreamMaxPan, 1e-3);
	In.StreamAzDeg = 90.0;                                                              // a river bend: the nearest point is suddenly on the other side
	float Prev = L.Out().StreamPan;
	for (int F = 0; F < 120; ++F) { const float P = L.Update(In).StreamPan; HTS_REQUIRE(P >= Prev && P - Prev < 0.15f); Prev = P; }
	HTS_CHECK_NEAR(Prev, StreamMaxPan, 1e-3);
	In.StreamAzDeg = std::nan(""); In.StreamM = std::nan("");
	RtSettle(L, In, 10.0);
	HTS_CHECK(L.Out().Loop[int(RainClip::Stream)] < 1e-4f && std::isfinite(L.Out().StreamPan));
}

HTS_TEST(Rain_Integration_TheRiverStaysUnderTheIdlingTruck)
{
	// the real recording through the logic and the voice; the truck idles outside at about -26 LUFS (HtsAudSynth.cpp, the mix's target)
	std::shared_ptr<RainBank> B; std::string Why;
	if (!LoadRainBank(RtDiskReader(RtRainDir()), B, Why)) { HTS_FAIL("no recordings: " + Why); return; }
	auto Render = [&B](double DistM, double Az, double Inside)
	{
		RainLogic L(B, 5u); RainVoice V(B, 48000.f, 5u);
		RainIn In = RtIn(0.0, Inside); In.StreamM = DistM; In.StreamAzDeg = Az;
		RtSettle(L, In, 6.0);
		std::vector<float> Buf(800 * 2), All;
		for (int F = 0; F < 60 * 9; ++F) { V.Render(Buf.data(), 800, L.Update(In)); if (F >= 60) All.insert(All.end(), Buf.begin(), Buf.end()); }
		return All;
	};
	const std::vector<float> Near = Render(5.0, 0.0, 0.0), Mid = Render(30.0, -90.0, 0.0), Cab = Render(5.0, 0.0, 1.0), Gone = Render(85.0, 0.0, 0.0);
	const double N = AudQ::Lufs(Near, 2), M = AudQ::Lufs(Mid, 2), C = AudQ::Lufs(Cab, 2);
	if (HtsTest::G.bVerbose) std::printf("    river LUFS: at the water %.1f, 30 m %.1f, in the cab %.1f\n", N, M, C);
	HTS_CHECK(N < -26.0 - 10.0 && N > -26.0 - 16.0);                                     // half as loud as the idle or less, yet there
	HTS_CHECK(M < N - 3.0 && M > N - 7.0);
	HTS_CHECK(C < N - 15.0);
	for (float S : Gone) HTS_REQUIRE(S == 0.f);
	double Lq = 0.0, Rq = 0.0;
	for (size_t I = 0; I + 1 < Mid.size(); I += 2) { Lq += double(Mid[I]) * Mid[I]; Rq += double(Mid[I + 1]) * Mid[I + 1]; }
	HTS_CHECK(10.0 * std::log10(Lq / Rq) > 5.0);                                         // the river on the left is louder in the left ear
}
