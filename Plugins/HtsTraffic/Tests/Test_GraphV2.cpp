// The 1:1 corridor's lane graph v2 (graph_v2.json of road's -Task=CorridorBuild, schema 2) read into the traffic's road graph (head order 31 Oct 2026:
// traffic on the corridor map AlmoraRanikhet). The file has OSM ways with samples [s, x, y, z, hw, curv, ml, mr, gl, gr] in grid metres (x east, y north)
// and the OSM nodes the ways share; the reader cuts the ways at those nodes, makes junctions, joints and connectors, and brings everything into the
// level's metres (x = grid x, y = -grid y; road's HtsCorridorRoads "game" frame plus its square offset, z unchanged).
#include "HtsTest.h"

#include "HtsContact.h"
#include "HtsGraph.h"
#include "HtsGraphV2.h"
#include "HtsMeetingDirector.h"
#include "HtsNegotiation.h"
#include "HtsNetwork.h"
#include "HtsRoadLocator.h"
#include "HtsSpawn.h"
#include "HtsWorld.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Hts;
using HtsTest::Show;

#define GV_REQUIRE_MSG(Cond, Msg) \
	do { ++HtsTest::G.Checks; if (!(Cond)) { HtsTest::Report(__FILE__, __LINE__, std::string("required: " #Cond "  ") + (Msg)); throw HtsTest::Abort(); } } while (false)

namespace
{
	/** One way of a synthetic graph v2: a polyline in grid metres, sampled every Step metres. */
	struct V2Way
	{
		long long Id = 1;
		std::string Highway = "secondary";
		double WidthM = 3.75;
		int Lanes = 1;
		bool bOneWay = false, bBridge = false;
		std::string MaxSpeed;      // the maxspeed tag, empty = none
		std::vector<Vec2> Pts;     // grid x east, y north
		double Z0 = 1500.0, Grade = 0.0;
		double Step = 2.0;
		double Ml = -1.0, Mr = -1.0; // mesh edges, -1 = hw
		std::string EdgeL = "open", EdgeR = "open";
		double Gl = 0.0, Gr = 0.0;
	};

	struct V2Node
	{
		long long Id = 1;
		std::vector<std::pair<int, double>> At; // (way index, s)
	};

	/** Samples of a way: [s, x, y, z, hw, curv, ml, mr, gl, gr]; the length is returned. */
	double SampleWay(const V2Way& W, std::string& Out)
	{
		std::vector<double> S{ 0.0 };
		for (size_t I = 1; I < W.Pts.size(); ++I) S.push_back(S.back() + (W.Pts[I] - W.Pts[I - 1]).Length());
		const double L = S.back();
		const int N = std::max(1, static_cast<int>(std::ceil(L / W.Step)));
		const double Hw = 0.5 * W.WidthM;
		std::ostringstream O;
		O.precision(10);
		O << "[";
		size_t Seg = 0;
		for (int K = 0; K <= N; ++K)
		{
			const double Sk = L * K / N;
			while (Seg + 2 < S.size() && S[Seg + 1] < Sk) ++Seg;
			const double T = Clamp01((Sk - S[Seg]) / std::max(1e-9, S[Seg + 1] - S[Seg]));
			const Vec2 P = W.Pts[Seg] + (W.Pts[Seg + 1] - W.Pts[Seg]) * T;
			O << (K ? "," : "") << "[" << Sk << "," << P.X << "," << P.Y << "," << W.Z0 + W.Grade * Sk << "," << Hw << ",0," << (W.Ml < 0.0 ? Hw : W.Ml) << ","
			  << (W.Mr < 0.0 ? Hw : W.Mr) << "," << W.Gl << "," << W.Gr << "]";
		}
		O << "]";
		Out = O.str();
		return L;
	}

	std::string MakeV2(const std::vector<V2Way>& Ways, const std::vector<V2Node>& Nodes)
	{
		std::ostringstream O;
		O.precision(10);
		O << "{\"schema\":2,\"scale\":\"1:1\",\"name\":\"test\",\"roads\":[";
		std::vector<double> Len;
		for (size_t I = 0; I < Ways.size(); ++I)
		{
			const V2Way& W = Ways[I];
			std::string Samples;
			Len.push_back(SampleWay(W, Samples));
			O << (I ? "," : "") << "{\"way\":" << W.Id << ",\"highway\":\"" << W.Highway << "\",\"tags\":{\"highway\":\"" << W.Highway << "\"";
			if (!W.MaxSpeed.empty()) O << ",\"maxspeed\":\"" << W.MaxSpeed << "\"";
			O << "},\"width\":{\"final_m\":" << W.WidthM << "},\"lanes\":" << W.Lanes << ",\"oneway\":" << (W.bOneWay ? "true" : "false") << ",\"bridge\":"
			  << (W.bBridge ? "true" : "false") << ",\"tunnel\":false,\"on_route\":true,\"edge_l\":[[0," << Len.back() << ",\"" << W.EdgeL << "\",0]],\"edge_r\":[[0," << Len.back()
			  << ",\"" << W.EdgeR << "\",0]],\"samples\":" << Samples << "}";
		}
		O << "],\"junctions\":[";
		for (size_t I = 0; I < Nodes.size(); ++I)
		{
			O << (I ? "," : "") << "{\"node\":" << Nodes[I].Id << ",\"x\":0,\"y\":0,\"roads\":[";
			for (size_t K = 0; K < Nodes[I].At.size(); ++K) O << (K ? "," : "") << "{\"road\":" << Nodes[I].At[K].first << ",\"s\":" << Nodes[I].At[K].second << "}";
			O << "]}";
		}
		O << "]}";
		return O.str();
	}

	V2Way Line(long long Id, Vec2 A, Vec2 B)
	{
		V2Way W;
		W.Id = Id;
		W.Pts = { A, B };
		return W;
	}

	bool LoadV2(const std::string& Text, RoadGraph& G, FaultList& F, GraphV2Stats* St = nullptr, GraphV2Frame Frame = GraphV2Frame())
	{
		return LoadGraphV2(Text, Frame, G, F, St);
	}

	int CountKind(const RoadGraph& G, JunctionKind K)
	{
		int N = 0;
		for (const GraphJunction& J : G.Junctions) N += J.Kind == K ? 1 : 0;
		return N;
	}

	// ---- the real corridor (Data/Map/AlmoraRanikhet, beside the project: Tests/data -> ../../../../Data/Map) ----------------------------------------------

	std::string CorridorDir() { return HtsTest::Setting("corridor", HtsTest::G.DataDir + "/../../../../Data/Map/AlmoraRanikhet"); }

	bool ReadText(const std::string& Path, std::string& Out)
	{
		std::ifstream F(Path, std::ios::binary);
		if (!F) return false;
		std::ostringstream O;
		O << F.rdbuf();
		Out = O.str();
		return true;
	}

	/** The corridor graph, read once for all the tests below. */
	struct CorridorData
	{
		bool bOk = false;
		std::string Why;
		RoadGraph G;
		FaultList F;
		GraphV2Stats St;
		GraphV2Frame Frame;
		double LoadSeconds = 0.0;
		std::string Text;
	};

	CorridorData& TheCorridor()
	{
		static CorridorData C;
		static bool bDone = false;
		if (bDone) return C;
		bDone = true;
		std::string Terrain;
		if (!ReadText(CorridorDir() + "/graph_v2.json", C.Text) || !ReadText(CorridorDir() + "/terrain.json", Terrain)) { C.Why = "cannot read " + CorridorDir(); return C; }
		std::string Err;
		if (!FrameFromTerrainJson(Terrain, C.Frame, Err)) { C.Why = "terrain.json: " + Err; return C; }
		const auto T0 = std::chrono::steady_clock::now();
		C.bOk = LoadGraphV2(C.Text, C.Frame, C.G, C.F, &C.St);
		C.LoadSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		if (!C.bOk) C.Why = C.F.ToText(10);
		return C;
	}
}

// ---- the frame ------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphV2_TheFrameComesFromTheTerrainFile)
{
	// the corridor's terrain.json: 8129 vertices at 4 m, x0 -16256, y0 16260 -> half 16256: OffX = x0 + half = 0, OffY = -y0 + half = -4 (road's MakeFrame)
	const char* Text = "{\"name\":\"almora_ranikhet\",\"verts\":8129,\"quad_m\":4.000000,\"x0_m\":-16256.000,\"y0_m\":16260.000,\"actor_z_m\":1483.4379}";
	GraphV2Frame F;
	std::string Err;
	HTS_REQUIRE(FrameFromTerrainJson(Text, F, Err));
	HTS_CHECK(std::fabs(F.OffX - 0.0) < 1e-9);
	HTS_CHECK(std::fabs(F.OffY - -4.0) < 1e-9);
	for (const char* Bad : { "", "{}", "{\"verts\":1,\"quad_m\":4,\"x0_m\":0,\"y0_m\":0}", "{\"verts\":8129,\"quad_m\":-4,\"x0_m\":0,\"y0_m\":0}", "{\"verts\":8129,\"quad_m\":4,\"x0_m\":0}", "[1,2]" })
	{
		GraphV2Frame B;
		HTS_CHECK_MSG(!FrameFromTerrainJson(Bad, B, Err), std::string("accepted ") + Bad);
	}
}

HTS_TEST(GraphV2_TheGridNorthIsTheLevelsSouthInItsOwnMetres)
{
	// one way north from grid (10, 20): the level's metres (Unreal x east, y south) are (grid x, -grid y), whatever the square's frame offset (road's
	// HtsCorridorRoads.h: level = game + (OffX, OffY), the road cells are placed with the offset). The traffic stopped at road's "game" frame (-grid y - OffY)
	// and drew every corridor vehicle 4 m south of its road (the producer, 1 Nov: on the parapets, over the valley). The heading north is -90 degrees
	V2Way W = Line(7, Vec2(10.0, 20.0), Vec2(10.0, 120.0));
	RoadGraph G;
	FaultList F;
	GraphV2Frame Fr;
	Fr.OffX = 5.0;
	Fr.OffY = -4.0;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ W }, {}), G, F, nullptr, Fr), F.ToText());
	HTS_REQUIRE(G.Roads.size() == 1);
	const GraphRoad& R = G.Roads[0];
	HTS_CHECK_MSG(std::fabs(R.X[0] - 10.0) < 1e-6, "x " + Show(R.X[0]));
	HTS_CHECK_MSG(std::fabs(R.Y[0] - -20.0) < 1e-6, "y " + Show(R.Y[0]));
	HTS_CHECK(std::fabs(R.Y.back() - -120.0) < 1e-6);
	HTS_CHECK(std::fabs(R.Z[0] - 1500.0) < 1e-6);
	HTS_CHECK_MSG(std::fabs(AngleDelta(R.Hdg[0], -0.5 * Pi)) < 1e-6, "hdg " + Show(R.Hdg[0]));
	HTS_CHECK(std::fabs(R.Length() - 100.0) < 1e-6);
	HTS_CHECK(R.FromJ == -1 && R.ToJ == -1); // free ends: no junction
	HTS_CHECK(G.bDriveOnLeft());
}

HTS_TEST(GraphV2_ALeftBendCurvesLeftInTheGame)
{
	// a bend to the left in the grid (north then west) is a bend to the left for the driver in the game too: the mirror flips the heading, the turn stays left.
	// The traffic's convention (HtsGraphV2.h): curv = d hdg / ds in the game frame, hdg growing towards the south: a left turn is negative
	V2Way W;
	W.Id = 1;
	for (int I = 0; I <= 18; ++I) { const double A = Pi * I / 36.0; W.Pts.push_back(Vec2(-30.0 + 30.0 * std::cos(A), 30.0 * std::sin(A))); } // centre (-30, 0): north, then west
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ W }, {}), G, F), F.ToText());
	const GraphRoad& R = G.Roads[0];
	const int Mid = R.N() / 2;
	HTS_CHECK_MSG(R.Curv[static_cast<size_t>(Mid)] < -0.02 && R.Curv[static_cast<size_t>(Mid)] > -0.05, "curv " + Show(R.Curv[static_cast<size_t>(Mid)]) + " (radius 30 m, left)");
	// the travel direction turns left: from heading north (-90 deg in the game) towards west (180 deg)
	HTS_CHECK(AngleDelta(R.Hdg.back(), R.Hdg.front()) < -1.4);
}

// ---- cutting the ways at shared nodes ----------------------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphV2_TwoWaysThatCrossMakeFourRoadsAndOneCrossing)
{
	const V2Way A = Line(1, Vec2(-100.0, 0.0), Vec2(100.0, 0.0)), B = Line(2, Vec2(0.0, -100.0), Vec2(0.0, 100.0));
	V2Node N;
	N.Id = 9;
	N.At = { { 0, 100.0 }, { 1, 100.0 } };
	RoadGraph G;
	FaultList F;
	GraphV2Stats St;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, B }, { N }), G, F, &St), F.ToText());
	HTS_CHECK_MSG(G.Roads.size() == 4, Show(static_cast<int>(G.Roads.size())) + " roads");
	HTS_REQUIRE(G.Junctions.size() == 1);
	const GraphJunction& J = G.Junctions[0];
	HTS_CHECK(J.Kind == JunctionKind::X);
	HTS_CHECK(J.Arms.size() == 4);
	HTS_CHECK(std::fabs(J.X) < 1e-6 && std::fabs(J.Y) < 1e-6);
	// every arm to every other arm, no U-turn, one lane each way: 4 x 3
	HTS_CHECK_MSG(G.Connectors.size() == 12, Show(static_cast<int>(G.Connectors.size())) + " connectors");
	int Crossings = 0;
	for (const GraphConnector& C : G.Connectors) Crossings += static_cast<int>(C.Conflicts.size());
	HTS_CHECK(Crossings > 0);
	// the roads stop short of the node (the junction's room), each road keeps its piece of the way
	double Total = 0.0;
	for (const GraphRoad& R : G.Roads) { Total += R.Length(); HTS_CHECK(R.Length() < 100.0 && R.Length() > 85.0); }
	HTS_CHECK(Total > 340.0);
	HTS_CHECK(St.Ways == 2 && St.Junctions == 1 && St.Joints == 0);
	// the writer and the v1 reader agree with it: the round trip is clean (no connector off its lanes, no arm missing)
	FaultList F2;
	RoadGraph G2;
	HTS_CHECK_MSG(LoadRoadGraph(WriteRoadGraph(G), G2, F2) && F2.WarningCount == 0, F2.ToText());
}

HTS_TEST(GraphV2_AWayThatEndsOnAnotherMakesATee)
{
	const V2Way A = Line(1, Vec2(-100.0, 0.0), Vec2(100.0, 0.0)), B = Line(2, Vec2(0.0, 0.0), Vec2(0.0, 80.0));
	V2Node N;
	N.At = { { 0, 100.0 }, { 1, 0.0 } };
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, B }, { N }), G, F), F.ToText());
	HTS_CHECK(G.Roads.size() == 3);
	HTS_REQUIRE(G.Junctions.size() == 1);
	HTS_CHECK(G.Junctions[0].Kind == JunctionKind::T);
	HTS_CHECK(G.Connectors.size() == 6);
	// the two pieces of the through road have priority, the side road gives way
	int GiveWay = 0, Priority = 0;
	for (const GraphArm& Arm : G.Junctions[0].Arms) (Arm.Rank == 0 ? Priority : GiveWay) += 1;
	HTS_CHECK(Priority == 2 && GiveWay == 1);
}

HTS_TEST(GraphV2_TwoWaysEndToEndAreAJoint)
{
	const V2Way A = Line(1, Vec2(0.0, 0.0), Vec2(100.0, 0.0)), B = Line(2, Vec2(100.0, 0.0), Vec2(200.0, 10.0));
	V2Node N;
	N.At = { { 0, 100.0 }, { 1, 0.0 } };
	RoadGraph G;
	FaultList F;
	GraphV2Stats St;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, B }, { N }), G, F, &St), F.ToText());
	HTS_CHECK(G.Roads.size() == 2);
	HTS_REQUIRE(G.Junctions.size() == 1);
	HTS_CHECK(G.Junctions[0].Kind == JunctionKind::Joint);
	HTS_CHECK(G.Connectors.size() == 2); // one each way
	HTS_CHECK(St.Joints == 1);
	// a joint keeps almost all of the road: the gap is a metre or two, not a junction's room
	HTS_CHECK(G.Roads[0].Length() > 97.0 && G.Roads[1].Length() > 97.0);
	for (const GraphConnector& C : G.Connectors) HTS_CHECK(C.Kind == ConnectorKind::Straight && C.Len < 4.0);
}

HTS_TEST(GraphV2_ShortPiecesBetweenCloseNodesKeepALength)
{
	// two side roads 8 m apart on a through road: the 8 m piece between them is not trimmed away
	const V2Way A = Line(1, Vec2(-100.0, 0.0), Vec2(100.0, 0.0)), B = Line(2, Vec2(0.0, 0.0), Vec2(0.0, 60.0)), C = Line(3, Vec2(8.0, 0.0), Vec2(8.0, -60.0));
	V2Node N1, N2;
	N1.Id = 1;
	N1.At = { { 0, 100.0 }, { 1, 0.0 } };
	N2.Id = 2;
	N2.At = { { 0, 108.0 }, { 2, 0.0 } };
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, B, C }, { N1, N2 }), G, F), F.ToText());
	HTS_CHECK(G.Junctions.size() == 2);
	for (const GraphRoad& R : G.Roads) HTS_CHECK_MSG(R.N() >= 2 && R.Length() >= 1.0, "a road of " + Show(R.Length()) + " m");
	for (const GraphConnector& Cn : G.Connectors) HTS_CHECK(Cn.Len > 0.5);
}

HTS_TEST(GraphV2_AWayThatMeetsItselfIsCutThere)
{
	// a loop: the way starts and ends at the same node (a lasso), plus a stub there: a T of three arms, two of them the same road
	V2Way A;
	A.Id = 1;
	A.Pts = { Vec2(0.0, 0.0), Vec2(60.0, 0.0), Vec2(60.0, 60.0), Vec2(0.0, 60.0), Vec2(0.0, 0.0) };
	const V2Way B = Line(2, Vec2(0.0, 0.0), Vec2(-80.0, 0.0));
	V2Node N;
	N.At = { { 0, 0.0 }, { 0, 240.0 }, { 1, 0.0 } };
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, B }, { N }), G, F), F.ToText());
	HTS_REQUIRE(G.Junctions.size() == 1);
	HTS_CHECK(G.Junctions[0].Arms.size() == 3);
}

// ---- what the way carries ------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphV2_TheLanesStayInsideTheMeshEdge)
{
	// road's agreement (30 Oct): lane limit = min(hw, ml, mr); the drivable edge is the lanes' edge (the corridor builds no paved shoulder)
	V2Way W = Line(1, Vec2(0.0, 0.0), Vec2(50.0, 0.0));
	W.Ml = 1.2;
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ W }, {}), G, F), F.ToText());
	const GraphRoad& R = G.Roads[0];
	for (int I = 0; I < R.N(); ++I)
	{
		HTS_CHECK(std::fabs(R.Hw[static_cast<size_t>(I)] - 1.2) < 1e-6);
		HTS_CHECK(R.El[static_cast<size_t>(I)] >= R.Hw[static_cast<size_t>(I)] && R.Er[static_cast<size_t>(I)] >= R.Hw[static_cast<size_t>(I)]);
	}
	// the width the network and the negotiation see is the narrower one
	HTS_CHECK(std::fabs(R.Width - 2.4) < 1e-6);
}

HTS_TEST(GraphV2_ClassLanesSpeedAndOneWayFromTheWay)
{
	V2Way Nh = Line(1, Vec2(0.0, 0.0), Vec2(300.0, 0.0));
	Nh.Highway = "trunk";
	Nh.WidthM = 7.0;
	V2Way Steep = Line(2, Vec2(0.0, 50.0), Vec2(300.0, 50.0));
	Steep.Highway = "tertiary";
	Steep.Grade = 0.06;
	V2Way Posted = Line(3, Vec2(0.0, 100.0), Vec2(300.0, 100.0));
	Posted.Highway = "primary";
	Posted.MaxSpeed = "30";
	V2Way One = Line(4, Vec2(0.0, 150.0), Vec2(300.0, 150.0));
	One.Highway = "service";
	One.bOneWay = true;
	One.WidthM = 3.0;
	V2Way Deck = Line(5, Vec2(0.0, 200.0), Vec2(100.0, 200.0));
	Deck.Highway = "trunk";
	Deck.bBridge = true;
	V2Way Four = Line(6, Vec2(0.0, 250.0), Vec2(300.0, 250.0));
	Four.Highway = "trunk";
	Four.Lanes = 4;
	Four.WidthM = 14.0;
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ Nh, Steep, Posted, One, Deck, Four }, {}), G, F), F.ToText());
	HTS_REQUIRE(G.Roads.size() == 6);
	// classes as the world builder's table (HtsRoadClasses.cpp): trunk NH 0, primary SH 1, secondary MDR 2, tertiary ODR 3, unclassified VIL 4, service TRK 5;
	// speeds as its N14 stage (HtsRoadGraph.h: plain 70/60/50/40/30/20, hill above 3 % mean grade 50/45/40/30/25/15, decks capped at 40, a posted limit rules)
	HTS_CHECK(G.Roads[0].Cls == 0 && std::fabs(G.Roads[0].SpeedKmh - 70.0) < 1e-9);
	HTS_CHECK(G.Roads[1].Cls == 3 && std::fabs(G.Roads[1].SpeedKmh - 30.0) < 1e-9);
	HTS_CHECK(G.Roads[2].Cls == 1 && std::fabs(G.Roads[2].SpeedKmh - 30.0) < 1e-9);
	HTS_CHECK(G.Roads[3].Cls == 5 && G.Roads[3].OneWay == 1 && G.Roads[3].LanesFwd == 1 && G.Roads[3].LanesBwd == 0);
	HTS_CHECK(G.Roads[4].Structure == StructureKind::Bridge && std::fabs(G.Roads[4].SpeedKmh - 40.0) < 1e-9);
	HTS_CHECK(G.Roads[5].LanesFwd == 2 && G.Roads[5].LanesBwd == 2);
	HTS_CHECK(G.Roads[0].LanesFwd == 1 && G.Roads[0].LanesBwd == 1);
	HTS_CHECK_MSG(std::fabs(G.Roads[1].Grade[5] - 0.06) < 1e-3, "grade " + Show(G.Roads[1].Grade[5]));
}

HTS_TEST(GraphV2_EdgeKindsAreWhatLiesBeyond)
{
	V2Way W = Line(1, Vec2(0.0, 0.0), Vec2(100.0, 0.0));
	W.EdgeL = "drop";
	W.Gl = -3.0;
	W.EdgeR = "wall";
	W.Gr = 2.0;
	V2Way O = Line(2, Vec2(0.0, 50.0), Vec2(100.0, 50.0));
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ W, O }, {}), G, F), F.ToText());
	const GraphRoad& R = G.Roads[0];
	HTS_CHECK(R.Bl[3] == static_cast<uint8_t>(Beyond::Drop) && R.Br[3] == static_cast<uint8_t>(Beyond::Wall));
	HTS_CHECK(R.Vl[3] == 0.0 && R.Vr[3] == 0.0);
	HTS_CHECK_MSG(std::fabs(R.Dl[3] - 3.0) < 1e-6, "dl " + Show(R.Dl[3]));
	HTS_CHECK(R.Dr[3] == 0.0);
	const GraphRoad& Ro = G.Roads[1];
	HTS_CHECK(Ro.Bl[3] == static_cast<uint8_t>(Beyond::Open) && Ro.Br[3] == static_cast<uint8_t>(Beyond::Open));
	HTS_CHECK(Ro.Vl[3] > 0.0);
}

HTS_TEST(GraphV2_SightIsLongOnAStraightAndShortRoundAWallBend)
{
	V2Way S = Line(1, Vec2(0.0, 0.0), Vec2(600.0, 0.0));
	V2Way B;
	B.Id = 2;
	for (int I = 0; I <= 36; ++I) { const double A = Pi * I / 36.0; B.Pts.push_back(Vec2(0.0, 300.0) + Vec2(-20.0 * std::cos(A), 20.0 * std::sin(A))); }
	B.EdgeL = "wall";
	B.EdgeR = "wall";
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ S, B }, {}), G, F), F.ToText());
	HTS_CHECK_MSG(G.Roads[0].Sf[0] >= 300.0, "sf on the straight " + Show(G.Roads[0].Sf[0]));
	HTS_CHECK_MSG(G.Roads[0].Sb.back() >= 300.0, "sb on the straight " + Show(G.Roads[0].Sb.back()));
	// a 20 m hairpin between walls: a few car lengths
	const GraphRoad& R = G.Roads[1];
	const size_t Mid = static_cast<size_t>(R.N() / 2);
	HTS_CHECK_MSG(R.Sf[Mid] < 25.0 && R.Sf[Mid] > 5.0, "sf in the bend " + Show(R.Sf[Mid]));
}

HTS_TEST(GraphV2_ARoadNobodyCanClimbIsKeptButMarked)
{
	// road's corridor has a 10 m service link at 79 % (way 484273039): the graph keeps it (the network stays whole), the world keeps everybody off it
	V2Way W = Line(1, Vec2(0.0, 0.0), Vec2(10.0, 0.0));
	W.Highway = "service";
	W.Grade = 0.79;
	W.Step = 1.0;
	RoadGraph G;
	FaultList F;
	GraphV2Stats St;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ W }, {}), G, F, &St), F.ToText());
	HTS_CHECK(St.SteepRoads == 1);
	HTS_CHECK(std::fabs(G.Roads[0].Grade[3] - 0.79) < 0.01);
}

HTS_TEST(GraphV2_ComponentsAreTheConnectedPieces)
{
	const V2Way A = Line(1, Vec2(0.0, 0.0), Vec2(150.0, 0.0)), B = Line(2, Vec2(150.0, 0.0), Vec2(300.0, 0.0)), C = Line(3, Vec2(0.0, 500.0), Vec2(30.0, 500.0));
	V2Node N;
	N.At = { { 0, 150.0 }, { 1, 0.0 } };
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, B, C }, { N }), G, F), F.ToText());
	HTS_REQUIRE(G.Components.size() == 2);
	HTS_CHECK(G.Roads[0].Comp == G.Roads[1].Comp && G.Roads[2].Comp != G.Roads[0].Comp);
	// the big piece takes traffic, a 30 m island does not (design value: shorter than GraphV2Options::SpawnComponentMinM)
	HTS_CHECK(G.Components[static_cast<size_t>(G.Roads[0].Comp)].bSpawn);
	HTS_CHECK(!G.Components[static_cast<size_t>(G.Roads[2].Comp)].bSpawn);
}

// ---- bad input ------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphV2_BadInputIsRefusedNeverCrashes)
{
	const V2Way A = Line(1, Vec2(-100.0, 0.0), Vec2(100.0, 0.0)), B = Line(2, Vec2(0.0, -100.0), Vec2(0.0, 100.0));
	V2Node N;
	N.At = { { 0, 100.0 }, { 1, 100.0 } };
	const std::string Good = MakeV2({ A, B }, { N });
	auto Refused = [](const std::string& T, const char* Code) {
		RoadGraph G;
		FaultList F;
		const bool bOk = LoadGraphV2(T, GraphV2Frame(), G, F);
		HTS_CHECK_MSG(!bOk, std::string("accepted, expected ") + Code);
		HTS_CHECK_MSG(G.Roads.empty() && G.Junctions.empty(), "a refused graph is left empty");
		if (Code[0]) HTS_CHECK_MSG(F.Has(Code), std::string("no fault ") + Code + ": " + F.ToText());
	};
	Refused("", "parse");
	Refused("[]", "bad_type");
	Refused("{\"schema\":1,\"roads\":[]}", "unsupported_version");
	Refused("{\"schema\":2}", "missing_key");
	Refused("{\"schema\":2,\"roads\":[]}", "empty");
	{
		std::string T = Good;
		const size_t P = T.find("\"samples\":[[");
		T.replace(P, 12, "\"samples\":[[1,2,"); // a sample of 12 numbers: the length check
		Refused(T, "bad_length");
	}
	Refused(MakeV2({ A, B }, { V2Node{ 1, { { 0, 100.0 }, { 5, 100.0 } } } }), "range");     // a node on a road that does not exist
	Refused(MakeV2({ A, B }, { V2Node{ 1, { { 0, 100.0 }, { 1, 260.0 } } } }), "range");     // beyond the end of the road
	{
		V2Way Back = A;
		Back.Pts = { Vec2(0.0, 0.0), Vec2(0.0, 0.0) }; // a way of zero length: s does not increase
		Refused(MakeV2({ Back }, {}), "bad_length"); // every station the same: one station is no road
	}
	Refused("{\"schema\":2,\"roads\":[{\"way\":1,\"samples\":[[0,0,0,0,2,0,2,2],[5,5,0,0,2,0,2,2],[3,8,0,0,2,0,2,2]]}]}", "not_increasing");
	// cut anywhere: refused cleanly, never a crash or a half graph
	for (size_t Cut = 1; Cut < Good.size(); Cut += Good.size() / 97 + 1) Refused(Good.substr(0, Cut), "");
}

HTS_TEST(GraphV2_ARepeatedStationIsOneStation)
{
	// road's writer repeats a station 1 mm apart where two pieces of a way join (way 37830537, s 12849.797, twice): one station, the narrower mesh edge
	const char* T = "{\"schema\":2,\"roads\":[{\"way\":1,\"highway\":\"trunk\",\"width\":{\"final_m\":7},\"samples\":[[0,0,0,100,3.5,0,3.5,3.5,0,0],[10,10,0,100,3.5,0,3.5,3.5,0,0],"
					"[10.0004,10.001,0,100,3.5,0,3.2,3.5,0,0],[20,20,0,100,3.5,0,3.5,3.5,0,0]]}]}";
	RoadGraph G;
	FaultList F;
	GraphV2Stats St;
	GV_REQUIRE_MSG(LoadV2(T, G, F, &St), F.ToText());
	HTS_CHECK(St.DuplicateStations == 1);
	HTS_CHECK(G.Roads[0].N() == 3);
	HTS_CHECK(std::fabs(G.Roads[0].Hw[1] - 3.2) < 1e-9);
	// all stations the same: refused
	const char* One = "{\"schema\":2,\"roads\":[{\"way\":1,\"samples\":[[0,0,0,100,3.5,0,3.5,3.5,0,0],[0.0005,0,0,100,3.5,0,3.5,3.5,0,0]]}]}";
	RoadGraph G1;
	FaultList F1;
	HTS_CHECK(!LoadV2(One, G1, F1) && F1.Has("bad_length"));
}

// ---- the world on corridor-like roads -----------------------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphV2_NobodySpawnsOnOrTurnsIntoARoadTheyCannotClimb)
{
	// a T: through road, and a 40 m side road at 79 %: no vehicle of the table can climb it (HtsEnvelope::ClimbSpeed, traction on dry asphalt mu 0.8)
	V2Way A = Line(1, Vec2(-150.0, 0.0), Vec2(150.0, 0.0));
	V2Way Up = Line(2, Vec2(0.0, 0.0), Vec2(0.0, 40.0));
	Up.Highway = "service";
	Up.Grade = 0.79;
	Up.Step = 1.0;
	V2Node N;
	N.At = { { 0, 150.0 }, { 1, 0.0 } };
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ A, Up }, { N }), G, F), F.ToText());
	Network Net;
	FaultList NF;
	Net.Build(G, NetworkOptions(), NF);
	GV_REQUIRE_MSG(NF.ErrorCount == 0, NF.ToText());
	int Steep = -1;
	for (int R = 0; R < Net.GraphRoadCount(); ++R)
		if (Net.GraphRoadOf(R).Cls == 5) Steep = R;
	HTS_REQUIRE(Steep >= 0);
	TrafficWorld W;
	W.Init(Net, WorldParams());
	for (int K = 0; K < 200; ++K) HTS_CHECK(W.SpawnRandom(Steep, K % 2 ? 1 : -1, 5.0 + 0.1 * (K % 100), 0.0) < 0);
	HTS_CHECK(!W.CanClimb(Steep, 0));
	// drivers on the through road never turn into it: 300 s of traffic, nobody ever on the steep road
	int Ever = 0;
	for (int R = 0; R < Net.GraphRoadCount(); ++R)
		if (R != Steep)
			for (int K = 0; K < 3; ++K) W.SpawnRandom(R, K % 2 ? 1 : -1, 20.0 + 30.0 * K, 8.0);
	for (int I = 0; I < 6000; ++I)
	{
		W.Step(0.05);
		for (int V = 0; V < W.VehicleCount(); ++V) Ever += W.VehicleAt(V).Brain.RoadId == Steep ? 1 : 0;
	}
	HTS_CHECK_MSG(Ever == 0, Show(Ever) + " vehicle-steps on the 79 % road");
}

HTS_TEST(GraphV2_NoHeavyVehicleSpawnsOnATrack)
{
	// spawn rule by road class (design value, HtsWorld.h): service roads and tracks (TRK) take no truck or bus
	V2Way T = Line(1, Vec2(0.0, 0.0), Vec2(400.0, 0.0));
	T.Highway = "track";
	T.WidthM = 3.0;
	RoadGraph G;
	FaultList F;
	GV_REQUIRE_MSG(LoadV2(MakeV2({ T }, {}), G, F), F.ToText());
	Network Net;
	FaultList NF;
	Net.Build(G, NetworkOptions(), NF);
	TrafficWorld W;
	W.Init(Net, WorldParams());
	int Heavy = 0, Made = 0;
	for (int K = 0; K < 400; ++K)
	{
		const int Id = W.SpawnRandom(0, K % 2 ? 1 : -1, 10.0 + (K * 37 % 380), 0.0);
		if (Id < 0) continue;
		++Made;
		Heavy += W.Find(Id)->Brain.Type->bHeavy ? 1 : 0;
		W.Remove(Id);
		W.Step(0.05);
	}
	HTS_CHECK(Made > 50);
	HTS_CHECK_MSG(Heavy == 0, Show(Heavy) + " heavy of " + Show(Made));
}

// ---- the real corridor -------------------------------------------------------------------------------------------------------------------------------------------------

HTS_TEST(Corridor_TheRealGraphLoadsWhole)
{
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	std::printf("    %d ways -> %d roads, %d junctions, %d joints, %d dead ends, %d connectors, %d components in %.2f s; %d of %d ways under 5.4 m; %d steep roads\n%s\n",
		C.St.Ways, static_cast<int>(C.G.Roads.size()), C.St.Junctions, C.St.Joints, C.St.FreeEnds, static_cast<int>(C.G.Connectors.size()), static_cast<int>(C.G.Components.size()), C.LoadSeconds,
		C.St.NarrowWays, C.St.Ways, C.St.SteepRoads, C.F.ToText(12).c_str());
	// road's corridor A (graph_v2.json of ar_square_level21, the look21 level; level17 had 641 ways and 567 narrow, the head's brief): 645 ways, 570 narrower than 5.4 m
	HTS_CHECK_MSG(C.St.Ways == 645, Show(C.St.Ways));
	HTS_CHECK_MSG(C.St.NarrowWays == 570, Show(C.St.NarrowWays));
	HTS_CHECK(C.F.ErrorCount == 0);
	HTS_CHECK_MSG(!C.F.Has("connector_start_off_lane") && !C.F.Has("connector_end_off_lane") && !C.F.Has("arm_missing"), C.F.ToText());
	Network Net;
	FaultList NF;
	Net.Build(C.G, NetworkOptions(), NF);
	HTS_CHECK_MSG(NF.ErrorCount == 0, NF.ToText());
	// the route of corridor A runs on one component that takes traffic
	int SpawnComps = 0;
	for (const GraphComponent& Cp : C.G.Components) SpawnComps += Cp.bSpawn ? 1 : 0;
	HTS_CHECK(SpawnComps >= 1);
#ifndef __SANITIZE_ADDRESS__ // the address sanitizer runs about ten times slower: no timing there
	HTS_CHECK_MSG(C.LoadSeconds < 10.0, "load " + Show(C.LoadSeconds) + " s");
#endif
}

HTS_TEST(Corridor_NobodyStandsLongAtJunction241)
{
	// 7 Dec 2026: vehicles stood up to 118 s at junction 241 (roads 412, 413, 291). One vehicle per 8 s into each arm for 300 s. The bound is one metering
	// window and the longest junction patience: a vehicle waits for the other arm's window, then at worst for the patience turn. Seed 1 is the case that was
	// found; with seed 7 a car waits for the queue on the one-lane road 291 to come out (120 s before the queue inherited his wait).
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	HTS_REQUIRE(Net.Build(C.G, NetworkOptions(), NF));
	for (const uint64_t Seed : { 1ull, 7ull })
	{
		WorldParams Params;
		Params.Seed = Seed;
		const double Bound = Params.MeterWindow + Params.Junction.PatienceFull;
		TrafficWorld W;
		W.Init(Net, Params);
		struct Feed { int Road, Dir; double S; };
		const Feed Feeds[] = { { 412, 1, 300.0 }, { 413, -1, 150.0 }, { 291, -1, 80.0 } };
		std::map<int, double> Still;
		double Worst = 0.0;
		int WorstRoad = -1, Through = 0;
		std::map<int, int> Last;
		for (int I = 0; I < 6000; ++I)
		{
			if (I % 160 == 0)
				for (const Feed& F : Feeds) W.SpawnRandom(F.Road, F.Dir, std::min(F.S, Net.RoadOf(F.Road).Length() - 5.0), 5.0);
			W.Step(0.05);
			for (int V = 0; V < W.VehicleCount(); ++V)
			{
				const Driver& B = W.VehicleAt(V).Brain;
				const bool bNear = (B.RoadId == 412 && B.S > 450.0) || (B.RoadId == 413 && B.S < 80.0) || (B.RoadId == 291 && B.S < 60.0);
				double& T = Still[B.Id];
				T = bNear && std::fabs(B.V) < 0.3 ? T + 0.05 : 0.0;
				if (T > Worst) { Worst = T; WorstRoad = B.RoadId; }
				const int Was = Last.count(B.Id) ? Last[B.Id] : -1;
				if (Was >= 0 && Was != B.RoadId && Net.IsConnectorRoad(B.RoadId)) ++Through;
				Last[B.Id] = B.RoadId;
			}
		}
		std::printf("    seed %d: longest standstill %.0f s (road %d), %d drove into the junction, %d contacts\n", static_cast<int>(Seed), Worst, WorstRoad, Through, W.Stats().Contacts);
		HTS_CHECK_MSG(Worst <= Bound, "stood " + Show(Worst) + " s on road " + Show(WorstRoad));
		HTS_CHECK_MSG(Through >= 60, Show(Through));
		HTS_CHECK_MSG(W.Stats().Contacts == 0, Show(W.Stats().Contacts));
	}
}

HTS_TEST(Corridor_NearestRoadPutsAFallenTruckBackOnRoad208)
{
	// Case 3 of the producer's 16 Nov P0 list: the Backspace recovery asks the core for the nearest road (the pawn keeps standing upright on the
	// spot only when it is already on a road). A truck over the right edge of road 208, mid-way along it, comes back to its middle.
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	Net.Build(C.G, NetworkOptions(), NF);
	GV_REQUIRE_MSG(NF.ErrorCount == 0, NF.ToText());
	RoadLocator L;
	L.Build(Net);
	const Road& Rd = Net.RoadOf(208);
	const Vec3 Off = Rd.Pos(120.0, 5.0); // 3.1 m past the right edge (half width 1.875), in the bank
	// and the traffic itself says it is off every road there (the producer's spot is on the road; this is the fall)
	RoadLocation OnRoad;
	HTS_CHECK_MSG(!L.Locate(Off.XY(), Off.Z, 208, OnRoad), "the test point is still on a road");
	RoadLocation Loc;
	Vec3 Pos;
	HTS_REQUIRE(L.Nearest(Off, 15.0, Loc, Pos));
	HTS_CHECK_EQ(Loc.Road, 208);
	HTS_CHECK_NEAR(Loc.S, 120.0, 0.5);
	HTS_CHECK_NEAR(Loc.D, 0.0, 1e-9);
	const Vec3 Mid = Rd.Point(120.0);
	HTS_CHECK_NEAR(Pos.X, Mid.X, 0.01);
	HTS_CHECK_NEAR(Pos.Y, Mid.Y, 0.01);
	HTS_CHECK_NEAR(Pos.Z, Mid.Z, 0.01);
}

HTS_TEST(Corridor_ItSitsOnTheLevelFrame)
{
	// the route start of terrain.json ("start": x 10732.969, y -4678.288 grid, z 1604.831) is on a road of the graph in the level's metres
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const Vec2 Start(10732.969, 4678.288);
	double Best = 1e18, BestZ = 0.0;
	for (const GraphRoad& R : C.G.Roads)
		for (int I = 0; I < R.N(); ++I)
		{
			const double D = (Vec2(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]) - Start).Length();
			if (D < Best) { Best = D; BestZ = R.Z[static_cast<size_t>(I)]; }
		}
	HTS_CHECK_MSG(Best < 5.0, "the route start is " + Show(Best) + " m from the nearest station");
	HTS_CHECK_MSG(std::fabs(BestZ - 1604.831) < 3.0, "z " + Show(BestZ));
}

/** One road of the corridor graph in numbers: --filter Debug_CorridorRoad --set road=2 [--set count=12]. Only when asked for. */
HTS_TEST(Debug_CorridorRoad)
{
	if (HtsTest::Setting("road").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const int Rd = std::atoi(HtsTest::Setting("road").c_str());
	GV_REQUIRE_MSG(Rd >= 0 && Rd < static_cast<int>(C.G.Roads.size()), "no road " + Show(Rd));
	const GraphRoad& R = C.G.Roads[static_cast<size_t>(Rd)];
	std::printf("    road %d key %s cls %d width %.2f speed %.0f lanes %d+%d oneway %d from_j %d to_j %d, %d stations, %.1f m\n", Rd, R.Key.c_str(), R.Cls, R.Width, R.SpeedKmh, R.LanesFwd,
		R.LanesBwd, R.OneWay, R.FromJ, R.ToJ, R.N(), R.Length());
	const int Count = std::atoi(HtsTest::Setting("count", "12").c_str());
	for (int I = 0; I < R.N(); ++I)
		if (I < Count || I >= R.N() - Count)
		{
			const size_t K = static_cast<size_t>(I);
			std::printf("      %4d s %8.2f x %9.2f y %9.2f z %8.2f hdg %6.3f curv %7.4f grade %6.3f hw %5.2f bl %d br %d sf %6.1f sb %6.1f\n", I, R.S[K], R.X[K], R.Y[K], R.Z[K], R.Hdg[K], R.Curv[K],
				R.Grade[K], R.Hw[K], R.Bl[K], R.Br[K], R.Sf[K], R.Sb[K]);
		}
}

namespace
{
	/** road's 39 route hairpins of corridor A (hairpins.csv of CorridorBuild, grid metres): the meeting scenes below run at each. */
	struct RouteHairpin
	{
		long long Way = 0;
		double X = 0.0, Y = 0.0, Z = 0.0, TurnDeg = 0.0, RadiusM = 0.0, WidthM = 0.0;
		std::string Class;
	};

	std::vector<RouteHairpin> ReadHairpins(const std::string& Path)
	{
		std::vector<RouteHairpin> Out;
		std::ifstream F(Path);
		std::string Line;
		std::getline(F, Line); // header: way,highway,at_m,x,y,z,turn_deg,radius_m,width_m,width_method,steerable,need_beyond_carriageway_m,swept_width_m,class
		while (std::getline(F, Line))
		{
			std::vector<std::string> C;
			std::stringstream Ss(Line);
			std::string Cell;
			while (std::getline(Ss, Cell, ',')) C.push_back(Cell);
			if (C.size() < 14) continue;
			RouteHairpin H;
			H.Way = std::atoll(C[0].c_str());
			H.X = std::atof(C[3].c_str());
			H.Y = std::atof(C[4].c_str());
			H.Z = std::atof(C[5].c_str());
			H.TurnDeg = std::atof(C[6].c_str());
			H.RadiusM = std::atof(C[7].c_str());
			H.WidthM = std::atof(C[8].c_str());
			H.Class = C[13];
			Out.push_back(H);
		}
		return Out;
	}

	struct HairpinScene
	{
		bool bPlaced = false;
		bool bResolved = false;
		int Contacts = 0;
		double Seconds = 0.0;
		bool bReversed = false;
		std::string Note;
	};

	/** A truck and a bus meet at the hairpin: the truck Lead metres before it driving +s (or -s with bTruckAgainst), the bus as far beyond coming the other way.
	 *  Resolved when each has come within 15 m of the hairpin and then got 45 m past it (or left the world after it). */
	HairpinScene MeetAt(const Network& Net, const RoadLocator& Loc, Vec2 P, double Z, bool bTruckAgainst, double Seconds, bool bTrace = false)
	{
		HairpinScene Sc;
		RoadLocation L;
		if (!Loc.Locate(P, Z, -1, L) || Net.IsConnectorRoad(L.Road)) { Sc.Note = "not on a graph road"; return Sc; }
		const Road& R = Net.RoadOf(L.Road);
		WorldParams Wp;
		Wp.bAllVisible = true;
		Wp.bDebug = bTrace;
		TrafficWorld W;
		W.Init(Net, Wp);
		int Truck = -1, Bus = -1, Pers = 0;
		for (size_t I = 0; I < W.Types.size(); ++I)
		{
			if (W.Types[I].Name == "Goods truck" && Truck < 0) Truck = static_cast<int>(I);
			if (W.Types[I].Name == "Hill bus" && Bus < 0) Bus = static_cast<int>(I);
		}
		for (size_t I = 0; I < W.Personalities.size(); ++I) if (W.Personalities[I].Name == "Normal") Pers = static_cast<int>(I);
		// both are already on the road heading for each other (as two that came in from both ends at once): the entry reservation is off while they are put in
		W.Params.bReserveEntry = false;
		const int TDir = bTruckAgainst ? -1 : 1;
		int IdT = -1, IdB = -1;
		// each vehicle on its side of the hairpin (Side +1: towards the road's end), up to 50 m away on the hairpin's road; with less than 15 m there it starts
		// 35 m into the next road beyond the junction (the straightest way on), with a plan that brings it back onto the hairpin's road
		auto Put = [&](int Side, int Type) -> int {
			const double Room = Side > 0 ? R.Length() - L.S - 8.0 : L.S - 8.0;
			if (Room >= 15.0) return W.Spawn(L.Road, -Side, L.S + Side * Min(50.0, Room), Type, Pers, 6.0);
			int Best = -1;
			for (int K : Net.ConnectorsFrom(L.Road, Side > 0 ? 1 : 0))
				if (Best < 0 || (Net.Connector(K).Kind == ConnectorKind::Straight && Net.Connector(Best).Kind != ConnectorKind::Straight)) Best = K;
			if (Best < 0) return -1;
			const NetConnector& Out = Net.Connector(Best);
			const Road& R2 = Net.RoadOf(Out.ToRoad);
			if (R2.Length() < 45.0) return -1;
			const int Dir2 = Out.ToEnd == 0 ? -1 : 1; // towards the junction it shares with the hairpin's road
			std::vector<int> Plan;
			for (int K : Net.ConnectorsFrom(Out.ToRoad, Network::ExitEnd(Dir2)))
				if (Net.Connector(K).ToRoad == L.Road && (Net.Connector(K).ToEnd == 0 ? 1 : -1) == -Side) { Plan.push_back(K); break; }
			if (Plan.empty()) return -1;
			return W.Spawn(Out.ToRoad, Dir2, Out.ToEnd == 0 ? 35.0 : R2.Length() - 35.0, Type, Pers, 6.0, 0, Plan);
		};
		IdT = Put(-TDir, Truck);
		IdB = IdT > 0 ? Put(TDir, Bus) : -1;
		W.Params.bReserveEntry = true;
		if (IdT <= 0 || IdB <= 0) { Sc.Note = "no room on road " + Show(L.Road) + " (" + Show(R.Length()) + " m, hairpin at s " + Show(L.S) + ")"; return Sc; }
		Sc.bPlaced = true;
		bool bNear[2] = { false, false }, bPast[2] = { false, false };
		const int Ids[2] = { IdT, IdB };
		double T = 0.0;
		for (; T < Seconds && !(bPast[0] && bPast[1]); T += 0.05)
		{
			W.Step(0.05);
			for (int K = 0; K < 2; ++K)
			{
				if (bPast[K]) continue;
				const WorldVehicle* V = W.Find(Ids[K]);
				if (V == nullptr) { bPast[K] = bNear[K]; if (!bNear[K]) Sc.Note = "a vehicle left the world before the hairpin"; continue; }
				const Driver& D = V->Brain;
				Sc.bReversed |= D.State == DriverState::Reverse;
				const Vec2 At = Net.RoadOf(D.RoadId).Pos(D.S, 0.0).XY();
				const double Dist = (At - P).Length();
				if (Dist < 15.0) bNear[K] = true;
				if (bNear[K] && Dist > 45.0) bPast[K] = true;
			}
			if (bTrace && std::fmod(T, 2.0) < 0.05)
				for (int K = 0; K < 2; ++K)
					if (const WorldVehicle* V = W.Find(Ids[K]))
					{
						const Driver& D = V->Brain;
						std::printf("    t %5.1f %-11s road %d s %7.1f d %5.2f v %5.2f %s/%s | %s\n", T, D.Type->Name.c_str(), D.RoadId, D.S, D.D, D.V, ToString(D.State), ToString(D.PlanRole), (W.Director().PlanFor(Ids[K]).Why + " || " + D.DebugText.substr(0, 120)).c_str());
					}
			if (!Sc.Note.empty()) break;
		}
		Sc.Seconds = T;
		Sc.Contacts = W.Stats().Contacts;
		Sc.bResolved = bPast[0] && bPast[1];
		return Sc;
	}
}

HTS_TEST(Corridor_ATruckAndABusMeetAtEachRouteHairpin)
{
	// head order 31 Oct: the meeting, reversing and hairpin logic on the corridor's 39 route hairpins (road's C09); both ways round: the truck climbing and
	// descending. Every scene must end with both through the bend, without a contact, within 240 s (design value: a jam a player would wait out at a hairpin)
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const std::vector<RouteHairpin> Hps = ReadHairpins(CorridorDir() + "/hairpins.csv");
	HTS_CHECK_MSG(Hps.size() == 39, Show(static_cast<int>(Hps.size())) + " route hairpins");
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0; // the game's reading (D75): the AI yields and passes on the carriageway only
	Net.Build(C.G, NO, NF);
	GV_REQUIRE_MSG(NF.ErrorCount == 0, NF.ToText());
	RoadLocator Loc;
	Loc.Build(Net);
	int Placed = 0, Resolved = 0, Contacts = 0, Reversed = 0;
	std::vector<int> NotThrough; // hairpin index of every placed scene that did not end with both through
	double Worst = 0.0;
	for (size_t I = 0; I < Hps.size(); ++I)
		for (const bool bAgainst : { false, true })
		{
			const RouteHairpin& H = Hps[I];
			const Vec2 P(H.X, -H.Y);
			const HairpinScene Sc = MeetAt(Net, Loc, P, H.Z, bAgainst, std::atof(HtsTest::Setting("scene_s", "420").c_str()));
			Placed += Sc.bPlaced ? 1 : 0;
			Resolved += Sc.bResolved ? 1 : 0;
			if (Sc.bPlaced && !Sc.bResolved) NotThrough.push_back(static_cast<int>(I));
			Contacts += Sc.Contacts;
			Reversed += Sc.bReversed ? 1 : 0;
			if (Sc.bResolved) Worst = Max(Worst, Sc.Seconds);
			if (!Sc.bResolved || Sc.Contacts > 0 || !HtsTest::Setting("verbose").empty())
				std::printf("    hairpin %2d way %lld (%s, r %.1f m, %.0f deg, %.2f m wide) truck %s: %s in %.1f s, contacts %d%s%s\n", static_cast<int>(I), H.Way, H.Class.c_str(), H.RadiusM, H.TurnDeg,
					H.WidthM, bAgainst ? "-s" : "+s", Sc.bResolved ? "through" : "NOT THROUGH", Sc.Seconds, Sc.Contacts, Sc.bReversed ? ", reversed" : "", Sc.Note.empty() ? "" : (" | " + Sc.Note).c_str());
		}
	std::printf("    %d scenes: %d placed, %d through, %d with reversing, %d contacts, slowest %.1f s\n", static_cast<int>(Hps.size() * 2), Placed, Resolved, Reversed, Contacts, Worst);
	// shortcut: hairpin 38 (way 684112193, road's C06 site) ends 2 m before a junction whose next road gives the harness no place: 76 of 78 scenes; upgrade the
	// harness to place across two junctions if that site matters
	HTS_CHECK_MSG(Placed >= 76, Show(Placed) + " placed");
	// head decision 31 Oct: a permanent stand-off is never acceptable (Reg 21(1) downhill gives way, then the smaller reverses, then the deadlock breaker,
	// NegParams::BreakerAfter). Every placed scene ends with both through within 420 s (design value: the slowest, 329 s, is a bus backing ~150 m at
	// walking pace) except hairpin 0: way 120106737 is 3.75 m wide, a sidehill (drops, walls or open ground of 20-40 % both sides) without a passing
	// place for 1.4 km, where two heavy vehicles face to face have nowhere to go. The game never lets that meeting happen: the entry reservation keeps
	// the second one off the stretch (Corridor_TheEntryRuleKeepsASecondHeavyOffTheHairpin0Road); this scene forces them on with it off
	std::string Stuck;
	for (int I : NotThrough) Stuck += Show(I) + " ";
	HTS_CHECK_MSG(Resolved >= Placed - 2, Show(Resolved) + " of " + Show(Placed) + " through; not through at hairpins " + Stuck);
	for (int I : NotThrough) HTS_CHECK_MSG(I == 0, "hairpin " + Show(I) + " did not end with both through");
	HTS_CHECK_MSG(Contacts == 0, Show(Contacts) + " contacts");
}

/** One meeting scene of the corridor with a trace: --filter Debug_CorridorHairpin --set hp=27 [--set against=1 --set seconds=60]. Only when asked for. */
HTS_TEST(Debug_CorridorHairpin)
{
	if (HtsTest::Setting("hp").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const std::vector<RouteHairpin> Hps = ReadHairpins(CorridorDir() + "/hairpins.csv");
	const int I = std::atoi(HtsTest::Setting("hp").c_str());
	GV_REQUIRE_MSG(I >= 0 && I < static_cast<int>(Hps.size()), "no hairpin " + Show(I));
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0;
	Net.Build(C.G, NO, NF);
	RoadLocator Loc;
	Loc.Build(Net);
	const RouteHairpin& H = Hps[static_cast<size_t>(I)];
	const Vec2 P(H.X, -H.Y);
	RoadLocation L;
	if (Loc.Locate(P, H.Z, -1, L))
	{
		const Road& R = Net.RoadOf(L.Road);
		std::printf("    hairpin %d at road %d s %.1f (length %.1f), half width there %.2f, single lane %d\n", I, L.Road, L.S, R.Length(), R.HalfWidth(L.S), R.SingleLane(L.S) ? 1 : 0);
		if (!HtsTest::Setting("profile").empty())
			for (double S = Max(0.0, L.S - 110.0); S < Min(R.Length(), L.S + 70.0); S += 5.0)
				std::printf("      s %7.1f hw %5.2f curv %7.4f single %d\n", S, R.HalfWidth(S), R.Curv(S), R.SingleLane(S) ? 1 : 0);
	}
	const HairpinScene Sc = MeetAt(Net, Loc, P, H.Z, !HtsTest::Setting("against").empty(), std::atof(HtsTest::Setting("seconds", "60").c_str()), true);
	std::printf("    %s in %.1f s, contacts %d %s\n", Sc.bResolved ? "through" : "NOT THROUGH", Sc.Seconds, Sc.Contacts, Sc.Note.c_str());
}

namespace
{
	struct CorridorCost
	{
		int Vehicles = 0;
		double Median = 0.0, P95 = 0.0, First = 0.0, Planner = 0.0;
		double Phase[6] = {};
	};

	/** The game's spawner and world on the corridor graph around the route start (terrain.json "start"), Steps steps of 0.05 s after the prefill. */
	CorridorCost RunCorridor(const CorridorData& C, double DensityScale, int Steps)
	{
		Network Net;
		FaultList NF;
		NetworkOptions NO;
		NO.Places.VergeUsableMax = 0.0; // the game's (D75)
		Net.Build(C.G, NO, NF);
		TrafficWorld W;
		W.Init(Net, WorldParams());
		SpawnPlanner P;
		SpawnParams Sp;
		Sp.Profile = ProfileFor(QualityLevel::High);
		Sp.Profile.DensityScale = DensityScale;
		Sp.VisibleSpawnLimit = 450.0; // the game's (D78)
		P.Init(Net, Sp);
		const std::vector<SpawnObserver> Obs{ SpawnObserver{ Vec2(10732.969, 4678.288), Vec2(0.0, 0.0) } };
		P.Prefill(W, Obs);
		CorridorCost Out;
		std::vector<double> Each;
		double PlannerMs = 0.0;
		for (int I = 0; I < Steps; ++I)
		{
			const auto T0 = std::chrono::steady_clock::now();
			P.Update(W, Obs, 0.05);
			const auto T1 = std::chrono::steady_clock::now();
			W.Step(0.05);
			const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T1).count();
			PlannerMs += std::chrono::duration<double, std::milli>(T1 - T0).count();
			if (I == 0) Out.First = Ms;
			else Each.push_back(Ms);
		}
		Out.Vehicles = W.VehicleCount();
		if (Each.empty()) Each.push_back(Out.First);
		// the best median of batches of 100 steps: other jobs on the shared machine slow a batch, not the code (as Test_StepCost)
		Out.Median = 1e18;
		for (size_t B = 0; B < Each.size(); B += 100)
		{
			std::vector<double> One(Each.begin() + static_cast<std::ptrdiff_t>(B), Each.begin() + static_cast<std::ptrdiff_t>(std::min(Each.size(), B + 100)));
			std::sort(One.begin(), One.end());
			Out.Median = Min(Out.Median, One[One.size() / 2]);
		}
		std::sort(Each.begin(), Each.end());
		Out.P95 = Each[Each.size() * 95 / 100];
		Out.Planner = PlannerMs / Steps;
		for (int K = 0; K < 6; ++K) Out.Phase[K] = W.Stats().PhaseMs[K] / Steps;
		return Out;
	}
}

HTS_TEST(Corridor_StepCostWithinItsBudget)
{
	// the step budget of Test_StepCost (2.5 ms median, a DESIGN VALUE) on the corridor: the game's own settings (High profile, DensityScale 1.5 of
	// DefaultGame.ini, D74's vehicles per km by class) and perf's heavier load (2.5, the load the P1 regression was measured at)
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	for (const double Density : { 1.5, 2.5 })
	{
		CorridorCost Best;
		Best.Median = 1e18;
		double First = 1e18;
		for (int Run = 0; Run < 2; ++Run) // the best of two runs, each the best of its 100-step batches
		{
			const CorridorCost R = RunCorridor(C, Density, 301);
			First = Min(First, R.First);
			if (R.Median < Best.Median) Best = R;
		}
		Best.First = First;
		std::printf("    density %.1f: %d vehicles, step median %.3f ms, 95th %.3f, first %.1f ms, planner %.3f ms; by phase snapshot %.3f guard %.3f meetings %.3f junctions %.3f drivers %.3f contacts %.3f\n",
			Density, Best.Vehicles, Best.Median, Best.P95, Best.First, Best.Planner, Best.Phase[0], Best.Phase[1], Best.Phase[2], Best.Phase[3], Best.Phase[4], Best.Phase[5]);
		HTS_CHECK_MSG(Best.Vehicles >= 30, Show(Best.Vehicles) + " vehicles: the corridor takes traffic");
#ifndef __SANITIZE_ADDRESS__
		HTS_CHECK_MSG(Best.Median <= 2.5, "median " + Show(Best.Median) + " ms");
		// DESIGN VALUE, higher than the town's 250 ms: the first step builds the passing profiles of the long corridor arms the heavy vehicles of the prefill
		// stand on (184 of 195 ms in the guard phase, measured alone 31 Oct); a one-time hitch on the traffic worker at map start, not every frame
		HTS_CHECK_MSG(Best.First <= 600.0, "first step " + Show(Best.First) + " ms");
#endif
	}
}

/** The corridor's first world step by phase: --filter Debug_CorridorFirstStep --set first=1. Only when asked for. */
HTS_TEST(Debug_CorridorFirstStep)
{
	if (HtsTest::Setting("first").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const CorridorCost R = RunCorridor(C, 1.5, 1);
	std::printf("    first step %.1f ms with %d vehicles: snapshot %.1f guard %.1f meetings %.1f junctions %.1f drivers %.1f contacts %.1f\n", R.First, R.Vehicles, R.Phase[0], R.Phase[1], R.Phase[2],
		R.Phase[3], R.Phase[4], R.Phase[5]);
}

HTS_TEST(Corridor_TheEntryRuleKeepsASecondHeavyOffTheHairpin0Road)
{
	// hairpin 0's road (way 120106737, 3.75 m, no passing place for 1.4 km): with a truck on it, no bus is put on it facing the truck anywhere (spawns obey
	// the entry reservation, head decision 30 Oct), so the face-to-face meeting the scene test forces never happens in the game
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const std::vector<RouteHairpin> Hps = ReadHairpins(CorridorDir() + "/hairpins.csv");
	HTS_REQUIRE(!Hps.empty());
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0;
	Net.Build(C.G, NO, NF);
	RoadLocator Loc;
	Loc.Build(Net);
	RoadLocation L;
	GV_REQUIRE_MSG(Loc.Locate(Vec2(Hps[0].X, -Hps[0].Y), Hps[0].Z, -1, L), "hairpin 0 not on the network");
	const Road& R = Net.RoadOf(L.Road);
	TrafficWorld W;
	W.Init(Net, WorldParams());
	int Truck = -1, Bus = -1;
	for (size_t I = 0; I < W.Types.size(); ++I)
	{
		if (W.Types[I].Name == "Goods truck" && Truck < 0) Truck = static_cast<int>(I);
		if (W.Types[I].Name == "Hill bus" && Bus < 0) Bus = static_cast<int>(I);
	}
	HTS_REQUIRE(W.Spawn(L.Road, 1, Max(10.0, L.S - 50.0), Truck, 0, 6.0) > 0);
	int Refused = 0, Tried = 0;
	for (double S = L.S - 30.0; S < R.Length() - 10.0; S += 25.0)
	{
		if (S < 10.0) continue;
		++Tried;
		Refused += W.Spawn(L.Road, -1, S, Bus, 0, 6.0) < 0 ? 1 : 0;
	}
	HTS_CHECK(Tried > 20);
	HTS_CHECK_MSG(Refused == Tried, Show(Refused) + " of " + Show(Tried) + " refused");
}

HTS_TEST(Corridor_TheEntryRuleHoldsAgainstThePlayerOnTheHairpin0Road)
{
	// head 31 Oct: an AI heavy vehicle never enters a no-passing stretch the player's truck occupies coming the other way. Hairpin 0's road (3.75 m, no
	// passing place for 1.4 km): the player's truck on it, standing and then driving; a bus spawned on it facing him is refused anywhere ahead of him, and
	// a bus coming in from the next road beyond the end he drives to, with a plan into his road, waits at the junction the whole time
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const std::vector<RouteHairpin> Hps = ReadHairpins(CorridorDir() + "/hairpins.csv");
	HTS_REQUIRE(!Hps.empty());
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0;
	Net.Build(C.G, NO, NF);
	RoadLocator Loc;
	Loc.Build(Net);
	RoadLocation L;
	GV_REQUIRE_MSG(Loc.Locate(Vec2(Hps[0].X, -Hps[0].Y), Hps[0].Z, -1, L), "hairpin 0 not on the network");
	const Road& R = Net.RoadOf(L.Road);
	WorldParams Wp;
	Wp.bAllVisible = true;
	TrafficWorld W;
	W.Init(Net, Wp);
	int Bus = -1, Pers = 0;
	for (size_t I = 0; I < W.Types.size(); ++I)
		if (W.Types[I].Name == "Hill bus" && Bus < 0) Bus = static_cast<int>(I);
	for (size_t I = 0; I < W.Personalities.size(); ++I) if (W.Personalities[I].Name == "Normal") Pers = static_cast<int>(I);
	HTS_REQUIRE(Bus >= 0);
	// the player's Tahr-sized truck (D80 box): driving +s towards the road's end 1
	Body P;
	P.Road = L.Road;
	P.S = L.S;
	P.D = 0.0;
	P.Dir = 1;
	P.HalfLen = 4.8;
	P.HalfWidth = 1.4;
	P.bIsPlayer = true;
	P.AgentId = -1;
	W.SetPlayer(P);
	// 1. spawns facing him on his road: refused everywhere ahead of him
	int Tried = 0, Refused = 0;
	for (double S = L.S + 20.0; S < R.Length() - 10.0; S += 25.0)
	{
		++Tried;
		Refused += W.Spawn(L.Road, -1, S, Bus, Pers, 6.0) < 0 ? 1 : 0;
	}
	HTS_CHECK(Tried > 20);
	HTS_CHECK_MSG(Refused == Tried, Show(Refused) + " of " + Show(Tried) + " refused");
	// 2. a bus on the next road beyond end 1, planned into his road towards him
	int Into = -1, From = -1, FromDir = 0;
	double FromS = 0.0;
	for (int K : Net.ConnectorsFrom(L.Road, 1))
	{
		const NetConnector& Out = Net.Connector(K);
		const Road& R2 = Net.RoadOf(Out.ToRoad);
		if (R2.Length() < 60.0) continue;
		const int Dir2 = Out.ToEnd == 0 ? -1 : 1; // towards the junction
		for (int Kb : Net.ConnectorsFrom(Out.ToRoad, Network::ExitEnd(Dir2)))
			if (Net.Connector(Kb).ToRoad == L.Road && Net.Connector(Kb).ToEnd == 1) { Into = Kb; From = Out.ToRoad; FromDir = Dir2; FromS = Out.ToEnd == 0 ? 45.0 : R2.Length() - 45.0; }
		if (Into >= 0) break;
	}
	GV_REQUIRE_MSG(Into >= 0, "no road beyond end 1 with a way back in");
	const int Id = W.Spawn(From, FromDir, FromS, Bus, Pers, 6.0, 0, std::vector<int>{ Into });
	HTS_REQUIRE(Id > 0);
	bool bHeld = false, bEntered = false;
	for (int Step = 0; Step < 1800; ++Step) // 90 s: 30 s standing, then 60 s driving at 3 m/s towards the junction
	{
		if (Step >= 600)
		{
			P.S = Min(P.S + 3.0 * 0.05, R.Length() - 40.0);
			P.VAlong = 3.0;
			W.SetPlayer(P);
		}
		W.Step(0.05);
		const WorldVehicle* V = W.Find(Id);
		HTS_REQUIRE(V != nullptr);
		bEntered |= V->Brain.RoadId == L.Road;
		bHeld |= V->bEntryHeld;
	}
	HTS_CHECK_MSG(!bEntered, "the bus drove onto the player's no-passing stretch");
	HTS_CHECK_MSG(bHeld, "the bus was never held at the junction");
	HTS_CHECK(W.Stats().Contacts == 0);
}

/** How far two graph v2 files' roads lie apart near a point: --filter Debug_GraphV2Diff --set a=old.json --set b=new.json --set x=7207 --set y=226 (grid metres,
 *  y north) [--set r=300]. For each station of A within r: the distance to the nearest station of B. Only when asked for. */
HTS_TEST(Debug_GraphV2Diff)
{
	if (HtsTest::Setting("a").empty() || HtsTest::Setting("b").empty()) return;
	std::string Ta, Tb;
	GV_REQUIRE_MSG(ReadText(HtsTest::Setting("a"), Ta) && ReadText(HtsTest::Setting("b"), Tb), "cannot read a or b");
	RoadGraph Ga, Gb;
	FaultList Fa, Fb;
	GV_REQUIRE_MSG(LoadGraphV2(Ta, GraphV2Frame(), Ga, Fa) && LoadGraphV2(Tb, GraphV2Frame(), Gb, Fb), Fa.ToText() + Fb.ToText());
	const Vec2 At(std::atof(HtsTest::Setting("x", "0").c_str()), -std::atof(HtsTest::Setting("y", "0").c_str()));
	const double Rr = std::atof(HtsTest::Setting("r", "300").c_str());
	std::vector<Vec2> Pb;
	for (const GraphRoad& R : Gb.Roads)
		for (int I = 0; I < R.N(); ++I)
			if ((Vec2(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]) - At).Length() < Rr + 100.0) Pb.push_back(Vec2(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]));
	std::vector<double> D;
	for (const GraphRoad& R : Ga.Roads)
		for (int I = 0; I < R.N(); ++I)
		{
			const Vec2 P(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]);
			if ((P - At).Length() > Rr) continue;
			double Best = 1e18;
			for (const Vec2& Q : Pb) Best = Min(Best, (Q - P).Length());
			D.push_back(Best);
		}
	std::sort(D.begin(), D.end());
	if (D.empty()) { std::printf("    no station of a within %.0f m\n", Rr); return; }
	std::printf("    %d stations of a within %.0f m of (%.0f, %.0f): nearest b station median %.2f m, 90th %.2f, worst %.2f\n", static_cast<int>(D.size()), Rr, At.X, -At.Y, D[D.size() / 2],
		D[D.size() * 9 / 10], D.back());
}

/** Where the corridor's traffic leaves the carriageway: --filter Debug_CorridorOffRoad --set x=7207 --set y=226 (grid, y north) [--set seconds=120]. The
 *  game's spawner around the point; every 0.5 s each vehicle's body beyond the lanes' edge (|d| + half width - hw), by driver state. Only when asked for. */
HTS_TEST(Debug_CorridorOffRoad)
{
	if (HtsTest::Setting("x").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0;
	Net.Build(C.G, NO, NF);
	TrafficWorld W;
	W.Init(Net, WorldParams());
	SpawnPlanner P;
	SpawnParams Sp;
	Sp.Profile = ProfileFor(QualityLevel::High);
	Sp.Profile.DensityScale = 1.5;
	P.Init(Net, Sp);
	const Vec2 At(std::atof(HtsTest::Setting("x").c_str()), -std::atof(HtsTest::Setting("y", "0").c_str()));
	const std::vector<SpawnObserver> Obs{ SpawnObserver{ At, Vec2(0.0, 0.0) } };
	P.Prefill(W, Obs);
	const double Seconds = std::atof(HtsTest::Setting("seconds", "120").c_str());
	std::map<std::string, std::vector<double>> ByState;
	int Samples = 0;
	for (double T = 0.0; T < Seconds; T += 0.05)
	{
		P.Update(W, Obs, 0.05);
		W.Step(0.05);
		if (std::fmod(T, 0.5) > 0.05) continue;
		for (int V = 0; V < W.VehicleCount(); ++V)
		{
			const Driver& D = W.VehicleAt(V).Brain;
			if (Net.IsConnectorRoad(D.RoadId)) continue;
			const Road& R = Net.RoadOf(D.RoadId);
			if ((R.Pos(D.S, 0.0).XY() - At).Length() > 1500.0) continue;
			++Samples;
			const double Over = std::fabs(D.D) + D.HalfWidth() - R.HalfWidth(D.S);
			ByState[std::string(ToString(D.State)) + (R.SingleLane(D.S) ? " (single lane)" : " (two lanes)")].push_back(Over);
		}
	}
	std::printf("    %d samples within 1.5 km\n", Samples);
	for (auto& [K, V] : ByState)
	{
		std::sort(V.begin(), V.end());
		int Off = 0;
		for (double X : V) Off += X > 0.10 ? 1 : 0;
		std::printf("    %-34s %6d samples: beyond the edge > 0.1 m in %5.1f %%, median %+.2f m, 95th %+.2f m, worst %+.2f m\n", K.c_str(), static_cast<int>(V.size()),
			100.0 * Off / Max(1, static_cast<int>(V.size())), V[V.size() / 2], V[V.size() * 95 / 100], V.back());
	}
}

/** The corridor roads near a point: --filter Debug_CorridorNear --set x=7207 --set y=226 (grid, y north) [--set r=120]. Only when asked for. */
HTS_TEST(Debug_CorridorNear)
{
	if (HtsTest::Setting("x").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	const Vec2 At(std::atof(HtsTest::Setting("x").c_str()), -std::atof(HtsTest::Setting("y", "0").c_str()));
	const double Rr = std::atof(HtsTest::Setting("r", "120").c_str());
	static const char* const Cls[] = { "NH", "SH", "MDR", "ODR", "VIL", "TRK" };
	for (size_t Ri = 0; Ri < C.G.Roads.size(); ++Ri)
	{
		const GraphRoad& R = C.G.Roads[Ri];
		double Best = 1e18;
		for (int I = 0; I < R.N(); ++I) Best = Min(Best, (Vec2(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]) - At).Length());
		if (Best <= Rr)
			std::printf("    road %4d key %-22s %s width %.2f length %7.1f nearest %.1f m\n", static_cast<int>(Ri), R.Key.c_str(), Cls[ClampInt(R.Cls, 0, 5)], R.Width, R.Length(), Best);
	}
	for (size_t J = 0; J < C.G.Junctions.size(); ++J)
	{
		const GraphJunction& Jn = C.G.Junctions[J];
		if ((Vec2(Jn.X, Jn.Y) - At).Length() > Rr) continue;
		double Bulge = 0.0; // how far its connectors stray from the node
		for (const GraphConnector& Cn : C.G.Connectors)
			if (Cn.J == static_cast<int>(J))
				for (int T = 0; T <= 16; ++T) Bulge = Max(Bulge, (Cn.BezierPoint(T / 16.0).XY() - Vec2(Jn.X, Jn.Y)).Length());
		std::printf("    junction %4d at (%.0f, %.0f) %s, %d arms, step back %.1f m, connectors reach %.1f m from the node\n", static_cast<int>(J), Jn.X, Jn.Y, ToString(Jn.Kind),
			static_cast<int>(Jn.Arms.size()), Jn.R, Bulge);
	}
}

/** Where the traffic's graph and another graph (the level's own) part: --filter Debug_GraphDrift --set other=<dir with graph_v2.json + terrain.json>
 *  [--set x=.. --set y=.. --set r=..]. Per station of the traffic's graph, the distance to the other graph's nearest centreline and the height there. */
HTS_TEST(Debug_GraphDrift)
{
	if (HtsTest::Setting("other").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	std::string Text, Terrain, Err;
	const std::string Dir = HtsTest::Setting("other");
	GV_REQUIRE_MSG(ReadText(Dir + "/graph_v2.json", Text) && ReadText(Dir + "/terrain.json", Terrain), "cannot read " + Dir);
	GraphV2Frame Frame;
	GV_REQUIRE_MSG(FrameFromTerrainJson(Terrain, Frame, Err), Err);
	RoadGraph O;
	FaultList OF;
	GV_REQUIRE_MSG(LoadGraphV2(Text, Frame, O, OF), OF.ToText(10));
	const double Cx = std::atof(HtsTest::Setting("x", "0").c_str()), Cy = std::atof(HtsTest::Setting("y", "0").c_str());
	const double Rad = std::atof(HtsTest::Setting("r", "1e9").c_str());
	struct Worst { double Dxy, Dz; int Road; double S, X, Y, Dhw; };
	std::vector<Worst> All;
	for (int Ri = 0; Ri < static_cast<int>(C.G.Roads.size()); ++Ri)
	{
		const GraphRoad& R = C.G.Roads[static_cast<size_t>(Ri)];
		for (int I = 0; I < R.N(); ++I)
		{
			const size_t K = static_cast<size_t>(I);
			if (std::hypot(R.X[K] - Cx, R.Y[K] - Cy) > Rad) continue;
			if (!HtsTest::Setting("road").empty() && (Ri != std::atoi(HtsTest::Setting("road").c_str()) || R.S[K] < std::atof(HtsTest::Setting("s0", "0").c_str()) || R.S[K] > std::atof(HtsTest::Setting("s1", "1e9").c_str()))) continue;
			double Best = 1e18, BestZ = 0.0, BestHw = 0.0;
			for (const GraphRoad& Q : O.Roads)
				for (int J = 0; J + 1 < Q.N(); ++J)
				{
					const size_t A = static_cast<size_t>(J), B = A + 1;
					if (std::fabs(Q.X[A] - R.X[K]) > 60.0 || std::fabs(Q.Y[A] - R.Y[K]) > 60.0) continue;
					const double Ex = Q.X[B] - Q.X[A], Ey = Q.Y[B] - Q.Y[A], L2 = Ex * Ex + Ey * Ey;
					const double T = L2 > 1e-12 ? std::clamp(((R.X[K] - Q.X[A]) * Ex + (R.Y[K] - Q.Y[A]) * Ey) / L2, 0.0, 1.0) : 0.0;
					const double D = std::hypot(Q.X[A] + T * Ex - R.X[K], Q.Y[A] + T * Ey - R.Y[K]);
					if (D < Best) { Best = D; BestZ = Q.Z[A] + T * (Q.Z[B] - Q.Z[A]); BestHw = Q.Hw[A] + T * (Q.Hw[B] - Q.Hw[A]); }
				}
			All.push_back({ Best, R.Z[K] - BestZ, Ri, R.S[K], R.X[K], R.Y[K], R.Hw[K] - BestHw });
		}
	}
	GV_REQUIRE_MSG(!All.empty(), "no station in range");
	int HwWider = 0; double HwWorst = 0.0;
	for (const Worst& W : All) { HwWider += W.Dhw > 0.05 ? 1 : 0; HwWorst = std::max(HwWorst, W.Dhw); }
	std::printf("    half width: %d stations wider in the traffic graph than in the other by over 5 cm, worst %.2f m\n", HwWider, HwWorst);
	std::vector<double> Dxy, Dz;
	for (const Worst& W : All) { Dxy.push_back(W.Dxy); Dz.push_back(std::fabs(W.Dz)); }
	std::sort(Dxy.begin(), Dxy.end());
	std::sort(Dz.begin(), Dz.end());
	auto Pct = [](const std::vector<double>& V, double P) { return V[static_cast<size_t>(P * static_cast<double>(V.size() - 1))]; };
	int Over1 = 0, Over05z = 0;
	for (const Worst& W : All) { Over1 += W.Dxy > 1.0 ? 1 : 0; Over05z += std::fabs(W.Dz) > 0.5 ? 1 : 0; }
	std::printf("    %zu stations: xy p50 %.2f p95 %.2f max %.2f m (%d over 1 m); |z| p50 %.2f p95 %.2f max %.2f m (%d over 0.5 m)\n", All.size(), Pct(Dxy, 0.5), Pct(Dxy, 0.95), Dxy.back(), Over1,
		Pct(Dz, 0.5), Pct(Dz, 0.95), Dz.back(), Over05z);
	std::sort(All.begin(), All.end(), [](const Worst& A, const Worst& B) { return A.Dxy + std::fabs(A.Dz) > B.Dxy + std::fabs(B.Dz); });
	for (size_t I = 0; I < All.size() && I < 15; ++I)
		std::printf("      road %d %s s %.1f at (%.1f, %.1f): xy %.2f m, z %+.2f m\n", All[I].Road, C.G.Roads[static_cast<size_t>(All[I].Road)].Key.c_str(), All[I].S, All[I].X, All[I].Y, All[I].Dxy, All[I].Dz);
}

/** Where the locator puts a spot (game metres): --filter Debug_LocateSpot --set x=.. --set y=.. --set z=.. [--set yaw=deg]. Prints the nearest roads and their height. */
HTS_TEST(Debug_LocateSpot)
{
	if (HtsTest::Setting("x").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	Net.Build(C.G, NetworkOptions(), NF);
	RoadLocator Loc;
	Loc.Build(Net);
	const Vec2 P(std::atof(HtsTest::Setting("x").c_str()), std::atof(HtsTest::Setting("y").c_str()));
	const double Z = std::atof(HtsTest::Setting("z", "0").c_str()), Yaw = std::atof(HtsTest::Setting("yaw", "0").c_str()) * 3.14159265358979 / 180.0;
	RoadLocation L;
	const bool bOk = Loc.Locate(P, Z, -1, L, Vec2(std::cos(Yaw), std::sin(Yaw)));
	std::printf("    locate (%.2f, %.2f) z %.2f: %s road %d s %.1f d %.2f\n", P.X, P.Y, Z, bOk ? "on" : "NOT ON A ROAD", L.Road, L.S, L.D);
	if (bOk)
	{
		// the centre of the truck's own lane (a two-lane road: half the half width either side; the side by the way it faces) and its heading there
		const Road& Rd = Net.RoadOf(L.Road);
		const bool bWith = Rd.Tangent(L.S).Dot(Vec2(std::cos(Yaw), std::sin(Yaw))) >= 0.0;
		const double LaneD = (bWith ? -1.0 : 1.0) * 0.5 * Rd.HalfWidth(L.S); // left-hand traffic: with the road at negative d (the brain's, as Play logs show)
		const Vec3 Q = Rd.Pos(L.S, LaneD);
		const Vec2 T = Rd.Tangent(L.S) * (bWith ? 1.0 : -1.0);
		std::printf("    own lane centre d %.2f: x %.2f y %.2f z %.2f yaw %.1f (a %.1f m wide truck there clears the centre line by %.2f m; where it stands now: %.2f)\n", LaneD, Q.X, Q.Y, Q.Z,
			std::atan2(T.Y, T.X) * 180.0 / 3.14159265358979, 2.6, std::fabs(LaneD) - 1.3, LaneD * L.D > 0.0 ? std::fabs(L.D) - 1.3 : -std::fabs(L.D) - 1.3);
	}
	for (int R = 0; R < Net.RoadCount(); ++R)
	{
		const Road& Rd = Net.RoadOf(R);
		double S = 0.0, D = 0.0;
		Rd.Project(P, S, D);
		if (std::fabs(D) > 15.0 || (Rd.Pos(S, D).XY() - P).Length() > 15.0) continue;
		std::printf("      road %d %s s %.1f d %.2f half %.2f z %.2f (dz %+.2f) tangent.facing %+.2f\n", R, Net.GraphRoadOf(R).Key.c_str(), S, D, Rd.HalfWidth(S), Rd.Point(S).Z, Rd.Point(S).Z - Z, Rd.Tangent(S).Dot(Vec2(std::cos(Yaw), std::sin(Yaw))));
	}
}

/** A game road id (the network's, as the Play log prints it) at s: --filter Debug_NetRoadAt --set road=N --set s=S. */
HTS_TEST(Debug_NetRoadAt)
{
	if (HtsTest::Setting("road").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	Net.Build(C.G, NetworkOptions(), NF);
	const int R = std::atoi(HtsTest::Setting("road").c_str());
	GV_REQUIRE_MSG(R >= 0 && R < Net.RoadCount(), "no road " + Show(R));
	const double S = std::atof(HtsTest::Setting("s", "0").c_str());
	const Road& Rd = Net.RoadOf(R);
	const Vec3 P = Rd.Point(S);
	std::printf("    net road %d (%s, %.1f m, half %.2f) at s %.1f: x %.2f y %.2f z %.2f\n", R, Net.GraphRoadOf(R).Key.c_str(), Rd.Length(), Rd.HalfWidth(S), S, P.X, P.Y, P.Z);
}

/** The room beside a vehicle standing at a spot (the producer's 1 Nov case): --filter Debug_SpotRoom --set spotroom=1 [--set road=208 --set s=8
 *  --set d=1.54 --set dir=-1]. Prints the sample's widths and drops, then RoomLeft and SpotFits for each class, with the standard margins and with the
 *  walking-pace margins. Only when asked for. */
HTS_TEST(Debug_SpotRoom)
{
	if (HtsTest::Setting("spotroom").empty()) return;
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	Net.Build(C.G, NetworkOptions(), NF);
	const int R = std::atoi(HtsTest::Setting("road", "208").c_str());
	const double S = std::atof(HtsTest::Setting("s", "8").c_str());
	const double D = std::atof(HtsTest::Setting("d", "1.54").c_str());
	const int Dir = std::atoi(HtsTest::Setting("dir", "-1").c_str());
	GV_REQUIRE_MSG(R >= 0 && R < Net.RoadCount(), "no road " + Show(R));
	const Road& Rd = Net.RoadOf(R);
	Corridor Cor;
	Cor.R = &Rd;
	const int I = Rd.Index(S);
	std::printf("    road %d (%s) at s %.1f: half %.3f, bay L %.2f R %.2f, verge L %.2f R %.2f, drop L %d R %d, radius %.1f, grade(+s) %+.1f %%\n",
		R, Net.GraphRoadOf(R).Key.c_str(), S, Rd.HalfWidth(S), Rd.BayLeftAt(S), Rd.BayRightAt(S), Rd.VergeLeftAtIndex(I), Rd.VergeRightAtIndex(I),
		Rd.DropLeftAtIndex(I) ? 1 : 0, Rd.DropRightAtIndex(I) ? 1 : 0, Cor.Radius(S), 100.0 * Rd.Grade(S, 1));
	// the player's truck as the game hands it to the director (its colliding parts' box, 9.8 x 2.6 m: D80)
	const VehicleEnvelope Truck = EnvelopeFromSize(9.8, 2.6, true, false);
	std::printf("    standing truck %.2f x %.2f (mirrors %.2f, height %.2f) at d %+.2f dir %+d\n", Truck.Length(), Truck.Width, Truck.MirrorWidth, Truck.Height, D, Dir);
	NegAgent Y;
	Y.Id = 1;
	Y.Env = &Truck;
	Y.Dir = Dir;
	Y.S = S;
	Y.D = D;
	Y.V = 0.0;
	Y.Rear = PoseOnRoad(Cor, Truck, S, D, Dir);
	NegParams Walk;
	Walk.EdgeMargin = 0.0;
	Walk.TrackAllowance = 0.0;
	Walk.DropMargin = 0.15;
	Negotiator N, NW;
	NW.Params = Walk;
	for (VehicleClass Cl : { VehicleClass::Car, VehicleClass::ThreeWheeler, VehicleClass::Suv, VehicleClass::Lcv, VehicleClass::Bus, VehicleClass::RigidTruck })
	{
		const VehicleEnvelope P = ClassEnvelope(Cl);
		double MFit = 0.0;
		const bool bFit = N.SpotFits(Cor, Truck, S, Dir, P, &MFit);
		const double Room = N.RoomLeft(Cor, Y, P);
		const double RoomW = NW.RoomLeft(Cor, Y, P);
		std::printf("    %-14s w %.2f mirrors %.2f: RoomLeft %+.3f (walking %+.3f) | SpotFits %s margin %+.3f | passage speed for %.2f m = %.2f m/s\n",
			P.Name.c_str(), P.Width, P.MirrorWidth, Room, RoomW, bFit ? "yes" : "no", MFit, Room, PassingSpeedFor(Room));
	}
}


namespace
{
	/** The truck standing at a spot (game metres, yaw degrees) with the game's traffic around it for Seconds: what the shells would do. Launched = a
	 *  car the engine's contact prediction hands to physics (UpdateBodies: PredictHardContact with the shells' boxes, the mirrors included);
	 *  Brushes = steps a car's box is inside the truck's at all; OffRoad = steps a car near the truck has its body more than 0.3 m past its road's edge. */
	struct StandingScene
	{
		bool bOnRoad = false;
		int Launched = 0, Brushes = 0, OffRoad = 0, Near = 0;
		std::string First;
	};

	StandingScene StandAt(const CorridorData& C, double X, double Y, double Z, double YawDeg, double Seconds)
	{
		StandingScene Out;
		Network Net;
		FaultList NF;
		NetworkOptions NO;
		NO.Places.VergeUsableMax = 0.0; // the game's (D75)
		Net.Build(C.G, NO, NF);
		RoadLocator Loc;
		Loc.Build(Net);
		TrafficWorld W;
		W.Init(Net, WorldParams());
		SpawnPlanner P;
		SpawnParams Sp;
		Sp.Profile = ProfileFor(QualityLevel::High);
		Sp.Profile.DensityScale = 1.5; // DefaultGame.ini
		Sp.VisibleSpawnLimit = 450.0;  // the game's (D78)
		P.Init(Net, Sp);
		const double Yaw = YawDeg * Pi / 180.0;
		const Vec2 At(X, Y), F(std::cos(Yaw), std::sin(Yaw));
		// the player's Tahr 6x4 as the subsystem measures it (its colliding parts' box: 9.8 x 2.6 m with the mirrors), in halves (D80)
		const double TruckHalfLen = 4.9, TruckHalfWidth = 1.3;
		std::vector<Body> Parts;
		Body Cover;
		Out.bOnRoad = Loc.MakePlayerParts(At, Z, F, Vec2(), TruckHalfLen, TruckHalfWidth, -1, Parts) > 0 && Loc.MergePlayerParts(Parts, Cover);
		if (!Out.bOnRoad) return Out;
		W.SetPlayerParts(Parts);
		const std::vector<SpawnObserver> Obs{ SpawnObserver{ At, Vec2() } };
		P.Prefill(W, Obs);
		P.Welcome(W, Obs[0], -1, 4, 300.0, 60.0);
		const ContactRule Rule;
		const ContactBox Truck{ At, F, TruckHalfLen, TruckHalfWidth, Vec2() };
		std::set<int> Gone;
		for (double T = 0.0; T < Seconds; T += 0.05)
		{
			P.Update(W, Obs, 0.05);
			W.Step(0.05);
			for (int I = 0; I < W.VehicleCount(); ++I)
			{
				const WorldVehicle& V = W.VehicleAt(I);
				if (V.bRemove || V.Brain.Type == nullptr || Gone.count(V.Brain.Id) > 0) continue;
				const VehiclePose Pose = W.PoseOf(V);
				if ((Pose.Position.XY() - At).Length() > 40.0) continue;
				++Out.Near;
				// the shell is the model's box: the brain's length, its width and 0.15 m of mirror a side (design value: the catalogue cars' mirrors)
				const ContactBox Car{ Pose.Position.XY(), Pose.Forward, 0.5 * V.Brain.Type->Length, 0.5 * V.Brain.Type->Width + 0.15, Pose.Forward * Pose.Speed };
				const Road& Rd = Net.RoadOf(V.Brain.RoadId);
				if (std::fabs(V.Brain.D) + 0.5 * V.Brain.Type->Width > Rd.HalfWidth(V.Brain.S) + 0.3 && !Net.IsConnectorRoad(V.Brain.RoadId)) ++Out.OffRoad;
				Out.Brushes += BoxesOverlap(Truck, Car) ? 1 : 0;
				if (PredictHardContact(Truck, Car, 0.1, Rule))
				{
					++Out.Launched;
					Gone.insert(V.Brain.Id); // in the game it leaves the simulation as a wreck
					if (Out.First.empty())
						Out.First = "t " + Show(T) + " " + V.Brain.Type->Name + " road " + Show(V.Brain.RoadId) + " s " + Show(V.Brain.S) + " d " + Show(V.Brain.D) + " at " + Show(Pose.Speed) + " m/s";
				}
			}
		}
		return Out;
	}
}

HTS_TEST(Corridor_TrafficAroundTheStandingTruckAtTheStartIsNeverLaunched)
{
	// the producer, 1 Nov 2026: the truck parked at the corridor start (D-START1, NH 109, Data/Dev/dev_spots.json corridor_start), 0 km/h, and the
	// buses and cars around it lay on the parapet blocks, hung over the valley, one on its side down the slope: the contact prediction handed passing
	// traffic to physics as wrecks at road speed. Three minutes of the game's traffic around the standing truck: no car is ever launched
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	struct Spot { const char* Name; double X, Y, Z, Yaw; };
	// the developer spots the producer stood at on 1 Nov (dev_spots.json; z = the road there): the start, the RCC deck approach (the 14:33 Play log's
	// five wrecks against the truck), the Kosi arch bridge, the hairpin above Kosi
	const Spot Spots[] = { { "corridor_start", 10441.58, 4369.84, 0.0, -176.8 }, { "deck_685432679", 12842.69, 3684.17, 0.0, -124.8 },
		{ "kosi_arch", 7475.17, 880.97, 0.0, 103.5 }, { "hairpin_kosi", 7415.96, 38.92, 0.0, 83.6 } };
	const std::string Only = HtsTest::Setting("spot");
	for (const Spot& S : Spots)
	{
		if (!Only.empty() && Only != S.Name) continue;
		double Z = S.Z;
		if (Z == 0.0) // the road's own height under the spot
		{
			Network Net;
			FaultList NF;
			Net.Build(C.G, NetworkOptions(), NF);
			double Best = 1e18;
			for (int R = 0; R < Net.RoadCount(); ++R)
			{
				double Sr = 0.0, Dr = 0.0;
				Net.RoadOf(R).Project(Vec2(S.X, S.Y), Sr, Dr);
				const double Dist = (Net.RoadOf(R).Pos(Sr, Dr).XY() - Vec2(S.X, S.Y)).Length() + std::fabs(Dr);
				if (Dist < Best) { Best = Dist; Z = Net.RoadOf(R).Point(Sr).Z; }
			}
		}
		const StandingScene Sc = StandAt(C, S.X, S.Y, Z, S.Yaw, std::atof(HtsTest::Setting("seconds", "180").c_str()));
		std::printf("    %-15s on road %d: %d launched, %d brush steps, %d off-road steps of %d near%s%s\n", S.Name, Sc.bOnRoad ? 1 : 0, Sc.Launched, Sc.Brushes, Sc.OffRoad, Sc.Near,
			Sc.First.empty() ? "" : "; first: ", Sc.First.c_str());
		HTS_CHECK_MSG(Sc.bOnRoad, std::string(S.Name) + ": the truck is not on a road");
		HTS_CHECK_MSG(Sc.Near > 100, std::string(S.Name) + ": no traffic came near the truck, the scene proves nothing");
		HTS_CHECK_MSG(Sc.Launched == 0, std::string(S.Name) + ": " + Show(Sc.Launched) + " launched, first " + Sc.First);
	}
}

HTS_TEST(Corridor_TheUphillPlayerAndDownhillSuvNeverStandNoseToNose)
{
	// Producer case 2, 1 Nov 2026: "I'm going uphill and it still didn't stop and didn't take a little left so there could be space
	// for me": a white SUV coming downhill stood nose to nose with the uphill player's truck. The handover's scene: the player drives
	// uphill at 4 m/s on road 208 from s 120 towards s 0, an SUV comes down. The SUV must stop before the meeting, tucked to the hill
	// edge, or reverse to a refuge; never nose to nose.
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0; // the game's reading (D75)
	Net.Build(C.G, NO, NF);
	RoadLocator Loc;
	Loc.Build(Net);
	const Road& Rd = Net.RoadOf(208);
	TrafficWorld W;
	W.Init(Net, WorldParams());
	int SuvType = -1;
	for (size_t I = 0; I < W.Types.size(); ++I)
		if (W.Types[I].Name == "SUV" && SuvType < 0) SuvType = static_cast<int>(I);
	GV_REQUIRE_MSG(SuvType >= 0, "no SUV type");
	const int Suv = W.Spawn(208, +1, 3.0, SuvType, 0, 4.0); // downhill = +s
	GV_REQUIRE_MSG(Suv > 0, "the SUV was refused on road 208 at s 3");
	double PS = 120.0;
	int Hint = 208;
	double MinGap = Unlimited;
	bool bMoved = false;
	const double TruckHalfLen = 4.9, TruckHalfWidth = 1.3;
	for (int I = 0; I < 2400; ++I) // 120 s
	{
		const WorldVehicle* V = W.Find(Suv);
		if (V != nullptr)
		{
			const double FrontGap = (PS - TruckHalfLen) - (V->Brain.S + V->Brain.Type->Length * 0.5);
			MinGap = Min(MinGap, FrontGap);
			// the player climbs until 8 m short of the SUV, then brakes (a driver stopping for the blocked road)
			if (FrontGap > 8.0) { PS -= 4.0 * 0.05; bMoved = true; }
			if (!HtsTest::Setting("trace").empty() && I % 100 == 0)
				std::printf("    t %4.1f player s %6.1f | suv s %6.1f d %5.2f v %4.2f %-10s %-8s%s gap %5.2f\n", W.Now(), PS,
					V->Brain.S, V->Brain.D, V->Brain.V, ToString(V->Brain.State), ToString(W.Director().PlanFor(Suv).Role),
					W.Director().PlanFor(Suv).bBlocked ? " BLOCKED" : "", FrontGap);
		}
		const Vec3 P = Rd.Pos(PS, -0.5); // the player hugs the valley side
		const Vec2 F = Rd.Tangent(PS) * -1.0; // uphill = decreasing s
		std::vector<Body> Parts;
		if (Loc.MakePlayerParts(P.XY(), P.Z, F, F * 4.0, TruckHalfLen, TruckHalfWidth, Hint, Parts) > 0)
		{
			W.SetPlayerParts(Parts);
			Hint = Parts.front().Road;
		}
		W.Step(0.05);
	}
	const WorldVehicle* V = W.Find(Suv);
	GV_REQUIRE_MSG(V != nullptr, "the SUV left the world");
	HTS_CHECK_MSG(bMoved, "the player never moved");
	HTS_CHECK_MSG(W.Stats().Contacts == 0, "contacts in the meeting: " + Show(W.Stats().Contacts));
	HTS_CHECK_MSG(std::fabs(V->Brain.V) < 0.3, "the SUV stands: v " + Show(V->Brain.V));
	HTS_CHECK_MSG(MinGap > 1.0, "never nose to nose: closest front-to-front gap " + Show(MinGap));
	HTS_CHECK_MSG(std::fabs(V->Brain.D) > 0.5, "the SUV stands on its own lane edge, not in the middle: d " + Show(V->Brain.D) + " | " + W.Director().PlanFor(Suv).Why);
}

HTS_TEST(Corridor_TheStandingTruckAtTheProducerSpotLetsTheOncomingCarPass)
{
	// the producer, 1 Nov 2026, case 1: the truck parked on road 208 near s 8 (x -7287.30 y 15081.58, facing 238.7 deg = -s), about 1 m of its body past
	// the hill-side edge. Oncoming cars and rickshaws stopped beside it and froze. The negotiator must see the room the standing body leaves (body to
	// body, mirrors over the edge) and send them past; the SUV must still wait, its body does not fit.
	CorridorData& C = TheCorridor();
	GV_REQUIRE_MSG(C.bOk, C.Why);
	Network Net;
	FaultList NF;
	NetworkOptions NO;
	NO.Places.VergeUsableMax = 0.0; // the game's reading (D75)
	Net.Build(C.G, NO, NF);
	const Road& Rd = Net.RoadOf(208);
	Corridor Cor;
	Cor.R = &Rd;
	const VehicleEnvelope Truck = EnvelopeFromSize(9.8, 2.6, true, false);
	NegAgent Y;
	Y.Id = 1;
	Y.Env = &Truck;
	Y.Dir = -1;
	Y.S = 8.0;
	Y.D = 1.54;
	Y.V = 0.0;
	Y.bPlayer = true;
	Y.Rear = PoseOnRoad(Cor, Truck, Y.S, Y.D, Y.Dir);
	auto Meeting = [&](const VehicleEnvelope& P, int Id, NegState& Out, std::string& Why)
	{
		NegAgent X;
		X.Id = Id;
		X.Env = &P;
		X.Dir = 1;
		X.S = 6.0;
		X.D = 0.0;
		X.V = 1.0;
		X.Rear = PoseOnRoad(Cor, P, X.S, X.D, X.Dir);
		Negotiator N;
		std::vector<NegAgent> Ag = { X, Y };
		N.Step(Cor, Ag, 0.0);
		N.Step(Cor, Ag, 0.1);
		Out = N.CommandFor(Id).State;
		Why = N.CommandFor(Id).Why;
	};
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car), Rickshaw = ClassEnvelope(VehicleClass::ThreeWheeler), Suv = ClassEnvelope(VehicleClass::Suv);
	Negotiator N;
	HTS_CHECK_MSG(N.RoomLeft(Cor, Y, Car) >= 0.0, "the hatchback's body must fit: " + Show(N.RoomLeft(Cor, Y, Car)));
	HTS_CHECK_MSG(N.RoomLeft(Cor, Y, Rickshaw) >= 0.0, "the rickshaw's body must fit: " + Show(N.RoomLeft(Cor, Y, Rickshaw)));
	HTS_CHECK_MSG(N.RoomLeft(Cor, Y, Suv) < 0.0, "the SUV must not fit: " + Show(N.RoomLeft(Cor, Y, Suv)));
	NegState State = NegState::Drive;
	std::string Why;
	Meeting(Car, 2, State, Why);
	HTS_CHECK_MSG(State == NegState::Pass, "the hatchback stays " + std::string(ToString(State)) + ": " + Why);
	Meeting(Rickshaw, 3, State, Why);
	HTS_CHECK_MSG(State == NegState::Pass, "the rickshaw stays " + std::string(ToString(State)) + ": " + Why);
	Meeting(Suv, 4, State, Why);
	HTS_CHECK_MSG(State != NegState::Pass, "the SUV is sent to squeeze where its body does not fit: " + Why);
}
