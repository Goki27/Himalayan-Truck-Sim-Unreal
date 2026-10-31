#include "HtsTest.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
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
	HTS_CHECK_NEAR(P.Roughness, PuddleRoughness, 1e-12);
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
	HTS_CHECK(Has("rough = lerp(rough, min(rough, lerp(0.35, 0.6, g)), saturate(W));"));
	HTS_CHECK(Has("float spec = lerp(0.5, 0.25, max(saturate(W), max(pm, im)));"));
	HTS_CHECK(Has("spec = lerp(spec, 0.5, cover);"));
	HTS_CHECK(Has("OutSpecular = spec;"));
	// the puddle area (EnvWetLook_PuddlesCoverTheirShareOfAFlatRoad): the noise, the threshold table, the share and the edge of the core
	for (const char* Line : { "float2 q = WP.xy * 0.01;", "float2 ip = floor(q * 0.35);", "float2 ip2 = floor(q * 1.9);",
			 "uint2 hc = (uint2)(int2)((k < 4 ? ip : ip2) + float2(k & 1, (k >> 1) & 1));", "uint hh = hc.x * 0x8da6b343u ^ hc.y * 0xd8163841u ^ (uint)(k / 4 + 1) * 0xcb1ab31fu;",
			 "hh ^= hh >> 16; hh *= 0x7feb352du; hh ^= hh >> 15; hh *= 0x846ca68bu; hh ^= hh >> 16;", "hv[k] = (hh >> 8) * (1.0 / 16777216.0);",
			 "float n1 = lerp(lerp(hv[0], hv[1], fp.x), lerp(hv[2], hv[3], fp.x), fp.y);", "float n2 = lerp(lerp(hv[4], hv[5], fp2.x), lerp(hv[6], hv[7], fp2.x), fp2.y);",
			 "float n = 0.65 * n1 + 0.35 * n2;" })
		HTS_CHECK_MSG(Has(Line), std::string("the HLSL noise: ") + Line);
	std::string Table = "float pt[" + std::to_string(PuddleTableSteps + 1) + "] = { ";
	for (int K = 0; K <= PuddleTableSteps; ++K)
	{
		char B[24];
		std::snprintf(B, sizeof B, "%.4f", PuddleThresholdTable[K]);
		Table += std::string(K ? ", " : "") + B;
	}
	Table += " };";
	HTS_CHECK_MSG(Has(Table), "the HLSL table must read: " + Table);
	HTS_CHECK(Has("float ps = saturate(P) * (0.15 / 0.01);"));
	HTS_CHECK(Has("int pk = min((int)ps, 29);"));
	HTS_CHECK(Has("float thr = lerp(pt[pk], pt[pk + 1], ps - pk);"));
	HTS_CHECK(Has("float pm = saturate((thr - n) * 20.0) * step(0.0001, P) * flatness * (1.0 - g);"));
	HTS_CHECK_EQ(PuddleMaxAreaShare, 0.15); HTS_CHECK_EQ(PuddleTableStep, 0.01); HTS_CHECK_EQ(PuddleTableSteps, 30); HTS_CHECK_EQ(PuddleEdgeSharpness, 20.0);
	HTS_CHECK(Has("base *= lerp(1.0, 0.45, pm);"));
	HTS_CHECK(Has("rough = lerp(rough, 0.03, pm);"));
	HTS_CHECK_NEAR(1.0 - WetAlbedoDrop, 0.62, 1e-12);
	HTS_CHECK_EQ(WetRoughnessFloor, 0.35); HTS_CHECK_NEAR(WaterF0 / 0.08, 0.25, 0.001); HTS_CHECK_NEAR(DryF0 / 0.08, 0.5, 1e-12); HTS_CHECK_EQ(PuddleAlbedoScale, 0.45); HTS_CHECK_EQ(PuddleRoughness, 0.03); HTS_CHECK_EQ(GroundWetRoughnessFloor, 0.6);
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

// 31 Oct (visual review sheet 14, TIMELINE #23): under OvercastWet the road read silvery: the puddle mask, P x 1.15 against the noise, covered 80-95 % of a
// flat road at a puddle state of 0.72. The puddle state is how full the road's low spots are (the weather core's fill, 0 .. 1); full, the water covers
// PuddleMaxAreaShare of a flat road (ruts and low spots: a minority of the surface, D), and the threshold comes from the noise's own distribution
// (PuddleThresholdTable) so that the area is that share.
namespace
{
	// the mean of a mask over a large stretch of flat road (a grid that does not line up with the noise cells)
	template <typename F> double MeanOverRoad(F Mask)
	{
		double Sum = 0.0;
		int N = 0;
		for (int I = 0; I < 400; ++I)
			for (int J = 0; J < 400; ++J)
			{
				Sum += Mask(PuddleNoise(123457.0 + I * 37.3, -98765.0 + J * 41.9));   // cm: 149 m x 168 m
				++N;
			}
		return Sum / N;
	}
}

HTS_TEST(EnvWetLook_PuddlesCoverTheirShareOfAFlatRoad)
{
	HTS_CHECK(PuddleMaxAreaShare > 0.0 && PuddleMaxAreaShare <= 0.25);   // a minority of the surface
	// the bug, measured with the shader's noise: the old mask at the review's puddle state
	const double Old = MeanOverRoad([](double N) { return std::min(1.0, std::max(0.0, (0.72 * 1.15 - N) * 6.0)); });
	HTS_CHECK_MSG(Old > 0.75, "the old mask covered " + std::to_string(Old));
	for (double P = 0.0; P <= 1.0001; P += 0.1)
	{
		const double Area = MeanOverRoad([P](double N) { return PuddleMask(P, N); });
		HTS_CHECK_MSG(std::fabs(Area - PuddleMaxAreaShare * P) < 0.006, "puddle state " + std::to_string(P) + ": water on " + std::to_string(Area) + " of the road");
	}
	HTS_CHECK_EQ(MeanOverRoad([](double N) { return PuddleMask(0.0, N); }), 0.0);   // no puddle state: no water anywhere
	// the noise is the shader's: 0 .. 1 and spread
	double Lo = 1.0, Hi = 0.0;
	for (int I = 0; I < 2000; ++I)
	{
		const double N = PuddleNoise(I * 53.1, I * -17.7);
		Lo = std::min(Lo, N);
		Hi = std::max(Hi, N);
	}
	HTS_CHECK(Lo >= 0.0 && Hi <= 1.0 && Hi - Lo > 0.5);
	// the table rises (a bigger share needs a higher threshold) and reaches past the full share
	for (int K = 1; K <= PuddleTableSteps; ++K) HTS_CHECK(PuddleThresholdTable[K] > PuddleThresholdTable[K - 1]);
	HTS_CHECK(PuddleTableSteps * PuddleTableStep >= PuddleMaxAreaShare);
}

HTS_TEST(EnvWetLook_PuddleBreakAttempts)
{
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (double P : { Nan, -1.0, -Inf, 0.0, 0.00005 }) HTS_CHECK_EQ(PuddleMask(P, 0.0), 0.0);   // no state: no water
	for (double P : { 2.0, Inf }) HTS_CHECK_EQ(PuddleMask(P, 0.3), PuddleMask(1.0, 0.3));      // over full is full
	for (double N : { Nan, Inf, -Inf }) HTS_CHECK_EQ(PuddleMask(1.0, N), 0.0);                  // a broken noise draws no water
	for (double X : { 0.0, -1e9, 1e9, 3.3e6 })
	{
		const double N = PuddleNoise(X, -X);
		HTS_CHECK(std::isfinite(N) && N >= 0.0 && N <= 1.0);
	}
	HTS_CHECK_EQ(PuddleNoise(Nan, 0.0), 1.0);   // dry
	HTS_CHECK(std::isfinite(PuddleThreshold(Nan)) && PuddleThreshold(-1.0) == PuddleThreshold(0.0) && PuddleThreshold(9.0) == PuddleThresholdTable[PuddleTableSteps]);
}

// 31 Oct (hold67): with the assets rebuilt the game covered 0.216 of the road at a puddle state of 0.88 where the table said 0.13: the shader's
// frac(sin(x) * 43758.5453) hash, fed dot products near 10^6 at corridor coordinates, is computed in float on the GPU (an approximate sin) and does not
// follow the double-precision mirror. The hash is now an integer one on the cell index (uint32 arithmetic, the same bits on the GPU and here):
// exact, uniform and without a pattern at any coordinate the map has.
HTS_TEST(EnvWetLook_ThePuddleHashIsExactAndUniformAtCorridorCoordinates)
{
	for (int32_t Base : { 0, -5000, 3756, 3500000 })   // the origin, south of it, the NH start (10,733 m x 0.35), a far corner
	{
		double Sum = 0.0, Below[3] = { 0, 0, 0 }, Sxy = 0.0, Sx = 0.0, Sy = 0.0, Sxx = 0.0, Syy = 0.0;
		int N = 0;
		for (int32_t I = 0; I < 300; ++I)
			for (int32_t J = 0; J < 300; ++J)
			{
				const double H = PuddleHash(Base + I, Base - J, 1), R = PuddleHash(Base + I + 1, Base - J, 1);
				HTS_CHECK(H >= 0.0 && H < 1.0);
				Sum += H;
				Below[0] += H < 0.1; Below[1] += H < 0.5; Below[2] += H < 0.9;
				Sx += H; Sy += R; Sxy += H * R; Sxx += H * H; Syy += R * R;
				++N;
			}
		const double Corr = (Sxy / N - Sx / N * Sy / N) / std::sqrt((Sxx / N - Sx * Sx / N / N) * (Syy / N - Sy * Sy / N / N));
		HTS_CHECK_MSG(std::fabs(Sum / N - 0.5) < 0.005, "mean " + std::to_string(Sum / N) + " at " + std::to_string(Base));
		HTS_CHECK(std::fabs(Below[0] / N - 0.1) < 0.005 && std::fabs(Below[1] / N - 0.5) < 0.005 && std::fabs(Below[2] / N - 0.9) < 0.005);
		HTS_CHECK_MSG(std::fabs(Corr) < 0.01, "neighbour correlation " + std::to_string(Corr) + " at " + std::to_string(Base));
	}
	HTS_CHECK(PuddleHash(7, 9, 1) != PuddleHash(7, 9, 2));                                     // the octaves differ
	HTS_CHECK_EQ(PuddleHash(-1, 0, 1), PuddleHash(-1, 0, 1));                                   // deterministic, negative cells too
	HTS_CHECK_NEAR(PuddleHash(0, 0, 1), PuddleHash(0, 0, 1), 0.0);
	// the noise at the NH start and 3,500 km out has the same spread as near the origin (no float breakdown in the mirror or the shader)
	for (double X0 : { 0.0, 1073316.6, 3.5e8 })
	{
		double Lo = 1.0, Hi = 0.0, Sum = 0.0;
		for (int I = 0; I < 4000; ++I) { const double V = PuddleNoise(X0 + I * 61.7, -X0 + I * 23.3); Lo = std::min(Lo, V); Hi = std::max(Hi, V); Sum += V; }
		HTS_CHECK_MSG(Hi - Lo > 0.5 && std::fabs(Sum / 4000.0 - 0.5) < 0.05, "noise at " + std::to_string(X0) + ": " + std::to_string(Lo) + " .. " + std::to_string(Hi));
	}
}

// 31 Oct (visual review 37 (1), the head's (C)): under one overcast sky at one exposure the wet road rendered 1.7 times the dry one from 33 deg above
// (1.1 with the mist's airlight taken out), where a wet road is darker but at grazing views. The film is water: F0 = ((n - 1) / (n + 1))^2 = 0.020 for
// n = 1.33 [P], UE's Specular 0.25 (F0 / 0.08). The film's roughness is fitted to the CIE: the specular factor S1 = r(0,2) / r(0,0) of a wet rough asphalt
// is more than 12 times the dry one (CIE 2019 session paper PO187 [S2]); the road model (Lambert + GGX as the engine draws it) peaks at 11 times, at a
// film roughness of 0.35 .. 0.40: WetRoughnessFloor 0.35 (it was 0.25, E).
HTS_TEST(EnvWetLook_AWetRoadReflectsAsWaterDoes)
{
	HTS_CHECK_NEAR(WaterF0, std::pow((1.33 - 1.0) / (1.33 + 1.0), 2.0), 1e-4);
	const double S1Dry = RoadS1(0.11, 0.78, DryF0);
	HTS_CHECK_MSG(S1Dry > 0.58 && S1Dry < 1.11, "dry asphalt S1 " + std::to_string(S1Dry) + " (CIE R2 0.58, R3 1.11)");
	const double WetAlb = 0.11 * (1.0 - WetAlbedoDrop);
	const double S1Wet = RoadS1(WetAlb, WetRoughnessFloor, WaterF0);
	HTS_CHECK_MSG(S1Wet / S1Dry > 10.5, "wet / dry S1 " + std::to_string(S1Wet / S1Dry) + " (CIE: more than 12)");
	HTS_CHECK(RoadS1(WetAlb, 0.25, WaterF0) < S1Wet && RoadS1(WetAlb, 0.5, WaterF0) < S1Wet);   // near the model's peak
	// under the CIE standard overcast sky: darker than dry from 33 deg above (the diffuse loss outweighs the water's reflection), lighter near grazing
	const double Dry33 = RoadOvercast(0.11, 0.78, DryF0, 33.0), Wet33 = RoadOvercast(WetAlb, WetRoughnessFloor, WaterF0, 33.0);
	HTS_CHECK_MSG(Wet33 / Dry33 > 0.6 && Wet33 / Dry33 < 0.85, "wet / dry at 33 deg " + std::to_string(Wet33 / Dry33));
	HTS_CHECK(RoadOvercast(WetAlb, WetRoughnessFloor, WaterF0, 5.0) > RoadOvercast(0.11, 0.78, DryF0, 5.0));
	HTS_CHECK(RoadOvercast(WetAlb, 0.25, DryF0, 33.0) > Wet33);   // the old film (F0 0.04, roughness 0.25) was lighter
	HTS_CHECK_NEAR(Dry33, 0.11 * 7.0 / 9.0 + 0.02, 0.01);          // Lambert's (7/9) albedo Lz plus a little gloss
	// the look carries the reflection: dry asphalt F0 0.04, a film or a puddle water's 0.02, between them by the wetness
	HTS_CHECK_NEAR(WetFilmLook(0.0, 0.0, 0.85).F0, DryF0, 1e-12);
	HTS_CHECK_NEAR(WetFilmLook(1.0, 0.0, 0.85).F0, WaterF0, 1e-12);
	HTS_CHECK_NEAR(WetFilmLook(0.0, 1.0, 0.85).F0, WaterF0, 1e-12);
	const double Half = WetFilmLook(0.5, 0.0, 0.85).F0;
	HTS_CHECK(Half < DryF0 && Half > WaterF0);
	HTS_CHECK_NEAR(WetFilmLook(1.0, 1.0, 0.85, 1.0).F0, WaterF0, 1e-12);   // wet grass and soil: a water film too
	// break: odd inputs stay finite
	const double Nan = std::numeric_limits<double>::quiet_NaN();
	HTS_CHECK(std::isfinite(RoadS1(Nan, 0.5, 0.04)) && std::isfinite(RoadOvercast(0.1, Nan, 0.04, 33.0)) && std::isfinite(RoadOvercast(0.1, 0.5, 0.04, Nan)));
	HTS_CHECK(RoadBrdf(0.1, 0.5, 0.04, 0.0, 0.0, -1.0, 0.0, 0.0, 1.0) == 0.0);   // light from under the road: nothing
}
