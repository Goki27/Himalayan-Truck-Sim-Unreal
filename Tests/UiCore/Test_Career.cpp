#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <string>

#include "Jobs/Core/HtsJobsCareer.h"
#include "TestSupport.h"

using namespace HtsJobs;
using namespace HtsUiTest;

namespace
{
	const double Nan = std::numeric_limits<double>::quiet_NaN();

	JobData Data()
	{
		JobData D;
		std::string Err;
		if (!D.LoadCargo(MustReadProjectFile("Data/Jobs/cargo.json"), Err) || !D.LoadTrucks(MustReadProjectFile("Data/Jobs/trucks.json"), Err) || !D.LoadEconomy(MustReadProjectFile("Data/Jobs/economy.json"), Err)
			|| !D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err))
		{
			HtsTest::Report(__FILE__, __LINE__, Err);
			throw HtsTest::Abort();
		}
		return D;
	}

	Job SampleJob()
	{
		Job J;
		J.Id = "j1-haldwani_mandi-0"; J.CargoId = "vegetables"; J.From = "haldwani_mandi"; J.To = "nainital_market"; J.Km = 38.0; J.ClimbUpM = 1660.0; J.WeightT = 8.0;
		J.Kind = JobKind::Own; J.Price = 6000.0; J.Pay = 6000.0; J.DeadlineMin = 150.0; J.TruckId = "heavy_kraz250"; J.Licence = 1;
		return J;
	}
}

HTS_TEST(Ledger_EarnSpendAndTheBalanceAlwaysAddsUp)
{
	Ledger L(25000.0, 50000.0);
	HTS_CHECK_NEAR(L.Balance(), 25000.0, 1e-9);
	HTS_CHECK(L.Earn(3000.0, TxKind::JobPay, "job 1", 1));
	HTS_CHECK(L.Spend(1200.0, TxKind::Fuel, "diesel", 1));
	HTS_CHECK_NEAR(L.Balance(), 26800.0, 1e-9);
	HTS_CHECK_EQ(L.Entries().size(), size_t(2));
	HTS_CHECK_NEAR(L.Total(1, 1, TxKind::Fuel), -1200.0, 1e-9);
	HTS_CHECK_NEAR(L.Total(1, 1), 1800.0, 1e-9);
	HTS_CHECK_NEAR(L.Total(2, 5), 0.0, 1e-9);
	// refused: nothing changes
	for (const double Bad : { 0.0, -5.0, Nan, std::numeric_limits<double>::infinity() })
	{
		HTS_CHECK(!L.Earn(Bad, TxKind::Other, "x", 1)); HTS_CHECK(!L.Spend(Bad, TxKind::Other, "x", 1));
	}
	HTS_CHECK_NEAR(L.Balance(), 26800.0, 1e-9); HTS_CHECK_EQ(L.Entries().size(), size_t(2));
}

HTS_TEST(Ledger_DebtStopsAtTheLimitButFinesAndTowsCannotBeRefused)
{
	Ledger L(1000.0, 5000.0);
	HTS_CHECK(L.CanAfford(6000.0)); HTS_CHECK(!L.CanAfford(6001.0));
	HTS_CHECK(L.Spend(6000.0, TxKind::Purchase, "a part", 2));          // down to exactly minus the limit
	HTS_CHECK_NEAR(L.Balance(), -5000.0, 1e-9);
	HTS_CHECK(!L.Spend(1.0, TxKind::Fuel, "one more rupee", 2));       // refused: past the limit
	HTS_CHECK(!L.IsBankrupt());
	L.Charge(700.0, TxKind::Fine, "speeding", 2);                      // a fine is charged anyway
	HTS_CHECK_NEAR(L.Balance(), -5700.0, 1e-9); HTS_CHECK(L.IsBankrupt());
	L.Charge(Nan, TxKind::Fine, "junk", 2); L.Charge(-5, TxKind::Fine, "junk", 2);
	HTS_CHECK_NEAR(L.Balance(), -5700.0, 1e-9);
	HTS_CHECK(L.Earn(10000.0, TxKind::JobPay, "pay", 3)); HTS_CHECK(!L.IsBankrupt());
}

HTS_TEST(Ledger_SavesLoadsAndKeepsTheBalanceWhenOldEntriesAreDropped)
{
	Ledger L(500.0, 20000.0);
	for (int I = 0; I < 1000; ++I) L.Earn(10.0 + I % 7, TxKind::JobPay, "entry " + std::to_string(I) + " \xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80", I / 10);
	const double Balance = L.Balance();
	HTS_CHECK(L.Entries().size() <= 400);                                // the list is bounded, the balance is not affected
	Ledger Back;
	std::string Err;
	HTS_REQUIRE(Ledger::FromJson(L.ToJson(), Back, Err));
	HTS_CHECK_NEAR(Back.Balance(), Balance, 1e-6); HTS_CHECK_EQ(Back.Entries().size(), L.Entries().size()); HTS_CHECK_NEAR(Back.MaxDebt(), 20000.0, 1e-9);
	HTS_CHECK_EQ(Back.Entries().back().Memo, L.Entries().back().Memo);
	HTS_CHECK(!Ledger::FromJson("", Back, Err));
	HTS_CHECK(!Ledger::FromJson("{\"balance\":\"lots\"}", Back, Err));
	HTS_CHECK(!Ledger::FromJson("{\"balance\":1e999}", Back, Err));       // not finite
	HTS_CHECK(!Ledger::FromJson("[1,2]", Back, Err));
	Ledger Odd;
	HTS_CHECK(Odd.Earn(5.0, TxKind::Other, std::string(10000, 'm'), 1));
	HTS_CHECK(Odd.Entries().back().Memo.size() <= 200);                   // a huge memo is cut
}

HTS_TEST(Career_AcceptDeliverAndTheStatsFollow)
{
	const JobData D = Data();
	CareerState C;
	C.Seed = 9; C.Place = "haldwani_mandi"; C.PresetId = "normal";
	C.Money = Ledger(25000.0, D.Eco().MaxDebt);
	const Job J = SampleJob();
	HTS_CHECK(C.Accept(J, "heavy_kraz250"));
	HTS_CHECK(C.Active.Status == JobStatus::Accepted);
	HTS_CHECK(!C.Accept(J, "heavy_kraz250"));                              // one job at a time
	C.Active.Status = JobStatus::Driving;
	C.Active.ElapsedMin = 130.0;                                              // 130 of 150 minutes: in time, but not early (that needs a quarter of the time left)
	C.Active.FuelUsedL = 40.0;
	const Settlement S = C.Deliver(D, 90.0);
	HTS_CHECK_NEAR(S.Income, 6000.0, 1e-6);
	HTS_CHECK_NEAR(C.Money.Balance(), 25000.0 + 6000.0, 1e-6);             // the fuel was paid at the pump earlier: the delivery does not charge it again
	HTS_CHECK_EQ(C.Deliveries, 1); HTS_CHECK_NEAR(C.KmDriven, 38.0, 1e-9); HTS_CHECK(C.Reputation > 0.0);
	HTS_CHECK_EQ(C.Day, 2);                                                 // a delivery ends the working day: the next board is another day
	HTS_CHECK_EQ(C.Place, std::string("nainital_market"));
	HTS_CHECK(C.Active.Status == JobStatus::None);
	const std::map<std::string, double> Stats = C.Stats(D);
	HTS_CHECK_NEAR(Stats.at("money"), 31000.0, 1e-6); HTS_CHECK_NEAR(Stats.at("deliveries"), 1.0, 1e-9); HTS_CHECK_NEAR(Stats.at("km_driven"), 38.0, 1e-9);
	HTS_CHECK(Stats.count("reputation") == 1 && Stats.count("licence") == 1);
	HTS_CHECK_NEAR(C.Deliver(D, 90.0).Income, 0.0, 1e-9);                  // nothing to deliver now
	HTS_CHECK_NEAR(C.Money.Balance(), 31000.0, 1e-6);
}

HTS_TEST(Career_FinesLateAndDamageChangeThePayAndTheReputation)
{
	const JobData D = Data();
	CareerState C;
	C.Place = "haldwani_mandi";
	C.Money = Ledger(10000.0, 50000.0);
	HTS_REQUIRE(C.Accept(SampleJob(), "heavy_kraz250"));
	C.Active.Status = JobStatus::Driving;
	C.Active.ElapsedMin = 180.0;                                              // 30 minutes late: three steps
	C.Active.Damage = 0.2;
	C.Active.Fines = { 500.0 };
	const double RepBefore = C.Reputation;
	const Settlement S = C.Deliver(D, 90.0);
	HTS_CHECK(S.LatePenalty > 0.0 && S.DamageLoss > 0.0 && S.Income < 6000.0 && S.Income > 0.0);
	HTS_CHECK_NEAR(C.Money.Balance(), 10000.0 + S.Income - 500.0, 1e-6);
	HTS_CHECK_NEAR(C.Money.Total(0, 99, TxKind::Fine), -500.0, 1e-9);
	HTS_CHECK(C.Reputation < RepBefore + 4.0);                             // a late delivery earns less reputation than it would
	HTS_CHECK(C.Reputation >= 0.0);                                         // and reputation never goes negative
}

HTS_TEST(Career_AbandonCostsTheFeeAndReputation)
{
	const JobData D = Data();
	CareerState C;
	C.Place = "haldwani_mandi"; C.Reputation = 5.0;
	C.Money = Ledger(10000.0, 50000.0);
	HTS_REQUIRE(C.Accept(SampleJob(), "heavy_kraz250"));
	const Settlement S = C.Abandon(D);
	HTS_CHECK(S.Fee > 0.0); HTS_CHECK_NEAR(S.Income, 0.0, 1e-9);
	HTS_CHECK_NEAR(C.Money.Balance(), 10000.0 - S.Fee, 1e-6);
	HTS_CHECK_NEAR(C.Reputation, 0.0, 1e-9);                                // 5 - 10, never below zero
	HTS_CHECK(C.Active.Status == JobStatus::None); HTS_CHECK_EQ(C.Deliveries, 0);
	HTS_CHECK_EQ(C.Day, 2);                                                 // giving up also ends the day
	HTS_CHECK_NEAR(C.Abandon(D).Fee, 0.0, 1e-9);                            // nothing to abandon
	CareerState Elsewhere;
	Elsewhere.Place = "kathgodam_yard";
	HTS_CHECK(!Elsewhere.Accept(SampleJob(), "heavy_kraz250"));             // the job starts at another place
}

HTS_TEST(Career_LicenceFollowsReputation)
{
	const JobData D = Data();
	HTS_CHECK_EQ(LicenceFor(D.Eco(), 0.0), 1);
	HTS_CHECK_EQ(LicenceFor(D.Eco(), D.Eco().Licence2Rep - 0.1), 1);
	HTS_CHECK_EQ(LicenceFor(D.Eco(), D.Eco().Licence2Rep), 2);
	HTS_CHECK_EQ(LicenceFor(D.Eco(), D.Eco().Licence3Rep), 3);
	HTS_CHECK_EQ(LicenceFor(D.Eco(), Nan), 1);
	HTS_CHECK_EQ(LicenceFor(D.Eco(), -50.0), 1);
}

HTS_TEST(Career_SavesLoadsAndRefusesDamagedText)
{
	const JobData D = Data();
	CareerState C;
	C.TankLitres = 187.5;
	C.Day = 12; C.Seed = 777; C.DriverName = "रमेश बिष्ट"; C.Company = "company.kumaon"; C.PresetId = "hard"; C.Place = "almora_depot"; C.Deliveries = 7; C.KmDriven = 412.5; C.Reputation = 88.0;
	C.Trucks = { "heavy_kraz250", "heavy_kraz250_dump" };
	C.Money = Ledger(31000.0, 50000.0);
	C.Money.Earn(500.0, TxKind::JobPay, "x", 11);
	C.Place = "haldwani_mandi";
	HTS_REQUIRE(C.Accept(SampleJob(), "heavy_kraz250"));
	C.Active.Status = JobStatus::Driving; C.Active.ElapsedMin = 33.5; C.Active.Damage = 0.05; C.Active.FuelUsedL = 12.0; C.Active.Fines = { 500.0, 700.0 };
	CareerState Back;
	std::string Err;
	HTS_REQUIRE(CareerState::FromJson(C.ToJson(), Back, Err));
	HTS_CHECK_EQ(Back.Day, 12); HTS_CHECK_EQ(Back.Seed, uint64_t(777)); HTS_CHECK_EQ(Back.DriverName, std::string("रमेश बिष्ट")); HTS_CHECK_EQ(Back.PresetId, std::string("hard"));
	HTS_CHECK_EQ(Back.Deliveries, 7); HTS_CHECK_NEAR(Back.KmDriven, 412.5, 1e-9); HTS_CHECK_NEAR(Back.Reputation, 88.0, 1e-9);
	HTS_CHECK_EQ(Back.Trucks.size(), size_t(2));
	HTS_CHECK_NEAR(Back.TankLitres, 187.5, 1e-9);
	HTS_CHECK_NEAR(Back.Money.Balance(), C.Money.Balance(), 1e-6);
	HTS_CHECK(Back.Active.Status == JobStatus::Driving); HTS_CHECK_EQ(Back.Active.Spec.Id, SampleJob().Id); HTS_CHECK_NEAR(Back.Active.ElapsedMin, 33.5, 1e-9); HTS_CHECK_EQ(Back.Active.Fines.size(), size_t(2));
	HTS_CHECK_EQ(Back.ToJson(), C.ToJson());                                 // a stable text
	HTS_CHECK(!CareerState::FromJson("", Back, Err));
	HTS_CHECK(!CareerState::FromJson("{\"day\":\"monday\"}", Back, Err));
	HTS_CHECK(!CareerState::FromJson("{\"version\":1,\"money\":{\"balance\":\"x\"}}", Back, Err));
	// an older or newer file still reads (unknown parts are ignored, missing ones are the defaults)
	HTS_CHECK(CareerState::FromJson("{\"version\":99,\"day\":3,\"future\":true}", Back, Err));
	HTS_CHECK_EQ(Back.Day, 3);
}

HTS_TEST(Career_BuyingATruckChecksLicenceAndMoney)
{
	const JobData D = Data();
	CareerState C;
	C.Trucks = { "heavy_kraz250" };
	C.Money = Ledger(2000000.0, 50000.0);
	C.Reputation = 0.0;                                                     // licence 1
	HTS_CHECK(C.Buy(D, "heavy_kraz250_dump") == BuyResult::Ok);
	HTS_CHECK_NEAR(C.Money.Balance(), 2000000.0 - D.FindTruck("heavy_kraz250_dump")->Price, 1e-6);
	HTS_CHECK_EQ(C.Trucks.size(), size_t(2));
	HTS_CHECK_NEAR(C.Money.Total(0, 99, TxKind::Purchase), -D.FindTruck("heavy_kraz250_dump")->Price, 1e-6);
	HTS_CHECK(C.Buy(D, "heavy_kraz250_dump") == BuyResult::AlreadyOwned);
	HTS_CHECK(C.Buy(D, "heavy_kraz250") == BuyResult::AlreadyOwned);
	HTS_CHECK(C.Buy(D, "no_such_truck") == BuyResult::Unknown);
	HTS_CHECK(C.Buy(D, "heavy_kraz250_cement") == BuyResult::LicenceTooLow);   // needs licence 2
	C.Reputation = D.Eco().Licence2Rep;
	C.Money = Ledger(100000.0, 50000.0);
	HTS_CHECK(C.Buy(D, "heavy_kraz250_cement") == BuyResult::NotEnoughMoney);
	HTS_CHECK_NEAR(C.Money.Balance(), 100000.0, 1e-9); HTS_CHECK_EQ(C.Trucks.size(), size_t(2));   // refused: nothing changed
	C.Money = Ledger(D.FindTruck("heavy_kraz250_cement")->Price + 50000.0, 50000.0);           // a loan up to the debt limit still does not buy a truck on credit beyond it
	HTS_CHECK(C.Buy(D, "heavy_kraz250_cement") == BuyResult::Ok);
	HTS_CHECK(C.Money.Balance() >= 0.0);                                    // buying never puts the account below zero
	HTS_CHECK(C.OwnsTruck("heavy_kraz250_cement"));
}
