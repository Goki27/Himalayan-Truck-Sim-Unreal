#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "World/Core/HtsEnvClimate.h"
#include "World/Core/HtsEnvMath.h"

using namespace HtsEnv;

HTS_TEST(EnvClimate_MonsoonIsWetAndWinterIsDry)
{
	const MonthClimate Jul = ClimateOfMonth(7), Aug = ClimateOfMonth(8), Dec = ClimateOfMonth(12), Nov = ClimateOfMonth(11), Jan = ClimateOfMonth(1);
	HTS_CHECK(Jul.RainFraction > 0.25 && Aug.RainFraction > 0.25);
	HTS_CHECK(Dec.RainFraction < 0.06 && Nov.RainFraction < 0.04);
	HTS_CHECK(Jul.RainFraction > 5.0 * Dec.RainFraction);
	HTS_CHECK(Jul.MeanCloud > 0.7 && Aug.MeanCloud > 0.7);
	HTS_CHECK(Nov.MeanCloud < 0.25);
	HTS_CHECK(Jul.Humidity > 0.8 && Jan.Humidity < 0.75);
	HTS_CHECK(Jul.HeavyShare > Dec.HeavyShare);
	HTS_CHECK(ClimateOfMonth(6).ThunderProb > ClimateOfMonth(12).ThunderProb);
	// monsoon: July to September carry most of the year's rain
	double Wet = 0.0, All = 0.0;
	for (int M = 1; M <= 12; ++M)
	{
		const double R = ClimateOfMonth(M).RainFraction * (1.0 + 4.0 * ClimateOfMonth(M).HeavyShare);   // time raining weighted by how hard
		All += R;
		if (M >= 6 && M <= 9) Wet += R;
	}
	HTS_CHECK(Wet / All > 0.7);
}

HTS_TEST(EnvClimate_TableIsPlausibleEveryMonth)
{
	for (int M = 1; M <= 12; ++M)
	{
		const MonthClimate C = ClimateOfMonth(M);
		HTS_CHECK(C.MaxC > C.MinC + 5.0);
		HTS_CHECK(C.MaxC > 10.0 && C.MaxC < 40.0);
		HTS_CHECK(C.MinC > 0.0 && C.MinC < 28.0);
		HTS_CHECK(C.RainFraction >= 0.0 && C.RainFraction <= 0.6);
		HTS_CHECK(C.MeanCloud >= 0.0 && C.MeanCloud <= 1.0);
		HTS_CHECK(C.Humidity > 0.2 && C.Humidity < 1.0);
		HTS_CHECK(C.HazeVisibilityKm > 3.0 && C.HazeVisibilityKm < 80.0);
		HTS_CHECK(C.FogDayProb >= 0.0 && C.FogDayProb <= 1.0);
		HTS_CHECK(C.LapseKPerKm > 2.0 && C.LapseKPerKm < 8.0);
		HTS_CHECK(C.LapseMaxKPerKm > C.LapseMinKPerKm);   // the day cools faster with height than the night, in every month
	}
	HTS_CHECK(ClimateOfMonth(5).MaxC > ClimateOfMonth(1).MaxC + 10.0);   // May is the hot month, January the cold
	HTS_CHECK(ClimateOfMonth(12).FogDayProb > ClimateOfMonth(4).FogDayProb);   // valley fog is a winter thing
}

HTS_TEST(EnvClimate_BlendIsContinuousRoundTheYear)
{
	double Prev = ClimateOnDay(1, false).MaxC;
	double Worst = 0.0;
	for (int D = 2; D <= 365; ++D)
	{
		const MonthClimate C = ClimateOnDay(D, false);
		Worst = std::fmax(Worst, std::fabs(C.MaxC - Prev));
		Prev = C.MaxC;
		HTS_REQUIRE(C.RainFraction >= 0.0 && C.MeanCloud >= 0.0 && C.MeanCloud <= 1.0);
	}
	HTS_CHECK(Worst < 0.7);   // no jump of the monthly mean at a month end
	HTS_CHECK(std::fabs(ClimateOnDay(365, false).MaxC - ClimateOnDay(1, false).MaxC) < 0.7);   // and none at the new year
	HTS_CHECK(std::fabs(ClimateOnDay(366, true).MaxC - ClimateOnDay(1, true).MaxC) < 0.7);
}

HTS_TEST(EnvClimate_BlendHandlesHostileDays)
{
	for (int D : { -5, 0, 400, 100000 })
	{
		const MonthClimate C = ClimateOnDay(D, false);
		HTS_CHECK(std::isfinite(C.MaxC) && std::isfinite(C.RainFraction));
	}
	HTS_CHECK(std::isfinite(ClimateOfMonth(0).MaxC));
	HTS_CHECK(std::isfinite(ClimateOfMonth(99).MaxC));
}

HTS_TEST(EnvClimate_TemperatureByAltitudeAndHour)
{
	const MonthClimate Jan = ClimateOfMonth(1), Jul = ClimateOfMonth(7), May = ClimateOfMonth(5);
	// January night at Nainital height is cold, on the plain milder
	HTS_CHECK(TemperatureC(Jan, 5.5, 2000.0, 0.0, 0.0, 0.0) < 5.0);
	HTS_CHECK(TemperatureC(Jan, 5.5, 500.0, 0.0, 0.0, 0.0) > 4.0);
	// a hot afternoon at Kathgodam before the monsoon
	const double MayAfternoon = TemperatureC(May, 14.5, 500.0, 0.0, 0.0, 0.0);
	HTS_CHECK(MayAfternoon > 30.0 && MayAfternoon < 42.0);
	// lapse rate between 500 m and 2000 m: about 6 K per km, so 8-10 K
	const double Drop = TemperatureC(Jul, 12.0, 500.0, 0.5, 0.0, 0.0) - TemperatureC(Jul, 12.0, 2000.0, 0.5, 0.0, 0.0);
	HTS_CHECK(Drop > 6.5 && Drop < 11.0);
	// the day cycle: coldest before sunrise, warmest in the afternoon
	double MinH = 0.0, MaxH = 0.0, Lo = 1e9, Hi = -1e9;
	for (double H = 0.0; H < 24.0; H += 0.25)
	{
		const double T = TemperatureC(May, H, 1000.0, 0.0, 0.0, 0.0);
		if (T < Lo) { Lo = T; MinH = H; }
		if (T > Hi) { Hi = T; MaxH = H; }
	}
	HTS_CHECK(MinH >= 4.5 && MinH <= 6.5);
	HTS_CHECK(MaxH >= 13.5 && MaxH <= 15.5);
	HTS_CHECK_NEAR(Hi, May.MaxC, 0.6);
	HTS_CHECK_NEAR(Lo, May.MinC, 0.6);
	// the cycle is continuous over midnight
	HTS_CHECK(std::fabs(TemperatureC(May, 0.001, 1000.0, 0.0, 0.0, 0.0) - TemperatureC(May, 23.999, 1000.0, 0.0, 0.0, 0.0)) < 0.2);
}

HTS_TEST(EnvClimate_CloudRainAndValleyChangeTheTemperature)
{
	const MonthClimate C = ClimateOfMonth(11);
	const double ClearAfternoon = TemperatureC(C, 14.5, 1000.0, 0.0, 0.0, 0.0);
	const double CloudyAfternoon = TemperatureC(C, 14.5, 1000.0, 1.0, 0.0, 0.0);
	HTS_CHECK(CloudyAfternoon < ClearAfternoon);          // cloud cuts the afternoon heat
	const double ClearNight = TemperatureC(C, 4.0, 1000.0, 0.0, 0.0, 0.0);
	const double CloudyNight = TemperatureC(C, 4.0, 1000.0, 1.0, 0.0, 0.0);
	HTS_CHECK(CloudyNight > ClearNight);                  // and keeps the night warm
	const double RainAfternoon = TemperatureC(C, 14.5, 1000.0, 1.0, 1.0, 0.0);
	HTS_CHECK(RainAfternoon < CloudyAfternoon - 1.0);     // heavy rain cools
	HTS_CHECK(RainAfternoon > CloudyAfternoon - 4.5);
	const double Ridge = TemperatureC(C, 4.0, 1000.0, 0.0, 0.0, 0.0);
	const double Valley = TemperatureC(C, 4.0, 1000.0, 0.0, 0.0, 1.0);
	HTS_CHECK(Valley < Ridge - 1.0 && Valley > Ridge - 5.0);   // cold air pools in the valley on a clear night
	HTS_CHECK_NEAR(TemperatureC(C, 14.5, 1000.0, 0.0, 0.0, 1.0), ClearAfternoon, 0.6);   // by day it does not
}

HTS_TEST(EnvClimate_TemperatureStaysFiniteForHostileInput)
{
	const MonthClimate C = ClimateOfMonth(3);
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	for (double A : { NaN, -1e30, 1e30, -500.0, 9000.0 })
		for (double H : { NaN, -5.0, 100.0 })
		{
			const double T = TemperatureC(C, H, A, NaN, 7.0, -3.0);
			HTS_CHECK(std::isfinite(T) && T > -90.0 && T < 70.0);
		}
}

HTS_TEST(EnvClimate_StandardAtmosphere)
{
	HTS_CHECK_NEAR(PressureHpa(0.0), 1013.25, 0.01);
	HTS_CHECK_NEAR(PressureHpa(1500.0), 845.6, 2.0);
	HTS_CHECK_NEAR(PressureHpa(3000.0), 701.1, 3.0);
	HTS_CHECK_NEAR(PressureHpa(5000.0), 540.2, 4.0);
	HTS_CHECK_NEAR(PressureHpa(0.0, -8.0), 1005.25, 0.01);
	HTS_CHECK_NEAR(AirDensityKgM3(15.0, 1013.25, 0.0), 1.225, 0.003);
	HTS_CHECK_NEAR(AirDensityKgM3(2.0, PressureHpa(2000.0), 0.0), 1.007, 0.012);   // ISA at 2000 m
	HTS_CHECK(AirDensityKgM3(30.0, 1000.0, 1.0) < AirDensityKgM3(30.0, 1000.0, 0.0));   // humid air is lighter
	HTS_CHECK(AirDensityKgM3(-10.0, 1000.0, 0.5) > AirDensityKgM3(30.0, 1000.0, 0.5));   // cold air is denser
	HTS_CHECK(std::isfinite(AirDensityKgM3(std::nan(""), std::nan(""), std::nan(""))));
	HTS_CHECK(AirDensityKgM3(1e9, 1e9, 9.0) > 0.0);
	HTS_CHECK(AirDensityKgM3(-1e9, -5.0, -9.0) > 0.0);
	HTS_CHECK(PressureHpa(1e12) > 0.0 && PressureHpa(-1e12) > 0.0);
}

HTS_TEST(EnvClimate_SnowLineLogic)
{
	HTS_CHECK_EQ(SnowFraction(-5.0), 1.0);
	HTS_CHECK_EQ(SnowFraction(6.0), 0.0);
	HTS_CHECK_NEAR(SnowFraction(1.0), 0.5, 0.01);
	double Prev = 1.0;
	for (double T = -10.0; T <= 10.0; T += 0.1)
	{
		const double F = SnowFraction(T);
		HTS_REQUIRE(F <= Prev + 1e-12);
		HTS_REQUIRE(F >= 0.0 && F <= 1.0);
		Prev = F;
	}
	HTS_CHECK_EQ(SnowFraction(std::nan("")), 0.0);
}

HTS_TEST(EnvClimate_OrographicRain)
{
	HTS_CHECK(OrographicRainFactor(1800.0) > OrographicRainFactor(500.0));
	HTS_CHECK(OrographicRainFactor(1800.0) > OrographicRainFactor(4000.0));
	for (double A = -500.0; A < 8000.0; A += 100.0) { HTS_REQUIRE(OrographicRainFactor(A) >= 0.55 && OrographicRainFactor(A) <= 1.55); }
	HTS_CHECK(std::isfinite(OrographicRainFactor(std::nan(""))));
}

HTS_TEST(EnvClimate_VisibilityLaws)
{
	HTS_CHECK_NEAR(ExtinctionFromVisibility(1000.0), 0.003912, 1e-9);
	HTS_CHECK_NEAR(VisibilityFromExtinction(0.003912), 1000.0, 1e-6);
	for (double V : { 10.0, 60.0, 300.0, 5000.0, 50000.0 }) HTS_CHECK_NEAR(VisibilityFromExtinction(ExtinctionFromVisibility(V)), V, V * 1e-9);
	HTS_CHECK(VisibilityFromExtinction(0.0) >= 50000.0 && std::isfinite(VisibilityFromExtinction(0.0)));   // clear air is a finite number, not infinity
	HTS_CHECK(ExtinctionFromVisibility(0.0) > 0.0 && std::isfinite(ExtinctionFromVisibility(0.0)));
	HTS_CHECK(std::isfinite(ExtinctionFromVisibility(std::nan(""))));
	// rain: light rain hardly matters, a downpour cuts to under a kilometre
	HTS_CHECK(VisibilityFromExtinction(RainExtinction(1.0)) > 5000.0);
	const double V10 = VisibilityFromExtinction(RainExtinction(10.0));
	HTS_CHECK(V10 > 1500.0 && V10 < 3000.0);
	const double V50 = VisibilityFromExtinction(RainExtinction(50.0));
	HTS_CHECK(V50 > 400.0 && V50 < 1000.0);
	HTS_CHECK_EQ(RainExtinction(0.0), 0.0);
	HTS_CHECK_EQ(RainExtinction(-3.0), 0.0);
	const double S1 = VisibilityFromExtinction(SnowExtinction(1.0));
	HTS_CHECK(S1 > 600.0 && S1 < 1600.0);
	HTS_CHECK(VisibilityFromExtinction(SnowExtinction(3.0)) < S1);
	HTS_CHECK_EQ(SnowExtinction(0.0), 0.0);
}
