// The vehicle sound logic: AudioIn of a frame -> every layer's gain, pitch, filter and trigger (AudioOut), smoothed so that nothing clicks. Plain C++, no audio engine: the tests in
// Tests/VehicleCore/Test_Aud*.cpp pin every rule. Cost: one Update is a few hundred flops (Test_AudBreak measures it: the budget is 0.1 ms a frame per vehicle).
#pragma once

#include "Vehicle/Core/HtsAudTypes.h"
#include "Vehicle/Core/HtsAudUnity.h"

namespace HtsAud
{
	/** The listener of camera view V (1..7, HtsVehView.h): view 1 is inside the cab, the others outside at their arm length. A bad index is the default chase view. */
	ViewMix ViewMixOf(int View);

	/** The surface sound of a core surface (HtsVeh::Surface as int): asphalt, concrete and worn asphalt roll alike, a wet road hisses, grass and snow sound like dirt, a ford like mud. */
	TyreSound TyreSoundOfSurface(int Surface);

	/** Doppler pitch factor of a source for a listener: (c + v_listener) / (c - v_source) along the line between them, clamped to 0.5 .. 2. Velocities in m/s, + = towards the other. */
	double DopplerFactor(double ListenerTowardsSource, double SourceTowardsListener);

	/** Gain of a source at DistanceM from the listener: 1 within RefM, then inverse distance (-6 dB per doubling), 0 beyond MaxM (a smooth fade over the last fifth). */
	double DistanceGain(double DistanceM, double RefM, double MaxM);

	/** The air takes the highs of a far sound: low-pass corner in Hz at DistanceM (20 kHz near, about 4 kHz at 300 m). */
	double AirLowpassHz(double DistanceM);

	class VehicleAudioLogic
	{
	public:
		explicit VehicleAudioLogic(const EngineProfile& P = EngineProfile());

		/** One frame. Dt <= 0, NaN or infinite changes nothing but the output copy; Dt above 0.25 s is taken as 0.25 s (a hitch must not throw the smoothing). */
		const AudioOut& Update(const AudioIn& In, double Dt);
		const AudioOut& Out() const { return O; }
		const EngineProfile& Profile() const { return P; }

		/** Thunder of a flash DistanceM away: the logic delays it by the speed of sound and sends it to the synthesiser (the sky-weather session calls this). */
		void Thunder(double DistanceM);

		/** The horn pressed (the Unity mix plays its air horn on the next frame). */
		void Horn() { bHornPending = true; }
		/** A refused shift's clash (the pawn's Fault): the same clash as the sim's GrindCount step within 0.1 s plays once. */
		void Grind() { bGrindPending = true; }
		/** The mix is the Unity project's (HtsAudUnity.h): the glue sets it when the recordings are loaded. */
		bool bUnityStyle = false;

		/** Debug (never shipping): hold the engine at Rpm and Load whatever the truck does; Rpm <= 0 lets go. */
		void Hold(double Rpm, double Load) { HoldRpm = Rpm; HoldLoad = Load; }

		/** The mix of the synthesised engine against the recorded loops (0..1 each; the console command hts.audio.mix sets them). */
		double SynthMix = 1.0, RecordedMix = 0.35;
		double TurboVolume = 1.0;          // 0..1, the settings slider
		/** The rpm each recorded loop (idle, mid, run, load) was recorded at: its pitch is rpm / this, so its harmonics sit where the engine's are. Measured from the files (Docs/DRIVING.md). */
		double LoopNativeRpm[4] = { 672.0, 660.0, 1467.0, 642.0 };   // Test_AudData 2026-10-26: idle 11.2 Hz, mid 5.5 Hz (a crank-cycle comb: a second idle take), run 24.45 Hz, load 10.7 Hz revolution combs
		double MasterVolume = 1.0;

	private:
		EngineProfile P;
		AudioOut O;
		bool bFirst = true;
		// smoothed numbers
		double RpmS = 0.0, FuelS = 0.0, FireS = 0.0, RoughS = 0.0, BoostS = 0.0, EngBrakeS = 0.0, InteriorS = 0.0, DistS = 16.0;
		double TyreS[static_cast<int>(TyreSound::Count)] = {}, SkidS = 0.0, WindS = 0.0, RattleS = 0.0, CreakS = 0.0, SquealS = 0.0, RainS = 0.0;
		double AccelHp = 0.0, AccelPrev = 0.0, Rough2 = 0.0, RunFade = 0.0, StrainS = 0.0;
		// state of the engine as the sound sees it
		bool bRunning = false, bAirArmed = false, bCranking = false, bPrevStarter = false, bPrevIgnition = false, bPrevParking = true;
		int PrevGear = 0;
		double PrevBrake = 0.0, PrevThrottle = 0.0, SinceStarterOn = 99.0, SinceShift = 99.0, SinceThump = 99.0, SinceStall = 99.0, CatchT = 99.0;
		double HoldRpm = 0.0, HoldLoad = 0.0;
		UnityState UnityMix;
		bool bHornPending = false;
		int ShiftFromF = 0, ShiftToF = 0;           // the gears of this frame's shift
		int LastGear = 0;                           // the last gear that was in (a shift through neutral comes from it)
		// the event cues (HtsAudCue.h)
		bool bGrindPending = false, bCueFirst = true, bClutchDownArmed = true, bClutchUpArmed = false;
		int32_t PrevStall = 0, PrevGrind = 0;
		uint32_t PrevUPuff = 0, PrevURelease = 0, PrevUHorn = 0;
		double SinceGrind = 99.0;
		bool bBlinkWas = false, bLampOn = false;          // the indicator relay
		double BlinkT = 0.0;
		double ThunderAt[4] = { -1.0, -1.0, -1.0, -1.0 }, ThunderDist[4] = {};
		double Clock = 0.0;
		uint32_t Rng = 0x9E3779B9u;
		double Rand01();
	};
}
