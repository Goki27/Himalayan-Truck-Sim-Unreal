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
	HTS_CHECK(Has("float g = saturate(Ground.x);"));
	HTS_CHECK(Has("rough = lerp(rough, min(rough, lerp(0.25, 0.6, g)), saturate(W));"));
	HTS_CHECK(Has("float pm = saturate((P * 1.15 - n) * 6.0) * flatness * (1.0 - g);"));
	HTS_CHECK(Has("base *= lerp(1.0, 0.45, pm);"));
	HTS_CHECK(Has("rough = lerp(rough, 0.03, pm);"));
	HTS_CHECK_NEAR(1.0 - WetAlbedoDrop, 0.62, 1e-12);
	HTS_CHECK_EQ(WetRoughnessFloor, 0.25); HTS_CHECK_EQ(PuddleAlbedoScale, 0.45); HTS_CHECK_EQ(PuddleRoughness, 0.03); HTS_CHECK_EQ(GroundWetRoughnessFloor, 0.6);
}

HTS_TEST(EnvWetLook_NaturalGroundDarkensButIsNoMirror)
{
	// 31 Oct (visual review image 9: the corridor's OvercastWet ground read white like snow while its base colour was correctly darker): on the landscape the
	// road's film (roughness to 0.25) and puddles (0.03) mirrored the bright overcast sky over grass and soil. Natural ground (Ground = 1) darkens by the
	// same film, keeps its macro-roughness (GroundWetRoughnessFloor) and holds no puddles; the road (Ground = 0) is unchanged.
	const WetLook G = WetFilmLook(1.0, 1.0, 0.85, 1.0);
	HTS_CHECK_NEAR(G.AlbedoScale, 0.62, 1e-12);                 // the film's darkening, no puddle on top
	HTS_CHECK_NEAR(G.Roughness, GroundWetRoughnessFloor, 1e-12);
	HTS_CHECK(GroundWetRoughnessFloor >= 0.5);                  // a sheen, never a mirror
	const WetLook R = WetFilmLook(1.0, 1.0, 0.85, 0.0), Old = WetFilmLook(1.0, 1.0, 0.85);
	HTS_CHECK_EQ(R.AlbedoScale, Old.AlbedoScale); HTS_CHECK_EQ(R.Roughness, Old.Roughness);   // the road keeps its puddles
	for (double W = 0.0; W <= 1.0001; W += 0.1)
		for (double P = 0.0; P <= 1.0001; P += 0.25)
		{
			const WetLook L = WetFilmLook(W, P, 0.85, 1.0);
			HTS_CHECK(L.Roughness >= GroundWetRoughnessFloor - 1e-12 && L.AlbedoScale >= 0.62 - 1e-12);
		}
	HTS_CHECK_EQ(WetFilmLook(1.0, 1.0, 0.30, 1.0).Roughness, 0.30);   // a smoother surface stays as smooth as it was
	// a Ground that is not a number counts as road (the function's default)
	const WetLook N = WetFilmLook(1.0, 1.0, 0.85, std::numeric_limits<double>::quiet_NaN());
	HTS_CHECK_EQ(N.Roughness, Old.Roughness);
}
