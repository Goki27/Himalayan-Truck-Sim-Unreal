#include "HtsTest.h"

#include "GraphBuilders.h"
#include "HtsGraph.h"
#include "HtsJson.h"
#include "HtsRandom.h"

#include <chrono>

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	struct LoadResult
	{
		bool bOk = false;
		FaultList Faults;
		RoadGraph Graph;
	};

	LoadResult Load(const std::string& Text, bool bVerifyHash = false)
	{
		LoadResult R;
		LoadOptions Opt;
		Opt.bVerifyHash = bVerifyHash;
		R.bOk = LoadRoadGraph(Text, R.Graph, R.Faults, Opt);
		return R;
	}

	std::string CompactMini() { return WriteRoadGraph(MakeMiniGraph(), false); }

	/** Replaces the first occurrence (or the Which-th one) of From; reports a test failure when it is not there. */
	std::string Replace(std::string Text, const std::string& From, const std::string& To, int Which = 1)
	{
		size_t Pos = std::string::npos;
		for (int I = 0; I < Which; ++I)
		{
			Pos = Text.find(From, Pos == std::string::npos ? 0 : Pos + 1);
			if (Pos == std::string::npos)
			{
				HTS_FAIL("the text does not contain: " + From);
				return Text;
			}
		}
		Text.replace(Pos, From.size(), To);
		return Text;
	}

	/** Loads text that must be refused, and checks that the fault list holds the given code. */
	void ExpectRefused(const std::string& Text, const char* Code, const char* What, bool bVerifyHash = false)
	{
		const LoadResult R = Load(Text, bVerifyHash);
		HTS_CHECK_MSG(!R.bOk, std::string(What) + " was accepted");
		HTS_CHECK_MSG(R.Faults.Has(Code), std::string(What) + " gave no fault \"" + Code + "\":\n" + R.Faults.ToText());
		HTS_CHECK_MSG(R.Graph.Roads.empty() && R.Graph.Connectors.empty(), std::string(What) + ": a refused file must leave an empty graph");
	}

	/** Loads text that must be accepted, with a given warning or info code among the faults. */
	void ExpectAcceptedWith(const std::string& Text, const char* Code, const char* What)
	{
		const LoadResult R = Load(Text);
		HTS_CHECK_MSG(R.bOk, std::string(What) + " was refused:\n" + R.Faults.ToText());
		HTS_CHECK_MSG(R.Faults.Has(Code), std::string(What) + " gave no fault \"" + Code + "\":\n" + R.Faults.ToText());
		HTS_CHECK_MSG(R.Faults.ErrorCount == 0, What);
	}

	/** What the loader promises for any graph it returns: every array has its length and every index is valid. */
	bool IsConsistent(const RoadGraph& G, std::string& Why)
	{
		const int NR = static_cast<int>(G.Roads.size()), NJ = static_cast<int>(G.Junctions.size()), NK = static_cast<int>(G.Connectors.size());
		const int NC = static_cast<int>(G.Components.size()), NS = static_cast<int>(G.Signals.size());
		for (int I = 0; I < NR; ++I)
		{
			const GraphRoad& R = G.Roads[static_cast<size_t>(I)];
			const size_t N = R.S.size();
			if (N < 2) { Why = "road with fewer than 2 stations"; return false; }
			const size_t Sizes[] = { R.X.size(), R.Y.size(), R.Z.size(), R.Hdg.size(), R.Curv.size(), R.Grade.size(), R.Hw.size(), R.El.size(), R.Er.size(), R.Vl.size(),
				R.Vr.size(), R.Dl.size(), R.Dr.size(), R.Sf.size(), R.Sb.size(), R.Bl.size(), R.Br.size() };
			for (size_t Sz : Sizes)
				if (Sz != N) { Why = "array length differs from n"; return false; }
			for (size_t K = 1; K < N; ++K)
				if (!(R.S[K] > R.S[K - 1])) { Why = "s does not increase"; return false; }
			if (R.FromJ < -1 || R.FromJ >= NJ || R.ToJ < -1 || R.ToJ >= NJ) { Why = "junction index"; return false; }
			if (R.Comp < -1 || R.Comp >= NC) { Why = "component index"; return false; }
			if (R.LanesFwd + R.LanesBwd < 1) { Why = "no lanes"; return false; }
			for (size_t K = 0; K < N; ++K)
			{
				if (!(R.Hw[K] > 0.0) || R.El[K] < R.Hw[K] - 1e-3 || R.Er[K] < R.Hw[K] - 1e-3) { Why = "cross-section"; return false; }
				if (R.Bl[K] > 3 || R.Br[K] > 3) { Why = "beyond value"; return false; }
			}
		}
		for (const GraphJunction& J : G.Junctions)
		{
			if (J.Signal < -1 || J.Signal >= NS) { Why = "signal index"; return false; }
			for (const GraphArm& A : J.Arms)
				if (A.Road < 0 || A.Road >= NR || A.End < 0 || A.End > 1) { Why = "arm"; return false; }
		}
		for (const GraphConnector& C : G.Connectors)
		{
			if (C.J < 0 || C.J >= NJ || C.FromRoad < 0 || C.FromRoad >= NR || C.ToRoad < 0 || C.ToRoad >= NR) { Why = "connector index"; return false; }
			if (C.FromEnd < 0 || C.FromEnd > 1 || C.ToEnd < 0 || C.ToEnd > 1) { Why = "connector end"; return false; }
			const GraphRoad& From = G.Roads[static_cast<size_t>(C.FromRoad)];
			const GraphRoad& To = G.Roads[static_cast<size_t>(C.ToRoad)];
			if (C.FromLane >= (C.FromEnd == 1 ? From.LanesFwd : From.LanesBwd)) { Why = "from lane"; return false; }
			if (C.ToLane >= (C.ToEnd == 0 ? To.LanesFwd : To.LanesBwd)) { Why = "to lane"; return false; }
			for (const GraphConflict& X : C.Conflicts)
				if (X.Other < 0 || X.Other >= NK) { Why = "conflict index"; return false; }
		}
		for (const GraphPlace& P : G.Places)
			if (P.Road < 0 || P.Road >= NR) { Why = "place road"; return false; }
		for (const GraphSignal& S : G.Signals)
		{
			if (S.Junction < 0 || S.Junction >= NJ) { Why = "signal junction"; return false; }
			for (const GraphPhase& Ph : S.Phases)
				for (int K : Ph.Connectors)
					if (K < 0 || K >= NK) { Why = "phase connector"; return false; }
		}
		for (const GraphComponent& C : G.Components)
			for (int R : C.Roads)
				if (R < 0 || R >= NR) { Why = "component road"; return false; }
		return true;
	}
}

// ---- the model ------------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphModel_LaneCentresOneLanePerDirection)
{
	GraphRoad R = StraightRoad(Vec2(0, 0), 0.0, 30.0);
	SetCrossSection(R, 3.0);
	HTS_CHECK_NEAR(R.LaneWidthAt(0), 3.0, 1e-12);
	HTS_CHECK_NEAR(R.LaneCenterD(0, true, 0), 1.5, 1e-12);   // increasing s keeps to the left: positive d
	HTS_CHECK_NEAR(R.LaneCenterD(0, false, 0), -1.5, 1e-12); // decreasing s: the right of the reference line
	// facing east the left hand points north (y negative)
	HTS_CHECK_NEAR(R.PointAt(0, 1.5).Y, -1.5, 1e-12);
	HTS_CHECK_NEAR(R.PointAt(0, -1.5).Y, 1.5, 1e-12);
	HTS_CHECK_NEAR(R.PointAt(5, 0.0).X, 15.0, 1e-9);
}

HTS_TEST(GraphModel_LaneCentresMultiLane)
{
	GraphRoad Dual = StraightRoad(Vec2(0, 0), 0.0, 30.0);
	SetCrossSection(Dual, 3.5);
	Dual.LanesFwd = 2;
	Dual.LanesBwd = 0;
	Dual.OneWay = 1;
	// two lanes of 3.5 m in the increasing direction: lane 0 next to the left edge
	HTS_CHECK_NEAR(Dual.LaneWidthAt(0), 3.5, 1e-12);
	HTS_CHECK_NEAR(Dual.LaneCenterD(0, true, 0), 1.75, 1e-12);
	HTS_CHECK_NEAR(Dual.LaneCenterD(0, true, 1), -1.75, 1e-12);

	GraphRoad Three = StraightRoad(Vec2(0, 0), 0.0, 30.0);
	SetCrossSection(Three, 4.5);
	Three.LanesFwd = 2;
	Three.LanesBwd = 1;
	HTS_CHECK_NEAR(Three.LaneWidthAt(0), 3.0, 1e-12);
	HTS_CHECK_NEAR(Three.LaneCenterD(0, true, 0), 3.0, 1e-12);   // 4.5 - 1.5
	HTS_CHECK_NEAR(Three.LaneCenterD(0, true, 1), 0.0, 1e-12);   // 4.5 - 4.5
	HTS_CHECK_NEAR(Three.LaneCenterD(0, false, 0), -3.0, 1e-12); // the one backward lane sits at the right edge
}

HTS_TEST(GraphModel_ArcRoadTurnsTheRightWay)
{
	// A positive sweep turns right: the heading grows and the curvature is positive.
	const GraphRoad Right = ArcRoad(Vec2(0, 0), 50.0, -Pi / 2.0, Pi / 2.0);
	HTS_CHECK(Right.Hdg.back() > Right.Hdg.front());
	HTS_CHECK(Right.Curv[3] > 0.0);
	HTS_CHECK_NEAR(Right.Curv[3], 1.0 / 50.0, 1e-12);
	const GraphRoad Left = ArcRoad(Vec2(0, 0), 50.0, -Pi / 2.0, -Pi / 2.0);
	HTS_CHECK(Left.Hdg.back() < Left.Hdg.front());
	HTS_CHECK(Left.Curv[3] < 0.0);
	// the stations really lie on the circle and s is the arc length
	for (int I = 0; I < Right.N(); ++I)
		HTS_CHECK_NEAR(Vec2(Right.X[static_cast<size_t>(I)], Right.Y[static_cast<size_t>(I)]).Length(), 50.0, 1e-9);
	HTS_CHECK_NEAR(Right.Length(), 50.0 * Pi / 2.0, 1e-9);
}

HTS_TEST(GraphModel_BuilderJunctionKindsAndConflicts)
{
	const RoadGraph G = MakeMiniGraph();
	HTS_REQUIRE(G.Connectors.size() == 6);
	const ConnectorKind Expected[6] = { ConnectorKind::Straight, ConnectorKind::Right, ConnectorKind::Straight, ConnectorKind::Left, ConnectorKind::Left, ConnectorKind::Right };
	for (int K = 0; K < 6; ++K) HTS_CHECK_MSG(G.Connectors[static_cast<size_t>(K)].Kind == Expected[K], "connector " + std::to_string(K));
	// West -> South (right turn) crosses East -> West (straight)
	bool bCross = false;
	for (const GraphConflict& X : G.Connectors[1].Conflicts)
		if (X.Other == 2 && X.Kind == ConflictKind::Cross) bCross = true;
	HTS_CHECK(bCross);
	// both movements leaving West share the start: a diverge conflict
	bool bDiverge = false;
	for (const GraphConflict& X : G.Connectors[0].Conflicts)
		if (X.Other == 1 && X.Kind == ConflictKind::Diverge) bDiverge = true;
	HTS_CHECK(bDiverge);
	// West -> East and South -> East merge
	bool bMerge = false;
	for (const GraphConflict& X : G.Connectors[0].Conflicts)
		if (X.Other == 5 && X.Kind == ConflictKind::Merge) bMerge = true;
	HTS_CHECK(bMerge);
	HTS_CHECK(G.Connectors[0].Len > 15.9 && G.Connectors[0].Len < 16.1); // straight through the pad: 60 -> 76
}

// ---- golden file ----------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphGolden_FileIsCurrent)
{
	const std::string Now = WriteRoadGraph(MakeMiniGraph(), true);
	if (HtsTest::G.bUpdateGolden)
	{
		HTS_REQUIRE(HtsTest::WriteDataFile("mini_graph.json", Now));
		std::printf("    golden file mini_graph.json rewritten (%zu bytes)\n", Now.size());
		return;
	}
	const std::string OnDisk = HtsTest::ReadDataFile("mini_graph.json");
	HTS_REQUIRE(!OnDisk.empty());
	HTS_CHECK_MSG(OnDisk == Now, "mini_graph.json differs from what the writer produces now: if the change is intended, run with --update-golden and tell the generator side");
}

HTS_TEST(GraphGolden_FileLoadsWithoutFaults)
{
	const std::string Text = HtsTest::ReadDataFile("mini_graph.json");
	HTS_REQUIRE(!Text.empty());
	const LoadResult R = Load(Text, true);
	HTS_CHECK_MSG(R.bOk, R.Faults.ToText());
	HTS_REQUIRE(R.bOk);
	HTS_CHECK_EQ(R.Faults.WarningCount, 0);
	HTS_CHECK_EQ(R.Faults.InfoCount, 0);
	const RoadGraph& G = R.Graph;
	HTS_REQUIRE(G.Roads.size() == 3 && G.Junctions.size() == 1 && G.Connectors.size() == 6 && G.Places.size() == 2 && G.Signals.size() == 1 && G.Components.size() == 1);
	HTS_CHECK_EQ(G.Region, std::string("mini"));
	HTS_CHECK_EQ(G.DriveSide, std::string("left"));
	HTS_CHECK(G.bDriveOnLeft());
	HTS_CHECK_EQ(G.Roads[0].Key, std::string("MDR@0"));
	HTS_CHECK_EQ(G.Roads[0].N(), 21);
	HTS_CHECK_NEAR(G.Roads[0].Length(), 60.0, 1e-9);
	HTS_CHECK_NEAR(G.Roads[0].El[14], 5.5, 1e-9); // the bus bay: 3 + 2.5
	HTS_CHECK_NEAR(G.Roads[1].Er[9], 5.5, 1e-9);  // the lay-by
	HTS_CHECK_EQ(static_cast<int>(G.Roads[2].Br[15]), static_cast<int>(Beyond::Drop));
	HTS_CHECK_NEAR(G.Roads[2].Dr[15], 12.0, 1e-9);
	HTS_CHECK_EQ(G.Roads[0].ToJ, 0);
	HTS_CHECK_EQ(G.Roads[2].FromJ, 0);
	HTS_CHECK_EQ(G.Junctions[0].Arms.size(), size_t(3));
	HTS_CHECK(G.Junctions[0].Kind == JunctionKind::T);
	HTS_CHECK_EQ(G.Junctions[0].Signal, 0);
	HTS_CHECK_EQ(G.Signals[0].Phases.size(), size_t(2));
	HTS_CHECK_EQ(G.Signals[0].Phases[1].Connectors.size(), size_t(2));
	HTS_CHECK(G.Places[0].Kind == PlaceKind::BusStop && G.Places[1].Kind == PlaceKind::Passing);
	HTS_CHECK(!G.Components[0].bSpawn);
	std::string Why;
	HTS_CHECK_MSG(IsConsistent(G, Why), Why);
}

// ---- reading and writing ---------------------------------------------------------------------------------------------------------

HTS_TEST(GraphIo_RoundTripIsStableBytes)
{
	for (bool bPretty : { false, true })
	{
		const std::string First = WriteRoadGraph(MakeMiniGraph(), bPretty);
		const LoadResult R = Load(First, true);
		HTS_CHECK_MSG(R.bOk, R.Faults.ToText());
		HTS_REQUIRE(R.bOk);
		const std::string Second = WriteRoadGraph(R.Graph, bPretty);
		HTS_CHECK_MSG(First == Second, bPretty ? "pretty text changed after a read and write" : "compact text changed after a read and write");
	}
}

HTS_TEST(GraphIo_RoundTripKeepsValues)
{
	const RoadGraph A = MakeMiniGraph();
	const LoadResult R = Load(WriteRoadGraph(A, false), true);
	HTS_REQUIRE(R.bOk);
	const RoadGraph& B = R.Graph;
	for (size_t I = 0; I < A.Roads.size(); ++I)
	{
		const GraphRoad &X = A.Roads[I], &Y = B.Roads[I];
		HTS_CHECK_EQ(X.Uid, Y.Uid);
		HTS_CHECK_EQ(X.Key, Y.Key);
		HTS_CHECK_EQ(X.N(), Y.N());
		for (int K = 0; K < X.N(); ++K)
		{
			const size_t S = static_cast<size_t>(K);
			HTS_CHECK_NEAR(X.X[S], Y.X[S], 5e-4);
			HTS_CHECK_NEAR(X.Hdg[S], Y.Hdg[S], 5e-7);
			HTS_CHECK_NEAR(X.Hw[S], Y.Hw[S], 5e-4);
			HTS_CHECK_NEAR(X.El[S], Y.El[S], 5e-4);
			HTS_CHECK_NEAR(X.Er[S], Y.Er[S], 5e-4);
			HTS_CHECK_EQ(X.Bl[S], Y.Bl[S]);
		}
	}
	for (size_t K = 0; K < A.Connectors.size(); ++K)
	{
		HTS_CHECK(A.Connectors[K].Kind == B.Connectors[K].Kind);
		HTS_CHECK_EQ(A.Connectors[K].Conflicts.size(), B.Connectors[K].Conflicts.size());
		for (int I = 0; I < 12; ++I) HTS_CHECK_NEAR(A.Connectors[K].Bez[I], B.Connectors[K].Bez[I], 5e-4);
	}
}

HTS_TEST(GraphIo_HashDetectsAnyEdit)
{
	const std::string Text = CompactMini();
	HTS_CHECK(Load(Text, true).bOk);
	// a harmless-looking edit (a name) is caught
	const std::string Edited = Replace(Text, "West Road", "Wesx Road");
	const LoadResult R = Load(Edited, true);
	HTS_CHECK(!R.bOk);
	HTS_CHECK(R.Faults.Has("hash_mismatch"));
	HTS_CHECK_EQ(R.Faults.ErrorCount, 1);
	HTS_CHECK(Load(Edited, false).bOk); // verification is optional
	// an upper-case hash is the same hash
	const size_t At = Text.find("\"hash\":\"") + 8;
	std::string Upper = Text;
	for (size_t I = At; I < At + 16; ++I) Upper[I] = static_cast<char>(std::toupper(static_cast<unsigned char>(Upper[I])));
	HTS_CHECK(Load(Upper, true).bOk);
	// cut off text is refused, whatever the cut
	HTS_CHECK(!Load(Text.substr(0, Text.size() - 5), true).bOk);
}

HTS_TEST(GraphIo_HashErrors)
{
	const std::string Text = CompactMini();
	ExpectRefused(Replace(Text, "\"hash\":\"", "\"hash\":\"zz"), "bad_hash", "hash with a wrong length", true);
	std::string NonHex = Text;
	NonHex[Text.find("\"hash\":\"") + 8] = 'g';
	{
		const LoadResult R = Load(NonHex, true);
		HTS_CHECK(!R.bOk);
		HTS_CHECK(R.Faults.Has("bad_hash"));
	}
	HTS_CHECK(!Load(Replace(Text, "\"hash\":\"", "\"hxsh\":\""), true).bOk); // key missing
}

HTS_TEST(GraphIo_TextHashHelper)
{
	uint64_t H = 0;
	size_t Off = 0;
	HTS_CHECK(!ComputeGraphTextHash("{}", H, &Off));
	HTS_CHECK(!ComputeGraphTextHash("", H, &Off));
	HTS_CHECK(!ComputeGraphTextHash("{\"hash\":\"123\"}", H, &Off));
	const std::string A = "{\"hash\":\"0123456789abcdef\",\"x\":1}";
	const std::string B = "{\"hash\":\"ffffffffffffffff\",\"x\":1}";
	uint64_t HA = 0, HB = 0;
	HTS_REQUIRE(ComputeGraphTextHash(A, HA, &Off));
	HTS_CHECK_EQ(Off, size_t(9));
	HTS_REQUIRE(ComputeGraphTextHash(B, HB));
	HTS_CHECK_EQ(HA, HB); // the digits do not take part in the hash
	HTS_CHECK(ComputeGraphTextHash("{ \"hash\" :\n \"0123456789ABCDEF\" }", H));
	// the key is only looked for at the top of the file
	const std::string Far = std::string(5000, ' ') + "{\"hash\":\"0123456789abcdef\"}";
	HTS_CHECK(!ComputeGraphTextHash(Far, H));
}

// ---- refused files ----------------------------------------------------------------------------------------------------------------

HTS_TEST(GraphRefuse_NotJsonOrWrongShape)
{
	ExpectRefused("", "parse", "empty text");
	ExpectRefused("{", "parse", "cut off text");
	ExpectRefused("[1,2,3]", "bad_type", "an array at the top");
	ExpectRefused("{}", "missing_key", "an empty object");
	ExpectRefused("{\"format\":\"other\",\"version\":1}", "bad_format", "another format");
	ExpectRefused("{\"format\":5}", "bad_type", "a number as the format");
}

HTS_TEST(GraphRefuse_VersionAndHeader)
{
	const std::string Text = CompactMini();
	ExpectRefused(Replace(Text, "\"version\":1", "\"version\":2"), "unsupported_version", "version 2");
	ExpectRefused(Replace(Text, "\"version\":1", "\"version\":0"), "unsupported_version", "version 0");
	ExpectRefused(Replace(Text, "\"version\":1", "\"version\":1.5"), "bad_value", "a fractional version");
	ExpectRefused(Replace(Text, "\"drive_side\":\"left\"", "\"drive_side\":\"middle\""), "bad_value", "a drive side that is neither");
	ExpectRefused(Replace(Text, "\"region\":\"mini\",", ""), "missing_key", "a missing region");
	ExpectRefused(Replace(Text, "\"roads\":3", "\"roads\":4"), "count_mismatch", "a wrong road count");
	ExpectRefused(Replace(Text, "\"connectors\":6", "\"connectors\":5"), "count_mismatch", "a wrong connector count");
	ExpectRefused(Replace(Text, "\"counts\":{\"roads\":3,", "\"counts\":{"), "missing_key", "a missing count");
	ExpectRefused(Replace(Text, "\"counts\":{\"roads\":3,\"junctions\":1,\"connectors\":6,\"places\":2,\"signals\":1,\"components\":1}", "\"counts\":5"), "bad_type", "counts that are not an object");
}

HTS_TEST(GraphRefuse_RoadFields)
{
	const std::string Text = CompactMini();
	ExpectRefused(Replace(Text, "\"speed_kmh\":40,", ""), "missing_key", "a missing speed");
	ExpectRefused(Replace(Text, "\"uid\":1000", "\"uid\":\"x\""), "bad_type", "a text uid");
	ExpectRefused(Replace(Text, "\"uid\":1000", "\"uid\":1000.5"), "bad_value", "a fractional uid");
	ExpectRefused(Replace(Text, "\"dual\":false", "\"dual\":0"), "bad_type", "a number for a bool");
	ExpectRefused(Replace(Text, "\"cls\":2", "\"cls\":9"), "range", "a road class out of range");
	ExpectRefused(Replace(Text, "\"structure\":\"none\"", "\"structure\":\"bridgex\""), "bad_enum", "an unknown structure");
	ExpectRefused(Replace(Text, "\"to_j\":0", "\"to_j\":7"), "range", "a junction index out of range");
	ExpectRefused(Replace(Text, "\"comp\":0", "\"comp\":3"), "range", "a component index out of range");
	ExpectRefused(Replace(Text, "\"speed_kmh\":40", "\"speed_kmh\":0"), "range", "speed zero");
	ExpectRefused(Replace(Text, "\"speed_kmh\":40", "\"speed_kmh\":900"), "range", "speed 900");
	ExpectRefused(Replace(Text, "\"key\":\"MDR@0\"", "\"key\":7"), "bad_type", "a number as the key");
	ExpectRefused(Replace(Text, "\"oneway\":0", "\"oneway\":2"), "range", "oneway 2");
	ExpectRefused(Replace(Text, "\"oneway\":0", "\"oneway\":1"), "bad_lanes", "one-way with lanes in both directions");
	ExpectRefused(Replace(Text, "\"lanes_fwd\":1,\"lanes_bwd\":1", "\"lanes_fwd\":0,\"lanes_bwd\":0"), "bad_lanes", "no lanes at all");
	ExpectRefused(Replace(Text, "\"lanes_fwd\":1,\"lanes_bwd\":1", "\"lanes_fwd\":0,\"lanes_bwd\":2"), "bad_lanes", "a two-way road with no forward lane");
	ExpectRefused(Replace(Text, "\"width\":6", "\"width\":-6"), "range", "a negative width");
}

HTS_TEST(GraphRefuse_RoadArrays)
{
	const std::string Text = CompactMini();
	ExpectRefused(Replace(Text, "\"n\":21", "\"n\":22"), "bad_length", "n larger than the arrays");
	ExpectRefused(Replace(Text, "\"n\":21", "\"n\":1"), "range", "n of 1");
	ExpectRefused(Replace(Text, "\"s\":[0,3,", "\"s\":[0,"), "bad_length", "an array that is one entry short");
	ExpectRefused(Replace(Text, "\"s\":[0,3,6,", "\"s\":[0,6,3,"), "not_increasing", "s that goes back");
	ExpectRefused(Replace(Text, "\"s\":[0,3,6,", "\"s\":[0,3,3,"), "not_increasing", "s that stands still");
	ExpectRefused(Replace(Text, "\"s\":[0,3,6,", "\"s\":[1,3,6,"), "bad_s", "s that does not start at 0");
	ExpectRefused(Replace(Text, "\"hw\":[3,3,", "\"hw\":[-3,3,"), "range", "a negative half width");
	ExpectRefused(Replace(Text, "\"hw\":[3,3,", "\"hw\":[0,3,"), "range", "a half width of zero");
	ExpectRefused(Replace(Text, "\"el\":[3,3,", "\"el\":[2,3,"), "edge_inside_lanes", "an edge inside the lanes (left)");
	ExpectRefused(Replace(Text, "\"er\":[3,3,", "\"er\":[2,3,"), "edge_inside_lanes", "an edge inside the lanes (right)");
	ExpectRefused(Replace(Text, "\"bl\":[0,0,", "\"bl\":[4,0,"), "range", "a beyond value of 4");
	ExpectRefused(Replace(Text, "\"bl\":[0,0,", "\"bl\":[0.5,0,"), "range", "a fractional beyond value");
	ExpectRefused(Replace(Text, "\"vl\":[1,1,", "\"vl\":[-1,1,"), "range", "a negative verge");
	ExpectRefused(Replace(Text, "\"grade\":[0,0,", "\"grade\":[3,0,"), "range", "a grade of 300 percent");
	ExpectRefused(Replace(Text, "\"curv\":[0,0,", "\"curv\":[9,0,"), "range", "a curvature of 9");
	ExpectRefused(Replace(Text, "\"x\":[0,3,", "\"x\":[2000000,3,"), "range", "a position a thousand kilometres away");
	ExpectRefused(Replace(Text, "\"hdg\":[0,0,", "\"hdg\":[50,0,"), "range", "a heading of 50 radians");
	ExpectRefused(Replace(Text, "\"sf\":[300,300,", "\"sf\":[-5,300,"), "range", "a negative sight distance");
	ExpectRefused(Replace(Text, "\"s\":[0,3,", "\"s\":{\"a\":0,\"b\":3,"), "parse", "an object where numbers belong"); // not valid JSON as the brackets no longer match
	{
		const LoadResult R = Load(Replace(Text, "\"hw\":[3,3,", "\"hw\":[\"a\",3,"));
		HTS_CHECK(!R.bOk);
		HTS_CHECK(R.Faults.Has("parse")); // a mixed array is refused by the reader
	}
	{
		// an array of arrays where numbers are expected
		const LoadResult R = Load(Replace(Text, "\"hw\":[3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3]", "\"hw\":[[3],[3]]"));
		HTS_CHECK(!R.bOk);
		HTS_CHECK(R.Faults.Has("bad_type"));
	}
}

HTS_TEST(GraphRefuse_JunctionsAndConnectors)
{
	const std::string Text = CompactMini();
	ExpectRefused(Replace(Text, "\"kind\":\"T\"", "\"kind\":\"Q\""), "bad_enum", "an unknown junction kind");
	ExpectRefused(Replace(Text, "\"control\":\"signal\"", "\"control\":\"light\""), "bad_enum", "an unknown control");
	ExpectRefused(Replace(Text, "\"signal\":0", "\"signal\":3"), "range", "a signal index out of range");
	ExpectRefused(Replace(Text, "\"arms\":[{\"road\":0,\"end\":1,", "\"arms\":[{\"road\":1,\"end\":1,"), "arm_mismatch", "an arm that names the wrong road end");
	ExpectRefused(Replace(Text, "\"arms\":[{\"road\":0,\"end\":1,", "\"arms\":[{\"road\":9,\"end\":1,"), "range", "an arm road out of range");
	ExpectRefused(Replace(Text, "\"arms\":[{\"road\":0,\"end\":1,", "\"arms\":[{\"road\":0,\"end\":2,"), "range", "an arm end of 2");
	ExpectRefused(Replace(Text, "\"from_lane\":0", "\"from_lane\":1"), "connector_lane", "a lane the road does not have (arriving)");
	ExpectRefused(Replace(Text, "\"to_lane\":0", "\"to_lane\":1"), "connector_lane", "a lane the road does not have (leaving)");
	ExpectRefused(Replace(Text, "\"from_end\":1", "\"from_end\":0"), "connector_arm", "a connector from a road end that is not an arm of the junction");
	ExpectRefused(Replace(Text, "\"j\":0,\"from_road\":0", "\"j\":4,\"from_road\":0"), "range", "a connector of a missing junction");
	ExpectRefused(Replace(Text, "\"len\":", "\"len\":-1,\"lenx\":"), "range", "a negative connector length");
	ExpectRefused(Replace(Text, "\"bez\":[60,-1.5,0,", "\"bez\":[60,-1.5,"), "bad_length", "a Bezier with 11 numbers");
	ExpectRefused(Replace(Text, "\"conflicts\":[{\"other\":1,", "\"conflicts\":[{\"other\":99,"), "range", "a conflict with a connector that does not exist");
	ExpectRefused(Replace(Text, "\"conflicts\":[{\"other\":1,", "\"conflicts\":[{\"other\":0,"), "bad_value", "a connector that conflicts with itself");
	ExpectRefused(Replace(Text, "\"connectors\":[4,5]", "\"connectors\":[4,99]"), "range", "a signal phase with a connector out of range");
	ExpectRefused(Replace(Text, "\"cycle\":60", "\"cycle\":0"), "range", "a signal cycle of zero");
	ExpectRefused(Replace(Text, "\"side\":\"L\"", "\"side\":\"X\""), "bad_enum", "an unknown place side");
	ExpectRefused(Replace(Text, "\"kind\":\"busstop\"", "\"kind\":\"cinema\""), "bad_enum", "an unknown place kind");
	ExpectRefused(Replace(Text, "\"roads\":[0,1,2]", "\"roads\":[0,1,5]"), "range", "a component with a road that does not exist");
}

HTS_TEST(GraphAccept_WarningsAndInfos)
{
	const std::string Text = CompactMini();
	ExpectAcceptedWith(Replace(Text, "\"uid\":1000,", "\"uid\":1000,\"extra\":5,"), "unknown_key", "an unknown key");
	ExpectAcceptedWith(Replace(Text, "\"key\":\"MDR@76\"", "\"key\":\"MDR@0\""), "duplicate_key", "a repeated key");
	ExpectAcceptedWith(Replace(Text, "\"uid\":1001", "\"uid\":1000"), "duplicate_uid", "a repeated uid");
	ExpectAcceptedWith(Replace(Text, "\"key\":\"VIL@0\"", "\"key\":\"\""), "empty_key", "a road without a key");
	ExpectAcceptedWith(Replace(Text, "\"bez\":[60,-1.5,", "\"bez\":[60,-5.5,"), "connector_start_off_lane", "a connector that starts off the lane");
	ExpectAcceptedWith(Replace(Text, "\"curv\":[0,0,", "\"curv\":[1.5,0,"), "sharp_curve", "a bend tighter than one metre");
	ExpectAcceptedWith(Replace(Text, "\"grade\":[0,0,", "\"grade\":[0.7,0,"), "steep_grade", "a grade of 70 percent");
	ExpectAcceptedWith(Replace(Text, "\"roads\":[0,1,2]", "\"roads\":[0,1]"), "component_mismatch", "a component that forgets a road");
	// ref and name are optional
	const LoadResult R = Load(Replace(Replace(Text, "\"ref\":\"\",", ""), "\"name\":\"West Road\",", ""));
	HTS_CHECK_MSG(R.bOk, R.Faults.ToText());
	HTS_CHECK_EQ(R.Graph.Roads[0].Name, std::string());
}

HTS_TEST(GraphAccept_StructuralWarningsFromTheGraphObject)
{
	{
		// a connector's conflicts must be listed on both sides
		RoadGraph G = MakeMiniGraph();
		G.Connectors[0].Conflicts.pop_back();
		LoadResult R;
		LoadOptions Opt;
		R.bOk = LoadRoadGraph(WriteRoadGraph(G, false), R.Graph, R.Faults, Opt);
		HTS_CHECK_MSG(R.bOk, R.Faults.ToText());
		HTS_CHECK(R.Faults.Has("conflict_not_symmetric"));
	}
	{
		// a road end that names a junction without an arm
		RoadGraph G = MakeMiniGraph();
		G.Junctions[0].Arms.pop_back(); // the arm of the village road
		G.Connectors.resize(1);         // West -> East does not use it; the others would name the missing arm
		G.Connectors[0].Conflicts.clear();
		G.Signals.clear();
		G.Junctions[0].Signal = -1;
		LoadResult R;
		R.bOk = LoadRoadGraph(WriteRoadGraph(G, false), R.Graph, R.Faults);
		HTS_CHECK_MSG(R.bOk, R.Faults.ToText());
		HTS_CHECK(R.Faults.Has("arm_missing"));
	}
	{
		// the lane-centre check can be switched off
		RoadGraph G = MakeMiniGraph();
		G.Connectors[0].Bez[0] += 10.0;
		const std::string Text = WriteRoadGraph(G, false);
		LoadResult On, Off;
		LoadOptions OffOpt;
		OffOpt.bCheckConnectorEnds = false;
		On.bOk = LoadRoadGraph(Text, On.Graph, On.Faults);
		Off.bOk = LoadRoadGraph(Text, Off.Graph, Off.Faults, OffOpt);
		HTS_CHECK(On.Faults.Has("connector_start_off_lane"));
		HTS_CHECK(!Off.Faults.Has("connector_start_off_lane"));
	}
}

HTS_TEST(GraphFaults_ListIsCappedButCounted)
{
	FaultList F;
	F.MaxPerSeverity = 5;
	for (int I = 0; I < 50; ++I) F.Warning("w", "p", "m");
	F.Error("e", "p", "first error");
	for (int I = 0; I < 20; ++I) F.Error("e", "p", "more");
	HTS_CHECK_EQ(F.WarningCount, 50);
	HTS_CHECK_EQ(F.ErrorCount, 21);
	HTS_CHECK(F.HasErrors());
	HTS_CHECK_EQ(F.Items.size(), size_t(10)); // five warnings and five errors are kept
	HTS_CHECK(F.Has("e") && F.Has("w") && !F.Has("x"));
	const std::string Text = F.ToText(3);
	HTS_CHECK(Text.find("21 errors, 50 warnings") != std::string::npos);
	HTS_CHECK(Text.find("shortened") != std::string::npos);
	F.Clear();
	HTS_CHECK(!F.HasErrors() && F.Items.empty());
}

HTS_TEST(GraphFaults_ManyBadRoadsStopEarly)
{
	// 1,000 roads that all miss a key must not produce 1,000 stored faults, and the load must stop reading after a few hundred errors.
	RoadGraph G = MakeMiniGraph();
	GraphRoad Proto = G.Roads[0];
	G.Roads.assign(1000, Proto);
	G.Junctions.clear();
	G.Connectors.clear();
	G.Signals.clear();
	G.Places.clear();
	for (GraphRoad& R : G.Roads)
	{
		R.FromJ = R.ToJ = -1;
		R.Comp = -1;
	}
	G.Components.clear();
	std::string Text = WriteRoadGraph(G, false);
	// remove the speed from every road
	for (size_t Pos = Text.find("\"speed_kmh\":40,"); Pos != std::string::npos; Pos = Text.find("\"speed_kmh\":40,")) Text.erase(Pos, 15);
	const LoadResult R = Load(Text);
	HTS_CHECK(!R.bOk);
	HTS_CHECK(R.Faults.ErrorCount >= 100 && R.Faults.ErrorCount <= 500);
	HTS_CHECK(R.Faults.Items.size() <= 100);
}

// ---- randomised and scale --------------------------------------------------------------------------------------------------------

HTS_TEST(GraphFuzz_MutatedTextNeverCrashesAndAcceptedGraphsAreConsistent)
{
	const std::string Base = CompactMini();
	Rng R(HtsTest::G.Seed + 10);
	const int N = 6000 * HtsTest::G.Scale;
	int Accepted = 0;
	static const char Pool[] = "0123456789-.,[]{}:\"eE tfn";
	for (int I = 0; I < N; ++I)
	{
		std::string T = Base;
		const int Edits = R.RangeInt(1, 3);
		for (int E = 0; E < Edits; ++E)
		{
			const size_t Pos = static_cast<size_t>(R.RangeInt(0, static_cast<int>(T.size()) - 1));
			switch (R.RangeInt(0, 4))
			{
			case 0: T[Pos] = static_cast<char>(R.RangeInt(0, 255)); break;
			case 1: T[Pos] = Pool[R.RangeInt(0, static_cast<int>(sizeof(Pool)) - 2)]; break;
			case 2: T.erase(Pos, static_cast<size_t>(R.RangeInt(1, 8))); break;
			case 3: T.insert(Pos, 1, Pool[R.RangeInt(0, static_cast<int>(sizeof(Pool)) - 2)]); break;
			default: T.resize(Pos); break;
			}
			if (T.empty()) break;
		}
		LoadResult Res = Load(T, false);
		if (Res.bOk)
		{
			++Accepted;
			std::string Why;
			if (!IsConsistent(Res.Graph, Why))
			{
				HTS_FAIL("accepted a graph that is not consistent (" + Why + ")");
				break;
			}
		}
		else
		{
			HTS_REQUIRE(Res.Faults.HasErrors());
			HTS_REQUIRE(Res.Graph.Roads.empty() && Res.Graph.Junctions.empty() && Res.Graph.Connectors.empty());
		}
	}
	// number edits inside valid ranges are accepted, so some mutants must pass
	HTS_CHECK_MSG(Accepted > 0 && Accepted < N, "accepted " + std::to_string(Accepted) + " of " + std::to_string(N));
}

HTS_TEST(GraphFuzz_ValueMutationsOfTheStruct)
{
	// Mutate numbers of the typed graph, write it, read it back: the reader must decide, never crash, and never accept a graph that is not consistent.
	Rng R(HtsTest::G.Seed + 11);
	const int N = 3000 * HtsTest::G.Scale;
	for (int I = 0; I < N; ++I)
	{
		RoadGraph G = MakeMiniGraph();
		const int Edits = R.RangeInt(1, 4);
		for (int E = 0; E < Edits; ++E)
		{
			GraphRoad& Rd = G.Roads[static_cast<size_t>(R.RangeInt(0, 2))];
			const size_t K = static_cast<size_t>(R.RangeInt(0, Rd.N() - 1));
			const double Wild[] = { -1e9, -100.0, -1.0, 0.0, 0.5, 1.0, 1e3, 1e9, 3.3 };
			const double V = Wild[R.RangeInt(0, 8)];
			switch (R.RangeInt(0, 9))
			{
			case 0: Rd.S[K] = V; break;
			case 1: Rd.Hw[K] = V; break;
			case 2: Rd.El[K] = V; break;
			case 3: Rd.Er[K] = V; break;
			case 4: Rd.Grade[K] = V; break;
			case 5: Rd.Curv[K] = V; break;
			case 6: Rd.LanesFwd = static_cast<int>(V) % 5; break;
			case 7: Rd.FromJ = static_cast<int>(V) % 3; break;
			case 8: G.Connectors[static_cast<size_t>(R.RangeInt(0, 5))].FromLane = static_cast<int>(V) % 3; break;
			default: Rd.Bl[K] = static_cast<uint8_t>(static_cast<int>(V) & 7); break;
			}
		}
		LoadResult Res;
		Res.bOk = LoadRoadGraph(WriteRoadGraph(G, false), Res.Graph, Res.Faults);
		if (Res.bOk)
		{
			std::string Why;
			if (!IsConsistent(Res.Graph, Why))
			{
				HTS_FAIL("accepted a graph that is not consistent (" + Why + ")");
				break;
			}
		}
	}
}

HTS_TEST(GraphScale_ManyRoadsLoadInReasonableTime)
{
	// Many roads with many stations: the real file has 27,000 roads and ten million numbers; this is a thirtieth of it per scale step.
	RoadGraph G;
	G.Version = 1;
	G.Region = "scale";
	G.Run = "t";
	G.DriveSide = "left";
	Rng R(HtsTest::G.Seed + 12);
	const int Roads = 300 * HtsTest::G.Scale;
	for (int I = 0; I < Roads; ++I)
	{
		GraphRoad Rd = ArcRoad(Vec2(R.Range(-5000.0, 5000.0), R.Range(-5000.0, 5000.0)), R.Range(40.0, 400.0), R.Range(-3.0, 3.0), R.Range(-2.5, 2.5), 2.0, R.Range(-0.1, 0.1));
		SetDefaults(Rd, 100 + I, ("MDR@" + std::to_string(I)).c_str(), 2, 40.0);
		SetCrossSection(Rd, 3.0);
		G.Roads.push_back(Rd);
	}
	AddComponentOfAllRoads(G, true);
	size_t Stations = 0;
	for (const GraphRoad& Rd : G.Roads) Stations += static_cast<size_t>(Rd.N());

	const auto T0 = std::chrono::steady_clock::now();
	const std::string Text = WriteRoadGraph(G, false);
	const auto T1 = std::chrono::steady_clock::now();
	LoadResult Res = Load(Text, true);
	const auto T2 = std::chrono::steady_clock::now();
	HTS_CHECK_MSG(Res.bOk, Res.Faults.ToText());
	HTS_CHECK_EQ(Res.Graph.Roads.size(), static_cast<size_t>(Roads));
	const double WriteMs = std::chrono::duration<double, std::milli>(T1 - T0).count();
	const double ReadMs = std::chrono::duration<double, std::milli>(T2 - T1).count();
	if (HtsTest::G.bVerbose)
		std::printf("    %d roads, %zu stations, %.1f MB: write %.0f ms, read %.0f ms\n", Roads, Stations, static_cast<double>(Text.size()) / 1.0e6, WriteMs, ReadMs);
	// The generous bound only catches an accidental quadratic step.
	HTS_CHECK_MSG(ReadMs < 20000.0, "reading took " + Show(ReadMs) + " ms");
}
