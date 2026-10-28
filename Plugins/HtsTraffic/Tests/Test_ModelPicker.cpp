#include "HtsTest.h"

#include "HtsModelPicker.h"

#include <cmath>
#include <map>

using namespace Hts;
using HtsTest::Show;

// Which catalogue model a simulated vehicle wears: the catalogue (Data/Vehicles/catalogue.json) gives every traffic model a role and a
// spawn weight; the core decides the category, the picker draws a model of that category by weight, stable for the vehicle's whole life.

namespace
{
	CatalogueModel M(const char* Id, const char* Role, const char* TrafficRole, double Weight) { return CatalogueModel{ Id, Role, TrafficRole, Weight }; }

	/** The traffic entries of the real catalogue as of 2026-10-26 (id, role, traffic_role, traffic_weight). */
	std::vector<CatalogueModel> RealCatalogue()
	{
		return {
			M("traffic_autorickshaw_a", "ThreeWheeler", "auto_rickshaw", 3.5), M("traffic_bike_sport_a", "TwoWheeler", "two_wheeler", 0.0),
			M("traffic_bus_city_a", "TrafficBus", "bus", 2.5), M("traffic_bus_hill_a", "TrafficBus", "bus", 3.0),
			M("traffic_car_hatch_a", "TrafficCar", "car", 3.0), M("traffic_car_hatch_b", "TrafficCar", "car", 3.0), M("traffic_car_hatch_c", "TrafficCar", "car", 3.0),
			M("traffic_car_mpv_a", "TrafficCar", "mpv", 1.5), M("traffic_car_mpv_b", "TrafficCar", "mpv", 0.7),
			M("traffic_car_suv_a", "TrafficCar", "suv", 1.5), M("traffic_car_suv_b", "TrafficCar", "suv", 2.0), M("traffic_car_suv_c", "TrafficCar", "suv", 2.5),
			M("traffic_roller_road_a", "TrafficTruck", "roller", 0.1), M("traffic_truck_army_a", "TrafficTruck", "truck", 0.8),
			M("traffic_truck_goods_a", "TrafficTruck", "truck", 2.0), M("traffic_truck_goods_b", "TrafficTruck", "truck", 1.5),
			M("traffic_truck_lorry_box_a", "TrafficTruck", "truck", 2.0), M("traffic_truck_lorry_open_a", "TrafficTruck", "truck", 3.0),
			M("traffic_truck_medium_a", "TrafficTruck", "truck", 1.5), M("traffic_truck_tempo_a", "TrafficTruck", "tempo", 3.0),
			M("traffic_van_ambulance_a", "TrafficVan", "van", 0.3), M("traffic_van_cargo_a", "TrafficVan", "tempo", 2.0),
			M("traffic_van_mini_a", "TrafficVan", "van", 2.5), M("traffic_van_panel_a", "TrafficVan", "van", 0.6), M("traffic_van_panel_b", "TrafficVan", "van", 0.4),
			M("traffic_van_panel_c", "TrafficVan", "minibus", 1.0), M("traffic_van_traveller_a", "TrafficVan", "minibus", 2.0) };
	}
}

HTS_TEST(Models_AnEmptyCatalogueGivesNothing)
{
	ModelPicker P;
	P.Build({});
	for (int C = 0; C <= static_cast<int>(VehicleCategory::Van); ++C)
	{
		HTS_CHECK(P.Pick(static_cast<VehicleCategory>(C), 7) == nullptr);
		HTS_CHECK(!P.Has(static_cast<VehicleCategory>(C)));
	}
	ModelPicker Unbuilt;
	HTS_CHECK(Unbuilt.Pick(VehicleCategory::Hatchback, 1) == nullptr);
}

HTS_TEST(Models_OneModelIsAlwaysTheOne)
{
	ModelPicker P;
	P.Build({ M("traffic_car_hatch_a", "TrafficCar", "car", 3.0) });
	for (int Id = -5; Id < 200; ++Id)
	{
		const CatalogueModel* C = P.Pick(VehicleCategory::Hatchback, Id);
		HTS_REQUIRE(C != nullptr);
		HTS_CHECK_EQ(C->Id, std::string("traffic_car_hatch_a"));
	}
	HTS_CHECK(P.Pick(VehicleCategory::Truck, 3) == nullptr); // nothing for another category
}

HTS_TEST(Models_AZeroOrBrokenWeightIsNeverPicked)
{
	// the sport bike has weight 0 on purpose (maker names in its textures): it must never be shown
	ModelPicker P;
	P.Build({ M("bike_zero", "TwoWheeler", "two_wheeler", 0.0), M("bike_neg", "TwoWheeler", "two_wheeler", -2.0), M("bike_nan", "TwoWheeler", "two_wheeler", NoValue),
		M("bike_inf", "TwoWheeler", "two_wheeler", std::numeric_limits<double>::infinity()) });
	HTS_CHECK(!P.Has(VehicleCategory::Motorbike));
	for (int Id = 0; Id < 500; ++Id) HTS_CHECK(P.Pick(VehicleCategory::Motorbike, Id) == nullptr);
	P.Build({ M("bike_zero", "TwoWheeler", "two_wheeler", 0.0), M("bike_ok", "TwoWheeler", "two_wheeler", 1.0) });
	for (int Id = 0; Id < 500; ++Id) HTS_CHECK_EQ(P.Pick(VehicleCategory::Scooter, Id)->Id, std::string("bike_ok"));
}

HTS_TEST(Models_TheMixFollowsTheWeightsAndIsStablePerVehicle)
{
	ModelPicker P;
	P.Build({ M("a", "TrafficCar", "car", 3.0), M("b", "TrafficCar", "car", 1.0), M("c", "TrafficCar", "car", 2.0), M("d", "TrafficCar", "car", 0.5),
		M("e", "TrafficCar", "car", 0.5), M("f", "TrafficCar", "car", 3.0) }); // six models, total 10
	std::map<std::string, int> Count;
	const int N = 20000;
	for (int Id = 1; Id <= N; ++Id) ++Count[P.Pick(VehicleCategory::Hatchback, Id)->Id];
	const std::map<std::string, double> Want{ { "a", 0.3 }, { "b", 0.1 }, { "c", 0.2 }, { "d", 0.05 }, { "e", 0.05 }, { "f", 0.3 } };
	for (const auto& W : Want)
		HTS_CHECK_MSG(std::fabs(Count[W.first] / static_cast<double>(N) - W.second) < 0.015, W.first + ": " + Show(Count[W.first] / static_cast<double>(N)) + " of the vehicles, weight share " + Show(W.second));
	// stable: one vehicle keeps its model, whatever else is asked in between
	for (int Id = 1; Id <= 300; ++Id)
	{
		const std::string First = P.Pick(VehicleCategory::Hatchback, Id)->Id;
		P.Pick(VehicleCategory::Hatchback, Id + 12345);
		HTS_CHECK_EQ(P.Pick(VehicleCategory::Hatchback, Id)->Id, First);
	}
	// consecutive ids are not one long run of one model (the old pick was id % count)
	int Changes = 0;
	for (int Id = 1; Id < 200; ++Id) Changes += P.Pick(VehicleCategory::Hatchback, Id)->Id != P.Pick(VehicleCategory::Hatchback, Id + 1)->Id ? 1 : 0;
	HTS_CHECK(Changes > 80);
}

HTS_TEST(Models_AHatchbackNeverShowsAPeopleCarrierBodyAndTheOtherWayRound)
{
	ModelPicker P;
	P.Build({ M("hatch_a", "TrafficCar", "car", 3.0), M("hatch_b", "TrafficCar", "car", 3.0), M("mpv_a", "TrafficCar", "mpv", 1.5), M("mpv_b", "TrafficCar", "mpv", 0.7) });
	for (int Id = 0; Id < 500; ++Id)
	{
		HTS_CHECK(std::string(P.Pick(VehicleCategory::Hatchback, Id)->Id).rfind("hatch", 0) == 0);
		HTS_CHECK(std::string(P.Pick(VehicleCategory::Mpv, Id)->Id).rfind("mpv", 0) == 0);
	}
}

HTS_TEST(Models_RolesMapToTheCoresCategories)
{
	std::vector<VehicleCategory> C;
	HTS_CHECK(CategoriesOf(M("x", "TrafficCar", "car", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Hatchback }));          // a 3.5 m hatchback is never drawn as a 5 m people carrier
	HTS_CHECK(CategoriesOf(M("x", "TrafficCar", "mpv", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Mpv }));
	HTS_CHECK(CategoriesOf(M("x", "TrafficCar", "suv", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Suv, VehicleCategory::Pickup }));
	HTS_CHECK(CategoriesOf(M("x", "TrafficTruck", "truck", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Truck, VehicleCategory::Tanker }));
	HTS_CHECK(CategoriesOf(M("x", "TrafficTruck", "tempo", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::MiniTruck, VehicleCategory::Pickup }));
	HTS_CHECK(CategoriesOf(M("x", "TrafficVan", "minibus", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Van }));
	HTS_CHECK(CategoriesOf(M("x", "TrafficBus", "bus", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Bus }));
	HTS_CHECK(CategoriesOf(M("x", "ThreeWheeler", "auto_rickshaw", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::ThreeWheeler }));
	HTS_CHECK(CategoriesOf(M("x", "TwoWheeler", "two_wheeler", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Motorbike, VehicleCategory::Scooter }));
	// a road roller says so in its traffic role (the core's road roller is a Tractor and must never drive as a truck); the catalogue's own role
	// "Tractor" is an articulated tractor unit, a truck
	HTS_CHECK(CategoriesOf(M("x", "TrafficTruck", "roller", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Tractor }));
	HTS_CHECK(CategoriesOf(M("x", "TrafficTruck", "tractor", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Tractor }));
	HTS_CHECK(CategoriesOf(M("x", "Tractor", "truck", 1.0), C) && C == std::vector<VehicleCategory>({ VehicleCategory::Truck, VehicleCategory::Tanker }));
	HTS_CHECK(!CategoriesOf(M("x", "PlayerTruck", "", 1.0), C));       // the player's trucks are no traffic
	HTS_CHECK(!CategoriesOf(M("x", "TrafficCar", "hovercraft", 1.0), C)); // an unknown role is skipped, not guessed
}

HTS_TEST(Models_TheRealCatalogueDressesEveryCategoryButTheTwoWheelers)
{
	ModelPicker P;
	P.Build(RealCatalogue());
	for (const VehicleCategory C : { VehicleCategory::Hatchback, VehicleCategory::Suv, VehicleCategory::Pickup, VehicleCategory::MiniTruck, VehicleCategory::Bus,
			 VehicleCategory::Truck, VehicleCategory::Tanker, VehicleCategory::Tractor, VehicleCategory::ThreeWheeler, VehicleCategory::Mpv, VehicleCategory::Van })
		HTS_CHECK_MSG(P.Has(C), "no model for category " + Show(static_cast<int>(C)));
	HTS_CHECK(!P.Has(VehicleCategory::Motorbike) && !P.Has(VehicleCategory::Scooter)); // the only bike has weight 0
	// (the roller as the catalogue should mark it: traffic_role "roller"; on 2026-10-26 it still said "truck", see Models_ARollerMarkedAsATruck...)
	// every one of the 12 truck-like and van models with a weight is drawn at least once in 3,000 vehicles, the roller only as a tractor
	std::map<std::string, int> Seen;
	for (int Id = 1; Id <= 3000; ++Id)
		for (const VehicleCategory C : { VehicleCategory::Truck, VehicleCategory::MiniTruck, VehicleCategory::Van, VehicleCategory::Bus })
			++Seen[P.Pick(C, Id)->Id];
	HTS_CHECK(Seen.count("traffic_roller_road_a") == 0);
	HTS_CHECK_EQ(P.Pick(VehicleCategory::Tractor, 5)->Id, std::string("traffic_roller_road_a"));
	int Distinct = 0;
	for (const auto& S : Seen) Distinct += S.second > 0 ? 1 : 0;
	HTS_CHECK_MSG(Distinct >= 12, Show(Distinct) + " distinct truck, tempo, van and bus models drawn");
}

HTS_TEST(Models_ARollerMarkedAsATruckIsLeftOutOfTheTrucks)
{
	// the catalogue of 2026-10-26 marks the road roller traffic_role "truck": drawn as a truck it would drive at truck speed. A model whose
	// name is a road roller but whose role says truck is a data fault the picker cannot see; this pins what happens until the catalogue says
	// "roller": the roller stays a rare truck (weight 0.1 of about 16), and the core's road roller (a Tractor) has no model.
	ModelPicker P;
	P.Build({ M("traffic_roller_road_a", "TrafficTruck", "truck", 0.1), M("traffic_truck_goods_a", "TrafficTruck", "truck", 2.0) });
	HTS_CHECK(!P.Has(VehicleCategory::Tractor));
	int Rollers = 0;
	for (int Id = 1; Id <= 10000; ++Id) Rollers += P.Pick(VehicleCategory::Truck, Id)->Id == "traffic_roller_road_a" ? 1 : 0;
	HTS_CHECK_MSG(Rollers > 200 && Rollers < 800, Show(Rollers) + " of 10,000 trucks would be rollers"); // 0.1 / 2.1 = 4.8 %
}
