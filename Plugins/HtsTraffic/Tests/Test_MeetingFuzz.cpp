#include "HtsTest.h"

#include "MeetingFuzz.h"

// Random roads (width, lay-bys, verges, cliffs), random columns (1-4 vehicles each way, a player in a third of the runs), 400 simulated
// seconds each. The hard rule of the first brain: never a collision. What does not resolve is reported with its stage and reason.

using namespace Hts;
using namespace HtsTestUtil;

namespace
{
	struct FuzzStats
	{
		int Runs = 0, Skipped = 0, Collisions = 0, CollisionRuns = 0, Unresolved = 0, NoRoom = 0, ResolvedMeetings = 0, Respawns = 0, Swaps = 0, WithPlayer = 0, Crawls = 0;
		double WorstTime = 0.0;
		std::vector<std::string> Crashes, Leftovers;
	};

	FuzzStats RunFuzz(int Runs, int Seed, double Seconds)
	{
		FuzzStats St;
		for (int Run = 0; Run < Runs; ++Run)
		{
			FuzzScenario Sc = MakeFuzzRun(Run, Seed);
			if (!Sc.World)
			{
				++St.Skipped;
				continue;
			}
			Sim& W = *Sc.World;
			++St.Runs;
			if (Sc.bPlayer) ++St.WithPlayer;
			W.Run(Seconds);
			St.Collisions += W.Collisions;
			St.ResolvedMeetings += W.Dir.Resolved();
			St.Respawns += W.Dir.Respawns();
			St.Swaps += W.Dir.Swaps();
			bool bAllPast = true;
			for (const Participant& A : W.Ps)
				if (A.Dir > 0)
					for (const Participant& B : W.Ps)
						if (B.Dir < 0 && B.S + B.HalfLen > A.S - A.HalfLen) bAllPast = false;
			if (W.Collisions > 0)
			{
				++St.CollisionRuns;
				if (St.Crashes.size() < 6) St.Crashes.push_back(Sc.Description + Fmt("\n  %d collision steps, %s", W.Collisions, W.Dir.Stats().c_str()));
			}
			if (!bAllPast)
			{
				const std::string Why = !W.Dir.Meetings().empty() ? W.Dir.Meetings()[0].Why : std::string();
				const bool bRoadFault = Why.find("no room") != std::string::npos && Why.find("2000 m") != std::string::npos; // no spot anywhere within 2 km: a road matter
				if (bRoadFault) ++St.NoRoom;
				else ++St.Unresolved;
				for (const MeetingDirector::Meeting& M : W.Dir.Meetings())
					if (M.Stage >= 4) ++St.Crawls;
				if (!bRoadFault && St.Leftovers.size() < 8)
					St.Leftovers.push_back(Sc.Description + "\n  " + (!W.Dir.Meetings().empty() ? Fmt("st%d %s", W.Dir.Meetings()[0].Stage, Why.c_str()) : std::string("no meeting left")));
			}
			St.WorstTime = Max(St.WorstTime, W.Time);
		}
		return St;
	}

	void Report(const FuzzStats& St)
	{
		std::printf("    fuzz: %d runs (%d skipped): collisions %d (runs with any %d), unresolved after the time %d (+%d roads without a passing place within 2 km), meetings resolved %d, swaps %d, "
					"respawns %d, runs with player %d, crawl stage reached %d\n",
			St.Runs, St.Skipped, St.Collisions, St.CollisionRuns, St.Unresolved, St.NoRoom, St.ResolvedMeetings, St.Swaps, St.Respawns, St.WithPlayer, St.Crawls);
		for (const std::string& C : St.Crashes) std::printf("    COLLISION %s\n", C.c_str());
		for (const std::string& L : St.Leftovers) std::printf("    leftover %s\n", L.c_str());
	}
}

HTS_TEST(MeetingFuzz_NeverACollision)
{
	const int Runs = 120 * HtsTest::G.Scale;
	const FuzzStats St = RunFuzz(Runs, static_cast<int>(HtsTest::G.Seed % 100000), 400.0);
	if (HtsTest::G.bVerbose || St.CollisionRuns > 0 || St.Unresolved > 0) Report(St);
	HTS_CHECK_MSG(St.Runs > Runs / 2, "too many scenarios were off the road: " + std::to_string(St.Skipped));
	HTS_CHECK_EQ(St.CollisionRuns, 0);
	HTS_CHECK_EQ(St.Unresolved, 0);
}

HTS_TEST(MeetingFuzz_ManySeedsShortRuns)
{
	// many different scenarios, each only 150 s: finds collisions early in a meeting without the cost of the long soak
	int Total = 0, Bad = 0;
	std::string FirstBad;
	for (int Seed = 1; Seed <= 3 * HtsTest::G.Scale; ++Seed)
	{
		const FuzzStats St = RunFuzz(80, 1000 + Seed, 150.0);
		Total += St.Runs;
		Bad += St.CollisionRuns;
		if (St.CollisionRuns > 0 && FirstBad.empty()) FirstBad = St.Crashes.empty() ? std::string("?") : St.Crashes[0];
	}
	HTS_CHECK_MSG(Total > 100, "too few scenarios ran");
	HTS_CHECK_MSG(Bad == 0, std::to_string(Bad) + " runs with a collision, first: " + FirstBad);
}
