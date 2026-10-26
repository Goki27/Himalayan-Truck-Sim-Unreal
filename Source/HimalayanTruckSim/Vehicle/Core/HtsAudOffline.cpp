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
