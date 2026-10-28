// The truck sound of the Unity project, ported: the producer's bar ("earlier when we built in Unity the audios were good", 2026-10-27). Every number is from the Unity project's
// own files (D:\HimalayanTruckSim\Assets\_MAIN_DoNotDelete\HimalayanTruckSim): Scripts/Audio/TruckAudio.cs (the mix), ProceduralTruckNoise.cs (road roar, wind, turbo, exhaust brake),
// Data/Sound/TruckSound_Diesel6.asset (the profile of every player truck there: the Yak, the Markhor, the Monal and the others), TruckSound_PV3S.asset. The recordings are the same
// files (Data/Audio/unity/). Docs/Research/VEHICLE_AUDIO_REFERENCE.md section 14. Plain C++; UnityState runs on the game thread, UnityVoice and UnityNoise on the audio thread
// (no allocation, no locks). Tests: Tests/VehicleCore/Test_AudUnity.cpp.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	/** One engine layer of a TruckSoundProfile: a loop that fades in and out over rpm bands, follows the load or the coasting, pitched rpm / RecordedRpm within a clamp. */
	struct UnityLayer
	{
		float Volume = 1.f;
		float FadeIn0 = 0.f, FadeIn1 = 0.f;           // fades in between these rpm (equal: a step at FadeIn0)
		float FadeOut0 = 9000.f, FadeOut1 = 9000.f;   // fades out between these
		float RecordedRpm = 1000.f;
		float PitchMin = 0.5f, PitchMax = 2.2f;
		float Load = 0.5f;                            // 0 plays coasting, 1 plays pulling, 0.5 always
	};


	/** The recordings of a profile, in the order of Data/Audio/unity/ (UnityRecordingFiles). */
	enum class UnityClip : int { Idle = 0, Mid, Run, Load, Starter, Start, Stop, Puff, Release, Horn, Beeper, Shift, Count };      // Shift: the gear change (qubodup, CC BY 4.0)

	struct UnityProfile
	{
		UnityLayer Layer[UnityMaxLayers];
		UnityClip LayerClip[UnityMaxLayers] = { UnityClip::Idle, UnityClip::Idle, UnityClip::Idle, UnityClip::Idle };
		int NumLayers = 0;
		float LowPassClosed = 1800.f, LowPassOpen = 9000.f;   // the engine's low-pass with the throttle shut / open (muffled when coasting)
		float CatchSeconds = 0.f;                              // where the start recording's engine fires: played from there when it catches
		float TurboWhistle = 0.25f, ExhaustBrake = 0.6f, RoadRoar = 0.35f, Wind = 0.25f;
		float Smoothing = 0.08f;                               // TruckAudio.smoothing, s
	};

	/** TruckSound_Diesel6.asset: idle / coast / load low / load high. */
	UnityProfile UnityDiesel6();
	/** TruckSound_PV3S.asset (the medium truck's own takes: not in Data/Audio/unity, kept for the record). */
	UnityProfile UnityPV3S();

	/** GameSettings.EngineVolume and SfxVolume at their defaults (0.9 each): the Unity mix's two sliders, folded in. */
	constexpr float UnityEngineVol = 0.9f, UnitySfx = 0.9f;

	/** TruckAudio.Update: a layer's volume at Rpm and Load (0..1), before the start fade and the engine slider. */
	float UnityLayerGain(const UnityLayer& L, float Rpm, float Load);
	/** pitch = rpm / RecordedRpm within the clamp. */
	float UnityLayerPitch(const UnityLayer& L, float Rpm);
	/** The engine low-pass: closed -> open with max(load, throttle x 0.6). */
	float UnityLowPassHz(const UnityProfile& P, float Load, float Throttle);


	/** One frame of the truck as TruckAudio saw it. */
	struct UnityFrameIn
	{
		float Dt = 0.f;
		float Rpm = 0.f, Throttle = 0.f, EngineLoad = 0.f;   // EngineLoad: the combustion's share of the full torque, 0..1
		bool bInGear = false;                                 // a gear in and not shifting
		bool bRunning = false, bStarter = false;
		bool bEngineBrake = false;
		float TurboBoost = 0.f;                               // 0..1, 0 without a turbo
		bool bHasTurbo = false;
		float SpeedKmh = 0.f;
		bool bRoughSurface = false;                           // gravel or a broken road: the roar 1.4 x
		int Gear = 0;
		bool bShift = false; int ShiftFrom = 0, ShiftTo = 0;  // a gear change this frame
		bool bBrakeReleased = false;                          // the air brakes let go this frame
		bool bHorn = false;                                   // the horn pressed this frame
	};

	/** TruckAudio's state on the game thread: the rpm and load smoothing, the start fade, the starter's timing, the one-shots. */
	class UnityState
	{
	public:
		explicit UnityState(const UnityProfile& P = UnityDiesel6()) : P(P) {}
		/** One frame; Dt <= 0 or not finite changes nothing but the copy. */
		const UnityParams& Update(const UnityFrameIn& In);
		const UnityParams& Out() const { return O; }
		float Run() const { return StartFade < 0.f ? 0.f : (StartFade > 1.f ? 1.f : StartFade); }
		float RpmSmooth() const { return RpmS; }
		float LoadSmooth() const { return LoadS; }

	private:
		UnityProfile P;
		UnityParams O;
		bool bFirst = true, bPrevStarter = false, bPrevRunning = false;
		float Time = 0.f, StarterMinUntil = 0.f, StarterStopAt = -1.f;
		float StartFade = 0.f, RpmS = 0.f, LoadS = 0.f, PrevBoost = 0.f;
		bool bStarterPlaying = false;
	};

	/** A recording in memory for the voice (mono floats, its rate). */
	struct UnityClipData
	{
		std::vector<float> Mono;
		float SampleRate = 0.f;
		bool Usable() const { return SampleRate > 0.f && Mono.size() > 16; }
	};

	struct UnityRecordings
	{
		UnityClipData Clip[static_cast<int>(UnityClip::Count)];
		/** The engine layers and the starter are there: the Unity mix can play. */
		bool Usable() const;
	};

	/** The file of each clip under Data/Audio/unity/. */
	const char* UnityRecordingFile(UnityClip C);
	/** Reads every clip (16-bit PCM WAV). False with Why when an engine layer or the starter is missing or refused; a missing one-shot only leaves it silent (Why says so). */
	bool LoadUnityRecordings(const std::string& UnityDir, std::shared_ptr<UnityRecordings>& Out, std::string& Why);

	/** The recorded part of the Unity mix on the audio thread: the engine layers (each a looping AudioSource, its pitch by resampling, through one low-pass), the starter loop,
	 *  the catch, the stop, the air puff and release, the horn, the beeper. Engine and one-shots come out apart (the cab filters the engine, Unity's one-shot source had no filter). */
	class UnityVoice
	{
	public:
		UnityVoice(std::shared_ptr<const UnityRecordings> Rec, float SampleRate, uint32_t Seed = 1);
		bool Usable() const { return Rec && Rec->Usable(); }
		/** The targets of the next block (gains ramp over the block, counters start one-shots). */
		void Begin(const UnityParams& Q, int Frames);
		/** The next sample: Engine = layers, starter, catch, stop (low-passed layers); Fx = puff, release, horn, beeper, the gear change. */
		void Next(float& Engine, float& Fx);

	private:
		struct Loop { double Pos = 0.0; float Gain = 0.f, Inc = 0.f, Pitch = 1.f; int Clip = 0; };
		struct Shot { int Clip = -1; double Pos = 0.0; float Gain = 0.f; bool bLoop = false; float Fade = 1.f, FadeInc = 0.f; };
		float Read(const UnityClipData& C, double& Pos, double Step, bool bLoop, bool& bEnded) const;
		void StartShot(Shot& S, UnityClip C, float Gain, double From = 0.0);

		std::shared_ptr<const UnityRecordings> Rec;
		float Fs = 48000.f;
		uint32_t Rng = 1u;
		Loop Layers[UnityMaxLayers];
		Loop Starter, Beeper;
		Shot Catch, Stop, Puff, Release, Horn, Shift;
		uint32_t SeenCatch = 0, SeenStop = 0, SeenPuff = 0, SeenRelease = 0, SeenHorn = 0, SeenShift = 0;
		bool bCountersSeen = false;
		float LpG = 0.f, LpK = 1.f, LpA1 = 1.f, LpA2 = 0.f, LpA3 = 0.f, LpIc1 = 0.f, LpIc2 = 0.f;   // state-variable low-pass, Q 1 (Unity's AudioLowPassFilter resonance 1)
	};

	/** ProceduralTruckNoise.cs: road roar (brown noise, one-pole 260 Hz), wind (band of white noise), turbo whistle (a sine with a slow flutter at 2200 Hz x pitch), the exhaust
	 *  brake bark (noise bursts at the firing frequency). Levels ramp with 50 ms. Mono. */
	class UnityNoise
	{
	public:
		explicit UnityNoise(float SampleRate, int Cylinders = 6);
		/** The levels and the engine speed of the next block. */
		void Begin(const UnityParams& Q, float Rpm);
		float Next();

	private:
		float Fs = 48000.f;
		int Cyl = 6;
		uint32_t Seed = 22222u;
		float Brown = 0.f, RoarLp = 0.f, WindBp1 = 0.f, WindBp2 = 0.f, TurboPhase = 0.f, FirePhase = 0.f, Burst = 0.f, JakeLp = 0.f;
		float RoarS = 0.f, WindS = 0.f, TurboS = 0.f, JakeS = 0.f;
		float Roar = 0.f, Wind = 0.f, Turbo = 0.f, Jake = 0.f;                       // targets
		float FireHz = 50.f, TurboHz = 2200.f, ARoar = 0.f, AWind1 = 0.f, AWind2 = 0.f, AJake = 0.f, BurstDecay = 0.f, Ts = 0.f;
	};
}
