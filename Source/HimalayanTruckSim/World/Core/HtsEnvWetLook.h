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
#include <cstdint>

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

	// Where the puddles are (31 Oct, visual review sheet 14: the mask P x 1.15 against the noise covered 80-95 % of a flat road at P 0.72, a silvery road).
	// The puddle state P (0 .. 1, HtsEnvState) is how full the road's low spots are; full, the water covers PuddleMaxAreaShare of a flat road. D (risk):
	// no published ponding-area share of a road was found (31 Oct search: distress manuals record ruts and depressions as areas, a ponding share is to be
	// measured by LiDAR or photogrammetry); the low spots are ruts in the two wheel paths and depressions, a minority of the surface, and the monsoon
	// reference photos show a road dark and wet all over with no standing water seen at a distance.
	constexpr double PuddleMaxAreaShare = 0.15;
	constexpr double PuddleEdgeSharpness = 20.0;    // D: the mask's edge band, 1/20 of the noise range
	constexpr int PuddleTableSteps = 30;
	constexpr double PuddleTableStep = 0.01;        // the table runs over a share of 0 .. 0.3
	// the noise threshold whose mask covers a share K x PuddleTableStep of a flat road, from the noise's own distribution (claude_temp/sky_p5/puddle_table.cpp,
	// 1 million samples; EnvWetLook_PuddlesCoverTheirShareOfAFlatRoad checks it); the HLSL carries the same numbers
	constexpr double PuddleThresholdTable[PuddleTableSteps + 1] = { 0.0140, 0.1808, 0.2120, 0.2333, 0.2501, 0.2642, 0.2765, 0.2876, 0.2976, 0.3069, 0.3156, 0.3237, 0.3314, 0.3387, 0.3457, 0.3524, 0.3590, 0.3653, 0.3714, 0.3774, 0.3832, 0.3889, 0.3944, 0.3998, 0.4051, 0.4103, 0.4155, 0.4205, 0.4254, 0.4303, 0.4351 };

	/** The puddle noise's lattice hash: an integer hash of the cell (Chris Wellons' "lowbias32" finaliser), 0 .. 1 in steps of 2^-24. uint32 arithmetic, so
	 *  the shader (MF_HTS_WeatherSurface) gives the same bits at every coordinate of the map (31 Oct: the sin hash it replaces is float on the GPU and broke
	 *  down at corridor coordinates). Octave 1: the 2.9 m cells, 2: the 0.53 m cells. */
	inline double PuddleHash(int32_t Cx, int32_t Cy, uint32_t Octave)
	{
		uint32_t H = static_cast<uint32_t>(Cx) * 0x8da6b343u ^ static_cast<uint32_t>(Cy) * 0xd8163841u ^ Octave * 0xcb1ab31fu;
		H ^= H >> 16; H *= 0x7feb352du; H ^= H >> 15; H *= 0x846ca68bu; H ^= H >> 16;
		return (H >> 8) * (1.0 / 16777216.0);
	}

	namespace WetLookDetail
	{
		inline double ValueNoise(double X, double Y, uint32_t Octave)
		{
			const double Ix = std::floor(X), Iy = std::floor(Y);
			if (!(std::fabs(Ix) < 2e9 && std::fabs(Iy) < 2e9)) return 1.0;   // off any map (and no undefined cast): dry
			double Fx = X - Ix, Fy = Y - Iy;
			Fx = Fx * Fx * (3.0 - 2.0 * Fx);
			Fy = Fy * Fy * (3.0 - 2.0 * Fy);
			const int32_t Cx = static_cast<int32_t>(Ix), Cy = static_cast<int32_t>(Iy);
			const double A = PuddleHash(Cx, Cy, Octave), B = PuddleHash(Cx + 1, Cy, Octave), C = PuddleHash(Cx, Cy + 1, Octave), D = PuddleHash(Cx + 1, Cy + 1, Octave);
			return (A + (B - A) * Fx) + ((C + (D - C) * Fx) - (A + (B - A) * Fx)) * Fy;
		}
	}

	/** The material function's puddle noise at a world position (cm), 0 .. 1: two octaves of value noise, cells of 2.9 m and 0.53 m (the HLSL's). Not a number: 1 (dry). */
	inline double PuddleNoise(double Xcm, double Ycm)
	{
		if (!std::isfinite(Xcm) || !std::isfinite(Ycm)) return 1.0;
		const double Qx = Xcm * 0.01, Qy = Ycm * 0.01;
		const double N1 = WetLookDetail::ValueNoise(Qx * 0.35, Qy * 0.35, 1), N2 = WetLookDetail::ValueNoise(Qx * 1.9, Qy * 1.9, 2);
		return std::min(1.0, std::max(0.0, 0.65 * N1 + 0.35 * N2));
	}

	/** The noise threshold under which the water covers Share of a flat road (PuddleThresholdTable, linear between its steps; Share cut to the table). */
	inline double PuddleThreshold(double Share)
	{
		const double S = std::isfinite(Share) ? std::min(PuddleTableSteps * PuddleTableStep, std::max(0.0, Share)) / PuddleTableStep : 0.0;
		const int K = std::min(static_cast<int>(S), PuddleTableSteps - 1);
		return PuddleThresholdTable[K] + (PuddleThresholdTable[K + 1] - PuddleThresholdTable[K]) * (S - K);
	}

	/** The puddle mask of a flat road pixel (0 .. 1, before flatness and Ground) at puddle state P and noise N: water on PuddleMaxAreaShare x P of the road. */
	inline double PuddleMask(double P, double N)
	{
		const double Fill = std::isnan(P) ? 0.0 : std::min(1.0, std::max(0.0, P));   // over full is full (the HLSL saturate)
		if (Fill < 0.0001 || !std::isfinite(N)) return 0.0;
		return WetLookDetail::Unit((PuddleThreshold(PuddleMaxAreaShare * Fill) - N) * PuddleEdgeSharpness);
	}
}
