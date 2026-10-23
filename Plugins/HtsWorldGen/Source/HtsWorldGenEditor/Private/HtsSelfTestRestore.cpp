#include "HtsSelfTest.h"
#include "HtsNetworkOps.h"

/**
 * The main roads that the data step cut out are taken back from the skeleton of the numbered ways (register row I112, Docs/ROAD_CONNECTIVITY.md). A scenario gives the run a network that lacks stretches of
 * its main road and the skeleton (the whole road); what the stage has to do: join what the data cut (two pieces, or two sides of a gap that the drive can only go round far), close a road end that the
 * skeleton goes on from, and leave alone what is no break: a gap with a short way round, a real end of the road (the skeleton ends there too), the end at the border of the landscape. The
 * scenarios hand the run the places it must reach (acceptance N30) and the skeleton in memory; they cannot be turned or moved.
 */
using namespace HtsSelfTest;

namespace
{
	/** The skeleton of a scenario: the roads of a scratch scenario (AddRoad puts them on the ground of the scenario), kept alive by the closure that hands them to the run. */
	void SetSkeleton(FScenario& Sc, const FScenario& Sk, const TArray<FVector2d>& MustReach)
	{
		const TSharedPtr<FHtsRoadNetwork> Net = MakeShared<FHtsRoadNetwork>(Sk.Net);
		const TSharedPtr<TArray<FHtsMustReachPlace>> Places = MakeShared<TArray<FHtsMustReachPlace>>();
		for (const FVector2d& P : MustReach) { FHtsMustReachPlace M; M.Name = FString::Printf(TEXT("place (%.0f, %.0f)"), P.X, P.Y); M.X = P.X; M.Y = P.Y; Places->Add(M); }
		const TFunction<void(FHtsGenerateOptions&)> Prev = Sc.Tweak;
		Sc.Tweak = [Net, Places, Prev](FHtsGenerateOptions& O)
		{
			if (Prev) Prev(O);
			if (Net->Roads.Num() > 0) O.SkeletonIn = Net.Get();
			O.MustReachIn = Places.Get();
		};
	}

	/** A road of the result within Within metres (plan) of the point. */
	bool RoadNear(const FHtsGenerateResult& R, double X, double Y, double Within)
	{
		for (const FHtsRoad& Rd : R.Prepared.Roads)
		{
			for (int32 i = 0; i + 1 < Rd.Pts.Num(); ++i)
			{
				const FVector2d A(Rd.Pts[i].X, Rd.Pts[i].Y), B(Rd.Pts[i + 1].X, Rd.Pts[i + 1].Y), AB = B - A;
				const double L2 = AB.X * AB.X + AB.Y * AB.Y;
				const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(FVector2d(X, Y) - A, AB) / L2, 0.0, 1.0) : 0.0;
				if (FVector2d::Distance(FVector2d(X, Y), A + AB * T) <= Within) return true;
			}
		}
		return false;
	}

	bool Passed(const FHtsGenerateResult& R, const TCHAR* Id) { const FHtsTestResult* T = FindTest(R.Acceptance, Id); return T && T->bPass; }

	/** The acceptance tests that the plain roads of these scenarios may fail: their outer ends stop in the open (N06), and a lane ends at a road end (N08, P02). */
	TSet<FString> Allowed() { return { TEXT("N06"), TEXT("N08"), TEXT("P02") }; }
}

HTS_SCENARIO(restore_joins_two_pieces)
{
	// a state highway in two pieces with 300 m of road missing between them (more than a link reaches), the skeleton goes through a bowl between the ends: the stage takes the stretch back along the bowl
	FScenario Sc(TEXT("restore_joins_two_pieces"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(-150, 0)));
	AddRoad(Sc, 2, 1, 7.0, Line(FVector2d(150, 0), FVector2d(300, 0)));
	FScenario Sk(TEXT("skeleton"));
	AddRoad(Sk, 101, 1, 7.0, Join(Line(FVector2d(-300, 0), FVector2d(-150, 0)), Join(Arc(FVector2d(0, 0), 150.0, 180.0, 0.0), Line(FVector2d(150, 0), FVector2d(300, 0)))));
	SetSkeleton(Sc, Sk, { FVector2d(-290, 0), FVector2d(290, 0) });
	Sc.AllowFail = Allowed();
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("a stretch joined the two pieces"), R.MeshStats.Restore.Links, 1);
		C.Expect(RoadNear(R, 0, 150, 8.0), FString::Printf(TEXT("%s: the road runs through the bowl of the skeleton"), *S.Name));
		C.Expect(Passed(R, TEXT("N29")), FString::Printf(TEXT("%s: every main road belongs to the one network (N29)"), *S.Name));
		C.Expect(Passed(R, TEXT("N30")), FString::Printf(TEXT("%s: both places lie on it (N30)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_none_without_skeleton)
{
	// the same two pieces and no skeleton: the stage has nothing to take back, the detectors see the break (N29: a main road cut off, N30: a place that no road of the main network reaches)
	FScenario Sc(TEXT("restore_none_without_skeleton"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(-150, 0)));
	AddRoad(Sc, 2, 1, 7.0, Line(FVector2d(150, 0), FVector2d(300, 0)));
	SetSkeleton(Sc, FScenario(TEXT("empty")), { FVector2d(-290, 0), FVector2d(290, 0) });
	Sc.AllowFail = Allowed();
	Sc.ExpectFail = { TEXT("N29"), TEXT("N30") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Restore.RoadsAdded == 0, FString::Printf(TEXT("%s: nothing was added (%d roads)"), *S.Name, R.MeshStats.Restore.RoadsAdded));
		C.Expect(!RoadNear(R, 0, 0, 20.0), FString::Printf(TEXT("%s: the gap is still a gap"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_detour_closed)
{
	// the two pieces of the highway are joined by a lane that goes round 880 m for a gap of 200 m (the whole map is one network, but a driver cannot take the highway): the stage takes the gap back
	FScenario Sc(TEXT("restore_detour_closed"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(-100, 0)));
	AddRoad(Sc, 2, 1, 7.0, Line(FVector2d(100, 0), FVector2d(300, 0)));
	AddRoad(Sc, 3, 3, 5.6, Polyline({ FVector2d(-100, 0), FVector2d(-100, -340), FVector2d(100, -340), FVector2d(100, 0) }));
	FScenario Sk(TEXT("skeleton"));
	AddRoad(Sk, 101, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	SetSkeleton(Sc, Sk, { FVector2d(-290, 0), FVector2d(290, 0) });
	Sc.AllowFail = Allowed();
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("a stretch closed the long way round"), R.MeshStats.Restore.Detours, 1);
		C.Expect(R.MeshStats.Restore.Links == 0, FString::Printf(TEXT("%s: it was no join of two components (%d)"), *S.Name, R.MeshStats.Restore.Links));
		C.Expect(RoadNear(R, 0, 0, 6.0), FString::Printf(TEXT("%s: the highway runs through the gap"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_detour_short_kept)
{
	// the same gap with a lane that goes round 280 m (a short way round: a parallel road, a loop): no break, nothing is taken back
	FScenario Sc(TEXT("restore_detour_short_kept"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(-100, 0)));
	AddRoad(Sc, 2, 1, 7.0, Line(FVector2d(100, 0), FVector2d(300, 0)));
	AddRoad(Sc, 3, 3, 5.6, Polyline({ FVector2d(-100, 0), FVector2d(-100, -40), FVector2d(100, -40), FVector2d(100, 0) }));
	FScenario Sk(TEXT("skeleton"));
	AddRoad(Sk, 101, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	SetSkeleton(Sc, Sk, { FVector2d(-290, 0), FVector2d(290, 0) });
	Sc.AllowFail = Allowed();
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Restore.Detours == 0 && R.MeshStats.Restore.RoadsAdded == 0, FString::Printf(TEXT("%s: nothing was taken back (%d detours, %d roads)"), *S.Name, R.MeshStats.Restore.Detours, R.MeshStats.Restore.RoadsAdded));
		C.Expect(!RoadNear(R, 0, 0, 6.0), FString::Printf(TEXT("%s: the gap is left"), *S.Name));
		C.Expect(Passed(R, TEXT("N29")), FString::Printf(TEXT("%s: every main road belongs to the one network (N29)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_end_closes_loop)
{
	// a state highway ends in the open 260 m before another numbered road, the skeleton goes on and meets it (too far for a link): the ends step takes the stretch
	FScenario Sc(TEXT("restore_end_closes_loop"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(-50, 0)));
	AddRoad(Sc, 2, 2, 6.0, Line(FVector2d(210, -150), FVector2d(210, 150)));
	FScenario Sk(TEXT("skeleton"));
	AddRoad(Sk, 101, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(210, 0)));
	AddRoad(Sk, 102, 2, 6.0, Line(FVector2d(210, -150), FVector2d(210, 150)));
	SetSkeleton(Sc, Sk, {});
	const TFunction<void(FHtsGenerateOptions&)> Prev = Sc.Tweak;
	Sc.Tweak = [Prev](FHtsGenerateOptions& O) { Prev(O); O.Mesher.Restore.bConnect = false; };       // (the two roads are two components: the connect step would take the stretch, here the ends step has to)
	Sc.AllowFail = Allowed();
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the end took a stretch of the skeleton"), R.MeshStats.Restore.EndStretches, 1);
		C.Expect(RoadNear(R, 80, 0, 6.0), FString::Printf(TEXT("%s: the highway runs on to the other road"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_real_dead_end_stays)
{
	// the skeleton ends where the road ends: a real end of the road, nothing is made of it
	FScenario Sc(TEXT("restore_real_dead_end_stays"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(50, 0)));
	FScenario Sk(TEXT("skeleton"));
	AddRoad(Sk, 101, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(50, 0)));
	SetSkeleton(Sc, Sk, {});
	Sc.AllowFail = Allowed();
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Restore.RoadsAdded == 0, FString::Printf(TEXT("%s: nothing was added (%d roads)"), *S.Name, R.MeshStats.Restore.RoadsAdded));
	};
	return Sc;
}

HTS_SCENARIO(restore_border_end_stays)
{
	// the road ends 34 m from the border of the landscape and the skeleton goes on beyond it: the end of the data, not a break
	FScenario Sc(TEXT("restore_border_end_stays"), TEXT("restore"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(350, 0)));
	FScenario Sk(TEXT("skeleton"));
	AddRoad(Sk, 101, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(380, 0)));
	SetSkeleton(Sc, Sk, {});
	Sc.AllowFail = Allowed();
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Restore.EndStretches == 0 && R.MeshStats.Restore.RoadsAdded == 0, FString::Printf(TEXT("%s: nothing was added (%d roads)"), *S.Name, R.MeshStats.Restore.RoadsAdded));
		ExpectAtLeast(C, S, TEXT("the end was seen at the border"), R.MeshStats.Restore.EndsBorder, 1);
	};
	return Sc;
}
