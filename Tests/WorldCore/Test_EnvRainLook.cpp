#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <string>

#include "TestSupport.h"
#include "World/Core/HtsEnvRainLook.h"

using namespace HtsEnv;

// 31 Oct (visual review 28): with the lamps off in rain the frame was black but for the streaks: the shader added a constant colour after the tone mapper,
// so the rain was lit by nothing. A drop emits nothing: its streak shows the light around it.
HTS_TEST(EnvRainLook_ADropShowsOnlyTheLightAroundIt)
{
	const auto Old = [](double Background, double Rain) { return Background + 0.5 * std::min(1.0, Rain) * 0.45; };   // the old overlay (green channel)
	HTS_CHECK(Old(0.0, 1.0) > 0.2);                                         // the bug: a bright streak on black
	HTS_CHECK_EQ(RainStreakPixel(0.0, 0.0, 1.0), 0.0);                        // no light: no rain to see
	HTS_CHECK_EQ(RainStreakPixel(0.3, 0.0, 0.0), 0.3);                        // no drop: the background
	HTS_CHECK_NEAR(RainStreakPixel(0.0, 0.1, 1.0), RainDropGain * 0.1, 1e-12);   // a drop in a lit halo on a dark sky: brighter than black
	HTS_CHECK(RainStreakPixel(0.02, 0.1, 0.5) > 0.02);                        // lit drops over a dark background show
	for (double Light = 0.0; Light <= 1.0; Light += 0.1)                      // more light around, a brighter streak
		HTS_CHECK(RainStreakPixel(0.05, Light + 0.1, 0.7) > RainStreakPixel(0.05, Light, 0.7));
	HTS_CHECK(RainDropGain >= 1.0 && RainDropGain <= 3.0);
}

// The streak is the drop's path during the exposure, seen in perspective: length and width fall as 1 / distance (the old layers: 2 times over 8 .. 98 m).
HTS_TEST(EnvRainLook_StreaksShrinkWithDistanceAsPerspectiveSays)
{
	HTS_CHECK_NEAR(DropFallSpeedMs(2.0), 6.55, 0.01);                         // Atlas et al. 1973 fit to Gunn and Kinzer 1949
	HTS_CHECK_NEAR(DropFallSpeedMs(1.0), 4.0, 0.1);                           // Gunn and Kinzer: about 4 m/s at 1 mm
	HTS_CHECK(DropFallSpeedMs(5.0) > 9.0 && DropFallSpeedMs(5.0) < 9.4);      // and about 9.1 m/s at 5 mm
	const double Cot = 1.0 / std::tan(30.0 * 3.14159265358979 / 180.0);     // a 60 deg vertical fov
	HTS_CHECK_NEAR(RainStreakLength(2.0, Cot), 6.55 / 30.0 * Cot / 4.0, 0.002);
	HTS_CHECK_NEAR(RainStreakLength(2.0, Cot) / RainStreakLength(18.0, Cot), 9.0, 1e-9);       // near layer to far layer: 9 times
	HTS_CHECK_NEAR(RainStreakWidth(2.0, Cot) / RainStreakWidth(6.0, Cot), 3.0, 1e-9);
	HTS_CHECK(RainStreakLength(98.0, Cot) * 1080.0 < 2.5);                    // at 98 m a streak is under 3 px of a 1080 p screen: haze, not streaks
	HTS_CHECK(RainStreakWidth(2.0, Cot) * 1080.0 < 1.5);                      // a 2 mm drop is about a pixel wide at 2 m
	HTS_CHECK(RainStreakLength(2.0, 2.0 * Cot) > RainStreakLength(2.0, Cot)); // zoomed in (narrower fov): longer streaks
	HTS_CHECK_NEAR(RainLayerNearM * RainLayerStep * RainLayerStep, 18.0, 1e-12);
}

HTS_TEST(EnvRainLook_BreakAttempts)
{
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (double D : { 0.0, -2.0, Nan, -Inf }) HTS_CHECK_EQ(DropFallSpeedMs(D), 0.0);
	HTS_CHECK_EQ(DropFallSpeedMs(Inf), 0.0);                                  // not a drop: no streak (never the fit's 9.65 m/s ceiling)
	HTS_CHECK(DropFallSpeedMs(1e6) > 9.6 && DropFallSpeedMs(1e6) <= 9.65);   // a huge but finite one: the ceiling
	for (double Dist : { 0.0, -1.0, Nan, Inf })
		for (double Cot : { 1.7, 0.0, -1.0, Nan, Inf })
		{
			const double L = RainStreakLength(Dist, Cot), W = RainStreakWidth(Dist, Cot);
			HTS_CHECK(std::isfinite(L) && L >= 0.0 && std::isfinite(W) && W >= 0.0);
		}
	for (double V : { Nan, -1.0, Inf, -Inf })
	{
		HTS_CHECK(std::isfinite(RainStreakPixel(V, 0.2, 0.5)) && RainStreakPixel(V, 0.2, 0.5) >= 0.0);
		HTS_CHECK(std::isfinite(RainStreakPixel(0.2, V, 0.5)) && RainStreakPixel(0.2, V, 0.5) >= 0.0);
		HTS_CHECK(std::isfinite(RainStreakPixel(0.2, 0.2, V)));
	}
	HTS_CHECK_EQ(RainStreakPixel(0.2, 0.4, 2.0), RainStreakPixel(0.2, 0.4, 1.0));   // coverage over 1 is 1
}

HTS_TEST(EnvRainLook_TheWeatherMaterialUsesTheSameNumbers)
{
	// one model: the HLSL of M_HTS_PP_Weather (built by the editor module from its source text) carries the core's numbers. If this fails, change both and
	// rebuild the asset (hts.wx.buildassets rebuild).
	std::string Src;
	HTS_REQUIRE(HtsWorldTest::ReadWholeFile(HtsWorldTest::ProjectFile("Source/HimalayanTruckSimEditor/HtsWeatherAssets.cpp"), Src));
	auto Has = [&](const std::string& Text) { return Src.find(Text) != std::string::npos; };
	for (const char* Line : { "float cotHalf = View.ViewToClip[1][1];", "float dm = 2.0 * pow(3.0, (float)L);", "float lenS = 0.2183 * cotHalf / (2.0 * dm);",
			 "float widS = 0.002 * cotHalf / (2.0 * dm);", "g.y -= t / (2.5 * 0.0333333) + L * 17.0;", "rainCov += on * streak * inFront * (widS / max(widS, px));",
			 "col = lerp(col, 1.6 * around, saturate(rainCov));", "around *= 0.2;" })
		HTS_CHECK_MSG(Has(Line), std::string("the HLSL rain: ") + Line);
	HTS_CHECK(!Has("col + float3(0.50, 0.55, 0.62)"));                                         // the self-lit overlay is gone
	HTS_CHECK_NEAR(DropFallSpeedMs(RainDropDiameterMm) * RainExposureS, 0.2183, 0.00005);     // v t
	HTS_CHECK_NEAR(RainDropDiameterMm * 0.001, 0.002, 1e-12);
	HTS_CHECK_NEAR(RainExposureS, 0.0333333, 1e-6);
	HTS_CHECK_EQ(RainDropGain, 1.6); HTS_CHECK_EQ(RainLayerNearM, 2.0); HTS_CHECK_EQ(RainLayerStep, 3.0);
}
