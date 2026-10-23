#include "HtsSelfTest.h"

/**
 * Junction scenarios: every way roads can meet. All on flat ground unless the name says otherwise. The generator has to find the node, build a surface that covers it, and leave no defect
 * (every acceptance test passes) - or, where the data is meant to be awkward, say so (AllowFail / ExpectFail with the reason).
 */
using namespace HtsSelfTest;

HTS_SCENARIO(junction_t_90)
{
	FScenario Sc(TEXT("junction_t_90"));
	AddRoad(Sc, 1, 0, 7.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 0, 7.0, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectJunction(C, S, R, 0, 0, 3);
		ExpectAtLeast(C, S, TEXT("the junction gets a surface"), R.MeshStats.PadsBuilt, 1);
	};
	return Sc;
}

HTS_SCENARIO(junction_t_class_mix)
{
	FScenario Sc(TEXT("junction_t_class_mix"));
	AddRoad(Sc, 1, 0, 7.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 4, 3.0, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3); ExpectAtLeast(C, S, TEXT("the village road is widened to the class minimum"), R.MeshStats.Widened, 1); };
	return Sc;
}

HTS_SCENARIO(junction_y_30deg)
{
	FScenario Sc(TEXT("junction_y_30deg"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(150 * FMath::Cos(FMath::DegreesToRadians(30.0)), 150 * FMath::Sin(FMath::DegreesToRadians(30.0)))));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3); };
	return Sc;
}

HTS_SCENARIO(junction_y_150deg)
{
	FScenario Sc(TEXT("junction_y_150deg"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(-150 * FMath::Cos(FMath::DegreesToRadians(30.0)), 150 * FMath::Sin(FMath::DegreesToRadians(30.0)))));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3); };
	return Sc;
}

HTS_SCENARIO(junction_x_90)
{
	FScenario Sc(TEXT("junction_x_90"));
	AddRoad(Sc, 1, 0, 7.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 0, 7.0, Line(FVector2d(0, -200), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("two roads that cross at one level without a node are found"), R.MeshStats.Crossings, 1);
		ExpectJunction(C, S, R, 0, 0, 4);
	};
	return Sc;
}

HTS_SCENARIO(junction_x_60)
{
	FScenario Sc(TEXT("junction_x_60"));
	const double A = FMath::DegreesToRadians(60.0);
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(-180 * FMath::Cos(A), -180 * FMath::Sin(A)), FVector2d(180 * FMath::Cos(A), 180 * FMath::Sin(A))));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 4); };
	return Sc;
}

HTS_SCENARIO(junction_star_5)
{
	FScenario Sc(TEXT("junction_star_5"));
	for (int32 k = 0; k < 5; ++k)
	{
		const double A = FMath::DegreesToRadians(72.0 * k + 10.0);
		AddRoad(Sc, 1 + k, 1, 6.0, Line(FVector2d(0, 0), FVector2d(150 * FMath::Cos(A), 150 * FMath::Sin(A))));
	}
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 5); };
	return Sc;
}

HTS_SCENARIO(junction_star_6_mixed)
{
	FScenario Sc(TEXT("junction_star_6_mixed"));
	const double W[6] = { 7.0, 6.0, 5.4, 4.8, 4.4, 3.6 };
	for (int32 k = 0; k < 6; ++k)
	{
		const double A = FMath::DegreesToRadians(60.0 * k + 15.0);
		AddRoad(Sc, 1 + k, k, W[k], Line(FVector2d(0, 0), FVector2d(140 * FMath::Cos(A), 140 * FMath::Sin(A))));
	}
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 5); };
	return Sc;
}

HTS_SCENARIO(junction_roundabout_4)
{
	FScenario Sc(TEXT("junction_roundabout_4"));
	AddRoad(Sc, 1, 1, 6.0, Arc(FVector2d(0, 0), 20.0, 0.0, 360.0));
	Road(Sc, 1).bRoundabout = true;
	AddRoad(Sc, 2, 1, 6.0, Line(FVector2d(20, 0), FVector2d(170, 0)));
	AddRoad(Sc, 3, 1, 6.0, Line(FVector2d(0, 20), FVector2d(0, 170)));
	AddRoad(Sc, 4, 1, 6.0, Line(FVector2d(-20, 0), FVector2d(-170, 0)));
	AddRoad(Sc, 5, 1, 6.0, Line(FVector2d(0, -20), FVector2d(0, -170)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectJunction(C, S, R, 20, 0, 3, 16.0);
		ExpectJunction(C, S, R, 0, 20, 3, 16.0);
		ExpectJunction(C, S, R, -20, 0, 3, 16.0);
		ExpectJunction(C, S, R, 0, -20, 3, 16.0);
	};
	return Sc;
}

HTS_SCENARIO(junction_staggered)
{
	FScenario Sc(TEXT("junction_staggered"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(-6, -150), FVector2d(-6, 0)));
	AddRoad(Sc, 3, 3, 4.8, Line(FVector2d(6, 150), FVector2d(6, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(junction_near_miss_gap)
{
	FScenario Sc(TEXT("junction_near_miss_gap"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, -150), FVector2d(0, -6.5)));          // ends 6.5 m short of the other road's centre line: the loose end has to join it
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(junction_overshoot)
{
	FScenario Sc(TEXT("junction_overshoot"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, -150), FVector2d(0, 2.5)));           // runs 2.5 m past the other road
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(junction_short_arm_3m)
{
	FScenario Sc(TEXT("junction_short_arm_3m"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, 3)));                // a 3 m stub: not a road
	return Sc;
}

HTS_SCENARIO(junction_duplicate_roads)
{
	FScenario Sc(TEXT("junction_duplicate_roads"));
	AddRoad(Sc, 1, 2, 5.4, Arc(FVector2d(0, -150), 150.0, 60.0, 120.0));
	AddRoad(Sc, 2, 2, 5.4, Arc(FVector2d(0, -150), 150.0, 60.0, 120.0));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the road that lies on another one is dropped"), R.MeshStats.Duplicates, 1); ExpectAtMost(C, S, TEXT("one road is left"), R.Prepared.Roads.Num(), 1); };
	return Sc;
}

HTS_SCENARIO(junction_parallel_close)
{
	FScenario Sc(TEXT("junction_parallel_close"));
	AddRoad(Sc, 1, 4, 3.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 4, 3.0, Line(FVector2d(-200, 4), FVector2d(200, 4)));          // two village roads 4 m apart: their surfaces overlap
	Sc.ExpectFail = { TEXT("M04") };                                              // known: near-parallel roads are reported (z-fighting), the lower one is not yet moved aside
	return Sc;
}

HTS_SCENARIO(junction_merge_collinear)
{
	FScenario Sc(TEXT("junction_merge_collinear"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(0, 0)));
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(0, 0), FVector2d(200, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("two roads end to end become one through road"), R.Prepared.Roads.Num(), 1);
		C.Expect(!HasJunction(R.Prepared, FVector2d(0, 0), 14.0, 2), S.Name + TEXT(": no junction pad where nothing meets"));
	};
	return Sc;
}

HTS_SCENARIO(junction_corner_90)
{
	FScenario Sc(TEXT("junction_corner_90"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-150, 0), FVector2d(0, 0)));
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(0, 0), FVector2d(0, 150)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the corner becomes a rounded turn or a junction surface"), R.MeshStats.Fillets + R.MeshStats.PadsBuilt, 1); };
	return Sc;
}

HTS_SCENARIO(junction_hairpin_joint)
{
	FScenario Sc(TEXT("junction_hairpin_joint"));
	AddRoad(Sc, 1, 3, 4.8, Line(FVector2d(-150, 0), FVector2d(0, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(-150, 26.4)));          // the second road leaves at 10 degrees to the first: a hairpin made of two roads
	Sc.AllowFail = { TEXT("N40") };                                                // (the rounded tip of a 10 degree hairpin is 57 m back from the node: both legs end there by design, N40 sees the 100 m between)
	return Sc;
}

HTS_SCENARIO(junction_on_bend)
{
	FScenario Sc(TEXT("junction_on_bend"));
	AddRoad(Sc, 1, 1, 6.0, Arc(FVector2d(0, -60), 60.0, 150.0, 30.0));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 150), FVector2d(0, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(junction_on_slope)
{
	FScenario Sc(TEXT("junction_on_slope"));
	Sc.Ground = Slope(100.0, 0.20, 0.0);                                            // 11 degrees across the main road, the side road climbs at 20 %
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(0, -200), FVector2d(0, 200)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(200, 0)));
	Sc.AllowFail = { TEXT("N10"), TEXT("M08") };                                    // the side road is steeper than its class allows (the data says so) and its first metres climb the slope
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(junction_five_roads_one_node_unsorted)
{
	FScenario Sc(TEXT("junction_five_roads_one_node_unsorted"));
	// roads that enter the node from both ends and in a mixed order: the data of a customer is not sorted
	AddRoad(Sc, 17, 2, 5.4, Line(FVector2d(150, 0), FVector2d(0, 0)));
	AddRoad(Sc, 3, 2, 5.4, Line(FVector2d(0, 0), FVector2d(-150, 20)));
	AddRoad(Sc, 99, 3, 4.8, Line(FVector2d(0, 140), FVector2d(0, 0)));
	AddRoad(Sc, 5, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, -140)));
	AddRoad(Sc, 41, 4, 4.4, Line(FVector2d(100, 100), FVector2d(0, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 5, 16.0); };
	return Sc;
}

HTS_SCENARIO(junction_tangent_branch)
{
	// a slip road that leaves the highway tangentially (0 degrees at the node, curving away): the two surfaces start on top of each other
	FScenario Sc(TEXT("junction_tangent_branch"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Arc(FVector2d(0, -60), 60.0, 90.0, 20.0, 3.0));
	Sc.ExpectFail = { TEXT("M04") };                                                                    // known: an overlap of the first metres is reported, not yet resolved
	Sc.AllowFail = { TEXT("M02") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}
