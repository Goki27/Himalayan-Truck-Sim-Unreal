// the self test of the router, included at the end of HtsRouteRoads.cpp (the expected values come from Tools/kumaon/route_roads.py, see HtsRouteSelfTestData.inl)
namespace HtsRouteSelfTestImpl
{
#include "HtsRouteSelfTestData.inl"

	TArray<FVector3d> Points3(const double* A, int32 Count)
	{
		TArray<FVector3d> P;
		for (int32 i = 0; i < Count; ++i) P.Add(FVector3d(A[3 * i], A[3 * i + 1], A[3 * i + 2]));
		return P;
	}

	void CheckPath(FString& Report, int32& Checks, int32& Failures, const FTerrain& Terr, const TArray<FVector3d>& Pts, int32 Cls, int32 Rid, const FOccupancy* Own, const double* Expect, int32 ExpectCount, const TCHAR* Name)
	{
		TArray<FVector2d> Q;
		HtsRouteImpl::EWhy Why = HtsRouteImpl::WhyNoPath;
		++Checks;
		if (!HtsRouteImpl::RoutePath(Terr, Pts, Cls, Rid, Own, Q, Why)) { ++Failures; Report += FString::Printf(TEXT("FAIL %s: no path (%d)\n"), Name, static_cast<int32>(Why)); return; }
		++Checks;
		if (Q.Num() != ExpectCount) { ++Failures; Report += FString::Printf(TEXT("FAIL %s: %d points, expected %d\n"), Name, Q.Num(), ExpectCount); return; }
		double Max = 0.0;
		for (int32 i = 0; i < Q.Num(); ++i) Max = FMath::Max(Max, FMath::Max(std::fabs(Q[i].X - Expect[2 * i]), std::fabs(Q[i].Y - Expect[2 * i + 1])));
		++Checks;
		if (Max > 1.0e-9) { ++Failures; Report += FString::Printf(TEXT("FAIL %s: largest difference %.3g\n"), Name, Max); }
	}
}

bool HtsRoute::RunSelfTest(FString& OutReport)
{
	using namespace HtsRouteSelfTestImpl;
	FString Report;
	int32 Checks = 0, Failures = 0;
	auto MakeTerrain = [](const double* Z) { TArray<float> D; for (int32 i = 0; i < 129 * 129; ++i) D.Add(static_cast<float>(Z[i])); FTerrain T; T.SetData(MoveTemp(D), 129, -128.0, 2.0); return T; };
	const FTerrain T1 = MakeTerrain(kRouteZ1);
	const FTerrain T2 = MakeTerrain(kRouteZ2);
	const TArray<FVector3d> P1 = Points3(kRoutePts1, UE_ARRAY_COUNT(kRoutePts1) / 3);
	const TArray<FVector3d> P2 = Points3(kRoutePts2, UE_ARRAY_COUNT(kRoutePts2) / 3);
	CheckPath(Report, Checks, Failures, T1, P1, 4, 3, nullptr, kRouteQ1, kRouteN1, TEXT("path round a ridge"));
	{
		FOccupancy Occ(-8128.0, 16256.0);
		TArray<FVector2d> Wall;
		for (int32 y = -40; y < 26; y += 2) Wall.Add(FVector2d(0.0, y));
		Occ.Paint(Wall, 3.0, 7);
		CheckPath(Report, Checks, Failures, T1, P1, 4, 3, &Occ, kRouteQ2, kRouteN2, TEXT("path with another road in the corridor"));
	}
	CheckPath(Report, Checks, Failures, T2, P2, 1, 5, nullptr, kRouteQ3, kRouteN3, TEXT("switchbacks on a steep slope, class 1"));
	CheckPath(Report, Checks, Failures, T2, P2, 5, 5, nullptr, kRouteQ4, kRouteN4, TEXT("switchbacks on a steep slope, class 5"));
	// the tightest bend and the decision to route
	const TArray<FVector3d> Hair = Points3(kRadHair, UE_ARRAY_COUNT(kRadHair) / 3);
	const TArray<FVector3d> Tight = Points3(kRadTight, UE_ARRAY_COUNT(kRadTight) / 3);
	Checks += 2;
	if (std::fabs(HtsRoute::MinRadius(Hair) - kRadHairExpect) > 1.0e-9) { ++Failures; Report += TEXT("FAIL min_radius of a bend of 30 m\n"); }
	if (std::fabs(HtsRoute::MinRadius(Tight) - kRadTightExpect) > 1.0e-9) { ++Failures; Report += TEXT("FAIL min_radius of a tight bend\n"); }
	auto Road = [](const TArray<FVector3d>& Pts, int32 Cls, double Cut, double Fill, bool bSw) { FHtsBuiltRoad R; R.Pts = Pts; R.Cls = Cls; R.MaxCut = Cut; R.MaxFill = Fill; R.bNeedsSwitchbacks = bSw; return R; };
	TArray<FHtsBuiltRoad> Cases;
	Cases.Add(Road(Hair, 4, 0.0, 0.0, false));
	Cases.Add(Road(Tight, 4, 0.0, 0.0, false));
	Cases.Add(Road(Hair, 3, 9.0, 0.0, false));
	Cases.Add(Road(Hair, 3, 0.0, 8.5, false));
	Cases.Add(Road(Hair, 2, 0.0, 0.0, true));
	{ TArray<FVector3d> Short; for (int32 i = 0; i < 8; ++i) Short.Add(Hair[i]); Cases.Add(Road(Short, 4, 20.0, 0.0, false)); }
	for (int32 i = 0; i < Cases.Num(); ++i)
	{
		const bool bNeed = HtsRoute::NeedsRoute(Cases[i]);
		Checks += 2;
		if (bNeed != (kNeedsExpect[2 * i] > 0.5)) { ++Failures; Report += FString::Printf(TEXT("FAIL needs_route of case %d\n"), i); }
		if (Cases[i].bTight != (kNeedsExpect[2 * i + 1] > 0.5)) { ++Failures; Report += FString::Printf(TEXT("FAIL tight flag of case %d\n"), i); }
	}
	OutReport = Report + FString::Printf(TEXT("%d checks, %d failed"), Checks, Failures);
	return Failures == 0;
}
