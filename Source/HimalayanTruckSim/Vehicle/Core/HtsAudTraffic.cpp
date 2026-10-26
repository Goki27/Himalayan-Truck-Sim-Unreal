#include "Vehicle/Core/HtsAudTraffic.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudLogic.h"

namespace HtsAud
{
	namespace
	{
		constexpr double ReplaceRatio = 1.4;      // a new car takes an occupied voice only when it is this much louder (about 3 dB): no flapping between two cars at the same level
		constexpr double RefM = 8.0;              // full level within this distance

		bool FiniteV(const double* V) { return std::isfinite(V[0]) && std::isfinite(V[1]) && std::isfinite(V[2]); }
		double Fv(double V) { return std::isfinite(V) ? V : 0.0; }
		TrafficKind KindOf(TrafficKind K) { const int I = static_cast<int>(K); return I >= 0 && I < static_cast<int>(TrafficKind::Count) ? K : TrafficKind::Car; }

		/** How loud a kind of vehicle is at full throttle, relative to a heavy truck. */
		double KindLevel(TrafficKind K)
		{
			switch (KindOf(K))
			{
			case TrafficKind::Truck: return 1.0;
			case TrafficKind::Bus: return 0.9;
			case TrafficKind::Bike: return 0.6;
			default: return 0.5;
			}
		}

		/** An rpm for a vehicle that has no engine model: idle at a stop, then a sawtooth through the gears (a gear every 22 km/h), between a third and nine tenths of the range. */
		double RpmFromSpeed(const EngineProfile& P, double SpeedMs)
		{
			const double Kmh = std::fabs(SpeedMs) * 3.6;
			if (Kmh < 3.0) return P.IdleRpm;
			const double Frac = std::fmod(Kmh, 22.0) / 22.0;
			return P.IdleRpm + (P.GovernorRpm - P.IdleRpm) * (0.3 + 0.6 * Frac);
		}
	}

	EngineProfile TrafficProfile(TrafficKind Kind)
	{
		EngineProfile P;
		switch (KindOf(Kind))
		{
		case TrafficKind::Truck: P = MakeHeavy6(); P.Seed ^= 0x7A11u; break;
		case TrafficKind::Bus: P = MakeHeavy6(); P.Seed ^= 0xB055u; P.ExhaustFormantHz[0] = 95.0; P.CabBoomHz = 60.0; break;
		case TrafficKind::Bike:
			P.Cylinders = 1; P.IdleRpm = 1300.0; P.GovernorRpm = 8000.0; P.Clatter = 0.05; P.ClatterHz = 4000.0; P.bTurbo = false;
			P.ExhaustFormantHz[0] = 160.0; P.ExhaustFormantHz[1] = 420.0; P.ExhaustFormantHz[2] = 900.0; P.Seed = 0xB1CEu; break;
		default:
			// a small car (a petrol four, little knock, short pipe)
			P = MakeMedium4(); P.IdleRpm = 800.0; P.GovernorRpm = 5500.0; P.Clatter = 0.1; P.bTurbo = false;
			P.ExhaustFormantHz[0] = 140.0; P.ExhaustFormantHz[1] = 330.0; P.ExhaustFormantHz[2] = 700.0; P.Seed = 0xCA55u; break;
		}
		return P;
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
		const double Thr = std::isfinite(C.Throttle) ? std::clamp(C.Throttle, 0.0, 1.0) : 0.3;
		return KindLevel(C.Kind) * (0.5 + 0.5 * Thr) * DistanceGain(D, RefM, MaxM);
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
			const int64_t Id = Cars[A.second].Id;
			bool bHas = false;
			for (const TrafficVoice& V : Slots) bHas = bHas || V.CarId == Id;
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
			Slots[Target] = TrafficVoice();
			Slots[Target].CarId = Id;
			Slots[Target].bNew = true;
			SlotScore[Target] = A.first;
		}

		// each voice's numbers
		for (size_t S = 0; S < Slots.size(); ++S)
		{
			TrafficVoice& V = Slots[S];
			if (V.CarId < 0) continue;
			const TrafficCar& C = Cars[Find(V.CarId)->second];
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
			V.Kind = KindOf(C.Kind);
			const EngineProfile P = TrafficProfile(V.Kind);
			const double Speed = std::sqrt(Fv(C.Vel[0]) * Fv(C.Vel[0]) + Fv(C.Vel[1]) * Fv(C.Vel[1]) + Fv(C.Vel[2]) * Fv(C.Vel[2]));
			const double Rpm = (std::isfinite(C.Rpm) && C.Rpm > 0.0) ? std::min(C.Rpm, P.GovernorRpm * 1.1) : RpmFromSpeed(P, Speed);
			const double Thr = std::isfinite(C.Throttle) ? std::clamp(C.Throttle, 0.0, 1.0) : 0.3;
			SynthParams& Q = V.Params;
			Q = SynthParams();
			Q.Rpm = static_cast<float>(Rpm);
			Q.Fire = 1.f; Q.Fuel = static_cast<float>(0.15 + 0.85 * Thr);
			Q.EngineGain = 0.7f;
			Q.Boost = P.bTurbo ? static_cast<float>(0.6 * Thr) : 0.f;
			Q.DistanceGain = V.Gain;
			Q.AirLowpassHz = V.LowpassHz;
			Q.Master = 1.f;
		}
	}
}
