#pragma once

// The lamps of the vehicle the player drives: which lamp burns when, how its beam is shaped and how bright it is. Every number is from a
// regulation (Docs/Research/VEHICLE_LAMPS_REFERENCE.md; India's AIS-008 and AIS-012 take these UNECE rules over):
//   UN R48 (installation): automatic dipped beam (Annex 13), aim (6.2.6.1.2), position lamps with the headlamps (5.12), stop lamps
//          (6.7.7), indicators 90 +- 30 a minute (6.5.9), all main beams together at most 430,000 cd (6.1.9.1);
//   UN R112 (headlamps, class B): the dipped and main beam intensities at the test points (6.2.4, 6.3.3);
//   UN R7 (position and stop lamps), UN R6 (direction indicators): the candela bands.
// Plain C++ (no Unreal): the engine layer (UHtsVehicleLampsComponent) only turns these into lights.

#include "HtsCoreTypes.h"

#include <cstdint>

namespace Hts
{
	/** The sky's daylight scale (HtsEnv::DaylightFromSceneLux): 0 at 3 lux .. 1 at 30,000 lux, linear in the logarithm. */
	HTSTRAFFICCORE_API double DaylightOfLux(double Lux);

	struct LampInput
	{
		double Dt = 0.0;                  // seconds since the last step (<= 0 or NaN: nothing changes)
		double Time = 0.0;                // any steady clock, seconds (the indicators blink on it)
		double Daylight01 = 1.0;          // the sky's light (UHtsTrafficSubsystem::GetDaylight01): NaN = dark
		double FogVisibilityM = 1e9;      // the fog's meteorological visibility
		int Headlights = 0;               // the driver's switch (HtsVeh::PlayerSignals::Headlights): 0 auto, 1 dipped on, 2 main beam held
		int Indicator = 0;                // -1 left, 0 off, +1 right
		bool bHazards = false;
		bool bServiceBrake = false;       // the brake pedal is down (R13: the stop-lamp signal)
		bool bIgnition = true;            // the engine can run (R48 6.7.7.2: no stop lamps without it; the automatic beam needs it too)
	};

	struct LampState
	{
		bool bDipped = false, bMain = false, bPosition = false, bStop = false, bIndicatorLeft = false, bIndicatorRight = false;
		// memory between steps
		bool bAutoOn = false;             // the automatic dipped beam (Annex 13 hysteresis)
		double BrightSeconds = 0.0;       // how long it has been brighter than the switch-off light
		double BlinkFrom = 0.0;           // when the indicator (or hazards) last began, so the first flash comes at once
		int Blinking = 0;                 // what blinks: -1 left, +1 right, 2 hazards, 0 nothing
	};

	/** One step of the player's lamps from the switches, the brake and the light. */
	HTSTRAFFICCORE_API void StepPlayerLamps(const LampInput& In, LampState& S);

	/** A headlamp beam as a spot light: on-axis intensity, the cone half-angles (full intensity inside Inner, nothing outside Outer), the aim
	 *  below the horizon, how far the light is drawn and the colour temperature. */
	struct BeamShape
	{
		double Candela = 0.0, OuterHalfDeg = 0.0, InnerHalfDeg = 0.0, AimDownDeg = 0.0, RangeM = 0.0, Kelvin = 0.0;
	};
	/** The dipped beam of a lamp LampHeightM over the road (R48 6.2.6.1.2: the initial aim is -1.0 .. -1.5 % up to 1.0 m, -1.5 .. -2.0 % above). */
	HTSTRAFFICCORE_API BeamShape DippedBeam(double LampHeightM);
	HTSTRAFFICCORE_API BeamShape MainBeam();
	/** The intensity of a beam OffAxisDeg away from its axis, with the engine's spot falloff (Unreal: saturate((cos a - cos outer) /
	 *  (cos inner - cos outer)) squared), so a test can hold the drawn beam against R112's test points. */
	HTSTRAFFICCORE_API double BeamCandelaAt(const BeamShape& Beam, double OffAxisDeg);

	struct SignalLampLight { double Candela = 0.0, RangeM = 0.0; };
	enum class SignalLampKind : uint8_t { Position, Stop, FrontIndicator, RearIndicator };
	HTSTRAFFICCORE_API SignalLampLight SignalLampOf(SignalLampKind Kind);

	/** Where the lamps of a player vehicle sit, in the space of its body mesh (cm, as UE imported it: the same space as a socket), measured
	 *  from the lens faces of the model (Hts.Lamps.LayoutMatchesTheLenses keeps the table and the meshes together). */
	struct LampLayout
	{
		double Forward[3] = { 1.0, 0.0, 0.0 };  // the vehicle's forward in the mesh (the catalogue's art_yaw turned into a vector)
		double HeadL[3] = {}, HeadR[3] = {}, TailL[3] = {}, TailR[3] = {};
		double IndFL[3] = {}, IndFR[3] = {}, IndRL[3] = {}, IndRR[3] = {};
		double HeadLensCm = 0.0, TailLensCm = 0.0, IndicatorLensCm = 0.0;  // lens diameters
	};
	/** The layout of a catalogue vehicle id (heavy_yak, heavy_markhor, artic_monal, ...); false for one that has none (use its sockets). */
	HTSTRAFFICCORE_API bool PlayerLampLayout(const char* VehicleId, LampLayout& Out);
}
