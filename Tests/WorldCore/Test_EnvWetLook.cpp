#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <string>

#include "TestSupport.h"
#include "World/Core/HtsEnvWetLook.h"

using namespace HtsEnv;

HTS_TEST(EnvWetLook_ADryRoadIsUnchangedAndAWetRoadIsDarkerAndSmoother)
{
	const WetLook Dry = WetFilmLook(0.0, 0.0, 0.85);
	HTS_CHECK_EQ(Dry.AlbedoScale, 1.0);
	HTS_CHECK_EQ(Dry.Roughness, 0.85);
	const WetLook Wet = WetFilmLook(1.0, 0.0, 0.85);
	HTS_CHECK_NEAR(Wet.AlbedoScale, 0.62, 1e-12);            // between wet sand (0.5) and wet concrete (about 0.65) of the sources in the header
	HTS_CHECK_NEAR(Wet.Roughness, WetRoughnessFloor, 1e-12);   // a damp film on rough asphalt
	// monotonic: more film is never lighter or rougher
	double PrevA = 2.0, PrevR = 2.0;
	for (double W = 0.0; W <= 1.0001; W += 0.05)
	{
		const WetLook L = WetFilmLook(W, 0.0, 0.85);
		HTS_CHECK(L.AlbedoScale <= PrevA + 1e-12 && L.Roughness <= PrevR + 1e-12);
		PrevA = L.AlbedoScale; PrevR = L.Roughness;
	}
	// a surface that is already smoother than the film stays as smooth as it was (wet never makes anything rougher)
	HTS_CHECK_EQ(WetFilmLook(1.0, 0.0, 0.10).Roughness, 0.10);
}

HTS_TEST(EnvWetLook_APuddleIsADarkMirror)
{
	const WetLook P = WetFilmLook(1.0, 1.0, 0.85);
	HTS_CHECK_EQ(P.Roughness, PuddleRoughness);
	HTS_CHECK_NEAR(P.AlbedoScale, 0.62 * PuddleAlbedoScale, 1e-12);
	const WetLook Half = WetFilmLook(1.0, 0.5, 0.85);         // the edge of a puddle blends
	HTS_CHECK(Half.Roughness < WetRoughnessFloor && Half.Roughness > PuddleRoughness);
	HTS_CHECK(Half.AlbedoScale < 0.62 && Half.AlbedoScale > P.AlbedoScale);
}

HTS_TEST(EnvWetLook_BreakAttempts)
{
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (const double W : { NaN, Inf, -Inf, -3.0, 7.0, 1e300 })
		for (const double P : { NaN, Inf, -Inf, -3.0, 7.0 })
			for (const double R : { NaN, Inf, -Inf, -1.0, 0.0, 2.0 })
			{
				const WetLook L = WetFilmLook(W, P, R);
				HTS_CHECK(std::isfinite(L.AlbedoScale) && L.AlbedoScale > 0.2 && L.AlbedoScale <= 1.0);
				HTS_CHECK(std::isfinite(L.Roughness) && L.Roughness >= 0.0 && L.Roughness <= 1.0);
			}
}

HTS_TEST(EnvWetLook_TheMaterialFunctionUsesTheSameNumbers)
{
	// one model: the HLSL of MF_HTS_WeatherSurface (built by the editor module from its source text) carries the constants of the core. If this fails, change both and rebuild the asset (hts.wx.buildassets rebuild).
	std::string Src;
	HTS_REQUIRE(HtsWorldTest::ReadWholeFile(HtsWorldTest::ProjectFile("Source/HimalayanTruckSimEditor/HtsWeatherAssets.cpp"), Src));
	auto Has = [&](const std::string& Text) { return Src.find(Text) != std::string::npos; };
	HTS_CHECK(Has("base *= lerp(1.0, 0.62, saturate(W));"));
	HTS_CHECK(Has("rough = lerp(rough, min(rough, 0.25), saturate(W));"));
	HTS_CHECK(Has("base *= lerp(1.0, 0.45, pm);"));
	HTS_CHECK(Has("rough = lerp(rough, 0.03, pm);"));
	HTS_CHECK_NEAR(1.0 - WetAlbedoDrop, 0.62, 1e-12);
	HTS_CHECK_EQ(WetRoughnessFloor, 0.25); HTS_CHECK_EQ(PuddleAlbedoScale, 0.45); HTS_CHECK_EQ(PuddleRoughness, 0.03);
}
