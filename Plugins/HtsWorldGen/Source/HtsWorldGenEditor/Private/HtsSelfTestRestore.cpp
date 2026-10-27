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

	/** A course along y = Y from X0 to X1 with a point every 5 m and the height ZAt(x): a road at levels of its own (AddRoad3). */
	TArray<FVector3d> Levels(double X0, double X1, double Y, const TFunction<double(double)>& ZAt)
	{
		TArray<FVector3d> P;
		const int32 N = FMath::CeilToInt(FMath::Abs(X1 - X0) / 5.0);
		for (int32 k = 0; k <= N; ++k) { const double X = X0 + (X1 - X0) * k / N; P.Add(FVector3d(X, Y, ZAt(X))); }
		return P;
	}

	/** A plan course with a point every 5 m whose height runs evenly from Z0 to Z1 along its length. */
	TArray<FVector3d> Ramp(const TArray<FVector2d>& Course, double Z0, double Z1)
	{
		TArray<FVector2d> P;
		for (int32 i = 0; i + 1 < Course.Num(); ++i)
		{
			const int32 N = FMath::Max(1, FMath::CeilToInt(FVector2d::Distance(Course[i], Course[i + 1]) / 5.0));
			for (int32 k = (i == 0 ? 0 : 1); k <= N; ++k) P.Add(Course[i] + (Course[i + 1] - Course[i]) * (static_cast<double>(k) / N));
		}
		double Len = 0.0;
		for (int32 i = 0; i + 1 < P.Num(); ++i) Len += FVector2d::Distance(P[i], P[i + 1]);
		TArray<FVector3d> Out;
		double At = 0.0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (i > 0) At += FVector2d::Distance(P[i - 1], P[i]);
			Out.Add(FVector3d(P[i].X, P[i].Y, Z0 + (Z1 - Z0) * (Len > 1e-9 ? At / Len : 0.0)));
		}
		return Out;
	}

	/** The steepest segment (over 1 m of plan) of the roads of the result that lie between X0 and X1 within 8 m of y = 0. */
	double SteepestSegment(const FHtsGenerateResult& R, double X0, double X1)
	{
		double Worst = 0.0;
		for (const FHtsRoad& Rd : R.Prepared.Roads)
		{
			for (int32 i = 0; i + 1 < Rd.Pts.Num(); ++i)
			{
				const FVector3d &A = Rd.Pts[i], &B = Rd.Pts[i + 1];
				if (A.X < X0 || A.X > X1 || B.X < X0 || B.X > X1 || FMath::Abs(A.Y) > 8.0 || FMath::Abs(B.Y) > 8.0) continue;
				const double D = FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y));
				if (D > 1.0) Worst = FMath::Max(Worst, FMath::Abs(B.Z - A.Z) / D);
			}
		}
		return Worst;
	}

	/** Two pieces of a state highway with 40 m missing between them, the second piece Rise metres higher than the first; the skeleton is the whole highway, its height StepAt(x) (null: flat at the height of the first piece). */
	FScenario RiseGap(const TCHAR* Name, double Rise, const TFunction<double(double)>& SkeletonZ)
	{
		FScenario Sc(Name, TEXT("restore"));
		Sc.bTransforms = false;
		AddRoad3(Sc, 1, 1, 7.0, Levels(-300, -20, 0, [](double) { return 100.3; }));
		AddRoad3(Sc, 2, 1, 7.0, Levels(20, 300, 0, [Rise](double) { return 100.3 + Rise; }));
		FScenario Sk(TEXT("skeleton"));
		AddRoad3(Sk, 101, 1, 7.0, Levels(-300, 300, 0, SkeletonZ ? SkeletonZ : TFunction<double(double)>([](double) { return 100.3; })));
		SetSkeleton(Sc, Sk, { FVector2d(-290, 0), FVector2d(290, 0) });
		Sc.AllowFail = Allowed();
		return Sc;
	}

	/** Two pieces of a state highway with the gap 2 * HalfGap m wide between them, on ground that climbs Rise m across the gap and has a cliff of Step m at x = 0; the pieces and the skeleton (the whole highway) lie on the ground. */
	FScenario RampGap(const TCHAR* Name, double HalfGap, double Rise, double Step)
	{
		FScenario Sc(Name, TEXT("restore"));
		Sc.bTransforms = false;
		Sc.Ground = [=](double X, double) { return 100.0 + Rise * FMath::Clamp((X + HalfGap) / (2.0 * HalfGap), 0.0, 1.0) + (X > 0.0 ? Step : 0.0); };
		AddRoad(Sc, 1, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(-HalfGap, 0)));
		AddRoad(Sc, 2, 1, 7.0, Line(FVector2d(HalfGap, 0), FVector2d(300, 0)));
		FScenario Sk(TEXT("skeleton"));
		Sk.Ground = Sc.Ground;
		AddRoad(Sk, 101, 1, 7.0, Line(FVector2d(-300, 0), FVector2d(300, 0)));
		SetSkeleton(Sc, Sk, { FVector2d(-290, 0), FVector2d(290, 0) });
		Sc.AllowFail = Allowed();
		Sc.AllowFail.Add(TEXT("N10"));                                                                       // (the climb is the point: steeper than 1.3 x the class grade)
		return Sc;
	}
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
		C.Expect(R.MeshStats.ClosedLinks.Num() == 0, FString::Printf(TEXT("%s: the gentle stretch taken back stays open (%d closed)"), *S.Name, R.MeshStats.ClosedLinks.Num()));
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

HTS_SCENARIO(restore_ladder_detour_left_out)
{
	// a highway cut in two pieces, the second 12 m above the first (the skeleton goes on at the height of the first: the road that lies there is the other level of a stacked hairpin), and a lane that joins the pieces
	// the long way round (640 m for a gap of 40 m): taking the gap back would be a ladder of 12 m over 40 m, and the way round is not long enough to be worth a steep road: the stretch is left out
	FScenario Sc = RiseGap(TEXT("restore_ladder_detour_left_out"), 12.0, nullptr);
	AddRoad3(Sc, 3, 3, 5.6, Ramp(Polyline({ FVector2d(-20, 0), FVector2d(-20, -300), FVector2d(20, -300), FVector2d(20, 0) }), 100.3, 112.3));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Restore.Detours == 0 && R.MeshStats.Restore.RoadsAdded == 0, FString::Printf(TEXT("%s: nothing was taken back (%d detours, %d roads)"), *S.Name, R.MeshStats.Restore.Detours, R.MeshStats.Restore.RoadsAdded));
		ExpectAtLeast(C, S, TEXT("the stretch was seen and left out as too steep"), R.MeshStats.Restore.TooSteep, 1);
		C.Expect(!RoadNear(R, 0, 0, 6.0), FString::Printf(TEXT("%s: the gap is left"), *S.Name));
		C.Expect(Passed(R, TEXT("N29")), FString::Printf(TEXT("%s: every main road belongs to the one network (N29)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_skeleton_step_pressed)
{
	// a gap of 300 m on ground that climbs 30 m across it and has a cliff of 12 m in the middle (the skeleton's profile follows the ground: a step of 12 m within 5 m): the stretch is made and its heights are pressed
	// down to a grade that can be driven (the 42 m between the two ends are 14 % over the 300 m); the step as it is would be a wall (acceptance N11)
	FScenario Sc = RampGap(TEXT("restore_skeleton_step_pressed"), 150.0, 30.0, 12.0);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("a stretch joined the two pieces"), R.MeshStats.Restore.Links, 1);
		const double Steepest = SteepestSegment(R, -148, 148);
		C.Expect(Steepest <= 0.25, FString::Printf(TEXT("%s: no segment of the stretch climbs more than 25 %% (%.0f %%)"), *S.Name, 100.0 * Steepest));
		C.Expect(Passed(R, TEXT("N11")), FString::Printf(TEXT("%s: no step in the height profile (N11)"), *S.Name));
		C.Expect(Passed(R, TEXT("N29")), FString::Printf(TEXT("%s: every main road belongs to the one network (N29)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_steep_link_least_steep)
{
	// the ground climbs 24 m across a gap of 80 m (30 %: the skeleton climbs with it) and nothing else joins the two pieces: the stretch is the only way, it is made as the least steep road the two ends allow (30 %, not
	// the 20 % of a road that can choose), by the second pass of the stage
	FScenario Sc = RampGap(TEXT("restore_steep_link_least_steep"), 40.0, 24.0, 0.0);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("a stretch joined the two pieces"), R.MeshStats.Restore.Links, 1);
		const double Steepest = SteepestSegment(R, -38, 38);
		C.Expect(Steepest <= 0.36, FString::Printf(TEXT("%s: the stretch is as gentle as its ends allow (%.0f %%, at most 36 %%)"), *S.Name, 100.0 * Steepest));
		C.Expect(Passed(R, TEXT("N29")), FString::Printf(TEXT("%s: every main road belongs to the one network (N29)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_link_up_to_limit_is_made)
{
	// the ground climbs 36 m across a gap of 80 m (45 %: the NH134 link behind the river bridge at (-4767, -5557) of net_uk_v5, 44 %, left a piece cut off at the old limit of 40 %): the only way, made as the gentlest road the two ends allow
	FScenario Sc = RampGap(TEXT("restore_link_up_to_limit_is_made"), 40.0, 36.0, 0.0);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("a stretch joined the two pieces"), R.MeshStats.Restore.Links, 1);
		const double Steepest = SteepestSegment(R, -38, 38);
		C.Expect(Steepest <= 0.52, FString::Printf(TEXT("%s: the stretch is as gentle as its ends allow (%.0f %%, at most 52 %%)"), *S.Name, 100.0 * Steepest));
		C.Expect(Passed(R, TEXT("N29")), FString::Printf(TEXT("%s: every main road belongs to the one network (N29)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(restore_steep_stretch_closed)
{
	// NH 270744 of the whole map (2026-10-27): the stretch the stage takes back from the skeleton drops 26 m in 55 m and ends at nodes with other roads, so it stays a road of its own. It has no way of the
	// data behind it (the course of the skeleton, the heights of the ground): it is marked as made, and too steep for a laden truck it is closed to vehicles (D-GRD1). Here: 36 m across a gap of 80 m
	// (45 %) with a district road leaving each end of the gap.
	FScenario Sc = RampGap(TEXT("restore_steep_stretch_closed"), 40.0, 36.0, 0.0);
	AddRoad(Sc, 3, 2, 6.0, Line(FVector2d(-40, 0), FVector2d(-40, -150)));
	AddRoad(Sc, 4, 2, 6.0, Line(FVector2d(40, 0), FVector2d(40, -150)));
	Sc.AllowFail.Append({ TEXT("M08"), TEXT("N27"), TEXT("G06"), TEXT("M04"), TEXT("N45"), TEXT("G01") });   // (the 45 % ground starts at the two pads: the same before the stretch is closed; links_too_steep_closed)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("a stretch joined the two pieces"), R.MeshStats.Restore.Links, 1);
		int32 Made = 0;
		for (const FHtsRoad& Rd : R.Prepared.Roads) Made += Rd.bMade ? 1 : 0;
		const FHtsClosedLink* Steep = R.MeshStats.ClosedLinks.FindByPredicate([](const FHtsClosedLink& L) { return L.Grade > 0.25; });
		C.Expect(Made >= 1 && Steep != nullptr, FString::Printf(TEXT("%s: the stretch taken back is marked as made (%d roads) and closed to vehicles (%d closed, steepest %.0f %%)"), *S.Name, Made, R.MeshStats.ClosedLinks.Num(), Steep ? 100.0 * Steep->Grade : 0.0));
	};
	return Sc;
}

HTS_SCENARIO(restore_link_over_limit_stays_open)
{
	// the ground climbs 48 m across a gap of 80 m: 60 % is more than any road is made with (LinkGrade 50 %), the stretch is not made, the break stays and the detectors see it (N29, N30)
	FScenario Sc = RampGap(TEXT("restore_link_over_limit_stays_open"), 40.0, 48.0, 0.0);
	Sc.ExpectFail = { TEXT("N29"), TEXT("N30") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.Restore.RoadsAdded == 0, FString::Printf(TEXT("%s: nothing was added (%d roads)"), *S.Name, R.MeshStats.Restore.RoadsAdded));
		ExpectAtLeast(C, S, TEXT("the stretch was seen and left out as too steep"), R.MeshStats.Restore.TooSteep, 1);
		C.Expect(!RoadNear(R, 0, 0, 6.0), FString::Printf(TEXT("%s: the gap is left"), *S.Name));
	};
	return Sc;
}
