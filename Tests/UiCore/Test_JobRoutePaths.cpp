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
