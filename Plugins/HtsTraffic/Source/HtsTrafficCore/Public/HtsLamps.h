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
	/** What is shown under the console override hts.Lamps.Player: -1 (or any other value) the state itself, 0 all dark, 1 the headlamps and
	 *  position lamps forced on. */
	HTSTRAFFICCORE_API LampState LampOverride(const LampState& S, int Mode);

	/** A headlamp beam: its peak intensity, how far below the horizon its cut-off lies (0 for the main beam), how far the light is drawn and
	 *  the colour temperature. Its shape is DippedBeamShare / MainBeamCandela, drawn by the engine as a light profile (BeamProfile). */
	struct BeamShape
	{
		double Candela = 0.0, AimDownDeg = 0.0, RangeM = 0.0, Kelvin = 0.0;
	};
	/** The dipped beam of a lamp LampHeightM over the road (R48 6.2.6.1.2: the initial aim is -1.0 .. -1.5 % up to 1.0 m, -1.5 .. -2.0 % above). */
	HTSTRAFFICCORE_API BeamShape DippedBeam(double LampHeightM);
	HTSTRAFFICCORE_API BeamShape MainBeam();
	/** The dipped beam toward ElevDeg (up +) and HeadingDeg (right +) from a level lamp whose cut-off lies CutoffDownDeg below the horizon, as a
	 *  share of its peak: R112 class B mirrored for LEFT-hand traffic (India): the long reach and the cut-off rising at 15 deg on the kerb side. */
	HTSTRAFFICCORE_API double DippedBeamShare(double ElevDeg, double HeadingDeg, double CutoffDownDeg);
	/** The main beam in candela toward a direction: its lobe on the horizon plus the dipped beam, which stays on (R48 6.2.7.2). */
	HTSTRAFFICCORE_API double MainBeamCandela(double ElevDeg, double HeadingDeg, double CutoffDownDeg);
	/** All the light of one lamp's beam (lumen), the integral of its candela over the sphere. */
	HTSTRAFFICCORE_API double BeamLumens(bool bMain, double CutoffDownDeg);
	/** What a lens shows to someone outside its beam: the intensity 10 deg to the side on the horizon (cd); its luminance is this over its area. */
	HTSTRAFFICCORE_API double LensCandela(bool bMain, double CutoffDownDeg);

	/** A signal lamp's light as the engine draws it: a spot (full inside Inner, nothing past Outer, Unreal's falloff in between). The headlamps
	 *  are drawn by their light profile since 31 Oct (BeamProfile; the round spots of 27-30 Oct could not draw R112's cut-off). */
	struct SpotBeam { double Candela = 0.0, OuterHalfDeg = 0.0, InnerHalfDeg = 0.0, PitchDownDeg = 0.0, RangeM = 0.0; };
	HTSTRAFFICCORE_API double SpotCandelaAt(const SpotBeam& Beam, double OffAxisDeg);
	/** The illuminance on a level road AheadM in front of a lamp LampHeightM up (lux, horizontal surface). */
	HTSTRAFFICCORE_API double RoadLux(const SpotBeam& Beam, double LampHeightM, double AheadM);
	/** How many traffic vehicles get real beams at once: the nearest lit ones to the truck (one profiled spot each, both lamps' light, no shadow). */
	constexpr int MaxTrafficBeamVehicles = 4;

	/** What the face of a lit headlamp shows a viewer in the direction ElevDeg (up +) / HeadingDeg (right +) from the lamp's forward, in cd/m2: the
	 *  beam's intensity that way over the lens area seen from there (I / A: along a dipped beam about 1.3 million cd/m2 for a 14 cm lens, the range
	 *  of the glare sources NHTSA tested, 160,000 .. 1,400,000), at least HeadLensFloorCd of reflector glow, nothing from behind. MaxNits caps it
	 *  where the scene colour's float range ends (the engine's hts.Lamps.LensMaxNits). 0 for any value that is not a number, a lens that is not
	 *  there, or a cap that is not positive. */
	constexpr double HeadLensFloorCd = 15.0;   // design value: the reflector's own glow seen from the side
	HTSTRAFFICCORE_API double HeadlampNits(bool bMain, double CutoffDownDeg, double ElevDeg, double HeadingDeg, double LensDiameterCm, double MaxNits);

	/** The luminance a lens disc is drawn at (cd/m2): MaxLensNits * I / (I + 100 cd), a few hundred at most, so a lit lamp does not bloom over
	 *  the night picture and a stop lamp still shows brighter than a tail lamp (a design value: a real lamp face is brighter than a screen can
	 *  show). */
	constexpr double MaxLensNits = 500.0;
	HTSTRAFFICCORE_API double LensNits(double Candela);

	/** Unreal's light profile texture is ProfileSize x ProfileSize: column = angle from the light's axis (0 .. 180 deg), row = angle round it. */
	constexpr int ProfileSize = 512;   // 0.35 deg a texel: the cut-off stays a line on the road at 60-80 m (Unreal's r.IESAtlas.Resolution must match)
	/** A headlamp in the engine since 31 Oct: ONE spot a lamp, its axis ProfileAxisDownDeg under the nose (its up axis in the vertical plane), its
	 *  outer cone ProfileConeHalfDeg (Unreal's widest), shaped by BeamProfile: R112's cut-off line, zone IV and the sign light, which round spots
	 *  could not draw. Pitched so the cone holds the road just ahead, the verges and 35 deg over the horizon, and the horizon ahead lies across
	 *  the texture's columns (0.7 deg a texel up and down). */
	constexpr double ProfileAxisDownDeg = 45.0;
	constexpr double ProfileConeHalfDeg = 80.0;
	/** Fills Out (ProfileSize x ProfileSize, row major, may be null) with the beam, divided by its peak, for a light whose axis is AxisDownDeg
	 *  under the vehicle's nose with its up axis in the vertical plane (90 = straight down, up along the nose); returns the peak in candela (the
	 *  light's intensity), 0 when Out is null. An axis that is not 0 .. 180 deg gives a dark profile (all 0, peak 0). */
	HTSTRAFFICCORE_API double BeamProfile(bool bMain, double CutoffDownDeg, double AxisDownDeg, float* Out);

	struct SignalLampLight { double Candela = 0.0, RangeM = 0.0; };
	enum class SignalLampKind : uint8_t { Position, Stop, FrontIndicator, RearIndicator };
	HTSTRAFFICCORE_API SignalLampLight SignalLampOf(SignalLampKind Kind);
	/** The light of a signal lamp as the engine draws it: a level spot with the lamp's intensity on its axis. */
	HTSTRAFFICCORE_API SpotBeam SignalSpot(SignalLampKind Kind);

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
