#include "Vehicle/Core/HtsAudCue.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudUnity.h"

namespace HtsAud
{
	namespace
	{
		constexpr double CuePi = 3.14159265358979323846;

		/** Deterministic noise for the synthesised cues (xorshift32), -1..1. */
		struct CueRng
		{
			uint32_t S;
			explicit CueRng(uint32_t Seed) : S(Seed ? Seed : 1u) {}
			float Next() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return static_cast<float>(S & 0xFFFFFFu) / static_cast<float>(0x7FFFFF) - 1.f; }
			float U01() { return 0.5f * (Next() + 1.f); }
		};

		/** A two-pole band-pass (state variable, unity peak gain) for building the cues. */
		struct CueBp
		{
			double G = 0.0, K = 1.0, A1 = 1.0, A2 = 0.0, A3 = 0.0, Ic1 = 0.0, Ic2 = 0.0;
			CueBp(double Hz, double Q, double Fs) { Tune(Hz, Q, Fs); }
			/** A new corner, the state kept (a sweep). */
			void Tune(double Hz, double Q, double Fs)
			{
				G = std::tan(CuePi * std::min(Hz, 0.45 * Fs) / Fs); K = 1.0 / Q;
				A1 = 1.0 / (1.0 + G * (G + K)); A2 = G * A1; A3 = G * A2;
			}
			double Run(double X)
			{
				const double V3 = X - Ic2, V1 = A1 * Ic1 + A2 * V3, V2 = Ic2 + A2 * Ic1 + A3 * V3;
				Ic1 = 2.0 * V1 - Ic1; Ic2 = 2.0 * V2 - Ic2;
				return K * V1;
			}
		};

		/** Adds a decaying sine (a struck part ringing at Hz) from Start seconds. */
		void CueRing(std::vector<float>& X, double Fs, double Start, double Hz, double Tau, double Amp, double Onset = 0.0015)
		{
			const size_t I0 = static_cast<size_t>(Start * Fs);
			for (size_t I = I0; I < X.size(); ++I)
			{
				const double T = static_cast<double>(I - I0) / Fs;
				const double E = std::exp(-T / Tau) * std::min(1.0, T / Onset);      // the onset (1.5 ms: a struck part, no step)
				if (E < 1e-5 && T > 0.01) break;
				X[I] += static_cast<float>(Amp * E * std::sin(2.0 * CuePi * Hz * T));
			}
		}

		/** Adds a decaying noise burst through a band-pass (a click, a rattle) from Start seconds. */
		void CueBurst(std::vector<float>& X, double Fs, double Start, double Hz, double Q, double Tau, double Amp, uint32_t Seed, double Onset = 0.0005)
		{
			CueRng R(Seed);
			CueBp F(Hz, Q, Fs);
			const size_t I0 = static_cast<size_t>(Start * Fs);
			for (size_t I = I0; I < X.size(); ++I)
			{
				const double T = static_cast<double>(I - I0) / Fs;
				const double E = std::exp(-T / Tau) * std::min(1.0, T / Onset);
				if (E < 1e-5 && T > 0.01) break;
				X[I] += static_cast<float>(Amp * F.Run(R.Next() * E));
			}
		}

		/** A driver's gear change (the producer: "not a loud single clunk"): the lever leaves the gear (a soft tock), the synchroniser's cone brings the speeds together (a whirr whose
		 *  pitch falls as they meet, 0.03-0.2 s), then the dog clutch goes in with a soft clunk and the driveline's short rattle. */
		std::vector<float> CueMakeShift(double Fs)
		{
			std::vector<float> X(static_cast<size_t>(0.5 * Fs));
			CueBurst(X, Fs, 0.0, 1800.0, 2.0, 0.004, 0.25, 11u);
			{
				CueRng R(13u);
				CueBp Cone(1200.0, 3.0, Fs);
				double Ph = 0.0;
				const size_t I0 = static_cast<size_t>(0.03 * Fs), I1 = static_cast<size_t>(0.21 * Fs);
				for (size_t I = I0; I < I1 && I < X.size(); ++I)
				{
					const double T = static_cast<double>(I - I0) / Fs, Len = static_cast<double>(I1 - I0) / Fs, U = T / Len;
					const double Hz = 1300.0 - 600.0 * U;                                  // the speeds meet: the friction's pitch falls
					Cone.Tune(Hz, 3.0, Fs);
					Ph += Hz / Fs;
					const double Env = std::min(1.0, T / 0.02) * std::min(1.0, (Len - T) / 0.02) * (0.7 + 0.3 * U);
					X[I] += static_cast<float>(Env * (0.45 * Cone.Run(R.Next() * 3.0) + 0.15 * std::sin(2.0 * CuePi * Ph)));
				}
			}
			CueRing(X, Fs, 0.21, 85.0, 0.09, 0.8);
			CueRing(X, Fs, 0.21, 170.0, 0.05, 0.35);
			CueRing(X, Fs, 0.21, 520.0, 0.02, 0.18);
			CueBurst(X, Fs, 0.21, 650.0, 1.0, 0.09, 0.8, 12u);
			CueBurst(X, Fs, 0.21, 2600.0, 2.0, 0.003, 0.2, 14u);
			return X;
		}

		/** The automatic's gear change: its air actuator's short breath, then the next gear taken up smoothly (a slow-rising thunk, no ringing steel). */
		std::vector<float> CueMakeShiftAuto(double Fs)
		{
			std::vector<float> X(static_cast<size_t>(0.45 * Fs));
			CueBurst(X, Fs, 0.0, 3500.0, 0.8, 0.04, 0.12, 15u, 0.008);
			CueRing(X, Fs, 0.06, 75.0, 0.2, 0.8, 0.015);
			CueRing(X, Fs, 0.06, 150.0, 0.07, 0.3, 0.010);
			CueBurst(X, Fs, 0.06, 300.0, 0.7, 0.2, 1.1, 16u, 0.010);
			return X;
		}

		/** The clutch pedal to the floor: the pedal arm on its rubber stop, the release bearing's click. */
		std::vector<float> CueMakeClutchDown(double Fs)
		{
			std::vector<float> X(static_cast<size_t>(0.30 * Fs));
			CueBurst(X, Fs, 0.0, 1500.0, 2.0, 0.005, 0.5, 21u);
			CueRing(X, Fs, 0.004, 70.0, 0.07, 1.0);
			CueRing(X, Fs, 0.004, 140.0, 0.04, 0.4);
			CueBurst(X, Fs, 0.004, 400.0, 1.0, 0.05, 0.8, 22u);
			return X;
		}

		/** The pedal back on its top stop: the return spring snaps it up, a brighter knock. */
		std::vector<float> CueMakeClutchUp(double Fs)
		{
			std::vector<float> X(static_cast<size_t>(0.28 * Fs));
			CueBurst(X, Fs, 0.0, 2200.0, 2.0, 0.004, 0.6, 31u);
			CueRing(X, Fs, 0.002, 120.0, 0.05, 0.8);
			CueRing(X, Fs, 0.002, 330.0, 0.025, 0.4);
			CueBurst(X, Fs, 0.002, 900.0, 1.0, 0.04, 0.7, 32u);
			return X;
		}

		/** The gear clash: the dog teeth of the unsynchronised gears hammering past each other (impulses at about 260 a second into the gears' ringing), the lever kicked back. */
		std::vector<float> CueMakeGrind(double Fs)
		{
			const double Len = 0.42;
			std::vector<float> X(static_cast<size_t>(Len * Fs));
			CueRng R(41u);
			CueBp B1(1700.0, 6.0, Fs), B2(3100.0, 8.0, Fs), B3(4600.0, 10.0, Fs), Nb(2200.0, 1.5, Fs);
			double Next = 0.0;
			for (size_t I = 0; I < X.size(); ++I)
			{
				const double T = static_cast<double>(I) / Fs;
				double Imp = 0.0;
				if (T >= Next) { Imp = 0.5 + 0.5 * R.U01(); Next = T + (1.0 + 0.15 * R.Next()) / 260.0; }
				const double Env = std::min(1.0, T / 0.008) * (T < 0.30 ? 1.0 : std::exp(-(T - 0.30) / 0.04)) * (0.65 + 0.35 * std::sin(2.0 * CuePi * 19.0 * T));
				const double Ring = B1.Run(Imp * 6.0) + 0.7 * B2.Run(Imp * 8.0) + 0.5 * B3.Run(Imp * 10.0);
				X[I] = static_cast<float>(Env * (Ring + 0.25 * Nb.Run(R.Next())));
			}
			CueRing(X, Fs, 0.0, 120.0, 0.03, 0.4);
			return X;
		}

		/** The stall: the last firings shake the cab at a falling rate, then the driveline settles with a clank. */
		std::vector<float> CueMakeStall(double Fs)
		{
			std::vector<float> X(static_cast<size_t>(1.15 * Fs));
			const double At[4] = { 0.0, 0.17, 0.38, 0.64 }, Amp[4] = { 1.0, 0.8, 0.62, 0.45 };
			for (int K = 0; K < 4; ++K)
			{
				CueRing(X, Fs, At[K], 46.0, 0.11, Amp[K]);
				CueRing(X, Fs, At[K], 92.0, 0.06, 0.5 * Amp[K]);
				CueBurst(X, Fs, At[K], 300.0, 0.8, 0.04, 0.9 * Amp[K], 51u + static_cast<uint32_t>(K));
			}
			CueRing(X, Fs, 0.92, 180.0, 0.04, 0.4);
			CueBurst(X, Fs, 0.92, 1200.0, 2.0, 0.006, 0.3, 59u);
			return X;
		}

		/** A recording at Fs (linear interpolation), DC removed. */
		std::vector<float> CueResample(const UnityClipData& C, double Fs)
		{
			std::vector<float> X;
			if (!C.Usable()) return X;
			const double Step = static_cast<double>(C.SampleRate) / Fs;
			const size_t N = static_cast<size_t>(static_cast<double>(C.Mono.size() - 1) / Step);
			X.resize(N);
			double Mean = 0.0;
			for (size_t I = 0; I < N; ++I)
			{
				const double P = static_cast<double>(I) * Step;
				const size_t A = static_cast<size_t>(P);
				const double F = P - static_cast<double>(A);
				X[I] = static_cast<float>(C.Mono[A] + (C.Mono[A + 1] - C.Mono[A]) * F);
				Mean += X[I];
			}
			Mean /= std::max<size_t>(1, N);
			for (float& V : X) V -= static_cast<float>(Mean);
			return X;
		}

		/** Through the cab's walls: a two-pole low-pass at 2.5 kHz (the sample voices' cab corner in the logic). */
		std::vector<float> CueCab(const std::vector<float>& X, double Fs)
		{
			std::vector<float> Y(X.size());
			const double A = 1.0 - std::exp(-2.0 * CuePi * 2500.0 / Fs);
			double S1 = 0.0, S2 = 0.0;
			for (size_t I = 0; I < X.size(); ++I) { S1 += A * (X[I] - S1); S2 += A * (S1 - S2); Y[I] = static_cast<float>(S2); }
			return Y;
		}

		/** Normalised to a peak of 1 with its loudness. */
		CueBank::Sound CueSound(std::vector<float> X, float Fs)
		{
			CueBank::Sound S;
			float Peak = 0.f;
			for (float V : X) Peak = std::max(Peak, std::isfinite(V) ? std::fabs(V) : 0.f);
			if (Peak <= 1e-9f) return S;
			for (float& V : X) V = std::isfinite(V) ? V / Peak : 0.f;
			S.Peak = 1.f;
			S.LoudMs = CueLoudMs(X, Fs);
			S.Mono = std::move(X);
			return S;
		}

		float CueDbToGain(float Db) { return std::pow(10.f, Db / 20.f); }

		/** A struck part's sound made dense (a soft saturation, as an impact is mastered for a game): its peak comes down towards its loudness, so it reads at its level under
		 *  the limiter (peak to loudness 17-18 dB -> about 12). Odd harmonics of the ringing: the knock sounds harder, which a steel part does. */
		std::vector<float> CueDense(std::vector<float> X, float Drive)
		{
			float Peak = 0.f;
			for (float V : X) Peak = std::max(Peak, std::fabs(V));
			if (Peak <= 1e-9f) return X;
			const float Norm = std::tanh(Drive);
			for (float& V : X) V = std::tanh(Drive * V / Peak) / Norm;
			return X;
		}
	}

	float CueTargetDb(CueKind K)
	{
		switch (K)
		{
		case CueKind::Shift: return 7.5f;
		case CueKind::ShiftAuto: return 6.5f;      // the automatic's smooth change: just over the band's floor
		case CueKind::ClutchDown: return 7.f;
		case CueKind::ClutchUp: return 7.f;
		case CueKind::Grind: return 8.5f;
		case CueKind::Stall: return 8.f;
		case CueKind::Release: return 8.f;
		case CueKind::Horn: return 9.f;
		case CueKind::Puff: return 5.f;          // the air of a range / splitter shift: it goes with the clunk, under it
		default: return 0.f;
		}
	}

	const char* CueName(CueKind K)
	{
		static const char* const Names[CueKinds] = { "shift", "clutch_down", "clutch_up", "grind", "stall", "brake_release", "horn", "air_puff", "shift_auto" };
		const int I = static_cast<int>(K);
		return I >= 0 && I < CueKinds ? Names[I] : "?";
	}

	void KWeight::Set(float SampleRate)
	{
		const double Fs = std::isfinite(SampleRate) ? std::clamp(static_cast<double>(SampleRate), 8000.0, 384000.0) : 48000.0;
		// the shelf of the head (BS.1770-4 annex 1: f0 1681.97 Hz, +4.0 dB, Q 0.7072), as the standard's 48 kHz coefficients come from
		{
			const double F0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
			const double K = std::tan(CuePi * F0 / Fs), Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416), A0 = 1.0 + K / Q + K * K;
			Sb0 = static_cast<float>((Vh + Vb * K / Q + K * K) / A0); Sb1 = static_cast<float>(2.0 * (K * K - Vh) / A0); Sb2 = static_cast<float>((Vh - Vb * K / Q + K * K) / A0);
			Sa1 = static_cast<float>(2.0 * (K * K - 1.0) / A0); Sa2 = static_cast<float>((1.0 - K / Q + K * K) / A0);
		}
		// the RLB high-pass (f0 38.14 Hz, Q 0.5003)
		{
			const double F0 = 38.13547087602444, Q = 0.5003270373238773;
			const double K = std::tan(CuePi * F0 / Fs), A0 = 1.0 + K / Q + K * K;
			Hb0 = 1.f; Hb1 = -2.f; Hb2 = 1.f;
			Ha1 = static_cast<float>(2.0 * (K * K - 1.0) / A0); Ha2 = static_cast<float>((1.0 - K / Q + K * K) / A0);
		}
		Reset();
	}

	float KWeight::Run(float X)
	{
		if (!std::isfinite(X)) { Reset(); return 0.f; }
		const double Y = Sb0 * static_cast<double>(X) + S1;
		S1 = Sb1 * static_cast<double>(X) - Sa1 * Y + S2;
		S2 = Sb2 * static_cast<double>(X) - Sa2 * Y;
		const double Z = Hb0 * Y + H1;
		H1 = Hb1 * Y - Ha1 * Z + H2;
		H2 = Hb2 * Y - Ha2 * Z;
		if (std::fabs(S1) < 1e-20) S1 = 0.0;
		if (std::fabs(H1) < 1e-20) H1 = 0.0;
		return static_cast<float>(Z);
	}

	double CueLoudMs(const std::vector<float>& X, float SampleRate)
	{
		if (X.empty() || !(SampleRate > 0.f)) return 0.0;
		KWeight K; K.Set(SampleRate);
		const size_t W = std::max<size_t>(1, static_cast<size_t>(0.4 * SampleRate)), Hop = std::max<size_t>(1, static_cast<size_t>(0.01 * SampleRate));
		std::vector<double> Cum(X.size() + 1, 0.0);
		for (size_t I = 0; I < X.size(); ++I) { const double Y = K.Run(X[I]); Cum[I + 1] = Cum[I] + Y * Y; }
		if (X.size() <= W) return Cum[X.size()] / static_cast<double>(W);
		double Best = 0.0;
		for (size_t S = 0; S + W <= X.size(); S += Hop) Best = std::max(Best, Cum[S + W] - Cum[S]);
		Best = std::max(Best, Cum[X.size()] - Cum[X.size() - W]);
		return Best / static_cast<double>(W);
	}

	std::shared_ptr<const CueBank> MakeCueBank(float SampleRate, std::shared_ptr<const UnityRecordings> Unity)
	{
		auto B = std::make_shared<CueBank>();
		const float Fs = std::isfinite(SampleRate) ? std::clamp(SampleRate, 8000.f, 192000.f) : 48000.f;
		const double D = Fs;
		B->SampleRate = Fs;
		auto Both = [&](CueKind K, std::vector<float> X, bool bCab)
		{
			const int I = static_cast<int>(K);
			B->Cue[I][1] = CueSound(bCab ? CueCab(X, D) : X, Fs);
			B->Cue[I][0] = CueSound(std::move(X), Fs);
		};
		Both(CueKind::Shift, CueDense(CueMakeShift(D), 3.f), false);
		Both(CueKind::ShiftAuto, CueDense(CueMakeShiftAuto(D), 3.f), false);
		Both(CueKind::ClutchDown, CueDense(CueMakeClutchDown(D), 3.f), false);
		Both(CueKind::ClutchUp, CueDense(CueMakeClutchUp(D), 3.f), false);
		Both(CueKind::Grind, CueDense(CueMakeGrind(D), 3.f), false);
		Both(CueKind::Stall, CueDense(CueMakeStall(D), 2.f), false);
		if (Unity)
		{
			Both(CueKind::Release, CueDense(CueResample(Unity->Clip[static_cast<int>(UnityClip::Release)], D), 2.f), true);      // a hiss saturated a little: no audible change, 2-3 dB less peak
			Both(CueKind::Horn, CueDense(CueResample(Unity->Clip[static_cast<int>(UnityClip::Horn)], D), 1.2f), true);
			Both(CueKind::Puff, CueResample(Unity->Clip[static_cast<int>(UnityClip::Puff)], D), true);
			std::vector<float> St = CueResample(Unity->Clip[static_cast<int>(UnityClip::Starter)], D);
			B->Starter[1] = CueSound(CueCab(St, D), Fs);
			B->Starter[0] = CueSound(std::move(St), Fs);
		}
		return B;
	}

	CueBus::CueBus(std::shared_ptr<const CueBank> InBank, float SampleRate) : Bank(std::move(InBank)), Fs(std::isfinite(SampleRate) ? std::clamp(SampleRate, 8000.f, 192000.f) : 48000.f)
	{
		Kl.Set(Fs); Kr.Set(Fs);
		BedA = 1.0 - std::exp(-1.0 / (0.3 * Fs));          // the bed's running mean square: 0.3 s (about the momentary loudness's 400 ms window)
		PeakRelease = std::exp(-1.f / (0.3f * Fs));
		RoomDown = 0.5f / (0.005f * Fs); RoomUp = 0.5f / (0.08f * Fs);      // the room opens in 5 ms, closes in 80 ms
	}

	int CueBus::Playing() const
	{
		int N = 0;
		for (const Voice& X : V) if (X.S) ++N;
		return N;
	}

	float CueBus::GainFor(const CueBank::Sound& S, float Db) const
	{
		// the floor: the idle's bed where the listener is (outside it falls with the distance like the engine)
		const double Floor = CueIdleBedMsCab * Interior + CueIdleBedMsOutside * Distance * Distance * (1.0 - Interior);
		const double Ref = std::max(Bed, Floor);
		const double G = std::sqrt(Ref / std::max(S.LoudMs, 1e-12)) * CueDbToGain(Db);
		return static_cast<float>(std::clamp(G, 0.0, 4.0));
	}

	void CueBus::Start(CueKind K, float TrimDb)
	{
		const int I = static_cast<int>(K);
		const CueBank::Sound& S = Bank->Cue[I][Interior >= 0.5f ? 1 : 0];
		if (!S.Usable()) return;
		const float Trim = std::isfinite(TrimDb) ? std::clamp(TrimDb, -12.f, 3.f) : 0.f;
		const float Db = CueTargetDb(K) + Trim;
		// a free voice, else the one nearest its end
		Voice* Use = nullptr;
		for (Voice& X : V) if (!X.S) { Use = &X; break; }
		if (!Use)
		{
			double Best = -1.0;
			for (Voice& X : V) { const double Done = static_cast<double>(X.Pos) / static_cast<double>(X.S->Mono.size()); if (Done > Best) { Best = Done; Use = &X; } }
		}
		// its peak under the limiter (0.9) with a margin: a cue never peaks over 0.85 alone; over a loud bed, the bed makes room for it (the louder event wins, as in an HDR mix)
		const float G = std::min(GainFor(S, Db), 0.85f / std::max(S.Peak, 1e-6f));
		Use->S = &S; Use->Pos = 0; Use->Gain = G;
		const float Free = 0.85f - G * S.Peak;
		const float Need = BedPeak > Free ? std::clamp(Free / std::max(BedPeak, 1e-6f), 0.5f, 1.f) : 1.f;
		if (Need < 1.f) { RoomTarget = std::min(RoomLeft > 0.f ? RoomTarget : 1.f, Need); RoomLeft = std::max(RoomLeft, static_cast<float>(S.Mono.size()) / Fs); }
		LastDb = Db;
		if (K == CueKind::Shift || K == CueKind::ShiftAuto) DuckLeft = DuckSeconds;
	}

	void CueBus::Begin(const CueParams& Q, int Frames, float InInterior, float InDistance)
	{
		if (!Bank) return;
		Interior = std::isfinite(InInterior) ? std::clamp(InInterior, 0.f, 1.f) : 0.f;
		Distance = std::isfinite(InDistance) ? std::clamp(InDistance, 0.f, 4.f) : 1.f;
		const float N = static_cast<float>(std::max(1, Frames));
		if (!bSeen) { bSeen = true; for (int K = 0; K < CueKinds; ++K) Seen[K] = Q.Count[K]; }
		for (int K = 0; K < CueKinds; ++K)
		{
			if (Q.Count[K] == Seen[K]) continue;
			Seen[K] = Q.Count[K];          // a jump by many is one cue
			const CueKind Kind = static_cast<CueKind>(K);
			const bool bRec = Kind == CueKind::Release || Kind == CueKind::Horn || Kind == CueKind::Puff;
			if (!bRec || Q.bRecorded) Start(Kind, Q.TrimDb[K]);
		}
		// the starter's loop: its level against the bed (or the idle floor: there is no engine yet) follows every block
		const CueBank::Sound& St = Bank->Starter[Interior >= 0.5f ? 1 : 0];
		const float Want = Q.bRecorded && St.Usable() && std::isfinite(Q.Starter) ? std::clamp(Q.Starter, 0.f, 1.f) * GainFor(St, 7.f) : 0.f;
		if (StarterG <= 0.f && Want > 0.f) { StarterS = &St; StarterPos = 0; }
		if (StarterS != &St && St.Usable() && StarterS && StarterS->Mono.size() == St.Mono.size()) StarterS = &St;      // into the cab and out: the same loop, the other version
		StarterInc = (Want - StarterG) / N;
		// the shift's duck: down 3 dB in 10 ms, held, back in 50 ms
		// a straight ramp to the block's target: down over 10 ms, up over 50 ms
		DuckTarget = DuckLeft > 0.f ? CueDbToGain(DuckDb) : 1.f;
		const float Rate = (1.f - CueDbToGain(DuckDb)) / ((DuckLeft > 0.f ? 0.010f : 0.050f) * Fs);
		DuckStep = DuckTarget < DuckG ? -Rate : (DuckTarget > DuckG ? Rate : 0.f);
		DuckLeft = std::max(0.f, DuckLeft - N / Fs);
	}

	float CueBus::Duck()
	{
		if (!Bank) return 1.f;
		DuckG += DuckStep;
		if ((DuckStep < 0.f && DuckG < DuckTarget) || (DuckStep > 0.f && DuckG > DuckTarget)) DuckG = DuckTarget;
		return DuckG;
	}

	float CueBus::Next(float BedL, float BedR)
	{
		if (!Bank) return 0.f;
		// the bed's K-weighted mean square (the two channels averaged); a broken sample is skipped
		if (std::isfinite(BedL) && std::isfinite(BedR))
		{
			const double L = Kl.Run(BedL), R = Kr.Run(BedR);
			Bed += BedA * (0.5 * (L * L + R * R) - Bed);
			if (Bed < 1e-20) Bed = 0.0;
			BedPeak = std::max(std::max(std::fabs(BedL), std::fabs(BedR)), BedPeak * PeakRelease);
		}
		// the room a loud cue asked for: down, held while it plays, back up
		if (RoomLeft > 0.f) { RoomLeft -= 1.f / Fs; RoomG = std::max(RoomTarget, RoomG - RoomDown); }
		else { RoomTarget = 1.f; RoomG = std::min(1.f, RoomG + RoomUp); }
		float Out = 0.f;
		for (Voice& X : V)
		{
			if (!X.S) continue;
			Out += X.S->Mono[X.Pos] * X.Gain;
			if (++X.Pos >= X.S->Mono.size()) X.S = nullptr;
		}
		StarterG = std::max(0.f, StarterG + StarterInc);
		if (StarterG > 1e-6f && StarterS && StarterS->Usable())
		{
			Out += StarterS->Mono[StarterPos] * StarterG;
			if (++StarterPos >= StarterS->Mono.size()) StarterPos = 0;
		}
		else StarterG = std::max(0.f, StarterG);
		return std::isfinite(Out) ? Out : 0.f;
	}
}
