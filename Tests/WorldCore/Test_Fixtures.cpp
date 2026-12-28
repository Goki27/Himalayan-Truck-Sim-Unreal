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

HTS_TEST(Fixtures_AStationOverADropStandsOnAStonePlatform)
{
	std::vector<Site> Sites; std::string Why;
	HTS_REQUIRE(LoadSites(R"({"sites":[{"kind":"fuel","id":"F1","variant":"v","x":100,"y":200,"z":50,"yaw":30,"fill_m":1.2,"pad_m":[24,24]}]})", Sites, Why));
	const std::vector<Placed> W = Platform(Sites[0]);
	HTS_REQUIRE(W.size() == 32);                                              // 3 m wall pieces, eight to each side
	const double Rad = 30.0 * 3.14159265358979323846 / 180.0;
	for (const Placed& P : W)
	{
		HTS_CHECK(P.Mesh == "SM_HTS_Rd_BreastWall_L3_H1p5");
		const double Dx = P.X - 100.0, Dy = P.Y - 200.0, Lx = Dx * std::cos(Rad) + Dy * std::sin(Rad), Ly = -Dx * std::sin(Rad) + Dy * std::cos(Rad);
		HTS_CHECK(std::fabs(std::max(std::fabs(Lx), std::fabs(Ly)) - 12.0) < 1e-6);          // on the pad's edge
		HTS_CHECK(std::fabs(P.Z + P.Sz * 1.5 - (50.0 - 0.02)) < 1e-6 && P.Z < 50.0 - 1.2);       // top under the slab, foot below the ground
		const double Yaw = P.Yaw * 3.14159265358979323846 / 180.0, Ox = -std::sin(Yaw), Oy = std::cos(Yaw);
		HTS_CHECK(Ox * Dx + Oy * Dy > 0.0);                                       // the piece's +y looks outwards: its body is under the pad
	}
	Site S = Sites[0];
	S.FillM = 0.05; HTS_CHECK(Platform(S).empty());                              // level ground: no wall
	S.FillM = std::nan(""); HTS_CHECK(Platform(S).empty());
	S.FillM = 1.0; S.PadX = 1e9; HTS_CHECK(Platform(S).empty());
	S.PadX = 0.0; HTS_CHECK(Platform(S).empty());
	HTS_REQUIRE(LoadSites(R"({"sites":[{"kind":"fuel","id":"F1","variant":"v","x":1,"y":1,"z":1,"yaw":0,"fill_m":-3,"pad_m":"x"}]})", Sites, Why));
	HTS_CHECK(Platform(Sites[0]).empty());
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

HTS_TEST(Fixtures_AStationHasADrivewayFromTheRoadAndClearGround)
{
	std::vector<Site> Sites; std::string Why;
	// road along x at y = -20 (the pad's front, y = -12, faces it); rows are road end x y z, pad end x y z
	HTS_REQUIRE(LoadSites(R"({"sites":[{"kind":"fuel","id":"F1","variant":"v","x":0,"y":0,"z":50,"yaw":0,"fill_m":0.5,"pad_m":[24,24],
		"drive":[[-12,-20,49.8,-12,-12,50],[0,-20,50,0,-12,50],[12,-20,50.2,12,-12,50]]}]})", Sites, Why));
	const Ramp R = Driveway(Sites[0]);
	HTS_REQUIRE(!R.Index.empty() && R.Index.size() % 3 == 0 && R.Pos.size() * 2 == R.Uv.size() * 3);
	int Up = 0;
	for (size_t I = 0; I < R.Index.size(); I += 3)
	{
		const double* A = &R.Pos[R.Index[I] * 3]; const double* B = &R.Pos[R.Index[I + 1] * 3]; const double* C = &R.Pos[R.Index[I + 2] * 3];
		// Unreal's front face: (c - a) x (b - a)
		const double Ux = C[0] - A[0], Uy = C[1] - A[1], Uz = C[2] - A[2], Vx = B[0] - A[0], Vy = B[1] - A[1], Vz = B[2] - A[2];
		const double Nx = Uy * Vz - Uz * Vy, Ny = Uz * Vx - Ux * Vz, Nz = Ux * Vy - Uy * Vx;
		HTS_CHECK(Nz > 0);                                                            // nothing faces the ground
		if (Nz > 0.99 * std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz)) ++Up;
		else HTS_CHECK(Nx * (A[0] + B[0] + C[0]) > 0);                               // the side banks look away from the middle
	}
	HTS_CHECK(Up == 4);                                                           // two quads of top surface
	// the sides are banks, 2 out for 1 down (1.1 m deep here), so a wheel that cuts the corner rides up instead of hitting a wall
	double Wide = 0, Low = 1e9;
	for (size_t I = 0; I < R.Pos.size(); I += 3) { Wide = std::max(Wide, std::fabs(R.Pos[I])); Low = std::min(Low, R.Pos[I + 2]); }
	HTS_CHECK(std::fabs(Wide - 14.2) < 1e-6 && Low < 48.8);
	const Area A = Cleared(Sites[0], 1.0);
	HTS_CHECK(A.X0 <= -13 && A.X1 >= 13 && A.Y0 <= -21 && A.Y1 >= 13);           // pad and driveway, with the margin
	Site S = Sites[0];
	S.Yaw = 45; S.Drive.clear();
	HTS_CHECK(Cleared(S, 0.0).X1 > 16.9 && Driveway(S).Index.empty());            // a turned pad needs its corners
	S = Sites[0]; S.Drive.resize(1); HTS_CHECK(Driveway(S).Index.empty());
	S = Sites[0]; S.Drive[1][2] = std::nan(""); HTS_CHECK(Driveway(S).Index.empty());
	S = Sites[0]; S.Drive[1][0] = 5000; HTS_CHECK(Driveway(S).Index.empty());      // a row longer than 40 m is not a driveway
	HTS_REQUIRE(LoadSites(R"({"sites":[{"kind":"fuel","id":"F1","variant":"v","x":0,"y":0,"z":1,"yaw":0,"drive":[[1,2],"x"]}]})", Sites, Why));
	HTS_CHECK(Sites[0].Drive.empty());
}

HTS_TEST(Fixtures_AStationIsLitAtItsLampsAtNight)
{
	Site S; S.X = 100; S.Y = 200; S.Z = 50;
	const auto L = NightLights(S, { { "FS_Canopy_2", 0, 0, 0, 0 }, { "FS_LampPost", 10, 5, 0, 180 }, { "FS_Kiosk", 0, 0, 0, 0 } });
	HTS_REQUIRE(L.size() == 5);                                                    // two per canopy bay, one per post, none for a kiosk
	for (int I = 0; I < 4; ++I) HTS_CHECK(std::fabs(std::fabs(L[I].X - 100) - 3) < 1e-9 && std::fabs(std::fabs(L[I].Y - 200) - 3) < 1e-9 && L[I].Z > 54.5 && L[I].Z < 55.2 && L[I].Lumens > 0);
	HTS_CHECK(std::fabs(L[4].X - 110) < 1e-9 && std::fabs(L[4].Y - 196) < 1e-9 && L[4].Z > 57 && L[4].Z < 57.25);   // the head hangs 1 m out from the post, turned with it, under the lens
	HTS_CHECK(NightLights(S, { { "FS_CanopyHwy_6", 0, 0, 0, 0 } }).size() == 12 && NightLights(S, { { "FS_CanopyHill_2", 0, 0, 0, 0 } }).size() == 4);
	HTS_CHECK(NightLights(S, { { "FS_Canopy_", 0, 0, 0, 0 }, { "FS_Canopy_99", 0, 0, 0, 0 }, { "FS_Canopy_x", 0, 0, 0, 0 }, { "", 0, 0, 0, 0 } }).empty());
}

HTS_TEST(Fixtures_NoPostStandsOnTheForecourt)
{
	std::vector<Site> Sites; std::string Why;
	HTS_REQUIRE(LoadSites(R"({"sites":[{"kind":"fuel","id":"F1","variant":"v","x":0,"y":0,"z":50,"yaw":0,"pad_m":[24,24],"drive":[[-12,-20,49.8,-12,-12,50],[12,-20,50.2,12,-12,50]]}]})", Sites, Why));
	const Site& S = Sites[0];
	HTS_CHECK(OnForecourt(S, 0, 0) && OnForecourt(S, 11.5, 11.5) && OnForecourt(S, 3, -15) && OnForecourt(S, -11.9, -19.9));
	HTS_CHECK(!OnForecourt(S, 0, -20.5) && !OnForecourt(S, 13, -15) && !OnForecourt(S, 0, 13) && !OnForecourt(S, std::nan(""), 0));
	Site T = S; T.Yaw = 45; T.Drive.clear();
	HTS_CHECK(OnForecourt(T, 0, 16) && !OnForecourt(T, 11, 11));                  // the turned pad, not its box
}

HTS_TEST(Fixtures_TheCorridorStationsHaveDrivewaysAndNoRealBrand)
{
	std::vector<Site> Sites; std::string Why;
	const std::string Text = Slurp("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Map/AlmoraRanikhet/fixtures.json");
	HTS_REQUIRE(LoadSites(Text, Sites, Why));
	for (const Site& S : Sites) if (S.Kind == "fuel") HTS_CHECK_MSG(!Driveway(S).Index.empty(), S.Id.c_str());
	const std::string Jobs = Slurp("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Jobs/corridor.json");
	for (const char* Brand : { "Indian Oil", "Hindustan Petroleum", "Bharat Petroleum", "IndianOil" })
		HTS_CHECK_MSG(Text.find(Brand) == std::string::npos && Jobs.find(Brand) == std::string::npos, Brand);
}

HTS_TEST(Fixtures_TheVillageHousesStandClearOfTheRoadAndOfEachOther)
{
	std::vector<Site> Sites; std::string Why;
	HTS_REQUIRE(LoadSites(Slurp("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Map/AlmoraRanikhet/fixtures.json"), Sites, Why));
	int Tin = 0, Concrete = 0, Slate = 0;
	for (const Site& S : Sites)
	{
		if (S.Variant != "house_tin_roof" && S.Variant != "house_concrete_2f" && S.Variant != "house_stone_slate") continue;
		++(S.Variant == "house_tin_roof" ? Tin : S.Variant == "house_concrete_2f" ? Concrete : Slate);
		HTS_CHECK_MSG(S.Kind == "prop" && S.Group.empty(), S.Id.c_str());   // no alternative place: a house that does not fit must show in the log
		HTS_CHECK_MSG(S.RoadDistM >= 13.0, S.Id.c_str());                   // its farthest corner is 6.6 m from the middle, half a road and its verge 5 m
		for (const Site& O : Sites) if (&O != &S) HTS_CHECK_MSG(std::hypot(S.X - O.X, S.Y - O.Y) > 25.0, (S.Id + " / " + O.Id).c_str());
	}
	HTS_CHECK(Tin >= 4); HTS_CHECK(Concrete >= 3); HTS_CHECK(Slate >= 2);
}
