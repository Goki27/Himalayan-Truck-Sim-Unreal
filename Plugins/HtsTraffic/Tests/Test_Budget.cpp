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

// ---- D77 (2026-10-28): the governor also slows the far instances and shrinks the actor radius ---------------------------------------------
// The producer's Play at 1.5 / 350 m in a town: 50 tier-A actors (3.8 ms) and 330 far instances updated every step (5 ms) on a 2.0 ms budget. The
// order under a sustained overage: the far instances update every 2nd, then 4th step (nothing visible changes beyond a kilometre), then the far
// and mid tiers are trimmed as before, and only then the actor radius shrinks towards its floor. Recovery is the reverse: the radius first.

HTS_TEST(Budget_OverBudgetSlowsTheFarInstancesBeforeAnyTierIsTrimmed)
{
	BudgetGovernor G;
	G.Init();
	HTS_CHECK_EQ(G.FarUpdateDivisor(), 1);
	HTS_CHECK_NEAR(G.ActorRadiusScale(), 1.0, 1e-9);
	for (int Step = 0; Step < 15; ++Step) G.Update(5.0, 2.0, 0.1); // 1.5 s over budget: the hold passes at 1.0 s
	HTS_CHECK_MSG(G.FarUpdateDivisor() == 2, "the far instances go to every 2nd step first: divisor " + std::to_string(G.FarUpdateDivisor()));
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
	HTS_CHECK_NEAR(G.ActorRadiusScale(), 1.0, 1e-9);
	for (int Step = 0; Step < 10; ++Step) G.Update(5.0, 2.0, 0.1); // another second over
	HTS_CHECK_MSG(G.FarUpdateDivisor() == 4, "then every 4th: divisor " + std::to_string(G.FarUpdateDivisor()));
	HTS_CHECK_NEAR(G.TierScale()[2], 1.0, 1e-9);
	for (int Step = 0; Step < 10; ++Step) G.Update(5.0, 2.0, 0.1); // the divisor is at its most: the far tier starts to lose vehicles
	HTS_CHECK_EQ(G.FarUpdateDivisor(), 4);
	HTS_CHECK_MSG(G.TierScale()[2] < 1.0 - 1e-9 && G.TierScale()[1] > 1.0 - 1e-9, "the far tier is trimmed next: far " + Show(G.TierScale()[2]) + " mid " + Show(G.TierScale()[1]));
}

HTS_TEST(Budget_TheActorRadiusShrinksLastAndComesBackFirst)
{
	BudgetGovernor G;
	G.Init();
	for (int Step = 0; Step < 400; ++Step) G.Update(5.0, 2.0, 0.1); // 40 s over budget: divisor 4, far and mid at their floors
	HTS_CHECK_EQ(G.FarUpdateDivisor(), 4);
	HTS_CHECK_NEAR(G.TierScale()[2], G.Params.MinScale, 1e-9);
	HTS_CHECK_NEAR(G.TierScale()[1], G.Params.MinScale, 1e-9);
	HTS_CHECK_MSG(G.ActorRadiusScale() < 1.0 - 1e-9 && G.ActorRadiusScale() >= G.Params.ActorRadiusMinScale - 1e-9, "the radius shrinks only after the tiers: " + Show(G.ActorRadiusScale()));
	for (int Step = 0; Step < 400; ++Step) G.Update(5.0, 2.0, 0.1);
	HTS_CHECK_NEAR(G.ActorRadiusScale(), G.Params.ActorRadiusMinScale, 1e-9);
	HTS_CHECK_NEAR(G.TierScale()[0], 1.0, 1e-9); // the near tier's cap is never trimmed (the radius is the near lever)
	// recovery: the radius first, then mid, then far, then the divisor
	for (int Step = 0; Step < 20; ++Step) G.Update(1.0, 2.0, 0.1);
	HTS_CHECK_MSG(G.ActorRadiusScale() > G.Params.ActorRadiusMinScale + 1e-9 && G.TierScale()[2] < G.Params.MinScale + 1e-9 && G.FarUpdateDivisor() == 4,
		"the radius comes back at once (with the mid tier), the far tier and the divisor wait: radius " + Show(G.ActorRadiusScale()) + " far " + Show(G.TierScale()[2]) + " divisor " + std::to_string(G.FarUpdateDivisor()));
	for (int Step = 0; Step < 2000; ++Step) G.Update(1.0, 2.0, 0.1);
	HTS_CHECK_NEAR(G.ActorRadiusScale(), 1.0, 1e-9);
	for (int I = 0; I < 3; ++I) HTS_CHECK_NEAR(G.TierScale()[I], 1.0, 1e-9);
	HTS_CHECK_MSG(G.FarUpdateDivisor() == 1, "everything is back: divisor " + std::to_string(G.FarUpdateDivisor()));
	// break test: bad input moves nothing
	G.Update(-1.0, 2.0, 0.1);
	G.Update(5.0, 0.0, 0.1);
	HTS_CHECK_EQ(G.FarUpdateDivisor(), 1);
	HTS_CHECK_NEAR(G.ActorRadiusScale(), 1.0, 1e-9);
}

HTS_TEST(Budget_FarInstancesAreUpdatedInTurnsUnderADivisor)
{
	// which far instance moves this step: every one with divisor 1; one in N by its id with divisor N, so the work spreads evenly over the steps
	HTS_CHECK(FarUpdateDue(7, 123, 1));
	int Moved = 0;
	for (int Id = 0; Id < 400; ++Id) Moved += FarUpdateDue(Id, 10, 4) ? 1 : 0;
	HTS_CHECK_MSG(Moved == 100, "a quarter of them per step: " + std::to_string(Moved));
	int Steps = 0;
	for (int Step = 0; Step < 4; ++Step) Steps += FarUpdateDue(9, Step, 4) ? 1 : 0;
	HTS_CHECK_MSG(Steps == 1, "and each one exactly once in four steps: " + std::to_string(Steps));
	HTS_CHECK(FarUpdateDue(-5, 3, 4) || !FarUpdateDue(-5, 3, 4)); // a negative id never crashes
	HTS_CHECK(FarUpdateDue(3, 3, 0)); // a divisor of 0 or less means every step
}
