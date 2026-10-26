#include "HtsTest.h"

#include "HtsRoadLocator.h"
#include "HtsSpawn.h"
#include "WorldRig.h"

#include <chrono>
#include <cstdio>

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
		double Gap = -1.0;   // bumper to bumper at the end, metres
		double CarV = -1.0;
		bool bCarThere = false;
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
				const double TruckRear = TruckX - 4.8;
				if (CarFront > TruckRear && std::fabs(V->Brain.D - LaneD) < 1.5) ++Out.Contacts; // the engine layer's truth: the car is inside the truck's box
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

HTS_TEST(Player_ACarStopsBehindTheTruckItIsToldAbout)
{
	const BehindRun Blind = CarComesUpBehindTheTruck(false, 0.0);
	HTS_CHECK_MSG(Blind.Contacts > 0, "without SetPlayer the car should have driven into the standing truck (the playtest bug), contacts " + Show(Blind.Contacts));
	const BehindRun Told = CarComesUpBehindTheTruck(true, 0.0);
	HTS_REQUIRE(Told.bCarThere);
	HTS_CHECK_MSG(Told.Contacts == 0, "the car drove into the truck " + Show(Told.Contacts) + " steps");
	HTS_CHECK_MSG(Told.Gap > 0.5 && Told.Gap < 15.0, "gap behind the truck " + Show(Told.Gap) + " m");
	HTS_CHECK(std::fabs(Told.CarV) < 0.3);
}

HTS_TEST(Player_ACarFollowsASlowTruckWithoutTouchingIt)
{
	const BehindRun Told = CarComesUpBehindTheTruck(true, 3.0); // a loaded truck crawling up a grade at 11 km/h
	HTS_CHECK_MSG(Told.Contacts == 0, "contacts " + Show(Told.Contacts));
	HTS_CHECK_MSG(!Told.bCarThere || Told.Gap > 0.5, "gap " + Show(Told.Gap)); // it may also have overtaken
}

namespace
{
	/** One road that runs east, turns about on a semicircle of radius Radius and comes back west: the two legs lie 2 x Radius apart. */
	RoadGraph Hairpin(double Radius, double HalfWidth)
	{
		GraphRoad East = StraightRoad(Vec2(0.0, 0.0), 0.0, 100.0, 2.0);
		GraphRoad Bend = ArcRoad(Vec2(100.0, Radius), Radius, -Pi / 2.0, Pi, 1.0);
		GraphRoad West = StraightRoad(Vec2(100.0, 2.0 * Radius), Pi, 100.0, 2.0);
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
		SP.Profile.DensityScale = 2.5; // UHtsTrafficSettings::DensityScale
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
