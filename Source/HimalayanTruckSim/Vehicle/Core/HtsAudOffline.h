// Offline renders of the vehicle sound (no audio device): an rpm sweep, an engine held at one rpm and load, and a scripted drive through the logic and the synthesiser exactly as the game
// runs them (60 frames a second). For the tests (spectrum, levels), the editor's debug command hts.audio.render and the listening notes. Interleaved stereo floats.
#pragma once

#include <vector>

#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	/** Idle to governor in Seconds at a fixed load, the engine alone (exterior). */
	std::vector<float> RenderSweep(const EngineProfile& P, double Seconds, float SampleRate, float Fuel = 0.7f);

	/** The engine held at Rpm and Load through the logic for Seconds, heard from camera view View (1 = the cab). */
	std::vector<float> RenderHold(const EngineProfile& P, double Rpm, double Load, double Seconds, float SampleRate, int View = 2);

	/** A 46 s drive: key on, crank, catch, idle, pull away through the gears under load, the cab view, a lift and the exhaust brake down a hill on gravel, braking to a stop, reverse with
	 *  the reversing alert, key off. */
	std::vector<float> RenderDrive(const EngineProfile& P, float SampleRate);
}
