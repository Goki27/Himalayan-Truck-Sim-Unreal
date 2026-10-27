// The driver's friction clutch on the manual gearbox (the producer, 2026-10-27: "if you release the clutch too early the vehicle stops / the engine stalls ... we are building reality"): the clamp
// over the pedal travel, the keyboard's pedal, the stall speed, the synchroniser's time, the heat of the slip and the over-speed damage. Plain C++ (no Unreal). Vehicle::Step uses it when the driver works
// the pedal (DriverInput::bClutchPedal); the pawn turns the clutch key into a pedal position with Pedal. Numbers and their sources: Docs/Research/TRUCK_PHYSICS_REFERENCE.md section 10 (D-CLUTCH1);
// tests in Tests/VehicleCore/Test_ManualClutch.cpp.
#pragma once

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsVehMath.h"

namespace HtsVeh
{
	namespace Clutch
	{
		// ---- the pedal: 0 = up (the clutch clamped), 1 = on the floor
		constexpr double FullBelow = 0.15;       // the clamp is whole up to here (the free play at the top of the travel)
		constexpr double BiteAt = 0.60;          // the first torque on the way up: 40 % of the travel above the floor (the head: 35-45 %)
		constexpr double FreeFrom = 0.65;        // pressed this far the plate is clear of the disc: a gear goes in without a clash
		constexpr double SyncS = 0.4;            // the synchroniser brings the speeds together and the lever goes in (truck synchromesh 0.3-0.5 s)
		constexpr double StallFraction = 0.75;   // the engine stalls under this share of its idle speed (600 -> 450 rpm: the head's diesel truck)

		// ---- heat: the pressure plate and the flywheel face take the slip's energy, the bell housing's air cools them
		constexpr double HeatCapJK = 15000.0;    // J/K that heat with the faces (a 430 mm truck clutch: pressure plate 40 kg, flywheel 41 kg at 0.54 kJ/kg K; the faces heat first)
		constexpr double CoolWK = 25.0;          // W/K to the air of the bell housing (cools with a time constant of 10 minutes)
		constexpr double SmokeC = 250.0;         // the organic facing smells and smokes from here
		constexpr double FadeC = 300.0, FadeFullC = 450.0, FadeMin = 0.6;   // the friction falls as the facing overheats (back as it cools): to 60 % of the clamp's torque at 450 degrees
		constexpr double GlazeC = 350.0;         // above it the facing glazes for good ...
		constexpr double GlazeRatePer100K = 0.05;// ... this share a second per 100 degrees over it ...
		constexpr double GlazeLoss = 0.5;        // ... and a glaze of 1 (ClutchWear) takes this share of the torque the clamp holds

		// ---- over-speed: above the redline the fuel is cut, the wheels can still drive it faster (a downshift too low with the clutch let out)
		constexpr double OverRevMarginRpm = 50.0;    // over the redline by this the engine is over-revving (the warning)
		constexpr double DamageFraction = 1.2;       // the valves float above 1.2 x the redline: damage grows with the square of the excess ...
		constexpr double DamageRate = 2.0;           // ... 2 x (excess / limit)^2 a second (an engine at 1.5 x the limit is wrecked in 2 s)

		/** The share of the clamp (0..1) at a pedal position: whole up to FullBelow, gone past BiteAt; a pedal that is not a number is up. */
		inline double Engagement(double Pedal)
		{
			if (!std::isfinite(Pedal)) return 1.0;
			return 1.0 - SmoothStep01(FullBelow, BiteAt, Pedal);
		}

		/** The share of the clamp's torque the facing still carries: the fade of a hot facing (back as it cools) and the glaze (ClutchWear 0..1, for good). */
		inline double FrictionShare(double TempC, double Glaze)
		{
			const double Fade = 1.0 - (1.0 - FadeMin) * SmoothStep01(FadeC, FadeFullC, std::isfinite(TempC) ? TempC : 0.0);
			return Fade * (1.0 - GlazeLoss * Clamp01(std::isfinite(Glaze) ? Glaze : 0.0));
		}

		inline double StallRpm(double IdleRpm) { return StallFraction * IdleRpm; }

		// ---- the keyboard's pedal: the key is the driver's foot
		constexpr double KeyDownS = 0.2;         // the foot pushes the pedal to the floor (the head: 0.15-0.3 s)
		constexpr double TapS = 0.3;             // a key held shorter than this is a tap: the quick release (a shift on the move)
		constexpr double QuickUpS = 0.3;         // the quick release, floor to top
		constexpr double ControlledUpS = 0.6;    // the controlled release (the key held longer): the foot lifts fast to the bite, slowly through it
		constexpr double ControlledBiteS = 0.45; // ... of which the bite zone (BiteAt to FullBelow) takes this

		class Pedal
		{
		public:
			explicit Pedal(double StartPos = 0.0) : Pos(std::isfinite(StartPos) ? Clamp01(StartPos) : 0.0) {}
			/** One frame: the key (held = the foot pushes it down) or an analogue pedal 0..1 (a pad's trigger, a wheel's pedal: a number >= 0 wins); returns the pedal position 0..1. */
			double Step(bool bKeyDown, double Analogue, double Dt)
			{
				if (!std::isfinite(Dt) || !(Dt > 0.0)) return Pos;
				Dt = std::min(Dt, 0.25);
				if (std::isfinite(Analogue) && Analogue >= 0.0) { Pos = std::min(1.0, Analogue); bDown = false; bQuick = false; return Pos; }
				if (bKeyDown)
				{
					if (!bDown) HeldS = 0.0;
					bDown = true;
					HeldS += Dt;
					Pos = std::min(1.0, Pos + Dt / KeyDownS);
					return Pos;
				}
				if (bDown) { bDown = false; bQuick = HeldS < TapS; }
				const double AboveBiteS = 0.75 * (ControlledUpS - ControlledBiteS);           // the rest of the controlled release: three quarters above the bite, a quarter in the free play
				const double Rate = bQuick ? 1.0 / QuickUpS
					: Pos > BiteAt ? (1.0 - BiteAt) / AboveBiteS
					: Pos > FullBelow ? (BiteAt - FullBelow) / ControlledBiteS
					: FullBelow / (ControlledUpS - ControlledBiteS - AboveBiteS);
				Pos = std::max(0.0, Pos - Dt * Rate);
				return Pos;
			}
			double Position() const { return Pos; }
		private:
			double Pos = 0.0, HeldS = 0.0;
			bool bDown = false, bQuick = true;
		};
	}
}
