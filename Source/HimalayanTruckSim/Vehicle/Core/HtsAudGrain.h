// The engine body from recordings: pitch-synchronous grains (Docs/Research/VEHICLE_AUDIO_REFERENCE.md section 13). A steady recording of a real diesel is cut at its firings (the epochs);
// the synthesiser's firing scheduler (HtsAudSynth.cpp: every cylinder on its crank angle, the bank delay, the lumpy idle) then starts one grain per firing. The rhythm follows the rpm exactly,
// the sound of each firing stays the recorded one: its content is resampled by at most +-15 % (MaxPitchDev), so the exhaust's resonances do not slide like a pitched loop's (the "chipmunk"
// of loop engines). Each grain is windowed to two firing intervals of the moment, so consecutive grains overlap-add to a steady level at any rpm.
// Recordings at a few speeds and two loads (off-load idle / overrun, on-load pull) blend per firing: the grains of the two banks start at the same instant, so the blend never combs.
// Plain C++, no allocation at all (a copy shares the banks), deterministic for a seed. Tests: Tests/VehicleCore/Test_AudGrain.cpp.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace HtsAud
{
	/** One recording cut at its firings. */
	struct GrainBank
	{
		std::string Name;
		double Load = 0.0;                // 0 off-load (idle, overrun), 1 on-load (pulling)
		double FiringHz = 0.0;            // measured firing frequency of the recording
		float SampleRate = 48000.f;
		std::vector<float> Pcm;           // the recording, level-normalised (rms 0.1)
		std::vector<double> Epochs;       // sample position of each firing in Pcm (sub-sample), ascending, each at least one interval from either end
		double PeriodSamples = 0.0;       // mean firing interval in Pcm samples
	};

	/** The grain banks of one engine sound, any order. */
	struct GrainSet
	{
		std::vector<GrainBank> Banks;
	};

	/** A grain bank as data (Data/Audio/engine_sounds.json "grain_sets"): a steady recording, the firing frequency it was made at, its load. */
	struct GrainBankSpec
	{
		std::string File;                 // relative to Data/Audio, a plain path ending in .wav
		double FiringHz = 0.0;
		double Load = 0.0;
	};

	struct GrainSetSpec
	{
		std::string Id;
		std::vector<GrainBankSpec> Banks;
	};

	/** Reads every bank of Spec (16-bit PCM WAV under AudioDir) and cuts it. False with Why naming the first bank that is missing or refused (no set then: all or nothing). */
	bool LoadGrainSet(const GrainSetSpec& Spec, const std::string& AudioDir, std::shared_ptr<GrainSet>& Out, std::string& Why);

	/** The longest stretch of a recording the cut reads (its start). */
	constexpr double MaxCutSeconds = 20.0;

	/** Cuts a steady recording into firing grains. FiringHzGuess: the firing frequency the recording was made at (rpm / 60 x cylinders / 2), within +-25 %; the cut measures the true one
	 *  (autocorrelation of the pulse envelope) and places every epoch on a firing (cross-correlation with the previous firing). False with Why for a recording too short (< 12 firings),
	 *  silent, non-finite, or without a periodicity near the guess. */
	bool BuildGrainBank(const std::vector<float>& Pcm, float SampleRate, double FiringHzGuess, double Load, const std::string& Name, GrainBank& Out, std::string& Why);

	/** The engine body: one grain per firing. Mono. */
	class GrainEngine
	{
	public:
		static constexpr double MaxPitchDev = 0.15;      // a grain's content is never resampled further than this (a real exhaust's resonances stay where they are)
		static constexpr int MaxActive = 32;
		static constexpr int MaxBanks = 16;      // banks past this are not played

		GrainEngine(std::shared_ptr<const GrainSet> Set, float SampleRate, uint32_t Seed = 1);

		/** A firing DelaySamples (>= 0, sub-sample) from the next sample: the engine fires at FiringHz now, Load 0..1 picks the banks, Amp scales the grain. */
		void Fire(double DelaySamples, double FiringHz, double Load, float Amp);
		/** The next output sample. */
		float Next();

		bool Usable() const { return bUsable; }
		/** The largest resampling of any grain so far, |ratio - 1| (the test of MaxPitchDev). */
		double PitchDevSeen() const { return PitchDev; }
		uint64_t GrainsStarted() const { return Started; }
		uint64_t GrainsDropped() const { return Dropped; }

	private:
		struct Active
		{
			const GrainBank* B = nullptr;
			double Centre = 0.0;          // epoch in the bank's Pcm
			double Pos = 0.0;             // read offset from the centre, bank samples
			double Step = 1.0;            // bank samples per output sample
			double HalfW = 1.0;           // the window's half width, bank samples
			double Wait = 0.0;            // output samples before it starts
			float Amp = 0.f;
		};
		void Start(const GrainBank& B, double DelaySamples, double FiringHz, float Amp);
		uint32_t Rand();

		std::shared_ptr<const GrainSet> Set;
		float Fs = 48000.f;
		bool bUsable = false;
		uint32_t Rng = 1u;
		Active Voices[MaxActive];
		int NumActive = 0;
		size_t Cursor[MaxBanks] = {};     // per bank: the epoch the next grain reads (sequential, with random jumps)
		int UntilJump[MaxBanks] = {};
		size_t NumBanks = 0;
		double PitchDev = 0.0;
		uint64_t Started = 0, Dropped = 0;
	};
}
