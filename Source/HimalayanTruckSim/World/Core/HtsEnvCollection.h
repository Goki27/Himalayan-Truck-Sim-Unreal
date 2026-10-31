// The values of the weather material parameter collection (MPC_HTS_Weather): what the sky actor writes every tick and what the asset keeps as its saved defaults. One function for both, so an editor view,
// a thumbnail or the first frame before the sky actor ticks shows the same clear day the game shows (31 Oct: the defaults were hand-typed and out of step; env-gap's editor frames came out white).
// Plain C++: tested in Tests/WorldCore/Test_EnvCollection.cpp. The engine side only copies the names and numbers (AHtsSkyWeatherActor::WriteCollection, FillCollection in the editor module).
#pragma once

#include <vector>

#include "World/Core/HtsEnvState.h"

// UBT defines this (dllexport in the game module, dllimport in the editor module, whose FillCollection and automation test call ClearDayCollectionDefaults); the standalone test runner (Tests/WorldCore/run_tests.bat)
// never defines it. The DLLEXPORT / DLLIMPORT tokens come from Platform.h, which a plain core .cpp does not include (the same guard as Plugins/HtsTraffic/.../HtsCoreTypes.h).
#ifndef HIMALAYANTRUCKSIM_API
#define HIMALAYANTRUCKSIM_API
#endif
#ifndef DLLEXPORT
#define DLLEXPORT __declspec(dllexport)
#endif
#ifndef DLLIMPORT
#define DLLIMPORT __declspec(dllimport)
#endif

namespace HtsEnv
{
	struct CollectionScalar { const char* Name; double Value; };
	struct CollectionVector { const char* Name; double V[4]; };

	struct CollectionValues
	{
		std::vector<CollectionScalar> Scalars;
		std::vector<CollectionVector> Vectors;
	};

	/** The collection for a look seen from CameraAltitudeM (real metres) on a map whose real altitude = game height x AltitudeScale; NorthYawDeg turns the compass into the game axes (the sky actor's
	 *  NorthYawOffsetDeg). The surface bands are the road's state at 0, 500 .. 3,500 m real altitude. Not a number, infinity and a scale outside 0.01 .. 100 fall back to 1,000 m / 1 / 0. */
	HIMALAYANTRUCKSIM_API CollectionValues MakeCollectionValues(const World& W, const Look& L, double CameraAltitudeM, double AltitudeScale, double NorthYawDeg);

	/** The saved defaults: the ClearNoon preset at the reference altitude, real scale, north up. */
	HIMALAYANTRUCKSIM_API CollectionValues ClearDayCollectionDefaults();
}
