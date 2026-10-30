// The altitude the truck breathes: pinned against the International Standard Atmosphere (ICAO Doc 7488 / US Standard Atmosphere 1976: sea level 1.2250 kg/m3,
// 1,500 m 1.0581, 2,000 m 1.0066) at the altitude the corridor map's route really has, and against the mistake of 30 Oct 2026 (the Kumaon factor 10 on a 1:1 map).
#include "HtsTest.h"
#include "Vehicle/Core/HtsSmoke.h"
#include "World/Core/HtsWorldScale.h"

#include <cmath>

HTS_TEST(AltitudeScale_TheCorridorRouteBreathesIsaAirOf1600Metres)
{
	// ISA density at 1,600 m: between 1.0581 (1,500 m) and 1.0066 (2,000 m), by the ISA formula 1.0475 kg/m3 = 0.855 of sea level: 14.5 % less air
	const double Real = HtsEnv::RealAltitudeM(160000.0, 1.0);                                  // game Z of the route on the 1:1 corridor, scale 1
	HTS_CHECK_NEAR(Real, 1600.0, 1e-9);
	const double Ratio = HtsSmoke::Smoke::AirDensityRatio(Real);
	HTS_CHECK_NEAR(Ratio, 0.855, 0.004);
	HTS_CHECK_NEAR(1.2250 * Ratio, 1.0475, 0.005);
	HTS_CHECK_NEAR(HtsSmoke::Smoke::PressureHpa(Real), 835.2, 3.0);                           // ISA pressure at 1,600 m (about 835 hPa)
}

HTS_TEST(AltitudeScale_TheOldFactorOnTheCorridorWasWrong)
{
	// the mistake kept as numbers: with the Kumaon factor (10) the same route is 16,000 m and the air is a quarter of sea level (the density formula stops at 12 km)
	const double Wrong = HtsEnv::RealAltitudeM(160000.0, 10.0);
	HTS_CHECK_NEAR(Wrong, 16000.0, 1e-9);
	HTS_CHECK(HtsSmoke::Smoke::AirDensityRatio(Wrong) < 0.30);
	HTS_CHECK(HtsSmoke::Smoke::AirDensityRatio(HtsEnv::RealAltitudeM(160000.0, 1.0)) > 0.84);
	// Kumaon, the compressed map, still gives its 1,600 m at a game height of 160 m
	HTS_CHECK_NEAR(HtsSmoke::Smoke::AirDensityRatio(HtsEnv::RealAltitudeM(16000.0, 10.0)), HtsSmoke::Smoke::AirDensityRatio(1600.0), 1e-12);
}
