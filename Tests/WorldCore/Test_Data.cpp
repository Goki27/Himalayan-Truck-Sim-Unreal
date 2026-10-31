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

	/** India's rings on the plane of the map, made once for a test. */
	struct IndiaPlane
	{
		std::vector<std::vector<Vec2>> Rings;
		explicit IndiaPlane(const WorldMap& W)
		{
			for (const Polygon& P : W.Outline)
			{
				std::vector<Vec2> R;
				for (const LatLon& L : P.Outer) R.push_back(W.Projection.Forward(L));
				Rings.push_back(std::move(R));
			}
		}
		bool Inside(const Vec2& P) const
		{
			for (const std::vector<Vec2>& R : Rings)
				if (PointInRing(R, P)) return true;
			return false;
		}
		/** Inside, or within Km kilometres of a coast or border. */
		bool InsideOrNear(const Vec2& P, double Km) const
		{
			if (Inside(P)) return true;
			for (const std::vector<Vec2>& R : Rings)
				if (DistanceToRing(R, P) <= Km * 1000.0) return true;
			return false;
		}
	};

	/** A little Natural Earth style countries file: India (two polygons, the first with a hole), Nepal and a third country; the names are in ADMIN. Rings are [lon, lat]. */
	const char* CountriesFile()
	{
		return R"({"type":"FeatureCollection","features":[
		  {"type":"Feature","properties":{"ADMIN":"Nepal","ADM0_A3":"NPL"},"geometry":{"type":"Polygon","coordinates":[[[81,28],[88,28],[88,30],[81,30],[81,28]]]}},
		  {"type":"Feature","properties":{"ADMIN":"India","ADM0_A3":"IND","ISO_A3":"IND","NAME":"India"},"geometry":{"type":"MultiPolygon","coordinates":[
		     [[[68,8],[97,8],[97,37],[68,37],[68,8]],[[80,20],[82,20],[82,22],[80,22],[80,20]]],
		     [[[92,11],[93,11],[93,13],[92,13],[92,11]]]]}},
		  {"type":"Feature","properties":{"ADMIN":"Atlantis"},"geometry":{"type":"Polygon","coordinates":[[[70,40],[90,40],[90,45],[70,45],[70,40]]]}}]})";
	}
}

HTS_TEST(WorldData_FileLoadsAndHasWhatTheScreenNeeds)
{
	const LoadedWorld L = MustLoadWorld();
	const WorldMap& W = L.World;
	HTS_CHECK(!W.Outline.empty());
	size_t Tier1 = 0;
	for (const City& C : W.Cities) Tier1 += C.Tier == 1 ? 1 : 0;
	HTS_CHECK_MSG(Tier1 >= 45 && Tier1 <= 70, "about 50 major cities, got " + std::to_string(Tier1));
	HTS_CHECK_EQ(W.Regions.size(), size_t(4));
	for (const char* Id : { "uttarakhand", "himachal", "ladakh", "nepal_west" }) HTS_CHECK_MSG(W.FindRegion(Id) >= 0, std::string("region missing: ") + Id);
	HTS_CHECK(W.Regions[static_cast<size_t>(W.FindRegion("uttarakhand"))].bPlayable);
	for (const char* Id : { "himachal", "ladakh", "nepal_west" }) HTS_CHECK(!W.Regions[static_cast<size_t>(W.FindRegion(Id))].bPlayable);
	// exactly the three towns of the producer, all open from the beginning, each with the line the pin shows
	HTS_REQUIRE(PinnedAreas(W) == 3);      // R1d: the corridor's Almora is a variant, not a fourth pin
	for (const char* Id : { "almora", "nainital", "haldwani" })
	{
		const int I = W.FindArea(Id);
		HTS_REQUIRE(I >= 0);
		const StartArea& A = W.Areas[static_cast<size_t>(I)];
		HTS_CHECK_EQ(A.Unlock, std::string("open"));
		HTS_CHECK_EQ(A.Region, std::string("uttarakhand"));
		HTS_CHECK_MSG(!A.Drive.empty() && A.Drive.size() < 80, "the pin of " + A.Name + " needs a short line about what you drive there");
		HTS_CHECK(!A.Blurb.empty());
	}
	HTS_CHECK_EQ(W.Home.Region, std::string("uttarakhand"));
	HTS_CHECK(W.Home.Zoom >= 1.5 && W.Home.Zoom <= 5.0);   // slightly zoomed in
	HTS_CHECK(!W.Credits.empty());
}

HTS_TEST(WorldData_HasNoProblems)
{
	const LoadedWorld L = MustLoadWorld();
	for (const std::string& P : ValidateWorldMap(L.World)) HTS_FAIL(P);
	for (const std::string& P : ValidateOutline(L.World)) HTS_FAIL(P);
	for (const std::string& P : ValidateRules(L.World, L.Rules)) HTS_FAIL(P);
}

HTS_TEST(WorldData_RegionsAreTheSquaresOfRegionsJson)
{
	// regions.json is the master of every region centre; the squares on the map follow it. When it changes this fails: Debug_PrintRegions prints the right lines.
	const LoadedWorld L = MustLoadWorld(false);
	Json Master;
	std::string Error;
	HTS_REQUIRE(ParseJson(MustReadProjectFile("Data/Regions/regions.json"), Master, Error));
	HTS_CHECK_NEAR(Master.NumberOr("h_scale", 0), 1.0, 0.0);      // R1 (31 Oct 2026): the world is 1:1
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
		const std::array<LatLon, 4> C = RegionFrame{ Centre->NumberAt(0), Centre->NumberAt(1), Master.NumberOr("h_scale", 19.0), Master.NumberOr("v_scale", 10.0), Master.NumberOr("half_extent_m", 8128.0 * Master.NumberOr("h_scale", 19.0)) }.Corners();
		for (size_t K = 0; K < 4; ++K)
		{
			HTS_CHECK_NEAR(R.Corners[K].Lat, C[K].Lat, 2e-6);
			HTS_CHECK_NEAR(R.Corners[K].Lon, C[K].Lon, 2e-6);
		}
	}
}

/** Prints the centre and corners of every region of regions.json for world_map.json: --filter Debug_PrintRegions --set print=regions. */
/** R1 (31 Oct 2026, the real-scale directive): the world is 1:1 and both files say so from ONE source: regions.json is the master (h_scale 1, v_scale 1, the region square's
 *  half extent 154,432 m, the tile 32,512 m = the corridor square, a tile anchor per region), world_map.json carries the same scales and half extent, and the squares test above
 *  keeps every centre and corner equal. */
HTS_TEST(WorldData_OneToOne)
{
	Json Master, Map;
	std::string Error;
	HTS_REQUIRE(ParseJson(MustReadProjectFile("Data/Regions/regions.json"), Master, Error));
	HTS_REQUIRE(ParseJson(MustReadProjectFile("Data/World/world_map.json"), Map, Error));
	HTS_CHECK_NEAR(Master.NumberOr("h_scale", 0), 1.0, 0.0);
	HTS_CHECK_NEAR(Master.NumberOr("v_scale", 0), 1.0, 0.0);
	HTS_CHECK_NEAR(Master.NumberOr("half_extent_m", 0), 154432.0, 1e-6);
	HTS_CHECK_NEAR(Master.NumberOr("tile_m", 0), 32512.0, 1e-6);
	HTS_CHECK_NEAR(Map.NumberOr("h_scale", 0), 1.0, 0.0);
	HTS_CHECK_NEAR(Map.NumberOr("v_scale", 0), 1.0, 0.0);
	HTS_CHECK_NEAR(Map.NumberOr("half_extent_m", 0), 154432.0, 1e-6);
	const Json* Regions = Master.Find("regions");
	HTS_REQUIRE(Regions != nullptr);
	for (size_t I = 0; I < Regions->Keys.size(); ++I)
	{
		const Json* Anchor = Regions->Items[I].Find("tile_anchor");
		HTS_CHECK_MSG(Anchor != nullptr && Anchor->Size() == 2, "region " + Regions->Keys[I] + ": tile_anchor [lat, lon] missing (the centre of tile 0, 0)");
		if (!Anchor || Anchor->Items.size() != 2) continue;
		// the anchor lies inside the region square (the tiles are offsets from it in the region's frame)
		const Json* Centre = Regions->Items[I].Find("center");
		HTS_REQUIRE(Centre != nullptr);
		const RegionFrame F{ Centre->NumberAt(0), Centre->NumberAt(1), 1.0, 1.0, Master.NumberOr("half_extent_m", 0) };
		const Vec2 A = F.ToGame(LatLon{ Anchor->NumberAt(0), Anchor->NumberAt(1) });
		HTS_CHECK_MSG(F.Contains(A.X, A.Y), "region " + Regions->Keys[I] + ": the tile anchor lies outside the region square");
	}
	// the world the game loads carries the same frame
	const LoadedWorld L = MustLoadWorld(false);
	for (const Region& R : L.World.Regions)
	{
		HTS_CHECK_NEAR(R.Frame.HScale, 1.0, 0.0);
		HTS_CHECK_NEAR(R.Frame.HalfExtentM, 154432.0, 1e-6);
	}
	// the start areas are spots of the Kumaon 1:19 network (uk71) until the corridor has its own: each carries that map's compression, and the world reads its spot with it
	for (const StartArea& A : L.World.Areas)
	{
		const bool bCorridor = A.Network == "ar_square";      // R1d: the 1:1 corridor map has its own frame origin; the Kumaon spots keep 19 / 10
		HTS_CHECK_MSG(bCorridor ? (A.HScale == 1.0 && A.VScale == 1.0 && A.FrameLat != 0.0) : (A.HScale == 19.0 && A.VScale == 10.0), "start area " + A.Id + ": a Kumaon spot carries its map's 1:19 compression (h_scale 19, v_scale 10); a corridor spot 1 / 1 with its frame origin");
		const RegionFrame F = L.World.FrameOf(A);
		HTS_CHECK_NEAR(F.HScale, bCorridor ? 1.0 : 19.0, 0.0);
		HTS_CHECK_NEAR(F.HalfExtentM, 154432.0, 1e-6);
		HTS_CHECK(DistanceKm(A.Pos, F.ToLatLon(A.X, A.Y)) <= 6.0);
	}
}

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
		const RegionFrame F{ E.Find("center")->NumberAt(0), E.Find("center")->NumberAt(1), Master.NumberOr("h_scale", 19.0), Master.NumberOr("v_scale", 10.0), Master.NumberOr("half_extent_m", 8128.0 * Master.NumberOr("h_scale", 19.0)) };
		const std::array<LatLon, 4> C = F.Corners();
		std::printf("     {\"id\": \"%s\", ...\n     \"center\": {\"lat\": %s, \"lon\": %s},\n     \"corners\": [", Regions->Keys[I].c_str(), HtsTest::Show(F.Lat0).c_str(), HtsTest::Show(F.Lon0).c_str());
		for (size_t K = 0; K < 4; ++K) std::printf("{\"lat\": %.6f, \"lon\": %.6f}%s", C[K].Lat, C[K].Lon, K < 3 ? ", " : "],\n");
	}
}

HTS_TEST(WorldData_CitiesAndStartAreasLieInIndia)
{
	const LoadedWorld L = MustLoadWorld();
	const IndiaPlane India(L.World);
	const std::set<std::string> Abroad = { "Kathmandu", "Mahendranagar" };
	for (const City& C : L.World.Cities)
	{
		if (Abroad.count(C.Name)) continue;
		HTS_CHECK_MSG(India.InsideOrNear(L.World.Projection.Forward(C.Pos), 15.0), "city " + C.Name + " is not inside the outline of India");   // a coast of 10 m scale is good to a few km
	}
	for (const std::string& Name : Abroad)
		for (const City& C : L.World.Cities)
			if (C.Name == Name) HTS_CHECK_MSG(!India.Inside(L.World.Projection.Forward(C.Pos)), "city " + Name + " lies inside India");
	// the towns and their spots are well inside, not on a border
	for (const StartArea& A : L.World.Areas)
	{
		HTS_CHECK_MSG(India.Inside(L.World.Projection.Forward(A.Pos)), "the town of " + A.Name + " is not inside the outline of India");
		HTS_CHECK_MSG(India.Inside(L.World.Projection.Forward(L.World.FrameOf(A).ToLatLon(A.X, A.Y))), "the spot of " + A.Name + " is not inside the outline of India");
	}
	// a lat / lon that was typed the wrong way round is far outside
	HTS_CHECK(!India.InsideOrNear(L.World.Projection.Forward(LatLon{ 77.2090, 28.6139 }), 15.0));
}

/** The outline is the depiction of India that the Survey of India publishes (Natural Earth "India point of view"): Jammu and Kashmir, Ladakh with Aksai Chin and Gilgit-Baltistan, and Arunachal Pradesh lie inside it, the capitals of the neighbours outside. A file with other borders fails here. */
HTS_TEST(WorldData_TheOutlineIsTheSurveyOfIndiaDepiction)
{
	const LoadedWorld L = MustLoadWorld();
	const IndiaPlane India(L.World);
	struct Place { const char* Name; double Lat, Lon; bool bInside; };
	const Place Places[] = {
		{ "Leh", 34.153, 77.577, true }, { "Srinagar", 34.084, 74.797, true }, { "Gilgit", 35.921, 74.308, true }, { "Aksai Chin", 35.0, 79.5, true },
		{ "Tawang", 27.586, 91.859, true }, { "Itanagar", 27.084, 93.605, true },
		{ "Kathmandu", 27.717, 85.324, false }, { "Thimphu", 27.473, 89.639, false }, { "Dhaka", 23.810, 90.412, false },
		{ "Islamabad", 33.684, 73.048, false }, { "Lhasa", 29.650, 91.100, false }, { "Colombo", 6.927, 79.861, false } };
	for (const Place& P : Places)
		HTS_CHECK_MSG(India.Inside(L.World.Projection.Forward(LatLon{ P.Lat, P.Lon })) == P.bInside, std::string(P.Name) + (P.bInside ? " must lie inside the outline of India" : " must lie outside the outline of India"));
}

HTS_TEST(WorldData_CitiesAreSane)
{
	const LoadedWorld L = MustLoadWorld(false);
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
	// known places: a few cities against their well-known coordinates (to 0.06 degree)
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
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "outside the square"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[0].Pos.Lat += 0.2;   // the town moves 22 km away from its spot
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "km from its town"));
	}
	{
		WorldMap W = Good.World;
		W.Areas[0].Pos = LatLon{ 40.0, 79.3 };   // a town beyond the square of the region
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "the town lies outside the square"));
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
		W.Home.Region = "atlantis";
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "home names the unknown region"));
		W = Good.World;
		W.Home.Zoom = 0.5;
		HTS_CHECK(HasProblem(ValidateWorldMap(W), "home.zoom"));
	}
	{
		WorldMap W = Good.World;
		W.Outline.clear();
		HTS_CHECK(HasProblem(ValidateOutline(W), "no polygon"));
		W = Good.World;
		W.Neighbours[0].Polys[0].Outer.resize(2);
		HTS_CHECK(HasProblem(ValidateOutline(W), "fewer than three points"));
		W = Good.World;
		W.Outline[0].Outer[0].Lat = 95.0;
		HTS_CHECK(HasProblem(ValidateOutline(W), "outside the globe"));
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
	HTS_CHECK(!LoadWorldMap("{\"version\": 1}", W, Error));   // no outline file
	HTS_CHECK(Error.find("outline.file") != std::string::npos);
	HTS_CHECK(LoadWorldMap(Text, W, Error));   // the real one loads without its outline polygons: LoadOutline reads those
	HTS_CHECK(W.Outline.empty());
}

HTS_TEST(WorldData_GeoJsonCountriesArePickedByName)
{
	std::vector<CountryPolygons> C;
	std::string Error;
	HTS_REQUIRE(LoadGeoJsonCountries(CountriesFile(), { "India", "Nepal" }, C, Error));
	HTS_REQUIRE(C.size() == 2);
	HTS_CHECK_EQ(C[0].Name, std::string("India"));
	HTS_REQUIRE(C[0].Polys.size() == 2);
	HTS_CHECK_EQ(C[0].Polys[0].Outer.size(), size_t(5));
	HTS_CHECK_EQ(C[0].Polys[0].Holes.size(), size_t(1));
	HTS_CHECK_EQ(C[0].Polys[1].Holes.size(), size_t(0));
	HTS_CHECK_NEAR(C[0].Polys[0].Outer[2].Lon, 97.0, 0.0);   // GeoJSON is [lon, lat]
	HTS_CHECK_NEAR(C[0].Polys[0].Outer[2].Lat, 37.0, 0.0);
	HTS_CHECK_NEAR(C[0].Polys[1].Outer[0].Lon, 92.0, 0.0);
	HTS_CHECK_EQ(C[1].Name, std::string("Nepal"));
	HTS_CHECK_EQ(C[1].Polys.size(), size_t(1));
	// the name is looked for in NAME when there is no ADMIN
	HTS_CHECK(LoadGeoJsonCountries(R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"NAME":"India"},"geometry":{"type":"Polygon","coordinates":[[[68,8],[97,8],[97,37]]]}}]})", { "India" }, C, Error));

	// a name that is not in the file, bad text, a file that is no collection, a polygon that cannot be read
	HTS_CHECK(!LoadGeoJsonCountries(CountriesFile(), { "India", "Wakanda" }, C, Error));
	HTS_CHECK(Error.find("Wakanda") != std::string::npos);
	HTS_CHECK(C.empty());
	HTS_CHECK(!LoadGeoJsonCountries("{\"type\": ", { "India" }, C, Error));
	HTS_CHECK(Error.find("line ") != std::string::npos);
	HTS_CHECK(!LoadGeoJsonCountries(R"({"type":"Polygon","coordinates":[[[1,1],[2,1],[2,2]]]})", { "India" }, C, Error));
	HTS_CHECK(!LoadGeoJsonCountries(R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"ADMIN":"India"},"geometry":{"type":"Polygon","coordinates":[[[1],[2]]]}}]})", { "India" }, C, Error));
}

HTS_TEST(WorldData_TheOutlineLoadsOnlyWhenItLooksLikeIndia)
{
	WorldMap W;
	W.OutlineCountry = "India";
	W.NeighbourNames = { "Nepal" };
	std::string Error;
	// a country-sized square is not India: the world is left as it was
	HTS_CHECK(!LoadOutline(W, R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"ADMIN":"India"},"geometry":{"type":"Polygon","coordinates":[[[70,10],[71,10],[71,11],[70,11]]]}},)"
		R"({"type":"Feature","properties":{"ADMIN":"Nepal"},"geometry":{"type":"Polygon","coordinates":[[[81,28],[88,28],[88,30]]]}}]})", Error));
	HTS_CHECK(Error.find("does not look like India") != std::string::npos);
	HTS_CHECK(W.Outline.empty() && W.Neighbours.empty());
	// latitude and longitude the wrong way round
	HTS_CHECK(!LoadOutline(W, R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"ADMIN":"India"},"geometry":{"type":"Polygon","coordinates":[[[8,68],[8,97],[37,97],[37,68]]]}},)"
		R"({"type":"Feature","properties":{"ADMIN":"Nepal"},"geometry":{"type":"Polygon","coordinates":[[[81,28],[88,28],[88,30]]]}}]})", Error));
	// the right kind of file
	HTS_REQUIRE(LoadOutline(W, CountriesFile(), Error));
	HTS_CHECK_EQ(W.Outline.size(), size_t(2));
	HTS_REQUIRE(W.Neighbours.size() == 1);
	HTS_CHECK_EQ(W.Neighbours[0].Name, std::string("Nepal"));
	// a neighbour that the file lacks is an error, nothing half loaded
	WorldMap V;
	V.NeighbourNames = { "Nepal", "Wakanda" };
	HTS_CHECK(!LoadOutline(V, CountriesFile(), Error));
	HTS_CHECK(V.Outline.empty());
}
