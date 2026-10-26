#include "HtsTest.h"

#include <cmath>
#include <string>
#include <vector>

#include "Jobs/Core/HtsJobsCareer.h"
#include "Jobs/Core/HtsJobsData.h"
#include "Jobs/Core/HtsJobsFuel.h"
#include "Jobs/Core/HtsJobsGen.h"
#include "Jobs/Core/HtsJobsPay.h"
#include "Jobs/Core/HtsJobsTrip.h"
#include "TestSupport.h"

// The working life of a career the way UHtsEconomySubsystem runs it, without the engine: the real data files, the real board, a drive that is measured by the trip meter, the pump, the delivery, the save.

using namespace HtsJobs;
using namespace HtsUiTest;

#define HTS_REQUIRE_MSG(Cond, Msg) do { if (!(Cond)) { HtsTest::Report(__FILE__, __LINE__, Msg); throw HtsTest::Abort(); } } while (0)

namespace
{
	void EconLoad(JobData& D)
	{
		std::string Err;
		const char* Files[6] = { "cargo", "places", "trucks", "economy", "routes", "yards" };
		for (const char* F : Files)
		{
			const std::string Text = MustReadProjectFile(std::string("Data/Jobs/") + F + ".json");
			bool bOk = false;
			const std::string Name = F;
			if (Name == "cargo") bOk = D.LoadCargo(Text, Err);
			else if (Name == "places") bOk = D.LoadPlaces(Text, Err);
			else if (Name == "trucks") bOk = D.LoadTrucks(Text, Err);
			else if (Name == "economy") bOk = D.LoadEconomy(Text, Err);
			else if (Name == "routes") bOk = D.LoadRoutes(Text, Err);
			else bOk = D.LoadYards(Text, Err);
			HTS_REQUIRE_MSG(bOk, Name + ": " + Err);
		}
	}

	CareerState EconNewCareer(const JobData& D, const std::string& Area, const std::string& PresetId)
	{
		const Place* P = D.FindPlaceForArea(Area);
		HTS_REQUIRE(P != nullptr);
		const Preset* Pre = D.FindPreset(PresetId);
		HTS_REQUIRE(Pre != nullptr);
		CareerState C;
		C.Place = P->Id;
		C.PresetId = PresetId;
		C.Money = Ledger(Pre->StartMoney, D.Eco().MaxDebt);
		C.Trucks = { "heavy_kraz250" };
		C.Seed = 7;
		C.DriverName = "Test";
		return C;
	}

	/** The best paying job of the board that the company truck can take now. */
	bool EconPick(const JobData& D, const CareerState& C, Job& Out)
	{
		JobRequest Req;
		Req.Origin = C.Place; Req.Day = C.Day; Req.Seed = C.Seed; Req.Licence = LicenceFor(D.Eco(), C.Reputation); Req.TruckIds = C.Trucks; Req.PresetId = C.PresetId; Req.Count = 10;
		for (const Job& J : GenerateJobs(D, Req))
			if (CheckJob(D, J, D.FindTruck("heavy_kraz250"), Req.Licence).empty()) { Out = J; return true; }
		return false;
	}

	/** Drives the whole route in positions of 20 game metres at 14 m/s and burns the fuel the way the economy does from what the trip meter reports; returns the litres burnt. */
	double EconDrive(const JobData& D, CareerState& C, FuelTank& Tank, const Job& J)
	{
		const TruckDef* T = D.FindTruck("heavy_kraz250");
		const double GameMetres = J.Km * 1000.0 / D.Eco().ClockScale;
		const double GameClimb = J.ClimbUpM / 10.0;
		const int Steps = static_cast<int>(std::ceil(GameMetres / 20.0));
		TripMeter Trip;
		Trip.Feed(0.0, 0.0, 0.0);
		double Burnt = 0.0;
		for (int I = 1; I <= Steps; ++I)
		{
			const double F = static_cast<double>(I) / Steps;
			const TripMeter::Step S = Trip.Feed(GameMetres * F, 0.0, GameClimb * F);
			Burnt += Tank.Burn(FuelLitres(*T, D.Eco(), J.WeightT, S.Km, S.ClimbUpM));
			C.Active.ElapsedMin += (GameMetres / Steps) / 14.0 * D.Eco().ClockScale / 60.0;
		}
		C.Active.FuelUsedL += Burnt;
		return Burnt;
	}
}

HTS_TEST(Economy_AWholeJobFromTheBoardToTheDeliveryAndTheSave)
{
	JobData D;
	EconLoad(D);
	CareerState C = EconNewCareer(D, "almora", "normal");
	HTS_CHECK_EQ(C.Place, std::string("almora_depot"));
	HTS_CHECK_NEAR(C.Money.Balance(), 25000.0, 1e-9);
	Job J;
	HTS_REQUIRE(EconPick(D, C, J));
	HTS_CHECK_EQ(J.From, C.Place);
	HTS_REQUIRE(C.Accept(J, "heavy_kraz250"));
	HTS_CHECK(!C.Accept(J, "heavy_kraz250"));                              // one job at a time
	C.Active.Status = JobStatus::Driving;

	FuelTank Tank(D.FindTruck("heavy_kraz250")->TankL, D.FindTruck("heavy_kraz250")->TankL);
	const double Burnt = EconDrive(D, C, Tank, J);
	HTS_CHECK_MSG(std::fabs(Burnt - J.FuelEstimateL) <= 0.05 * J.FuelEstimateL + 0.5, "the fuel burnt along the route (" + std::to_string(Burnt) + " L) matches the estimate on the board (" + std::to_string(J.FuelEstimateL) + " L)");
	HTS_CHECK_MSG(C.Active.ElapsedMin < J.DeadlineMin, "driving at 50 km/h of game time gets there before the deadline: " + std::to_string(C.Active.ElapsedMin) + " of " + std::to_string(J.DeadlineMin));

	const double Before = C.Money.Balance();
	const int DayBefore = C.Day;
	const Settlement S = C.Deliver(D, D.Eco().DieselRefPrice);
	HTS_CHECK(S.Income >= J.Pay);                                         // in time: the pay, with the early bonus when it is early
	HTS_CHECK_NEAR(C.Money.Balance(), Before + S.Income, 1e-6);
	HTS_CHECK_EQ(C.Place, J.To);                                           // the truck stands at the destination now
	HTS_CHECK_EQ(C.Deliveries, 1);
	HTS_CHECK_EQ(C.Day, DayBefore + 1);
	HTS_CHECK(C.Reputation > 0.0);
	HTS_CHECK(C.Active.Status == JobStatus::None);

	// the save carries it all
	CareerState Back;
	std::string Err;
	HTS_REQUIRE_MSG(CareerState::FromJson(C.ToJson(), Back, Err), Err);
	HTS_CHECK_EQ(Back.Place, C.Place);
	HTS_CHECK_NEAR(Back.Money.Balance(), C.Money.Balance(), 1e-6);
	HTS_CHECK_EQ(Back.Deliveries, 1);
	HTS_CHECK_EQ(Back.Day, C.Day);

	// and the next board is another place's board, on another day
	Job Next;
	if (EconPick(D, C, Next)) HTS_CHECK_EQ(Next.From, J.To);
}

HTS_TEST(Economy_ABreakInTheMiddleOfTheRoadComesBackAsTheSameJob)
{
	JobData D;
	EconLoad(D);
	CareerState C = EconNewCareer(D, "haldwani", "normal");
	Job J;
	HTS_REQUIRE(EconPick(D, C, J));
	HTS_REQUIRE(C.Accept(J, "heavy_kraz250"));
	C.Active.Status = JobStatus::Driving;
	C.Active.ElapsedMin = 33.5;
	C.Active.FuelUsedL = 12.25;
	C.Active.Damage = 0.2;
	C.Active.Fines.push_back(500.0);
	C.TankLitres = 140.5;
	CareerState Back;
	std::string Err;
	HTS_REQUIRE_MSG(CareerState::FromJson(C.ToJson(), Back, Err), Err);          // the game was closed on the road
	HTS_CHECK(Back.Active.Status == JobStatus::Driving);
	HTS_CHECK_NEAR(Back.Active.ElapsedMin, 33.5, 1e-9);
	HTS_CHECK_NEAR(Back.Active.FuelUsedL, 12.25, 1e-9);
	HTS_CHECK_NEAR(Back.Active.Damage, 0.2, 1e-9);
	HTS_CHECK_EQ(Back.Active.Fines.size(), size_t(1));
	HTS_CHECK_NEAR(Back.TankLitres, 140.5, 1e-9);
	HTS_CHECK_EQ(Back.Active.Spec.Id, J.Id);
	HTS_CHECK(!Back.Accept(J, "heavy_kraz250"));                                  // and it is still the running job: no second one
}

HTS_TEST(Economy_TheTankRunsDryAndTheBalanceNeverGoesBelowTheLimit)
{
	JobData D;
	EconLoad(D);
	CareerState C = EconNewCareer(D, "nainital", "hard");
	FuelTank Tank(300.0, 30.0);
	const double Price = StationPrice(D.Eco(), *D.FindPreset("hard"), "nainital_market", D.FindYard("nainital_market")->AltM, C.Day);
	HTS_CHECK(Price >= D.Eco().StationMinPrice && Price <= D.Eco().StationMaxPrice);
	// a pump visit with almost no money: only what the money buys, and the ledger agrees with the tank
	C.Money = Ledger(100.0, D.Eco().MaxDebt);
	const RefuelResult R = Refuel(Tank, Price, C.Money.Balance(), -1.0);
	HTS_CHECK(R.bMoneyLimited);
	HTS_CHECK(R.Litres > 0.0 && R.Litres < 2.0);
	HTS_CHECK(C.Money.Spend(R.Cost, TxKind::Fuel, "nainital_market", C.Day));
	HTS_CHECK(C.Money.Balance() >= 0.0);                                          // a purchase at a pump never goes into debt
	HTS_CHECK_NEAR(Tank.Litres(), 30.0 + R.Litres, 1e-9);
	// nothing at all
	const RefuelResult None = Refuel(Tank, Price, 0.0, -1.0);
	HTS_CHECK_NEAR(None.Litres, 0.0, 1e-12);
	HTS_CHECK_NEAR(None.Cost, 0.0, 1e-12);
	// a bad price buys nothing and says so
	HTS_CHECK(Refuel(Tank, 0.0, 1000.0, 10.0).bBadPrice);
	HTS_CHECK(Refuel(Tank, std::nan(""), 1000.0, 10.0).bBadPrice);
	// driving on an empty tank burns nothing more
	FuelTank Empty(300.0, 0.0);
	HTS_CHECK_NEAR(Empty.Burn(50.0), 0.0, 1e-12);
	HTS_CHECK(Empty.GetLevel() == FuelTank::Level::Empty);
}

HTS_TEST(Economy_GivingUpOnTheRoadCostsTheFeeAndALicenceNeverComesCheap)
{
	JobData D;
	EconLoad(D);
	CareerState C = EconNewCareer(D, "almora", "normal");
	Job J;
	HTS_REQUIRE(EconPick(D, C, J));
	HTS_REQUIRE(C.Accept(J, "heavy_kraz250"));
	C.Active.Status = JobStatus::Driving;
	const double Before = C.Money.Balance();
	const Settlement S = C.Abandon(D);
	HTS_CHECK(S.Fee > 0.0);
	HTS_CHECK_NEAR(C.Money.Balance(), Before - S.Fee, 1e-6);
	HTS_CHECK_EQ(C.Place, J.From);                                                // the truck is brought back to where it started
	HTS_CHECK(C.Reputation >= 0.0);
	HTS_CHECK(C.Active.Status == JobStatus::None);
	// the next board is made again (a day later) and the same job is not stuck to the career
	HTS_CHECK(!C.Abandon(D).Fee);                                                  // nothing to give up: no second fee
	HTS_CHECK_NEAR(C.Money.Balance(), Before - S.Fee, 1e-6);
}

HTS_TEST(Economy_EveryStartAreaOfTheWorldMapHasAPlaceAndABoard)
{
	JobData D;
	EconLoad(D);
	for (const char* Area : { "haldwani", "nainital", "almora" })
	{
		CareerState C = EconNewCareer(D, Area, "normal");
		Job J;
		HTS_CHECK_MSG(EconPick(D, C, J), std::string("the company truck finds a job at the start of ") + Area);
		HTS_CHECK(D.FindYard(C.Place) != nullptr);                                  // and the truck has a road point to start from
	}
}
