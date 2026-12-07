#include "HtsTest.h"

#include "GraphBuilders.h"
#include "HtsJunction.h"
#include "HtsNetwork.h"
#include "HtsRandom.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	/** A graph with its network and junction control; the three live together (the network points into the graph). */
	struct Rig
	{
		RoadGraph G;
		Network Net;
		JunctionControl JC;
		FaultList Faults;

		explicit Rig(RoadGraph Graph, const JunctionParams& Params = JunctionParams()) : G(std::move(Graph))
		{
			Net.Build(G, NetworkOptions(), Faults);
			JC.Init(Net, Params);
		}
		Rig(const Rig&) = delete;
		Rig& operator=(const Rig&) = delete;

		int Conn(int FromRoad, int ToRoad) const
		{
			for (size_t K = 0; K < G.Connectors.size(); ++K)
				if (G.Connectors[K].FromRoad == FromRoad && G.Connectors[K].ToRoad == ToRoad) return static_cast<int>(K);
			return -1;
		}

		bool Conflicts(int A, int B) const
		{
			for (const NetFoe& F : Net.Connector(A).Foes)
				if (F.Other == B && F.Kind != ConflictKind::Diverge) return true;
			return false;
		}

		/** A vehicle heading for connector K, Dist metres (front to the end of the road) from the stop line. */
		JunctionVehicle Approach(int Id, int K, double Dist, double V, double HalfLen = 2.1) const
		{
			const NetConnector& C = Net.Connector(K);
			const Road& R = Net.RoadOf(C.FromRoad);
			JunctionVehicle X;
			X.Id = Id;
			X.RoadId = C.FromRoad;
			X.Dir = C.FromEnd == 1 ? +1 : -1;
			X.HalfLen = HalfLen;
			X.S = X.Dir > 0 ? R.Length() - Dist - HalfLen : Dist + HalfLen;
			X.V = V;
			X.Connector = K;
			return X;
		}

		/** A vehicle inside connector K, S metres along it. */
		JunctionVehicle Inside(int Id, int K, double S, double V, double HalfLen = 2.1) const
		{
			JunctionVehicle X;
			X.Id = Id;
			X.RoadId = Net.Connector(K).PathRoadId;
			X.Dir = 1;
			X.S = S;
			X.V = V;
			X.HalfLen = HalfLen;
			X.Connector = K;
			return X;
		}

		/** A vehicle on the road beyond a junction, Mouth metres (centre) from the junction, travelling away from it. */
		JunctionVehicle Beyond(int Id, int K, double Mouth, double V, double HalfLen = 2.1) const
		{
			const NetConnector& C = Net.Connector(K);
			const Road& R = Net.RoadOf(C.ToRoad);
			JunctionVehicle X;
			X.Id = Id;
			X.RoadId = C.ToRoad;
			X.Dir = C.ToEnd == 0 ? +1 : -1;
			X.HalfLen = HalfLen;
			X.S = X.Dir > 0 ? Mouth : R.Length() - Mouth;
			X.V = V;
			return X;
		}
	};

	const double Pi2 = Pi / 2.0;

	/** A T junction: arm 0 west, arm 1 east (the main road, rank 0), arm 2 south (the minor road, rank 1, give way). */
	RoadGraph TJunction(ControlKind MinorControl = ControlKind::GiveWay, int MinorRank = 1)
	{
		return MakeStar({ Pi, 0.0, Pi2 }, { 0, 0, MinorRank }, ControlKind::Priority, { ControlKind::Priority, ControlKind::Priority, MinorControl });
	}

	/** An X junction: arms east (0), south (1), west (2), north (3), all of one rank, no control. */
	RoadGraph CrossRoads(int Rank = 0, ControlKind Control = ControlKind::None)
	{
		return MakeStar({ 0.0, Pi2, Pi, 3.0 * Pi2 }, { Rank, Rank, Rank, Rank }, Control, { Control, Control, Control, Control });
	}
}

// ---- network built from a graph --------------------------------------------------------------------------------------------------

HTS_TEST(Network_BuildsRoadsAndConnectorPaths)
{
	Rig R(TJunction());
	HTS_CHECK(R.Faults.ErrorCount == 0);
	HTS_CHECK_EQ(R.Net.GraphRoadCount(), 3);
	HTS_CHECK_EQ(R.Net.ConnectorCount(), 6);
	HTS_CHECK_EQ(R.Net.RoadCount(), 9);
	HTS_CHECK(!R.Net.IsConnectorRoad(2) && R.Net.IsConnectorRoad(3));
	HTS_CHECK_EQ(R.Net.ConnectorOfRoad(5), 2);
	for (int K = 0; K < R.Net.ConnectorCount(); ++K)
	{
		const NetConnector& C = R.Net.Connector(K);
		const Road& P = R.Net.RoadOf(C.PathRoadId);
		HTS_CHECK_NEAR(P.Length(), C.Length, 0.01);
		HTS_CHECK(C.Length > 10.0 && C.Length < 40.0);
		// the path starts and ends where the graph says
		HTS_CHECK_NEAR(P.PointAtIndex(0).X, C.StartPoint.X, 1e-6);
		HTS_CHECK_NEAR(P.PointAtIndex(P.Count() - 1).Y, C.EndPoint.Y, 1e-6);
		HTS_CHECK(C.VmaxMs >= 1.0);
	}
	// every arm has the connectors that leave it: 2 each for a T
	for (int Road = 0; Road < 3; ++Road)
	{
		HTS_CHECK_EQ(R.Net.ConnectorsFrom(Road, 0).size(), size_t(2));
		HTS_CHECK(R.Net.ConnectorsFrom(Road, 1).empty());
		HTS_CHECK(R.Net.IsDeadEnd(Road, 1));
	}
	HTS_CHECK(R.Net.ConnectorsFrom(99, 0).empty() && R.Net.ConnectorsFrom(-1, 0).empty() && R.Net.ConnectorsFrom(0, 2).empty());
	HTS_CHECK(R.Net.PlacesOf(0) != nullptr && R.Net.PlacesOf(4) == nullptr && R.Net.PlacesOf(-1) == nullptr);
}

HTS_TEST(Network_LaneCentresAndDirections)
{
	Rig R(TJunction());
	// one lane per direction on a road of half width 3: lane centres at 1.5 from the centre line, on the road's LEFT for the increasing direction
	// (core d is positive to the right, so negative)
	HTS_CHECK_NEAR(R.Net.LaneCoreD(0, +1, 0, 10.0), -1.5, 1e-9);
	HTS_CHECK_NEAR(R.Net.LaneCoreD(0, -1, 0, 10.0), +1.5, 1e-9);
	HTS_CHECK(R.Net.AllowsDir(0, +1) && R.Net.AllowsDir(0, -1));
	HTS_CHECK(R.Net.AllowsDir(4, +1) && !R.Net.AllowsDir(4, -1)); // a connector is one way
	HTS_CHECK(!R.Net.AllowsDir(-1, +1));
	// a one-way road with two lanes
	RoadGraph G = TJunction();
	G.Roads[0].OneWay = 1;
	G.Roads[0].LanesFwd = 2;
	G.Roads[0].LanesBwd = 0;
	Rig O(std::move(G));
	HTS_CHECK(O.Net.AllowsDir(0, +1) && !O.Net.AllowsDir(0, -1));
	HTS_CHECK_NEAR(O.Net.LaneCoreD(0, +1, 0, 10.0), -1.5, 1e-9); // lanes of 3 m: the left one at 1.5 from the left edge ...
	HTS_CHECK_NEAR(O.Net.LaneCoreD(0, +1, 1, 10.0), +1.5, 1e-9); // ... the right one beside it
}

HTS_TEST(Network_ConnectorPathContinuesTheRoads)
{
	// the world position at the start of a connector is the lane centre where the road ends, and the direction agrees with the road's travel direction
	Rig R(TJunction());
	const int K = R.Conn(1, 0); // east arm to west arm: straight through
	HTS_REQUIRE(K >= 0);
	const NetConnector& C = R.Net.Connector(K);
	const Road& P = R.Net.RoadOf(C.PathRoadId);
	const Vec2 Dir = P.Tangent(0.0);
	HTS_CHECK_NEAR(Dir.X, -1.0, 0.01); // travelling west
	HTS_CHECK_NEAR(Dir.Y, 0.0, 0.05);
	HTS_CHECK_NEAR(C.ArrivalDir.X, -1.0, 0.01);
	// the lane centre on the arm road for a vehicle going against the road (Dir -1), at its start (s = 0)
	const GraphRoad& Arm = R.G.Roads[1];
	const double D = R.Net.LaneCoreD(1, -1, 0, 0.0);
	const Vec3 World = R.Net.RoadOf(1).Pos(0.0, D);
	HTS_CHECK_NEAR(World.X, C.StartPoint.X, 0.05);
	HTS_CHECK_NEAR(World.Y, C.StartPoint.Y, 0.05);
	(void)Arm;
}

HTS_TEST(Network_ConflictsAreCopiedBothWays)
{
	Rig R(CrossRoads());
	int Crossing = 0;
	for (int K = 0; K < R.Net.ConnectorCount(); ++K)
		for (const NetFoe& F : R.Net.Connector(K).Foes)
		{
			bool bBack = false;
			for (const NetFoe& G : R.Net.Connector(F.Other).Foes)
				if (G.Other == K && std::fabs(G.MyS - F.OtherS) < 1e-6) bBack = true;
			HTS_CHECK_MSG(bBack, "connector " + std::to_string(K) + " to " + std::to_string(F.Other));
			if (F.Kind == ConflictKind::Cross) ++Crossing;
		}
	HTS_CHECK(Crossing > 8); // an X has many crossing movements
}

HTS_TEST(Network_BuildSurvivesAGraphWithoutConnectors)
{
	RoadGraph G;
	G.Version = 1;
	G.Region = "bare";
	G.Run = "t";
	G.DriveSide = "left";
	GraphRoad R = StraightRoad(Vec2(0, 0), 0.0, 100.0);
	SetDefaults(R, 1, "A", 2, 40.0);
	G.Roads.push_back(R);
	AddComponentOfAllRoads(G, true);
	Rig Rg(std::move(G));
	HTS_CHECK_EQ(Rg.Net.ConnectorCount(), 0);
	HTS_CHECK(Rg.Net.IsDeadEnd(0, 0) && Rg.Net.IsDeadEnd(0, 1));
	JunctionVehicle V;
	V.Id = 1;
	V.RoadId = 0;
	V.S = 50.0;
	Rg.JC.Step(0.0, { V });
	HTS_CHECK(!Rg.JC.VerdictFor(1).bStop);
}

// ---- verdicts ------------------------------------------------------------------------------------------------------------------

HTS_TEST(Junction_LoneVehicleGoes)
{
	Rig R(CrossRoads());
	const int K = R.Conn(0, 2);
	HTS_REQUIRE(K >= 0);
	R.JC.Step(0.0, { R.Approach(1, K, 30.0, 10.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	// a vehicle with no verdict (not near a junction) is a go
	R.JC.Step(0.1, { R.Approach(1, K, 400.0, 10.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::None);
	HTS_CHECK(!R.JC.VerdictFor(12345).bStop); // unknown id
}

HTS_TEST(Junction_MinorYieldsToACloseMajorStreamAndGoesWhenItIsFar)
{
	Rig R(TJunction());
	// the minor arm (road 2) to the west (road 0): a left turn that merges with the main road's westbound flow; the main flow from the east
	// (road 1) goes straight on to the west. The two paths come together over the last 6 m of the minor connector (4.2 to 10.2 m) and the last
	// 6.5 m of the main one (9.5 to 16 m) for vehicles of this size.
	const int Kmin = R.Conn(2, 0), Kmaj = R.Conn(1, 0);
	HTS_REQUIRE(Kmin >= 0 && Kmaj >= 0);
	HTS_REQUIRE(R.Conflicts(Kmin, Kmaj));
	const NetZone Zone = R.Net.ZoneBetween(Kmin, Kmaj, 0.9 + 0.9 + R.JC.Parameters().PassMargin, 2.1, 2.1, 2.5);
	HTS_REQUIRE(Zone.bAny);
	HTS_CHECK_NEAR(Zone.BEnter, 9.5, 1.0);
	HTS_CHECK_NEAR(Zone.BExit, 16.0, 0.01); // the end of the connector: after it they drive in one file
	// the main vehicle is 25 m away at 12 m/s (2.5 s from the zone): the minor vehicle at its line (standing) waits
	R.JC.Step(0.0, { R.Approach(1, Kmaj, 25.0, 12.0), R.Approach(2, Kmin, 0.7, 0.0) });
	HTS_CHECK(R.JC.VerdictFor(2).bStop);
	HTS_CHECK(R.JC.VerdictFor(2).Why == JunctionVerdict::Reason::Priority);
	HTS_CHECK(!R.JC.VerdictFor(1).bStop); // the main vehicle is not held by the minor one
	// it already stands closer to the line than the setback of this movement allows: it stays where it is
	HTS_CHECK_NEAR(R.JC.VerdictFor(2).StopIn, 0.0, 0.01);
	// the main vehicle is 130 m away: the minor vehicle can go
	R.JC.Step(0.1, { R.Approach(1, Kmaj, 130.0, 12.0), R.Approach(2, Kmin, 0.7, 0.0) });
	HTS_CHECK(!R.JC.VerdictFor(2).bStop);
	// the main vehicle has arrived and is inside, in its zone: the minor one waits again
	R.JC.Step(0.2, { R.Inside(1, Kmaj, 7.0, 8.0), R.Approach(2, Kmin, 0.7, 0.0) });
	HTS_CHECK(R.JC.VerdictFor(2).bStop && R.JC.VerdictFor(2).Why == JunctionVerdict::Reason::Occupied);
	// it has left the junction and drives away on the road beyond: the minor one can go (it follows it from there)
	R.JC.Step(0.3, { R.Beyond(1, Kmaj, 3.0, 8.0), R.Approach(2, Kmin, 0.7, 0.0) });
	HTS_CHECK(!R.JC.VerdictFor(2).bStop);
}

HTS_TEST(Junction_AVehicleThatIsFarEnoughBehindACrossingOneIsNotHeld)
{
	// the main vehicle passes the meeting point in about 2.5 s; the minor one is 60 m back at 12 m/s (about 5 s away): both can go
	Rig R(TJunction());
	const int Kmin = R.Conn(2, 0), Kmaj = R.Conn(1, 0);
	R.JC.Step(0.0, { R.Approach(1, Kmaj, 20.0, 12.0), R.Approach(2, Kmin, 60.0, 12.0) });
	HTS_CHECK(!R.JC.VerdictFor(2).bStop);
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
}

HTS_TEST(Junction_EqualRankTheVehicleFromTheRightGoesFirstAndEarlierArrivalWins)
{
	Rig R(CrossRoads());
	// east arm (road 0) straight to the west (road 2) crosses the north arm (road 3) straight to the south (road 1); a vehicle from the east travels
	// west, its right hand is north: the north vehicle comes from its right and goes first when they arrive together
	const int Ke = R.Conn(0, 2), Kn = R.Conn(3, 1);
	HTS_REQUIRE(Ke >= 0 && Kn >= 0 && R.Conflicts(Ke, Kn));
	R.JC.Step(0.0, { R.Approach(1, Ke, 30.0, 10.0), R.Approach(2, Kn, 30.0, 10.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Priority);
	HTS_CHECK(!R.JC.VerdictFor(2).bStop);
	// the east vehicle clearly arrives first (2 s earlier): it goes
	R.JC.Step(0.1, { R.Approach(1, Ke, 20.0, 10.0), R.Approach(2, Kn, 40.0, 10.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	// the north vehicle is clearly earlier, but the east one would arrive right behind it: it waits
	R.JC.Step(0.2, { R.Approach(1, Ke, 25.0, 10.0), R.Approach(2, Kn, 15.0, 10.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop);
	HTS_CHECK(!R.JC.VerdictFor(2).bStop);
	// the east one is far enough behind to pass after the north one has cleared the meeting point: both go
	R.JC.Step(0.3, { R.Approach(1, Ke, 70.0, 10.0), R.Approach(2, Kn, 15.0, 10.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop && !R.JC.VerdictFor(2).bStop);
}

HTS_TEST(Junction_EqualRankFirstToStandGoesFirst)
{
	Rig R(CrossRoads());
	const int Ke = R.Conn(0, 2), Kn = R.Conn(3, 1);
	// t = 0: east is standing at the line, north still rolling in; t = 2: both stand
	R.JC.Step(0.0, { R.Approach(1, Ke, 0.7, 0.0), R.Approach(2, Kn, 8.0, 3.0) });
	R.JC.Step(1.0, { R.Approach(1, Ke, 0.7, 0.0), R.Approach(2, Kn, 2.0, 1.0) });
	R.JC.Step(2.0, { R.Approach(1, Ke, 0.7, 0.0), R.Approach(2, Kn, 0.7, 0.0) });
	R.JC.Step(3.0, { R.Approach(1, Ke, 0.7, 0.0), R.Approach(2, Kn, 0.7, 0.0) });
	// east stood first: it goes although the north vehicle is on its right
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	HTS_CHECK(R.JC.VerdictFor(2).bStop);
}

HTS_TEST(Junction_SignalGivesGreenAmberRedAndTheVehiclesObeyIt)
{
	Rig R(MakeMiniGraph()); // a signalised T: the main road (connectors 0-3) is green 0-25 s, amber 25-28, red until 60; the village road from 30 s
	const int Kmain = R.Conn(0, 1), Kside = R.Conn(2, 0);
	HTS_REQUIRE(Kmain >= 0 && Kside >= 0);
	HTS_CHECK(R.JC.IsSignalised(Kmain));
	HTS_CHECK(R.JC.ColorOf(Kmain, 0.0) == SignalColor::Green);
	HTS_CHECK(R.JC.ColorOf(Kmain, 24.9) == SignalColor::Green);
	HTS_CHECK(R.JC.ColorOf(Kmain, 25.5) == SignalColor::Amber);
	HTS_CHECK(R.JC.ColorOf(Kmain, 28.5) == SignalColor::Red);
	HTS_CHECK(R.JC.ColorOf(Kmain, 59.9) == SignalColor::Red);
	HTS_CHECK(R.JC.ColorOf(Kmain, 60.5) == SignalColor::Green); // the cycle repeats
	HTS_CHECK(R.JC.ColorOf(Kside, 10.0) == SignalColor::Red);
	HTS_CHECK(R.JC.ColorOf(Kside, 31.0) == SignalColor::Green);
	HTS_CHECK(R.JC.ColorOf(Kside, 56.0) == SignalColor::Amber);
	HTS_CHECK(R.JC.ColorOf(Kside, 59.0) == SignalColor::Red);
	HTS_CHECK(R.JC.ColorOf(-1, 5.0) == SignalColor::Green && R.JC.ColorOf(999, 5.0) == SignalColor::Green && !R.JC.IsSignalised(-1));
	HTS_CHECK(R.JC.ColorOf(Kmain, NoValue) == SignalColor::Red); // a broken clock never gives a green

	// verdicts
	R.JC.Step(10.0, { R.Approach(1, Kmain, 40.0, 10.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	R.JC.Step(29.0, { R.Approach(1, Kmain, 40.0, 10.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Signal);
	HTS_CHECK_NEAR(R.JC.VerdictFor(1).StopIn, 40.0 - 0.6 - R.Net.Connector(Kmain).Setback, 0.05); // from the front: to the line, less the margin and the setback the swing of the other phases asks for
	// amber, plenty of room to stop: stop; amber with too little room: go on
	R.JC.Step(26.0, { R.Approach(1, Kmain, 40.0, 10.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop);
	R.JC.Step(26.0, { R.Approach(1, Kmain, 8.0, 12.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	HTS_CHECK(R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Committed);
	// a vehicle at the line when the light turns red stays
	R.JC.Step(29.0, { R.Approach(1, Kmain, 0.7, 0.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop);
}

HTS_TEST(Junction_StopSignNeedsAFullStopFirst)
{
	Rig R(TJunction(ControlKind::Stop, 1));
	const int K = R.Conn(2, 0);
	// rolling in at 3 m/s with nobody about: still a stop
	R.JC.Step(0.0, { R.Approach(1, K, 12.0, 3.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::StopSign);
	// standing at its mark (a little behind the line, as far as this movement's setback asks): from this step on it may go
	const double Mark = 0.6 + R.Net.Connector(K).Setback;
	R.JC.Step(1.0, { R.Approach(1, K, Mark + 0.1, 0.0) });
	R.JC.Step(1.1, { R.Approach(1, K, Mark + 0.1, 0.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	// a vehicle that stopped once keeps the right while it rolls away
	R.JC.Step(2.0, { R.Approach(1, K, 0.0, 1.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
}

HTS_TEST(Junction_KeepClearAndPatience)
{
	Rig R(CrossRoads());
	const int K = R.Conn(0, 2); // east to west: it leaves along road 2 (Dir +1 from its start)
	// a vehicle standing 3 m into the road beyond: no room for me
	R.JC.Step(0.0, { R.Approach(1, K, 0.7, 0.0), R.Beyond(2, K, 3.0, 0.0) });
	HTS_CHECK(R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::ExitBlocked);
	// the same vehicle moving at 8 m/s clears it
	R.JC.Step(0.1, { R.Approach(1, K, 0.7, 0.0), R.Beyond(2, K, 3.0, 8.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	// standing 20 m in: room enough
	R.JC.Step(0.2, { R.Approach(1, K, 0.7, 0.0), R.Beyond(2, K, 20.0, 0.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	// waiting for ever for a vehicle that never moves, 5 m into the road (room for a part of me, not for all): the rule gives way after the patience time, but not at once
	Rig P(CrossRoads());
	P.JC.Step(100.0, { P.Approach(1, K, 0.7, 0.0), P.Beyond(2, K, 5.0, 0.0) });
	HTS_CHECK(P.JC.VerdictFor(1).bStop);
	P.JC.Step(120.0, { P.Approach(1, K, 0.7, 0.0), P.Beyond(2, K, 5.0, 0.0) });
	HTS_CHECK(P.JC.VerdictFor(1).bStop); // 20 s: the rule has not relaxed yet for keep-clear
	P.JC.Step(146.0, { P.Approach(1, K, 0.7, 0.0), P.Beyond(2, K, 5.0, 0.0) });
	HTS_CHECK(!P.JC.VerdictFor(1).bStop); // 46 s: patience is full
	// and it stays open for the claim time: one step of 'go' must not start the wait again (a bus that stood 45 s, went for one step and stood another 45 s)
	P.JC.Step(146.1, { P.Approach(1, K, 0.7, 0.0), P.Beyond(2, K, 5.0, 0.0) });
	HTS_CHECK(!P.JC.VerdictFor(1).bStop);
	P.JC.Step(150.0, { P.Approach(1, K, 0.7, 0.0), P.Beyond(2, K, 5.0, 0.0) });
	HTS_CHECK(!P.JC.VerdictFor(1).bStop);
	// the same vehicle standing 3 m into the road leaves no room at all (its rear is within 1.5 m of the mouth): patience never opens that, going on would only fill the junction
	Rig Q(CrossRoads());
	Q.JC.Step(100.0, { Q.Approach(1, K, 0.7, 0.0), Q.Beyond(2, K, 3.0, 0.0) });
	Q.JC.Step(146.0, { Q.Approach(1, K, 0.7, 0.0), Q.Beyond(2, K, 3.0, 0.0) });
	Q.JC.Step(300.0, { Q.Approach(1, K, 0.7, 0.0), Q.Beyond(2, K, 3.0, 0.0) });
	HTS_CHECK(Q.JC.VerdictFor(1).bStop && Q.JC.VerdictFor(1).Why == JunctionVerdict::Reason::ExitBlocked);
}

HTS_TEST(Junction_PatienceRelaxesTheTimeGapStepByStep)
{
	// The minor vehicle (the south arm's left turn) stands at its line; a main-road vehicle comes from the east at 12 m/s and never moves in this test
	// (a snapshot that repeats). Over the stretch where the two paths come together the minor vehicle is in the zone 3.0 s from now (start-up included)
	// and out of it, tail and all, after 5.1 s. The main vehicle D metres from its line, accelerating from 12 m/s towards the 13.9 m/s the connector
	// allows, is in the zone after 0.95 + (D - 2.8) / 13.9 s and out of it after 0.95 + (D + 8.9) / 13.9 s. The minor vehicle needs a gap of 1.8 s
	// to a main-road vehicle, which shrinks to 0.45 s between 20 s and 45 s of waiting.
	const auto WhenItGoes = [](double MainDist)
	{
		Rig R(TJunction());
		const int Kmin = R.Conn(2, 0), Kmaj = R.Conn(1, 0);
		for (double T = 0.0; T < 90.0; T += 0.5)
		{
			R.JC.Step(T, { R.Approach(1, Kmaj, MainDist, 12.0), R.Approach(2, Kmin, 0.7, 0.0) });
			if (!R.JC.VerdictFor(2).bStop) return T;
		}
		return -1.0;
	};
	// 100 m away: the minor vehicle is out of the zone more than 3.5 s before the main one is in it: it goes at once
	HTS_CHECK_EQ(WhenItGoes(100.0), 0.0);
	// 70 m away: too close for the gap of 1.8 s, but a gap of 0.7 s will do: after 35 s of waiting it goes in front of it
	const double InFront = WhenItGoes(70.0);
	HTS_CHECK_MSG(InFront >= 35.0 && InFront <= 36.0, "went at " + Show(InFront) + " s");
	// 8 m away: it is through the zone before the minor vehicle has started (it is out of it, at its present speed, after 2.4 s): the minor one goes
	// behind it once a gap of 0.57 s will do
	const double Behind = WhenItGoes(8.0);
	HTS_CHECK_MSG(Behind >= 37.0 && Behind <= 38.0, "went at " + Show(Behind) + " s");
	// 36 m away: too close to go in front of it and too far to go behind it, whatever the patience; and a vehicle that is rolling towards the
	// junction is not a rule the patience can set aside: the minor vehicle waits for it for ever (here it never gets past)
	HTS_CHECK_MSG(WhenItGoes(36.0) < 0.0, "the minor vehicle went although the main one was rolling in");
}

HTS_TEST(Junction_PatienceLetsOneOfFourWaitingVehiclesGoAndKeepsItsRight)
{
	// four vehicles that turn right, one on each arm, all standing at their marks: each has another on its right. The one that stopped first goes
	// first by first come first served; when they stopped together it is the lowest id. Whichever way, nobody waits for ever, and the vehicle that is
	// let through keeps the right for the claim time (the others do not take it back a step later).
	Rig R(CrossRoads());
	std::vector<int> Right;
	for (int Arm = 0; Arm < 4; ++Arm)
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
			if (R.Net.Connector(K).FromRoad == Arm && R.Net.Connector(K).Kind == ConnectorKind::Right) Right.push_back(K);
	HTS_REQUIRE(Right.size() == 4);
	double FirstGo = -1.0;
	int Goer = 0, GoSteps = 0;
	for (double T = 0.0; T <= 80.0; T += 1.0)
	{
		std::vector<JunctionVehicle> Vs;
		for (int I = 0; I < 4; ++I) Vs.push_back(R.Approach(I + 1, Right[static_cast<size_t>(I)], 0.7, 0.0));
		R.JC.Step(T, Vs);
		for (int I = 1; I <= 4; ++I)
			if (!R.JC.VerdictFor(I).bStop)
			{
				if (FirstGo < 0.0)
				{
					FirstGo = T;
					Goer = I;
				}
				if (I == Goer) ++GoSteps;
			}
	}
	HTS_CHECK_MSG(FirstGo >= 0.0 && FirstGo <= 50.0, "the first vehicle went at " + Show(FirstGo) + " s");
	HTS_CHECK_MSG(GoSteps >= 10, "the vehicle that was let through kept its right for only " + std::to_string(GoSteps) + " s");
}

HTS_TEST(Junction_LongestWaitIsRecorded)
{
	Rig R(TJunction());
	const int Kmin = R.Conn(2, 0), Kmaj = R.Conn(1, 0);
	R.JC.Step(0.0, { R.Approach(1, Kmaj, 20.0, 12.0), R.Approach(2, Kmin, 0.7, 0.0) });
	HTS_CHECK(R.JC.VerdictFor(2).bStop);
	R.JC.Step(5.0, { R.Approach(2, Kmin, 0.7, 0.0) }); // the main vehicle has gone: free
	HTS_CHECK(!R.JC.VerdictFor(2).bStop);
	HTS_CHECK_NEAR(R.JC.LongestWait(), 5.0, 1e-9);
	HTS_CHECK(R.JC.StopsIssued() >= 1);
}

HTS_TEST(Junction_AVehicleThatCannotStopGoesOnAndOthersAccountForIt)
{
	Rig R(CrossRoads());
	const int Ke = R.Conn(0, 2), Kn = R.Conn(3, 1);
	// the east vehicle is 14 m from the line at 14 m/s: it cannot stop (hard braking needs 17 m); the north one, rolling in 8 m from its line at
	// 6 m/s, would reach the meeting point right behind it and must wait
	R.JC.Step(0.0, { R.Approach(1, Ke, 14.0, 14.0), R.Approach(2, Kn, 5.0, 6.0) });
	HTS_CHECK(!R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Committed);
	HTS_CHECK(R.JC.VerdictFor(2).bStop && R.JC.VerdictFor(2).Why == JunctionVerdict::Reason::Priority);
	// a north vehicle that starts from its line takes so long to get there that the east one is long through: it may go
	R.JC.Step(1.0, { R.Approach(1, Ke, 5.0, 14.0), R.Approach(3, Kn, 0.7, 0.0) });
	HTS_CHECK(!R.JC.VerdictFor(3).bStop);
}

HTS_TEST(Junction_DivergingMovementsDoNotBlockEachOther)
{
	Rig R(CrossRoads());
	// two vehicles on the same arm leaving the same road end into different roads share the first metres but do not conflict as streams
	const int K1 = R.Conn(0, 2), K2 = R.Conn(0, 1);
	R.JC.Step(0.0, { R.Approach(1, K1, 0.7, 0.0), R.Approach(2, K2, 12.0, 4.0) });
	for (const NetFoe& F : R.Net.Connector(K1).Foes)
		if (F.Other == K2) HTS_CHECK(F.Kind == ConflictKind::Diverge);
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
}

// ---- properties ----------------------------------------------------------------------------------------------------------------

HTS_TEST(JunctionProperty_OfTwoConflictingVehiclesAtTheirLinesOnlyOneGoes)
{
	Rng Rn(HtsTest::G.Seed + 60);
	const std::vector<RoadGraph> Graphs = { TJunction(), CrossRoads(), MakeStar({ 0.0, 1.2, 2.5, 3.8, 5.0 }, { 0, 0, 1, 1, 1 }, ControlKind::Priority, std::vector<ControlKind>(5, ControlKind::Priority)) };
	int Checked = 0;
	for (const RoadGraph& Gr : Graphs)
	{
		Rig R(Gr);
		const int NK = R.Net.ConnectorCount();
		for (int Round = 0; Round < 3000 * HtsTest::G.Scale; ++Round)
		{
			const int A = Rn.RangeInt(0, NK - 1), B = Rn.RangeInt(0, NK - 1);
			if (A == B || R.Net.Connector(A).FromRoad == R.Net.Connector(B).FromRoad) continue;
			if (!R.Conflicts(A, B)) continue;
			++Checked;
			const double T = Round * 0.37;
			R.JC.Step(T, { R.Approach(2 * Round + 1, A, 0.7, 0.0), R.Approach(2 * Round + 2, B, 0.7, 0.0) });
			const bool bBothGo = !R.JC.VerdictFor(2 * Round + 1).bStop && !R.JC.VerdictFor(2 * Round + 2).bStop;
			if (bBothGo)
			{
				HTS_FAIL("both vehicles at their lines were told to go: connectors " + std::to_string(A) + " and " + std::to_string(B));
				return;
			}
		}
	}
	HTS_CHECK(Checked > 500);
}

HTS_TEST(JunctionProperty_ConflictingVehiclesNeverBothGoInsideTheTimeGap)
{
	// Two vehicles approaching with random distances and speeds: when both are told to go, their times at the meeting point are at least a gap apart
	// (the one that goes second arrives after the first has cleared, or clears before the first arrives). The times come from stepping each vehicle's
	// acceleration in small steps, independently of the control's formula. Two vehicles that both cannot stop have no choice and are left out.
	Rng Rn(HtsTest::G.Seed + 61);
	const std::vector<RoadGraph> Graphs = { TJunction(), CrossRoads(), MakeStar({ 0.0, 1.2, 2.5, 3.8, 5.0 }, { 0, 0, 1, 1, 1 }, ControlKind::Priority, std::vector<ControlKind>(5, ControlKind::Priority)) };
	int BothGo = 0;
	for (const RoadGraph& Gr : Graphs)
	{
		Rig R(Gr);
		const int NK = R.Net.ConnectorCount();
		const auto EtaBySteps = [&R](const JunctionVehicle& V, const NetConnector& C, double ConflictS)
		{
			const double ToEnd = V.Dir > 0 ? R.Net.RoadOf(V.RoadId).Length() - V.S : V.S;
			double Dist = std::max(0.0, ToEnd - V.HalfLen) + ConflictS;
			const double VMax = std::max(C.VmaxMs, 3.0);
			double Speed = std::max(V.V, 0.0), T = V.V < 0.5 ? JunctionParams().StartUpDelay : 0.0;
			const double Dt = 0.005;
			while (Dist > 0.0 && T < 300.0)
			{
				const double Next = Speed >= VMax ? Speed : std::min(Speed + V.Accel * Dt, VMax);
				Dist -= 0.5 * (Speed + Next) * Dt;
				Speed = Next;
				T += Dt;
			}
			return T;
		};
		for (int Round = 0; Round < 3000 * HtsTest::G.Scale; ++Round)
		{
			const int A = Rn.RangeInt(0, NK - 1), B = Rn.RangeInt(0, NK - 1);
			if (A == B || R.Net.Connector(A).FromRoad == R.Net.Connector(B).FromRoad || !R.Conflicts(A, B)) continue;
			const int IdX = 2 * Round + 1, IdZ = 2 * Round + 2; // the control remembers a vehicle by its id: a fresh pair every round
			const JunctionVehicle X = R.Approach(IdX, A, Rn.Range(2.0, 80.0), Rn.Range(0.0, 14.0));
			const JunctionVehicle Z = R.Approach(IdZ, B, Rn.Range(2.0, 80.0), Rn.Range(0.0, 14.0));
			R.JC.Step(Round * 0.5, { X, Z });
			const JunctionVerdict& VX = R.JC.VerdictFor(IdX);
			const JunctionVerdict& VZ = R.JC.VerdictFor(IdZ);
			if (VX.bStop || VZ.bStop) continue;
			if (VX.Why == JunctionVerdict::Reason::Committed && VZ.Why == JunctionVerdict::Reason::Committed) continue;
			++BothGo;
			for (const NetFoe& F : R.Net.Connector(A).Foes)
			{
				if (F.Other != B || F.Kind == ConflictKind::Diverge) continue;
				const double Ta = EtaBySteps(X, R.Net.Connector(A), F.MyS), Tb = EtaBySteps(Z, R.Net.Connector(B), F.OtherS);
				// whoever goes second must be a clear second: not within 0.3 s of the first (the control's own gap is 0.5 to 1.8 s with margins)
				if (std::fabs(Ta - Tb) < 0.3)
				{
					HTS_FAIL("both told to go with arrival times " + Show(Ta) + " and " + Show(Tb) + " at the meeting point: connectors " + std::to_string(A) + " (" + Show(X.V) + " m/s, s " + Show(X.S)
						+ ", " + ToString(VX.Why) + ") and " + std::to_string(B) + " (" + Show(Z.V) + " m/s, s " + Show(Z.S) + ", " + ToString(VZ.Why) + ")");
					return;
				}
			}
		}
	}
	HTS_CHECK(BothGo > 300);
}

HTS_TEST(JunctionProperty_ANeverMovingJunctionStillLetsSomebodyGoWithinTheLongestPatience)
{
	// vehicles that never move (a jam on every side): after the patience time at least one of them is told to go, whatever the layout
	Rng Rn(HtsTest::G.Seed + 62);
	const std::vector<RoadGraph> Graphs = { TJunction(), CrossRoads(), MakeStar({ 0.0, 1.2, 2.5, 3.8, 5.0 }, { 0, 0, 1, 1, 1 }, ControlKind::Priority, std::vector<ControlKind>(5, ControlKind::Priority)) };
	for (const RoadGraph& Gr : Graphs)
	{
		for (int Round = 0; Round < 150 * HtsTest::G.Scale; ++Round)
		{
			Rig R(Gr);
			const int NK = R.Net.ConnectorCount();
			std::vector<JunctionVehicle> Vs;
			std::vector<int> UsedRoads;
			const int N = Rn.RangeInt(2, 5);
			for (int I = 0; I < N; ++I)
			{
				const int K = Rn.RangeInt(0, NK - 1);
				const int FromRoad = R.Net.Connector(K).FromRoad;
				bool bUsed = false;
				for (int U : UsedRoads) bUsed |= U == FromRoad;
				if (bUsed) continue;
				UsedRoads.push_back(FromRoad);
				Vs.push_back(R.Approach(I + 1, K, Rn.Range(0.7, 3.0), 0.0));
			}
			bool bSomebodyWent = false;
			for (double T = 0.0; T <= 70.0 && !bSomebodyWent; T += 1.0)
			{
				R.JC.Step(T, Vs);
				for (const JunctionVehicle& V : Vs) bSomebodyWent |= !R.JC.VerdictFor(V.Id).bStop;
			}
			if (!bSomebodyWent)
			{
				HTS_FAIL("a junction with " + std::to_string(Vs.size()) + " standing vehicles never let one go");
				return;
			}
		}
	}
}

HTS_TEST(JunctionRobust_NonsenseVehiclesAreIgnored)
{
	Rig R(CrossRoads());
	const int K = R.Conn(0, 2);
	std::vector<JunctionVehicle> Vs;
	JunctionVehicle A = R.Approach(1, K, 10.0, 5.0);
	JunctionVehicle B = A;
	B.Id = 2;
	B.S = NoValue;
	JunctionVehicle C = A;
	C.Id = 3;
	C.RoadId = 9999;
	JunctionVehicle D = A;
	D.Id = 4;
	D.Connector = 9999;
	JunctionVehicle E = A;
	E.Id = 5;
	E.RoadId = -7;
	JunctionVehicle F = A;
	F.Id = 6;
	F.V = std::numeric_limits<double>::infinity();
	JunctionVehicle G = A; // route that does not leave this road end
	G.Id = 7;
	G.Connector = R.Conn(1, 3);
	Vs = { A, B, C, D, E, F, G };
	R.JC.Step(0.0, Vs);
	HTS_CHECK(!R.JC.VerdictFor(1).bStop);
	for (int Id = 2; Id <= 7; ++Id) HTS_CHECK_MSG(!R.JC.VerdictFor(Id).bStop, "id " + std::to_string(Id));
	R.JC.Step(1.0, {});
	HTS_CHECK(R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::None);
}

/** Debugging aid: run_tests.bat --filter Debug_JunctionGeometry --set geometry=1: the connectors of the test junctions, their lengths and where they meet. */
HTS_TEST(Debug_JunctionGeometry)
{
	if (HtsTest::Setting("geometry").empty()) return; // only when asked for
	for (int Which = 0; Which < 2; ++Which)
	{
		Rig R(Which == 0 ? CrossRoads() : TJunction());
		std::printf("    %s\n", Which == 0 ? "cross roads" : "T junction");
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
		{
			const NetConnector& C = R.Net.Connector(K);
			std::printf("    connector %d: road %d -> %d, length %.1f, vmax %.1f, rank %d, arrival dir (%.2f, %.2f)\n", K, C.FromRoad, C.ToRoad, C.Length, C.VmaxMs, C.Rank, C.ArrivalDir.X, C.ArrivalDir.Y);
			for (const NetFoe& F : C.Foes) std::printf("        foe %d kind %d: my s %.1f, his s %.1f\n", F.Other, static_cast<int>(F.Kind), F.MyS, F.OtherS);
		}
	}
}

/** Debugging aid: --filter Debug_JunctionNearMisses --set near=1: pairs of connectors whose centre lines come closer than 3.2 m without a recorded conflict. */
HTS_TEST(Debug_JunctionNearMisses)
{
	if (HtsTest::Setting("near").empty()) return; // only when asked for
	for (int Which = 0; Which < 2; ++Which)
	{
		Rig R(Which == 0 ? CrossRoads() : TJunction());
		std::printf("    %s\n", Which == 0 ? "cross roads" : "T junction");
		for (int A = 0; A < R.Net.ConnectorCount(); ++A)
			for (int B = A + 1; B < R.Net.ConnectorCount(); ++B)
			{
				const NetConnector& CA = R.Net.Connector(A);
				const NetConnector& CB = R.Net.Connector(B);
				const Road& PA = R.Net.RoadOf(CA.PathRoadId);
				const Road& PB = R.Net.RoadOf(CB.PathRoadId);
				double Best = 1e9, SA = 0.0, SB = 0.0;
				for (double Sa = 0.0; Sa <= CA.Length; Sa += 0.5)
					for (double Sb = 0.0; Sb <= CB.Length; Sb += 0.5)
					{
						const double D = (PA.Point(Sa).XY() - PB.Point(Sb).XY()).Length();
						if (D < Best)
						{
							Best = D;
							SA = Sa;
							SB = Sb;
						}
					}
				bool bRecorded = false;
				int Kind = -1;
				for (const NetFoe& F : CA.Foes)
					if (F.Other == B)
					{
						bRecorded = true;
						Kind = static_cast<int>(F.Kind);
					}
				if (Best < 3.2 && (!bRecorded || Kind == 1 || Kind == 0))
					std::printf("    %d (%d->%d) and %d (%d->%d): closest %.2f m at s %.1f / %.1f, conflict recorded %s kind %d\n", A, CA.FromRoad, CA.ToRoad, B, CB.FromRoad, CB.ToRoad, Best, SA, SB, bRecorded ? "yes" : "NO", Kind);
			}
	}
}

/** Debugging aid: --filter Debug_JunctionFourWay --set fourway=1: four standing vehicles that turn right, one on each arm, and the verdicts over time. */
HTS_TEST(Debug_JunctionFourWay)
{
	if (HtsTest::Setting("fourway").empty()) return; // only when asked for
	Rig R(CrossRoads());
	std::vector<int> Right;
	for (int Arm = 0; Arm < 4; ++Arm)
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
			if (R.Net.Connector(K).FromRoad == Arm && R.Net.Connector(K).Kind == ConnectorKind::Right) Right.push_back(K);
	const double Gap = std::atof(HtsTest::Setting("gap", "0.7").c_str());
	for (double T = 0.0; T <= 60.0; T += 1.0)
	{
		std::vector<JunctionVehicle> Vs;
		for (int I = 0; I < 4; ++I) Vs.push_back(R.Approach(I + 1, Right[static_cast<size_t>(I)], Gap, 0.0));
		R.JC.Step(T, Vs);
		if (static_cast<int>(T) % 5 == 0 || (T > 40.0 && T < 50.0))
		{
			std::printf("    t %.0f:", T);
			for (int I = 1; I <= 4; ++I) std::printf(" #%d %s %s |", I, R.JC.VerdictFor(I).bStop ? "STOP" : "go  ", R.JC.VerdictFor(I).bStop ? ToString(R.JC.VerdictFor(I).Why) : "");
			std::printf("\n");
		}
	}
}

/** Debugging aid: --filter Debug_JunctionSetbacks --set setbacks=1: how far back vehicles must stand for each movement of the test junctions. */
HTS_TEST(Debug_JunctionSetbacks)
{
	if (HtsTest::Setting("setbacks").empty()) return; // only when asked for
	for (int Which = 0; Which < 2; ++Which)
	{
		Rig R(Which == 0 ? CrossRoads() : TJunction());
		std::printf("    %s\n", Which == 0 ? "cross roads" : "T junction");
		for (int K = 0; K < R.Net.ConnectorCount(); ++K)
		{
			const NetConnector& C = R.Net.Connector(K);
			std::printf("    connector %d (%d->%d) kind %d rank %d: setback %.1f m, max curvature %.3f, near:", K, C.FromRoad, C.ToRoad, static_cast<int>(C.Kind), C.Rank, C.Setback, C.MaxCurvature);
			for (int F : C.Near)
			{
				const NetZone Z = R.Net.ZoneBetween(K, F, 2.0 * 1.25 + 0.4, 3.8, 3.8, 2.5);
				std::printf(" %d(rank %d%s zone %.1f..%.1f)", F, R.Net.Connector(F).Rank, Z.bAny ? "" : " none", Z.AEnter, Z.AExit);
			}
			std::printf("\n");
		}
	}
}

/** Debugging aid: --filter Debug_ZonePair --set a=2 --set b=9 --set need=2.9: the extended paths of two connectors, point by point where they are within the need. */
HTS_TEST(Debug_ZonePair)
{
	if (HtsTest::Setting("a").empty()) return; // only when asked for
	Rig R(HtsTest::Setting("graph") == "5" ? MakeStar({ 0.0, 1.2, 2.5, 3.8, 5.0 }, { 0, 0, 1, 1, 1 }, ControlKind::Priority, std::vector<ControlKind>(5, ControlKind::Priority)) :
		HtsTest::Setting("graph") == "t" ? TJunction() : CrossRoads());
	const int A = std::atoi(HtsTest::Setting("a").c_str()), B = std::atoi(HtsTest::Setting("b", "0").c_str());
	const double Need = std::atof(HtsTest::Setting("need", "2.9").c_str());
	const double Hla = std::atof(HtsTest::Setting("hla", "0").c_str()), Hlb = std::atof(HtsTest::Setting("hlb", "0").c_str());
	for (int Which = 0; Which < 2; ++Which)
	{
		const int K = Which == 0 ? A : B;
		const Road& P = R.Net.RoadOf(R.Net.Connector(K).PathRoadId);
		std::printf("    connector %d: length %.2f spacing %.3f start (%.2f, %.2f) tangent (%.2f, %.2f) end (%.2f, %.2f) tangent (%.2f, %.2f)\n", K, P.Length(), P.Spacing(), P.PointAtIndex(0).X, P.PointAtIndex(0).Y, P.Tangent(0.0).X,
			P.Tangent(0.0).Y, P.PointAtIndex(P.Count() - 1).X, P.PointAtIndex(P.Count() - 1).Y, P.Tangent(P.Length()).X, P.Tangent(P.Length()).Y);
	}
	const NetZone Z = R.Net.ZoneBetween(A, B, Need, Hla, Hlb, 2.5);
	std::printf("    zone with need %.2f and half lengths %.1f / %.1f: any %d, A %.1f..%.1f, B %.1f..%.1f\n", Need, Hla, Hlb, Z.bAny ? 1 : 0, Z.AEnter, Z.AExit, Z.BEnter, Z.BExit);
	for (int K : { A, B })
	{
		const NetConnector& C = R.Net.Connector(K);
		std::printf("    connector %d (%d->%d, kind %d, rank %d, length %.1f) is near:", K, C.FromRoad, C.ToRoad, static_cast<int>(C.Kind), C.Rank, C.Length);
		for (int F : C.Near) std::printf(" %d", F);
		std::printf("\n");
	}
}

// ---- ghosts: vehicles asked about the junction after the next road ------------------------------------------------------------------

HTS_TEST(Junction_AVehicleIsNeverItsOwnRival)
{
	// a short loop road brings a vehicle back to the junction it came from: its ghost asks about the road it is standing on
	Rig R(TJunction());
	const int K = R.Conn(2, 0); // south arm to the west arm
	HTS_REQUIRE(K >= 0);
	const int Offset = 1 << 28;
	JunctionVehicle Ghost = R.Approach(7 + Offset, K, 30.0, 0.0);
	Ghost.bGhost = true;
	JunctionVehicle Real = R.Beyond(7, K, 5.0, 0.0); // standing at the mouth of the road the ghost would drive onto
	R.JC.Step(10.0, { Real, Ghost });
	HTS_CHECK_MSG(R.JC.VerdictFor(7 + Offset).Why == JunctionVerdict::Reason::ExitBlocked, "without an owner the road is blocked by the vehicle the ghost stands for");
	Ghost.Owner = 7;
	Real.Owner = 7;
	R.JC.Step(11.0, { Real, Ghost });
	HTS_CHECK_MSG(!R.JC.VerdictFor(7 + Offset).bStop, "a vehicle is not blocked by itself");
	// somebody else standing there does block
	JunctionVehicle Other = R.Beyond(8, K, 5.0, 0.0);
	R.JC.Step(12.0, { Other, Ghost });
	HTS_CHECK(R.JC.VerdictFor(7 + Offset).bStop && R.JC.VerdictFor(7 + Offset).Why == JunctionVerdict::Reason::ExitBlocked);
}

HTS_TEST(Junction_NobodyWaitsForAVehicleThatIsHeldUpByHim)
{
	// A loop road of 5 m leaves the junction by one port and comes back by the other. B stands at the mouth of the loop (its stop mark, a setback away
	// from the far end, lies outside a road that short) and wants to leave it by the far end; A wants to enter the loop from the east arm and has the better right.
	// A cannot go: B blocks the road. B must not wait for A, who cannot move: nobody gives way to a vehicle that waits for him.
	Rig R(MakeTWithAStubLoop());
	HTS_CHECK(R.Faults.ErrorCount == 0);
	int Ka = -1, Kb = -1;
	for (int K = 0; K < R.Net.ConnectorCount(); ++K)
	{
		const NetConnector& C = R.Net.Connector(K);
		if (C.FromRoad == 1 && C.ToRoad == 2 && C.ToEnd == 0) Ka = K;
		if (C.FromRoad == 2 && C.FromEnd == 1 && C.ToRoad == 1) Kb = K;
	}
	HTS_REQUIRE(Ka >= 0 && Kb >= 0);
	const NetZone Z = R.JC.ZoneFor(R.Approach(1, Ka, 0.7, 0.0), Ka, R.Approach(2, Kb, 0.7, 0.0), Kb);
	HTS_CHECK_MSG(Z.bAny, "the two movements have no zone: the test does not set up the meeting it is about");
	JunctionVehicle A = R.Approach(1, Ka, 0.7, 0.0);
	JunctionVehicle B = R.Beyond(2, Ka, 0.4, 0.0); // on the loop, 0.4 m from the end where A would come in, heading away from it
	B.Connector = Kb;
	for (double T = 0.0; T < 60.0; T += 0.5) R.JC.Step(T, { A, B });
	HTS_CHECK_MSG(R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::ExitBlocked, "A waits for the road to clear");
	HTS_CHECK_MSG(!R.JC.VerdictFor(2).bStop, "B waits for A, who is held up by B");
}

HTS_TEST(Junction_AVehicleAheadOnTheExitRoadDoesNotWaitForOneThatComesOutBehindHim)
{
	// The loop road again (14 m long). Y is inside the movement from the east arm into the loop, at the end of its path, standing: its exit is the loop, where X
	// already is, 4 m beyond the mouth, standing, wanting to leave the loop by its far end. The two movements meet in the junction. Y comes out behind X, so X
	// does not wait for Y to clear the zone (Y waits for X to move on): without this rule they stand for ever.
	Rig R(MakeTWithAStubLoop(1.6, 4.5));
	int Ka = -1, Kb = -1;
	for (int K = 0; K < R.Net.ConnectorCount(); ++K)
	{
		const NetConnector& C = R.Net.Connector(K);
		if (C.FromRoad == 1 && C.ToRoad == 2 && C.ToEnd == 0) Ka = K;
		if (C.FromRoad == 2 && C.FromEnd == 1 && C.ToRoad == 1) Kb = K;
	}
	HTS_REQUIRE(Ka >= 0 && Kb >= 0);
	const JunctionVehicle Y = R.Inside(2, Ka, R.Net.Connector(Ka).Length - 1.0, 0.0);
	JunctionVehicle X = R.Beyond(1, Ka, 4.0, 0.0);
	X.Connector = Kb;
	HTS_REQUIRE(R.JC.ZoneFor(X, Kb, Y, Ka).bAny); // the two movements must have a zone, else the test does not set up the meeting it is about
	R.JC.Step(0.0, { X, Y });
	HTS_CHECK_MSG(!R.JC.VerdictFor(1).bStop, "X waits for the vehicle that comes out behind him");
	// close to his own line the rule is off: the vehicle still inside the junction is in his way then
	Rig R2(MakeTWithAStubLoop(1.6, 4.5));
	JunctionVehicle Near = R2.Beyond(1, Ka, 11.0, 0.0);
	Near.Connector = Kb;
	R2.JC.Step(0.0, { Near, Y });
	HTS_CHECK_MSG(R2.JC.VerdictFor(1).bStop && R2.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Occupied, "near his line X must wait for the vehicle in the zone");
	// and without the rule he waits for ever
	JunctionParams Off;
	Off.BehindSkipDistance = 1.0e9;
	Rig R3(MakeTWithAStubLoop(1.6, 4.5), Off);
	R3.JC.Step(0.0, { X, Y });
	HTS_CHECK_MSG(R3.JC.VerdictFor(1).bStop && R3.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Occupied, "without the rule X waits for the vehicle behind him");
}

HTS_TEST(Junction_NobodyGivesWayToAVehicleTheWorldHoldsAtItsLine)
{
	// the main road has the right of way; its vehicle stands at the line because the world holds it there (metering, entry reservation). The minor road goes.
	Rig R(TJunction());
	const int Kminor = R.Conn(2, 0), Kmain = R.Conn(1, 0);
	HTS_REQUIRE(Kminor >= 0 && Kmain >= 0);
	JunctionVehicle Major = R.Approach(2, Kmain, 0.7, 0.0);
	R.JC.Step(0.0, { R.Approach(1, Kminor, 0.7, 0.0), Major });
	HTS_REQUIRE(R.JC.VerdictFor(1).bStop); // the set-up: without the hold the minor road waits for it
	Rig R2(TJunction());
	Major.bHeld = true;
	R2.JC.Step(0.0, { R2.Approach(1, Kminor, 0.7, 0.0), Major });
	HTS_CHECK_MSG(!R2.JC.VerdictFor(1).bStop, "gives way to a vehicle that cannot move");
	// the vehicle queued behind the held one cannot get there first either
	Rig R3(TJunction());
	R3.JC.Step(0.0, { R3.Approach(1, Kminor, 0.7, 0.0), Major, R3.Approach(3, Kmain, 9.0, 0.0) });
	HTS_CHECK_MSG(!R3.JC.VerdictFor(1).bStop, "gives way to a vehicle queued behind a held one");
	// but one that is too fast to stop is on its way whatever the world wants: room is made for it
	Rig R4(TJunction());
	JunctionVehicle Fast = R4.Approach(2, Kmain, 3.0, 12.0);
	Fast.bHeld = true;
	R4.JC.Step(0.0, { R4.Approach(1, Kminor, 0.7, 0.0), Fast });
	HTS_CHECK_MSG(R4.JC.VerdictFor(1).bStop, "drives into a vehicle that cannot stop");
}

HTS_TEST(Junction_AHeldVehicleDoesNotTakeThePatienceTurn)
{
	// a main road vehicle that never moves, and two minor ones that wait for it, from opposite sides. The one that has waited longer is held by the world:
	// the patience turn must go to the other one, else it stands as long as the hold lasts
	Rig R(MakeStar({ 0.0, Pi2, Pi, 3.0 * Pi2 }, { 0, 1, 0, 1 }, ControlKind::Priority, std::vector<ControlKind>(4, ControlKind::Priority)));
	const int Kz = R.Conn(0, 2), Kh = R.Conn(1, 3), Kf = R.Conn(3, 1);
	HTS_REQUIRE(Kz >= 0 && Kh >= 0 && Kf >= 0);
	const JunctionVehicle Z = R.Approach(1, Kz, 0.7, 0.0), F = R.Approach(3, Kf, 0.7, 0.0);
	JunctionVehicle H = R.Approach(2, Kh, 0.7, 0.0);
	H.bHeld = true;
	R.JC.Step(0.0, { Z, H });
	HTS_REQUIRE(R.JC.VerdictFor(2).bStop);
	bool bWent = false;
	for (double T = 1.0; T <= R.JC.Parameters().PatienceFull + 3.0 && !bWent; T += 0.5)
	{
		R.JC.Step(T, { Z, H, F });
		bWent = !R.JC.VerdictFor(3).bStop;
		if (T < 2.0) HTS_REQUIRE(!bWent); // it does have to give way
	}
	HTS_CHECK_MSG(bWent, "the free vehicle never gets the patience turn");
}

HTS_TEST(JunctionProperty_HeldVehiclesNeverStopTheOthersFromGettingATurn)
{
	// vehicles that never move, some of them held by the world, some becoming held or free while they wait: whenever one is free, a free one is told to
	// go within the longest patience, whatever the layout
	Rng Rn(HtsTest::G.Seed + 91);
	const std::vector<RoadGraph> Graphs = { TJunction(), CrossRoads(), MakeFiveArm() };
	for (const RoadGraph& Gr : Graphs)
	{
		for (int Round = 0; Round < 400 * HtsTest::G.Scale; ++Round)
		{
			Rig R(Gr);
			std::vector<JunctionVehicle> Vs;
			std::vector<int> UsedRoads;
			const int N = Rn.RangeInt(2, 9);
			for (int I = 0; I < N; ++I)
			{
				const int K = Rn.RangeInt(0, R.Net.ConnectorCount() - 1);
				const int FromRoad = R.Net.Connector(K).FromRoad;
				bool bUsed = false;
				for (int U : UsedRoads) bUsed |= U == FromRoad;
				if (bUsed) continue;
				UsedRoads.push_back(FromRoad);
				Vs.push_back(R.Approach(I + 1, K, Rn.Range(0.7, 3.0), 0.0));
				Vs.back().bHeld = Vs.size() > 1 && Rn.RangeInt(0, 2) == 0;
			}
			const int Flip = Rn.RangeInt(1, static_cast<int>(Vs.size())) - 1; // this one changes its hold part way
			const double FlipAt = Rn.Range(5.0, 40.0);
			bool bFreeWent = false, bFlipped = false;
			for (double T = 0.0; T <= 110.0 && !bFreeWent; T += 1.0)
			{
				if (Flip > 0 && !bFlipped && T >= FlipAt) { Vs[static_cast<size_t>(Flip)].bHeld = !Vs[static_cast<size_t>(Flip)].bHeld; bFlipped = true; }
				R.JC.Step(T, Vs);
				for (const JunctionVehicle& V : Vs) bFreeWent |= !V.bHeld && !R.JC.VerdictFor(V.Id).bStop;
			}
			if (!bFreeWent)
			{
				HTS_FAIL("round " + std::to_string(Round) + ": " + std::to_string(Vs.size()) + " standing vehicles, no free one ever goes");
				return;
			}
		}
	}
}

HTS_TEST(Junction_ASteadyPriorityStreamCannotHoldTheMinorRoadForEver)
{
	// a main road vehicle every 4 s at 10 m/s; they brake when the control tells them to and drive on past the line when it does not. The waiting vehicle
	// gets its turn soon after the longest patience, not before, because the ones coming are made to stop for it. Every 10 s there is one tick with nothing
	// coming and it creeps: a 'go' too short to get in on must not start the patience again
	Rig R(TJunction());
	const int Kminor = R.Conn(2, 0), Kmain = R.Conn(1, 0);
	HTS_REQUIRE(Kminor >= 0 && Kmain >= 0);
	const JunctionVehicle Minor = R.Approach(1, Kminor, 0.7, 0.0);
	const double Full = R.JC.Parameters().PatienceFull, Dt = 0.1;
	struct Car { int Id; double Dist, V; };
	std::vector<Car> Main;
	double WentAt = -1.0;
	int Next = 10, Free = 0;
	for (int I = 0; I < static_cast<int>((Full + 40.0) / Dt) && WentAt < 0.0; ++I)
	{
		if (I % 40 == 0) Main.push_back({ Next++, 70.0, 10.0 });
		const bool bBlink = I % 100 == 99;
		std::vector<JunctionVehicle> Vs = { Minor };
		if (bBlink) Vs[0].V = 1.5; // it starts to creep forward
		if (!bBlink) for (const Car& C : Main) Vs.push_back(R.Approach(C.Id, Kmain, C.Dist, C.V));
		R.JC.Step(I * Dt, Vs);
		Free = R.JC.VerdictFor(1).bStop ? 0 : Free + 1;
		if (Free >= 10) WentAt = (I - 9) * Dt; // a whole second of 'go': it is away
		for (size_t K = 0; K < Main.size(); ++K)
		{
			Car& C = Main[K];
			const JunctionVerdict& Vd = R.JC.VerdictFor(C.Id);
			double Room = Vd.bStop ? Vd.StopIn : 1.0e9;
			if (K > 0) Room = Min(Room, C.Dist - Main[K - 1].Dist - 6.0); // behind the one ahead
			const double Target = std::sqrt(2.0 * 1.5 * Max(Room - 0.5, 0.0)); // eases off to stand there, as the driver does
			C.V = Max(Min(Min(C.V + 2.0 * Dt, 10.0), Target), Max(C.V - 6.0 * Dt, 0.0));
			C.Dist -= C.V * Dt;
		}
		while (!Main.empty() && Main.front().Dist < 0.0) Main.erase(Main.begin()); // it is through
	}
	HTS_CHECK_MSG(WentAt >= Full && WentAt <= Full + 15.0, "went at " + Show(WentAt));
}

HTS_TEST(Junction_AVehicleToldToGoThatStaysPutDoesNotTakeOverTheJunction)
{
	// the minor vehicle waits once, is then told to go and does not move (something the control does not know holds it). A main road vehicle that comes
	// to its line long after is not made to wait for it
	Rig R(TJunction());
	const int Kminor = R.Conn(2, 0), Kmain = R.Conn(1, 0);
	HTS_REQUIRE(Kminor >= 0 && Kmain >= 0);
	const JunctionVehicle Minor = R.Approach(1, Kminor, 0.7, 0.0);
	R.JC.Step(0.0, { Minor, R.Approach(2, Kmain, 20.0, 8.0) });
	HTS_REQUIRE(R.JC.VerdictFor(1).bStop);
	for (double T = 0.5; T < 60.0; T += 0.5) R.JC.Step(T, { Minor });
	HTS_REQUIRE(!R.JC.VerdictFor(1).bStop);
	// it has waited, so it may hold the main road for one claim; but not for longer than that
	double MainWent = -1.0;
	for (double T = 60.0; T < 200.0 && MainWent < 0.0; T += 0.5)
	{
		R.JC.Step(T, { Minor, R.Approach(3, Kmain, 0.7, 0.0) });
		if (!R.JC.VerdictFor(3).bStop && T > 60.0) MainWent = T;
	}
	HTS_CHECK_MSG(MainWent > 0.0 && MainWent <= 60.0 + R.JC.Parameters().ClaimTime + 2.0, "the main road went at " + Show(MainWent));
}

HTS_TEST(Junction_AQueueThatKeepsSomebodyOutOfItsRoadGetsItsTurnAtOnce)
{
	// the main road vehicle never moves; two minor ones wait, one behind the other, and somebody has stood 50 s until their road is clear. The first gets the
	// patience turn at once, and the second one as soon as the first is in the junction and away (not when the first one's claim runs out)
	for (const double HoldsUp : { 0.0, 50.0 })
	{
		Rig R(TJunction());
		const int Kminor = R.Conn(2, 0), Kmain = R.Conn(1, 0);
		HTS_REQUIRE(Kminor >= 0 && Kmain >= 0);
		const JunctionVehicle Major = R.Approach(9, Kmain, 0.7, 0.0);
		JunctionVehicle A = R.Approach(1, Kminor, 0.7, 0.0), B = R.Approach(2, Kminor, 7.0, 0.0);
		A.HoldsUpFor = B.HoldsUpFor = HoldsUp;
		for (double T = 0.0; T < 2.0; T += 0.5) R.JC.Step(T, { Major, A, B });
		HTS_CHECK_MSG(R.JC.VerdictFor(1).bStop == (HoldsUp == 0.0), "first of the queue, somebody held up for " + Show(HoldsUp));
		if (HoldsUp == 0.0) continue;
		R.JC.Step(2.0, { Major, R.Inside(1, Kminor, 2.0, 3.0), B });
		B = R.Approach(2, Kminor, 0.7, 0.0);
		B.HoldsUpFor = HoldsUp;
		for (double T = 4.0; T < 6.0; T += 0.5) R.JC.Step(T, { Major, B });
		HTS_CHECK_MSG(!R.JC.VerdictFor(2).bStop, "the second of the queue waits for the first one's claim");
	}
}

HTS_TEST(Junction_AVehicleBehindOneThatWasToldToGoIsNotQueued)
{
	// L waits for the road beyond to clear and is then told to go; F follows it. X, nearer to its own line and so decided before L, must reckon with F:
	// L waited once, but it is not waiting now
	Rig R(TJunction());
	const int Kminor = R.Conn(2, 0), Kmain = R.Conn(1, 0);
	HTS_REQUIRE(Kminor >= 0 && Kmain >= 0);
	const JunctionVehicle L = R.Approach(2, Kmain, 3.0, 0.0), F = R.Approach(3, Kmain, 10.0, 0.0), X = R.Approach(1, Kminor, 0.7, 0.0);
	R.JC.Step(0.0, { L, F, R.Beyond(9, Kmain, 2.5, 0.0) });
	HTS_REQUIRE(R.JC.VerdictFor(2).bStop);
	R.JC.DebugId = 1;
	R.JC.Step(0.5, { L, F, X });
	HTS_CHECK_MSG(R.JC.DebugText.find("#3 (conn " + std::to_string(Kmain) + "): queued") != std::string::npos, "while L waits F is queued: " + R.JC.DebugText);
	HTS_REQUIRE(!R.JC.VerdictFor(2).bStop);
	R.JC.Step(1.0, { L, F, X });
	HTS_CHECK_MSG(R.JC.DebugText.find("queued") == std::string::npos, R.JC.DebugText);
}

HTS_TEST(Junction_AGhostStandsInLineAsLongAsItsVehicleHasStood)
{
	// two equal movements that cross: a real vehicle has stood at its line since t = 0; the ghost of a vehicle that has stood for 30 s elsewhere goes before it
	// (first come, first served over the whole wait), and one that has just stopped waits
	Rig R(CrossRoads());
	const int Ke = R.Conn(0, 2), Kn = R.Conn(3, 1);
	HTS_REQUIRE(Ke >= 0 && Kn >= 0);
	const int Offset = 1 << 28;
	for (double Stood : { 30.0, 0.0 })
	{
		Rig R2(CrossRoads());
		JunctionVehicle Ghost = R2.Approach(2 + Offset, Kn, 8.0, 0.0);
		Ghost.bGhost = true;
		Ghost.Owner = 2;
		Ghost.StoodFor = Stood;
		for (int T = 0; T < 4; ++T) R2.JC.Step(static_cast<double>(T), { R2.Approach(1, Ke, 0.7, 0.0), Ghost });
		if (Stood > 0.0) HTS_CHECK_MSG(!R2.JC.VerdictFor(2 + Offset).bStop, "the ghost of a vehicle that has stood 30 s goes first");
		else HTS_CHECK_MSG(R2.JC.VerdictFor(2 + Offset).bStop, "the ghost of a vehicle that has only just stopped waits for the one at the line");
		HTS_CHECK(!R2.JC.VerdictFor(1).bStop); // a standing ghost is nobody's rival: the real vehicle is not held by it
	}
}

HTS_TEST(Junction_ARollingGhostIsSeenAndAStandingOneIsNot)
{
	// a ghost with the priority that rolls towards the junction will be there when it says: the minor road waits for it; one that stands is not a rival
	Rig R(TJunction());
	const int Kminor = R.Conn(2, 0), Kmain = R.Conn(1, 0); // south to west; east to west (main road, rank 0)
	HTS_REQUIRE(Kminor >= 0 && Kmain >= 0);
	const int Offset = 1 << 28;
	JunctionVehicle Rolling = R.Approach(5 + Offset, Kmain, 14.0, 10.0);
	Rolling.bGhost = true;
	Rolling.Owner = 5;
	R.JC.Step(1.0, { R.Approach(1, Kminor, 0.7, 0.0), Rolling });
	R.JC.Step(2.0, { R.Approach(1, Kminor, 0.7, 0.0), Rolling });
	HTS_CHECK_MSG(R.JC.VerdictFor(1).bStop && R.JC.VerdictFor(1).Why == JunctionVerdict::Reason::Priority, "the minor road waits for a ghost rolling in at 10 m/s");
	Rig R2(TJunction());
	JunctionVehicle Standing = R2.Approach(5 + Offset, Kmain, 14.0, 0.0);
	Standing.bGhost = true;
	Standing.Owner = 5;
	R2.JC.Step(1.0, { R2.Approach(1, Kminor, 0.7, 0.0), Standing });
	R2.JC.Step(2.0, { R2.Approach(1, Kminor, 0.7, 0.0), Standing });
	HTS_CHECK_MSG(!R2.JC.VerdictFor(1).bStop, "a ghost that stands is not a rival");
}
