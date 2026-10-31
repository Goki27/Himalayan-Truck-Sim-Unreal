#include "HtsTest.h"

#include "ScenarioSim.h"

// The 20 reproducible traffic scenarios of the producer's directive (29 Oct 2026, Part 10.2), on synthetic roads at REAL widths (Uttarakhand:
// single lane 3.75 m, intermediate 5.5 m, two-lane 7.0 m; IRC:73 passing places 3.75 m x 30 m plus tapers; IRC:73 hairpin apex widths) until the
// 1:1 corridor exists. Every scenario captures positions, headings, actual road width, envelopes, minimum clearance, state transitions, the chosen
// yielder, reverse feasibility, collisions and the completion or failure reason (Scenario::Report; CSV + text with HTS_SCENARIO_OUT). None widens a road.

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	RealRoad Straight(double Len, double Width)
	{
		RealRoad R;
		R.Pieces = { Piece{ Len, 0.0, true } };
		R.Width = [Width](double) { return Width; };
		return R;
	}

	VehicleEnvelope Env(VehicleClass C, double Load = 0.5)
	{
		VehicleEnvelope E = ClassEnvelope(C);
		E.Load = Load;
		return E;
	}

	/** What every scenario must show: no contact, nobody off the road, clearance kept, every vehicle through (unless the scenario says otherwise). */
	void Judge(Scenario& Sc, bool bArrived, bool bExpectArrive = true, double MinClearanceKept = 0.25)
	{
		const std::string Rep = Sc.Report();
		if (HtsTest::G.bVerbose) std::printf("%s", Rep.c_str());
		HTS_CHECK_MSG(Sc.Collisions == 0, Sc.FirstCollision + "\n" + Rep);
		HTS_CHECK_MSG(Sc.OffRoad == 0, Sc.FirstOffRoad + "\n" + Rep);
		HTS_CHECK_MSG(Sc.MinClearance >= MinClearanceKept, "min clearance " + Show(Sc.MinClearance) + "\n" + Rep);
		if (bExpectArrive) HTS_CHECK_MSG(bArrived, "not everybody arrived\n" + Rep);
		for (const SimAgent& A : Sc.Agents) HTS_CHECK_MSG(A.MaxSpeedOverSight < 0.3, A.Label + " faster than its sight allows by " + Show(A.MaxSpeedOverSight) + "\n" + Rep);
	}

	/** A 3.75 m single lane on a steady 10 % grade with a bay for the descending side; the climbing loaded truck should never have to stop. */
	Scenario* UphillTruck(const char* Name, double Load, double Mu)
	{
		RealRoad R = Straight(600.0, 3.75);
		R.Height = [](double S) { return 0.10 * S; };
		R.Bays = { Bay{ 250.0, 295.0, 1, 3.75 } };
		Scenario* Sc = new Scenario(Name, R);
		Sc->C.Mu = Mu;
		Sc->Add(1, "truck", Env(VehicleClass::RigidTruck, Load), 50.0, 1, 5.0, 11.0, 590.0);
		Sc->Add(2, "car", Env(VehicleClass::Car), 550.0, -1, 8.0, 11.0, 10.0);
		return Sc;
	}

	/** A blind right-hand bend (radius 30 m, 90 degrees) cut into a hillside that fills the inside of the bend (x < 176 m, y > 4 m: the road runs east
	 *  along y = 0, then south along x = 180): line of sight over the terrain, not the road's own sight. */
	Scenario* BlindBend(const char* Name, double Mu)
	{
		RealRoad R;
		R.Pieces = { Piece{ 150.0, 0.0, true }, Piece{ Pi * 15.0, 30.0, true }, Piece{ 150.0, 0.0, true } };
		R.Width = [](double S) { return Taper(S, 60.0, 100.0, 5.5, 3.75); }; // a wider stretch before the bend
		Scenario* Sc = new Scenario(Name, R);
		Sc->C.Mu = Mu;
		Sc->C.LineOfSight = [](const Vec3& A, const Vec3& Q)
		{
			// the segment meets the quadrant if an end is inside or it crosses the boundary x = 176 (above y 4) or y = 4 (left of x 176)
			auto In = [](const Vec2& P) { return P.X < 176.0 && P.Y > 4.0; };
			const Vec2 P0 = A.XY(), P1 = Q.XY();
			if (In(P0) || In(P1)) return false;
			if ((P0.X - 176.0) * (P1.X - 176.0) < 0.0)
			{
				const double T = (176.0 - P0.X) / (P1.X - P0.X);
				if (P0.Y + T * (P1.Y - P0.Y) > 4.0) return false;
			}
			if ((P0.Y - 4.0) * (P1.Y - 4.0) < 0.0)
			{
				const double T = (4.0 - P0.Y) / (P1.Y - P0.Y);
				if (P0.X + T * (P1.X - P0.X) < 176.0) return false;
			}
			return true;
		};
		Sc->Add(1, "carA", Env(VehicleClass::Car), 20.0, 1, 11.0, 13.0, 340.0);
		Sc->Add(2, "carB", Env(VehicleClass::Car), 330.0, -1, 11.0, 13.0, 10.0);
		return Sc;
	}

	/** Two trucks on a 700 m single lane, bays only near the ends. */
	Scenario* Deadlock(const char* Name, double Len, double SA, double SB, double BayA1, double BayB0)
	{
		RealRoad R = Straight(Len, 3.75);
		R.Bays = { Bay{ 0.0, BayA1, -1, 3.75 }, Bay{ BayB0, Len, 1, 3.75 } };
		Scenario* Sc = new Scenario(Name, R);
		Sc->Add(1, "truckA", Env(VehicleClass::RigidTruck), SA, 1, 0.0, 8.0, Len - 10.0);
		Sc->Add(2, "truckB", Env(VehicleClass::RigidTruck), SB, -1, 0.0, 8.0, 10.0);
		return Sc;
	}
}

// 1. car meets car on a 3.75 m single lane; a naturally wider 5.5 m stretch (no bay, nothing widened) lies nearer one of them
HTS_TEST(Scenario01_CarMeetsCarOnASingleLane)
{
	RealRoad R = Straight(400.0, 3.75);
	R.Width = [](double S) { return Taper(S, 150.0, 200.0, 5.5, 3.75); };
	Scenario Sc("01_car_car_narrow", R);
	Sc.Add(1, "carA", Env(VehicleClass::Car), 30.0, 1, 11.0, 11.0, 390.0);
	Sc.Add(2, "carB", Env(VehicleClass::Car), 370.0, -1, 11.0, 11.0, 10.0);
	const bool bOk = Sc.Run(120.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK(!Sc.FirstMeeting()->bFits);
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	HTS_CHECK(!Sc.FirstMeeting()->bReverse);
	HTS_CHECK(Sc.Visited(1, NegState::PullIn) && Sc.Visited(1, NegState::Refuge) && Sc.Visited(2, NegState::Hold) && Sc.Visited(2, NegState::Pass));
	HTS_CHECK(Sc.FirstMeeting()->RefugeS >= 135.0 && Sc.FirstMeeting()->RefugeS <= 215.0); // the wider stretch with its tapers
}

// 2. car meets a rigid truck on a 5.5 m intermediate lane: the truck's mirrors pass over the car's roof, so both fit at walking pace, nobody stops
HTS_TEST(Scenario02_CarMeetsRigidTruck)
{
	Scenario Sc("02_car_truck", Straight(400.0, 5.5));
	Sc.Add(1, "car", Env(VehicleClass::Car), 30.0, 1, 11.0, 11.0, 390.0);
	Sc.Add(2, "truck", Env(VehicleClass::RigidTruck), 370.0, -1, 11.0, 11.0, 10.0);
	const bool bOk = Sc.Run(120.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK(Sc.FirstMeeting()->bFits);
	HTS_CHECK_EQ(Sc.FirstMeeting()->YieldSide, -1);
	HTS_CHECK(Sc.FirstMeeting()->FitMargin < 0.5); // a genuinely tight pass, not a widened road
	for (const SimAgent& A : Sc.Agents) HTS_CHECK_MSG(A.StoppedTime < 0.5, A.Label);
	HTS_CHECK(Sc.MinClearance >= 0.3 - 1e-6);
}

// 3. truck meets truck on 5.5 m: they cannot pass; the one with a real passing bay ahead (45 m incl. tapers) pulls in
HTS_TEST(Scenario03_TruckMeetsTruck)
{
	RealRoad R = Straight(500.0, 5.5);
	R.Bays = { Bay{ 180.0, 225.0, -1, 3.75 } };
	Scenario Sc("03_truck_truck", R);
	Sc.Add(1, "truckA", Env(VehicleClass::RigidTruck), 40.0, 1, 11.0, 11.0, 490.0);
	Sc.Add(2, "truckB", Env(VehicleClass::RigidTruck), 460.0, -1, 11.0, 11.0, 10.0);
	const bool bOk = Sc.Run(150.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK(!Sc.FirstMeeting()->bFits);
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	HTS_CHECK(Sc.FirstMeeting()->RefugeS > 165.0 && Sc.FirstMeeting()->RefugeS < 240.0); // the bay with its tapers
}

// 4. bus meets truck on a 6 % grade, both need to reverse to a real bay: Reg 21(1), the downhill bus gives way
HTS_TEST(Scenario04_BusMeetsTruckOnAGrade)
{
	RealRoad R = Straight(500.0, 5.5);
	R.Height = [](double S) { return 0.06 * S; };
	R.Bays = { Bay{ 80.0, 125.0, -1, 3.75 }, Bay{ 325.0, 370.0, 1, 3.75 } };
	Scenario Sc("04_bus_truck_grade", R);
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck, 1.0), 150.0, 1, 0.0, 8.0, 490.0);
	Sc.Add(2, "bus", Env(VehicleClass::Bus), 300.0, -1, 0.0, 8.0, 10.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(Sc.FirstMeeting()->bReverse);
	HTS_CHECK(Sc.FirstMeeting()->Rev.bFeasible);
	HTS_CHECK_MSG(Sc.FirstMeeting()->Rule.find("Reg 21") != std::string::npos, Sc.FirstMeeting()->Rule);
	HTS_CHECK(Sc.Agents[1].ReversedDistance > 20.0 && Sc.Agents[1].ReversedDistance < 60.0);
}

// 5. meeting on a hairpin (IRC:73 single-lane SH apex 9.0 m, radius 14 m, 3.75 m legs): the truck is on the hairpin where stopping is not allowed and
//    cannot back up through it; the car below reverses to a bay even though it is the one climbing
HTS_TEST(Scenario05_MeetingOnAHairpin)
{
	RealRoad R;
	R.Pieces = { Piece{ 120.0, 0.0, true }, Piece{ Pi * 14.0, 14.0, true }, Piece{ 150.0, 0.0, true } };
	R.Width = [](double S) { return Taper(S, 120.0, 120.0 + Pi * 14.0, 9.0, 3.75); };
	R.Height = [](double S) { return 0.05 * S; };
	R.Bays = { Bay{ 40.0, 80.0, -1, 3.75 } };
	Scenario Sc("05_hairpin", R);
	Sc.Add(1, "car", Env(VehicleClass::Car), 95.0, 1, 0.0, 8.0, 300.0);
	Sc.Add(2, "truck", Env(VehicleClass::RigidTruck), 142.0, -1, 3.0, 6.0, 5.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	// the truck could back up the wide hairpin exit (its plan says so), but it is on the hairpin where nobody stops (Reg 22): the car below makes room
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	HTS_CHECK_MSG(Sc.FirstMeeting()->Rule.find("entered first") != std::string::npos || Sc.FirstMeeting()->Rule.find("feasibility") != std::string::npos, Sc.FirstMeeting()->Rule);
}

// 6. steep uphill (10 %): the loaded truck climbs at the speed its power allows; the descending car gives way into its bay
HTS_TEST(Scenario06_SteepUphill)
{
	std::unique_ptr<Scenario> Sc(UphillTruck("06_steep_uphill", 1.0, 0.8));
	const bool bOk = Sc->Run(200.0);
	Judge(*Sc, bOk);
	HTS_REQUIRE(Sc->FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc->YielderLead(), 2);
	const SimAgent& T = Sc->Agents[0];
	HTS_CHECK(T.MaxSpeed <= ClimbSpeed(T.Env, 0.10, 0.8) + 0.05);
	// it holds short of the car's bay only while the car is still pulling in (Reg 21: the car stops; it does not hold the climb for long)
	HTS_CHECK_MSG(T.StoppedTime < 10.0, "the climbing truck stopped for " + Show(T.StoppedTime) + " s");
}

// 7. steep downhill (9 %): the loaded truck's speed is set by its stopping distance on the descent; it gives way into a bay ahead
HTS_TEST(Scenario07_SteepDownhill)
{
	RealRoad R = Straight(600.0, 3.75);
	R.Height = [](double S) { return 60.0 - 0.09 * S; };
	R.Bays = { Bay{ 300.0, 345.0, -1, 3.75 } };
	Scenario Sc("07_steep_downhill", R);
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck, 1.0), 50.0, 1, 5.0, 11.0, 590.0);
	Sc.Add(2, "car", Env(VehicleClass::Car), 560.0, -1, 5.0, 11.0, 10.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	const SimAgent& T = Sc.Agents[0];
	// downhill is not flat: the truck never goes faster than it can stop in half its sight on this descent (single lane)
	HTS_CHECK(T.MaxSpeed <= SpeedToStopWithin(T.Env, 150.0, -0.09, 0.8) + 0.3);
	HTS_CHECK(SpeedToStopWithin(T.Env, 150.0, -0.09, 0.8) < SpeedToStopWithin(T.Env, 150.0, 0.0, 0.8));
}

// 8. near a genuine passing bay: the bus has a bay just ahead, the car would have to reverse: the bigger vehicle makes room ("larger always reverses" is not a rule)
HTS_TEST(Scenario08_NearAPassingBay)
{
	RealRoad R = Straight(450.0, 3.75);
	R.Bays = { Bay{ 60.0, 95.0, -1, 3.75 }, Bay{ 200.0, 245.0, 1, 3.75 } };
	Scenario Sc("08_near_bay", R);
	Sc.Add(1, "car", Env(VehicleClass::Car), 155.0, 1, 0.0, 11.0, 440.0);
	Sc.Add(2, "bus", Env(VehicleClass::Bus), 300.0, -1, 0.0, 11.0, 10.0);
	const bool bOk = Sc.Run(150.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(!Sc.FirstMeeting()->bReverse);
	HTS_CHECK(Sc.FirstMeeting()->RefugeS > 200.0 && Sc.FirstMeeting()->RefugeS < 245.0);
}

// 9. no passing bay: the only room is where the lane meets a two-lane road (7.0 m) behind one car; it backs up to it
HTS_TEST(Scenario09_NoBay)
{
	RealRoad R = Straight(400.0, 3.75);
	R.Width = [](double S) { return Taper(S, -100.0, 40.0, 7.0, 3.75); };
	Scenario Sc("09_no_bay", R);
	Sc.Add(1, "carA", Env(VehicleClass::Car), 70.0, 1, 0.0, 8.0, 390.0);
	Sc.Add(2, "carB", Env(VehicleClass::Car), 220.0, -1, 0.0, 8.0, 10.0);
	const bool bOk = Sc.Run(150.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	HTS_CHECK(Sc.FirstMeeting()->bReverse);
	HTS_CHECK(Sc.FirstMeeting()->RefugeS <= 40.0);
	HTS_CHECK(Sc.Agents[0].ReversedDistance > 25.0 && Sc.Agents[0].ReversedDistance < 45.0);
}

// 10. safe reversing required: the truck's refuge is beyond its reversing limit; the car backs up about 35 m to a bay, every point of its envelope checked
HTS_TEST(Scenario10_SafeReversing)
{
	RealRoad R = Straight(450.0, 3.75);
	R.Bays = { Bay{ 0.0, 30.0, -1, 3.75 }, Bay{ 320.0, 355.0, 1, 3.75 } };
	Scenario Sc("10_safe_reverse", R);
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck), 150.0, 1, 0.0, 8.0, 440.0);
	Sc.Add(2, "car", Env(VehicleClass::Car), 290.0, -1, 0.0, 8.0, 10.0);
	const bool bOk = Sc.Run(150.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	const MeetingRecord& M = *Sc.FirstMeeting();
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(M.bReverse && M.Rev.bFeasible);
	HTS_CHECK(M.Rev.MinEdgeMargin >= 0.0);
	HTS_CHECK_MSG(M.OptionA.find("cannot") == 0, M.OptionA);
	HTS_CHECK(Sc.Agents[1].ReversedDistance > 25.0 && Sc.Agents[1].ReversedDistance < 50.0);
}

// 11. reverse physically impossible: the downhill truck (Reg 21 would make it give way) would have to back up through a village hairpin (radius 10 m,
//     6.5 m wide): no single continuous reverse keeps its envelope on the road, so the climbing car reverses instead
HTS_TEST(Scenario11_ReverseImpossible)
{
	RealRoad R;
	R.Pieces = { Piece{ 150.0, 0.0, true }, Piece{ Pi * 10.0, 10.0, true }, Piece{ 100.0, 0.0, true } };
	R.Width = [](double S) { return Taper(S, 150.0, 150.0 + Pi * 10.0, 6.5, 3.75); };
	R.Height = [](double S) { return 0.06 * S; };
	R.Bays = { Bay{ 0.0, 35.0, -1, 3.75 }, Bay{ 200.0, 245.0, 1, 3.75 } };
	Scenario Sc("11_reverse_impossible", R);
	Sc.Add(1, "car", Env(VehicleClass::Car), 100.0, 1, 0.0, 8.0, 270.0);
	Sc.Add(2, "truck", Env(VehicleClass::RigidTruck), 140.0, -1, 0.0, 6.0, 5.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	const MeetingRecord& M = *Sc.FirstMeeting();
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	HTS_CHECK_MSG(M.OptionB.find("reverse infeasible") != std::string::npos, M.OptionB);
	HTS_CHECK_MSG(M.Rule.find("feasibility") != std::string::npos, M.Rule);
}

// 12. blind corner: speed set by what can be seen past the rock (twice the stopping distance on a single lane), horn before the bend, the meeting starts
//     only once they see each other, and they sort it out at the wider stretch
HTS_TEST(Scenario12_BlindCorner)
{
	std::unique_ptr<Scenario> Sc(BlindBend("12_blind_corner", 0.8));
	double SeenAt = NoValue;
	bool bSawAtStart = false, bHiddenWhileClose = false;
	double GapAtStart = NoValue;
	Sc->OnTick = [&](Scenario& S)
	{
		const SimAgent& A = S.Agents[0];
		const SimAgent& B = S.Agents[1];
		const bool bSee = S.C.CanSee(A.S, A.D, 1.2, B.S, B.D, B.Env.Height);
		if (IsNaN(SeenAt) && S.N.CommandFor(1).Meeting != 0)
		{
			SeenAt = S.Time;
			bSawAtStart = bSee;
			GapAtStart = B.S - A.S - 0.5 * (A.Env.Length() + B.Env.Length());
		}
		// before the meeting: close enough along the road to matter, but the rock hid them from each other
		if (IsNaN(SeenAt) && B.S - A.S < 300.0 && !bSee) bHiddenWhileClose = true; // within an open road's sight (300 m), the rock hid them
	};
	const bool bOk = Sc->Run(400.0);
	Judge(*Sc, bOk);
	HTS_REQUIRE(Sc->FirstMeeting() != nullptr);
	HTS_CHECK(Sc->Agents[0].bHonked && Sc->Agents[1].bHonked);
	// the meeting starts only once they can see each other over the terrain, and the spur did hide them while they were already close
	// seen over the terrain, close enough to hear the horn round a fully blind bend, or (Phase 3 wiring) started by the section reservation: no refuge between them
	HTS_CHECK_MSG(bSawAtStart || GapAtStart < 10.0 || Sc->FirstMeeting()->bReserved, Show(GapAtStart));
	HTS_CHECK(bHiddenWhileClose);
}

// 13. narrow bridge (3.5 m deck on a 5.5 m road): never two on it, nobody stops on it; (a) the car waits before it, (b) the car already on it goes first
HTS_TEST(Scenario13_NarrowBridge)
{
	for (int Variant = 0; Variant < 2; ++Variant)
	{
		RealRoad R = Straight(450.0, 5.5);
		R.Width = [](double S) { return Taper(S, 200.0, 230.0, 3.5, 5.5, 8.0); }; // the approach walls close in over 8 m
		R.S0Structure = 200.0;
		R.S1Structure = 230.0;
		Scenario Sc(Variant == 0 ? "13a_bridge_wait" : "13b_bridge_entered", R);
		Sc.Add(1, "car", Env(VehicleClass::Car), Variant == 0 ? 120.0 : 204.0, 1, 8.0, 8.0, 440.0);
		Sc.Add(2, "truck", Env(VehicleClass::RigidTruck), Variant == 0 ? 330.0 : 300.0, -1, 8.0, 8.0, 10.0);
		const bool bOk = Sc.Run(150.0);
		Judge(Sc, bOk);
		HTS_CHECK_EQ(Sc.MaxOnStructure, 1);
		for (const SimAgent& A : Sc.Agents) HTS_CHECK_MSG(!A.bStoppedOnStructure, A.Label + " stopped on the bridge");
		if (Variant == 1)
		{
			HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
			HTS_CHECK_EQ(Sc.YielderLead(), 2);
		}
	}
}

// 14. road obstruction: debris takes 2.4 m of the car's half of a 5.5 m road; the car (its own lane blocked) waits, the bus passes, the car goes round
HTS_TEST(Scenario14_RoadObstruction)
{
	Scenario Sc("14_obstruction", Straight(450.0, 5.5));
	Sc.C.Blocks.push_back(Corridor::Block{ 200.0, 212.0, -1, 2.4 });
	Sc.Add(1, "car", Env(VehicleClass::Car), 100.0, 1, 8.0, 8.0, 440.0);
	Sc.Add(2, "bus", Env(VehicleClass::Bus), 330.0, -1, 8.0, 8.0, 10.0);
	const bool bOk = Sc.Run(150.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 1);
	HTS_CHECK_MSG(Sc.FirstMeeting()->Rule.find("obstruction") != std::string::npos, Sc.FirstMeeting()->Rule);
}

// 15. deadlock: neither truck can reach a refuge within its reversing limit -> Blocked (logged), re-checked, recovered by the longer recovery reverse of
//     the quicker side; no oscillation, deterministic. (b) beyond the recovery limit too: the deadlock breaker sends one back (31 Oct 2026).
HTS_TEST(Scenario15_DeadlockRecovery)
{
	std::vector<std::string> Runs;
	for (int Run = 0; Run < 2; ++Run)
	{
		std::unique_ptr<Scenario> Sc(Deadlock("15a_deadlock_recovery", 700.0, 260.0, 400.0, 40.0, 660.0));
		const bool bOk = Sc->Run(600.0);
		Judge(*Sc, bOk);
		HTS_REQUIRE(Sc->FirstMeeting() != nullptr);
		HTS_CHECK(Sc->Visited(1, NegState::Blocked) && Sc->Visited(2, NegState::Blocked));
		HTS_CHECK(Sc->Visited(1, NegState::Reverse));
		HTS_CHECK(!Sc->Visited(2, NegState::Reverse)); // the decision did not flip
		HTS_CHECK(Sc->FirstMeeting()->Replans >= 1);
		std::string Log;
		for (const NegEvent& E : Sc->N.Events()) Log += Show(E.Time) + ToString(E.To) + std::to_string(E.Id) + ";";
		Runs.push_back(Log);
	}
	HTS_CHECK(Runs[0] == Runs[1]);
	// (b) the refuges 390 m behind each, beyond the recovery limit (300 m): Blocked, then the deadlock breaker (head decision 31 Oct 2026: a permanent
	// stand-off is never acceptable; before it this scene stayed Blocked for ever) sends one back the 390 m; the other waits, nobody flip-flops
	std::unique_ptr<Scenario> Sc(Deadlock("15b_deadlock_impossible", 900.0, 400.0, 500.0, 10.0, 890.0));
	const bool bOk = Sc->Run(900.0);
	Judge(*Sc, bOk);
	HTS_CHECK(Sc->Visited(1, NegState::Blocked));
	int Reversers = 0;
	for (const SimAgent& A : Sc->Agents) Reversers += A.ReversedDistance > 300.0 ? 1 : 0;
	HTS_CHECK_MSG(Reversers == 1, Show(Reversers) + " reversed beyond the recovery limit");
	HTS_CHECK(Sc->Visited(1, NegState::Reverse) != Sc->Visited(2, NegState::Reverse));
}

// 16. loaded vs unloaded: the same climb; the loaded truck climbs slower and needs more road to stop, and neither has to stop
HTS_TEST(Scenario16_LoadedVsUnloaded)
{
	std::unique_ptr<Scenario> Loaded(UphillTruck("16a_loaded", 1.0, 0.8)), Empty(UphillTruck("16b_unloaded", 0.0, 0.8));
	Judge(*Loaded, Loaded->Run(200.0));
	Judge(*Empty, Empty->Run(200.0));
	HTS_CHECK(Loaded->Agents[0].MaxSpeed < Empty->Agents[0].MaxSpeed - 0.5);
	HTS_CHECK(Loaded->Agents[0].ArrivedAt > Empty->Agents[0].ArrivedAt);
	HTS_CHECK(StoppingDistance(Loaded->Agents[0].Env, 8.0, -0.10, 0.8) > StoppingDistance(Empty->Agents[0].Env, 8.0, -0.10, 0.8));
}

// 17. rain: wet asphalt (0.8 x 0.65): the same blind bend at lower speeds, same safe outcome
HTS_TEST(Scenario17_RainReducedGrip)
{
	std::unique_ptr<Scenario> Dry(BlindBend("17a_dry", 0.8)), Wet(BlindBend("17b_wet", 0.52));
	Judge(*Dry, Dry->Run(400.0));
	Judge(*Wet, Wet->Run(400.0));
	// round the blind bend (s 150-197): the wet road's longer stopping distance means a lower speed for the same sight
	for (size_t I = 0; I < 2; ++I) HTS_CHECK(Wet->Agents[I].MaxSpeedBetween(150.0, 197.0) < Dry->Agents[I].MaxSpeedBetween(150.0, 197.0) - 0.2);
}

// 18. snow and ice: on snow (grip 0.2) the descending truck crawls within its stopping distance and the meeting still resolves; on ice (0.08) an 8 %
//     descent is rejected for every class: no grip to stop
HTS_TEST(Scenario18_SnowAndIce)
{
	RealRoad R = Straight(500.0, 3.75);
	R.Height = [](double S) { return 40.0 - 0.08 * S; };
	R.Bays = { Bay{ 250.0, 295.0, -1, 3.75 } };
	Scenario Sc("18_snow", R);
	Sc.C.Mu = 0.2;
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck, 1.0), 40.0, 1, 3.0, 11.0, 490.0);
	Sc.Add(2, "suv", Env(VehicleClass::Suv), 460.0, -1, 3.0, 11.0, 10.0);
	const bool bOk = Sc.Run(400.0);
	Judge(Sc, bOk);
	HTS_CHECK(Sc.Agents[0].MaxSpeed <= SpeedToStopWithin(Sc.Agents[0].Env, 150.0, -0.08, 0.2) + 0.3);
	EdgeLimits Ice;
	Ice.MaxGrade = 0.08;
	Ice.Mu = 0.08;
	for (const VehicleEnvelope& E : AllClassEnvelopes())
	{
		const Traversal T = CheckTraversable(E, Ice);
		HTS_CHECK_MSG(!T.bOk, E.Name);
	}
}

// 19. route rejected for dimensions and restrictions: the short route's village lane, low bridge and weight limit turn the loaded truck to the long route;
//     the car takes the short one. The width and the bend come from the road geometry itself, not from a table.
HTS_TEST(Scenario19_RouteRejectedForDimensions)
{
	RealRoad Village;
	Village.Pieces = { Piece{ 60.0, 0.0, true }, Piece{ Pi * 9.0 * 0.5, 9.0, true }, Piece{ 60.0, 0.0, true } };
	Village.Width = [](double) { return 3.2; };
	Road VillageRoad(Village.Samples());
	Corridor Vc;
	Vc.R = &VillageRoad;
	auto FromGeometry = [](const Corridor& C)
	{
		EdgeLimits L;
		for (double S = 0.0; S <= C.R->Length(); S += 1.0)
		{
			L.MinWidth = Min(L.MinWidth, 2.0 * C.R->HalfWidth(S));
			L.MinRadius = Min(L.MinRadius, C.Radius(S));
		}
		return L;
	};
	struct Edge
	{
		std::string Name;
		EdgeLimits L;
	};
	std::vector<Edge> Short = { { "village lane", FromGeometry(Vc) }, { "old bridge", EdgeLimits() } };
	Short[1].L.MaxHeight = 3.0;
	Short[1].L.MaxWeightT = 10.0;
	std::vector<Edge> Long = { { "state highway", EdgeLimits() } };
	Long[0].L.MinWidth = 7.0;
	Long[0].L.MinRadius = 40.0;
	auto Allowed = [](const VehicleEnvelope& E, const std::vector<Edge>& Route, std::string& Why)
	{
		bool bOk = true;
		for (const Edge& Ed : Route)
		{
			const Traversal T = CheckTraversable(E, Ed.L);
			for (const std::string& Rs : T.Reasons) Why += Ed.Name + ": " + Rs + "; ";
			bOk &= T.bOk;
		}
		return bOk;
	};
	const VehicleEnvelope Truck = Env(VehicleClass::RigidTruck, 1.0), Car = Env(VehicleClass::Car);
	std::string WhyT, WhyC, WhyL;
	HTS_CHECK(!Allowed(Truck, Short, WhyT));
	HTS_CHECK_MSG(WhyT.find("village lane: swept width") != std::string::npos, WhyT);
	HTS_CHECK_MSG(WhyT.find("maxheight") != std::string::npos && WhyT.find("maxweight") != std::string::npos, WhyT);
	HTS_CHECK_MSG(Allowed(Truck, Long, WhyL), WhyL);
	HTS_CHECK_MSG(Allowed(Car, Short, WhyC), WhyC);
	if (HtsTest::G.bVerbose) std::printf("  truck on the short route: %s\n", WhyT.c_str());
}

// 20. multiple approaching vehicles: (a) a truck meets a column of car, car, bus: it pulls into the bay ahead and the whole column passes one by one;
//     (b) a column of two cars meets a truck: both cars pull into one bay, packed, and the truck passes
HTS_TEST(Scenario20_MultipleApproachingVehicles)
{
	{
		RealRoad R = Straight(600.0, 3.75);
		R.Bays = { Bay{ 230.0, 275.0, -1, 3.75 } };
		Scenario Sc("20a_column_passes", R);
		Sc.Add(1, "truck", Env(VehicleClass::RigidTruck), 100.0, 1, 6.0, 9.0, 590.0);
		Sc.Add(2, "car1", Env(VehicleClass::Car), 380.0, -1, 6.0, 9.0, 10.0);
		Sc.Add(3, "car2", Env(VehicleClass::Car), 392.0, -1, 6.0, 9.0, 10.0);
		Sc.Add(4, "bus", Env(VehicleClass::Bus), 408.0, -1, 6.0, 9.0, 10.0);
		const bool bOk = Sc.Run(200.0);
		Judge(Sc, bOk);
		HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
		HTS_CHECK_EQ(Sc.YielderLead(), 1);
		HTS_CHECK_EQ(static_cast<int>(Sc.FirstMeeting()->ColB.size()), 3);
		for (int Id : { 2, 3, 4 }) HTS_CHECK(Sc.Visited(Id, NegState::Pass));
	}
	{
		RealRoad R = Straight(600.0, 3.75);
		R.Bays = { Bay{ 300.0, 350.0, 1, 3.75 } };
		Scenario Sc("20b_column_yields", R);
		Sc.Add(1, "truck", Env(VehicleClass::RigidTruck), 100.0, 1, 6.0, 9.0, 590.0);
		Sc.Add(2, "car1", Env(VehicleClass::Car), 420.0, -1, 6.0, 9.0, 10.0);
		Sc.Add(3, "car2", Env(VehicleClass::Car), 432.0, -1, 6.0, 9.0, 10.0);
		const bool bOk = Sc.Run(200.0);
		Judge(Sc, bOk);
		HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
		HTS_CHECK_EQ(Sc.YielderLead(), 2);
		HTS_CHECK(Sc.Visited(2, NegState::Refuge) && Sc.Visited(3, NegState::Refuge));
	}
}

// 21 (Phase 3 port of Meeting_C01/C02, 30 Oct 2026). The only passing place is on the climber's side; the law makes the downhill car give way (Reg 21(1)).
// It does not cross the road into the bay: it stops at its own edge opposite the passing place and the climber swings into the bay to pass ("wait opposite
// a passing place on your right", UK Highway Code rule 155, the practice of single-track roads)
HTS_TEST(Scenario21_WaitOppositeAPassingPlace)
{
	RealRoad R = Straight(500.0, 3.75);
	R.Height = [](double S) { return 0.06 * S; };
	R.Bays = { Bay{ 230.0, 275.0, -1, 3.75 } };
	Scenario Sc("21_wait_opposite", R);
	Sc.Add(1, "climber", Env(VehicleClass::Car), 40.0, 1, 11.0, 11.0, 490.0);
	Sc.Add(2, "descender", Env(VehicleClass::Car), 460.0, -1, 11.0, 11.0, 10.0);
	const bool bOk = Sc.Run(150.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(Sc.Visited(1, NegState::Pass));
	HTS_CHECK(Sc.MinClearance >= 0.3 - 1e-6);
}

// ---- 22-31 (Phase 3 port, 31 Oct 2026, head ruling): the situations of the retired first-brain cases that no scenario covered, on real widths ----------

namespace
{
	/** Seconds into the run of the first tick an agent was reversing (NaN: never), from its (s, v) trace (one sample a tick from t = 0). */
	double FirstReverseAt(const Scenario& Sc, const SimAgent& A)
	{
		for (size_t I = 0; I < A.Trace.size(); ++I)
			if (A.Trace[I].second < -0.05) return static_cast<double>(I) * Sc.Dt;
		return NoValue;
	}
}

// 22 (C04): a column of three cars meets a truck; a short passing place (one car, 15 m plus tapers) and a long one (45 m) lie ahead of the column:
// the column splits between them, nobody reverses, the truck passes all three
HTS_TEST(Scenario22_AColumnSplitsBetweenAShortAndALongPassingPlace)
{
	RealRoad R = Straight(600.0, 3.75);
	R.Bays = { Bay{ 335.0, 350.0, 1, 3.75 }, Bay{ 260.0, 305.0, 1, 3.75 } };
	Scenario Sc("22_column_split", R);
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck), 40.0, 1, 8.0, 10.0, 590.0);
	Sc.Add(2, "car1", Env(VehicleClass::Car), 420.0, -1, 8.0, 10.0, 10.0);
	Sc.Add(3, "car2", Env(VehicleClass::Car), 432.0, -1, 8.0, 10.0, 10.0);
	Sc.Add(4, "car3", Env(VehicleClass::Car), 444.0, -1, 8.0, 10.0, 10.0);
	const bool bOk = Sc.Run(240.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(!Sc.FirstMeeting()->bReverse);
	for (int Id : { 2, 3, 4 }) HTS_CHECK_MSG(Sc.Visited(Id, NegState::Refuge), "car " + std::to_string(Id) + " stood in a refuge");
}

// 23 (C08): the player climbs and drives on (the AI never commands him); the car coming down has its only refuge behind it: it reverses to it
HTS_TEST(Scenario23_ThePlayerDrivesOnTheAICarBacksUpToItsPassingPlace)
{
	RealRoad R = Straight(500.0, 3.75);
	R.Height = [](double S) { return 0.06 * S; };
	R.Bays = { Bay{ 330.0, 375.0, 1, 3.75 } };
	Scenario Sc("23_player_climbs", R);
	SimAgent& P = Sc.Add(1, "player", Env(VehicleClass::RigidTruck), 40.0, 1, 6.0, 8.0, 490.0);
	P.bPlayer = true;
	Sc.Add(2, "car", Env(VehicleClass::Car), 300.0, -1, 6.0, 10.0, 10.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(Sc.Visited(2, NegState::Reverse));
}

// 24 (C09): the player stands on the single lane for 20 s, then drives on; the AI car does not wait nose to nose: it makes room in the bay behind it,
// and when the player comes the meeting ends. (The hint asking the player to back up comes with the PlayerReverse work.)
HTS_TEST(Scenario24_ThePlayerStandsTheAICarMakesRoomAndWaitsForHim)
{
	RealRoad R = Straight(500.0, 3.75);
	R.Bays = { Bay{ 330.0, 375.0, 1, 3.75 } };
	Scenario Sc("24_player_stands", R);
	SimAgent& P = Sc.Add(1, "player", Env(VehicleClass::RigidTruck), 200.0, 1, 0.0, 8.0, 490.0);
	P.bPlayer = true;
	P.PlayerDrive = [](const Scenario& S, const SimAgent&, double& V, double&) { if (S.Time < 20.0) V = 0.0; };
	Sc.Add(2, "car", Env(VehicleClass::Car), 320.0, -1, 6.0, 10.0, 10.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(Sc.Visited(2, NegState::Refuge));
}

// 25 (C14): two meetings on one road at the same time, far apart; each is solved on its own
HTS_TEST(Scenario25_TwoMeetingsOnOneRoadAtOnceBothEnd)
{
	RealRoad R = Straight(1000.0, 3.75);
	R.Bays = { Bay{ 180.0, 225.0, 1, 3.75 }, Bay{ 700.0, 745.0, -1, 3.75 } };
	Scenario Sc("25_two_meetings", R);
	Sc.Add(1, "carA1", Env(VehicleClass::Car), 40.0, 1, 8.0, 10.0, 990.0);
	Sc.Add(2, "carB1", Env(VehicleClass::Car), 300.0, -1, 8.0, 10.0, 10.0);
	Sc.Add(3, "carA2", Env(VehicleClass::Car), 600.0, 1, 8.0, 10.0, 990.0);
	Sc.Add(4, "carB2", Env(VehicleClass::Car), 900.0, -1, 8.0, 10.0, 10.0);
	size_t MostLive = 0;
	Sc.OnTick = [&MostLive](Scenario& S)
	{
		const size_t All = S.N.AllRecords().size(), Done = S.N.Records().size();
		MostLive = std::max(MostLive, All - Done);
	};
	const bool bOk = Sc.Run(300.0);
	Judge(Sc, bOk);
	HTS_CHECK_MSG(MostLive >= 2, "two meetings were running at the same time: most at once " + std::to_string(MostLive));
}

// 26 (C19): a passing place shorter than the truck (12 m) is not a refuge for it; the car, with a full one ahead of it, makes room
HTS_TEST(Scenario26_APassingPlaceShorterThanTheTruckIsNoRefugeForIt)
{
	RealRoad R = Straight(500.0, 3.75);
	R.Bays = { Bay{ 130.0, 142.0, -1, 3.75, 3.0 }, Bay{ 300.0, 345.0, 1, 3.75 } };
	Scenario Sc("26_short_bay", R);
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck), 60.0, 1, 6.0, 10.0, 490.0);
	Sc.Add(2, "car", Env(VehicleClass::Car), 420.0, -1, 6.0, 10.0, 10.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(!Sc.Visited(1, NegState::PullIn));
}

// 27 (C22): a column of two cars must back up to the only passing place behind it (the truck has none within its reach): the last one moves first
HTS_TEST(Scenario27_AColumnBacksUpLastVehicleFirst)
{
	RealRoad R = Straight(600.0, 3.75);
	R.Bays = { Bay{ 400.0, 445.0, 1, 3.75 } };
	Scenario Sc("27_column_reverse", R);
	Sc.Add(1, "truck", Env(VehicleClass::RigidTruck), 200.0, 1, 0.0, 8.0, 590.0);
	Sc.Add(2, "car1", Env(VehicleClass::Car), 330.0, -1, 0.0, 8.0, 10.0);
	Sc.Add(3, "car2", Env(VehicleClass::Car), 340.0, -1, 0.0, 8.0, 10.0);
	const bool bOk = Sc.Run(300.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	HTS_CHECK_EQ(Sc.YielderLead(), 2);
	HTS_CHECK(Sc.FirstMeeting()->bReverse);
	const double T1 = FirstReverseAt(Sc, Sc.Agents[1]), T2 = FirstReverseAt(Sc, Sc.Agents[2]);
	HTS_REQUIRE(!IsNaN(T1) && !IsNaN(T2));
	HTS_CHECK_MSG(T2 <= T1 + 1e-9, "the last car moved first: car2 at " + Show(T2) + " s, car1 at " + Show(T1) + " s");
}

// 28 (C26): the car that would reverse has a truck right behind it, so it cannot back up alone; nobody backs into anybody and the meeting ends
HTS_TEST(Scenario28_AVehicleBehindTheYielderBlocksItsReverse)
{
	RealRoad R = Straight(600.0, 3.75);
	R.Bays = { Bay{ 150.0, 195.0, -1, 3.75 }, Bay{ 420.0, 465.0, 1, 3.75 } };
	Scenario Sc("28_blocked_reverse", R);
	Sc.Add(1, "carA", Env(VehicleClass::Car), 240.0, 1, 0.0, 8.0, 590.0);
	Sc.Add(2, "carB", Env(VehicleClass::Car), 330.0, -1, 0.0, 8.0, 10.0);
	Sc.Add(3, "truckB", Env(VehicleClass::RigidTruck), 341.0, -1, 0.0, 8.0, 10.0);
	const bool bOk = Sc.Run(300.0);
	Judge(Sc, bOk);
	HTS_REQUIRE(Sc.FirstMeeting() != nullptr);
	const double TCar = FirstReverseAt(Sc, Sc.Agents[1]), TTruck = FirstReverseAt(Sc, Sc.Agents[2]);
	HTS_CHECK_MSG(IsNaN(TCar) || (!IsNaN(TTruck) && TTruck <= TCar + 1e-9), "carB never started backing up before the truck behind it: car " + Show(TCar) + " s, truck " + Show(TTruck) + " s");
}

// 29 (C29): on a 5.0 m road a bus backs up to its passing place (with the design margins a car and a bus do not pass moving); the player in a car does
// not wait and squeezes past (a car and a bus physically fit): the bus never backs up while he is beside it
HTS_TEST(Scenario29_ABusNeverBacksUpBesideThePlayer)
{
	RealRoad R = Straight(500.0, 5.0);
	R.Bays = { Bay{ 330.0, 375.0, 1, 3.75 } };
	Scenario Sc("29_player_squeezes", R);
	SimAgent& P = Sc.Add(1, "player", Env(VehicleClass::Car), 120.0, 1, 6.0, 8.0, 490.0);
	P.bPlayer = true;
	Sc.Add(2, "bus", Env(VehicleClass::Bus), 300.0, -1, 6.0, 10.0, 10.0);
	bool bBackedUpBeside = false;
	Sc.OnTick = [&bBackedUpBeside](Scenario& S)
	{
		const SimAgent& Pl = S.Agents[0];
		const SimAgent& Bus = S.Agents[1];
		const bool bBeside = std::fabs(Pl.S - Bus.S) < Pl.Env.Length() * 0.5 + Bus.Env.Length() * 0.5 + 1.0;
		bBackedUpBeside |= bBeside && Bus.Body.V < -0.05;
	};
	const bool bOk = Sc.Run(200.0);
	// the clearance is the player's own choice as he squeezes by (0.23 m); the AI's part is to stand still and not touch
	Judge(Sc, bOk, true, 0.0);
	HTS_CHECK_MSG(!bBackedUpBeside, "the bus backed up with the player beside it");
}

// 30 (C30): the player pulls into the passing place on his side and stops; the bus coming down passes him (he is the refuge: rule 0)
HTS_TEST(Scenario30_ThePlayerPullsInAndStopsTheBusPassesHim)
{
	RealRoad R = Straight(500.0, 3.75);
	R.Bays = { Bay{ 230.0, 275.0, -1, 3.75 } };
	Scenario Sc("30_player_pulls_in", R);
	SimAgent& P = Sc.Add(1, "player", Env(VehicleClass::Car), 150.0, 1, 6.0, 8.0, 490.0);
	P.bPlayer = true;
	P.PlayerDrive = [](const Scenario& S, const SimAgent& Me, double& V, double& Line)
	{
		// into the bay and stop in it until 45 s, then on
		if (S.Time < 45.0 && Me.S > 200.0)
		{
			Line = -(3.75 * 0.5 + 3.75 - Me.Env.Width * 0.5 - 0.5);
			if (Me.S > 252.0) V = 0.0;
		}
	};
	Sc.Add(2, "bus", Env(VehicleClass::Bus), 420.0, -1, 6.0, 10.0, 10.0);
	double BusPastAt = -1.0;
	Sc.OnTick = [&BusPastAt](Scenario& S)
	{
		const SimAgent& Pl = S.Agents[0];
		const SimAgent& Bus = S.Agents[1];
		if (BusPastAt < 0.0 && Bus.S + Bus.Env.Length() * 0.5 < Pl.S - Pl.Env.Length() * 0.5) BusPastAt = S.Time;
	};
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	// the bus began to make room before he stopped (right then); once he stands aside it goes past him, it does not wait in its bay for him (he moves on at 45 s)
	HTS_CHECK_MSG(BusPastAt > 0.0 && BusPastAt < 45.0, "the bus went past the player standing aside: at " + Show(BusPastAt) + " s");
}

// 31 (C31): they meet where the road is 5.5 m (they fit there), a 3.75 m stretch lies further back on each side. The fit is checked over the whole
// stretch between them (where they could be alongside if one of them slows), so the lighter car waits briefly in the wide part instead of driving on
// on a forecast meeting point: nobody backs up, the wait is in the wide stretch and short (the old "nobody yields" trusted the forecast)
HTS_TEST(Scenario31_RoomWhereTheyMeetANarrowStretchBehindNobodyYields)
{
	RealRoad R = Straight(600.0, 3.75);
	R.Width = [](double S) { return Taper(S, 230.0, 370.0, 5.5, 3.75); };
	Scenario Sc("31_room_where_they_meet", R);
	Sc.Add(1, "car", Env(VehicleClass::Car), 200.0, 1, 6.0, 8.0, 590.0);
	Sc.Add(2, "truck", Env(VehicleClass::RigidTruck), 400.0, -1, 6.0, 8.0, 10.0);
	const bool bOk = Sc.Run(200.0);
	Judge(Sc, bOk);
	for (int Id : { 1, 2 }) HTS_CHECK_MSG(!Sc.Visited(Id, NegState::Reverse), "vehicle " + std::to_string(Id) + " backed up where there was room");
	if (Sc.FirstMeeting() != nullptr && Sc.FirstMeeting()->YieldSide >= 0)
		HTS_CHECK_MSG(Sc.FirstMeeting()->RefugeS >= 230.0 && Sc.FirstMeeting()->RefugeS <= 370.0, "the wait is in the wide stretch: s " + Show(Sc.FirstMeeting()->RefugeS));
	for (const SimAgent& A : Sc.Agents) HTS_CHECK_MSG(A.StoppedTime < 15.0, A.Label + " stood " + Show(A.StoppedTime) + " s");
}

// 32 (PlayerReverse, approved 30 Oct 2026): the AI car has no refuge within its reach, the player's truck has a passing place 40-80 m behind him. The AI
// never commands the player: the meeting stands Blocked and carries the hint (back up to s, the bay); the player follows it, stops in the bay, and
// the car passes him (rule 0). The HUD reads the hint from TrafficWorld::MeetingHint()
HTS_TEST(Scenario32_ThePlayerIsAskedToBackUpAndTheMeetingEnds)
{
	RealRoad R = Straight(700.0, 3.75);
	R.Bays = { Bay{ 120.0, 165.0, -1, 3.75 } };
	Scenario Sc("32_player_reverse_hint", R);
	SimAgent& P = Sc.Add(1, "player", Env(VehicleClass::RigidTruck), 220.0, 1, 0.0, 8.0, 690.0);
	P.bPlayer = true;
	bool bHinted = false, bHintBackward = false;
	double HintS = NoValue;
	P.PlayerDrive = [&](const Scenario& S, const SimAgent& Me, double& V, double& Line)
	{
		// the player does what the HUD asks: back up to the spot, tuck into the bay, wait there; once nobody asks, drive on
		for (const MeetingRecord& M : S.N.AllRecords())
			if (M.HintPlayer == Me.Id && IsNaN(M.Ended))
			{
				bHinted = true;
				bHintBackward |= M.bHintReverse; // at the spot the option reads "stands in a refuge"
				HintS = M.HintS;
			}
		if (bHinted && !IsNaN(HintS) && S.Time < 120.0 && (Me.S - HintS) * Me.Dir > -1.0)
		{
			Line = S.N.TuckLine(S.C, Me.Env, HintS, Me.Dir);
			V = (Me.S - HintS) * Me.Dir > 0.3 ? -1.5 : 0.0;
		}
	};
	Sc.Add(2, "car", Env(VehicleClass::Car), 330.0, -1, 0.0, 8.0, 10.0);
	const bool bOk = Sc.Run(240.0);
	Judge(Sc, bOk);
	HTS_CHECK_MSG(bHinted, "the meeting asked the player");
	HTS_CHECK(bHintBackward);
	HTS_CHECK_MSG(HintS > 120.0 && HintS < 165.0, "the hint's spot is the bay behind him: s " + Show(HintS));
	HTS_CHECK_MSG(Sc.Agents[1].ReversedDistance < 0.5, "the car did not back up (it had nowhere to go)");
}
