#include "World/Core/HtsEnvAstro.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	namespace
	{
		struct Place
		{
			double Lat, Lon, Off;
		};

		/** A site with foreign numbers made safe: finite, a latitude inside the globe, a longitude and an offset of sane size. */
		Place Safe(const Site& S)
		{
			return Place{ Clamp(Finite(S.LatDeg, 29.597), -90.0, 90.0), Clamp(Finite(S.LonDeg, 79.659), -360.0, 360.0), Clamp(Finite(S.UtcOffsetH, 5.5), -14.0, 14.0) };
		}

		double SinD(double D) { return std::sin(Rad(D)); }
		double CosD(double D) { return std::cos(Rad(D)); }

		/** Azimuth from north clockwise and elevation of a body from its declination and hour angle (degrees). */
		void HorizonOf(double LatDeg, double DeclDeg, double HaDeg, double& OutElev, double& OutAz)
		{
			const double SinEl = SinD(LatDeg) * SinD(DeclDeg) + CosD(LatDeg) * CosD(DeclDeg) * CosD(HaDeg);
			OutElev = Deg(std::asin(Clamp(SinEl, -1.0, 1.0)));
			OutAz = Wrap360(Deg(std::atan2(SinD(HaDeg), CosD(HaDeg) * SinD(LatDeg) - std::tan(Rad(DeclDeg)) * CosD(LatDeg))) + 180.0);
			if (std::fabs(LatDeg) > 89.999) OutAz = Wrap360(Deg(std::atan2(SinD(HaDeg), CosD(HaDeg) * SinD(LatDeg))) + 180.0);
		}

		struct SunCore
		{
			double Decl, Eot, RaDeg, LonEclDeg;
		};

		SunCore SunAt(double Jd)
		{
			const double T = (Jd - 2451545.0) / 36525.0;
			const double L0 = Wrap360(280.46646 + T * (36000.76983 + 0.0003032 * T));
			const double M = Wrap360(357.52911 + T * (35999.05029 - 0.0001537 * T));
			const double E = 0.016708634 - T * (0.000042037 + 0.0000001267 * T);
			const double C = SinD(M) * (1.914602 - T * (0.004817 + 0.000014 * T)) + SinD(2.0 * M) * (0.019993 - 0.000101 * T) + SinD(3.0 * M) * 0.000289;
			const double TrueLon = L0 + C;
			const double Omega = 125.04 - 1934.136 * T;
			const double Lambda = TrueLon - 0.00569 - 0.00478 * SinD(Omega);
			const double Eps0 = 23.0 + (26.0 + (21.448 - T * (46.815 + T * (0.00059 - T * 0.001813))) / 60.0) / 60.0;
			const double Eps = Eps0 + 0.00256 * CosD(Omega);
			SunCore R;
			R.Decl = Deg(std::asin(SinD(Eps) * SinD(Lambda)));
			R.RaDeg = Wrap360(Deg(std::atan2(CosD(Eps) * SinD(Lambda), CosD(Lambda))));
			R.LonEclDeg = Wrap360(Lambda);
			const double Y = std::tan(Rad(Eps / 2.0)) * std::tan(Rad(Eps / 2.0));
			R.Eot = 4.0 * Deg(Y * SinD(2.0 * L0) - 2.0 * E * SinD(M) + 4.0 * E * Y * SinD(M) * CosD(2.0 * L0) - 0.5 * Y * Y * SinD(4.0 * L0) - 1.25 * E * E * SinD(2.0 * M));
			return R;
		}

		/** Julian day (UT) of a local day number and seconds. */
		double JdOf(const Place& P, int64_t Day, double SecOfDay)
		{
			const double Local = static_cast<double>(Day) * 86400.0 + SecOfDay;
			return 2440587.5 + (Local - P.Off * 3600.0) / 86400.0;
		}

		/** Kasten and Young air mass of a body at an apparent elevation (degrees, 0 or more). */
		double AirMass(double ElevDeg)
		{
			const double H = std::max(0.0, ElevDeg);
			return 1.0 / (SinD(H) + 0.50572 * std::pow(H + 6.07995, -1.6364));
		}

		/** Log-linear interpolation in a table of (elevation, lux), rising in elevation. */
		double LogTable(const double (*Tab)[2], int N, double X)
		{
			if (X <= Tab[0][0]) return Tab[0][1];
			if (X >= Tab[N - 1][0]) return Tab[N - 1][1];
			for (int I = 0; I + 1 < N; ++I)
				if (X <= Tab[I + 1][0])
				{
					const double T = (X - Tab[I][0]) / (Tab[I + 1][0] - Tab[I][0]);
					return std::exp(Lerp(std::log(Tab[I][1]), std::log(Tab[I + 1][1]), T));
				}
			return Tab[N - 1][1];
		}
	}

	double JulianDay(const Site& Where, const Clock& At)
	{
		return JdOf(Safe(Where), At.Day, At.SecOfDay);
	}

	SunState Sun(const Site& Where, const Clock& At)
	{
		const Place P = Safe(Where);
		const double Jd = JdOf(P, At.Day, At.SecOfDay);
		const SunCore S = SunAt(Jd);
		const double UtcMin = std::fmod(std::fmod((At.SecOfDay - P.Off * 3600.0) / 60.0, 1440.0) + 1440.0, 1440.0);
		const double Tst = std::fmod(UtcMin + S.Eot + 4.0 * P.Lon + 1440.0 * 4.0, 1440.0);   // true solar time in minutes
		const double Ha = Tst / 4.0 - 180.0;
		SunState R;
		HorizonOf(P.Lat, S.Decl, Ha, R.ElevDeg, R.AzDeg);
		R.DeclDeg = S.Decl;
		R.EquationOfTimeMin = S.Eot;
		return R;
	}

	MoonState Moon(const Site& Where, const Clock& At)
	{
		const Place P = Safe(Where);
		const double Jd = JdOf(P, At.Day, At.SecOfDay);
		const double D = Jd - 2451543.5;   // days since 1999-12-31 00:00 UT (Schlyter)
		const double N = Wrap360(125.1228 - 0.0529538083 * D);
		const double Inc = 5.1454;
		const double W = Wrap360(318.0634 + 0.1643573223 * D);
		const double A = 60.2666, Ecc = 0.054900;
		const double M = Wrap360(115.3654 + 13.0649929509 * D);
		const double Ws = 282.9404 + 4.70935e-5 * D;
		const double Ms = Wrap360(356.0470 + 0.9856002585 * D);
		const double Ls = Wrap360(Ms + Ws);

		double E = M + Deg(Ecc) * SinD(M) * (1.0 + Ecc * CosD(M));
		E = E - (E - Deg(Ecc) * SinD(E) - M) / (1.0 - Ecc * CosD(E));
		const double Xv = A * (CosD(E) - Ecc), Yv = A * std::sqrt(1.0 - Ecc * Ecc) * SinD(E);
		const double V = Deg(std::atan2(Yv, Xv));
		double R = std::sqrt(Xv * Xv + Yv * Yv);
		const double Vw = V + W;
		const double Xh = R * (CosD(N) * CosD(Vw) - SinD(N) * SinD(Vw) * CosD(Inc));
		const double Yh = R * (SinD(N) * CosD(Vw) + CosD(N) * SinD(Vw) * CosD(Inc));
		const double Zh = R * SinD(Vw) * SinD(Inc);
		double Lon = Deg(std::atan2(Yh, Xh));
		double Lat = Deg(std::atan2(Zh, std::sqrt(Xh * Xh + Yh * Yh)));

		const double Lm = M + W + N, Dm = Lm - Ls, F = Lm - N;
		Lon += -1.274 * SinD(M - 2.0 * Dm) + 0.658 * SinD(2.0 * Dm) - 0.186 * SinD(Ms) - 0.059 * SinD(2.0 * M - 2.0 * Dm) - 0.057 * SinD(M - 2.0 * Dm + Ms)
			+ 0.053 * SinD(M + 2.0 * Dm) + 0.046 * SinD(2.0 * Dm - Ms) + 0.041 * SinD(M - Ms) - 0.035 * SinD(Dm) - 0.031 * SinD(M + Ms) - 0.015 * SinD(2.0 * F - 2.0 * Dm)
			+ 0.011 * SinD(M - 4.0 * Dm);
		Lat += -0.173 * SinD(F - 2.0 * Dm) - 0.055 * SinD(M - F - 2.0 * Dm) - 0.046 * SinD(M + F - 2.0 * Dm) + 0.033 * SinD(F + 2.0 * Dm) + 0.017 * SinD(2.0 * M + F);
		R += -0.58 * CosD(M - 2.0 * Dm) - 0.46 * CosD(2.0 * Dm);

		// ecliptic -> equatorial
		const double Oblq = 23.4393 - 3.563e-7 * D;
		const double Xe = CosD(Lat) * CosD(Lon), Ye = CosD(Lat) * SinD(Lon), Ze = SinD(Lat);
		const double Xq = Xe, Yq = Ye * CosD(Oblq) - Ze * SinD(Oblq), Zq = Ye * SinD(Oblq) + Ze * CosD(Oblq);
		const double Ra = Deg(std::atan2(Yq, Xq));
		const double Decl = Deg(std::atan2(Zq, std::sqrt(Xq * Xq + Yq * Yq)));
		const double Gmst = 280.46061837 + 360.98564736629 * (Jd - 2451545.0);
		const double Ha = Wrap360(Gmst + P.Lon - Ra);

		MoonState Out;
		HorizonOf(P.Lat, Decl, Ha, Out.ElevDeg, Out.AzDeg);
		const double Parallax = Deg(std::asin(Clamp(1.0 / std::max(R, 50.0), 0.0, 1.0)));   // the moon is near: look from the ground, not the centre of the earth
		Out.ElevDeg -= Parallax * CosD(Out.ElevDeg);
		Out.DistanceKm = R * 6378.137;

		const double SunLon = Wrap360(Ls + 1.915 * SinD(Ms) + 0.020 * SinD(2.0 * Ms));
		const double CosElong = Clamp(CosD(Lat) * CosD(Lon - SunLon), -1.0, 1.0);
		Out.ElongationDeg = Deg(std::acos(CosElong));
		Out.Illuminated = (1.0 - CosElong) * 0.5;
		Out.Phase = Wrap360(Lon - SunLon) / 360.0;
		return Out;
	}

	SunTimes SunTimesOfDay(const Site& Where, int64_t Day)
	{
		const Place P = Safe(Where);
		SunTimes T;
		auto NoonAt = [&](double AroundH) {
			const SunCore S = SunAt(JdOf(P, Day, AroundH * 3600.0));
			return 12.0 + (15.0 * P.Off - P.Lon) / 15.0 - S.Eot / 60.0;
		};
		double Noon = 12.0;
		for (int I = 0; I < 3; ++I) Noon = NoonAt(Noon);
		T.NoonH = Noon;
		auto HalfDay = [&](double AtH, bool& OutPolar, bool& OutNever) {
			const SunCore S = SunAt(JdOf(P, Day, AtH * 3600.0));
			const double Cos = (SinD(-0.833) - SinD(P.Lat) * SinD(S.Decl)) / std::max(1e-9, CosD(P.Lat) * CosD(S.Decl));
			OutPolar = Cos < -1.0;
			OutNever = Cos > 1.0;
			return Deg(std::acos(Clamp(Cos, -1.0, 1.0))) / 15.0;
		};
		bool bPolarDay = false, bPolarNight = false;
		double Half = HalfDay(Noon, bPolarDay, bPolarNight);
		double Rise = Noon - Half, Set = Noon + Half;
		for (int I = 0; I < 3 && !bPolarDay && !bPolarNight; ++I)   // the declination moves during the day: re-evaluate at each event
		{
			bool A, B;
			Rise = Noon - HalfDay(Rise, A, B);
			Set = Noon + HalfDay(Set, A, B);
		}
		T.bRises = !bPolarDay && !bPolarNight;
		T.RiseH = Rise;
		T.SetH = Set;
		T.DayLengthH = bPolarDay ? 24.0 : (bPolarNight ? 0.0 : Set - Rise);
		return T;
	}

	double SunDirectLux(double ElevDeg)
	{
		const double H = Clamp(Finite(ElevDeg, -90.0), -90.0, 90.0);
		const double Fade = Smooth(-1.2, 0.2, H);
		if (Fade <= 0.0) return 0.0;
		return 127500.0 * std::exp(-0.2 * AirMass(H)) * Fade;
	}

	double SkyLux(double SunElevDeg)
	{
		static const double Tab[][2] = {
			{ -90.0, 0.0002 }, { -18.0, 0.0005 }, { -12.0, 0.03 }, { -6.0, 3.4 }, { -3.0, 40.0 }, { 0.0, 400.0 },
			{ 5.0, 3000.0 }, { 15.0, 7500.0 }, { 30.0, 11500.0 }, { 60.0, 16000.0 }, { 90.0, 18000.0 } };
		return LogTable(Tab, static_cast<int>(sizeof(Tab) / sizeof(Tab[0])), Clamp(Finite(SunElevDeg, -90.0), -90.0, 90.0));
	}

	double MoonDirectLux(const MoonState& M)
	{
		const double H = Clamp(Finite(M.ElevDeg, -90.0), -90.0, 90.0);
		const double Il = Clamp01(Finite(M.Illuminated, 0.0));
		return 0.25 * std::pow(Il, 3.5) * std::exp(-0.2 * (AirMass(H) - 1.0)) * Smooth(-0.5, 0.5, H);
	}

	double SunColourKelvin(double ElevDeg)
	{
		return 2000.0 + 3800.0 * Smooth(0.0, 20.0, Finite(ElevDeg, 0.0));
	}
}
