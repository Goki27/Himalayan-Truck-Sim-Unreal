#include "HtsTest.h"

#include <cmath>
#include <string>
#include <vector>

#include "TestSupport.h"
#include "UI/Core/HtsUiDevSpots.h"
#include "World/Core/HtsWorldJson.h"

// The developer's jump menu (UI/Core/HtsUiDevSpots.h): the spot file is read and checked, a pick teleports on the same map or opens the spot's map first, and every spot of the
// project's file stands on the left lane of its road in Data/Map/<map>/graph_v2.json (a spot 1.6 m off the lane tipped the truck in the sky session's camera test).

using namespace HtsUi;

namespace
{
	const char* DevSpotsGood = R"J({
		"levels": {"AlmoraRanikhet": "/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"},
		"spots": [
			{"id": "corridor_start", "name": "Corridor (start)", "map": "AlmoraRanikhet", "x": 10732.97, "y": 4678.29, "yaw": -44.1},
			{"id": "majkhali", "name": "Majkhali", "map": "AlmoraRanikhet", "x": -3051.6, "y": -4254.06, "yaw": 41.6, "way": 384646707, "src": "tour.sh"},
			{"id": "haldwani_road", "name": "Haldwani state road", "map": "Kumaon", "x": 516.0, "y": 4197.3, "yaw": -176}
		]})J";

	/** A file with one spot whose members are the text given (for the break tests). */
	std::string DevSpotsOne(const std::string& Members, const std::string& Levels = std::string())
	{
		return "{" + (Levels.empty() ? std::string() : "\"levels\": " + Levels + ", ") + "\"spots\": [{" + Members + "}]}";
	}

	size_t DevSpotsCount(const std::string& Text, std::vector<std::string>& Problems)
	{
		Problems.clear();
		return DevSpotsFromJson(Text, Problems).Spots.size();
	}
}

HTS_TEST(DevSpots_ReadsAValidListInFileOrder)
{
	std::vector<std::string> Problems;
	const DevSpotFile F = DevSpotsFromJson(DevSpotsGood, Problems);
	HTS_CHECK_MSG(Problems.empty(), Problems.empty() ? std::string() : Problems[0]);
	HTS_REQUIRE(F.Spots.size() == 3);
	HTS_CHECK_EQ(F.Spots[0].Id, std::string("corridor_start"));                // the file's order is the menu's order: the corridor start stays on top
	HTS_CHECK_EQ(F.Spots[0].Name, std::string("Corridor (start)"));
	HTS_CHECK_EQ(F.Spots[0].Map, std::string("AlmoraRanikhet"));
	HTS_CHECK_NEAR(F.Spots[0].X, 10732.97, 1e-9);
	HTS_CHECK_NEAR(F.Spots[0].Y, 4678.29, 1e-9);
	HTS_CHECK_NEAR(F.Spots[0].YawDeg, -44.1, 1e-9);
	HTS_CHECK_EQ(F.Spots[2].Map, std::string("Kumaon"));
	HTS_CHECK_EQ(DevLevelOf(F, "AlmoraRanikhet"), std::string("/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"));
	HTS_CHECK_EQ(DevLevelOf(F, "almoraranikhet"), std::string("/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"));   // map names are not case sensitive in the engine
	HTS_CHECK(DevLevelOf(F, "Kumaon").empty());
	HTS_CHECK(DevLevelOf(F, "").empty());
}

HTS_TEST(DevSpots_FindsSpotsByIdIgnoringCase)
{
	std::vector<std::string> Problems;
	const DevSpotFile F = DevSpotsFromJson(DevSpotsGood, Problems);
	const DevSpot* M = FindDevSpot(F, "majkhali");
	HTS_REQUIRE(M != nullptr);
	HTS_CHECK_EQ(M->Name, std::string("Majkhali"));
	HTS_CHECK(FindDevSpot(F, "MAJKHALI") == M);                                     // typed in the console
	HTS_CHECK(FindDevSpot(F, "majkhal") == nullptr);
	HTS_CHECK(FindDevSpot(F, "") == nullptr);
	HTS_CHECK(FindDevSpot(DevSpotFile(), "majkhali") == nullptr);
}

HTS_TEST(DevSpots_YawIsNormalisedToPlusMinus180)
{
	std::vector<std::string> Problems;
	auto Yaw = [&](const char* V) { const DevSpotFile F = DevSpotsFromJson(DevSpotsOne(std::string(R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": )") + V), Problems); return F.Spots.empty() ? 1e9 : F.Spots[0].YawDeg; };
	HTS_CHECK_NEAR(Yaw("540"), 180.0, 1e-9);
	HTS_CHECK_NEAR(Yaw("-190"), 170.0, 1e-9);
	HTS_CHECK_NEAR(Yaw("-180"), 180.0, 1e-9);
	HTS_CHECK_NEAR(Yaw("720.5"), 0.5, 1e-9);
	HTS_CHECK_NEAR(Yaw("0"), 0.0, 1e-9);
}

HTS_TEST(DevSpots_MapNameFromPackagePathAndPieWorld)
{
	HTS_CHECK_EQ(DevMapShortName("/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"), std::string("AlmoraRanikhet"));
	HTS_CHECK_EQ(DevMapShortName("/Game/HimalayanTruckSim/Maps/Corridor/UEDPIE_0_AlmoraRanikhet"), std::string("AlmoraRanikhet"));        // the editor's play copy
	HTS_CHECK_EQ(DevMapShortName("/Game/Maps/UEDPIE_12_Kumaon.Kumaon"), std::string("Kumaon"));                                         // an object path
	HTS_CHECK_EQ(DevMapShortName("AlmoraRanikhet"), std::string("AlmoraRanikhet"));
	HTS_CHECK_EQ(DevMapShortName(""), std::string());
	HTS_CHECK_EQ(DevMapShortName("/Game/Maps/"), std::string());
	HTS_CHECK_EQ(DevMapShortName("UEDPIE_x_Map"), std::string("UEDPIE_x_Map"));                                                        // not the play prefix: kept
	HTS_CHECK(DevSameMap("/Game/X/UEDPIE_0_AlmoraRanikhet", "almoraranikhet"));
	HTS_CHECK(!DevSameMap("/Game/X/Kumaon", "AlmoraRanikhet"));
	HTS_CHECK(!DevSameMap("", ""));                                                                                                    // no map is no match
}

HTS_TEST(DevSpots_PickTeleportsOnTheSameMapAndOpensTheMapOtherwise)
{
	std::vector<std::string> Problems;
	const DevSpotFile F = DevSpotsFromJson(DevSpotsGood, Problems);
	HTS_REQUIRE(F.Spots.size() == 3);
	const DevSpot& Start = F.Spots[0];
	const DevSpot& Kumaon = F.Spots[2];
	const std::string Corridor = "/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet";
	// on the corridor with a truck: the truck is moved
	HTS_CHECK(DevJumpFor(F, Start, Corridor, true) == DevJump::Teleport);
	HTS_CHECK(DevJumpFor(F, Start, "/Game/HimalayanTruckSim/Maps/Corridor/UEDPIE_0_AlmoraRanikhet", true) == DevJump::Teleport);
	// on the corridor without a truck (the main menu, the start not chosen yet): the map is opened again with the spot
	HTS_CHECK(DevJumpFor(F, Start, Corridor, false) == DevJump::OpenMap);
	// on another map (the old Kumaon map, the menu map, no world at all): the corridor is opened, then the truck appears at the spot
	HTS_CHECK(DevJumpFor(F, Start, "/Game/HimalayanTruckSim/Maps/Kumaon", true) == DevJump::OpenMap);
	HTS_CHECK(DevJumpFor(F, Start, "/Game/HimalayanTruckSim/Maps/MainMenu", false) == DevJump::OpenMap);
	HTS_CHECK(DevJumpFor(F, Start, "", false) == DevJump::OpenMap);
	// a spot of a map the file has no level for: on that map it still teleports, elsewhere it cannot be reached
	HTS_CHECK(DevJumpFor(F, Kumaon, "/Game/X/Kumaon", true) == DevJump::Teleport);
	HTS_CHECK(DevJumpFor(F, Kumaon, "/Game/X/Kumaon", false) == DevJump::Unavailable);
	HTS_CHECK(DevJumpFor(F, Kumaon, Corridor, true) == DevJump::Unavailable);
}

HTS_TEST(DevSpots_Break_EmptyAndGarbageTextGiveNoSpotsAndSayWhy)
{
	std::vector<std::string> Problems;
	for (const char* Bad : { "", "   ", "{", "}", "[1, 2]", "null", "42", "\"spots\"", "{\"spots\": 5}", "{\"spots\": {}}", "{\"spots\": null}", "{\"other\": []}", "{\"spots\": []}",
							"{\"spots\": [1, \"a\", null, [], true]}", "\xEF\xBB\xBF{\"spots\": [", "{\"spots\": [{\"id\": \"a\"]}", "\x00\x01\x02garbage" })
	{
		HTS_CHECK_EQ(DevSpotsCount(Bad, Problems), size_t(0));
		HTS_CHECK_MSG(!Problems.empty(), std::string("no problem named for: ") + Bad);
	}
	// nesting far deeper than any file: refused by the reader, never a stack overflow
	std::string Deep = "{\"spots\": ";
	for (int I = 0; I < 100000; ++I) Deep += "[";
	HTS_CHECK_EQ(DevSpotsCount(Deep, Problems), size_t(0));
	HTS_CHECK(!Problems.empty());
	// a binary blob
	std::string Blob;
	for (int I = 0; I < 65536; ++I) Blob.push_back(static_cast<char>((I * 7919) & 0xFF));
	HTS_CHECK_EQ(DevSpotsCount(Blob, Problems), size_t(0));
	HTS_CHECK(!Problems.empty());
}

HTS_TEST(DevSpots_Break_MissingOrWrongFieldsSkipTheSpotOnly)
{
	std::vector<std::string> Problems;
	const std::string Ok = R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)";
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(Ok), Problems), size_t(1));
	HTS_CHECK(Problems.empty());
	for (const char* Members : {
			 R"("name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)",                // no id
			 R"("id": "a", "map": "M", "x": 1, "y": 2, "yaw": 3)",                  // no name
			 R"("id": "a", "name": "A", "x": 1, "y": 2, "yaw": 3)",                 // no map
			 R"("id": "a", "name": "A", "map": "M", "y": 2, "yaw": 3)",             // no x
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "yaw": 3)",             // no y
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2)",               // no yaw
			 R"("id": "a", "name": "A", "map": "M", "x": "1", "y": 2, "yaw": 3)",   // a number as text
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": null, "yaw": 3)",
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": true)",
			 R"("id": 7, "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)",
			 R"("id": "a", "name": "", "map": "M", "x": 1, "y": 2, "yaw": 3)",
			 R"("id": "a", "name": ["A"], "map": "M", "x": 1, "y": 2, "yaw": 3)",
			 R"("id": "a", "name": "A", "map": "", "x": 1, "y": 2, "yaw": 3)" })
	{
		HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(Members), Problems), size_t(0));
		HTS_CHECK_MSG(Problems.size() == 1, std::string("one problem expected for: ") + Members);
	}
	// one bad spot among good ones: the good ones stay, in order
	Problems.clear();
	const DevSpotFile F = DevSpotsFromJson(R"({"spots": [{"id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3}, {"id": "b"}, 17, {"id": "c", "name": "C", "map": "M", "x": 4, "y": 5, "yaw": 6}]})", Problems);
	HTS_REQUIRE(F.Spots.size() == 2);
	HTS_CHECK_EQ(F.Spots[0].Id, std::string("a"));
	HTS_CHECK_EQ(F.Spots[1].Id, std::string("c"));
	HTS_CHECK_EQ(Problems.size(), size_t(2));
}

HTS_TEST(DevSpots_Break_NonFiniteAndHugeCoordinatesAreRefused)
{
	std::vector<std::string> Problems;
	for (const char* Members : {
			 R"("id": "a", "name": "A", "map": "M", "x": 1e400, "y": 2, "yaw": 3)",     // overflows to infinity (or is refused by the reader)
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": -1e400, "yaw": 3)",
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 1e400)",
			 R"("id": "a", "name": "A", "map": "M", "x": 1e7, "y": 2, "yaw": 3)",       // 10 000 km: no map of the game is that big
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": -2e6, "yaw": 3)",
			 R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 1e300)",     // a yaw that fmod cannot keep exact
			 R"("id": "a", "name": "A", "map": "M", "x": NaN, "y": 2, "yaw": 3)",       // not JSON at all
			 R"("id": "a", "name": "A", "map": "M", "x": Infinity, "y": 2, "yaw": 3)" })
	{
		HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(Members), Problems), size_t(0));
		HTS_CHECK_MSG(!Problems.empty(), std::string("no problem named for: ") + Members);
	}
	// the limit itself is inside: 1000 km
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(R"("id": "a", "name": "A", "map": "M", "x": -1e6, "y": 1e6, "yaw": -1e6)"), Problems), size_t(1));
}

HTS_TEST(DevSpots_Break_DuplicateIdsKeepTheFirst)
{
	std::vector<std::string> Problems;
	const DevSpotFile F = DevSpotsFromJson(R"({"spots": [
		{"id": "kosi", "name": "First", "map": "M", "x": 1, "y": 2, "yaw": 3},
		{"id": "kosi", "name": "Second", "map": "M", "x": 4, "y": 5, "yaw": 6},
		{"id": "KOSI", "name": "Third", "map": "M", "x": 7, "y": 8, "yaw": 9}]})", Problems);
	HTS_REQUIRE(F.Spots.size() == 1);
	HTS_CHECK_EQ(F.Spots[0].Name, std::string("First"));
	HTS_CHECK_EQ(Problems.size(), size_t(2));                                       // the console finds ids without case: KOSI is the same spot
}

HTS_TEST(DevSpots_Break_HostileIdsNamesAndLevelsAreRefused)
{
	std::vector<std::string> Problems;
	// the id goes into a travel option (?HtsDevSpot=<id>) and a console command: letters, digits, _ and - only, 1 .. 48 of them
	for (const char* Id : { "a b", "a?listen", "a#b", "../x", "a/b", "a\\\\b", "a=b", "\u00e9", "" })
	{
		HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(std::string("\"id\": \"") + Id + R"(", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(0));
		HTS_CHECK_MSG(!Problems.empty(), std::string("id let through: ") + Id);
	}
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(std::string("\"id\": \"") + std::string(49, 'a') + R"(", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(0));
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(std::string("\"id\": \"") + std::string(48, 'a') + R"(", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(1));
	// a map name is a plain name too (it is matched against the level's package)
	for (const char* Map : { "/Game/Maps/X", "a b", "M?x", "M.M" })
		HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(std::string(R"("id": "a", "name": "A", "map": ")") + Map + R"(", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(0));
	// a name longer than a menu line can show is refused, not cut in the middle of a letter
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(R"("id": "a", "name": ")" + std::string(10000, 'N') + R"(", "map": "M", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(0));
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(R"("id": "a", "name": ")" + std::string(80, 'N') + R"(", "map": "M", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(1));
	// Hindi in a name is fine (UTF-8)
	HTS_CHECK_EQ(DevSpotsCount(DevSpotsOne(R"("id": "a", "name": "रानीखेत", "map": "M", "x": 1, "y": 2, "yaw": 3)"), Problems), size_t(1));
	// a level is opened by its package path: /Game/..., letters, digits, _ and / only, ending in the map's own name
	const std::string Spot = R"("id": "a", "name": "A", "map": "M", "x": 1, "y": 2, "yaw": 3)";
	for (const char* Levels : { R"({"M": "/Game/Maps/M?listen"})", R"({"M": "C:/Maps/M"})", R"({"M": "/Game/../M"})", R"({"M": "/Game//M"})", R"({"M": "/Game/Maps/Other"})",
							   R"({"M": "/Game/Maps/M/"})", R"({"M": 5})", R"({"M": ""})", R"({"M": "/Engine/Maps/M"})", R"({"M": "/Game/Maps/M #x"})", R"(["/Game/Maps/M"])", R"("x")" })
	{
		Problems.clear();
		DevSpotFile F = DevSpotsFromJson(DevSpotsOne(Spot, Levels), Problems);
		HTS_CHECK_EQ(F.Spots.size(), size_t(1));                                    // the spot stays (it can still be used on its own map)
		HTS_CHECK_MSG(DevLevelOf(F, "M").empty(), std::string("level let through: ") + Levels);
		HTS_CHECK_MSG(!Problems.empty(), std::string("no problem named for: ") + Levels);
	}
	Problems.clear();
	DevSpotFile Good = DevSpotsFromJson(DevSpotsOne(Spot, R"({"M": "/Game/Maps/Sub_1/M"})"), Problems);
	HTS_CHECK_EQ(DevLevelOf(Good, "M"), std::string("/Game/Maps/Sub_1/M"));
	HTS_CHECK(Problems.empty());
}

HTS_TEST(DevSpots_Break_ManySpotsAreAllRead)
{
	std::string Text = "{\"spots\": [";
	for (int I = 0; I < 5000; ++I) Text += (I ? "," : "") + std::string("{\"id\": \"s") + std::to_string(I) + "\", \"name\": \"S\", \"map\": \"M\", \"x\": " + std::to_string(I) + ", \"y\": 0, \"yaw\": 0}";
	Text += "]}";
	std::vector<std::string> Problems;
	const DevSpotFile F = DevSpotsFromJson(Text, Problems);
	HTS_CHECK_EQ(F.Spots.size(), size_t(5000));
	HTS_CHECK(Problems.empty());
	HTS_CHECK(FindDevSpot(F, "s4999") != nullptr && FindDevSpot(F, "s4999")->X == 4999.0);
}

// ------------------------------------------------------------------------------------------------ the project's file

namespace
{
	/** The nearest point of a road centreline of graph_v2.json (x east, y NORTH) to a game point (y south): distance, the road's half width there, the direction of the segment (game axes). */
	struct DevRoadHit { double Dist = 1e18, Limit = 0.0, Dx = 1.0, Dy = 0.0; double Way = 0.0; double Px = 0.0, Py = 0.0; };      // P = the nearest centreline point (game axes)

	// graph_v2.json is in the corridor GRID frame (x east, y north); game = (x - OffX, -y - OffY) (HtsCorridorRoads::FFrame: OffX = x0 + half, OffY = -y0 + half from terrain.json;
	// on this map OffY = -4: D-START2 first measured against a centreline 4 m off and stood in the oncoming lane, traffic session 1 Nov)
	DevRoadHit DevNearestRoad(const HtsWorld::Json& Roads, double X, double Y, double OffX, double OffY)
	{
		DevRoadHit Best;
		const double Xg = X + OffX, Yn = -(Y + OffY);
		for (const HtsWorld::Json& R : Roads.Items)
		{
			const HtsWorld::Json* S = R.Find("samples");
			if (!S || !S->IsArray()) continue;
			for (size_t I = 0; I + 1 < S->Items.size(); ++I)
			{
				const HtsWorld::Json& A = S->Items[I];
				const HtsWorld::Json& B = S->Items[I + 1];
				const double Ax = A.NumberAt(1), Ay = A.NumberAt(2), Bx = B.NumberAt(1), By = B.NumberAt(2);
				const double Dx = Bx - Ax, Dy = By - Ay, L2 = Dx * Dx + Dy * Dy;
				if (L2 < 1e-9) continue;
				const double T = std::fmin(1.0, std::fmax(0.0, ((Xg - Ax) * Dx + (Yn - Ay) * Dy) / L2));
				const double D = std::hypot(Ax + Dx * T - Xg, Ay + Dy * T - Yn);
				if (D >= Best.Dist) continue;
				const HtsWorld::Json& Q = T < 0.5 ? A : B;
				// samples [s, x, y, z, hw, curv, ml, mr, ...]: the lane limit is min(hw, ml, mr) (graph_v2's own rule, the narrower side to be safe)
				Best.Dist = D;
				Best.Limit = std::fmin(Q.NumberAt(4), std::fmin(Q.NumberAt(6), Q.NumberAt(7)));
				const double L = std::sqrt(L2);
				Best.Dx = Dx / L; Best.Dy = -Dy / L;
				Best.Way = R.NumberOr("way", 0.0);
				Best.Px = Ax + Dx * T - OffX; Best.Py = -(Ay + Dy * T) - OffY;
			}
		}
		return Best;
	}
}

HTS_TEST(DevSpots_ProjectFile_CorridorStartOnTopAndEverySpotOnItsLane)
{
	std::vector<std::string> Problems;
	const DevSpotFile F = DevSpotsFromJson(HtsUiTest::MustReadProjectFile("Data/Dev/dev_spots.json"), Problems);
	for (const std::string& P : Problems) HTS_FAIL("Data/Dev/dev_spots.json: " + P);
	HTS_REQUIRE(F.Spots.size() >= 10);
	HTS_CHECK_EQ(F.Spots[0].Id, std::string("corridor_start"));                  // the producer: "Corridor (start)" at the top of the list
	HTS_CHECK_EQ(F.Spots[0].Name, std::string("Corridor (start)"));
	HTS_CHECK_EQ(DevLevelOf(F, "AlmoraRanikhet"), std::string("/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"));
	// from another map every spot of the corridor opens the corridor
	for (const DevSpot& S : F.Spots)
		if (S.Map == "AlmoraRanikhet") HTS_CHECK(DevJumpFor(F, S, "/Game/HimalayanTruckSim/Maps/Kumaon", true) == DevJump::OpenMap);

	// the corridor start is the start of the map's terrain file (the route's Almora end by the Kosi; terrain.json has y north)
	{
		HtsWorld::Json T;
		std::string Err;
		HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Map/AlmoraRanikhet/terrain.json"), T, Err));
		const HtsWorld::Json* St = T.Find("start");
		HTS_REQUIRE(St && St->IsObject());
		// the producer, 2026-11-01 ("are these roads really this narrow"): the terrain's start lies on a 3 m residential lane; the start is the route's NH 109 nearby (checked below)
		HTS_CHECK(std::hypot(F.Spots[0].X - St->NumberOr("x", 0.0), F.Spots[0].Y + St->NumberOr("y", 0.0)) < 600.0);
	}

	// every spot of the corridor on the road of graph_v2.json: inside the carriageway with the truck's half width (1.25 m) to spare, facing along the road
	HtsWorld::Json G;
	std::string Err;
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Map/AlmoraRanikhet/graph_v2.json"), G, Err));
	const HtsWorld::Json* Roads = G.Find("roads");
	double OffX = 0.0, OffY = 0.0;
	{
		HtsWorld::Json Tr;
		HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Map/AlmoraRanikhet/terrain.json"), Tr, Err));
		const double Half = 0.5 * (Tr.NumberOr("verts", 0.0) - 1.0) * Tr.NumberOr("quad_m", 0.0);
		OffX = Tr.NumberOr("x0_m", 0.0) + Half; OffY = -Tr.NumberOr("y0_m", 0.0) + Half;
		HTS_REQUIRE(Half > 1000.0);
	}
	HTS_REQUIRE(Roads && Roads->IsArray() && Roads->Items.size() > 100);
	int Checked = 0;
	for (const DevSpot& S : F.Spots)
	{
		if (S.Map != "AlmoraRanikhet") continue;
		++Checked;
		const DevRoadHit H = DevNearestRoad(*Roads, S.X, S.Y, OffX, OffY);
		const double Pi = 3.14159265358979323846;
		const double Hx = std::cos(S.YawDeg * Pi / 180.0), Hy = std::sin(S.YawDeg * Pi / 180.0);
		const double Along = std::fabs(Hx * H.Dx + Hy * H.Dy);                        // 1 = parallel, either way along the road
		HTS_CHECK_MSG(H.Dist <= H.Limit - 1.25 + 0.05, S.Id + ": " + std::to_string(H.Dist) + " m from the centre of way " + std::to_string(static_cast<long long>(H.Way)) + ", lane limit " + std::to_string(H.Limit) + " m");
		HTS_CHECK_MSG(H.Dist <= 2.0, S.Id + ": " + std::to_string(H.Dist) + " m from the road centre (a lane centre is at most 1.75 m)");
		HTS_CHECK_MSG(Along >= std::cos(10.0 * Pi / 180.0), S.Id + ": the yaw is " + std::to_string(std::acos(std::fmin(1.0, Along)) * 180.0 / Pi) + " deg off the road");
	}
	HTS_CHECK(Checked >= 10);
	// the corridor start is on a two-lane road (a 7 m carriageway: half width 3.5 m, the data narrows a station by a few cm), not a village lane (3 m) or an intermediate road (5.5 m)
	{
		const DevRoadHit H = DevNearestRoad(*Roads, F.Spots[0].X, F.Spots[0].Y, OffX, OffY);
		HTS_CHECK_MSG(H.Limit >= 3.0, "corridor_start on way " + std::to_string(static_cast<long long>(H.Way)) + ": half width " + std::to_string(H.Limit) + " m, a two-lane road has 3.5");
		// D-START2 (traffic session, 1 Nov): the start stands on the LEFT lane (LHT), its centre half a lane (1.75 m) left of the centreline, and faces along the road (D-START1 stood 0.44 m
		// right of the centre at a yaw 10.6 deg off: the truck 0.86 m over the centre line, nose into the oncoming lane, and the traffic ran into it)
		const double Pi = 3.14159265358979323846;
		const double Hx = std::cos(F.Spots[0].YawDeg * Pi / 180.0), Hy = std::sin(F.Spots[0].YawDeg * Pi / 180.0);
		const double Lat = (F.Spots[0].X - H.Px) * Hy - (F.Spots[0].Y - H.Py) * Hx;        // + = left of the heading (game y is south: left of (1, 0) is (0, -1))
		const double Off = std::acos(std::fmin(1.0, std::fabs(Hx * H.Dx + Hy * H.Dy))) * 180.0 / Pi;   // either way along the road
		HTS_CHECK_MSG(std::fabs(Lat - 0.5 * H.Limit) <= 0.35, "corridor_start: " + std::to_string(Lat) + " m left of the centreline, the left lane centre is at " + std::to_string(0.5 * H.Limit));
		HTS_CHECK_MSG(Off <= 3.0, "corridor_start: the yaw is " + std::to_string(Off) + " deg off the road direction");
	}
	if (HtsTest::G.bVerbose) std::printf("    %d corridor spots checked against graph_v2.json\n", Checked);
}
