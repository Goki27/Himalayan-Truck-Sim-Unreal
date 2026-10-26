#include "World/Core/HtsEnvClimate.h"

#include <cmath>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	namespace
	{
		// Month 1-12, values at 1,000 m (the middle of the hills between Kathgodam at 500 m and Nainital at 2,000 m). Order of the fields: see MonthClimate.
		//                              Max   Min  Rain  Heavy Cloud  RH   Haze  Fog   Wind  Lapse Thunder
		const MonthClimate Table[12] = {
			{ 15.0,  5.0, 0.06, 0.15, 0.30, 0.60, 10.0, 0.35, 0.90, 6.2, 0.02 },   // Jan
			{ 17.0,  6.5, 0.07, 0.15, 0.35, 0.58, 14.0, 0.28, 1.00, 6.4, 0.03 },   // Feb
			{ 22.0, 10.0, 0.07, 0.20, 0.35, 0.50, 18.0, 0.12, 1.10, 6.6, 0.06 },   // Mar
			{ 27.0, 14.5, 0.05, 0.20, 0.30, 0.42, 15.0, 0.05, 1.15, 6.8, 0.12 },   // Apr
			{ 31.0, 18.5, 0.08, 0.30, 0.35, 0.45, 12.0, 0.03, 1.20, 6.8, 0.20 },   // May: hot, dusty, first thunderstorms
			{ 31.0, 20.5, 0.17, 0.45, 0.55, 0.65, 14.0, 0.08, 1.10, 6.0, 0.30 },   // Jun: the monsoon arrives about the third week
			{ 27.0, 20.5, 0.38, 0.50, 0.85, 0.85, 30.0, 0.22, 0.95, 5.2, 0.20 },   // Jul: the wettest month, clouds on the hills all day
			{ 26.0, 20.0, 0.36, 0.50, 0.85, 0.88, 30.0, 0.25, 0.90, 5.2, 0.15 },   // Aug
			{ 26.0, 17.5, 0.20, 0.40, 0.60, 0.78, 28.0, 0.18, 0.85, 5.4, 0.08 },   // Sep: the monsoon withdraws
			{ 24.0, 12.0, 0.04, 0.20, 0.20, 0.62, 35.0, 0.12, 0.80, 6.0, 0.03 },   // Oct: clear, the best views
			{ 20.0,  8.0, 0.01, 0.10, 0.12, 0.58, 30.0, 0.22, 0.80, 6.2, 0.00 },   // Nov
			{ 16.0,  5.5, 0.03, 0.10, 0.22, 0.62, 11.0, 0.38, 0.85, 6.2, 0.01 },   // Dec: cold, valley fog, smoke haze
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
		const double Mean = 0.5 * (C.MaxC + C.MinC) - C.LapseKPerKm * (Alt - 1000.0) / 1000.0;
		const double Amp = 0.5 * (C.MaxC - C.MinC) * (1.0 - 0.35 * Cloud);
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
