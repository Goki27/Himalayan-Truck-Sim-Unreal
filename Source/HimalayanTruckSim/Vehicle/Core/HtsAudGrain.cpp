#include "Vehicle/Core/HtsAudGrain.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudWav.h"

namespace HtsAud
{
	namespace
	{
		constexpr double GrainPi = 3.14159265358979323846;

		/** The pulse envelope: the signal above 60 Hz rectified and low-passed twice at Hz (each firing becomes one hump). */
		std::vector<float> GrainPulseEnvelope(const std::vector<float>& X, float Fs, double Hz)
		{
			std::vector<float> E(X.size());
			const float Hp = 1.f - std::exp(static_cast<float>(-2.0 * GrainPi * 60.0 / Fs));
			const float Lp = 1.f - std::exp(static_cast<float>(-2.0 * GrainPi * Hz / Fs));
			float H = 0.f, E1 = 0.f, E2 = 0.f;
			for (size_t I = 0; I < X.size(); ++I)
			{
				H += Hp * (X[I] - H);
				E1 += Lp * (std::fabs(X[I] - H) - E1);
				E2 += Lp * (E1 - E2);
				E[I] = E2;
			}
			double Mean = 0.0;
			for (float V : E) Mean += V;
			Mean /= static_cast<double>(E.size());
			for (float& V : E) V -= static_cast<float>(Mean);
			return E;
		}

		/** Normalised cross-correlation of X at Pos (integer) with the template T (centred). */
		double GrainXcorr(const std::vector<float>& X, long Pos, const std::vector<float>& T)
		{
			const long Half = static_cast<long>(T.size() / 2);
			double C = 0.0, Ex = 0.0;
			for (size_t K = 0; K < T.size(); K += 4)      // every 4th sample: 12 kHz is plenty to line up a firing, and the cut runs at load time
			{
				const long I = Pos - Half + static_cast<long>(K);
				if (I < 0 || I >= static_cast<long>(X.size())) continue;
				C += static_cast<double>(X[static_cast<size_t>(I)]) * T[K];
				Ex += static_cast<double>(X[static_cast<size_t>(I)]) * X[static_cast<size_t>(I)];
			}
			return C / std::sqrt(std::max(Ex, 1e-30));
		}
	}

	bool BuildGrainBank(const std::vector<float>& Raw, float Fs, double Guess, double Load, const std::string& Name, GrainBank& Out, std::string& Why)
	{
		Out = GrainBank();
		if (!std::isfinite(Fs) || Fs < 8000.f || Fs > 192000.f) { Why = Name + ": sample rate " + std::to_string(Fs) + " is not audio"; return false; }
		if (!std::isfinite(Guess) || Guess < 5.0 || Guess > 1000.0) { Why = Name + ": firing frequency guess " + std::to_string(Guess) + " Hz is not an engine's"; return false; }
		const double GuessPeriod = Fs / Guess;
		if (static_cast<double>(Raw.size()) < 12.0 * 1.25 * GuessPeriod) { Why = Name + ": " + std::to_string(Raw.size()) + " samples hold fewer than 12 firings"; return false; }
		double Sq = 0.0;
		for (float V : Raw)
		{
			if (!std::isfinite(V)) { Why = Name + ": a sample is not a number"; return false; }
			Sq += static_cast<double>(V) * V;
		}
		const double Rms = std::sqrt(Sq / static_cast<double>(Raw.size()));
		if (Rms < 1e-5) { Why = Name + ": silent"; return false; }

		// 20 s at most: a steady recording repeats itself long before, and the cut runs when a truck loads (ten minutes took 13 s, one minute 2 s)
		std::vector<float> X(std::min(Raw.size(), static_cast<size_t>(MaxCutSeconds * Fs)));
		for (size_t I = 0; I < X.size(); ++I) X[I] = static_cast<float>(Raw[I] * (0.1 / Rms));

		// the firing frequency: the strongest periodicity of the pulse envelope within +-25 % of the guess, refined between lags (parabola)
		const std::vector<float> Env = GrainPulseEnvelope(X, Fs, std::min(400.0, 4.0 * Guess));
		const long LoLag = static_cast<long>(std::floor(GuessPeriod / 1.25)), HiLag = static_cast<long>(std::ceil(GuessPeriod * 1.25));
		// over the first 8 s (a steady engine's rhythm does not change after that, and the cost grows with length x lags)
		const size_t Span = std::min(Env.size(), static_cast<size_t>(8.0 * Fs));
		double E0 = 0.0;
		for (size_t I = 0; I < Span; ++I) E0 += static_cast<double>(Env[I]) * Env[I];
		std::vector<double> R(static_cast<size_t>(HiLag + 2), 0.0);
		for (long L = LoLag - 1; L <= HiLag + 1; ++L)
		{
			double C = 0.0;
			for (size_t I = 0; I + static_cast<size_t>(L) < Span; I += 2) C += static_cast<double>(Env[I]) * Env[I + static_cast<size_t>(L)];
			R[static_cast<size_t>(L)] = 2.0 * C / std::max(E0, 1e-30);
		}
		long Best = 0;
		for (long L = LoLag; L <= HiLag; ++L)
			if (R[static_cast<size_t>(L)] > R[static_cast<size_t>(L - 1)] && R[static_cast<size_t>(L)] >= R[static_cast<size_t>(L + 1)] && (!Best || R[static_cast<size_t>(L)] > R[static_cast<size_t>(Best)])) Best = L;
		if (!Best || R[static_cast<size_t>(Best)] < 0.2)
		{
			Why = Name + ": no firing rhythm within 25 % of " + std::to_string(Guess) + " Hz (best " + (Best ? std::to_string(R[static_cast<size_t>(Best)]) : std::string("none")) + ")";
			return false;
		}
		const double Ra = R[static_cast<size_t>(Best - 1)], Rb = R[static_cast<size_t>(Best)], Rc = R[static_cast<size_t>(Best + 1)];
		const double Den = Ra - 2.0 * Rb + Rc;
		const double Period = static_cast<double>(Best) + (std::fabs(Den) > 1e-12 ? std::clamp(0.5 * (Ra - Rc) / Den, -0.5, 0.5) : 0.0);
		const long P = static_cast<long>(std::lround(Period));

		// the epochs: the first firing at the envelope's top in the second interval, then each next one where the signal matches the running template of the firings before it
		// (one interval on, +-15 %): every epoch lands on the same point of its firing, and the template does not wander like a chain of pairwise matches would
		long First = static_cast<long>(Period);
		for (long I = static_cast<long>(Period); I < static_cast<long>(2.0 * Period) && I < static_cast<long>(Env.size()); ++I) if (Env[static_cast<size_t>(I)] > Env[static_cast<size_t>(First)]) First = I;
		std::vector<float> Tmpl(static_cast<size_t>(P) | 1u);
		const long Half = static_cast<long>(Tmpl.size() / 2);
		for (long K = 0; K < static_cast<long>(Tmpl.size()); ++K)
		{
			const long I = First - Half + K;
			Tmpl[static_cast<size_t>(K)] = (I >= 0 && I < static_cast<long>(X.size())) ? X[static_cast<size_t>(I)] : 0.f;
		}
		std::vector<double> Epochs{ static_cast<double>(First) };
		const long Search = std::max(2L, static_cast<long>(0.15 * Period));
		for (;;)
		{
			const double Pred = Epochs.back() + Period;
			if (Pred + Period + Search + 2 > static_cast<double>(X.size())) break;
			const long C0 = static_cast<long>(std::lround(Pred));
			long At = C0;
			double Top = -1e30, Left = 0.0, Right = 0.0;
			for (long D = -Search; D <= Search; ++D)
			{
				const double V = GrainXcorr(X, C0 + D, Tmpl) - 0.05 * std::fabs(static_cast<double>(D)) / static_cast<double>(Search);      // a mild pull towards one interval on
				if (V > Top) { Top = V; At = C0 + D; }
			}
			Left = GrainXcorr(X, At - 1, Tmpl); Right = GrainXcorr(X, At + 1, Tmpl);
			const double Mid = GrainXcorr(X, At, Tmpl);
			const double Dn = Left - 2.0 * Mid + Right;
			const double Ep = static_cast<double>(At) + (std::fabs(Dn) > 1e-12 ? std::clamp(0.5 * (Left - Right) / Dn, -0.5, 0.5) : 0.0);
			Epochs.push_back(Ep);
			for (long K = 0; K < static_cast<long>(Tmpl.size()); ++K)
			{
				const long I = At - Half + K;
				if (I >= 0 && I < static_cast<long>(X.size())) Tmpl[static_cast<size_t>(K)] = 0.9f * Tmpl[static_cast<size_t>(K)] + 0.1f * X[static_cast<size_t>(I)];
			}
		}
		// firings far off the recording's own level are not the engine: a knock on the microphone, wind, a dropout. Out with those more than 6 dB over or 12 dB under the median
		{
			std::vector<double> Level(Epochs.size());
			for (size_t K = 0; K < Epochs.size(); ++K)
			{
				double S = 0.0;
				const long A = std::max(0L, static_cast<long>(Epochs[K] - 0.5 * Period)), B = std::min(static_cast<long>(X.size()), static_cast<long>(Epochs[K] + 0.5 * Period));
				for (long I = A; I < B; ++I) S += static_cast<double>(X[static_cast<size_t>(I)]) * X[static_cast<size_t>(I)];
				Level[K] = S / std::max(1L, B - A);
			}
			std::vector<double> Sorted = Level;
			std::nth_element(Sorted.begin(), Sorted.begin() + static_cast<long>(Sorted.size() / 2), Sorted.end());
			const double Median = Sorted[Sorted.size() / 2];
			std::vector<double> Kept;
			for (size_t K = 0; K < Epochs.size(); ++K) if (Level[K] <= 4.0 * Median && Level[K] >= Median / 16.0) Kept.push_back(Epochs[K]);
			Epochs = std::move(Kept);
		}
		if (Epochs.size() < 10) { Why = Name + ": only " + std::to_string(Epochs.size()) + " firings found"; return false; }

		Out.Name = Name;
		Out.Load = std::isfinite(Load) ? std::clamp(Load, 0.0, 1.0) : 0.0;
		Out.SampleRate = Fs;
		Out.PeriodSamples = Period;
		Out.FiringHz = Fs / Period;
		Out.Pcm = std::move(X);
		Out.Epochs = std::move(Epochs);
		return true;
	}

	bool LoadGrainSet(const GrainSetSpec& Spec, const std::string& AudioDir, std::shared_ptr<GrainSet>& Out, std::string& Why)
	{
		Out.reset();
		auto Set = std::make_shared<GrainSet>();
		for (const GrainBankSpec& B : Spec.Banks)
		{
			std::vector<float> Pcm;
			int Rate = 0;
			const std::string Path = AudioDir + "/" + B.File;
			if (!ReadWavMono(Path, Pcm, Rate)) { Why = Spec.Id + ": cannot read " + Path + " (16-bit PCM WAV)"; return false; }
			GrainBank Bank;
			if (!BuildGrainBank(Pcm, static_cast<float>(Rate), B.FiringHz, B.Load, B.File, Bank, Why)) { Why = Spec.Id + ": " + Why; return false; }
			Set->Banks.push_back(std::move(Bank));
		}
		if (Set->Banks.empty()) { Why = Spec.Id + ": no banks"; return false; }
		Out = std::move(Set);
		return true;
	}

	GrainEngine::GrainEngine(std::shared_ptr<const GrainSet> InSet, float SampleRate, uint32_t Seed)
		: Set(std::move(InSet)), Fs(std::isfinite(SampleRate) ? std::clamp(SampleRate, 8000.f, 192000.f) : 48000.f), Rng(Seed ? Seed : 1u)
	{
		if (!Set) return;
		NumBanks = std::min(Set->Banks.size(), static_cast<size_t>(MaxBanks));
		for (size_t B = 0; B < NumBanks; ++B)
		{
			const GrainBank& Bk = Set->Banks[B];
			if (Bk.Epochs.size() < 4 || !(Bk.PeriodSamples > 1.0) || !(Bk.FiringHz > 0.0) || !(Bk.SampleRate > 0.f)) continue;
			bUsable = true;
			Cursor[B] = Rand() % Bk.Epochs.size();
			UntilJump[B] = 8 + static_cast<int>(Rand() % 17u);
		}
	}

	uint32_t GrainEngine::Rand()
	{
		Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
		return Rng;
	}

	void GrainEngine::Fire(double DelaySamples, double FiringHz, double Load, float Amp)
	{
		if (!bUsable || !std::isfinite(DelaySamples) || !std::isfinite(FiringHz) || FiringHz <= 0.0 || !std::isfinite(Amp) || Amp <= 0.f) return;
		const double Delay = std::clamp(DelaySamples, 0.0, 0.5 * Fs);
		const double Hz = std::clamp(FiringHz, 5.0, 2000.0);
		const double L = std::isfinite(Load) ? std::clamp(Load, 0.0, 1.0) : 0.0;
		const float A = std::min(Amp, 4.f);
		// the two loads, each between the two banks nearest in firing frequency (log scale); a set with one load only uses it for both
		const GrainBank* const Banks = Set->Banks.data();
		bool bHasOff = false, bHasOn = false;
		for (size_t K = 0; K < NumBanks; ++K) if (Banks[K].Epochs.size() >= 4) (Banks[K].Load < 0.5 ? bHasOff : bHasOn) = true;
		for (int Grp = 0; Grp < 2; ++Grp)
		{
			const bool bOn = Grp == 1;
			double W = bOn ? L : 1.0 - L;
			if (!bHasOff || !bHasOn) { if (bOn) continue; W = 1.0; }
			if (W * A < 1e-3) continue;
			const GrainBank* Lo = nullptr; const GrainBank* Hi = nullptr;
			for (size_t K = 0; K < NumBanks; ++K)
			{
				const GrainBank& B = Banks[K];
				if (B.Epochs.size() < 4 || ((B.Load >= 0.5) != bOn && bHasOff && bHasOn)) continue;
				if (B.FiringHz <= Hz && (!Lo || B.FiringHz > Lo->FiringHz)) Lo = &B;
				if (B.FiringHz > Hz && (!Hi || B.FiringHz < Hi->FiringHz)) Hi = &B;
			}
			if (Lo && Hi)
			{
				const double T = std::log(Hz / Lo->FiringHz) / std::log(Hi->FiringHz / Lo->FiringHz);
				if ((1.0 - T) * W * A >= 1e-3) Start(*Lo, Delay, Hz, static_cast<float>((1.0 - T) * W * A));
				if (T * W * A >= 1e-3) Start(*Hi, Delay, Hz, static_cast<float>(T * W * A));
			}
			else if (Lo || Hi) Start(Lo ? *Lo : *Hi, Delay, Hz, static_cast<float>(W * A));
		}
	}

	void GrainEngine::Start(const GrainBank& B, double Delay, double Hz, float Amp)
	{
		if (NumActive >= MaxActive) { ++Dropped; return; }
		const size_t Bi = static_cast<size_t>(&B - Set->Banks.data());
		const double Ratio = std::clamp(Hz / B.FiringHz, 1.0 - MaxPitchDev, 1.0 + MaxPitchDev);
		PitchDev = std::max(PitchDev, std::fabs(Ratio - 1.0));
		const double Step = Ratio * B.SampleRate / Fs;
		// the window: two firing intervals of the moment, never more than the recording's own interval each side of the epoch
		const double HalfW = std::min(Fs / Hz * Step, B.PeriodSamples);
		// the next firing of the recording in order; now and then a jump, so no stretch of it repeats in a pattern
		size_t& C = Cursor[Bi];
		if (C >= B.Epochs.size()) C = 0;
		const double Centre = B.Epochs[C];
		if (--UntilJump[Bi] <= 0) { C = Rand() % B.Epochs.size(); UntilJump[Bi] = 8 + static_cast<int>(Rand() % 17u); }
		else C = (C + 1) % B.Epochs.size();
		Active& V = Voices[NumActive++];
		V.B = &B;
		V.Centre = Centre;
		V.Step = Step;
		V.HalfW = HalfW;
		V.Pos = -HalfW - Delay * Step;
		V.Amp = Amp;
		++Started;
	}

	float GrainEngine::Next()
	{
		float Y = 0.f;
		for (int K = 0; K < NumActive; )
		{
			Active& V = Voices[K];
			if (V.Pos > -V.HalfW)
			{
				const double At = V.Centre + V.Pos;
				const size_t I0 = static_cast<size_t>(At);
				const double Fr = At - static_cast<double>(I0);
				const std::vector<float>& P = V.B->Pcm;
				if (I0 + 1 < P.size())
				{
					const double X = P[I0] + (P[I0 + 1] - P[I0]) * Fr;
					const double W = 0.5 + 0.5 * std::cos(GrainPi * V.Pos / V.HalfW);
					Y += static_cast<float>(X * W) * V.Amp;
				}
			}
			V.Pos += V.Step;
			if (V.Pos >= V.HalfW) { Voices[K] = Voices[--NumActive]; continue; }
			++K;
		}
		return Y;
	}
}
