// Sun and moon for a place on the map: low-precision algorithms (NOAA / Meeus for the sun, a truncated lunar theory for the moon), plain C++, no Unreal types, degrees at the interface.
// Accuracy (checked by Test_EnvAstro.cpp): sun 0.05 deg, moon 0.5 deg: far finer than a sky needs. Light levels follow the textbook illuminance table of the sun, the twilight and the moon.
// Azimuth is measured from north, clockwise (north 0, east 90): the visual layer turns it into a game direction.
#pragma once

#include "World/Core/HtsEnvTime.h"

namespace HtsEnv
{
	/** The place the sky is computed for. Default: Almora (29.597 N, 79.659 E, the town, head directive 2026-10-29), India Standard Time (UTC+5:30, no daylight saving). */
	struct Site
	{
		double LatDeg = 29.597;
		double LonDeg = 79.659;
		double UtcOffsetH = 5.5;
	};

	struct SunState
	{
		double ElevDeg = 0.0;          // geometric elevation of the centre of the disc (no refraction)
		double AzDeg = 0.0;            // from north, clockwise
		double DeclDeg = 0.0;
		double EquationOfTimeMin = 0.0;
	};

	struct MoonState
	{
		double ElevDeg = 0.0;
		double AzDeg = 0.0;
		double ElongationDeg = 0.0;    // angle sun - moon seen from the earth: 0 new, 180 full
		double Illuminated = 0.0;      // lit fraction of the disc 0..1
		double Phase = 0.0;            // 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter, back to 1 = new
		double DistanceKm = 384400.0;
	};

	/** Local civil time of sunrise, noon and sunset on a day (hours; sunrise and sunset are for the upper limb with refraction, the sun at -0.833 deg). */
	struct SunTimes
	{
		bool bRises = true;            // false: polar day or night, RiseH and SetH are meaningless
		double RiseH = 6.0;
		double NoonH = 12.0;
		double SetH = 18.0;
		double DayLengthH = 12.0;
	};

	SunState Sun(const Site& Where, const Clock& At);
	MoonState Moon(const Site& Where, const Clock& At);
	SunTimes SunTimesOfDay(const Site& Where, int64_t Day);

	/** Julian day (UT) of a local clock time at a site. */
	double JulianDay(const Site& Where, const Clock& At);

	/** Direct light of the sun on a surface facing it, in lux, in clear air: about 100,000 at the zenith, about 60 at the horizon, 0 below it. Air mass after Kasten and Young. */
	double SunDirectLux(double ElevDeg);
	/** Light of the clear sky on the ground (lux, horizontal): 400 at sunset, 3.4 at the end of civil twilight, 0.03 at the end of nautical twilight, then the night sky floor of 0.0002 lux. */
	double SkyLux(double SunElevDeg);
	/** Light of the moon on a surface facing it (lux): 0.25 at full moon high in the sky, scaled by the lit fraction (strongly) and the altitude; 0 below the horizon. */
	double MoonDirectLux(const MoonState& M);
	/** Colour temperature of the direct sun in kelvin: 2000 at the horizon to 5800 high in the sky. */
	double SunColourKelvin(double ElevDeg);
}
