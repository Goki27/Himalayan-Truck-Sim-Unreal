// Camera paths for the trailer (World/Core/HtsCinePath.h).
#include "HtsTest.h"

#include <cmath>

#include "World/Core/HtsCinePath.h"

using namespace HtsCine;

namespace
{
	const char* TwoKeys = R"({"name":"a","keys":[{"t":0,"x":0,"y":0,"z":10,"yaw":350,"pitch":0,"fov":50},{"t":4,"x":40,"y":0,"z":10,"yaw":10,"pitch":-10,"fov":30}]})";
}

HTS_TEST(Cine_PassesThroughItsKeysAndHoldsTheEnds)
{
	Path P; std::string Why;
	HTS_REQUIRE(Load(TwoKeys, P, Why));
	HTS_CHECK(std::fabs(P.Sample(0).X) < 1e-9 && std::fabs(P.Sample(4).X - 40) < 1e-9);
	HTS_CHECK(std::fabs(P.Sample(-5).X) < 1e-9 && std::fabs(P.Sample(99).X - 40) < 1e-9);
	HTS_CHECK(std::fabs(P.Sample(2).X - 20) < 1e-9);
	HTS_CHECK(std::fabs(P.Sample(2).Fov - 40) < 1e-9 && std::fabs(P.Sample(2).Pitch + 5) < 1e-9);
	HTS_CHECK(std::fabs(P.Duration() - 4) < 1e-9);
}

HTS_TEST(Cine_YawTurnsTheShortWayRound)
{
	Path P; std::string Why;
	HTS_REQUIRE(Load(TwoKeys, P, Why));
	const double Y = P.Sample(2).Yaw;       // 350 -> 10 is +20 through 0, never -340 through 180
	HTS_CHECK(std::fabs(std::remainder(Y, 360.0)) < 1e-9);
}

HTS_TEST(Cine_SplineIsSmoothThroughAMiddleKey)
{
	Path P; std::string Why;
	HTS_REQUIRE(Load(R"({"keys":[{"t":0,"x":0,"y":0,"z":0,"yaw":0},{"t":1,"x":10,"y":5,"z":0,"yaw":0},{"t":2,"x":20,"y":0,"z":0,"yaw":0}]})", P, Why));
	HTS_CHECK(std::fabs(P.Sample(1).X - 10) < 1e-9 && std::fabs(P.Sample(1).Y - 5) < 1e-9);
	const double Before = P.Sample(0.999).Y - P.Sample(0.99).Y, After = P.Sample(1.01).Y - P.Sample(1.001).Y;
	HTS_CHECK(std::fabs(Before - After) < 0.05);   // no kink in the slope
}

HTS_TEST(Cine_BrokenFilesAreRefused)
{
	Path P; std::string Why;
	HTS_CHECK(!Load("{", P, Why));
	HTS_CHECK(!Load(R"({"keys":[{"t":0,"x":0,"y":0,"z":0,"yaw":0}]})", P, Why));
	HTS_CHECK(!Load(R"({"keys":[{"t":1,"x":0,"y":0,"z":0,"yaw":0},{"t":1,"x":1,"y":0,"z":0,"yaw":0}]})", P, Why));
	HTS_CHECK(!Load(R"({"keys":[{"t":0,"x":0,"y":0,"z":0,"yaw":0,"fov":5},{"t":1,"x":1,"y":0,"z":0,"yaw":0}]})", P, Why));
	HTS_CHECK(!Load(R"({"keys":[{"t":0,"x":0,"y":0,"z":0,"yaw":0,"pitch":95},{"t":1,"x":1,"y":0,"z":0,"yaw":0}]})", P, Why));
	HTS_CHECK(!Load(R"({"keys":[{"t":0,"x":"a","y":0,"z":0,"yaw":0},{"t":1,"x":1,"y":0,"z":0,"yaw":0}]})", P, Why));
	Path Empty;
	HTS_CHECK(std::isfinite(Empty.Sample(1).X));
	HTS_REQUIRE(Load(TwoKeys, P, Why));
	HTS_CHECK(std::isfinite(P.Sample(std::nan("")).X));
}
