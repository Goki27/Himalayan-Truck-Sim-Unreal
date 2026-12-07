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
		HTS_CHECK_MSG(T.PowerToWeight > 3.0 && T.PowerToWeight < (T.bTwoWheeler ? 500.0 : 120.0) && T.MassKg > 100.0, T.Name); // a sports bike really has 400+ W/kg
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

HTS_TEST(Vehicles_TheTableCarriesTheSourcedNumbers)
{
	// Docs/Research/TRAFFIC_VEHICLE_REFERENCE.md (physics session, 2026-10-27): every number here names its source there. The mass is the
	// vehicle as it drives (kerb plus people or part of the load), power to weight is the rated power over that mass, the top speed is the
	// MoRTH S.O. 1522(E) (2018) cap for the class on "other roads" where the vehicle could go faster.
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	const auto Named = [&](const char* Name) -> const VehicleType&
	{
		for (const VehicleType& T : Types) if (T.Name == Name) return T;
		static const VehicleType None;
		return None;
	};
	const auto Is = [&](const char* Name, double Mass, double PW, double VMax, const char* Source, double Acc = -1.0)
	{
		const VehicleType& T = Named(Name);
		const std::string Why = std::string(Name) + ": " + Source;
		HTS_CHECK_MSG(T.MassKg == Mass, Why + " (mass " + Show(T.MassKg) + " wanted " + Show(Mass) + ")");
		HTS_CHECK_MSG(T.PowerToWeight == PW, Why + " (W/kg " + Show(T.PowerToWeight) + " wanted " + Show(PW) + ")");
		HTS_CHECK_MSG(T.MaxSpeedKmh == VMax, Why + " (km/h " + Show(T.MaxSpeedKmh) + " wanted " + Show(VMax) + ")");
		if (Acc > 0.0) HTS_CHECK_MSG(T.Acceleration == Acc, Why + " (m/s2 " + Show(T.Acceleration) + " wanted " + Show(Acc) + ")");
	};
	Is("Hatchback", 900, 55, 70, "Alto 800/K10: 732 kg kerb, 35-50 kW (marutisuzuki.com); M1 cap 70");
	Is("SUV", 1600, 55, 70, "Sonet/Seltos/Sportage kerb 1081-1590 kg plus two people, 85 kW; M1 cap 70 (ours was 75)");
	Is("People carrier", 1900, 50, 70, "Carens 85 kW 0-100 in 11.6 s (Autocar India), Carnival 2206 kg 142 kW; M1 cap 70");
	Is("Van", 1200, 40, 60, "Eeco 920-940 kg kerb 52.7-59 kW, Carry 840-920 kg 36 kW: laden 1200 kg");
	Is("Panel van", 2800, 34, 60, "Transit/Savana/Crafter kerb 2074-2313 kg, GVW 3266-3500, 96-103 kW: part laden; N cap 60");
	Is("Shared van", 3500, 25, 60, "Force Traveller 3350: GVW 3965 kg, 86 kW, kerb about 2970; M2 cap 60");
	Is("Mini truck", 1670, 9, 55, "Tata Ace Gold: GVW 1670 kg, 14.9 kW, 60 km/h; 1.5 m/s2 is only possible under 10 km/h", 1.0);
	Is("Auto-rickshaw", 700, 11, 50, "Bajaj RE: GVW 672-708 kg, 6.2-7.6 kW (bajajauto.com); three-wheeler cap 50", 1.2);
	Is("Motorbike", 340, 420, 60, "the mesh is a Hayabusa: 265 kg wet plus rider, 145 kW (Cycle World 2008); two-wheeler cap 60");
	Is("Scooter", 180, 32, 55, "Honda Activa 6G: 106 kg kerb plus rider, 5.77 kW");
	Is("Medium truck", 10000, 10, 50, "Tata LPT 1613: 101 kW, GVW 16200; 10 t part laden; hill reality 20-40 km/h (The Tribune 2016)");
	Is("Goods truck", 11000, 10, 50, "AL Ecomet 1615: 110 kW at 11 t part laden (LPT 1618 131 kW); hill reality 20-40 km/h");
	Is("Army truck", 10500, 10, 45, "ZIL-130: kerb 4300 kg, payload 6000, 110 kW: laden");
	Is("Hill bus", 13000, 8.5, 60, "AL Viking 160 / Tata LP 1512: 101-118 kW, GVW 16200, part load (bodied unladen weight not found); M3 cap 60");
	Is("Fuel tanker", 25000, 5.3, 45, "Tata LPT 2518: GVW 25000 kg, 132 kW; a tanker on its way up is full");
	Is("Road roller", 9600, 10, 12, "HAMM HD 90 VV: 9655 kg, 100 kW, transport speed 0-12 km/h (wirtgen-group.com)");
	// the legal caps of S.O. 1522(E) hold for the rows without a real model too (Sedan, Tourist car, Hill taxi, Pickup, Lorry, Old bus)
	for (const VehicleType& T : Types)
	{
		const double Cap = T.Category == VehicleCategory::ThreeWheeler ? 50.0 : (T.Category == VehicleCategory::Hatchback || T.Category == VehicleCategory::Suv || T.Category == VehicleCategory::Mpv) ? 70.0 : 60.0;
		HTS_CHECK_MSG(T.MaxSpeedKmh <= Cap, T.Name + " is capped at " + Show(Cap) + " km/h outside expressways, has " + Show(T.MaxSpeedKmh));
	}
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

HTS_TEST(Vehicles_PersonalitySharesAreBiasedByVehicleKind)
{
	// producer, 2026-10-24: "a patient bus driver, an aggressive taxi, a timid scooter, a truck that lugs uphill and
	// crawls downhill" -- driving temperament should follow the kind of vehicle, not be pure chance.
	const std::vector<Personality> P = DefaultPersonalities();
	const std::vector<VehicleType> V = DefaultVehicleTypes();
	const auto Named = [&](const char* Name) -> const VehicleType*
	{
		for (const VehicleType& T : V)
			if (T.Name == Name) return &T;
		return nullptr;
	};
	const VehicleType *Bus = Named("Hill bus"), *Scooter = Named("Scooter"), *Hatchback = Named("Hatchback");
	HTS_REQUIRE(Bus != nullptr && Scooter != nullptr && Hatchback != nullptr);
	const auto ShareOf = [&](const char* PersonalityName, const VehicleType* ForType) -> double
	{
		Rng R(HtsTest::G.Seed + 52);
		const int N = 40000;
		int Count = 0;
		for (int I = 0; I < N; ++I)
			if (PickPersonality(P, R, ForType)->Name == PersonalityName) ++Count;
		return static_cast<double>(Count) / N;
	};
	const double BaselineCareful = ShareOf("Careful", nullptr), BaselineRash = ShareOf("Rash", nullptr);
	HTS_CHECK_MSG(ShareOf("Careful", Bus) > BaselineCareful + 0.08, "a bus driver should be careful more often than the baseline");
	HTS_CHECK_MSG(ShareOf("Rash", Bus) < BaselineRash - 0.02, "and rash less often");
	HTS_CHECK_MSG(ShareOf("Careful", Scooter) > BaselineCareful + 0.08, "a scooter should be timid (careful) more often");
	HTS_CHECK_MSG(ShareOf("Rash", Hatchback) > BaselineRash + 0.03, "an ordinary car/taxi should be rash more often than the baseline");
}

// ---- speed -----------------------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_FreeFlatRoadReachesTheTopSpeedOfItsHabit)
{
	DriveSim W(MakeRoad(4000.0, 3.5));
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 0.0);
	const SpeedTrace T = Trace(W, D, 120.0, 80.0);
	const double VMax = D.Type->MaxSpeedKmh / 3.6;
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
	const double VMax = DefaultVehicleTypes()[1].MaxSpeedKmh / 3.6; // the Sedan
	HTS_CHECK(Careful <= VMax * 0.9 + 0.1);
	HTS_CHECK(Rash >= VMax * 1.0 - 0.1);
}

HTS_TEST(Driver_ClimbSpeedFollowsPowerToWeight)
{
	// a loaded truck crawls: v = power per kg / (g x (grade + 0.015)); a car on the same slope is not held back
	const double Grade = 0.08;
	DriveSim W(MakeRoad(5000.0, 3.5, Grade));
	Driver& Truck = W.Add("Medium truck", "Normal", 100.0, +1, 5.0);
	const SpeedTrace T = Trace(W, Truck, 200.0, 120.0);
	const double Cap = Truck.Type->PowerToWeight / (9.81 * (Grade + 0.015));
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

HTS_TEST(Driver_FogSlowsThings)
{
	// producer, 2026-10-24: "fog slows" (alongside "night fewer cars", already covered separately by spawn density).
	// Checked two ways: the flat caution factor on an open, fast road, and the sight-distance cap biting on a road that
	// would otherwise allow a much higher speed than fog visibility permits.
	DriveSim Clear(MakeRoad(5000.0, 3.5));
	Driver& A = Clear.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VClear = Trace(Clear, A, 120.0, 90.0).Last;
	DriveSim Foggy(MakeRoad(5000.0, 3.5));
	Foggy.bFog = true;
	Foggy.FogVisibilityM = 60.0;
	Driver& B = Foggy.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VFoggy = Trace(Foggy, B, 120.0, 90.0).Last;
	HTS_CHECK_MSG(VFoggy < VClear * 0.85, "clear " + Show(VClear) + " fog " + Show(VFoggy));
	// the sight cap itself: at B/2.5 comfort braking, 60 m of sight caps speed well under a Sedan's 75 km/h top speed
	const double ExpectedCap = std::sqrt(2.0 * 2.5 * 60.0 * 0.5); // Share floor ~0.45-0.75, use 0.5 as a safe middle bound
	HTS_CHECK_MSG(VFoggy < ExpectedCap + 2.0, "fog did not cap speed by sight distance: " + Show(VFoggy) + " vs cap " + Show(ExpectedCap));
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
	// s0 + v T at the roller's pace (12 km/h since the sourced table): 1.8-2.6 + v x 1.4-1.8, a little more by the free-road term
	HTS_CHECK_MSG(Gap > 1.6 + 1.4 * Lead.V && Gap < 2.6 + 1.8 * Lead.V + 3.0, "gap " + Show(Gap) + " at " + Show(Lead.V) + " m/s");
	HTS_CHECK_MSG(MinGap > 1.0, "closest approach " + Show(MinGap));
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK(Fol.State == DriverState::Follow || Fol.State == DriverState::Cruise);
}

HTS_TEST(Driver_TwoWheelerKeepsClearOfACarQueuedInItsLaneSplit)
{
	// D44 (2026-10-24): a 165 s roundabout soak at seed 20261021 could land a Scooter's own lane-split line only
	// ~0.84 m from a Hatchback stopped dead ahead in the same lane, short of their combined half-width -- a real
	// contact. This is the minimal, fast, non-chaotic shape of that same geometry (no multi-minute soak needed):
	// a car stopped in its own lane on a 3 m half-width road (matching the roundabout's arms), a two-wheeler
	// catching up to it from behind in its own lane-split line.
	// Safe here means either a real lateral split (clear of the car by their combined half-width) or no split at all
	// (the same D line as the car, queuing nose-to-tail behind it like a car would) -- never something in between.
	DriveSim W(MakeRoad(400.0, 3.0));
	W.bUseDirector = false; // plain following: LaneCentre's two-wheeler lane-split line is what is under test, not the director
	Driver& Car = W.Add("Hatchback", "Normal", 200.0, +1, 0.0);
	Driver& Bike = W.Add("Scooter", "Normal", 150.0, +1, 8.0);
	W.Run(40.0);
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK_MSG(W.MinGap > -0.01, "closest approach " + Show(W.MinGap));
	const double Lateral = std::fabs(Bike.D - Car.D);
	HTS_CHECK_MSG(Lateral < 0.3 || Lateral >= Car.HalfWidth() + Bike.HalfWidth(), "half-clear lateral gap " + Show(Lateral));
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
		// a heavy vehicle does not race a slow heavy one uphill (a bus at 9 W/kg climbs 8 % at about 9.7 m/s, the truck at 10 W/kg could do 10.7; the
		// road roller of the first scene crawls at 12 km/h since the sourced table, under the 3 m/s "slow" line, and a truck may pass that)
		DriveSim W(MakeRoad(5000.0, 3.6, 0.08));
		W.Add("Old bus", "Normal", 400.0, +1, 9.0);
		Driver& T = W.Add("Goods truck", "Rash", 250.0, +1, 10.0);
		bool bOvertook = false;
		for (int I = 0; I < 3600; ++I)
		{
			W.Step(0.05);
			bOvertook |= T.State == DriverState::Overtake;
		}
		HTS_CHECK_MSG(!bOvertook, "a truck overtook a slow truck");
	}
}

HTS_TEST(Driver_OvertakesOnASecondLaneOfHisOwnWithoutWaitingForSightOfTheOncomingLane)
{
	// producer, 2026-10-24: 1,108 of 29,345 roads in the real graph (3.8 %) genuinely carry 2 lanes in one direction.
	// The whole point of a second lane going my own way is that passing on it never risks meeting an oncoming car, so
	// it should not need the sight distance a normal (one-lane-each-way) overtake needs to spot one from far enough
	// away -- same low-sight road as the test above, which already proved a one-lane overtake refuses it.
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I <= 2500; ++I)
	{
		S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
		S.LaneHalfWidth.push_back(3.6);
		S.SightFwd.push_back(40.0);
		S.SightBack.push_back(40.0);
	}
	auto Road = std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig());
	Road->TheRoad.LanesFwd = 2;
	DriveSim W(std::move(Road));
	W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	bool bOvertook = false;
	for (int I = 0; I < 3600 && !bOvertook; ++I)
	{
		W.Step(0.05);
		bOvertook |= Rash.State == DriverState::Overtake;
	}
	HTS_CHECK_MSG(bOvertook, "a second lane of his own should let him overtake despite only 40 m of sight");
	HTS_CHECK_EQ(W.Collisions, 0);
}

HTS_TEST(Driver_KeepsToTheOuterLaneOfHisOwnOnARealTwoLaneRoadWithNothingToPass)
{
	// producer, 2026-10-24: "keep-right, overtake on the second lane..." -- India drives on the LEFT (this file's own
	// header comment: dir +1 keeps to negative d), so the equivalent default here is keep-LEFT, i.e. the outer lane,
	// away from the centre line; the inner lane (closer to the centre) is for TryOvertake/OvertakeUpdate's own line
	// only, not somewhere to cruise. Nothing to overtake here, so if he settles anywhere near the centre line instead
	// of out near his own edge, the default is wrong.
	DriveSim W(MakeRoad(2000.0, 3.6));
	W.MainRoad().TheRoad.LanesFwd = 2;
	Driver& D = W.Add("Hatchback", "Normal", 250.0, +1, 12.0);
	W.Run(60.0);
	// his own outer lane centre (half width 3.6, 2 lanes => each 1.8 wide): the far lane's centre sits at d ~= -(3.6-0.9) = -2.7
	HTS_CHECK_MSG(D.D < -2.0, "should be out in the outer lane, not near the centre line: d " + Show(D.D));
	HTS_CHECK_EQ(W.Collisions, 0);
}

HTS_TEST(Driver_ASecondLaneDoesNotOverrideTheRoadActuallyBeingTooNarrow)
{
	// Break test: LanesFwd=2 only ever means "skip the sight-distance rule, there is no oncoming risk" -- it must never
	// let a pass through a genuinely too-narrow road (bad/inconsistent map data, or a lane count that does not match
	// the real paved width) override the physical UsableWidth check, which is unconditional and untouched by this.
	DriveSim W(MakeRoad(5000.0, 2.1)); // same half-width as the narrow-road case above, which already proves 2.1 m refuses a one-lane overtake
	W.MainRoad().TheRoad.LanesFwd = 2;
	W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	bool bOvertook = false;
	for (int I = 0; I < 3600; ++I)
	{
		W.Step(0.05);
		bOvertook |= Rash.State == DriverState::Overtake;
	}
	HTS_CHECK_MSG(!bOvertook, "LanesFwd=2 must not override a road that is physically too narrow to pass on");
	HTS_CHECK_EQ(W.Collisions, 0);
}

HTS_TEST(Driver_DoesNotStartASecondLaneOvertakeItCannotFinishBeforeTheLaneEnds)
{
	// A lane that ends is a narrower road joined at the next junction (LanesFwd/LanesBwd are per road, not per sample):
	// EndS stands in for "the junction is here, do not count on this lane past it". Same low-sight road and the same
	// LanesFwd=2 as the test above, but EndS cut well short of where the pass could finish: the second-lane shortcut
	// must refuse it (falling back to the ordinary sight-distance rule, which the low sight also refuses) rather than
	// start a pass that would carry him into the merge still beside the vehicle he is passing.
	RoadSamples S;
	S.Spacing = 2.0;
	for (int I = 0; I <= 2500; ++I)
	{
		S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
		S.LaneHalfWidth.push_back(3.6);
		S.SightFwd.push_back(40.0);
		S.SightBack.push_back(40.0);
	}
	auto Road = std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig());
	Road->TheRoad.LanesFwd = 2;
	Road->TheRoad.EndS = 455.0; // the lead is at 400, a two-lane road this short cannot fit a whole overtake before it ends (455 since the roller crawls at 12 km/h: the
	                            // car catches it near 420 and a pass needs about 45 m from there; the roller itself only stops for the end at 443, after the catch-up)
	DriveSim W(std::move(Road));
	W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	bool bOvertook = false;
	for (int I = 0; I < 3600; ++I)
	{
		W.Step(0.05);
		bOvertook |= Rash.State == DriverState::Overtake;
	}
	HTS_CHECK_MSG(!bOvertook, "should not start a pass it cannot finish before the lane ends");
	HTS_CHECK_EQ(W.Collisions, 0);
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

HTS_TEST(Driver_TwoBigTrucksMeetingAtAHairpinNeverTouchAndNeitherWaitsForever)
{
	// smart-AI mandate break-list: "two trucks meeting at a hairpin". Both count as the hairpin rule's "big other"
	// (HalfLen > 3.0): one must wait before the bend while the other goes through, and it must resolve -- not a
	// stand-off where both wait for each other forever.
	auto Road = MakeBendRoad(500.0, 18.0, Pi * 0.6, 500.0, 3.5);
	const double TotalLen = Road->TheRoad.EndS;
	DriveSim W(std::move(Road));
	Driver& A = W.Add("Lorry", "Normal", 400.0, +1, 10.0);
	Driver& B = W.Add("Medium truck", "Normal", TotalLen - 400.0, -1, 10.0);
	W.Run(180.0);
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
	HTS_CHECK_MSG(A.S > TotalLen - 50.0, "A got clear through: s " + Show(A.S) + " of " + Show(TotalLen));
	HTS_CHECK_MSG(B.S < 50.0, "B got clear through: s " + Show(B.S));
}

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

HTS_TEST(Driver_CourtesyMakesRoomWhenThePlayerFlashesHeadlightsBehind)
{
	// "Player reaction" (producer, 2026-10-24): a headlight flash is the same courtesy ask as a horn tap -- a second way
	// to ask, same effect (the tiny interface agreed with the driving-vehicles session: DriverEnv::bPlayerHeadlightFlash,
	// alongside the existing bPlayerHonking).
	DriveSim W(MakeRoad(6000.0, 3.6));
	Personality P;
	P.Name = "Polite";
	P.Courtesy = 1.0;
	P.Patience = Range(1000.0, 1000.0);
	W.Personalities.push_back(P);
	Driver& D = W.Add("Sedan", "Polite", 400.0, +1, 14.0);
	W.bHasPlayer = true;
	W.Player = FixedBody(370.0, -1.0, 4.5, 1.25, +1);
	W.Player.State = DriverState::Cruise;
	W.Player.VAlong = 14.0;
	W.bPlayerHeadlightFlash = true;
	double MinD = 0.0;
	for (int I = 0; I < 120; ++I)
	{
		W.Step(0.05);
		W.Player.S = D.S - 30.0;
		MinD = Min(MinD, D.D);
	}
	HTS_CHECK_MSG(MinD < -0.2, "a headlight flash from behind should make room too: " + Show(MinD));
}

HTS_TEST(Driver_TriesToPassAPlayerWithHazardsOnSoonerThanNormalPatience)
{
	// "Player reaction" (producer, 2026-10-24): hazards mean "something is wrong, go around me", not just a momentary
	// slow-down -- a driver stuck behind should not wait out his usual patience first.
	auto TimeToOvertake = [](bool bHazards) -> double
	{
		DriveSim W(MakeRoad(2000.0, 3.6));
		Personality P;
		P.Name = "Steady";
		P.Patience = Range(40.0, 40.0); // long enough that a 10 s run never times out on its own without the hazards shortcut
		W.Personalities.push_back(P);
		Driver& D = W.Add("Hatchback", "Steady", 100.0, +1, 14.0);
		W.bHasPlayer = true;
		W.Player = FixedBody(140.0, 0.0, 4.5, 1.25, +1);
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = 4.0; // slow, but moving: not the already-covered "stopped player" case
		W.Player.bIsPlayer = true;
		W.bPlayerHazards = bHazards;
		for (int I = 0; I < 200; ++I)
		{
			W.Step(0.05);
			W.Player.S += W.Player.VAlong * 0.05;
			if (D.State == DriverState::Overtake) return W.Time;
		}
		return -1.0;
	};
	const double WithHazards = TimeToOvertake(true), Without = TimeToOvertake(false);
	HTS_CHECK_MSG(WithHazards > 0.0, "should have tried to pass the hazarded player within 10 s");
	HTS_CHECK_MSG(Without < 0.0 || WithHazards < Without - 2.0, "hazards should prompt an earlier overtake attempt: with " + Show(WithHazards) + " vs without " + Show(Without));
}

HTS_TEST(Driver_GoesAroundAStoppedPlayerTruckOnAWideRoad)
{
	// smart-AI mandate, point 5: reaction to the player's truck includes going around it when it is stopped in the
	// way, the same as any other standing obstacle (Driver_ABodyStandingInHisLaneIsPassedOnTheOtherHalfOfAWideRoad),
	// not waiting behind it forever just because it is the player.
	DriveSim W(MakeRoad(1200.0, 3.6));
	W.bHasPlayer = true;
	W.Player = FixedBody(600.0, -1.2, 4.5, 1.25, +1);
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	Driver& D = W.Add("Hatchback", "Normal", 100.0, +1, 15.0);
	W.Run(80.0);
	HTS_CHECK_MSG(D.S > 700.0, "he got past: s " + Show(D.S));
	HTS_CHECK_MSG(D.D < -0.5, "and is back in his own lane: d " + Show(D.D));
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
}

HTS_TEST(Driver_GoesAroundAStoppedPlayerTruckOnANarrowRoad)
{
	// producer case 1, 1 Nov 2026: the player's 9.8 x 2.6 m truck stands with its left side 0.965 m past the edge of a 3.75 m carriageway (d +1.54,
	// facing -1). A car behind it must go round on the truck's right: body to body with 0.3 m, its mirrors may overhang the far edge. Before this the
	// width test asked for the whole road width and the follower waited behind the truck for ever.
	DriveSim W(MakeRoad(1200.0, 1.875));
	W.bHasPlayer = true;
	W.Player = FixedBody(600.0, 1.54, 4.9, 1.3, -1);
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	Driver& D = W.Add("Hatchback", "Normal", 640.0, -1, 10.0, 0.9);
	double MaxOut = 0.0;
	for (int I = 0; I < 1600; ++I)
	{
		W.Step(0.05);
		MaxOut = Max(MaxOut, std::fabs(D.D));
	}
	HTS_CHECK_MSG(D.S < 560.0, "he got past the standing truck: s " + Show(D.S) + " state " + ToString(D.State));
	HTS_CHECK_MSG(D.D < 0.6, "and moved to the truck's right: d " + Show(D.D));
	HTS_CHECK(W.Collisions == 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
	HTS_CHECK_MSG(MaxOut + 0.85 <= 1.875 + 0.2, "off the road: |d| " + Show(MaxOut));
}

HTS_TEST(Driver_DoesNotBrakeForThePlayerFarAheadAndNotActuallyInTheWay)
{
	// smart-AI mandate, point 5: "no phantom braking from far away" -- a player truck well ahead and genuinely
	// pulling away (its own S actually advances, unlike a FixedBody, which never moves despite a VAlong set on it)
	// must not make a free-flowing AI driver slow down or brake just because the player is somewhere in view.
	DriveSim W(MakeRoad(8000.0, 3.5));
	W.bHasPlayer = true;
	W.Player = FixedBody(900.0, -1.0, 4.5, 1.25, +1); // 800 m ahead at the start
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	W.Player.VAlong = 20.0;
	Driver& D = W.Add("Sedan", "Normal", 100.0, +1, 0.0);
	double MinV = Unlimited, MinAcc = Unlimited;
	for (int I = 0; I < 1200; ++I)
	{
		W.Step(0.05);
		W.Player.S += W.Player.VAlong * 0.05; // a FixedBody does not move on its own: drive it forward each tick
		if (W.Time > 30.0)
		{
			MinV = Min(MinV, D.V);
			MinAcc = Min(MinAcc, D.LastA);
		}
	}
	const double VMax = D.Type->MaxSpeedKmh / 3.6;
	HTS_CHECK_MSG(MinV >= 0.9 * VMax * 0.97, "slowed for a player far away and pulling off: slowest " + Show(MinV) + " m/s");
	HTS_CHECK_MSG(MinAcc >= -0.5, "phantom braking for the distant, moving-off player: " + Show(MinAcc));
	HTS_CHECK(D.State == DriverState::Cruise);
}

// ---- hill priority ----------------------------------------------------------------------------------------------------------------

HTS_TEST(Driver_ShouldYieldGivesUphillPriorityOnAGrade)
{
	// India-specific hill convention, producer: yielding to the bigger vehicle at narrow passes and hairpins "with uphill
	// priority" -- a heavy vehicle re-starting on a climb is the harder case, so the one going downhill gives way.
	// Driver::ShouldYield already implements this (bUphillRightOfWay, on by default) but had no test before tonight.
	// Unit-tests the rule directly rather than through a full narrow-road meeting: tried that first, but the real
	// meeting resolves through Squeeze/edge-hugging, where how far each one swings also depends on which side happens
	// to have a passing bay -- a geometry detail, not the rule itself, and it was confounding the two. ShouldYield was
	// made public tonight for exactly this: it is a pure decision, testable on its own.
	auto Road = MakeRoad(500.0, 3.0, 0.08); // climbs in +S
	DriveSim W(std::move(Road));
	Driver& GoingUp = W.Add("Hatchback", "Normal", 250.0, +1, 10.0);   // travels toward +S: climbing
	Driver& GoingDown = W.Add("Hatchback", "Normal", 250.0, -1, 10.0); // travels toward -S: descending
	DriverEnv Env;
	Env.TheRoad = &W.MainRoad().TheRoad;
	HTS_CHECK_MSG(GoingDown.ShouldYield(Env, *Env.TheRoad, GoingUp.ToBody()), "the downhill driver should give way to the uphill one");
	HTS_CHECK_MSG(!GoingUp.ShouldYield(Env, *Env.TheRoad, GoingDown.ToBody()), "the uphill driver should not give way");

	// on a flat road the grade rule does not apply at all (|grade| <= 0.015): it falls through to the fixed tie-break
	// (Dir < 0 gives way) -- checked here too, so a future change cannot silently make the grade rule fire on a flat road
	auto FlatRoad = MakeRoad(500.0, 3.0, 0.0);
	DriveSim WFlat(std::move(FlatRoad));
	Driver& A = WFlat.Add("Hatchback", "Normal", 250.0, +1, 10.0);
	Driver& B = WFlat.Add("Hatchback", "Normal", 250.0, -1, 10.0);
	DriverEnv FlatEnv;
	FlatEnv.TheRoad = &WFlat.MainRoad().TheRoad;
	HTS_CHECK_MSG(B.ShouldYield(FlatEnv, *FlatEnv.TheRoad, A.ToBody()), "on a flat road, the fixed Dir < 0 tie-break still applies");
	HTS_CHECK_MSG(!A.ShouldYield(FlatEnv, *FlatEnv.TheRoad, B.ToBody()), "and only one of an equal pair should give way");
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

HTS_TEST(Driver_ATruckRejoiningFromAPassingPlaceGivesWayToTheBikeOnTheRoad)
{
	// P1 (DriverFuzz seed 5 run 35, 31 Oct 2026): a meeting over, a truck pulled out of the passing place into a motorbike that was riding up the lane
	// beside it. The one rejoining the carriageway gives way to traffic already on it ("move off only when it is safe": UK Highway Code rule 159);
	// the bike on the road goes first
	for (const double Gap : { 6.0, 10.2, 12.0 })
	{
		DriveSim W(MakeRoad(800.0, 1.6, 0.0, Bays({ { 200.0, 260.0, 3.0 } })));
		W.bDebug = !HtsTest::Setting("trace").empty();
		Driver& Truck = W.Add("Medium truck", "Normal", 235.0, +1, 0.0, -(1.6 + 3.0 - 1.25 - 0.3)); // parked in the bay, tucked to its outer edge
		Driver& Bike = W.Add("Motorbike", "Normal", 235.0 - Gap, +1, 0.0, -1.35); // it waited at the lane edge behind the truck, as in the fuzz run
		double BikePassedAt = -1.0, TruckBackOnLaneAt = -1.0;
		for (int I = 0; I < RoundToInt(40.0 / 0.05); ++I)
		{
			W.Step(0.05);
			if (BikePassedAt < 0.0 && Bike.S - Bike.HalfLen() > Truck.S + Truck.HalfLen()) BikePassedAt = W.Time;
			if (TruckBackOnLaneAt < 0.0 && Truck.D > -1.6 + Truck.HalfWidth()) TruckBackOnLaneAt = W.Time;
			if (!HtsTest::Setting("trace").empty() && I % 10 == 0)
				std::printf("    gap %.0f t %.1f truck s %.1f d %.2f v %.1f | bike s %.1f d %.2f v %.1f\n", Gap, W.Time, Truck.S, Truck.D, Truck.V, Bike.S, Bike.D, Bike.V);
		}
		HTS_CHECK_MSG(W.Collisions == 0, "gap " + Show(Gap) + ": the truck pulled out into the bike: " + std::to_string(W.Collisions) + " steps");
		HTS_CHECK_MSG(BikePassedAt > 0.0 || Bike.S > 330.0, "gap " + Show(Gap) + ": the bike got going (past the truck, or behind it): s " + Show(Bike.S));
		HTS_CHECK_MSG(TruckBackOnLaneAt > 0.0, "gap " + Show(Gap) + ": and the truck got back onto the lane after it");
	}
}

HTS_TEST(Driver_TwoStoppedNoseToNoseWithRoomToSteerClearGetPastEachOther)
{
	// Corridor stress run (one spawn per 160 steps, seed 8, 7 Dec 2026): two motorbikes told to pass each other stood nose to nose for 130 s at the mouth of
	// road 291. Each was a few centimetres short of clear, so each followed the other, and a vehicle moves sideways only by driving
	struct Case { const char* Type; double Hw, Gap, Side; }; // Side = sideways room between the bodies (negative: they overlap)
	for (const Case& C : { Case{ "Motorbike", 1.5, 1.3, 0.05 }, Case{ "Motorbike", 1.5, 1.3, 0.0 }, Case{ "Motorbike", 1.5, 2.0, -0.1 }, Case{ "Hatchback", 2.5, 2.0, 0.1 }, Case{ "SUV", 2.75, 2.0, 0.1 } })
	{
		DriveSim W(MakeRoad(400.0, C.Hw));
		const VehicleType* T = W.TypeNamed(C.Type);
		const double Sep = T->Width + C.Side;
		Driver& A = W.Add(C.Type, "Normal", 200.0, +1, 0.0, -Sep * 0.5);
		Driver& B = W.Add(C.Type, "Normal", 200.0 + T->Length + C.Gap, -1, 0.0, Sep * 0.5);
		double PastAt = -1.0;
		for (int I = 0; I < RoundToInt(30.0 / 0.05) && PastAt < 0.0 && W.Drivers.size() == 2; ++I)
		{
			W.Step(0.05);
			if (A.S - B.S > T->Length) PastAt = W.Time;
		}
		const std::string Name = std::string(C.Type) + " gap " + Show(C.Gap) + " side " + Show(C.Side);
		HTS_CHECK_MSG(W.Collisions == 0, Name + ": no contact");
		HTS_CHECK_MSG(PastAt > 0.0 && PastAt < 20.0, Name + ": past each other at " + Show(PastAt) + " s");
	}
}

HTS_TEST(Driver_StoppedNoseToNoseWithoutRoomToSteerClearNeverTouches)
{
	// the same creep must not turn into a nudge: every gap, overlap and type, both ways round, never a contact
	for (const char* Type : { "Motorbike", "Scooter", "Hatchback", "SUV", "Medium truck" })
		for (const double Spare : { 0.3, 0.5, 0.7, 0.9, 1.2 }) // road width beyond the two bodies
			for (const double Gap : { 0.2, 0.6, 1.0, 1.3, 2.0, 3.0 })
				for (const double Side : { -0.5, -0.2, -0.05, 0.05, 0.12, 0.25 })
				{
					double Width = 0.0;
					for (const VehicleType& V : DefaultVehicleTypes())
						if (V.Name == Type) Width = V.Width;
					DriveSim W(MakeRoad(400.0, Width + Spare * 0.5));
					const VehicleType* T = W.TypeNamed(Type);
					const double Sep = T->Width + Side;
					W.Add(Type, "Rash", 200.0, +1, 0.0, -Sep * 0.5);
					W.Add(Type, "Normal", 200.0 + T->Length + Gap, -1, 0.0, Sep * 0.5);
					W.Run(60.0);
					HTS_CHECK_MSG(W.Collisions == 0, std::string(Type) + " spare " + Show(Spare) + " gap " + Show(Gap) + " side " + Show(Side) + ": contact for " + std::to_string(W.Collisions) + " steps");
				}
}

HTS_TEST(Driver_WetRoadSlowsThingsAndDryIsUnchanged)
{
	// ETS2-gap study 2026-12-06: AI drives slower on a wet road. Design value 12 % at a soaked film (FHWA rain studies publish 2-14 %: verify before release).
	DriveSim Dry(MakeRoad(5000.0, 3.5));
	Driver& A = Dry.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VDry = Trace(Dry, A, 120.0, 90.0).Last;
	DriveSim Wet(MakeRoad(5000.0, 3.5));
	Wet.Wetness = 1.0;
	Driver& B = Wet.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VWet = Trace(Wet, B, 120.0, 90.0).Last;
	HTS_CHECK_MSG(VWet < VDry * 0.93 && VWet > VDry * 0.8, "dry " + Show(VDry) + " wet " + Show(VWet));
	DriveSim Half(MakeRoad(5000.0, 3.5));
	Half.Wetness = 0.5;
	Driver& C = Half.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VHalf = Trace(Half, C, 120.0, 90.0).Last;
	HTS_CHECK_MSG(VHalf < VDry && VHalf > VWet, "half " + Show(VHalf));
	// hostile values: NaN / out of range wetness must act like dry / soaked, never poison the speed
	DriveSim Bad(MakeRoad(5000.0, 3.5));
	Bad.Wetness = std::nan("");
	Driver& E = Bad.Add("Sedan", "Normal", 100.0, +1, 0.0, NoValue, 0, 77);
	const double VBad = Trace(Bad, E, 120.0, 90.0).Last;
	HTS_CHECK_MSG(std::isfinite(VBad) && std::fabs(VBad - VDry) < 0.01, "nan wetness " + Show(VBad));
}
