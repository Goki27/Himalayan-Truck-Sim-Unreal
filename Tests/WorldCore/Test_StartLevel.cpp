#include "HtsTest.h"

#include "TestSupport.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	const char* Corridor = "/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet";
	const char* Kumaon = "/Game/HimalayanTruckSim/Maps/Kumaon";
}

/** 6 Dec 2026: the menu's Almora is on the 1:1 corridor level; the other towns stay on the region's level. */
HTS_TEST(StartLevel_AlmoraOpensTheCorridorTheOthersTheRegion)
{
	const WorldMap W = MustLoadWorld(false).World;
	HTS_CHECK_EQ(W.LevelOf("almora"), std::string(Corridor));
	HTS_CHECK_EQ(W.LevelOf("haldwani"), std::string(Kumaon));
	HTS_CHECK_EQ(W.LevelOf("nainital"), std::string(Kumaon));
	HTS_CHECK_EQ(W.LevelOf("no_such_area"), std::string());
	HTS_CHECK_EQ(W.LevelOf(""), std::string());
	const int A = W.FindArea("almora");
	HTS_REQUIRE(A >= 0);
	HTS_CHECK(W.Areas[static_cast<size_t>(A)].bPin);
	HTS_CHECK_EQ(W.Areas[static_cast<size_t>(A)].Network, std::string("ar_square"));
	HTS_CHECK(W.FindArea("almora_corridor") < 0);
}

HTS_TEST(StartLevel_ALevelBelongsToTheRegionOnlyForTheStartThatUsesIt)
{
	const WorldMap W = MustLoadWorld(false).World;
	const int Uk = W.FindRegion("uttarakhand");
	HTS_CHECK_EQ(W.RegionOfLevel(Corridor, "almora"), Uk);
	HTS_CHECK_EQ(W.RegionOfLevel(Kumaon, "haldwani"), Uk);
	HTS_CHECK_EQ(W.RegionOfLevel(Kumaon, ""), Uk);             // nothing chosen yet
	HTS_CHECK_EQ(W.RegionOfLevel(Kumaon, "no_such_area"), Uk);
	// the other level of the same region: its coordinates are another frame, never saved or spawned on
	HTS_CHECK_EQ(W.RegionOfLevel(Kumaon, "almora"), -1);
	HTS_CHECK_EQ(W.RegionOfLevel(Corridor, "haldwani"), -1);
	HTS_CHECK_EQ(W.RegionOfLevel("", "almora"), -1);
	HTS_CHECK_EQ(W.RegionOfLevel("/Game/Nowhere", "almora"), -1);
}

HTS_TEST(StartLevel_ASavedPositionOfAnotherLevelIsNotUsed)
{
	const WorldMap W = MustLoadWorld(false).World;
	ProgressState S;
	std::string Error;
	// a save from before the move: Almora with a position on the old map, no level written
	HTS_REQUIRE(ProgressState::FromJson(R"({"version":1,"selected_start":"almora","current_region":"uttarakhand","last":{"region":"uttarakhand","x":1796,"y":2089,"z":150,"yaw":0}})", S, Error));
	HTS_CHECK(!W.LastPositionFits(S));
	S.LastLevel = Corridor;
	HTS_CHECK(W.LastPositionFits(S));
	ProgressState Back;
	HTS_REQUIRE(ProgressState::FromJson(S.ToJson(), Back, Error));
	HTS_CHECK(Back == S);
	HTS_CHECK_EQ(Back.LastLevel, std::string(Corridor));
	S.SelectedStart = "haldwani";
	HTS_CHECK(!W.LastPositionFits(S));
	S.LastLevel.clear();                                       // an old Haldwani save still continues where it was
	HTS_CHECK(W.LastPositionFits(S));
	S.bHasLastPosition = false;
	HTS_CHECK(!W.LastPositionFits(S));
}

HTS_TEST(StartLevel_ABadLevelNameIsRefused)
{
	WorldMap W = MustLoadWorld(false).World;
	W.Areas[0].Map = "C:/somewhere/else";
	HTS_CHECK(!ValidateWorldMap(W).empty());
}
