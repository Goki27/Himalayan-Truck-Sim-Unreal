#include "Vehicle/Core/HtsAudSfx.h"

#include <algorithm>
#include <cmath>

namespace HtsAud
{
	namespace
	{
		double SfxClean(double V, double Lo, double Hi) { return std::isfinite(V) ? std::clamp(V, Lo, Hi) : (std::isnan(V) ? 0.0 : (V > 0 ? Hi : Lo)); }
		double SfxStep(double A, double B, double X) { const double T = std::clamp((X - A) / (B - A), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }
		const char* const SfxStems[SfxLayerCount] = { "wind", "tyreasphalt", "tyrewet", "tyregravel", "tyreskid", "brakesqueal", "exhaustbrake", "cabinterior", "wildlife", "village", "bazaar" };
	}

	const char* SfxFileStem(SfxLayer L) { return SfxStems[static_cast<int>(L)]; }

	SfxGains ComputeSfxGains(const SfxIn& In)
	{
		SfxGains G{};
		if (In.bPaused) return G;
		const double Sp = SfxClean(In.SpeedMs, 0.0, 60.0), Grav = SfxClean(In.Gravel01, 0, 1), Wet = SfxClean(In.Wet01, 0, 1), Slip = SfxClean(In.Slip01, 0, 1), Brk = SfxClean(In.Brake01, 0, 1),
			Eb = SfxClean(In.ExhaustBrake01, 0, 1), Int = SfxClean(In.Interior01, 0, 1), Alt = SfxClean(In.AltitudeM, -500.0, 9000.0), Night = SfxClean(In.Night01, 0, 1), Vil = SfxClean(In.Village01, 0, 1);
		const double Out = 1.0 - 0.6 * Int;                         // the cab keeps part of the outside noise out (design)
		const double Moving = SfxStep(0.3, 1.5, Sp);
		auto Set = [&](SfxLayer L, double V) { G[static_cast<int>(L)] = static_cast<float>(std::clamp(V, 0.0, 1.0)); };
		Set(SfxLayer::Wind, std::pow(Sp / 35.0, 2.0) * 0.8 * Out);
		const double Tyre = std::pow(std::clamp(Sp / 20.0, 0.0, 1.0), 0.8) * 0.7 * Moving * (1.0 - 0.5 * Int);
		Set(SfxLayer::TyreAsphalt, Tyre * (1.0 - Grav) * (1.0 - Wet));
		Set(SfxLayer::TyreWet, Tyre * (1.0 - Grav) * Wet);
		Set(SfxLayer::TyreGravel, Tyre * Grav);
		Set(SfxLayer::TyreSkid, Slip * SfxStep(2.0, 8.0, Sp) * 0.9 * (1.0 - 0.4 * Int));
		Set(SfxLayer::BrakeSqueal, Brk * SfxStep(1.0, 3.0, Sp) * (1.0 - SfxStep(12.0, 30.0, Sp)) * 0.5 * Out);
		Set(SfxLayer::ExhaustBrake, Eb * SfxStep(2.0, 8.0, Sp) * 0.8 * (1.0 - 0.3 * Int));
		Set(SfxLayer::CabInterior, Int * 0.35 * (0.5 + 0.5 * std::clamp(Sp / 20.0, 0.0, 1.0)));
		const double Quiet = 1.0 - SfxStep(2.0, 15.0, Sp);
		Set(SfxLayer::Wildlife, 0.5 * (0.4 + 0.6 * Night) * SfxStep(300.0, 1100.0, Alt) * Quiet * (1.0 - Vil) * (1.0 - 0.5 * Int));
		Set(SfxLayer::Village, Vil * 0.6 * Out);
		Set(SfxLayer::Bazaar, Vil * Vil * 0.5 * Out);
		return G;
	}

	bool SfxBank::Usable() const
	{
		for (const RainClipData& C : Clip) if (C.Usable()) return true;
		return false;
	}

	bool LoadSfxBank(const SfxFileReader& Read, std::shared_ptr<SfxBank>& Out, std::string& Why)
	{
		auto B = std::make_shared<SfxBank>();
		Why.clear();
		for (int L = 0; L < SfxLayerCount; ++L)
		{
			const std::string File = std::string(SfxStems[L]) + "_01.wav";
			std::vector<uint8_t> Bytes;
			std::string W;
			if (!Read(File, Bytes)) { Why += File + " missing; "; continue; }
			if (!ParseRainWav(Bytes.data(), Bytes.size(), B->Clip[L], W)) { B->Clip[L] = RainClipData(); Why += File + ": " + W + "; "; }
		}
		if (!B->Usable()) { Out.reset(); return false; }
		Out = B;
		return true;
	}

	SfxVoice::SfxVoice(std::shared_ptr<const SfxBank> InBank, float InRate) : Bank(std::move(InBank)), Rate(InRate > 0.f ? InRate : 48000.f)
	{
		if (!Bank) return;
		for (int L = 0; L < SfxLayerCount; ++L)   // staggered start so the beds do not breathe together
		{
			const size_t N = Bank->Clip[L].Frames();
			Pos[L] = N ? std::fmod(static_cast<double>(L) * 7919.0, static_cast<double>(N)) : 0.0;
		}
	}

	void SfxVoice::Render(float* Out, int Frames, const SfxGains& Target, float Master)
	{
		if (!Out || Frames <= 0) return;
		std::fill(Out, Out + 2 * static_cast<size_t>(Frames), 0.f);
		Peak = 0.f;
		if (!Bank) return;
		const float Coef = 1.f - std::exp(-1.f / (0.15f * Rate));
		const float M = std::isfinite(Master) ? std::clamp(Master, 0.f, 2.f) : 0.f;
		for (int L = 0; L < SfxLayerCount; ++L)
		{
			const RainClipData& C = Bank->Clip[L];
			if (!C.Usable()) continue;
			const double N = static_cast<double>(C.Frames()), Step = C.SampleRate / Rate;
			const double Xf = std::min(2400.0, std::floor(N / 4.0));
			const int Ch = C.Channels;
			const float Tg = std::isfinite(Target[L]) ? std::clamp(Target[L], 0.f, 1.f) : 0.f;
			auto At = [&](double P, int Side)
			{
				const size_t I = static_cast<size_t>(P), J = std::min(I + 1, C.Frames() - 1);
				const float Fr = static_cast<float>(P - static_cast<double>(I));
				const int Cc = Ch == 2 ? Side : 0;
				const float A = C.Pcm[I * Ch + Cc], B = C.Pcm[J * Ch + Cc];
				return (A + (B - A) * Fr) * (1.f / 32768.f);
			};
			double P = Pos[L];
			float Gn = Gain[L];
			for (int F = 0; F < Frames; ++F)
			{
				Gn += (Tg - Gn) * Coef;
				if (Gn > 1e-5f)
				{
					for (int S = 0; S < 2; ++S)
					{
						float V = At(P, S);
						if (P >= N - Xf) { const float T = static_cast<float>((P - (N - Xf)) / Xf); V = V * (1.f - T) + At(P - (N - Xf), S) * T; }
						Out[2 * F + S] += V * Gn;
					}
				}
				P += Step;
				if (P >= N - 1.0) P = Xf + std::fmod(P - (N - 1.0), std::max(1.0, N - 1.0 - Xf));
			}
			Pos[L] = P;
			Gain[L] = Gn;
		}
		for (int I = 0; I < 2 * Frames; ++I)
		{
			const float V = std::tanh(Out[I] * M);
			Out[I] = V;
			Peak = std::max(Peak, std::fabs(V));
		}
	}
}
