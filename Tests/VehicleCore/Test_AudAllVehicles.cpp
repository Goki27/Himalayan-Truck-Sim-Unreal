// Every vehicle of the catalogue sounds like itself (Data/Audio/engine_sounds.json, Vehicle/Core/HtsAudTraffic.h, HtsAudLogic.h, HtsAudSynth.h): each catalogue entry has a profile that fits
// its kind (two- and three-wheelers are singles without air, cars have no air brakes, buses and lorries do), a traffic vehicle shifts through its own gears without hunting and loads its
// engine by how it accelerates, a bus or lorry puffs its brakes when it stops and sometimes purges its dryer, tyre roar grows about 10 dB per doubling of speed, two cars of one model
// do not sound identical, the indicator relay ticks 90 times a minute and is a cab sound, an air-cooled engine howls with its fan.
// --set audio_out=<folder> writes traffic_parade.wav (every traffic profile passing the listener in turn) and the per-vehicle pass-bys.
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudOffline.h"
#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudTraffic.h"
#include "Vehicle/Core/HtsAudWav.h"
#include "World/Core/HtsWorldJson.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float AvFs = 48000.f;

	std::string AvFile(const std::string& Rel)
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		const std::string Root = Cut == std::string::npos ? std::string("../..") : P.substr(0, Cut);
		std::ifstream F(Root + "/" + Rel, std::ios::binary);
		std::stringstream S; S << F.rdbuf();
		return S.str();
	}

	const EngineSounds& AvSounds()
	{
		static EngineSounds S;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			std::string Error;
			bLoaded = ParseEngineSounds(AvFile("Data/Audio/engine_sounds.json"), S, Error);
			if (!bLoaded) std::printf("    engine_sounds.json: %s\n", Error.c_str());
		}
		return S;
	}

	/** Every catalogue vehicle: id -> role. */
	std::map<std::string, std::string> AvCatalogue()
	{
		const std::string T = AvFile("Data/Vehicles/catalogue.json");
		const std::regex IdRe("\n   \"id\": \"([a-z0-9_]+)\"");
		const std::regex RoleRe("\"role\": \"([A-Za-z]+)\"");
		std::vector<std::pair<size_t, std::string>> Ids;
		for (auto It = std::sregex_iterator(T.begin(), T.end(), IdRe); It != std::sregex_iterator(); ++It) Ids.emplace_back(static_cast<size_t>(It->position()), (*It)[1].str());
		std::map<std::string, std::string> Out;
		for (size_t I = 0; I < Ids.size(); ++I)
		{
			const size_t End = I + 1 < Ids.size() ? Ids[I + 1].first : T.size();
			const std::string Block = T.substr(Ids[I].first, End - Ids[I].first);
			std::smatch M;
			Out[Ids[I].second] = std::regex_search(Block, M, RoleRe) ? M[1].str() : std::string();
		}
		return Out;
	}

	const EngineProfile& Prof(const char* VehicleId)
	{
		static EngineProfile Fallback;
		const EngineProfile* P = AvSounds().ForVehicle(VehicleId);
		return P ? *P : Fallback;
	}

	/** A drivable vehicle's profile with its catalogue spec (idle, governor, gears, turbo) applied, as the game does. */
	EngineProfile ProfSpec(const char* VehicleId)
	{
		VehicleSpecNumbers Spec;
		std::string Error;
		HTS_CHECK_MSG(ReadCatalogueSpec(AvFile("Data/Vehicles/catalogue.json"), VehicleId, Spec, Error), std::string(VehicleId) + ": " + Error);
		return ApplySpec(Prof(VehicleId), Spec);
	}

	/** One car driving along +x at Speed (m/s), at X, 6 m beside the listener at the origin. */
	TrafficCar Car(int64_t Id, const EngineProfile* P, double X, double Speed)
	{
		TrafficCar C;
		C.Id = Id; C.Profile = P;
		C.Pos[0] = X; C.Pos[1] = 6.0;
		C.Vel[0] = Speed;
		C.Throttle = -1.0;           // unknown: the pool derives it from the acceleration
		return C;
	}

	/** Drives one car through Speed(t) for Seconds at 10 Hz (the glue's gather rate) and returns its voice after every step. */
	std::vector<TrafficVoice> Drive(const EngineProfile* P, double Seconds, double (*Speed)(double), double X0 = -20.0, int64_t Id = 7)
	{
		TrafficVoicePool Pool(4, 400.0);
		TrafficListener L;
		std::vector<TrafficVoice> Out;
		double X = X0;
		for (int F = 0; F < static_cast<int>(Seconds * 10.0); ++F)
		{
			const double T = F / 10.0, V = Speed(T);
			X = std::min(X, 150.0);
			std::vector<TrafficCar> Cars = { Car(Id, P, std::fmod(X + 1000.0, 300.0) - 150.0, V) };
			Pool.Update(Cars, L, 0.1);
			for (const TrafficVoice& Tv : Pool.Voices()) if (Tv.CarId == Id) Out.push_back(Tv);
			X += V * 0.1;
		}
		return Out;
	}
}

HTS_TEST(AudAll_Every_Catalogue_Vehicle_Has_A_Fitting_Profile)
{
	const EngineSounds& S = AvSounds();
	const std::map<std::string, std::string> Cat = AvCatalogue();
	HTS_REQUIRE(Cat.size() >= 30);
	for (const auto& [Id, Role] : Cat)
	{
		const bool bListed = std::find(S.VehicleIds.begin(), S.VehicleIds.end(), Id) != S.VehicleIds.end();
		HTS_CHECK_MSG(bListed, Id + " (" + Role + ") has no engine sound");
		if (!bListed) continue;
		const EngineProfile P = Sanitise(*S.ForVehicle(Id));
		HTS_CHECK_MSG(P.IdleRpm < 0.5 * P.GovernorRpm, Id + ": idle and governor");
		if (Role == "TwoWheeler" || Role == "ThreeWheeler") { HTS_CHECK_MSG(P.Cylinders == 1, Id + " is a single"); HTS_CHECK_MSG(!P.bAirBrakes, Id + " has no air"); }
		if (Role == "TrafficCar" || Role == "TrafficVan") { HTS_CHECK_MSG(P.Cylinders >= 2 && P.Cylinders <= 6, Id + " cylinders"); HTS_CHECK_MSG(!P.bAirBrakes, Id + " has hydraulic brakes"); }
		if (Role == "TrafficBus" || Role == "PlayerTruck" || Role == "Tractor") { HTS_CHECK_MSG(P.bAirBrakes, Id + " has air brakes"); HTS_CHECK_MSG(P.Cylinders >= 4, Id + " cylinders"); }
		if (Role == "TrafficCar") HTS_CHECK_MSG(P.Level < 0.7, Id + " passes quieter than a lorry");
		if (Role == "TrafficBus" || Role == "TrafficTruck") HTS_CHECK_MSG(P.Level >= 0.6, Id + " passes loud");
		HTS_CHECK_MSG(P.TopSpeedKmh >= 10.0 && P.TopSpeedKmh <= 250.0 && P.RatioSpread >= 1.5 && P.RatioSpread <= 20.0, Id + ": gearing");
	}
	for (const std::string& Id : S.VehicleIds) HTS_CHECK_MSG(Cat.count(Id) == 1, Id + " is not in the catalogue (stale entry)");
	// the character the brief asked for
	HTS_CHECK_EQ(Prof("heavy_magirus290").Cylinders, 10);
	HTS_CHECK(Prof("heavy_magirus290").FanBlades > 0.0 && !Prof("heavy_magirus290").bTurbo);
	HTS_CHECK(Prof("artic_ct680").bCompressionBrake && Prof("artic_ct680").bTurbo);
	HTS_CHECK(Prof("traffic_car_hatch_a").Cylinders == 3 && Prof("traffic_car_hatch_a").GovernorRpm >= 5500.0 && Prof("traffic_car_hatch_a").Clatter < 0.2);
	HTS_CHECK(Prof("traffic_truck_tempo_a").Cylinders == 2);
}

HTS_TEST(AudAll_Parser_Reads_And_Checks_The_Vehicle_Keys)
{
	const std::string Good = R"({"default": "a", "profiles": [{"id": "a", "cylinders": 1, "level": 0.6, "top_speed_kmh": 95, "ratio_spread": 3.1, "tyre_noise": 0.4, "air_brakes": false, "fan_blades": 10, "fan_ratio": 1.7}]})";
	EngineSounds S; std::string E;
	HTS_REQUIRE(ParseEngineSounds(Good, S, E));
	const EngineProfile& P = *S.Find("a");
	HTS_CHECK_NEAR(P.Level, 0.6, 1e-12); HTS_CHECK_NEAR(P.TopSpeedKmh, 95.0, 1e-12); HTS_CHECK_NEAR(P.RatioSpread, 3.1, 1e-12); HTS_CHECK_NEAR(P.TyreNoise, 0.4, 1e-12);
	HTS_CHECK(!P.bAirBrakes); HTS_CHECK_NEAR(P.FanBlades, 10.0, 1e-12); HTS_CHECK_NEAR(P.FanRatio, 1.7, 1e-12);
	for (const char* Bad : { R"({"default": "a", "profiles": [{"id": "a", "air_brakes": "no"}]})", R"({"default": "a", "profiles": [{"id": "a", "level": "loud"}]})" })
	{
		EngineSounds B; std::string Be;
		HTS_CHECK_MSG(!ParseEngineSounds(Bad, B, Be), Bad);
	}
	// absurd numbers are clamped
	EngineProfile Odd;
	Odd.Level = 1e9; Odd.TopSpeedKmh = -4.0; Odd.RatioSpread = std::nan(""); Odd.TyreNoise = -1.0; Odd.FanBlades = 1e6; Odd.FanRatio = -2.0;
	const EngineProfile C = Sanitise(Odd);
	HTS_CHECK(C.Level > 0.0 && C.Level <= 1.5);
	HTS_CHECK(C.TopSpeedKmh >= 10.0 && C.TopSpeedKmh <= 250.0);
	HTS_CHECK(C.RatioSpread >= 1.5 && C.RatioSpread <= 20.0);
	HTS_CHECK(C.TyreNoise >= 0.0 && C.TyreNoise <= 2.0);
	HTS_CHECK(C.FanBlades == 0.0 || C.FanBlades <= 40.0);
}

HTS_TEST(AudAll_Traffic_Shifts_Up_Through_Its_Own_Gears)
{
	for (const char* Id : { "traffic_car_hatch_a", "traffic_bus_hill_a", "traffic_truck_lorry_open_a", "traffic_bike_sport_a", "traffic_autorickshaw_a", "traffic_bike_commuter_a" })
	{
		const EngineProfile& P = Prof(Id);
		const double Vtop = P.TopSpeedKmh / 3.6;
		static double Top;
		Top = Vtop;
		const std::vector<TrafficVoice> V = Drive(&P, 40.0, [](double T) { return std::min(Top * 0.95, T * Top / 30.0); });
		HTS_REQUIRE(V.size() > 300);
		int Changes = 0, Down = 0, MaxGear = 0;
		float MinRpm = 1e9f, MaxRpm = 0.f;
		for (size_t I = 1; I < V.size(); ++I)
		{
			if (V[I].Gear != V[I - 1].Gear) { ++Changes; if (V[I].Gear < V[I - 1].Gear) ++Down; }
			MaxGear = std::max(MaxGear, V[I].Gear);
			MinRpm = std::min(MinRpm, V[I].Params.Rpm); MaxRpm = std::max(MaxRpm, V[I].Params.Rpm);
		}
		const EngineProfile S = Sanitise(P);
		HTS_CHECK_MSG(Down == 0, std::string(Id) + ": no downshift while accelerating");
		HTS_CHECK_MSG(MaxGear >= S.TopGear - 1, std::string(Id) + ": reaches its top gears, got " + std::to_string(MaxGear) + " of " + std::to_string(S.TopGear));
		HTS_CHECK_MSG(Changes == MaxGear - 1, std::string(Id) + ": one change per gear");
		HTS_CHECK_MSG(MinRpm >= 0.95 * S.IdleRpm && MaxRpm <= 1.02 * S.GovernorRpm, std::string(Id) + ": rpm in its range");
		if (HtsTest::G.bVerbose) std::printf("    %-28s %d gears, %d changes, rpm %.0f..%.0f (idle %.0f, governor %.0f)\n", Id, S.TopGear, Changes, MinRpm, MaxRpm, S.IdleRpm, S.GovernorRpm);
	}
}

HTS_TEST(AudAll_Traffic_Does_Not_Hunt_At_A_Steady_Speed)
{
	// a car holding a speed right at a shift point, with the jitter of the traffic core's speed: it settles in one gear
	for (const char* Id : { "traffic_car_hatch_b", "traffic_bus_city_a", "traffic_truck_goods_b" })
	{
		const EngineProfile& P = Prof(Id);
		static double Hold;
		Hold = P.TopSpeedKmh / 3.6 * 0.45;
		const std::vector<TrafficVoice> V = Drive(&P, 60.0, [](double T) { return Hold * (1.0 + 0.02 * std::sin(7.0 * T) + 0.01 * std::sin(23.0 * T)); });
		HTS_REQUIRE(V.size() > 500);
		int Changes = 0;
		for (size_t I = 100; I < V.size(); ++I) Changes += V[I].Gear != V[I - 1].Gear;
		HTS_CHECK_MSG(Changes == 0, std::string(Id) + ": " + std::to_string(Changes) + " gear changes at a steady speed");
	}
}

HTS_TEST(AudAll_Traffic_Load_Follows_The_Acceleration)
{
	const EngineProfile& P = Prof("traffic_car_suv_b");
	auto FuelAt = [&](double (*Speed)(double))
	{
		const std::vector<TrafficVoice> V = Drive(&P, 6.0, Speed);
		return V.back().Params.Fuel;
	};
	const float Accel = FuelAt([](double T) { return 8.0 + 1.5 * T; });
	const float Cruise = FuelAt([](double) { return 15.0; });
	const float Brake = FuelAt([](double T) { return 20.0 - 2.0 * T; });
	HTS_CHECK_MSG(Accel > Cruise + 0.15f, "accelerating " + std::to_string(Accel) + " cruising " + std::to_string(Cruise));
	HTS_CHECK_MSG(Brake < Cruise, "braking " + std::to_string(Brake));
	// a shift is a short dip of the load
	const std::vector<TrafficVoice> V = Drive(&P, 20.0, [](double T) { return T * 1.6; });
	bool bDip = false;
	for (size_t I = 1; I < V.size(); ++I) if (V[I].Gear > V[I - 1].Gear) bDip = bDip || V[I].Params.Fuel < 0.2f;
	HTS_CHECK(bDip);
}

HTS_TEST(AudAll_Heavy_Traffic_Puffs_Its_Brakes_At_A_Stop)
{
	auto Hisses = [](const char* Id, int Stops)
	{
		const EngineProfile& P = Prof(Id);
		TrafficVoicePool Pool(2, 400.0);
		TrafficListener L;
		uint32_t Last = 0, Count = 0;
		bool bFirst = true;
		for (int S = 0; S < Stops; ++S)
			for (int F = 0; F < 300; ++F)        // 30 s: 10 s at 12 m/s, braking to a stop in 6 s, 14 s standing
			{
				const double T = F / 10.0;
				const double V = T < 10.0 ? 12.0 : (T < 16.0 ? 12.0 - 2.0 * (T - 10.0) : 0.0);
				std::vector<TrafficCar> Cars = { Car(1000 + S, &P, 10.0, V) };
				Cars[0].Id = 42;
				Pool.Update(Cars, L, 0.1);
				const uint32_t H = Pool.Voices()[0].Params.AirHissCount;
				if (!bFirst && H != Last) Count += H - Last;
				Last = H; bFirst = false;
			}
		return Count;
	};
	const uint32_t Bus = Hisses("traffic_bus_hill_a", 20), CarH = Hisses("traffic_car_hatch_a", 20);
	HTS_CHECK_EQ(CarH, 0u);
	HTS_CHECK_MSG(Bus >= 20u && Bus <= 36u, "20 stops: 20 puffs and some dryer purges, got " + std::to_string(Bus));
}

HTS_TEST(AudAll_Tyre_Roar_Grows_About_10_dB_Per_Doubling)
{
	const EngineProfile& P = Prof("traffic_car_hatch_c");
	auto TyreAt = [&](double Kmh)
	{
		static double V;
		V = Kmh / 3.6;
		return Drive(&P, 3.0, [](double) { return V; }).back().Params.Tyre[0];
	};
	const double Db = AudTest::Db(TyreAt(80.0) / std::max(1e-9f, TyreAt(40.0)));
	HTS_CHECK_MSG(Db > 8.0 && Db < 12.5, "40 -> 80 km/h: " + std::to_string(Db) + " dB");
	HTS_CHECK(TyreAt(0.0) < 1e-3f);
	// a lorry's tyres roar louder than a car's at the same speed
	const EngineProfile& Lorry = Prof("traffic_truck_lorry_open_a");
	static double V60 = 60.0 / 3.6;
	const float LorryTyre = Drive(&Lorry, 3.0, [](double) { return V60; }).back().Params.Tyre[0];
	const float CarTyre = Drive(&P, 3.0, [](double) { return V60; }).back().Params.Tyre[0];
	HTS_CHECK(LorryTyre > 1.3f * CarTyre);
}

HTS_TEST(AudAll_Two_Cars_Of_One_Model_Differ_And_Use_Their_Profile)
{
	const EngineProfile& Hatch = Prof("traffic_car_hatch_a");
	const EngineProfile& Bus = Prof("traffic_bus_city_a");
	TrafficVoicePool Pool(4, 400.0);
	TrafficListener L;
	std::vector<TrafficCar> Cars = { Car(1, &Hatch, 10.0, 10.0), Car(2, &Hatch, -10.0, 10.0), Car(3, &Bus, 20.0, 8.0) };
	Pool.Update(Cars, L, 0.1);
	const TrafficVoice *A = nullptr, *B = nullptr, *C = nullptr;
	for (const TrafficVoice& V : Pool.Voices()) { if (V.CarId == 1) A = &V; if (V.CarId == 2) B = &V; if (V.CarId == 3) C = &V; }
	HTS_REQUIRE(A && B && C);
	HTS_CHECK_EQ(A->Profile.Cylinders, Hatch.Cylinders);
	HTS_CHECK_EQ(C->Profile.Cylinders, Bus.Cylinders);
	HTS_CHECK(A->Profile.Seed != B->Profile.Seed);
	// a car with no profile falls back to its kind
	TrafficCar K = Car(9, nullptr, 5.0, 5.0);
	K.Kind = TrafficKind::Bike;
	Pool.Update({ K }, L, 0.1);
	for (const TrafficVoice& V : Pool.Voices()) if (V.CarId == 9) HTS_CHECK_EQ(V.Profile.Cylinders, TrafficProfile(TrafficKind::Bike).Cylinders);
}

HTS_TEST(AudAll_Indicator_Ticks_90_Times_A_Minute_In_The_Cab)
{
	// AIS-008 / UN R48: 90 +- 30 flashes a minute; the relay ticks when the lamp comes on and tocks when it goes off
	auto Clicks = [](int Indicator, bool bHazards, int View, double& GainOut)
	{
		VehicleAudioLogic L(MakeHeavy6());
		AudioIn In;
		In.bIgnition = true; In.Rpm = 600.0; In.Indicator = Indicator; In.bHazards = bHazards; In.View = View;
		int N = 0;
		uint32_t Last = 0;
		GainOut = 0.0;
		for (int F = 0; F < 600; ++F)
		{
			const AudioOut& O = L.Update(In, 1.0 / 60.0);
			if (F > 0 && O.Synth.ClickCount != Last) { ++N; GainOut = O.Synth.ClickGain; HTS_CHECK(O.Events.IndicatorClick); }
			Last = O.Synth.ClickCount;
		}
		return N;
	};
	double GIn = 0.0, GOut = 0.0, G = 0.0;
	const int Left = Clicks(-1, false, 1, GIn);
	HTS_CHECK_MSG(Left >= 28 && Left <= 31, "10 s of the left indicator: " + std::to_string(Left) + " clicks");
	HTS_CHECK_EQ(Clicks(0, false, 1, G), 0);
	HTS_CHECK(Clicks(0, true, 1, G) >= 28);
	Clicks(1, false, 2, GOut);
	HTS_CHECK_MSG(GIn > 4.0 * GOut, "the relay is a cab sound");
	// the synthesiser plays the tick: a short burst between 1.5 and 4 kHz
	VehicleSynth S(MakeHeavy6(), AvFs);
	SynthParams Q;
	Q.Master = 1.f; Q.DistanceGain = 1.f; Q.Interior = 1.f;
	std::vector<float> Buf(2 * 4800);
	S.Render(Buf.data(), 4800, Q);
	Q.ClickCount = 1; Q.ClickGain = 0.3f; Q.bClickOn = true;
	S.Render(Buf.data(), 4800, Q);
	std::vector<float> Lft(4800);
	for (int I = 0; I < 4800; ++I) Lft[I] = Buf[2 * I];
	const double Early = AudTest::Rms(Lft, 0, 960), Late = AudTest::Rms(Lft, 3840, 960);
	HTS_CHECK_MSG(Early > 0.003 && Late < 0.1 * Early, "tick " + std::to_string(Early) + " tail " + std::to_string(Late));
}

HTS_TEST(AudAll_The_Air_Cooled_V10_Howls_With_Its_Fan)
{
	const EngineProfile& P = Prof("heavy_magirus290");
	HTS_REQUIRE(P.FanBlades > 0.0 && P.FanRatio > 0.0);
	const float Rpm = 1800.f;
	const double FanHz = P.FanBlades * P.FanRatio * Rpm / 60.0;
	auto Band = [&](const EngineProfile& Pr)
	{
		VehicleSynth S(Pr, AvFs);
		SynthParams Q;
		Q.Rpm = Rpm; Q.Fuel = 0.6f; Q.Fire = 1.f; Q.EngineGain = 0.8f; Q.Master = 1.f; Q.DistanceGain = 1.f;
		std::vector<float> L, Buf(960);
		for (int C = 0; C < 200; ++C) { S.Render(Buf.data(), 480, Q); for (int I = 0; I < 480; ++I) L.push_back(Buf[2 * I]); }
		const size_t N = 32768;
		const std::vector<double> M = AudTest::Spectrum(L, L.size() - N, N);
		return AudTest::BandEnergy(M, AvFs, N, FanHz - 4.0, FanHz + 4.0);
	};
	EngineProfile NoFan = P;
	NoFan.FanBlades = 0.0;
	HTS_CHECK_MSG(Band(P) > 4.0 * Band(NoFan), "fan blade-pass tone at " + std::to_string(FanHz) + " Hz");
}

HTS_TEST(AudAll_Traffic_Parade_Passes_Every_Traffic_Model)
{
	// one of each traffic model of the catalogue passes the listener (the buses and the lorries stop beside him); the loudest moment of a pass is when it is nearest
	const std::map<std::string, std::string> Cat = AvCatalogue();
	std::vector<ParadeItem> Items;
	std::vector<std::string> Names;
	for (const auto& [Id, Role] : Cat)
	{
		if (Id.rfind("traffic_", 0) != 0) continue;
		const EngineProfile* P = AvSounds().ForVehicle(Id);
		if (!P) continue;
		ParadeItem It;
		It.Profile = P;
		const bool bHeavy = Role == "TrafficBus" || (Role == "TrafficTruck" && P->bAirBrakes);
		It.bStopAndGo = bHeavy;
		It.SpeedKmh = Role == "TwoWheeler" ? 60.0 : (Role == "ThreeWheeler" ? 35.0 : (bHeavy ? 35.0 : (Id.find("roller") != std::string::npos ? 8.0 : 55.0)));
		Items.push_back(It);
		Names.push_back(Id);
	}
	HTS_REQUIRE(Items.size() >= 20);
	const std::vector<float> W = RenderTrafficParade(Items, AvFs);
	size_t Expect = 0;
	for (const ParadeItem& It : Items) Expect += static_cast<size_t>((It.bStopAndGo ? 18.0 : 10.0) * 60.0) * static_cast<size_t>(AvFs / 60.f) * 2;
	HTS_REQUIRE(W.size() == Expect);
	float Mx = 0.f;
	bool bFinite = true;
	for (float V : W) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
	HTS_CHECK(bFinite && Mx <= 1.f);
	size_t At = 0;
	for (size_t K = 0; K < Items.size(); ++K)
	{
		const double Seconds = Items[K].bStopAndGo ? 18.0 : 10.0;
		const size_t Len = static_cast<size_t>(Seconds * 60.0) * static_cast<size_t>(AvFs / 60.f) * 2;
		std::vector<float> Mono(Len / 2);
		for (size_t I = 0; I < Mono.size(); ++I) Mono[I] = 0.5f * (W[At + 2 * I] + W[At + 2 * I + 1]);
		const size_t Win = static_cast<size_t>(AvFs / 4);
		double Best = 0.0; size_t BestAt = 0;
		for (size_t S = 0; S + Win <= Mono.size(); S += Win) { const double R = AudTest::Rms(Mono, S, Win); if (R > Best) { Best = R; BestAt = S; } }
		const double PeakT = (BestAt + Win / 2) / static_cast<double>(AvFs);
		HTS_CHECK_MSG(Best > 3e-3, Names[K] + " is audible: " + std::to_string(Best));
		if (!Items[K].bStopAndGo && Items[K].SpeedKmh > 20.0) HTS_CHECK_MSG(std::fabs(PeakT - 5.0) < 1.5, Names[K] + " loudest at " + std::to_string(PeakT) + " s, nearest at 5 s");
		if (HtsTest::G.bVerbose) std::printf("    %5.0f s  %-30s peak %6.1f dBFS at %4.1f s\n", At / 2.0 / AvFs, Names[K].c_str(), AudTest::Db(Best), PeakT);
		At += Len;
	}
	const auto Out = HtsTest::G.Settings.find("audio_out");
	if (Out != HtsTest::G.Settings.end() && WriteWav16(Out->second + "/traffic_parade.wav", W, static_cast<int>(AvFs), 2)) std::printf("    wrote %s/traffic_parade.wav (%zu vehicles, %.0f s)\n", Out->second.c_str(), Items.size(), W.size() / 2.0 / AvFs);
}

HTS_TEST(AudAll_Break_Traffic_With_Hostile_Motion)
{
	const EngineProfile& Bus = Prof("traffic_bus_city_a");
	TrafficListener L;
	// a bus creeping in a jam: 0 and 2 m/s every other gather for a minute. A real bus does not puff ten times a second: at most one puff per 2 s
	{
		TrafficVoicePool Pool(1, 400.0);
		uint32_t Last = 0, Puffs = 0;
		for (int F = 0; F < 600; ++F)
		{
			std::vector<TrafficCar> Cars = { Car(5, &Bus, 10.0, (F % 2) ? 2.0 : 0.0) };
			Pool.Update(Cars, L, 0.1);
			const uint32_t H = Pool.Voices()[0].Params.AirHissCount;
			if (F > 0) Puffs += H - Last;
			Last = H;
		}
		HTS_CHECK_MSG(Puffs <= 31u, "creeping bus: " + std::to_string(Puffs) + " hisses in 60 s");
	}
	// a car that teleports (the traffic core respawns it), NaN and infinite speeds, a NaN throttle, a profile full of garbage: every number stays finite and in range
	EngineProfile Junk = Bus;
	Junk.TopGear = -5; Junk.TopSpeedKmh = std::nan(""); Junk.RatioSpread = 0.0; Junk.IdleRpm = 1e9; Junk.GovernorRpm = -1.0; Junk.Level = std::nan(""); Junk.TyreNoise = 1e9;
	TrafficVoicePool Pool(4, 400.0);
	const double Bad[] = { 0.0, 1e9, -1e9, std::nan(""), INFINITY, 30.0 };
	for (int F = 0; F < 300; ++F)
	{
		std::vector<TrafficCar> Cars;
		for (int K = 0; K < 4; ++K)
		{
			TrafficCar C = Car(100 + K, K == 0 ? &Junk : (K == 1 ? &Prof("traffic_scooter_a") : &Bus), (F % 7 == 0) ? 5000.0 * K : 10.0 * K, Bad[(F + K) % 6]);
			C.Throttle = (F % 3 == 0) ? std::nan("") : -1.0;
			C.Vel[1] = Bad[(F + 2 * K) % 6];
			Cars.push_back(C);
		}
		Pool.Update(Cars, L, (F % 11 == 0) ? std::nan("") : 0.1);
		for (const TrafficVoice& V : Pool.Voices())
		{
			if (V.CarId < 0) continue;
			const SynthParams& Q = V.Params;
			HTS_CHECK(std::isfinite(Q.Rpm) && Q.Rpm >= 0.f && Q.Rpm < 20000.f);
			HTS_CHECK(std::isfinite(Q.Fuel) && Q.Fuel >= 0.f && Q.Fuel <= 1.f);
			HTS_CHECK(std::isfinite(Q.Tyre[0]) && Q.Tyre[0] >= 0.f && Q.Tyre[0] <= 1.5f);
			HTS_CHECK(std::isfinite(V.Pitch) && V.Gain >= 0.f && V.Gear >= 1 && V.Gear <= 20);
		}
	}
	// a thousand cars: the pool still takes the loudest few in a budget-friendly time
	std::vector<TrafficCar> Many;
	for (int K = 0; K < 1000; ++K) Many.push_back(Car(K, &Bus, -150.0 + 0.3 * K, 10.0));
	TrafficVoicePool Big(6, 180.0);
	Big.Update(Many, L, 0.1);
	HTS_CHECK_EQ(Big.ActiveVoices(), 6);
}

HTS_TEST(AudAll_Highlights_Of_The_Other_Player_Trucks)
{
	// the Markhor (air-cooled V10, fan howl) and the Monal (13 L six, compression brake) through the heavy drive; with loops_dir and audio_out, the listening files
	struct Truck { const char* Id; const char* File; };
	const Truck Trucks[] = { { "heavy_magirus290", "highlight_markhor_v10" }, { "artic_ct680", "highlight_monal_ct680" } };
	const auto Dir = HtsTest::G.Settings.find("loops_dir");
	const auto Out = HtsTest::G.Settings.find("audio_out");
	for (const Truck& Tk : Trucks)
	{
		const EngineProfile P = ProfSpec(Tk.Id);
		const std::vector<float> Synth = RenderHighlight(P, AvFs, nullptr);
		HTS_REQUIRE(Synth.size() == static_cast<size_t>(60 * AvFs) * 2);
		float Mx = 0.f;
		bool bFinite = true;
		for (float V : Synth) { bFinite = bFinite && std::isfinite(V); Mx = std::max(Mx, std::fabs(V)); }
		HTS_CHECK(bFinite && Mx <= 1.f);
		std::vector<float> L(Synth.size() / 2);
		for (size_t I = 0; I < L.size(); ++I) L[I] = Synth[2 * I];
		const double Idle = AudTest::Rms(L, static_cast<size_t>(4.0 * AvFs), static_cast<size_t>(3.0 * AvFs)), Pull = AudTest::Rms(L, static_cast<size_t>(12.0 * AvFs), static_cast<size_t>(8.0 * AvFs));
		HTS_CHECK_MSG(Idle > 1e-3 && Pull > 2.0 * Idle, std::string(Tk.Id) + ": idle " + std::to_string(Idle) + " pull " + std::to_string(Pull));
		if (Out == HtsTest::G.Settings.end()) continue;
		if (WriteWav16(Out->second + "/" + Tk.File + "_synth_only.wav", Synth, static_cast<int>(AvFs), 2)) std::printf("    wrote %s/%s_synth_only.wav\n", Out->second.c_str(), Tk.File);
		if (Dir == HtsTest::G.Settings.end()) continue;
		OfflineRecordings Real;
		const char* LoopNames[4] = { "EngineIdle_Loop.wav", "EngineMid_Loop.wav", "EngineRun_Loop.wav", "EngineLoad_Loop.wav" };
		for (int I = 0; I < 4; ++I) ReadWavMono(Dir->second + "/" + LoopNames[I], Real.Loop[I].Mono, Real.Loop[I].SampleRate);
		ReadWavMono(Dir->second + "/Starter_PV3S_Loop.wav", Real.StarterLoop.Mono, Real.StarterLoop.SampleRate);
		ReadWavMono(Dir->second + "/AirPuff.wav", Real.Puff.Mono, Real.Puff.SampleRate);
		ReadWavMono(Dir->second + "/AirRelease.wav", Real.Release.Mono, Real.Release.SampleRate);
		ReadWavMono(Dir->second + "/ReverseBeeper_Loop.wav", Real.Beeper.Mono, Real.Beeper.SampleRate);
		ReadWavMono(Dir->second + "/Horn_Truck.wav", Real.Horn.Mono, Real.Horn.SampleRate);
		ReadWavMono(Dir->second + "/raw/gear_shift_qubodup_157451.wav", Real.Click.Mono, Real.Click.SampleRate);
		const std::vector<float> Hybrid = RenderHighlight(P, AvFs, &Real);
		for (float V : Hybrid) bFinite = bFinite && std::isfinite(V);
		HTS_CHECK(bFinite);
		if (WriteWav16(Out->second + "/" + Tk.File + ".wav", Hybrid, static_cast<int>(AvFs), 2)) std::printf("    wrote %s/%s.wav\n", Out->second.c_str(), Tk.File);
	}
}

HTS_TEST(AudAll_Player_Trucks_Take_Their_Rpm_From_The_Catalogue)
{
	// the physics session owns the engine speeds and gears (catalogue "spec"): the sound reads them, it keeps no copy
	const std::string Cat = AvFile("Data/Vehicles/catalogue.json");
	HtsWorld::Json Root;
	std::string Error;
	HTS_REQUIRE(HtsWorld::ParseJson(AvFile("Data/Audio/engine_sounds.json"), Root, Error));
	const HtsWorld::Json* Profiles = Root.Find("profiles");
	HTS_REQUIRE(Profiles && Profiles->IsArray());
	int Drivable = 0;
	for (const auto& [Id, Role] : AvCatalogue())
	{
		if (Role != "PlayerTruck" && Role != "Tractor") continue;
		++Drivable;
		VehicleSpecNumbers Spec;
		HTS_REQUIRE(ReadCatalogueSpec(Cat, Id, Spec, Error));
		const EngineProfile P = Sanitise(ApplySpec(Prof(Id.c_str()), Spec));
		HTS_CHECK_NEAR(P.IdleRpm, Spec.IdleRpm, 1e-9);
		HTS_CHECK_NEAR(P.GovernorRpm, Spec.RedlineRpm, 1e-9);
		HTS_CHECK_EQ(P.TopGear, static_cast<int>(Spec.GearRatios.size()));
		HTS_CHECK(!P.bTurbo || Spec.bTurbo);
		// and the profile it plays carries no rpm band or gearbox of its own
		const std::string ProfileId = AvSounds().VehicleProfiles[std::find(AvSounds().VehicleIds.begin(), AvSounds().VehicleIds.end(), Id) - AvSounds().VehicleIds.begin()];
		for (const HtsWorld::Json& J : Profiles->Items)
			if (J.StringOr("id") == ProfileId)
				for (const char* Key : { "idle_rpm", "governor_rpm", "top_gear", "direct_gear" }) HTS_CHECK_MSG(J.Find(Key) == nullptr, ProfileId + " copies " + Key + " of the catalogue spec");
		if (HtsTest::G.bVerbose) std::printf("    %-22s idle %.0f governor %.0f gears %d (direct %d) turbo %d\n", Id.c_str(), P.IdleRpm, P.GovernorRpm, P.TopGear, P.DirectGear, P.bTurbo ? 1 : 0);
	}
	HTS_CHECK(Drivable >= 7);
	// the new speeds of the physics session (2026-10-27): the Markhor's V10 to 2800, the Monal's six to 2100
	HTS_CHECK(ProfSpec("heavy_magirus290").GovernorRpm > 2600.0);
	HTS_CHECK(ProfSpec("artic_ct680").GovernorRpm < 2300.0);
	// hostile catalogue text and specs: an error, or the profile's own numbers kept
	VehicleSpecNumbers S;
	HTS_CHECK(!ReadCatalogueSpec("{", "heavy_kraz250", S, Error));
	HTS_CHECK(!ReadCatalogueSpec(Cat, "no_such_vehicle", S, Error));
	HTS_CHECK(!ReadCatalogueSpec(R"({"vehicles": [{"id": "x", "spec": null}]})", "x", S, Error));
	VehicleSpecNumbers Junk;
	Junk.IdleRpm = std::nan(""); Junk.RedlineRpm = -5.0; Junk.TurboLagS = INFINITY; Junk.GearRatios = { std::nan(""), -1.0 };
	const EngineProfile Base = Prof("heavy_kraz250");
	const EngineProfile J2 = Sanitise(ApplySpec(Base, Junk));
	HTS_CHECK(std::isfinite(J2.IdleRpm) && J2.GovernorRpm > J2.IdleRpm && J2.TopGear >= 1 && std::isfinite(J2.TurboSpoolS));
}

HTS_TEST(AudAll_Scooter_Holds_Its_Rpm_On_The_Cvt)
{
	// a CVT has no gear steps: the centrifugal clutch takes up, the variator holds the engine near its power while the scooter gathers speed, then the rpm follows the road speed
	const EngineProfile& P = Prof("traffic_scooter_a");
	HTS_REQUIRE(P.bCvt);
	const std::vector<TrafficVoice> V = Drive(&P, 24.0, [](double T) { return std::min(22.0, 1.1 * T); });
	HTS_REQUIRE(V.size() > 200);
	int Changes = 0;
	float Lo = 1e9f, Hi = 0.f, Whine = 0.f;
	for (size_t I = 1; I < V.size(); ++I)
	{
		Changes += V[I].Gear != V[I - 1].Gear;
		const double T = I / 10.0;
		if (T > 3.0 && T < 12.0) { Lo = std::min(Lo, V[I].Params.Rpm); Hi = std::max(Hi, V[I].Params.Rpm); Whine = std::max(Whine, V[I].Params.GearWhineGain); }
		if (V[I].Params.GearWhineGain > 0.f) HTS_CHECK_NEAR(V[I].Params.GearWhineHz, P.GearTeeth * V[I].Params.Rpm / 60.0, 1.0);
	}
	HTS_CHECK_EQ(Changes, 0);
	HTS_CHECK_MSG(Hi < 1.25f * Lo, "variator holds the rpm: " + std::to_string(Lo) + " .. " + std::to_string(Hi));
	HTS_CHECK_MSG(Lo > 0.4f * static_cast<float>(P.GovernorRpm), "near its power, not at idle: " + std::to_string(Lo));
	HTS_CHECK(Whine > 0.05f);
	// off the throttle at the same speed the variator lets the rpm fall
	const float Pull = Drive(&P, 6.0, [](double T) { return 8.0 + 0.8 * T; }).back().Params.Rpm;
	const float Coast = Drive(&P, 6.0, [](double T) { return 13.0 - 0.8 * T; }).back().Params.Rpm;
	HTS_CHECK_MSG(Coast < 0.8f * Pull, "coast " + std::to_string(Coast) + " pull " + std::to_string(Pull));
	// a geared commuter bike does step through its gears
	const std::vector<TrafficVoice> B = Drive(&Prof("traffic_bike_commuter_a"), 24.0, [](double T) { return std::min(22.0, 1.1 * T); });
	int BikeChanges = 0;
	for (size_t I = 1; I < B.size(); ++I) BikeChanges += B[I].Gear != B[I - 1].Gear;
	HTS_CHECK(BikeChanges >= 2);
	// the light voice plays the whine
	auto Band = [&](float Gain)
	{
		VehicleSynth S(P, AvFs, true);
		SynthParams Q;
		Q.Rpm = 6000.f; Q.Fuel = 0.6f; Q.Fire = 1.f; Q.EngineGain = 0.7f; Q.Master = 1.f; Q.DistanceGain = 1.f;
		Q.GearWhineHz = 812.5f; Q.GearWhineGain = Gain;          // between two crank-cycle orders of 6000 rpm (50 Hz apart)
		std::vector<float> L, Buf(960);
		for (int C = 0; C < 200; ++C) { S.Render(Buf.data(), 480, Q); for (int I = 0; I < 480; ++I) L.push_back(Buf[2 * I]); }
		const size_t N = 32768;
		const std::vector<double> M = AudTest::Spectrum(L, L.size() - N, N);
		return AudTest::BandEnergy(M, AvFs, N, 808.0, 817.0);
	};
	HTS_CHECK(Band(0.5f) > 10.0 * Band(0.f));
}

namespace
{
	// The audio data ships with the game, so it names no maker, model or engine code (producer, 2026-10-27: nothing real remains in what ships). The real sources of every
	// number live in Docs/Research/VEHICLE_AUDIO_REFERENCE.md, which does not ship.
	// shortcut: our own word list until the physics session's shared brand-word file exists, then read that file here.
	const char* const AvBrandWords[] = {
		"kraz", "yamz", "maz", "kamaz", "zil", "magirus", "deutz", "iveco", "caterpillar", "cat", "ct", "cummins", "jacobs", "jake", "navistar", "maxxforce", "paccar",
		"kenworth", "peterbilt", "freightliner", "volvo", "scania", "daf", "renault", "mercedes", "benz", "bharatbenz", "daimler", "tata", "leyland", "ashok", "eicher",
		"mahindra", "maruti", "suzuki", "toyota", "honda", "activa", "bajaj", "pulsar", "tvs", "kia", "hyundai", "seltos", "sportage", "carens", "eeco", "starbus",
		"janbus", "splendor", "heromotocorp", "zf", "eaton", "allison", "bosch", "isuzu", "hino", "nissan", "yamaha", "enfield", "piaggio", "om", "mhawk",
		"w06dt", "2gd", "f8d", "k12", "k15", "238m2", "236n", "f10l413" };

	/** The brand words in Text: every run of letters and digits (lower case) that is a brand word, or a brand word followed by a digit ("kraz250", "ct680", "om352"). */
	std::vector<std::string> AvBrandHits(const std::string& Text)
	{
		std::vector<std::string> Hits;
		std::string Word;
		auto Check = [&]()
		{
			for (const char* B : AvBrandWords)
			{
				const size_t N = std::strlen(B);
				if (Word.compare(0, N, B) == 0 && (Word.size() == N || std::isdigit(static_cast<unsigned char>(Word[N])))) { Hits.push_back(Word); break; }
			}
			Word.clear();
		};
		for (const char C : Text)
		{
			if (std::isalnum(static_cast<unsigned char>(C))) Word += static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			else if (!Word.empty()) Check();
		}
		if (!Word.empty()) Check();
		return Hits;
	}
}

HTS_TEST(AudAll_Audio_Data_Names_No_Brand)
{
	// the word test itself: real names in any spelling hit, plain words and our own names do not
	HTS_CHECK_EQ(AvBrandHits("The Yak (KrAZ-250 class): YaMZ-238M2, Magirus-Deutz, Cat CT680, Tata 697").size(), size_t(8));   // kraz yamz 238m2 magirus deutz cat ct680 tata
	HTS_CHECK(AvBrandHits("heavy_kraz250 artic_ct680 inline6_13l_jake").size() == 3);
	HTS_CHECK(AvBrandHits("diesel_v8_na_a: an old air-cooled V10 diesel; the catalogue, a category, location, omni, zone, Yak, Markhor, Monal, hero route, a ford").empty());
	HTS_CHECK(AvBrandHits("").empty() && AvBrandHits("____--").empty());
	HTS_CHECK(AvBrandHits("TATA kraz_test \xe0\xa4\xaf\xe0\xa4\xbe\xe0\xa4\x95 Ya MZ").size() == 2);  // any case, a brand inside a key; Hindi text is no word (split spellings like Ya-MZ pass: a known limit)

	// every Data/Audio/*.json, keys and texts. A key of "vehicles" that is still a catalogue id waits for the truck id rename (the physics session renames the catalogue;
	// AudAll_Every_Catalogue_Vehicle_Has_A_Fitting_Profile then makes this map follow, and the old key stops being a catalogue id)
	std::string Root = __FILE__;
	for (char& C : Root) if (C == static_cast<char>(92)) C = '/';
	Root = Root.substr(0, Root.rfind("/Tests/VehicleCore/"));
	const std::map<std::string, std::string> Cat = AvCatalogue();
	int Files = 0;
	for (const auto& E : std::filesystem::directory_iterator(Root + "/Data/Audio"))
	{
		if (E.path().extension() != ".json") continue;
		++Files;
		std::string T = AvFile("Data/Audio/" + E.path().filename().string());
		HTS_CHECK_MSG(!T.empty(), E.path().string() + " is empty or unreadable");
		std::vector<std::string> Waiting;
		for (const auto& [Id, Role] : Cat)
			for (size_t At = T.find("\"" + Id + "\":"); At != std::string::npos; At = T.find("\"" + Id + "\":", At))
			{
				if (!AvBrandHits(Id).empty() && std::find(Waiting.begin(), Waiting.end(), Id) == Waiting.end()) Waiting.push_back(Id);
				T.replace(At, Id.size() + 3, "\"catalogue_id\":");
			}
		for (const std::string& H : AvBrandHits(T)) HTS_FAIL(E.path().filename().string() + " names \"" + H + "\"");
		for (const std::string& W : Waiting) std::printf("    note: %s keys the catalogue id %s (waits for the truck id rename)\n", E.path().filename().string().c_str(), W.c_str());
	}
	HTS_CHECK(Files >= 1);
}

HTS_TEST(AudAll_Profile_Ids_Are_Fictional_Engine_Kinds)
{
	// diesel_v8_na_a style: fuel, layout and what sets the engine apart, then a letter; the default and every vehicle's profile are such ids
	const std::regex IdRe("(diesel|petrol)(_[a-z0-9]+)+_[a-z]");
	const EngineSounds& S = AvSounds();
	HTS_REQUIRE(!S.ProfileIds.empty());
	for (const std::string& Id : S.ProfileIds) HTS_CHECK_MSG(std::regex_match(Id, IdRe), Id + " is not a fuel_layout_..._letter id");
	HTS_CHECK_MSG(std::regex_match(S.Default, IdRe), S.Default);
}
