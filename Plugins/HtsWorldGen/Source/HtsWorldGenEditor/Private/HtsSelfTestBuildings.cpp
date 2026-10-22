#include "HtsSelfTest.h"
#include "HtsBuildings.h"
#include "HtsRoadClasses.h"

/**
 * The buildings stage on small synthetic maps: a village along a straight road (also turned and mirrored), a hairpin with houses on its inside, a junction with a wide surface, a river and a lake, a steep
 * hillside, a cut face of the carve, a market row, the same seed twice, many neighbours, the edges of the data, and the geometry primitives against brute force. Every scenario runs the real road
 * generator first (the buildings stand on the prepared network and the carved ground it makes) and then the placer and its audit; the audit's tests B01 ... B09 must all pass.
 */
using namespace HtsSelfTest;

namespace
{
	struct FTf
	{
		double Cs = 1.0, Sn = 0.0, Sx = 0.0, Sy = 0.0;
		bool bMir = false;
		FTf() {}
		FTf(double Deg, double ShiftX, double ShiftY, bool bMirror) : Cs(FMath::Cos(FMath::DegreesToRadians(Deg))), Sn(FMath::Sin(FMath::DegreesToRadians(Deg))), Sx(ShiftX), Sy(ShiftY), bMir(bMirror) {}
		FVector2d Fwd(double X, double Y) const { if (bMir) X = -X; return FVector2d(Cs * X - Sn * Y + Sx, Sn * X + Cs * Y + Sy); }
		FVector2d Fwd(const FVector2d& P) const { return Fwd(P.X, P.Y); }
		FVector2d Inv(double X, double Y) const { const double Px = X - Sx, Py = Y - Sy; double Qx = Cs * Px + Sn * Py; const double Qy = -Sn * Px + Cs * Py; if (bMir) Qx = -Qx; return FVector2d(Qx, Qy); }
		TArray<FVector2d> Course(const TArray<FVector2d>& In) const { TArray<FVector2d> Out; for (const FVector2d& P : In) Out.Add(Fwd(P)); return Out; }
		FGroundFn Ground(const FGroundFn& G) const { const FTf Self = *this; return [G, Self](double X, double Y) { const FVector2d Q = Self.Inv(X, Y); return G(Q.X, Q.Y); }; }
	};

	TArray<FHtsBuildingKit> TestKits()
	{
		const TArray<FLinearColor> Tints = { FLinearColor(1.0f, 0.9f, 0.7f), FLinearColor(0.8f, 0.9f, 1.0f), FLinearColor(1.0f, 0.8f, 0.8f), FLinearColor(0.85f, 1.0f, 0.85f), FLinearColor(0.95f, 0.9f, 0.6f) };
		auto Make = [&Tints](const TCHAR* Mesh, EHtsBuildingKind Kind, double Hx, double Hy, double MaxRange)
		{
			FHtsBuildingKit K;
			K.Mesh = Mesh; K.Kind = Kind; K.HalfX = Hx; K.HalfY = Hy; K.MaxRangeM = MaxRange; K.Tints = Tints;
			return K;
		};
		TArray<FHtsBuildingKit> Kits;
		Kits.Add(Make(TEXT("TestHouseA"), EHtsBuildingKind::House, 4.2, 5.7, 1.4));
		Kits.Add(Make(TEXT("TestHouseB"), EHtsBuildingKind::House, 4.1, 4.1, 1.3));
		Kits.Add(Make(TEXT("TestHouseC"), EHtsBuildingKind::House, 5.0, 6.0, 1.4));
		Kits.Add(Make(TEXT("TestShopA"), EHtsBuildingKind::Shop, 3.0, 3.0, 1.0));
		Kits.Add(Make(TEXT("TestShopB"), EHtsBuildingKind::Shop, 3.8, 2.7, 1.0));
		FHtsBuildingKit Stall = Make(TEXT("TestStall"), EHtsBuildingKind::Stall, 1.2, 0.6, 0.45);
		Stall.SetbackMinM = 0.1; Stall.SetbackMaxM = 1.0; Stall.MaxOffsetM = 2.5;
		Kits.Add(Stall);
		return Kits;
	}

	FHtsBuildingPlace MakePlace(const TCHAR* Type, const FVector2d& At, int32 OsmBuildings, int32 Population = 0, int32 Importance = 3)
	{
		FHtsBuildingPlace P;
		P.Id = FString::Printf(TEXT("%s_%d_%d"), Type, FMath::RoundToInt(At.X), FMath::RoundToInt(At.Y));
		P.Name = TEXT("Testpur"); P.Type = Type; P.X = At.X; P.Y = At.Y; P.Z = 10.0;
		P.Population = Population; P.OsmBuildings = OsmBuildings; P.Importance = Importance;
		return P;
	}

	FHtsHeightField NaturalOf(const FScenario& S)
	{
		const int32 N = S.Geo.LandscapeVerts;
		TArray<float> Z;
		Z.SetNumUninitialized(static_cast<int64>(N) * N);
		const double Corner = S.Geo.LandscapeCornerM(), Quad = S.Geo.LandscapeQuadM;
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I) Z[static_cast<int64>(J) * N + I] = static_cast<float>(S.Ground(Corner + I * Quad, Corner + J * Quad));
		}
		return FHtsHeightField(S.Geo, MoveTemp(Z));
	}

	struct FBldRun
	{
		FHtsBuildingResult Res;
		TArray<FHtsBuildingKit> Kits;
		bool bOk = false;
		FString Error;
	};

	FBldRun RunBuildings(const FScenario& S, const FHtsGenerateResult& R, const TArray<FHtsBuildingPlace>& Places, const TArray<FHtsBuildingPoi>& Pois, const FHtsBuildingOptions& Opt, const TArray<FHtsBuildingKit>* KitsOverride = nullptr)
	{
		FBldRun Out;
		if (!R.Carved.IsValid()) { Out.Error = TEXT("the result has no carved ground"); return Out; }
		const FHtsHeightField Natural = NaturalOf(S);
		FHtsBuildingInputs In;
		In.Geo = S.Geo; In.Net = &R.Prepared; In.Water = &S.Inputs; In.Ground = R.Carved.Get(); In.Natural = &Natural;
		In.Kits = KitsOverride ? *KitsOverride : TestKits();
		In.Places = Places; In.Pois = Pois;
		Out.Kits = In.Kits;
		Out.bOk = FHtsBuildingPlacer::Place(In, Opt, Out.Res, Out.Error);
		if (Out.bOk) FHtsBuildingAudit::Run(In, Opt, Out.Res);
		return Out;
	}

	/** Every test of the audit has to pass (the ids in Skip are left out). */
	void ExpectClean(FChecks& C, const FScenario& S, const FBldRun& B, std::initializer_list<const TCHAR*> Skip = {})
	{
		C.Expect(B.bOk, FString::Printf(TEXT("%s: the placer finishes"), *S.Name), B.Error);
		if (!B.bOk) return;
		for (const FHtsTestResult& T : B.Res.Acceptance.Tests)
		{
			bool bSkip = false;
			for (const TCHAR* Id : Skip) { if (T.Id == Id) bSkip = true; }
			if (bSkip) continue;
			C.Expect(T.bPass, FString::Printf(TEXT("%s: %s %s"), *S.Name, *T.Id, *T.Name), FString::Printf(TEXT("%.0f offenders, e.g. %s"), T.Value, *T.Examples));
		}
	}

	/** The side of the road a building stands on in the frame of the scenario before it was turned: +1 south of y = 0, -1 north. */
	int32 SideOf(const FTf& T, const FHtsBuildingInstance& I) { return T.Inv(I.X, I.Y).Y > 0.0 ? 1 : -1; }

	FScenario MakeStraight(const TCHAR* Name, const FTf& T)
	{
		FScenario Sc(Name);
		Sc.Ground = T.Ground(Flat(100.0));
		AddRoad(Sc, 1, 3, 5.6, T.Course(Line(FVector2d(-170, 0), FVector2d(170, 0))));
		Sc.bTransforms = false;                       // the family has its own turned and mirrored members
		Sc.Expect = [T](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
		{
			const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), T.Fwd(0, 0), 40, 5000) }, {}, FHtsBuildingOptions());
			ExpectClean(C, S, B);
			ExpectAtLeast(C, S, TEXT("buildings are set down along the road"), B.Res.Instances.Num(), 12);
			int32 Left = 0, Right = 0;
			for (const FHtsBuildingInstance& I : B.Res.Instances) { (SideOf(T, I) > 0 ? Right : Left)++; }
			ExpectAtLeast(C, S, TEXT("buildings stand on both sides of the road"), FMath::Min(Left, Right), 3);
		};
		return Sc;
	}
}

HTS_SCENARIO(bld_straight) { return MakeStraight(TEXT("bld_straight"), FTf()); }
HTS_SCENARIO(bld_straight_turned) { return MakeStraight(TEXT("bld_straight_turned"), FTf(37.0, 40.0, -30.0, false)); }
HTS_SCENARIO(bld_straight_mirrored) { return MakeStraight(TEXT("bld_straight_mirrored"), FTf(90.0, -25.0, 35.0, true)); }

HTS_SCENARIO(bld_hairpin_inside)
{
	// a U-turn of 16 m radius: the ground between the two legs is 32 m wide, the houses on the inside must stay clear of both legs and of each other
	FScenario Sc(TEXT("bld_hairpin_inside"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, 5.6, Join(Join(Line(FVector2d(-130, -16), FVector2d(0, -16)), Arc(FVector2d(0, 0), 16.0, -90.0, 90.0)), Line(FVector2d(0, 16), FVector2d(-130, 16))));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(-30, 0), 40, 5000) }, {}, FHtsBuildingOptions());
		ExpectClean(C, S, B);
		ExpectAtLeast(C, S, TEXT("buildings are set down"), B.Res.Instances.Num(), 8);
	};
	return Sc;
}

HTS_SCENARIO(bld_wide_junction)
{
	// two highways cross: the junction surface is far wider than the roads; buildings may not stand on it (the old village builder put 770 houses on junction surfaces)
	FScenario Sc(TEXT("bld_wide_junction"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 0, 7.2, Line(FVector2d(-160, 0), FVector2d(160, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, -160), FVector2d(0, 160)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(40, 0), FVector2d(110, 70)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the roads form a junction"), R.Prepared.Junctions.Num(), 1);
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("town"), FVector2d(0, 0), 600, 30000, 2) }, {}, FHtsBuildingOptions());
		ExpectClean(C, S, B);
		ExpectAtLeast(C, S, TEXT("buildings are set down"), B.Res.Instances.Num(), 30);
	};
	return Sc;
}

HTS_SCENARIO(bld_river_and_lake)
{
	FScenario Sc(TEXT("bld_river_and_lake"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 3.0, 8.0);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(20, 25), FVector2d(170, 25)));                    // east of the stream: the road does not cross it
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test stream"); Rv.Width = 10.0;
	Rv.Pts = { FVector3d(0, -250, 97.0), FVector3d(0, 250, 97.0) };
	Sc.Inputs.Rivers.Add(Rv);
	FHtsCarveLake Lk;
	Lk.Name = TEXT("test pond"); Lk.Z = 100.0; Lk.Depth = 2.0;
	Lk.Pts = { FVector2d(40, 40), FVector2d(95, 40), FVector2d(95, 80), FVector2d(40, 80) };
	Sc.Inputs.Lakes.Add(Lk);
	Sc.AllowFail = { TEXT("N10"), TEXT("G01"), TEXT("L01") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(95, 25), 60, 8000) }, {}, FHtsBuildingOptions());
		ExpectClean(C, S, B);
		ExpectAtLeast(C, S, TEXT("buildings are set down"), B.Res.Instances.Num(), 6);
	};
	return Sc;
}

HTS_SCENARIO(bld_steep_hillside)
{
	// a 35 % slope across the road: the carve cuts into it; houses may stand only where the ground under them is level enough and was not changed by the carve
	FScenario Sc(TEXT("bld_steep_hillside"));
	Sc.Ground = Slope(100.0, 0.0, 0.35);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.AllowFail = { TEXT("G01"), TEXT("N10"), TEXT("G02") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(0, 0), 40, 5000) }, {}, FHtsBuildingOptions());
		ExpectClean(C, S, B);
	};
	return Sc;
}

HTS_SCENARIO(bld_terraced_slope)
{
	// a 25 % slope across the road: houses stand on flattened shelves (terraces) cut into the slope; the audit checks that the shelves are flat, keep clear of the road with their banks and change the ground only where they are
	FScenario Sc(TEXT("bld_terraced_slope"));
	Sc.Ground = Slope(100.0, 0.0, 0.25);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.AllowFail = { TEXT("G01"), TEXT("N10"), TEXT("G02") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsBuildingOptions O;
		O.Density = 1.5;
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("town"), FVector2d(0, 0), 600, 30000, 2) }, {}, O);
		ExpectClean(C, S, B);
		ExpectAtLeast(C, S, TEXT("buildings are set down on the slope"), B.Res.Instances.Num(), 8);
		ExpectAtLeast(C, S, TEXT("most of them needed a terrace"), B.Res.Stats.Terraced, 6);
		C.Expect(B.Res.FinalGround.IsValid(), FString::Printf(TEXT("%s: the ground with the shelves is in the result"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(bld_hill_town_rows_walls)
{
	// a 30 % slope across the road, a town on it: the hill rules set houses behind the road row on their own shelves and build stone retaining walls where a shelf cuts or fills by more than a metre; the walls are simplified along straight runs and
	// can be switched off (no rows, no walls)
	FScenario Sc(TEXT("bld_hill_town_rows_walls"));
	Sc.Ground = Slope(100.0, 0.0, 0.30);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.AllowFail = { TEXT("G01"), TEXT("N10"), TEXT("G02") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsBuildingOptions O;
		O.Density = 1.5;
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("town"), FVector2d(0, 0), 600, 30000, 2) }, {}, O);
		ExpectClean(C, S, B);
		ExpectAtLeast(C, S, TEXT("buildings are set down on the hill"), B.Res.Instances.Num(), 12);
		ExpectAtLeast(C, S, TEXT("houses stand in rows behind the road row"), B.Res.Stats.Rows, 1);
		ExpectAtLeast(C, S, TEXT("the shelves got retaining walls"), B.Res.Stats.WallRuns, 2);
		C.Expect(B.Res.Walls.IsValid() && B.Res.Walls->TriangleCount() > 0, FString::Printf(TEXT("%s: the walls are in the result"), *S.Name));
		if (B.Res.Walls.IsValid() && B.Res.Stats.WallM > 1.0)
		{
			const double PerM = static_cast<double>(B.Res.Walls->TriangleCount()) / B.Res.Stats.WallM;
			C.Expect(PerM < 2.0, FString::Printf(TEXT("%s: straight runs of wall are simplified (triangles per metre of wall)"), *S.Name), FString::Printf(TEXT("%.2f per m (a point every 2 m without the simplification gives 3)"), PerM));
		}
		FHtsBuildingOptions Off = O;
		Off.bRows = false; Off.bWalls = false;
		const FBldRun B2 = RunBuildings(S, R, { MakePlace(TEXT("town"), FVector2d(0, 0), 600, 30000, 2) }, {}, Off);
		ExpectClean(C, S, B2);
		C.Expect(B2.Res.Stats.Rows == 0 && !B2.Res.Walls.IsValid(), FString::Printf(TEXT("%s: with rows and walls switched off there are none"), *S.Name), FString::Printf(TEXT("rows %d"), B2.Res.Stats.Rows));
	};
	return Sc;
}

HTS_SCENARIO(bld_cut_face)
{
	// a hill beside the road: the carve makes a cut face at its foot; buildings stand on the flat top or the plain, never on the face
	FScenario Sc(TEXT("bld_cut_face"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 35.0, 14.0, 45.0);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.AllowFail = { TEXT("G01"), TEXT("N10"), TEXT("G02") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(0, 0), 40, 5000) }, {}, FHtsBuildingOptions());
		ExpectClean(C, S, B);
		ExpectAtLeast(C, S, TEXT("buildings are set down"), B.Res.Instances.Num(), 4);
	};
	return Sc;
}

HTS_SCENARIO(bld_market_row)
{
	FScenario Sc(TEXT("bld_market_row"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsBuildingPoi Poi;
		Poi.Kind = TEXT("marketplace"); Poi.Name = TEXT("Test bazaar"); Poi.X = 30.0; Poi.Y = 0.0;
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("town"), FVector2d(0, 0), 600, 30000, 2) }, { Poi }, FHtsBuildingOptions());
		ExpectClean(C, S, B);
		int32 Near = 0, Shops = 0;
		for (const FHtsBuildingInstance& I : B.Res.Instances)
		{
			if (FVector2d::Distance(FVector2d(I.X, I.Y), FVector2d(30, 0)) > 30.0) continue;
			++Near;
			if (B.Kits[I.Kit].Kind != EHtsBuildingKind::House) ++Shops;
		}
		ExpectAtLeast(C, S, TEXT("the market has buildings"), Near, 6);
		ExpectAtLeast(C, S, TEXT("most buildings of the market are shops and stalls"), Near > 0 ? 100.0 * Shops / Near : 0.0, 60.0);
		int32 Filler = 0;
		for (const FHtsBuildingInstance& I : B.Res.Instances) { if (FVector2d::Distance(FVector2d(I.X, I.Y), FVector2d(30, 0)) <= 30.0 && I.Tier == 1) ++Filler; }
		ExpectAtMost(C, S, TEXT("nothing of the market is filler (tier 1): it is core or stalls"), Filler, 0);
	};
	return Sc;
}

HTS_SCENARIO(bld_same_seed_same_village)
{
	FScenario Sc(TEXT("bld_same_seed_same_village"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const TArray<FHtsBuildingPlace> Pl = { MakePlace(TEXT("village"), FVector2d(0, 0), 40, 5000) };
		FHtsBuildingOptions O1;
		O1.Seed = 11;
		const FBldRun A = RunBuildings(S, R, Pl, {}, O1);
		const FBldRun A2 = RunBuildings(S, R, Pl, {}, O1);
		FHtsBuildingOptions O2;
		O2.Seed = 12;
		const FBldRun D = RunBuildings(S, R, Pl, {}, O2);
		bool bSame = A.bOk && A2.bOk && A.Res.Instances.Num() == A2.Res.Instances.Num();
		for (int32 I = 0; bSame && I < A.Res.Instances.Num(); ++I)
		{
			bSame = A.Res.Instances[I].Kit == A2.Res.Instances[I].Kit && FMath::IsNearlyEqual(A.Res.Instances[I].X, A2.Res.Instances[I].X, 1e-9) && FMath::IsNearlyEqual(A.Res.Instances[I].Y, A2.Res.Instances[I].Y, 1e-9)
				&& A.Res.Instances[I].Tint.Equals(A2.Res.Instances[I].Tint, 1e-6f);
		}
		C.Expect(bSame, FString::Printf(TEXT("%s: the same seed gives the same buildings"), *S.Name));
		bool bDiff = D.bOk && (D.Res.Instances.Num() != A.Res.Instances.Num());
		for (int32 I = 0; !bDiff && D.bOk && I < FMath::Min(D.Res.Instances.Num(), A.Res.Instances.Num()); ++I) bDiff = !FMath::IsNearlyEqual(D.Res.Instances[I].X, A.Res.Instances[I].X, 1e-6);
		C.Expect(bDiff, FString::Printf(TEXT("%s: another seed gives another village"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(bld_street_of_neighbours)
{
	// a long street of 60 buildings: no run of look-alikes, many different colours
	FScenario Sc(TEXT("bld_street_of_neighbours"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsBuildingOptions O;
		O.Density = 1.5;
		const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("town"), FVector2d(0, 0), 600, 30000, 2) }, {}, O);
		ExpectClean(C, S, B);
		TSet<FString> Looks;
		for (const FHtsBuildingInstance& I : B.Res.Instances) Looks.Add(FString::Printf(TEXT("%d_%.2f_%.2f_%.2f"), I.Kit, I.Tint.R, I.Tint.G, I.Tint.B));
		ExpectAtLeast(C, S, TEXT("many different looks (kit and colour)"), Looks.Num(), 12);
	};
	return Sc;
}

HTS_SCENARIO(bld_edges_of_the_data)
{
	FScenario Sc(TEXT("bld_edges_of_the_data"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-170, 0), FVector2d(170, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(-170, 340), FVector2d(170, 340)));                 // a road near the border of the scenario's landscape
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		{
			const FBldRun B = RunBuildings(S, R, {}, {}, FHtsBuildingOptions());
			C.Expect(B.bOk && B.Res.Instances.Num() == 0, FString::Printf(TEXT("%s: no places, no buildings, no crash"), *S.Name), B.Error);
		}
		{
			const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(0, 170), 40, 5000, 2) }, {}, FHtsBuildingOptions());
			C.Expect(B.bOk && B.Res.Instances.Num() == 0, FString::Printf(TEXT("%s: a place with no road in reach gets no buildings"), *S.Name), B.Error);
			C.Expect(B.bOk && B.Res.Quality.Defects.Num() >= 1, FString::Printf(TEXT("%s: ... and the register says why"), *S.Name));
		}
		{
			TArray<FHtsBuildingKit> NoWeight = TestKits();
			for (FHtsBuildingKit& K : NoWeight) { K.WeightHill = 0.0; K.WeightPlain = 0.0; }
			const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(0, 0), 40, 5000) }, {}, FHtsBuildingOptions(), &NoWeight);
			C.Expect(B.bOk && B.Res.Instances.Num() == 0, FString::Printf(TEXT("%s: kits without any weight give no buildings and no crash"), *S.Name), B.Error);
		}
		{
			const FBldRun B = RunBuildings(S, R, { MakePlace(TEXT("village"), FVector2d(0, 340), 60, 8000) }, {}, FHtsBuildingOptions());
			ExpectClean(C, S, B);
			double Worst = 0.0;
			for (const FHtsBuildingInstance& I : B.Res.Instances) Worst = FMath::Max(Worst, FMath::Max(FMath::Abs(I.X), FMath::Abs(I.Y)));
			ExpectAtMost(C, S, TEXT("nothing stands beyond the edge of the landscape"), Worst, S.Geo.LandscapeExtentM() * 0.5);
		}
	};
	return Sc;
}

HTS_SCENARIO(bld_geometry_against_brute_force)
{
	// the rectangle / segment distance and the rectangle gap against dense sampling: a formula that is wrong at some angle shows here, not in a village
	FScenario Sc(TEXT("bld_geometry_against_brute_force"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-100, 0), FVector2d(100, 0)));
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult&)
	{
		FRandomStream Rnd(4242);
		double WorstSeg = 0.0, WorstGap = 0.0;
		int32 Overlaps = 0, Separated = 0, Bad = 0;
		for (int32 N = 0; N < 600; ++N)
		{
			const double Ang = Rnd.FRandRange(-3.14f, 3.14f), Hu = Rnd.FRandRange(1.0f, 6.0f), Hv = Rnd.FRandRange(1.0f, 6.0f);
			const double Ax = Rnd.FRandRange(-14.f, 14.f), Ay = Rnd.FRandRange(-14.f, 14.f), Bx = Ax + Rnd.FRandRange(-12.f, 12.f), By = Ay + Rnd.FRandRange(-12.f, 12.f);
			const double D = FHtsBuildingAudit::SegmentRectDistance(0, 0, Ang, Hu, Hv, Ax, Ay, Bx, By);
			// brute force: points of the segment against the rectangle in its own frame
			const double Ca = FMath::Cos(Ang), Sa = FMath::Sin(Ang);
			double Best = 1e18;
			for (int32 K = 0; K <= 2000; ++K)
			{
				const double T = K / 2000.0;
				const double Px = Ax + (Bx - Ax) * T, Py = Ay + (By - Ay) * T;
				const double U = Px * Ca + Py * Sa, V = -Px * Sa + Py * Ca;
				Best = FMath::Min(Best, FMath::Sqrt(FMath::Square(FMath::Max(FMath::Abs(U) - Hu, 0.0)) + FMath::Square(FMath::Max(FMath::Abs(V) - Hv, 0.0))));
			}
			WorstSeg = FMath::Max(WorstSeg, FMath::Abs(D - Best));
			// two rectangles
			const double Bang = Rnd.FRandRange(-3.14f, 3.14f), Bhu = Rnd.FRandRange(1.0f, 6.0f), Bhv = Rnd.FRandRange(1.0f, 6.0f);
			const double Cx2 = Rnd.FRandRange(-12.f, 12.f), Cy2 = Rnd.FRandRange(-12.f, 12.f);
			const double Gap = FHtsBuildingAudit::RectGap(0, 0, Ang, Hu, Hv, Cx2, Cy2, Bang, Bhu, Bhv);
			// dense points of the first rectangle against the second
			double MinD = 1e18;
			bool bInside = false;
			const double Cb = FMath::Cos(Bang), Sb = FMath::Sin(Bang);
			for (int32 Iu = -20; Iu <= 20; ++Iu)
			{
				for (int32 Iv = -20; Iv <= 20; ++Iv)
				{
					const double U0 = Hu * Iu / 20.0, V0 = Hv * Iv / 20.0;
					const double Px = U0 * Ca - V0 * Sa - Cx2, Py = U0 * Sa + V0 * Ca - Cy2;
					const double U = Px * Cb + Py * Sb, V = -Px * Sb + Py * Cb;
					const double Dd = FMath::Sqrt(FMath::Square(FMath::Max(FMath::Abs(U) - Bhu, 0.0)) + FMath::Square(FMath::Max(FMath::Abs(V) - Bhv, 0.0)));
					MinD = FMath::Min(MinD, Dd);
					if (Dd <= 0.0) bInside = true;
				}
			}
			if (Gap > 0.3) { ++Separated; if (bInside || MinD < Gap - 0.35) { ++Bad; WorstGap = FMath::Max(WorstGap, Gap - MinD); } }
			if (Gap < -0.6) { ++Overlaps; if (!bInside) { ++Bad; } }
		}
		ExpectAtMost(C, S, TEXT("segment to rectangle distance agrees with sampling (m)"), WorstSeg, 0.02);
		ExpectAtMost(C, S, TEXT("rectangle gap agrees with sampling (pairs that disagree)"), Bad, 0);
		ExpectAtLeast(C, S, TEXT("the random pairs cover overlapping and separated rectangles"), FMath::Min(Overlaps, Separated), 40);
	};
	return Sc;
}
