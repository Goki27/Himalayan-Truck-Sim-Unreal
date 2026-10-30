#include "HtsTest.h"

#include "DriverFuzz.h"

// The whole brain on random hill roads: Drivers with their types and personalities, the single-driver rules, and the meeting director.
// Hard rules (from the first brain's soak): never a collision; every pair that has to get past each other does; nobody stands for ever.

using namespace Hts;
using namespace HtsTestUtil;

namespace
{
	struct RunResult
	{
		int Collisions = 0;
		int Respawned = 0;
		int NotPast = 0;
		int Stuck = 0;
		int Blocked = 0; // pairs not past in a meeting the negotiator reports Blocked (no refuge, no reverse within the limits): the world removes them unseen
		double MinGap = Unlimited;
		std::string Detail;
	};

	/**
	 * Runs a scenario for at least `Seconds`, then on (up to three times as long) while something is still being solved. It fails on a
	 * collision, on a real stall (nobody moves for 90 s while pairs have not passed), or when a pair has still not passed at the end.
	 * A long meeting that keeps making progress (a bus reversing 500 m to the one wide place of a cliff road) is not a failure.
	 */
	RunResult Simulate(DriverScenario& Sc, double Seconds)
	{
		RunResult Res;
		DriveSim& W = *Sc.World;
		const double Length = Sc.Length;
		std::vector<char> Crossed(Sc.Pairs.size(), 0); // 1 passed, 2 one of the pair left the road or was removed
		double LastMotion = 0.0;
		const double Limit = Seconds * 3.0;
		bool bStalled = false;
		while (W.Time < Limit)
		{
			W.Step(0.05);
			int Open = 0;
			for (size_t P = 0; P < Sc.Pairs.size(); ++P)
			{
				if (Crossed[P]) continue;
				Driver* A = W.ById(Sc.Pairs[P].first);
				Driver* B = W.ById(Sc.Pairs[P].second);
				if (A == nullptr || B == nullptr)
				{
					Crossed[P] = 2;
					continue;
				}
				if (A->S - A->HalfLen() > B->S + B->HalfLen()) Crossed[P] = 1;
				else ++Open;
			}
			// vehicles that reached an end of the road leave it (as in the game: culled out of sight)
			for (size_t K = 0; K < W.Drivers.size();)
			{
				Driver& D = *W.Drivers[K];
				const bool bExit = (D.Dir < 0 && D.S < 3.0) || (D.Dir > 0 && D.S > Length - 14.0);
				if (bExit) W.Drivers.erase(W.Drivers.begin() + static_cast<std::ptrdiff_t>(K));
				else ++K;
			}
			for (const auto& D : W.Drivers)
				if (std::fabs(D->V) > 0.3) LastMotion = W.Time;
			if (W.Drivers.empty() || (Open == 0 && W.Time >= Seconds)) break;
			if (Open > 0 && W.Time - LastMotion > 90.0)
			{
				bStalled = true;
				break;
			}
		}
		Res.Collisions = W.Collisions;
		Res.Respawned = W.Removed;
		Res.MinGap = W.MinGap;
		for (size_t P = 0; P < Sc.Pairs.size(); ++P)
			if (Crossed[P] == 0)
			{
				// Phase 3 (30 Oct 2026): no squeeze onto the verge, no phase-through: a pair with nowhere to pass is Blocked, which the game ends by removing
				// one side unseen (TrafficWorld, logged and counted). Such a pair is accounted for; one that stands without the negotiator knowing why is not
				if (W.Dir.PlanFor(Sc.Pairs[P].first).bBlocked || W.Dir.PlanFor(Sc.Pairs[P].second).bBlocked) ++Res.Blocked;
				else ++Res.NotPast;
			}
		Res.Stuck = bStalled && Res.NotPast > 0 ? 1 : 0;
		if (Res.Collisions > 0 || Res.NotPast > 0 || Res.Stuck > 0) Res.Detail = Sc.Description + Fmt("\n  t %.0f s%s, ", W.Time, bStalled ? " (stalled)" : "") + W.Dir.Stats();
		return Res;
	}
}

/** Debugging aid: run_tests.bat --filter Debug_DriverTrace --set run=8 --set seed=2002 [--set seconds=200 --set every=5]: prints everybody every few seconds and the lead-up to the first collision. */
HTS_TEST(Debug_DriverTrace)
{
	if (HtsTest::Setting("run").empty()) return; // only when asked for
	const int Run = std::atoi(HtsTest::Setting("run").c_str());
	const int Seed = std::atoi(HtsTest::Setting("seed", "1").c_str());
	const double Seconds = std::atof(HtsTest::Setting("seconds", "300").c_str());
	const double Every = std::atof(HtsTest::Setting("every", "5").c_str());
	DriverScenario Sc = MakeDriverRun(Run, Seed, false);
	if (!Sc.World)
	{
		std::printf("    scenario is off the road\n");
		return;
	}
	DriveSim& W = *Sc.World;
	std::printf("    %s\n", Sc.Description.c_str());
	// --set watch=6 --set from=38 --set to=42: every step of one driver's thoughts in that window
	const int Watch = std::atoi(HtsTest::Setting("watch", "0").c_str());
	const double WatchFrom = std::atof(HtsTest::Setting("from", "0").c_str()), WatchTo = std::atof(HtsTest::Setting("to", "0").c_str());
	W.bDebug = Watch > 0;
	if (!HtsTest::Setting("probe").empty())
	{
		// what the road gives at the given s (comma separated): lane, road and usable limits for both directions, the width
		const PassingPlaces& P = W.MainRoad().Places;
		const Road& R = W.MainRoad().TheRoad;
		size_t From = 0;
		const std::string List = HtsTest::Setting("probe");
		while (From < List.size())
		{
			size_t To = List.find(',', From);
			if (To == std::string::npos) To = List.size();
			const double S = std::atof(List.substr(From, To - From).c_str());
			std::printf("    probe s %.0f: hw %.2f bay %.2f, lane %.2f, road limit +1 %.2f -1 %.2f, limit +1 %.2f -1 %.2f%s%s, width %.2f, curv %.4f grade %.3f sight %.0f\n", S, R.HalfWidth(S), R.BayLeftAt(S),
				P.LaneLimit(S), P.RoadLimit(S, +1), P.RoadLimit(S, -1), P.Limit(S, +1), P.Limit(S, -1), P.Cliff(S, +1) ? " cliffL" : "", P.Cliff(S, -1) ? " cliffR" : "", P.Width(S), R.Curv(S),
				R.Grade(S, +1), R.Sight(S, +1));
			From = To + 1;
		}
	}
	auto Snapshot = [&]()
	{
		std::string S = Fmt("t %6.1f: ", W.Time);
		for (const auto& D : W.Drivers)
		{
			const Plan& Pl = W.Dir.PlanFor(D->Id);
			S += Fmt("#%d s%.1f d%.2f v%.1f %s/%s", D->Id, D->S, D->D, D->V, ToString(D->State), ToString(Pl.Role));
			if (!IsNaN(Pl.TargetS)) S += Fmt(" t%.0f", Pl.TargetS);
			if (!IsNaN(Pl.StopAtS)) S += Fmt(" stop%.0f", Pl.StopAtS);
			if (!IsNaN(Pl.DTarget)) S += Fmt(" dT%.2f", Pl.DTarget);
			if (Pl.SpeedCap < Unlimited) S += Fmt(" cap%.1f", Pl.SpeedCap);
			S += " | ";
		}
		return S + W.Dir.Stats() + Fmt(" col %d", W.Collisions);
	};
	std::vector<std::string> Recent;
	double Next = 0.0, NextFine = 0.0;
	bool bShown = false;
	while (W.Time < Seconds)
	{
		if (W.Time >= Next - 1e-6)
		{
			Next += Every;
			std::printf("    %s\n", Snapshot().c_str());
		}
		if (W.Time >= NextFine - 1e-6)
		{
			NextFine += 0.5;
			Recent.push_back(Snapshot());
			if (Recent.size() > 8) Recent.erase(Recent.begin());
		}
		const int Before = W.Collisions;
		W.Step(0.05);
		if (Watch > 0 && W.Time >= WatchFrom && W.Time <= WatchTo)
			if (Driver* D = W.ById(Watch)) std::printf("    t %.2f #%d s%.2f d%.2f v%.2f %s | %s\n", W.Time, Watch, D->S, D->D, D->V, ToString(D->State), D->DebugText.c_str());
		if (W.Collisions > Before && !bShown)
		{
			bShown = true;
			std::printf("    --- the 4 s before the FIRST COLLISION (every 0.5 s):\n");
			for (const std::string& R : Recent) std::printf("    %s\n", R.c_str());
			std::printf("    %s   <-- FIRST COLLISION\n", Snapshot().c_str());
		}
		for (size_t K = 0; K < W.Drivers.size();)
		{
			Driver& D = *W.Drivers[K];
			if ((D.Dir < 0 && D.S < 3.0) || (D.Dir > 0 && D.S > Sc.Length - 14.0)) W.Drivers.erase(W.Drivers.begin() + static_cast<std::ptrdiff_t>(K));
			else ++K;
		}
	}
}

HTS_TEST(DriverFuzz_NarrowRoadsNoCollisionsAndEverybodyGetsThrough)
{
	const int Runs = 50 * HtsTest::G.Scale;
	int Total = 0, Collisions = 0, NotPast = 0, Stuck = 0, Respawned = 0, Blocked = 0;
	std::string FirstBad;
	double Closest = Unlimited;
	for (int Run = 0; Run < Runs; ++Run)
	{
		DriverScenario Sc = MakeDriverRun(Run, static_cast<int>(HtsTest::G.Seed % 1000), false);
		if (!Sc.World) continue;
		++Total;
		const RunResult Res = Simulate(Sc, 300.0);
		Collisions += Res.Collisions > 0 ? 1 : 0;
		NotPast += Res.NotPast;
		Stuck += Res.Stuck;
		Blocked += Res.Blocked;
		Respawned += Res.Respawned;
		Closest = Min(Closest, Res.MinGap);
		if (!Res.Detail.empty() && FirstBad.empty()) FirstBad = Res.Detail;
	}
	if (HtsTest::G.bVerbose || !FirstBad.empty())
		std::printf("    driver fuzz: %d runs, runs with a collision %d, pairs not past %d, stuck %d, blocked pairs (removed unseen in the game) %d, respawned %d, closest approach %.2f m\n", Total, Collisions,
			NotPast, Stuck, Blocked, Respawned, Closest);
	HTS_CHECK_MSG(Total > Runs / 2, "too few scenarios");
	HTS_CHECK_MSG(Collisions == 0 && NotPast == 0 && Stuck == 0, "first failing run:\n" + FirstBad);
}

HTS_TEST(DriverFuzz_ManySeedsShortRuns)
{
	int Total = 0, Bad = 0;
	std::string FirstBad;
	for (int Seed = 1; Seed <= 3 * HtsTest::G.Scale; ++Seed)
	{
		for (int Run = 0; Run < 40; ++Run)
		{
			DriverScenario Sc = MakeDriverRun(Run, 2000 + Seed, false);
			if (!Sc.World) continue;
			++Total;
			const RunResult Res = Simulate(Sc, 200.0);
			if (Res.Collisions > 0)
			{
				++Bad;
				if (FirstBad.empty()) FirstBad = Res.Detail;
			}
		}
	}
	HTS_CHECK_MSG(Total > 60, "too few scenarios");
	HTS_CHECK_MSG(Bad == 0, std::to_string(Bad) + " runs with a collision, first:\n" + FirstBad);
}

HTS_TEST(DriverFuzz_Seed5Run35ABikeAndATruckRejoiningFromOneBayNeverTouch)
{
	// P1 (31 Oct 2026): DriverFuzz at seed 5, run 35. The meeting over, a truck pulled out of the passing place slowly while the motorbike that had waited
	// behind it rode on and moved over towards its own keep-left line, into the truck still half in the bay beside it. Nobody moves sideways into a
	// body beside it
	DriverScenario Sc = MakeDriverRun(35, 5, false);
	HTS_REQUIRE(Sc.World != nullptr);
	const RunResult Res = Simulate(Sc, 300.0);
	HTS_CHECK_MSG(Res.Collisions == 0, "collisions " + std::to_string(Res.Collisions) + "\n" + Res.Detail);
}
