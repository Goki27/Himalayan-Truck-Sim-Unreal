#include "HtsSelfTest.h"
#include "HtsHairpins.h"
#include "HtsRoadClasses.h"
#include "HtsRoadGraph.h"
#include "HtsSigns.h"
#include "HtsStrip.h"
#include "Algo/Reverse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

/**
 * The lane path across the node of a switchback (register row I115, the hero road of the producer: Kathgodam - Nainital, game 882, 3488): two arms leave a T node side by side, one falls away from the node and one
 * climbs, so their mouths lie a few metres apart and 3 m or more apart in height, and a connector straight from the one to the other climbs the whole difference in a few metres (46 % at the real node: a lane drive stopped
 * there). The road goes through the node; the connector does too (HairpinChordGrade), and the acceptance test T24 sees a path that does not.
 */
using namespace HtsSelfTest;
using namespace HtsGraph;

namespace
{
	/** A straight road from `From` to the node with the height Z0 + Slope * (distance from the node): the points every 5 m, the far end first. */
	TArray<FVector3d> Leg(const FVector2d& Node, double Deg, double LengthM, double Z0, double Slope)
	{
		TArray<FVector3d> P;
		const FVector2d Dir(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)));
		const int32 N = FMath::CeilToInt(LengthM / 5.0);
		for (int32 k = N; k >= 0; --k)
		{
			const double D = LengthM * k / N;
			const FVector2d Q = Node + Dir * D;
			P.Add(FVector3d(Q.X, Q.Y, Z0 + Slope * D));
		}
		return P;
	}

	int32 RoadAt(const FHtsRoadGraph& G, double X, double Y)
	{
		int32 Best = -1;
		double BestD = 1e30;
		for (int32 i = 0; i < G.Roads.Num(); ++i)
		{
			const FHtsGraphRoad& R = G.Roads[i];
			const int32 M = R.Stations() / 2;
			const double D = FVector2d::Distance(FVector2d(R.X[M], R.Y[M]), FVector2d(X, Y));
			if (D < BestD) { BestD = D; Best = i; }
		}
		return Best;
	}
}

HTS_SCENARIO(roadgraph_switchback_connector)
{
	// a state highway climbs to a node from the south-east and falls back toward the south-west: the two legs lie 45 degrees apart, the one falls 0.12 per metre away from the node, the other climbs 0.12; a third road leaves
	// north. A vehicle that comes up the first leg and goes down the second turns through 135 degrees: its path goes through the node (long, gentle), not across the cliff between the mouths (a few metres, over 30 %)
	FScenario Sc(TEXT("roadgraph_switchback_connector"));
	Sc.Ground = Flat(100.0);
	const FVector2d Node(0, 0);
	AddRoad3(Sc, 1, 1, 7.0, Leg(Node, 35.0, 30.0, 100.4, -0.12));
	AddRoad3(Sc, 2, 1, 7.0, Leg(Node, 80.0, 30.0, 100.4, 0.12));
	AddRoad3(Sc, 3, 1, 7.0, Leg(Node, -90.0, 30.0, 100.4, -0.01));
	// the heights of the legs part from the flat ground by up to 3.6 m: the carve fills and cuts, the ground tests are about something else here; M08 (road surface over 50 degrees) is the cliff between the two legs, which stays
	// road surface where the legs touch (the producer wants junctions to stay road: no wall material): the lane path goes through the node and does not touch it
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("P02"), TEXT("G01"), TEXT("G02"), TEXT("G03"), TEXT("G06"), TEXT("M08") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const bool bGraph = R.Graph.IsValid() && R.Graph->Roads.Num() > 0;
		C.Expect(bGraph, S.Name + TEXT(": the road graph is drawn"));
		if (!bGraph) return;
		const FHtsRoadGraph& G = *R.Graph;
		const int32 Up = RoadAt(G, 12.3, 8.6), Down = RoadAt(G, 2.6, 14.8);
		if (Up < 0 || Down < 0 || Up == Down) { C.Expect(false, S.Name + TEXT(": the two legs are there")); return; }
		const FHtsGraphConnector* Turn = nullptr;
		for (const FHtsGraphConnector& K : G.Connectors) { if (K.FromRoad == Up && K.ToRoad == Down) { Turn = &K; break; } }
		C.Expect(Turn != nullptr, S.Name + TEXT(": a connector turns from the first leg onto the second"));
		if (Turn)
		{
			C.Expect(Turn->Len >= 14.0, S.Name + TEXT(": its path goes through the node (14 m or more, not the chord of 8 m)"), FString::Printf(TEXT("%.1f m"), Turn->Len));
		}
		const FHtsTestResult* T24 = FindTest(R.Acceptance, TEXT("T24"));
		C.Expect(T24 && T24->bPass, S.Name + TEXT(": no connector climbs more than 35 % over 5 m (T24)"), T24 ? FString::Printf(TEXT("%.0f connectors"), T24->Value) : FString(TEXT("test missing")));
	};
	return Sc;
}

// ------------------------------------------------------------------------------------------------ hairpins a truck cannot turn (D-HP1, producer 2026-10-28)
namespace
{
	/** A switchback: up the leg x = Cx + R, round the centre (Cx, 0) to the left, down the leg x = Cx - R; legs of LegM, a point every 2 m, height Z. */
	TArray<FVector3d> HpSwitchback(double R, double LegM, double Z, double Cx = 0.0)
	{
		TArray<FVector2d> C = Join(Join(Line(FVector2d(Cx + R, -LegM), FVector2d(Cx + R, 0)), Arc(FVector2d(Cx, 0), R, 0.0, 180.0, 2.0)), Line(FVector2d(Cx - R, 0), FVector2d(Cx - R, -LegM)));
		TArray<FVector3d> P;
		for (int32 i = 0; i + 1 < C.Num(); ++i)
		{
			const int32 N = FMath::Max(1, FMath::CeilToInt(FVector2d::Distance(C[i], C[i + 1]) / 2.0));
			for (int32 k = (i == 0 ? 0 : 1); k <= N; ++k) { const FVector2d Q = C[i] + (C[i + 1] - C[i]) * (static_cast<double>(k) / N); P.Add(FVector3d(Q.X, Q.Y, Z)); }
		}
		return P;
	}

	FHtsRoad HpRoad(int32 Uid, int32 Cls, double Width, const TArray<FVector3d>& Pts) { FHtsRoad R; R.Uid = Uid; R.Cls = Cls; R.Width = Width; R.Pts = Pts; return R; }

	TArray<FHtsHairpin> HpFind(TArray<FHtsRoad> Roads, TArray<FHtsJunction> Junctions = {})
	{
		FHtsRoadNetwork Net;
		Net.Roads = MoveTemp(Roads); Net.Junctions = MoveTemp(Junctions);
		Net.Reindex();
		return HtsHairpins::Find(Net);
	}
}

HTS_SCENARIO(hairpin_finder_units)
{
	// the finder and the swept path on hand-made networks (the generator run of the scenario is only the frame: one straight road)
	FScenario Sc(TEXT("hairpin_finder_units"), TEXT("hairpin"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };   // (a lone road that ends in the open)
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult&)
	{
		const FString N = S.Name + TEXT(": ");
		// the swept path: inner rear wheel on 11.5 m, 2.5 m wide, 6.2 m from the tandem centre to the front: the outer front corner on sqrt(14^2 + 6.2^2) = 15.31 m
		const FHtsTruckSweep T;
		C.Expect(FMath::IsNearlyEqual(T.OuterAt(11.5), 15.311, 0.01), N + TEXT("outer front corner at full lock 15.31 m"), FString::Printf(TEXT("%.3f"), T.OuterAt(11.5)));
		C.Expect(FMath::IsNearlyEqual(T.OuterNeed(9.0, 4.8), 1.811, 0.01), N + TEXT("a 9 m bend of 4.8 m half width lacks 1.81 m on the outer edge"), FString::Printf(TEXT("%.3f"), T.OuterNeed(9.0, 4.8)));
		C.Expect(T.OuterNeed(16.0, 4.8) == 0.0, N + TEXT("a 16 m bend fits"), FString::Printf(TEXT("%.3f"), T.OuterNeed(16.0, 4.8)));
		C.Expect(T.OuterNeed(60.0, 1.5) > 0.0, N + TEXT("a road of 3 m (narrower than the truck and its margins) never fits, however wide the bend"), FString::Printf(TEXT("%.3f"), T.OuterNeed(60.0, 1.5)));

		auto One = [&C, &N](const TCHAR* What, const TArray<FHtsHairpin>& H, EHtsHairpinVerdict Want, double WantR)
		{
			C.Expect(H.Num() == 1, N + What + TEXT(": one hairpin"), FString::Printf(TEXT("%d"), H.Num()));
			if (H.Num() != 1) return;
			C.Expect(H[0].Verdict == Want, N + What + TEXT(": verdict"), HtsHairpins::VerdictName(H[0].Verdict));
			C.Expect(FMath::Abs(H[0].RadiusM - WantR) < 1.0, N + What + TEXT(": radius"), FString::Printf(TEXT("%.2f (want %.1f)"), H[0].RadiusM, WantR));
			C.Expect(FMath::Abs(H[0].TurnDeg - 180.0) < 15.0, N + What + TEXT(": turns 180 degrees"), FString::Printf(TEXT("%.0f"), H[0].TurnDeg));
			C.Expect(FVector2d::Distance(H[0].Centre, FVector2d(0, 0)) < 1.5, N + What + TEXT(": centre of the turn"), FString::Printf(TEXT("(%.1f, %.1f)"), H[0].Centre.X, H[0].Centre.Y));
		};
		// an SH (6.6 m + 1.5 m shoulders: half 4.8 m) on a switchback of 16 m: fits; 9 m: the apex widened by 1.8 m does it; 6 m: see below, the bend has to open
		One(TEXT("16 m"), HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(16.0, 40.0, 100.0)) }), EHtsHairpinVerdict::Fits, 16.0);
		const TArray<FHtsHairpin> H9 = HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0)) });
		One(TEXT("9 m"), H9, EHtsHairpinVerdict::Widen, 9.0);
		if (H9.Num() == 1)
		{
			C.Expect(FMath::Abs(H9[0].NeedM - 1.81) < 0.35, N + TEXT("9 m: lacks about 1.8 m"), FString::Printf(TEXT("%.2f"), H9[0].NeedM));
			C.Expect(H9[0].LegGapM > 7.0 && H9[0].LegGapM <= 8.45, N + TEXT("9 m: the legs 18 m apart, 8.4 m between their surfaces (a little less where they leave the turn, within 20 degrees of their heading)"), FString::Printf(TEXT("%.2f"), H9[0].LegGapM));
			C.Expect(H9[0].RoomM > 100.0, N + TEXT("9 m: nothing beside the outer edge"), FString::Printf(TEXT("%.1f"), H9[0].RoomM));
		}
		// 6 m: an SH lacks 4.8 m, a turning apron on a numbered road (up to 9 m) does it; an ODR (5.6 m + 1 m shoulders: half 3.8 m) lacks 5.8 m, more than its 3 m: the bend has to open
		One(TEXT("6 m SH"), HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(6.0, 40.0, 100.0)) }), EHtsHairpinVerdict::Widen, 6.0);
		One(TEXT("6 m ODR"), HpFind({ HpRoad(1, 3, 5.6, HpSwitchback(6.0, 40.0, 100.0)) }), EHtsHairpinVerdict::TooTight, 6.0);
		// the producer's case: a road 4 m higher runs round the outside, 1 m beyond the outer edge (its own half width 4.8 m): the widening has no room
		{
			const double Rr = 9.0 + 4.8 + 1.0 + 4.8;
			const TArray<FHtsHairpin> H = HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0)), HpRoad(2, 1, 6.6, HpSwitchback(Rr, 5.0, 104.0)) });
			const FHtsHairpin* Low = nullptr;
			for (const FHtsHairpin& X : H) { if (X.Road == 1) Low = &X; }
			C.Expect(Low != nullptr, N + TEXT("blocked: the lower hairpin is found"));
			if (Low)
			{
				C.Expect(Low->Verdict == EHtsHairpinVerdict::Blocked, N + TEXT("blocked: verdict"), HtsHairpins::VerdictName(Low->Verdict));
				C.Expect(FMath::Abs(Low->RoomM - (1.0 - 0.8 * 4.0)) < 0.4, N + TEXT("blocked: 1 m of plan room, less the 3.2 m the cut face needs to climb 4 m"), FString::Printf(TEXT("%.2f"), Low->RoomM));
			}
			// the same upper road at the lower road's height is no wall, but the apex must not be paved over it (two surfaces would fight): 1 m of room at the same level, the 1.8 m are not there
			const TArray<FHtsHairpin> Hs = HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0)), HpRoad(2, 1, 6.6, HpSwitchback(Rr, 5.0, 100.3)) });
			for (const FHtsHairpin& X : Hs) { if (X.Road == 1) C.Expect(X.Verdict == EHtsHairpinVerdict::Blocked && FMath::Abs(X.RoomSameM - 1.0) < 0.4 && X.RoomM > 100.0, N + TEXT("same level beside: 1 m of room at its level, none taken from the wall rule"), FString::Printf(TEXT("%s, same level %.2f, wall %.1f"), HtsHairpins::VerdictName(X.Verdict), X.RoomSameM, X.RoomM)); }
		}
		// a road 3 m lower round the outside: the apron's fill runs 1.8 m out per metre down (5.4 m), then verge and wall (2.7 m): 8 m of plan room is too little for 1.8 m of widening, 12 m is enough
		{
			auto LowerAt = [&](double Gap) { const double Rr = 9.0 + 4.8 + Gap + 4.8; for (const FHtsHairpin& X : HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0)), HpRoad(2, 1, 6.6, HpSwitchback(Rr, 5.0, 97.0)) })) if (X.Road == 1) return X; return FHtsHairpin(); };
			const FHtsHairpin G8 = LowerAt(8.0), G12 = LowerAt(12.0);
			C.Expect(G8.Verdict == EHtsHairpinVerdict::Blocked && FMath::Abs(G8.RoomM - (8.0 - 5.4)) < 0.4, N + TEXT("a lower road 8 m beyond: its fill would reach it"), FString::Printf(TEXT("%s, room %.2f"), HtsHairpins::VerdictName(G8.Verdict), G8.RoomM));
			C.Expect(G12.Verdict == EHtsHairpinVerdict::Widen, N + TEXT("12 m beyond: widen"), FString::Printf(TEXT("%s, room %.2f"), HtsHairpins::VerdictName(G12.Verdict), G12.RoomM));
		}
		// a viaduct deck 6 m overhead round the outside is no wall (the truck passes under it); the same deck 2 m up is
		{
			const double Rr = 9.0 + 4.8 + 1.0 + 4.8;
			FHtsRoad High = HpRoad(2, 1, 6.6, HpSwitchback(Rr, 5.0, 106.0)); High.bBridge = true;
			for (const FHtsHairpin& X : HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0)), High })) { if (X.Road == 1) C.Expect(X.Verdict == EHtsHairpinVerdict::Widen, N + TEXT("a deck 6 m overhead: widen"), HtsHairpins::VerdictName(X.Verdict)); }
			FHtsRoad Low = HpRoad(2, 1, 6.6, HpSwitchback(Rr, 5.0, 102.0)); Low.bBridge = true;
			for (const FHtsHairpin& X : HpFind({ HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0)), Low })) { if (X.Road == 1) C.Expect(X.Verdict == EHtsHairpinVerdict::Blocked, N + TEXT("a deck 2 m up: blocked"), HtsHairpins::VerdictName(X.Verdict)); }
		}
		// a sharp turn of 4 m at a node of the data is a junction surface: a pad whose core reaches 14 m from the node gives the truck its room; a small pad does not
		{
			const TArray<FVector3d> P = HpSwitchback(4.0, 40.0, 100.0);
			const int32 M = P.Num() / 2;
			TArray<FVector3d> A(P.GetData(), M + 1), B(P.GetData() + M, P.Num() - M);
			FHtsJunction J; J.X = 0.0; J.Y = 2.0; J.Z = 100.0; J.R = 15.0; J.CoreR = 14.0; J.Arms = { { 1, 1 }, { 2, 0 } };
			const TArray<FHtsHairpin> Big = HpFind({ HpRoad(1, 1, 6.6, A), HpRoad(2, 1, 6.6, B) }, { J });
			C.Expect(Big.Num() == 1 && Big[0].Verdict == EHtsHairpinVerdict::Fits, N + TEXT("a 4 m turn on a big junction surface: fits"), Big.Num() ? FString::Printf(TEXT("%s, %.1f m from the pad"), HtsHairpins::VerdictName(Big[0].Verdict), Big[0].WidenedM) : FString(TEXT("none")));
			J.CoreR = 5.0;
			const TArray<FHtsHairpin> Small = HpFind({ HpRoad(1, 1, 6.6, A), HpRoad(2, 1, 6.6, B) }, { J });
			C.Expect(Small.Num() == 1 && Small[0].Verdict != EHtsHairpinVerdict::Fits && Small[0].WidenedM < 1.0, N + TEXT("on a small one: still lacking (the apron stage widens it)"), Small.Num() ? HtsHairpins::VerdictName(Small[0].Verdict) : TEXT("none"));
		}
		// the turn split at its apex into two roads that meet at a joint: still one hairpin
		{
			const TArray<FVector3d> P = HpSwitchback(9.0, 40.0, 100.0);
			const int32 M = P.Num() / 2;
			TArray<FVector3d> A(P.GetData(), M + 1), B(P.GetData() + M, P.Num() - M);
			FHtsJunction J; J.X = P[M].X; J.Y = P[M].Y; J.Z = P[M].Z; J.Arms = { { 1, 1 }, { 2, 0 } };
			One(TEXT("split at the apex"), HpFind({ HpRoad(1, 1, 6.6, A), HpRoad(2, 1, 6.6, B) }, { J }), EHtsHairpinVerdict::Widen, 9.0);
			// and the second road turned round (its last point at the joint)
			Algo::Reverse(B);
			J.Arms = { { 1, 1 }, { 2, 1 } };
			One(TEXT("split, second road reversed"), HpFind({ HpRoad(1, 1, 6.6, A), HpRoad(2, 1, 6.6, B) }, { J }), EHtsHairpinVerdict::Widen, 9.0);
		}
		// no hairpin: a bend of 90 degrees, a straight road, a track, a bridge, a closed link, an empty network, a road of one point; a NaN point must not crash
		{
			const TArray<FVector2d> Q = Join(Join(Line(FVector2d(9, -40), FVector2d(9, 0)), Arc(FVector2d(0, 0), 9.0, 0.0, 90.0, 2.0)), Line(FVector2d(0, 9), FVector2d(-40, 9)));
			TArray<FVector3d> P;
			for (const FVector2d& V : Q) P.Add(FVector3d(V.X, V.Y, 100.0));
			C.Expect(HpFind({ HpRoad(1, 1, 6.6, P) }).Num() == 0, N + TEXT("a 90 degree bend is no hairpin"));
			C.Expect(HpFind({ HpRoad(1, 1, 6.6, { FVector3d(0, 0, 100), FVector3d(200, 0, 100) }) }).Num() == 0, N + TEXT("a straight road has none"));
			C.Expect(HpFind({ HpRoad(1, 5, 2.6, HpSwitchback(6.0, 40.0, 100.0)) }).Num() == 0, N + TEXT("a track is no truck road"));
			FHtsRoad Br = HpRoad(1, 1, 6.6, HpSwitchback(6.0, 40.0, 100.0)); Br.bBridge = true;
			FHtsRoad Cl = HpRoad(2, 1, 6.6, HpSwitchback(6.0, 40.0, 100.0, 300.0)); Cl.Access = HtsRoadAccess::Closed;
			C.Expect(HpFind({ Br, Cl }).Num() == 0, N + TEXT("bridges and closed links are left out"));
			C.Expect(HpFind({}).Num() == 0, N + TEXT("an empty network has none"));
			C.Expect(HpFind({ HpRoad(1, 1, 6.6, { FVector3d(0, 0, 100) }) }).Num() == 0, N + TEXT("a road of one point has none"));
			// a road that folds straight back on itself (the border clip of geometry_at_landscape_edge made one: the search round a radius of 1e9 m hung the bench): measured as a cusp, too tight
			{
				TArray<FVector3d> Fold;
				for (int32 i = 0; i <= 25; ++i) Fold.Add(FVector3d(-50.0 + 2.0 * i, 0.0, 100.0));
				for (int32 i = 24; i >= 0; --i) Fold.Add(FVector3d(-50.0 + 2.0 * i, 0.0, 100.0));
				const TArray<FHtsHairpin> F = HpFind({ HpRoad(1, 1, 6.6, Fold) });
				C.Expect(F.Num() == 1 && F[0].Verdict == EHtsHairpinVerdict::TooTight && F[0].RadiusM < 2.0, N + TEXT("a road folded back on itself: one cusp, too tight"), F.Num() ? FString::Printf(TEXT("%s, %.1f m"), HtsHairpins::VerdictName(F[0].Verdict), F[0].RadiusM) : FString(TEXT("none")));
			}
			FHtsRoad Nan = HpRoad(1, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0));
			Nan.Pts[10].X = std::numeric_limits<double>::quiet_NaN();
			const int32 NanFound = HpFind({ Nan }).Num();
			C.Expect(NanFound >= 0, N + TEXT("a NaN point does not crash or hang the finder"), FString::Printf(TEXT("%d"), NanFound));
		}
		// two switchbacks side by side are two hairpins; the road run the other way gives the same one
		{
			TArray<FVector3d> P = HpSwitchback(9.0, 40.0, 100.0);
			C.Expect(HpFind({ HpRoad(1, 1, 6.6, P), HpRoad(2, 1, 6.6, HpSwitchback(9.0, 40.0, 100.0, 200.0)) }).Num() == 2, N + TEXT("two switchbacks: two hairpins"));
			Algo::Reverse(P);
			One(TEXT("reversed"), HpFind({ HpRoad(1, 1, 6.6, P) }), EHtsHairpinVerdict::Widen, 9.0);
		}
	};
	return Sc;
}

namespace
{
	/** A state highway switchback of 9 m round the centre (0, 0) at 100.3 m, legs of 60 m to the south; a 3 m hill stands just outside the apex, where the widened surface has to go. */
	FScenario HpApexScenario(const TCHAR* Name, double Radius = 9.0)
	{
		FScenario Sc(Name, TEXT("hairpin"));
		Sc.Ground = WithHill(Flat(100.0), 0.0, 19.0, 3.0, 6.0);
		AddRoad3(Sc, 1, 1, 6.6, HpSwitchback(Radius, 60.0, 100.3));
		Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };   // (a lone road that ends in the open twice)
		Sc.bTransforms = false;                                                                // (the checks look at fixed places)
		return Sc;
	}

	const FHtsRoad* HpPreparedRoadNear(const FHtsGenerateResult& R, const FVector2d& At, FVector3d& OutNearest)
	{
		const FHtsRoad* Best = nullptr;
		double BestD = 1e30;
		for (const FHtsRoad& Rd : R.Prepared.Roads)
			for (const FVector3d& P : Rd.Pts) { const double D = FVector2d::Distance(FVector2d(P.X, P.Y), At); if (D < BestD) { BestD = D; Best = &Rd; OutNearest = P; } }
		return Best;
	}
}

HTS_SCENARIO(hairpin_apex_widened)
{
	// D-HP1 (producer 2026-10-28): the truck (inner rear wheel 11.5 m at full lock) lacks 1.8 m on the outer edge of a 9 m SH hairpin. The stage widens the apex on the outer side: the strip reaches the
	// truck's outer radius there, the carve cuts the hill beside it to the road, N47 passes; the lanes stay where they were (the inner edge and the centre line do not move)
	FScenario Sc = HpApexScenario(TEXT("hairpin_apex_widened"));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FString N = S.Name + TEXT(": ");
		const FHtsTestResult* N47 = FindTest(R.Acceptance, TEXT("N47"));
		C.Expect(N47 && N47->bPass, N + TEXT("N47: the truck turns the hairpin"), N47 ? FString::Printf(TEXT("%.0f hairpins"), N47->Value) : FString(TEXT("test missing")));
		FVector3d Near;
		const FHtsRoad* Rd = HpPreparedRoadNear(R, FVector2d(0.0, 9.0), Near);
		C.Expect(Rd && Rd->Apexes.Num() >= 1, N + TEXT("the road through the apex carries a widened apex"), Rd ? FString::Printf(TEXT("%d"), Rd->Apexes.Num()) : FString(TEXT("no road")));
		if (!Rd || Rd->Apexes.Num() < 1) return;
		const FHtsApex& A = Rd->Apexes[0];
		const double Half = 0.5 * Rd->Width + FHtsRoadClasses::Get(Rd->Cls).Shoulder;
		C.Expect(FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(0, 0)) < 1.5, N + TEXT("its centre is the turn's"), FString::Printf(TEXT("(%.1f, %.1f)"), A.X, A.Y));
		const FHtsTruckSweep T;
		C.Expect(A.OuterR >= T.OuterAt(T.InnerRadiusM) + T.MarginM - 0.3, N + TEXT("its outer edge reaches the truck's outer front corner + margin"), FString::Printf(TEXT("%.2f (truck %.2f)"), A.OuterR, T.OuterAt(T.InnerRadiusM) + T.MarginM));
		C.Expect(A.DirY > 0.9, N + TEXT("it points to the apex (north)"), FString::Printf(TEXT("dir (%.2f, %.2f)"), A.DirX, A.DirY));
		// the rule: full at the apex, nothing on the far legs, nothing on the inner side, nothing at another level
		const double Want = A.OuterR - FVector2d::Distance(FVector2d(0, 9), FVector2d(A.X, A.Y)) - Half;
		C.Expect(FMath::Abs(A.ExtraAt(FVector3d(0, 9, Near.Z), Half) - Want) < 0.05 && Want > 1.5, N + TEXT("the widening at the apex (about 1.8 m)"), FString::Printf(TEXT("%.2f (want %.2f)"), A.ExtraAt(FVector3d(0, 9, Near.Z), Half), Want));
		C.Expect(A.ExtraAt(FVector3d(9, -40, Near.Z), Half) == 0.0, N + TEXT("none 40 m down a leg"));
		C.Expect(A.ExtraAt(FVector3d(0, 9, Near.Z + 5.0), Half) == 0.0, N + TEXT("none 5 m higher (a stacked leg)"));
		C.Expect(A.SideAt(FVector3d(0, 9, Near.Z), FVector2d(-1, 0)) == -1, N + TEXT("running west over the apex the widened side is the right one (north)"));
		// the strip: the outer edge column reaches OuterR at the apex, the lane edges stay
		FHtsStrip St;
		St.Init(*Rd, Rd->Pts, 0, false);
		St.Build();
		double MaxOuter = 0.0, MaxLane = 0.0;
		const int32 Nc = St.Columns();
		for (int32 i = 0; i < St.Stations(); ++i)
			for (int32 j = 0; j < Nc; ++j)
			{
				const double D = FVector2d::Distance(FVector2d(St.Vert(i, j).X, St.Vert(i, j).Y), FVector2d(0, 0));
				if (St.Vert(i, j).Y < 0.0) continue;
				if (j == 0 || j == Nc - 1) MaxOuter = FMath::Max(MaxOuter, D);
				else MaxLane = FMath::Max(MaxLane, D);
			}
		C.Expect(MaxOuter >= A.OuterR - 0.25, N + TEXT("the strip's outer edge reaches the widened radius"), FString::Printf(TEXT("%.2f of %.2f"), MaxOuter, A.OuterR));
		C.Expect(MaxLane <= 9.0 + St.Hw + 0.6, N + TEXT("the lanes do not move out"), FString::Printf(TEXT("%.2f (lane edge %.2f)"), MaxLane, 9.0 + St.Hw));
		// the carve: the hill beside the widened edge is cut to the road (the verge reaches 2.2 m beyond the new edge)
		const double Zg = CarvedAt(R, 0.0, A.OuterR + 1.5);
		C.Expect(FMath::Abs(Zg - (Near.Z - 0.45)) < 0.3, N + TEXT("the ground beside the widened edge is at the road (not the hill)"), FString::Printf(TEXT("ground %.2f, road %.2f, natural %.2f"), Zg, Near.Z, GroundAt(S, 0.0, A.OuterR + 1.5)));
		// the signs read the network with their own reader: a board on the widened apex is in the lane (SG01), one beyond it is not
		FString Err, NetJson;
		const FString Tmp = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/selftest/hairpin_apex_net.json");
		if (!R.Prepared.SaveJson(Tmp, Err) || !FFileHelper::LoadFileToString(NetJson, *Tmp)) { C.Expect(false, N + TEXT("the prepared network is written"), Err); return; }
		C.Expect(NetJson.Contains(TEXT("\"apex\": [[")), N + TEXT("the network file carries the apex"));
		FHtsRoadNetwork Back;
		C.Expect(Back.LoadJson(Tmp, Err) && Back.FindRoad(Rd->Uid) != INDEX_NONE && Back.Roads[Back.FindRoad(Rd->Uid)].Apexes.Num() == Rd->Apexes.Num(), N + TEXT("and reads it back"), Err);
		HtsSigns::AuditInputs In;
		In.NetJson = std::string(TCHAR_TO_UTF8(*NetJson));
		In.Ground = [&R](double X, double Y) { return CarvedAt(R, X, Y); };
		const double OnApron = 9.0 + Half + 0.5 * (A.OuterR - 9.0 - Half), Beyond = A.OuterR + 1.5;
		const FString Man = FString::Printf(TEXT("{\"signs\": [{\"type\": \"town\", \"id\": \"S_apron\", \"x\": 0.0, \"y\": %.3f, \"z\": %.3f, \"yaw_deg\": 180.0, \"w\": 1.0, \"road\": %d, \"junction\": -1, \"before_m\": 0.0, \"lateral_m\": 0.0}, ")
			TEXT("{\"type\": \"town\", \"id\": \"S_beyond\", \"x\": 0.0, \"y\": %.3f, \"z\": %.3f, \"yaw_deg\": 180.0, \"w\": 1.0, \"road\": %d, \"junction\": -1, \"before_m\": 0.0, \"lateral_m\": 0.0}]}"),
			OnApron, CarvedAt(R, 0.0, OnApron), Rd->Uid, Beyond, CarvedAt(R, 0.0, Beyond), Rd->Uid);
		HtsSigns::AuditReport Au;
		std::string AuErr;
		if (!HtsSigns::AuditText(In, std::string(TCHAR_TO_UTF8(*Man)), Au, AuErr)) { C.Expect(false, N + TEXT("the sign audit runs"), UTF8_TO_TCHAR(AuErr.c_str())); return; }
		auto InLane = [&Au](const char* Id) { for (const HtsSigns::AuditTest& T : Au.Tests) { if (T.Id != "SG01") continue; for (const std::string& O : T.Offenders) if (O.rfind(Id, 0) == 0) return true; } return false; };
		C.Expect(InLane("S_apron"), N + TEXT("a sign on the widened apex is in the lane (SG01)"), FString::Printf(TEXT("y %.1f"), OnApron));
		C.Expect(!InLane("S_beyond"), N + TEXT("a sign beyond it is not"), FString::Printf(TEXT("y %.1f"), Beyond));
	};
	return Sc;
}

HTS_SCENARIO(hairpin_apex_off)
{
	// the same hairpin without the stage (-NoApexes): N47 must see that the truck does not fit (the detector of the producer's stuck 6x4)
	FScenario Sc = HpApexScenario(TEXT("hairpin_apex_off"));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.bApexes = false; };
	Sc.ExpectFail = { TEXT("N47") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FHtsTestResult* N47 = FindTest(R.Acceptance, TEXT("N47"));
		C.Expect(N47 && FMath::IsNearlyEqual(N47->Value, 1.0), S.Name + TEXT(": N47 counts the one hairpin"), N47 ? FString::Printf(TEXT("%.0f"), N47->Value) : FString(TEXT("test missing")));
		for (const FHtsRoad& Rd : R.Prepared.Roads) C.Expect(Rd.Apexes.Num() == 0, S.Name + TEXT(": no apex without the stage"));
	};
	return Sc;
}

HTS_SCENARIO(hairpin_apron_main_road)
{
	// a state highway hairpin of 6 m lacks 4.8 m for the truck: on a numbered road the stage lays a turning apron (up to 9 m) instead of leaving a highway the truck cannot pass; N47 passes, the hill
	// beside the apron is cut to the road
	FScenario Sc = HpApexScenario(TEXT("hairpin_apron_main_road"), 6.0);
	Sc.AllowFail.Append({ TEXT("N12"), TEXT("N43"), TEXT("M05") });   // (the planted 6 m bend is tighter than the class radius; its legs, 12 m apart, leave a slit of 2.4 m between their surfaces)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FString N = S.Name + TEXT(": ");
		const FHtsTestResult* N47 = FindTest(R.Acceptance, TEXT("N47"));
		C.Expect(N47 && N47->bPass, N + TEXT("N47: the truck turns the hairpin"), N47 ? FString::Printf(TEXT("%.0f hairpins"), N47->Value) : FString(TEXT("test missing")));
		FVector3d Near;
		const FHtsRoad* Rd = HpPreparedRoadNear(R, FVector2d(0.0, 6.0), Near);
		C.Expect(Rd && Rd->Apexes.Num() >= 1, N + TEXT("the road carries an apron"));
		if (!Rd || Rd->Apexes.Num() < 1) return;
		const double Half = 0.5 * Rd->Width + FHtsRoadClasses::Get(Rd->Cls).Shoulder;
		const double E = Rd->ApexExtra(FVector3d(0.0, 6.0, Near.Z), Half);
		C.Expect(E > 4.4 && E < 9.0, N + TEXT("the apron at the apex is about 4.8 m"), FString::Printf(TEXT("%.2f"), E));
		const double Zg = CarvedAt(R, 0.0, 6.0 + Half + E + 1.0);
		C.Expect(FMath::Abs(Zg - (Near.Z - 0.45)) < 0.3, N + TEXT("the ground beside the apron is at the road"), FString::Printf(TEXT("ground %.2f, road %.2f"), Zg, Near.Z));
	};
	return Sc;
}
