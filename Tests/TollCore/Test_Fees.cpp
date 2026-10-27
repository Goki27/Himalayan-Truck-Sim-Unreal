#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "TestSupport.h"
#include "TollTestKit.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsToll;

namespace
{
	const double Inf = std::numeric_limits<double>::infinity();
	const double NaN = std::numeric_limits<double>::quiet_NaN();
}

HTS_TEST(fees_class_by_axles_and_weight)
{
	HTS_CHECK(Classify({ 2, 1.6, false }) == VehicleClass::Car);
	HTS_CHECK(Classify({ 2, 3.5, false }) == VehicleClass::Car);
	HTS_CHECK(Classify({ 2, 3.6, false }) == VehicleClass::Lcv);        // a heavy private van is not a car
	HTS_CHECK(Classify({ 2, 6.0, true }) == VehicleClass::Lcv);         // light commercial, mini bus
	HTS_CHECK(Classify({ 2, 7.5, true }) == VehicleClass::Lcv);
	HTS_CHECK(Classify({ 2, 7.6, true }) == VehicleClass::Truck2);
	HTS_CHECK(Classify({ 2, 16.0, true }) == VehicleClass::Truck2);     // bus or truck of two axles
	HTS_CHECK(Classify({ 3, 24.0, true }) == VehicleClass::Truck3);     // a 6x4 tipper: the player's heavy trucks
	HTS_CHECK(Classify({ 3, 2.0, false }) == VehicleClass::Truck3);     // axles decide from three on
	HTS_CHECK(Classify({ 4, 30.0, true }) == VehicleClass::Multi);
	HTS_CHECK(Classify({ 5, 40.0, true }) == VehicleClass::Multi);      // a tractor with a semi trailer
	HTS_CHECK(Classify({ 6, 49.0, true }) == VehicleClass::Multi);
	HTS_CHECK(Classify({ 7, 60.0, true }) == VehicleClass::Oversize);
	HTS_CHECK(Classify({ 12, 90.0, true }) == VehicleClass::Oversize);
}

HTS_TEST(fees_class_hostile_values)
{
	HTS_CHECK(Classify({ 0, 5.0, true }) == VehicleClass::Lcv);         // fewer than two axles count as two
	HTS_CHECK(Classify({ -4, 5.0, true }) == VehicleClass::Lcv);
	HTS_CHECK(Classify({ 2, NaN, false }) == VehicleClass::Truck2);     // an unknown weight is never a cheap class
	HTS_CHECK(Classify({ 2, -3.0, false }) == VehicleClass::Truck2);
	HTS_CHECK(Classify({ 2, Inf, true }) == VehicleClass::Truck2);
	HTS_CHECK(Classify({ 3, NaN, false }) == VehicleClass::Truck3);
	HTS_CHECK(Classify({ 1000000, 1.0, true }) == VehicleClass::Oversize);
	VehicleClass C = VehicleClass::Car;
	HTS_CHECK(ParseClass("truck3", C) && C == VehicleClass::Truck3);
	HTS_CHECK(!ParseClass("Truck3", C) && !ParseClass("", C));
	for (int I = 0; I < static_cast<int>(VehicleClass::Count); ++I) { VehicleClass Back; HTS_CHECK(ParseClass(ClassName(static_cast<VehicleClass>(I)), Back) && Back == static_cast<VehicleClass>(I)); }
	HTS_CHECK(std::string(ClassName(static_cast<VehicleClass>(99))) == "car");
}

HTS_TEST(fees_single_fee_table)
{
	const FeeTable T;
	HTS_CHECK(SingleFee(T, 90, VehicleClass::Car) == 90);
	HTS_CHECK(SingleFee(T, 90, VehicleClass::Lcv) == 145);              // 145.8 -> nearest 5
	HTS_CHECK(SingleFee(T, 90, VehicleClass::Truck2) == 305);           // 304.2
	HTS_CHECK(SingleFee(T, 90, VehicleClass::Truck3) == 330);           // 332.1
	HTS_CHECK(SingleFee(T, 90, VehicleClass::Multi) == 480);            // 477.9
	HTS_CHECK(SingleFee(T, 90, VehicleClass::Oversize) == 580);         // 581.4
	HTS_CHECK(SingleFee(T, 100, VehicleClass::Truck2) == 340);          // a notified plaza has 345 for car 100: within one step
	HTS_CHECK(SingleFee(T, 50, VehicleClass::Truck3) == 185);           // 184.5 rounds up
	for (int I = 1; I < static_cast<int>(VehicleClass::Count); ++I)     // a heavier class never pays less, at any car fee
		for (double Car = 5.0; Car <= 400.0; Car += 5.0)
			HTS_CHECK(SingleFee(T, Car, static_cast<VehicleClass>(I)) >= SingleFee(T, Car, static_cast<VehicleClass>(I - 1)));
	for (double Car = 5.0; Car <= 400.0; Car += 5.0) HTS_CHECK(std::fmod(SingleFee(T, Car, VehicleClass::Truck3), 5.0) == 0.0);
}

HTS_TEST(fees_hostile_inputs_give_no_fee)
{
	const FeeTable T;
	HTS_CHECK(SingleFee(T, NaN, VehicleClass::Car) == 0.0);
	HTS_CHECK(SingleFee(T, Inf, VehicleClass::Car) == 0.0);
	HTS_CHECK(SingleFee(T, -90, VehicleClass::Car) == 0.0);
	HTS_CHECK(SingleFee(T, 0, VehicleClass::Car) == 0.0);
	HTS_CHECK(SingleFee(T, 1e9, VehicleClass::Truck3) == 0.0);          // a car fee above the maximum is a mistake in a data file
	HTS_CHECK(SingleFee(T, 1, VehicleClass::Car) == 5.0);               // never below one step
	HTS_CHECK(SingleFee(T, 90, static_cast<VehicleClass>(-3)) == SingleFee(T, 90, VehicleClass::Oversize));   // an unknown class pays as the heaviest
	HTS_CHECK(CrossingFee(T, NaN, VehicleClass::Car, -1) == 0.0);
}

HTS_TEST(fees_return_crossing_within_24_hours_pays_half)
{
	const FeeTable T;
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Truck3, -1) == 330);     // never paid here
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Truck3, 2.0) == 165);
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Truck3, 24.0) == 165);   // the boundary counts
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Truck3, 24.01) == 330);
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Truck3, 0.0) == 165);
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Truck3, NaN) == 330);
	HTS_CHECK(CrossingFee(T, 90, VehicleClass::Car, 1.0) == 45);
	HTS_CHECK(CrossingFee(T, 5, VehicleClass::Car, 1.0) == 5);          // never below one step: a return crossing is not free
	FeeTable Z; Z.ReturnFactor = 0.0;
	HTS_CHECK(CrossingFee(Z, 90, VehicleClass::Car, 1.0) == 5);
}

HTS_TEST(fees_file_parses_and_matches_the_defaults)
{
	HtsWorld::Json J; std::string E;
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Toll/fees.json"), J, E));
	FeeTable T;
	HTS_CHECK_MSG(ParseFeeTable(J, T, E), E);
	const FeeTable D;
	for (int I = 0; I < static_cast<int>(VehicleClass::Count); ++I) HTS_CHECK(T.Mult[I] == D.Mult[I]);     // the shipped data and the compiled defaults say the same
	HTS_CHECK(T.RoundToRs == D.RoundToRs && T.ReturnFactor == D.ReturnFactor && T.ReturnHours == D.ReturnHours);
	// the multipliers are the ratios of the notified base rates per km, to two places
	const double Base[6] = { 0.65, 1.05, 2.20, 2.40, 3.45, 4.20 };
	for (int I = 0; I < 6; ++I) HTS_CHECK_MSG(std::fabs(T.Mult[I] - Base[I] / 0.65) < 0.006, std::to_string(I));
}

HTS_TEST(fees_file_refusals)
{
	auto Parse = [](const std::string& Text, std::string& Err)
	{
		HtsWorld::Json J; FeeTable T; std::string E;
		if (!HtsWorld::ParseJson(Text, J, E)) { Err = "syntax"; return false; }
		return ParseFeeTable(J, T, Err);
	};
	std::string E;
	const std::string Good = R"({"multipliers":{"car":1,"lcv":1.6,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})";
	HTS_CHECK(Parse(Good, E));
	HTS_CHECK(!Parse("[]", E) && E.find("object") != std::string::npos);
	HTS_CHECK(!Parse("{}", E) && E.find("multipliers") != std::string::npos);
	HTS_CHECK(!Parse(R"({"multipliers":{"car":1,"lcv":1.6,"truck2":3.4,"truck3":3.7,"multi":5.3}})", E) && E.find("oversize") != std::string::npos);
	HTS_CHECK(!Parse(R"({"multipliers":{"car":2,"lcv":2.6,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E) && E.find("car multiplier") != std::string::npos);
	HTS_CHECK(!Parse(R"({"multipliers":{"car":1,"lcv":1.6,"truck2":1.2,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E) && E.find("never pays less") != std::string::npos);
	HTS_CHECK(!Parse(R"({"multipliers":{"car":1,"lcv":0.5,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E));
	HTS_CHECK(!Parse(R"({"multipliers":{"car":1,"lcv":"x","truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E));
	HTS_CHECK(!Parse(R"({"multipliers":{"car":1,"lcv":1.6,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":99999}})", E));
	HTS_CHECK(!Parse(R"({"round_to_rs":0,"multipliers":{"car":1,"lcv":1.6,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E) && E.find("round_to_rs") != std::string::npos);
	HTS_CHECK(!Parse(R"({"return_factor":1.5,"multipliers":{"car":1,"lcv":1.6,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E) && E.find("return_factor") != std::string::npos);
	HTS_CHECK(!Parse(R"({"return_hours":-1,"multipliers":{"car":1,"lcv":1.6,"truck2":3.4,"truck3":3.7,"multi":5.3,"oversize":6.5}})", E));
	HTS_CHECK(!Parse("{\"multipliers\": {", E) && E == "syntax");
}
