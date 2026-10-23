"""Patch: bench scenarios of the join pass (HtsSelfTestEnds.cpp). Usage: python -I patch_join_test.py <plugin root>"""
import io, sys

P = sys.argv[1].rstrip('/\\') + '/Source/HtsWorldGenEditor/Private/HtsSelfTestEnds.cpp'
t = io.open(P, 'r', encoding='utf-8', newline='').read()
nl = '\r\n' if '\r\n' in t else '\n'
assert 'join_broken_highway' not in t
block = '''
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 2026-10-23, the regions (Himachal): a numbered road cut into pieces where the finalize step dropped what lay between, each end meeting a village lane (so no end is free), left the Shimla - Kinnaur - Spiti
// road in 6 pieces and the Manali - Atal Tunnel - Lahaul road in 9. The join pass joins such an end to the road of its own ref in another piece; pieces of other refs are left alone. (The bench switches the pass
// off for all other scenarios: they are about other things and their networks lie apart on purpose.)
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace
{
	/** Connected pieces of a network: roads that share a junction. */
	int32 PiecesOf(const FHtsRoadNetwork& Prepared)
	{
		FHtsRoadNetwork Net = Prepared;
		Net.Reindex();
		TArray<int32> P;
		P.SetNum(Net.Roads.Num());
		for (int32 i = 0; i < P.Num(); ++i) P[i] = i;
		auto Root = [&P](int32 a) { while (P[a] != a) { P[a] = P[P[a]]; a = P[a]; } return a; };
		for (const FHtsJunction& J : Net.Junctions)
		{
			int32 First = INDEX_NONE;
			for (const FHtsJunctionArm& A : J.Arms)
			{
				const int32 Ri = Net.FindRoad(A.Uid);
				if (Ri == INDEX_NONE) continue;
				if (First == INDEX_NONE) First = Ri;
				else { const int32 Ra = Root(First), Rb = Root(Ri); if (Ra != Rb) P[Ra] = Rb; }
			}
		}
		int32 N = 0;
		for (int32 i = 0; i < P.Num(); ++i) { if (Root(i) == i) ++N; }
		return N;
	}

	/** Pairs of roads with the same two ends (a link made twice). */
	int32 CopiesOf(const FHtsRoadNetwork& Net)
	{
		int32 N = 0;
		for (int32 a = 0; a < Net.Roads.Num(); ++a) for (int32 b = a + 1; b < Net.Roads.Num(); ++b)
		{
			const FHtsRoad &Ra = Net.Roads[a], &Rb = Net.Roads[b];
			if (Ra.Pts.Num() < 2 || Rb.Pts.Num() < 2) continue;
			const FVector2d A0(Ra.Pts[0].X, Ra.Pts[0].Y), A1(Ra.Pts.Last().X, Ra.Pts.Last().Y), B0(Rb.Pts[0].X, Rb.Pts[0].Y), B1(Rb.Pts.Last().X, Rb.Pts.Last().Y);
			if (FMath::Min(FVector2d::Distance(A0, B0) + FVector2d::Distance(A1, B1), FVector2d::Distance(A0, B1) + FVector2d::Distance(A1, B0)) < 2.0) ++N;
		}
		return N;
	}
}

HTS_SCENARIO(join_broken_highway)
{
	// the highway NH9 in two pieces 110 m apart; the end of each piece meets a village lane (one runs north, the other south, their free ends are far apart), so neither end of the highway is free and the old
	// link step has nothing to join: the join pass must make one network of it
	FScenario Sc(TEXT("join_broken_highway"), TEXT("ends"));
	AddRoad(Sc, 1, 0, 7.2, Line(FVector2d(-250, 0), FVector2d(-60, 0)));
	AddRoad(Sc, 2, 0, 7.2, Line(FVector2d(50, 0), FVector2d(250, 0)));
	AddRoad(Sc, 3, 4, 5.4, Line(FVector2d(-60, 0), FVector2d(-60, 100)));
	AddRoad(Sc, 4, 4, 5.4, Line(FVector2d(50, 0), FVector2d(50, -100)));
	Road(Sc, 1).Ref = TEXT("NH9"); Road(Sc, 2).Ref = TEXT("NH9");
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("P02"), TEXT("G01"), TEXT("G03"), TEXT("N21"), TEXT("N05"), TEXT("N19"), TEXT("N12") };
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.bJoinPieces = true; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(PiecesOf(R.Prepared) == 1, FString::Printf(TEXT("%s: the two pieces of the highway are one network (%d pieces)"), *S.Name, PiecesOf(R.Prepared)));
		ExpectAtLeast(C, S, TEXT("an end that meets only a lane got a link of the highway"), R.MeshStats.Link.TerminalLinked, 1);
		C.Expect(CopiesOf(R.Prepared) == 0, FString::Printf(TEXT("%s: no two roads with the same two ends (%d)"), *S.Name, CopiesOf(R.Prepared)));
	};
	return Sc;
}

HTS_SCENARIO(join_terminal_link_once)
{
	// the same picture with the two ends 40 m apart (inside SameRefGapM, where two ends of one highway join even inside one piece): the end that meets only a lane got its link in the first pass and must not get
	// the same link again in the next ones (Himachal, 193 copies of links)
	FScenario Sc(TEXT("join_terminal_link_once"), TEXT("ends"));
	AddRoad(Sc, 1, 0, 7.2, Line(FVector2d(-250, 0), FVector2d(-20, 0)));
	AddRoad(Sc, 2, 0, 7.2, Line(FVector2d(20, 0), FVector2d(250, 0)));
	AddRoad(Sc, 3, 4, 5.4, Line(FVector2d(-20, 0), FVector2d(-20, 100)));
	AddRoad(Sc, 4, 4, 5.4, Line(FVector2d(20, 0), FVector2d(20, -100)));
	Road(Sc, 1).Ref = TEXT("NH9"); Road(Sc, 2).Ref = TEXT("NH9");
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("P02"), TEXT("G01"), TEXT("G03"), TEXT("N21"), TEXT("N05"), TEXT("N19"), TEXT("N12") };
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.bJoinPieces = true; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(PiecesOf(R.Prepared) == 1, FString::Printf(TEXT("%s: the two pieces of the highway are one network (%d pieces)"), *S.Name, PiecesOf(R.Prepared)));
		C.Expect(CopiesOf(R.Prepared) == 0, FString::Printf(TEXT("%s: no two roads with the same two ends (%d)"), *S.Name, CopiesOf(R.Prepared)));
	};
	return Sc;
}

HTS_SCENARIO(join_other_ref_left_alone)
{
	// the same picture, but the two pieces are different numbered roads (NH9 and NH7): nothing says that one goes on as the other, they stay two pieces
	FScenario Sc(TEXT("join_other_ref_left_alone"), TEXT("ends"));
	AddRoad(Sc, 1, 0, 7.2, Line(FVector2d(-250, 0), FVector2d(-60, 0)));
	AddRoad(Sc, 2, 0, 7.2, Line(FVector2d(50, 0), FVector2d(250, 0)));
	AddRoad(Sc, 3, 4, 5.4, Line(FVector2d(-60, 0), FVector2d(-60, 100)));
	AddRoad(Sc, 4, 4, 5.4, Line(FVector2d(50, 0), FVector2d(50, -100)));
	Road(Sc, 1).Ref = TEXT("NH9"); Road(Sc, 2).Ref = TEXT("NH7");
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("P02"), TEXT("G01"), TEXT("G03"), TEXT("N21"), TEXT("N05"), TEXT("N19"), TEXT("N12"), TEXT("N29") };       // (N29, one connected network of main roads, is the point of this scenario: two numbers that are NOT joined)
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.bJoinPieces = true; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Link.TerminalLinked == 0, FString::Printf(TEXT("%s: no highway end was joined to another number (%d)"), *S.Name, R.MeshStats.Link.TerminalLinked));
		C.Expect(PiecesOf(R.Prepared) == 2, FString::Printf(TEXT("%s: the two roads stay two pieces (%d)"), *S.Name, PiecesOf(R.Prepared)));
	};
	return Sc;
}

HTS_SCENARIO(join_lanes_of_two_villages)
{
	// two village lanes (class 4) whose free ends face each other 90 m apart, each hanging on a district road of its own piece: a free end joins a road of ANOTHER piece (not of its own), and the two pieces
	// become one; a free end whose only road in reach is its own piece is left alone
	FScenario Sc(TEXT("join_lanes_of_two_villages"), TEXT("ends"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 150), FVector2d(-40, 150)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(-40, 150), FVector2d(-40, 20)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(250, -150), FVector2d(40, -150)));
	AddRoad(Sc, 4, 4, 5.4, Line(FVector2d(40, -150), FVector2d(40, -20)));
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("P02"), TEXT("G01"), TEXT("G03"), TEXT("N21"), TEXT("N05"), TEXT("N19"), TEXT("N12") };
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.bJoinPieces = true; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(PiecesOf(R.Prepared) == 1, FString::Printf(TEXT("%s: the two villages are one network (%d pieces)"), *S.Name, PiecesOf(R.Prepared)));
		ExpectAtLeast(C, S, TEXT("the lane ends were joined to each other"), R.MeshStats.Link.Linked, 1);
	};
	return Sc;
}
'''.replace('\n', nl)
t = t.rstrip() + nl + block
io.open(P, 'w', encoding='utf-8', newline='').write(t)
print('join tests patched in', P)
