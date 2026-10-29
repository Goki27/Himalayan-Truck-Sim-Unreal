#include "HtsTest.h"

#include <cmath>

#include "World/Core/HtsEnvAstro.h"
#include "World/Core/HtsEnvMath.h"

using namespace HtsEnv;

namespace
{
	/** A clock at a UTC instant for the default site (UTC + 5:30). */
	Clock AtUtc(int Y, int M, int D, double HourUtc, const Site& S = Site())
	{
		Clock C = Clock::FromDate(Y, M, D, 0.0);
		C.Advance((HourUtc + S.UtcOffsetH) * 3600.0);
		return C;
	}

	double NoonElev(int Y, int M, int D)
	{
		const Site S;
		const SunTimes T = SunTimesOfDay(S, Clock::FromDate(Y, M, D).Day);
		return Sun(S, Clock::FromDate(Y, M, D, T.NoonH)).ElevDeg;
	}
}

HTS_TEST(EnvAstro_NoonElevationAtTheSolsticesAndEquinox)
{
	const Site S;
	HTS_CHECK_NEAR(NoonElev(2026, 6, 21), 90.0 - S.LatDeg + 23.44, 0.25);   // 84.06: the sun is nearly overhead at midsummer
	HTS_CHECK_NEAR(NoonElev(2026, 12, 21), 90.0 - S.LatDeg - 23.44, 0.25);  // 37.18
	HTS_CHECK_NEAR(NoonElev(2026, 3, 20), 90.0 - S.LatDeg, 0.6);
	HTS_CHECK_NEAR(NoonElev(2026, 9, 23), 90.0 - S.LatDeg, 0.6);
}

HTS_TEST(EnvAstro_DeclinationAndEquationOfTime)
{
	const Site S;
	HTS_CHECK_NEAR(Sun(S, Clock::FromDate(2026, 6, 21, 12.0)).DeclDeg, 23.44, 0.1);
	HTS_CHECK_NEAR(Sun(S, Clock::FromDate(2026, 12, 21, 12.0)).DeclDeg, -23.44, 0.1);
	HTS_CHECK_NEAR(Sun(S, Clock::FromDate(2026, 11, 3, 12.0)).EquationOfTimeMin, 16.4, 0.6);    // the sun runs fast in early November
	HTS_CHECK_NEAR(Sun(S, Clock::FromDate(2026, 2, 11, 12.0)).EquationOfTimeMin, -14.2, 0.6);   // and slow in mid February
}

HTS_TEST(EnvAstro_SolarNoonClockTimeIsPhysical)
{
	// clock noon = 12 - (lon - 82.5)/15 - EoT: at 79.659 E on 21 June (EoT -1.7 min) about 12:14 IST
	const Site S;
	const SunTimes T = SunTimesOfDay(S, Clock::FromDate(2026, 6, 21).Day);
	HTS_CHECK_NEAR(T.NoonH, 12.0 + (82.5 - S.LonDeg) / 15.0 + 1.7 / 60.0, 3.0 / 60.0);
}

HTS_TEST(EnvAstro_DayLengthBands)
{
	const Site S;
	const SunTimes Jun = SunTimesOfDay(S, Clock::FromDate(2026, 6, 21).Day);
	const SunTimes Dec = SunTimesOfDay(S, Clock::FromDate(2026, 12, 21).Day);
	const SunTimes Mar = SunTimesOfDay(S, Clock::FromDate(2026, 3, 20).Day);
	HTS_CHECK(Jun.bRises);
	HTS_CHECK(Jun.DayLengthH > 13.85 && Jun.DayLengthH < 14.15);   // geometric 13.88 h + refraction
	HTS_CHECK(Dec.DayLengthH > 10.10 && Dec.DayLengthH < 10.40);
	HTS_CHECK(Mar.DayLengthH > 11.9 && Mar.DayLengthH < 12.3);
	HTS_CHECK_NEAR(Jun.NoonH - Jun.RiseH, Jun.SetH - Jun.NoonH, 0.05);   // symmetric around solar noon
	HTS_CHECK(Jun.RiseH > 5.0 && Jun.RiseH < 5.6);                       // about 05:15-05:20 IST
	HTS_CHECK(Dec.RiseH > 6.8 && Dec.RiseH < 7.3);
}

HTS_TEST(EnvAstro_SunIsOnTheHorizonAtRiseAndSet)
{
	const Site S;
	for (int M = 1; M <= 12; ++M)
	{
		const Clock Day = Clock::FromDate(2026, M, 15);
		const SunTimes T = SunTimesOfDay(S, Day.Day);
		HTS_CHECK_NEAR(Sun(S, Clock::FromDate(2026, M, 15, T.RiseH)).ElevDeg, -0.833, 0.15);
		HTS_CHECK_NEAR(Sun(S, Clock::FromDate(2026, M, 15, T.SetH)).ElevDeg, -0.833, 0.15);
	}
}

HTS_TEST(EnvAstro_AzimuthEastInTheMorningWestInTheAfternoon)
{
	const Site S;
	const Clock Rise = Clock::FromDate(2026, 3, 20, SunTimesOfDay(S, Clock::FromDate(2026, 3, 20).Day).RiseH);
	const double AzR = Sun(S, Rise).AzDeg;
	HTS_CHECK(AzR > 85.0 && AzR < 95.0);                         // the equinox sun rises due east
	const double AzS = Sun(S, Clock::FromDate(2026, 3, 20, SunTimesOfDay(S, Clock::FromDate(2026, 3, 20).Day).SetH)).AzDeg;
	HTS_CHECK(AzS > 265.0 && AzS < 275.0);
	const double AzJ = Sun(S, Clock::FromDate(2026, 6, 21, SunTimesOfDay(S, Clock::FromDate(2026, 6, 21).Day).RiseH)).AzDeg;
	HTS_CHECK(AzJ > 55.0 && AzJ < 70.0);                         // north-east at midsummer
	HTS_CHECK(Sun(S, Clock::FromDate(2026, 12, 21, 12.2)).AzDeg > 150.0);   // south of the zenith in winter
	HTS_CHECK(Sun(S, Clock::FromDate(2026, 12, 21, 12.2)).AzDeg < 210.0);
}

HTS_TEST(EnvAstro_NightIsDark)
{
	const Site S;
	for (int M = 1; M <= 12; ++M) HTS_CHECK(Sun(S, Clock::FromDate(2026, M, 15, 0.0)).ElevDeg < -25.0);
}

HTS_TEST(EnvAstro_MoonPhaseAtKnownEvents)
{
	// published instants (UTC): full moon 2025-10-07 03:47, new moon 2025-10-21 12:25, first quarter 2025-10-29 16:21, last quarter 2025-10-13 18:12
	const Site S;
	HTS_CHECK(Moon(S, AtUtc(2025, 10, 7, 3.78)).Illuminated > 0.995);
	HTS_CHECK(Moon(S, AtUtc(2025, 10, 21, 12.4)).Illuminated < 0.005);
	HTS_CHECK_NEAR(Moon(S, AtUtc(2025, 10, 29, 16.35)).Illuminated, 0.5, 0.07);
	HTS_CHECK_NEAR(Moon(S, AtUtc(2025, 10, 13, 18.2)).Illuminated, 0.5, 0.07);
	HTS_CHECK_NEAR(Moon(S, AtUtc(2025, 10, 7, 3.78)).Phase, 0.5, 0.03);
	HTS_CHECK(Moon(S, AtUtc(2025, 10, 21, 12.4)).Phase < 0.03 || Moon(S, AtUtc(2025, 10, 21, 12.4)).Phase > 0.97);
	HTS_CHECK_NEAR(Moon(S, AtUtc(2025, 10, 29, 16.35)).Phase, 0.25, 0.03);
	HTS_CHECK_NEAR(Moon(S, AtUtc(2025, 10, 13, 18.2)).Phase, 0.75, 0.03);
}

HTS_TEST(EnvAstro_MoonPhaseAdvancesOverTheSynodicMonth)
{
	const Site S;
	double Travelled = 0.0;
	Clock C = AtUtc(2025, 10, 21, 12.4);   // new moon, then day by day through 30 days
	double Prev = Moon(S, C).Phase;
	for (int D = 1; D <= 30; ++D)
	{
		C.Advance(86400.0);
		const double P = Moon(S, C).Phase;
		double Step = P - Prev;
		if (Step < -0.5) Step += 1.0;
		HTS_CHECK(Step > 0.02 && Step < 0.05);   // 1/29.53 = 0.034 per day, the moon speeds up and slows by about 10 %
		Travelled += Step;
		Prev = P;
	}
	HTS_CHECK_NEAR(Travelled, 30.0 / 29.530588, 0.06);
}

HTS_TEST(EnvAstro_FullMoonRisesAtSunsetOppositeTheSun)
{
	const Site S;
	const SunTimes T = SunTimesOfDay(S, Clock::FromDate(2025, 10, 7).Day);
	const MoonState M = Moon(S, Clock::FromDate(2025, 10, 7, T.SetH + 0.2));
	HTS_CHECK(M.ElevDeg > -10.0 && M.ElevDeg < 12.0);     // just risen
	HTS_CHECK(M.AzDeg > 60.0 && M.AzDeg < 120.0);         // in the east
	const MoonState Mid = Moon(S, Clock::FromDate(2025, 10, 8, 0.0));
	HTS_CHECK(Mid.ElevDeg > 35.0);                        // high around midnight: the full moon crosses the sky at night
}

HTS_TEST(EnvAstro_LightLevelsFollowTheTextbookTable)
{
	HTS_CHECK(SunDirectLux(90.0) > 90000.0 && SunDirectLux(90.0) < 125000.0);
	HTS_CHECK(SunDirectLux(30.0) > 60000.0 && SunDirectLux(30.0) < 100000.0);
	HTS_CHECK(SunDirectLux(5.0) > 8000.0 && SunDirectLux(5.0) < 40000.0);
	HTS_CHECK(SunDirectLux(-3.0) < 1.0);
	HTS_CHECK_EQ(SunDirectLux(-20.0), 0.0);
	HTS_CHECK_NEAR(SkyLux(0.0), 400.0, 40.0);
	HTS_CHECK_NEAR(SkyLux(-6.0), 3.4, 0.6);
	HTS_CHECK(SkyLux(-12.0) > 0.005 && SkyLux(-12.0) < 0.08);
	HTS_CHECK(SkyLux(-40.0) > 0.0001 && SkyLux(-40.0) < 0.001);
	HTS_CHECK(SkyLux(60.0) > 8000.0 && SkyLux(60.0) < 30000.0);
	// monotonic in the elevation, over the whole range
	double PrevD = -1.0, PrevS = -1.0;
	for (double E = -30.0; E <= 90.0; E += 0.25)
	{
		HTS_REQUIRE(SunDirectLux(E) >= PrevD - 1e-9);
		HTS_REQUIRE(SkyLux(E) >= PrevS - 1e-9);
		PrevD = SunDirectLux(E);
		PrevS = SkyLux(E);
	}
	HTS_CHECK(SunColourKelvin(1.0) < 3500.0);
	HTS_CHECK_NEAR(SunColourKelvin(60.0), 5800.0, 300.0);
}

HTS_TEST(EnvAstro_MoonLight)
{
	MoonState Full;
	Full.ElevDeg = 60.0;
	Full.Illuminated = 1.0;
	HTS_CHECK(MoonDirectLux(Full) > 0.15 && MoonDirectLux(Full) < 0.3);
	MoonState Quarter = Full;
	Quarter.Illuminated = 0.5;
	HTS_CHECK(MoonDirectLux(Quarter) < 0.2 * MoonDirectLux(Full));   // a half moon gives far less than half
	MoonState Down = Full;
	Down.ElevDeg = -5.0;
	HTS_CHECK_EQ(MoonDirectLux(Down), 0.0);
	MoonState New = Full;
	New.Illuminated = 0.0;
	HTS_CHECK_EQ(MoonDirectLux(New), 0.0);
}

HTS_TEST(EnvAstro_PolarSiteDoesNotDivideByZero)
{
	Site Pole;
	Pole.LatDeg = 89.0;
	const SunTimes Jun = SunTimesOfDay(Pole, Clock::FromDate(2026, 6, 21).Day);
	const SunTimes Dec = SunTimesOfDay(Pole, Clock::FromDate(2026, 12, 21).Day);
	HTS_CHECK(!Jun.bRises);
	HTS_CHECK(!Dec.bRises);
	HTS_CHECK(std::isfinite(Jun.DayLengthH) && std::isfinite(Dec.DayLengthH));
	HTS_CHECK(Jun.DayLengthH > 23.9);
	HTS_CHECK(Dec.DayLengthH < 0.1);
}

HTS_TEST(EnvAstro_HostileSiteStaysFinite)
{
	Site Bad;
	Bad.LatDeg = std::nan("");
	Bad.LonDeg = 1e30;
	Bad.UtcOffsetH = -1e30;
	const SunState S = Sun(Bad, Clock::FromDate(2026, 6, 21, 12.0));
	const MoonState M = Moon(Bad, Clock::FromDate(2026, 6, 21, 12.0));
	HTS_CHECK(std::isfinite(S.ElevDeg) && std::isfinite(S.AzDeg));
	HTS_CHECK(std::isfinite(M.ElevDeg) && std::isfinite(M.Illuminated));
	const SunTimes T = SunTimesOfDay(Bad, Clock::FromDate(2026, 6, 21).Day);
	HTS_CHECK(std::isfinite(T.RiseH) && std::isfinite(T.SetH));
}

HTS_TEST(EnvAstro_YearRolloverAndFarYears)
{
	const Site S;
	for (int Y : { 1971, 2000, 2026, 2100, 2399 })
	{
		const SunState A = Sun(S, Clock::FromDate(Y, 12, 31, 23.99));
		const SunState B = Sun(S, Clock::FromDate(Y + 1, 1, 1, 0.01));
		HTS_CHECK(std::fabs(A.ElevDeg - B.ElevDeg) < 0.2);   // no jump over midnight on New Year's Eve
		HTS_CHECK(std::fabs(A.DeclDeg - B.DeclDeg) < 0.1);
	}
}
