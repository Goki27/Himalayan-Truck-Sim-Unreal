#include "HtsTest.h"

#include "GraphBuilders.h"
#include "WorldRig.h"

// Phase 3 (head ruling 30 Oct 2026): junctions whose arms are one-way for a pair of trucks. With same-height mirrors (+0.2 m per side), 0.3 m walking-pace
// clearance and 0.2 m edges, two 2.5 m trucks need 6.11 m: the 6.0 m arms of these fixtures are one-way for them (nothing is widened). The junction meters
// its arms (one arm at a time carries inbound traffic while engaged, the others wait at their far ends) so it drains with no contact and nothing removed;
// on an IRC two-lane 7.0 m road the metering never engages.

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	struct OneWayResult
	{
		int Spawned = 0, Exited = 0, Left = 0, Contacts = 0, JamRemovals = 0, Engagements = 0;
		int LogOn = 0, LogOff = 0;
		double WorstStand = 0.0;
		std::string Text() const
		{
			return Fmt("spawned %d, exited %d, left %d, contacts %d, removals %d, engagements %d, worst stand %.0f s", Spawned, Exited, Left, Contacts, JamRemovals, Engagements, WorstStand);
		}
	};

	/** Heavy vehicles only (the pairs that cannot pass on the arms), fed from every entry at a high rate, then drained. */
	OneWayResult RunHeavy(RoadGraph Graph, double VehiclesPerHour, double Seconds, double DrainSeconds, uint64_t Seed, bool bHeavyOnly = true)
	{
		WorldParams P;
		P.Seed = Seed;
		WorldRig R(std::move(Graph), P);
		if (bHeavyOnly)
		{
			std::vector<VehicleType> Heavy;
			for (const VehicleType& T : R.W.Types)
				if (T.bHeavy && T.Width >= 2.4) Heavy.push_back(T);
			R.W.Types = Heavy;
		}
		Rng Feed;
		Feed.Seed(Seed, 5);
		const double Dt = 0.05;
		for (int I = 0; I < RoundToInt(Seconds / Dt); ++I)
		{
			FeedEntries(R, Feed, VehiclesPerHour, Dt);
			R.W.Step(Dt);
		}
		for (int I = 0; I < RoundToInt(DrainSeconds / Dt) && R.W.VehicleCount() > 0; ++I) R.W.Step(Dt);
		const WorldStats& S = R.W.Stats();
		OneWayResult Out;
		Out.Spawned = S.Spawned;
		Out.Exited = S.Exited;
		Out.Left = R.W.VehicleCount();
		Out.Contacts = S.Contacts;
		Out.JamRemovals = S.JamRemovals;
		Out.Engagements = S.TokenEngagements;
		for (const std::string& L : S.MeterLog) (L.find("metering ON") != std::string::npos ? Out.LogOn : Out.LogOff) += 1;
		if (HtsTest::G.bVerbose) for (size_t I = 0; I < S.MeterLog.size() && I < 4; ++I) std::printf("      %s\n", S.MeterLog[I].c_str());
		Out.WorstStand = S.WorstStand;
		return Out;
	}
}

HTS_TEST(OneWayArms_FourWayJunctionAtFullLoadDrains)
{
	const OneWayResult R = RunHeavy(MakeCrossRoads(), 400.0, 600.0, 900.0, HtsTest::G.Seed + 501);
	if (HtsTest::G.bVerbose) std::printf("    four-way: %s\n", R.Text().c_str());
	// at full load the metered junction admits one arm at a time: about 34 trucks in 600 s here (the feed asks for far more); at least 30 shows it was loaded
	HTS_CHECK_MSG(R.Spawned >= 30, R.Text());
	HTS_CHECK_MSG(R.Contacts == 0, R.Text());
	HTS_CHECK_MSG(R.JamRemovals == 0, R.Text());
	HTS_CHECK_MSG(R.Left == 0 && R.Exited == R.Spawned, R.Text());
	HTS_CHECK_MSG(R.Engagements > 0, R.Text()); // the arms are one-way for the pairs: the metering must have worked here
	HTS_CHECK_MSG(R.LogOn == R.Engagements, R.Text()); // every engagement is in the log with its junction and reason
}

HTS_TEST(OneWayArms_TwoJunctionsOnAShortLinkDrain)
{
	for (double Link : { 30.0, 60.0 })
	{
		const OneWayResult R = RunHeavy(MakeStaggeredPair(Link, 3.0), 400.0, 600.0, 900.0, HtsTest::G.Seed + 502 + static_cast<uint64_t>(Link));
		if (HtsTest::G.bVerbose) std::printf("    two junctions, link %.0f m: %s\n", Link, R.Text().c_str());
		HTS_CHECK_MSG(R.Spawned > 40, R.Text());
		HTS_CHECK_MSG(R.Contacts == 0, R.Text());
		HTS_CHECK_MSG(R.JamRemovals == 0, R.Text());
		HTS_CHECK_MSG(R.Left == 0 && R.Exited == R.Spawned, R.Text());
	}
}

HTS_TEST(OneWayArms_IrcTwoLaneRoadNeverEngagesTheMetering)
{
	// IRC two-lane carriageway 7.0 m: two 2.5 m trucks fit side by side, so nothing is metered and nothing waits for it
	const RoadGraph G = MakeStar({ 0.0, Pi / 2.0, Pi, 3.0 * Pi / 2.0 }, { 0, 0, 0, 0 }, ControlKind::None, { ControlKind::None, ControlKind::None, ControlKind::None, ControlKind::None }, 150.0,
		8.0, 3.5, 50.0);
	// the load an IRC two-lane hill road is designed for: IRC:64 hilly two-lane 7,000 PCU/day, peak hour about 10 %, a truck 3 PCU: about 233 trucks/h, about
	// 58 per arm of a four-arm junction. (400 per arm, 4,800 PCU/h, saturates an unsignalised junction: the old meeting director left trucks standing 150 s
	// there too, so that load tests junction capacity, not the metering.)
	const OneWayResult R = RunHeavy(G, 58.0, 600.0, 900.0, HtsTest::G.Seed + 503);
	if (HtsTest::G.bVerbose) std::printf("    7.0 m: %s\n", R.Text().c_str());
	HTS_CHECK_MSG(R.Spawned >= 25, R.Text()); // about 39 asked for in 600 s
	HTS_CHECK_MSG(R.WorstStand < 60.0, R.Text());
	HTS_CHECK_MSG(R.Engagements == 0, R.Text());
	HTS_CHECK_MSG(R.LogOn == 0 && R.LogOff == 0, R.Text()); // and nothing in the log either
	HTS_CHECK_MSG(R.Contacts == 0, R.Text());
	HTS_CHECK_MSG(R.JamRemovals == 0, R.Text());
	HTS_CHECK_MSG(R.Left == 0 && R.Exited == R.Spawned, R.Text());
}
