// The shared engine voices of the traffic (Vehicle/Core/HtsAudTraffic.h): 24 near cars on 6 voices, the loudest win, no flapping, doppler and distance on each voice.
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudTraffic.h"

#include <cmath>
#include <set>

using namespace HtsAud;

namespace
{
	TrafficCar Car(int64_t Id, double X, double Y, double Vx = 0.0, TrafficKind K = TrafficKind::Car)
	{
		TrafficCar C;
		C.Id = Id; C.Pos[0] = X; C.Pos[1] = Y; C.Vel[0] = Vx; C.Kind = K;
		return C;
	}
}

HTS_TEST(AudTraffic_Only_The_Loudest_Get_A_Voice)
{
	TrafficVoicePool Pool(6, 180.0);
	std::vector<TrafficCar> Cars;
	for (int I = 0; I < 24; ++I) Cars.push_back(Car(I, 10.0 + 7.0 * I, 3.0));    // a queue of 24 cars, the nearest first
	TrafficListener L;
	Pool.Update(Cars, L, 1.0 / 60.0);
	HTS_CHECK_EQ(Pool.ActiveVoices(), 6);
	std::set<int64_t> Ids;
	for (const TrafficVoice& V : Pool.Voices()) if (V.CarId >= 0) Ids.insert(V.CarId);
	for (int64_t I = 0; I < 6; ++I) HTS_CHECK_MSG(Ids.count(I) == 1, "car " + std::to_string(I) + " has a voice");
	// a truck far back is louder than a car near: it can take a voice
	Cars.push_back(Car(100, 60.0, 0.0, 0.0, TrafficKind::Truck));
	Cars.back().Throttle = 1.0;
	for (int I = 0; I < 120; ++I) Pool.Update(Cars, L, 1.0 / 60.0);
	bool bTruck = false;
	for (const TrafficVoice& V : Pool.Voices()) bTruck = bTruck || V.CarId == 100;
	HTS_CHECK(bTruck);
}

HTS_TEST(AudTraffic_A_Car_Keeps_Its_Voice_No_Flapping)
{
	TrafficVoicePool Pool(2, 180.0);
	TrafficListener L;
	std::vector<TrafficCar> Cars = { Car(1, 20.0, 0.0), Car(2, 30.0, 0.0), Car(3, 30.2, 0.0) };   // cars 2 and 3 are as loud as each other
	int Changes = 0;
	int64_t Prev[2] = { -1, -1 };
	for (int F = 0; F < 600; ++F)
	{
		Cars[1].Pos[0] = 30.0 + 0.3 * std::sin(F * 0.3);      // they jostle by 0.3 m
		Cars[2].Pos[0] = 30.0 + 0.3 * std::cos(F * 0.3);
		Pool.Update(Cars, L, 1.0 / 60.0);
		for (int S = 0; S < 2; ++S) { if (F > 0 && Pool.Voices()[static_cast<size_t>(S)].CarId != Prev[S]) ++Changes; Prev[S] = Pool.Voices()[static_cast<size_t>(S)].CarId; }
	}
	HTS_CHECK_MSG(Changes == 0, "voice changes " + std::to_string(Changes));
}

HTS_TEST(AudTraffic_Doppler_Distance_And_Air)
{
	TrafficVoicePool Pool(4, 300.0);
	TrafficListener L;
	std::vector<TrafficCar> Cars = { Car(1, 50.0, 0.0, -20.0), Car(2, -50.0, 0.0, -20.0), Car(3, 200.0, 0.0, 0.0) };   // 1 comes at us at 20 m/s, 2 goes away, 3 is far
	Pool.Update(Cars, L, 1.0 / 60.0);
	const TrafficVoice* V[4] = {};
	for (const TrafficVoice& Vo : Pool.Voices()) if (Vo.CarId >= 1 && Vo.CarId <= 3) V[Vo.CarId] = &Vo;
	HTS_REQUIRE(V[1] && V[2] && V[3]);
	HTS_CHECK_NEAR(V[1]->Pitch, 343.0 / 323.0, 1e-3);
	HTS_CHECK_NEAR(V[2]->Pitch, 343.0 / 363.0, 1e-3);
	HTS_CHECK(V[3]->Gain < V[1]->Gain);
	HTS_CHECK(V[3]->LowpassHz < V[1]->LowpassHz);
	HTS_CHECK(V[1]->Params.Rpm > 500.f);                     // a car without an engine model gets an rpm from its speed
	HTS_CHECK(V[1]->Params.EngineGain > 0.f);
}

HTS_TEST(AudTraffic_Silence_Beyond_Range_And_Garbage_Is_Skipped)
{
	TrafficVoicePool Pool(6, 180.0);
	TrafficListener L;
	std::vector<TrafficCar> Cars = { Car(1, 500.0, 0.0), Car(2, std::nan(""), 0.0), Car(3, INFINITY, 0.0), Car(4, 10.0, 0.0) };
	Cars[3].Vel[0] = std::nan("");
	Cars[3].Rpm = -50.0;
	Pool.Update(Cars, L, 1.0 / 60.0);
	HTS_CHECK_EQ(Pool.ActiveVoices(), 1);
	for (const TrafficVoice& V : Pool.Voices())
	{
		HTS_CHECK(std::isfinite(V.Gain) && std::isfinite(V.Pitch) && std::isfinite(V.LowpassHz) && std::isfinite(V.Params.Rpm));
		if (V.CarId == 4) HTS_CHECK(V.Pitch == 1.f);
	}
	// the car leaves: its voice falls silent, the slot is free
	Cars.clear();
	Pool.Update(Cars, L, 1.0 / 60.0);
	HTS_CHECK_EQ(Pool.ActiveVoices(), 0);
	// a pool of zero voices does nothing and does not crash
	TrafficVoicePool None(0, 180.0);
	None.Update({ Car(1, 5.0, 0.0) }, L, 1.0 / 60.0);
	HTS_CHECK_EQ(None.ActiveVoices(), 0);
}

HTS_TEST(AudTraffic_Profiles_By_Kind)
{
	HTS_CHECK(TrafficProfile(TrafficKind::Truck).Cylinders == 6);
	HTS_CHECK(TrafficProfile(TrafficKind::Bus).Cylinders == 6);
	HTS_CHECK(TrafficProfile(TrafficKind::Car).Cylinders == 4);
	HTS_CHECK(TrafficProfile(TrafficKind::Bike).Cylinders <= 2);
	HTS_CHECK(TrafficProfile(static_cast<TrafficKind>(42)).Cylinders == 4);
}
