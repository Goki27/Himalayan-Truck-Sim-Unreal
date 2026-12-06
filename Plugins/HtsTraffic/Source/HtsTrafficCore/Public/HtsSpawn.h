#pragma once

// SpawnPlanner: keeps the right number of vehicles around the observers (the player's vehicle, a photo camera), by road class, time of day and quality level.
//   rings   : a vehicle is put on a road between RingInner and the outer radius of the far tier from every observer, never where an observer can see it, and
//             taken out again only when it is beyond the outer radius (plus a margin) of every observer and out of sight;
//   tiers   : near (A), mid (B) and far (C) by the distance to the nearest observer; each tier has its radius, its most vehicles and its clock (section 7.4 and
//             11 of Docs/TRAFFIC_SYSTEM.md); a tier that is full takes no new vehicle;
//   density : vehicles per kilometre of road by road class (both directions), times the quality level's scale, times the night factor at night;
//   rate    : at most Profile.SpawnsPerSecond spawns (and as many removals) per second, so nothing pops in a crowd; Prefill puts the whole population in at once
//             (start of the game, a teleport);
//   replay  : every random choice comes from the planner's own seeded generator, in a fixed order: the same seed and the same observers give the same spawns.
// The vehicles themselves are made and removed through the TrafficWorld; what the observers can see comes from the caller (IsVisible).
// Plain C++, no engine types.

#include "HtsWorld.h"

#include <functional>
#include <string_view>

namespace Hts
{
	enum class QualityLevel { Low, Medium, High, Epic };
	/** Simulation tier by distance: near = full driver, mid = coarser clock, far = one-dimensional flow (the engine layer drives the clocks; the planner counts). */
	enum class SimTier { Near = 0, Mid = 1, Far = 2 };

	struct SpawnProfile
	{
		double Radius[3] = { 250.0, 1200.0, 4000.0 };   // outer radius of tier A, B, C, metres
		int MaxVehicles[3] = { 28, 100, 200 };          // most vehicles in tier A, B, C
		double ClockHz[3] = { 30.0, 10.0, 2.0 };        // how often a vehicle of the tier decides
		double DensityScale = 1.0;                      // on the vehicles-per-kilometre table
		double SpawnsPerSecond = 6.0;                   // most spawns, and most removals, per second
	};

	/** The numbers of section 11 of the plan for a quality level. */
	HTSTRAFFICCORE_API SpawnProfile ProfileFor(QualityLevel Level);
	/** Traffic density against the daytime table (VehiclesPerKm) for an hour of the day: morning and evening peaks, a deep night; linear between whole hours, wraps at 24.
	 *  The shape is a DESIGN VALUE (mean over 07-18 h about 1); replace with Indian hill-road hourly counts when found (IRC / MoRTH surveys). NaN is read as noon. */
	HTSTRAFFICCORE_API double HourDensityFactor(double Hour);

	struct SpawnObserver
	{
		Vec2 Position;
		Vec2 Velocity;
	};

	/** A town: the road samples within Radius of it carry Factor times the class density (the rush of a bazaar road, D74). */
	struct SpawnHotspot
	{
		Vec2 Position;
		double Radius = 600.0;
		double Factor = 1.6;
	};
	/** The towns of a places file (the JSON the world build writes: "places": [{"type": "city"|"town"|"suburb"|..., "x": m, "y": m, ...}]):
	 *  a city is a hotspot of 1500 m at 2.0, a town 700 m at 1.6, a suburb 500 m at 1.4; villages and the rest are no hotspot. Returns how many. */
	HTSTRAFFICCORE_API int LoadTownHotspots(std::string_view Text, std::vector<SpawnHotspot>& Out);

	struct SpawnParams
	{
		SpawnProfile Profile = ProfileFor(QualityLevel::High);
		uint64_t Seed = 1;
		std::vector<SpawnHotspot> Hotspots;
		/** No vehicle is put nearer than this to an observer (metres); Prefill uses PrefillInner. */
		double RingInner = 150.0;
		double PrefillInner = 60.0;
		/** A vehicle is taken out only when it is farther than the far tier's radius plus this from every observer. */
		double DespawnMargin = 80.0;
		/** A spawn the observer could see (IsVisible) is still allowed this far away or farther, metres (D78): a vehicle appearing at 450 m is a few pixels, and
		 *  without a reach a straight highway ahead was never filled. Unlimited = the view check rules at every distance. */
		double VisibleSpawnLimit = Unlimited;
		/** Vehicles per kilometre of road, both directions, at density scale 1 in daytime: NH, SH, MDR, ODR, VIL, TRK. A hill NH at 15 is one vehicle
		 *  every 130 m a way, what the producer asked to see on the Kathgodam-Nainital road (one every 100-200 m in each direction, D74); the old 8 was
		 *  the off-peak count (40-120 an hour a way at 25-35 km/h) and read as "no traffic" from the cab. */
		double VehiclesPerKm[6] = { 15.0, 9.0, 5.0, 2.5, 1.0, 0.1 };
		bool bNight = false;
		double NightFactor = 0.35;
		/** Hour of the day 0..24 for the rush-hour curve (HourDensityFactor); negative = not given, then bNight / NightFactor rule as before. */
		double HourOfDay = -1.0;
		/** Road shorter than this (metres) takes no vehicle; the road is sampled every SampleSpacing metres. */
		double MinRoadLength = 30.0;
		double SampleSpacing = 40.0;
		/** A new vehicle drives at this share of the speed limit (the lane flow), at most 16 m/s. */
		double FlowSpeedShare = 0.7;
		/** The planner looks at the world this often (seconds); the credit for spawns and removals accumulates in between. */
		double PlanInterval = 0.5;
		int MaxTriesPerSpawn = 12;
		/** Spawn events kept for tests and the inspector. */
		size_t LogLimit = 2000;
		/** Each tier's cap (SpawnProfile::MaxVehicles) times this, 0..1: the caller sets it from a BudgetGovernor (see HtsBudget.h) to trim the population under
		 *  load, farthest tier first. 1.0 = the quality level's own cap, unchanged. */
		double TierScale[3] = { 1.0, 1.0, 1.0 };
	};

	struct SpawnEvent
	{
		double Time = 0.0;
		int VehicleId = -1;
		int Road = -1;
		int Dir = 1;
		double S = 0.0;
		double Speed = 0.0;
		double NearestObserver = 0.0; // metres
		SimTier Tier = SimTier::Far;
	};

	struct SpawnStats
	{
		int Spawned = 0, Removed = 0;
		int Refused = 0;           // a place was found and the world said no (not free)
		int TierCount[3] = { 0, 0, 0 };   // vehicles per tier at the last planning pass
		int TierTarget[3] = { 0, 0, 0 };  // what the density asks for there, capped by the tier's most
	};

	class SpawnPlanner
	{
	public:
		SpawnParams Params;
		std::vector<SpawnEvent> Log;

		HTSTRAFFICCORE_API void Init(const Network& InNet, const SpawnParams& InParams = SpawnParams());
		/** Time passes. Observers with a non-finite position are ignored; with none the planner does nothing (and removes nothing). IsVisible: true where an observer can see a place. */
		HTSTRAFFICCORE_API void Update(TrafficWorld& W, const std::vector<SpawnObserver>& Observers, double Dt, const std::function<bool(const Vec2&)>& IsVisible = nullptr);
		/** Puts in the whole population the density asks for, at once, nearer than the ring allows (PrefillInner), out of sight. */
		HTSTRAFFICCORE_API void Prefill(TrafficWorld& W, const std::vector<SpawnObserver>& Observers, const std::function<bool(const Vec2&)>& IsVisible = nullptr);
		/** The welcome set of the start of a drive (D74): up to Count vehicles within Radius of the observer, in plain view, on his own road (Road, or
		 *  -1 for any) ahead and behind him in turn, none nearer than MinGap to him or to each other. Returns how many were put in. */
		HTSTRAFFICCORE_API int Welcome(TrafficWorld& W, const SpawnObserver& Observer, int OwnRoad, int Count, double Radius, double MinGap);

		SimTier TierOf(double Distance) const { return Distance <= Params.Profile.Radius[0] ? SimTier::Near : Distance <= Params.Profile.Radius[1] ? SimTier::Mid : SimTier::Far; }
		const SpawnStats& Stats() const { return StatsData; }
		/** The distance from a point to the nearest observer of the last update (infinite with none). */
		static double NearestObserver(const Vec2& P, const std::vector<SpawnObserver>& Observers);

	private:
		struct Sample
		{
			int Road = -1;
			double S = 0.0;
			Vec2 Where;
			float PerSample = 0.0f; // vehicles this sample stands for at density scale 1 and in daytime
		};

		const Network* Net = nullptr;
		std::vector<Sample> Samples;
		std::unordered_map<int64_t, std::vector<int>> Grid; // 400 m cells -> samples
		Rng Random;
		double Clock = 0.0, Since = 0.0, SpawnCredit = 0.0, RemoveCredit = 0.0;
		SpawnStats StatsData;

		static constexpr double CellSize = 400.0;
		static int64_t CellKey(double X, double Y);
		void Plan(TrafficWorld& W, const std::vector<SpawnObserver>& Observers, double Interval, bool bPrefill, const std::function<bool(const Vec2&)>& IsVisible);
	};
}
