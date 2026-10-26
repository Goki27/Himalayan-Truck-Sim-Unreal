#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <set>
#include <string>

#include "Jobs/Core/HtsJobsData.h"
#include "Jobs/Core/HtsJobsFuel.h"
#include "Jobs/Core/HtsJobsPay.h"
#include "TestSupport.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsJobs;
using namespace HtsUiTest;

namespace
{
	/** The real data files, loaded as the game loads them; the test stops when one is unusable. routes.json is optional here (it is made by Debug_BuildRoutes). */
	void MustLoad(JobData& D, bool bRoutes = false)
	{
		std::string Err;
		if (!D.LoadCargo(MustReadProjectFile("Data/Jobs/cargo.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, "cargo.json: " + Err); throw HtsTest::Abort(); }
		if (!D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, "places.json: " + Err); throw HtsTest::Abort(); }
		if (!D.LoadTrucks(MustReadProjectFile("Data/Jobs/trucks.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, "trucks.json: " + Err); throw HtsTest::Abort(); }
		if (!D.LoadEconomy(MustReadProjectFile("Data/Jobs/economy.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, "economy.json: " + Err); throw HtsTest::Abort(); }
		if (bRoutes && !D.LoadRoutes(MustReadProjectFile("Data/Jobs/routes.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, "routes.json: " + Err); throw HtsTest::Abort(); }
	}

	const double Nan = std::numeric_limits<double>::quiet_NaN();
	const double Inf = std::numeric_limits<double>::infinity();
}

HTS_TEST(JobData_TheRealFilesLoadAndAreConsistent)
{
	JobData D;
	MustLoad(D);
	HTS_CHECK(D.CargoList().size() >= 18);
	HTS_CHECK(D.Places().size() >= 20);
	HTS_CHECK_EQ(D.Trucks().size(), size_t(6));
	HTS_CHECK_EQ(D.Eco().Presets.size(), size_t(3));
	HTS_CHECK_NEAR(D.Eco().ClockScale, 19.0, 1e-9);
	for (const std::string& P : D.Problems()) HTS_FAIL(P);
	for (const Cargo& C : D.CargoList()) { HTS_CHECK(!C.Name.En.empty() && !C.Name.Hi.empty()); HTS_CHECK(C.MinT > 0 && C.MaxT >= C.MinT); }
	for (const Place& P : D.Places()) { HTS_CHECK(!P.Name.En.empty() && !P.Name.Hi.empty()); HTS_CHECK(P.Lat > 28.0 && P.Lat < 31.0 && P.Lon > 77.0 && P.Lon < 81.0); }
	HTS_REQUIRE(D.FindPreset("normal") != nullptr);
	HTS_CHECK_NEAR(D.FindPreset("normal")->Pay, 1.0, 1e-9);
}

HTS_TEST(JobData_TheTrucksAgreeWithTheVehicleCatalogue)
{
	JobData D;
	MustLoad(D);
	HtsWorld::Json Catalogue;
	std::string Err;
	HTS_REQUIRE(HtsWorld::ParseJson(MustReadProjectFile("Data/Vehicles/catalogue.json"), Catalogue, Err));
	const HtsWorld::Json* List = Catalogue.Find("vehicles");
	HTS_REQUIRE(List && List->IsArray());
	for (const TruckDef& T : D.Trucks())
	{
		const HtsWorld::Json* Found = nullptr;
		for (const HtsWorld::Json& V : List->Items) if (V.StringOr("id") == T.Id) Found = &V;
		if (!Found) { HTS_FAIL("the truck " + T.Id + " is not in catalogue.json"); continue; }
		const HtsWorld::Json* Spec = Found->Find("spec");
		HTS_REQUIRE(Spec != nullptr);
		HTS_CHECK_MSG(std::fabs(Spec->NumberOr("KerbTonnes", -1) - T.KerbT) < 1e-6, T.Id + ": kerb weight differs from the catalogue");
		HTS_CHECK_MSG(std::fabs(Spec->NumberOr("MaxCargoTonnes", -1) - T.MaxT) < 1e-6, T.Id + ": cargo limit differs from the catalogue");
		HTS_CHECK_MSG(std::fabs(Spec->NumberOr("DragArea", -1) - T.Cda) < 1e-6, T.Id + ": drag area differs from the catalogue");
		HTS_CHECK_MSG(std::fabs(Spec->NumberOr("RollingResistance", -1) - T.Crr) < 1e-6, T.Id + ": rolling resistance differs from the catalogue");
		HTS_CHECK_MSG(Spec->StringOr("DisplayName") == T.Name.En, T.Id + ": name differs from the catalogue");
	}
}

HTS_TEST(JobData_BadFilesAreRefusedWithAReason)
{
	JobData D;
	std::string Err;
	HTS_CHECK(!D.LoadCargo("", Err));
	HTS_CHECK(!D.LoadCargo("{\"cargo\":[{\"id\":\"x\"}]}", Err));                     // no name, no body
	HTS_CHECK(!D.LoadCargo("{\"cargo\":[{\"id\":\"x\",\"name\":{\"en\":\"X\"},\"class\":\"bulk\",\"body\":[],\"min_t\":5,\"max_t\":2}]}", Err));   // max below min
	HTS_CHECK(!D.LoadPlaces("{\"places\":[{\"id\":\"p\",\"name\":{\"en\":\"P\"},\"lat\":999,\"lon\":0}]}", Err));   // not on Earth
	HTS_CHECK(!D.LoadTrucks("{\"trucks\":[{\"id\":\"t\",\"name\":{\"en\":\"T\"},\"body\":\"flatbed\",\"kerb_t\":-1,\"max_t\":5,\"tank_l\":100,\"bsfc\":200,\"cda\":7,\"crr\":0.01}]}", Err));
	HTS_CHECK(!D.LoadEconomy("{\"presets\":[]}", Err));
	HTS_CHECK(!D.LoadRoutes("{\"routes\":[{\"a\":\"x\",\"b\":\"x\",\"km\":5}]}", Err));   // a route from a place to itself
	HTS_CHECK(!D.LoadRoutes("{\"routes\":[{\"a\":\"x\",\"b\":\"y\",\"km\":-5}]}", Err));
	HTS_CHECK(D.CargoList().empty() && D.Routes().empty());
	// a table with a cargo that no truck can carry, and a place that wants a cargo that does not exist, is reported
	HTS_REQUIRE(D.LoadCargo("{\"cargo\":[{\"id\":\"c\",\"name\":{\"en\":\"C\",\"hi\":\"c\"},\"class\":\"nothing\",\"body\":[\"hovercraft\"],\"min_t\":1,\"max_t\":2}]}", Err));
	HTS_REQUIRE(D.LoadPlaces("{\"places\":[{\"id\":\"p\",\"name\":{\"en\":\"P\",\"hi\":\"p\"},\"lat\":29,\"lon\":79,\"size\":1,\"produces\":{\"ghost\":1},\"wants\":{}}]}", Err));
	HTS_CHECK(D.Problems().size() >= 3);
}

HTS_TEST(JobData_RoutesWorkInBothDirections)
{
	JobData D;
	std::string Err;
	HTS_REQUIRE(D.LoadRoutes(R"({"routes":[{"a":"low","b":"high","km":38.5,"climb_up_m":1660,"climb_down_m":40,"max_grade_pct":9.5}]})", Err));
	Route R;
	HTS_CHECK(D.FindRoute("low", "high", R)); HTS_CHECK_NEAR(R.ClimbUpM, 1660, 1e-9); HTS_CHECK_NEAR(R.ClimbDownM, 40, 1e-9);
	HTS_CHECK(D.FindRoute("high", "low", R)); HTS_CHECK_NEAR(R.ClimbUpM, 40, 1e-9); HTS_CHECK_NEAR(R.ClimbDownM, 1660, 1e-9); HTS_CHECK_NEAR(R.Km, 38.5, 1e-9);
	HTS_CHECK(!D.FindRoute("low", "nowhere", R));
	HTS_CHECK(!D.FindRoute("low", "low", R));
}

// ------------------------------------------------------------------------------------------------ pay

HTS_TEST(Pay_FuelFollowsPhysics)
{
	JobData D;
	MustLoad(D);
	const TruckDef& Yak = *D.FindTruck("heavy_kraz250");
	const Economy& E = D.Eco();
	const double Flat100 = FuelLitres(Yak, E, 10.0, 100.0, 0.0);
	HTS_CHECK_MSG(Flat100 > 22.0 && Flat100 < 40.0, "100 km flat with 10 t: " + std::to_string(Flat100) + " L");   // about 3.5 km per litre
	const double Hill = FuelLitres(Yak, E, 10.0, 38.0, 1660.0);
	HTS_CHECK_MSG(Hill > 30.0 && Hill < 52.0, "Haldwani to Nainital: " + std::to_string(Hill) + " L");               // a loaded truck up 1,700 m
	HTS_CHECK(FuelLitres(Yak, E, 12.0, 38.0, 1660.0) > Hill);                                                          // heavier burns more
	HTS_CHECK(FuelLitres(Yak, E, 10.0, 38.0, 2000.0) > Hill);                                                          // a bigger climb burns more
	HTS_CHECK(FuelLitres(Yak, E, 10.0, 50.0, 1660.0) > Hill);                                                          // longer burns more
	HTS_CHECK_NEAR(FuelLitres(Yak, E, 10.0, 0.0, 0.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(FuelLitres(Yak, E, -5.0, 10.0, 0.0), FuelLitres(Yak, E, 0.0, 10.0, 0.0), 1e-9);                     // a negative load counts as none
	HTS_CHECK_NEAR(FuelLitres(Yak, E, Nan, Nan, Inf), 0.0, 1e-9);                                                       // junk is nothing, not a crash or a NaN
}

HTS_TEST(Pay_DriveTimeAndDeadline)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	HTS_CHECK_NEAR(DriveMinutes(E, 50.0, 0.0), 60.0, 1e-6);                                                             // 50 km on the flat at 50 km/h
	HTS_CHECK_NEAR(DriveMinutes(E, 26.0, 26.0 * 60.0), 60.0, 1e-6);                                                     // a full climb per km: the hill speed
	HTS_CHECK(DriveMinutes(E, 38.0, 1660.0) > DriveMinutes(E, 38.0, 0.0));
	HTS_CHECK_NEAR(DriveMinutes(E, Nan, 0.0), 0.0, 1e-9);
	const Preset& Normal = *D.FindPreset("normal");
	const Preset& Hard = *D.FindPreset("hard");
	const Preset& Easy = *D.FindPreset("relaxed");
	const double Drive = DriveMinutes(E, 38.0, 1660.0);
	HTS_CHECK_NEAR(DeadlineGameMinutes(E, Normal, 20.0, 38.0, 1660.0, false), Drive * E.DeadlineSlack + 20.0 + E.DeadlineExtraMin, 1e-6);   // the drive time with the slack, the loading and the margin
	HTS_CHECK(DeadlineGameMinutes(E, Normal, 20.0, 38.0, 1660.0, true) < DeadlineGameMinutes(E, Normal, 20.0, 38.0, 1660.0, false));   // urgent: less time
	HTS_CHECK(DeadlineGameMinutes(E, Hard, 20.0, 38.0, 1660.0, false) < DeadlineGameMinutes(E, Normal, 20.0, 38.0, 1660.0, false));
	HTS_CHECK(DeadlineGameMinutes(E, Easy, 20.0, 38.0, 1660.0, false) > DeadlineGameMinutes(E, Normal, 20.0, 38.0, 1660.0, false));
	HTS_CHECK(DeadlineGameMinutes(E, Normal, 20.0, 0.0, 0.0, false) >= E.DeadlineExtraMin);                             // even a zero-length job has time to load
}

HTS_TEST(Pay_EveryJobOfEveryCargoPaysMoreThanItCostsAndTheNumbersAreSane)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	for (const Cargo& C : D.CargoList())
	{
		const TruckDef* Truck = nullptr;
		for (const TruckDef& T : D.Trucks()) for (const std::string& B : C.Body) if (T.Body == B) Truck = &T;
		if (!Truck) continue;   // the body of this cargo is not in the game yet (box, reefer, fuel tanker)
		for (const double Km : { 5.0, 38.0, 120.0, 300.0 })
			for (const double ClimbPerKm : { 0.0, 20.0, 45.0, 70.0 })
				for (const double T : { C.MinT, C.MaxT })
				{
					const double Weight = std::fmin(T, Truck->MaxT);
					const double Cost = HaulCost(*Truck, E, Weight, Km, Km * ClimbPerKm);
					const double Price = FreightPrice(*Truck, E, C, Weight, Km, Km * ClimbPerKm, false);
					HTS_CHECK_MSG(Price >= E.MinPrice, C.Id + ": below the minimum price");
					HTS_CHECK_MSG(Price >= Cost * 1.2 || Price == E.MinPrice, C.Id + ": the price does not cover the haul with a margin at " + std::to_string(Km) + " km");
					HTS_CHECK_MSG(std::fmod(Price, 10.0) == 0.0, C.Id + ": the price is not in whole tens");
					HTS_CHECK_MSG(Price < 400000.0, C.Id + ": absurd price " + std::to_string(Price));
					HTS_CHECK(FreightPrice(*Truck, E, C, Weight, Km, Km * ClimbPerKm, true) >= Price);                     // urgent never pays less
				}
	}
	// heavier and longer pay more; fragile cargo pays more than bulk of the same weight
	const Cargo& Sand = *D.FindCargo("sand");
	const Cargo& Meds = *D.FindCargo("medicine");
	const TruckDef& Yak = *D.FindTruck("heavy_kraz250");
	HTS_CHECK(FreightPrice(Yak, E, Meds, 5.0, 60.0, 600.0, false) > FreightPrice(Yak, E, Sand, 5.0, 60.0, 600.0, false));
	const Cargo& Rice = *D.FindCargo("rice_sacks");
	HTS_CHECK(FreightPrice(Yak, E, Rice, 12.0, 60.0, 600.0, false) > FreightPrice(Yak, E, Rice, 6.0, 60.0, 600.0, false));
	HTS_CHECK(FreightPrice(Yak, E, Rice, 12.0, 90.0, 900.0, false) > FreightPrice(Yak, E, Rice, 12.0, 60.0, 600.0, false));
	HTS_CHECK_NEAR(FreightPrice(Yak, E, Rice, Nan, Nan, Nan, false), E.MinPrice, 1e-9);                                        // junk: the minimum, not a crash
}

HTS_TEST(Pay_TheDriversShareAndTheDifficulty)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	const Preset& Normal = *D.FindPreset("normal");
	const Preset& Easy = *D.FindPreset("relaxed");
	HTS_CHECK_NEAR(DriverPay(E, Normal, JobKind::Own, 10000.0), 10000.0, 1e-6);
	HTS_CHECK_NEAR(DriverPay(E, Normal, JobKind::Company, 10000.0), 3000.0, 1e-6);
	HTS_CHECK(DriverPay(E, Easy, JobKind::Company, 10000.0) > DriverPay(E, Normal, JobKind::Company, 10000.0));
	// the same haul: an own truck earns more per job (and carries the cost), the company job pays a share and the company buys the fuel
	const TruckDef& Yak = *D.FindTruck("heavy_kraz250");
	const Cargo& Apples = *D.FindCargo("apples");
	const double Price = FreightPrice(Yak, E, Apples, 8.0, 38.0, 1660.0, false);
	const double Fuel = FuelLitres(Yak, E, 8.0, 38.0, 1660.0) * E.DieselRefPrice;
	const double OwnProfit = DriverPay(E, Normal, JobKind::Own, Price) - Fuel;
	const double CompanyPay = DriverPay(E, Normal, JobKind::Company, Price);
	HTS_CHECK_MSG(OwnProfit > CompanyPay, "an own truck must earn more than a company job: own " + std::to_string(OwnProfit) + " vs company " + std::to_string(CompanyPay));
	HTS_CHECK(OwnProfit > 0.0 && CompanyPay > 0.0);
}

HTS_TEST(Pay_LateFractionIsSteppedAndCapped)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	HTS_CHECK_NEAR(LateFraction(E, 0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(LateFraction(E, -30.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(LateFraction(E, 0.1), E.LatePerStep, 1e-12);          // every started step counts
	HTS_CHECK_NEAR(LateFraction(E, 10.0), E.LatePerStep, 1e-12);
	HTS_CHECK_NEAR(LateFraction(E, 10.1), 2 * E.LatePerStep, 1e-12);
	HTS_CHECK_NEAR(LateFraction(E, 100000.0), E.LateCap, 1e-12);
	HTS_CHECK_NEAR(LateFraction(E, Nan), 0.0, 1e-12);
	double Prev = 0.0;
	for (double M = 0.0; M < 300.0; M += 1.3) { const double F = LateFraction(E, M); HTS_CHECK(F >= Prev - 1e-12 && F <= E.LateCap + 1e-12); Prev = F; }   // never decreases
}

HTS_TEST(Pay_SettlementOnTimeEarlyLateDamagedAndFailed)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	const Preset& Normal = *D.FindPreset("normal");
	const Cargo& Meds = *D.FindCargo("medicine");
	const Cargo& Sand = *D.FindCargo("sand");
	DeliveryResult R;
	R.FuelUsedL = 40.0; R.FuelPricePaid = 90.0;
	R.ArrivalMin = 100.0;
	Settlement S = Settle(E, Normal, Sand, JobKind::Own, 5000.0, 120.0, R);                      // on time, not early (100 of 120 minutes used)
	HTS_CHECK_NEAR(S.Income, 5000.0, 1e-6); HTS_CHECK(!S.bEarly); HTS_CHECK_NEAR(S.FuelCost, 3600.0, 1e-6); HTS_CHECK_NEAR(S.Profit, 1400.0, 1e-6);
	R.ArrivalMin = 60.0;
	S = Settle(E, Normal, Sand, JobKind::Own, 5000.0, 120.0, R);                                 // early: more than a quarter of the time left
	HTS_CHECK(S.bEarly); HTS_CHECK_NEAR(S.EarlyBonus, 500.0, 1e-6); HTS_CHECK_NEAR(S.Income, 5500.0, 1e-6);
	R.ArrivalMin = 135.0;
	S = Settle(E, Normal, Sand, JobKind::Own, 5000.0, 120.0, R);                                 // 15 minutes late: two steps
	HTS_CHECK_NEAR(S.LateMinutes, 15.0, 1e-9); HTS_CHECK_NEAR(S.LatePenalty, 5000.0 * 2 * E.LatePerStep, 1e-6); HTS_CHECK_NEAR(S.Income, 5000.0 * (1 - 2 * E.LatePerStep), 1e-6);
	R.ArrivalMin = 100.0; R.Damage = 0.2;
	const Settlement Fragile = Settle(E, Normal, Meds, JobKind::Own, 5000.0, 120.0, R);
	const Settlement Tough = Settle(E, Normal, Sand, JobKind::Own, 5000.0, 120.0, R);
	HTS_CHECK(Fragile.DamageLoss > Tough.DamageLoss);                                             // the same dent costs more on medicines than on sand
	HTS_CHECK(Fragile.Income < 5000.0 && Fragile.Income >= 0.0);
	R.Damage = 1.0;
	HTS_CHECK(Settle(E, Normal, Meds, JobKind::Own, 5000.0, 120.0, R).Income >= 0.0);             // a destroyed load pays 0, never negative
	R.Damage = 0.0; R.Fines = { 500.0, 700.0 };
	S = Settle(E, Normal, Sand, JobKind::Own, 5000.0, 120.0, R);
	HTS_CHECK_NEAR(S.Fines, 1200.0, 1e-6); HTS_CHECK_NEAR(S.Profit, 5000.0 - 1200.0 - 3600.0, 1e-6);
	S = Settle(E, Normal, Sand, JobKind::Company, 1500.0, 120.0, R);                              // a company job: the company bought the fuel
	HTS_CHECK_NEAR(S.Profit, 1500.0 - 1200.0, 1e-6);
	R.bFailed = true;
	S = Settle(E, Normal, Sand, JobKind::Own, 5000.0, 120.0, R);
	HTS_CHECK_NEAR(S.Income, 0.0, 1e-9); HTS_CHECK_NEAR(S.Fee, AbandonFee(E, Normal, 5000.0), 1e-6); HTS_CHECK(S.Fee > 0.0);
	R.bFailed = false; R.ArrivalMin = Nan; R.Damage = Nan; R.FuelUsedL = Nan;
	S = Settle(E, Normal, Sand, JobKind::Own, Nan, 120.0, R);                                     // junk in: zeros out, no NaN anywhere
	HTS_CHECK(std::isfinite(S.Income) && std::isfinite(S.Profit) && std::isfinite(S.Fines));
}

HTS_TEST(Pay_FinesScaleWithTheDifficultyAndUnknownFinesCostNothing)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	const Preset& Normal = *D.FindPreset("normal");
	const Preset& Hard = *D.FindPreset("hard");
	const Preset& Easy = *D.FindPreset("relaxed");
	HTS_CHECK_NEAR(FineAmount(E, Normal, "speeding"), E.FineSpeeding, 1e-9);
	HTS_CHECK(FineAmount(E, Hard, "speeding") > FineAmount(E, Normal, "speeding"));
	HTS_CHECK(FineAmount(E, Easy, "speeding") < FineAmount(E, Normal, "speeding"));
	HTS_CHECK_NEAR(FineAmount(E, Normal, "overload", 2.5), 2.5 * E.FineOverloadPerTonne, 1e-9);
	HTS_CHECK_NEAR(FineAmount(E, Normal, "jaywalking"), 0.0, 1e-12);
	HTS_CHECK_NEAR(FineAmount(E, Normal, "overload", -3.0), 0.0, 1e-12);
	HTS_CHECK(TowCost(E, 10.0) > TowCost(E, 0.0));
}

// ------------------------------------------------------------------------------------------------ fuel

HTS_TEST(Fuel_TankAddBurnAndLevels)
{
	FuelTank T(300.0, 50.0);
	HTS_CHECK_NEAR(T.Fraction(), 50.0 / 300.0, 1e-12);
	HTS_CHECK_NEAR(T.Add(100.0), 100.0, 1e-9);
	HTS_CHECK_NEAR(T.Add(1000.0), 150.0, 1e-9);        // only the room
	HTS_CHECK_NEAR(T.Litres(), 300.0, 1e-9);
	HTS_CHECK_NEAR(T.Add(-5.0), 0.0, 1e-12); HTS_CHECK_NEAR(T.Add(Nan), 0.0, 1e-12); HTS_CHECK_NEAR(T.Add(Inf), 0.0, 1e-12);
	HTS_CHECK(T.GetLevel() == FuelTank::Level::Ok);
	T.Burn(250.0);                                      // 50 L = 16.7 %
	HTS_CHECK(T.GetLevel() == FuelTank::Level::Low);
	T.Burn(25.0);                                       // 25 L = 8.3 %
	HTS_CHECK(T.GetLevel() == FuelTank::Level::Critical);
	HTS_CHECK_NEAR(T.Burn(1000.0), 25.0, 1e-9);        // only what is there
	HTS_CHECK(T.IsEmpty()); HTS_CHECK(T.GetLevel() == FuelTank::Level::Empty);
	HTS_CHECK_NEAR(T.Burn(-3.0), 0.0, 1e-12);
	FuelTank Odd(-5.0, 10.0);                           // a tank with no room: nothing fits, nothing breaks
	HTS_CHECK_NEAR(Odd.Capacity(), 0.0, 1e-12); HTS_CHECK_NEAR(Odd.Litres(), 0.0, 1e-12); HTS_CHECK_NEAR(Odd.Fraction(), 0.0, 1e-12);
	FuelTank Full(100.0, 500.0);
	HTS_CHECK_NEAR(Full.Litres(), 100.0, 1e-12);       // more than the capacity is cut at the start
	HTS_CHECK_NEAR(FuelTank(300, 30).RangeKm(0.3), 100.0, 1e-9);
	HTS_CHECK_NEAR(FuelTank(300, 30).RangeKm(0.0), 0.0, 1e-12);
}

HTS_TEST(Fuel_PumpPriceIsDeterministicBoundedAndHigherUpTheHill)
{
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	const Preset& Normal = *D.FindPreset("normal");
	const Preset& Hard = *D.FindPreset("hard");
	const Preset& Easy = *D.FindPreset("relaxed");
	HTS_CHECK_NEAR(StationPrice(E, Normal, "haldwani", 430.0, 5), StationPrice(E, Normal, "haldwani", 430.0, 5), 1e-12);   // the same station and day: the same price
	std::set<long long> Distinct;
	double Lo = 1e9, Hi = 0.0;
	for (int Day = 0; Day < 400; ++Day)
	{
		const double P = StationPrice(E, Normal, "station_" + std::to_string(Day % 17), 400.0 + Day, Day);
		HTS_CHECK(P >= E.StationMinPrice && P <= E.StationMaxPrice);
		Lo = std::fmin(Lo, P); Hi = std::fmax(Hi, P);
		Distinct.insert(std::llround(P * 100.0));
	}
	HTS_CHECK_MSG(Hi - Lo > 1.0 && Hi - Lo < 12.0, "the price moves a little, not a lot: " + std::to_string(Hi - Lo));
	HTS_CHECK(Distinct.size() > 50);
	double Sum = 0.0, SumHigh = 0.0;
	for (int Day = 0; Day < 200; ++Day) { Sum += StationPrice(E, Normal, "a", 450.0, Day); SumHigh += StationPrice(E, Normal, "a", 2600.0, Day); }
	HTS_CHECK(SumHigh > Sum);                            // the pump at 2,600 m charges more than the one at 450 m
	HTS_CHECK(StationPrice(E, Hard, "a", 450.0, 3) > StationPrice(E, Normal, "a", 450.0, 3));
	HTS_CHECK(StationPrice(E, Easy, "a", 450.0, 3) < StationPrice(E, Normal, "a", 450.0, 3));
	const double Odd = StationPrice(E, Normal, "", Nan, -4);                       // nothing is known: still a price inside the limits
	HTS_CHECK(Odd >= E.StationMinPrice && Odd <= E.StationMaxPrice);
}

HTS_TEST(Fuel_RefuelIsLimitedByRoomAndByMoneyAndNeverOvercharges)
{
	FuelTank T(300.0, 100.0);
	RefuelResult R = Refuel(T, 90.0, 100000.0, -1.0);              // fill up
	HTS_CHECK_NEAR(R.Litres, 200.0, 1e-9); HTS_CHECK_NEAR(R.Cost, 18000.0, 1e-6); HTS_CHECK(R.bTankFull); HTS_CHECK(!R.bMoneyLimited);
	R = Refuel(T, 90.0, 100000.0, 50.0);                           // the tank is full already
	HTS_CHECK_NEAR(R.Litres, 0.0, 1e-12); HTS_CHECK_NEAR(R.Cost, 0.0, 1e-12); HTS_CHECK(R.bTankFull);
	FuelTank Low(300.0, 10.0);
	R = Refuel(Low, 90.0, 1000.0, -1.0);                           // Rs 1,000 buys 11.1 L
	HTS_CHECK(R.bMoneyLimited); HTS_CHECK(R.Cost <= 1000.0 + 1e-9); HTS_CHECK(R.Litres > 10.9 && R.Litres < 11.2); HTS_CHECK_NEAR(Low.Litres(), 10.0 + R.Litres, 1e-9);
	FuelTank Broke(300.0, 10.0);
	R = Refuel(Broke, 90.0, 0.0, 100.0);                           // no money: nothing, and it says so
	HTS_CHECK_NEAR(R.Litres, 0.0, 1e-12); HTS_CHECK(R.bMoneyLimited);
	R = Refuel(Broke, 90.0, -500.0, 100.0);                        // a debt buys nothing
	HTS_CHECK_NEAR(R.Litres, 0.0, 1e-12);
	R = Refuel(Broke, Nan, 5000.0, 100.0); HTS_CHECK(R.bBadPrice); HTS_CHECK_NEAR(R.Litres, 0.0, 1e-12);
	R = Refuel(Broke, 0.0, 5000.0, 100.0); HTS_CHECK(R.bBadPrice);
	R = Refuel(Broke, -90.0, 5000.0, 100.0); HTS_CHECK(R.bBadPrice);
	for (int I = 0; I < 2000; ++I)                                 // random purchases: the cost never exceeds the money, the tank never exceeds its capacity
	{
		FuelTank Tank(300.0, (I % 31) * 9.0);
		const double Money = (I * 7919 % 20000) / 3.0, Price = 70.0 + (I % 61), Want = (I % 5 == 0) ? -1.0 : (I % 250);
		const double Before = Tank.Litres();
		const RefuelResult X = Refuel(Tank, Price, Money, Want);
		HTS_CHECK(X.Cost <= Money + 1e-9); HTS_CHECK(Tank.Litres() <= 300.0 + 1e-9); HTS_CHECK_NEAR(Tank.Litres() - Before, X.Litres, 1e-9); HTS_CHECK(X.Litres >= 0.0);
	}
}

/** A tool, not a check: prints what typical jobs would pay and cost, so the producer can judge the scale (run with --filter Debug_PrintEconomy). */
HTS_TEST(Debug_PrintEconomy)
{
	if (HtsTest::Setting("print") != "economy") return;
	JobData D;
	MustLoad(D);
	const Economy& E = D.Eco();
	const Preset& Normal = *D.FindPreset("normal");
	struct Sample { const char* Name; double Km, Climb; };
	const Sample Samples[] = { { "Kathgodam - Nainital", 35.0, 1500.0 }, { "Haldwani - Almora", 90.0, 1700.0 }, { "Haldwani - Pithoragarh", 215.0, 2600.0 }, { "Rudrapur - Haldwani (plains)", 55.0, 60.0 }, { "Almora - Ranikhet", 50.0, 700.0 } };
	std::printf("%-30s %-18s %5s %7s %7s %8s %8s %8s %8s %9s\n", "route", "cargo", "t", "fuel L", "cost", "price", "own net", "company", "dl game", "dl play");
	for (const Sample& S : Samples)
		for (const char* Cid : { "vegetables", "cement_bags", "medicine" })
		{
			const Cargo& C = *D.FindCargo(Cid);
			const TruckDef& Yak = *D.FindTruck("heavy_kraz250");
			const double T = (C.MinT + C.MaxT) * 0.5;
			const double Fuel = FuelLitres(Yak, E, T, S.Km, S.Climb);
			const double Cost = HaulCost(Yak, E, T, S.Km, S.Climb);
			const double Price = FreightPrice(Yak, E, C, T, S.Km, S.Climb, false);
			const double Dl = DeadlineGameMinutes(E, Normal, C.LoadMin, S.Km, S.Climb, false);
			std::printf("%-30s %-18s %5.1f %7.1f %7.0f %8.0f %8.0f %8.0f %5.0f min %5.1f min\n", S.Name, Cid, T, Fuel, Cost, Price, DriverPay(E, Normal, JobKind::Own, Price) - Fuel * E.DieselRefPrice, DriverPay(E, Normal, JobKind::Company, Price), Dl, Dl / E.ClockScale);
		}
}

HTS_TEST(JobData_EveryPlaceHasAYardOnTheRoadOfTheMap)
{
	JobData D;
	MustLoad(D);
	std::string Err;
	if (!D.LoadYards(MustReadProjectFile("Data/Jobs/yards.json"), Err)) { HTS_FAIL("yards.json (made by Debug_BuildRoutes): " + Err); return; }
	HTS_CHECK_EQ(D.Yards().size(), D.Places().size());
	for (const Place& P : D.Places())
	{
		const Yard* Y = D.FindYard(P.Id);
		HTS_REQUIRE(Y != nullptr);
		HTS_CHECK_MSG(std::fabs(Y->X) < 8128.0 && std::fabs(Y->Y) < 8128.0, P.Id + ": the yard is outside the landscape");
		HTS_CHECK_MSG(Y->AltM > 100.0 && Y->AltM < 4500.0, P.Id + ": the yard altitude " + std::to_string(Y->AltM));
		HTS_CHECK_MSG(Y->RoadDistM < 3000.0, P.Id + ": the yard is " + std::to_string(Y->RoadDistM) + " m (real) from the place");
	}
	HTS_CHECK(D.LoadYards("{\"yards\":[{\"id\":\"p\",\"x\":0,\"y\":0,\"z\":50,\"alt_m\":500,\"road_dist_m\":10},{\"id\":\"p\",\"x\":1,\"y\":1,\"z\":50,\"alt_m\":500,\"road_dist_m\":10}]}", Err) == false);   // the same yard twice
	HTS_CHECK(!D.LoadYards("{\"yards\":[{\"id\":\"p\",\"x\":\"east\",\"y\":0,\"z\":50}]}", Err));
	HTS_CHECK(D.Yards().empty());
}

HTS_TEST(JobData_FuelStationsAreInTheTownsAndNotEverywhere)
{
	JobData D;
	MustLoad(D);
	int Pumps = 0;
	for (const Place& P : D.Places()) Pumps += P.bFuel ? 1 : 0;
	HTS_CHECK_MSG(Pumps >= 10 && Pumps < static_cast<int>(D.Places().size()), "pumps: " + std::to_string(Pumps));
	for (const char* Id : { "haldwani_mandi", "nainital_market", "almora_depot", "pithoragarh_depot", "ranikhet_stores", "bageshwar_depot" }) HTS_CHECK_MSG(D.FindPlace(Id) && D.FindPlace(Id)->bFuel, std::string("no pump at ") + Id);
	HTS_CHECK(!D.FindPlace("kainchi_dham")->bFuel);                                       // the road depot in the middle of the hills has none: fuel is far apart up there
}

HTS_TEST(JobData_StartAreasPointAtPlaces)
{
	JobData D;
	MustLoad(D);
	HTS_CHECK(D.FindPlaceForArea("haldwani") && D.FindPlaceForArea("haldwani")->Id == "haldwani_mandi");
	HTS_CHECK(D.FindPlaceForArea("nainital") && D.FindPlaceForArea("nainital")->Id == "nainital_market");
	HTS_CHECK(D.FindPlaceForArea("almora") && D.FindPlaceForArea("almora")->Id == "almora_depot");
	HTS_CHECK(D.FindPlaceForArea("") == nullptr);
	HTS_CHECK(D.FindPlaceForArea("atlantis") == nullptr);
}

HTS_TEST(JobData_PresetsCarryTheStartMoney)
{
	JobData D;
	MustLoad(D);
	HTS_CHECK(D.FindPreset("relaxed")->StartMoney > D.FindPreset("normal")->StartMoney);
	HTS_CHECK(D.FindPreset("normal")->StartMoney > D.FindPreset("hard")->StartMoney);
	HTS_CHECK_NEAR(D.FindPreset("normal")->StartMoney, 25000.0, 1e-9);     // the same as the start of the money stat in Data/World/progress_rules.json
	HTS_CHECK(D.FindPreset("hard")->StartMoney > 0.0);
	JobData Bad;
	std::string Err;
	HTS_CHECK(!Bad.LoadEconomy(R"({"presets":[{"id":"x","pay":1,"fines":1,"fuel_price":1,"deadline_slack":1,"damage":1,"start_money":-5}]})", Err));   // a negative start money is refused
}
