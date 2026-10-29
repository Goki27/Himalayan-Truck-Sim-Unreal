// Grip of a wheel's ground: the surface under it (HtsVehSurface.h: a physical material's name, or a road class) combined with the weather on it (wet film, standing water, snow cover, black ice)
// into the friction multiplier and the rolling-resistance multiplier of a ground hit (GroundHit::Mu, RollMul). Plain C++, no Unreal types, no state: the game thread samples the world state
// (HtsEnv::Sample) at the truck a few times a second and pushes a GripEnv by value to the physics thread, whose wheel traces call ApplyGrip. Sources, numbers and their uncertainty: Docs/SURFACE_GRIP.md.
//
// Mu is relative to the tyre's dry-asphalt grip (Spec::TyreGrip), like the table. The load sensitivity of the truck tyre (Spec::LoadSensitivity / LoadSensitivityLong) is already in the core
// and acts on top of this multiplier, per wheel and per newton of load.
#pragma once

#include <cstdint>
#include <cstring>
#include <type_traits>

#include "Vehicle/Core/HtsVehSurface.h"
#include "Vehicle/Core/HtsVehTypes.h"

namespace HtsVeh
{
	/** The weather on the road under a truck, 0..1 each: the part of HtsEnv::Sample the grip needs (the vehicle core does not know the world core). Zeros = a dry road. */
	struct GripEnv
	{
		double Wetness = 0.0;        // wet film on the road
		double Puddle = 0.0;         // share of the road under standing water
		double SnowCover01 = 0.0;    // how much of the road is white
		double Ice01 = 0.0;          // black ice
	};
	static_assert(std::is_trivially_copyable<GripEnv>::value, "GripEnv is pushed by value into the physics thread");

	/** A wheel's ground: friction and rolling-resistance multipliers, and what the tyre is mostly on. */
	struct Grip
	{
		double Mu = 1.0;
		double RollMul = 1.0;
		Surface Kind = Surface::AsphaltDry;
	};

	/** The surface of a physical material by its name (PM_HTS_<Kind>, or any landscape layer material that names its kind); no name, an empty or an unknown one = dry asphalt (what the grip was before). */
	inline Surface SurfaceOfMaterialName(const char* Name)
	{
		if (!Name) return Surface::AsphaltDry;
		auto Has = [Name](const char* Part) { return std::strstr(Name, Part) != nullptr; };
		if (Has("Wet")) return Surface::AsphaltWet;
		if (Has("Concrete")) return Surface::Concrete;
		if (Has("Worn")) return Surface::WornAsphalt;
		if (Has("Gravel") || Has("Kankar")) return Surface::Gravel;
		if (Has("Dirt") || Has("Soil") || Has("Earth")) return Surface::Dirt;
		if (Has("Mud")) return Surface::Mud;
		if (Has("Snow")) return Surface::Snow;
		if (Has("Ice")) return Surface::Ice;
		if (Has("Grass")) return Surface::Grass;
		if (Has("Ford") || Has("Water")) return Surface::Ford;
		return Surface::AsphaltDry;
	}

	namespace GripDetail
	{
		/** 0..1; not a number, negative and absent = 0 (no information = no effect), above 1 = 1. */
		inline double Unit(double V) { return V >= 0.0 ? (V > 1.0 ? 1.0 : V) : 0.0; }

		constexpr double PavedWetLoss = 0.35;     // soaked paved road: 35 % of the dry grip lost (HtsVeh::WetMu, the environment's GripScale)
		constexpr double UnpavedWetLoss = 0.25;   // soaked gravel, dirt, grass
		constexpr double PuddleLoss = 0.15;       // standing water on a soaked road: 15 % more
		constexpr double SnowRollMul = 3.0;       // packed snow: rolling resistance 3 times the asphalt's (table value)
		constexpr double IceRollMul = 1.2;
		constexpr double MuFloor = 0.05, RollFloor = 0.5, RollCeil = 10.0;
	}

	/** The grip of a Base surface under the weather Env. Paved surfaces lose grip to the wet film and to standing water (the "wet asphalt" surface is already soaked and loses it only to puddles),
	 *  unpaved ones to the film; a white road is snow and an icy one is ice, whatever is under it (snow before ice: the tyre meets the snow); snow and ice never raise a surface's grip. */
	inline Grip GripOf(Surface Base, const GripEnv& Env)
	{
		using namespace GripDetail;
		const int32_t Id = static_cast<int32_t>(Base);
		if (Id < 0 || Id >= static_cast<int32_t>(Surface::Count)) Base = Surface::AsphaltDry;
		const SurfaceProps& Props = SurfaceOf(Base);
		const double Wet = Unit(Env.Wetness), Puddle = Unit(Env.Puddle), Snow = Unit(Env.SnowCover01), Ice = Unit(Env.Ice01);

		double Mu = Props.Mu, Roll = Props.RollMul;
		switch (Base)
		{
		case Surface::AsphaltDry: case Surface::Concrete: case Surface::WornAsphalt:
			Mu *= (1.0 - PavedWetLoss * Wet) * (1.0 - PuddleLoss * Puddle * Wet);
			break;
		case Surface::AsphaltWet:
			Mu *= 1.0 - PuddleLoss * Puddle;          // soaked by definition: only standing water costs more
			break;
		case Surface::Gravel: case Surface::Dirt: case Surface::Grass:
			Mu *= 1.0 - UnpavedWetLoss * Wet;
			break;
		default: break;                               // mud, snow, ice, ford: what they are
		}
		const double SnowMu = SurfaceOf(Surface::Snow).Mu, IceMu = SurfaceOf(Surface::Ice).Mu;
		Mu += ((Mu < SnowMu ? Mu : SnowMu) - Mu) * Snow;
		Roll += ((Roll > SnowRollMul ? Roll : SnowRollMul) - Roll) * Snow;
		const double IceW = Ice * (1.0 - Snow);
		Mu += ((Mu < IceMu ? Mu : IceMu) - Mu) * IceW;
		Roll += ((Roll > IceRollMul ? Roll : IceRollMul) - Roll) * IceW;

		Grip Out;
		Out.Mu = Clamp(Mu, MuFloor, 1.0);
		Out.RollMul = Clamp(Roll, RollFloor, RollCeil);
		Out.Kind = Snow > 0.5 ? Surface::Snow : (IceW > 0.5 ? Surface::Ice : Base);
		return Out;
	}

	/** Fill the friction, rolling resistance and surface id of a ground hit of a Base surface under Env. */
	inline void ApplyGrip(GroundHit& Hit, Surface Base, const GripEnv& Env)
	{
		const Grip Gr = GripOf(Base, Env);
		Hit.Mu = Gr.Mu;
		Hit.RollMul = Gr.RollMul;
		Hit.Surface = static_cast<int32_t>(Gr.Kind);
	}
}
