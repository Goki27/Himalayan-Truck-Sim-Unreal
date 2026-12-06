// The generated sound effects (Data/AudioSfx, 7 Dec 2026) as looping beds mixed by the drive state: wind, tyres (dry / wet / gravel / skid), brake squeal, exhaust brake, cab interior,
// wildlife, village and bazaar. Pure C++ (no Unreal): Sfx::Gains is the game-thread rule, SfxVoice the audio-thread mixer. Every threshold is a DESIGN VALUE (no recordings of
// the real thing to measure against; risk: levels may need tuning by ear, producer to listen).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsAudRain.h"

namespace HtsAud
{
	enum class SfxLayer : int { Wind = 0, TyreAsphalt, TyreWet, TyreGravel, TyreSkid, BrakeSqueal, ExhaustBrake, CabInterior, Wildlife, Village, Bazaar, Count };
	constexpr int SfxLayerCount = static_cast<int>(SfxLayer::Count);

	/** The file (without _NN.wav) of a layer. */
	const char* SfxFileStem(SfxLayer L);

	struct SfxIn
	{
		double SpeedMs = 0.0;
		double Gravel01 = 0.0;      // share of the ground that is unpaved
		double Wet01 = 0.0;         // wet road
		double Slip01 = 0.0;        // tyre slip / skid
		double Brake01 = 0.0;       // service brake
		double ExhaustBrake01 = 0.0;
		double Interior01 = 0.0;    // 1 in the cab view
		double AltitudeM = 0.0;
		double Night01 = 0.0;
		double Village01 = 0.0;     // closeness to houses (0 far .. 1 inside)
		bool bPaused = false;
	};

	using SfxGains = std::array<float, SfxLayerCount>;
	/** Target gain per layer, 0..1, from the drive state. Non-finite input counts as 0. */
	SfxGains ComputeSfxGains(const SfxIn& In);

	struct SfxBank
	{
		RainClipData Clip[SfxLayerCount];
		bool Usable() const;   // at least one clip is playable
	};
	using SfxFileReader = RainFileReader;
	/** Reads <stem>_01.wav of every layer. False with Why when none could be read; single missing files stay silent and are named in Why. */
	bool LoadSfxBank(const SfxFileReader& Read, std::shared_ptr<SfxBank>& Out, std::string& Why);

	/** Audio thread: loops every clip (equal-gain cross-fade at the seam) at its smoothed gain; interleaved stereo. */
	class SfxVoice
	{
	public:
		SfxVoice(std::shared_ptr<const SfxBank> InBank, float InRate);
		void Render(float* OutStereo, int Frames, const SfxGains& Target, float Master);
		float LastPeak() const { return Peak; }
	private:
		std::shared_ptr<const SfxBank> Bank;
		float Rate;
		std::array<double, SfxLayerCount> Pos{};
		SfxGains Gain{};
		float Peak = 0.f;
	};
}
