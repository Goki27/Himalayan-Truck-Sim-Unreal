#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <string>

#include "World/Core/HtsWorldScale.h"

using namespace HtsEnv;

// 30 Oct 2026: the 1:1 corridor ran with Kumaon's vertical factor (10), so its 1,600 m route was 16,000 m for the weather core and the truck (-21 C at
// noon in October, 10 m/s wind, 44 % engine power). The factor belongs to the MAP and is read from one place.

HTS_TEST(WorldScale_TheCorridorIsRealSizeAndKumaonIsCompressed)
{
	double S = 0.0;
	HTS_CHECK(AltitudeScaleForMap("Kumaon", S) && S == 10.0);
	HTS_CHECK(AltitudeScaleForMap("AlmoraRanikhet", S) && S == 1.0);
	HTS_CHECK(AltitudeScaleForMap("Showroom", S) && S == 1.0);
	// any case and the editor's play prefix (a PIE world is called UEDPIE_<n>_<map>)
	HTS_CHECK(AltitudeScaleForMap("kumaon", S) && S == 10.0);
	HTS_CHECK(AltitudeScaleForMap("UEDPIE_0_Kumaon", S) && S == 10.0);
	HTS_CHECK(AltitudeScaleForMap("UEDPIE_12_AlmoraRanikhet", S) && S == 1.0);
}

HTS_TEST(WorldScale_AnUnknownMapIsNotGivenADefaultSilently)
{
	// false = the caller must log a warning; the value is 1 (real size), never the Kumaon 10
	double S = 123.0;
	for (const char* Name : { "Demo_Day", "", "Kumaon_Copy", "KumaonX", "UEDPIE_Kumaon", "UEDPIE__Kumaon", "UEDPIE_0Kumaon", "Corridor", "UEDPIE_0_" })
	{
		S = 123.0;
		HTS_CHECK_MSG(!AltitudeScaleForMap(Name, S), std::string("listed by mistake: '") + Name + "'");
		HTS_CHECK_MSG(S == 1.0, std::string("not 1 for '") + Name + "'");
	}
	// the prefix is only stripped once and only when it is a prefix
	HTS_CHECK(StripPlayPrefix("UEDPIE_3_Kumaon") == "Kumaon");
	HTS_CHECK(StripPlayPrefix("UEDPIE_3_UEDPIE_4_Kumaon") == "UEDPIE_4_Kumaon");
	HTS_CHECK(StripPlayPrefix("Kumaon") == "Kumaon");
	HTS_CHECK(StripPlayPrefix("xUEDPIE_0_Kumaon") == "xUEDPIE_0_Kumaon");
	HTS_CHECK(StripPlayPrefix("").empty());
}

HTS_TEST(WorldScale_TheRouteAt1600MetresIs1600MetresOnTheCorridor)
{
	// the corridor route is about 1,600 m up: game Z 160,000 cm. At 1:1 it is 1,600 m; the old Kumaon factor made it 16,000 m
	HTS_CHECK_NEAR(RealAltitudeM(160000.0, 1.0), 1600.0, 1e-9);
	HTS_CHECK_NEAR(RealAltitudeM(160000.0, 10.0), 16000.0, 1e-9);     // the bug, kept as a number: not what a map of 1:1 may use
	// on Kumaon a game height of 160 m is the same 1,600 m
	HTS_CHECK_NEAR(RealAltitudeM(16000.0, 10.0), 1600.0, 1e-9);
	HTS_CHECK_NEAR(RealAltitudeM(0.0, 10.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(RealAltitudeM(-5000.0, 1.0), -50.0, 1e-9);          // below the datum stays below it
}

HTS_TEST(WorldScale_TheHazeOfARealSizeMapIsNotStretchedLikeTheCompressedOne)
{
	// the aerial perspective factor 8 was made for the 1:19 map (2.6 game km of hills are 50 real km); on a 1:1 map (altitude scale 1) a hill 20 km away IS 20 km away: the factor is 1, or the whole
	// horizon turned into a flat blue slab (6 Dec 2026, frames sea_flags_*, far_1)
	HTS_CHECK_NEAR(AerialPerspectiveFactor(1.0, 8.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(AerialPerspectiveFactor(10.0, 8.0), 8.0, 1e-12);          // Kumaon keeps its own
	HTS_CHECK_NEAR(AerialPerspectiveFactor(1.4, 8.0), 1.0, 1e-12);           // a map that is not compressed by a whole step
	// a broken number never gives a broken factor
	HTS_CHECK_NEAR(AerialPerspectiveFactor(std::nan(""), 8.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(AerialPerspectiveFactor(10.0, std::nan("")), 1.0, 1e-12);
	HTS_CHECK_NEAR(AerialPerspectiveFactor(10.0, -3.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(AerialPerspectiveFactor(0.0, 8.0), 1.0, 1e-12);
}
