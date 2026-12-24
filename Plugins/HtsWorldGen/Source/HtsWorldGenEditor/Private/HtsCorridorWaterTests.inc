// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests): the corridor's water (HtsCorridorWater.h) on a synthetic valley and hand-made OSM.

/** A square of 201 x 201 vertices, 5 m apart, centred on grid (0, 0), heights from H(x, y) (grid metres, y north). */
HtsCorridor::FTerrain CwTerrain(TFunctionRef<double(double, double)> H)
{
	HtsCorridor::FTerrain T;
	T.Verts = 201; T.QuadM = 5.0; T.X0 = -500.0; T.Y0 = 500.0; T.ActorZM = 1000.0; T.ZScale = 100.0;
	T.R16.SetNumUninitialized(201 * 201);
	T.ZMin = 1e300; T.ZMax = -1e300;
	for (int32 r = 0; r < 201; ++r) for (int32 c = 0; c < 201; ++c)
	{
		const double Z = H(T.X0 + c * T.QuadM, T.Y0 - r * T.QuadM);
		T.R16[r * 201 + c] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.0 + (Z - T.ActorZM) * 12800.0 / T.ZScale), 0, 65535));
		T.ZMin = FMath::Min(T.ZMin, Z); T.ZMax = FMath::Max(T.ZMax, Z);
	}
	return T;
}

void CorridorWater(FChecks& C, const FString& Work)
{
	using namespace HtsCorridorWater;
	using TP = TPair<FString, FString>;
	HtsGeodesy::FTransverseMercator G; G.Lat0Deg = 29.6; G.Lon0Deg = 79.5; G.K0 = 1.0;
	FHtsCorridorOsm O;
	int64 NextNode = 1;
	auto Line = [&](int64 WayId, TArray<FVector2d> Pts, std::initializer_list<TP> Tags)
	{
		FHtsOsmWayRec& W = O.Ways.AddDefaulted_GetRef(); W.Id = WayId;
		for (const TP& T : Tags) { W.Tags.Keys.Add(T.Key); W.Tags.Values.Add(T.Value); }
		for (const FVector2d& P : Pts)
		{
			const FVector2d LL = G.Inverse(P.X, P.Y);
			FHtsOsmNodeRec& N = O.Nodes.AddDefaulted_GetRef(); N.Id = NextNode++; N.Lat = LL.X; N.Lon = LL.Y;
			W.Refs.Add(N.Id);
		}
	};
	auto Ring = [&](int64 WayId, TArray<FVector2d> Pts, std::initializer_list<TP> Tags) { const FVector2d First = Pts[0]; Pts.Add(First); Line(WayId, Pts, Tags); O.Ways.Last().Refs.Last() = O.Ways.Last().Refs[0]; O.Nodes.Pop(); --NextNode; };
	auto Sorted = [&]() { Algo::SortBy(O.Nodes, [](const FHtsOsmNodeRec& N) { return N.Id; }); Algo::SortBy(O.Ways, [](const FHtsOsmWayRec& W) { return W.Id; }); };
	auto Find = [](const FResult& R, int64 Way) { return R.Rivers.FindByPredicate([Way](const FRiver& X) { return X.Way == Way; }); };

	// K16 the small rules
	double Wd = 0, Dp = 0;
	C.Check(ParseWidthM(TEXT("10")) == 10.0 && ParseWidthM(TEXT("2.5 m")) == 2.5 && ParseWidthM(TEXT(" 3 ")) == 3.0, TEXT("K16 width tags: 10, 2.5 m, padded"));
	C.Check(ParseWidthM(TEXT("abc")) < 0 && ParseWidthM(TEXT("-3")) < 0 && ParseWidthM(TEXT("0")) < 0 && ParseWidthM(TEXT("1e9")) < 0 && ParseWidthM(TEXT("")) < 0 && ParseWidthM(TEXT("nan")) < 0, TEXT("K16 break: text, negative, zero, huge, empty, nan are no width"));
	C.Check(ClassOf(TEXT("river"), Wd, Dp) && Wd > 0 && Dp > 0 && ClassOf(TEXT("stream"), Wd, Dp) && Wd > 0 && Wd < 10, TEXT("K16 river and stream have class values"));
	C.Check(!ClassOf(TEXT("dam"), Wd, Dp) && !ClassOf(TEXT("waterfall"), Wd, Dp) && !ClassOf(TEXT("weir"), Wd, Dp), TEXT("K16 dam, waterfall, weir carry no course"));
	{
		TArray<double> S;
		Surface({ 10, 9, 9.5, 8, 8.2, 7 }, S);
		bool bFit = S.Num() == 6; const double Want[] = { 10, 9.25, 9.25, 8.1, 8.1, 7 };
		for (int32 i = 0; bFit && i < 6; ++i) bFit = FMath::Abs(S[i] - Want[i]) < 1e-9;
		C.Check(bFit, TEXT("K16 surface = the monotone least-squares fit of the floors (pool adjacent violators): a bump is pooled, not followed"));
		Surface({ 10, 9, 2, 8, 7, 6 }, S);
		C.Check(S.Num() == 6 && FMath::Abs(S[2] - 5.75) < 1e-9 && S[5] == S[2] && S[1] == 9, TEXT("K16 a DEM pit 6 m deep is pooled with what follows (5.75), not held for the rest of the course (a running minimum would keep 2)"));
		Surface({}, S); C.Check(S.IsEmpty(), TEXT("K16 break: no floor, no surface"));
	}

	// the valley: floor along x = 0 falling 0.02 m per m to the south, sides rising 0.2 m per m
	auto Valley = [](double X, double Y) { return 1000.0 + 0.2 * FMath::Abs(X) + 0.02 * Y; };
	const HtsCorridor::FTerrain T = CwTerrain(Valley);
	C.Check(FMath::Abs(GroundAt(T, 12.5, -33.0) - Valley(12.5, -33.0)) < 0.05 && FMath::IsNaN(GroundAt(T, 600.0, 0.0)), TEXT("K16 ground at a point: bilinear, NaN outside the square"));
	Line(1, { FVector2d(4, 400), FVector2d(4, 0), FVector2d(4, -400) }, { TP(TEXT("waterway"), TEXT("stream")), TP(TEXT("name"), TEXT("Gadhera")) });   // 4 m off the floor, mapped downstream
	Line(2, { FVector2d(-250, -400), FVector2d(-250, 400) }, { TP(TEXT("waterway"), TEXT("stream")) });                                                // mapped uphill: 16 m rise
	Line(3, { FVector2d(0, 300), FVector2d(0, 290) }, { TP(TEXT("waterway"), TEXT("stream")) });                                                       // 10 m: too short
	Line(4, { FVector2d(-100, 100), FVector2d(-100, -100) }, { TP(TEXT("waterway"), TEXT("river")), TP(TEXT("width"), TEXT("12")) });
	Line(5, { FVector2d(150, 100), FVector2d(150, -100) }, { TP(TEXT("waterway"), TEXT("river")) });
	Ring(6, { FVector2d(140, 100), FVector2d(160, 100), FVector2d(160, -100), FVector2d(140, -100) }, { TP(TEXT("natural"), TEXT("water")), TP(TEXT("water"), TEXT("river")) });   // 20 m river area
	Ring(7, { FVector2d(-300, -300), FVector2d(-260, -300), FVector2d(-260, -260), FVector2d(-300, -260) }, { TP(TEXT("natural"), TEXT("water")), TP(TEXT("name"), TEXT("Naula Tal")) });
	Line(8, { FVector2d(300, 200), FVector2d(300, 0) }, { TP(TEXT("waterway"), TEXT("stream")), TP(TEXT("intermittent"), TEXT("yes")) });
	Line(9, { FVector2d(-400, 200), FVector2d(-400, 0) }, { TP(TEXT("waterway"), TEXT("dam")) });
	Line(11, { FVector2d(900, 0), FVector2d(350, 0) }, { TP(TEXT("waterway"), TEXT("stream")) });                                                      // enters the square 150 m before its end, down the valley side
	Line(12, { FVector2d(200, 300), FVector2d(200, 100) }, { TP(TEXT("highway"), TEXT("tertiary")) });                                                 // a road: not water
	Line(13, { FVector2d(30, -300), FVector2d(30, -450) }, { TP(TEXT("waterway"), TEXT("stream")) });                                                // 30 m off the floor: moves SnapM (20 m), no more
	Sorted();
	FSpec S; FResult R; FString Err;
	C.Check(Build(O, G, T, S, R, Err), FString::Printf(TEXT("W0 water build runs (%s)"), *Err));
	const FRiver* A = Find(R, 1);
	C.Check(A && A->Pts.Num() >= 80, TEXT("W0 a stream is densified at the step (800 m / 10 m)"));
	if (A)
	{
		bool bFloor = true, bDown = true, bUnder = true;
		for (int32 i = 0; i < A->Pts.Num(); ++i)
		{
			bFloor &= FMath::Abs(A->FloorZ[i] - Valley(0, A->Pts[i].Y)) < 0.1;                    // the section finds the floor 4 m to the west
			bUnder &= A->Pts[i].Z <= A->FloorZ[i] + 1e-9;
			if (i) bDown &= A->Pts[i].Z <= A->Pts[i - 1].Z + 1e-9;
		}
		C.Check(bFloor, TEXT("W0 the section finds the valley floor 4 m beside the mapped line (search = width / 2 + 6 m)"));
		C.Check(bUnder && bDown, TEXT("W0 the surface never rises downstream and never lies over its floor"));
		C.Check(A->Pts[0].Y > A->Pts.Last().Y && !A->bReversed, TEXT("W0 mapped downstream: kept"));
		bool bOn = true; for (int32 i = 1; i + 1 < A->Pts.Num(); ++i) bOn &= FMath::Abs(A->Pts[i].X) < 0.6;
		C.Check(bOn, TEXT("W0 the course moves onto the valley floor 4 m beside the mapped line (OSM and SRTM position errors, at most SnapM)"));
		C.Check(A->From.Num() == A->Pts.Num() && A->From[0] == EWidthFrom::Class && A->Name == TEXT("Gadhera") && A->Kind == TEXT("stream"), TEXT("W0 an untagged stream: class width, name and kind"));
	}
	const FRiver* B = Find(R, 2);
	C.Check(B && B->bReversed && B->Pts[0].Y > B->Pts.Last().Y && R.Reversed == 1, TEXT("W0 a way mapped uphill (16 m against the DEM) is reversed and counted"));
	C.Check(!Find(R, 3) && R.SkippedShort >= 1, TEXT("W0 a 10 m piece is skipped and counted"));
	if (const FRiver* Far13 = Find(R, 13)) { bool bTen = true; for (int32 i = 1; i + 1 < Far13->Pts.Num(); ++i) bTen &= FMath::Abs(Far13->Pts[i].X - 10.0) < 0.6; C.Check(bTen, TEXT("W0 break: a stream 30 m off the floor moves SnapM (to x 10), never further")); }
	else C.Check(false, TEXT("W0 break: the stream 30 m off the floor is built"));
	const FRiver* Ri = Find(R, 4);
	C.Check(Ri && FMath::Abs(Ri->Pts[Ri->Pts.Num() / 2].X + 100.0) < 1e-6, TEXT("W0 a river stays where it is mapped (only small hand-traced courses move onto the DEM bottom)"));
	C.Check(Ri && Ri->Width[0] == 12.0 && Ri->From[0] == EWidthFrom::Tag, TEXT("W0 the width tag is used, labelled Tag"));
	const FRiver* Ar = Find(R, 5);
	C.Check(Ar && Ar->From[Ar->From.Num() / 2] == EWidthFrom::Area && FMath::Abs(Ar->Width[Ar->Width.Num() / 2] - 20.0) < 0.5, FString::Printf(TEXT("W0 a river inside a mapped river area takes the area's width across it (20 m, got %.2f)"), Ar ? Ar->Width[Ar->Width.Num() / 2] : -1.0));
	C.Check(R.Lakes.Num() == 1 && R.Lakes[0].Id == 7 && R.Lakes[0].Name == TEXT("Naula Tal"), TEXT("W0 one lake: the closed water area (the river area is not a lake)"));
	if (R.Lakes.Num() == 1)
	{
		double MinShore = 1e300;
		for (const FVector2d& P : R.Lakes[0].Ring) MinShore = FMath::Min(MinShore, GroundAt(T, P.X, P.Y));
		C.Check(R.Lakes[0].Ring.Num() == 4 && FMath::Abs(R.Lakes[0].Z - MinShore) < 0.05 && R.Lakes[0].DepthM > 0.0, TEXT("W0 the lake level is its lowest shore ground (it cannot spill), open ring"));
	}
	const FRiver* Sn = Find(R, 8);
	C.Check(Sn && Sn->bSeasonal, TEXT("W0 an intermittent stream is kept, flagged seasonal"));
	C.Check(!Find(R, 9) && !Find(R, 12), TEXT("W0 a dam line and a road are no water course"));
	const FRiver* Cut = Find(R, 11);
	C.Check(Cut && FMath::Abs(Cut->Pts[0].X - 500.0) < 1e-6 && FMath::Abs(Cut->Pts.Last().X - 350.0) < 1e-6 && !Cut->bReversed, TEXT("W0 a stream that leaves the square is cut at its edge"));

	// W01-W05 on the natural ground (no carve here) and two bridges
	{
		HtsCorridor::FCorridor Cor;
		HtsCorridor::FRoad& Br = Cor.Roads.AddDefaulted_GetRef(); Br.bBridge = true; Br.bOnRoute = true;
		Br.Centre = { FVector3d(-20, 100, Valley(0, 100) + 6.0), FVector3d(20, 100, Valley(0, 100) + 6.0) };       // over stream 1, 6 m up
		HtsCorridor::FRoad& Lo = Cor.Roads.AddDefaulted_GetRef(); Lo.bBridge = true;
		Lo.Centre = { FVector3d(-20, -200, Valley(0, -200) + 1.0), FVector3d(20, -200, Valley(0, -200) + 1.0) };    // 1 m up: too low
		HtsCorridor::FRoad& Dry = Cor.Roads.AddDefaulted_GetRef(); Dry.bBridge = true; Dry.bOnRoute = true;
		Dry.Centre = { FVector3d(400, -300, 1100), FVector3d(420, -300, 1100) };                                      // over no water
		FResult Rc = R;
		Rc.Rivers.RemoveAll([](const FRiver& Q) { return Q.Way == 13; });      // the break case of SnapM (left 10 m off on purpose) is not part of the clean valley
		Check(Rc, Cor, T, T, S);
		auto Get = [&](const TCHAR* Id) { return Rc.Checks.FindByPredicate([Id](const FCheck& K) { return K.Id == Id; }); };
		const FCheck* W1 = Get(TEXT("W01")); const FCheck* W2 = Get(TEXT("W02")); const FCheck* W3 = Get(TEXT("W03")); const FCheck* W4 = Get(TEXT("W04")); const FCheck* W5 = Get(TEXT("W05"));
		C.Check(W1 && W1->bPass && W3 && W3->bPass, FString::Printf(TEXT("W01 / W03 pass on the clean valley (%s)"), W1 ? *W1->Detail : TEXT("-")));
		C.Check(W5 && W5->bInfo && W5->Detail.Contains(TEXT("tag")) && W5->Detail.Contains(TEXT("area")) && W5->Detail.Contains(TEXT("class")), TEXT("W05 counts the width sources"));
		C.Check(W4 && !W4->bPass && W4->Detail.Contains(TEXT("low: way 0 over 1 (1.0 m)")) && W4->Detail.Contains(TEXT("no water: way 0;")) && W4->Detail.StartsWith(TEXT("2 bridges over water")), FString::Printf(TEXT("W04 break: a deck 1 m over the water and a route bridge over no water fail, named (%s)"), W4 ? *W4->Detail : TEXT("missing")));
		// bridges anchor the water: under a mapped deck the surface is at least BridgeClearM down, and the course stays non-increasing after it
		FResult An = R;
		AnchorBridges(An, Cor, S);
		Check(An, Cor, T, T, S);
		const FCheck* A4 = An.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W04"); });
		const FCheck* A3 = An.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W03"); });
		const FRiver* Ao = An.Rivers.FindByPredicate([](const FRiver& Q) { return Q.Way == 1; });
		const FRiver* Ro = R.Rivers.FindByPredicate([](const FRiver& Q) { return Q.Way == 1; });
		C.Check(A4 && A4->Detail.Contains(TEXT("low: none")) && An.BridgeAnchored == 1 && FMath::Abs(An.BridgeDropM - 1.0) < 0.05 && A3 && A3->bPass, FString::Printf(TEXT("K19 the deck 1 m over the water lowers it 1 m (to 2 m clear), downhill kept (%s; %d anchored, %.2f m)"), A4 ? *A4->Detail : TEXT("-"), An.BridgeAnchored, An.BridgeDropM));
		C.Check(Ao && Ro && Ao->Pts[0].Z == Ro->Pts[0].Z && Ao->Pts.Last().Z <= Ro->Pts.Last().Z, TEXT("K19 upstream of the bridge the water is unchanged"));
		C.Check(W2 && W2->bPass, FString::Printf(TEXT("W02 the banks hold the water on the natural ground (%s)"), W2 ? *W2->Detail : TEXT("missing")));
		// break: a surface lifted 2 m over its floor fails W01 (over the floor) and W02 (over a bank) and a step up fails W03
		FResult Bad = R;
		FRiver* X = Bad.Rivers.FindByPredicate([](const FRiver& Q) { return Q.Way == 1; });
		if (X) { for (FVector3d& P : X->Pts) { P.Z += 4.0; P.X += 10.0; } X->Pts[10].Z = X->Pts[9].Z + 0.5; }      // 10 m up the valley side (the trough within reach), 4 m high, one step up
		Bad.Checks.Reset();
		HtsCorridor::FCorridor None;
		Check(Bad, None, T, T, S);
		auto GetB = [&](const TCHAR* Id) { return Bad.Checks.FindByPredicate([Id](const FCheck& K) { return K.Id == Id; }); };
		C.Check(GetB(TEXT("W01")) && !GetB(TEXT("W01"))->bPass, TEXT("W01 break: a course 10 m up the valley side (not at the trough's bottom) fails"));
		C.Check(GetB(TEXT("W02")) && !GetB(TEXT("W02"))->bPass, TEXT("W02 break: water over its banks fails"));
		C.Check(GetB(TEXT("W03")) && !GetB(TEXT("W03"))->bPass, TEXT("W03 break: a step up the course fails"));
	}
	// covered: where a road that is not a bridge lies over a course (a culvert, a drain beside the road) no water is drawn and W02 does not look
	{
		HtsCorridor::FCorridor Cor;
		HtsCorridor::FRoad& Rd = Cor.Roads.AddDefaulted_GetRef(); Rd.Width.FinalM = 6.0;
		Rd.Centre = { FVector3d(-30, -100, 0), FVector3d(30, -100, 0) };
		HtsCorridor::FRoad& Br = Cor.Roads.AddDefaulted_GetRef(); Br.bBridge = true; Br.Width.FinalM = 6.0;
		Br.Centre = { FVector3d(-30, 200, 0), FVector3d(30, 200, 0) };
		FResult Cv = R;
		MarkCovered(Cv, Cor, T.QuadM);
		const FRiver* X = Cv.Rivers.FindByPredicate([](const FRiver& Q) { return Q.Way == 1; });
		int32 Near = 0, Far = 0, AtBridge = 0;
		if (X && X->Covered.Num() == X->Pts.Num())
			for (int32 i = 0; i < X->Pts.Num(); ++i)
			{
				const double Dy = FMath::Abs(X->Pts[i].Y + 100.0), Db = FMath::Abs(X->Pts[i].Y - 200.0);
				if (X->Covered[i]) { if (Dy <= 3.0 + T.QuadM + 1e-6) ++Near; else ++Far; }
				if (X->Covered[i] && Db < 10.0) ++AtBridge;
			}
		C.Check(Near >= 1 && Far == 0 && AtBridge == 0, FString::Printf(TEXT("K18 the points within half the road width + a terrain cell of a road are covered, none elsewhere, none under a bridge (near %d, far %d, bridge %d)"), Near, Far, AtBridge));
		FResult Bad = Cv;
		FRiver* Y = Bad.Rivers.FindByPredicate([](const FRiver& Q) { return Q.Way == 1; });
		if (Y) for (int32 i = 0; i < Y->Pts.Num(); ++i) if (Y->Covered[i]) Y->Pts[i].Z += 50.0;      // a covered point's water over everything: not W02's business
		Bad.Checks.Reset();
		Check(Bad, HtsCorridor::FCorridor(), T, T, S);
		const FCheck* K2 = Bad.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W02"); });
		C.Check(K2 && K2->bPass, TEXT("K18 W02 skips covered points"));
		// K21 the level's files: a course is cut where a road covers it (two ribbons for way 1), the ribbon is a terrain cell wider on each side (its edges buried in the banks), game frame
	// K27 crossings (the structures of R6 and the kit's culverts): a road over a course is a culvert site (one per run of covered points), a deck over a course a bridge with its
	// clearance, a deck over nothing is listed (an OSM bridge over a dry gully or an unmapped stream)
	{
		HtsCorridor::FCorridor Cr27;
		HtsCorridor::FRoad& Rd27 = Cr27.Roads.AddDefaulted_GetRef(); Rd27.Width.FinalM = 6.0;
		Rd27.Centre = { FVector3d(-30, -100, Valley(0, -100) + 1.0), FVector3d(30, -100, Valley(0, -100) + 1.0) };
		HtsCorridor::FRoad& Br27 = Cr27.Roads.AddDefaulted_GetRef(); Br27.bBridge = true; Br27.Width.FinalM = 6.0;
		Br27.Centre = { FVector3d(-30, 200, Valley(0, 200) + 6.0), FVector3d(30, 200, Valley(0, 200) + 6.0) };
		HtsCorridor::FRoad& Dry27 = Cr27.Roads.AddDefaulted_GetRef(); Dry27.bBridge = true; Dry27.Width.FinalM = 6.0;
		Dry27.Centre = { FVector3d(400, -300, 1100), FVector3d(420, -300, 1100) };
		FResult Cv27 = R; MarkCovered(Cv27, Cr27, T.QuadM);
		TArray<FCrossing> Cul, Brg; TArray<int32> None;
		Crossings(Cv27, Cr27, Cul, Brg, None);
		C.Check(Cul.Num() == 1 && Cul[0].Road == 0 && Cv27.Rivers.IsValidIndex(Cul[0].Course) && Cv27.Rivers[Cul[0].Course].Way == 1 && FMath::Abs(Cul[0].At.Y + 100.0) < 3.0 && FMath::Abs(Cul[0].S - 30.0) < 6.0, FString::Printf(TEXT("K27 one culvert where the road crosses stream 1 (%d culverts; road %d, at y %.1f, s %.1f)"), Cul.Num(), Cul.Num() ? Cul[0].Road : -1, Cul.Num() ? Cul[0].At.Y : 0.0, Cul.Num() ? Cul[0].S : 0.0));
		C.Check(Brg.Num() == 1 && Brg[0].Road == 1 && FMath::Abs(Brg[0].ClearM - 6.0) < 0.5 && None.Num() == 1 && None[0] == 2, FString::Printf(TEXT("K27 one bridge over stream 1 with about 6 m clearance, one deck over no course (%d bridges, clear %.2f, %d without)"), Brg.Num(), Brg.Num() ? Brg[0].ClearM : 0.0, None.Num()));
		const FString Cf = Work / TEXT("crossings_test.json"); FString Ce;
		C.Check(SaveCrossingsJson(Cv27, Cr27, Cul, Brg, None, Cf, Ce), FString::Printf(TEXT("K27 crossings.json written (%s)"), *Ce));
		FString Ct; FFileHelper::LoadFileToString(Ct, *Cf);
		C.Check(Ct.Contains(TEXT("\"culverts\":[")) && Ct.Contains(TEXT("\"bridges\":[")) && Ct.Contains(TEXT("\"bridges_without_course\":[")) && Ct.Contains(TEXT("\"stream\"")), TEXT("K27 crossings.json holds the three lists and the course kind"));
	}
		const FString Rf = Work / TEXT("water_rivers_test.json"), Lf = Work / TEXT("water_lakes_test.json");
		int32 Ribbons = 0; FString Le;
		const bool bSaved = SaveLevelFiles(Cv, 5.0, Rf, Lf, Le, &Ribbons);
		FString Rt, Lt; FFileHelper::LoadFileToString(Rt, *Rf); FFileHelper::LoadFileToString(Lt, *Lf);
		TSharedPtr<FJsonObject> Rj, Lj; const TArray<TSharedPtr<FJsonValue>>* Rl = nullptr; const TArray<TSharedPtr<FJsonValue>>* Ll = nullptr;
		const bool bParsed = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Rt), Rj) && Rj.IsValid() && Rj->TryGetArrayField(TEXT("rivers"), Rl) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Lt), Lj) && Lj.IsValid() && Lj->TryGetArrayField(TEXT("lakes"), Ll);
		int32 Way1 = 0; double FirstW = 0.0, FirstY = 0.0;
		if (bParsed) for (const TSharedPtr<FJsonValue>& V : *Rl) { const TSharedPtr<FJsonObject> Ro1 = V->AsObject(); if (Ro1->GetIntegerField(TEXT("way")) == 1 && ++Way1 == 1) { const TArray<TSharedPtr<FJsonValue>>& P0 = Ro1->GetArrayField(TEXT("pts"))[0]->AsArray(); FirstW = P0[3]->AsNumber(); FirstY = P0[1]->AsNumber(); } }
		C.Check(bSaved && bParsed && Way1 == 2 && Ribbons == Rl->Num(), FString::Printf(TEXT("K21 the level files: way 1 cut at the road into 2 ribbons (%d), %d ribbons in all (%s)"), Way1, Ribbons, *Le));
		C.Check(FMath::Abs(FirstW - (2.0 + 2.0 * 5.0)) < 1e-6 && FirstY < 0.0, FString::Printf(TEXT("K21 ribbon width = width + a terrain cell each side (%.2f), points in the game frame (y south: %.1f)"), FirstW, FirstY));
		C.Check(bParsed && Ll->Num() == 1 && (*Ll)[0]->AsObject()->GetArrayField(TEXT("pts")).Num() == 4 && (*Ll)[0]->AsObject()->HasField(TEXT("z")) && (*Ll)[0]->AsObject()->HasField(TEXT("depth")), TEXT("K21 the lake: ring, level, depth"));
	}
	// the file
	{
		const FString J = Work / TEXT("water_test.json");
		C.Check(SaveJson(R, J, Err), FString::Printf(TEXT("W0 water.json written (%s)"), *Err));
		FString Txt; FFileHelper::LoadFileToString(Txt, *J);
		C.Check(Txt.Contains(TEXT("\"rivers\"")) && Txt.Contains(TEXT("\"lakes\"")) && Txt.Contains(TEXT("Naula Tal")) && Txt.Contains(TEXT("\"width_from\"")) && Txt.Contains(TEXT("\"class\",0]")), TEXT("W0 water.json holds rivers, lakes and the width sources"));
	}
	// K17 the carve: a corridor river's own depth and bed (at least half a terrain cell), the 19:1 rule (1.2 m) when unset; W02 on the carved ground
	if (const FRiver* Sr = Find(R, 1))
	{
		const HtsCorridorRoads::FFrame F = HtsCorridorRoads::MakeFrame(T);
		FResult One; One.Rivers.Add(*Sr);
		FHtsCarveInputs In;
		HtsCorridorRoads::ToCarveWater(One, F, T.QuadM, In);
		C.Check(In.Rivers.Num() == 1 && In.Rivers[0].DepthM == Sr->DepthM && FMath::Abs(In.Rivers[0].HalfBedM - 2.5) < 1e-9 && In.Rivers[0].Pts.Num() == Sr->Pts.Num(), TEXT("K17 one carve river: class depth, bed half width = half a 5 m cell (the 2 m stream is narrower than the grid)"));
		TArray<float> Base; Base.SetNum(T.R16.Num());
		for (int32 i = 0; i < T.R16.Num(); ++i) Base[i] = static_cast<float>(F.Geo.U16ToGameZ(T.R16[i]));
		auto CarveWith = [&](const FHtsCarveInputs& Inp, TArray<float>& Out) { FHtsRoadNetwork Net; FHtsCarveStats St; return FHtsCarver::Carve(Net, Inp, Base, Out, St, F.Geo); };
		TArray<float> Cv, Legacy;
		const int32 Col = 100, Row = 100, Far = 104;      // grid x 0 (on the course, snapped to the floor), y 0; x 20 (20 m off: outside the band)
		const double Surf = Sr->Pts[FMath::RoundToInt(400.0 / 10.0)].Z;
		const bool bCarved = CarveWith(In, Cv);
		C.Check(bCarved && FMath::Abs(Cv[Row * 201 + Col] - (Surf - Sr->DepthM)) < 0.02 && Cv[Row * 201 + Far] == Base[Row * 201 + Far],
			FString::Printf(TEXT("K17 the bed lies the class depth under the surface on the course, the ground 20 m off is untouched (bed %.3f, want %.3f)"), Cv.IsEmpty() ? 0.0 : Cv[Row * 201 + Col], Surf - Sr->DepthM));
		FHtsCarveInputs Old = In; Old.Rivers[0].DepthM = 0.0; Old.Rivers[0].HalfBedM = -1.0;
		C.Check(CarveWith(Old, Legacy) && FMath::Abs(Legacy[Row * 201 + Col] - (Surf - 1.2)) < 0.02, TEXT("K17 unset depth and bed: the 19:1 maps' 1.2 m (Kumaon unchanged)"));
		{
			FHtsRoadNetwork Net; FHtsCarveStats St; TArray<float> Out; FHtsCarveOptions Bad; Bad.CutSlope = 0.0; FHtsCarveOptions Neg; Neg.SinkM = -0.1;
			C.Check(!FHtsCarver::Carve(Net, In, Base, Out, St, F.Geo, Bad) && !FHtsCarver::Carve(Net, In, Base, Out, St, F.Geo, Neg), TEXT("K17 break: a cut slope of 0 or a negative sink is refused"));
		}
		HtsCorridor::FTerrain Ct = T;
		FHtsCarver::ToU16(Cv, F.Geo, Ct.R16);
		FResult Chk = One;
		HtsCorridor::FCorridor None;
		Check(Chk, None, T, Ct, S);
		const FCheck* K2 = Chk.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W02"); });
		C.Check(K2 && K2->bPass, FString::Printf(TEXT("K17 W02 holds on the carved ground (%s)"), K2 ? *K2->Detail : TEXT("missing")));
		// K38 (23 Dec 2026: every river stood 4 m beside its bed) the drawn strip lies on the dug bed in the LEVEL's metres (x east, y south; the terrain's north-west vertex at X0, -Y0), also when the square
		// is not centred on the grid's origin
		{
			HtsCorridor::FTerrain Off = T; Off.X0 += 4.0; Off.Y0 += 4.0;
			FResult Moved = One; for (FVector3d& P : Moved.Rivers[0].Pts) { P.X += 4.0; P.Y += 4.0; }
			const HtsCorridorRoads::FFrame Fo = HtsCorridorRoads::MakeFrame(Off);
			FHtsCarveInputs Io; HtsCorridorRoads::ToCarveWater(Moved, Fo, Off.QuadM, Io);
			FHtsRoadNetwork Net; FHtsCarveStats St; TArray<float> Dug;
			const bool bDug = FHtsCarver::Carve(Net, Io, Base, Dug, St, Fo.Geo);
			const FString Rf38 = Work / TEXT("water_rivers_k38.json"), Lf38 = Work / TEXT("water_lakes_k38.json"); FString E38, T38;
			const bool bSaved38 = SaveLevelFiles(Moved, Off.QuadM, Rf38, Lf38, E38);
			FFileHelper::LoadFileToString(T38, *Rf38);
			TSharedPtr<FJsonObject> J38; const TArray<TSharedPtr<FJsonValue>>* L38 = nullptr;
			int32 N38 = 0; double Lo = 1e9, Hi = -1e9;
			if (bDug && bSaved38 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T38), J38) && J38.IsValid() && J38->TryGetArrayField(TEXT("rivers"), L38))
				for (const TSharedPtr<FJsonValue>& V : *L38) for (const TSharedPtr<FJsonValue>& Q : V->AsObject()->GetArrayField(TEXT("pts")))
				{
					const TArray<TSharedPtr<FJsonValue>>& Q38 = Q->AsArray();
					const double Cx = (Q38[0]->AsNumber() - Off.X0) / Off.QuadM, Ry = (Q38[1]->AsNumber() + Off.Y0) / Off.QuadM;
					const int32 c = FMath::FloorToInt(Cx), r = FMath::FloorToInt(Ry); const double u = Cx - c, v = Ry - r;
					if (c < 0 || r < 0 || c > 199 || r > 199) continue;
					const double Bed = (Dug[r * 201 + c] * (1 - u) + Dug[r * 201 + c + 1] * u) * (1 - v) + (Dug[(r + 1) * 201 + c] * (1 - u) + Dug[(r + 1) * 201 + c + 1] * u) * v;
					Lo = FMath::Min(Lo, Q38[2]->AsNumber() - Bed); Hi = FMath::Max(Hi, Q38[2]->AsNumber() - Bed); ++N38;
				}
			C.Check(N38 > 50 && Lo > Sr->DepthM - 0.1 && Hi < Sr->DepthM + 0.1, FString::Printf(TEXT("K38 a square off the origin: the strip lies on its bed, %.2f to %.2f m of water over it at %d points (want %.2f)"), Lo, Hi, N38, Sr->DepthM));
		}
		// K39 (23 Dec 2026) the fill of a road beside a river does not bury it: the bed is dug through the fill, the road's own flat band and the ground away from the bed stay; a road ON the bed keeps its ground
		{
			FResult River39 = One; River39.Rivers[0].Kind = TEXT("river");
			auto WithRoad = [&](double AtX, bool bThrough, TArray<float>& Out, const FResult& Water39, double WidthM = 7.0, bool bAcross = false)
			{
				FHtsCarveInputs In39; HtsCorridorRoads::ToCarveWater(Water39, F, T.QuadM, In39);
				HtsCorridor::FCorridor Rc; Rc.Spec.StepM = 5.0;
				Rc.Roads.Add(RdRoad(TEXT("trunk"), { 1, 2 }, { bAcross ? FVector2d(-300, AtX) : FVector2d(AtX, -300), bAcross ? FVector2d(300, AtX) : FVector2d(AtX, 300) }, 1012.0)); Rc.Roads.Last().Width.FinalM = WidthM;
				FHtsRoadNetwork Net; HtsCorridorRoads::FNetStats Ns; HtsCorridorRoads::ToNetwork(Rc, F, Net, Ns);
				FHtsCarveOptions Co = HtsCorridorRoads::CarveOptions(); Co.bBedsThroughFill = bThrough && Co.bBedsThroughFill;
				FHtsCarveStats St; return Net.Roads.Num() > 0 && FHtsCarver::Carve(Net, In39, Base, Out, St, F.Geo, Co);
			};
			TArray<float> Old39, New39, On0, On1;
			const bool b39 = WithRoad(20.0, false, Old39, River39) && WithRoad(20.0, true, New39, River39) && WithRoad(0.0, false, On0, River39) && WithRoad(0.0, true, On1, River39);
			int32 Buried = 0, Still = 0, RoadMoved = 0, FarMoved = 0, Raised = 0, OnMoved = 0;
			if (b39) for (int32 r = 50; r <= 150; ++r)
			{
				const double Bed = Sr->Pts[0].Z + 0.02 * (T.Y0 - r * 5.0 - Sr->Pts[0].Y) - Sr->DepthM;       // the valley falls 0.02 m per m
				Buried += Old39[r * 201 + 100] > Bed + 1.0; Still += New39[r * 201 + 100] > Bed + 0.1;
				RoadMoved += FMath::Abs(New39[r * 201 + 104] - Old39[r * 201 + 104]) > 1e-4;                    // x 20: the road
				for (int32 c = 0; c <= 200; ++c) { Raised += New39[r * 201 + c] > Old39[r * 201 + c] + 1e-4; if (FMath::Abs(c - 100) > 2) FarMoved += FMath::Abs(New39[r * 201 + c] - Old39[r * 201 + c]) > 1e-4; }
				OnMoved += FMath::Abs(On1[r * 201 + 100] - On0[r * 201 + 100]) > 1e-4;
			}
			C.Check(b39 && Buried > 40 && Still == 0, FString::Printf(TEXT("K39 a road on 9 m of fill 20 m beside the course: without the second digging %d of 101 bed points are buried, with it %d"), Buried, Still));
			C.Check(b39 && RoadMoved == 0 && FarMoved == 0 && Raised == 0, FString::Printf(TEXT("K39 the road (%d points), the ground more than 10 m from the course (%d) stay, nothing rises (%d)"), RoadMoved, FarMoved, Raised));
			C.Check(b39 && OnMoved == 0, FString::Printf(TEXT("K39 break: a road that lies on the course keeps its ground (%d points moved)"), OnMoved));
			// break: the ground cells a narrow road stands on stay; a stream (its pipe) and a river a road lies over without a bridge keep the road's bank there
			auto Moved39 = [&](double AtX, const FResult& Wt, double WidthM, bool bAcross, double NearM)
			{
				TArray<float> P0, P1; int32 Moves = 0;
				if (!WithRoad(AtX, false, P0, Wt, WidthM, bAcross) || !WithRoad(AtX, true, P1, Wt, WidthM, bAcross)) return -1;
				for (int32 r = 45; r <= 155; ++r) for (int32 c = 0; c <= 200; ++c)
				{
					const double Away = FMath::Abs((bAcross ? T.Y0 - r * 5.0 : T.X0 + c * 5.0) - AtX);
					Moves += Away <= NearM && FMath::Abs(P1[r * 201 + c] - P0[r * 201 + c]) > 1e-4;
				}
				return Moves;
			};
			C.Check(Moved39(9.0, River39, 3.0, false, 0.5 * 3.0 + 0.6 + 5.0) == 0, FString::Printf(TEXT("K39 break: a 3 m road 9 m from the course: the ground cells under it and beside it stay (%d points moved)"), Moved39(9.0, River39, 3.0, false, 7.1)));
			{
				TArray<float> S0, S1; int32 StreamBuried = 0;
				const bool bS = WithRoad(20.0, false, S0, One) && WithRoad(20.0, true, S1, One);
				if (bS) for (int32 r = 50; r <= 150; ++r) StreamBuried += S1[r * 201 + 100] > Sr->Pts[0].Z + 0.02 * (T.Y0 - r * 5.0 - Sr->Pts[0].Y) - Sr->DepthM + 0.1;
				C.Check(bS && StreamBuried == 0, FString::Printf(TEXT("K39 a stream beside a road is not buried either (%d of 101 bed points)"), StreamBuried));
				FResult Pipe39 = One; { FRiver& U = Pipe39.Rivers[0]; U.Covered.Init(false, U.Pts.Num()); for (int32 i = 0; i < U.Pts.Num(); ++i) U.Covered[i] = FMath::Abs(U.Pts[i].Y) < 8.0; }
				C.Check(Moved39(0.0, Pipe39, 7.0, true, 40.0) == 0, TEXT("K39 break: a stream under a road (a pipe) leaves the road's bank"));
			}
			FResult Under39 = River39; { FRiver& U = Under39.Rivers[0]; U.Covered.Init(false, U.Pts.Num()); for (int32 i = 0; i < U.Pts.Num(); ++i) U.Covered[i] = FMath::Abs(U.Pts[i].Y) < 8.0; }
			C.Check(Moved39(0.0, Under39, 7.0, true, 40.0) == 0, FString::Printf(TEXT("K39 break: a road across a river without a bridge keeps its bank (%d points moved)"), Moved39(0.0, Under39, 7.0, true, 40.0)));
		}
		// K40 (23 Dec 2026: 131 changed vertices gave no probe, so the lowering refused) a small change is probed too
		{
			auto Probes = [](int32 Deep, int32 Drop) { TArray<uint16> A, B; A.Init(1000, 500000); B = A; for (int32 i = 0; i < Deep; ++i) B[i] = uint16(1000 - Drop); return LowerProbes(A, B, 32); };
			TArray<uint16> Short; Short.Init(0, 3);
			TArray<uint16> Raise; Raise.Init(2000, 3);
			C.Check(Probes(131, 100).Num() == 131 && Probes(1, 32).Num() == 1 && Probes(380569, 100).Num() >= 380 && Probes(380569, 100).Num() <= 800,
				FString::Printf(TEXT("K40 probes for 131 / 1 / 380569 lowered vertices: %d / %d / %d"), Probes(131, 100).Num(), Probes(1, 32).Num(), Probes(380569, 100).Num()));
			C.Check(Probes(0, 0).Num() == 0 && Probes(131, 31).Num() == 0 && LowerProbes(Short, TArray<uint16>(), 32).Num() == 0 && LowerProbes(Short, Raise, 32).Num() == 0, TEXT("K40 break: no change, a shallow change, other sizes and a rise give no probe"));
		}
		// K20 settle: a bank cut 3 m low beside the course (a road cut, a neighbour's bed) lets the water spill; settled on that ground the water drops to the lip, downhill kept
		HtsCorridor::FTerrain Notched = Ct;
		for (int32 r = 90; r <= 110; ++r) for (int32 c = 101; c <= 103; ++c) { const double Z = Notched.HeightM(c, r) - 3.0; Notched.R16[r * 201 + c] = static_cast<uint16>(FMath::RoundToInt(32768.0 + (Z - Notched.ActorZM) * 12800.0 / Notched.ZScale)); }
		FResult Sp = One; Sp.Checks.Reset();
		Check(Sp, None, T, Notched, S);
		const FCheck* Before = Sp.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W02"); });
		const bool bSpilt = Before && !Before->bPass;
		const int32 Low = Settle(Sp, Notched);
		Sp.Checks.Reset();
		Check(Sp, None, T, Notched, S);
		const FCheck* After2 = Sp.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W02"); });
		const FCheck* After3 = Sp.Checks.FindByPredicate([](const FCheck& K) { return K.Id == TEXT("W03"); });
		C.Check(bSpilt && Low > 0 && After2 && After2->bPass && After3 && After3->bPass && Sp.SettleDropM > 0.5, FString::Printf(TEXT("K20 a bank cut 3 m low spills, settling drops the water to the lip, downhill kept (%d points lowered, %.2f m; %s)"), Low, Sp.SettleDropM, After2 ? *After2->Detail : TEXT("-")));
		FResult Again = Sp; C.Check(Settle(Again, Notched) == 0, TEXT("K20 settling twice changes nothing"));
	}
	// K22 applying the beds to a built map: only downward, by the carve's own difference, so later edits stay
	{
		const TArray<uint16> Before = { 1000, 1000, 1000, 5 }, After = { 900, 1000, 1100, 0 };
		TArray<uint16> Map = { 1010, 1000, 1000, 2 };
		C.Check(LowerOnly(Map, Before, After) == 2 && Map == TArray<uint16>({ 910, 1000, 1000, 0 }), TEXT("K22 lowered by the difference, never raised, clamped at 0"));
		TArray<uint16> Both = { 1010, 1000, 1000, 2 };
		C.Check(LowerOnly(Both, Before, After, true) == 3 && Both == TArray<uint16>({ 910, 1000, 1100, 0 }), TEXT("K22 a road repair moves the ground both ways, by the difference"));
		TArray<uint16> Top = { 65530 };
		C.Check(LowerOnly(Top, { 10 }, { 20 }, true) == 1 && Top[0] == 65535, TEXT("K22 break: clamped at the top"));
		TArray<uint16> Short = { 1 };
		C.Check(LowerOnly(Short, Before, After) == -1 && Short[0] == 1, TEXT("K22 break: another size is refused, nothing written"));
		TArray<uint16> E; C.Check(LowerOnly(E, E, E) == 0, TEXT("K22 break: empty"));
	}
	// break: an empty snapshot gives no water and no error; a terrain of no vertices is refused
	{
		FHtsCorridorOsm E; FResult Re; FString Ee;
		C.Check(Build(E, G, T, S, Re, Ee) && Re.Rivers.IsEmpty() && Re.Lakes.IsEmpty(), TEXT("W0 break: no OSM water, no water"));
		HtsCorridor::FTerrain Nt;
		C.Check(!Build(O, G, Nt, S, Re, Ee) && !Ee.IsEmpty(), TEXT("W0 break: an empty terrain is refused with a message"));
	}
	// W30 the two water settings of DefaultEngine.ini: without the first the river ahead ends 150 m from the truck before the water window moves on, without the second the ripples smear along the banks
	{
		const IConsoleVariable* Margin = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Water.WaterMesh.LocalTessellation.UpdateMargin"));
		const IConsoleVariable* Depth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Water.FallbackDepth"));
		C.Check(Margin && Margin->GetFloat() == 80000.f, FString::Printf(TEXT("W30 the river is drawn at least 800 m ahead (update margin %.0f cm)"), Margin ? Margin->GetFloat() : -1.f));
		C.Check(Depth && Depth->GetFloat() == 0.f, FString::Printf(TEXT("W30 dry spots of the water map do not count as water (fallback depth %.0f)"), Depth ? Depth->GetFloat() : -1.f));
	}
}
