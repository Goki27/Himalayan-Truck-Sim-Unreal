// What the weather sounds like, as pure functions of the weather Sample (no Unreal types, no audio engine): the gains and pitches the audio code multiplies its loops by. The voices (rain loop, wind roar, wet-tyre
// hiss, snow crunch, thunder) are played by the game's audio code (UHtsWeatherAudio, UHtsVehicleAudio); the curves live here so that they are tested and one number changes them everywhere.
// Starting values for listening tests, not law.
#pragma once

#include <algorithm>
#include <cmath>

#include "World/Core/HtsEnvMath.h"
#include "World/Core/HtsEnvState.h"

namespace HtsEnv
{
	/** Gain of the rain loop, 0 .. 1, from the rain intensity in mm/h: a log curve, drizzle 0.15, steady rain 0.55, a downpour 1. */
	inline double RainLoopGain01(double RainMmH)
	{
		const double R = Clamp(Finite(RainMmH, 0.0), 0.0, 400.0);
		if (R <= 0.0) return 0.0;
		return Clamp01(std::log1p(R * 1.4) / std::log1p(60.0 * 1.4));
	}

	/** Pitch of the rain loop: heavier rain is denser and a little higher (0.9 .. 1.2). */
	inline double RainPitch(double RainMmH)
	{
		return Lerp(0.9, 1.2, Smooth(0.0, 40.0, Finite(RainMmH, 0.0)));
	}

	/** How much of the rain reaches the listener: 1 in the open, muffled in the cab (the roof drums but the sound is dull), almost none in a tunnel. */
	inline double RainListenerFactor(bool bInCab, bool bCovered)
	{
		const double Cab = bInCab ? 0.45 : 1.0;
		return bCovered ? Cab * 0.1 : Cab;
	}

	/** Tyre hiss on a wet road, 0 .. 1: the wet film and the spray of puddles, rising with speed (nothing under walking pace, full from 25 m/s). Snow is a different sound. */
	inline double TyreWetHissGain01(const Sample& S, double SpeedMs)
	{
		const double V = std::fabs(Finite(SpeedMs, 0.0));
		const double Wet = Clamp01(S.Wetness) * (1.0 - Clamp01(S.SnowCover01));
		if (Wet <= 0.0) return 0.0;
		const double Spray = 1.0 + 0.6 * Clamp01(S.Puddle);
		return Clamp01(0.55 * Wet * Spray * Smooth(2.0, 25.0, V));
	}

	/** Crunch of tyres in snow, 0 .. 1: by the snow cover, rising with speed. */
	inline double TyreSnowCrunchGain01(const Sample& S, double SpeedMs)
	{
		const double V = std::fabs(Finite(SpeedMs, 0.0));
		return Clamp01(0.8 * Clamp01(S.SnowCover01) * Smooth(0.5, 15.0, V));
	}

	/** Wind roar at the listener, 0 .. 1, from the relative air speed (the truck's speed and the wind added as the worse of the two plus a quarter of the other); the cab shuts most of it out. */
	inline double WindRoarGain01(double WindSpeedMs, double VehicleSpeedMs, bool bInCab)
	{
		const double W = Clamp(Finite(WindSpeedMs, 0.0), 0.0, 60.0), V = Clamp(std::fabs(Finite(VehicleSpeedMs, 0.0)), 0.0, 80.0);
		const double Air = std::max(W, V) + 0.25 * std::min(W, V);
		const double G = Smooth(2.0, 32.0, Air);
		return Clamp01(G * (bInCab ? 0.35 : 1.0));
	}

	/** Thunder: the sound arrives distance / 343 s after the flash (capped at 60 s), loses level and its high end with the distance. */
	inline double ThunderDelayS(double DistanceM) { return std::min(60.0, Clamp(Finite(DistanceM, 0.0), 0.0, 1e7) / 343.0); }
	inline double ThunderGain01(double DistanceM)
	{
		const double D = Clamp(Finite(DistanceM, 5000.0), 0.0, 20000.0);
		return Clamp01(1.0 - 0.8 * Smooth(300.0, 9000.0, D) - 0.05 * Smooth(9000.0, 20000.0, D));
	}
	inline double ThunderLowPassHz(double DistanceM)
	{
		const double D = Clamp(Finite(DistanceM, 5000.0), 0.0, 20000.0);
		return Lerp(14000.0, 700.0, Smooth(300.0, 12000.0, D));
	}
}
