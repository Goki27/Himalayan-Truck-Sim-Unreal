#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "World/Core/HtsEnvAudio.h"
#include "World/Core/HtsEnvState.h"

using namespace HtsEnv;

HTS_TEST(EnvAudio_RainLoopFollowsTheIntensity)
{
	HTS_CHECK_EQ(RainLoopGain01(0.0), 0.0);
	HTS_CHECK_EQ(RainLoopGain01(-4.0), 0.0);
	HTS_CHECK(RainLoopGain01(1.0) > 0.08 && RainLoopGain01(1.0) < 0.3);   // drizzle is heard but quiet
	HTS_CHECK(RainLoopGain01(8.0) > 0.4 && RainLoopGain01(8.0) < 0.75);
	HTS_CHECK_NEAR(RainLoopGain01(60.0), 1.0, 1e-9);                      // a downpour is full
	double Prev = 0.0;
	for (double R = 0.0; R <= 100.0; R += 0.25)
	{
		const double G = RainLoopGain01(R);
		HTS_REQUIRE(G >= Prev - 1e-12 && G >= 0.0 && G <= 1.0);
		Prev = G;
	}
	HTS_CHECK(RainPitch(0.5) < RainPitch(40.0));   // heavier rain, a higher and denser sound
	HTS_CHECK(RainPitch(40.0) < 1.3 && RainPitch(0.5) > 0.8);
	HTS_CHECK(std::isfinite(RainLoopGain01(std::nan(""))));
}

HTS_TEST(EnvAudio_ListenerPlaceChangesTheRain)
{
	HTS_CHECK_EQ(RainListenerFactor(false, false), 1.0);
	HTS_CHECK(RainListenerFactor(true, false) < 1.0 && RainListenerFactor(true, false) > 0.2);    // in the cab: muffled, the roof drums
	HTS_CHECK(RainListenerFactor(false, true) < 0.2);                                              // in a tunnel: almost none
	HTS_CHECK(RainListenerFactor(true, true) <= RainListenerFactor(false, true));
}

HTS_TEST(EnvAudio_TyresHissOnWetRoadsAndCrunchOnSnow)
{
	Sample Dry;
	Sample Wet;
	Wet.Wetness = 1.0;
	Sample Puddle = Wet;
	Puddle.Puddle = 0.8;
	Sample Snow;
	Snow.SnowCover01 = 1.0;
	Snow.SnowDepthM = 0.1;
	HTS_CHECK_EQ(TyreWetHissGain01(Dry, 20.0), 0.0);
	HTS_CHECK(TyreWetHissGain01(Wet, 20.0) > 0.3);
	HTS_CHECK(TyreWetHissGain01(Puddle, 20.0) > TyreWetHissGain01(Wet, 20.0));    // standing water sprays
	HTS_CHECK(TyreWetHissGain01(Wet, 1.0) < 0.05);                               // a rolling-out truck makes no hiss
	HTS_CHECK(TyreWetHissGain01(Wet, 25.0) > TyreWetHissGain01(Wet, 8.0));
	HTS_CHECK(TyreWetHissGain01(Snow, 20.0) < TyreWetHissGain01(Wet, 20.0));      // snow is a different sound
	HTS_CHECK(TyreSnowCrunchGain01(Snow, 10.0) > 0.3);
	HTS_CHECK_EQ(TyreSnowCrunchGain01(Dry, 10.0), 0.0);
	for (double V = -5.0; V <= 40.0; V += 0.5)
	{
		HTS_REQUIRE(TyreWetHissGain01(Puddle, V) >= 0.0 && TyreWetHissGain01(Puddle, V) <= 1.0);
		HTS_REQUIRE(TyreSnowCrunchGain01(Snow, V) >= 0.0 && TyreSnowCrunchGain01(Snow, V) <= 1.0);
	}
	HTS_CHECK(std::isfinite(TyreWetHissGain01(Wet, std::nan(""))));
}

HTS_TEST(EnvAudio_WindRoarFollowsTheAirSpeed)
{
	HTS_CHECK(WindRoarGain01(0.0, 0.0, false) < 0.02);
	HTS_CHECK(WindRoarGain01(0.0, 25.0, false) > 0.3);      // 90 km/h in still air is loud outside
	HTS_CHECK(WindRoarGain01(15.0, 0.0, false) > 0.3);       // a pass gale with the truck standing is as loud
	HTS_CHECK(WindRoarGain01(0.0, 25.0, true) < WindRoarGain01(0.0, 25.0, false));   // the cab shuts it out
	double Prev = 0.0;
	for (double V = 0.0; V <= 60.0; V += 1.0)
	{
		const double G = WindRoarGain01(5.0, V, false);
		HTS_REQUIRE(G >= Prev - 1e-12 && G <= 1.0);
		Prev = G;
	}
}

HTS_TEST(EnvAudio_ThunderIsLateDullAndQuietWhenFar)
{
	HTS_CHECK_NEAR(ThunderDelayS(343.0), 1.0, 1e-9);
	HTS_CHECK_NEAR(ThunderDelayS(3430.0), 10.0, 1e-9);
	HTS_CHECK(ThunderGain01(400.0) > 0.9);
	HTS_CHECK(ThunderGain01(9000.0) < 0.35 && ThunderGain01(9000.0) > 0.05);
	HTS_CHECK(ThunderLowPassHz(400.0) > ThunderLowPassHz(9000.0));
	HTS_CHECK(ThunderLowPassHz(9000.0) > 300.0 && ThunderLowPassHz(400.0) <= 16000.0);
	double PrevG = 2.0, PrevF = 1e9;
	for (double D = 100.0; D <= 12000.0; D += 100.0)
	{
		HTS_REQUIRE(ThunderGain01(D) <= PrevG + 1e-12);
		HTS_REQUIRE(ThunderLowPassHz(D) <= PrevF + 1e-9);
		PrevG = ThunderGain01(D);
		PrevF = ThunderLowPassHz(D);
	}
	HTS_CHECK(std::isfinite(ThunderGain01(std::nan(""))) && std::isfinite(ThunderLowPassHz(-3.0)) && std::isfinite(ThunderDelayS(std::numeric_limits<double>::infinity())));
	HTS_CHECK(ThunderDelayS(std::numeric_limits<double>::infinity()) <= 60.0);
}

HTS_TEST(EnvAudio_IntegrationWithTheWorldState)
{
	// the sounds a trailer shot gets: monsoon dusk is loud rain and hissing tyres, a clear noon is quiet
	World W;
	W.ApplyPreset(Preset::MonsoonDusk);
	SiteQuery Q;
	Q.AltitudeM = 1200.0;
	const Sample Storm = W.SampleAt(Q);
	W.ApplyPreset(Preset::ClearNoon);
	const Sample Clear = W.SampleAt(Q);
	HTS_CHECK(RainLoopGain01(Storm.RainMmH) > 0.5);
	HTS_CHECK_EQ(RainLoopGain01(Clear.RainMmH), 0.0);
	HTS_CHECK(TyreWetHissGain01(Storm, 15.0) > 0.4);
	HTS_CHECK_EQ(TyreWetHissGain01(Clear, 15.0), 0.0);
}
