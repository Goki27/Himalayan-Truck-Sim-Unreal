#include "Vehicle/Core/HtsAudWorldCue.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace HtsAud
{
	namespace
	{
		constexpr double WcPi = 3.14159265358979323846;
		constexpr double ClunkSeconds = 0.8, ReceiptSeconds = 1.0, DeniedSeconds = 0.65;
	}

	WorldCueSynth::WorldCueSynth(float SampleRate, uint32_t Seed)
	{
		Fs = std::isfinite(SampleRate) && SampleRate > 0.f ? std::min(192000.f, std::max(8000.f, SampleRate)) : 48000.f;
		Rng = (Seed * 2654435761u) ^ 0x85EBCA6Bu;
		if (Rng == 0u) Rng = 1u;
		BrushBp.Set(std::min(3000.f, 0.4f * Fs), 1.5f, Fs);
		MotorLp.Set(std::min(4000.f, 0.4f * Fs), 0.7f, Fs);
		PrintBp.Set(std::min(2800.f, 0.4f * Fs), 2.f, Fs);
		DeniedLp.Set(900.f, 0.7f, Fs);
		FanBp.Set(600.f, 0.8f, Fs);
	}

	float WorldCueSynth::Noise()
	{
		Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
		return static_cast<float>(Rng >> 8) * (2.f / 16777216.f) - 1.f;
	}

	void WorldCueSynth::Trigger(WorldSound S)
	{
		switch (S)
		{
		case WorldSound::MotorUp:
		case WorldSound::MotorDown:
			if (!bMotor) MotorT = 0.0;              // a new direction while running keeps the motor turning
			bMotor = true;
			MotorDir = S == WorldSound::MotorUp ? 1.f : 0.92f;   // lowering, the arm's weight helps: a little slower
			break;
		case WorldSound::MotorStop:
			if (bMotor) { bMotor = false; ClunkT = 0.0; }
			break;
		case WorldSound::Receipt: ReceiptT = 0.0; break;
		case WorldSound::Denied: DeniedT = 0.0; break;
		case WorldSound::BoothOn: bBooth = true; break;
		case WorldSound::BoothOff: bBooth = false; break;
		default: break;
		}
	}

	bool WorldCueSynth::Active() const
	{
		return bMotor || MotorAmp > 0.f || ClunkT < ClunkSeconds || ReceiptT < ReceiptSeconds || DeniedT < DeniedSeconds || bBooth || BoothAmp > 0.f;
	}

	void WorldCueSynth::Render(float* Out, int Frames)
	{
		if (!Out || Frames <= 0) return;
		const double Dt = 1.0 / Fs;
		const float KMotorUp = 1.f - std::exp(-1.f / (0.12f * Fs)), KMotorDown = 1.f - std::exp(-1.f / (0.05f * Fs)), KBooth = 1.f - std::exp(-1.f / (0.25f * Fs)), KBoothOff = 1.f - std::exp(-1.f / (0.12f * Fs));
		for (int I = 0; I < Frames; ++I)
		{
			float Y = 0.f;
			// gear motor: a brushed motor's whine climbing with its speed, the gear mesh above it, brush hiss
			if (bMotor && MotorT >= MaxMotorSeconds) { bMotor = false; ClunkT = 0.0; }   // nobody stopped it: the limit switch does
			MotorAmp += ((bMotor ? 1.f : 0.f) - MotorAmp) * (bMotor ? KMotorUp : KMotorDown);
			if (!bMotor && MotorAmp < 1e-4f) MotorAmp = 0.f;
			if (MotorAmp > 0.f)
			{
				const double Hz = (180.0 + 420.0 * MotorAmp) * MotorDir;
				MotorPh += Hz * Dt; MotorPh -= std::floor(MotorPh);
				GearPh += 2.3 * Hz * Dt; GearPh -= std::floor(GearPh);
				const double P = 2.0 * WcPi * MotorPh;
				const float Tone = static_cast<float>(std::sin(P) + 0.5 * std::sin(2.0 * P) + 0.3 * std::sin(3.0 * P) + 0.25 * std::sin(2.0 * WcPi * GearPh));
				Y += MotorLp.Lowpass(Tone * 0.11f + BrushBp.Bandpass(Noise()) * 0.15f * MotorAmp) * MotorAmp;
				if (bMotor) MotorT += Dt;
			}
			// the arm hits its end stop: a low knock with a short metal ring
			if (ClunkT < ClunkSeconds)
			{
				const double T = ClunkT;
				const double Hz[3] = { 70.0, 180.0, 950.0 }, Amp[3] = { 0.5, 0.3, 0.12 }, Tau[3] = { 0.08, 0.05, 0.12 };
				for (int K = 0; K < 3; ++K)
				{
					ClunkPh[K] += Hz[K] * Dt; ClunkPh[K] -= std::floor(ClunkPh[K]);
					Y += static_cast<float>(Amp[K] * std::exp(-T / Tau[K]) * std::sin(2.0 * WcPi * ClunkPh[K]) * std::min(1.0, T / 0.0015));
				}
				if (T < 0.005) Y += Noise() * 0.2f * static_cast<float>(1.0 - T / 0.005);
				ClunkT += Dt;
			}
			// receipt: the thermal printer feeding its lines, then the beep
			if (ReceiptT < ReceiptSeconds)
			{
				const double T = ReceiptT;
				if (T < 0.7) Y += PrintBp.Bandpass(Noise()) * (std::fmod(T * 45.0, 1.0) < 0.6 ? 0.25f : 0.05f) * static_cast<float>(std::min(1.0, std::min(T, 0.7 - T) / 0.01));
				if (T >= 0.8 && T < 0.92)
				{
					BeepPh += 2700.0 * Dt; BeepPh -= std::floor(BeepPh);
					Y += static_cast<float>(0.2 * std::sin(2.0 * WcPi * BeepPh) * std::min(1.0, std::min(T - 0.8, 0.92 - T) / 0.003));
				}
				ReceiptT += Dt;
			}
			// refused: two low buzzes
			if (DeniedT < DeniedSeconds)
			{
				const double T = DeniedT;
				const double Gate = (T < 0.25) ? std::min(1.0, std::min(T, 0.25 - T) / 0.005) : (T >= 0.35 && T < 0.6 ? std::min(1.0, std::min(T - 0.35, 0.6 - T) / 0.005) : 0.0);
				DeniedPh += 220.0 * Dt; DeniedPh -= std::floor(DeniedPh);
				Y += DeniedLp.Lowpass(static_cast<float>((DeniedPh < 0.5 ? 1.0 : -1.0) * Gate * 0.15));
				DeniedT += Dt;
			}
			// the booth: a transformer's 100 Hz on 50 Hz mains, its overtones, a small fan
			BoothAmp += ((bBooth ? 1.f : 0.f) - BoothAmp) * (bBooth ? KBooth : KBoothOff);
			if (!bBooth && BoothAmp < 1e-4f) BoothAmp = 0.f;
			if (BoothAmp > 0.f)
			{
				HumPh += 100.0 * Dt; HumPh -= std::floor(HumPh);
				FanPh += 23.0 * Dt; FanPh -= std::floor(FanPh);
				const double P = 2.0 * WcPi * HumPh;
				const float Hum = static_cast<float>(std::sin(P) + 0.4 * std::sin(2.0 * P) + 0.2 * std::sin(3.0 * P)) * 0.008f;
				const float Fan = FanBp.Bandpass(Noise()) * 0.006f * static_cast<float>(0.8 + 0.2 * std::sin(2.0 * WcPi * FanPh));
				Y += (Hum + Fan) * BoothAmp;
			}
			Out[I] = std::isfinite(Y) ? std::max(-1.f, std::min(1.f, Y)) : 0.f;
		}
	}
}
