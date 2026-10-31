// The look of falling rain on the screen (the streaks of M_HTS_PP_Weather, Source/HimalayanTruckSimEditor/HtsWeatherAssets.cpp): how long and how wide a drop's
// streak is at a distance, and how bright. Plain C++ so the numbers are tested and the HLSL is pinned to them (Test_EnvRainLook.cpp).
//
// 31 Oct (visual review 28): the streaks were a constant colour added after the tone mapper (seen in total darkness: rain lit by nothing) and their three
// layers (8, 28, 98 m) shrank only 2 times from near to far where perspective shrinks them 12 times.
//  - A drop emits nothing: it shows the light around it (it refracts and reflects its surroundings). Its streak is the local scene light times RainDropGain.
//  - Fall speed: v(D) = 9.65 - 10.3 exp(-0.6 D) m/s, D in mm (Atlas, Srivastava and Sekhon 1973, Rev. Geophys. 11, a fit to the laboratory "gold standard"
//    of Gunn and Kinzer 1949, J. Meteor. 6, 243-248) [S2]; 6.55 m/s for a 2 mm drop. The streak is the path during the exposure time: on the screen
//    v t / (2 d tan(vfov / 2)) of its height at distance d, a drop of D / (2 d tan(vfov / 2)) wide.
//  - The exposure time 1/30 s (a night photo or video frame; the eye integrates about as long) and the 2 mm drop are design values (D); the layers'
//    distances and the drop gain are design values too. Rain farther than the last layer is the volumetric fog's haze, not streaks.
#pragma once

#include <algorithm>
#include <cmath>

namespace HtsEnv
{
	constexpr double RainDropDiameterMm = 2.0;    // D: a typical drop of moderate rain
	constexpr double RainExposureS = 1.0 / 30.0;  // D
	constexpr double RainDropGain = 1.6;          // D: a lit drop against the light around it (refraction gathers it)
	constexpr double RainLayerNearM = 2.0;        // D: the streak layers at 2, 6 and 18 m (x RainLayerStep)
	constexpr double RainLayerStep = 3.0;

	/** Terminal fall speed (m/s) of a drop of D mm (Atlas et al. 1973 fit to Gunn and Kinzer 1949); 0 for no drop. */
	inline double DropFallSpeedMs(double DiameterMm)
	{
		if (!std::isfinite(DiameterMm) || DiameterMm <= 0.0) return 0.0;
		return std::max(0.0, 9.65 - 10.3 * std::exp(-0.6 * DiameterMm));
	}

	/** The streak's length as a share of the screen height for a drop DistM away, CotHalfVFov = 1 / tan(vertical fov / 2) (the projection's [1][1]). */
	inline double RainStreakLength(double DistM, double CotHalfVFov)
	{
		if (!(DistM > 0.0) || !std::isfinite(DistM) || !(CotHalfVFov > 0.0) || !std::isfinite(CotHalfVFov)) return 0.0;
		return DropFallSpeedMs(RainDropDiameterMm) * RainExposureS * CotHalfVFov / (2.0 * DistM);
	}

	/** The drop's width as a share of the screen height (often under a pixel: the shader spreads it over one pixel and dims it by the ratio). */
	inline double RainStreakWidth(double DistM, double CotHalfVFov)
	{
		if (!(DistM > 0.0) || !std::isfinite(DistM) || !(CotHalfVFov > 0.0) || !std::isfinite(CotHalfVFov)) return 0.0;
		return RainDropDiameterMm * 0.001 * CotHalfVFov / (2.0 * DistM);
	}

	/** What a streak pixel shows over Background (display value) with LocalLight around it: the drop's light, RainDropGain x LocalLight, over Coverage (0 .. 1). */
	inline double RainStreakPixel(double Background, double LocalLight, double Coverage)
	{
		const auto U = [](double X) { return std::isfinite(X) ? std::max(0.0, X) : 0.0; };
		const double C = std::isfinite(Coverage) ? std::min(1.0, std::max(0.0, Coverage)) : 0.0;
		const double B = U(Background);
		return B + (RainDropGain * U(LocalLight) - B) * C;
	}
}
