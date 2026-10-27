// Offline renders of the vehicle sound (no audio device): an rpm sweep, an engine held at one rpm and load, and a scripted drive through the logic and the synthesiser exactly as the game
// runs them (60 frames a second). For the tests (spectrum, levels), the editor's debug command hts.audio.render and the listening notes. Interleaved stereo floats.
#pragma once

#include <cmath>
#include <memory>
#include <vector>

#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsAudSynth.h"
#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	/** A mono recording in memory (for the offline mix of the recorded layers). */
	struct Recording
	{
		std::vector<float> Mono;
		int SampleRate = 0;
		bool Usable() const { return SampleRate > 0 && !Mono.empty(); }
	};

	/** The recordings the game plays on top of the synthesiser (any may be empty): the four engine loops, the starter loop, the brake puff, the parking valve, the shift click, the beeper, the horn. */
	struct OfflineRecordings
	{
		Recording Loop[4], StarterLoop, Puff, Release, Click, Beeper, Horn;
	};

	/** A sample voice like the game's audio component: plays a recording once or looped, pitch by resampling (linear), gain ramped over each mix call, the sample voices' low-pass. */
	class SampleVoice
	{
	public:
		/** Starts R from its beginning (a null or empty recording stays silent). */
		void Start(const Recording* R, bool bLoop, float Gain, float Pitch);
		void Stop() { bPlaying = false; }
		void Set(float Gain, float Pitch, float LowpassHz);
		/** Only the low-pass (a one-shot keeps the gain and pitch it was started with). */
		void SetLowpass(float Hz) { LowpassHz = std::isfinite(Hz) ? (Hz < 100.f ? 100.f : (Hz > 20000.f ? 20000.f : Hz)) : 20000.f; }
		/** Adds Frames stereo frames of this voice into Stereo (interleaved L R). */
		void MixInto(float* Stereo, int Frames, float SampleRate);
		bool Playing() const { return bPlaying; }

	private:
		const Recording* Rec = nullptr;
		double Pos = 0.0;
		bool bLoop = false, bPlaying = false;
		float Gain = 0.f, GainCur = 0.f, Pitch = 1.f, LowpassHz = 20000.f;
		Svf Lp;
	};

	/** The drive of a highlight. Heavy: key on, crank and catch, the lumpy idle, the parking valve, pulling away through four gears outside, the cab view climbing in rain, a downshift,
	 *  the exhaust brake down the hill (outside, on gravel), braking to a stop and the puff, the horn, reverse with the alert, the parking valve and the dryer purge, key off.
	 *  Yak (the old 5-speed V8 with a transfer box): key on and the idle, pulling away through all five gears, a stop, low range and a steep climb in the cab, the exhaust brake down
	 *  the far side, braking to a stop, the horn, key off. */
	enum class HighlightScript { Heavy, Yak };

	/** What the script asked for and what the logic made of it, one per 1/60 s frame (for the tests). */
	struct HighlightFrame
	{
		int Gear = 0;
		bool bLowRange = false;
		float Rpm = 0.f, Boost = 0.f, TransferWhineGain = 0.f, EngineBrake = 0.f, Fuel = 0.f;
	};

	/** One vehicle of the traffic parade: it passes the listener 4 m away at SpeedKmh, or (bStopAndGo) brakes to a stop beside the listener, stands, then pulls away through its gears. */
	struct ParadeItem
	{
		const EngineProfile* Profile = nullptr;
		double SpeedKmh = 50.0;
		bool bStopAndGo = false;
	};

	/** The traffic as the player hears it from the roadside: each item in turn through a traffic voice (the pool's gears, load, air puffs, tyres, distance, air and doppler, the light
	 *  synthesiser), panned left to right as it passes. 10 s per passing vehicle, 18 s per stop-and-go. Stereo, interleaved. */
	std::vector<float> RenderTrafficParade(const std::vector<ParadeItem>& Items, float SampleRate);

	/** The 60 s highlight of a truck for the producer's ear (Script above). Rec null: the synthesiser alone; else the recordings play on top as the game plays them. */
	/** Grains: the engine body from recordings (HtsAudGrain.h); the game then mutes the four pitched loops (RecordedMix 0), and so does this. Unity: the Unity project's mix
	 *  (HtsAudUnity.h), which plays every recording itself: the sample voices of Rec are then silent, the horn is the Unity air horn. */
	std::vector<float> RenderHighlight(const EngineProfile& P, float SampleRate, const OfflineRecordings* Rec, HighlightScript Script = HighlightScript::Heavy, std::vector<HighlightFrame>* Trace = nullptr,
		const VehicleSpecNumbers* Spec = nullptr, std::shared_ptr<const GrainSet> Grains = nullptr, std::shared_ptr<const UnityRecordings> Unity = nullptr);

	/** Idle to governor in Seconds at a fixed load, the engine alone (exterior). */
	std::vector<float> RenderSweep(const EngineProfile& P, double Seconds, float SampleRate, float Fuel = 0.7f);

	/** The engine held at Rpm and Load through the logic for Seconds, heard from camera view View (1 = the cab). */
	std::vector<float> RenderHold(const EngineProfile& P, double Rpm, double Load, double Seconds, float SampleRate, int View = 2, std::shared_ptr<const GrainSet> Grains = nullptr,
		std::shared_ptr<const UnityRecordings> Unity = nullptr);

	/** A 46 s drive: key on, crank, catch, idle, pull away through the gears under load, the cab view, a lift and the exhaust brake down a hill on gravel, braking to a stop, reverse with
	 *  the reversing alert, key off. */
	std::vector<float> RenderDrive(const EngineProfile& P, float SampleRate, std::shared_ptr<const GrainSet> Grains = nullptr, std::shared_ptr<const UnityRecordings> Unity = nullptr);
}
