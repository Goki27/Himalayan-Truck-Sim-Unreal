#include "HtsSelfTest.h"
#include "HtsRoadGraph.h"

/**
 * The lane path across the node of a switchback (register row I114, the hero road of the producer: Kathgodam - Nainital, game 882, 3488): two arms leave a T node side by side, one falls away from the node and one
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
