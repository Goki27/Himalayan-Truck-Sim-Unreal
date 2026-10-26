#pragma once

// How the traffic's horns and lamps sound and look. The driver decides that it honks, flashes or indicates (Hts::DriverEvent,
// Driver::Indicator); this says which horn a kind of vehicle has, how long a tap lasts, how a double honk is spaced, how long a
// headlight flash stays on and how fast an indicator blinks. Plain numbers for the engine layer, which plays them.

#include "HtsDriver.h"

namespace Hts
{
	enum class HornClass : uint8_t { Bike, Small, Car, Bus, Truck };
	HTSTRAFFICCORE_API HornClass HornClassOf(VehicleCategory Category);

	struct SignalShape
	{
		int Taps = 0;             // horn taps (0: no sound)
		double TapSeconds = 0.0;  // each tap
		double GapSeconds = 0.0;  // between taps
		double LampSeconds = 0.0; // the headlights on (a flash), 0 = none
	};
	HTSTRAFFICCORE_API SignalShape ShapeOf(DriverEvent::Kind Kind);
	/** True while the horn sounds, At seconds after the signal began. */
	HTSTRAFFICCORE_API bool HornOn(const SignalShape& Shape, double At);
	/** Seconds from the start of the signal to its end (the last tap, or the lamp). */
	HTSTRAFFICCORE_API double SignalLength(const SignalShape& Shape);
	/** The indicator lamp at Time (seconds on any steady clock): about 90 flashes a minute, half on. */
	HTSTRAFFICCORE_API bool IndicatorLampOn(double Time);
}
