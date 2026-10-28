// The vehicle sound as plain data (no Unreal types): what the truck tells the audio (AudioIn), the engine it sounds like (EngineProfile), what the logic hands to the synthesiser every
// frame (SynthParams) and to the sample voices (AudioOut). The logic (HtsAudLogic.h) turns AudioIn into the rest; the synthesiser (HtsAudSynth.h) renders SynthParams on the audio thread;
// the Unreal glue (Vehicle/HtsVehicleAudio.*) only copies numbers. Docs/DRIVING.md "Vehicle audio v3", research in Docs/Research/VEHICLE_AUDIO_REFERENCE.md.
#pragma once

#include <cstdint>

namespace HtsAud
{
	constexpr int MaxWheels = 24;

	/** What a tyre stands on, as the audio hears it (the core's HtsVeh::Surface folded into five sounds). */
	enum class TyreSound : int32_t { Asphalt = 0, Wet, Gravel, Dirt, Mud, Count };

	/** How the reversing alert sounds: the plain beeper of the recordings, or the tune many Indian trucks play (our own melody, synthesised). */
	enum class ReverseAlert : int32_t { Beeper = 0, Jingle };

	constexpr int MaxCylinders = 12;

	/** The engine and the truck around it. The profiles are data (Data/Audio/engine_sounds.json, HtsAudProfiles.h); MakeHeavy6 / MakeMedium4 are the fallbacks without the file. Every number is in
	 *  Docs/Research/VEHICLE_AUDIO_REFERENCE.md with its source. */
	struct EngineProfile
	{
		int Cylinders = 6;                // four-stroke, even firing (inline, or a V with a cross-plane crank): f_fire = rpm / 60 x Cylinders / 2
		int FiringOrder[MaxCylinders] = {};   // 1-based cylinder numbers in firing order; all 0 = 1, 2, 3 ... (the order only matters with two banks)
		int Bank[MaxCylinders] = {};      // the exhaust bank of cylinder n (index n - 1): 0 or 1. A V8's two banks each fire unevenly (180-90-180-270 crank degrees): the burble
		double BankGain[2] = { 1.0, 1.0 };    // how loud each bank's pulses reach the pipe (the far bank's longer downpipe is quieter)
		double BankDelayMs = 0.0;         // bank 1's pulses arrive this much later (the path difference of the two downpipes)
		double CylinderSpread = 0.15;     // 0..0.5, how unalike the cylinders push (+-): the lumpy idle; a worn old engine more
		double IdleRpm = 650.0;
		double GovernorRpm = 2400.0;      // the governor cuts the fuel above this
		double CatchRpm = 0.0;            // rpm at which a cranked engine fires by itself; 0 = 0.55 x idle
		double ExhaustFormantHz[3] = { 90.0, 185.0, 340.0 };   // fixed resonances of the exhaust pipe and silencer: the harmonics move with the rpm, these do not (the character of the engine)
		double ExhaustFormantGain[3] = { 1.0, 0.7, 0.35 };
		double ClatterHz = 2300.0;        // centre of the injection knock of a direct-injection diesel
		double Clatter = 0.55;            // 0..1, how much knock (an old mechanical-pump engine more, common rail less)
		double CabBoomHz = 68.0;          // the cab's low resonance: the drone you hear inside when a firing harmonic meets it
		bool bTurbo = true;
		double TurboWhineHz = 3200.0;     // the audible whistle at full boost
		double TurboSpoolS = 0.9;         // time constant of the spool (the core's TurboLag)
		bool bBlowOff = false;            // a dump valve (real truck diesels have none: the wastegate whoosh only); a profile may want it for the trailer
		bool bCompressionBrake = false;   // a compression-release brake ("jake"): a hard bark per cylinder. false: the exhaust flap brake of Indian trucks, a hollow buzz
		double GearTeeth = 31.0;          // mesh teeth of the loaded gear pair: the whine is teeth x countershaft rpm
		int DirectGear = 0;               // the gear that is direct drive (no gear pair loaded: quiet); 0 = the top gear
		int TopGear = 6;
		double TransferTeeth = 0.0;       // teeth of the transfer box's low-range gear pair (it whines in low range: teeth x the gearbox's output shaft); 0 = no transfer box
		// the vehicle around the engine (the traffic voices use these; the player's truck has its physics)
		double Level = 1.0;               // how loud it passes at full throttle, relative to a heavy truck (a car about 0.5, a bike 0.6)
		double TopSpeedKmh = 80.0;        // road speed at the governor in top gear: with RatioSpread it sets the rpm of a traffic vehicle from its speed
		double RatioSpread = 8.0;         // first gear's ratio over top gear's (a car about 3.5, a truck 8-12)
		double TyreNoise = 1.0;           // the tyre roar at a given speed, relative to a truck's (a car's narrower tyres about 0.6)
		bool bAirBrakes = true;           // air brakes: the brake-release puff, the parking valve, the dryer's purge (cars, bikes and rickshaws have none)
		double FanBlades = 0.0;           // an air-cooled engine's axial fan: blades (0 = water-cooled, no fan howl)
		double FanRatio = 0.0;            // the fan's speed over the crank's
		bool bCvt = false;                // a scooter's belt variator: no gear steps, the rpm held near the power while it gathers speed; GearTeeth is then the whine's order (Hz = order x rpm / 60)
		double CabResonanceGain = 0.9;
		ReverseAlert Reverse = ReverseAlert::Jingle;
		uint32_t Seed = 0x5EED1A11u;      // the personality of the engine: the small cylinder-to-cylinder differences that make an idle lumpy
	};

	/** The heavy 6x4 (a 6-cylinder 11 L class turbo diesel, exhaust brake). */
	EngineProfile MakeHeavy6();
	/** The medium truck (a 4-cylinder 4 L class turbo diesel, louder clatter, higher governor). */
	EngineProfile MakeMedium4();

	struct WheelIn
	{
		bool bContact = false;
		TyreSound Sound = TyreSound::Asphalt;
		double SlipAngle = 0.0;           // rad
		bool bLocked = false, bSpinning = false;
		double Compression = 0.0;         // m
	};

	/** Every frame from the truck (the pawn's sim output and its keys). Foreign numbers: every field may be NaN, infinite or out of range; the logic cleans them. */
	struct AudioIn
	{
		double Rpm = 0.0;
		double Throttle = 0.0;            // pedal 0..1 after the traction control
		double EngineLoad = -1.0;         // the engine's share of its full torque from the sim (TractiveLoad), 0..1; -1 unknown: the pedal stands in
		double GradePct = 0.0;            // the road's grade, + uphill
		double SpeedMs = 0.0;             // along the body, + forward
		int32_t Gear = 0;                 // -1 R, 0 N, 1..
		bool bShifting = false;           // the torque gap of a shift
		double GearRatio = 0.0;           // the gearbox ratio of the gear in use (the transfer box turns at rpm / ratio); 0 = unknown
		bool bLowRange = false;           // the transfer box is in low range
		bool bAutoBox = true;
		bool bIgnition = false;           // the fuel is on
		bool bStarter = false;            // the starter key is held
		bool bEngineBrake = false;        // the exhaust / compression brake acts this frame
		double RetarderLevel = 0.0;       // 0..1
		double Brake = 0.0;               // service brake applied 0..1
		bool bParkingBrake = true;
		double BrakeTempC = 25.0;
		double AirBar = 8.0;
		double AirMaxBar = 8.0;           // the governor of the compressor cuts out here
		double ClutchSlipRpm = 0.0;
		double ClutchPedal = 0.0;         // the driver's clutch pedal 0 up .. 1 on the floor (Pure real; 0 otherwise)
		int32_t StallCount = 0, GrindCount = 0;   // the sim's stalls and refused shifts so far (they only grow: a change plays the stall / the clash)
		double AccelZ = 0.0;              // body vertical acceleration, m/s^2 (gravity removed is not required: the logic high-passes it)
		double RollRate = 0.0, PitchRate = 0.0;   // rad/s, the body's
		double CargoFraction = 0.0;       // 0 empty .. 1 laden: an empty body rattles
		int NumWheels = 0;
		WheelIn Wheels[MaxWheels];
		// weather (the sky-weather session's hooks, HtsEnv::Sample numbers)
		double RainMmH = 0.0, Wetness = 0.0, Puddle = 0.0, SnowCover = 0.0, WindMs = 0.0;
		bool bCovered = false;            // in a tunnel or under a roof
		// the cab
		int Indicator = 0;                // -1 left, 0 off, +1 right (HtsVehSignals.h)
		bool bHazards = false;
		// listener
		int View = 2;                     // camera view 1..7 (HtsVehView.h): 1 is the driver's eye, inside the cab
		bool bPaused = false;
	};

	/** One-shot events of a frame for the sample voices (counters in the glue: none can be lost). */
	struct AudioEvents
	{
		bool StarterOn = false, StarterOff = false;     // the starter motor engages / lets go
		bool IndicatorClick = false;                    // the relay ticked (on) or tocked (off) this frame
		bool Catch = false;                             // a cranked engine fires and runs
		bool Stall = false;                             // the engine stops (key off or stalled)
		bool Shift = false;                             // a gear change: Clunk 0..1 loudness, ClunkPitch
		double Clunk = 0.0, ClunkPitch = 1.0;
		bool BrakePuff = false; double PuffGain = 0.0;  // air out of the brake chambers after an application
		bool ParkingOn = false, ParkingOff = false;     // the hand valve: a long hiss on, a short one off
		bool CompressorUnload = false;                  // the governor cuts out: the dryer purges
		bool BlowOff = false;
		bool BodyThump = false; double Thump = 0.0;     // a bump stop or a pothole, 0..1
	};

	constexpr int UnityMaxLayers = 4;

	/** The Unity project's truck mix (HtsAudUnity.h) as the game thread sends it every frame. Counters fire one-shots. */
	struct UnityParams
	{
		bool bOn = false;                                     // play the Unity mix (and mute the synthesiser's own engine and bed)
		float LayerGain[UnityMaxLayers] = {};
		float LayerPitch[UnityMaxLayers] = { 1.f, 1.f, 1.f, 1.f };
		int LayerClip[UnityMaxLayers] = {};
		float LowPassHz = 4500.f;
		float StarterGain = 0.f;                              // the starter loop while cranking
		float CatchSeconds = 0.f;
		uint32_t CatchCount = 0, StopCount = 0, PuffCount = 0, ReleaseCount = 0, HornCount = 0, ShiftCount = 0;
		float ShiftGain = 0.f;                                // the gear change's recording (TruckAudio.OnGearChanged: 0.7 x the SFX slider)
		float PuffGain = 0.f;
		float BeeperGain = 0.f;
		float Roar = 0.f, Wind = 0.f, Turbo = 0.f, TurboPitch = 1.f, Jake = 0.f;   // ProceduralTruckNoise's levels
	};

	/** The event cues (HtsAudCue.h): the sounds that must read over the engine. */
	enum class CueKind : int { Shift = 0, ClutchDown, ClutchUp, Grind, Stall, Release, Horn, Puff, ShiftAuto, Count };      // Shift: a manual gear change, ShiftAuto: the automatic's
	constexpr int CueKinds = static_cast<int>(CueKind::Count);

	/** The cues as the game thread sends them: a counter that moved starts its cue. */
	struct CueParams
	{
		uint32_t Count[CueKinds] = {};
		float TrimDb[CueKinds] = {};      // on top of the cue's own level over the bed (the turbo dump's softer puff)
		float Starter = 0.f;              // 0..1 the starter motor's loop while cranking
		bool bRecorded = false;           // the recorded cues (starter, release, horn, puff) are this mix's: the Unity style
	};

	/** What the synthesiser renders (audio thread). Targets: the synthesiser ramps every number over its block, so a jump here is no click. Counters trigger its one-shots. */
	struct SynthParams
	{
		float Rpm = 0.f;
		float Fire = 0.f;                 // 0..1 share of the cylinders that fire (0: cranking or the fuel cut, coasting)
		float Fuel = 0.f;                 // 0..1 how hard each firing pushes (load)
		float Rough = 0.f;                // 0..1 cycle-to-cycle variation (cold start, catch, stall)
		float EngineGain = 0.f;
		float EngineBrake = 0.f;          // 0..1
		float Strain = 0.f;               // 0..1 how hard the engine labours (load, lugging, the grade): its harshness, knock, rattle
		float Boost = 0.f;                // 0..1 turbo
		float TurboGain = 1.f;            // the player's turbo volume (players asked ETS2 for a slider: the whistle annoys some)
		float GearWhineHz = 0.f, GearWhineGain = 0.f;
		float TransferWhineHz = 0.f, TransferWhineGain = 0.f;   // the transfer box in low range
		float RetarderHz = 0.f, RetarderGain = 0.f;
		float StarterGain = 0.f, StarterHz = 0.f;       // the starter motor's whine (under the recorded starter loop)
		float Tyre[static_cast<int>(TyreSound::Count)] = {};   // gain of each surface's rolling sound
		float TyreHz = 0.f;               // centre of the tread hum
		float Skid = 0.f, SkidHz = 1200.f;
		float Wind = 0.f, WindHz = 300.f;
		float Rain = 0.f;                 // drops on the cab / the road
		float Rattle = 0.f;               // cargo, chains, an empty body: clicks per second scale
		float Creak = 0.f, CreakHz = 600.f;
		float Squeal = 0.f, SquealHz = 1800.f;          // the brakes
		float Interior = 0.f;             // 0 outside .. 1 inside the cab
		float DistanceGain = 1.f;         // the camera's distance from the truck (outside views)
		float AirLowpassHz = 20000.f;
		float Master = 1.f;
		float JingleGain = 0.f;           // the reversing tune
		// one-shots: the synthesiser fires one when its counter moved
		uint32_t AirHissCount = 0; float AirHissGain = 0.f, AirHissSeconds = 0.f;
		uint32_t ThumpCount = 0; float ThumpGain = 0.f;
		uint32_t BlowOffCount = 0;
		uint32_t ThunderCount = 0; float ThunderGain = 0.f, ThunderLowpassHz = 2000.f;
		uint32_t ClickCount = 0; float ClickGain = 0.f; bool bClickOn = true;     // the indicator relay: a tick when the lamp comes on, a lower tock when it goes off
		UnityParams Unity;                // the Unity mix (on when the glue has its recordings)
		CueParams Cues;                   // the event cues over the engine bed
	};

	/** The recorded layers that the glue plays as sample voices, and their numbers. */
	struct AudioOut
	{
		SynthParams Synth;
		AudioEvents Events;
		float LoopGain[4] = {};           // the four engine recordings (idle, mid, run, load)
		float LoopPitch[4] = { 1.f, 1.f, 1.f, 1.f };
		float LoopLevel = 0.f;            // the common level of the four loops (LoopGain = crossfade weight x LoopLevel)
		float StarterLoopGain = 0.f;
		float BeeperGain = 0.f;           // the recorded reversing beeper (ReverseAlert::Beeper)
		float SquealGain = 0.f, SquealPitch = 1.f;      // the recorded brake squeal loop
		float SampleLowpassHz = 20000.f;  // the low-pass of every sample voice (the cab shuts out the highs)
		float SampleGain = 1.f;           // interior / distance level of the sample voices
		bool bEngineRunning = false;
		double Load = 0.0;                // the engine load the sound uses, 0..1 (HUD, log)
	};

	/** The listener of a camera view: inside the cab or outside at a distance. */
	struct ViewMix
	{
		bool bInterior = false;
		double DistanceM = 0.0;           // from the middle of the truck
	};
}
