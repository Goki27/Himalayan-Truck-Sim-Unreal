// Fixtures (World/Core/HtsFixtures.h): the kit and the site files, the maths of a station's pieces, and the real files.
#include "HtsTest.h"

#include <cmath>
#include <fstream>
#include <sstream>

#include "World/Core/HtsFixtures.h"

using namespace HtsFixtures;

namespace
{
	std::string Slurp(const char* P) { std::ifstream F(P, std::ios::binary); std::stringstream S; S << F.rdbuf(); return S.str(); }
	const char* GoodSites = R"({"sites":[{"kind":"fuel","id":"F1","variant":"town_2","x":10,"y":20,"z":1500,"yaw":0}]})";
}

HTS_TEST(Fixtures_AStationsFrontPointsAtTheRoad)
{
	// Unreal local -Y is the kit's +y (the road side): at yaw 0 the road is to -Y, at yaw 90 to +X (Unreal rotates +X toward +Y, so -Y becomes +X)
	Site S; S.X = 100; S.Y = 200; S.Z = 1500; S.Yaw = 0;
	std::vector<KitPiece> P = { { "FS_Dispenser", 0, 12, 0, 0 } };
	auto W = Layout(S, P);
	HTS_CHECK(std::fabs(W[0].X - 100) < 1e-9 && std::fabs(W[0].Y - 188) < 1e-9);
	S.Yaw = 90; W = Layout(S, P);
	HTS_CHECK(std::fabs(W[0].X - 112) < 1e-9 && std::fabs(W[0].Y - 200) < 1e-9);
	HTS_CHECK(std::fabs(W[0].Z - 1500) < 1e-9);
}

HTS_TEST(Fixtures_PieceYawIsMirroredAndSideOffsetsFollowTheStation)
{
	Site S; S.Yaw = 30;
	auto W = Layout(S, { { "FS_Canopy_2", 5, 0, 0, 10 } });
	HTS_CHECK(std::fabs(W[0].Yaw - 20) < 1e-9);
	HTS_CHECK(std::fabs(W[0].X - 5 * std::cos(30 * 3.14159265358979 / 180)) < 1e-9);
}

HTS_TEST(Fixtures_BadFilesAreRefusedWithAReason)
{
	std::vector<Site> Out; std::string Why;
	HTS_CHECK(LoadSites(GoodSites, Out, Why) && Out.size() == 1);
	HTS_CHECK(!LoadSites("{", Out, Why) && !Why.empty());
	HTS_CHECK(!LoadSites(R"({"sites":[{"kind":"fuel","id":"F1","variant":"v","x":"a","y":1,"z":1,"yaw":0}]})", Out, Why));
	HTS_CHECK(!LoadSites(R"({"sites":[{"kind":"tree","id":"F1","variant":"v","x":1,"y":1,"z":1,"yaw":0}]})", Out, Why));
	HTS_CHECK(!LoadSites(R"({"sites":[{"kind":"fuel","id":"A","variant":"v","x":1,"y":1,"z":1,"yaw":0},{"kind":"fuel","id":"A","variant":"v","x":1,"y":1,"z":1,"yaw":0}]})", Out, Why));
	Kit K;
	HTS_CHECK(!LoadKit("{}", K, Why));
	HTS_CHECK(!LoadKit(R"({"variants":{"a":{"pieces":[{"piece":"X","x":1}]}}})", K, Why));   // no y
	HTS_CHECK(!LoadKit(R"({"variants":{"a":{"pieces":[]}}})", K, Why));
}

HTS_TEST(Fixtures_TheProjectsKitAndCorridorSitesAgree)
{
	Kit K; std::string Why;
	HTS_REQUIRE(LoadKit(Slurp("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Fuel/fuel_kit.json"), K, Why));
	HTS_CHECK(K.count("town_2") && K.count("hill_2") && K.count("highway_4"));
	std::vector<Site> Sites;
	{ const bool bOk = LoadSites(Slurp("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Map/AlmoraRanikhet/fixtures.json"), Sites, Why); HTS_CHECK_MSG(bOk, Why.c_str()); if (!bOk) return; }
	int Fuel = 0;
	for (const Site& S : Sites)
	{
		if (S.Kind != "fuel") continue;
		++Fuel;
		HTS_CHECK_MSG(K.count(S.Variant) == 1, S.Id.c_str());
		HTS_CHECK_MSG(S.GapM >= 3.0, S.Id.c_str());      // the pad stays clear of the road's verge
		HTS_CHECK_MSG(S.RoadDistM > 8.0, S.Id.c_str());
	}
	HTS_CHECK(Fuel >= 3);
}

HTS_TEST(Fixtures_InstanceRowsOfAPlazaAreReadAndBadOnesRefused)
{
	std::vector<Placed> Out; std::string Why;
	HTS_REQUIRE(LoadInstances(R"({"SM_A":[[1,2,3,90,4,-2.4,1],[5,6,7,0,1,1,1]],"SM_B":[[0,0,0,0,1,1,1]]})", Out, Why));
	HTS_REQUIRE(Out.size() == 3);
	HTS_CHECK(Out[0].Mesh == "SM_A" && Out[0].Y == 2 && Out[0].Yaw == 90 && Out[0].Sx == 4 && Out[0].Sy == -2.4 && Out[2].Mesh == "SM_B");
	HTS_CHECK(!LoadInstances("[", Out, Why) && !Why.empty());
	HTS_CHECK(!LoadInstances(R"({"SM_A":[[1,2,3,90,4,1]]})", Out, Why));          // six numbers
	HTS_CHECK(!LoadInstances(R"({"SM_A":[[1,2,3,"x",1,1,1]]})", Out, Why));
	HTS_CHECK(!LoadInstances(R"({"SM_A":5})", Out, Why));
	HTS_CHECK(Out.size() == 3);                                                    // a bad file leaves the list as it was
	// an eighth number is the slope the piece follows (degrees, nose up positive)
	HTS_REQUIRE(LoadInstances(R"({"SM_A":[[1,2,3,90,1,1,1,0.5],[1,2,3,90,1,1,1]]})", Out, Why));
	HTS_CHECK(Out[0].Pitch == 0.5 && Out[1].Pitch == 0);
	HTS_CHECK(!LoadInstances(R"({"SM_A":[[1,2,3,90,1,1,1,"x"]]})", Out, Why));
	HTS_CHECK(!LoadInstances(R"({"SM_A":[[1,2,3,90,1,1,1,0,0]]})", Out, Why));
}

HTS_TEST(Fixtures_EveryPieceOfTheCorridorPlazaIsAMeshOfTheProject)
{
	std::vector<Placed> Out; std::string Why;
	HTS_REQUIRE(LoadInstances(Slurp("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Map/AlmoraRanikhet/toll_instances.json"), Out, Why));
	HTS_CHECK(Out.size() >= 60);
	for (const Placed& P : Out) HTS_CHECK(std::ifstream("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Content/HimalayanTruckSim/Roads/Toll/" + P.Mesh + ".uasset").good());
}
