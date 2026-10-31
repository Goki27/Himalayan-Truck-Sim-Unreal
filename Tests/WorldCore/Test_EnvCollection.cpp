#include "HtsTest.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <set>
#include <string>

#include "World/Core/HtsEnvCollection.h"
#include "World/Core/HtsEnvState.h"
#include "World/Core/HtsWorldScale.h"

using namespace HtsEnv;

namespace
{
	const CollectionScalar* FindScalar(const CollectionValues& C, const char* Name)
	{
		for (const CollectionScalar& S : C.Scalars) if (std::strcmp(S.Name, Name) == 0) return &S;
		return nullptr;
	}
	const CollectionVector* FindVector(const CollectionValues& C, const char* Name)
	{
		for (const CollectionVector& V : C.Vectors) if (std::strcmp(V.Name, Name) == 0) return &V;
		return nullptr;
	}
}

HTS_TEST(EnvCollection_TheDefaultsAreAClearDay)
{
	// 31 Oct (head, env-gap's editor frames: ground, road and parapets white with a noise mask where no sky actor writes the collection): the saved defaults of MPC_HTS_Weather are what an editor view, a thumbnail
	// and the first frame before the sky actor ticks see. They must be the clear day the game shows: the ClearNoon preset at the reference altitude, real-scale altitude, a dry road, no snow or ice in any band.
	const CollectionValues D = ClearDayCollectionDefaults();
	for (const char* Name : { "Wetness", "Puddle", "SnowCover", "Ice", "Rain01", "Snow01", "Lightning", "FogAmount" })
	{
		const CollectionScalar* S = FindScalar(D, Name);
		HTS_REQUIRE(S != nullptr);
		HTS_CHECK_MSG(S->Value == 0.0, std::string(Name) + " = " + std::to_string(S->Value));
	}
	HTS_CHECK(FindScalar(D, "Darkness")->Value < 0.05);
	HTS_CHECK_EQ(FindScalar(D, "AltitudeScale")->Value, 1.0);                         // real size: a 1:1 map's 1,600 m stays 1,600 m (Kumaon's 10 comes from the actor at run time)
	HTS_CHECK(FindScalar(D, "RoadTemperatureC")->Value > 10.0);                      // a mid-October noon is far above freezing
	HTS_CHECK(FindScalar(D, "SnowLineAltM")->Value >= 3500.0);                       // no snow in the eight bands
	for (const char* Name : { "WetLow", "WetHigh", "PuddleLow", "PuddleHigh", "SnowLow", "SnowHigh", "IceLow", "IceHigh" })
	{
		const CollectionVector* V = FindVector(D, Name);
		HTS_REQUIRE(V != nullptr);
		for (int K = 0; K < 4; ++K) HTS_CHECK_MSG(V->V[K] < 1e-3, std::string(Name) + "[" + std::to_string(K) + "] = " + std::to_string(V->V[K]));
	}
	const CollectionVector* Sun = FindVector(D, "SunDir");
	HTS_CHECK(Sun->V[2] > 0.7 && Sun->V[3] > 45.0);                                  // the sun high in the sky
	// the same values the sky actor writes for that day (one function for both: the actor writes through MakeCollectionValues)
	World W;
	W.ApplyPreset(Preset::ClearNoon);
	SiteQuery Q;
	Q.AltitudeM = ReferenceAltitudeM;
	const CollectionValues Same = MakeCollectionValues(W, W.MakeLook(Q), ReferenceAltitudeM, 1.0, 0.0);
	HTS_REQUIRE(Same.Scalars.size() == D.Scalars.size());
	HTS_REQUIRE(Same.Vectors.size() == D.Vectors.size());
	for (size_t I = 0; I < D.Scalars.size(); ++I) HTS_CHECK_EQ(Same.Scalars[I].Value, D.Scalars[I].Value);
	for (size_t I = 0; I < D.Vectors.size(); ++I) for (int K = 0; K < 4; ++K) HTS_CHECK_EQ(Same.Vectors[I].V[K], D.Vectors[I].V[K]);
}

HTS_TEST(EnvCollection_EveryParameterOnceAndTheLookPassesThrough)
{
	// the names are the parameters of MPC_HTS_Weather (Source/HimalayanTruckSimEditor/HtsWeatherAssets.cpp) less PpDebug (a debug switch of the actor), each once
	World W;
	W.ApplyPreset(Preset::StormBelowCloud);
	SiteQuery Q;
	Q.AltitudeM = 1600.0;
	const Look L = W.MakeLook(Q);
	const CollectionValues C = MakeCollectionValues(W, L, 1600.0, 1.0, 30.0);
	std::set<std::string> Names;
	for (const CollectionScalar& S : C.Scalars) { HTS_CHECK(Names.insert(S.Name).second); HTS_CHECK(std::isfinite(S.Value)); }
	for (const CollectionVector& V : C.Vectors) { HTS_CHECK(Names.insert(V.Name).second); for (double X : V.V) HTS_CHECK(std::isfinite(X)); }
	for (const char* Name : { "Wetness", "Puddle", "SnowCover", "Ice", "Rain01", "Snow01", "Darkness", "StarVisibility", "Lightning", "FogAmount", "WindSpeed", "WindDirX", "WindDirY", "MoonPhase",
		"CameraAltitudeM", "AltitudeScale", "RoadTemperatureC", "SnowLineAltM", "WindDir", "SunDir", "MoonDir", "WetLow", "WetHigh", "PuddleLow", "PuddleHigh", "SnowLow", "SnowHigh", "IceLow", "IceHigh" })
		HTS_CHECK_MSG(Names.count(Name) == 1, std::string("missing ") + Name);
	HTS_CHECK_EQ(Names.size(), size_t(29));
	HTS_CHECK_EQ(FindScalar(C, "Wetness")->Value, L.Wetness);
	HTS_CHECK_EQ(FindScalar(C, "Rain01")->Value, L.Rain01);
	HTS_CHECK_EQ(FindScalar(C, "RoadTemperatureC")->Value, L.TempC);
	HTS_CHECK_EQ(FindScalar(C, "CameraAltitudeM")->Value, 1600.0);
	HTS_CHECK_NEAR(FindVector(C, "WetLow")->V[3], W.SurfaceAt(1500.0).Wetness, 1e-12);   // bands by real altitude, 500 m apart
	const CollectionVector* Sun = FindVector(C, "SunDir");
	HTS_CHECK_NEAR(std::sqrt(Sun->V[0] * Sun->V[0] + Sun->V[1] * Sun->V[1] + Sun->V[2] * Sun->V[2]), 1.0, 1e-9);
	// break attempts: hostile camera altitude and scale stay finite
	for (const double Bad : { std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -1e300 })
	{
		const CollectionValues X = MakeCollectionValues(W, L, Bad, Bad, Bad);
		for (const CollectionScalar& S : X.Scalars) HTS_CHECK_MSG(std::isfinite(S.Value), S.Name);
		for (const CollectionVector& V : X.Vectors) for (double Y : V.V) HTS_CHECK_MSG(std::isfinite(Y), V.Name);
	}
}

HTS_TEST(EnvCollection_IceNeedsAFreezingWetRoad)
{
	// the frost / black-ice path of MF_HTS_WeatherSurface reads the Ice bands only. Black ice forms on a wet road whose surface is at or below 0 C (road-weather practice; WMO / FHWA road weather guidance as
	// summarised, S2); the core's ice target is Wetness x (1 - Smooth(-1.5, +0.5, T)), so above +0.5 C there is none whatever the wetness. A wet road at a mild temperature: no ice in any band at or under 2,000 m.
	World W;
	W.ApplyPreset(Preset::MonsoonDusk);                                             // 22 Jul, soaked, about 20 C at 1,000 m
	SiteQuery Q;
	const CollectionValues C = MakeCollectionValues(W, W.MakeLook(Q), 1000.0, 1.0, 0.0);
	HTS_CHECK(FindScalar(C, "Wetness")->Value > 0.9);
	for (int K = 0; K < 4; ++K) HTS_CHECK_EQ(FindVector(C, "IceLow")->V[K], 0.0);
	HTS_CHECK(FindVector(C, "IceHigh")->V[0] == 0.0);
	HTS_CHECK(FindScalar(C, "RoadTemperatureC")->Value > 10.0);
}

HTS_TEST(EnvCollection_KumaonStillWritesItsOwnAltitudeScale)
{
	// 31 Oct (head): the saved default is now real size (1); Kumaon's compressed heights must still reach the materials as 10. At run time the scale is the map's (HtsWorldScale, resolved by
	// the world state subsystem) and the sky actor writes it every tick through MakeCollectionValues: the saved default never reaches a world with the actor.
	double Scale = 0.0;
	HTS_REQUIRE(AltitudeScaleForMap("Kumaon", Scale));
	World W;
	W.ApplyPreset(Preset::ClearNoon);
	SiteQuery Q;
	Q.AltitudeM = 1600.0;
	const CollectionValues C = MakeCollectionValues(W, W.MakeLook(Q), 1600.0, Scale, 0.0);
	HTS_CHECK_EQ(FindScalar(C, "AltitudeScale")->Value, 10.0);
	HTS_CHECK_EQ(FindScalar(ClearDayCollectionDefaults(), "AltitudeScale")->Value, 1.0);
}
