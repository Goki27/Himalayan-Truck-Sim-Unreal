#include "HtsSelfTest.h"
#include "HtsNetworkOps.h"
#include "HtsRoadClasses.h"

/**
 * Roads that lead nowhere (producer, 2026-10-22: "many roads go till the end and then they go nowhere"). A road may end in a place of the map (a destination) or at the border of the landscape; a free end
 * anywhere else first looks for a road once more (farther, no crossings), and a short road that still leads nowhere is removed. The scenarios give the run its own destinations (the places of the map
 * are not in the data of a scenario); they cannot be turned or moved (the destinations stay where they are).
 */
using namespace HtsSelfTest;

namespace
{
	FHtsDestinations& Dest()
	{
		static FHtsDestinations D;
		D = FHtsDestinations();
		return D;
	}
	double MinY(const FHtsGenerateResult& R)
	{
		double M = 1.0e30;
		for (const FHtsRoad& Rd : R.Prepared.Roads) for (const FVector3d& P : Rd.Pts) M = FMath::Min(M, P.Y);
		return M;
	}
}

HTS_SCENARIO(lost_end_branch_removed)
{
	// a village lane of 160 m branches off a district road and stops in the forest, no place of the map near its end: it leads nowhere and is removed (the ends of the district road are places)
	FScenario Sc(TEXT("lost_end_branch_removed"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -160)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the lane that led nowhere was removed"), R.MeshStats.LostDropped, 1);
		C.Expect(MinY(R) > -60.0, FString::Printf(TEXT("%s: nothing of the lane is left (lowest y %.0f)"), *S.Name, MinY(R)));
		C.Expect(FindTest(R.Acceptance, TEXT("N21")) && FindTest(R.Acceptance, TEXT("N21"))->bPass, FString::Printf(TEXT("%s: no road leads nowhere (N21)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(lost_end_place_kept)
{
	// the same lane, but a hamlet stands at its end: a real dead end, it stays (with its turning area)
	FScenario Sc(TEXT("lost_end_place_kept"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -160)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Add(0, -160, 60); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.LostDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d)"), *S.Name, R.MeshStats.LostDropped));
		C.Expect(MinY(R) < -140.0, FString::Printf(TEXT("%s: the lane to the hamlet is still there (lowest y %.0f)"), *S.Name, MinY(R)));
		C.Expect(FindTest(R.Acceptance, TEXT("N21")) && FindTest(R.Acceptance, TEXT("N21"))->bPass, FString::Printf(TEXT("%s: no road leads nowhere (N21)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(lost_end_late_link)
{
	// a district road that stops 90 m before another one (the first link pass reaches 70 m): the late pass joins it, nothing is removed
	FScenario Sc(TEXT("lost_end_late_link"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(0, 0), FVector2d(0, -100)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(-250, -190), FVector2d(250, -190)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Add(-250, -190, 40); D.Add(250, -190, 40); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the end joined the road ahead in the late pass"), R.MeshStats.LateLinked, 1);
		C.Expect(R.MeshStats.LostDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d)"), *S.Name, R.MeshStats.LostDropped));
		C.Expect(FindTest(R.Acceptance, TEXT("N21")) && FindTest(R.Acceptance, TEXT("N21"))->bPass, FString::Printf(TEXT("%s: no road leads nowhere (N21)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(furniture_beside_road)
{
	// a district road along the rim of a slope: the valley side gets guard stones, parapets or rails, all of it beside the road surface (the Python script put the stones 1.5 m inside the widened roads),
	// and the check of the finished furniture against the finished road cells (F01) reads zero
	FScenario Sc(TEXT("furniture_beside_road"), TEXT("furniture"));
	Sc.Ground = [](double X, double Y) { return Y > 3.5 ? 100.0 - (Y - 3.5) * 0.7 : 100.0; };
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };
	Sc.bTransforms = false;
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		O.FurnitureOut = TEXT("bench");                                   // (the generator builds the furniture when a folder is named; only the command writes it)
		O.Furniture.Seed = 7;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.Furniture.IsValid() && R.Furniture->TriangleCount() > 200, FString::Printf(TEXT("%s: the valley side got furniture (%d triangles)"), *S.Name, R.Furniture.IsValid() ? R.Furniture->TriangleCount() : 0));
		const FHtsTestResult* F = FindTest(R.Acceptance, TEXT("F01"));
		C.Expect(F && F->bPass, FString::Printf(TEXT("%s: nothing of it stands on the road (F01 %.0f)"), *S.Name, F ? F->Value : -1.0));
	};
	return Sc;
}
