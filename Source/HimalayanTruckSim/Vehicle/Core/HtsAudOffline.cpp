#include "Vehicle/Core/HtsAudOffline.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudSynth.h"

namespace HtsAud
{
	std::vector<float> RenderSweep(const EngineProfile& P, double Seconds, float SampleRate, float Fuel)
	{
		VehicleSynth S(P, SampleRate);
		const int Chunk = 480;
		const int Chunks = static_cast<int>(std::max(0.0, Seconds) * SampleRate / Chunk);
		std::vector<float> Out(static_cast<size_t>(Chunks) * Chunk * 2);
		for (int C = 0; C < Chunks; ++C)
		{
			const double T = std::min(1.0, C * static_cast<double>(Chunk) / SampleRate / std::max(1e-6, Seconds));
			SynthParams Q;
			Q.Rpm = static_cast<float>(P.IdleRpm + (P.GovernorRpm - P.IdleRpm) * T);
			Q.Fuel = Fuel; Q.Fire = 1.f; Q.EngineGain = 0.8f; Q.Master = 1.f; Q.DistanceGain = 1.f;
			S.Render(Out.data() + static_cast<size_t>(C) * Chunk * 2, Chunk, Q);
		}
		return Out;
	}

	std::vector<float> RenderHold(const EngineProfile& P, double Rpm, double Load, double Seconds, float SampleRate, int View)
	{
		VehicleAudioLogic L(P);
		VehicleSynth S(P, SampleRate);
		L.Hold(Rpm, Load);
		const int PerFrame = static_cast<int>(SampleRate / 60.f);
		const int Frames = static_cast<int>(std::max(0.0, Seconds) * 60.0);
		std::vector<float> Out(static_cast<size_t>(Frames) * PerFrame * 2);
		AudioIn In;
		In.View = View;
		In.bParkingBrake = false;
		for (int F = 0; F < Frames; ++F) S.Render(Out.data() + static_cast<size_t>(F) * PerFrame * 2, PerFrame, L.Update(In, 1.0 / 60.0).Synth);
		return Out;
	}

	std::vector<float> RenderDrive(const EngineProfile& P, float SampleRate)
	{
		VehicleAudioLogic L(P);
		VehicleSynth S(P, SampleRate);
		const int PerFrame = static_cast<int>(SampleRate / 60.f);
		std::vector<float> Out;
		Out.reserve(static_cast<size_t>(60 * 46) * PerFrame * 2);
		std::vector<float> Buf(static_cast<size_t>(PerFrame) * 2);
		double Rpm = 0.0, Speed = 0.0;
		int Gear = 0;
		for (int F = 0; F < 60 * 46; ++F)
		{
			const double T = F / 60.0;
			AudioIn In;
			In.NumWheels = 6;
			for (int W = 0; W < 6; ++W) { In.Wheels[W].bContact = true; In.Wheels[W].Sound = (T > 28.0 && T < 33.0) ? TyreSound::Gravel : TyreSound::Asphalt; }
			In.bIgnition = T > 1.0 && T < 44.0;
			In.bStarter = T > 1.0 && T < 2.4;
			In.bParkingBrake = T < 4.0 || T > 43.0;
			double Target = 0.0, Thr = 0.0;
			if (In.bStarter) Target = T < 2.0 ? 170.0 : 650.0;            // cranking, then it catches
			else if (In.bIgnition) Target = P.IdleRpm;
			if (T > 5.0 && T < 26.0)                                       // pulling away through the gears, every 3.5 s an upshift
			{
				Thr = 1.0; Gear = 1 + static_cast<int>((T - 5.0) / 3.5);
				const double In01 = std::fmod(T - 5.0, 3.5) / 3.5;
				Target = P.IdleRpm + (P.GovernorRpm - P.IdleRpm) * (0.3 + 0.55 * In01);
				Speed = 1.5 * (T - 5.0);
			}
			if (T >= 26.0 && T < 36.0) { Thr = 0.0; In.bEngineBrake = T > 27.0; Target = P.IdleRpm + (P.GovernorRpm - P.IdleRpm) * (0.8 - 0.025 * (T - 26.0)); Speed = std::max(0.0, 31.0 - (T - 26.0)); }
			if (T >= 36.0 && T < 38.0) { Gear = 0; Speed = std::max(0.0, Speed - 0.5); In.Brake = 0.7; Target = P.IdleRpm; }
			if (T >= 38.0 && T < 42.0) { Gear = -1; Thr = 0.2; Speed = -1.0; Target = P.IdleRpm + 200.0; }
			if (T >= 42.0) { Gear = 0; Speed = 0.0; }
			if (!In.bIgnition && !In.bStarter) Target = 0.0;
			Rpm += (Target - Rpm) * 0.2;
			In.Rpm = Rpm; In.Throttle = Thr; In.Gear = Gear; In.SpeedMs = Speed; In.CargoFraction = 0.6;
			In.View = (T > 20.0 && T < 30.0) ? 1 : 2;
			In.AccelZ = (T > 28.0 && T < 33.0) ? ((F % 6 < 3) ? 2.5 : -2.5) : 0.0;
			In.AirBar = 8.0;
			S.Render(Buf.data(), PerFrame, L.Update(In, 1.0 / 60.0).Synth);
			Out.insert(Out.end(), Buf.begin(), Buf.end());
		}
		return Out;
	}
}

namespace HtsAud
{
	namespace
	{
		float OffClean(float V, float Lo, float Hi, float Fallback) { return std::isfinite(V) ? std::clamp(V, Lo, Hi) : Fallback; }

		/** The same peak limiter as the synthesiser's (instant attack, 150 ms release, ceiling 0.9), over a finished stereo mix. */
		void LimitStereo(std::vector<float>& S, float Fs)
		{
			const float Rel = std::exp(-1.f / (0.15f * Fs));
			float Env = 0.f;
			for (size_t I = 0; I + 1 < S.size(); I += 2)
			{
				const float A = std::max(std::fabs(S[I]), std::fabs(S[I + 1]));
				Env = A > Env ? A : Env * Rel + A * (1.f - Rel);
				const float G = Env > 0.9f ? 0.9f / Env : 1.f;
				S[I] = std::clamp(S[I] * G, -1.f, 1.f);
				S[I + 1] = std::clamp(S[I + 1] * G, -1.f, 1.f);
			}
		}
	}

	void SampleVoice::Start(const Recording* R, bool bInLoop, float InGain, float InPitch)
	{
		Rec = R;
		bLoop = bInLoop;
		Pos = 0.0;
		bPlaying = R && R->Usable();
		GainCur = 0.f;                    // from silence: no click
		Lp.Reset();
		Set(InGain, InPitch, LowpassHz);
	}

	void SampleVoice::Set(float InGain, float InPitch, float InLowpassHz)
	{
		Gain = OffClean(InGain, 0.f, 4.f, 0.f);
		Pitch = OffClean(InPitch, 0.05f, 8.f, 1.f);
		SetLowpass(InLowpassHz);
	}

	void SampleVoice::MixInto(float* Stereo, int Frames, float SampleRate)
	{
		if (!Stereo || Frames <= 0 || !(SampleRate > 0.f) || !std::isfinite(SampleRate) || !bPlaying || !Rec || !Rec->Usable()) return;
		const bool bFilter = LowpassHz < 19000.f;
		if (bFilter) Lp.Set(LowpassHz, 0.707f, SampleRate);
		const double Step = static_cast<double>(Pitch) * Rec->SampleRate / SampleRate;
		const double Len = static_cast<double>(Rec->Mono.size());
		const int RampN = std::min(Frames, std::max(1, static_cast<int>(0.005f * SampleRate)));      // a gain change ramps over 5 ms, whatever the length of the call
		const float GainInc = (Gain - GainCur) / static_cast<float>(RampN);
		for (int I = 0; I < Frames; ++I)
		{
			if (Pos >= Len)
			{
				if (!bLoop) { bPlaying = false; break; }
				Pos = std::fmod(Pos, Len);
			}
			const size_t I0 = static_cast<size_t>(Pos);
			const size_t I1 = I0 + 1 < Rec->Mono.size() ? I0 + 1 : (bLoop ? 0 : I0);
			const float Fr = static_cast<float>(Pos - static_cast<double>(I0));
			float X = Rec->Mono[I0] + (Rec->Mono[I1] - Rec->Mono[I0]) * Fr;
			if (bFilter) X = Lp.Lowpass(X);
			if (I < RampN) GainCur += GainInc;
			Stereo[2 * I] += X * GainCur;
			Stereo[2 * I + 1] += X * GainCur;
			Pos += Step;
		}
		GainCur = Gain;
	}

	std::vector<float> RenderHighlight(const EngineProfile& P, float SampleRate, const OfflineRecordings* Rec)
	{
		const float Fs = (SampleRate > 0.f && std::isfinite(SampleRate)) ? SampleRate : 48000.f;
		VehicleAudioLogic L(P);
		VehicleSynth S(P, Fs);
		const int PerFrame = static_cast<int>(Fs / 60.f);
		const int Frames = 60 * 60;
		std::vector<float> Out(static_cast<size_t>(Frames) * PerFrame * 2, 0.f);
		// the sample voices, as the game's component plays them (HtsVehicleAudio.cpp)
		SampleVoice Loops[4], Starter, Puff, Release, Click, Beeper, Horn;
		if (Rec) for (int K = 0; K < 4; ++K) Loops[K].Start(&Rec->Loop[K], true, 0.f, 1.f);
		const double Span = P.GovernorRpm - P.IdleRpm;
		double Rpm = 0.0, Speed = 0.0, SinceShift = 9.0;
		int Gear = 0;
		bool bHornDone = false;
		for (int F = 0; F < Frames; ++F)
		{
			const double T = F / 60.0;
			AudioIn In;
			In.NumWheels = 10;
			const bool bGravel = T > 38.0 && T < 42.5;
			for (int W = 0; W < 10; ++W) { In.Wheels[W].bContact = true; In.Wheels[W].Sound = bGravel ? TyreSound::Gravel : TyreSound::Asphalt; }
			In.bIgnition = T > 1.0 && T < 57.0;
			In.bStarter = T > 1.0 && T < 3.2;
			In.bParkingBrake = T < 8.0 || T > 55.0;
			In.CargoFraction = 0.7;
			In.AirBar = T < 54.0 ? 8.0 : std::min(8.0, 7.2 + 0.4 * (T - 54.0));       // the compressor fills the tank after the parking: the dryer purges at 56 s
			In.View = 2;
			double Target = 0.0, Thr = 0.0;
			int NewGear = Gear;
			if (In.bStarter) Target = T < 2.6 ? 170.0 : P.IdleRpm + 80.0;               // cranking, then it catches and flares
			else if (In.bIgnition) Target = P.IdleRpm;
			if (T >= 9.0 && T < 22.0)
			{
				// pulling away through four gears outside: every 3.25 s an upshift, the rpm falls by the ratio step and climbs again
				Thr = 1.0;
				NewGear = 1 + std::min(3, static_cast<int>((T - 9.0) / 3.25));
				const double In01 = std::fmod(T - 9.0, 3.25) / 3.25;
				Target = P.IdleRpm + Span * (0.35 + 0.55 * In01);
				Speed = 0.9 * (T - 9.0);
			}
			if (T >= 22.0 && T < 34.0)
			{
				// the cab view, climbing in fifth under full load; the grade pulls the rpm down and at 28 s a downshift to fourth lifts it; rain from 25 s
				In.View = 1;
				Thr = 1.0;
				NewGear = T < 28.0 ? 5 : 4;
				Target = T < 28.0 ? P.IdleRpm + Span * (0.7 - 0.06 * (T - 22.0)) : P.IdleRpm + Span * (0.8 - 0.03 * (T - 28.0));
				Speed = T < 28.0 ? 11.0 - 0.3 * (T - 22.0) : 9.0;
				In.RainMmH = T > 25.0 ? std::min(18.0, 6.0 * (T - 25.0)) : 0.0;
				In.Wetness = T > 25.0 ? std::min(1.0, 0.2 * (T - 25.0)) : 0.0;
			}
			if (T >= 34.0 && T < 45.0)
			{
				// over the top: off the throttle, the exhaust brake down the hill in fourth; the far chase view, then the roadside view; gravel with the load rattling
				In.View = T < 40.0 ? 3 : 5;
				Thr = 0.0;
				In.bEngineBrake = T > 34.6;
				NewGear = 4;
				Target = P.IdleRpm + Span * (0.62 + 0.02 * (T - 34.0));
				Speed = 9.0 + 0.4 * (T - 34.0);
				In.RainMmH = std::max(0.0, 18.0 - 3.0 * (T - 34.0));
				In.Wetness = std::max(0.3, 1.0 - 0.05 * (T - 34.0));
				In.AccelZ = bGravel ? ((F % 5 < 2) ? 3.0 : -2.0) : 0.0;
			}
			if (T >= 45.0 && T < 49.0) { NewGear = 0; In.Brake = T < 48.4 ? 0.75 : 0.0; Speed = std::max(0.0, 13.0 - 4.0 * (T - 45.0)); Target = P.IdleRpm; In.Wetness = 0.3; }
			if (T >= 49.0 && T < 50.0) { NewGear = 0; Speed = 0.0; Target = P.IdleRpm; }
			if (T >= 50.0 && T < 54.5) { NewGear = -1; Thr = 0.2; Speed = -1.0; Target = P.IdleRpm + 150.0; }
			if (T >= 54.5) { NewGear = 0; Speed = 0.0; }
			if (!In.bIgnition && !In.bStarter) Target = 0.0;
			if (NewGear != Gear) SinceShift = 0.0;
			Gear = NewGear;
			SinceShift += 1.0 / 60.0;
			In.bShifting = SinceShift < 0.45 && Gear > 0;                                 // the torque gap: the fuel goes, the note dips
			Rpm += (Target - Rpm) * (In.bShifting ? 0.12 : 0.2);
			In.Rpm = Rpm; In.Throttle = In.bShifting ? 0.0 : Thr; In.Gear = Gear; In.SpeedMs = Speed;
			const AudioOut& O = L.Update(In, 1.0 / 60.0);
			float* Dst = Out.data() + static_cast<size_t>(F) * PerFrame * 2;
			S.Render(Dst, PerFrame, O.Synth);
			if (!Rec) continue;
			// the recordings on top, with the component's gains (HtsVehicleAudio::Update)
			const float Vol = O.SampleGain, Lp = O.SampleLowpassHz;
			for (int K = 0; K < 4; ++K) Loops[K].Set(O.LoopGain[K] * Vol, O.LoopPitch[K], Lp);
			const AudioEvents& E = O.Events;
			if (E.StarterOn) Starter.Start(&Rec->StarterLoop, true, 0.f, 1.f);
			Starter.Set(O.StarterLoopGain * Vol, 1.f, Lp);
			if (O.StarterLoopGain < 0.01f && !E.StarterOn) Starter.Stop();
			if (E.Shift) Click.Start(&Rec->Click, false, static_cast<float>(E.Clunk) * 0.5f * Vol, static_cast<float>(E.ClunkPitch));
			if (E.BrakePuff) Puff.Start(&Rec->Puff, false, static_cast<float>(E.PuffGain) * 0.6f * Vol, 1.f);
			if (E.ParkingOn) Release.Start(&Rec->Release, false, 0.6f * Vol, 1.f);
			if (E.ParkingOff) Release.Start(&Rec->Release, false, 0.3f * Vol, 1.15f);
			if (!bHornDone && T >= 49.3) { Horn.Start(&Rec->Horn, false, 0.9f * Vol, 1.f); bHornDone = true; }
			if (O.BeeperGain > 0.01f && !Beeper.Playing()) Beeper.Start(&Rec->Beeper, true, 0.f, 1.f);
			if (O.BeeperGain <= 0.01f) Beeper.Stop();
			Beeper.Set(O.BeeperGain * Vol, 1.f, Lp);
			for (SampleVoice* V : { &Puff, &Release, &Click, &Horn }) V->SetLowpass(Lp);
			for (SampleVoice* V : { &Loops[0], &Loops[1], &Loops[2], &Loops[3], &Starter, &Puff, &Release, &Click, &Beeper, &Horn }) V->MixInto(Dst, PerFrame, Fs);
		}
		if (Rec) LimitStereo(Out, Fs);
		return Out;
	}
}
