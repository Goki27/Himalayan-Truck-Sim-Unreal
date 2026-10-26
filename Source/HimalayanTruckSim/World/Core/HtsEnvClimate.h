// Climate of the Kumaon hills and the atmosphere physics behind it, plain C++: a monthly table (monsoon July to September, dry cold winters, spring haze) blended by day of year, temperature by
// altitude and hour, pressure and air density, snow or rain by temperature, the orographic rain lift of the hills, and the visibility / extinction relation of the fog (Koschmieder).
// The numbers of the table are the monthly means of the hill stations of Kumaon (Nainital, Almora, Haldwani / Kathgodam) rounded and scaled to 1,000 m; their sources and the tolerance are in
// Docs/Research/SKY_WEATHER_REFERENCE.md. They are starting values for a believable year, not a forecast. No Unreal types.
#pragma once

#include "World/Core/HtsEnvTime.h"

namespace HtsEnv
{
	/** The climate of one month (or of a day between two months) at the reference altitude of 1,000 m. */
	struct MonthClimate
	{
		double MaxC = 20.0;          // mean daily maximum at 1,000 m
		double MinC = 10.0;          // mean daily minimum at 1,000 m
		double RainFraction = 0.05;  // share of the time it rains (any intensity)
		double HeavyShare = 0.3;     // of the rain time: the share of real rain and storm (the rest is light rain)
		double MeanCloud = 0.3;      // mean cloud cover 0..1
		double Humidity = 0.55;      // mean relative humidity 0..1
		double HazeVisibilityKm = 25.0;   // clear-air visibility without rain or fog
		double FogDayProb = 0.1;     // chance that a morning has a valley fog bank
		double WindScale = 1.0;      // of the wind model (storms and the pre-monsoon are windier)
		double LapseKPerKm = 6.0;    // temperature fall with height
		double ThunderProb = 0.0;    // share of the rain time with thunder
		double LapseMaxKPerKm = 6.0; // fall of the daily maximum with height (6 in summer, 4 in winter)
		double LapseMinKPerKm = 4.0; // and of the daily minimum (5.7 in the monsoon, 1-2 in winter: the cold air sits in the plains)
	};

	/** The climate on a day of the year (1-366): the 12 monthly values are anchored at mid month and joined by smooth interpolation round the year end. */
	MonthClimate ClimateOnDay(int DayOfYear, bool bLeap);
	MonthClimate ClimateOn(const Clock& At);
	/** The table row of a month 1-12 without blending (for tests and reports). */
	MonthClimate ClimateOfMonth(int Month);

	/** Air temperature (deg C) at an altitude (m above sea level, real) and hour of the day: the mean daily cycle of the month (minimum 05:30, maximum 14:30), its range shrunk by cloud, a cooling
	 *  of up to 3 K under heavy rain, and cold air pooling in a valley bottom on clear nights (ValleyDepth01: 0 ridge .. 1 valley floor). */
	double TemperatureC(const MonthClimate& C, double Hour, double AltitudeM, double Cloud01, double Rain01, double ValleyDepth01);

	/** Standard-atmosphere pressure (hPa) at an altitude, plus a weather anomaly (hPa). */
	double PressureHpa(double AltitudeM, double AnomalyHpa = 0.0);
	/** Density of moist air (kg/m3) from the temperature (deg C), pressure (hPa) and relative humidity 0..1. */
	double AirDensityKgM3(double TempC, double PressureHpaIn, double Humidity01);

	/** Share of the precipitation that falls as snow (1 below -1 deg C, 0 above 3 deg C). */
	double SnowFraction(double TempC);
	/** Multiplier of the rain with the altitude: the windward slopes of the hills at 1,200-2,200 m get the most (Nainital against Haldwani). 0.6 .. 1.5. */
	double OrographicRainFactor(double AltitudeM);

	/** Extinction coefficient (1/m) that gives a meteorological visibility (m): beta = 3.912 / V (Koschmieder, 2 % contrast), and back. */
	double ExtinctionFromVisibility(double VisibilityM);
	double VisibilityFromExtinction(double BetaPerM);
	/** Extinction of rain (1/m) from the intensity in mm/h: 10 mm/h cuts the sight to about 2 km, 50 mm/h to about 0.7 km. */
	double RainExtinction(double MmPerHour);
	/** Extinction of falling snow (1/m) from the water equivalent in mm/h: 1 mm/h of snow is about 1 km of sight. */
	double SnowExtinction(double WaterEquivMmPerHour);
}
