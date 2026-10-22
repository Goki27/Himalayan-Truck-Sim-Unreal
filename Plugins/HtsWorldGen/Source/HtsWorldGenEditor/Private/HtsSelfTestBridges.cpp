#include "HtsSelfTest.h"
#include "HtsRoadClasses.h"

/**
 * Bridges: the span under a deck stays open (register rows I46 and I55, acceptance test G07). The Python carve of the first and last 6 m of every deck like a road, with the round cap of that carve reaching
 * into the span, filled the valley under every deck shorter than about 40 m (97 % of the river decks of the Uttarakhand map had the channel filled, the deck lay on a dam). Every scenario here fails with
 * `-NoOpening` (the span as the Python makes it): they are the proof that the rule does the work.
 */
using namespace HtsSelfTest;

namespace
{
	/** A road along y = Y at the ground height of the scenario (plus 0.3 m) with a deck of the given length in the middle at a fixed height. */
	void AddDeckRoad(FScenario& S, int32 UidBase, int32 Cls, double Width, double X0, double X1, double Y, double DeckX0, double DeckX1, double DeckZ, double Step = 4.0)
	{
		AddRoad(S, UidBase, Cls, Width, Line(FVector2d(X0, Y), FVector2d(DeckX0, Y)));
		TArray<FVector3d> Deck;
		const int32 N = FMath::Max(2, FMath::CeilToInt((DeckX1 - DeckX0) / Step));
		for (int32 k = 0; k <= N; ++k) Deck.Add(FVector3d(DeckX0 + (DeckX1 - DeckX0) * k / N, Y, DeckZ));
		AddRoad3(S, UidBase + 1, Cls, Width, Deck);
		FHtsRoad& D = Road(S, UidBase + 1);
		D.bBridge = true; D.Structure = TEXT("river");
		AddRoad(S, UidBase + 2, Cls, Width, Line(FVector2d(DeckX1, Y), FVector2d(X1, Y)));
	}

	/** A river along x = 0 (y from -250 to 250) at the water surface height Zw. */
	void AddStream(FScenario& S, double Zw, double Width = 6.0, double Cx = 0.0)
	{
		FHtsCarveRiver Rv;
		Rv.Name = TEXT("test stream"); Rv.Width = Width;
		Rv.Pts = { FVector3d(Cx, -250, Zw), FVector3d(Cx, 250, Zw) };
		S.Inputs.Rivers.Add(Rv);
	}

	/** The deck of the scenario in the prepared network (the first road that carries a bridge flag). */
	const FHtsRoad* FindDeck(const FHtsGenerateResult& R)
	{
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.bBridge && !Rd.bTunnel) return &Rd; }
		return nullptr;
	}

	double MidZ(const FHtsRoad& D, double& OutX, double& OutY)
	{
		double Len = 0.0;
		for (int32 i = 0; i + 1 < D.Pts.Num(); ++i) Len += FVector2d::Distance(FVector2d(D.Pts[i].X, D.Pts[i].Y), FVector2d(D.Pts[i + 1].X, D.Pts[i + 1].Y));
		double Acc = 0.0;
		for (int32 i = 0; i + 1 < D.Pts.Num(); ++i)
		{
			const double L = FVector2d::Distance(FVector2d(D.Pts[i].X, D.Pts[i].Y), FVector2d(D.Pts[i + 1].X, D.Pts[i + 1].Y));
			if (Acc + L >= 0.5 * Len)
			{
				const FVector3d P = D.Pts[i] + (D.Pts[i + 1] - D.Pts[i]) * ((0.5 * Len - Acc) / FMath::Max(L, 1e-9));
				OutX = P.X; OutY = P.Y;
				return P.Z;
			}
			Acc += L;
		}
		OutX = D.Pts.Last().X; OutY = D.Pts.Last().Y;
		return D.Pts.Last().Z;
	}
}

// ============================================================================================================================ the span under a deck
HTS_SCENARIO(structure_channel_open_short_deck)
{
	// the site that made the rule (uid 72763 of the Uttarakhand run): a 16 m village deck over a stream. The valley and the river bed under the deck are there, the deck is clear of them.
	FScenario Sc(TEXT("structure_channel_open_short_deck"), TEXT("bridges"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 8.0);
	AddDeckRoad(Sc, 1, 3, 5.6, -200, 200, 0, -8, 8, 100.3);
	AddStream(Sc, 96.6);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1);
		const FHtsRoad* D = FindDeck(R);
		if (!D) { C.Expect(false, S.Name + TEXT(": the deck is in the prepared network")); return; }
		double X, Y;
		const double Z = MidZ(*D, X, Y);
		const double Gap = Z - CarvedAt(R, X, Y);
		ExpectAtLeast(C, S, TEXT("the ground under the middle of the deck lies at least 2.7 m under its surface"), Gap, 2.7);
		ExpectAtMost(C, S, TEXT("the river bed is carved under the deck (water level 96.6 m, bed 95.4 m)"), CarvedAt(R, X, Y), 95.4 + 0.5);
		ExpectAtMost(C, S, TEXT("the river bed is open 5 m upstream of the deck middle"), CarvedAt(R, X, Y - 5.0), 95.4 + 0.8);
		ExpectAtMost(C, S, TEXT("the river bed is open 5 m downstream of the deck middle"), CarvedAt(R, X, Y + 5.0), 95.4 + 0.8);
	};
	return Sc;
}

HTS_SCENARIO(structure_channel_open_long_deck)
{
	// a 64 m deck over a wide shallow valley (the natural ground is 1 m under the road at the middle): the span is open along its whole length, not only where the old carve left a dam; the ends are carved like a road
	FScenario Sc(TEXT("structure_channel_open_long_deck"), TEXT("bridges"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 1.0, 24.0);
	AddDeckRoad(Sc, 1, 1, 6.6, -200, 200, 0, -32, 32, 100.3);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1);
		const FHtsRoad* D = FindDeck(R);
		if (!D) { C.Expect(false, S.Name + TEXT(": the deck is in the prepared network")); return; }
		double X, Y;
		const double Z = MidZ(*D, X, Y);
		ExpectAtLeast(C, S, TEXT("the ground under the middle of the deck lies at least 2.7 m under its surface"), Z - CarvedAt(R, X, Y), 2.7);
		ExpectAtLeast(C, S, TEXT("... and 10 m from the end of the deck (x -22)"), Z - CarvedAt(R, -22.0, Y), 2.7);
		ExpectAtLeast(C, S, TEXT("... and 10 m from the other end (x 22)"), Z - CarvedAt(R, 22.0, Y), 2.7);
		// the road leaves the deck on the ground: the ground at the road level beside the abutments is not cut away
		const double EndX = D->Pts[0].X < D->Pts.Last().X ? D->Pts[0].X : D->Pts.Last().X;
		ExpectAtLeast(C, S, TEXT("the ground beside the first abutment (1 m in from the deck end) is still at the road level"), CarvedAt(R, EndX + 1.0, 4.5), 100.3 - 1.2);
	};
	return Sc;
}

HTS_SCENARIO(structure_channel_open_beside_road)
{
	// the shield: a village road runs 7 m beside the deck (a street beside a bridge, a hill road beside a viaduct) across the same gully on its own embankment. The opening is cut under the deck, not under the road
	// beside it: that road stays on its ground (without the shield the ground under it is cut away and it floats over the trench)
	FScenario Sc(TEXT("structure_channel_open_beside_road"), TEXT("bridges"));
	Sc.AllowFail = { TEXT("M04"), TEXT("M06") };                                  // the dead end of the road beside the deck (a turning area of a synthetic road end), not the test
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 8.0);
	AddDeckRoad(Sc, 1, 3, 3.75, -200, 200, 0, -10, 10, 100.3);
	{
		TArray<FVector3d> Beside;
		for (double X = -150.0; X <= 150.0 + 1e-6; X += 5.0) Beside.Add(FVector3d(X, 7.0, 100.3));
		AddRoad3(Sc, 10, 4, 3.0, Beside);                                      // level at 100.3 across the gully: an embankment of 3.3 m (its ends 50 m from the ends of the other road: two dead ends side by side overlap)
	}
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1);
		const FHtsRoad* D = FindDeck(R);
		if (!D) { C.Expect(false, S.Name + TEXT(": the deck is in the prepared network")); return; }
		// the road beside the deck: its ground at the road level where it crosses the gully (the road is at 100.3 over the gully on an embankment)
		ExpectAtLeast(C, S, TEXT("the road beside the deck keeps its ground under the middle of the gully"), CarvedAt(R, 0.0, 7.0), 100.3 - 0.8);
		ExpectAtLeast(C, S, TEXT("... and 4 m to the side of the gully middle"), CarvedAt(R, 4.0, 7.0), 100.3 - 0.8);
		double X, Y;
		const double Z = MidZ(*D, X, Y);
		ExpectAtLeast(C, S, TEXT("the ground under the middle of the deck lies at least 2.7 m under its surface"), Z - CarvedAt(R, X, Y), 2.7);
	};
	return Sc;
}

HTS_SCENARIO(structure_channel_open_two_decks_in_row)
{
	// a long bridge made of two decks end to end: the stream runs under the node between them. The two are one bridge: no abutments at the node, the ground there is open and the stream bed is where it was (with
	// abutments at both decks' ends a dam of 4 m and its faces stood across the valley in the middle of the bridge). The decks carry two different structure labels (a river deck and a water deck): two pieces
	// with the same label are welded into one road before the carve, and then there is no node to test.
	FScenario Sc(TEXT("structure_channel_open_two_decks_in_row"), TEXT("bridges"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 10.0);
	AddRoad(Sc, 1, 3, 3.75, Line(FVector2d(-200, 0), FVector2d(-20, 0)));
	{
		TArray<FVector3d> A, B;
		for (double X = -20.0; X <= 0.0 + 1e-6; X += 4.0) A.Add(FVector3d(X, 0.0, 100.3));
		for (double X = 0.0; X <= 20.0 + 1e-6; X += 4.0) B.Add(FVector3d(X, 0.0, 100.3));
		AddRoad3(Sc, 2, 3, 3.75, A);
		AddRoad3(Sc, 3, 3, 3.75, B);
		Road(Sc, 2).bBridge = true; Road(Sc, 2).Structure = TEXT("river");
		Road(Sc, 3).bBridge = true; Road(Sc, 3).Structure = TEXT("water");
	}
	AddRoad(Sc, 4, 3, 3.75, Line(FVector2d(20, 0), FVector2d(200, 0)));
	AddStream(Sc, 96.6);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the two decks are two roads of the prepared network (the node between them stays)"), R.MeshStats.Bridges, 2);
		ExpectAtMost(C, S, TEXT("the ground at the node between the decks is open (2.7 m or more under the deck surface)"), CarvedAt(R, 0.0, 0.0), 100.3 - 2.7);
		ExpectAtMost(C, S, TEXT("the stream bed at the node is where it was (water 96.6 m, bed 95.4 m)"), CarvedAt(R, 0.0, 0.0), 95.4 + 0.6);
		ExpectAtMost(C, S, TEXT("... and 2 m to either side along the bridge"), FMath::Max(CarvedAt(R, -2.0, 0.0), CarvedAt(R, 2.0, 0.0)), 100.3 - 2.7);
	};
	return Sc;
}

HTS_SCENARIO(structure_channel_open_flat_ground)
{
	// an OSM bridge on flat ground with no stream and no gully (a bridge over a drain nobody mapped): the opening digs the clearance, a trench of the deck width, and leaves the ground beside it alone
	FScenario Sc(TEXT("structure_channel_open_flat_ground"), TEXT("bridges"));
	Sc.Ground = Flat(100.0);
	AddDeckRoad(Sc, 1, 2, 6.0, -200, 200, 0, -12, 12, 100.3);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1);
		const FHtsRoad* D = FindDeck(R);
		if (!D) { C.Expect(false, S.Name + TEXT(": the deck is in the prepared network")); return; }
		double X, Y;
		const double Z = MidZ(*D, X, Y);
		ExpectAtLeast(C, S, TEXT("the ground under the middle of the deck lies at least 2.7 m under its surface"), Z - CarvedAt(R, X, Y), 2.7);
		ExpectAtMost(C, S, TEXT("the ground 14 m beside the deck is as it was (flat 100 m)"), FMath::Abs(CarvedAt(R, X, Y + 14.0) - 100.0), 0.3);
		ExpectAtMost(C, S, TEXT("the ground 14 m beside the deck on the other side is as it was"), FMath::Abs(CarvedAt(R, X, Y - 14.0) - 100.0), 0.3);
	};
	return Sc;
}

// ============================================================================================================================ decks for the bridges OpenStreetMap knows
// MarkOsmBridges (register row I54): every OSM bridge of 20 real metres or more finds the road of its class group that lies nearest, going the way it goes, and gives it a deck of the class minimum length. Every scenario
// below fails with `-NoOsmBridges` (the stage off): they are the proof that the stage does the work. The ones that plant a refusal (too short, no road, wrong class, wrong direction) also plant a bridge that must
// get its deck, so that a stage that does nothing cannot pass them.
namespace
{
	/** An OSM bridge of RealM real metres at Mid going the way Dir goes (a way of three points, 1 m per 19 real metres). */
	void AddOsmBridge(FScenario& S, int64 Id, int32 Cls, double RealM, const FVector2d& Mid, const FVector2d& Dir, const TCHAR* Name = TEXT(""), const TCHAR* Ref = TEXT(""))
	{
		FHtsOsmBridge B;
		B.Id = Id; B.Cls = Cls; B.RealM = RealM; B.Name = Name; B.Ref = Ref;
		const double Half = 0.5 * RealM / 19.0;
		const FVector2d D = Dir.GetSafeNormal();
		B.Pts = { Mid - D * Half, Mid, Mid + D * Half };
		S.Inputs.OsmBridges.Add(MoveTemp(B));
	}

	/** The decks the stage made (structure value "osm") in the prepared network. */
	TArray<const FHtsRoad*> OsmDecks(const FHtsGenerateResult& R)
	{
		TArray<const FHtsRoad*> Out;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.bBridge && !Rd.bTunnel && Rd.Structure == TEXT("osm")) Out.Add(&Rd); }
		return Out;
	}

	double PlanLength(const FHtsRoad& D)
	{
		double L = 0.0;
		for (int32 i = 0; i + 1 < D.Pts.Num(); ++i) L += FVector2d::Distance(FVector2d(D.Pts[i].X, D.Pts[i].Y), FVector2d(D.Pts[i + 1].X, D.Pts[i + 1].Y));
		return L;
	}

	/** The deck whose middle is nearest to (X, Y), or null. */
	const FHtsRoad* DeckNear(const TArray<const FHtsRoad*>& Decks, double X, double Y)
	{
		const FHtsRoad* Best = nullptr;
		double BestD = 1e30;
		for (const FHtsRoad* D : Decks)
		{
			double Mx, My;
			MidZ(*D, Mx, My);
			const double Dist = FVector2d::Distance(FVector2d(Mx, My), FVector2d(X, Y));
			if (Dist < BestD) { BestD = Dist; Best = D; }
		}
		return Best;
	}

	double Width(int32 Cls) { return FHtsRoadClasses::Get(Cls).Width; }
}

HTS_SCENARIO(structure_osm_bridge_snap)
{
	// an OSM bridge of 30 real metres lies 25 m beside a district road and goes the way the road goes: the deck goes on the road, centred where the bridge is, as long as the class minimum (20 m)
	FScenario Sc(TEXT("structure_osm_bridge_snap"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 5001, 3, 30.0, FVector2d(10, 25), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the OSM bridge gets a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("... one deck, not several"), Decks.Num(), 1);
		ExpectAtLeast(C, S, TEXT("the deck is built"), R.MeshStats.Bridges, 1);
		if (Decks.Num() < 1) return;
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("the deck is centred where the bridge is (x 10)"), FMath::Abs(X - 10.0), 3.0);
		ExpectAtMost(C, S, TEXT("the deck lies on the road (y 0)"), FMath::Abs(Y), 0.5);
		ExpectAtLeast(C, S, TEXT("the deck is as long as the minimum of its class (20 m)"), PlanLength(*Decks[0]), 19.5);
		ExpectAtMost(C, S, TEXT("the deck is not longer than that (it is cut at a vertex of the road, up to 1.5 m outwards at each end)"), PlanLength(*Decks[0]), 23.2);
		ExpectAtLeast(C, S, TEXT("the road keeps its class"), Decks[0]->Cls == 3 ? 1.0 : 0.0, 1.0);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_short_gets_class_minimum)
{
	// a real 20 m bridge is 1 m long at 1:19: on every class group the deck is the minimum of the group (NH 28 m, SH 24 m, MDR and ODR 20 m, VIL and TRK 16 m)
	FScenario Sc(TEXT("structure_osm_bridge_short_gets_class_minimum"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	const double Ys[4] = { -150.0, -50.0, 50.0, 150.0 };
	const int32 Cls[4] = { 0, 1, 3, 4 };
	for (int32 k = 0; k < 4; ++k)
	{
		AddRoad(Sc, 10 + k, Cls[k], Width(Cls[k]), Line(FVector2d(-200, Ys[k]), FVector2d(200, Ys[k])));
		AddOsmBridge(Sc, 5100 + k, Cls[k], 20.0, FVector2d(0, Ys[k]), FVector2d(1, 0));
	}
	Sc.Expect = [Ys, Cls](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("every class gets its deck"), Decks.Num(), 4);
		const double Want[4] = { 28.0, 24.0, 20.0, 16.0 };
		for (int32 k = 0; k < 4; ++k)
		{
			const FHtsRoad* D = DeckNear(Decks, 0.0, Ys[k]);
			if (!D || FMath::Abs(D->Pts[0].Y - Ys[k]) > 1.0) { C.Expect(false, FString::Printf(TEXT("%s: a deck on the %s road"), *S.Name, *FHtsRoadClasses::Get(Cls[k]).Name)); continue; }
			ExpectAtLeast(C, S, *FString::Printf(TEXT("the %s deck is at least %.0f m"), *FHtsRoadClasses::Get(Cls[k]).Name, Want[k]), PlanLength(*D), Want[k] - 0.5);
			ExpectAtMost(C, S, *FString::Printf(TEXT("the %s deck is not much longer (it is cut at a vertex of the road, up to 1.5 m outwards at each end)"), *FHtsRoadClasses::Get(Cls[k]).Name), PlanLength(*D), Want[k] + 3.2);
		}
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_tiny_is_skipped)
{
	// a 12 real-metre bridge is a drain: no deck. The 40 real-metre bridge 200 m along the same road gets its deck, so that a stage that does nothing cannot pass
	FScenario Sc(TEXT("structure_osm_bridge_tiny_is_skipped"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 5200, 3, 12.0, FVector2d(-100, 0), FVector2d(1, 0));
	AddOsmBridge(Sc, 5201, 3, 40.0, FVector2d(100, 0), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the 40 m bridge gets a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("the 12 m bridge does not"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("the deck is at the 40 m bridge (x 100)"), FMath::Abs(X - 100.0), 3.0);
		ExpectAtLeast(C, S, TEXT("the stage counted the tiny bridge as too short"), R.MeshStats.Osm.TooShort, 1);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_wrong_class_not_snapped)
{
	// a national highway bridge (NH) with a village road 4 m from it and the national highway 26 m away: the deck goes on the highway, a village road is not a highway
	FScenario Sc(TEXT("structure_osm_bridge_wrong_class_not_snapped"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 4, Width(4), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 0, Width(0), Line(FVector2d(-200, 30), FVector2d(200, 30)));
	AddOsmBridge(Sc, 5300, 0, 120.0, FVector2d(0, 4), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge gets a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("... one deck"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		C.Expect(Decks[0]->Cls == 0, S.Name + TEXT(": the deck is on the national highway"), FString::Printf(TEXT("class %d"), Decks[0]->Cls));
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("... at y 30"), FMath::Abs(Y - 30.0), 1.0);
		ExpectAtLeast(C, S, TEXT("the deck is as long as the NH minimum (28 m)"), PlanLength(*Decks[0]), 27.5);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_direction_filter)
{
	// the bridge goes east-west; a road that runs north-south ends 14 m from it (nearer than the road along the bridge, 36 m away): a road that crosses the way of the bridge is not the road of the bridge
	FScenario Sc(TEXT("structure_osm_bridge_direction_filter"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, Width(3), Line(FVector2d(0, -200), FVector2d(0, -50)));
	AddOsmBridge(Sc, 5400, 3, 60.0, FVector2d(4, -36), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge gets a deck"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("the deck is on the road along the bridge (y 0), not on the road that ends near it"), FMath::Abs(Y), 1.0);
		ExpectAtMost(C, S, TEXT("... beside the bridge (x 0 to 16: the free end of the other road may have joined this one at x 0, then the deck starts there)"), FMath::Abs(X - 8.0), 9.0);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_name_preference)
{
	// two roads of one class 14 m apart; the bridge lies 5 m from the first and carries the ref of the second: the road with the ref wins (the bonus is 15 m)
	FScenario Sc(TEXT("structure_osm_bridge_name_preference"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 1, Width(1), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 1, Width(1), Line(FVector2d(-200, 14), FVector2d(200, 14)));
	Road(Sc, 1).Ref = TEXT("NH 109");
	Road(Sc, 2).Ref = TEXT("SH 12");
	AddOsmBridge(Sc, 5500, 1, 80.0, FVector2d(0, 5), FVector2d(1, 0), TEXT(""), TEXT("SH 12"));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge gets a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("... one deck"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("the deck is on the road with the ref of the bridge (y 14)"), FMath::Abs(Y - 14.0), 1.0);
		ExpectAtLeast(C, S, TEXT("the stage counted a snap by ref"), R.MeshStats.Osm.ByName, 1);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_two_in_row_merge)
{
	// a long bridge that OpenStreetMap draws as two ways 6 m apart: one deck over both, not two decks on top of each other
	FScenario Sc(TEXT("structure_osm_bridge_two_in_row_merge"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 2, Width(2), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 5600, 2, 40.0, FVector2d(-3, 0), FVector2d(1, 0));
	AddOsmBridge(Sc, 5601, 2, 40.0, FVector2d(3, 0), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridges get a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("... one deck for both"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		ExpectAtLeast(C, S, TEXT("the deck covers both (about 26 m)"), PlanLength(*Decks[0]), 25.0);
		ExpectAtMost(C, S, TEXT("... and no more"), PlanLength(*Decks[0]), 31.2);
		ExpectAtLeast(C, S, TEXT("the stage counted the merge"), R.MeshStats.Osm.Merged, 1);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_two_apart_stay_two)
{
	// two bridges 40 m apart on one road: two decks with road between them
	FScenario Sc(TEXT("structure_osm_bridge_two_apart_stay_two"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 5650, 3, 40.0, FVector2d(-20, 0), FVector2d(1, 0));
	AddOsmBridge(Sc, 5651, 3, 40.0, FVector2d(20, 0), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("two decks"), Decks.Num(), 2);
		ExpectAtMost(C, S, TEXT("... not three"), Decks.Num(), 2);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_known_deck_not_doubled)
{
	// a river deck of the data is there already: the OSM bridge on it gets no second deck; the OSM bridge 100 m along the road does
	FScenario Sc(TEXT("structure_osm_bridge_known_deck_not_doubled"), TEXT("structure"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 8.0);
	AddDeckRoad(Sc, 1, 3, Width(3), -200, 200, 0, -10, 10, 100.3);
	AddStream(Sc, 96.6);
	AddOsmBridge(Sc, 5700, 3, 40.0, FVector2d(0, 4), FVector2d(1, 0));
	AddOsmBridge(Sc, 5701, 3, 40.0, FVector2d(100, 0), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge on open road gets a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("the bridge on the river deck does not get another"), Decks.Num(), 1);
		ExpectAtLeast(C, S, TEXT("the stage counted the known deck"), R.MeshStats.Osm.KnownDeck, 1);
		if (Decks.Num() < 1) return;
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("the OSM deck is the one at x 100"), FMath::Abs(X - 100.0), 3.0);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_no_road_in_reach)
{
	// a bridge 90 m from every road finds none (the reach is 40 m); the bridge on the road gets its deck
	FScenario Sc(TEXT("structure_osm_bridge_no_road_in_reach"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 5800, 3, 60.0, FVector2d(-100, 90), FVector2d(1, 0));
	AddOsmBridge(Sc, 5801, 3, 60.0, FVector2d(100, 0), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge on the road gets a deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("the bridge far from every road does not"), Decks.Num(), 1);
		ExpectAtLeast(C, S, TEXT("the stage counted a bridge without a road"), R.MeshStats.Osm.NoRoad, 1);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_short_road_piece)
{
	// the piece of national highway between two junctions is 24 m, shorter than the NH minimum of 28 m (a piece of 20 m or less would be swallowed when two junctions are collapsed into one): the deck is the whole
	// piece and no longer
	FScenario Sc(TEXT("structure_osm_bridge_short_road_piece"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 0, Width(0), Line(FVector2d(-200, 0), FVector2d(-12, 0)));
	AddRoad(Sc, 2, 0, Width(0), Line(FVector2d(-12, 0), FVector2d(12, 0)));
	AddRoad(Sc, 3, 0, Width(0), Line(FVector2d(12, 0), FVector2d(200, 0)));
	AddRoad(Sc, 4, 3, Width(3), Line(FVector2d(-12, 0), FVector2d(-12, 120)));
	AddRoad(Sc, 5, 3, Width(3), Line(FVector2d(12, 0), FVector2d(12, -120)));
	AddOsmBridge(Sc, 5900, 0, 40.0, FVector2d(0, 3), FVector2d(1, 0));
	Sc.AllowFail = { TEXT("M04") };                                                // known: the corner of a junction surface overlaps the end of a short deck (see structure_bridge_between_junctions)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the short piece becomes a deck"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		ExpectAtLeast(C, S, TEXT("the deck is the piece (at least 21 m)"), PlanLength(*Decks[0]), 21.0);
		ExpectAtMost(C, S, TEXT("... and no longer than the piece (not the 28 m of the class minimum)"), PlanLength(*Decks[0]), 25.5);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_over_gully)
{
	// the integration: a 40 real-metre bridge over a 3 m gully: the deck, the opening under it (the ground at least 2.7 m under the deck surface at the middle) and its parapets and piers
	FScenario Sc(TEXT("structure_osm_bridge_over_gully"), TEXT("structure"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 8.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 6000, 3, 40.0, FVector2d(0, 0), FVector2d(1, 0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge gets a deck"), Decks.Num(), 1);
		ExpectAtLeast(C, S, TEXT("the deck is built with its parapets (structure triangles)"), CountSlotTriangles(*R.Cells, TEXT("STRUCT")), 20);
		if (Decks.Num() < 1) return;
		double X, Y;
		const double Z = MidZ(*Decks[0], X, Y);
		ExpectAtLeast(C, S, TEXT("the ground under the middle of the deck lies at least 2.7 m under its surface"), Z - CarvedAt(R, X, Y), 2.7);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_curved_road)
{
	// a road on an arc of 150 m radius with the bridge 6 m outside it, going along the arc: the deck follows the road
	FScenario Sc(TEXT("structure_osm_bridge_curved_road"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Arc(FVector2d(-150, 0), 150.0, -32.0, 32.0, 4.0));
	AddOsmBridge(Sc, 6100, 3, 40.0, FVector2d(6, 0), FVector2d(0, 1));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge gets a deck"), Decks.Num(), 1);
		if (Decks.Num() < 1) return;
		double X, Y;
		MidZ(*Decks[0], X, Y);
		ExpectAtMost(C, S, TEXT("the deck is centred on the road next to the bridge"), FVector2d::Distance(FVector2d(X, Y), FVector2d(0, 0)), 3.0);
		ExpectAtLeast(C, S, TEXT("the deck is as long as the minimum of its class (20 m)"), PlanLength(*Decks[0]), 19.5);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_at_dead_end)
{
	// a bridge 5 m from the end of a road that ends in the open: a bridge to nowhere is removed by the stub rule (the road ends before it); the bridge 100 m before it keeps its deck
	FScenario Sc(TEXT("structure_osm_bridge_at_dead_end"), TEXT("structure"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(180, 0)));
	AddOsmBridge(Sc, 6200, 3, 40.0, FVector2d(175, 0), FVector2d(1, 0));
	AddOsmBridge(Sc, 6201, 3, 40.0, FVector2d(-100, 0), FVector2d(1, 0));
	Sc.AllowFail = { TEXT("N07"), TEXT("N20") };                                   // (the deck at the end may stay or go: the stub rule decides; N20 then sees an OSM bridge on a road without a deck)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the bridge on the open road keeps its deck"), Decks.Num(), 1);
		ExpectAtMost(C, S, TEXT("the bridge at the free end of the road gets none (a bridge to nowhere)"), Decks.Num(), 1);
		ExpectAtLeast(C, S, TEXT("the stage counted the bridge at the free end"), R.MeshStats.Osm.DeadEnd, 1);
		const FHtsRoad* D = DeckNear(Decks, -100.0, 0.0);
		C.Expect(D != nullptr, S.Name + TEXT(": a deck at x -100"));
	};
	return Sc;
}

// the same stage on random networks: bridges of random class, length and direction at random distances from the roads. Only the critical tests have to hold (the data is not designed to be clean); the point is that
// the stage never breaks the ids, the arms or the coordinates, whatever the data looks like.
namespace
{
	FScenario MakeOsmFuzz(int32 Seed)
	{
		FScenario S = HtsSelfTest::MakeFuzzScenario(Seed);
		S.Name = FString::Printf(TEXT("structure_osm_bridge_fuzz_%02d"), Seed);
		S.Group = TEXT("structure");
		FRandomStream Rng(Seed * 104729 + 5);
		const int32 N = Rng.RandRange(8, 24);
		for (int32 i = 0; i < N && S.Net.Roads.Num() > 0; ++i)
		{
			const FHtsRoad& R = S.Net.Roads[Rng.RandRange(0, S.Net.Roads.Num() - 1)];
			const FVector3d& Q = R.Pts[Rng.RandRange(0, R.Pts.Num() - 1)];
			const double A = Rng.FRand() * 2.0 * PI, Off = Rng.FRandRange(0.0, 34.0), Head = Rng.FRand() < 0.6 ? Rng.FRandRange(-0.4, 0.4) : Rng.FRand() * 2.0 * PI;
			const int32 Cls = Rng.FRand() < 0.7 ? R.Cls : Rng.RandRange(0, 5);
			const FVector2d Mid(Q.X + FMath::Cos(A) * Off, Q.Y + FMath::Sin(A) * Off);
			FVector2d Dir(1, 0);
			if (R.Pts.Num() > 1) { const FVector3d& Q2 = R.Pts[FMath::Min(R.Pts.Num() - 1, Rng.RandRange(0, R.Pts.Num() - 1) + 1)]; Dir = FVector2d(Q2.X - Q.X, Q2.Y - Q.Y); if (Dir.Size() < 0.5) Dir = FVector2d(1, 0); }
			Dir = FVector2d(Dir.X * FMath::Cos(Head) - Dir.Y * FMath::Sin(Head), Dir.X * FMath::Sin(Head) + Dir.Y * FMath::Cos(Head));
			AddOsmBridge(S, 7000 + Seed * 100 + i, Cls, Rng.FRandRange(12.0, 260.0), Mid, Dir);
		}
		const int32 Records = S.Inputs.OsmBridges.Num();
		S.Expect = [Records](FChecks& C, const FScenario& Sc, const FHtsGenerateResult& R)
		{
			const FHtsOsmBridgeStats& O = R.MeshStats.Osm;
			C.Expect(O.Ways == Records, Sc.Name + FString::Printf(TEXT(": the stage read every record (%d of %d)"), O.Ways, Records));
			C.Expect(O.Bad + O.TooShort + O.KnownDeck + O.NoRoad + O.WrongDirection <= O.Ways, Sc.Name + TEXT(": no record is counted twice among the ones that got no deck"));
			ExpectAtMost(C, Sc, TEXT("the decks of the stage are as many as the stage says"), OsmDecks(R).Num(), O.Decks);
			for (const FHtsRoad* D : OsmDecks(R))
			{
				C.Expect(D->bBridge && !D->bTunnel && D->Pts.Num() >= 2 && PlanLength(*D) >= 7.5, Sc.Name + FString::Printf(TEXT(": deck %d is a bridge of at least 8 m"), D->Uid));
			}
		};
		return S;
	}
}

HTS_SCENARIO(structure_osm_bridge_bad_records)
{
	// the data nobody thought of: ways with no points or one, a class outside 0 to 5, coordinates that are not numbers or lie a million metres away, a length that is not a number, the same way twice, a way of
	// length zero; between them one good bridge that must still get its deck
	FScenario Sc(TEXT("structure_osm_bridge_bad_records"), TEXT("structure"));
	Sc.bTransforms = false;
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, Width(3), Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddOsmBridge(Sc, 8000, 3, 40.0, FVector2d(0, 0), FVector2d(1, 0));
	{ FHtsOsmBridge B; B.Id = 8001; B.Cls = 3; B.RealM = 60.0; Sc.Inputs.OsmBridges.Add(B); }                                              // no points
	{ FHtsOsmBridge B; B.Id = 8002; B.Cls = 3; B.RealM = 60.0; B.Pts = { FVector2d(50, 0) }; Sc.Inputs.OsmBridges.Add(B); }                  // one point
	{ FHtsOsmBridge B; B.Id = 8003; B.Cls = 99; B.RealM = 60.0; B.Pts = { FVector2d(60, 0), FVector2d(61, 0) }; Sc.Inputs.OsmBridges.Add(B); }    // class 99
	{ FHtsOsmBridge B; B.Id = 8004; B.Cls = -4; B.RealM = 60.0; B.Pts = { FVector2d(70, 0), FVector2d(71, 0) }; Sc.Inputs.OsmBridges.Add(B); }   // class -4
	{ FHtsOsmBridge B; B.Id = 8005; B.Cls = 3; B.RealM = 60.0; B.Pts = { FVector2d(std::numeric_limits<double>::quiet_NaN(), 0), FVector2d(80, 0) }; Sc.Inputs.OsmBridges.Add(B); } // not a number
	{ FHtsOsmBridge B; B.Id = 8006; B.Cls = 3; B.RealM = 60.0; B.Pts = { FVector2d(1.0e9, 0), FVector2d(1.0e9 + 1, 0) }; Sc.Inputs.OsmBridges.Add(B); }   // a million kilometres away
	{ FHtsOsmBridge B; B.Id = 8007; B.Cls = 3; B.RealM = std::numeric_limits<double>::quiet_NaN(); B.Pts = { FVector2d(90, 0), FVector2d(91, 0) }; Sc.Inputs.OsmBridges.Add(B); }  // length not a number
	{ FHtsOsmBridge B; B.Id = 8008; B.Cls = 3; B.RealM = 60.0; B.Pts = { FVector2d(120, 0), FVector2d(120, 0), FVector2d(120, 0) }; Sc.Inputs.OsmBridges.Add(B); }   // a way of length zero: it is a bridge at a point
	AddOsmBridge(Sc, 8000, 3, 40.0, FVector2d(0, 0), FVector2d(1, 0));                                                                         // the same way twice
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<const FHtsRoad*> Decks = OsmDecks(R);
		ExpectAtLeast(C, S, TEXT("the good bridge gets its deck"), Decks.Num(), 1);
		ExpectAtLeast(C, S, TEXT("the stage counted the unusable records"), R.MeshStats.Osm.Bad, 6);
		const FHtsRoad* D = DeckNear(Decks, 0.0, 0.0);
		C.Expect(D != nullptr && PlanLength(*D) >= 19.5, S.Name + TEXT(": a deck of the class minimum at the good bridge"));
	};
	return Sc;
}

HTS_SCENARIO(water_road_over_river_on_embankment)
{
	// the water window (register row I56): a road that crosses a stream on an embankment 6 m over the water became no deck under the old window of 3 m, the embankment dammed the stream (73 roads of the
	// Uttarakhand map). With the window of 15 m the crossing is a deck, the ground under it is open and the river bed is where it was
	FScenario Sc(TEXT("water_road_over_river_on_embankment"), TEXT("water"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 8.0);
	TArray<FVector3d> P;
	for (double X = -200.0; X <= 200.0 + 1e-6; X += 5.0) P.Add(FVector3d(X, 0.0, 100.3 + 3.0 * FMath::Exp(-(X / 40.0) * (X / 40.0))));
	AddRoad3(Sc, 1, 3, Width(3), P);
	AddStream(Sc, 96.6);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the crossing is built as a deck"), R.MeshStats.WaterDecks, 1);
		const FHtsRoad* D = FindDeck(R);
		if (!D) { C.Expect(false, S.Name + TEXT(": the deck is in the prepared network")); return; }
		double X, Y;
		const double Z = MidZ(*D, X, Y);
		ExpectAtLeast(C, S, TEXT("the ground under the middle of the deck lies at least 2.7 m under its surface"), Z - CarvedAt(R, X, Y), 2.7);
		ExpectAtMost(C, S, TEXT("the river bed is open under the deck (water 96.6 m, bed 95.4 m)"), CarvedAt(R, X, Y), 95.4 + 0.5);
	};
	return Sc;
}

HTS_SCENARIO(structure_osm_bridge_fuzz_a) { return MakeOsmFuzz(41); }
HTS_SCENARIO(structure_osm_bridge_fuzz_b) { return MakeOsmFuzz(42); }
HTS_SCENARIO(structure_osm_bridge_fuzz_c) { return MakeOsmFuzz(43); }
HTS_SCENARIO(structure_osm_bridge_fuzz_d) { return MakeOsmFuzz(44); }
