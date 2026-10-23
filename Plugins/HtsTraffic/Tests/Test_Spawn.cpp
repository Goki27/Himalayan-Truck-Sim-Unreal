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
	// 3 vehicles per km of an MDR: 16 km within the far radius is about 48 vehicles
	const int Target = St.TierTarget[0] + St.TierTarget[1] + St.TierTarget[2];
	HTS_CHECK_MSG(Target >= 40 && Target <= 56, "target " + std::to_string(Target));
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
