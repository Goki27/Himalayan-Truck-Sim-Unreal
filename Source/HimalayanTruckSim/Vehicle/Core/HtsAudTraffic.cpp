#include "Vehicle/Core/HtsAudTraffic.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudLogic.h"
#include "Vehicle/Core/HtsAudProfiles.h"

namespace HtsAud
{
	namespace
	{
		constexpr double ReplaceRatio = 1.4;      // a new car takes an occupied voice only when it is this much louder (about 3 dB): no flapping between two cars at the same level
		constexpr double RefM = 8.0;              // full level within this distance

		bool FiniteV(const double* V) { return std::isfinite(V[0]) && std::isfinite(V[1]) && std::isfinite(V[2]); }
		double Fv(double V) { return std::isfinite(V) ? V : 0.0; }
		TrafficKind KindOf(TrafficKind K) { const int I = static_cast<int>(K); return I >= 0 && I < static_cast<int>(TrafficKind::Count) ? K : TrafficKind::Car; }

		/** How loud a car passes at full throttle, relative to a heavy truck: its profile's level, else its kind's. */
		double LevelOf(const TrafficCar& C)
		{
			if (C.Profile) return std::isfinite(C.Profile->Level) ? std::clamp(C.Profile->Level, 0.01, 1.5) : 1.0;
			switch (KindOf(C.Kind))
			{
			case TrafficKind::Truck: return 1.0;
			case TrafficKind::Bus: return 0.9;
			case TrafficKind::Bike: return 0.6;
			default: return 0.5;
			}
		}

		double Speed3(const double* V) { return std::sqrt(Fv(V[0]) * Fv(V[0]) + Fv(V[1]) * Fv(V[1]) + Fv(V[2]) * Fv(V[2])); }

		float TrRand01(uint32_t& S) { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return static_cast<float>(S >> 8) * (1.f / 16777216.f); }
	}

	EngineProfile TrafficProfile(TrafficKind Kind)
	{
		EngineProfile P;
		switch (KindOf(Kind))
		{
		case TrafficKind::Truck: P = MakeHeavy6(); P.Seed ^= 0x7A11u; P.TopSpeedKmh = 80.0; P.RatioSpread = 10.0; break;
		case TrafficKind::Bus: P = MakeHeavy6(); P.Seed ^= 0xB055u; P.ExhaustFormantHz[0] = 95.0; P.CabBoomHz = 60.0; P.Level = 0.9; P.TopSpeedKmh = 80.0; P.TopGear = 6; P.DirectGear = 5; break;
		case TrafficKind::Bike:
			P.Cylinders = 1; P.IdleRpm = 1300.0; P.GovernorRpm = 8000.0; P.Clatter = 0.05; P.ClatterHz = 4000.0; P.bTurbo = false; P.bAirBrakes = false;
			P.ExhaustFormantHz[0] = 160.0; P.ExhaustFormantHz[1] = 420.0; P.ExhaustFormantHz[2] = 900.0; P.Seed = 0xB1CEu;
			P.Level = 0.6; P.TopGear = 5; P.TopSpeedKmh = 110.0; P.RatioSpread = 2.8; P.TyreNoise = 0.3; break;
		default:
			// a small car (a petrol four, little knock, short pipe)
			P = MakeMedium4(); P.IdleRpm = 800.0; P.GovernorRpm = 5500.0; P.Clatter = 0.1; P.bTurbo = false; P.bAirBrakes = false;
			P.ExhaustFormantHz[0] = 140.0; P.ExhaustFormantHz[1] = 330.0; P.ExhaustFormantHz[2] = 700.0; P.Seed = 0xCA55u;
			P.Level = 0.5; P.TopGear = 5; P.TopSpeedKmh = 150.0; P.RatioSpread = 3.6; P.TyreNoise = 0.6; break;
		}
		return P;
	}

	double GearTopSpeed(const EngineProfile& P, int Gear)
	{
		const int N = std::max(1, P.TopGear);
		const int G = std::clamp(Gear, 1, N);
		const double Vtop = P.TopSpeedKmh / 3.6;
		return N <= 1 ? Vtop : Vtop * std::pow(P.RatioSpread, -static_cast<double>(N - G) / (N - 1));
	}

	TrafficVoicePool::TrafficVoicePool(int MaxVoices, double InMaxDistanceM) : MaxDistanceM(std::isfinite(InMaxDistanceM) ? std::max(1.0, InMaxDistanceM) : 180.0)
	{
		Slots.resize(static_cast<size_t>(std::clamp(MaxVoices, 0, 64)));
		SlotScore.assign(Slots.size(), 0.0);
	}

	double TrafficVoicePool::Score(const TrafficCar& C, const TrafficListener& L, double MaxM)
	{
		if (!FiniteV(C.Pos)) return 0.0;
		const double Dx = C.Pos[0] - Fv(L.Pos[0]), Dy = C.Pos[1] - Fv(L.Pos[1]), Dz = C.Pos[2] - Fv(L.Pos[2]);
		const double D = std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
		const double Thr = std::isfinite(C.Throttle) && C.Throttle >= 0.0 ? std::min(C.Throttle, 1.0) : 0.4;
		return LevelOf(C) * (0.5 + 0.5 * Thr) * DistanceGain(D, RefM, MaxM);
	}

	int TrafficVoicePool::ActiveVoices() const
	{
		int N = 0;
		for (const TrafficVoice& V : Slots) N += V.CarId >= 0;
		return N;
	}

	void TrafficVoicePool::Update(const std::vector<TrafficCar>& Cars, const TrafficListener& L, double Dt)
	{
		const double Step = (std::isfinite(Dt) && Dt > 0.0) ? std::min(Dt, 0.25) : 0.0;
		for (TrafficVoice& V : Slots) V.bNew = false;
		if (Slots.empty()) return;

		// the audible cars and their scores
		std::vector<std::pair<double, size_t>> Audible;
		Audible.reserve(Cars.size());
		for (size_t I = 0; I < Cars.size(); ++I)
		{
			const double S = Score(Cars[I], L, MaxDistanceM);
			if (S > 0.0 && Cars[I].Id >= 0) Audible.emplace_back(S, I);
		}
		auto Find = [&](int64_t Id) -> const std::pair<double, size_t>* { for (const auto& A : Audible) if (Cars[A.second].Id == Id) return &A; return nullptr; };

		// a voice whose car left or fell silent is free; the others keep their car
		for (size_t S = 0; S < Slots.size(); ++S)
		{
			const auto* A = Slots[S].CarId >= 0 ? Find(Slots[S].CarId) : nullptr;
			if (!A) { Slots[S] = TrafficVoice(); SlotScore[S] = 0.0; }
			else SlotScore[S] = A->first;
		}
		// the loudest cars without a voice take a free one, or the weakest voice when clearly louder
		std::sort(Audible.begin(), Audible.end(), [](const auto& A, const auto& B) { return A.first > B.first; });
		for (const auto& A : Audible)
		{
			const TrafficCar& C = Cars[A.second];
			bool bHas = false;
			for (const TrafficVoice& V : Slots) bHas = bHas || V.CarId == C.Id;
			if (bHas) continue;
			size_t Target = Slots.size();
			for (size_t S = 0; S < Slots.size(); ++S) if (Slots[S].CarId < 0) { Target = S; break; }
			if (Target == Slots.size())
			{
				size_t Weakest = 0;
				for (size_t S = 1; S < Slots.size(); ++S) if (SlotScore[S] < SlotScore[Weakest]) Weakest = S;
				if (A.first <= ReplaceRatio * SlotScore[Weakest]) break;      // sorted: nobody after this one is louder
				Target = Weakest;
			}
			TrafficVoice& V = Slots[Target];
			V = TrafficVoice();
			V.CarId = C.Id;
			V.bNew = true;
			V.Kind = KindOf(C.Kind);
			V.Profile = Sanitise(C.Profile ? *C.Profile : TrafficProfile(V.Kind));
			const uint64_t Id64 = static_cast<uint64_t>(C.Id);
			const uint32_t Mix = static_cast<uint32_t>(Id64 * 2654435761ull) ^ static_cast<uint32_t>(Id64 >> 32);
			V.Profile.Seed ^= Mix ? Mix : 0x9E3779B9u;             // two cars of one model: two personalities
			V.Rng = V.Profile.Seed ? V.Profile.Seed : 1u;
			// the gear it is most likely in at its speed, and its speed as the last one (no puff, no acceleration on arrival)
			const double Speed = std::min(Speed3(C.Vel), 120.0);
			V.SpeedPrev = Speed;
			V.bMoving = Speed > 1.5;
			V.Gear = 1;
			while (V.Gear < V.Profile.TopGear && Speed > 0.55 * GearTopSpeed(V.Profile, V.Gear)) ++V.Gear;      // below the lowest upshift point: no settling shift on arrival
			SlotScore[Target] = A.first;
		}

		// each voice's numbers
		for (size_t S = 0; S < Slots.size(); ++S)
		{
			TrafficVoice& V = Slots[S];
			if (V.CarId < 0) continue;
			const TrafficCar& C = Cars[Find(V.CarId)->second];
			const EngineProfile& P = V.Profile;
			const double Dx = C.Pos[0] - Fv(L.Pos[0]), Dy = C.Pos[1] - Fv(L.Pos[1]), Dz = C.Pos[2] - Fv(L.Pos[2]);
			const double D = std::max(1e-3, std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz));
			const double Ux = Dx / D, Uy = Dy / D, Uz = Dz / D;                    // listener -> car
			const double ListenerTowards = Fv(L.Vel[0]) * Ux + Fv(L.Vel[1]) * Uy + Fv(L.Vel[2]) * Uz;
			const double SourceTowards = -(Fv(C.Vel[0]) * Ux + Fv(C.Vel[1]) * Uy + Fv(C.Vel[2]) * Uz);
			const double Pitch = DopplerFactor(ListenerTowards, SourceTowards);
			V.Pitch = static_cast<float>(V.bNew || Step <= 0.0 ? Pitch : V.Pitch + (Pitch - V.Pitch) * (1.0 - std::exp(-Step / 0.03)));
			V.Gain = static_cast<float>(SlotScore[S]);
			V.LowpassHz = static_cast<float>(AirLowpassHz(D));
			for (int K = 0; K < 3; ++K) V.Pos[K] = C.Pos[K];

			// how hard it works: the acceleration it shows (or the throttle it was given); off the pedal when it slows
			const double Speed = std::min(Speed3(C.Vel), 120.0);
			if (Step > 0.0)
			{
				const double A = std::clamp((Speed - V.SpeedPrev) / Step, -15.0, 15.0);
				V.AccelS += (A - V.AccelS) * (1.0 - std::exp(-Step / 0.4));
			}
			const double Vtop = P.TopSpeedKmh / 3.6;
			double Thr;
			if (std::isfinite(C.Throttle) && C.Throttle >= 0.0) Thr = std::min(C.Throttle, 1.0);
			else Thr = V.AccelS < -0.4 ? 0.0 : std::clamp(0.18 + 0.4 * V.AccelS + 0.25 * Speed / Vtop, 0.0, 1.0);

			// the gearbox: up when the rpm passes a point that rises with the pedal, down when it falls low; a shift takes its time (the load dips)
			const double ShiftS = 0.25 + 0.04 * P.TopGear;
			if (V.ShiftT > 0.0) V.ShiftT = std::max(0.0, V.ShiftT - Step);
			auto RpmIn = [&](int G) { return P.GovernorRpm * Speed / GearTopSpeed(P, G); };
			const double Up = P.GovernorRpm * (0.55 + 0.3 * Thr), Down = std::max(1.2 * P.IdleRpm, 0.32 * P.GovernorRpm);
			if (V.ShiftT <= 0.0 && Step > 0.0 && !P.bCvt)
			{
				if (V.Gear < P.TopGear && Speed > 0.5 && RpmIn(V.Gear) > Up && Thr > 0.0) { ++V.Gear; V.ShiftT = ShiftS; }
				else if (V.Gear > 1 && RpmIn(V.Gear) < Down) { --V.Gear; V.ShiftT = 0.7 * ShiftS; }
			}
			double Rpm;
			if (std::isfinite(C.Rpm) && C.Rpm > 0.0) Rpm = std::min(C.Rpm, P.GovernorRpm * 1.02);
			else if (P.bCvt)
			{
				// the variator: under throttle the engine is held near its power (higher the harder it is pushed) until the top ratio's line takes over; off the throttle the rpm falls to
				// that line (the belt runs on the big pulley); at a stop the centrifugal clutch is out: idle
				const double TopLine = P.GovernorRpm * Speed / Vtop;
				const double Hold = Speed > 0.5 && Thr > 0.0 ? P.GovernorRpm * (0.55 + 0.3 * Thr) : 0.0;
				Rpm = std::clamp(std::max(TopLine, Hold), P.IdleRpm, P.GovernorRpm);
			}
			else
			{
				Rpm = RpmIn(V.Gear);
				if (V.Gear == 1) Rpm = std::max(Rpm, P.IdleRpm + (0.35 * P.GovernorRpm - P.IdleRpm) * Thr * std::min(1.0, Speed / 0.5));    // the clutch slips off the line
				Rpm = std::clamp(Rpm, P.IdleRpm, P.GovernorRpm);
			}

			// air brakes: the puff of the relay valves when it stops; sometimes the dryer purges a few seconds later (the governor cut the compressor out)
			SynthParams& Q = V.Params;
			if (P.bAirBrakes && Step > 0.0)
			{
				if (Speed > 1.5) { V.bMoving = true; V.MoveT += Step; }
				if (V.bMoving && Speed < 0.3)
				{
					// a stop after real driving (2 s or more) puffs; a creep in a jam (0, 2, 0 m/s ...) does not puff every time (break test, 2026-10-27: 299 hisses a minute)
					V.bMoving = false;
					if (V.MoveT >= 2.0)
					{
						++Q.AirHissCount; Q.AirHissGain = 0.55f; Q.AirHissSeconds = 0.4f;
						V.StopT = 0.0;
						V.PurgeAt = TrRand01(V.Rng) < 0.35f ? 3.0 + 7.0 * TrRand01(V.Rng) : -1.0;
					}
					V.MoveT = 0.0;
				}
				if (!V.bMoving)
				{
					V.StopT += Step;
					if (V.PurgeAt > 0.0 && V.StopT >= V.PurgeAt) { ++Q.AirHissCount; Q.AirHissGain = 0.65f; Q.AirHissSeconds = 1.0f; V.PurgeAt = -1.0; }
				}
			}
			V.SpeedPrev = Speed;

			Q.Rpm = static_cast<float>(Rpm);
			const bool bShifting = V.ShiftT > 0.0;
			Q.Fire = (Thr > 0.02 || Speed < 0.5 || bShifting) ? 1.f : 0.f;
			Q.Fuel = static_cast<float>(bShifting ? 0.05 : (Speed < 0.5 && Thr < 0.25 ? 0.15 : 0.1 + 0.9 * Thr));
			Q.EngineGain = 0.7f;
			Q.Boost = P.bTurbo ? static_cast<float>(0.6 * Thr) : 0.f;
			// a CVT's belt and variator whine under load, at the profile's order of the engine speed
			Q.GearWhineHz = P.bCvt ? static_cast<float>(P.GearTeeth * Rpm / 60.0) : 0.f;
			Q.GearWhineGain = P.bCvt && Speed > 0.5 ? static_cast<float>(0.15 + 0.5 * Thr) : 0.f;
			// the tyres: about 10 dB per doubling of speed (amplitude ~ v^1.66), the profile's tyre level
			Q.Tyre[0] = static_cast<float>(std::min(1.5, P.TyreNoise * 0.5 * std::pow(Speed / 25.0, 1.66)));
			Q.TyreHz = static_cast<float>(250.0 + 18.0 * Speed);
			Q.DistanceGain = V.Gain;
			Q.AirLowpassHz = V.LowpassHz;
			Q.Master = 1.f;
		}
	}
}
