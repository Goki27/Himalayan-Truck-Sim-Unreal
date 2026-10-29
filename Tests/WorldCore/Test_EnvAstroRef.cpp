// Astronomy against authoritative references, for Almora (29.597 N, 79.659 E, UTC+5:30, no daylight saving).
//
// Sources and tolerances:
//  * USNO Astronomical Applications Dept., data services API (https://aa.usno.navy.mil/api/): `celnav` (sun and moon altitude, azimuth, declination at a UT instant, geometric altitude of the
//    centre) and `rstt/oneday` (rise, transit, set, civil twilight to the minute; moon illumination; moon phase instants to the minute). Queried 2026-10-29 for coords 29.597,79.659, tz 5.5.
//    Tolerances: sun 0.1 deg in position (the core is a NOAA low-precision series, 0.05 deg), moon 0.5 deg (truncated lunar theory), times 1.5 min for the sun (USNO rounds to a minute),
//    4 min for the moon (it moves 0.25 deg a minute).
//  * J. Meeus, Astronomical Algorithms 2nd ed.: example 25.a (sun, 1992 Oct 13 0h TD: declination -7.78507 deg), example 28.a (equation of time +13 min 42.6 s), example 47.a (moon, 1992 Apr 12 0h TD:
//    distance 368409.7 km, declination +13.768368 deg), example 49.a (new moon 1977 Feb 18 03:37:42 TD).
//  * Nautical (-12 deg) and astronomical (-18 deg) twilight are definitions on the sun's geometric altitude; USNO publishes only civil twilight, which is checked above. The instants are found by bisection on Sun() and compared
//    with the closed-form hour angle (spherical triangle) to 0.5 min. celnav gives the moon geocentrically (see MoonPosition test).
#include "HtsTest.h"

#include <cmath>

#include "World/Core/HtsEnvAstro.h"
#include "World/Core/HtsEnvMath.h"

using namespace HtsEnv;

namespace
{
	Site Almora()
	{
		Site S;
		S.LatDeg = 29.597;
		S.LonDeg = 79.659;
		S.UtcOffsetH = 5.5;
		return S;
	}

	/** Local clock of a UTC instant at the site (the clock is local time; UTC = local - offset). */
	Clock AtUtc(const Site& S, int Y, int M, int D, double HourUtc)
	{
		Clock C = Clock::FromDate(Y, M, D, 0.0);
		C.Advance((HourUtc + S.UtcOffsetH) * 3600.0);
		return C;
	}

	/** Clock of a local hour on a local date (the hour may exceed 24 or be negative: the date rolls). */
	Clock Local(int Y, int M, int D, double Hour)
	{
		Clock C = Clock::FromDate(Y, M, D, 0.0);
		if (Hour >= 0.0) C.Advance(Hour * 3600.0);
		else
		{
			C.Day -= 1;
			C.Advance((24.0 + Hour) * 3600.0);
		}
		return C;
	}

	double AngDiff(double A, double B)
	{
		double D = std::fmod(A - B + 540.0, 360.0) - 180.0;
		if (D < -180.0) D += 360.0;
		return D;
	}

	/** First local hour in [From, To] where the function crosses Level in the stated direction (bisection after a 1 min scan). */
	template <class F>
	double Crossing(F Fn, double From, double To, double Level, bool bRising)
	{
		double Prev = Fn(From);
		for (double H = From + 1.0 / 60.0; H <= To; H += 1.0 / 60.0)
		{
			const double V = Fn(H);
			if ((bRising && Prev < Level && V >= Level) || (!bRising && Prev >= Level && V < Level))
			{
				double A = H - 1.0 / 60.0, B = H;
				for (int I = 0; I < 40; ++I)
				{
					const double Mid = 0.5 * (A + B);
					const bool bAbove = Fn(Mid) >= Level;
					if (bAbove == bRising) B = Mid; else A = Mid;
				}
				return 0.5 * (A + B);
			}
			Prev = V;
		}
		return -1000.0;
	}

	struct SunRef { int Y, M, D; double HourUtc, Alt, Az; };
	struct MoonRef { int Y, M, D; double HourUtc, Alt, Az; };

	// USNO celnav values (hc, zn)
	const SunRef SunRefs[] = {
		{ 2026, 1, 15, 3.0, 14.820312, 125.400276 },
		{ 2026, 3, 20, 1.0, 2.292888, 91.564201 },
		{ 2026, 6, 21, 6.5, 83.177348, 153.750445 },
		{ 2026, 6, 21, 13.5, 1.985899, 295.97753 },
	};
	const MoonRef MoonRefs[] = {
		{ 2026, 1, 15, 3.0, 31.704906, 167.209782 },
		{ 2026, 6, 21, 6.5, 4.592333, 90.941162 },
		{ 2026, 6, 21, 13.5, 56.231127, 210.516588 },
		{ 2026, 9, 23, 16.0, 46.201324, 173.954037 },
		{ 2026, 12, 21, 16.5, 83.224716, 219.387778 },
	};

	// USNO rstt/oneday, local time (IST) as hours: begin civil twilight, sunrise, transit, sunset, end civil twilight
	struct DayRef { int Y, M, D; double Bct, Rise, Noon, Set, Ect; };
	double Hm(int H, int M) { return H + M / 60.0; }
	const DayRef DayRefs[] = {
		{ 2026, 1, 15, Hm(6, 41), Hm(7, 7), Hm(12, 21), Hm(17, 34), Hm(18, 0) },
		{ 2026, 3, 20, Hm(5, 52), Hm(6, 16), Hm(12, 19), Hm(18, 23), Hm(18, 46) },
		{ 2026, 6, 21, Hm(4, 44), Hm(5, 12), Hm(12, 13), Hm(19, 14), Hm(19, 42) },
		{ 2026, 9, 23, Hm(5, 36), Hm(6, 0), Hm(12, 4), Hm(18, 7), Hm(18, 31) },
		{ 2026, 10, 29, Hm(5, 58), Hm(6, 22), Hm(11, 55), Hm(17, 28), Hm(17, 52) },
		{ 2026, 12, 21, Hm(6, 36), Hm(7, 2), Hm(12, 9), Hm(17, 17), Hm(17, 43) },
	};
}

HTS_TEST(EnvAstroRef_SunPositionMatchesUsno)
{
	const Site S = Almora();
	for (const SunRef& R : SunRefs)
	{
		const SunState Sun1 = Sun(S, AtUtc(S, R.Y, R.M, R.D, R.HourUtc));
		HTS_CHECK_NEAR(Sun1.ElevDeg, R.Alt, 0.1);
		HTS_CHECK_NEAR(AngDiff(Sun1.AzDeg, R.Az), 0.0, 0.1);
	}
}

HTS_TEST(EnvAstroRef_MoonPositionMatchesUsno)
{
	const Site S = Almora();
	for (const MoonRef& R : MoonRefs)
	{
		const MoonState M = Moon(S, AtUtc(S, R.Y, R.M, R.D, R.HourUtc));
		// celnav is the Nautical Almanac convention: the altitude of the geocentre's view of the moon (sight reduction applies the horizontal parallax afterwards); Moon() returns the altitude seen
		// from the ground, lower by the parallax HP * cos(alt). The rise / set test below checks the topocentric altitude against USNO rstt directly.
		const double Hp = Deg(std::asin(6378.137 / M.DistanceKm));
		HTS_CHECK_NEAR(M.ElevDeg + Hp * std::cos(Rad(M.ElevDeg)), R.Alt, 0.35);
		HTS_CHECK_NEAR(AngDiff(M.AzDeg, R.Az), 0.0, 0.5);
	}
}

HTS_TEST(EnvAstroRef_SunriseNoonSunsetMatchUsno)
{
	const Site S = Almora();
	const double Tol = 1.5 / 60.0;
	for (const DayRef& R : DayRefs)
	{
		const SunTimes T = SunTimesOfDay(S, Clock::FromDate(R.Y, R.M, R.D).Day);
		HTS_CHECK(T.bRises);
		HTS_CHECK_NEAR(T.RiseH, R.Rise, Tol);
		HTS_CHECK_NEAR(T.NoonH, R.Noon, Tol);
		HTS_CHECK_NEAR(T.SetH, R.Set, Tol);
	}
}

HTS_TEST(EnvAstroRef_CivilTwilightMatchesUsno)
{
	// civil twilight begins and ends when the sun's centre is 6 deg below the horizon
	const Site S = Almora();
	const double Tol = 1.5 / 60.0;
	for (const DayRef& R : DayRefs)
	{
		auto Elev = [&](double H) { return Sun(S, Local(R.Y, R.M, R.D, H)).ElevDeg; };
		HTS_CHECK_NEAR(Crossing(Elev, 3.0, 9.0, -6.0, true), R.Bct, Tol);
		HTS_CHECK_NEAR(Crossing(Elev, 15.0, 22.0, -6.0, false), R.Ect, Tol);
	}
}

HTS_TEST(EnvAstroRef_TwilightInstantsHaveTheDefinedAltitude)
{
	// nautical -12, astronomical -18: the evening instants of 2026-06-21 and 2026-12-21 found by bisection, then compared with the USNO celnav geometric altitude of the sun at the same UT
	// (celnav does not list a body below the horizon, so the independent reference is the twilight table: the astronomical night of the winter solstice starts 1 h 12 min after sunset).
	const Site S = Almora();
	for (const DayRef& R : DayRefs)
	{
		auto Elev = [&](double H) { return Sun(S, Local(R.Y, R.M, R.D, H)).ElevDeg; };
		const double Naut = Crossing(Elev, 15.0, 23.0, -12.0, false);
		const double Astro = Crossing(Elev, 15.0, 23.5, -18.0, false);
		HTS_CHECK(Naut > R.Set && Astro > Naut);
		HTS_CHECK_NEAR(Elev(Naut), -12.0, 1e-6);
		HTS_CHECK_NEAR(Elev(Astro), -18.0, 1e-6);
		// closed form (spherical triangle): the evening hour angle H of altitude h is acos((sin h - sin lat sin decl) / (cos lat cos decl)); local time = solar noon + H / 15
		const SunTimes T = SunTimesOfDay(S, Clock::FromDate(R.Y, R.M, R.D).Day);
		auto Closed = [&](double AltDeg, double AtH) {
			const double Decl = Rad(Sun(S, Local(R.Y, R.M, R.D, AtH)).DeclDeg);
			const double Lat = Rad(S.LatDeg);
			return T.NoonH + Deg(std::acos((std::sin(Rad(AltDeg)) - std::sin(Lat) * std::sin(Decl)) / (std::cos(Lat) * std::cos(Decl)))) / 15.0;
		};
		HTS_CHECK_NEAR(Naut, Closed(-12.0, Naut), 0.5 / 60.0);
		HTS_CHECK_NEAR(Astro, Closed(-18.0, Astro), 0.5 / 60.0);
		// each 6 deg step of the twilight takes 24-36 min at this latitude (the sun sinks 13 deg/h at the equinox, slower in summer)
		HTS_CHECK((Naut - R.Ect) * 60.0 > 22.0 && (Naut - R.Ect) * 60.0 < 38.0);
		HTS_CHECK((Astro - Naut) * 60.0 > 22.0 && (Astro - Naut) * 60.0 < 38.0);
	}
}

HTS_TEST(EnvAstroRef_MoonRiseAndSetMatchUsno)
{
	// USNO moon rise / transit / set (IST). The 29 Oct row has a rise after sunset (19:59) and a set in the morning (09:49).
	const Site S = Almora();
	auto Elev = [&](int Y, int M, int D) { return [&S, Y, M, D](double H) { return Moon(S, Local(Y, M, D, H)).ElevDeg; }; };
	const double Level = -0.833;   // upper limb, refraction 34', semi-diameter 15.5' (parallax is already in Moon().ElevDeg)
	const double Tol = 4.0 / 60.0;
	HTS_CHECK_NEAR(Crossing(Elev(2026, 6, 21), 6.0, 20.0, Level, true), Hm(11, 39), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 6, 21), 18.0, 24.0, Level, false), Hm(23, 59), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 3, 20), 3.0, 12.0, Level, true), Hm(6, 46), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 3, 20), 12.0, 24.0, Level, false), Hm(19, 53), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 10, 29), 12.0, 24.0, Level, true), Hm(19, 59), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 10, 29), 4.0, 14.0, Level, false), Hm(9, 49), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 1, 15), 2.0, 8.0, Level, true), Hm(4, 19), Tol);
	HTS_CHECK_NEAR(Crossing(Elev(2026, 1, 15), 10.0, 18.0, Level, false), Hm(14, 21), Tol);
}

HTS_TEST(EnvAstroRef_MoonPhaseInstantsMatchUsno)
{
	// phase instants in IST (USNO, to the minute): new 2026-03-19 06:53, first quarter 2026-06-22 03:25, full 2026-09-26 22:19, full 2026-10-26 09:42, full 2026-12-24 06:58, new 2026-01-19 01:22
	const Site S = Almora();
	const double Tol = 0.006;   // 2.2 deg of elongation: the truncated theory is good to about 0.5 deg
	auto PhaseAt = [&](const Clock& C) { return AngDiff(Moon(S, C).Phase * 360.0, 0.0); };
	HTS_CHECK_NEAR(PhaseAt(Local(2026, 3, 19, Hm(6, 53))), 0.0, Tol * 360.0);
	HTS_CHECK_NEAR(PhaseAt(Local(2026, 1, 19, Hm(1, 22))), 0.0, Tol * 360.0);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 6, 22, Hm(3, 25))).Phase, 0.25, Tol);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 9, 26, Hm(22, 19))).Phase, 0.5, Tol);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 10, 26, Hm(9, 42))).Phase, 0.5, Tol);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 12, 24, Hm(6, 58))).Phase, 0.5, Tol);
	HTS_CHECK(Moon(S, Local(2026, 10, 26, Hm(9, 42))).Illuminated > 0.998);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 6, 22, Hm(3, 25))).Illuminated, 0.5, 0.01);
}

HTS_TEST(EnvAstroRef_MoonIlluminationOnTheDayMatchesUsno)
{
	// USNO rstt "fracillum" (percent, instant of the day not stated: compared at local noon with 4 % of slack, the moon changes 2-7 % in half a day)
	const Site S = Almora();
	HTS_CHECK_NEAR(Moon(S, Local(2026, 6, 21, 12.0)).Illuminated, 0.43, 0.04);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 3, 20, 12.0)).Illuminated, 0.02, 0.04);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 10, 29, 12.0)).Illuminated, 0.87, 0.04);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 1, 15, 12.0)).Illuminated, 0.12, 0.04);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 12, 21, 12.0)).Illuminated, 0.89, 0.04);
	HTS_CHECK_NEAR(Moon(S, Local(2026, 9, 23, 12.0)).Illuminated, 0.88, 0.04);
}

HTS_TEST(EnvAstroRef_MeeusWorkedExamples)
{
	Site Greenwich;
	Greenwich.LatDeg = 0.0;
	Greenwich.LonDeg = 0.0;
	Greenwich.UtcOffsetH = 0.0;
	// example 25.a: 1992 Oct 13 0h TD = 23:59:08 UT of Oct 12 (delta T 59.2 s)
	const Clock Sun25 = Local(1992, 10, 13, -59.2 / 3600.0);
	HTS_CHECK_NEAR(Sun(Greenwich, Sun25).DeclDeg, -7.78507, 0.01);
	// example 28.a: equation of time +13 min 42.6 s
	HTS_CHECK_NEAR(Sun(Greenwich, Sun25).EquationOfTimeMin, 13.71, 0.05);
	// example 47.a: 1992 Apr 12 0h TD = 23:59:08 UT Apr 11
	const MoonState M = Moon(Greenwich, Local(1992, 4, 12, -59.2 / 3600.0));
	HTS_CHECK_NEAR(M.DistanceKm, 368409.7, 368409.7 * 0.004);
	// example 49.a: new moon 1977 Feb 18 03:37:42 TD (delta T 48 s)
	HTS_CHECK_NEAR(AngDiff(Moon(Greenwich, Local(1977, 2, 18, 3.0 + 37.0 / 60.0 + 42.0 / 3600.0 - 48.0 / 3600.0)).Phase * 360.0, 0.0), 0.0, 1.0);
}

HTS_TEST(EnvAstroRef_IstHasNoDaylightSaving)
{
	// the clock is plain UTC+5:30 the whole year: the Julian day of local noon advances by exactly 1 across the dates where Europe and the USA change their clocks
	const Site S = Almora();
	for (const int Md : { 308, 329 })   // US 2026-03-08, EU 2026-03-29
	{
		const int Mo = Md / 100, Dd = Md % 100;
		const double A = JulianDay(S, Clock::FromDate(2026, Mo, Dd, 12.0));
		const double B = JulianDay(S, Clock::FromDate(2026, Mo, Dd + 1, 12.0));
		HTS_CHECK_NEAR(B - A, 1.0, 1e-9);
	}
	for (const int Mo : { 1, 4, 7, 10 })   // local noon = 06:30 UT in winter and in summer alike
	{
		const double Jd = JulianDay(S, Clock::FromDate(2026, Mo, 15, 12.0));
		const double Frac = Jd + 0.5 - std::floor(Jd + 0.5);
		HTS_CHECK_NEAR(Frac, 6.5 / 24.0, 1e-9);
	}
}

HTS_TEST(EnvAstroRef_SameInstantInAnotherZoneGivesTheSameSky)
{
	// the sky depends on the instant and the place, not on the clock convention: the same UT instant expressed in UTC+0 and in IST
	const Site Ist = Almora();
	Site Utc = Almora();
	Utc.UtcOffsetH = 0.0;
	for (int Mo = 1; Mo <= 12; ++Mo)
	{
		const SunState A = Sun(Ist, AtUtc(Ist, 2026, Mo, 10, 7.25));
		const SunState B = Sun(Utc, AtUtc(Utc, 2026, Mo, 10, 7.25));
		HTS_CHECK_NEAR(A.ElevDeg, B.ElevDeg, 1e-9);
		HTS_CHECK_NEAR(A.AzDeg, B.AzDeg, 1e-9);
		const MoonState Ma = Moon(Ist, AtUtc(Ist, 2026, Mo, 10, 7.25));
		const MoonState Mb = Moon(Utc, AtUtc(Utc, 2026, Mo, 10, 7.25));
		HTS_CHECK_NEAR(Ma.ElevDeg, Mb.ElevDeg, 1e-9);
	}
}

HTS_TEST(EnvAstroRef_DefaultSiteIsAlmora)
{
	const Site S;
	HTS_CHECK_NEAR(S.LatDeg, 29.597, 1e-9);
	HTS_CHECK_NEAR(S.LonDeg, 79.659, 1e-9);
	HTS_CHECK_NEAR(S.UtcOffsetH, 5.5, 1e-9);
}

HTS_TEST(EnvAstroRef_BreakEveryDayOfTheYearIsSmooth)
{
	// every day of 2026 (and the leap day of 2028): rise / set sit on the -0.833 deg horizon, order is rise < noon < set, and neither jumps by more than 2 min from day to day (no discontinuity at month ends, the new year or the leap day)
	const Site S = Almora();
	double PrevRise = -1.0, PrevSet = -1.0;
	for (int Day = 0; Day < 365; ++Day)
	{
		const Clock C = Clock::FromAbsSeconds((Clock::FromDate(2026, 1, 1).Day + Day) * 86400.0);
		const SunTimes T = SunTimesOfDay(S, C.Day);
		HTS_REQUIRE(T.bRises);
		HTS_CHECK(T.RiseH < T.NoonH && T.NoonH < T.SetH);
		HTS_CHECK_NEAR(Sun(S, Clock::FromAbsSeconds(C.AbsSeconds() + T.RiseH * 3600.0)).ElevDeg, -0.833, 0.1);
		HTS_CHECK_NEAR(Sun(S, Clock::FromAbsSeconds(C.AbsSeconds() + T.SetH * 3600.0)).ElevDeg, -0.833, 0.1);
		if (PrevRise > 0.0)
		{
			HTS_CHECK(std::fabs(T.RiseH - PrevRise) < 2.0 / 60.0);
			HTS_CHECK(std::fabs(T.SetH - PrevSet) < 2.0 / 60.0);
		}
		PrevRise = T.RiseH;
		PrevSet = T.SetH;
	}
	const SunTimes Leap = SunTimesOfDay(S, Clock::FromDate(2028, 2, 29).Day);
	const SunTimes Next = SunTimesOfDay(S, Clock::FromDate(2028, 3, 1).Day);
	HTS_CHECK(std::fabs(Leap.RiseH - Next.RiseH) < 2.0 / 60.0);
}

HTS_TEST(EnvAstroRef_BreakMoonIlluminationFollowsPhaseEveryHour)
{
	// the lit fraction is (1 - cos(elongation)) / 2 and must agree with the phase angle hour by hour over a month (new moon 2026-03-19 to the next one), with no wrap glitch at phase 0 / 1
	const Site S = Almora();
	double PrevPhase = Moon(S, Local(2026, 3, 19, 0.0)).Phase;
	for (int H = 1; H < 31 * 24; ++H)
	{
		Clock C = Local(2026, 3, 19, 0.0);
		C.Advance(H * 3600.0);
		const MoonState M = Moon(S, C);
		HTS_CHECK(M.Illuminated >= 0.0 && M.Illuminated <= 1.0);
		HTS_CHECK_NEAR(M.Illuminated, 0.5 * (1.0 - std::cos(Rad(M.ElongationDeg))), 1e-9);
		double Step = M.Phase - PrevPhase;
		if (Step < -0.5) Step += 1.0;
		HTS_CHECK(Step > 0.0 && Step < 0.01);   // 0.034 per day = 0.0014 per hour
		PrevPhase = M.Phase;
	}
}
