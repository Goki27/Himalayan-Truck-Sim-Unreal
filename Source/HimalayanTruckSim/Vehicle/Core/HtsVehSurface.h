// Surface table of the vehicle core: what a wheel stands on. The Unreal glue maps a physical material (PM_HTS_<Kind>) or, until the roads carry them, the road class of the
// generator (cls 0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK of the road graph) to a Surface; the core only sees the friction multiplier and the rolling resistance multiplier
// of a ground hit. Friction is relative to the tyre's dry-asphalt grip (Spec::TyreGrip). Numbers: Wong "Theory of Ground Vehicles" / ISO tyre test ranges, rounded;
// rolling resistance multipliers after the common coefficient tables (asphalt 1, gravel 1.8, dirt 3.5, mud 7, snow 3; textbook values from memory, 2026-10-24 realism pass). They are starting values for playtests, data not law.
#pragma once

#include <cstdint>

#include "Vehicle/Core/HtsVehMath.h"

namespace HtsVeh
{
	enum class Surface : int32_t
	{
		AsphaltDry = 0, AsphaltWet, Concrete, WornAsphalt, Gravel, Dirt, Mud, Snow, Ice, Grass, Ford, Count
	};

	struct SurfaceProps
	{
		const char* Name;
		double Mu;            // friction multiplier of the tyre grip
		double RollMul;       // rolling resistance multiplier
	};

	inline const SurfaceProps& SurfaceOf(Surface S)
	{
		static const SurfaceProps Table[] = {
			{ "asphalt_dry", 1.00, 1.0 },
			{ "asphalt_wet", 0.65, 1.0 },
			{ "concrete", 0.95, 0.9 },
			{ "worn_asphalt", 0.85, 1.2 },
			{ "gravel", 0.65, 1.8 },
			{ "dirt", 0.60, 3.5 },
			{ "mud", 0.35, 7.0 },
			{ "snow", 0.25, 3.0 },
			{ "ice", 0.10, 1.2 },
			{ "grass", 0.50, 2.5 },
			{ "ford", 0.55, 2.0 },
		};
		const int32_t I = static_cast<int32_t>(S);
		return Table[I >= 0 && I < static_cast<int32_t>(Surface::Count) ? I : 0];
	}

	/** The surface of a generated road by its class (road graph cls: 0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK) and structure ("ford" for a river crossing at grade). Wetness 0..1 turns asphalt towards wet. */
	inline Surface SurfaceOfRoadClass(int Cls, bool bFord = false)
	{
		if (bFord) return Surface::Ford;
		switch (Cls)
		{
		case 0: case 1: case 2: return Surface::AsphaltDry;
		case 3: return Surface::WornAsphalt;
		case 4: return Surface::Concrete;
		case 5: return Surface::Gravel;
		default: return Surface::AsphaltDry;
		}
	}

	/** Friction multiplier of a surface under rain: paved surfaces lose up to 35 % of their grip when fully wet (asphalt_wet already is the soaked value). */
	inline double WetMu(Surface S, double Wetness)
	{
		const double Dry = SurfaceOf(S).Mu;
		switch (S)
		{
		case Surface::AsphaltDry: case Surface::Concrete: case Surface::WornAsphalt:
			return Dry * (1.0 - 0.35 * Clamp01(Wetness));
		case Surface::Gravel: case Surface::Dirt: case Surface::Grass:
			return Dry * (1.0 - 0.25 * Clamp01(Wetness));
		default: return Dry;
		}
	}
}
