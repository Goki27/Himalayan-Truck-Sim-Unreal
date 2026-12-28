// The data of the cab gauge needles (Data/Vehicles/cab_gauges.json, from Docs/TRUCK_GAUGES.md): every model of the catalogue that has Gauge_* parts is covered, every needle has a known source, a real range, a
// sensible sweep, a pivot in the cab and a dial normal that points at the driver. The runtime (AHtsTruckPawn::LoadCabNeedles) skips what is wrong, so a wrong number would only show as a needle that does
// not move: this test says so before. Plain C++ (the world core's JSON reader).
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehCockpit.h"
#include "World/Core/HtsWorldJson.h"

#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

namespace
{
	std::string GaugeRepo(const char* Relative)
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == '\\') C = '/';
		const size_t I = P.rfind("/Tests/VehicleCore/");
		return I == std::string::npos ? std::string() : P.substr(0, I) + "/" + Relative;
	}
	bool ReadJson(const char* Relative, HtsWorld::Json& Out)
	{
		std::ifstream F(GaugeRepo(Relative), std::ios::binary);
		std::stringstream SS; SS << F.rdbuf();
		std::string Err;
		return HtsWorld::ParseJson(SS.str(), Out, Err);
	}
}

HTS_TEST(CabGauges_Data_Is_Complete_And_Sane)
{
	HtsWorld::Json Root, Catalogue;
	HTS_REQUIRE(ReadJson("Data/Vehicles/cab_gauges.json", Root));
	HTS_REQUIRE(ReadJson("Data/Vehicles/catalogue.json", Catalogue));
	const HtsWorld::Json* Models = Root.Find("models");
	HTS_REQUIRE(Models && Models->IsArray());
	// the folders of the drivable vehicles of the catalogue
	std::set<std::string> Folders;
	const HtsWorld::Json* Vehicles = Catalogue.Find("vehicles");
	HTS_REQUIRE(Vehicles && Vehicles->IsArray());
	for (size_t I = 0; I < Vehicles->Size(); ++I) { const HtsWorld::Json& V = Vehicles->At(I); if (V.BoolOr("drivable", false)) Folders.insert(V.StringOr("folder")); }
	HTS_CHECK(Folders.size() >= 3);
	std::set<std::string> Covered;
	int Needles = 0;
	for (size_t M = 0; M < Models->Size(); ++M)
	{
		const HtsWorld::Json& Model = Models->At(M);
		const std::string Folder = Model.StringOr("folder");
		HTS_CHECK_MSG(Folders.count(Folder) == 1, "a model that is no drivable folder of the catalogue: " + Folder);
		Covered.insert(Folder);
		const HtsWorld::Json* List = Model.Find("needles");
		HTS_REQUIRE(List && List->IsArray() && List->Size() >= 5);                      // speed, rpm, air, fuel and more
		std::set<std::string> Parts;
		bool bSpeed = false, bRpm = false;
		for (size_t N = 0; N < List->Size(); ++N)
		{
			const HtsWorld::Json& Nd = List->At(N);
			const std::string Part = Nd.StringOr("part");
			const std::string Where = Folder + "/" + Part;
			++Needles;
			HTS_CHECK_MSG(Part.rfind("Gauge_", 0) == 0 && Parts.insert(Part).second, "a part that is not a Gauge_ part or comes twice: " + Where);
			const HtsVeh::GaugeSource Src = HtsVeh::GaugeSourceFromName(Nd.StringOr("source"));
			HTS_CHECK_MSG(Src != HtsVeh::GaugeSource::None, "an unknown source: " + Where);
			bSpeed = bSpeed || Src == HtsVeh::GaugeSource::Speed;
			bRpm = bRpm || Src == HtsVeh::GaugeSource::Rpm;
			const double Min = Nd.NumberOr("min", 1e9), Max = Nd.NumberOr("max", -1e9), Sweep = Nd.NumberOr("sweep_deg", 0.0);
			HTS_CHECK_MSG(Max > Min, "an empty range: " + Where);
			HTS_CHECK_MSG(std::fabs(Sweep) >= 30.0 && std::fabs(Sweep) <= 330.0, "a sweep outside 30..330 degrees: " + Where);
			const HtsWorld::Json* Pv = Nd.Find("pivot");
			const HtsWorld::Json* Ax = Nd.Find("axis");
			HTS_REQUIRE(Pv && Ax && Pv->Size() == 3 && Ax->Size() == 3);
			const double X = Pv->NumberAt(0), Y = Pv->NumberAt(1), Z = Pv->NumberAt(2);
			HTS_CHECK_MSG(X > 0.5 && X < 4.6 && std::fabs(Y) < 1.5 && Z > 1.2 && Z < 3.0, "a pivot outside the cab: " + Where);
			const double Ex = Ax->NumberAt(0), Ey = Ax->NumberAt(1), Ez = Ax->NumberAt(2), L = std::sqrt(Ex * Ex + Ey * Ey + Ez * Ez);
			HTS_CHECK_MSG(std::fabs(L - 1.0) < 0.02, "a dial normal that is not a unit vector: " + Where);
			HTS_CHECK_MSG(Ex < -0.3 && Ez > 0.0, "a dial normal that does not point back and up at the driver: " + Where);
		}
		HTS_CHECK_MSG(bSpeed && bRpm, "no speedometer or tachometer needle: " + Folder);
	}
	HTS_CHECK(Covered == Folders);                                                      // every drivable model has its needles
	HTS_CHECK(Needles >= 20);
}

HTS_TEST(CabGauges_Heavy_Yak_Needles_Point_Where_The_Dial_Texture_Says)
{
	// Producer order 2026-10-28 ("verify the needles against the sim with a numeric test"): the rule is angle = sweep * (value - min) / (max - min) from the needle's rest pose, and the rest pose is the dial's zero
	// mark (Docs/TRUCK_GAUGES.md; rest_deg of the export report = where the needle points at rest, 0 = up, clockwise positive). The dial texture was read off the first filmed cab picture (mirror1/02.png, the
	// 3 x enlarged tachometer): zero mark at -90 degrees (9 o'clock), the "20" at +50, the last mark at +109; the numerals sit a little off their ticks, so the bands are +-6 degrees.
	// What the sim shows: idle (700 rpm) between the 0 and the 10, as filmed; 2300 rpm (the producer's number) between the 20 and the 30, at the start of the amber arc.
	auto Pointing = [](double RestDeg, double Value, double Min, double Max, double Sweep) { return RestDeg + HtsVeh::NeedleAngleDeg(Value, Min, Max, Sweep); };
	const double RpmRest = -93.0, Sweep = 208.0;
	HTS_CHECK_NEAR(Pointing(RpmRest, 0.0, 0.0, 3000.0, Sweep), -93.0, 6.0);                           // the zero mark (-90 on the texture)
	HTS_CHECK_NEAR(Pointing(RpmRest, 2000.0, 0.0, 3000.0, Sweep), 45.7, 6.0);                          // "20" (+50 on the texture)
	HTS_CHECK_NEAR(Pointing(RpmRest, 3000.0, 0.0, 3000.0, Sweep), 115.0, 8.0);                         // the last mark (+109 on the texture)
	const double Idle = Pointing(RpmRest, 700.0, 0.0, 3000.0, Sweep), At2300 = Pointing(RpmRest, 2300.0, 0.0, 3000.0, Sweep);
	HTS_CHECK_MSG(Idle > Pointing(RpmRest, 0.0, 0.0, 3000.0, Sweep) && Idle < Pointing(RpmRest, 1000.0, 0.0, 3000.0, Sweep), "idle is between 0 and 10: " + HtsTest::Show(Idle));
	HTS_CHECK_MSG(At2300 > Pointing(RpmRest, 2000.0, 0.0, 3000.0, Sweep) && At2300 < Pointing(RpmRest, 3000.0, 0.0, 3000.0, Sweep), "2300 is between 20 and 30: " + HtsTest::Show(At2300));
	HTS_CHECK_NEAR(Idle, -44.5, 1.0);                                                                  // filmed: the tip at about -43 degrees
	HTS_CHECK_NEAR(At2300, 66.5, 6.0);                                                                 // the texture's 23 is at +62.6
	// the speedometer: 0 to 120 km/h over 245.8 degrees; the scale is linear, so 60 km/h is the half
	HTS_CHECK_NEAR(HtsVeh::NeedleAngleDeg(60.0, 0.0, 120.0, 245.8), 122.9, 1e-9);
	HTS_CHECK_NEAR(HtsVeh::NeedleAngleDeg(23.0, 0.0, 120.0, 245.8), 47.1, 0.05);
	// beyond the scale the needle stops at the last mark, below zero at the zero mark; no value is not a position
	HTS_CHECK_NEAR(HtsVeh::NeedleAngleDeg(5000.0, 0.0, 3000.0, 208.0), 208.0, 1e-9);
	HTS_CHECK_NEAR(HtsVeh::NeedleAngleDeg(-50.0, 0.0, 3000.0, 208.0), 0.0, 1e-9);
	HTS_CHECK_NEAR(HtsVeh::NeedleAngleDeg(std::nan(""), 0.0, 3000.0, 208.0), 0.0, 1e-9);
}

HTS_TEST(CabGauges_Driver_Side_Setting_Matches_The_Cabs_In_The_Build)
{
	// Data/Vehicles/cab_side.json puts the cab view's eye on the driver's side. If it says "right" while the cabs are still left-hand drive, the producer sees the passenger seat of a left-hand dash (main chat's
	// condition 2026-10-28): the setting changes in the SAME commit as the right-hand cabs. The proof of a cab's side is data made from the meshes: the authored camera_eye of the catalogue and the pivots of the
	// dash gauges (cab_gauges.json) lie on the driver's side of the centre line.
	HtsWorld::Json Side, Catalogue, Gauges;
	HTS_REQUIRE(ReadJson("Data/Vehicles/cab_side.json", Side));
	HTS_REQUIRE(ReadJson("Data/Vehicles/catalogue.json", Catalogue));
	HTS_REQUIRE(ReadJson("Data/Vehicles/cab_gauges.json", Gauges));
	const std::string Name = Side.StringOr("side", "");
	HTS_REQUIRE(Name == "left" || Name == "right");
	const double Sign = Name == "right" ? 1.0 : -1.0;
	const HtsWorld::Json* Vehicles = Catalogue.Find("vehicles");
	HTS_REQUIRE(Vehicles && Vehicles->IsArray());
	int Cabs = 0;
	for (size_t I = 0; I < Vehicles->Size(); ++I)
	{
		const HtsWorld::Json& V = Vehicles->At(I);
		if (!V.BoolOr("drivable", false)) continue;
		const HtsWorld::Json* Eye = V.Find("camera_eye");
		HTS_REQUIRE(Eye && Eye->Size() == 3);
		++Cabs;
		HTS_CHECK_MSG(Eye->NumberAt(1) * Sign > 0.05, "cab_side.json says " + Name + " but the camera_eye of " + V.StringOr("folder") + " is at Y " + HtsTest::Show(Eye->NumberAt(1)) + ": change both in one commit");
	}
	HTS_CHECK(Cabs >= 3);
	const HtsWorld::Json* Models = Gauges.Find("models");
	HTS_REQUIRE(Models && Models->IsArray());
	for (size_t M = 0; M < Models->Size(); ++M)
	{
		const HtsWorld::Json& Model = Models->At(M);
		const HtsWorld::Json* List = Model.Find("needles");
		HTS_REQUIRE(List && List->IsArray());
		double Sum = 0.0;
		for (size_t N = 0; N < List->Size(); ++N) Sum += List->At(N).Find("pivot")->NumberAt(1);
		const double Mean = List->Size() ? Sum / static_cast<double>(List->Size()) : 0.0;
		HTS_CHECK_MSG(Mean * Sign > 0.0, "cab_side.json says " + Name + " but the dash gauges of " + Model.StringOr("folder") + " are on the other side (mean Y " + HtsTest::Show(Mean) + ")");
	}
}
