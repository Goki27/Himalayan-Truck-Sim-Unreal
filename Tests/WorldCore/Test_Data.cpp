#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "TestSupport.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	bool HasProblem(const std::vector<std::string>& Problems, const char* Word)
	{
		for (const std::string& P : Problems)
			if (P.find(Word) != std::string::npos) return true;
		return false;
	}

	std::vector<Vec2> PlaneRing(const WorldMap& W, const Polygon& P)
	{
		std::vector<Vec2> R;
		for (const LatLon& L : P.Outer) R.push_back(W.Projection.Forward(L));
		return R;
	}

	/** Inside the outline, or within Km kilometres of it (the placeholder outline is coarse). */
	bool InsideOrNear(const WorldMap& W, const LatLon& P, double Km)
	{
		const Vec2 Q = W.Projection.Forward(P);
		for (const Polygon& Poly : W.Outline)
		{
			const std::vector<Vec2> R = PlaneRing(W, Poly);
			if (PointInRing(R, Q) || DistanceToRing(R, Q) <= Km * 1000.0) return true;
		}
		return false;
	}
}

HTS_TEST(WorldData_FileLoadsAndHasWhatTheScreenNeeds)
{
	const LoadedWorld L = MustLoadWorld();
	const WorldMap& W = L.World;
	HTS_CHECK(!W.Outline.empty());
	HTS_CHECK(W.Outline[0].Outer.size() >= 60);   // a placeholder of about 60 points or more, or the real outline
	size_t Tier1 = 0;
	for (const City& C : W.Cities) Tier1 += C.Tier == 1 ? 1 : 0;
	HTS_CHECK_MSG(Tier1 >= 45 && Tier1 <= 70, "about 50 major cities, got " + std::to_string(Tier1));
	HTS_CHECK_EQ(W.Regions.size(), size_t(4));
	for (const char* Id : { "uttarakhand", "himachal", "ladakh", "nepal_west" }) HTS_CHECK_MSG(W.FindRegion(Id) >= 0, std::string("region missing: ") + Id);
	HTS_CHECK(W.Regions[static_cast<size_t>(W.FindRegion("uttarakhand"))].bPlayable);
	for (const char* Id : { "himachal", "ladakh", "nepal_west" }) HTS_CHECK(!W.Regions[static_cast<size_t>(W.FindRegion(Id))].bPlayable);
	// the three start areas of the producer's brief, open from the beginning, and some that unlock later
	for (const char* Id : { "haldwani_kathgodam", "dehradun_rishikesh", "tanakpur_banbasa" })
	{
		const int I = W.FindArea(Id);
		HTS_REQUIRE(I >= 0);
		HTS_CHECK_EQ(W.Areas[static_cast<size_t>(I)].Unlock, std::string("open"));
		HTS_CHECK_EQ(W.Areas[static_cast<size_t>(I)].Region, std::string("uttarakhand"));
	}
	size_t Later = 0;
	for (const StartArea& A : W.Areas) Later += A.Unlock != "open" ? 1 : 0;
	HTS_CHECK(Later >= 3);
	HTS_CHECK_EQ(W.bPlaceholderOutline, W.OutlineSource == "PLACEHOLDER");
}

HTS_TEST(WorldData_HasNoProblems)
{
	const LoadedWorld L = MustLoadWorld();
	const std::vector<std::string> A = ValidateWorldMap(L.World);
	for (const std::string& P : A) HTS_FAIL(P);
	const std::vector<std::string> B = ValidateRules(L.World, L.Rules);
	for (const std::string& P : B) HTS_FAIL(P);
}

HTS_TEST(WorldData_RegionsAreTheSquaresOfRegionsJson)
{
	// regions.json is the master of every region centre; the squares on the map follow it. When it changes this fails: Debug_PrintRegions prints the right lines.
	const LoadedWorld L = MustLoadWorld();
	Json Master;
	std::string Error;
	HTS_REQUIRE(ParseJson(MustReadProjectFile("Data/Regions/regions.json"), Master, Error));
	HTS_CHECK_NEAR(Master.NumberOr("h_scale", 0), 19.0, 0.0);
	const Json* Regions = Master.Find("regions");
	HTS_REQUIRE(Regions != nullptr);
	HTS_CHECK_EQ(Regions->Keys.size(), L.World.Regions.size());
	for (size_t I = 0; I < Regions->Keys.size(); ++I)
	{
		const std::string& Id = Regions->Keys[I];
		const int Ri = L.World.FindRegion(Id);
		HTS_CHECK_MSG(Ri >= 0, "regions.json has the region " + Id + " that the world map lacks");
		if (Ri < 0) continue;
		const Region& R = L.World.Regions[static_cast<size_t>(Ri)];
		const Json& Entry = Regions->Items[I];
		const Json* Centre = Entry.Find("center");
		HTS_REQUIRE(Centre != nullptr);
		HTS_CHECK_MSG(std::fabs(Centre->NumberAt(0) - R.Frame.Lat0) < 1e-9 && std::fabs(Centre->NumberAt(1) - R.Frame.Lon0) < 1e-9,
			"region " + Id + ": regions.json says " + HtsTest::Show(Centre->NumberAt(0)) + ", " + HtsTest::Show(Centre->NumberAt(1)) + " but world_map.json has " + HtsTest::Show(R.Frame.Lat0) + ", " + HtsTest::Show(R.Frame.Lon0));
		// "active" regions have a map to play, "planned" ones have not
		HTS_CHECK_MSG(R.bPlayable == (Entry.StringOr("status") == "active"), "region " + Id + ": playable does not follow the status of regions.json");
		const std::array<LatLon, 4> C = RegionFrame{ Centre->NumberAt(0), Centre->NumberAt(1), Master.NumberOr("h_scale", 19.0), Master.NumberOr("v_scale", 10.0) }.Corners();
		for (size_t K = 0; K < 4; ++K)
		{
			HTS_CHECK_NEAR(R.Corners[K].Lat, C[K].Lat, 2e-6);
			HTS_CHECK_NEAR(R.Corners[K].Lon, C[K].Lon, 2e-6);
		}
	}
}

/** Prints the centre and corners of every region of regions.json for world_map.json: --filter Debug_PrintRegions --set print=regions. */
HTS_TEST(Debug_PrintRegions)
{
	if (HtsTest::Setting("print").empty()) return;
	Json Master;
	std::string Error;
	HTS_REQUIRE(ParseJson(MustReadProjectFile("Data/Regions/regions.json"), Master, Error));
	const Json* Regions = Master.Find("regions");
	HTS_REQUIRE(Regions != nullptr);
	for (size_t I = 0; I < Regions->Keys.size(); ++I)
	{
		const Json& E = Regions->Items[I];
		const RegionFrame F{ E.Find("center")->NumberAt(0), E.Find("center")->NumberAt(1), Master.NumberOr("h_scale", 19.0), Master.NumberOr("v_scale", 10.0) };
		const std::array<LatLon, 4> C = F.Corners();
		std::printf("     {\"id\": \"%s\", ...\n     \"center\": {\"lat\": %s, \"lon\": %s},\n     \"corners\": [", Regions->Keys[I].c_str(), HtsTest::Show(F.Lat0).c_str(), HtsTest::Show(F.Lon0).c_str());
		for (size_t K = 0; K < 4; ++K) std::printf("{\"lat\": %.6f, \"lon\": %.6f}%s", C[K].Lat, C[K].Lon, K < 3 ? ", " : "],\n");
	}
}

HTS_TEST(WorldData_CitiesAndStartAreasLieInIndia)
{
	const LoadedWorld L = MustLoadWorld();
	const double Km = L.World.bPlaceholderOutline ? 60.0 : 15.0;   // the typed placeholder is good to about 30 km, the real outline to a few
	const std::set<std::string> Abroad = { "Kathmandu", "Mahendranagar" };
	for (const City& C : L.World.Cities)
	{
		if (Abroad.count(C.Name)) continue;
		HTS_CHECK_MSG(InsideOrNear(L.World, C.Pos, Km), "city " + C.Name + " is not inside the outline of India");
	}
	for (const StartArea& A : L.World.Areas) HTS_CHECK_MSG(InsideOrNear(L.World, A.Pos, Km), "start area " + A.Id + " is not inside the outline of India");
	// a city that lies far outside would be a typed lat / lon swapped: swapped coordinates of Delhi are in the sea of nothing
	HTS_CHECK(!InsideOrNear(L.World, LatLon{ 77.2090, 28.6139 }, Km));
}

HTS_TEST(WorldData_CitiesAreSane)
{
	const LoadedWorld L = MustLoadWorld();
	std::set<std::string> Names;
	for (const City& C : L.World.Cities)
	{
		HTS_CHECK_MSG(Names.insert(C.Name).second, "city " + C.Name + " is listed twice");
		HTS_CHECK(C.Pos.Lat > 5.0 && C.Pos.Lat < 38.0 && C.Pos.Lon > 66.0 && C.Pos.Lon < 98.0);
		HTS_CHECK(C.Population > 0);
		HTS_CHECK(C.Tier == 1 || C.Tier == 2);
	}
	// two cities of the list never sit on top of each other
	for (size_t I = 0; I < L.World.Cities.size(); ++I)
		for (size_t J = I + 1; J < L.World.Cities.size(); ++J)
			HTS_CHECK_MSG(DistanceKm(L.World.Cities[I].Pos, L.World.Cities[J].Pos) > 5.0, L.World.Cities[I].Name + " and " + L.World.Cities[J].Name + " are less than 5 km apart");
	// known places: a few cities against their well-known coordinates (to 0.05 degree)
	struct Known { const char* Name; double Lat, Lon; };
	for (const Known& K : { Known{ "Delhi", 28.61, 77.21 }, Known{ "Mumbai", 19.08, 72.88 }, Known{ "Chennai", 13.08, 80.27 }, Known{ "Kolkata", 22.57, 88.36 }, Known{ "Leh", 34.15, 77.58 }, Known{ "Dehradun", 30.32, 78.04 } })
	{
		for (const City& C : L.World.Cities)
			if (C.Name == K.Name)
			{
				HTS_CHECK_NEAR(C.Pos.Lat, K.Lat, 0.06);
				HTS_CHECK_NEAR(C.Pos.Lon, K.Lon, 0.06);
			}
	}
}

HTS_TEST(WorldData_FaultsAreFoundByTheChecks)
{
	const LoadedWorld Good = MustLoadWorld();
	{
		WorldMap W = Good.World;
		W.Areas[0].Region = "atlantis";
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "unknown region"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[1].Id = W.Areas[0].Id;
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "used twice"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[1].Id = W.Regions[0].Id;   // regions and areas share one list of ids
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "used twice"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[0].X = 9000.0;
		W.Areas[0].Pos = W.Regions[static_cast<size_t>(W.FindRegion(W.Areas[0].Region))].Frame.ToLatLon(W.Areas[0].X, W.Areas[0].Y);
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "outside the square"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[0].Pos.Lat += 0.01;
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "do not match its game x / y"));
	}
	{
		WorldMap W = Good.World;
		W.Regions[0].Corners[2].Lon += 0.01;
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "corners do not match"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[0].Unlock.clear();
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "no unlock rule"));
		W = Good.World;
		W.Areas[0].Unlock = "no_such_rule";
		HTS_CHECK(HasProblem(ValidateRules(W, Good.Rules), "unknown rule"));
	}
	{
		WorldMap W = Good.World;
		W.Outline.clear();
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "no polygon"));
	}
	{
		WorldMap W = Good.World;
		W.Cities[0].Pos.Lat = 95.0;
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "outside the globe"));
	}
}

HTS_TEST(WorldData_LoaderRefusesBrokenText)
{
	const std::string Text = MustReadProjectFile("Data/World/world_map.json");
	WorldMap W;
	std::string Error;
	HTS_CHECK(!LoadWorldMap(Text.substr(0, Text.size() / 2), W, Error));   // cut in the middle
	HTS_CHECK(Error.find("line ") != std::string::npos);
	HTS_CHECK(!LoadWorldMap("[]", W, Error));
	HTS_CHECK(!LoadWorldMap("{\"version\": 2}", W, Error));
	HTS_CHECK(!LoadWorldMap("{\"version\": 1}", W, Error));   // no outline
	HTS_CHECK(Error.find("outline") != std::string::npos);
	// a ring point that is not [lon, lat]
	HTS_CHECK(!LoadWorldMap("{\"version\":1,\"outline\":{\"polygons\":[[[1],[2,3],[4,5]]]}}", W, Error));
	HTS_CHECK(Error.find("ring") != std::string::npos);
}

namespace
{
	/** A little Natural Earth style countries file: a country, India (two polygons, the first with a hole) and a third country. Rings are [lon, lat]. */
	const char* CountriesFile()
	{
		return R"({"type":"FeatureCollection","features":[
		  {"type":"Feature","properties":{"ADM0_A3":"NPL","NAME":"Nepal"},"geometry":{"type":"Polygon","coordinates":[[[81,28],[88,28],[88,30],[81,30],[81,28]]]}},
		  {"type":"Feature","properties":{"ADM0_A3":"IND","ISO_A3":"IND","NAME":"India"},"geometry":{"type":"MultiPolygon","coordinates":[
		     [[[68,8],[97,8],[97,37],[68,37],[68,8]],[[80,20],[82,20],[82,22],[80,22],[80,20]]],
		     [[[92,11],[93,11],[93,13],[92,13],[92,11]]]]}},
		  {"type":"Feature","properties":{"ADM0_A3":"CHN"},"geometry":{"type":"Polygon","coordinates":[[[70,40],[90,40],[90,45],[70,45],[70,40]]]}}]})";
	}
}

HTS_TEST(WorldData_GeoJsonOutlinePicksIndia)
{
	std::vector<Polygon> P;
	std::string Error;
	HTS_REQUIRE(LoadGeoJsonOutline(CountriesFile(), P, Error));
	HTS_REQUIRE(P.size() == 2);
	HTS_CHECK_EQ(P[0].Outer.size(), size_t(5));
	HTS_CHECK_EQ(P[0].Holes.size(), size_t(1));
	HTS_CHECK_EQ(P[1].Holes.size(), size_t(0));
	HTS_CHECK_NEAR(P[0].Outer[2].Lon, 97.0, 0.0);   // GeoJSON is [lon, lat]
	HTS_CHECK_NEAR(P[0].Outer[2].Lat, 37.0, 0.0);
	HTS_CHECK_NEAR(P[1].Outer[0].Lon, 92.0, 0.0);

	// a file with only India, as a Feature or a bare geometry
	HTS_CHECK(LoadGeoJsonOutline(R"({"type":"Feature","properties":{},"geometry":{"type":"Polygon","coordinates":[[[68,8],[97,8],[97,37],[68,37]]]}})", P, Error));
	HTS_CHECK_EQ(P.size(), size_t(1));
	HTS_CHECK(LoadGeoJsonOutline(R"({"type":"MultiPolygon","coordinates":[[[[68,8],[97,8],[97,37]]],[[[1,1],[2,1],[2,2]]]]})", P, Error));
	HTS_CHECK_EQ(P.size(), size_t(2));

	// no India in the file, bad text, bad geometry
	HTS_CHECK(!LoadGeoJsonOutline(R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"ADM0_A3":"NPL"},"geometry":{"type":"Polygon","coordinates":[[[1,1],[2,1],[2,2]]]}}]})", P, Error));
	HTS_CHECK(Error.find("no polygon of India") != std::string::npos);
	HTS_CHECK(P.empty());
	HTS_CHECK(!LoadGeoJsonOutline("{\"type\": ", P, Error));
	HTS_CHECK(!LoadGeoJsonOutline(R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"ADM0_A3":"IND"},"geometry":{"type":"Polygon","coordinates":[[[1],[2]]]}}]})", P, Error));
}

HTS_TEST(WorldData_OutlineFileReplacesThePlaceholderOnlyWhenItLooksLikeIndia)
{
	LoadedWorld L = MustLoadWorld();
	WorldMap& W = L.World;
	const size_t Before = W.Outline.size();
	std::string Error;
	// a country-sized square is not India
	HTS_CHECK(!ApplyOutlineFile(W, R"({"type":"Polygon","coordinates":[[[70,10],[71,10],[71,11],[70,11]]]})", Error));
	HTS_CHECK(Error.find("does not look like India") != std::string::npos);
	HTS_CHECK_EQ(W.Outline.size(), Before);
	// a polygon in the wrong hemisphere of the file (lat / lon swapped)
	HTS_CHECK(!ApplyOutlineFile(W, R"({"type":"Polygon","coordinates":[[[8,68],[8,97],[37,97],[37,68]]]})", Error));
	HTS_CHECK_EQ(W.Outline.size(), Before);
	// the real kind of file
	HTS_REQUIRE(ApplyOutlineFile(W, CountriesFile(), Error));
	HTS_CHECK(!W.bPlaceholderOutline);
	HTS_CHECK_EQ(W.Outline.size(), size_t(2));
	HTS_CHECK(W.OutlineSource.find("GeoJSON") == 0);
}

HTS_TEST(WorldData_RealOutlineFileIsReadWhenPresent)
{
	// Data/Raw/world/<file named in world_map.json>, once the producer has approved the download: the outline must load, look like India and hold every city and start area
	const LoadedWorld L = MustLoadWorld();
	std::string Text;
	if (L.World.OutlineFile.empty() || !ReadWholeFile(ProjectFile(L.World.OutlineFile), Text))
	{
		std::printf("    (no real outline file yet: %s; the typed placeholder is in use)\n", L.World.OutlineFile.c_str());
		return;
	}
	LoadedWorld R = MustLoadWorld();
	std::string Error;
	HTS_REQUIRE(ApplyOutlineFile(R.World, Text, Error));
	HTS_CHECK(!R.World.bPlaceholderOutline);
	for (const City& C : R.World.Cities)
		if (C.Name != "Kathmandu" && C.Name != "Mahendranagar") HTS_CHECK_MSG(InsideOrNear(R.World, C.Pos, 15.0), "city " + C.Name + " is not inside the real outline");
	for (const StartArea& A : R.World.Areas) HTS_CHECK_MSG(InsideOrNear(R.World, A.Pos, 15.0), "start area " + A.Id + " is not inside the real outline");
}
