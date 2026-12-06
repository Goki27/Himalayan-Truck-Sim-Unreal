#include "HtsTest.h"

#include "HtsSpawn.h"
#include "WorldRig.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	/** A four-arm crossing with arms of Arm metres (road class MDR, 50 km/h) around the origin: the arms run east, south, west and north. */
	RoadGraph LongCross(double Arm) { return MakeCrossRoads(0, ControlKind::None, Arm); }

	SpawnObserver Watcher(double X, double Y, double Vx = 0.0, double Vy = 0.0)
	{
		SpawnObserver O;
		O.Position = Vec2(X, Y);
		O.Velocity = Vec2(Vx, Vy);
		return O;
	}

	/** The world and the planner together; Go steps both at 20 Hz for the given time with the observers where they are. */
	struct Scene
	{
		WorldRig R;
		SpawnPlanner P;
		std::vector<SpawnObserver> Obs;
		std::function<bool(const Vec2&)> Visible;

		Scene(RoadGraph G, const SpawnParams& Params, const std::vector<SpawnObserver>& InObs, const WorldParams& WP = WorldParams()) : R(std::move(G), WP), Obs(InObs)
		{
			P.Init(R.Net, Params);
		}
		void Go(double Seconds)
		{
			const int N = RoundToInt(Seconds / 0.05);
			for (int I = 0; I < N; ++I)
			{
				P.Update(R.W, Obs, 0.05, Visible);
				R.W.Step(0.05);
			}
		}
		int Near(double Radius) const
		{
			int N = 0;
			for (int I = 0; I < R.W.VehicleCount(); ++I)
				if (SpawnPlanner::NearestObserver(R.W.PoseOf(R.W.VehicleAt(I)).Position.XY(), Obs) <= Radius) ++N;
			return N;
		}
	};

	SpawnParams Params(QualityLevel Level, uint64_t Seed = 1)
	{
		SpawnParams P;
		P.Profile = ProfileFor(Level);
		P.Seed = Seed;
		return P;
	}
}

HTS_TEST(Spawn_ProfilesFollowTheQualityTableOfThePlan)
{
	const SpawnProfile Low = ProfileFor(QualityLevel::Low), Med = ProfileFor(QualityLevel::Medium), High = ProfileFor(QualityLevel::High), Epic = ProfileFor(QualityLevel::Epic);
	HTS_CHECK_EQ(Low.MaxVehicles[0], 8);
	HTS_CHECK_EQ(Low.MaxVehicles[1], 24);
	HTS_CHECK_EQ(Low.MaxVehicles[2], 40);
	HTS_CHECK_NEAR(Low.Radius[2], 1500.0, 1e-9);
	HTS_CHECK_NEAR(Med.Radius[1], 900.0, 1e-9);
	HTS_CHECK_EQ(High.MaxVehicles[0], 28);
	HTS_CHECK_NEAR(High.Radius[0], 250.0, 1e-9);
	HTS_CHECK_NEAR(High.ClockHz[1], 10.0, 1e-9);
	HTS_CHECK_EQ(Epic.MaxVehicles[2], 320);
	HTS_CHECK_NEAR(Epic.DensityScale, 1.2, 1e-9);
	HTS_CHECK_NEAR(Low.SpawnsPerSecond, 2.0, 1e-9);
	HTS_CHECK_NEAR(Epic.SpawnsPerSecond, 8.0, 1e-9);
	const SpawnProfile* Levels[4] = { &Low, &Med, &High, &Epic };
	for (int I = 0; I + 1 < 4; ++I)
		for (int T = 0; T < 3; ++T)
		{
			HTS_CHECK(Levels[I]->Radius[T] < Levels[I + 1]->Radius[T]);
			HTS_CHECK(Levels[I]->MaxVehicles[T] < Levels[I + 1]->MaxVehicles[T]);
			HTS_CHECK(Levels[I]->ClockHz[T] <= Levels[I + 1]->ClockHz[T]);
		}
	for (const SpawnProfile* P : Levels) HTS_CHECK(P->Radius[0] < P->Radius[1] && P->Radius[1] < P->Radius[2]);
	// the tiers by distance
	SpawnPlanner Planner;
	Planner.Params.Profile = High;
	HTS_CHECK(Planner.TierOf(0.0) == SimTier::Near && Planner.TierOf(250.0) == SimTier::Near);
	HTS_CHECK(Planner.TierOf(250.1) == SimTier::Mid && Planner.TierOf(1200.0) == SimTier::Mid);
	HTS_CHECK(Planner.TierOf(1200.1) == SimTier::Far && Planner.TierOf(1.0e6) == SimTier::Far);
}

HTS_TEST(Spawn_VehiclesAppearInTheRingAndNeverNearAnObserver)
{
	Scene S(LongCross(6000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	S.Go(240.0);
	const SpawnParams& P = S.P.Params;
	HTS_CHECK_MSG(S.P.Stats().Spawned > 20, "spawned " + std::to_string(S.P.Stats().Spawned));
	for (const SpawnEvent& E : S.P.Log)
	{
		HTS_CHECK_MSG(E.NearestObserver >= P.RingInner - 1e-9 && E.NearestObserver <= P.Profile.Radius[2] + 1e-9, "a vehicle was put " + Show(E.NearestObserver) + " m from the observer");
		HTS_CHECK(E.Tier == S.P.TierOf(E.NearestObserver));
		HTS_CHECK(E.VehicleId > 0 && E.Road >= 0);
	}
	// each one went in with the lane flow: 70 % of the 50 km/h limit
	for (const SpawnEvent& E : S.P.Log) HTS_CHECK_NEAR(E.Speed, 0.7 * 50.0 / 3.6, 0.01);
}

HTS_TEST(Spawn_ThePopulationReachesTheDensityAndStaysUnderTheCaps)
{
	Scene S(LongCross(6000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	S.Go(300.0);
	const SpawnStats& St = S.P.Stats();
	// 5 vehicles per km of an MDR (D74): 16 km within the far radius is about 80 vehicles
	const int Target = St.TierTarget[0] + St.TierTarget[1] + St.TierTarget[2];
	HTS_CHECK_MSG(Target >= 68 && Target <= 92, "target " + std::to_string(Target));
	const int Now = St.TierCount[0] + St.TierCount[1] + St.TierCount[2];
	HTS_CHECK_MSG(Now >= static_cast<int>(0.6 * Target) && Now <= static_cast<int>(1.3 * Target), "population " + std::to_string(Now) + " for a target of " + std::to_string(Target));
	for (int T = 0; T < 3; ++T) HTS_CHECK(St.TierCount[T] <= S.P.Params.Profile.MaxVehicles[T]);
	HTS_CHECK_EQ(S.R.W.Stats().Contacts, 0);
}

HTS_TEST(Spawn_NoMoreSpawnsPerSecondThanTheLevelAllows)
{
	Scene S(LongCross(6000.0), Params(QualityLevel::Low), { Watcher(0.0, 0.0) });
	S.Go(120.0);
	HTS_REQUIRE(S.P.Log.size() >= 10);
	int Worst = 0;
	for (size_t I = 0; I < S.P.Log.size(); ++I)
	{
		int N = 0;
		for (size_t J = I; J < S.P.Log.size() && S.P.Log[J].Time < S.P.Log[I].Time + 1.0; ++J) ++N;
		Worst = std::max(Worst, N);
	}
	HTS_CHECK_MSG(Worst <= 3, "spawns in one second: " + std::to_string(Worst));
}

HTS_TEST(Spawn_PrefillPutsTheWholePopulationInAtOnceOutOfSight)
{
	Scene S(LongCross(6000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	S.Visible = [](const Vec2& P) { return P.Length() < 100.0; }; // the observer sees the first 100 m
	S.P.Prefill(S.R.W, S.Obs, S.Visible);
	const int Target = S.P.Stats().TierTarget[0] + S.P.Stats().TierTarget[1] + S.P.Stats().TierTarget[2];
	HTS_CHECK_MSG(S.R.W.VehicleCount() >= static_cast<int>(0.8 * Target) && S.R.W.VehicleCount() <= Target + 1, "prefilled " + std::to_string(S.R.W.VehicleCount()) + " of " + std::to_string(Target));
	for (const SpawnEvent& E : S.P.Log) HTS_CHECK_MSG(E.NearestObserver >= 100.0, "a prefilled vehicle only " + Show(E.NearestObserver) + " m away, where the observer sees (and the ring allows 60 m)");
	for (int I = 0; I < S.R.W.VehicleCount(); ++I) HTS_CHECK(S.R.W.PoseOf(S.R.W.VehicleAt(I)).Position.XY().Length() >= 60.0 - 1.0);
	// nobody is on top of anybody
	for (int I = 0; I < S.R.W.VehicleCount(); ++I)
		for (int J = I + 1; J < S.R.W.VehicleCount(); ++J) HTS_CHECK(BodyGap(S.R.W, S.R.W.VehicleAt(I), S.R.W.VehicleAt(J)) > 0.0);
	// a second prefill adds nothing (the density is met)
	const int Before = S.R.W.VehicleCount();
	S.P.Prefill(S.R.W, S.Obs, S.Visible);
	HTS_CHECK_EQ(S.R.W.VehicleCount(), Before);
}

HTS_TEST(Spawn_NothingInSightOrNearIsTakenOutAndEverythingFarAndUnseenIs)
{
	// roads of 3 km all lie inside the despawn radius of an observer at the origin: nothing may go
	{
		Scene S(LongCross(3000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
		S.Go(300.0);
		HTS_CHECK_EQ(S.P.Stats().Removed, 0);
	}
	// the observer goes far away: what is still seen stays, the rest goes, at the rate of the level
	for (const bool bSeen : { true, false })
	{
		Scene S(LongCross(3000.0), Params(QualityLevel::Medium), { Watcher(0.0, 0.0) });
		S.P.Prefill(S.R.W, S.Obs);
		const int Before = S.R.W.VehicleCount();
		HTS_REQUIRE(Before >= 16);
		S.Obs = { Watcher(40000.0, 40000.0) };
		S.Visible = [bSeen](const Vec2&) { return bSeen; };
		S.Go(2.0);
		if (!bSeen) HTS_CHECK_MSG(S.P.Stats().Removed <= 9 && S.P.Stats().Removed >= 5 && S.P.Stats().Removed < Before, "removed in 2 s at 4 a second: " + std::to_string(S.P.Stats().Removed) + " of " + std::to_string(Before));
		S.Go(60.0);
		if (bSeen) HTS_CHECK_MSG(S.P.Stats().Removed == 0, "seen vehicles were taken out: " + std::to_string(S.P.Stats().Removed));
		else HTS_CHECK_MSG(S.P.Stats().Removed == Before, "removed " + std::to_string(S.P.Stats().Removed) + " of " + std::to_string(Before));
	}
}

HTS_TEST(Spawn_NothingIsPutWhereAnObserverCanSeeIt)
{
	// the observer sees the first 600 m of every road (a long straight): new vehicles come in beyond that, never inside it
	Scene S(LongCross(6000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	S.Visible = [](const Vec2& P) { return P.Length() < 600.0; };
	S.Go(240.0);
	HTS_CHECK(S.P.Stats().Spawned > 20);
	for (const SpawnEvent& E : S.P.Log) HTS_CHECK_MSG(E.NearestObserver >= 600.0, "a vehicle was put " + Show(E.NearestObserver) + " m away, in sight");
	// and if everything is in sight there is nowhere to put one
	Scene All(LongCross(6000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	All.Visible = [](const Vec2&) { return true; };
	All.Go(60.0);
	HTS_CHECK_EQ(All.P.Stats().Spawned, 0);
}

HTS_TEST(Spawn_TwoObserversKeepBothRingsFilled)
{
	Scene S(LongCross(6000.0), Params(QualityLevel::Medium), { Watcher(0.0, 0.0), Watcher(5000.0, 0.0) });
	S.Go(300.0);
	int NearFar = 0;
	for (const SpawnEvent& E : S.P.Log)
	{
		HTS_CHECK(E.NearestObserver >= S.P.Params.RingInner - 1e-9);
		const Vec2 P = S.R.Net.RoadOf(E.Road).Pos(E.S, 0.0).XY();
		if ((P - Vec2(5000.0, 0.0)).Length() < 2500.0) ++NearFar;
	}
	HTS_CHECK_MSG(NearFar >= 5, "vehicles put near the second observer: " + std::to_string(NearFar));
	HTS_CHECK(S.Near(1500.0) > 0);
}

HTS_TEST(Spawn_NightHasFewerVehiclesAndMoreHeavyOnes)
{
	int Day = 0, Night = 0, DayHeavy = 0, NightHeavy = 0;
	for (uint64_t Seed = 1; Seed <= 6; ++Seed)
		for (const bool bNight : { false, true })
		{
			SpawnParams P = Params(QualityLevel::High, Seed);
			P.bNight = bNight;
			Scene S(LongCross(6000.0), P, { Watcher(0.0, 0.0) });
			S.P.Prefill(S.R.W, S.Obs);
			for (int I = 0; I < S.R.W.VehicleCount(); ++I)
			{
				const bool bHeavy = S.R.W.VehicleAt(I).Brain.Type->bHeavy;
				(bNight ? Night : Day) += 1;
				(bNight ? NightHeavy : DayHeavy) += bHeavy ? 1 : 0;
			}
		}
	HTS_CHECK_MSG(Day > 0 && Night > 0.2 * Day && Night < 0.5 * Day, "day " + std::to_string(Day) + ", night " + std::to_string(Night));
	HTS_CHECK_MSG(static_cast<double>(NightHeavy) / Night > static_cast<double>(DayHeavy) / Day + 0.1, "heavy share: day " + Show(static_cast<double>(DayHeavy) / Day) + ", night " + Show(static_cast<double>(NightHeavy) / Night));
}

HTS_TEST(Spawn_SameSeedSameSpawnsAndAnotherSeedOtherOnes)
{
	const auto Run = [](uint64_t Seed)
	{
		Scene S(LongCross(6000.0), Params(QualityLevel::Medium, Seed), { Watcher(0.0, 0.0) });
		S.Go(90.0);
		return S.P.Log;
	};
	const std::vector<SpawnEvent> A = Run(7), B = Run(7), C = Run(8);
	HTS_REQUIRE(A.size() > 10 && A.size() == B.size());
	for (size_t I = 0; I < A.size(); ++I) HTS_CHECK(A[I].Road == B[I].Road && A[I].Dir == B[I].Dir && A[I].S == B[I].S && A[I].Time == B[I].Time && A[I].VehicleId == B[I].VehicleId);
	bool bDifferent = A.size() != C.size();
	for (size_t I = 0; I < std::min(A.size(), C.size()) && !bDifferent; ++I) bDifferent = A[I].Road != C[I].Road || A[I].S != C[I].S;
	HTS_CHECK(bDifferent);
}

HTS_TEST(Spawn_OneWayRoadsOnlyTakeTheirOwnDirection)
{
	RoadGraph G = LongCross(3000.0);
	G.Roads[0].OneWay = 1;  // east arm: out only (s grows away from the junction)
	G.Roads[2].OneWay = -1; // west arm: in only
	Scene S(std::move(G), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	S.Go(200.0);
	int OnEast = 0, OnWest = 0;
	for (const SpawnEvent& E : S.P.Log)
	{
		if (E.Road == 0) { HTS_CHECK_EQ(E.Dir, 1); ++OnEast; }
		if (E.Road == 2) { HTS_CHECK_EQ(E.Dir, -1); ++OnWest; }
	}
	HTS_CHECK_MSG(OnEast > 0 && OnWest > 0, "one-way roads got no vehicles: " + std::to_string(OnEast) + " / " + std::to_string(OnWest));
}

HTS_TEST(Spawn_ThePlannerKeepsClearOfBadInput)
{
	Scene S(LongCross(3000.0), Params(QualityLevel::High), {});
	// no observers: nothing happens, and nothing is taken out
	S.Go(30.0);
	HTS_CHECK_EQ(S.P.Stats().Spawned, 0);
	HTS_CHECK_EQ(S.R.W.VehicleCount(), 0);
	S.P.Prefill(S.R.W, {});
	HTS_CHECK_EQ(S.R.W.VehicleCount(), 0);
	// an observer that is not a number is no observer
	S.Obs = { Watcher(std::nan(""), 0.0), Watcher(0.0, std::numeric_limits<double>::infinity()) };
	S.Go(30.0);
	HTS_CHECK_EQ(S.P.Stats().Spawned, 0);
	// time that does not pass spawns nothing
	S.Obs = { Watcher(0.0, 0.0) };
	for (const double Dt : { 0.0, -1.0, std::nan("") }) S.P.Update(S.R.W, S.Obs, Dt);
	HTS_CHECK_EQ(S.P.Stats().Spawned, 0);
	// an observer far from every road: nothing to plan, no crash
	S.Obs = { Watcher(90000.0, -90000.0) };
	S.Go(30.0);
	HTS_CHECK_EQ(S.P.Stats().Spawned, 0);
	// a planner that was never given a network does nothing
	SpawnPlanner Empty;
	Empty.Update(S.R.W, S.Obs, 1.0);
	Empty.Prefill(S.R.W, S.Obs);
	HTS_CHECK_EQ(Empty.Stats().Spawned, 0);
}

HTS_TEST(Spawn_HigherQualityMeansMoreVehiclesFurtherOut)
{
	int Count[4] = {};
	int K = 0;
	for (const QualityLevel L : { QualityLevel::Low, QualityLevel::Medium, QualityLevel::High, QualityLevel::Epic })
	{
		Scene S(LongCross(8000.0), Params(L), { Watcher(0.0, 0.0) });
		S.P.Prefill(S.R.W, S.Obs);
		Count[K++] = S.R.W.VehicleCount();
	}
	HTS_CHECK_MSG(Count[0] < Count[1] && Count[1] < Count[2] && Count[2] < Count[3], "counts " + std::to_string(Count[0]) + ", " + std::to_string(Count[1]) + ", " + std::to_string(Count[2]) + ", " + std::to_string(Count[3]));
}

namespace
{
	/** One straight road of the given class, Length metres along +x through the origin, 7.2 m wide, at SpeedKmh. */
	RoadGraph OneStraightRoad(int Cls, double Length, double SpeedKmh = 50.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "straight";
		G.Run = "t";
		G.DriveSide = "left";
		GraphRoad R = StraightRoad(Vec2(-0.5 * Length, 0.0), 0.0, Length, 3.0);
		SetDefaults(R, 1, "NH", Cls, SpeedKmh);
		SetCrossSection(R, 3.6, 1.0, 1.0);
		G.Roads = { R };
		AddComponentOfAllRoads(G, true);
		return G;
	}

	/** The vehicles within Radius of a point, and how many of them lie at x below it (behind) and above it (ahead). */
	void CountAround(const TrafficWorld& W, const Vec2& At, double Radius, int& OutBehind, int& OutAhead, double& OutNearest)
	{
		OutBehind = OutAhead = 0;
		OutNearest = Unlimited;
		for (int I = 0; I < W.VehicleCount(); ++I)
		{
			const Vec2 P = W.PoseOf(W.VehicleAt(I)).Position.XY();
			const double D = (P - At).Length();
			if (D > Radius) continue;
			OutNearest = std::min(OutNearest, D);
			if (P.X < At.X) ++OutBehind; else ++OutAhead;
		}
	}
}

HTS_TEST(Spawn_TheDensityTableIsAHillHighway)
{
	// D74: the producer drove the hero start and saw "no traffic, very little traffic"; a hill NH must show one vehicle every 100-200 m in each
	// direction within sight: 10-20 a kilometre both ways, 15 at scale 1. The classes below keep their order and their distance from the NH.
	const SpawnParams P;
	HTS_CHECK_NEAR(P.VehiclesPerKm[0], 15.0, 1e-9);
	HTS_CHECK_NEAR(P.VehiclesPerKm[1], 9.0, 1e-9);
	HTS_CHECK_NEAR(P.VehiclesPerKm[2], 5.0, 1e-9);
	HTS_CHECK_NEAR(P.VehiclesPerKm[3], 2.5, 1e-9);
	HTS_CHECK_NEAR(P.VehiclesPerKm[4], 1.0, 1e-9);
	HTS_CHECK_NEAR(P.VehiclesPerKm[5], 0.1, 1e-9);
	// on 10 km of NH with the observer in the middle, the far tier (4 km each way) asks for about 8 km x 15 = 120 vehicles, well under the 200 cap
	Scene S(OneStraightRoad(0, 10000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0) });
	S.P.Prefill(S.R.W, S.Obs);
	const SpawnStats& St = S.P.Stats();
	const int Target = St.TierTarget[0] + St.TierTarget[1] + St.TierTarget[2];
	HTS_CHECK_MSG(Target >= 105 && Target <= 135, "the density asks for " + std::to_string(Target) + " on 8 km of NH");
	// the near tier (250 m each way, 0.5 km of road) holds about 7 or 8 of them: one every 130 m a way
	HTS_CHECK_MSG(St.TierTarget[0] >= 6 && St.TierTarget[0] <= 10, "near tier target " + std::to_string(St.TierTarget[0]));
	HTS_CHECK_MSG(S.R.W.VehicleCount() >= static_cast<int>(0.7 * Target), "prefilled " + std::to_string(S.R.W.VehicleCount()) + " of " + std::to_string(Target));
}

HTS_TEST(Spawn_TheMixOfTheRoadIsTheProducers)
{
	// D74, the producer's mix for the hill highway by day: cars 45 %, two-wheelers 20 %, goods vehicles of every size 20 %, buses 10 %, the rest
	// (auto-rickshaws, the roller) 5 %. The night mix keeps its own character (trucks up, cars down) and is not pinned here.
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	Rng R(HtsTest::G.Seed + 74);
	const int N = 40000;
	int Cars = 0, Bikes = 0, Goods = 0, Buses = 0, Others = 0;
	for (int I = 0; I < N; ++I)
	{
		const VehicleType* T = PickVehicle(Types, R, false, false);
		HTS_REQUIRE(T != nullptr);
		switch (T->Category)
		{
		case VehicleCategory::Hatchback: case VehicleCategory::Suv: case VehicleCategory::Mpv: ++Cars; break;
		case VehicleCategory::Motorbike: case VehicleCategory::Scooter: ++Bikes; break;
		case VehicleCategory::Truck: case VehicleCategory::Tanker: case VehicleCategory::MiniTruck: case VehicleCategory::Pickup: case VehicleCategory::Van: ++Goods; break;
		case VehicleCategory::Bus: ++Buses; break;
		default: ++Others; break;
		}
	}
	const auto Pct = [N](int C) { return 100.0 * C / N; };
	HTS_CHECK_MSG(std::fabs(Pct(Cars) - 45.0) < 2.0, "cars " + Show(Pct(Cars)) + " %");
	HTS_CHECK_MSG(std::fabs(Pct(Bikes) - 20.0) < 2.0, "two-wheelers " + Show(Pct(Bikes)) + " %");
	HTS_CHECK_MSG(std::fabs(Pct(Goods) - 20.0) < 2.0, "goods " + Show(Pct(Goods)) + " %");
	HTS_CHECK_MSG(std::fabs(Pct(Buses) - 10.0) < 1.5, "buses " + Show(Pct(Buses)) + " %");
	HTS_CHECK_MSG(std::fabs(Pct(Others) - 5.0) < 1.5, "others " + Show(Pct(Others)) + " %");
}

HTS_TEST(Spawn_TownsCarryMoreTraffic)
{
	// D74: "rush near towns": a town is a hotspot, the road samples within its radius carry the factor. A 10 km NH with a 1.6 x town of 700 m at
	// x = +3000: the prefill puts about 1.6 times as many vehicles in that stretch as in the mirror stretch at x = -3000.
	SpawnParams P = Params(QualityLevel::High);
	P.Hotspots.push_back(SpawnHotspot{ Vec2(3000.0, 0.0), 700.0, 1.6 });
	int InTown = 0, Mirror = 0;
	for (uint64_t Seed = 1; Seed <= 6; ++Seed)
	{
		P.Seed = Seed;
		Scene S(OneStraightRoad(0, 10000.0), P, { Watcher(0.0, 0.0) });
		S.P.Prefill(S.R.W, S.Obs);
		for (int I = 0; I < S.R.W.VehicleCount(); ++I)
		{
			const double X = S.R.W.PoseOf(S.R.W.VehicleAt(I)).Position.X;
			if (std::fabs(X - 3000.0) <= 700.0) ++InTown;
			if (std::fabs(X + 3000.0) <= 700.0) ++Mirror;
		}
	}
	HTS_CHECK_MSG(Mirror > 30, "mirror stretch " + std::to_string(Mirror));
	const double Ratio = static_cast<double>(InTown) / std::max(1, Mirror);
	HTS_CHECK_MSG(Ratio > 1.35 && Ratio < 1.9, "town stretch " + std::to_string(InTown) + " against " + std::to_string(Mirror) + ": " + Show(Ratio) + " x");
	// the places file: a city, a town, a suburb count; a village, a peak and a hamlet do not
	const char* Places = "{\n\"places\": [\n{\n\"id\": \"1\",\n\"name\": \"Haldwani\",\n\"type\": \"city\",\n\"importance\": 1,\n\"lat\": 29.2,\n\"lon\": 79.5,\n\"alt_m\": null,\n\"population\": 275000,\n\"x\": 1157.0,\n\"y\": 4280.5,\n\"z\": 43.9,\n\"hq\": false\n},\n"
		"{\n\"id\": \"2\",\n\"name\": \"Bhowali\",\n\"type\": \"town\",\n\"importance\": 2,\n\"x\": -10.5,\n\"y\": 20,\n\"z\": 0\n},\n"
		"{\n\"id\": \"3\",\n\"name\": \"Gulavthi\",\n\"type\": \"village\",\n\"importance\": 3,\n\"x\": -7656.4,\n\"y\": 7921.7,\n\"z\": 20.7\n},\n"
		"{\n\"id\": \"4\",\n\"name\": \"Kathgodam\",\n\"type\": \"suburb\",\n\"importance\": 3,\n\"x\": 1.5e3,\n\"y\": 4.0e3,\n\"z\": 50\n},\n"
		"{\n\"id\": \"5\",\n\"name\": \"Naina\",\n\"type\": \"peak\",\n\"x\": 1,\n\"y\": 2,\n\"z\": 2600\n}\n]\n}\n";
	std::vector<SpawnHotspot> H;
	HTS_CHECK_EQ(LoadTownHotspots(Places, H), 3);
	HTS_REQUIRE(H.size() == 3);
	HTS_CHECK_NEAR(H[0].Position.X, 1157.0, 1e-6);
	HTS_CHECK_NEAR(H[0].Position.Y, 4280.5, 1e-6);
	HTS_CHECK_NEAR(H[0].Radius, 1500.0, 1e-9);
	HTS_CHECK_NEAR(H[0].Factor, 2.0, 1e-9);
	HTS_CHECK_NEAR(H[1].Position.X, -10.5, 1e-6);
	HTS_CHECK_NEAR(H[1].Radius, 700.0, 1e-9);
	HTS_CHECK_NEAR(H[1].Factor, 1.6, 1e-9);
	HTS_CHECK_NEAR(H[2].Position.X, 1500.0, 1e-6);
	HTS_CHECK_NEAR(H[2].Position.Y, 4000.0, 1e-6);
	HTS_CHECK_NEAR(H[2].Factor, 1.4, 1e-9);
	// break tests: an empty text, a truncated object, no x: nothing added, nothing crashes
	std::vector<SpawnHotspot> None;
	HTS_CHECK_EQ(LoadTownHotspots("", None), 0);
	HTS_CHECK_EQ(LoadTownHotspots("{\"places\": [{\"type\": \"city\", \"x\": 1", None), 0);
	HTS_CHECK_EQ(LoadTownHotspots("{\"places\": [{\"type\": \"city\", \"name\": \"no place\"}]}", None), 0);
	HTS_CHECK(None.empty());
}

HTS_TEST(Spawn_AWelcomeSetStandsAroundTheStart)
{
	// D74: the first 60 s of a drive must show traffic. The game's own first fill keeps 150 m and the forward half within 300 m empty (nothing may
	// pop in the player's face), so the welcome set is put in on purpose before the first frame: 3-5 vehicles within 300 m on the player's own
	// road, ahead and behind, none nearer than 60 m to him or to each other.
	Scene S(OneStraightRoad(0, 10000.0), Params(QualityLevel::High), { Watcher(1000.0, 0.0) });
	const int Put = S.P.Welcome(S.R.W, S.Obs[0], 0, 4, 300.0, 60.0);
	HTS_CHECK_MSG(Put >= 3 && Put <= 5, "put " + std::to_string(Put));
	int Behind = 0, Ahead = 0;
	double Nearest = 0.0;
	CountAround(S.R.W, Vec2(1000.0, 0.0), 300.0, Behind, Ahead, Nearest);
	HTS_CHECK_MSG(Behind + Ahead == Put, "within 300 m: " + std::to_string(Behind + Ahead));
	HTS_CHECK_MSG(Behind >= 1 && Ahead >= 1, "behind " + std::to_string(Behind) + ", ahead " + std::to_string(Ahead));
	HTS_CHECK_MSG(Nearest >= 60.0, "nearest " + Show(Nearest) + " m");
	double MinGap = Unlimited;
	for (int I = 0; I < S.R.W.VehicleCount(); ++I)
		for (int J = I + 1; J < S.R.W.VehicleCount(); ++J)
			MinGap = std::min(MinGap, (S.R.W.PoseOf(S.R.W.VehicleAt(I)).Position.XY() - S.R.W.PoseOf(S.R.W.VehicleAt(J)).Position.XY()).Length());
	HTS_CHECK_MSG(MinGap >= 60.0, "two of them " + Show(MinGap) + " m apart");
	// and they drive on without touching anything
	S.Go(20.0);
	HTS_CHECK_EQ(S.R.W.Stats().Contacts, 0);
	// break tests: a radius too small for the gap puts nothing and does not spin; a road that is not the observer's still gives a set
	Scene Tight(OneStraightRoad(0, 10000.0), Params(QualityLevel::High), { Watcher(1000.0, 0.0) });
	HTS_CHECK_EQ(Tight.P.Welcome(Tight.R.W, Tight.Obs[0], 0, 4, 30.0, 60.0), 0);
	Scene Any(LongCross(6000.0), Params(QualityLevel::High), { Watcher(1000.0, 0.0) });
	const int Elsewhere = Any.P.Welcome(Any.R.W, Any.Obs[0], -1, 4, 300.0, 60.0);
	HTS_CHECK_MSG(Elsewhere >= 3, "with no road named: " + std::to_string(Elsewhere));
}

HTS_TEST(Spawn_AFastObserverIsNeverSpawnedOnTopOfOrIntoABody)
{
	// an observer that drives east at 25 m/s along the east arm for two minutes: vehicles come in ahead of it and behind it, each in a free place
	Scene S(LongCross(6000.0), Params(QualityLevel::High), { Watcher(0.0, 0.0, 25.0, 0.0) });
	double MinGap = Unlimited;
	for (int Step = 0; Step < 2400; ++Step)
	{
		S.Obs[0].Position.X += 25.0 * 0.05;
		S.P.Update(S.R.W, S.Obs, 0.05);
		S.R.W.Step(0.05);
		if (Step % 20 != 0) continue;
		for (int I = 0; I < S.R.W.VehicleCount(); ++I)
			for (int J = I + 1; J < S.R.W.VehicleCount(); ++J)
				MinGap = std::min(MinGap, BodyGap(S.R.W, S.R.W.VehicleAt(I), S.R.W.VehicleAt(J)));
	}
	HTS_CHECK_MSG(MinGap > 0.0, "two bodies touched: gap " + Show(MinGap));
	HTS_CHECK(S.P.Stats().Spawned > 30);
	for (const SpawnEvent& E : S.P.Log) HTS_CHECK(E.NearestObserver >= S.P.Params.RingInner - 1e-9);
}

// ---- D77 (2026-10-28): the caps are one cap -----------------------------------------------------------------------------------------------
// The producer's Play at 1.5 / 350 m: 375 vehicles on a High profile whose caps sum to 328, and 50 tier-A actors against a cap of 28. Each tier's
// deficit was judged on its own count: vehicles that drive inward empty the outer tiers, which refill, while the inner one overflows. The
// planner now stops spawning when the whole population is at the sum of the caps, whatever the tiers say.

HTS_TEST(Spawn_VehiclesThatDriveInwardDoNotLetTheOuterTiersOverfill)
{
	SpawnParams SP = Params(QualityLevel::High);
	for (double& V : SP.VehiclesPerKm) V = 999.0; // demand past every cap, as a town at density 1.5 is: the targets are the caps themselves
	Scene S(LongCross(6000.0), SP, { Watcher(0.0, 0.0) });
	S.P.Prefill(S.R.W, S.Obs, nullptr);
	const SpawnProfile& Pf = S.P.Params.Profile;
	const int SumCaps = Pf.MaxVehicles[0] + Pf.MaxVehicles[1] + Pf.MaxVehicles[2];
	int Worst = 0, NearMost = 0;
	for (int Step = 0; Step < 2400; ++Step)
	{
		S.P.Update(S.R.W, S.Obs, 0.05, nullptr);
		S.R.W.Step(0.05);
		int Alive = 0;
		for (int I = 0; I < S.R.W.VehicleCount(); ++I) Alive += S.R.W.VehicleAt(I).bRemove ? 0 : 1;
		Worst = std::max(Worst, Alive);
		NearMost = std::max(NearMost, S.P.Stats().TierCount[0]);
	}
	HTS_CHECK_MSG(NearMost > Pf.MaxVehicles[0], "the near tier went over its own cap by the vehicles that drove in (the scene of the overshoot): " + std::to_string(NearMost) + " for a cap of " + std::to_string(Pf.MaxVehicles[0]));
	HTS_CHECK_MSG(Worst <= SumCaps, "and the population never passed the sum of the caps (" + std::to_string(SumCaps) + "): " + std::to_string(Worst));
}

// ---- D78 (2026-10-28): the highway ahead is empty because the view cone forbids spawns at any distance ---------------------------------------
// The game keeps a spawn out of the player's view cone (D43: nothing pops in his face), but the cone had no reach: on a straight NH nothing was ever
// put on the road ahead, however far, and the producer drove through 321 vehicles seeing none. A spawn in the cone is invisible beyond
// VisibleSpawnLimit (a car at 450 m is a few pixels), so the planner allows it there.

HTS_TEST(Spawn_AHighwayAheadFillsBeyondTheViewConesReach)
{
	struct HighwayRun
	{
		double AheadMean = 0.0; // vehicles within 300 m ahead, mean over the samples
		int SpawnedAhead = 0;   // vehicles that came into the world ahead of the watcher (beyond the ring, in his heading)
	};
	const auto Run = [](double VisibleSpawnLimit)
	{
		SpawnParams SP = Params(QualityLevel::High);
		SP.VisibleSpawnLimit = VisibleSpawnLimit;
		Scene S(OneStraightRoad(0, 12000.0, 60.0), SP, { Watcher(-5000.0, 0.0, 15.0, 0.0) });
		// the game's cone: everything within 45 degrees of the heading counts as seen, at any distance
		S.Visible = [&S](const Vec2& P) { const Vec2 To = P - S.Obs[0].Position; return To.Length() > 1e-6 && To.X / To.Length() > 0.7071; };
		S.P.Prefill(S.R.W, S.Obs, S.Visible);
		HighwayRun Out;
		std::set<int> Known;
		for (int I = 0; I < S.R.W.VehicleCount(); ++I) Known.insert(S.R.W.VehicleAt(I).Brain.Id);
		double AheadSum = 0.0;
		int Samples = 0;
		for (int Step = 0; Step < 4800; ++Step) // 4 minutes at 15 m/s: 3.6 km of highway
		{
			S.Obs[0].Position.X += 15.0 * 0.05;
			S.P.Update(S.R.W, S.Obs, 0.05, S.Visible);
			S.R.W.Step(0.05);
			for (int I = 0; I < S.R.W.VehicleCount(); ++I)
				if (Known.insert(S.R.W.VehicleAt(I).Brain.Id).second && S.R.W.PoseOf(S.R.W.VehicleAt(I)).Position.X > S.Obs[0].Position.X + 100.0) ++Out.SpawnedAhead;
			if (Step >= 1200 && Step % 20 == 0)
			{
				int Ahead = 0;
				for (int I = 0; I < S.R.W.VehicleCount(); ++I)
				{
					const double Dx = S.R.W.PoseOf(S.R.W.VehicleAt(I)).Position.X - S.Obs[0].Position.X;
					if (Dx > 0.0 && Dx < 300.0) ++Ahead;
				}
				AheadSum += Ahead;
				++Samples;
			}
		}
		Out.AheadMean = AheadSum / std::max(Samples, 1);
		return Out;
	};
	const HighwayRun Unlimited0 = Run(Unlimited);
	const HighwayRun Limited = Run(450.0);
	if (HtsTest::G.bVerbose)
		std::printf("    cone to the horizon: %.2f ahead, %d spawned ahead; spawns beyond 450 m: %.2f ahead, %d spawned ahead\n", Unlimited0.AheadMean, Unlimited0.SpawnedAhead, Limited.AheadMean,
			Limited.SpawnedAhead);
	// 15 a km both ways on an NH: 300 m ahead holds about 4-5 vehicles when the road can be filled, next to nothing when the cone reaches to the horizon
	HTS_CHECK_MSG(Unlimited0.AheadMean < 2.0, "the defect: with the cone reaching to the horizon the 300 m ahead hold " + Show(Unlimited0.AheadMean) + " vehicles on average");
	HTS_CHECK_MSG(Unlimited0.SpawnedAhead == 0, "and nothing is ever put on the road ahead: " + std::to_string(Unlimited0.SpawnedAhead));
	// Phase 3 (30 Oct 2026): the mean ahead depends on how traffic drives (it went from 2.73 to 1.8-2.4 as meetings stopped crawling, with the same 154 /
	// 155 spawns), so the fix is checked where it acts: spawns now go onto the road ahead, beyond the cone's reach, and the road ahead holds clearly more
	HTS_CHECK_MSG(Limited.SpawnedAhead >= 20, "with spawns allowed beyond 450 m they go onto the road ahead: " + std::to_string(Limited.SpawnedAhead));
	HTS_CHECK_MSG(Limited.AheadMean > 1.5 * Unlimited0.AheadMean, "and the road ahead fills: " + Show(Limited.AheadMean) + " vs " + Show(Unlimited0.AheadMean));
}

// ---- D79 (2026-10-28): nothing is born inside a hairpin -----------------------------------------------------------------------------------
// The producer's jammed hairpin: whatever else happened there, a vehicle that appears in the apex of a switchback is in nobody's plan (the bend
// wait rule D64-D73 is judged on the way in). The planner keeps no spawn sample on a hairpin-flagged stretch.

namespace
{
	/** A road east for 150 m, round a 12 m radius switchback to the right, and 150 m back west: the middle carries the hairpin flags. */
	RoadGraph OneHairpinRoad()
	{
		GraphRoad R;
		const auto Add = [&R](double S, double X, double Y, double Hdg, double Curv) { R.S.push_back(S); R.X.push_back(X); R.Y.push_back(Y); R.Z.push_back(0.0); R.Hdg.push_back(Hdg); R.Curv.push_back(Curv); R.Grade.push_back(0.0); };
		double S = 0.0;
		for (int I = 0; I < 50; ++I, S += 3.0) Add(S, -150.0 + S, 0.0, 0.0, 0.0);
		const double Radius = 12.0;
		for (int I = 0; I <= 12; ++I)
		{
			const double A = Pi * static_cast<double>(I) / 12.0; // the heading turns from east through south to west (a right turn in a y-south frame)
			Add(S + Radius * A, Radius * std::sin(A), Radius * (1.0 - std::cos(A)), A, 1.0 / Radius);
		}
		S += Radius * Pi;
		for (int I = 1; I <= 50; ++I) Add(S + 3.0 * I, -3.0 * I, 2.0 * Radius, Pi, 0.0);
		SetDefaults(R, 1, "NH", 0, 40.0);
		SetCrossSection(R, 3.6, 1.0, 1.0);
		RoadGraph G;
		G.Version = 1;
		G.Region = "hairpin";
		G.Run = "t";
		G.DriveSide = "left";
		G.Roads = { R };
		AddComponentOfAllRoads(G, true);
		return G;
	}
}

HTS_TEST(Spawn_NothingIsBornInsideAHairpin)
{
	SpawnParams SP = Params(QualityLevel::High);
	for (double& V : SP.VehiclesPerKm) V = 999.0; // every free place is wanted
	SP.RingInner = 0.0;
	SP.PrefillInner = 0.0;
	Scene S(OneHairpinRoad(), SP, { Watcher(0.0, 12.0) });
	const Road& R = S.R.Net.RoadOf(0);
	double HpStart = -1.0, HpEnd = -1.0;
	for (double X = 0.0; X <= R.Length(); X += 1.0)
		if ((R.FlagsAt(X) & RoadFlag::Hairpin) != 0) { if (HpStart < 0.0) HpStart = X; HpEnd = X; }
	HTS_REQUIRE(HpStart > 100.0 && HpEnd > HpStart + 10.0);
	S.P.Prefill(S.R.W, S.Obs, nullptr);
	S.Go(60.0);
	int Inside = 0, Total = 0;
	for (const SpawnEvent& E : S.P.Log)
	{
		++Total;
		if (E.Road == 0 && E.S >= HpStart && E.S <= HpEnd) ++Inside;
	}
	HTS_REQUIRE(Total >= 20);
	HTS_CHECK_MSG(Inside == 0, std::to_string(Inside) + " of " + std::to_string(Total) + " spawns were inside the hairpin (s " + Show(HpStart) + "-" + Show(HpEnd) + ")");
	// the road is still filled on both sides of the bend
	int Before = 0, After = 0;
	for (const SpawnEvent& E : S.P.Log) { if (E.S < HpStart) ++Before; if (E.S > HpEnd) ++After; }
	HTS_CHECK_MSG(Before >= 5 && After >= 5, "spawns before the bend " + std::to_string(Before) + ", after " + std::to_string(After));
}

// Hourly density (ETS2-gap study 2026-12-06): a rush-hour curve instead of only day/night. Shape = design value: the road counts of hill roads are
// a morning and an evening peak with a deep night; the average over the daylight hours stays about 1 so the VehiclesPerKm table keeps its meaning.
HTS_TEST(Spawn_HourDensityHasRushHoursAndQuietNight)
{
	HTS_CHECK_MSG(HourDensityFactor(3.0) < 0.3, "3 h " + Show(HourDensityFactor(3.0)));
	HTS_CHECK_MSG(HourDensityFactor(9.0) > 1.1 && HourDensityFactor(18.0) > 1.1, "peaks " + Show(HourDensityFactor(9.0)) + " / " + Show(HourDensityFactor(18.0)));
	HTS_CHECK_MSG(HourDensityFactor(13.0) < HourDensityFactor(9.0), "midday below the morning peak");
	double Sum = 0.0;
	for (int H = 7; H <= 18; ++H) Sum += HourDensityFactor(H);
	HTS_CHECK_MSG(std::fabs(Sum / 12.0 - 1.0) < 0.1, "daylight mean " + Show(Sum / 12.0));
	// continuous across the hour, wraps at midnight, and odd input stays finite
	HTS_CHECK(std::fabs(HourDensityFactor(8.99) - HourDensityFactor(9.01)) < 0.05);
	HTS_CHECK(std::fabs(HourDensityFactor(23.999) - HourDensityFactor(0.0)) < 0.05);
	HTS_CHECK(std::fabs(HourDensityFactor(25.0) - HourDensityFactor(1.0)) < 1e-9);
	HTS_CHECK(std::isfinite(HourDensityFactor(std::nan(""))) && HourDensityFactor(-5.0) > 0.0);
}

HTS_TEST(Spawn_HourOfDayDrivesTheCountAndOverridesNightFlag)
{
	const auto Count = [](double Hour)
	{
		int N = 0;
		for (uint64_t Seed = 1; Seed <= 6; ++Seed)
		{
			SpawnParams P = Params(QualityLevel::High, Seed);
			P.HourOfDay = Hour;
			Scene S(LongCross(6000.0), P, { Watcher(0.0, 0.0) });
			S.P.Prefill(S.R.W, S.Obs);
			N += S.R.W.VehicleCount();
		}
		return N;
	};
	const int Rush = Count(18.0), Deep = Count(3.0);
	HTS_CHECK_MSG(Deep > 0 && Rush > 3 * Deep, "rush " + std::to_string(Rush) + ", 3 am " + std::to_string(Deep));
	// no hour given: the old day/night rule stands
	SpawnParams Old = Params(QualityLevel::High, 1);
	HTS_CHECK(Old.HourOfDay < 0.0);
}
