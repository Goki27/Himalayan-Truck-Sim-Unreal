// The small sounds of the world's machines, synthesised (no recording): a toll barrier's gear motor (spin-up, run, the end-stop clunk), the booth's receipt printer and beep, the
// refusal buzz, and the booth's hum (a fan and the 100 Hz of a transformer on 50 Hz mains). One mono voice per source; the game places it in the world (Audio/HtsWorldCues.h).
// Plain C++, no allocation, deterministic for a seed (Docs/Research/VEHICLE_AUDIO_REFERENCE.md section 12).
#pragma once

#include <cstdint>

#include "Vehicle/Core/HtsAudSynth.h"

namespace HtsAud
{
	enum class WorldSound : uint8_t { MotorUp, MotorDown, MotorStop, Receipt, Denied, BoothOn, BoothOff, Count };

	class WorldCueSynth
	{
	public:
		explicit WorldCueSynth(float SampleRate = 48000.f, uint32_t Seed = 1);

		/** A motor runs from MotorUp / MotorDown until MotorStop (the clunk) or MaxMotorSeconds; the booth hums from BoothOn to BoothOff (a short fade); the rest are one-shots. */
		void Trigger(WorldSound S);

		/** Renders Frames mono samples into Out. */
		void Render(float* Out, int Frames);

		/** Anything sounding (the game frees an idle voice). */
		bool Active() const;
		bool MotorRunning() const { return bMotor; }
		float SampleRate() const { return Fs; }

		static constexpr double MaxMotorSeconds = 8.0;

	private:
		float Noise();

		float Fs = 48000.f;
		uint32_t Rng = 1u;
		// motor
		bool bMotor = false;
		double MotorT = 0.0, MotorPh = 0.0, GearPh = 0.0;
		float MotorAmp = 0.f, MotorDir = 1.f;
		Svf BrushBp, MotorLp;
		// end-stop clunk
		double ClunkT = 1e9;
		double ClunkPh[3] = {};
		// receipt: printer then beep
		double ReceiptT = 1e9, BeepPh = 0.0;
		Svf PrintBp;
		// refusal
		double DeniedT = 1e9, DeniedPh = 0.0;
		Svf DeniedLp;
		// booth hum
		bool bBooth = false;
		float BoothAmp = 0.f;
		double HumPh = 0.0, FanPh = 0.0;
		Svf FanBp;
	};
}
