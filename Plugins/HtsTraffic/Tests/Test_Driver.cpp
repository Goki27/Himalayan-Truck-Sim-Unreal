#include "HtsTest.h"

#include "DriveSim.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	/** Highest speed of a driver over a run, sampled every step after `After` seconds. */
	struct SpeedTrace
	{
		double Max = 0.0, Min = Unlimited, Last = 0.0, MaxAcc = 0.0, MinAcc = 0.0;
	};

	SpeedTrace Trace(DriveSim& W, Driver& D, double Seconds, double After = 0.0)
	{
		SpeedTrace T;
		const int N = RoundToInt(Seconds / 0.05);
		for (int I = 0; I < N; ++I)
		{
			W.Step(0.05);
			if (W.Time >= After)
			{
				T.Max = Max(T.Max, D.V);
				T.Min = Min(T.Min, D.V);
			}
			T.MaxAcc = Max(T.MaxAcc, D.LastA);
			T.MinAcc = Min(T.MinAcc, D.LastA);
		}
		T.Last = D.V;
		return T;
	}
}

// ---- the tables -------------------------------------------------------------------------------------------------------------------

HTS_TEST(Vehicles_DefaultTablesAreSane)
{
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	HTS_CHECK(Types.size() >= 15);
	bool bBus = false, bBike = false, bHeavy = false;
	for (const VehicleType& T : Types)
	{
		HTS_CHECK_MSG(T.Length > 1.0 && T.Length < 20.0 && T.Width > 0.4 && T.Width < 3.0 && T.Height > 0.8 && T.Height < 5.0, T.Name);
		HTS_CHECK_MSG(T.MaxSpeedKmh >= 10.0 && T.MaxSpeedKmh <= 120.0, T.Name);
		HTS_CHECK_MSG(T.Acceleration > 0.3 && T.Acceleration < 5.0 && T.ComfortBrake > 1.0 && T.MaxBrake > T.ComfortBrake, T.Name);
		HTS_CHECK_MSG(T.PowerToWeight > 3.0 && T.PowerToWeight < 120.0 && T.MassKg > 100.0, T.Name);
		HTS_CHECK_MSG(T.DayWeight >= 0.0 && T.NightWeight >= 0.0, T.Name);
		bBus |= T.IsBus();
		bBike |= T.bTwoWheeler;
		bHeavy |= T.bHeavy;
		// heavy vehicles are slow to accelerate and poor in the climb
		if (T.bHeavy) HTS_CHECK_MSG(T.PowerToWeight <= 12.0 && T.Acceleration <= 1.0, T.Name);
	}
	HTS_CHECK(bBus && bBike && bHeavy);
	// names are unique
	for (size_t I = 0; I < Types.size(); ++I)
		for (size_t J = I + 1; J < Types.size(); ++J) HTS_CHECK_MSG(Types[I].Name != Types[J].Name, Types[I].Name);
}

HTS_TEST(Vehicles_PersonalitiesAreOrdered)
{
	const std::vector<Personality> P = DefaultPersonalities();
	HTS_REQUIRE(P.size() == 4);
	const Personality &Careful = P[0], &Normal = P[1], &Rash = P[2], &Sleepy = P[3];
	HTS_CHECK(Careful.SpeedFactor.Hi <= Normal.SpeedFactor.Hi && Rash.SpeedFactor.Lo >= Normal.SpeedFactor.Lo);
	HTS_CHECK(Careful.TimeHeadway.Lo > Rash.TimeHeadway.Hi);
	HTS_CHECK(Rash.Patience.Hi < Careful.Patience.Lo);
	HTS_CHECK(Rash.OvertakeSafety < Normal.OvertakeSafety && Normal.OvertakeSafety < Careful.OvertakeSafety);
	HTS_CHECK(Careful.Courtesy > Rash.Courtesy);
	HTS_CHECK(Sleepy.Wander > Normal.Wander && Sleepy.ReactionTime.Lo > Normal.ReactionTime.Hi);
	for (const Personality& X : P)
	{
		HTS_CHECK_MSG(X.SpeedFactor.Lo <= X.SpeedFactor.Hi && X.TimeHeadway.Lo <= X.TimeHeadway.Hi && X.ReactionTime.Lo <= X.ReactionTime.Hi && X.Patience.Lo <= X.Patience.Hi, X.Name);
		HTS_CHECK_MSG(X.Weight > 0.0, X.Name);
	}
}

HTS_TEST(Vehicles_PickRespectsWeightsAndNight)
{
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	Rng R(HtsTest::G.Seed + 50);
	std::vector<int> Day(Types.size()), Night(Types.size());
	const int N = 60000;
	double TotalDay = 0.0, TotalNight = 0.0;
	for (const VehicleType& T : Types)
	{
		TotalDay += T.DayWeight;
		TotalNight += T.NightWeight;
	}
	for (int I = 0; I < N; ++I)
	{
		const VehicleType* A = PickVehicle(Types, R, false, false);
		const VehicleType* B = PickVehicle(Types, R, true, false);
		HTS_REQUIRE(A != nullptr && B != nullptr);
		++Day[static_cast<size_t>(A - &Types[0])];
		++Night[static_cast<size_t>(B - &Types[0])];
	}
	for (size_t I = 0; I < Types.size(); ++I)
	{
		const double ExpectedDay = N * Types[I].DayWeight / TotalDay, ExpectedNight = N * Types[I].NightWeight / TotalNight;
		HTS_CHECK_MSG(std::fabs(Day[I] - ExpectedDay) < 5.0 * std::sqrt(ExpectedDay + 1.0) + 20.0, Types[I].Name + " by day");
		HTS_CHECK_MSG(std::fabs(Night[I] - ExpectedNight) < 5.0 * std::sqrt(ExpectedNight + 1.0) + 20.0, Types[I].Name + " by night");
		if (Types[I].NightWeight == 0.0) HTS_CHECK_MSG(Night[I] == 0, Types[I].Name + " must not appear at night");
	}
	// single-lane filter
	std::vector<VehicleType> Narrow = Types;
	for (VehicleType& T : Narrow) T.bAvoidSingleLane = T.Length > 8.0;
	for (int I = 0; I < 5000; ++I)
	{
		const VehicleType* T = PickVehicle(Narrow, R, false, true);
		HTS_REQUIRE(T != nullptr && !T->bAvoidSingleLane);
	}
	// no candidates at all
	std::vector<VehicleType> None = Types;
	for (VehicleType& T : None) T.DayWeight = 0.0;
	HTS_CHECK(PickVehicle(None, R, false, false) == nullptr);
	HTS_CHECK(PickVehicle({}, R, false, false) == nullptr);
	HTS_CHECK(PickPersonality({}, R) == nullptr);
}

HTS_TEST(Vehicles_PickPersonalityShares)
{
	const std::vector<Personality> P = DefaultPersonalities();
	Rng R(HtsTest::G.Seed + 51);
	int Count[4] = {};
	const int N = 50000;
	for (int I = 0; I < N; ++I) ++Count[PickPersonality(P, R) - &P[0]];
	const double Total = 3.0 + 5.0 + 1.5 + 0.5;
	const double Expected[4] = { N * 3.0 / Total, N * 5.0 / Total, N * 1.5 / Total, N * 0.5 / Total };
	for (int I = 0; I < 4; ++I) HTS_CHECK_MSG(std::fabs(Count[I] - Expected[I]) < 5.0 * std::sqrt(Expected[I]) + 10.0, P[static_cast<size_t>(I)].Name);
}

// ---- speed -----------------------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_FreeFlatRoadReachesTheTopSpeedOfItsHabit)
{
	DriveSim W(MakeRoad(4000.0, 3.5));
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 0.0);
	const SpeedTrace T = Trace(W, D, 120.0, 80.0);
	const double VMax = 75.0 / 3.6;
	HTS_CHECK_MSG(T.Max <= VMax + 0.05, "top " + Show(T.Max) + " m/s");
	HTS_CHECK_MSG(T.Min >= 0.9 * VMax * 0.97, "slowest after 80 s " + Show(T.Min) + " m/s");
	HTS_CHECK_MSG(T.MaxAcc <= 2.4 * 1.05 + 0.01, "hardest acceleration " + Show(T.MaxAcc));
	HTS_CHECK_MSG(T.MinAcc >= -0.5, "braking on an empty road " + Show(T.MinAcc));
	HTS_CHECK(D.State == DriverState::Cruise);
	HTS_CHECK(W.Collisions == 0);
}

HTS_TEST(Driver_PersonalitiesDriveAtTheirOwnPace)
{
	double Careful = 0.0, Rash = 0.0;
	{
		DriveSim W(MakeRoad(6000.0, 3.5));
		Driver& D = W.Add("Sedan", "Careful", 100.0, +1, 0.0);
		Careful = Trace(W, D, 150.0, 100.0).Last;
	}
	{
		DriveSim W(MakeRoad(6000.0, 3.5));
		Driver& D = W.Add("Sedan", "Rash", 100.0, +1, 0.0);
		Rash = Trace(W, D, 150.0, 100.0).Last;
	}
	HTS_CHECK_MSG(Rash > Careful + 1.0, "careful " + Show(Careful) + ", rash " + Show(Rash));
	HTS_CHECK(Careful <= 75.0 / 3.6 * 0.9 + 0.1);
	HTS_CHECK(Rash >= 75.0 / 3.6 * 1.0 - 0.1);
}

HTS_TEST(Driver_ClimbSpeedFollowsPowerToWeight)
{
	// a loaded truck crawls: v = power per kg / (g x (grade + 0.015)); a car on the same slope is not held back
	const double Grade = 0.08;
	DriveSim W(MakeRoad(5000.0, 3.5, Grade));
	Driver& Truck = W.Add("Medium truck", "Normal", 100.0, +1, 5.0);
	const SpeedTrace T = Trace(W, Truck, 200.0, 120.0);
	const double Cap = 8.0 / (9.81 * (Grade + 0.015));
	HTS_CHECK_MSG(T.Max <= Cap + 0.05, "top " + Show(T.Max) + " cap " + Show(Cap));
	HTS_CHECK_MSG(T.Min >= Cap * 0.93, "slowest " + Show(T.Min) + " cap " + Show(Cap));
	DriveSim W2(MakeRoad(5000.0, 3.5, Grade));
	Driver& Car = W2.Add("Sedan", "Normal", 100.0, +1, 5.0);
	const SpeedTrace C = Trace(W2, Car, 120.0, 80.0);
	HTS_CHECK_MSG(C.Min > 14.0, "a car on the same slope " + Show(C.Min));
}

HTS_TEST(Driver_HeavyVehiclesHoldALowGearDownASteepHill)
{
	DriveSim Down(MakeRoad(5000.0, 3.5, -0.10));
	Driver& Truck = Down.Add("Medium truck", "Normal", 4500.0, -1, 5.0); // going against the road: down the slope... (grade of the road is -0.10 with s, so dir -1 climbs)
	(void)Truck;
	DriveSim W(MakeRoad(5000.0, 3.5, 0.10));
	Driver& T2 = W.Add("Medium truck", "Normal", 4500.0, -1, 5.0); // dir -1 on a road that climbs with s: this is a descent of 10 %
	const SpeedTrace T = Trace(W, T2, 120.0, 80.0);
	const double Cap = 0.7 * 50.0 / 3.6; // the low gear factor at 10 %: 1 - (0.10 - 0.04) x 5 = 0.7
	HTS_CHECK_MSG(T.Max <= Cap + 0.05, "top " + Show(T.Max) + " cap " + Show(Cap));
	HTS_CHECK_MSG(T.Min >= Cap * 0.9 * 0.95, "slowest " + Show(T.Min));
	DriveSim W3(MakeRoad(5000.0, 3.5, 0.10));
	Driver& Car = W3.Add("Sedan", "Normal", 4500.0, -1, 5.0);
	const SpeedTrace C = Trace(W3, Car, 120.0, 80.0);
	HTS_CHECK_MSG(C.Min > 17.0, "a car down the same slope " + Show(C.Min));
}

HTS_TEST(Driver_SlowsForBendsToTheComfortableGrip)
{
	// a right bend of 25 m radius after a straight: at the apex the sideways acceleration stays at the comfortable grip
	auto W = std::make_unique<DriveSim>(MakeBendRoad(600.0, 25.0, Pi * 0.5, 600.0, 3.2, false));
	Driver& D = W->Add("Sedan", "Normal", 20.0, +1, 15.0);
	const Road& R = W->MainRoad().TheRoad;
	double ApexSpeed = Unlimited, EntrySpeed = 0.0, WorstLateral = 0.0;
	for (int I = 0; I < 2400 && D.S < R.Length() - 30.0; ++I)
	{
		W->Step(0.05);
		const double K = R.AbsCurvature(D.S) / R.LaneScale(D.S, D.D);
		if (D.S > 560.0 && D.S < 600.0) EntrySpeed = Max(EntrySpeed, D.V);
		if (K > 0.03)
		{
			ApexSpeed = Min(ApexSpeed, D.V);
			WorstLateral = Max(WorstLateral, D.V * D.V * K);
		}
	}
	HTS_CHECK_MSG(EntrySpeed > 12.0, "the straight is driven fast: " + Show(EntrySpeed));
	HTS_CHECK_MSG(ApexSpeed < 10.0, "apex " + Show(ApexSpeed));
	// the comfortable grip is 2.8 m/s2; the speed profile is followed by an IDM law, so the entry may overshoot it a little but never by much
	HTS_CHECK_MSG(WorstLateral <= 2.8 * 1.7, "sideways acceleration " + Show(WorstLateral) + " m/s2");
	HTS_CHECK(W->Collisions == 0);
}

HTS_TEST(Driver_SightCapsTheSpeedWhereTheRoadCannotBeSeen)
{
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I <= 2000; ++I)
	{
		const double Sd = I * 2.0;
		S.Points.push_back(Vec3(Sd, 0.0, 0.0));
		S.LaneHalfWidth.push_back(3.5);
		const double Sight = (Sd >= 1500.0 && Sd <= 3000.0) ? 30.0 : 300.0;
		S.SightFwd.push_back(Sight);
		S.SightBack.push_back(Sight);
	}
	DriveSim W(std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig()));
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 15.0);
	double Worst = 0.0;
	for (int I = 0; I < 4000 && D.S < 3500.0; ++I)
	{
		W.Step(0.05);
		if (D.S > 1560.0 && D.S < 2950.0) Worst = Max(Worst, D.V);
	}
	// he must be able to stop in the share of the sight he trusts: v = sqrt(2 b max(4, sight x share)), share 0.6 for a normal driver
	const double Cap = std::sqrt(2.0 * 2.6 * Max(4.0, 30.0 * 0.6));
	HTS_CHECK_MSG(Worst <= Cap + 0.15, "fastest in the blind stretch " + Show(Worst) + ", cap " + Show(Cap));
	HTS_CHECK_MSG(Worst > Cap * 0.8, "he should still use the sight he has: " + Show(Worst));
}

HTS_TEST(Driver_SingleLaneCapsTheSpeed)
{
	DriveSim W(MakeRoad(5000.0, 2.2));
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 0.0);
	const SpeedTrace T = Trace(W, D, 150.0, 100.0);
	HTS_CHECK_MSG(T.Max <= 30.0 / 3.6 + 0.05, "top " + Show(T.Max));
	DriveSim W2(MakeRoad(5000.0, 2.2));
	Driver& B = W2.Add("Motorbike", "Normal", 100.0, +1, 0.0);
	const SpeedTrace TB = Trace(W2, B, 150.0, 100.0);
	HTS_CHECK_MSG(TB.Max <= 38.0 / 3.6 + 0.05 && TB.Max > T.Max, "bike " + Show(TB.Max));
}

HTS_TEST(Driver_NightAndMudSlowThingsDown)
{
	DriveSim Day(MakeRoad(5000.0, 3.5));
	Driver& A = Day.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VDay = Trace(Day, A, 120.0, 90.0).Last;
	DriveSim Night(MakeRoad(5000.0, 3.5));
	Night.bNight = true;
	Driver& B = Night.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VNight = Trace(Night, B, 120.0, 90.0).Last;
	HTS_CHECK_MSG(VNight < VDay * 0.9, "day " + Show(VDay) + " night " + Show(VNight));
	// mud
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I <= 1500; ++I)
	{
		S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
		S.LaneHalfWidth.push_back(3.5);
		S.Flags.push_back(RoadFlag::Mud);
	}
	DriveSim M(std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig()));
	Driver& C = M.Add("Sedan", "Normal", 100.0, +1, 0.0);
	const SpeedTrace TM = Trace(M, C, 100.0, 40.0);
	HTS_CHECK_MSG(TM.Max <= 3.5 + 0.05, "mud " + Show(TM.Max));
}

// ---- following and stopping ----------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_FollowsALeadAtItsOwnTimeGap)
{
	// a narrow road where the follower cannot pass: the slow lead sets the pace and the gap settles near the Treiber equilibrium
	DriveSim W(MakeRoad(6000.0, 2.1));
	Driver& Lead = W.Add("Road roller", "Normal", 400.0, +1, 4.0);
	Driver& Fol = W.Add("Sedan", "Normal", 300.0, +1, 6.0);
	double MinGap = Unlimited;
	for (int I = 0; I < 2400; ++I)
	{
		W.Step(0.05);
		MinGap = Min(MinGap, W.MinGap);
	}
	const double Gap = (Lead.S - Lead.HalfLen()) - (Fol.S + Fol.HalfLen());
	HTS_CHECK_MSG(std::fabs(Fol.V - Lead.V) < 0.4, "speeds " + Show(Fol.V) + " / " + Show(Lead.V));
	// s0 + v T at about 5 m/s: 1.8-2.6 + 5 x 1.4-1.8, a little more by the free-road term
	HTS_CHECK_MSG(Gap > 8.0 && Gap < 14.0, "gap " + Show(Gap));
	HTS_CHECK_MSG(MinGap > 1.0, "closest approach " + Show(MinGap));
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK(Fol.State == DriverState::Follow || Fol.State == DriverState::Cruise);
}

HTS_TEST(Driver_QueuesAtTheMarkAtTheStandstillGap)
{
	// the road is closed 500 m ahead: three vehicles arrive one after the other and stand nose to tail
	auto Road0 = MakeRoad(1000.0, 3.5);
	Road0->TheRoad.EndS = 500.0;
	DriveSim W(std::move(Road0));
	W.Add("Sedan", "Normal", 100.0, +1, 14.0);
	W.Add("Hatchback", "Normal", 60.0, +1, 14.0);
	W.Add("SUV", "Normal", 20.0, +1, 14.0);
	W.Run(120.0);
	std::vector<Driver*> Q = { W.ById(1), W.ById(2), W.ById(3) };
	HTS_CHECK_MSG(Q[0]->S > 486.5 && Q[0]->S < 488.5, "the first stops at the mark: " + Show(Q[0]->S));
	for (size_t I = 1; I < Q.size(); ++I)
	{
		const double Gap = (Q[I - 1]->S - Q[I - 1]->HalfLen()) - (Q[I]->S + Q[I]->HalfLen());
		HTS_CHECK_MSG(Gap > 1.3 && Gap < 3.4, "queue gap " + std::to_string(I) + ": " + Show(Gap));
		HTS_CHECK(std::fabs(Q[I]->V) < 0.05);
	}
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK_MSG(W.MinGap > 1.0, "closest approach " + Show(W.MinGap));
}

HTS_TEST(Driver_StopsShortOfAWreckInHisWay)
{
	// a wreck stands in the lane on a road too narrow to go round it (the other half is too narrow for the two bodies and the room between): stop 4 m short, never touch
	DriveSim W(MakeRoad(1000.0, 1.9));
	W.Fixed.push_back(FixedBody(600.0, -0.9));
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 15.0);
	W.Run(150.0);
	const double Gap = (600.0 - 2.1) - (D.S + D.HalfLen());
	HTS_CHECK_MSG(std::fabs(D.V) < 0.05, "standing " + Show(D.V));
	HTS_CHECK_MSG(Gap > 3.0 && Gap < 5.6, "gap to the wreck " + Show(Gap));
	HTS_CHECK(W.Collisions == 0);
}

HTS_TEST(Driver_PassesAStandingBodyOnTheOtherHalfOfTheRoad)
{
	// a standing vehicle on the oncoming half: he keeps clear of it as far as his own half allows and goes on
	DriveSim W(MakeRoad(1200.0, 3.6));
	W.Fixed.push_back(FixedBody(600.0, +1.8, 2.1, 0.9, -1));
	Driver& D = W.Add("Hatchback", "Normal", 100.0, +1, 15.0);
	W.Run(80.0);
	HTS_CHECK_MSG(D.S > 700.0, "he got past: s " + Show(D.S));
	HTS_CHECK(W.Collisions == 0);
}

HTS_TEST(Driver_ABodyStandingInHisLaneIsPassedOnTheOtherHalfOfAWideRoad)
{
	// complaint register C18: something that stands in the lane and is nobody in a line (a parked vehicle, a rock, a wreck) is no reason to wait: on a road with room
	// he goes round it on the other half at once, keeping clear of it, and comes back into his lane
	DriveSim W(MakeRoad(1200.0, 3.6));
	W.Fixed.push_back(FixedBody(600.0, -1.2));
	Driver& D = W.Add("Hatchback", "Normal", 100.0, +1, 15.0);
	W.Run(80.0);
	HTS_CHECK_MSG(D.S > 700.0, "he got past: s " + Show(D.S));
	HTS_CHECK_MSG(D.D < -0.5, "and is back in his own lane: d " + Show(D.D));
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
}

// ---- overtaking -------------------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_RashDriverOvertakesASlowRollerOnAWideClearRoad)
{
	DriveSim W(MakeRoad(5000.0, 3.6));
	Driver& Roller = W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	bool bSawOvertake = false, bSawLeft = false;
	for (int I = 0; I < 3600; ++I)
	{
		W.Step(0.05);
		if (Rash.State == DriverState::Overtake) bSawOvertake = true;
		if (bSawOvertake && Rash.S > Roller.S + 30.0) bSawLeft = true;
	}
	HTS_CHECK(bSawOvertake);
	HTS_CHECK_MSG(bSawLeft, "he never got clear ahead: rash at " + Show(Rash.S) + ", roller at " + Show(Roller.S));
	HTS_CHECK_MSG(Rash.State != DriverState::Overtake, "still overtaking at the end");
	HTS_CHECK_MSG(std::fabs(Rash.D) < 3.0, "back in his lane: d " + Show(Rash.D));
	HTS_CHECK(W.Collisions == 0);
}

HTS_TEST(Driver_DoesNotOvertakeOnANarrowRoadOrWithoutSight)
{
	{
		DriveSim W(MakeRoad(5000.0, 2.1));
		W.Add("Road roller", "Normal", 400.0, +1, 4.5);
		Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
		bool bOvertook = false;
		for (int I = 0; I < 3600; ++I)
		{
			W.Step(0.05);
			bOvertook |= Rash.State == DriverState::Overtake;
		}
		HTS_CHECK_MSG(!bOvertook, "overtook on a narrow road");
		HTS_CHECK(W.Collisions == 0);
	}
	{
		// wide road but only 40 m of sight: no overtake
		RoadSamples S;
		S.Spacing = 2.0;
		for (int I = 0; I <= 2500; ++I)
		{
			S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
			S.LaneHalfWidth.push_back(3.6);
			S.SightFwd.push_back(40.0);
			S.SightBack.push_back(40.0);
		}
		DriveSim W(std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig()));
		W.Add("Road roller", "Normal", 400.0, +1, 4.5);
		Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
		bool bOvertook = false;
		for (int I = 0; I < 3600; ++I)
		{
			W.Step(0.05);
			bOvertook |= Rash.State == DriverState::Overtake;
		}
		HTS_CHECK_MSG(!bOvertook, "overtook without sight");
	}
	{
		// a heavy vehicle does not race a slow heavy one
		DriveSim W(MakeRoad(5000.0, 3.6));
		W.Add("Road roller", "Normal", 400.0, +1, 4.5);
		Driver& T = W.Add("Goods truck", "Rash", 250.0, +1, 12.0);
		bool bOvertook = false;
		for (int I = 0; I < 3600; ++I)
		{
			W.Step(0.05);
			bOvertook |= T.State == DriverState::Overtake;
		}
		HTS_CHECK_MSG(!bOvertook, "a truck overtook a slow truck");
	}
}

HTS_TEST(Driver_CarefulDriverWaitsMuchLongerBeforeOvertaking)
{
	auto TimeToOvertake = [](const char* Personality) -> double
	{
		DriveSim W(MakeRoad(8000.0, 3.6));
		W.Add("Road roller", "Normal", 400.0, +1, 4.5);
		Driver& D = W.Add("Hatchback", Personality, 250.0, +1, 12.0, NoValue, 0, 4242);
		for (int I = 0; I < 6000; ++I)
		{
			W.Step(0.05);
			if (D.State == DriverState::Overtake) return W.Time;
		}
		return 1.0e9;
	};
	const double Rash = TimeToOvertake("Rash"), Careful = TimeToOvertake("Careful");
	HTS_CHECK_MSG(Rash < 80.0, "rash " + Show(Rash));
	HTS_CHECK_MSG(Careful > Rash + 8.0, "careful " + Show(Careful) + ", rash " + Show(Rash));
}

// ---- horn and courtesy ------------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_HonksBeforeABlindBendAndTheBudgetCanSilenceIt)
{
	auto Count = [](bool bAllowed) -> int
	{
		DriveSim W(MakeBendRoad(500.0, 18.0, Pi * 0.6, 500.0, 2.2));
		Personality Honker;
		Honker.Name = "Honker";
		Honker.HornAtBends = 1.0;
		W.Personalities.push_back(Honker);
		W.HornSlot = [bAllowed](bool) { return bAllowed; };
		W.Add("Hatchback", "Honker", 400.0, +1, 8.0);
		W.Run(60.0);
		int N = 0;
		for (const DriverEvent& E : W.Events) N += (E.Situation == "bend") ? 1 : 0;
		return N;
	};
	const int Allowed = Count(true), Denied = Count(false);
	HTS_CHECK_MSG(Allowed >= 1 && Allowed <= 4, "honks " + std::to_string(Allowed));
	HTS_CHECK_EQ(Denied, 0);
}

HTS_TEST(Driver_CourtesyMakesRoomWhenThePlayerHonksBehind)
{
	auto Run = [](bool bHonk, double Courtesy) -> std::pair<double, double>
	{
		DriveSim W(MakeRoad(6000.0, 3.6));
		Personality P;
		P.Name = "Polite";
		P.Courtesy = Courtesy;
		P.Patience = Range(1000.0, 1000.0);
		W.Personalities.push_back(P);
		Driver& D = W.Add("Sedan", "Polite", 400.0, +1, 14.0);
		W.bHasPlayer = true;
		W.Player = FixedBody(370.0, -1.0, 4.5, 1.25, +1);
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = 14.0;
		W.bPlayerHonking = bHonk;
		double MinD = 0.0;
		for (int I = 0; I < 120; ++I)
		{
			W.Step(0.05);
			W.Player.S = D.S - 30.0; // he keeps his distance behind
			MinD = Min(MinD, D.D);
		}
		return { MinD, D.V };
	};
	const auto Quiet = Run(false, 1.0), Honked = Run(true, 1.0), Rude = Run(true, 0.0);
	HTS_CHECK_MSG(Honked.first < Quiet.first - 0.2, "he moved left: " + Show(Honked.first) + " vs " + Show(Quiet.first));
	HTS_CHECK_MSG(Honked.second < Quiet.second, "and eased off: " + Show(Honked.second) + " vs " + Show(Quiet.second));
	HTS_CHECK_MSG(std::fabs(Rude.first - Quiet.first) < 0.15, "a driver with no courtesy does not move: " + Show(Rude.first) + " vs " + Show(Quiet.first));
}

// ---- robustness -------------------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_SurvivesNonsenseInTheEnvironment)
{
	DriveSim W(MakeRoad(2000.0, 3.2));
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 10.0);
	std::vector<Body> Bodies;
	Body Bad = FixedBody(150.0, -1.0);
	Bad.S = NoValue;
	Bodies.push_back(Bad);
	Body Bad2 = FixedBody(160.0, NoValue);
	Bodies.push_back(Bad2);
	Body Bad3 = FixedBody(170.0, -1.0, NoValue, NoValue);
	Bodies.push_back(Bad3);
	Body Bad4 = FixedBody(std::numeric_limits<double>::infinity(), 0.0);
	Bodies.push_back(Bad4);
	DriverEnv Env;
	Env.TheRoad = &W.MainRoad().TheRoad;
	Env.Bodies = &Bodies;
	Env.Time = 1.0;
	for (int I = 0; I < 400; ++I)
	{
		Env.Time += 0.05;
		D.Tick(Env, 0.05);
		HTS_REQUIRE(IsFinite(D.S) && IsFinite(D.D) && IsFinite(D.V) && IsFinite(D.LastA));
	}
	// no road, no type, crashed: nothing happens
	Driver Empty;
	DriverEnv None;
	HTS_CHECK(Empty.Tick(None, 0.05));
	D.Crash();
	const double S0 = D.S;
	HTS_CHECK(D.Tick(Env, 0.05));
	HTS_CHECK_EQ(D.S, S0);
	HTS_CHECK(D.State == DriverState::Crashed && D.V == 0.0);
}

HTS_TEST(Driver_StepSizeDoesNotChangeTheStory)
{
	// the same drive at 20 Hz and at 60 Hz ends up in nearly the same place
	auto Drive = [](double Dt) -> std::pair<double, double>
	{
		DriveSim W(MakeRoad(3000.0, 3.5));
		Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 0.0);
		const int N = RoundToInt(60.0 / Dt);
		for (int I = 0; I < N; ++I) W.Step(Dt);
		return { D.S, D.V };
	};
	const auto A = Drive(0.05), B = Drive(1.0 / 60.0);
	HTS_CHECK_MSG(std::fabs(A.first - B.first) < 25.0, "positions " + Show(A.first) + " vs " + Show(B.first));
	HTS_CHECK_MSG(std::fabs(A.second - B.second) < 1.0, "speeds " + Show(A.second) + " vs " + Show(B.second));
}
