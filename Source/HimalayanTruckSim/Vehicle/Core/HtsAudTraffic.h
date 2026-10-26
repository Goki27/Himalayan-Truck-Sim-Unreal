// The engines of the traffic around the player share a few cheap voices: 24 near cars must not cost 24 full engines. Every frame the pool ranks the cars by how loud they are at the listener
// (distance, size of the engine, how hard it works), gives the loudest MaxVoices a voice, keeps a car on its voice while it stays audible (no flapping between two cars at the same level) and
// computes each voice's gain, pitch (the car's rpm x the doppler shift) and air low-pass. Plain C++, tests in Tests/VehicleCore/Test_AudTraffic.cpp.
#pragma once

#include <cstdint>
#include <vector>

#include "Vehicle/Core/HtsAudTypes.h"

namespace HtsAud
{
	enum class TrafficKind : int32_t { Car = 0, Bike, Bus, Truck, Count };

	struct TrafficCar
	{
		int64_t Id = -1;
		double Pos[3] = {};               // m, world
		double Vel[3] = {};               // m/s, world
		double Rpm = 0.0;                 // 0 = derive from the speed through the profile's gears (the traffic has no engine model)
		double Throttle = -1.0;           // 0..1, or below 0 = derive from the acceleration
		TrafficKind Kind = TrafficKind::Car;
		const EngineProfile* Profile = nullptr;   // the vehicle's engine (engine_sounds.json, owned by the caller); null = TrafficProfile(Kind)
	};

	struct TrafficListener
	{
		double Pos[3] = {};
		double Vel[3] = {};
	};

	struct TrafficVoice
	{
		int64_t CarId = -1;               // -1: the voice is silent
		float Gain = 0.f;                 // 0..1 after distance
		float Pitch = 1.f;                // doppler only (the rpm goes in Params.Rpm)
		float LowpassHz = 20000.f;
		double Pos[3] = {};
		TrafficKind Kind = TrafficKind::Car;
		EngineProfile Profile;            // the car's engine, its seed mixed with the car's id (two cars of one model do not sound alike): the glue configures the voice with it
		SynthParams Params;               // what the voice's light synthesiser renders
		bool bNew = false;                // the car came onto this voice this frame (the glue moves the voice and starts it from silence)
		// the voice's own memory of its car: the gear, a shift in progress, the acceleration, a stop (brake puff, dryer purge)
		int Gear = 1;
		double ShiftT = 0.0, SpeedPrev = 0.0, AccelS = 0.0, StopT = 0.0, PurgeAt = -1.0, MoveT = 0.0;
		bool bMoving = false;
		uint32_t Rng = 1u;
	};

	/** The engine profile of a kind of traffic vehicle (a car is a small 4-cylinder petrol-like note, a bus and a truck the diesels): the fallback for a car without its own profile. */
	EngineProfile TrafficProfile(TrafficKind Kind);

	/** Road speed (m/s) at the governor in gear G (1 .. TopGear) of a sanitised profile: the gears spread geometrically from TopSpeedKmh / RatioSpread in first to TopSpeedKmh in top. */
	double GearTopSpeed(const EngineProfile& P, int Gear);

	class TrafficVoicePool
	{
	public:
		explicit TrafficVoicePool(int MaxVoices = 6, double MaxDistanceM = 180.0);

		/** One frame. Cars with a non-finite position are skipped. */
		void Update(const std::vector<TrafficCar>& Cars, const TrafficListener& L, double Dt);

		const std::vector<TrafficVoice>& Voices() const { return Slots; }
		int ActiveVoices() const;
		/** Loudness score of a car at the listener (the pool's ranking), 0 = inaudible. */
		static double Score(const TrafficCar& C, const TrafficListener& L, double MaxDistanceM);

		double MaxDistanceM;
	private:
		std::vector<TrafficVoice> Slots;
		std::vector<double> SlotScore;
	};
}
