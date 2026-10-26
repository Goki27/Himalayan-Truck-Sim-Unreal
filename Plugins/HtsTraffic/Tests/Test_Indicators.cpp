// Believable indicators (main chat, 2026-10-27): the indicator comes on first and the manoeuvre starts after a lead time (1.5-2 s for an
// overtake, 2-3 s before a turn), off shortly after; none of that in an emergency; a seeded share of drivers signal late or never, buses and
// trucks more consistent than two-wheelers (HILL_TRAFFIC_BEHAVIOUR.md section 6 for the research behind the shares). Each test red first.

#include "DriveSim.h"
#include "HtsTest.h"
#include "WorldRig.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	struct OvertakeTiming
	{
		double IndicatorOnAt = -1.0, MoveAt = -1.0, BackInLaneAt = -1.0, IndicatorOffAt = -1.0;
		bool bIndicatorEverOn = false, bOvertook = false;
		int WrongSideSteps = 0; // the indicator showing LEFT while pulling out to the right
	};
	/** A rash hatchback passing a road roller on a wide clear road, the driver's signalling habit forced. */
	OvertakeTiming RunOvertake(IndicatorHabit Habit, bool bStandingObstacle = false)
	{
		DriveSim W(MakeRoad(5000.0, 3.6));
		if (bStandingObstacle) W.Fixed.push_back(FixedBody(400.0, -1.8, 2.3, 1.15, +1));
		else W.Add("Road roller", "Normal", 400.0, +1, 4.5);
		Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
		Rash.Signalling = Habit;
		const double Lane = Rash.D;
		OvertakeTiming T;
		for (int I = 0; I < 2400; ++I)
		{
			W.Step(0.05);
			if (Rash.Indicator != 0) T.bIndicatorEverOn = true;
			if (T.IndicatorOnAt < 0.0 && Rash.Indicator > 0) T.IndicatorOnAt = W.Time;
			if (T.MoveAt < 0.0 && Rash.D > Lane + 0.3) T.MoveAt = W.Time;
			if (T.MoveAt < 0.0 && Rash.Indicator < 0) ++T.WrongSideSteps;
			if (Rash.IsOvertaking()) T.bOvertook = true;
			if (T.bOvertook && T.MoveAt > 0.0 && !Rash.IsOvertaking() && T.BackInLaneAt < 0.0 && Rash.D < Lane + 0.3) T.BackInLaneAt = W.Time;
			if (T.BackInLaneAt > 0.0 && T.IndicatorOffAt < 0.0 && Rash.Indicator == 0) T.IndicatorOffAt = W.Time;
		}
		return T;
	}
}

HTS_TEST(Ind_TheIndicatorLeadsTheOvertakeByTheLeadTimeAndGoesOffAfter)
{
	const OvertakeTiming T = RunOvertake(IndicatorHabit::InTime);
	HTS_REQUIRE(T.bOvertook && T.MoveAt > 0.0 && T.IndicatorOnAt > 0.0);
	const double Lead = T.MoveAt - T.IndicatorOnAt;
	HTS_CHECK_MSG(Lead >= 1.4 && Lead <= 2.6, "the right indicator leads the pull-out by 1.5-2 s: " + Show(Lead) + " s");
	HTS_CHECK_EQ(T.WrongSideSteps, 0);
	HTS_REQUIRE(T.BackInLaneAt > 0.0);
	HTS_CHECK_MSG(T.IndicatorOffAt > 0.0 && T.IndicatorOffAt - T.BackInLaneAt <= 2.0, "off within 2 s of being back in the lane: " + Show(T.IndicatorOffAt - T.BackInLaneAt) + " s");
}

HTS_TEST(Ind_NoLeadTimeWhenGoingRoundSomethingStandingInTheLane)
{
	// an emergency / a blocked lane: the move is not held back for the indicator; it comes on with the move
	const OvertakeTiming T = RunOvertake(IndicatorHabit::InTime, true);
	HTS_REQUIRE(T.bOvertook && T.MoveAt > 0.0);
	// "together": the sideways move takes about half a second to reach the 0.3 m mark the test measures at, so up to 0.8 s between the two
	HTS_CHECK_MSG(T.IndicatorOnAt > 0.0 && T.MoveAt - T.IndicatorOnAt >= -0.1 && T.MoveAt - T.IndicatorOnAt <= 0.8, "indicator and move together: indicator " + Show(T.IndicatorOnAt) + ", move " + Show(T.MoveAt));
}

HTS_TEST(Ind_ALateDriverSignalsWithTheMoveAndANeverDriverNotAtAll)
{
	const OvertakeTiming Late = RunOvertake(IndicatorHabit::Late);
	HTS_REQUIRE(Late.bOvertook && Late.MoveAt > 0.0);
	HTS_CHECK_MSG(Late.IndicatorOnAt > 0.0 && Late.IndicatorOnAt >= Late.MoveAt - 0.8 && Late.IndicatorOnAt <= Late.MoveAt + 1.5, "late: on with the move (the 0.3 m mark is half a second into it), not before: indicator " + Show(Late.IndicatorOnAt) + ", move " + Show(Late.MoveAt));
	const OvertakeTiming Never = RunOvertake(IndicatorHabit::Never);
	HTS_REQUIRE(Never.bOvertook);
	HTS_CHECK_MSG(!Never.bIndicatorEverOn, "a driver who never signals shows nothing through the whole pass");
	// the move itself is the same for all three: the habit changes the lights, never the driving (the late and the never driver do not wait the lead time)
	const OvertakeTiming InTime = RunOvertake(IndicatorHabit::InTime);
	HTS_CHECK_MSG(Late.MoveAt < InTime.MoveAt - 1.0, "the late driver pulls out as soon as he decides, the in-time driver after the lead: " + Show(Late.MoveAt) + " vs " + Show(InTime.MoveAt));
}

HTS_TEST(Ind_HabitsAreSeededByKindAndTwoWheelersSignalLeast)
{
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	const std::vector<Personality> Pers = DefaultPersonalities();
	auto TypeNamed = [&](const char* N) -> const VehicleType& { for (const VehicleType& T : Types) if (T.Name == N) return T; return Types[0]; };
	struct Shares { double InTime = 0.0, Late = 0.0, Never = 0.0; };
	auto Of = [&](const char* TypeName) -> Shares
	{
		Shares S;
		for (uint64_t Seed = 1; Seed <= 400; ++Seed)
		{
			Driver D;
			D.Init(TypeNamed(TypeName), Pers[1], 0.0, 0.0, 1, 0.0, Seed);
			if (D.Signalling == IndicatorHabit::InTime) S.InTime += 1.0 / 400.0;
			else if (D.Signalling == IndicatorHabit::Late) S.Late += 1.0 / 400.0;
			else S.Never += 1.0 / 400.0;
		}
		return S;
	};
	const Shares Car = Of("Hatchback"), Bus = Of("Hill bus"), Truck = Of("Goods truck"), Bike = Of("Motorbike");
	HTS_CHECK_MSG(Car.InTime > 0.45 && Car.InTime < 0.7, "most car drivers signal in time: " + Show(Car.InTime));
	HTS_CHECK_MSG(Car.Late > 0.2 && Car.Never > 0.04 && Car.Never < 0.2, "some late, a few never: late " + Show(Car.Late) + ", never " + Show(Car.Never));
	HTS_CHECK_MSG(Bus.InTime > Car.InTime + 0.1 && Truck.InTime > Car.InTime + 0.1, "buses and trucks more consistent: bus " + Show(Bus.InTime) + ", truck " + Show(Truck.InTime));
	HTS_CHECK_MSG(Bike.Never > Car.Never + 0.08 && Bike.InTime < Car.InTime - 0.1, "two-wheelers least: never " + Show(Bike.Never) + ", in time " + Show(Bike.InTime));
	Driver A, B;
	A.Init(TypeNamed("Hatchback"), Pers[1], 0.0, 0.0, 1, 0.0, 77);
	B.Init(TypeNamed("Hatchback"), Pers[1], 0.0, 0.0, 1, 0.0, 77);
	HTS_CHECK(A.Signalling == B.Signalling);
	HTS_CHECK_MSG(A.CruiseSpeed() == B.CruiseSpeed(), "and the habit does not move the other draws");
}

HTS_TEST(Ind_ATurnIsSignalledBeforeTheJunctionAndOffAfterIt)
{
	// the world tells the driver the turn it has chosen (the connector's kind) and how far it is; the driver signals 2-3 s ahead (never
	// less than 12 m), through the turn, and off shortly after it is on the next road
	WorldRig R(MakeTJunction());
	int K = -1;
	for (int Candidate = 0; Candidate < R.Net.ConnectorCount(); ++Candidate)
	{
		const NetConnector& C = R.Net.Connector(Candidate);
		if (C.FromRoad == 0 && C.ToRoad == 2 && (C.Kind == ConnectorKind::Left || C.Kind == ConnectorKind::Right)) K = Candidate;
	}
	HTS_REQUIRE(K >= 0);
	const int Expected = R.Net.Connector(K).Kind == ConnectorKind::Left ? -1 : 1;
	const double Len = R.Net.RoadOf(0).Length();
	const int Id = R.W.Spawn(0, -1, Len - 10.0, R.Type("Sedan"), R.Pers("Normal"), 8.0, 0, { K }); // road 0 runs out of the junction: Dir -1 drives towards it
	HTS_REQUIRE(Id > 0);
	const WorldVehicle* V = R.W.Find(Id);
	HTS_REQUIRE(V != nullptr);
	const_cast<Driver&>(V->Brain).Signalling = IndicatorHabit::InTime; // the test owns the world; the habit is forced so the seed cannot pick "never"
	double FrontToEndAtOn = -1.0, SpeedAtOn = 0.0, LeftRoadAt = -1.0, OnNextRoadAt = -1.0, OffAt = -1.0;
	bool bOnThroughTheTurn = true, bWrongSide = false;
	for (int I = 0; I < RoundToInt(60.0 / 0.05); ++I)
	{
		R.W.Step(0.05);
		V = R.W.Find(Id);
		if (V == nullptr) break;
		const Driver& D = V->Brain;
		const bool bPath = R.Net.IsConnectorRoad(D.RoadId);
		if (D.RoadId == 0 && FrontToEndAtOn < 0.0 && D.Indicator != 0)
		{
			FrontToEndAtOn = D.S - D.HalfLen();
			SpeedAtOn = D.V;
			if (D.Indicator != Expected) bWrongSide = true;
		}
		if (bPath)
		{
			if (LeftRoadAt < 0.0) LeftRoadAt = R.W.Now();
			if (D.Indicator != Expected) bOnThroughTheTurn = false;
		}
		if (!bPath && D.RoadId == 2)
		{
			if (OnNextRoadAt < 0.0) OnNextRoadAt = R.W.Now();
			if (OffAt < 0.0 && D.Indicator == 0) OffAt = R.W.Now();
		}
	}
	HTS_REQUIRE(FrontToEndAtOn >= 0.0 && LeftRoadAt > 0.0 && OnNextRoadAt > 0.0);
	HTS_CHECK_MSG(!bWrongSide, "the indicator side is the turn's side");
	HTS_CHECK_MSG(FrontToEndAtOn >= Max(12.0, SpeedAtOn * 2.0) - 1.0 && FrontToEndAtOn <= Max(12.0, SpeedAtOn * 3.5) + 1.0, "on 2-3 s before the junction: " + Show(FrontToEndAtOn) + " m at " + Show(SpeedAtOn) + " m/s");
	HTS_CHECK_MSG(bOnThroughTheTurn, "and on through the turn");
	HTS_CHECK_MSG(OffAt > 0.0 && OffAt - OnNextRoadAt <= 2.0, "off within 2 s on the next road: " + Show(OffAt - OnNextRoadAt));
}

HTS_TEST(Ind_APendingOvertakeIsDroppedWhenTheLeadIsGone)
{
	// Break test: the slow vehicle turns off (is removed) during the lead time; the indicator goes out and nobody pulls out into nothing.
	DriveSim W(MakeRoad(5000.0, 3.6));
	W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	Rash.Signalling = IndicatorHabit::InTime;
	const double Lane = Rash.D;
	bool bRemoved = false;
	double RemovedAt = -1.0, MaxDAfter = -Unlimited;
	int IndicatorAfter = 0;
	for (int I = 0; I < 1200; ++I)
	{
		W.Step(0.05);
		if (!bRemoved && Rash.Indicator > 0)
		{
			W.Drivers.erase(W.Drivers.begin()); // the roller is gone (it turned off) half a second into the lead time
			bRemoved = true;
			RemovedAt = W.Time;
		}
		else if (bRemoved && W.Time > RemovedAt + 1.5)
		{
			MaxDAfter = Max(MaxDAfter, Rash.D);
			if (Rash.Indicator != 0) ++IndicatorAfter;
		}
	}
	HTS_REQUIRE(bRemoved);
	HTS_CHECK_MSG(MaxDAfter < Lane + 0.3, "he never pulled out: max d " + Show(MaxDAfter) + " vs lane " + Show(Lane));
	HTS_CHECK_MSG(IndicatorAfter == 0, "and the indicator went out: " + std::to_string(IndicatorAfter) + " steps still on");
	HTS_CHECK(!Rash.IsOvertaking());
}

HTS_TEST(Ind_ACarAppearingDuringTheLeadTimeStillGetsTheAbort)
{
	// Break test: an oncoming car rounds the bend during the lead time; the pull-out that then starts is aborted by the usual rule, no contact.
	DriveSim W(MakeRoad(5000.0, 3.05));
	W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	Rash.Signalling = IndicatorHabit::InTime;
	bool bAdded = false;
	for (int I = 0; I < 1200; ++I)
	{
		W.Step(0.05);
		if (!bAdded && Rash.Indicator > 0)
		{
			W.Add("Sedan", "Normal", Rash.S + 70.0, -1, 12.0); // appears 70 m ahead, coming at him, half a second into the lead time
			bAdded = true;
		}
	}
	HTS_REQUIRE(bAdded);
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
}

HTS_TEST(Ind_APullInToThePassingPlaceSignalsLeft)
{
	// the yielder heading for the bay signals left from the decision on (the pull-in itself happens at the bay, so the decision is the lead)
	DriveSim W(MakeRoad(800.0, 1.6, 0.06, Bays({ { 480.0, 520.0, 2.6 } })));
	Driver& Up = W.Add("Medium truck", "Normal", 300.0, +1, 8.0);
	Driver& Down = W.Add("Hatchback", "Normal", 640.0, -1, 8.0);
	Up.Signalling = IndicatorHabit::InTime;
	Down.Signalling = IndicatorHabit::InTime;
	int LeftWhileHeadingForTheSpot = 0, HeadingSteps = 0, RightWhileYielding = 0;
	for (int I = 0; I < RoundToInt(120.0 / 0.05); ++I)
	{
		W.Step(0.05);
		for (const Driver* D : { &Up, &Down })
			if (D->State == DriverState::YieldToSpot || D->PlanRole == BrainRole::PullAhead)
			{
				++HeadingSteps;
				if (D->Indicator < 0) ++LeftWhileHeadingForTheSpot;
				if (D->Indicator > 0) ++RightWhileYielding;
			}
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_REQUIRE(HeadingSteps > 10);
	HTS_CHECK_MSG(LeftWhileHeadingForTheSpot >= HeadingSteps * 0.8, "left indicator while heading for the bay: " + std::to_string(LeftWhileHeadingForTheSpot) + " of " + std::to_string(HeadingSteps));
	HTS_CHECK_EQ(RightWhileYielding, 0);
}
