#include "HtsSelfTest.h"

#include "HtsNetworkOps.h"

// Clearance under decks (HtsNetworkOps::LiftDecksOverRoads, acceptance N23): a deck over a road is lifted until a truck fits under it, the lift fades out at most 6 % along the deck, an end that meets other
// roads keeps at most 2 m of it, the decks of one viaduct that meet at a node end at one height.
namespace
{
	using namespace HtsSelfTest;

	/** Height of the deck road (a bridge) nearest to the point, and the steepest grade along the decks of the network. */
	double DeckZNear(const FHtsRoadNetwork& Net, double X, double Y, double MaxDist, double* OutMaxGrade = nullptr)
	{
		double BestD = 1e30, BestZ = -1e30, Grade = 0.0;
		for (const FHtsRoad& R : Net.Roads)
		{
			if (!R.bBridge || R.bTunnel) continue;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const FVector2d E(B.X - A.X, B.Y - A.Y);
				const double L2 = E.X * E.X + E.Y * E.Y;
				const double L = FMath::Sqrt(L2);
				if (L > 0.5) Grade = FMath::Max(Grade, FMath::Abs(B.Z - A.Z) / L);
				const double T = L2 < 1e-9 ? 0.0 : FMath::Clamp(((X - A.X) * E.X + (Y - A.Y) * E.Y) / L2, 0.0, 1.0);
				const double D = FVector2d::Distance(FVector2d(X, Y), FVector2d(A.X + E.X * T, A.Y + E.Y * T));
				if (D < BestD && D <= MaxDist) { BestD = D; BestZ = A.Z + (B.Z - A.Z) * T; }
			}
		}
		if (OutMaxGrade) *OutMaxGrade = Grade;
		return BestZ;
	}

	TArray<FVector3d> Course3(double X0, double Y0, double X1, double Y1, double Z, double Step = 5.0)
	{
		TArray<FVector3d> P;
		const double L = FVector2d::Distance(FVector2d(X0, Y0), FVector2d(X1, Y1));
		const int32 N = FMath::Max(2, FMath::CeilToInt(L / Step));
		for (int32 k = 0; k <= N; ++k) { const double T = static_cast<double>(k) / N; P.Add(FVector3d(X0 + (X1 - X0) * T, Y0 + (Y1 - Y0) * T, Z)); }
		return P;
	}
}

HTS_SCENARIO(clearance_low_overpass)
{
	// a road crosses another one 2.5 m above it (the stacked legs of a hairpin): the stack stage makes a deck of it, the deck is lifted so that a truck (3.4 m) fits under the underside
	FScenario Sc(TEXT("clearance_low_overpass"), TEXT("structures"));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Clearance.bEnabled = true; };          // (off by default: register I98)
	AddRoad(Sc, 1, 2, 6.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));                         // on the ground, z 100.3
	AddRoad3(Sc, 2, 2, 6.6, Course3(0, -260, 0, 260, 102.8));
	Sc.AllowFail = { TEXT("G03") };                                                            // (the upper road floats 2.8 m over flat ground by design of the scenario)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		double Grade = 0.0;
		const double Z = DeckZNear(R.Prepared, 0.0, 0.0, 6.0, &Grade);
		ExpectAtLeast(C, S, TEXT("the deck over the crossing is at least 4.6 m above the road under it"), Z - 100.3, 4.6);
		ExpectAtMost(C, S, TEXT("no deck is steeper than 10 % after the lift"), Grade, 0.10);
	};
	return Sc;
}

HTS_SCENARIO(clearance_high_overpass_untouched)
{
	// 8 m over the other road is room enough: the heights stay as the data has them
	FScenario Sc(TEXT("clearance_high_overpass_untouched"), TEXT("structures"));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Clearance.bEnabled = true; };          // (off by default: register I98)
	AddRoad(Sc, 1, 2, 6.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad3(Sc, 2, 2, 6.6, Course3(0, -260, 0, 260, 108.3));
	Sc.AllowFail = { TEXT("G03") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const double Z = DeckZNear(R.Prepared, 0.0, 0.0, 6.0);
		ExpectAtMost(C, S, TEXT("the deck keeps its height"), FMath::Abs(Z - 108.3), 0.1);
	};
	return Sc;
}

HTS_SCENARIO(clearance_viaduct_pieces_meet_over_road)
{
	// the data cuts a viaduct into two pieces exactly over a road (a node of two decks above a road 2.5 m lower): both pieces end at the node at one height, the road under it has room and no abutment stands in it
	FScenario Sc(TEXT("clearance_viaduct_pieces_meet_over_road"), TEXT("structures"));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Clearance.bEnabled = true; };          // (off by default: register I98)
	AddRoad(Sc, 1, 2, 6.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad3(Sc, 2, 2, 6.6, Course3(0, -260, 0, 0, 102.8));
	AddRoad3(Sc, 3, 3, 5.4, Course3(0, 0, 0, 260, 102.8));
	for (const int32 Uid : { 2, 3 }) { FHtsRoad& R = Road(Sc, Uid); R.bBridge = true; R.Structure = TEXT("viaduct"); }
	Sc.AllowFail = { TEXT("G03"), TEXT("G07"), TEXT("N07") };                                  // (N07: the decks end in the open; N23 must pass: no abutment stands under the node, and the lift leaves room)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		double Z1 = -1e30, Z2 = -1e30;
		for (const FHtsRoad& Rd : R.Prepared.Roads)
		{
			if (!Rd.bBridge || Rd.Pts.Num() < 2) continue;
			for (int32 End = 0; End < 2; ++End)
			{
				const FVector3d& P = End == 0 ? Rd.Pts[0] : Rd.Pts.Last();
				if (FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(0, 0)) > 3.0) continue;
				if (Z1 < -1e29) Z1 = P.Z; else Z2 = P.Z;
			}
		}
		ExpectAtLeast(C, S, TEXT("both decks reach the node"), Z2 > -1e29 ? 1.0 : 0.0, 1.0);
		ExpectAtMost(C, S, TEXT("the two decks end at one height at the node"), FMath::Abs(Z1 - Z2), 0.05);
		ExpectAtLeast(C, S, TEXT("the node is lifted by 1.5 m or more"), Z1 - 102.8, 1.5);
	};
	return Sc;
}
