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
			HTS_CHECK_MSG(X > 0.5 && X < 4.0 && std::fabs(Y) < 1.5 && Z > 1.2 && Z < 3.0, "a pivot outside the cab: " + Where);
			const double Ex = Ax->NumberAt(0), Ey = Ax->NumberAt(1), Ez = Ax->NumberAt(2), L = std::sqrt(Ex * Ex + Ey * Ey + Ez * Ez);
			HTS_CHECK_MSG(std::fabs(L - 1.0) < 0.02, "a dial normal that is not a unit vector: " + Where);
			HTS_CHECK_MSG(Ex < -0.3 && Ez > 0.0, "a dial normal that does not point back and up at the driver: " + Where);
		}
		HTS_CHECK_MSG(bSpeed && bRpm, "no speedometer or tachometer needle: " + Folder);
	}
	HTS_CHECK(Covered == Folders);                                                      // every drivable model has its needles
	HTS_CHECK(Needles >= 20);
}
