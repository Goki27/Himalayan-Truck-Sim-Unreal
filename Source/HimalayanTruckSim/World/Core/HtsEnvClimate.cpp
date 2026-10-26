#include "World/Core/HtsEnvClimate.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	namespace
	{
		// Month 1-12, values at 1,000 m: the mean daily maximum and minimum are interpolated between Pantnagar (230 m) and Nainital (about 2,000 m), both IMD tables as copied on Wikipedia (Docs/Research/SKY_WEATHER_REFERENCE.md 3.2),
		// the two lapse rates (maximum, minimum) are the Pantnagar - Mukteshwar pair of the same table (3.3: in winter the night lapse is only 1-2 K/km, the plains are the cold ones). Rain fraction from the rainy days of Nainital,
		// humidity = the 17:30 humidity of Nainital plus 0.08 for the night. Cloud, haze, fog days, wind and thunder are judgement values (research 3.5, [MEM]).
		//                              Max   Min  Rain  Heavy Cloud  RH   Haze  Fog   Wind  Lapse Thunder  LapseMax LapseMin
		const MonthClimate Table[12] = {
			{ 15.8,  3.9, 0.06, 0.15, 0.30, 0.72, 10.0, 0.35, 0.90, 2.9, 0.02, 3.9, 2.0 },   // Jan
			{ 18.7,  5.8, 0.07, 0.15, 0.35, 0.68, 14.0, 0.28, 1.00, 4.0, 0.03, 5.4, 2.6 },   // Feb
			{ 23.5,  9.7, 0.07, 0.20, 0.35, 0.62, 18.0, 0.12, 1.10, 4.4, 0.06, 5.8, 2.9 },   // Mar
			{ 28.7, 14.2, 0.05, 0.20, 0.30, 0.58, 15.0, 0.05, 1.15, 4.8, 0.12, 6.4, 3.2 },   // Apr
			{ 30.8, 18.1, 0.07, 0.30, 0.35, 0.58, 12.0, 0.03, 1.20, 5.5, 0.20, 6.4, 4.6 },   // May: hot, dusty, first thunderstorms
			{ 30.4, 20.8, 0.17, 0.45, 0.55, 0.74, 14.0, 0.08, 1.10, 5.8, 0.30, 6.2, 5.4 },   // Jun: the monsoon arrives about the third week
			{ 28.1, 21.4, 0.38, 0.50, 0.85, 0.88, 30.0, 0.22, 0.95, 5.8, 0.20, 6.0, 5.7 },   // Jul: the wettest month, clouds on the hills all day
			{ 27.6, 21.1, 0.36, 0.50, 0.85, 0.90, 30.0, 0.25, 0.90, 5.9, 0.15, 6.0, 5.7 },   // Aug
			{ 27.3, 19.0, 0.20, 0.40, 0.60, 0.86, 28.0, 0.18, 0.85, 5.7, 0.08, 6.0, 5.4 },   // Sep: the monsoon withdraws
			{ 25.7, 13.8, 0.04, 0.20, 0.20, 0.74, 35.0, 0.12, 0.80, 4.9, 0.03, 5.8, 3.9 },   // Oct: clear, the best views
			{ 22.1,  8.3, 0.01, 0.10, 0.12, 0.70, 30.0, 0.22, 0.80, 3.7, 0.00, 5.3, 2.2 },   // Nov
			{ 18.3,  4.8, 0.03, 0.10, 0.22, 0.68, 11.0, 0.38, 0.85, 2.8, 0.01, 4.2, 1.3 },   // Dec: cold, valley fog, smoke haze
		};

		int ClampMonth(int Month) { return Month < 1 ? 1 : (Month > 12 ? 12 : Month); }

		MonthClimate Mix(const MonthClimate& A, const MonthClimate& B, double T)
		{
			MonthClimate R;
			R.MaxC = Lerp(A.MaxC, B.MaxC, T);
			R.MinC = Lerp(A.MinC, B.MinC, T);
			R.RainFraction = Lerp(A.RainFraction, B.RainFraction, T);
			R.HeavyShare = Lerp(A.HeavyShare, B.HeavyShare, T);
			R.MeanCloud = Lerp(A.MeanCloud, B.MeanCloud, T);
			R.Humidity = Lerp(A.Humidity, B.Humidity, T);
			R.HazeVisibilityKm = Lerp(A.HazeVisibilityKm, B.HazeVisibilityKm, T);
			R.FogDayProb = Lerp(A.FogDayProb, B.FogDayProb, T);
			R.WindScale = Lerp(A.WindScale, B.WindScale, T);
			R.LapseKPerKm = Lerp(A.LapseKPerKm, B.LapseKPerKm, T);
			R.ThunderProb = Lerp(A.ThunderProb, B.ThunderProb, T);
			R.LapseMaxKPerKm = Lerp(A.LapseMaxKPerKm, B.LapseMaxKPerKm, T);
			R.LapseMinKPerKm = Lerp(A.LapseMinKPerKm, B.LapseMinKPerKm, T);
			return R;
		}
	}

	MonthClimate ClimateOfMonth(int Month) { return Table[ClampMonth(Month) - 1]; }

	MonthClimate ClimateOnDay(int DayOfYear, bool bLeap)
	{
		const int Year = bLeap ? 2024 : 2023;
		int Day = DayOfYear < 1 ? 1 : (DayOfYear > (bLeap ? 366 : 365) ? (bLeap ? 366 : 365) : DayOfYear);
		int Month = 1;
		while (Month < 12 && Day > DaysInMonth(Year, Month)) { Day -= DaysInMonth(Year, Month); ++Month; }
		// the anchor of every month is its middle; between two anchors the climate is a smooth blend
		double Pos = (Month - 1) + (Day - 0.5) / DaysInMonth(Year, Month) - 0.5;
		if (Pos < 0.0) Pos += 12.0;
		const int I0 = static_cast<int>(std::floor(Pos)) % 12;
		const double T = Pos - std::floor(Pos);
		return Mix(Table[I0], Table[(I0 + 1) % 12], T * T * (3.0 - 2.0 * T));
	}

	MonthClimate ClimateOn(const Clock& At) { return ClimateOnDay(At.DayOfYear(), IsLeapYear(At.Year())); }

	double TemperatureC(const MonthClimate& C, double Hour, double AltitudeM, double Cloud01, double Rain01, double ValleyDepth01)
	{
		const double Alt = Clamp(Finite(AltitudeM, 1000.0), -500.0, 9000.0);
		const double Cloud = Clamp01(Finite(Cloud01, 0.5));
		const double Rain = Clamp01(Finite(Rain01, 0.0));
		const double Valley = Clamp01(Finite(ValleyDepth01, 0.5));
		double H = std::fmod(Finite(Hour, 12.0), 24.0);
		if (H < 0.0) H += 24.0;
		if (H < 5.5) H += 24.0;   // the cycle runs from the dawn minimum (05:30) to the next one
		// asymmetric day: up from the minimum to 14:30 in nine hours, down again in fifteen
		const double Shape = H <= 14.5 ? -std::cos(Pi * (H - 5.5) / 9.0) : std::cos(Pi * (H - 14.5) / 15.0);
		const double Dh = (Alt - 1000.0) / 1000.0;
		const double TMax = C.MaxC - C.LapseMaxKPerKm * Dh, TMin = std::min(C.MinC - C.LapseMinKPerKm * Dh, TMax - 2.0);   // the day cools faster with height than the night: the plains are the cold ones in winter
		const double Mean = 0.5 * (TMax + TMin);
		const double Amp = 0.5 * (TMax - TMin) * (1.0 - 0.35 * Cloud);
		const double Night = Clamp01(-Shape);
		const double Pool = 3.0 * Valley * (1.0 - Cloud) * Night;   // cold air drains into the valley floor on clear nights
		return Clamp(Mean + Amp * Shape - 3.0 * Rain - Pool, -80.0, 60.0);
	}

	double PressureHpa(double AltitudeM, double AnomalyHpa)
	{
		const double A = Clamp(Finite(AltitudeM, 0.0), -1000.0, 20000.0);
		return 1013.25 * std::pow(1.0 - 2.25577e-5 * A, 5.25588) + Clamp(Finite(AnomalyHpa, 0.0), -60.0, 60.0);
	}

	double AirDensityKgM3(double TempC, double PressureHpaIn, double Humidity01)
	{
		const double Tc = Clamp(Finite(TempC, 15.0), -80.0, 60.0);
		const double P = Clamp(Finite(PressureHpaIn, 1013.25), 1.0, 1100.0);
		const double Rh = Clamp01(Finite(Humidity01, 0.0));
		const double Tk = Tc + 273.15;
		const double Es = 6.1078 * std::pow(10.0, 7.5 * Tc / (Tc + 237.3));   // saturation vapour pressure of water (hPa)
		const double E = std::fmin(Rh * Es, 0.5 * P);
		return ((P - E) * 100.0) / (287.05 * Tk) + (E * 100.0) / (461.5 * Tk);
	}

	double SnowFraction(double TempC) { return 1.0 - Smooth(-1.0, 3.0, Finite(TempC, 20.0)); }

	double OrographicRainFactor(double AltitudeM)
	{
		const double X = (Finite(AltitudeM, 1000.0) - 1800.0) / 1100.0;
		return 0.65 + 0.85 * std::exp(-X * X);
	}

	double ExtinctionFromVisibility(double VisibilityM) { return 3.912 / Clamp(Finite(VisibilityM, 1e5), 1.0, 1e5); }

	double VisibilityFromExtinction(double BetaPerM)
	{
		const double B = Finite(BetaPerM, 0.0);
		return B <= 3.912e-5 ? 1e5 : 3.912 / B;
	}

	double RainExtinction(double MmPerHour)
	{
		const double R = Clamp(Finite(MmPerHour, 0.0), 0.0, 400.0);
		return R <= 0.0 ? 0.0 : 0.0004356 * std::pow(R, 0.652);
	}

	double SnowExtinction(double WaterEquivMmPerHour)
	{
		const double S = Clamp(Finite(WaterEquivMmPerHour, 0.0), 0.0, 100.0);
		return S <= 0.0 ? 0.0 : 0.003912 * std::pow(S, 0.65);
	}
}
