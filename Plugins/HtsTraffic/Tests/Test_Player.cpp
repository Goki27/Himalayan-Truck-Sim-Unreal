#include "HtsTest.h"

#include "HtsContact.h"
#include "HtsRoadLocator.h"
#include "HtsSpawn.h"
#include "WorldRig.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

// The player's truck on the road: the engine layer only knows where the truck is in the world; RoadLocator finds the road under it and
// turns its box into a Body, so the traffic sees the real truck (playtest 2026-10-26: a van drove inside the truck, nobody had called SetPlayer).

namespace
{
	RoadGraph OneRoad(double Length = 200.0, double HalfWidth = 3.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "one";
		G.Run = "t";
		G.DriveSide = "left";
		GraphRoad R = StraightRoad(Vec2(0.0, 0.0), 0.0, Length, 3.0);
		SetDefaults(R, 1, "Road", 2, 50.0);
		SetCrossSection(R, HalfWidth, 1.0, 1.0);
		G.Roads = { R };
		AddComponentOfAllRoads(G, true);
		return G;
	}

	RoadGraph StackedRoads()
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "stacked";
		G.Run = "t";
		G.DriveSide = "left";
		GraphRoad Low = StraightRoad(Vec2(-100.0, 0.0), 0.0, 200.0, 3.0, 0.0, 0.0);
		GraphRoad High = StraightRoad(Vec2(0.0, -100.0), Pi / 2.0, 200.0, 3.0, 0.0, 8.0);
		SetDefaults(Low, 1, "Low", 2, 50.0);
		SetDefaults(High, 2, "High", 2, 50.0);
		SetCrossSection(Low, 3.0, 1.0, 1.0);
		SetCrossSection(High, 3.0, 1.0, 1.0);
		G.Roads = { Low, High };
		AddComponentOfAllRoads(G, true);
		return G;
	}
}

HTS_TEST(Player_LocatorFindsTheRoadUnderAPoint)
{
	WorldRig R(OneRoad());
	RoadLocator L;
	L.Build(R.Net);
	RoadLocation Loc;
	HTS_REQUIRE(L.Locate(Vec2(100.0, 1.5), 0.0, -1, Loc));
	HTS_CHECK_EQ(Loc.Road, 0);
	HTS_CHECK_NEAR(Loc.S, 100.0, 0.05);
	HTS_CHECK_NEAR(Loc.D, 1.5, 0.05); // facing east the road's right is south, y +1
	HTS_REQUIRE(L.Locate(Vec2(37.0, -2.5), 0.0, -1, Loc));
	HTS_CHECK_NEAR(Loc.S, 37.0, 0.05);
	HTS_CHECK_NEAR(Loc.D, -2.5, 0.05);
}

HTS_TEST(Player_LocatorSaysNoForAPointOffTheRoad)
{
	WorldRig R(OneRoad());
	RoadLocator L;
	L.Build(R.Net);
	RoadLocation Loc;
	HTS_CHECK(L.Locate(Vec2(100.0, 5.5), 0.0, -1, Loc));   // on the verge, half width 3 + 3 m: still the road's business
	HTS_CHECK(!L.Locate(Vec2(100.0, 7.0), 0.0, -1, Loc));  // in the field
	HTS_CHECK(!L.Locate(Vec2(100.0, -40.0), 0.0, -1, Loc));
	HTS_CHECK(!L.Locate(Vec2(210.0, 0.0), 0.0, -1, Loc));  // beyond the end of the road
	HTS_CHECK(!L.Locate(Vec2(-10.0, 0.0), 0.0, -1, Loc));  // before its start
	HTS_CHECK(!L.Locate(Vec2(100.0, 0.0), 9.0, -1, Loc));  // nine metres above it (a deck over it, a cliff top)
	HTS_CHECK(!L.Locate(Vec2(NoValue, 0.0), 0.0, -1, Loc));
	HTS_CHECK(!L.Locate(Vec2(100.0, 0.0), NoValue, -1, Loc));
	HTS_CHECK(!L.Locate(Vec2(1.0e12, 1.0e12), 0.0, -1, Loc));
}

HTS_TEST(Player_NearestRoadPutsAnOffRoadTruckBackOnTheRoad)
{
	// Backspace recovery (producer, 16 Nov 2026): a truck off the road comes back to the middle of the nearest road, not upright in the field.
	WorldRig R(OneRoad());
	RoadLocator L;
	L.Build(R.Net);
	RoadLocation Loc;
	Vec3 Pos;
	HTS_REQUIRE(L.Nearest(Vec3(100.0, 20.0, 0.0), 30.0, Loc, Pos)); // 17 m off the side
	HTS_CHECK_EQ(Loc.Road, 0);
	HTS_CHECK_NEAR(Loc.S, 100.0, 0.05);
	HTS_CHECK_NEAR(Loc.D, 0.0, 1e-9);
	HTS_CHECK_NEAR(Pos.X, 100.0, 0.05);
	HTS_CHECK_NEAR(Pos.Y, 0.0, 0.05);
	HTS_CHECK_NEAR(Pos.Z, 0.0, 1e-6);
	// height is no limit: a truck 200 m down the slope is recovered to the road above it (the map distance is what counts)
	HTS_REQUIRE(L.Nearest(Vec3(40.0, -10.0, -200.0), 30.0, Loc, Pos));
	HTS_CHECK_EQ(Loc.Road, 0);
	HTS_CHECK_NEAR(Loc.S, 40.0, 0.05);
	HTS_CHECK_NEAR(Pos.Z, 0.0, 1e-6);
	// at the end of the road the nearest point is the end, not the centre line carried on into the field
	HTS_REQUIRE(L.Nearest(Vec3(220.0, 0.0, 0.0), 30.0, Loc, Pos));
	HTS_CHECK_NEAR(Loc.S, 200.0, 0.05);
	HTS_CHECK_NEAR(Pos.X, 200.0, 0.05);
	// no road within reach, broken input, and a locator never built: false, no crash
	HTS_CHECK(!L.Nearest(Vec3(100.0, 40.0, 0.0), 30.0, Loc, Pos));
	HTS_CHECK(!L.Nearest(Vec3(NoValue, 0.0, 0.0), 30.0, Loc, Pos));
	HTS_CHECK(!L.Nearest(Vec3(100.0, 0.0, NoValue), 30.0, Loc, Pos));
	HTS_CHECK(!L.Nearest(Vec3(100.0, 0.0, 0.0), 0.0, Loc, Pos));
	HTS_CHECK(!L.Nearest(Vec3(1.0e12, 1.0e12, 0.0), 30.0, Loc, Pos));
	RoadLocator Empty;
	HTS_CHECK(!Empty.Nearest(Vec3(100.0, 0.0, 0.0), 30.0, Loc, Pos));
}

HTS_TEST(Player_NearestRoadTakesTheRoadAtTheTrucksLevel)
{
	// two roads cross on the map at 8 m apart in height: a truck on the low road's line belongs to the low road, one on the high road's line to the high
	WorldRig R(StackedRoads());
	RoadLocator L;
	L.Build(R.Net);
	RoadLocation Loc;
	Vec3 Pos;
	HTS_REQUIRE(L.Nearest(Vec3(0.0, 0.0, 0.2), 30.0, Loc, Pos));
	HTS_CHECK_EQ(Loc.Road, 0);
	HTS_CHECK_NEAR(Pos.Z, 0.0, 1e-6);
	HTS_REQUIRE(L.Nearest(Vec3(0.0, 0.0, 8.1), 30.0, Loc, Pos));
	HTS_CHECK_EQ(Loc.Road, 1);
	HTS_CHECK_NEAR(Pos.Z, 8.0, 1e-6);
}

HTS_TEST(Player_NearestRoadHeadingFollowsTheRoadAndItsGrade)
{
	// the Backspace recovery needs the way to face on the road it comes back to (16 Nov 2026): the heading follows the way the truck
	// pointed, and the pitch follows the climb, so the game module asks the core instead of reaching for Road and Network internals
	RoadGraph G;
	G.Version = 1;
	G.Region = "graded";
	G.Run = "t";
	G.DriveSide = "left";
	GraphRoad Rd = StraightRoad(Vec2(0.0, 0.0), 0.0, 200.0, 3.0, 0.05); // rises 5 % towards +s
	SetDefaults(Rd, 1, "Road", 2, 50.0);
	SetCrossSection(Rd, 3.0, 1.0, 1.0);
	G.Roads = { Rd };
	AddComponentOfAllRoads(G, true);
	WorldRig W(G);
	RoadLocator L;
	L.Build(W.Net);
	double Yaw = 9.0, Pitch = 9.0;
	HTS_REQUIRE(L.NearestRoadHeading(0, 100.0, Vec2(1.0, 0.0), Yaw, Pitch));
	HTS_CHECK_NEAR(Yaw, 0.0, 1e-6);
	HTS_CHECK_NEAR(Pitch, std::atan(0.05), 1e-6); // nose up the way the road climbs
	HTS_REQUIRE(L.NearestRoadHeading(0, 100.0, Vec2(-1.0, 0.0), Yaw, Pitch));
	HTS_CHECK_NEAR(std::fabs(Yaw), Pi, 1e-6);
	HTS_CHECK_NEAR(Pitch, -std::atan(0.05), 1e-6); // nose down the other way
	HTS_REQUIRE(L.NearestRoadHeading(0, 100.0, Vec2(0.0, 0.0), Yaw, Pitch)); // no facing at all: the road's own way
	HTS_CHECK_NEAR(Yaw, 0.0, 1e-6);
	// no such road, a number that is not a number, a locator never built: false, no crash
	HTS_CHECK(!L.NearestRoadHeading(7, 100.0, Vec2(1.0, 0.0), Yaw, Pitch));
	HTS_CHECK(!L.NearestRoadHeading(0, NoValue, Vec2(1.0, 0.0), Yaw, Pitch));
	HTS_CHECK(!L.NearestRoadHeading(0, 100.0, Vec2(NoValue, 0.0), Yaw, Pitch));
	RoadLocator Empty;
	HTS_CHECK(!Empty.NearestRoadHeading(0, 100.0, Vec2(1.0, 0.0), Yaw, Pitch));
}

HTS_TEST(Player_NearestRoadHeadingKeepsAOneWayRoadsAllowedWay)
{
	// a truck pointing against a one-way road comes back facing the way the road allows
	RoadGraph G;
	G.Version = 1;
	G.Region = "oneway";
	G.Run = "t";
	G.DriveSide = "left";
	GraphRoad Rd = StraightRoad(Vec2(0.0, 0.0), 0.0, 200.0, 3.0);
	SetDefaults(Rd, 1, "OneWay", 2, 50.0);
	SetCrossSection(Rd, 3.0, 1.0, 1.0);
	Rd.OneWay = 1;
	Rd.LanesFwd = 1;
	Rd.LanesBwd = 0;
	G.Roads = { Rd };
	AddComponentOfAllRoads(G, true);
	WorldRig W(G);
	RoadLocator L;
	L.Build(W.Net);
	double Yaw = 9.0, Pitch = 9.0;
	HTS_REQUIRE(L.NearestRoadHeading(0, 100.0, Vec2(-1.0, 0.0), Yaw, Pitch)); // the truck pointed the way it may not go
	HTS_CHECK_NEAR(Yaw, 0.0, 1e-6); // still the allowed way
}

HTS_TEST(Player_LocatorTakesTheRoadAtTheTrucksHeight)
{
	WorldRig R(StackedRoads());
	RoadLocator L;
	L.Build(R.Net);
	RoadLocation Loc;
	HTS_REQUIRE(L.Locate(Vec2(0.0, 0.0), 0.2, -1, Loc));
	HTS_CHECK_EQ(Loc.Road, 0);
	HTS_REQUIRE(L.Locate(Vec2(0.0, 0.0), 8.1, -1, Loc));
	HTS_CHECK_EQ(Loc.Road, 1);
	HTS_CHECK_NEAR(Loc.S, 100.0, 0.05);
}

HTS_TEST(Player_LocatorFindsTheJunctionPath)
{
	WorldRig R(MakeTJunction());
	RoadLocator L;
	L.Build(R.Net);
	const int K = R.Net.NetConnectorOfGraph(R.Conn(2, 0)); // the minor arm into the west arm: a turn through the pad
	HTS_REQUIRE(K >= 0);
	const int Path = R.Net.Connector(K).PathRoadId;
	const Road& PathRoad = R.Net.RoadOf(Path);
	const Vec3 Mid = PathRoad.Pos(0.5 * PathRoad.Length(), 0.0);
	RoadLocation Loc;
	HTS_REQUIRE(L.Locate(Mid.XY(), Mid.Z, Path, Loc));
	HTS_CHECK_EQ(Loc.Road, Path); // on a tie the road it was on last frame wins
	HTS_CHECK_NEAR(Loc.D, 0.0, 0.05);
	// and every arm far from the pad is found as itself
	for (int Rd = 0; Rd < R.Net.GraphRoadCount(); ++Rd)
	{
		const Vec3 P = R.Net.RoadOf(Rd).Pos(100.0, -1.0);
		HTS_REQUIRE(L.Locate(P.XY(), P.Z, -1, Loc));
		HTS_CHECK_EQ(Loc.Road, Rd);
	}
}

HTS_TEST(Player_BodyFacesTheWayTheTruckFacesAndKeepsItWhenReversing)
{
	WorldRig R(OneRoad());
	RoadLocator L;
	L.Build(R.Net);
	Body B;
	HTS_REQUIRE(L.MakePlayerBody(Vec2(80.0, -1.7), 0.0, Vec2(1.0, 0.0), Vec2(10.0, 0.0), 4.8, 1.5, -1, B));
	HTS_CHECK(B.bIsPlayer);
	HTS_CHECK_EQ(B.AgentId, -1);
	HTS_CHECK_EQ(B.Road, 0);
	HTS_CHECK_EQ(B.Dir, 1);
	HTS_CHECK_NEAR(B.VAlong, 10.0, 1e-6);
	HTS_CHECK_NEAR(B.S, 80.0, 0.05);
	HTS_CHECK_NEAR(B.D, -1.7, 0.05);
	HTS_CHECK_NEAR(B.HalfLen, 4.8, 1e-6);
	HTS_CHECK_NEAR(B.HalfWidth, 1.5, 1e-6);

	HTS_REQUIRE(L.MakePlayerBody(Vec2(80.0, 1.7), 0.0, Vec2(-1.0, 0.0), Vec2(-10.0, 0.0), 4.8, 1.5, -1, B)); // westbound in its own lane
	HTS_CHECK_EQ(B.Dir, -1);
	HTS_CHECK_NEAR(B.VAlong, -10.0, 1e-6);

	HTS_REQUIRE(L.MakePlayerBody(Vec2(80.0, -1.7), 0.0, Vec2(1.0, 0.0), Vec2(-2.0, 0.0), 4.8, 1.5, -1, B)); // faces east, reverses
	HTS_CHECK_EQ(B.Dir, 1);
	HTS_CHECK_NEAR(B.VAlong, -2.0, 1e-6);
}

HTS_TEST(Player_BodyOfATruckTurnedAcrossTheRoadTakesItsRealFootprint)
{
	WorldRig R(OneRoad());
	RoadLocator L;
	L.Build(R.Net);
	Body B;
	const double A = Pi / 6.0; // 30 degrees across the road
	HTS_REQUIRE(L.MakePlayerBody(Vec2(80.0, 0.0), 0.0, Vec2(std::cos(A), std::sin(A)), Vec2(0.0, 0.0), 4.8, 1.5, -1, B));
	HTS_CHECK_NEAR(B.HalfLen, 4.8 * std::cos(A) + 1.5 * std::sin(A), 1e-3);
	HTS_CHECK_NEAR(B.HalfWidth, 4.8 * std::sin(A) + 1.5 * std::cos(A), 1e-3);
	HTS_REQUIRE(L.MakePlayerBody(Vec2(80.0, 0.0), 0.0, Vec2(0.0, 1.0), Vec2(0.0, 0.0), 4.8, 1.5, -1, B)); // square across: the length becomes the width
	HTS_CHECK_NEAR(B.HalfLen, 1.5, 1e-3);
	HTS_CHECK_NEAR(B.HalfWidth, 4.8, 1e-3);
	HTS_CHECK(!L.MakePlayerBody(Vec2(80.0, 0.0), 0.0, Vec2(0.0, 0.0), Vec2(0.0, 0.0), 4.8, 1.5, -1, B) || (B.Dir == 1 || B.Dir == -1)); // no facing: never a third value
	HTS_CHECK(!L.MakePlayerBody(Vec2(80.0, 0.0), 0.0, Vec2(1.0, 0.0), Vec2(0.0, 0.0), NoValue, 1.5, -1, B));
	HTS_CHECK(!L.MakePlayerBody(Vec2(80.0, 0.0), 0.0, Vec2(1.0, 0.0), Vec2(NoValue, 0.0), 4.8, 1.5, -1, B));
}

HTS_TEST(Player_LocatorBeforeBuildSaysNo)
{
	RoadLocator L;
	RoadLocation Loc;
	Body B;
	HTS_CHECK(!L.Locate(Vec2(0.0, 0.0), 0.0, -1, Loc));
	HTS_CHECK(!L.MakePlayerBody(Vec2(0.0, 0.0), 0.0, Vec2(1.0, 0.0), Vec2(0.0, 0.0), 4.8, 1.5, -1, B));
}

namespace
{
	/** A car comes up behind the player's truck standing in its lane; the truck is fed in every step the way the engine layer does it, from its world position only. */
	struct BehindRun
	{
		int Contacts = 0;
		double Gap = -1.0;   // bumper to bumper at the end, metres (negative = the car is ahead of the truck)
		double CarV = -1.0;
		bool bCarThere = false;
		bool bPassed = false; // the car is wholly ahead of the truck
	};

	BehindRun CarComesUpBehindTheTruck(bool bRegisterPlayer, double TruckSpeed)
	{
		WorldRig R(OneRoad(600.0));
		RoadLocator L;
		L.Build(R.Net);
		const double LaneD = R.Net.LaneCoreD(0, 1, 0, 150.0);
		const int Car = R.W.Spawn(0, 1, 20.0, R.Type("Hatchback"), R.Pers("Normal"), 12.0);
		BehindRun Out;
		if (Car <= 0) return Out;
		double TruckX = 150.0;
		int Hint = -1;
		for (int Step = 0; Step < 600; ++Step) // 30 s
		{
			TruckX += TruckSpeed * 0.05;
			if (bRegisterPlayer)
			{
				Body Pl;
				if (L.MakePlayerBody(Vec2(TruckX, LaneD), 0.0, Vec2(1.0, 0.0), Vec2(TruckSpeed, 0.0), 4.8, 1.5, Hint, Pl))
				{
					R.W.SetPlayer(Pl);
					Hint = Pl.Road;
				}
				else R.W.ClearPlayer();
			}
			R.W.Step(0.05);
			if (const WorldVehicle* V = R.W.Find(Car))
			{
				const double CarFront = V->Brain.S + V->Brain.Type->Length * 0.5;
				const double CarRear = V->Brain.S - V->Brain.Type->Length * 0.5;
				const double TruckRear = TruckX - 4.8;
				// a real overlap of the two bodies, not just "my nose is past his tail": after a clean pass the car is ahead for the
				// rest of the run, and that is not a contact (it is the pass the standing-player rule now allows)
				if (CarFront > TruckRear && CarRear < TruckX + 4.8 && std::fabs(V->Brain.D - LaneD) < 1.5 + V->Brain.Type->Width * 0.5) ++Out.Contacts;
				Out.bPassed = CarRear > TruckX + 4.8;
			}
		}
		if (const WorldVehicle* V = R.W.Find(Car))
		{
			Out.bCarThere = true;
			Out.Gap = (TruckX - 4.8) - (V->Brain.S + V->Brain.Type->Length * 0.5);
			Out.CarV = V->Brain.V;
		}
		return Out;
	}
}

namespace
{
	struct PassRun
	{
		int Contacts = 0;      // the world's own count: every pair with the player's truck that overlapped
		double Deepest = 0.0;
		bool bPassed = false;  // the vehicle got ahead of the truck
	};

	/** A vehicle of TypeName comes up behind the registered truck (standing, or crawling at TruckSpeed), the truck in its lane at TruckD. 40 s. */
	PassRun ComesUpBehindTheTruck(const char* TypeName, double TruckSpeed, double TruckD, double RoadHalfWidth = 3.0)
	{
		WorldRig R(OneRoad(800.0, RoadHalfWidth));
		RoadLocator L;
		L.Build(R.Net);
		PassRun Out;
		const int Id = R.W.Spawn(0, 1, 20.0, R.Type(TypeName), R.Pers("Normal"), 12.0);
		if (Id <= 0) return Out;
		double TruckX = 150.0;
		int Hint = -1;
		for (int Step = 0; Step < 800; ++Step)
		{
			TruckX += TruckSpeed * 0.05;
			Body Pl;
			if (L.MakePlayerBody(Vec2(TruckX, TruckD), 0.0, Vec2(1.0, 0.0), Vec2(TruckSpeed, 0.0), 4.8, 1.5, Hint, Pl)) { R.W.SetPlayer(Pl); Hint = Pl.Road; }
			R.W.Step(0.05);
			const WorldVehicle* V = R.W.Find(Id);
			if (V == nullptr) { Out.bPassed = true; break; } // left the road at its far end: it got past
			if (V->Brain.S - V->Brain.Type->Length * 0.5 > TruckX + 4.8) Out.bPassed = true;
		}
		Out.Contacts = R.W.Stats().Contacts;
		Out.Deepest = R.W.Stats().DeepestContact;
		return Out;
	}
}

HTS_TEST(Player_AMotorbikeNeverRidesIntoTheTruck)
{
	// regression of the second playtest round (2026-10-26, leg nainital_kainchi t105: a motorbike overlapping the truck's rear right). A bike
	// filters past where there is room (two-wheeler lane split, D44) but never through the truck: the truck in mid lane, at the left edge, on a
	// narrow road, standing and crawling.
	const double Lane = -1.5; // the left lane's centre on a 6 m road, going with the road
	for (const double TruckSpeed : { 0.0, 2.5 })
		for (const double TruckD : { Lane, -2.0, -1.0 })
			for (const double HalfWidth : { 3.0, 2.4 })
			{
				const PassRun P = ComesUpBehindTheTruck("Motorbike", TruckSpeed, TruckD, HalfWidth);
				HTS_CHECK_MSG(P.Contacts == 0, "the bike touched the truck (speed " + Show(TruckSpeed) + ", truck d " + Show(TruckD) + ", road half width " + Show(HalfWidth) + "): " +
					Show(P.Contacts) + " contact(s), deepest " + Show(P.Deepest) + " m");
			}
	// and a car the same way (the van of the first round, shot_87)
	for (const double TruckSpeed : { 0.0, 2.5 })
	{
		const PassRun P = ComesUpBehindTheTruck("Hatchback", TruckSpeed, Lane);
		HTS_CHECK_MSG(P.Contacts == 0, "the car touched the truck at speed " + Show(TruckSpeed) + ": deepest " + Show(P.Deepest) + " m");
	}
}

HTS_TEST(Player_ACarStopsBehindTheTruckItIsToldAbout)
{
	const BehindRun Blind = CarComesUpBehindTheTruck(false, 0.0);
	HTS_CHECK_MSG(Blind.Contacts > 0, "without SetPlayer the car should have driven into the standing truck (the playtest bug), contacts " + Show(Blind.Contacts));
	const BehindRun Told = CarComesUpBehindTheTruck(true, 0.0);
	HTS_REQUIRE(Told.bCarThere);
	HTS_CHECK_MSG(Told.Contacts == 0, "the car drove into the truck " + Show(Told.Contacts) + " steps");
	// told about the truck it neither drives into it nor freezes behind it for ever: it stops behind it, or (a standing player is an
	// obstacle after 3 s) it goes round it on this 6 m road (1 Nov 2026)
	HTS_CHECK_MSG(Told.bPassed || (Told.Gap > 0.5 && Told.Gap < 15.0), "stopped behind at a sane gap or passed: gap " + Show(Told.Gap) + " passed " + (Told.bPassed ? "yes" : "no"));
	HTS_CHECK_MSG(Told.bPassed || std::fabs(Told.CarV) < 0.3, "standing if it did not pass: v " + Show(Told.CarV));
}

HTS_TEST(Player_ACarFollowsASlowTruckWithoutTouchingIt)
{
	const BehindRun Told = CarComesUpBehindTheTruck(true, 3.0); // a loaded truck crawling up a grade at 11 km/h
	HTS_CHECK_MSG(Told.Contacts == 0, "contacts " + Show(Told.Contacts));
	HTS_CHECK_MSG(!Told.bCarThere || Told.Gap > 0.5, "gap " + Show(Told.Gap)); // it may also have overtaken
}

namespace
{
	/** One road that runs east, turns about on a semicircle of radius Radius and comes back west: the two legs lie 2 x Radius apart.
	 *  Turn +1 bends towards +y (the road's right: the left-hand lane is the outside), -1 towards -y (the left-hand lane is the inside). */
	RoadGraph Hairpin(double Radius, double HalfWidth, double Turn = 1.0)
	{
		GraphRoad East = StraightRoad(Vec2(0.0, 0.0), 0.0, 100.0, 2.0);
		GraphRoad Bend = ArcRoad(Vec2(100.0, Turn * Radius), Radius, -Turn * Pi / 2.0, Turn * Pi, 1.0);
		GraphRoad West = StraightRoad(Vec2(100.0, 2.0 * Turn * Radius), Pi, 100.0, 2.0);
		GraphRoad R = East;
		for (const GraphRoad* Part : { &Bend, &West })
			for (size_t I = 1; I < Part->S.size(); ++I)
			{
				R.S.push_back(R.S.back() + (Vec2(Part->X[I], Part->Y[I]) - Vec2(Part->X[I - 1], Part->Y[I - 1])).Length());
				R.X.push_back(Part->X[I]);
				R.Y.push_back(Part->Y[I]);
				R.Z.push_back(0.0);
				R.Hdg.push_back(Part->Hdg[I]);
				R.Curv.push_back(Part->Curv[I]);
				R.Grade.push_back(0.0);
			}
		SetDefaults(R, 1, "Hairpin", 4, 20.0);
		SetCrossSection(R, HalfWidth, 0.5, 0.5);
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

HTS_TEST(Player_LocatorKeepsTheLegsOfATightHairpinApart)
{
	// break test: the legs of a squeezed hairpin are closer together than the coarse sample stride of Road::NearestIndex (16 m)
	for (const double Radius : { 4.0, 7.0, 14.0 })
	{
		WorldRig R(Hairpin(Radius, 2.5));
		RoadLocator L;
		L.Build(R.Net);
		const Road& Rd = R.Net.RoadOf(0);
		const double Back = 100.0 + Pi * Radius; // s where the west leg starts
		int Wrong = 0, Missed = 0;
		for (double X = 1.0; X < 99.0; X += 0.7)
		{
			for (const int Leg : { 0, 1 })
			{
				const double S = Leg == 0 ? X : Back + (100.0 - X);
				const Vec3 P = Rd.Pos(S, -1.2); // in the left lane of its own leg
				RoadLocation Loc;
				if (!L.Locate(P.XY(), 0.0, -1, Loc)) { ++Missed; continue; }
				if (std::fabs(Loc.S - S) > 0.3 || std::fabs(Loc.D + 1.2) > 0.3) ++Wrong;
			}
		}
		HTS_CHECK_MSG(Missed == 0 && Wrong == 0, "radius " + Show(Radius) + ": " + Show(Missed) + " points missed, " + Show(Wrong) + " put on the wrong leg");
	}
}

namespace
{
	struct HairpinRun
	{
		int Overlaps = 0;          // steps the bus's box and the truck's box overlapped in the world (what the screen shows)
		double Deepest = 0.0;      // how far into each other, metres (the smallest push that parts them)
		double Closest = Unlimited;
		std::string AtDeepest;
		bool bBusThere = false;
		bool bPassed = false;       // it got past the truck (or left the road at the far end)
	};

	/** How far box A must move to part from B (0: apart): the smallest overlap over the four axes of the two boxes. */
	double Penetration(const ContactBox& A, const ContactBox& B)
	{
		double Least = Unlimited;
		for (const Vec2& Ax : { A.Forward, A.Forward.Right(), B.Forward, B.Forward.Right() })
		{
			const auto Reach = [&](const ContactBox& X) { return X.HalfLen * std::fabs(X.Forward.Dot(Ax)) + X.HalfWidth * std::fabs(X.Forward.Right().Dot(Ax)); };
			Least = std::min(Least, Reach(A) + Reach(B) - std::fabs((B.Centre - A.Centre).Dot(Ax)));
		}
		return std::max(0.0, Least);
	}

	void NoteDeepest(HairpinRun& Out, double Pen, const WorldVehicle& V, double TruckS, double TruckD, double Now, const char* Role)
	{
		Out.Deepest = Pen;
		Out.AtDeepest = " (t " + Show(Now) + ": bus s " + Show(V.Brain.S) + " d " + Show(V.Brain.D) + " v " + Show(V.Brain.V) + " role " + Role + ", truck s " + Show(TruckS) + " d " + Show(TruckD) + ")";
	}

	/** The player's truck stands in its lane of a hairpin at Fraction of the bend, along the road there (a rigid box laid on the bend, as the
	 *  engine draws it); a hill bus comes down the other leg the other way (or up behind it, bSameWay). 40 s, the world's boxes checked every step. */
	HairpinRun BusMeetsTheTruckOnAHairpin(double Radius, double HalfWidth, double Turn, double Fraction, bool bSameWay, const char* TypeName = "Hill bus", bool bHalves = false)
	{
		WorldRig R(Hairpin(Radius, HalfWidth, Turn));
		RoadLocator L;
		L.Build(R.Net);
		HairpinRun Out;
		const Road& Rd = R.Net.RoadOf(0);
		const double TruckS = 100.0 + Pi * Radius * Fraction;
		const double TruckD = R.Net.LaneCoreD(0, 1, 0, TruckS);
		const Vec3 TruckP = Rd.Pos(TruckS, TruckD);
		const Vec2 TruckF = Rd.Tangent(TruckS);
		const ContactBox Truck{ TruckP.XY(), TruckF, 4.8, 1.25, Vec2(0.0, 0.0) };
		const double Far = 100.0 + Pi * Radius + 60.0;
		const int Bus = bSameWay ? R.W.Spawn(0, 1, 40.0, R.Type(TypeName), R.Pers("Normal"), 8.0) : R.W.Spawn(0, -1, Far, R.Type(TypeName), R.Pers("Normal"), 8.0);
		if (Bus <= 0) return Out;
		int Hint = -1;
		for (int Step = 0; Step < 800; ++Step)
		{
			Body Pl;
			std::vector<Body> Halves;
			const bool bOn = bHalves ? L.MakePlayerParts(TruckP.XY(), TruckP.Z, TruckF, Vec2(0.0, 0.0), 4.8, 1.25, Hint, Halves) > 0 && L.MergePlayerParts(Halves, Pl)
				: L.MakePlayerBody(TruckP.XY(), TruckP.Z, TruckF, Vec2(0.0, 0.0), 4.8, 1.25, Hint, Pl);
			if (bOn) { R.W.SetPlayer(Pl); Hint = Pl.Road; }
			R.W.Step(0.05);
			const WorldVehicle* V = R.W.Find(Bus);
			if (V == nullptr) { Out.bPassed = Out.bBusThere; break; }
			Out.bBusThere = true;
			const double Past = bSameWay ? V->Brain.S - V->Brain.Type->Length * 0.5 - (TruckS + 4.8) : (TruckS - 4.8) - (V->Brain.S + V->Brain.Type->Length * 0.5);
			if (Past > 0.0) Out.bPassed = true;
			const VehiclePose P = R.W.PoseOf(*V);
			const ContactBox B{ P.Position.XY(), P.Forward, V->Brain.Type->Length * 0.5, V->Brain.Type->Width * 0.5, Vec2(0.0, 0.0) };
			const double Pen = Penetration(Truck, B);
			if (Pen > 0.0) { ++Out.Overlaps; if (Pen > Out.Deepest) NoteDeepest(Out, Pen, *V, TruckS, TruckD, R.W.Now(), ToString(R.W.Director().PlanFor(Bus).Role)); }
			Out.Closest = std::min(Out.Closest, (B.Centre - Truck.Centre).Length());
			if (!HtsTest::Setting("trace").empty() && Step % 20 == 0)
				std::printf("    t %.1f %s s %.1f d %.2f v %.1f %s | plan %s %s | player hw %.2f\n", R.W.Now(), TypeName, V->Brain.S, V->Brain.D, V->Brain.V, ToString(V->Brain.State),
					ToString(R.W.Director().PlanFor(Bus).Role), R.W.Director().PlanFor(Bus).Why.c_str(), Pl.HalfWidth);
		}
		return Out;
	}
}

HTS_TEST(Player_BodyOnABendTakesTheSwingOfItsCorners)
{
	// a straight 9.6 m truck laid on the 10 m hairpin's inner lane: its corners stand sqrt((r + w)^2 + L^2) - (r + w) out of the lane arc
	WorldRig R(Hairpin(10.0, 3.5, -1.0));
	RoadLocator L;
	L.Build(R.Net);
	const Road& Rd = R.Net.RoadOf(0);
	const double S = 100.0 + Pi * 5.0, D = R.Net.LaneCoreD(0, 1, 0, S);
	const Vec3 P = Rd.Pos(S, D);
	Body B;
	HTS_REQUIRE(L.MakePlayerBody(P.XY(), P.Z, Rd.Tangent(S), Vec2(0.0, 0.0), 4.8, 1.25, -1, B));
	const double Rw = 10.0 - std::fabs(D) + 1.25;
	HTS_CHECK_NEAR(B.HalfWidth, 1.25 + std::sqrt(Rw * Rw + 4.8 * 4.8) - Rw, 0.1); // the locator's s is good to ~0.1 m: a turn of ~0.5 degree on this bend
	HTS_CHECK_NEAR(B.HalfLen, 4.8, 0.05);
	// on the straight before the bend: the plain box
	const Vec3 Q = Rd.Pos(40.0, D);
	HTS_REQUIRE(L.MakePlayerBody(Q.XY(), Q.Z, Rd.Tangent(40.0), Vec2(0.0, 0.0), 4.8, 1.25, -1, B));
	HTS_CHECK_NEAR(B.HalfWidth, 1.25, 1e-3);
}

HTS_TEST(Player_ABusNeverDrivesIntoTheTruckOnAHairpin)
{
	// third playtest round (2026-10-26, leg nainital_kainchi s09): the new city bus and the player's truck overlapped on a hairpin, the bus at
	// 0 km/h with its body inside the truck. A bus meeting a standing truck on a tight bend must stop or wait, never pass through it.
	int Cases = 0;
	for (const double Radius : { 10.0, 14.0 })
		for (const double HalfWidth : { 3.0, 3.5 })
			for (const double Turn : { 1.0, -1.0 })
				for (const double Fraction : { 0.1, 0.5, 0.9 })
					for (const bool bSameWay : { false, true })
					{
						const HairpinRun H = BusMeetsTheTruckOnAHairpin(Radius, HalfWidth, Turn, Fraction, bSameWay);
						++Cases;
						HTS_CHECK_MSG(H.bBusThere, "no bus (radius " + Show(Radius) + ")");
						HTS_CHECK_MSG(H.Overlaps == 0, std::string(bSameWay ? "a bus behind" : "an oncoming bus") + " went into the truck on a hairpin of radius " + Show(Radius) +
							", road half width " + Show(HalfWidth) + ", turn " + Show(Turn) + ", truck at " + Show(Fraction) + " of the bend: " + Show(H.Overlaps) +
							" steps, deepest " + Show(H.Deepest) + " m" + H.AtDeepest);
					}
	HTS_CHECK_EQ(Cases, 48);
}

HTS_TEST(Player_TheHairpinRuleStillLetsTrafficPassWhereThereIsRoom)
{
	// break test of the bend allowance on the player's truck (HtsRoadLocator MakePlayerBody): it must not turn every bend into a wall. A
	// bus gets past on a gentle bend, a car and a motorbike even on the 10 m hairpin of a 7 m road; nothing ever overlaps, on any bend.
	// Phase 3 (30 Oct 2026): the bus needs a 7.5 m road past the truck standing mid-lane on the 60 m bend: on 7.0 m, with the design margins of
	// Docs/TRAFFIC_RIGHT_OF_WAY.md (mirrors, 0.3 m walking clearance, 0.2 m edge) and its swept band, it misses by 0.07 m (RoomLeft), so it waits
	// (the old squeeze let it through at a smaller clearance)
	for (const char* Type : { "Hill bus", "Hatchback", "Motorbike" })
		for (const double Radius : { 10.0, 25.0, 60.0 })
			for (const double HalfWidth : { 3.0, 3.5, 3.75 })
				for (const double Turn : { 1.0, -1.0 })
				{
					const HairpinRun H = BusMeetsTheTruckOnAHairpin(Radius, HalfWidth, Turn, 0.5, false, Type);
					const std::string Where = std::string(Type) + " on a bend of radius " + Show(Radius) + ", road half width " + Show(HalfWidth) + ", turn " + Show(Turn);
					HTS_CHECK_MSG(H.Overlaps == 0, Where + ": into the truck " + Show(H.Overlaps) + " steps, deepest " + Show(H.Deepest) + " m" + H.AtDeepest);
					const bool bRoom = HalfWidth >= 3.5 && (std::string(Type) != "Hill bus" || (Radius >= 60.0 && HalfWidth >= 3.75));
					if (bRoom) HTS_CHECK_MSG(H.bPassed, Where + ": did not get past the truck where there is room");
				}
}

HTS_TEST(Player_ATruckDrivingThroughAJunctionIsNeverLost)
{
	// break test: every junction turn of three junction kinds, driven in 0.25 m steps from the arm through the pad into the next arm with the
	// road it was on last as the hint (what the engine layer does every frame): the truck must be on some road at every step
	const std::vector<RoadGraph> Graphs = { MakeTJunction(), MakeCrossRoads(), MakeFiveArm() };
	int Steps = 0, Lost = 0, Turns = 0;
	std::string FirstLost;
	for (const RoadGraph& Gr : Graphs)
	{
		WorldRig R{ RoadGraph(Gr) };
		RoadLocator L;
		L.Build(R.Net);
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
		{
			const NetConnector& C = R.Net.Connector(K);
			const Road& From = R.Net.RoadOf(C.FromRoad);
			const Road& Path = R.Net.RoadOf(C.PathRoadId);
			const Road& To = R.Net.RoadOf(C.ToRoad);
			const int FromDir = C.FromEnd == 1 ? 1 : -1, ToDir = C.ToEnd == 0 ? 1 : -1;
			std::vector<Vec3> Track;
			for (double U = 30.0; U >= 0.0; U -= 0.25) Track.push_back(From.Pos(FromDir > 0 ? From.Length() - U : U, 0.0));
			for (double S = 0.0; S <= Path.Length(); S += 0.25) Track.push_back(Path.Pos(S, 0.0));
			for (double U = 0.0; U <= 30.0; U += 0.25) Track.push_back(To.Pos(ToDir > 0 ? U : To.Length() - U, 0.0));
			int Hint = -1;
			for (const Vec3& P : Track)
			{
				++Steps;
				RoadLocation Loc;
				if (L.Locate(P.XY(), P.Z, Hint, Loc)) { Hint = Loc.Road; continue; }
				if (Lost++ == 0) FirstLost = "connector " + std::to_string(K) + " at " + Show(P.X) + ", " + Show(P.Y);
			}
			++Turns;
		}
	}
	HTS_CHECK(Turns > 30);
	HTS_CHECK_MSG(Lost == 0, Show(Lost) + " of " + Show(Steps) + " steps on no road, first: " + FirstLost);
}

namespace
{
	/** A car drives into a T junction; once it is on the junction path, a body (an obstacle, or the player's truck) is laid on top of it.
	 *  Returns the contacts the world counted. Crashed (read Vehicles[-1]) before the fix of 2026-10-26: the "at its line" statistic took
	 *  the side of a contact that is not on a junction path for a vehicle, and an obstacle or the player is none. */
	int ContactsOfACarOnAJunctionPath(bool bPlayer)
	{
		WorldRig R(MakeTJunction());
		const int K = R.Conn(2, 0); // the minor arm into the west arm
		const int NetK = R.Net.NetConnectorOfGraph(K);
		if (K < 0 || NetK < 0) return -1;
		const int PathRoad = R.Net.Connector(NetK).PathRoadId;
		const int Car = R.W.Spawn(2, -1, 12.0, R.Type("Hatchback"), R.Pers("Normal"), 6.0, 0, { K });
		if (Car <= 0) return -1;
		for (int Step = 0; Step < 400; ++Step)
		{
			const WorldVehicle* V = R.W.Find(Car);
			if (V == nullptr) return -1;
			if (V->Brain.RoadId == PathRoad)
			{
				Body B;
				B.Road = PathRoad;
				B.S = V->Brain.S;
				B.D = V->Brain.D;
				B.Dir = V->Brain.Dir;
				B.HalfLen = 2.0;
				B.HalfWidth = 1.0;
				if (bPlayer)
				{
					B.bIsPlayer = true;
					R.W.SetPlayer(B);
				}
				else R.W.AddObstacle(B);
				R.W.Step(0.05);
				R.W.Step(0.05);
				return R.W.Stats().Contacts;
			}
			R.W.Step(0.05);
		}
		return -1;
	}
}

HTS_TEST(Player_ACarOnAJunctionPathTouchingAnObstacleOrThePlayerIsCountedNotACrash)
{
	// regression (a heap overflow the address sanitizer found, 2026-10-26): run this one under HTS_ASAN=1 too
	const int WithObstacle = ContactsOfACarOnAJunctionPath(false);
	const int WithPlayer = ContactsOfACarOnAJunctionPath(true);
	HTS_CHECK_MSG(WithObstacle >= 1, "the car never reached the junction path, or the contact with the obstacle was not counted: " + Show(WithObstacle));
	HTS_CHECK_MSG(WithPlayer >= 1, "the car never reached the junction path, or the contact with the player was not counted: " + Show(WithPlayer));
}

namespace
{
	struct GuardRun
	{
		bool bReleased = false;          // the guard held the car for its whole patience and let it go
		double HeldFor = 0.0;            // the longest guard hold seen, seconds
		double StoodFor = 0.0;           // the longest the car stood (under 0.3 m/s) at a stretch, seconds: by the guard or by its own following rule
		double FastestInConflict = 0.0;  // the car's top speed while let go AND still in a predicted conflict with the truck
		int Contacts = 0;
	};

	/** A car turns out of the minor arm of a T junction; a body stands on arm TruckRoad at s TruckS (the pad end is s 0), d TruckD, with the
	 *  given footprint: the player's truck (bPlayer) or a standing obstacle (a wreck, a rock fall). 45 s. */
	GuardRun GuardHoldsACarForABody(bool bPlayer, int TruckRoad, double TruckS, double TruckD, double HalfLen, double HalfWidth)
	{
		WorldRig R(MakeTJunction());
		GuardRun Out;
		const int K = R.Conn(2, 0);
		if (K < 0) return Out;
		const int Car = R.W.Spawn(2, -1, 40.0, R.Type("Hatchback"), R.Pers("Normal"), 8.0, 0, { K });
		if (Car <= 0) return Out;
		Body Truck;
		Truck.Road = TruckRoad;
		Truck.S = TruckS;
		Truck.D = TruckD;
		Truck.Dir = 1;
		Truck.HalfLen = HalfLen;
		Truck.HalfWidth = HalfWidth;
		Truck.bIsPlayer = bPlayer;
		if (!bPlayer) R.W.AddObstacle(Truck);
		double Standing = 0.0;
		for (int Step = 0; Step < 900; ++Step)
		{
			if (bPlayer) R.W.SetPlayer(Truck);
			R.W.Step(0.05);
			const WorldVehicle* V = R.W.Find(Car);
			if (V == nullptr) break;
			Out.HeldFor = std::max(Out.HeldFor, V->GuardHeldFor);
			Standing = std::fabs(V->Brain.V) < 0.3 ? Standing + 0.05 : 0.0;
			Out.StoodFor = std::max(Out.StoodFor, Standing);
			const bool bLetGo = R.W.Now() < V->GuardExemptUntil;
			Out.bReleased |= bLetGo;
			if (bLetGo && R.W.GuardStopOf(Car) < Unlimited) Out.FastestInConflict = std::max(Out.FastestInConflict, V->Brain.V);
		}
		Out.Contacts = R.W.Stats().Contacts;
		return Out;
	}
}

namespace
{
	/** Every placement of a truck-sized body at the pad of the T junction (both arms, three distances, five offsets, along or square across). */
	template <class Fn>
	void ForEachPlacementAtThePad(Fn&& Visit)
	{
		for (const int Road : { 0, 1 })
			for (const double S : { 1.0, 3.0, 5.0 })
				for (const double D : { -3.0, -1.5, 0.0, 1.5, 3.0 })
					for (const double Hw : { 1.5, 4.8 }) // along the arm, or turned square across it (the length becomes the width)
						Visit(Road, S, D, Hw > 2.0 ? 1.5 : 4.8, Hw, "on road " + Show(Road) + " s " + Show(S) + " d " + Show(D) + " half width " + Show(Hw));
	}
}

HTS_TEST(Player_ACarTheGuardLetsGoCreepsPastAnObstacle)
{
	// regression of 1cd3ad593 (2026-10-24): a vehicle the guard has held for its whole patience is let go, but while it is let go it may only
	// creep (GuardCreepSpeed), never drive on at a normal pace into the body. First built 2026-10-26 with a truck-sized obstacle standing with
	// its nose in the junction: it showed that the cap held only on the ticks the guard still saw the body, and the car sped up to 1.5 m/s.
	const WorldParams P;
	int Built = 0;
	double Fastest = 0.0, LongestHold = 0.0;
	std::string Where;
	// the body stands on the main road's straight path through the pad, which the car's turn merges with: no rule of the car's own route sees
	// a body on another path, only the guard does (a car stopped on the arm is the following rule's business, the guard never binds there)
	int MainPath = -1;
	double MainLen = 0.0;
	{
		WorldRig R(MakeTJunction());
		const int NetK = R.Net.NetConnectorOfGraph(R.Conn(1, 0));
		if (NetK >= 0) { MainPath = R.Net.Connector(NetK).PathRoadId; MainLen = R.Net.RoadOf(MainPath).Length(); }
	}
	HTS_REQUIRE(MainPath >= 0);
	for (const double Frac : { 0.3, 0.5, 0.7, 0.85, 1.0 })
		for (const double D : { -1.5, 0.0, 1.5 })
			for (const double HalfLen : { 2.0, 4.8 })
			{
				const GuardRun G = GuardHoldsACarForABody(false, MainPath, Frac * MainLen, D, HalfLen, 1.2);
				LongestHold = std::max(LongestHold, G.HeldFor);
				if (!G.bReleased) continue;
				++Built;
				if (G.FastestInConflict > Fastest) { Fastest = G.FastestInConflict; Where = "on the main path at " + Show(Frac) + " of its length, d " + Show(D) + " half length " + Show(HalfLen); }
			}
	HTS_CHECK_MSG(Built > 0, "no placement made the guard hold the car for its patience (longest hold " + Show(LongestHold) + " s): the scenario was not built");
	// a limit is a flow target scaled by the driver's habit (0.8 to 1.1, Driver::Tick): a rash one creeps at up to 1.1 times it
	HTS_CHECK_MSG(Fastest <= P.GuardCreepSpeed * 1.1 + 0.02, "a car let go by the guard drove at " + Show(Fastest) + " m/s into the body it still would hit (creep " + Show(P.GuardCreepSpeed) + "), obstacle " + Where);
	std::printf("    %d placement(s) where the guard let the car go; fastest while let go and still in conflict: %.2f m/s\n", Built, Fastest);
}

HTS_TEST(Player_TheGuardHoldsACarForTheTruckAndNeverGivesUpOnIt)
{
	// the player's truck standing with its nose in a junction: the car stands off it (it did not even see the truck before 2026-10-26), and
	// patience never lets it go on into the truck, which waits for nobody's rule. Since D72 (2026-10-27) the truck on the road the car enters is its
	// lead and the car stops by its own following rule before the guard has to act; the guard holds only where no rule of the route sees the truck
	int Held = 0, Stood = 0, Released = 0, Touched = 0;
	std::string FirstBad;
	ForEachPlacementAtThePad([&](int Road, double S, double D, double HalfLen, double HalfWidth, const std::string& Label)
	{
		const GuardRun G = GuardHoldsACarForABody(true, Road, S, D, HalfLen, HalfWidth);
		Held += G.HeldFor > 1.0 ? 1 : 0;
		Stood += G.StoodFor > 1.0 ? 1 : 0;
		if (G.bReleased || G.Contacts > 0)
		{
			Released += G.bReleased ? 1 : 0;
			Touched += G.Contacts > 0 ? 1 : 0;
			if (FirstBad.empty()) FirstBad = "truck " + Label;
		}
	});
	HTS_CHECK_MSG(Stood > 0, "the car never stood for the truck in any placement (guard holds " + Show(Held) + ")");
	HTS_CHECK_MSG(Released == 0 && Touched == 0, Show(Released) + " placement(s) let go into the truck, " + Show(Touched) + " touched it, first: " + FirstBad);
	std::printf("    the car stood for the truck in %d placement(s), %d of them by the guard\n", Stood, Held);
}

/** The cost of a traffic step on the real graph around the hero road at the game's density, without and with the player's truck registered:
 *  --filter Debug_StepCost --set graph=D:\...\road_graph.json. Only when asked for. */
HTS_TEST(Debug_StepCost)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::FILE* F = std::fopen(Path.c_str(), "rb");
	if (F == nullptr) { std::printf("    cannot read %s\n", Path.c_str()); return; }
	std::string Text;
	char Buf[1 << 16];
	size_t N;
	while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Text.append(Buf, N);
	std::fclose(F);
	RoadGraph G;
	FaultList Faults;
	HTS_REQUIRE(LoadRoadGraph(Text, G, Faults));
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	RoadLocator L;
	L.Build(Net);
	L.HeightTolerance = 1.0e6; // the probe has no height for the hero point: any road under it will do
	const Vec2 Hero(1237.0, 4006.0); // NH109, Kathgodam end
	for (const bool bPlayer : { false, true })
	{
		TrafficWorld W;
		W.Init(Net, WorldParams());
		SpawnPlanner P;
		SpawnParams SP;
		SP.Profile.DensityScale = std::atof(HtsTest::Setting("density", "1").c_str()); // UHtsTrafficSettings::DensityScale (1.0 since D65; --set density=2.5 for the old setting)
		P.Init(Net, SP);
		const std::vector<SpawnObserver> Obs{ SpawnObserver{ Hero, Vec2(0.0, 0.0) } };
		P.Prefill(W, Obs);
		Body Pl;
		const bool bOnRoad = bPlayer && L.MakePlayerBody(Hero, 0.0, Vec2(0.0, -1.0), Vec2(0.0, 0.0), 4.8, 1.5, -1, Pl);
		double Sum = 0.0, Worst = 0.0, LocateSum = 0.0;
		const int Steps = 200;
		for (int I = 0; I < Steps; ++I)
		{
			const auto T0 = std::chrono::steady_clock::now();
			if (bPlayer)
			{
				Body B;
				if (L.MakePlayerBody(Hero, 0.0, Vec2(0.0, -1.0), Vec2(0.0, 0.0), 4.8, 1.5, Pl.Road, B)) W.SetPlayer(B);
			}
			const auto T1 = std::chrono::steady_clock::now();
			P.Update(W, Obs, 1.0 / 60.0);
			W.Step(1.0 / 60.0);
			const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			LocateSum += std::chrono::duration<double, std::milli>(T1 - T0).count();
			Sum += Ms;
			Worst = std::max(Worst, Ms);
		}
		std::printf("    %s: %d vehicles, %.3f ms per 60 Hz step on average, %.3f ms worst, of which the player's body %.4f ms%s\n", bPlayer ? "with the player" : "no player",
			W.VehicleCount(), Sum / Steps, Worst, LocateSum / Steps, bPlayer && !bOnRoad ? " (the hero point is on no road!)" : "");
	}
}

/** The cost of the locator on the real graph and a round trip on it: --filter Debug_RealLocator --set graph=D:\...\road_graph.json. Only when asked for. */
HTS_TEST(Debug_RealLocator)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::FILE* F = std::fopen(Path.c_str(), "rb");
	if (F == nullptr) { std::printf("    cannot read %s\n", Path.c_str()); return; }
	std::string Text;
	char Buf[1 << 16];
	size_t N;
	while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Text.append(Buf, N);
	std::fclose(F);
	RoadGraph G;
	FaultList Faults;
	HTS_REQUIRE(LoadRoadGraph(Text, G, Faults));
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	auto T0 = std::chrono::steady_clock::now();
	RoadLocator L;
	L.Build(Net);
	const double BuildS = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
	int Tried = 0, Found = 0, Same = 0;
	T0 = std::chrono::steady_clock::now();
	for (int Rd = 0; Rd < Net.GraphRoadCount(); Rd += 7)
	{
		const Road& Road = Net.RoadOf(Rd);
		if (Road.Length() < 40.0) continue;
		const Vec3 P = Road.Pos(0.5 * Road.Length(), 0.0);
		RoadLocation Loc;
		++Tried;
		if (!L.Locate(P.XY(), P.Z, Rd, Loc)) continue;
		++Found;
		Same += Loc.Road == Rd ? 1 : 0;
	}
	const double PerLocateUs = Tried > 0 ? std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count() * 1.0e6 / Tried : 0.0;
	std::printf("    %d roads, %zu cells, build %.2f s; %d mid-road points: %d found, %d on their own road, %.1f us per locate\n", Net.RoadCount(), L.CellCount(), BuildS, Tried, Found, Same, PerLocateUs);
	HTS_CHECK(Found == Tried);
	HTS_CHECK(Same * 100 >= Tried * 99);
}

HTS_TEST(Player_LocatorNeverPutsTheTruckOnTheOncomingPath)
{
	// hill-traffic's hairpin jam (D79, 2026-10-28, junction 655 on NH109): the two directions' paths through a junction run side by side and
	// meet at the same points; the nearest centre line won, so in the mouth the truck was on the ONCOMING path half the time ("road 25895 s 14.4
	// dir -1"), every car on that path took it for a head-on lead and stopped nose to nose. A junction path runs one way: the truck is put on
	// the one that runs the way it faces, while one lies within reach; on the other only when no other is there.
	WorldRig R(MakeTJunction());
	RoadLocator L;
	L.Build(R.Net);
	int Found = 0;
	for (int K1 = 0; K1 < R.Net.ConnectorCount(); ++K1)
	{
		const int P1 = R.Net.Connector(K1).PathRoadId;
		const Road& R1 = R.Net.RoadOf(P1);
		const Vec3 Mid = R1.Pos(0.5 * R1.Length(), 0.0);
		const Vec2 T1 = R1.Tangent(0.5 * R1.Length());
		for (int K2 = 0; K2 < R.Net.ConnectorCount(); ++K2)
		{
			const int P2 = R.Net.Connector(K2).PathRoadId;
			if (P2 == P1) continue;
			const Road& R2 = R.Net.RoadOf(P2);
			double S2 = 0.0, D2 = 0.0;
			R2.Project(Mid.XY(), S2, D2);
			const Vec2 Off = Mid.XY() - R2.Pos(S2, 0.0).XY();
			if (Off.Length() > 4.0 || R2.Tangent(S2).Dot(T1) > -0.5) continue; // the oncoming path, beside this one
			++Found;
			// standing on P1's centre line facing along P2 (its own way): never P1 or another path against it, whatever the last road was (P2 or
			// another path through the pad that runs that way)
			const Vec2 Along2 = R2.Tangent(S2);
			RoadLocation Loc;
			for (const int Hint : { -1, P1 })
			{
				HTS_REQUIRE(L.Locate(Mid.XY(), Mid.Z, Hint, Loc, Along2));
				HTS_CHECK_MSG(Loc.Road != P1 && (!R.Net.IsConnectorRoad(Loc.Road) || R.Net.RoadOf(Loc.Road).Tangent(Loc.S).Dot(Along2) > 0.0), "path " + Show(P1) + " mouth, facing path " + Show(P2) + "'s way, hint " + Show(Hint) + ": on road " + Show(Loc.Road));
			}
			// facing P1's own way: P1
			HTS_REQUIRE(L.Locate(Mid.XY(), Mid.Z, -1, Loc, T1));
			HTS_CHECK_EQ(Loc.Road, P1);
			// the truck square across both (its facing at 95 deg to P1): it stays on the road it was on (no flip from frame to frame)
			const Vec2 Across = T1.Right() * std::cos(5.0 * Pi / 180.0) - T1 * std::sin(5.0 * Pi / 180.0);
			HTS_REQUIRE(L.Locate(Mid.XY(), Mid.Z, P1, Loc, Across));
			HTS_CHECK_MSG(Loc.Road == P1, "across, hint " + Show(P1) + ": on road " + Show(Loc.Road));
			// the Body made from it drives that way
			Body B;
			HTS_REQUIRE(L.MakePlayerBody(Mid.XY(), Mid.Z, Along2, Along2 * 3.0, 4.8, 1.25, -1, B));
			HTS_CHECK(B.Road != P1 && (!R.Net.IsConnectorRoad(B.Road) || B.Dir == 1));
		}
	}
	HTS_CHECK_MSG(Found > 0, "the T junction has no pair of opposite paths side by side");
	// a single path and nothing else near, the truck facing against it (backing through): still found, not dropped
	{
		const int P = R.Net.Connector(0).PathRoadId;
		const Road& Rd = R.Net.RoadOf(P);
		const Vec3 Mid = Rd.Pos(0.5 * Rd.Length(), 0.0);
		RoadLocation Loc;
		HTS_CHECK(L.Locate(Mid.XY(), Mid.Z, -1, Loc, Rd.Tangent(0.5 * Rd.Length()) * -1.0));
	}
}

HTS_TEST(Player_TheTruckAsTwoHalvesCoversItAndIsNoWall)
{
	// hill-traffic's hairpin jam (D79): one straight box turned against the road's tangent at its middle, plus its bend swing, made the 9.6 m
	// truck 5-10.5 m wide in a hairpin ("9.6 x 6.9 m" in junction 655): a wall across both lanes. Two halves, each on the road under it with its
	// own s, d and yaw, lie along the bend. Their cover (one Body for the core's SetPlayer) must hold every point of the real truck, be wider than
	// the one box by no more than a half's bend allowance (where the one box missed the truck's own bulge), and clearly narrower turned in.
	double WorstSingle = 0.0, WorstHalves = 0.0;
	for (const double Radius : { 10.0, 14.0 })
		for (const double Fraction : { 0.0, 0.3, 0.5 })
			for (const double YawDeg : { 0.0, 20.0, -20.0 })
			{
				WorldRig R(Hairpin(Radius, 3.5, -1.0));
				RoadLocator L;
				L.Build(R.Net);
				const Road& Rd = R.Net.RoadOf(0);
				const double S = 100.0 + Pi * Radius * Fraction, D = R.Net.LaneCoreD(0, 1, 0, S);
				const Vec3 P = Rd.Pos(S, D);
				const Vec2 T = Rd.Tangent(S);
				const double A = YawDeg * Pi / 180.0;
				const Vec2 F = T * std::cos(A) + T.Right() * std::sin(A);
				const std::string At = "radius " + Show(Radius) + ", " + Show(Fraction) + " into the bend, yaw " + Show(YawDeg);
				Body Single, Merged;
				std::vector<Body> Halves;
				HTS_REQUIRE(L.MakePlayerBody(P.XY(), P.Z, F, F * 2.0, 4.8, 1.25, -1, Single));
				HTS_REQUIRE(L.MakePlayerParts(P.XY(), P.Z, F, F * 2.0, 4.8, 1.25, -1, Halves) == 2);
				HTS_REQUIRE(L.MergePlayerParts(Halves, Merged));
				HTS_CHECK(Merged.bIsPlayer && Merged.AgentId == -1 && Merged.Road == 0 && Merged.Dir == Single.Dir);
				HTS_CHECK_NEAR(Merged.VAlong, Single.VAlong, 0.2); // the front half's own tangent: a few degrees off the middle's on a bend
				// every point of the real truck (its outline and inside, every 0.2 m) within the cover, to the locator's 0.1 m
				double Out = 0.0;
				for (double X = -4.8; X <= 4.8 + 1e-9; X += 0.2)
					for (double Y = -1.25; Y <= 1.25 + 1e-9; Y += 0.25)
					{
						const Vec2 Q = P.XY() + F * X + F.Right() * Y;
						double Qs = 0.0, Qd = 0.0;
						Rd.Project(Q, Qs, Qd);
						Out = std::max(Out, std::max(std::fabs(Qs - Merged.S) - Merged.HalfLen, std::fabs(Qd - Merged.D) - Merged.HalfWidth));
					}
				HTS_CHECK_MSG(Out <= 0.1, At + ": a point of the truck " + Show(Out) + " m outside its body");
				HTS_CHECK_MSG(Merged.HalfWidth <= Single.HalfWidth + 0.35, At + ": halves " + Show(Merged.HalfWidth * 2.0) + " m wide, the one box " + Show(Single.HalfWidth * 2.0));
				if (YawDeg != 0.0) { WorstSingle = std::max(WorstSingle, Single.HalfWidth); WorstHalves = std::max(WorstHalves, Merged.HalfWidth); }
			}
	HTS_CHECK_MSG(WorstHalves < 0.8 * WorstSingle, "turned in: halves " + Show(WorstHalves * 2.0) + " m wide at worst, the one box " + Show(WorstSingle * 2.0) + " m");
	// a truck on the straight: the halves' cover is the plain box
	{
		WorldRig R(Hairpin(10.0, 3.5, -1.0));
		RoadLocator L;
		L.Build(R.Net);
		const Road& Rd = R.Net.RoadOf(0);
		const Vec3 Q = Rd.Pos(40.0, -1.7);
		std::vector<Body> Halves;
		Body M;
		HTS_REQUIRE(L.MakePlayerParts(Q.XY(), Q.Z, Rd.Tangent(40.0), Vec2(0.0, 0.0), 4.8, 1.25, -1, Halves) == 2 && L.MergePlayerParts(Halves, M));
		HTS_CHECK_NEAR(M.HalfWidth, 1.25, 1e-3);
		HTS_CHECK_NEAR(M.HalfLen, 4.8, 0.02);
		HTS_CHECK_NEAR(M.S, 40.0, 0.05);
	}
	// break: nothing, broken numbers, off the road
	{
		WorldRig R(Hairpin(10.0, 3.5, -1.0));
		RoadLocator L;
		L.Build(R.Net);
		std::vector<Body> Halves;
		Body M;
		HTS_CHECK(!L.MergePlayerParts(Halves, M));
		HTS_CHECK_EQ(L.MakePlayerParts(Vec2(5000.0, 5000.0), 0.0, Vec2(1.0, 0.0), Vec2(0.0, 0.0), 4.8, 1.25, -1, Halves), 0);
		HTS_CHECK_EQ(L.MakePlayerParts(Vec2(40.0, 0.0), 0.0, Vec2(NoValue, 0.0), Vec2(0.0, 0.0), 4.8, 1.25, -1, Halves), 0);
		HTS_CHECK_EQ(L.MakePlayerParts(Vec2(40.0, 0.0), 0.0, Vec2(1.0, 0.0), Vec2(0.0, 0.0), -1.0, 1.25, -1, Halves), 0);
	}
}

HTS_TEST(Player_TheHalvesKeepEveryHairpinMeetingSafe)
{
	// integration: the hairpin meetings of the one-box tests with the halves' cover as the player's Body: nothing ever goes into the truck, and
	// where there is room a car and a motorbike still get past
	for (const char* Type : { "Hill bus", "Hatchback", "Motorbike" })
		for (const double Radius : { 10.0, 14.0, 25.0 })
			for (const double Turn : { 1.0, -1.0 })
				for (const double Fraction : { 0.1, 0.5, 0.9 })
					for (const bool bSameWay : { false, true })
					{
						const HairpinRun H = BusMeetsTheTruckOnAHairpin(Radius, 3.5, Turn, Fraction, bSameWay, Type, true);
						const std::string Where = std::string(Type) + (bSameWay ? " behind" : " oncoming") + ", radius " + Show(Radius) + ", turn " + Show(Turn) + ", truck at " + Show(Fraction);
						HTS_CHECK_MSG(H.bBusThere, Where + ": none");
						HTS_CHECK_MSG(H.Overlaps == 0, Where + ": into the truck " + Show(H.Overlaps) + " steps, deepest " + Show(H.Deepest) + " m" + H.AtDeepest);
						if (std::string(Type) != "Hill bus" && !bSameWay && Fraction == 0.5) HTS_CHECK_MSG(H.bPassed, Where + ": did not get past");
					}
}

HTS_TEST(Player_InAJunctionPadTheTruckIsOnThePathItDrivesAlong)
{
	// engine test Hts.Traffic.PlayerBodyAndShells (28 Oct): a truck put down in a junction pad came out 4.8 m long and 9.3 m wide, on a path
	// crossing its way. In a pad many paths' surfaces overlap (all at edge 0) and the tie went to the nearest centre line. With the truck's
	// facing known, the tie goes to the path that runs most nearly its way.
	int Cases = 0;
	for (const RoadGraph& Gr : { MakeCrossRoads(), MakeTJunction() })
	{
		WorldRig R{ RoadGraph(Gr) };
		RoadLocator L;
		L.Build(R.Net);
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
		{
			const int P = R.Net.Connector(K).PathRoadId;
			const Road& Rd = R.Net.RoadOf(P);
			for (const double F : { 0.3, 0.5, 0.7 })
			{
				const double S = F * Rd.Length();
				const Vec3 At = Rd.Pos(S, 0.0);
				const Vec2 T = Rd.Tangent(S);
				RoadLocation Loc;
				HTS_REQUIRE(L.Locate(At.XY(), At.Z, -1, Loc, T));
				const double Dot = R.Net.RoadOf(Loc.Road).Tangent(Loc.S).Dot(T);
				++Cases;
				HTS_CHECK_MSG(Dot > std::cos(30.0 * Pi / 180.0), "path " + Show(P) + " at " + Show(F) + ": on road " + Show(Loc.Road) + ", " + Show(std::acos(Clamp(Dot, -1.0, 1.0)) * 180.0 / Pi) + " deg off its way");
				Body B;
				HTS_REQUIRE(L.MakePlayerBody(At.XY(), At.Z, T, Vec2(0.0, 0.0), 4.8, 1.25, -1, B));
				HTS_CHECK_MSG(B.HalfWidth < 3.0, "path " + Show(P) + " at " + Show(F) + ": the truck " + Show(B.HalfWidth * 2.0) + " m wide");
			}
		}
	}
	HTS_CHECK(Cases > 20);
}

HTS_TEST(Player_ATruckInAJunctionMouthIsOneTruckLong)
{
	// a truck half on the arm, half on the path through the pad (the front already in): the halves are on two roads. Their cover on the front's
	// road must still be the truck (about 9.6 m along, its own width across), not the rear projected onto the path clamped at its start
	int Cases = 0;
	for (const RoadGraph& Gr : { MakeCrossRoads(), MakeTJunction() })
	{
		WorldRig R{ RoadGraph(Gr) };
		RoadLocator L;
		L.Build(R.Net);
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
		{
			const int P = R.Net.Connector(K).PathRoadId;
			const Road& Rd = R.Net.RoadOf(P);
			if (std::fabs(Rd.Tangent(0.0).Cross(Rd.Tangent(Rd.Length()))) > 0.1 || Rd.Length() < 6.0) continue; // the straight-on paths
			const Vec3 At = Rd.Pos(1.0, 0.0); // the truck's middle 1 m into the path: its rear half still on the arm
			std::vector<Body> Halves;
			Body M;
			HTS_REQUIRE(L.MakePlayerParts(At.XY(), At.Z, Rd.Tangent(1.0), Vec2(0.0, 0.0), 4.8, 1.25, P, Halves) == 2 && L.MergePlayerParts(Halves, M));
			++Cases;
			HTS_CHECK_MSG(M.HalfWidth < 2.0 && std::fabs(M.HalfLen - 4.8) < 0.6, "path " + Show(P) + ": halves on roads " + Show(Halves[0].Road) + " / " + Show(Halves[1].Road) +
				", cover " + Show(M.HalfLen * 2.0) + " x " + Show(M.HalfWidth * 2.0) + " m");
		}
	}
	HTS_CHECK(Cases > 0);
}

HTS_TEST(Player_TheHalvesSurviveEveryBrokenInput)
{
	// main chat, 28 Oct (Play crashed in MakePlayerParts; the cause was a split build, the class allocated for an older header): every case the
	// engine can hand it, the out list always valid, never a write past it
	WorldRig R(MakeTJunction());
	RoadLocator L;
	L.Build(R.Net);
	const Vec3 On = R.Net.RoadOf(0).Pos(60.0, -1.0);
	std::vector<Body> Out(5); // stale entries from a frame before: cleared
	Body M;
	struct FCase { const char* What; Vec2 P; double Z; Vec2 F; double HalfLen, HalfWidth; int Hint; };
	const FCase Cases[] = {
		{ "on the road", On.XY(), On.Z, Vec2(1.0, 0.0), 4.8, 1.25, -1 },
		{ "no road (a field)", Vec2(5000.0, 5000.0), 0.0, Vec2(1.0, 0.0), 4.8, 1.25, -1 },
		{ "off the network in height", On.XY(), On.Z + 500.0, Vec2(1.0, 0.0), 4.8, 1.25, -1 },
		{ "zero length", On.XY(), On.Z, Vec2(1.0, 0.0), 0.0, 1.25, -1 },
		{ "zero width", On.XY(), On.Z, Vec2(1.0, 0.0), 4.8, 0.0, -1 },
		{ "zero facing", On.XY(), On.Z, Vec2(0.0, 0.0), 4.8, 1.25, -1 },
		{ "NaN place", Vec2(NoValue, 0.0), On.Z, Vec2(1.0, 0.0), 4.8, 1.25, -1 },
		{ "a hint past every road", On.XY(), On.Z, Vec2(1.0, 0.0), 4.8, 1.25, 1 << 30 },
		{ "a negative hint", On.XY(), On.Z, Vec2(1.0, 0.0), 4.8, 1.25, -7 },
		{ "a truck 1 km long", On.XY(), On.Z, Vec2(1.0, 0.0), 500.0, 1.25, -1 },
		{ "a broken transform", Vec2(1.0e12, -1.0e12), 0.0, Vec2(1.0, 0.0), 4.8, 1.25, -1 },
	};
	for (const FCase& C : Cases)
	{
		const int N = L.MakePlayerParts(C.P, C.Z, C.F, Vec2(0.0, 0.0), C.HalfLen, C.HalfWidth, C.Hint, Out);
		HTS_CHECK_MSG(N >= 0 && N <= 2 && static_cast<int>(Out.size()) == N, std::string(C.What) + ": " + Show(N) + " parts, list of " + Show(Out.size()));
		for (const Body& B : Out) HTS_CHECK_MSG(B.Road >= 0 && B.Road < R.Net.RoadCount() && IsFinite(B.S) && IsFinite(B.D) && B.HalfLen > 0.0 && B.HalfWidth > 0.0, std::string(C.What) + ": a broken part");
		HTS_CHECK(L.MergePlayerParts(Out, M) == (N > 0));
	}
	HTS_CHECK_EQ(L.MakePlayerParts(On.XY(), On.Z, Vec2(1.0, 0.0), Vec2(0.0, 0.0), 4.8, 1.25, -1, Out), 2);
	// a locator never built: nothing, no crash
	RoadLocator Empty;
	HTS_CHECK_EQ(Empty.MakePlayerParts(On.XY(), On.Z, Vec2(1.0, 0.0), Vec2(0.0, 0.0), 4.8, 1.25, -1, Out), 0);
	HTS_CHECK(Out.empty() && !Empty.MergePlayerParts(Out, M));
}

/** Debugging aid: --filter Debug_HairpinRun --set hairpin=1 --set type=Hatchback --set radius=25 --set hw=3.5 --set turn=1 --set trace=1. */
HTS_TEST(Debug_HairpinRun)
{
	if (HtsTest::Setting("hairpin").empty()) return; // only when asked for
	const std::string Type = HtsTest::Setting("type", "Hatchback") == "bus" ? std::string("Hill bus") : HtsTest::Setting("type", "Hatchback"); // "bus": the runner splits arguments at spaces
	const HairpinRun H = BusMeetsTheTruckOnAHairpin(std::stod(HtsTest::Setting("radius", "25")), std::stod(HtsTest::Setting("hw", "3.5")), std::stod(HtsTest::Setting("turn", "1")),
		std::stod(HtsTest::Setting("at", "0.5")), false, Type.c_str(), !HtsTest::Setting("halves").empty());
	std::printf("    passed %d, overlaps %d, closest %.2f\n", H.bPassed ? 1 : 0, H.Overlaps, H.Closest);
}

HTS_TEST(Player_TheBodyKeepsTheTrucksOwnShapeForTheMeetings)
{
	// Phase 3 (30 Oct 2026): the contact test and the old rules use the bend allowance of the body (its corners' swing on the arc), the meetings take
	// the bend from the road themselves (the swept band): they get the truck's own shape. Counting the bend twice made a car wait for a parked truck it
	// had room to pass (Player_TheHairpinRuleStillLetsTrafficPassWhereThereIsRoom)
	for (const double Turn : { 1.0, -1.0 })
	{
		WorldRig R(Hairpin(10.0, 3.5, Turn));
		RoadLocator L;
		L.Build(R.Net);
		const Road& Rd = R.Net.RoadOf(0);
		const double S = 100.0 + Pi * 5.0, D = R.Net.LaneCoreD(0, 1, 0, S);
		const Vec3 P = Rd.Pos(S, D);
		Body B;
		HTS_REQUIRE(L.MakePlayerBody(P.XY(), P.Z, Rd.Tangent(S), Vec2(0.0, 0.0), 4.8, 1.25, -1, B));
		HTS_CHECK_MSG(B.HalfWidth > 1.25 + 0.5, "the contact body has the swing: " + Show(B.HalfWidth));
		HTS_CHECK_NEAR(B.ShapeHalfWidth, 1.25, 0.1);
		HTS_CHECK_NEAR(B.ShapeHalfLen, 4.8, 0.1);
		HTS_CHECK_NEAR(B.ShapeD, D, 0.1);
		// the halves: their merged cover is longer, wider and off the truck's middle on the bend; the shape is still the truck's
		std::vector<Body> Halves;
		Body M;
		HTS_REQUIRE(L.MakePlayerParts(P.XY(), P.Z, Rd.Tangent(S), Vec2(0.0, 0.0), 4.8, 1.25, -1, Halves) == 2 && L.MergePlayerParts(Halves, M));
		HTS_CHECK_NEAR(M.ShapeHalfWidth, 1.25, 0.1);
		HTS_CHECK_NEAR(M.ShapeHalfLen, 4.8, 0.1);
		HTS_CHECK_NEAR(M.ShapeD, D, 0.1);
		HTS_CHECK_MSG(std::fabs(M.D - D) > 0.2 || M.HalfLen > 5.0 || M.HalfWidth > 1.75, "the cover itself is not the truck's shape on a 10 m hairpin");
	}
}
