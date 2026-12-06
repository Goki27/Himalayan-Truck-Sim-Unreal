#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <queue>
#include <string>
#include <vector>

#include "Jobs/Core/HtsJobsRoutes.h"
#include "TestSupport.h"
#include "UI/Core/HtsUiAtlas.h"
#include "World/Core/HtsWorldGeo.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsJobs;
using namespace HtsUiTest;

namespace
{
	struct PathPoint
	{
		double X, Y;
	};

	/** The stations of a road from index A to index B (either direction), game metres. */
	void AppendStations(const RoadGraph::Road& R, int A, int B, std::vector<PathPoint>& Out)
	{
		const int Step = A <= B ? 1 : -1;
		for (int I = A;; I += Step)
		{
			Out.push_back(PathPoint{ R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)] });
			if (I == B) break;
		}
	}

	/** The road from the end that lies nearer to the last point (the junction just reached), up to Last (default: the whole road). Does not trust the FromJ / ToJ order to be the station order. */
	void AppendFrom(const RoadGraph::Road& R, std::vector<PathPoint>& Out, int Last = -1)
	{
		const int N = static_cast<int>(R.S.size());
		const auto D2 = [&](int I) { return std::hypot(R.X[static_cast<size_t>(I)] - Out.back().X, R.Y[static_cast<size_t>(I)] - Out.back().Y); };
		const bool bForward = D2(0) <= D2(N - 1);
		if (Last < 0) AppendStations(R, bForward ? 0 : N - 1, bForward ? N - 1 : 0, Out);
		else AppendStations(R, bForward ? 0 : N - 1, Last, Out);
	}

	/** The road path between two road points as game metres of x, y: the shortest over the junctions (roads are two-way, as in HtsJobsRoutes). Empty when they are not joined. */
	std::vector<PathPoint> PathBetween(const RoadGraph& G, const Snap& From, const Snap& To)
	{
		std::vector<PathPoint> Out;
		const RoadGraph::Road& RA = G.Roads[static_cast<size_t>(From.Road)];
		const RoadGraph::Road& RB = G.Roads[static_cast<size_t>(To.Road)];
		const auto Len = [](const RoadGraph::Road& R) { return R.S.back(); };
		const double SA = RA.S[static_cast<size_t>(From.Station)], SB = RB.S[static_cast<size_t>(To.Station)];

		// junction graph
		struct Edge { int To, Road; double Len; };
		std::vector<std::vector<Edge>> Adj(static_cast<size_t>(G.Junctions));
		for (size_t R = 0; R < G.Roads.size(); ++R)
		{
			const RoadGraph::Road& Rd = G.Roads[R];
			if (Rd.FromJ < 0 || Rd.ToJ < 0 || Rd.FromJ >= G.Junctions || Rd.ToJ >= G.Junctions || Rd.S.size() < 2) continue;
			Adj[static_cast<size_t>(Rd.FromJ)].push_back({ Rd.ToJ, static_cast<int>(R), Len(Rd) });
			Adj[static_cast<size_t>(Rd.ToJ)].push_back({ Rd.FromJ, static_cast<int>(R), Len(Rd) });
		}
		// Dijkstra from the two ends of the start road
		std::vector<double> Dist(static_cast<size_t>(G.Junctions), 1e30);
		std::vector<int> PrevJ(static_cast<size_t>(G.Junctions), -1), PrevRoad(static_cast<size_t>(G.Junctions), -1);
		using Item = std::pair<double, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> Q;
		const auto Seed = [&](int J, double D) { if (J >= 0 && J < G.Junctions && D < Dist[static_cast<size_t>(J)]) { Dist[static_cast<size_t>(J)] = D; Q.emplace(D, J); } };
		Seed(RA.FromJ, SA);
		Seed(RA.ToJ, Len(RA) - SA);
		while (!Q.empty())
		{
			const auto [D, J] = Q.top();
			Q.pop();
			if (D > Dist[static_cast<size_t>(J)]) continue;
			for (const Edge& E : Adj[static_cast<size_t>(J)])
				if (D + E.Len < Dist[static_cast<size_t>(E.To)]) { Dist[static_cast<size_t>(E.To)] = D + E.Len; PrevJ[static_cast<size_t>(E.To)] = J; PrevRoad[static_cast<size_t>(E.To)] = E.Road; Q.emplace(D + E.Len, E.To); }
		}
		// the end: via which junction of the target road, or straight along the same road
		const double Direct = From.Road == To.Road ? std::fabs(SA - SB) : 1e30;
		const double ViaFrom = RB.FromJ >= 0 && RB.FromJ < G.Junctions ? Dist[static_cast<size_t>(RB.FromJ)] + SB : 1e30;
		const double ViaTo = RB.ToJ >= 0 && RB.ToJ < G.Junctions ? Dist[static_cast<size_t>(RB.ToJ)] + (Len(RB) - SB) : 1e30;
		if (Direct <= ViaFrom && Direct <= ViaTo)
		{
			if (Direct >= 1e29) return Out;
			AppendStations(RA, From.Station, To.Station, Out);
			return Out;
		}
		const bool bViaFrom = ViaFrom <= ViaTo;
		const int EndJ = bViaFrom ? RB.FromJ : RB.ToJ;
		// the junction chain back to the start road's end
		std::vector<int> Js, Rs;   // junctions, and the road that reached each of them
		for (int J = EndJ; J >= 0; J = PrevJ[static_cast<size_t>(J)]) { Js.push_back(J); Rs.push_back(PrevRoad[static_cast<size_t>(J)]); }
		std::reverse(Js.begin(), Js.end()); std::reverse(Rs.begin(), Rs.end());
		const int StartJ = Js.front();
		// leave the start road towards StartJ
		if (StartJ == RA.FromJ && (StartJ != RA.ToJ || SA <= Len(RA) - SA)) AppendStations(RA, From.Station, 0, Out);
		else AppendStations(RA, From.Station, static_cast<int>(RA.S.size()) - 1, Out);
		for (size_t I = 1; I < Js.size(); ++I)
		{
			const RoadGraph::Road& R = G.Roads[static_cast<size_t>(Rs[I])];
			AppendFrom(R, Out);
		}
		AppendFrom(RB, Out, To.Station);
		return Out;
	}
}

/** A tool: bakes Data/Ui/job_routes.json, the road path of every pair of Data/Jobs/routes.json, from the real road network (about 100 m accuracy after simplifying).
 *  Run: run_tests.bat --filter Debug_BuildJobRoutes --set build_job_routes=1 [--set graph=<road_graph.json>] [--set out=<job_routes.json>] */
HTS_TEST(Debug_BuildJobRoutes)
{
	if (HtsTest::Setting("build_job_routes") != "1") return;
	const std::string GraphPath = HtsTest::Setting("graph", ProjectFile("Data/Generated/uttarakhand/road_graph.json"));
	const std::string OutPath = HtsTest::Setting("out", ProjectFile("Data/Ui/job_routes.json"));
	std::string Text, Err;
	if (!ReadWholeFile(GraphPath, Text)) { HTS_FAIL("cannot read " + GraphPath); return; }
	RoadGraph G;
	if (!LoadRoadGraph(Text, G, Err)) { HTS_FAIL("road graph: " + Err); return; }
	Text.clear(); Text.shrink_to_fit();
	JobData D;
	if (!D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err) || !D.LoadRoutes(MustReadProjectFile("Data/Jobs/routes.json"), Err)) { HTS_FAIL("jobs data: " + Err); return; }
	const double HScale = 19.0, MaxSnapReal = 2500.0, SimplifyGameM = 6.0;   // the same frame and snap distance as Debug_BuildRoutes; 6 game metres = 114 real metres
	HtsWorld::RegionFrame Frame;
	Frame.Lat0 = 29.95; Frame.Lon0 = 79.3; Frame.HScale = HScale; Frame.VScale = 10.0;
	HtsWorld::JsonWriter W;
	W.BeginObject().Key("version").Int(1).Key("unit").Str("degrees; path along the real road network, simplified to about 115 m").Key("source").Str("road_graph.json via Debug_BuildJobRoutes").Key("routes").BeginArray();
	int Written = 0, Failed = 0;
	size_t Points = 0;
	for (const Route& R : D.Routes())
	{
		const Place* A = D.FindPlace(R.A); const Place* B = D.FindPlace(R.B);
		if (!A || !B) { ++Failed; continue; }
		const HtsWorld::Vec2 Xa = Frame.ToGame(HtsWorld::LatLon{ A->Lat, A->Lon }), Xb = Frame.ToGame(HtsWorld::LatLon{ B->Lat, B->Lon });
		const Snap Sa = SnapToRoad(G, Xa.X, Xa.Y, MaxSnapReal / HScale), Sb = SnapToRoad(G, Xb.X, Xb.Y, MaxSnapReal / HScale);
		if (!Sa.IsValid() || !Sb.IsValid()) { ++Failed; std::printf("  no snap %s|%s\n", R.A.c_str(), R.B.c_str()); continue; }
		const std::vector<PathPoint> Path = PathBetween(G, Sa, Sb);
		if (Path.size() < 2) { ++Failed; std::printf("  no path %s|%s\n", R.A.c_str(), R.B.c_str()); continue; }
		std::vector<HtsUi::Atlas::Pt> Line;
		for (const PathPoint& P : Path) Line.push_back({ P.X, P.Y });
		const std::vector<HtsUi::Atlas::Pt> Simple = HtsUi::Atlas::Simplify(Line, SimplifyGameM);
		W.BeginObject().Key("a").Str(R.A).Key("b").Str(R.B).Key("p").BeginArray();
		for (const HtsUi::Atlas::Pt& P : Simple)
		{
			const HtsWorld::LatLon L = Frame.ToLatLon(P.X, P.Y);
			W.BeginArray().Num(std::round(L.Lat * 1e5) / 1e5).Num(std::round(L.Lon * 1e5) / 1e5).EndArray();
		}
		W.EndArray().EndObject();
		Points += Simple.size();
		++Written;
	}
	W.EndArray().EndObject();
	std::printf("%d paths (%zu points), %d without\n", Written, Points, Failed);
	std::FILE* F = std::fopen(OutPath.c_str(), "wb");
	if (!F) { HTS_FAIL("cannot write " + OutPath); return; }
	std::fwrite(W.Output().data(), 1, W.Output().size(), F);
	std::fclose(F);
	HTS_CHECK_EQ(Failed, 0);
}

/** A tool: bakes Data/Ui/job_routes_corridor.json, the road path of the routes of the 1:1 corridor (Data/Jobs/corridor.json) from the corridor's own road network
 *  (Data/Map/AlmoraRanikhet/graph_v2.json: OSM ways with samples in transverse-Mercator ground metres, x east, y north).
 *  The yards of corridor.json are in level metres (x = grid x, y = - grid y). A place is snapped to the nearest station within 150 m; the shortest road over
 *  the stations (the ways meet at the shared OSM nodes) is simplified to 25 m and written as degrees (local ellipsoidal tangent plane at the grid origin, scale k0:
 *  under a metre of error within the 25 km of the level; the map shows it to about 100 m).
 *  Run: run_tests.bat --filter Debug_BuildCorridorRoutes --set build_corridor_routes=1 */
HTS_TEST(Debug_BuildCorridorRoutes)
{
	if (HtsTest::Setting("build_corridor_routes") != "1") return;
	const std::string OutPath = HtsTest::Setting("out", ProjectFile("Data/Ui/job_routes_corridor.json"));
	std::string Text, Err;
	if (!ReadWholeFile(ProjectFile("Data/Map/AlmoraRanikhet/graph_v2.json"), Text)) { HTS_FAIL("cannot read graph_v2.json"); return; }
	HtsWorld::Json Root;
	if (!HtsWorld::ParseJson(Text, Root, Err)) { HTS_FAIL("graph_v2.json: " + Err); return; }
	Text.clear(); Text.shrink_to_fit();
	const HtsWorld::Json* Grid = Root.Find("grid");
	const HtsWorld::Json* Roads = Root.Find("roads");
	const HtsWorld::Json* Junctions = Root.Find("junctions");
	if (!Grid || !Roads || !Roads->IsArray() || !Junctions || !Junctions->IsArray()) { HTS_FAIL("graph_v2.json has no grid, roads or junctions"); return; }
	const double Lat0 = Grid->NumberOr("lat0", 0.0), Lon0 = Grid->NumberOr("lon0", 0.0), K0 = Grid->NumberOr("k0", 1.0);
	// the stations of every way, one vertex each; consecutive stations are joined
	std::vector<PathPoint> Pos;
	std::vector<std::vector<std::pair<int, double>>> Adj;
	std::vector<int> RoadFirst;
	std::vector<std::vector<double>> RoadS;
	const auto AddEdge = [&](int A, int B) { const double L = std::hypot(Pos[static_cast<size_t>(A)].X - Pos[static_cast<size_t>(B)].X, Pos[static_cast<size_t>(A)].Y - Pos[static_cast<size_t>(B)].Y); Adj[static_cast<size_t>(A)].push_back({ B, L }); Adj[static_cast<size_t>(B)].push_back({ A, L }); };
	for (const HtsWorld::Json& R : Roads->Items)
	{
		RoadFirst.push_back(static_cast<int>(Pos.size()));
		RoadS.emplace_back();
		const HtsWorld::Json* S = R.Find("samples");
		if (!S || !S->IsArray()) continue;
		int Prev = -1;
		for (const HtsWorld::Json& Row : S->Items)
		{
			if (Row.Numbers.size() < 3) continue;
			Pos.push_back(PathPoint{ Row.Numbers[1], Row.Numbers[2] });
			Adj.emplace_back();
			RoadS.back().push_back(Row.Numbers[0]);
			const int V = static_cast<int>(Pos.size()) - 1;
			if (Prev >= 0) AddEdge(Prev, V);
			Prev = V;
		}
	}
	// a node two or more ways share joins their stations there
	for (const HtsWorld::Json& J : Junctions->Items)
	{
		const HtsWorld::Json* Rs = J.Find("roads");
		if (!Rs || !Rs->IsArray()) continue;
		int First = -1;
		for (const HtsWorld::Json& Ref : Rs->Items)
		{
			const int Ri = static_cast<int>(Ref.NumberOr("road", -1));
			const double Sv = Ref.NumberOr("s", 0.0);
			if (Ri < 0 || static_cast<size_t>(Ri) >= RoadS.size() || RoadS[static_cast<size_t>(Ri)].empty()) continue;
			const std::vector<double>& Ss = RoadS[static_cast<size_t>(Ri)];
			size_t Best = 0;
			for (size_t I = 1; I < Ss.size(); ++I) if (std::fabs(Ss[I] - Sv) < std::fabs(Ss[Best] - Sv)) Best = I;
			const int V = RoadFirst[static_cast<size_t>(Ri)] + static_cast<int>(Best);
			if (First < 0) First = V; else if (V != First) { Adj[static_cast<size_t>(First)].push_back({ V, 0.0 }); Adj[static_cast<size_t>(V)].push_back({ First, 0.0 }); }
		}
	}
	HtsJobs::JobData D;
	if (!D.AddFullScale(MustReadProjectFile("Data/Jobs/corridor.json"), Err)) { HTS_FAIL("corridor.json: " + Err); return; }
	HtsWorld::Json Corr;
	if (!HtsWorld::ParseJson(MustReadProjectFile("Data/Jobs/corridor.json"), Corr, Err)) { HTS_FAIL("corridor.json: " + Err); return; }
	const HtsWorld::Json* Yards = Corr.Find("yards");
	const HtsWorld::Json* CRoutes = Corr.Find("routes");
	if (!Yards || !CRoutes) { HTS_FAIL("corridor.json has no yards or routes"); return; }
	const auto Snap2 = [&](const std::string& Id) -> int
	{
		for (const HtsWorld::Json& Y : Yards->Items)
		{
			if (Y.StringOr("id") != Id) continue;
			const double X = Y.NumberOr("x", 0.0), Yg = -Y.NumberOr("y", 0.0);
			int Best = -1; double BestD = 150.0;
			for (size_t I = 0; I < Pos.size(); ++I) { const double Dd = std::hypot(Pos[I].X - X, Pos[I].Y - Yg); if (Dd < BestD) { BestD = Dd; Best = static_cast<int>(I); } }
			return Best;
		}
		return -1;
	};
	// metres of the tangent plane at (Lat0, Lon0): WGS84, scale k0
	const double A = 6378137.0, E2 = 0.00669437999014, Sin0 = std::sin(Lat0 * 3.14159265358979 / 180.0);
	const double W = std::sqrt(1.0 - E2 * Sin0 * Sin0);
	const double M = A * (1.0 - E2) / (W * W * W), Nn = A / W;
	const auto ToLatLon = [&](double Xm, double Ym) { return HtsWorld::LatLon{ Lat0 + (Ym / (K0 * M)) * 180.0 / 3.14159265358979, Lon0 + (Xm / (K0 * Nn * std::cos(Lat0 * 3.14159265358979 / 180.0))) * 180.0 / 3.14159265358979 }; };
	HtsWorld::JsonWriter Wr;
	Wr.BeginObject().Key("version").Int(1).Key("unit").Str("degrees; path along the 1:1 corridor road network (graph_v2.json), simplified to 25 m").Key("source").Str("graph_v2.json via Debug_BuildCorridorRoutes").Key("routes").BeginArray();
	int Written = 0, Failed = 0;
	for (const HtsWorld::Json& R : CRoutes->Items)
	{
		const std::string Ia = R.StringOr("a"), Ib = R.StringOr("b");
		const int Sa = Snap2(Ia), Sb = Snap2(Ib);
		if (Sa < 0 || Sb < 0) { ++Failed; std::printf("  no snap %s|%s\n", Ia.c_str(), Ib.c_str()); continue; }
		std::vector<double> Dist(Pos.size(), 1e30);
		std::vector<int> Prev(Pos.size(), -1);
		using Item = std::pair<double, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> Q;
		Dist[static_cast<size_t>(Sa)] = 0.0; Q.emplace(0.0, Sa);
		while (!Q.empty())
		{
			const auto [Dd, U] = Q.top(); Q.pop();
			if (Dd > Dist[static_cast<size_t>(U)]) continue;
			if (U == Sb) break;
			for (const auto& [V, L] : Adj[static_cast<size_t>(U)]) if (Dd + L < Dist[static_cast<size_t>(V)]) { Dist[static_cast<size_t>(V)] = Dd + L; Prev[static_cast<size_t>(V)] = U; Q.emplace(Dd + L, V); }
		}
		if (Dist[static_cast<size_t>(Sb)] > 1e29) { ++Failed; std::printf("  no path %s|%s\n", Ia.c_str(), Ib.c_str()); continue; }
		std::vector<HtsUi::Atlas::Pt> Line;
		for (int V = Sb; V >= 0; V = Prev[static_cast<size_t>(V)]) Line.push_back({ Pos[static_cast<size_t>(V)].X, Pos[static_cast<size_t>(V)].Y });
		std::reverse(Line.begin(), Line.end());
		const std::vector<HtsUi::Atlas::Pt> Simple = HtsUi::Atlas::Simplify(Line, 25.0);
		std::printf("  %s|%s: %.2f km along %zu stations, %zu points drawn\n", Ia.c_str(), Ib.c_str(), Dist[static_cast<size_t>(Sb)] / 1000.0, Line.size(), Simple.size());
		Wr.BeginObject().Key("a").Str(Ia).Key("b").Str(Ib).Key("p").BeginArray();
		for (const HtsUi::Atlas::Pt& P : Simple)
		{
			const HtsWorld::LatLon L = ToLatLon(P.X, P.Y);
			Wr.BeginArray().Num(std::round(L.Lat * 1e5) / 1e5).Num(std::round(L.Lon * 1e5) / 1e5).EndArray();
		}
		Wr.EndArray().EndObject();
		++Written;
	}
	Wr.EndArray().EndObject();
	std::printf("%d corridor paths, %d without\n", Written, Failed);
	std::FILE* F = std::fopen(OutPath.c_str(), "wb");
	if (!F) { HTS_FAIL("cannot write " + OutPath); return; }
	std::fwrite(Wr.Output().data(), 1, Wr.Output().size(), F);
	std::fclose(F);
	HTS_CHECK_EQ(Failed, 0);
}
