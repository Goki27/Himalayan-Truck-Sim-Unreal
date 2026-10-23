#include "HtsTest.h"

#include "HtsBudget.h"
#include "HtsSpawn.h"
#include "WorldRig.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	RoadGraph LongCross(double Arm) { return MakeCrossRoads(0, ControlKind::None, Arm); }
	SpawnObserver Watcher(double X, double Y) { SpawnObserver O; O.Position = Vec2(X, Y); return O; }
}

HTS_TEST(Budget_StartsFullAndDoesNothingUnderBudget)
{
	BudgetGovernor G;
	G.Init();
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
	for (int Step = 0; Step < 200; ++Step) G.Update(5.0, 10.0, 0.1); // well under budget throughout
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
}

HTS_TEST(Budget_ATransientSpikeDoesNotTrimAnything)
{
	BudgetGovernor G;
	G.Init();
	G.Update(50.0, 10.0, 0.9); // over budget, but for less than the hold (1 s default)
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
	G.Update(2.0, 10.0, 0.5); // a good step resets the hold
	G.Update(50.0, 10.0, 0.9);
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
}

HTS_TEST(Budget_SustainedOverageTrimsTheFarTierFirstAndOnlyThatOne)
{
	BudgetGovernor G;
	G.Init();
	for (int Step = 0; Step < 6; ++Step) G.Update(50.0, 10.0, 0.5); // 3 s sustained, past the 1 s hold but nowhere near the floor
	HTS_CHECK_NEAR(G.TierScale()[0], 1.0, 1e-9); // Near untouched
	HTS_CHECK_NEAR(G.TierScale()[1], 1.0, 1e-9); // Mid untouched
	HTS_CHECK_MSG(G.TierScale()[2] < 1.0 && G.TierScale()[2] > 0.5, "far tier scale " + Show(G.TierScale()[2]));
}

HTS_TEST(Budget_FarThenMidAreTrimmedToTheFloorNearNeverIs)
{
	GovernorParams P;
	P.MinScale = 0.3;
	P.TrimPerSecond = 2.0; // fast, so the test does not need many steps
	BudgetGovernor G;
	G.Init(P);
	for (int Step = 0; Step < 50; ++Step) G.Update(99.0, 1.0, 1.0); // far over budget for a long time
	HTS_CHECK_NEAR(G.TierScale()[2], 0.3, 1e-6); // Far sits exactly at the floor, not below it
	HTS_CHECK_NEAR(G.TierScale()[1], 0.3, 1e-6); // Mid reaches the same floor once Far can give no more
	HTS_CHECK_NEAR(G.TierScale()[0], 1.0, 1e-9); // Near is never trimmed by the governor, however long the overage
}

HTS_TEST(Budget_RecoversMidBeforeFar)
{
	GovernorParams P;
	P.MinScale = 0.0;
	P.TrimPerSecond = 10.0;
	BudgetGovernor G;
	G.Init(P);
	for (int Step = 0; Step < 100; ++Step) G.Update(99.0, 1.0, 1.0); // trims Far, then Mid, both to 0; Near is never touched
	HTS_CHECK_NEAR(G.TierScale()[0], 1.0, 1e-9);
	HTS_CHECK_NEAR(G.TierScale()[1], 0.0, 1e-6);
	HTS_CHECK_NEAR(G.TierScale()[2], 0.0, 1e-6);
	// recovering under budget: Mid moves first, Far stays at 0 until Mid is back to its own cap
	G.Update(0.5, 1.0, 0.1);
	HTS_CHECK_MSG(G.TierScale()[1] > 0.0, "mid did not start recovering: " + Show(G.TierScale()[1]));
	HTS_CHECK_NEAR(G.TierScale()[2], 0.0, 1e-9);
	for (int Step = 0; Step < 2000 && G.TierScale()[2] <= 0.0; ++Step) G.Update(0.5, 1.0, 0.1);
	HTS_CHECK_NEAR(G.TierScale()[1], 1.0, 1e-6);
	for (int Step = 0; Step < 2000 && G.TierScale()[2] < 1.0; ++Step) G.Update(0.5, 1.0, 0.1);
	HTS_CHECK_NEAR(G.TierScale()[2], 1.0, 1e-6);
}

HTS_TEST(Budget_BadInputChangesNothing)
{
	BudgetGovernor G;
	G.Init();
	G.Update(std::nan(""), 10.0, 0.1);
	G.Update(50.0, std::nan(""), 0.1);
	G.Update(50.0, 10.0, std::nan(""));
	G.Update(50.0, 10.0, 0.0);
	G.Update(50.0, 10.0, -1.0);
	G.Update(50.0, 0.0, 0.1);
	G.Update(50.0, -5.0, 0.1);
	G.Update(std::numeric_limits<double>::infinity(), 10.0, 0.1);
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
}

HTS_TEST(Budget_FeedsStraightIntoTheSpawnPlannerAndHalvesTheFarTier)
{
	SpawnParams P;
	P.Profile = ProfileFor(QualityLevel::High);
	P.Seed = 3;
	for (double& V : P.VehiclesPerKm) V = 999.0; // demand far past every tier's cap, so TierTarget is pinned to the cap itself, not to the density
	WorldRig R(LongCross(8000.0));
	SpawnPlanner Planner;
	Planner.Init(R.Net, P);
	std::vector<SpawnObserver> Obs = { Watcher(0.0, 0.0) };
	Planner.Prefill(R.W, Obs);
	const int FullFar = Planner.Stats().TierTarget[2];
	HTS_CHECK_EQ(FullFar, P.Profile.MaxVehicles[2]); // demand is saturated: the target is exactly the level's own cap

	WorldRig R2(LongCross(8000.0));
	SpawnPlanner Planner2;
	P.TierScale[2] = 0.5;
	Planner2.Init(R2.Net, P);
	Planner2.Prefill(R2.W, Obs);
	const int HalfFar = Planner2.Stats().TierTarget[2];
	HTS_CHECK_EQ(HalfFar, RoundToInt(P.Profile.MaxVehicles[2] * 0.5));
	HTS_CHECK_EQ(Planner2.Stats().TierTarget[0], Planner.Stats().TierTarget[0]); // Near is not affected by Far's scale
}
