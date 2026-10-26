#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "Jobs/Core/HtsJobsRoutes.h"
#include "TestSupport.h"
#include "World/Core/HtsWorldGeo.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsJobs;
using namespace HtsUiTest;

namespace
{
	/** A road as JSON: from_j, to_j and a straight line of Points stations from (X0,Y0,Z0) to (X1,Y1,Z1). */
	std::string RoadJson(int FromJ, int ToJ, double X0, double Y0, double Z0, double X1, double Y1, double Z1, int Points = 11)
	{
		std::string S, X, Y, Z;
		const double Length = std::sqrt((X1 - X0) * (X1 - X0) + (Y1 - Y0) * (Y1 - Y0));
		for (int I = 0; I < Points; ++I)
		{
			const double T = static_cast<double>(I) / (Points - 1);
			const char* Comma = I ? "," : "";
			S += Comma + std::to_string(Length * T); X += Comma + std::to_string(X0 + (X1 - X0) * T); Y += Comma + std::to_string(Y0 + (Y1 - Y0) * T); Z += Comma + std::to_string(Z0 + (Z1 - Z0) * T);
		}
		return "{\"from_j\":" + std::to_string(FromJ) + ",\"to_j\":" + std::to_string(ToJ) + ",\"n\":" + std::to_string(Points) + ",\"s\":[" + S + "],\"x\":[" + X + "],\"y\":[" + Y + "],\"z\":[" + Z + "]}";
	}

	/** A -- B -- C in a line (junctions 0, 1, 2) with a long direct road A--C, and a separate island D--E (junctions 3, 4). */
	std::string TinyGraph()
	{
		return "{\"format\":\"hts_road_graph\",\"junctions\":[{},{},{},{},{}],\"roads\":[" +
			RoadJson(0, 1, 0, 0, 0, 1000, 0, 0) + "," +            // road 0: A-B, flat, 1000 m
			RoadJson(1, 2, 1000, 0, 0, 3000, 0, 100) + "," +       // road 1: B-C, 2000 m, climbs 100 m
			RoadJson(0, 2, 0, 0, 0, 0, 4000, 100, 21) + "," +      // road 2: A-C direct but long (4000 m)
			RoadJson(3, 4, 10000, 10000, 0, 10500, 10000, 0) + "]}"; // road 3: an island
	}
}

HTS_TEST(Routes_TheShortestPathAndItsClimb)
{
	RoadGraph G;
	std::string Err;
	HTS_REQUIRE(LoadRoadGraph(TinyGraph(), G, Err));
	HTS_CHECK_EQ(G.Roads.size(), size_t(4)); HTS_CHECK_EQ(G.Junctions, 5);
	const Snap A = SnapToRoad(G, 0, 0, 100);                         // the start of road 0
	const Snap C = SnapToRoad(G, 3000, 0, 100);                      // the end of road 1
	HTS_REQUIRE(A.IsValid() && C.IsValid());
	const std::vector<PathCost> P = ShortestPaths(G, A, { C });
	HTS_REQUIRE(P.size() == 1 && P[0].bFound);
	HTS_CHECK_NEAR(P[0].LengthM, 3000.0, 1.0);                       // through B (1000 + 2000), not the 4000 m direct road
	HTS_CHECK_NEAR(P[0].UpM, 100.0, 1.0); HTS_CHECK_NEAR(P[0].DownM, 0.0, 1e-6);
	// the way back: the climb becomes a descent
	const std::vector<PathCost> Back = ShortestPaths(G, C, { A });
	HTS_REQUIRE(Back[0].bFound);
	HTS_CHECK_NEAR(Back[0].LengthM, 3000.0, 1.0); HTS_CHECK_NEAR(Back[0].UpM, 0.0, 1e-6); HTS_CHECK_NEAR(Back[0].DownM, 100.0, 1.0);
	HTS_CHECK(P[0].MaxGrade >= 100.0 / 2000.0 - 1e-9);                // the steepest road on the way: 100 m in 2000 m
}

HTS_TEST(Routes_PointsInTheMiddleOfRoads)
{
	RoadGraph G;
	std::string Err;
	HTS_REQUIRE(LoadRoadGraph(TinyGraph(), G, Err));
	const Snap Source = SnapToRoad(G, 400, 0, 50);                   // on road 0 at 400 m
	const Snap Target = SnapToRoad(G, 1600, 0, 50);                  // on road 1 at 600 m
	HTS_REQUIRE(Source.IsValid() && Target.IsValid());
	std::vector<PathCost> P = ShortestPaths(G, Source, { Target });
	HTS_REQUIRE(P[0].bFound);
	HTS_CHECK_NEAR(P[0].LengthM, 1200.0, 1.0);                       // 600 m to B and 600 m on
	HTS_CHECK_NEAR(P[0].UpM, 30.0, 1.0);                             // the first 30 % of the climb
	// two points on the same road: along the road, not round the junctions
	const Snap Near = SnapToRoad(G, 800, 0, 50);
	P = ShortestPaths(G, Source, { Near });
	HTS_CHECK(P[0].bFound); HTS_CHECK_NEAR(P[0].LengthM, 400.0, 1.0);
	// the same point
	P = ShortestPaths(G, Source, { Source });
	HTS_CHECK(P[0].bFound); HTS_CHECK_NEAR(P[0].LengthM, 0.0, 1e-6);
}

HTS_TEST(Routes_DisconnectedAndFarPoints)
{
	RoadGraph G;
	std::string Err;
	HTS_REQUIRE(LoadRoadGraph(TinyGraph(), G, Err));
	const Snap A = SnapToRoad(G, 0, 0, 100);
	const Snap Island = SnapToRoad(G, 10200, 10000, 100);
	HTS_REQUIRE(A.IsValid() && Island.IsValid());
	const std::vector<PathCost> P = ShortestPaths(G, A, { Island });
	HTS_CHECK(!P[0].bFound);                                         // no road joins them: no route, and it says so
	HTS_CHECK(!SnapToRoad(G, 50000, 50000, 500).IsValid());          // nothing near
	HTS_CHECK(!SnapToRoad(G, 0, 0, -1).IsValid());
	HTS_CHECK(ShortestPaths(G, Snap(), { A }).size() == 1 && !ShortestPaths(G, Snap(), { A })[0].bFound);   // an invalid start finds nothing
	HTS_CHECK(ShortestPaths(G, A, {}).empty());
}

HTS_TEST(Routes_BadGraphsAreRefusedWithAReason)
{
	RoadGraph G;
	std::string Err;
	HTS_CHECK(!LoadRoadGraph("", G, Err));
	HTS_CHECK(!LoadRoadGraph("{}", G, Err));
	HTS_CHECK(!LoadRoadGraph("{\"roads\":[{\"from_j\":0,\"to_j\":1,\"n\":3,\"s\":[0,1],\"x\":[0,1,2],\"y\":[0,0,0],\"z\":[0,0,0]}],\"junctions\":[{},{}]}", G, Err));   // s has 2 entries, n says 3
	HTS_CHECK(!LoadRoadGraph("{\"roads\":[{\"from_j\":0,\"to_j\":9,\"n\":2,\"s\":[0,1],\"x\":[0,1],\"y\":[0,0],\"z\":[0,0]}],\"junctions\":[{},{}]}", G, Err));        // junction 9 does not exist
	HTS_CHECK(!LoadRoadGraph("{\"roads\":[{\"from_j\":0,\"to_j\":1,\"n\":2,\"s\":[1,0],\"x\":[0,1],\"y\":[0,0],\"z\":[0,0]}],\"junctions\":[{},{}]}", G, Err));         // s goes down
	HTS_CHECK(!LoadRoadGraph("{\"roads\":[{\"from_j\":0,\"to_j\":1,\"n\":1,\"s\":[0],\"x\":[0],\"y\":[0],\"z\":[0]}],\"junctions\":[{},{}]}", G, Err));                // one station
	HTS_CHECK_MSG(!Err.empty(), "no reason given");
	HTS_CHECK(!LoadRoadGraph("{\"roads\":[{\"from_j\":0,\"to_j\":1,\"n\":2,\"s\":[0,1e999],\"x\":[0,1],\"y\":[0,0],\"z\":[0,0]}],\"junctions\":[{},{}]}", G, Err));      // not finite
}

HTS_TEST(Routes_TheRealGraphFormatLoads)
{
	// the small graph the traffic plugin tests with: its own writer made it, so it has every field of the schema
	std::string Text;
	const std::string Path = ProjectFile("Plugins/HtsTraffic/Tests/data/mini_graph.json");
	if (!ReadWholeFile(Path, Text)) { HTS_FAIL("cannot read " + Path); return; }
	RoadGraph G;
	std::string Err;
	if (!LoadRoadGraph(Text, G, Err)) { HTS_FAIL("mini_graph.json: " + Err); return; }
	HTS_CHECK(G.Roads.size() >= 3); HTS_CHECK(G.Junctions >= 1);
	for (const RoadGraph::Road& R : G.Roads) { HTS_CHECK(R.S.size() >= 2); HTS_CHECK(R.S.back() > 0.0); }
}

HTS_TEST(Routes_PathsBecomeRealRoutes)
{
	PathCost P;
	P.bFound = true; P.LengthM = 2000.0; P.UpM = 166.0; P.DownM = 4.0; P.MaxGrade = 0.2;
	const Route R = ToRealRoute("a", "b", P, 19.0, 10.0);
	HTS_CHECK_NEAR(R.Km, 38.0, 1e-9);                                  // 2000 game metres are 38 km
	HTS_CHECK_NEAR(R.ClimbUpM, 1660.0, 1e-9); HTS_CHECK_NEAR(R.ClimbDownM, 40.0, 1e-9);
	HTS_CHECK_NEAR(R.MaxGradePct, 0.2 * 10.0 / 19.0 * 100.0, 1e-9);   // the game's slope is steeper than the real one by 1.9
	HTS_CHECK_EQ(R.A, std::string("a")); HTS_CHECK_EQ(R.B, std::string("b"));
}

// ------------------------------------------------------------------------------------------------ the tool

/** A tool: builds Data/Jobs/routes.json from the road network. Run: run_tests.bat --filter Debug_BuildRoutes --set build_routes=1 [--set graph=<road_graph.json>] [--set out=<routes.json>] [--set maxsnap=<real metres>] */
HTS_TEST(Debug_BuildRoutes)
{
	if (HtsTest::Setting("build_routes") != "1") return;
	const std::string GraphPath = HtsTest::Setting("graph", ProjectFile("Data/Generated/uttarakhand/road_graph.json"));
	const std::string OutPath = HtsTest::Setting("out", ProjectFile("Data/Jobs/routes.json"));
	const double MaxSnapReal = std::atof(HtsTest::Setting("maxsnap", "2500").c_str());   // real metres between a place and its road
	std::string GraphText, Err;
	if (!ReadWholeFile(GraphPath, GraphText)) { HTS_FAIL("cannot read " + GraphPath); return; }
	RoadGraph G;
	if (!LoadRoadGraph(GraphText, G, Err)) { HTS_FAIL("road graph: " + Err); return; }
	GraphText.clear(); GraphText.shrink_to_fit();
	JobData D;
	if (!D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err)) { HTS_FAIL("places: " + Err); return; }
	const double HScale = 19.0, VScale = 10.0;
	HtsWorld::RegionFrame Frame;
	Frame.Lat0 = 29.95; Frame.Lon0 = 79.3; Frame.HScale = HScale; Frame.VScale = VScale;
	std::printf("road graph: %zu roads, %d junctions\n", G.Roads.size(), G.Junctions);
	std::vector<Snap> Snaps;
	for (const Place& P : D.Places())
	{
		const HtsWorld::Vec2 XY = Frame.ToGame(HtsWorld::LatLon{ P.Lat, P.Lon });
		const Snap S = SnapToRoad(G, XY.X, XY.Y, MaxSnapReal / HScale);
		Snaps.push_back(S);
		std::printf("  %-22s game (%8.0f, %8.0f)  %s", P.Id.c_str(), XY.X, XY.Y, S.IsValid() ? "" : "NO ROAD NEAR");
		if (S.IsValid()) std::printf("road %d station %d, %.0f m real from the place\n", S.Road, S.Station, S.DistM * HScale);
		else std::printf("\n");
	}
	HtsWorld::JsonWriter W;
	W.BeginObject().Key("version").Int(1).Key("unit").Str("km, real metres").Key("source").Str(GraphPath).Key("routes").BeginArray();
	int Pairs = 0, Missing = 0;
	for (size_t I = 0; I < D.Places().size(); ++I)
	{
		if (!Snaps[I].IsValid()) continue;
		std::vector<Snap> Targets;
		for (size_t J = 0; J < D.Places().size(); ++J) Targets.push_back(J > I ? Snaps[J] : Snap());
		const std::vector<PathCost> Paths = ShortestPaths(G, Snaps[I], Targets);
		for (size_t J = I + 1; J < D.Places().size(); ++J)
		{
			if (!Snaps[J].IsValid()) continue;
			if (!Paths[J].bFound) { ++Missing; std::printf("  no road: %s - %s\n", D.Places()[I].Id.c_str(), D.Places()[J].Id.c_str()); continue; }
			const Route R = ToRealRoute(D.Places()[I].Id, D.Places()[J].Id, Paths[J], HScale, VScale);
			W.BeginObject().Key("a").Str(R.A).Key("b").Str(R.B).Key("km").Num(std::round(R.Km * 100.0) / 100.0).Key("climb_up_m").Num(std::round(R.ClimbUpM)).Key("climb_down_m").Num(std::round(R.ClimbDownM))
				.Key("max_grade_pct").Num(std::round(R.MaxGradePct * 10.0) / 10.0).EndObject();
			++Pairs;
		}
	}
	W.EndArray().EndObject();
	std::printf("%d routes written to %s, %d pairs with no road\n", Pairs, OutPath.c_str(), Missing);
	std::FILE* F = std::fopen(OutPath.c_str(), "wb");
	if (!F) { HTS_FAIL("cannot write " + OutPath); return; }
	std::fwrite(W.Output().data(), 1, W.Output().size(), F);
	std::fclose(F);

	// the yards: where each place is on the road of the game map (the arrival zone of a job, the pump of a station)
	HtsWorld::JsonWriter Y;
	Y.BeginObject().Key("version").Int(1).Key("unit").Str("game metres, real metres").Key("source").Str(GraphPath).Key("yards").BeginArray();
	for (size_t I = 0; I < D.Places().size(); ++I)
	{
		if (!Snaps[I].IsValid()) continue;
		const RoadGraph::Road& Road = G.Roads[static_cast<size_t>(Snaps[I].Road)];
		const size_t K = static_cast<size_t>(Snaps[I].Station);
		Y.BeginObject().Key("id").Str(D.Places()[I].Id).Key("x").Num(std::round(Road.X[K] * 10.0) / 10.0).Key("y").Num(std::round(Road.Y[K] * 10.0) / 10.0).Key("z").Num(std::round(Road.Z[K] * 100.0) / 100.0)
			.Key("alt_m").Num(std::round(Road.Z[K] * VScale)).Key("road_dist_m").Num(std::round(Snaps[I].DistM * HScale)).EndObject();
	}
	Y.EndArray().EndObject();
	const std::string YardsPath = HtsTest::Setting("yards", ProjectFile("Data/Jobs/yards.json"));
	std::FILE* YF = std::fopen(YardsPath.c_str(), "wb");
	if (!YF) { HTS_FAIL("cannot write " + YardsPath); return; }
	std::fwrite(Y.Output().data(), 1, Y.Output().size(), YF);
	std::fclose(YF);
	std::printf("yards written to %s\n", YardsPath.c_str());
}
