#include "Vehicle/Core/HtsAudMenu.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace HtsAud
{
	namespace
	{
		constexpr double MenuPi = 3.14159265358979323846;
		constexpr int MenuBlock = 32;                  // gains and pitches move once a block, linearly inside it
		constexpr int TanpuraHarmonics = 16;
		constexpr int UiPartials = 6;
		constexpr int UiVoices = 4;
		constexpr int BirdNotes = 24;

		/** Just intonation over Sa: Sa Re Ga Ma Pa Dha Ni. */
		constexpr double MenuRatio[7] = { 1.0, 9.0 / 8.0, 5.0 / 4.0, 4.0 / 3.0, 3.0 / 2.0, 5.0 / 3.0, 15.0 / 8.0 };

		float MenuClamp01(float V) { return std::isfinite(V) ? std::min(1.f, std::max(0.f, V)) : 0.f; }

		/** A sine by rotation (two multiplies a sample, no sin call); renormalised every block so it never drifts. */
		struct Rotor
		{
			float C = 1.f, S = 0.f, Cw = 1.f, Sw = 0.f;
			void SetHz(double Hz, double Fs)
			{
				const double W = 2.0 * MenuPi * std::min(Hz, 0.45 * Fs) / Fs;
				Cw = static_cast<float>(std::cos(W)); Sw = static_cast<float>(std::sin(W));
			}
			float Next() { const float Nc = C * Cw - S * Sw; S = S * Cw + C * Sw; C = Nc; return S; }
			void Renorm() { const float M = std::sqrt(C * C + S * S); if (M > 1e-6f) { C /= M; S /= M; } else { C = 1.f; S = 0.f; } }
		};

		/** Jezar's Freeverb (public domain): 8 combs and 4 all-passes a side, the right side's delays 23 samples longer. */
		struct Reverb
		{
			static constexpr int Combs = 8, Alls = 4;
			std::vector<float> CombBuf[2][Combs], AllBuf[2][Alls];
			int CombPos[2][Combs] = {}, AllPos[2][Alls] = {};
			float CombStore[2][Combs] = {};
			float Feedback = 0.86f, Damp = 0.35f;

			void Init(double Fs)
			{
				const int CombLen[Combs] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, AllLen[Alls] = { 556, 441, 341, 225 };
				const double K = Fs / 44100.0;
				for (int Side = 0; Side < 2; ++Side)
				{
					for (int I = 0; I < Combs; ++I) CombBuf[Side][I].assign(static_cast<size_t>(std::max(1.0, (CombLen[I] + 23 * Side) * K)), 0.f);
					for (int I = 0; I < Alls; ++I) AllBuf[Side][I].assign(static_cast<size_t>(std::max(1.0, (AllLen[I] + 23 * Side) * K)), 0.f);
				}
			}
			void Clear()
			{
				for (int Side = 0; Side < 2; ++Side)
				{
					for (int I = 0; I < Combs; ++I) { std::fill(CombBuf[Side][I].begin(), CombBuf[Side][I].end(), 0.f); CombStore[Side][I] = 0.f; }
					for (int I = 0; I < Alls; ++I) std::fill(AllBuf[Side][I].begin(), AllBuf[Side][I].end(), 0.f);
				}
			}
			float Side(int S, float In)
			{
				float Out = 0.f;
				for (int I = 0; I < Combs; ++I)
				{
					std::vector<float>& B = CombBuf[S][I];
					int& P = CombPos[S][I];
					const float Y = B[static_cast<size_t>(P)];
					CombStore[S][I] = Y * (1.f - Damp) + CombStore[S][I] * Damp;
					B[static_cast<size_t>(P)] = In + CombStore[S][I] * Feedback;
					if (++P >= static_cast<int>(B.size())) P = 0;
					Out += Y;
				}
				for (int I = 0; I < Alls; ++I)
				{
					std::vector<float>& B = AllBuf[S][I];
					int& P = AllPos[S][I];
					const float Y = B[static_cast<size_t>(P)];
					B[static_cast<size_t>(P)] = Out + Y * 0.5f;
					Out = Y - Out;
					if (++P >= static_cast<int>(B.size())) P = 0;
				}
				return Out;
			}
		};

		struct UiPartial { double Delay = 0.0, Hz = 0.0; float Amp = 0.f, Decay = 0.1f; };
		struct UiRecipe
		{
			UiPartial P[UiPartials];
			int NumP = 0;
			double NoiseDur = 0.0, NoiseHz[3] = { 1000.0, 1000.0, 1000.0 };   // the band's centre at the start, the middle and the end
			float NoiseQ = 1.f, NoiseAmp = 0.f, PanFrom = 0.f, PanTo = 0.f, Send = 0.15f;   // Send: into the valley reverb
		};

		UiRecipe Recipe(UiSound S)
		{
			const double Sa = MenuSaHz;
			UiRecipe R;
			auto Add = [&R](double Delay, double Hz, float Amp, float Decay) { if (R.NumP < UiPartials) R.P[R.NumP++] = UiPartial{ Delay, Hz, Amp, Decay }; };
			switch (S)
			{
			case UiSound::Move:       // a soft wooden tick on Pa three octaves up
				Add(0.0, Sa * 12.0, 0.10f, 0.011f); Add(0.0, Sa * 24.0, 0.03f, 0.005f);
				R.NoiseDur = 0.004; R.NoiseHz[0] = R.NoiseHz[1] = R.NoiseHz[2] = 3000.0; R.NoiseQ = 1.5f; R.NoiseAmp = 0.5f; R.Send = 0.f;
				break;
			case UiSound::ValueTick:  // a finer tick on Sa
				Add(0.0, Sa * 16.0, 0.08f, 0.007f);
				R.NoiseDur = 0.003; R.NoiseHz[0] = R.NoiseHz[1] = R.NoiseHz[2] = 4200.0; R.NoiseQ = 1.5f; R.NoiseAmp = 0.3f; R.Send = 0.f;
				break;
			case UiSound::Confirm:    // Pa then Sa, a small bell (the 2.76 partial of a struck bar)
				Add(0.0, Sa * 3.0, 0.17f, 0.12f); Add(0.0, Sa * 3.0 * 2.76, 0.035f, 0.05f);
				Add(0.075, Sa * 4.0, 0.20f, 0.22f); Add(0.075, Sa * 4.0 * 2.76, 0.04f, 0.07f); Add(0.075, Sa * 8.0, 0.05f, 0.12f);
				break;
			case UiSound::Back:       // Sa then Pa below, softer
				Add(0.0, Sa * 4.0, 0.14f, 0.09f); Add(0.0, Sa * 4.0 * 2.76, 0.03f, 0.04f);
				Add(0.075, Sa * 3.0, 0.15f, 0.16f);
				break;
			case UiSound::Refused:    // two low dull knocks with a beating second (Sa against a flat Re)
				Add(0.0, Sa, 0.20f, 0.07f); Add(0.0, Sa * 2.0, 0.10f, 0.05f); Add(0.0, Sa * 1.0595, 0.12f, 0.07f);
				Add(0.14, Sa, 0.20f, 0.07f); Add(0.14, Sa * 2.0, 0.10f, 0.05f); Add(0.14, Sa * 1.0595, 0.12f, 0.07f); R.Send = 0.05f;
				break;
			case UiSound::Transition: // air sweeping past, left to right
				R.NoiseDur = 0.5; R.NoiseHz[0] = 300.0; R.NoiseHz[1] = 2600.0; R.NoiseHz[2] = 900.0; R.NoiseQ = 1.2f; R.NoiseAmp = 0.9f; R.PanFrom = -0.6f; R.PanTo = 0.6f;
				break;
			case UiSound::JobTaken:   // Sa Ga Pa rising, then a small temple bell on Sa
				Add(0.0, Sa * 4.0, 0.16f, 0.22f); Add(0.09, Sa * 5.0, 0.16f, 0.22f); Add(0.18, Sa * 6.0, 0.18f, 0.26f);
				Add(0.30, Sa * 8.0, 0.10f, 0.33f); Add(0.30, Sa * 8.0 * 2.76, 0.03f, 0.12f); Add(0.30, Sa * 8.0 * 5.4, 0.015f, 0.06f);
				break;
			default: break;
			}
			return R;
		}

		struct UiVoice
		{
			bool bOn = false;
			UiSound Kind = UiSound::Move;
			UiRecipe R;
			double T = 0.0, End = 0.0;
			Rotor Osc[UiPartials];
			Svf NoiseBp;
		};

		struct BirdNote { double Start = 0.0, Dur = 0.0, F0 = 0.0, F1 = 0.0; };

		struct TanpuraString
		{
			double Hz = 0.0, PluckHz = 0.0;
			float Pan = 0.f, Vel = 0.f;
			double Age = 1e9;
			int NumH = 0;
			float C[TanpuraHarmonics] = {}, S[TanpuraHarmonics] = {}, Cw[TanpuraHarmonics] = {}, Sw[TanpuraHarmonics] = {}, A[TanpuraHarmonics] = {}, DA[TanpuraHarmonics] = {};
		};
	}

	const std::vector<MenuNote>& MenuScore()
	{
		// a slow alap in Pahadi: Sa Re Ga Pa Dha, resting on Sa and the low Pa / Dha, rising once to the high Sa; five phrases with rests (the composition: judgement, studio-made)
		static const std::vector<MenuNote> Score = {
			{ 4.0, 2.5, 0, 0 }, { 6.5, 0.8, 1, 0 }, { 7.3, 1.6, 2, 0 }, { 8.9, 0.7, 1, 0 }, { 9.6, 2.4, 0, 0 },
			{ 16.0, 1.5, 5, -1 }, { 17.5, 2.0, 4, -1 }, { 19.5, 0.8, 5, -1 }, { 20.3, 3.2, 0, 0 },
			{ 28.0, 1.2, 2, 0 }, { 29.2, 2.2, 4, 0 }, { 31.4, 0.9, 5, 0 }, { 32.3, 1.1, 4, 0 }, { 33.4, 1.0, 2, 0 }, { 34.4, 0.8, 1, 0 }, { 35.2, 2.8, 0, 0 },
			{ 43.0, 1.0, 4, 0 }, { 44.0, 1.0, 5, 0 }, { 45.0, 3.0, 0, 1 }, { 48.0, 0.8, 5, 0 }, { 48.8, 1.6, 4, 0 }, { 50.4, 1.0, 2, 0 }, { 51.4, 2.6, 4, 0 },
			{ 58.0, 1.0, 2, 0 }, { 59.0, 1.0, 1, 0 }, { 60.0, 1.2, 0, 0 }, { 61.2, 1.0, 5, -1 }, { 62.2, 1.4, 4, -1 }, { 63.6, 0.8, 5, -1 }, { 64.4, 4.0, 0, 0 },
		};
		return Score;
	}

	double MenuNoteHz(int Degree, int Octave)
	{
		const int D = std::min(6, std::max(0, Degree));
		return 2.0 * MenuSaHz * MenuRatio[D] * std::pow(2.0, std::min(2, std::max(-2, Octave)));
	}

	float BusGain(double Master, double Bus, bool bMasterAppliedByEngine)
	{
		auto C = [](double V) { return std::isnan(V) ? 0.0 : std::min(1.0, std::max(0.0, V)); };
		return static_cast<float>(C(Bus) * (bMasterAppliedByEngine ? 1.0 : C(Master)));
	}

	struct MenuSynth::Impl
	{
		double Fs = 48000.0;
		uint32_t Rng = 1u;
		float GMusic = 0.f, GAmb = 0.f, GUi = 1.f;
		bool bClean = true;
		double AmbT = 0.0;

		// music
		TanpuraString Str[4];
		long long LastPluck = -1;
		int TanTick = 0;
		float TanPrev[2] = {}, TanCur[2] = {};
		Rotor Pad[6];
		float PadAmp[6] = {};
		Svf PadLp;
		Rotor Flute;
		double FluteHz = 0.0, FluteTargetHz = 0.0, NoteIn = 0.0, VibPh = 0.0;
		float FluteAmp = 0.f, ChiffT = 1e9f;
		int FluteNote = -1;
		Svf BreathBp, ChiffBp;

		// ambience
		float Gust = 0.3f, GustTarget = 0.3f;
		double NextGust = 0.0, NextBird = 4.0, NextHorn = 20.0;
		float Pink[2][3] = {}, Brown[2] = {};
		Svf WindLp[2], WhistleBp, AirLp[2];
		BirdNote Bird[BirdNotes];
		int NumBird = 0;
		double BirdT = 0.0;
		float BirdAmp = 0.f, BirdPan = 0.f;
		Rotor BirdOsc;
		Svf BirdLp;
		double HornT = 1e9;
		double HornPh[2] = {};
		Svf HornLp;
		std::vector<float> Echo;
		int EchoPos = 0;

		// ui
		UiVoice Voices[UiVoices];
		double LastStart[static_cast<int>(UiSound::Count)] = {};
		double UiClock = 0.0;

		Reverb Verb;

		float Rand01() { Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5; return static_cast<float>(Rng >> 8) * (1.f / 16777216.f); }
		float Noise() { return 2.f * Rand01() - 1.f; }
		double Uniform(double A, double B) { return A + (B - A) * static_cast<double>(Rand01()); }
	};

	MenuSynth::MenuSynth(float SampleRate, uint32_t Seed)
	{
		Fs = std::isfinite(SampleRate) && SampleRate > 0.f ? std::min(192000.f, std::max(8000.f, SampleRate)) : 48000.f;
		I = new Impl();
		Impl& M = *I;
		M.Fs = Fs;
		M.Rng = (Seed * 2654435761u) ^ 0x9E3779B9u;
		if (M.Rng == 0u) M.Rng = 1u;
		M.Verb.Init(M.Fs);
		M.Echo.assign(static_cast<size_t>(1.5 * M.Fs), 0.f);
		const double Hz[4] = { MenuSaHz * 0.75, MenuSaHz, MenuSaHz * std::pow(2.0, 0.8 / 1200.0), MenuSaHz * 0.5 };   // Pa, Sa, Sa (a hair sharp), low Sa
		const float Pan[4] = { -0.25f, -0.08f, 0.08f, 0.25f };
		for (int K = 0; K < 4; ++K) { M.Str[K].Hz = Hz[K]; M.Str[K].Pan = Pan[K]; }
		const double PadHz[6] = { MenuSaHz, MenuSaHz * 1.0011, MenuSaHz * 1.5, MenuSaHz * 1.5 * 0.9991, MenuSaHz * 2.0, MenuSaHz * 2.0 * 1.0008 };
		for (int K = 0; K < 6; ++K) { M.Pad[K].SetHz(PadHz[K], M.Fs); M.PadAmp[K] = K < 2 ? 1.f : (K < 4 ? 0.6f : 0.35f); }
		M.PadLp.Set(900.f, 0.6f, Fs);
		M.BreathBp.Set(1000.f, 1.5f, Fs);
		M.ChiffBp.Set(2500.f, 1.f, Fs);
		for (int K = 0; K < 2; ++K) { M.WindLp[K].Set(500.f, 0.6f, Fs); M.AirLp[K].Set(120.f, 0.7f, Fs); }
		M.WhistleBp.Set(1000.f, 8.f, Fs);
		M.BirdLp.Set(4500.f, 0.7f, Fs);
		M.HornLp.Set(800.f, 0.7f, Fs);
		M.NextBird = M.Uniform(2.0, 6.0);
		M.NextHorn = M.Uniform(15.0, 30.0);
		for (double& T : M.LastStart) T = -1.0;
	}

	MenuSynth::~MenuSynth() { delete I; }

	void MenuSynth::Play(UiSound S)
	{
		const int K = static_cast<int>(S);
		if (K < 0 || K >= static_cast<int>(UiSound::Count)) return;
		Impl& M = *I;
		if (M.LastStart[K] >= 0.0 && M.UiClock - M.LastStart[K] < 0.04) { ++UiDrops; return; }
		M.LastStart[K] = M.UiClock;
		UiVoice* V = nullptr;
		for (UiVoice& Cand : M.Voices) if (!Cand.bOn) { V = &Cand; break; }
		if (!V) { V = &M.Voices[0]; for (UiVoice& Cand : M.Voices) if (Cand.T > V->T) V = &Cand; }   // steal the oldest
		V->bOn = true;
		V->Kind = S;
		V->R = Recipe(S);
		V->T = 0.0;
		V->End = V->R.NoiseDur;
		for (int P = 0; P < V->R.NumP; ++P)
		{
			V->Osc[P] = Rotor();
			V->Osc[P].SetHz(V->R.P[P].Hz, M.Fs);
			V->End = std::max(V->End, V->R.P[P].Delay + 7.0 * V->R.P[P].Decay);
		}
		V->NoiseBp.Reset();
		++UiCount;
	}

	void MenuSynth::Render(float* Out, int Frames, const MenuMixIn& In)
	{
		if (!Out || Frames <= 0) return;
		Impl& M = *I;
		const float Fsf = Fs;
		const float TMusic = MenuClamp01(In.Music), TAmb = MenuClamp01(In.Ambience), TUi = MenuClamp01(In.Ui);
		const float KSlow = 1.f - std::exp(-static_cast<float>(MenuBlock) / (0.43f * Fsf)), KFast = 1.f - std::exp(-static_cast<float>(MenuBlock) / (0.02f * Fsf));
		const double Dt = 1.0 / M.Fs;
		const std::vector<MenuNote>& Score = MenuScore();
		float PeakNow = 0.f;

		for (int F0 = 0; F0 < Frames; F0 += MenuBlock)
		{
			const int N = std::min(MenuBlock, Frames - F0);
			float* O = Out + 2 * static_cast<size_t>(F0);
			auto Glide = [](float& G, float T, float K) { G += (T - G) * K; if (T == 0.f && G < 1e-4f) G = 0.f; if (T > 0.f && std::fabs(T - G) < 1e-5f) G = T; };
			const float G0Music = M.GMusic, G0Amb = M.GAmb, G0Ui = M.GUi;
			Glide(M.GMusic, TMusic, KSlow);
			Glide(M.GAmb, TAmb, KSlow);
			Glide(M.GUi, TUi, KFast);
			bool bUiBusy = false;
			for (const UiVoice& V : M.Voices) bUiBusy = bUiBusy || V.bOn;
			const bool bScene = M.GMusic > 0.f || M.GAmb > 0.f || G0Music > 0.f || G0Amb > 0.f;
			const bool bMusic = M.GMusic > 0.f || G0Music > 0.f, bAmb = M.GAmb > 0.f || G0Amb > 0.f;
			M.UiClock += N * Dt;
			if (!bScene && !bUiBusy)
			{
				std::memset(O, 0, sizeof(float) * 2 * static_cast<size_t>(N));
				if (!M.bClean) { M.Verb.Clear(); std::fill(M.Echo.begin(), M.Echo.end(), 0.f); M.bClean = true; }
				continue;
			}
			M.bClean = false;
			const float GmA = G0Music, GmB = M.GMusic, GaA = G0Amb, GaB = M.GAmb, GuA = G0Ui, GuB = M.GUi;

			// ---------------------------------------------------------------- per block: the score, the tanpura's envelopes, the flute's pitch, the ambience's events
			if (bScene)
			{
				const double T = ScoreT;
				const long long Pluck = static_cast<long long>(std::floor(T / MenuPluckSeconds));
				if (Pluck != M.LastPluck)
				{
					M.LastPluck = Pluck;
					TanpuraString& St = M.Str[static_cast<int>(((Pluck % 4) + 4) % 4)];
					St.Age = 0.0;
					St.Vel = static_cast<float>(M.Uniform(0.85, 1.0));
					St.PluckHz = St.Hz * std::pow(2.0, M.Uniform(-1.5, 1.5) / 1200.0);
					// the strings run at half the sample rate (their harmonics stay under 2.3 kHz): every harmonic a rotor, the ones the rate cannot carry silent
					St.NumH = 0;
					for (int H = 0; H < TanpuraHarmonics; ++H)
					{
						const bool bFits = St.PluckHz * (H + 1) < 0.2 * M.Fs;
						const double W = bFits ? 2.0 * MenuPi * St.PluckHz * (H + 1) * 2.0 / M.Fs : 0.0;
						St.Cw[H] = static_cast<float>(std::cos(W)); St.Sw[H] = static_cast<float>(std::sin(W));
						if (bFits) St.NumH = H + 1;
					}
				}
				const int Ticks = M.TanTick ? N / 2 : (N + 1) / 2;   // half-rate steps in this block
				for (TanpuraString& St : M.Str)
				{
					const double AgeEnd = St.Age + N * Dt;
					// jawari: the bridge's buzz is a band of strong harmonics that climbs the series in the first second after the pluck, then rings
					const double Centre = 3.0 + 9.0 * (1.0 - std::exp(-AgeEnd / 0.9));
					for (int H = 0; H < TanpuraHarmonics; ++H)
					{
						const double Nh = H + 1.0;
						const double Bump = std::exp(-((Nh - Centre) / 2.2) * ((Nh - Centre) / 2.2));
						const double Env = (AgeEnd < 0.015 ? AgeEnd / 0.015 : 1.0) * std::exp(-AgeEnd * (0.32 + 0.05 * Nh));
						const float Target = H < St.NumH ? static_cast<float>(St.Vel * Env * (1.0 + 2.5 * Bump) / std::pow(Nh, 0.9)) : 0.f;
						St.DA[H] = Ticks > 0 ? (Target - St.A[H]) / static_cast<float>(Ticks) : 0.f;
					}
					St.Age = AgeEnd;
				}
				// the flute's pitch glides and its vibrato grows once a block
				if (M.FluteNote >= 0 || M.FluteAmp > 1e-5f)
				{
					M.FluteHz += (M.FluteTargetHz - M.FluteHz) * (1.0 - std::exp(-N * Dt / 0.06));
					const double Vib = M.NoteIn > 0.4 ? 0.006 * std::min(1.0, (M.NoteIn - 0.4) / 0.8) * std::sin(M.VibPh) : 0.0;
					M.VibPh = std::fmod(M.VibPh + 2.0 * MenuPi * 5.2 * N * Dt, 2.0 * MenuPi);
					M.Flute.SetHz(M.FluteHz * (1.0 + Vib), M.Fs);
					M.BreathBp.Set(static_cast<float>(std::min(2.2 * M.FluteHz, 0.4 * M.Fs)), 1.5f, Fsf);
				}
				// the flute: which note sounds now
				int Note = -1;
				for (int K = 0; K < static_cast<int>(Score.size()); ++K) if (T >= Score[static_cast<size_t>(K)].Start && T < Score[static_cast<size_t>(K)].Start + Score[static_cast<size_t>(K)].Dur) { Note = K; break; }
				if (Note != M.FluteNote)
				{
					const bool bLegato = Note >= 0 && M.FluteNote >= 0 && std::fabs(Score[static_cast<size_t>(M.FluteNote)].Start + Score[static_cast<size_t>(M.FluteNote)].Dur - Score[static_cast<size_t>(Note)].Start) < 0.05;
					if (Note >= 0)
					{
						M.FluteTargetHz = MenuNoteHz(Score[static_cast<size_t>(Note)].Degree, Score[static_cast<size_t>(Note)].Octave);
						if (!bLegato) { M.FluteHz = M.FluteTargetHz; M.ChiffT = 0.f; }
						M.NoteIn = 0.0;
					}
					M.FluteNote = Note;
				}
				// the ambience's events run on their own clock
				M.AmbT += N * Dt;
				if (M.AmbT >= M.NextGust) { M.GustTarget = static_cast<float>(M.Uniform(0.05, 1.0)); M.NextGust = M.AmbT + M.Uniform(3.0, 9.0); }
				M.Gust += (M.GustTarget - M.Gust) * (1.f - std::exp(-static_cast<float>(N) / (2.5f * Fsf)));
				M.WindLp[0].Set(350.f + 650.f * M.Gust, 0.6f, Fsf);
				M.WindLp[1].Set(380.f + 620.f * M.Gust, 0.6f, Fsf);
				M.WhistleBp.Set(700.f + 900.f * M.Gust, 8.f, Fsf);
				if (M.AmbT >= M.NextBird && (M.NumBird == 0 || M.BirdT > M.Bird[M.NumBird - 1].Start + M.Bird[M.NumBird - 1].Dur))
				{
					M.NumBird = 0;
					M.BirdT = 0.0;
					M.BirdPan = static_cast<float>(M.Uniform(-0.8, 0.8));
					if (M.Rand01() < 0.6f)
					{
						// a small bird's chirps (bulbul-like): 3-6 quick sweeps around 3 kHz
						const int Count = 3 + static_cast<int>(M.Rand01() * 4.f);
						double At = 0.0;
						for (int K = 0; K < Count && M.NumBird < BirdNotes; ++K)
						{
							const double Fb = M.Uniform(2600.0, 3800.0), Dur = M.Uniform(0.05, 0.11);
							M.Bird[M.NumBird++] = BirdNote{ At, Dur, Fb, Fb * ((K & 1) ? 0.8 : M.Uniform(1.1, 1.35)) };
							At += Dur + M.Uniform(0.04, 0.09);
						}
						M.BirdAmp = static_cast<float>(M.Uniform(0.5, 1.0)) * 0.035f;
						M.BirdLp.Set(4500.f, 0.7f, Fsf);
					}
					else
					{
						// a great barbet far down the valley: its loud two-note call (Wikipedia: "piou", the territorial "kay-oh"), three to five times; the pitches are judgement
						const int Count = 3 + static_cast<int>(M.Rand01() * 3.f);
						for (int K = 0; K < Count && M.NumBird + 1 < BirdNotes; ++K)
						{
							M.Bird[M.NumBird++] = BirdNote{ K * 1.15, 0.12, 820.0, 900.0 };
							M.Bird[M.NumBird++] = BirdNote{ K * 1.15 + 0.17, 0.32, 700.0, 560.0 };
						}
						M.BirdAmp = static_cast<float>(M.Uniform(0.6, 1.0)) * 0.03f;
						M.BirdLp.Set(2500.f, 0.7f, Fsf);
					}
					M.NextBird = M.AmbT + M.Uniform(3.0, 10.0);
					++BirdCount;
				}
				if (M.AmbT >= M.NextHorn)
				{
					M.HornT = 0.0;
					M.NextHorn = M.AmbT + M.Uniform(45.0, 100.0);
					++HornCount;
				}
			}

			// ---------------------------------------------------------------- per sample
			const float InvN = 1.f / static_cast<float>(N);
			for (int Fi = 0; Fi < N; ++Fi)
			{
				const float A = (Fi + 1) * InvN;
				const float Gm = GmA + (GmB - GmA) * A, Ga = GaA + (GaB - GaA) * A, Gu = GuA + (GuB - GuA) * A;
				float MusL = 0.f, MusR = 0.f, AmbL = 0.f, AmbR = 0.f, FarL = 0.f, FarR = 0.f, UiL = 0.f, UiR = 0.f, UiSend = 0.f;

				if (bMusic)
				{
					// tanpura, a new value every second sample, the one between interpolated
					M.TanTick ^= 1;
					if (M.TanTick)
					{
						M.TanPrev[0] = M.TanCur[0]; M.TanPrev[1] = M.TanCur[1];
						M.TanCur[0] = M.TanCur[1] = 0.f;
						for (TanpuraString& St : M.Str)
						{
							float* C = St.C; float* S = St.S; const float* Cw = St.Cw; const float* Sw = St.Sw; float* Am = St.A; const float* DA = St.DA;
							for (int H = 0; H < TanpuraHarmonics; ++H)     // fixed length: the compiler vectorises it
							{
								const float Cc = C[H], Ss = S[H];
								C[H] = Cc * Cw[H] - Ss * Sw[H];
								S[H] = Ss * Cw[H] + Cc * Sw[H];
								Am[H] += DA[H];
							}
							float Sum = 0.f;
							for (int H = 0; H < TanpuraHarmonics; ++H) Sum += Am[H] * S[H];
							Sum *= 0.03f;
							M.TanCur[0] += Sum * (0.5f - 0.5f * St.Pan);
							M.TanCur[1] += Sum * (0.5f + 0.5f * St.Pan);
						}
						MusL += 0.5f * (M.TanPrev[0] + M.TanCur[0]); MusR += 0.5f * (M.TanPrev[1] + M.TanCur[1]);
					}
					else { MusL += M.TanCur[0]; MusR += M.TanCur[1]; }
					// pad: Sa, Pa and the high Sa, each a slowly beating pair
					float Pd = 0.f;
					for (int K = 0; K < 6; ++K) Pd += M.PadAmp[K] * M.Pad[K].Next();
					Pd = M.PadLp.Lowpass(Pd) * 0.006f;
					MusL += Pd; MusR += Pd;
					// flute
					const bool bSounding = M.FluteNote >= 0;
					const float Target = bSounding ? (M.NoteIn < 0.06 ? 0.7f + 0.3f * static_cast<float>(M.NoteIn / 0.06) : 1.f) : 0.f;
					M.FluteAmp += (Target - M.FluteAmp) * (Target > M.FluteAmp ? 1.f / (0.08f * Fsf) : 1.f / (0.25f * Fsf));
					if (M.FluteAmp > 1e-5f)
					{
						const float S1 = M.Flute.Next(), C1 = M.Flute.C;
						const float S2 = 2.f * S1 * C1, C2 = C1 * C1 - S1 * S1, S3 = S1 * C2 + C1 * S2;
						float Fl = (S1 + 0.16f * S2 + 0.05f * S3) + 0.5f * M.BreathBp.Bandpass(M.Noise());
						if (M.ChiffT < 0.2f) { Fl += 1.2f * M.ChiffBp.Bandpass(M.Noise()) * std::exp(-M.ChiffT / 0.035f); M.ChiffT += static_cast<float>(Dt); }
						Fl *= M.FluteAmp * 0.075f;
						MusL += Fl * 0.45f; MusR += Fl * 0.55f;
					}
					if (bSounding) M.NoteIn += Dt;

				}
				if (bAmb)
				{
					// wind: pink noise through a gusting low-pass, a faint whistle in the strong gusts; the valley's air below it
					for (int Ch = 0; Ch < 2; ++Ch)
					{
						const float W = M.Noise();
						float* Pk = M.Pink[Ch];
						Pk[0] = 0.99765f * Pk[0] + W * 0.0990460f;
						Pk[1] = 0.96300f * Pk[1] + W * 0.2965164f;
						Pk[2] = 0.57000f * Pk[2] + W * 1.0526913f;
						const float Pinkv = (Pk[0] + Pk[1] + Pk[2] + W * 0.1848f) * 0.25f;
						M.Brown[Ch] = 0.997f * M.Brown[Ch] + 0.03f * M.Noise();
						const float Wind = M.WindLp[Ch].Lowpass(Pinkv) * (0.25f + 0.75f * M.Gust) * 0.11f;
						const float Air = M.AirLp[Ch].Lowpass(M.Brown[Ch]) * 0.09f;
						(Ch == 0 ? AmbL : AmbR) += Wind + Air;
					}
					const float Wh = M.WhistleBp.Bandpass(M.Noise()) * M.Gust * M.Gust * 0.02f;
					AmbL += Wh * 0.7f; AmbR += Wh;
					// birds
					if (M.NumBird > 0)
					{
						float B = 0.f;
						for (int K = 0; K < M.NumBird; ++K)
						{
							const BirdNote& Bn = M.Bird[K];
							if (M.BirdT < Bn.Start || M.BirdT >= Bn.Start + Bn.Dur) continue;
							const double U = (M.BirdT - Bn.Start) / Bn.Dur;
							if ((Fi & 7) == 0) M.BirdOsc.SetHz(Bn.F0 + (Bn.F1 - Bn.F0) * U, M.Fs);
							const float Env = static_cast<float>(std::sin(MenuPi * U));
							const float S1 = M.BirdOsc.Next();
							B = Env * Env * (S1 + 0.2f * 2.f * S1 * M.BirdOsc.C) * M.BirdAmp;
							break;
						}
						B = M.BirdLp.Lowpass(B + 1e-12f);   // a floor far under hearing keeps the filters out of denormal numbers between calls
						FarL += B * (0.5f - 0.5f * M.BirdPan); FarR += B * (0.5f + 0.5f * M.BirdPan);
						M.BirdT += Dt;
						if ((Fi & 31) == 0) M.BirdOsc.Renorm();
					}
					// a truck's horn far down the valley: short, gap, long; two tones a major third apart; the slopes answer it
					float Horn = 0.f;
					if (M.HornT < 1.4)
					{
						const double T = M.HornT;
						auto Gate = [](double X, double A0, double A1) { return X < A0 || X > A1 ? 0.0 : std::min(1.0, std::min((X - A0) / 0.03, (A1 - X) / 0.03)); };
						const double G = Gate(T, 0.0, 0.22) + Gate(T, 0.36, 1.21);
						if (G > 0.0)
						{
							for (int K = 0; K < 2; ++K)
							{
								M.HornPh[K] += (K == 0 ? 300.0 : 375.0) * Dt;
								M.HornPh[K] -= std::floor(M.HornPh[K]);
								Horn += static_cast<float>((2.0 * M.HornPh[K] - 1.0) * G);
							}
						}
						M.HornT += Dt;
					}
					Horn = M.HornLp.Lowpass(Horn + 1e-12f) * 0.03f;
					const size_t Len = M.Echo.size();
					const auto Tap = [&](double Sec) { return M.Echo[(static_cast<size_t>(M.EchoPos) + Len - std::min(Len - 1, static_cast<size_t>(Sec * M.Fs))) % Len]; };
					M.Echo[static_cast<size_t>(M.EchoPos)] = Horn;
					FarL += Horn + 0.4f * Tap(0.42) + 0.12f * Tap(1.3);
					FarR += Horn * 0.8f + 0.3f * Tap(0.67) + 0.1f * Tap(1.1);
					M.EchoPos = (M.EchoPos + 1) % static_cast<int>(Len);
				}

				// ui
				for (UiVoice& V : M.Voices)
				{
					if (!V.bOn) continue;
					float Sum = 0.f;
					for (int P = 0; P < V.R.NumP; ++P)
					{
						const UiPartial& Pt = V.R.P[P];
						if (V.T < Pt.Delay) continue;
						const double Tin = V.T - Pt.Delay;
						const float Atk = Tin < 0.003 ? static_cast<float>(Tin / 0.003) : 1.f;
						Sum += Pt.Amp * Atk * static_cast<float>(std::exp(-Tin / Pt.Decay)) * V.Osc[P].Next();
						if ((Fi & 31) == 0) V.Osc[P].Renorm();
					}
					float Pan = 0.f;
					if (V.R.NoiseDur > 0.0 && V.T < V.R.NoiseDur)
					{
						const double U = V.T / V.R.NoiseDur;
						if ((Fi & 7) == 0)
						{
							const double Hz = U < 0.5 ? V.R.NoiseHz[0] * std::pow(V.R.NoiseHz[1] / V.R.NoiseHz[0], U * 2.0) : V.R.NoiseHz[1] * std::pow(V.R.NoiseHz[2] / V.R.NoiseHz[1], U * 2.0 - 1.0);
							V.NoiseBp.Set(static_cast<float>(std::min(Hz, 0.4 * M.Fs)), V.R.NoiseQ, Fsf);
						}
						const float Env = static_cast<float>(std::pow(std::sin(MenuPi * U), 1.5));
						Sum += V.NoiseBp.Bandpass(M.Noise()) * Env * V.R.NoiseAmp;
						Pan = V.R.PanFrom + (V.R.PanTo - V.R.PanFrom) * static_cast<float>(U);
					}
					UiL += Sum * (0.5f - 0.5f * Pan) * 1.4f;
					UiR += Sum * (0.5f + 0.5f * Pan) * 1.4f;
					UiSend += Sum * V.R.Send;
					V.T += Dt;
					if (V.T > V.End) V.bOn = false;
				}

				const float Send = (MusL + MusR) * 0.5f * Gm * 0.6f + (FarL + FarR) * 0.5f * Ga * 0.8f + UiSend * Gu * 1.4f;
				const float WetL = M.Verb.Side(0, Send + 1e-12f) * 0.05f, WetR = M.Verb.Side(1, Send + 1e-12f) * 0.05f;
				float L = MusL * Gm + (AmbL + FarL) * Ga + UiL * Gu + WetL;
				float R = MusR * Gm + (AmbR + FarR) * Ga + UiR * Gu + WetR;
				auto Soft = [](float X) { const float Ax = std::fabs(X); return Ax <= 0.8f ? X : std::copysign(0.8f + 0.2f * std::tanh((Ax - 0.8f) / 0.2f), X); };
				L = Soft(std::isfinite(L) ? L : 0.f);
				R = Soft(std::isfinite(R) ? R : 0.f);
				PeakNow = std::max(PeakNow, std::max(std::fabs(L), std::fabs(R)));
				O[2 * Fi] = L;
				O[2 * Fi + 1] = R;
				if (bScene) { ScoreT += Dt; if (ScoreT >= MenuLoopSeconds) ScoreT -= MenuLoopSeconds; }
			}
			for (TanpuraString& St : M.Str) for (int H = 0; H < TanpuraHarmonics; ++H)
			{
				const float Mg = std::sqrt(St.C[H] * St.C[H] + St.S[H] * St.S[H]);
				if (Mg > 1e-6f) { St.C[H] /= Mg; St.S[H] /= Mg; } else { St.C[H] = 1.f; St.S[H] = 0.f; }
			}
			for (Rotor& Pr : M.Pad) Pr.Renorm();
			M.Flute.Renorm();
		}
		Peak = PeakNow;
	}
}
