// The look of a wet road: how much darker and how much smoother a surface gets under a water film, and what a puddle is. Plain C++ so that the numbers are tested and so that the material function
// (MF_HTS_WeatherSurface, Source/HimalayanTruckSimEditor/HtsWeatherAssets.cpp) and the core say the same thing; a test pins the HLSL text to these constants.
//
// Sources and classes (30 Oct 2026, WET_STEP1_REPORT.md): S2 = second-hand (a search summary of the paper), D = design value, E = estimate.
//  - A wetted rough surface is darker because light is trapped in the film (Angstrom; Lekner and Dorf, Applied Optics 27(7), 1988) [S2]. Measured: dry sand albedo 0.182, wet 0.091, ratio 0.5 [S2]; concrete albedo lowered
//    by 0.23 on average by simulated rain (LBNL, Pomerantz, Akbari, Levinson), about 0.65 of a 0.35 dry albedo [S2]. No measured wet asphalt albedo found. 0.62 sits between the two: D.
//  - A water film makes the road a specular surface: the CIE road-lighting classes give a wet road Q0 of 0.11 .. 0.25 (W1 .. W4) against 0.07 .. 0.10 dry [S2: AGi32 documentation of the CIE tables], and r(0,2) of a
//    wet rough asphalt more than 12 times the dry value [S2: CIE 2019 session paper PO187]. That is the glare of headlamps and oncoming lamps on a wet night road. The roughness the film gives is E:
//    dry asphalt 0.7 .. 0.9, a damp film on it 0.15 .. 0.3 (0.25 here), standing water 0.02 .. 0.05 (0.03 here).
#pragma once

#include <algorithm>
#include <cmath>

namespace HtsEnv
{
	constexpr double WetAlbedoDrop = 0.38;        // D: the albedo of a fully wet road is 0.62 of the dry one
	constexpr double WetRoughnessFloor = 0.25;    // E: GGX roughness a damp film gives a rough road
	constexpr double PuddleRoughness = 0.03;      // E: still water
	constexpr double PuddleAlbedoScale = 0.45;    // D: a puddle is a dark mirror, on top of the wet film
	// D (31 Oct): natural ground (the landscape: grass canopy, soil clods) keeps its macro-roughness under a film: a faint sheen, never a mirror; and it
	// holds no puddles (standing water on grass and soil lies under the canopy; the road's ruts have it). The darkening stays: wetted particulate surfaces
	// are darker through more forward scattering in the wet layer (Twomey, Bohren and Mergenthaler, "Reflectance and albedo differences between wet and dry
	// surfaces", Applied Optics 25(3) 431-437, 1986 [S2: citation checked, finding from later papers]). The 0.6 itself is a design value (risk).
	constexpr double GroundWetRoughnessFloor = 0.6;

	struct WetLook
	{
		double AlbedoScale = 1.0;   // times the dry base colour
		double Roughness = 0.85;    // GGX roughness
	};

	namespace WetLookDetail
	{
		inline double Unit(double X) { return std::isfinite(X) ? std::min(1.0, std::max(0.0, X)) : 0.0; }
	}

	/** Wetness 0 .. 1 (the film of the weather core), PuddleMask 0 .. 1 (where the pixel lies in a puddle: noise and flatness, per pixel), DryRoughness the surface's own roughness. Out of range and NaN are cut to 0 .. 1; a NaN roughness is a rough road. */
	inline WetLook WetFilmLook(double Wetness, double PuddleMask, double DryRoughness, double Ground = 0.0)
	{
		// Ground 0 .. 1: 0 a road (the default), 1 natural ground (GroundWetRoughnessFloor, no puddles); not a number counts as road
		const double G = WetLookDetail::Unit(Ground);
		const double W = WetLookDetail::Unit(Wetness), P = WetLookDetail::Unit(PuddleMask) * (1.0 - G);
		const double Dry = std::isfinite(DryRoughness) ? std::min(1.0, std::max(0.0, DryRoughness)) : 0.85;
		WetLook L;
		L.AlbedoScale = 1.0 - WetAlbedoDrop * W;
		L.Roughness = Dry + (std::min(Dry, WetRoughnessFloor + (GroundWetRoughnessFloor - WetRoughnessFloor) * G) - Dry) * W;
		L.AlbedoScale *= 1.0 + (PuddleAlbedoScale - 1.0) * P;
		L.Roughness += (PuddleRoughness - L.Roughness) * P;   // the shader lerps toward it
		return L;
	}
}
