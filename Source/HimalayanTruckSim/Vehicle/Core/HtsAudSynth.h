// The vehicle synthesiser: renders SynthParams into stereo samples on the audio thread. Plain C++, no allocation after construction, no locks, deterministic for a seed.
// Engine: a physically-informed diesel (Docs/Research/VEHICLE_AUDIO_REFERENCE.md section 5): every cylinder fires on its own crank angle (even firing, 720 degrees a cycle), each firing is a
// pressure impulse at its exact sub-sample time with its own small strength difference (the lumpy idle), the impulses go through the pulse shape of the combustion and the fixed resonances of the
// exhaust (the harmonics follow the rpm, the formants do not), the injection knock is a short noise burst per firing; turbo whistle, exhaust / compression brake, gear whine, retarder, starter.
// Around it: tyre rolling sound per surface, skid, wind, rain on the cab, cargo rattle, body creaks and thumps, air hiss, thunder, the reversing tune. Interior: the cab low-pass, the cab's
// drone resonance. Every gain is ramped over a block of 32 samples, every oscillator is phase-continuous, so no parameter jump can click.
#pragma once

#include <cstdint>
#include <memory>

#include "Vehicle/Core/HtsAudCue.h"
#include "Vehicle/Core/HtsAudGrain.h"
#include "Vehicle/Core/HtsAudUnity.h"
#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	/** State-variable filter (topology-preserving transform): stable while its corner moves, which a biquad is not. */
	struct Svf
	{
		float G = 0.f, K = 1.f, A1 = 1.f, A2 = 0.f, A3 = 0.f;
		float Ic1 = 0.f, Ic2 = 0.f;
		void Set(float Hz, float Q, float SampleRate);
		void Process(float X, float& Lp, float& Bp, float& Hp);
		float Lowpass(float X) { float L, B, H; Process(X, L, B, H); return L; }
		float Bandpass(float X) { float L, B, H; Process(X, L, B, H); return B; }
		float Highpass(float X) { float L, B, H; Process(X, L, B, H); return H; }
		void Reset() { Ic1 = Ic2 = 0.f; }
	};

	class VehicleSynth
	{
	public:
		/** Light: the cheap voice of a traffic vehicle (engine pulses and exhaust only, mono, no bed). */
		/** Grains: the recordings of a real diesel cut at their firings (HtsAudGrain.h); with them every running firing plays a recorded grain and the synthesised pulse is left for the
		 *  cranking and the last of the run-down; without them (or a set that is not usable) the engine is all synthesised. Traffic voices are light and never use grains. */
		/** Unity: the Unity project's recordings (HtsAudUnity.h); with them and SynthParams.Unity.bOn the mix is the Unity one. */
		/** Cues: the event cues' sounds (HtsAudCue.h) at this rate; null builds them here (allocates: the audio thread passes a bank built earlier). A light voice has none. */
		VehicleSynth(const EngineProfile& Profile, float SampleRate, bool bLight = false, std::shared_ptr<const GrainSet> Grains = nullptr, std::shared_ptr<const UnityRecordings> Unity = nullptr,
			std::shared_ptr<const CueBank> Cues = nullptr);

		/** Renders Frames stereo frames, interleaved L R, into Out (2 x Frames floats). Params are the targets of this block. */
		void Render(float* Out, int Frames, const SynthParams& Params);

		float SampleRate() const { return Fs; }
		uint64_t FiringsRendered() const { return Firings; }
		/** The 1-based cylinder of the last firing (0 before the first): the firing order in the tests. */
		int LastCylinder() const { return LastCyl; }
		/** The peak of the last block before the limiter (tests, the debug panel). */
		float LastPeak() const { return Peak; }
		/** Frames the limiter took more than 1 dB off (a mix that keeps it busy is too hot). */
		uint64_t LimitedFrames() const { return Limited; }
		/** The engine body comes from recorded grains. */
		bool UsesGrains() const { return Grain.Usable(); }
		/** The Unity recordings are loaded (the mix is Unity's while SynthParams.Unity.bOn). */
		bool HasUnity() const { return UVoice.Usable(); }
		/** The largest resampling of a grain so far, |ratio - 1| (never above GrainEngine::MaxPitchDev). */
		double GrainPitchDev() const { return Grain.PitchDevSeen(); }
		/** The engine bed the cues are set against (K-weighted mean square, before the master volume) and the level of the last cue started, dB over it (the CUE log). */
		double CueBedMs() const { return Cue.BedMs(); }
		float CueLastDb() const { return Cue.LastLevelDb(); }

	private:
		static constexpr int Block = 32;
		struct Ramp { float Cur = 0.f, Inc = 0.f; void To(float T, int N) { Inc = (T - Cur) / static_cast<float>(N); } float Next() { Cur += Inc; return Cur; } };
		void RenderBlock(float* Out, int N, const SynthParams& T);
		float Noise();
		float Rand01();

		EngineProfile P;
		std::shared_ptr<const GrainSet> GrainSrc;
		GrainEngine Grain;
		std::shared_ptr<const UnityRecordings> UnitySrc;
		UnityVoice UVoice;
		UnityNoise UNoise;
		std::shared_ptr<const CueBank> CueSrc;
		CueBus Cue;
		float Fs = 48000.f;
		bool bLight = false;
		uint32_t RngState = 1u;
		uint64_t Firings = 0;
		int LastCyl = 0;
		float Peak = 0.f;
		uint64_t Limited = 0;

		// engine
		double Phase = 0.0;               // 0..1 over the 720 degree cycle
		float CylTrim[12] = {};
		float CylLag[12] = {};            // each cylinder's pulse arrives this share of a firing interval late (the manifold's different path lengths): uneven pulse timing, the other half of the lumpy idle
		int SlotCyl[12] = {};             // 0-based cylinder of each firing slot (the firing order)
		float BankDelaySamples = 0.f;     // bank 1's extra path, in samples
		struct FPulse { float Remaining = 0.f, A = 0.f, Knock = 0.f, Bark = 0.f; };
		FPulse Pulses[16];
		int NumPulses = 0;
		float ImpulseCarry = 0.f;         // the part of a sub-sample impulse that falls into the next sample
		float PulseLp1 = 0.f, PulseLp2 = 0.f, DcZ = 0.f, DcOut = 0.f;
		Svf Formant[3], Body, CabBoom, CabLp, CabLp2, ClatterBp, IntakeBp, BrakeBp, ExtLp, AirLp, AirLpR;
		float ClatterEnv = 0.f, BarkEnv = 0.f;
		double TurboPh = 0.0, WhinePh = 0.0, TransPh = 0.0, RetPh = 0.0, StartPh = 0.0, JinglePh = 0.0, SquealPh = 0.0, LfoPh = 0.0;
		float TurboWobble = 0.f;
		// bed
		Svf BlowBp, TyreBp[2], WetHp[2], GravelBp, DirtLp[2], MudLp, SkidBp, WindLp[2], WindHp[2], RainBp, RainLow, RattleBp, RattleRing, CreakBp, SquealBp, HissHp, HissBp, ThunderLp, ThumpLp;
		float GravelEnv = 0.f, RainEnv = 0.f, RattleEnv = 0.f, MudAm = 0.f, MudAmT = 0.f, MudAmCount = 0.f;
		float HissEnv = 0.f, HissDecay = 0.f, HissAttack = 0.f, HissLevel = 0.f;
		float ThumpEnv = 0.f, ThumpPh = 0.f, ThunderEnv = 0.f, ThunderDecay = 0.f, BlowEnv = 0.f;
		uint32_t SeenHiss = 0, SeenThump = 0, SeenBlow = 0, SeenThunder = 0, SeenClick = 0;
		float RelayEnv = 0.f, RelayDecay = 0.f;
		Svf RelayBp, FanBp;
		double FanPh = 0.0;
		bool bCountersSeen = false;
		double JingleT = 0.0;
		float LimEnv = 0.f;

		// ramped targets
		Ramp RGain, RFuel, RFire, RRough, RBrake, RBoost, RWhineG, RTransG, RRetG, RStartG, RTyre[static_cast<int>(TyreSound::Count)], RSkid, RWind, RRain, RRattle, RCreak, RSqueal, RInterior, RDist, RMaster, RJingle, RStrain;
		float RpmCur = 0.f;
		bool bFirstBlock = true;
	};
}
