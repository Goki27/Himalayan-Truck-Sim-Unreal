#include "Vehicle/Core/HtsAudUnity.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudWav.h"

namespace HtsAud
{
	namespace
	{
		constexpr float UnPi = 3.14159265f;

		float UnClamp01(float V) { return V < 0.f ? 0.f : (V > 1.f ? 1.f : V); }
		float UnFin(float V, float Fallback) { return std::isfinite(V) ? V : Fallback; }
		/** Unity's Mathf.InverseLerp (0 when the ends are equal) and Lerp (t clamped). */
		float UnInvLerp(float A, float B, float V) { return A != B ? UnClamp01((V - A) / (B - A)) : 0.f; }
		float UnLerp(float A, float B, float T) { return A + (B - A) * UnClamp01(T); }
		float UnMoveTowards(float Cur, float Target, float MaxDelta) { return std::fabs(Target - Cur) <= MaxDelta ? Target : Cur + (Target > Cur ? MaxDelta : -MaxDelta); }

		UnityLayer UnLayerOf(float Volume, float In0, float In1, float Out0, float Out1, float Recorded, float PitchMin, float PitchMax, float Load)
		{
			UnityLayer L;
			L.Volume = Volume; L.FadeIn0 = In0; L.FadeIn1 = In1; L.FadeOut0 = Out0; L.FadeOut1 = Out1; L.RecordedRpm = Recorded; L.PitchMin = PitchMin; L.PitchMax = PitchMax; L.Load = Load;
			return L;
		}

		const char* const UnClipFiles[static_cast<int>(UnityClip::Count)] = {
			"engine_idle_loop.wav", "engine_mid_loop.wav", "engine_run_loop.wav", "engine_load_loop.wav", "starter_loop.wav", "engine_start.wav", "engine_stop.wav",
			"air_puff.wav", "air_release.wav", "horn_air.wav", "reverse_beeper_loop.wav", "gear_shift_qubodup_157451.wav" };
	}

	UnityProfile UnityDiesel6()
	{
		// Data/Sound/TruckSound_Diesel6.asset of the Unity project, as saved
		UnityProfile P;
		P.NumLayers = 4;
		P.Layer[0] = UnLayerOf(0.9f, 0.f, 0.f, 900.f, 1300.f, 650.f, 0.55f, 2.f, 0.5f);       P.LayerClip[0] = UnityClip::Idle;   // idle
		P.Layer[1] = UnLayerOf(0.6f, 800.f, 1100.f, 9000.f, 9000.f, 1500.f, 0.55f, 2.f, 0.15f); P.LayerClip[1] = UnityClip::Run;    // coast
		P.Layer[2] = UnLayerOf(1.f, 700.f, 1050.f, 1700.f, 2100.f, 1300.f, 0.55f, 2.f, 0.85f);  P.LayerClip[2] = UnityClip::Load;   // load low
		P.Layer[3] = UnLayerOf(0.9f, 1300.f, 1750.f, 9000.f, 9000.f, 1800.f, 0.55f, 2.f, 0.7f); P.LayerClip[3] = UnityClip::Mid;    // load high
		P.LowPassClosed = 900.f; P.LowPassOpen = 4500.f;
		P.CatchSeconds = 0.55f;
		P.TurboWhistle = 0.25f; P.ExhaustBrake = 0.6f; P.RoadRoar = 0.15f; P.Wind = 0.12f;
		return P;
	}

	UnityProfile UnityPV3S()
	{
		// Data/Sound/TruckSound_PV3S.asset: the medium truck's own three takes (idle 750, run and load 1500); its clips are not in Data/Audio/unity
		UnityProfile P;
		P.NumLayers = 3;
		P.Layer[0] = UnLayerOf(0.75f, 0.f, 0.f, 950.f, 1250.f, 750.f, 0.7f, 1.7f, 0.5f);
		P.Layer[1] = UnLayerOf(0.45f, 950.f, 1250.f, 9000.f, 9000.f, 1500.f, 0.6f, 1.6f, 0.15f);
		P.Layer[2] = UnLayerOf(0.8f, 950.f, 1250.f, 9000.f, 9000.f, 1500.f, 0.6f, 1.6f, 0.85f);
		P.LowPassClosed = 700.f; P.LowPassOpen = 4200.f;
		P.CatchSeconds = 0.55f;
		P.TurboWhistle = 0.08f; P.ExhaustBrake = 0.6f; P.RoadRoar = 0.14f; P.Wind = 0.1f;
		return P;
	}

	float UnityLayerGain(const UnityLayer& L, float Rpm, float Load)
	{
		// TruckAudio.Update, engine layers
		float Fade = UnClamp01(UnInvLerp(L.FadeIn0, L.FadeIn1, Rpm));
		if (L.FadeIn1 <= L.FadeIn0) Fade = Rpm >= L.FadeIn0 ? 1.f : 0.f;
		const float FadeOut = L.FadeOut1 <= L.FadeOut0 ? (Rpm <= L.FadeOut0 ? 1.f : 0.f) : 1.f - UnClamp01(UnInvLerp(L.FadeOut0, L.FadeOut1, Rpm));
		// load 0.5 = always on; towards 1 the layer follows the load, towards 0 the coasting
		const float Bias = std::fabs(L.Load - 0.5f) * 2.f;
		const float LoadGain = UnLerp(1.f, L.Load > 0.5f ? Load : 1.f - Load, Bias);
		return L.Volume * Fade * FadeOut * UnLerp(0.15f, 1.f, LoadGain);
	}

	float UnityLayerPitch(const UnityLayer& L, float Rpm) { return std::clamp(Rpm / std::max(1.f, L.RecordedRpm), L.PitchMin, L.PitchMax); }

	float UnityLowPassHz(const UnityProfile& P, float Load, float Throttle) { return UnLerp(P.LowPassClosed, P.LowPassOpen, std::max(Load, Throttle * 0.6f)); }

	const UnityParams& UnityState::Update(const UnityFrameIn& In)
	{
		if (!std::isfinite(In.Dt) || In.Dt <= 0.f) return O;
		const float Dt = std::min(In.Dt, 0.25f);
		const float Rpm = std::clamp(UnFin(In.Rpm, 0.f), 0.f, 10000.f);
		const float Throttle = UnClamp01(UnFin(In.Throttle, 0.f));
		const float Load = UnClamp01(UnFin(In.EngineLoad, 0.f));
		const float Boost = In.bHasTurbo ? UnClamp01(UnFin(In.TurboBoost, 0.f)) : 0.f;
		const float Kmh = std::clamp(UnFin(In.SpeedKmh, 0.f), 0.f, 400.f);
		if (bFirst)
		{
			bFirst = false;
			StartFade = In.bRunning ? 1.f : 0.f;
			bPrevRunning = In.bRunning; bPrevStarter = In.bStarter;
			RpmS = Rpm;
		}
		Time += Dt;
		O.PuffGain = 0.f;

		// the key (OnCrank, OnCrankReleased, OnEngineSwitched): the starter loop while held, at least 0.35 s; the catch part of the start recording when it fires; the stop recording
		if (In.bStarter && !bPrevStarter && !In.bRunning)
		{
			bStarterPlaying = true; O.StarterGain = 0.8f * UnitySfx;
			StarterMinUntil = Time + 0.35f; StarterStopAt = -1.f; StartFade = -0.5f;
		}
		if (!In.bStarter && bPrevStarter && bStarterPlaying) StarterStopAt = std::max(Time, StarterMinUntil);
		bPrevStarter = In.bStarter;
		if (In.bRunning && !bPrevRunning)
		{
			bStarterPlaying = false; O.StarterGain = 0.f; StarterStopAt = -1.f;
			O.CatchSeconds = P.CatchSeconds; ++O.CatchCount;
		}
		else if (!In.bRunning && bPrevRunning) ++O.StopCount;
		bPrevRunning = In.bRunning;
		StartFade = UnMoveTowards(StartFade, In.bRunning ? 1.f : 0.f, Dt * 0.8f);
		const float Run = UnClamp01(StartFade);
		if (StarterStopAt >= 0.f && Time >= StarterStopAt) { bStarterPlaying = false; O.StarterGain = 0.f; StarterStopAt = -1.f; }

		const float K = 1.f - std::exp(-Dt / std::max(0.01f, P.Smoothing));
		RpmS = UnLerp(RpmS <= 0.f ? Rpm : RpmS, Rpm, K);
		LoadS = UnLerp(LoadS, In.bInGear ? Load : Throttle * 0.4f, K * 0.6f);

		for (int L = 0; L < UnityMaxLayers; ++L)
		{
			const bool bUsed = L < P.NumLayers;
			O.LayerGain[L] = bUsed ? UnityLayerGain(P.Layer[L], RpmS, LoadS) * Run * UnityEngineVol : 0.f;
			O.LayerPitch[L] = bUsed ? UnityLayerPitch(P.Layer[L], RpmS) : 1.f;
			O.LayerClip[L] = static_cast<int>(P.LayerClip[L]);
		}
		O.LowPassHz = UnityLowPassHz(P, LoadS, Throttle);

		// the procedural layers
		const float Speed01 = UnClamp01(Kmh / 80.f);
		O.Roar = P.RoadRoar * Speed01 * (In.bRoughSurface ? 1.4f : 1.f) * UnitySfx;
		O.Wind = P.Wind * Speed01 * Speed01 * UnitySfx;
		O.Turbo = P.TurboWhistle * Boost * Boost * Run * UnityEngineVol;
		O.TurboPitch = 0.5f + Boost;
		O.Jake = In.bEngineBrake && In.bRunning ? P.ExhaustBrake * UnClamp01(Rpm / 1800.f) * UnityEngineVol : 0.f;   // the lever at its top step (level 3 / 3)
		if (PrevBoost > 0.6f && Throttle < 0.1f && In.bHasTurbo) { ++O.PuffCount; O.PuffGain = 0.25f * UnitySfx; }
		PrevBoost = Throttle < 0.1f ? 0.f : Boost;

		// one-shots: the gear change (every one, neutral and reverse too) and the air puff of a shift between forward gears, the release hiss, the horn; the beeper in reverse
		if (In.bShift) { ++O.ShiftCount; O.ShiftGain = 0.7f * UnitySfx; }
		if (In.bShift && In.ShiftFrom > 0 && In.ShiftTo > 0) { ++O.PuffCount; O.PuffGain = std::max(O.PuffGain, 0.35f * UnitySfx); }
		if (In.bBrakeReleased) ++O.ReleaseCount;
		if (In.bHorn) ++O.HornCount;
		O.BeeperGain = In.Gear < 0 ? 0.5f * UnitySfx : 0.f;
		return O;
	}

	bool UnityRecordings::Usable() const
	{
		for (UnityClip C : { UnityClip::Idle, UnityClip::Mid, UnityClip::Run, UnityClip::Load, UnityClip::Starter }) if (!Clip[static_cast<int>(C)].Usable()) return false;
		return true;
	}

	const char* UnityRecordingFile(UnityClip C)
	{
		const int I = static_cast<int>(C);
		return I >= 0 && I < static_cast<int>(UnityClip::Count) ? UnClipFiles[I] : "";
	}

	bool LoadUnityRecordings(const std::string& UnityDir, std::shared_ptr<UnityRecordings>& Out, std::string& Why)
	{
		Out.reset();
		auto R = std::make_shared<UnityRecordings>();
		Why.clear();
		for (int I = 0; I < static_cast<int>(UnityClip::Count); ++I)
		{
			std::vector<float> Pcm;
			int Rate = 0;
			if (ReadWavMono(UnityDir + "/" + UnClipFiles[I], Pcm, Rate) && Rate >= 8000 && Rate <= 192000 && Pcm.size() > 16 && std::all_of(Pcm.begin(), Pcm.end(), [](float V) { return std::isfinite(V); }))
			{
				R->Clip[I].Mono = std::move(Pcm);
				R->Clip[I].SampleRate = static_cast<float>(Rate);
			}
			else Why += std::string(Why.empty() ? "" : ", ") + UnClipFiles[I] + " missing or not 16-bit PCM";
		}
		if (!R->Usable()) return false;
		Out = std::move(R);
		return true;
	}

	UnityVoice::UnityVoice(std::shared_ptr<const UnityRecordings> InRec, float SampleRate, uint32_t Seed)
		: Rec(std::move(InRec)), Fs(std::isfinite(SampleRate) ? std::clamp(SampleRate, 8000.f, 192000.f) : 48000.f), Rng(Seed ? Seed : 1u)
	{
		for (int L = 0; L < UnityMaxLayers; ++L) Layers[L].Clip = -1;
		Starter.Clip = static_cast<int>(UnityClip::Starter);
		Beeper.Clip = static_cast<int>(UnityClip::Beeper);
	}

	void UnityVoice::StartShot(Shot& S, UnityClip C, float Gain, double From)
	{
		const UnityClipData& D = Rec->Clip[static_cast<int>(C)];
		if (!D.Usable()) return;
		S.Clip = static_cast<int>(C);
		S.Pos = std::clamp(From * D.SampleRate, 0.0, std::max(0.0, static_cast<double>(D.Mono.size()) - 0.1 * D.SampleRate));
		S.Gain = Gain;
	}

	void UnityVoice::Begin(const UnityParams& Q, int Frames)
	{
		if (!Usable()) return;
		const float N = static_cast<float>(std::max(1, Frames));
		auto Gain = [](float V) { return std::isfinite(V) ? std::clamp(V, 0.f, 2.f) : 0.f; };
		for (int L = 0; L < UnityMaxLayers; ++L)
		{
			Loop& Ly = Layers[L];
			const int Clip = std::clamp(Q.LayerClip[L], 0, static_cast<int>(UnityClip::Load));
			if (Ly.Clip != Clip)
			{
				// a new clip starts somewhere in its first 90 % (TruckAudio: engine[i].time = Random.Range(0, length x 0.9)): two trucks never phase
				Ly.Clip = Clip;
				Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
				Ly.Pos = static_cast<double>(Rng % 1000u) / 1000.0 * 0.9 * static_cast<double>(Rec->Clip[Clip].Mono.size());
			}
			Ly.Inc = (Gain(Q.LayerGain[L]) - Ly.Gain) / N;
			Ly.Pitch = std::isfinite(Q.LayerPitch[L]) ? std::clamp(Q.LayerPitch[L], 0.25f, 4.f) : 1.f;
		}
		const float StarterT = Gain(Q.StarterGain);
		if (Starter.Gain <= 0.f && StarterT > 0.f) Starter.Pos = 0.0;      // the crank plays the loop from its start
		Starter.Inc = (StarterT - Starter.Gain) / N;
		Beeper.Inc = (Gain(Q.BeeperGain) - Beeper.Gain) / N;
		// the low-pass of the layers (a state-variable filter, Q 1)
		const float Fc = std::clamp(std::isfinite(Q.LowPassHz) ? Q.LowPassHz : 4500.f, 50.f, 0.45f * Fs);
		LpG = std::tan(UnPi * Fc / Fs); LpK = 1.f;
		LpA1 = 1.f / (1.f + LpG * (LpG + LpK)); LpA2 = LpG * LpA1; LpA3 = LpG * LpA2;
		// one-shots whose counters moved (the first block only takes the counters as they are)
		if (!bCountersSeen) { bCountersSeen = true; SeenCatch = Q.CatchCount; SeenStop = Q.StopCount; SeenPuff = Q.PuffCount; SeenRelease = Q.ReleaseCount; SeenHorn = Q.HornCount; SeenShift = Q.ShiftCount; }
		if (Q.CatchCount != SeenCatch) { SeenCatch = Q.CatchCount; StartShot(Catch, UnityClip::Start, UnitySfx, std::isfinite(Q.CatchSeconds) ? Q.CatchSeconds : 0.0); }
		if (Q.StopCount != SeenStop) { SeenStop = Q.StopCount; StartShot(Stop, UnityClip::Stop, 0.8f * UnitySfx); Catch.Clip = -1; }
		if (Q.PuffCount != SeenPuff) { SeenPuff = Q.PuffCount; StartShot(Puff, UnityClip::Puff, Gain(Q.PuffGain)); }
		if (Q.ReleaseCount != SeenRelease) { SeenRelease = Q.ReleaseCount; StartShot(Release, UnityClip::Release, 0.55f * UnitySfx); }
		if (Q.HornCount != SeenHorn) { SeenHorn = Q.HornCount; StartShot(Horn, UnityClip::Horn, UnitySfx); }
		if (Q.ShiftCount != SeenShift) { SeenShift = Q.ShiftCount; StartShot(Shift, UnityClip::Shift, Gain(Q.ShiftGain)); }
	}

	float UnityVoice::Read(const UnityClipData& C, double& Pos, double Step, bool bLoop, bool& bEnded) const
	{
		bEnded = false;
		const double Len = static_cast<double>(C.Mono.size());
		if (Pos >= Len)
		{
			if (!bLoop) { bEnded = true; return 0.f; }
			Pos = std::fmod(Pos, Len);
		}
		const size_t I0 = static_cast<size_t>(Pos);
		const size_t I1 = I0 + 1 < C.Mono.size() ? I0 + 1 : (bLoop ? 0 : I0);
		const float Fr = static_cast<float>(Pos - static_cast<double>(I0));
		const float X = C.Mono[I0] + (C.Mono[I1] - C.Mono[I0]) * Fr;
		Pos += Step;
		return X;
	}

	void UnityVoice::Next(float& Engine, float& Fx)
	{
		Engine = 0.f; Fx = 0.f;
		if (!Usable()) return;
		bool bEnded = false;
		float Layer = 0.f;
		for (Loop& Ly : Layers)
		{
			if (Ly.Clip < 0) continue;
			const UnityClipData& C = Rec->Clip[Ly.Clip];
			const double Step = static_cast<double>(Ly.Pitch) * C.SampleRate / Fs;
			Ly.Gain = std::max(0.f, Ly.Gain + Ly.Inc);
			if (Ly.Gain > 1e-6f) Layer += Read(C, Ly.Pos, Step, true, bEnded) * Ly.Gain;
			else { Ly.Pos += Step; if (Ly.Pos >= static_cast<double>(C.Mono.size())) Ly.Pos = std::fmod(Ly.Pos, static_cast<double>(C.Mono.size())); }      // a silent AudioSource plays on
		}
		// the layers' low-pass (AudioLowPassFilter on each source: one filter on their sum is the same, it is linear)
		const float V3 = Layer - LpIc2;
		const float V1 = LpA1 * LpIc1 + LpA2 * V3;
		const float V2 = LpIc2 + LpA2 * LpIc1 + LpA3 * V3;
		LpIc1 = 2.f * V1 - LpIc1; LpIc2 = 2.f * V2 - LpIc2;
		if (!std::isfinite(LpIc1) || !std::isfinite(LpIc2)) { LpIc1 = LpIc2 = 0.f; }
		Engine = std::isfinite(V2) ? V2 : 0.f;
		Starter.Gain = std::max(0.f, Starter.Gain + Starter.Inc);
		if (Starter.Gain > 1e-6f) { const UnityClipData& C = Rec->Clip[Starter.Clip]; Engine += Read(C, Starter.Pos, C.SampleRate / Fs, true, bEnded) * Starter.Gain; }
		for (Shot* S : { &Catch, &Stop })
			if (S->Clip >= 0) { const UnityClipData& C = Rec->Clip[S->Clip]; Engine += Read(C, S->Pos, C.SampleRate / Fs, false, bEnded) * S->Gain; if (bEnded) S->Clip = -1; }
		for (Shot* S : { &Puff, &Release, &Horn, &Shift })
			if (S->Clip >= 0) { const UnityClipData& C = Rec->Clip[S->Clip]; Fx += Read(C, S->Pos, C.SampleRate / Fs, false, bEnded) * S->Gain; if (bEnded) S->Clip = -1; }
		Beeper.Gain = std::max(0.f, Beeper.Gain + Beeper.Inc);
		if (Beeper.Gain > 1e-6f && Rec->Clip[Beeper.Clip].Usable()) { const UnityClipData& C = Rec->Clip[Beeper.Clip]; Fx += Read(C, Beeper.Pos, C.SampleRate / Fs, true, bEnded) * Beeper.Gain; }
		else if (Beeper.Gain <= 1e-6f) Beeper.Pos = 0.0;
	}

	UnityNoise::UnityNoise(float SampleRate, int Cylinders) : Fs(std::isfinite(SampleRate) ? std::clamp(SampleRate, 8000.f, 192000.f) : 48000.f), Cyl(std::clamp(Cylinders, 1, 16))
	{
		Begin(UnityParams(), 650.f);
	}

	void UnityNoise::Begin(const UnityParams& Q, float Rpm)
	{
		auto Lv = [](float V) { return std::isfinite(V) ? std::clamp(V, 0.f, 2.f) : 0.f; };
		Roar = Lv(Q.Roar); Wind = Lv(Q.Wind); Turbo = Lv(Q.Turbo); Jake = Lv(Q.Jake);
		const float Dt = 1.f / Fs;
		FireHz = std::max(5.f, UnFin(Rpm, 0.f) / 60.f * static_cast<float>(Cyl) * 0.5f);
		TurboHz = 2200.f * std::clamp(UnFin(Q.TurboPitch, 1.f), 0.1f, 3.f);
		ARoar = 1.f - std::exp(-2.f * UnPi * 260.f * Dt);
		AWind1 = 1.f - std::exp(-2.f * UnPi * 1400.f * Dt);
		AWind2 = 1.f - std::exp(-2.f * UnPi * 350.f * Dt);
		AJake = 1.f - std::exp(-2.f * UnPi * 1600.f * Dt);
		BurstDecay = std::exp(-Dt / 0.006f);
		Ts = 1.f - std::exp(-Dt / 0.05f);
	}

	float UnityNoise::Next()
	{
		// ProceduralTruckNoise.OnAudioFilterRead, one sample
		const float Dt = 1.f / Fs;
		RoarS += (Roar - RoarS) * Ts; WindS += (Wind - WindS) * Ts; TurboS += (Turbo - TurboS) * Ts; JakeS += (Jake - JakeS) * Ts;
		Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5;
		const float W = static_cast<float>(Seed & 0xFFFFFFu) / static_cast<float>(0x7FFFFF) - 1.f;
		Brown = std::clamp(Brown + W * 0.02f, -1.f, 1.f) * 0.999f;
		RoarLp += (Brown - RoarLp) * ARoar;
		float S = RoarLp * 2.2f * RoarS;
		WindBp1 += (W - WindBp1) * AWind1; WindBp2 += (WindBp1 - WindBp2) * AWind2;
		S += (WindBp1 - WindBp2) * 0.9f * WindS;
		TurboPhase += TurboHz * (1.f + 0.004f * std::sin(TurboPhase * 0.0007f)) * Dt;
		if (TurboPhase > 1.f) TurboPhase -= 1.f;
		S += std::sin(TurboPhase * UnPi * 2.f) * 0.05f * TurboS;
		FirePhase += FireHz * Dt;
		if (FirePhase >= 1.f) { FirePhase -= 1.f; Burst = 1.f; }
		Burst *= BurstDecay;
		const float J = (W * 0.7f + 0.6f) * Burst;
		JakeLp += (J - JakeLp) * AJake;
		S += std::clamp(JakeLp * 3.f, -1.f, 1.f) * 0.6f * JakeS;
		if (JakeS < 1e-6f && TurboS < 1e-6f && RoarS < 1e-6f && WindS < 1e-6f) JakeLp *= 0.f;      // no denormals in silence
		return std::isfinite(S) ? S : 0.f;
	}
}
