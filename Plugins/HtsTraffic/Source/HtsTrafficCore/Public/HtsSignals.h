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
	/** The brake lamps: lit while the driver brakes (the brain's acceleration below -0.6 m/s2: more than the drag of a lifted foot) and
	 *  while he holds the vehicle standing; out again only above -0.3 m/s2 or when he pulls away (no flicker at the edge). Design values. */
	HTSTRAFFICCORE_API bool BrakeLampOn(double AccelMs2, double SpeedMs, bool bWasOn);
	/** The headlights by the daylight (0 night .. 1 full day) and fog: each driver switches at his own level (0.25-0.45, from his seed),
	 *  always below 300 m of visibility; 0.05 of hysteresis so a passing cloud does not flick them. Design values. */
	HTSTRAFFICCORE_API bool HeadlightsByLight(double Daylight01, double FogVisibilityM, unsigned DriverSeed, bool bWasOn);
}
