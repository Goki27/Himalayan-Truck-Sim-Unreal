// The event cues of the player's truck: the gear clunk, the clutch pedal, the gear clash, the stall, the starter, the air-brake release, the horn and the shift's air puff, each set
// 6-10 dB over the engine bed AT THE MOMENT IT PLAYS (the producer, 2026-10-27: "the gear change sound was very minimal, not audible"). The synthesiser measures its own bed with the
// BS.1770 K-weighting (a 0.3 s running mean square, the momentary loudness's window), so a cue reads the same at idle and at full load, in the cab and outside; a shift also ducks the
// engine 3 dB for 0.3 s. The mechanical cues are synthesised here (deterministic, built once off the audio thread); the air and horn cues are the Unity project's recordings
// (Data/Audio/unity/), each also kept through the cab's low-pass for the driver's seat. Plain C++, the audio thread allocates nothing. Docs/Research/VEHICLE_AUDIO_REFERENCE.md section 15,
// tests Tests/VehicleCore/Test_AudCue.cpp.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	struct UnityRecordings;

	/** The cue's level over the engine bed, dB of momentary loudness (the main chat's band 6-10 dB). */
	float CueTargetDb(CueKind K);
	/** Its name in the CUE log lines ("shift", "clutch_down", ...). */
	const char* CueName(CueKind K);

	/** BS.1770-4 K-weighting (the pre-filter shelf and the RLB high-pass) at any sample rate: the standard's analogue prototype through the bilinear transform. */
	struct KWeight
	{
		float Sb0 = 1.f, Sb1 = 0.f, Sb2 = 0.f, Sa1 = 0.f, Sa2 = 0.f, Hb0 = 1.f, Hb1 = 0.f, Hb2 = 0.f, Ha1 = 0.f, Ha2 = 0.f;
		double S1 = 0.0, S2 = 0.0, H1 = 0.0, H2 = 0.0;     // transposed direct form II states (double: the high-pass's poles sit close to 1)
		void Set(float SampleRate);
		float Run(float X);
		void Reset() { S1 = S2 = H1 = H2 = 0.0; }
	};

	/** The largest K-weighted mean square of X over 400 ms windows (10 ms hop; a shorter sound is measured in one window with the silence after it): its momentary loudness. */
	double CueLoudMs(const std::vector<float>& X, float SampleRate);

	/** Every cue's sound at one sample rate: built once (game thread or a test), then shared read-only. Each has an outside and a driver's-seat version (the same for the mechanical cues,
	 *  the cab's low-pass for the air and the horn), its momentary loudness and its peak. A missing recording leaves its cue empty (silent). */
	struct CueBank
	{
		struct Sound { std::vector<float> Mono; double LoudMs = 0.0; float Peak = 0.f; bool Usable() const { return Mono.size() > 16 && LoudMs > 1e-12; } };
		float SampleRate = 48000.f;
		Sound Cue[CueKinds][2];          // [kind][0 outside, 1 in the cab]
		Sound Starter[2];                // the starter motor's loop
	};
	std::shared_ptr<const CueBank> MakeCueBank(float SampleRate, std::shared_ptr<const UnityRecordings> Unity);

	/** The mean square of the engine bed (K-weighted, before the synthesiser's output gain) at the idle, outside at distance gain 1 (it falls with the distance gain squared) and in the
	 *  cab: the floor the cues are set against when the engine is off or quieter (the starter, a horn at a dead truck). Measured from the Unity idle by Test_AudCue. */
	constexpr double CueIdleBedMsOutside = 3.4e-3, CueIdleBedMsCab = 1.0e-3;

	/** The cue mixer on the audio thread: measures the bed, starts the cues whose counters moved at their level over it, ducks the engine at a shift. */
	class CueBus
	{
	public:
		static constexpr int MaxVoices = 6;
		static constexpr float DuckDb = -3.f, DuckSeconds = 0.3f;

		CueBus(std::shared_ptr<const CueBank> Bank, float SampleRate);
		bool Usable() const { return Bank != nullptr; }
		/** The block's targets: Interior 0..1 and Distance (the synthesiser's) pick the version and the floor. */
		void Begin(const CueParams& Q, int Frames, float Interior, float Distance);
		/** The engine's gain this sample (the shift's duck): 1 most of the time. */
		float Duck();
		/** The bed of this sample (the mix before the cues, both channels), then the cues' sample (mono, the same on both). */
		float Next(float BedL, float BedR);
		/** The bed's gain this sample, after Next: a cue whose peak would not fit over a loud bed under the limiter makes room, the bed dips (6 dB at most) while it plays. */
		float Room() const { return RoomG; }
		/** The bed's K-weighted mean square now and the level the last cue started at (dB over the bed), for the log and the tests. */
		double BedMs() const { return Bed; }
		float LastLevelDb() const { return LastDb; }
		int Playing() const;

	private:
		struct Voice { const CueBank::Sound* S = nullptr; size_t Pos = 0; float Gain = 0.f; };
		void Start(CueKind K, float TrimDb);
		float GainFor(const CueBank::Sound& S, float Db) const;

		std::shared_ptr<const CueBank> Bank;
		float Fs = 48000.f;
		KWeight Kl, Kr;
		double Bed = 0.0, BedA = 0.0;
		float Interior = 0.f, Distance = 1.f;
		Voice V[MaxVoices];
		uint32_t Seen[CueKinds] = {};
		bool bSeen = false;
		float DuckLeft = 0.f, DuckG = 1.f, DuckStep = 0.f, DuckTarget = 1.f;
		float BedPeak = 0.f, PeakRelease = 0.f;                          // the bed's peak (instant attack, 0.3 s release)
		float RoomG = 1.f, RoomTarget = 1.f, RoomLeft = 0.f, RoomDown = 0.f, RoomUp = 0.f;
		const CueBank::Sound* StarterS = nullptr;
		size_t StarterPos = 0;
		float StarterG = 0.f, StarterInc = 0.f;
		float LastDb = 0.f;
	};
}
