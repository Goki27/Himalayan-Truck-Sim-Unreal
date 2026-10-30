// The seeded weather of the Kumaon hills: a regime chain (clear, fair, cloudy, overcast, light rain, rain, storm) in blocks of three hours whose long-run shares follow the climate of the month and whose
// storms prefer the afternoon, joined by 40-minute smooth transitions, with the drivers the rest of the world needs (cloud cover, cloud base, rain intensity, thunder, wind scale, humidity, pressure).
// It is a PURE function of (seed, absolute time): the regime of a block is found by running the chain 24 blocks from a state drawn from the climate, so a Sequencer scrub or a trailer shot that jumps to
// any time gets exactly what a continuous run would. Nothing here knows altitude: the place-dependent parts (snow line, cloud immersion, valley fog) are in HtsEnvState.
#pragma once

#include <cstdint>

#include "World/Core/HtsEnvClimate.h"

namespace HtsEnv
{
	enum class Regime : uint8_t { Clear, Fair, Cloudy, Overcast, LightRain, Rain, Storm, Count };

	const char* RegimeName(Regime R);

	/** What a trailer shot or a test forces on the weather. Defaults change nothing. */
	struct Overrides
	{
		bool bRegime = false;          // true: the weather is Forced for ever
		Regime Forced = Regime::Clear;
		double Intensity01 = -1.0;     // inside the regime's range: 0 weakest .. 1 strongest; below 0 = from the seed
		double RainScale = 1.0;        // x the rain intensity (0 = no rain at all)
		double CloudBias = 0.0;        // added to the cloud cover (-1 .. 1)
		double TempOffsetC = 0.0;      // added to the temperature everywhere (a cold snap that brings the snow line down)
		double FogBias = 0.0;          // 0..1: a valley fog bank of at least this strength every morning
		double WindScale = 1.0;
		double CloudBaseAboveGroundM = 0.0;   // > 0: the cloud base is this high above the place asked about (a storm that rains below its cloud), not the regime's height above sea level; NaN, negative and absurd values are ignored
	};

	/** The weather of the region at one moment, before the place (altitude, valley) is applied. */
	struct Drivers
	{
		Regime Now = Regime::Clear;    // the regime of the block we are in (or of the one we are moving into)
		Regime Before = Regime::Clear; // the one we come from
		double Blend = 1.0;            // 0 = still Before, 1 = Now (the 40 minute transition)
		double CloudCover = 0.05;      // 0..1 share of the sky
		double CloudThickness = 0.0;   // 0..1 optical thickness: thin streaks .. dark rain cloud
		double CloudBaseM = 4500.0;    // height of the cloud base above sea level
		double RainMmH = 0.0;          // at the reference altitude (1,000 m); the hills lift it (OrographicRainFactor)
		double ThunderPerMin = 0.0;    // lightning flashes per minute within sight
		double WindScale = 1.0;
		double Humidity = 0.5;
		double PressureAnomalyHpa = 0.0;
		double FogDay01 = 0.0;         // strength of today's valley fog bank (0 = no fog this morning)
		double TempOffsetC = 0.0;
	};

	class Weather
	{
	public:
		static constexpr double BlockS = 10800.0;     // a regime lasts at least one block of three hours
		static constexpr double WindowS = 1200.0;     // the transition between two blocks starts 20 minutes before the boundary and ends 20 minutes after
		static constexpr int BurnIn = 24;

		explicit Weather(uint64_t InSeed = 1) : Seed(InSeed) { Reset(); }
		uint64_t GetSeed() const { return Seed; }
		void SetSeed(uint64_t InSeed) { Seed = InSeed; Reset(); }

		/** The regime of a block (block B covers [B * BlockS, (B + 1) * BlockS) of local absolute seconds). Pure in (seed, B). */
		Regime RegimeOfBlock(int64_t Block);

		/** The drivers at a local absolute time (Clock::AbsSeconds). A NaN time is 0. */
		Drivers At(double AbsSeconds, const Overrides& O = Overrides());

		/** The long-run share of each regime for a climate and an hour of the day (what the chain is built to reproduce); the sum is 1. */
		static void Stationary(const MonthClimate& C, double Hour, double Out[7]);

	private:
		struct Entry
		{
			int64_t Block = INT64_MIN;
			Regime R = Regime::Clear;
		};
		uint64_t Seed;
		Entry Ring[8];

		void Reset();
		void StationaryOfBlock(int64_t Block, double Out[7]) const;
		Regime Draw(const double P[7], double U) const;
		Regime Step(Regime From, int64_t Block);
	};

	/** The strength of the valley fog bank on a local day (an integer day number) in a climate: 0 on a day without one, else 0.35 .. 1. Pure in (seed, day). */
	double FogDayStrength(uint64_t Seed, int64_t Day, const MonthClimate& C);
}
