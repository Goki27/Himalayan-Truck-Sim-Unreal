#include "HtsTest.h"

#include <cmath>

#include "DriveSim.h"
#include "GraphBuilders.h"
#include "HtsNetwork.h"

using namespace Hts;
using namespace HtsTestUtil;

// A toll plaza on a 7 m road (7 Dec 2026): the booth lanes lie 2.95 m each side of the centre line, round an island. Traffic must slow to walking-to-cycling pace, drive in the
// middle of its booth lane for the whole length of the island and go back to its own line afterwards; nobody overtakes there.
namespace
{
	LaneZone Plaza(double S) { LaneZone Z; Z.S = S; Z.FullHalf = 12.0; Z.BlendHalf = 40.0; Z.OffsetD = 2.95; Z.SpeedMps = 3.0; return Z; }

	struct Seen { double WorstOff = 0.0, FastestIn = 0.0; bool bThrough = false; };

	Seen Watch(DriveSim& Sim, Driver& D, double At, int Dir, double Seconds)
	{
		Seen R;
		for (double T = 0.0; T < Seconds; T += 0.05)
		{
			Sim.Step(0.05);
			if (std::fabs(D.S - At) <= 10.0)
			{
				R.WorstOff = Max(R.WorstOff, std::fabs(D.D - (-Dir * 2.95)));
				R.FastestIn = Max(R.FastestIn, std::fabs(D.V));
			}
			if (Dir > 0 ? D.S > At + 60.0 : D.S < At - 60.0) { R.bThrough = true; break; }
		}
		return R;
	}
}

HTS_TEST(LaneZone_ATruckAndACarTakeTheBoothLaneSlowlyAndComeBack)
{
	for (const char* Type : { "Lorry", "Sedan", "Motorbike" })
		for (const int Dir : { 1, -1 })
		{
			DriveSim Sim(MakeRoad(500.0, 3.5));
			Sim.MainRoad().TheRoad.Zones.push_back(Plaza(250.0));
			const std::string Name = Type;
			Driver& D = Sim.Add(Name.c_str(), "Normal", Dir > 0 ? 100.0 : 400.0, Dir, 10.0);
			DriveSim Plain(MakeRoad(500.0, 3.5));                                    // the same drive without a plaza: where he would be anyway
			Driver& P = Plain.Add(Name.c_str(), "Normal", Dir > 0 ? 100.0 : 400.0, Dir, 10.0);
			const Seen R = Watch(Sim, D, 250.0, Dir, 200.0);
			const std::string Who = Name + " dir " + std::to_string(Dir);
			HTS_CHECK_MSG(R.bThrough, Who + " never got through, s " + std::to_string(D.S));
			HTS_CHECK_MSG(R.WorstOff < 0.3, Who + " off its booth lane by " + std::to_string(R.WorstOff));
			HTS_CHECK_MSG(R.FastestIn < 3.6, Who + " too fast " + std::to_string(R.FastestIn));
			Sim.Run(15.0);
			Plain.Run(40.0);
			HTS_CHECK_MSG(std::fabs(D.D - P.D) < 0.6, Who + " did not come back, d " + std::to_string(D.D));
		}
}

HTS_TEST(LaneZone_NobodyOvertakesAtTheBooths)
{
	DriveSim Sim(MakeRoad(900.0, 3.5));
	Sim.MainRoad().TheRoad.Zones.push_back(Plaza(300.0));
	Sim.Add("Lorry", "Normal", 200.0, 1, 2.0);
	Driver& Fast = Sim.Add("Sedan", "Rash", 170.0, 1, 12.0);
	double MaxD = -10.0;
	for (double T = 0.0; T < 90.0 && Fast.S < 360.0; T += 0.05)
	{
		Sim.Step(0.05);
		if (std::fabs(Fast.S - 300.0) < 40.0) MaxD = Max(MaxD, Fast.D);
	}
	HTS_CHECK_MSG(MaxD < -1.0, "pulled out over the island: d " + std::to_string(MaxD));
	HTS_CHECK(Sim.Collisions == 0);
}

HTS_TEST(LaneZone_ThePlazaIsHungOnTheRoadItStandsOn)
{
	RoadGraph G;
	G.Roads.push_back(StraightRoad(Vec2(0.0, 0.0), 0.0, 400.0));
	SetDefaults(G.Roads.back(), 0, "a", 0, 40.0);
	SetCrossSection(G.Roads.back(), 3.5);
	FaultList Faults;
	Network Net;
	HTS_REQUIRE(Net.Build(G, NetworkOptions(), Faults));
	LaneZone Z = Plaza(0.0);
	const int Id = Net.AddLaneZone(Vec2(250.0, 1.0), Z);
	HTS_REQUIRE(Id >= 0);
	HTS_REQUIRE(Net.RoadOf(Id).Zones.size() == 1);
	HTS_CHECK_MSG(std::fabs(Net.RoadOf(Id).Zones[0].S - 250.0) < 2.0, std::to_string(Net.RoadOf(Id).Zones[0].S));
	HTS_CHECK(Net.AddLaneZone(Vec2(250.0, 60.0), Z) < 0);                    // 60 m from any road: not hung anywhere
	HTS_CHECK(Net.AddLaneZone(Vec2(std::nan(""), 0.0), Z) < 0);
	HTS_CHECK(Net.RoadOf(Id).Zones.size() == 1);
}
