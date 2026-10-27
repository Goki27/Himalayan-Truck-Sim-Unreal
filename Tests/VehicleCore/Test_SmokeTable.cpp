// The smoke data of the catalogue vehicles (Vehicle/Core/HtsSmoke.cpp, SmokeOfVehicle): every vehicle of Data/Vehicles/catalogue.json has an entry (a vehicle added to the catalogue cannot be
// forgotten: it would smoke like the default), no entry is stale, every class is 0..4, every pipe is on the vehicle. Plain C++; the catalogue is found from the path of this source.
#include "HtsTest.h"
#include "Vehicle/Core/HtsSmoke.h"

#include <cmath>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>

using namespace HtsSmoke;

namespace
{
	std::string CatalogueText()
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == static_cast<char>(92)) C = '/';        // the backslash of a Windows path
		const size_t Cut = P.rfind("/Tests/VehicleCore/");
		const std::string Root = Cut == std::string::npos ? std::string("../..") : P.substr(0, Cut);
		std::ifstream F(Root + "/Data/Vehicles/catalogue.json", std::ios::binary);
		std::stringstream S; S << F.rdbuf();
		return S.str();
	}

	struct CatVehicle { std::string Id, Role; double L = 0.0, W = 0.0, H = 0.0; };

	std::vector<CatVehicle> Catalogue()
	{
		std::vector<CatVehicle> Out;
		const std::string T = CatalogueText();
		const std::regex IdRe("\n   \"id\": \"([a-z0-9_]+)\"");
		const std::regex RoleRe("\"role\": \"([A-Za-z]+)\"");
		const std::regex SizeRe(R"("size_m": \[\s*([0-9.]+),\s*([0-9.]+),\s*([0-9.]+)\s*\])");
		std::vector<std::pair<size_t, std::string>> Ids;
		for (auto It = std::sregex_iterator(T.begin(), T.end(), IdRe); It != std::sregex_iterator(); ++It) Ids.emplace_back(static_cast<size_t>(It->position()), (*It)[1].str());
		for (size_t I = 0; I < Ids.size(); ++I)
		{
			const size_t End = I + 1 < Ids.size() ? Ids[I + 1].first : T.size();
			const std::string Block = T.substr(Ids[I].first, End - Ids[I].first);
			CatVehicle V; V.Id = Ids[I].second;
			std::smatch M;
			if (std::regex_search(Block, M, RoleRe)) V.Role = M[1].str();
			if (std::regex_search(Block, M, SizeRe)) { V.L = std::stod(M[1].str()); V.W = std::stod(M[2].str()); V.H = std::stod(M[3].str()); }
			Out.push_back(V);
		}
		return Out;
	}
}

HTS_TEST(SmokeTable_Every_Catalogue_Vehicle_Has_An_Entry_And_No_Entry_Is_Stale)
{
	const std::vector<CatVehicle> Cat = Catalogue();
	HTS_REQUIRE(Cat.size() >= 30);                                            // the catalogue was found and read
	std::set<std::string> Ids;
	for (const CatVehicle& V : Cat) Ids.insert(V.Id);
	std::set<std::string> InTable;
	for (int I = 0; I < SmokeTableCount(); ++I)
	{
		const std::string Id = SmokeTableId(I);
		HTS_CHECK_MSG(InTable.insert(Id).second, "duplicate entry " + Id);
		HTS_CHECK_MSG(Ids.count(Id) == 1, "table entry " + Id + " is not in the catalogue");
	}
	for (const std::string& Id : Ids) HTS_CHECK_MSG(InTable.count(Id) == 1, "catalogue vehicle " + Id + " has no smoke entry");
}

HTS_TEST(SmokeTable_Classes_Layouts_And_Pipes_Are_Valid_And_On_The_Vehicle)
{
	for (const CatVehicle& V : Catalogue())
	{
		const VehicleSmoke S = SmokeOfVehicle(V.Id.c_str());
		HTS_CHECK_MSG(S.SmokeClass >= 0 && S.SmokeClass < NumClasses, V.Id + ": class");
		HTS_CHECK_MSG(V.L > 1.0 && V.W > 0.3 && V.H > 0.5, V.Id + ": the size was read");
		if (S.Where == Layout::None) { HTS_CHECK_MSG(S.SmokeClass == 0, V.Id + ": nothing to draw means a clean engine"); continue; }
		HTS_CHECK_MSG(S.DiameterM >= 0.02 && S.DiameterM <= 0.2, V.Id + ": pipe diameter");
		double P[3];
		PipePosition(S, V.L, V.W, V.H, P);
		HTS_CHECK_MSG(std::fabs(P[0]) <= V.L, V.Id + ": the pipe is within the length");
		HTS_CHECK_MSG(P[1] > 0.0 && P[1] <= 0.5 * V.W + 0.3, V.Id + ": the pipe is on the right side, within the width");
		HTS_CHECK_MSG(P[2] >= 0.2 && P[2] <= V.H + (S.bDrawPipe ? 0.8 : 0.0), V.Id + ": the pipe is within the height (a drawn stack stands up to 0.8 m above the body)");
		if (S.Where == Layout::Stack) HTS_CHECK_MSG(P[2] >= 2.5, V.Id + ": a stack is high");
		else HTS_CHECK_MSG(P[2] <= 1.2, V.Id + ": a side or rear pipe is low");
		if (V.Role == "TrafficBus" || V.Role == "TrafficTruck" || V.Role == "PlayerTruck" || V.Role == "Tractor") HTS_CHECK_MSG(S.DiameterM >= 0.05, V.Id + ": a heavy vehicle's pipe");
		if (V.Role == "TrafficCar") HTS_CHECK_MSG(S.SmokeClass <= 1, V.Id + ": cars are modern");
	}
}

HTS_TEST(SmokeTable_The_Player_Trucks_Are_Class_2_With_The_Pipes_Of_The_Rig_Reports)
{
	for (const char* Id : { "heavy_yak", "heavy_yak_dump", "heavy_yak_tanker", "heavy_yak_cement", "heavy_yak_mixer", "heavy_markhor" })
	{
		const VehicleSmoke S = SmokeOfVehicle(Id);
		HTS_CHECK_MSG(S.SmokeClass == 2, std::string(Id) + ": the Yak and the Markhor are standard (BS-III, serviced)");
		HTS_CHECK(S.Where == Layout::SideBack && S.bHasPos);
	}
	const VehicleSmoke Y = SmokeOfVehicle("heavy_yak");
	HTS_CHECK_NEAR(Y.X, 1.6, 1e-9); HTS_CHECK_NEAR(Y.Y, 1.1, 1e-9); HTS_CHECK_NEAR(Y.Z, 0.9, 1e-9);        // Loc_Exhaust (1.1, 0.9, 1.6) of the Unity rig: x right, y up, z forward
	const VehicleSmoke M = SmokeOfVehicle("artic_monal");
	HTS_CHECK(M.Where == Layout::Stack);
	HTS_CHECK_NEAR(M.Z, 3.5, 1e-9);
	HTS_CHECK_NEAR(SmokeOfVehicle("heavy_markhor").X, 0.823, 1e-9);
}

HTS_TEST(SmokeTable_Unknown_Id_And_Null_Get_The_Default_And_Directions_Are_Unit_Vectors)
{
	for (const char* Id : { "no_such_vehicle", "", "HEAVY_YAK" })
	{
		const VehicleSmoke S = SmokeOfVehicle(Id);
		HTS_CHECK(S.SmokeClass == 2 && S.Where == Layout::RearLow);
	}
	HTS_CHECK(SmokeOfVehicle(nullptr).SmokeClass == 2);
	for (Layout L : { Layout::None, Layout::Stack, Layout::SideBack, Layout::RearLow })
	{
		double D[3];
		PipeDirection(L, D);
		HTS_CHECK_NEAR(std::sqrt(D[0] * D[0] + D[1] * D[1] + D[2] * D[2]), 1.0, 1e-9);
	}
	double P[3];
	PipePosition(SmokeOfVehicle("nothing"), std::nan(""), -4.0, 1e9, P);                               // a nonsense size
	for (int I = 0; I < 3; ++I) HTS_CHECK(std::isfinite(P[I]));
}

HTS_TEST(SmokeTable_The_Tahr_Has_A_Visible_Stack_Behind_The_Cab_Above_The_Tarp)
{
	// QA 2026-10-28: the side pipe under the bed hid the first metres of the plume, so it looked as if it came from the air; the Tahr (a modern 6x4) gets a vertical stack behind the cab, drawn
	const VehicleSmoke T = SmokeOfVehicle("heavy_tahr");
	HTS_CHECK(T.Where == Layout::Stack && T.bHasPos && T.bDrawPipe);
	HTS_CHECK(T.Z >= 3.4 && T.Z <= 4.2);                                  // above the tarp (about 3.3 m), below the legal 4 m of an Indian truck... plus a hand
	HTS_CHECK(T.Y > 0.8 && T.Y < 1.3 && T.X > 1.0 && T.X < 2.6);           // right side, behind the cab
	HTS_CHECK(!SmokeOfVehicle("heavy_yak").bDrawPipe);                    // the Army lorry keeps its low side pipe
}
