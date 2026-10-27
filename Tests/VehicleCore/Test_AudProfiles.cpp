// The engine sound as data (Vehicle/Core/HtsAudProfiles.h, Data/Audio/engine_sounds.json): every drivable vehicle of the catalogue has a profile, the Yak is the old naturally aspirated V8
// (YaMZ-238 class, firing order 1-5-4-2-6-3-7-8, each bank 180-90-180-270), bad data is refused, the profile switch changes the sound (firing frequency, the burble of the banks, no turbo),
// the transfer box whines in low range, and the 60 s Yak highlight tells its story. Plain C++; the data files are found from the path of this source.
// --set loops_dir=<assets\audio\unity_set> --set audio_out=<folder> writes highlight_yak_v8.wav (hybrid) and highlight_yak_v8_synth_only.wav.
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudOffline.h"
#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float PrFs = 48000.f;

	std::string RepoFile(const std::string& Rel)
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		const std::string Root = Cut == std::string::npos ? std::string("../..") : P.substr(0, Cut);
		std::ifstream F(Root + "/" + Rel, std::ios::binary);
		std::stringstream S; S << F.rdbuf();
		return S.str();
	}

	EngineSounds Sounds()
	{
		EngineSounds S;
		std::string Error;
		const bool bOk = ParseEngineSounds(RepoFile("Data/Audio/engine_sounds.json"), S, Error);
		HTS_CHECK_MSG(bOk, "engine_sounds.json: " + Error);
		return S;
	}

	/** A drivable vehicle's profile with its catalogue spec applied (idle, governor, gears, turbo), as the game applies it. */
	EngineProfile WithSpec(const char* VehicleId)
	{
		const EngineSounds S = Sounds();
		const EngineProfile* P = S.ForVehicle(VehicleId);
		VehicleSpecNumbers Spec;
		std::string Error;
		const bool bSpec = ReadCatalogueSpec(RepoFile("Data/Vehicles/catalogue.json"), VehicleId, Spec, Error);
		HTS_CHECK_MSG(bSpec, std::string(VehicleId) + ": " + Error);
		return ApplySpec(P ? *P : EngineProfile(), Spec);
	}

	EngineProfile Yak() { return WithSpec("heavy_kraz250"); }

	/** Ids of the catalogue's drivable vehicles. */
	std::set<std::string> DrivableIds()
	{
		const std::string T = RepoFile("Data/Vehicles/catalogue.json");
		const std::regex IdRe("\n   \"id\": \"([a-z0-9_]+)\"");
		std::vector<std::pair<size_t, std::string>> Ids;
		for (auto It = std::sregex_iterator(T.begin(), T.end(), IdRe); It != std::sregex_iterator(); ++It) Ids.emplace_back(static_cast<size_t>(It->position()), (*It)[1].str());
		std::set<std::string> Out;
		for (size_t I = 0; I < Ids.size(); ++I)
		{
			const size_t End = I + 1 < Ids.size() ? Ids[I + 1].first : T.size();
			if (T.substr(Ids[I].first, End - Ids[I].first).find("\"drivable\": true") != std::string::npos) Out.insert(Ids[I].second);
		}
		return Out;
	}

	SynthParams Steady(float Rpm, float Fuel)
	{
		SynthParams Q;
		Q.Rpm = Rpm; Q.Fuel = Fuel; Q.Fire = 1.f; Q.EngineGain = 0.8f; Q.Master = 1.f; Q.DistanceGain = 1.f;
		return Q;
	}

	std::vector<float> Hold(const EngineProfile& P, float Rpm, float Fuel, double Seconds)
	{
		VehicleSynth S(P, PrFs);
		const int Chunk = 480, Chunks = static_cast<int>(Seconds * PrFs / Chunk);
		std::vector<float> L, Buf(2 * Chunk);
		for (int C = 0; C < Chunks; ++C)
		{
			S.Render(Buf.data(), Chunk, Steady(Rpm, Fuel));
			for (int I = 0; I < Chunk; ++I) L.push_back(Buf[2 * I]);
		}
		return L;
	}

	/** The energy of the crank-cycle orders that are not firing orders, against the firing orders, in dB, up to the third firing order (the band the ear hears as the beat of the
	 *  engine; above it the pulses of two banks never cancel in any real engine): how lumpy the engine sounds. */
	double SubOrderDb(const EngineProfile& P, float Rpm)
	{
		const std::vector<float> X = Hold(P, Rpm, 0.5f, 2.5);
		const size_t N = 65536;
		const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
		const double Cycle = Rpm / 120.0, Df = AudTest::BinHz(PrFs, N);
		double Sub = 0.0, Fire = 0.0;
		for (int K = 1; K <= 3 * P.Cylinders; ++K)
		{
			const double E = AudTest::BandEnergy(M, PrFs, N, K * Cycle - 1.5 * Df, K * Cycle + 1.5 * Df);
			(K % P.Cylinders == 0 ? Fire : Sub) += E;
		}
		return 10.0 * std::log10(std::max(Sub, 1e-30) / std::max(Fire, 1e-30));
	}

	double SegRmsP(const std::vector<float>& Stereo, double A, double B)
	{
		double S = 0.0;
		size_t N = 0;
		for (size_t I = static_cast<size_t>(A * PrFs) * 2; I < static_cast<size_t>(B * PrFs) * 2 && I < Stereo.size(); I += 2) { S += static_cast<double>(Stereo[I]) * Stereo[I]; ++N; }
		return N ? std::sqrt(S / static_cast<double>(N)) : 0.0;
	}
}

HTS_TEST(AudProfiles_Data_File_Covers_Every_Drivable_Vehicle)
{
	const EngineSounds S = Sounds();
	const std::set<std::string> Drivable = DrivableIds();
	HTS_REQUIRE(Drivable.size() >= 7);
	for (const std::string& Id : Drivable)
	{
		const bool bListed = std::find(S.VehicleIds.begin(), S.VehicleIds.end(), Id) != S.VehicleIds.end();
		HTS_CHECK_MSG(bListed, Id + " has no engine sound (it would sound like the default)");
	}
	// stale entries: the map covers the whole catalogue since 2026-10-27, checked in Test_AudAllVehicles.cpp (AudAll_Every_Catalogue_Vehicle_Has_A_Fitting_Profile)
	HTS_CHECK(S.Find(S.Default) != nullptr);
	// a vehicle that is not listed gets the default
	HTS_REQUIRE(S.ForVehicle("no_such_vehicle") != nullptr);
	HTS_CHECK(S.ForVehicle("no_such_vehicle") == S.Find(S.Default));
}

HTS_TEST(AudProfiles_The_Yak_Is_The_Old_V8_Without_A_Turbo)
{
	const EngineSounds S = Sounds();
	for (const char* Id : { "heavy_kraz250", "heavy_kraz250_dump", "heavy_kraz250_tanker", "heavy_kraz250_cement", "heavy_kraz250_mixer" })
	{
		// the rpm band and the gears are the catalogue spec's (the physics session owns them): the KrAZ-250's 600 idle, 2275 redline, 5 speeds with the 4th direct
		const EngineProfile P = WithSpec(Id);
		HTS_CHECK_EQ(P.Cylinders, 8);
		HTS_CHECK(!P.bTurbo);
		HTS_CHECK(!P.bCompressionBrake);            // the exhaust flap brake
		HTS_CHECK_MSG(P.GovernorRpm >= 2100.0 && P.GovernorRpm <= 2400.0, std::string(Id) + " governor " + std::to_string(P.GovernorRpm));
		HTS_CHECK_EQ(P.TopGear, 5);
		HTS_CHECK_EQ(P.DirectGear, 4);              // YaMZ-236N: 4th is 1.00, 5th 0.66
		HTS_CHECK(P.TransferTeeth > 0.0);
	}
	const EngineProfile P = Yak();
	const int Order[8] = { 1, 5, 4, 2, 6, 3, 7, 8 };
	for (int K = 0; K < 8; ++K) HTS_CHECK_EQ(FiringCylinder(P, K), Order[K]);
	// the modern trucks stay turbo inline sixes
	const EngineProfile* Ct = S.ForVehicle("artic_ct680");
	HTS_REQUIRE(Ct != nullptr);
	HTS_CHECK_EQ(Ct->Cylinders, 6);
	HTS_CHECK(Ct->bTurbo);
}

HTS_TEST(AudProfiles_V8_Banks_Fire_180_90_180_270)
{
	// cross-plane V8: the engine fires every 90 crank degrees, each bank unevenly 180-90-180-270 (Wikipedia "Crossplane"); that is what the bank numbering and the firing order must give
	const EngineProfile P = Sanitise(Yak());
	HTS_REQUIRE(P.Cylinders == 8);
	const std::vector<int> Pattern = { 180, 90, 180, 270 };
	for (int B = 0; B < 2; ++B)
	{
		std::vector<int> Slots;
		for (int K = 0; K < 8; ++K) if (P.Bank[FiringCylinder(P, K) - 1] == B) Slots.push_back(K);
		HTS_REQUIRE(Slots.size() == 4);
		std::vector<int> Gaps;
		for (size_t I = 0; I < 4; ++I) Gaps.push_back(((Slots[(I + 1) % 4] - Slots[I] + 8) % 8) * 90);
		bool bRotation = false;
		for (int R = 0; R < 4; ++R) { std::vector<int> Rot(Gaps.begin() + R, Gaps.end()); Rot.insert(Rot.end(), Gaps.begin(), Gaps.begin() + R); bRotation = bRotation || Rot == Pattern; }
		HTS_CHECK_MSG(bRotation, "bank " + std::to_string(B) + " gaps " + std::to_string(Gaps[0]) + "-" + std::to_string(Gaps[1]) + "-" + std::to_string(Gaps[2]) + "-" + std::to_string(Gaps[3]));
	}
}

HTS_TEST(AudProfiles_The_Synth_Fires_In_The_Firing_Order)
{
	const EngineProfile P = Yak();
	VehicleSynth S(P, PrFs);
	float Two[2];
	std::vector<int> Seq;
	uint64_t Seen = S.FiringsRendered();
	for (int I = 0; I < static_cast<int>(0.5 * PrFs) && Seq.size() < 24; ++I)
	{
		S.Render(Two, 1, Steady(900.f, 0.4f));
		if (S.FiringsRendered() != Seen) { Seen = S.FiringsRendered(); Seq.push_back(S.LastCylinder()); }
	}
	HTS_REQUIRE(Seq.size() >= 16);
	const int Order[8] = { 1, 5, 4, 2, 6, 3, 7, 8 };
	int Start = 0;
	while (Start < 8 && Order[Start] != Seq[0]) ++Start;
	HTS_REQUIRE(Start < 8);
	for (size_t I = 0; I < Seq.size(); ++I) HTS_CHECK_EQ(Seq[I], Order[(Start + I) % 8]);
}

HTS_TEST(AudProfiles_Code_Fallbacks_Equal_The_Data)
{
	const EngineSounds S = Sounds();
	const EngineProfile* H = S.Find("inline6_turbo_heavy");
	const EngineProfile* M = S.Find("inline4_turbo_medium");
	HTS_REQUIRE(H && M);
	auto Same = [](const EngineProfile& A, const EngineProfile& B, const char* Name)
	{
		bool bOk = A.Cylinders == B.Cylinders && A.IdleRpm == B.IdleRpm && A.GovernorRpm == B.GovernorRpm && A.ClatterHz == B.ClatterHz && A.Clatter == B.Clatter && A.CabBoomHz == B.CabBoomHz
			&& A.bTurbo == B.bTurbo && A.TurboWhineHz == B.TurboWhineHz && A.TurboSpoolS == B.TurboSpoolS && A.GearTeeth == B.GearTeeth && A.TopGear == B.TopGear && A.DirectGear == B.DirectGear
			&& A.Reverse == B.Reverse && A.Seed == B.Seed && A.bCompressionBrake == B.bCompressionBrake && A.CylinderSpread == B.CylinderSpread && A.TransferTeeth == B.TransferTeeth;
		for (int I = 0; I < 3; ++I) bOk = bOk && A.ExhaustFormantHz[I] == B.ExhaustFormantHz[I] && A.ExhaustFormantGain[I] == B.ExhaustFormantGain[I];
		HTS_CHECK_MSG(bOk, std::string(Name) + " in engine_sounds.json differs from its code fallback");
	};
	Same(*H, MakeHeavy6(), "inline6_turbo_heavy");
	Same(*M, MakeMedium4(), "inline4_turbo_medium");
}

HTS_TEST(AudProfiles_Parser_Refuses_Bad_Data)
{
	const std::string Good = R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4}], "vehicles": {"v": "a"}})";
	{
		EngineSounds S; std::string E;
		HTS_CHECK_MSG(ParseEngineSounds(Good, S, E), E);
		HTS_CHECK(S.ForVehicle("v") && S.ForVehicle("v")->Cylinders == 4);
	}
	const char* Bad[] = {
		"", "{", "[]", "null", R"({"profiles": 5})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinderz": 6}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4, "firing_order": [1, 1, 3, 4]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4, "firing_order": [1, 2, 3]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4, "firing_order": [0, 1, 2, 3]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4, "firing_order": [1, 2, 3, 5]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4, "banks": [0, 1, 2, 0]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 13}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 0}]})",
		R"({"default": "a", "profiles": [{"id": "a", "cylinders": 4.5}]})",
		R"({"default": "a", "profiles": [{"id": "a"}], "vehicles": {"v": "b"}})",
		R"({"default": "b", "profiles": [{"id": "a"}]})",
		R"({"default": "a", "profiles": [{"id": "a"}, {"id": "a"}]})",
		R"({"default": "a", "profiles": [{"cylinders": 6}]})",
		R"({"default": "a", "profiles": [{"id": "a", "turbo": "yes"}]})",
		R"({"default": "a", "profiles": [{"id": "a", "engine_brake": "jake"}]})",
		R"({"default": "a", "profiles": [{"id": "a", "reverse_alert": "siren"}]})",
		R"({"default": "a", "profiles": [{"id": "a", "exhaust_formant_hz": [80, 160]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "bank_gain": [1.0]}]})",
		R"({"default": "a", "profiles": [{"id": "a", "idle_rpm": "600"}]})",
		R"({"default": "a", "profiles": [{"id": "a", "seed": -1}]})",
		R"({"default": "a", "profiles": [{"id": "a"}], "vehicles": {"v": 3}})",
		R"({"default": "a", "profiles": [{"id": "a"}], "extra": 1})",
	};
	for (const char* T : Bad)
	{
		EngineSounds S; std::string E;
		const bool bOk = ParseEngineSounds(T, S, E);
		HTS_CHECK_MSG(!bOk, std::string("accepted: ") + T);
		HTS_CHECK_MSG(bOk || !E.empty(), std::string("no message for: ") + T);
	}
}

HTS_TEST(AudProfiles_Parser_Survives_Hostile_Text)
{
	// deep nesting, random bytes, a huge array: a refusal or a clamp, never a crash
	std::string Deep(5000, '['); Deep += std::string(5000, ']');
	std::string Junk;
	uint32_t R = 12345u;
	for (int I = 0; I < 1 << 20; ++I) { R ^= R << 13; R ^= R >> 17; R ^= R << 5; Junk.push_back(static_cast<char>(R & 0xFF)); }
	std::string Huge = R"({"default": "a", "profiles": [{"id": "a", "firing_order": [)";
	for (int I = 0; I < 200000; ++I) Huge += I ? ",1" : "1";
	Huge += "]}]}";
	for (const std::string& T : { Deep, Junk, Huge })
	{
		EngineSounds S; std::string E;
		HTS_CHECK(!ParseEngineSounds(T, S, E));
	}
	// numbers of the right type but absurd: accepted, then the sanitiser makes them livable and the synthesiser renders them
	const std::string Odd = R"({"default": "a", "profiles": [{"id": "a", "cylinders": 8, "idle_rpm": 1e300, "governor_rpm": -5, "clatter": 7, "bank_delay_ms": 1e6, "bank_gain": [-3, 1e9],
		"cylinder_spread": 9, "transfer_teeth": -4, "gear_teeth": 1e12, "exhaust_formant_hz": [0, -1, 1e9], "cab_boom_hz": 0, "turbo_spool_s": 0, "top_gear": 999, "direct_gear": -3}]})";
	EngineSounds S; std::string E;
	HTS_REQUIRE(ParseEngineSounds(Odd, S, E));
	const EngineProfile P = Sanitise(*S.Find("a"));
	HTS_CHECK(P.IdleRpm >= 200.0 && P.IdleRpm <= 3000.0);
	HTS_CHECK(P.GovernorRpm >= 1.5 * P.IdleRpm);
	HTS_CHECK(P.Clatter <= 1.0);
	HTS_CHECK(P.BankDelayMs >= 0.0 && P.BankDelayMs <= 5.0);
	HTS_CHECK(P.BankGain[0] >= 0.0 && P.BankGain[1] <= 1.5);
	HTS_CHECK(P.CylinderSpread >= 0.0 && P.CylinderSpread <= 0.5);
	HTS_CHECK(P.TransferTeeth == 0.0 || (P.TransferTeeth >= 8.0 && P.TransferTeeth <= 90.0));
	HTS_CHECK(P.TopGear <= 20 && P.DirectGear >= 0);
	const std::vector<float> X = Hold(*S.Find("a"), 1500.f, 0.8f, 0.5);       // the raw profile straight into the synthesiser: it must sanitise too
	float Mx = 0.f;
	bool bFinite = true;
	for (float V : X) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite && Mx <= 1.f);
	// a raw profile with a broken firing order and banks out of range (built in code, never parsed)
	EngineProfile Raw = MakeHeavy6();
	Raw.Cylinders = 8;
	for (int I = 0; I < MaxCylinders; ++I) { Raw.FiringOrder[I] = 99; Raw.Bank[I] = -7; }
	Raw.BankGain[1] = std::nan(""); Raw.BankDelayMs = std::nan("");
	const EngineProfile Clean = Sanitise(Raw);
	for (int K = 0; K < 8; ++K) { HTS_CHECK_EQ(FiringCylinder(Clean, K), K + 1); HTS_CHECK(Clean.Bank[K] == 0 || Clean.Bank[K] == 1); }
	const std::vector<float> Y = Hold(Raw, 2000.f, 1.f, 0.5);
	for (float V : Y) bFinite = bFinite && std::isfinite(V);
	HTS_CHECK(bFinite);
	// twelve cylinders, the longest bank delay, the synthesiser's top rpm: more pulses in flight than its queue holds (they fall back to the instant path), also as a traffic voice
	EngineProfile V12 = Yak();
	V12.Cylinders = 12;
	for (int I = 0; I < MaxCylinders; ++I) { V12.FiringOrder[I] = I + 1; V12.Bank[I] = I % 2; }
	V12.BankDelayMs = 5.0;
	for (bool bLightVoice : { false, true })
	{
		VehicleSynth S12(V12, PrFs, bLightVoice);
		std::vector<float> Buf(2 * 480);
		float Peak = 0.f;
		for (int C = 0; C < 100; ++C)
		{
			S12.Render(Buf.data(), 480, Steady(12000.f, 1.f));
			for (float V : Buf) { bFinite = bFinite && std::isfinite(V); Peak = std::max(Peak, std::fabs(V)); }
		}
		HTS_CHECK(bFinite && Peak <= 1.f);
		HTS_CHECK(S12.FiringsRendered() > 1100);      // 12000 rpm x 12 / 120 = 1200 a second
	}
}

HTS_TEST(AudProfiles_The_Switch_Changes_The_Firing_Frequency)
{
	const EngineSounds S = Sounds();
	const EngineProfile Y = Yak(), H = *S.Find("inline6_turbo_heavy");
	for (float Rpm : { 700.f, 1000.f, 1600.f })
	{
		for (const EngineProfile* P : { &Y, &H })
		{
			const std::vector<float> X = Hold(*P, Rpm, 0.6f, 2.0);
			const size_t N = 65536;
			const std::vector<double> M = AudTest::Spectrum(X, X.size() - N, N);
			const double Fire = Rpm / 60.0 * P->Cylinders / 2.0;
			const double Share = AudTest::HarmonicShare(M, PrFs, N, Rpm / 120.0, 1500.0, 0.03);
			HTS_CHECK_MSG(Share > 0.85, std::to_string(P->Cylinders) + " cyl at " + std::to_string(Rpm) + ": crank-cycle comb share " + std::to_string(Share));
			// the firing order is the strongest crank-cycle order of the lower band
			const double Df = AudTest::BinHz(PrFs, N);
			const double OnFire = AudTest::BandEnergy(M, PrFs, N, Fire - 2 * Df, Fire + 2 * Df);
			double Best = 0.0;
			for (int K = 1; K * Rpm / 120.0 < 1.6 * Fire; ++K)
				if (K % P->Cylinders) Best = std::max(Best, AudTest::BandEnergy(M, PrFs, N, K * Rpm / 120.0 - 2 * Df, K * Rpm / 120.0 + 2 * Df));
			HTS_CHECK_MSG(OnFire > Best, std::to_string(P->Cylinders) + " cyl at " + std::to_string(Rpm) + ": the firing order " + std::to_string(Fire) + " Hz is not the strongest");
			if (HtsTest::G.bVerbose) std::printf("    %d cyl %5.0f rpm: firing %.1f Hz, %.1f dB over the strongest other order, comb share %.1f %%\n", P->Cylinders, Rpm, Fire, 10.0 * std::log10(OnFire / std::max(Best, 1e-30)), 100.0 * Share);
		}
	}
}

HTS_TEST(AudProfiles_The_Banks_Make_The_V8_Burble)
{
	const EngineSounds S = Sounds();
	const EngineProfile Y = Yak();
	EngineProfile Even = Y;                      // the same V8 with two identical banks: only the cylinder spread is left
	Even.BankGain[0] = Even.BankGain[1] = 1.0; Even.BankDelayMs = 0.0;
	const EngineProfile H = *S.Find("inline6_turbo_heavy");
	for (float Rpm : { 600.f, 1000.f, 1500.f })
	{
		const double Burble = SubOrderDb(Y, Rpm), Smooth = SubOrderDb(Even, Rpm), Six = SubOrderDb(H, Rpm);
		if (HtsTest::G.bVerbose) std::printf("    %5.0f rpm: sub-firing orders against the firing orders: Yak V8 %.1f dB, V8 with even banks %.1f dB, inline six %.1f dB\n", Rpm, Burble, Smooth, Six);
		// the bank numbers (gain 0.5, 0.6 ms) are judgement values tuned to these bounds (2026-10-27: +5.2 / +6.1 / +8.0 dB over even banks, +2.7 / +2.1 / +10.1 dB over the six, firing
		// orders 4.8 / 7.2 / 0.4 dB ahead); a longer delay notches the firing orders where the two pipes meet out of phase (1.2 ms: at 417 Hz) and the burble swamps the note above 1500 rpm
		HTS_CHECK_MSG(Burble > Smooth + 5.0, "the banks add the burble at " + std::to_string(Rpm));
		HTS_CHECK_MSG(Burble > Six + 2.0, "the V8 is lumpier than the six at " + std::to_string(Rpm));
		HTS_CHECK_MSG(Burble < 0.0, "but the firing orders still lead at " + std::to_string(Rpm));
	}
}

HTS_TEST(AudProfiles_No_Turbo_Means_No_Boost)
{
	const EngineSounds S = Sounds();
	for (const EngineProfile* P : { S.ForVehicle("heavy_kraz250"), S.Find("inline6_turbo_heavy") })
	{
		HTS_REQUIRE(P != nullptr);
		VehicleAudioLogic L(*P);
		AudioIn In;
		In.bIgnition = true; In.Rpm = 1900.0; In.Throttle = 1.0; In.Gear = 3; In.SpeedMs = 8.0; In.bParkingBrake = false;
		float MaxBoost = 0.f;
		for (int F = 0; F < 600; ++F) MaxBoost = std::max(MaxBoost, L.Update(In, 1.0 / 60.0).Synth.Boost);
		if (P->bTurbo) HTS_CHECK(MaxBoost > 0.5f);
		else HTS_CHECK_EQ(MaxBoost, 0.f);
	}
}

HTS_TEST(AudProfiles_Low_Range_Whines_Through_The_Transfer_Box)
{
	const EngineSounds S = Sounds();
	const EngineProfile Y = Yak();
	auto Run = [](const EngineProfile& P, bool bLow, double Ratio, double Rpm)
	{
		VehicleAudioLogic L(P);
		AudioIn In;
		In.bIgnition = true; In.Rpm = Rpm; In.Throttle = 0.8; In.Gear = 1; In.GearRatio = Ratio; In.bLowRange = bLow; In.SpeedMs = 2.0; In.bParkingBrake = false;
		SynthParams Q;
		for (int F = 0; F < 120; ++F) Q = L.Update(In, 1.0 / 60.0).Synth;
		return Q;
	};
	const SynthParams Low = Run(Y, true, 5.26, 1500.0);
	HTS_CHECK(Low.TransferWhineGain > 0.1f);
	HTS_CHECK_NEAR(Low.TransferWhineHz, Y.TransferTeeth * 1500.0 / 5.26 / 60.0, 1.0);
	HTS_CHECK(Run(Y, false, 5.26, 1500.0).TransferWhineGain < 0.01f);                  // high range: the box is quiet
	HTS_CHECK(Run(*S.Find("inline6_turbo_heavy"), true, 5.26, 1500.0).TransferWhineGain == 0.f);    // no transfer box, nothing
	for (double Bad : { 0.0, -3.0, std::nan(""), 1e300, -1e300 })
	{
		const SynthParams Q = Run(Y, true, Bad, 1500.0);
		HTS_CHECK(std::isfinite(Q.TransferWhineHz) && std::isfinite(Q.TransferWhineGain));
		HTS_CHECK(Q.TransferWhineHz >= 0.f && Q.TransferWhineHz < 20000.f);
	}
	// the synthesiser plays it: energy at its frequency with the whine on, none without
	auto Tone = [&](float Gain)
	{
		VehicleSynth Sy(Y, PrFs);
		SynthParams Q = Steady(1500.f, 0.5f);
		Q.TransferWhineHz = 618.75f; Q.TransferWhineGain = Gain;     // half way between two crank-cycle orders of 1500 rpm (12.5 Hz apart)
		std::vector<float> L, Buf(960);
		for (int C = 0; C < 200; ++C) { Sy.Render(Buf.data(), 480, Q); for (int I = 0; I < 480; ++I) L.push_back(Buf[2 * I]); }
		const size_t N = 32768;
		const std::vector<double> M = AudTest::Spectrum(L, L.size() - N, N);
		return AudTest::BandEnergy(M, PrFs, N, 616.0, 621.5);
	};
	HTS_CHECK(Tone(0.6f) > 10.0 * Tone(0.f));
}

HTS_TEST(AudProfiles_Yak_Highlight_Tells_Its_Story)
{
	const EngineProfile P = Yak();
	VehicleSpecNumbers YakSpec;
	std::string SpecError;
	HTS_REQUIRE(ReadCatalogueSpec(RepoFile("Data/Vehicles/catalogue.json"), "heavy_kraz250", YakSpec, SpecError));           // the gearing of the drive: the physics session's
	std::vector<HighlightFrame> Tr;
	const std::vector<float> Synth = RenderHighlight(P, PrFs, nullptr, HighlightScript::Yak, &Tr, &YakSpec);
	HTS_REQUIRE(Synth.size() == static_cast<size_t>(60 * PrFs) * 2);
	HTS_REQUIRE(Tr.size() == 3600);
	float Mx = 0.f;
	bool bFinite = true;
	for (float V : Synth) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite && Mx <= 1.f);
	// the gears of the pull-away come in order 1..5, low range is used with a gear in, the box whines only there, the turbo never boosts, the exhaust brake works the descent
	std::vector<int> Gears;
	float MaxBoost = 0.f, WhineLow = 0.f, WhineHigh = 0.f, MaxEb = 0.f;
	int LastLow = -1000;
	for (int F = 0; F < 3600; ++F)
	{
		const HighlightFrame& H = Tr[F];
		if (H.Gear > 0 && !H.bLowRange && (Gears.empty() || Gears.back() != H.Gear) && F < 1800) Gears.push_back(H.Gear);
		MaxBoost = std::max(MaxBoost, H.Boost);
		if (H.bLowRange) { LastLow = F; if (H.Gear > 0) WhineLow = std::max(WhineLow, H.TransferWhineGain); }
		else if (F - LastLow > 60) WhineHigh = std::max(WhineHigh, H.TransferWhineGain);
		MaxEb = std::max(MaxEb, H.EngineBrake);
	}
	HTS_REQUIRE(Gears.size() >= 5);
	for (int G = 0; G < 5; ++G) HTS_CHECK_EQ(Gears[G], G + 1);
	HTS_CHECK_EQ(MaxBoost, 0.f);
	HTS_CHECK(WhineLow > 0.2f);
	HTS_CHECK(WhineHigh < 0.01f);
	HTS_CHECK(MaxEb > 0.5f);
	HTS_CHECK(SegRmsP(Synth, 0.0, 0.9) < 1e-4);                                // key off
	HTS_CHECK(SegRmsP(Synth, 4.0, 7.5) > 1e-3);                                // idle
	HTS_CHECK(SegRmsP(Synth, 10.0, 20.0) > 2.0 * SegRmsP(Synth, 4.0, 7.5));    // pulling away
	HTS_CHECK(SegRmsP(Synth, 59.0, 60.0) < 0.2 * SegRmsP(Synth, 4.0, 7.5));    // key off at the end

	// the real recordings on top: the producer's listening files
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
	const std::vector<float> Real60 = RenderHighlight(P, PrFs, &Real, HighlightScript::Yak, nullptr, &YakSpec);
	Mx = 0.f;
	for (float V : Real60) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite && Mx <= 1.f);
	std::vector<float> Steps;
	for (size_t I = 2; I < Real60.size(); I += 2) Steps.push_back(std::fabs(Real60[I] - Real60[I - 2]));
	std::vector<float> Sorted = Steps;
	std::nth_element(Sorted.begin(), Sorted.begin() + static_cast<long>(Sorted.size() * 99 / 100), Sorted.end());
	const float P99 = Sorted[Sorted.size() * 99 / 100];
	float Worst = 0.f;
	size_t WorstAt = 0;
	for (size_t I = 0; I < Steps.size(); ++I) if (Steps[I] > Worst) { Worst = Steps[I]; WorstAt = I; }
	std::printf("    Yak hybrid highlight: largest sample step %.4f at %.3f s, 99th percentile %.4f (ratio %.1f)\n", Worst, WorstAt / PrFs, P99, Worst / std::max(P99, 1e-9f));
	HTS_CHECK_MSG(Worst < 12.f * P99, "no click in the Yak highlight");
	if (WriteWav16(Out->second + "/highlight_yak_v8.wav", Real60, static_cast<int>(PrFs), 2)) std::printf("    wrote %s/highlight_yak_v8.wav\n", Out->second.c_str());
	if (WriteWav16(Out->second + "/highlight_yak_v8_synth_only.wav", Synth, static_cast<int>(PrFs), 2)) std::printf("    wrote %s/highlight_yak_v8_synth_only.wav\n", Out->second.c_str());
	if (HtsTest::G.bVerbose)
		for (double T = 0.0; T < 60.0; T += 3.0)
			std::printf("    %4.0f s  hybrid rms %6.1f dBFS   synth only %6.1f dBFS   gear %d%s rpm %4.0f\n", T, AudTest::Db(SegRmsP(Real60, T, T + 3.0)), AudTest::Db(SegRmsP(Synth, T, T + 3.0)),
				Tr[static_cast<size_t>(T * 60)].Gear, Tr[static_cast<size_t>(T * 60)].bLowRange ? " low" : "", Tr[static_cast<size_t>(T * 60)].Rpm);
}
