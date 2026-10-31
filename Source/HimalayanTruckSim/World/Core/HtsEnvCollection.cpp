#include "World/Core/HtsEnvCollection.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	namespace
	{
		/** The unit vector toward an azimuth / elevation in the game axes (x east, y south, z up), the compass turned by NorthYawDeg: the sky actor's DirectionTo. */
		void CollectionDirection(double AzimuthDeg, double ElevationDeg, double NorthYawDeg, double (&Out)[3])
		{
			const double Az = Rad(AzimuthDeg + NorthYawDeg), El = Rad(ElevationDeg);
			Out[0] = std::cos(El) * std::sin(Az);
			Out[1] = -std::cos(El) * std::cos(Az);
			Out[2] = std::sin(El);
		}
	}

	CollectionValues MakeCollectionValues(const World& W, const Look& L, double CameraAltitudeM, double AltitudeScale, double NorthYawDeg)
	{
		const double Alt = Finite(CameraAltitudeM, ReferenceAltitudeM);
		const double Scale = (std::isfinite(AltitudeScale) && AltitudeScale >= 0.01 && AltitudeScale <= 100.0) ? AltitudeScale : 1.0;
		const double Yaw = Finite(NorthYawDeg, 0.0);
		CollectionValues C;
		C.Scalars = {
			{ "Wetness", L.Wetness }, { "Puddle", L.Puddle }, { "SnowCover", L.SnowCover01 }, { "Ice", L.Ice01 },
			{ "Rain01", L.Rain01 }, { "Snow01", L.Snow01 }, { "Darkness", L.Darkness01 }, { "StarVisibility", L.StarVisibility01 },
			{ "Lightning", L.Lightning01 }, { "FogAmount", L.FogAmount01 }, { "WindSpeed", L.WindSpeedMs }, { "MoonPhase", L.MoonPhase },
			{ "CameraAltitudeM", Alt }, { "AltitudeScale", Scale }, { "RoadTemperatureC", L.TempC },
		};
		// wind in the game plane (the post-process rain leans with it)
		const double WindDir = Rad(L.WindDirDeg);
		C.Scalars.push_back({ "WindDirX", std::cos(WindDir) * L.WindSpeedMs });
		C.Scalars.push_back({ "WindDirY", std::sin(WindDir) * L.WindSpeedMs });
		double Sun[3], Moon[3];
		CollectionDirection(L.SunAzDeg, L.SunElevDeg, Yaw, Sun);
		CollectionDirection(L.MoonAzDeg, L.MoonElevDeg, Yaw, Moon);
		C.Vectors = {
			{ "WindDir", { std::cos(WindDir), std::sin(WindDir), 0.0, L.WindSpeedMs } },
			{ "SunDir", { Sun[0], Sun[1], Sun[2], L.SunElevDeg } },
			{ "MoonDir", { Moon[0], Moon[1], Moon[2], L.MoonIlluminated } },
		};
		// the road's state by real altitude: eight bands of 500 m (0 .. 3,500), four to a vector, so a material interpolates by its own height
		Surface B[8];
		for (int K = 0; K < 8; ++K) B[K] = W.SurfaceAt(K * 500.0);
		auto Band = [&](const char* Name, int First, double Surface::*Field) { C.Vectors.push_back({ Name, { B[First].*Field, B[First + 1].*Field, B[First + 2].*Field, B[First + 3].*Field } }); };
		Band("WetLow", 0, &Surface::Wetness); Band("WetHigh", 4, &Surface::Wetness);
		Band("PuddleLow", 0, &Surface::Puddle); Band("PuddleHigh", 4, &Surface::Puddle);
		Band("SnowLow", 0, &Surface::SnowM); Band("SnowHigh", 4, &Surface::SnowM);
		Band("IceLow", 0, &Surface::Ice); Band("IceHigh", 4, &Surface::Ice);
		// the snow line: the lowest real altitude with 3 cm of snow (a very high number when there is none)
		double Line = 9000.0;
		for (int K = 0; K < 8; ++K)
			if (B[K].SnowM >= 0.03) { Line = K == 0 ? 0.0 : K * 500.0 - 500.0 * Clamp((B[K].SnowM - 0.03) / std::max(1e-4, B[K].SnowM - B[K - 1].SnowM), 0.0, 1.0); break; }
		C.Scalars.push_back({ "SnowLineAltM", Line });
		for (CollectionScalar& S : C.Scalars) S.Value = Finite(S.Value, 0.0);
		for (CollectionVector& V : C.Vectors) for (double& X : V.V) X = Finite(X, 0.0);
		return C;
	}

	CollectionValues ClearDayCollectionDefaults()
	{
		World W;
		W.ApplyPreset(Preset::ClearNoon);
		SiteQuery Q;
		Q.AltitudeM = ReferenceAltitudeM;
		return MakeCollectionValues(W, W.MakeLook(Q), ReferenceAltitudeM, 1.0, 0.0);
	}
}
