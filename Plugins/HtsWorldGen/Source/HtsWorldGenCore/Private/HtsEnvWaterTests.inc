// Tests of the river and lake builders (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun and the helpers there).

FString WtNode(double X, double Y, const FHtsGeoRef& Geo)
{
	const FVector2d L = Geo.GameToLatLon(FVector2d(X, Y));
	return FString::Printf(TEXT("{\"lat\":%.9f,\"lon\":%.9f}"), L.X, L.Y);
}

FString WtWay(const TCHAR* Tags, const TArray<FVector2d>& Game, const FHtsGeoRef& Geo, bool bClose = false)
{
	FString G;
	for (int32 I = 0; I < Game.Num(); ++I) G += (I ? TEXT(",") : TEXT("")) + WtNode(Game[I].X, Game[I].Y, Geo);
	if (bClose && Game.Num()) G += TEXT(",") + WtNode(Game[0].X, Game[0].Y, Geo);
	return FString::Printf(TEXT("{\"type\":\"way\",\"id\":1,\"tags\":{%s},\"geometry\":[%s]}"), Tags, *G);
}

TArray<FVector2d> WtLine(double X0, double Y0, double X1, double Y1, int32 N)
{
	TArray<FVector2d> P;
	for (int32 I = 0; I < N; ++I) P.Add(FVector2d(X0 + (X1 - X0) * I / (N - 1), Y0 + (Y1 - Y0) * I / (N - 1)));
	return P;
}

TArray<FVector2d> WtSquare(double Cx, double Cy, double Half)
{
	return { FVector2d(Cx - Half, Cy - Half), FVector2d(Cx + Half, Cy - Half), FVector2d(Cx + Half, Cy + Half), FVector2d(Cx - Half, Cy + Half) };
}

void TestWater(FRun& T, const FString& Work)
{
	IFileManager::Get().MakeDirectory(*Work, true);
	// ---- the polyline helpers
	{
		TArray<FVector2d> Line = { FVector2d(0, 0), FVector2d(1, 0.0001), FVector2d(2, 0), FVector2d(3, -0.0001), FVector2d(4, 0) };
		T.Expect(DouglasPeucker(Line, 0.01).Num() == 2, TEXT("W01 Douglas-Peucker: a line with wobbles under the tolerance collapses to its two ends"));
		TArray<FVector2d> L = { FVector2d(0, 0), FVector2d(5, 0), FVector2d(5, 5) };
		T.Expect(DouglasPeucker(L, 1.0).Num() == 3 && DouglasPeucker(L, 3.6).Num() == 2, TEXT("W01 Douglas-Peucker: a corner 3.54 m off the chord stays at tolerance 1 and goes at 3.6"));
		T.Expect(DouglasPeucker({ FVector2d(1, 1), FVector2d(2, 2) }, 1.0).Num() == 2 && DouglasPeucker({}, 1.0).Num() == 0, TEXT("W01 Douglas-Peucker: two points and none are returned as they are"));
		TArray<FVector2d> Ring = { FVector2d(0, 0), FVector2d(10, 0), FVector2d(10, 10), FVector2d(0, 10), FVector2d(0, 0) };
		T.Expect(DouglasPeucker(Ring, 1.0).Num() == 5, TEXT("W01 Douglas-Peucker: a closed ring (first point = last) keeps its corners"));
		const TArray<FVector2d> C = Chaikin({ FVector2d(0, 0), FVector2d(4, 0), FVector2d(4, 4) }, 1);
		T.Expect(C.Num() == 6 && C[1].X == 1.0 && C[2].X == 3.0 && C[3].Y == 1.0 && C[4].Y == 3.0 && C[5].Y == 4.0, TEXT("W02 Chaikin: one round cuts both corners at a quarter, the ends stay"));
		T.Expect(Chaikin({ FVector2d(0, 0), FVector2d(4, 0) }, 2).Num() == 2, TEXT("W02 Chaikin: two points are left alone"));
		T.Expect(Chaikin({ FVector2d(0, 0), FVector2d(4, 0), FVector2d(4, 4) }, 2).Num() == 2 * (6 - 1) + 2, TEXT("W02 Chaikin: two rounds of three points give 12 points"));
		TArray<double> S;
		TArray<FVector2d> R = Resample({ FVector2d(0, 0), FVector2d(100, 0) }, 25.0, S);
		T.Expect(R.Num() == 5 && R[1].X == 25.0 && R[4].X == 100.0 && S.Last() == 100.0, TEXT("W03 resample: 100 m in steps of 25 m is five points"));
		R = Resample({ FVector2d(0, 0), FVector2d(100, 0) }, 30.0, S);
		T.Expect(R.Num() == 4 && std::fabs(R[1].X - 100.0 / 3.0) < 1e-12, TEXT("W03 resample: 100 m in steps of 30 m is four points, evenly spread over the whole length"));
		R = Resample({ FVector2d(0, 0), FVector2d(0, 0), FVector2d(3, 4) }, 100.0, S);
		T.Expect(R.Num() == 2 && R[0].X == 0.0 && R[1].X == 3.0 && R[1].Y == 4.0, TEXT("W03 resample: a repeated point and a line shorter than the step still give both ends"));
		R = Resample({}, 25.0, S);
		T.Expect(R.Num() == 0 && S.Num() == 0, TEXT("W03 resample: an empty polyline gives an empty result, no crash"));
		T.Near(Percentile({ 5, 1, 4, 2, 3 }, 15.0), 1.6, 1e-12, TEXT("W04 percentile 15 of 1..5 (numpy: 1.6)"));
		T.Near(Percentile({ 1, 2, 3, 4 }, 50.0), 2.5, 1e-12, TEXT("W04 percentile 50 of 1..4"));
		T.Expect(Percentile({ 7 }, 15.0) == 7.0 && Percentile({ 1, 2, 3 }, 0.0) == 1.0 && Percentile({ 1, 2, 3 }, 100.0) == 3.0 && Percentile({}, 15.0) == 0.0, TEXT("W04 percentile: one value, the ends, none"));
	}
	// ---- rivers
	FHtsGeoRef Geo;
	Geo.LandscapeVerts = 129; Geo.LandscapeQuadM = 2.0;                        // 256 m: game x, y in -128 .. 128, real 19 times that
	TArray<float> Base;
	Base.SetNumUninitialized(129 * 129);
	for (int32 R = 0; R < 129; ++R)
		for (int32 C = 0; C < 129; ++C)
		{
			const double X = -128.0 + C * 2.0, Y = -128.0 + R * 2.0;
			Base[R * 129 + C] = static_cast<float>(40.0 + 0.5 * FMath::Abs(Y + 90.0) - 0.05 * X);    // a valley along y = -90 that falls toward +x
		}
	auto Build = [&](const FString& Elements, TArray<FHtsRiver>& Rivers, TArray<FHtsLake>& Lakes, FString& Err)
	{
		const FString File = Work / TEXT("water_test.json");
		FFileHelper::SaveStringToFile(TEXT("{\"version\":0.6,\"elements\":[") + Elements + TEXT("]}"), *File);
		return FHtsEnvGen::BuildRivers(File, Geo, Base, Rivers, Err) && FHtsEnvGen::BuildLakes(File, Geo, Base, Lakes, Err);
	};
	{
		TArray<FVector2d> Down = WtLine(-120, -100, 120, -100, 25), Up = WtLine(120, -100, -120, -100, 25), Short = WtLine(0, -100, 60, -100, 8), Cut = WtLine(-250, -100, 100, -100, 36);
		const FString E = WtWay(TEXT("\"waterway\":\"river\",\"name\":\"Ramganga River\""), Down, Geo) + TEXT(",") + WtWay(TEXT("\"waterway\":\"river\",\"name\":\"Foo Nadi (old)\""), Up, Geo) + TEXT(",") +
			WtWay(TEXT("\"waterway\":\"river\",\"name\":\"Sharda\""), Short, Geo) + TEXT(",") + WtWay(TEXT("\"waterway\":\"river\""), Cut, Geo) + TEXT(",") + WtWay(TEXT("\"waterway\":\"stream\",\"name\":\"Small\""), Down, Geo);
		TArray<FHtsRiver> Rivers;
		TArray<FHtsLake> Lakes;
		FString Err;
		T.Expect(Build(E, Rivers, Lakes, Err), TEXT("W05 rivers and lakes of a small water file"), Err);
		T.Expect(Rivers.Num() == 3, TEXT("W05 three rivers: the stream is not a river, the 60 m river is too short"), FString::Printf(TEXT("%d"), Rivers.Num()));
		if (Rivers.Num() == 3)
		{
			T.Expect(Rivers[0].Name == TEXT("Ramganga") && Rivers[1].Name == TEXT("Foo") && Rivers[2].Name == TEXT("?"), TEXT("W05 names lose ' River', ' Nadi' and what follows ' (', and an unnamed river is '?'; the order of the file stays"));
			T.Near(Rivers[0].Width, 70.0 / 3.0, 1e-12, TEXT("W05 Ramganga is 70 m real: width 23.3 m game"));
			T.Near(Rivers[1].Width, 20.0 / 3.0, 1e-12, TEXT("W05 an unknown river is 20 m real: width 6.67 m game"));
			double MaxOff = 0.0;
			bool bMono = true, bFlow = true, bWidth = true;
			for (const FHtsRiver& R : Rivers)
			{
				for (int32 K = 1; K + 1 < R.Pts.Num(); ++K) MaxOff = FMath::Max(MaxOff, FMath::Abs(R.Pts[K].Y + 90.0));
				for (int32 K = 1; K < R.Pts.Num(); ++K) bMono &= R.Pts[K].Z <= R.Pts[K - 1].Z + 1e-9;
				bFlow &= R.Pts[0].X < R.Pts.Last().X;
				for (const FVector4d& P : R.Pts) bWidth &= P.W == R.Width;
			}
			T.Expect(MaxOff < 2.5, TEXT("W05 the course snaps sideways into the valley floor at y = -90 (10 m away)"), FString::Printf(TEXT("%.2f m off"), MaxOff));
			T.Expect(bMono, TEXT("W05 the water surface never rises along a river"));
			T.Expect(bFlow, TEXT("W05 a river drawn uphill is turned round: all three run from x = -120 toward +x, the way the valley falls"));
			T.Expect(bWidth, TEXT("W05 every point carries the width of its river"));
			bool bInside = true;
			for (const FHtsRiver& R : Rivers) for (const FVector4d& P : R.Pts) bInside &= FMath::Abs(P.X) < 125.5;
			T.Expect(bInside, TEXT("W05 the river that ran out of the landscape is cut at its border"));
			T.Expect(Rivers[2].Pts[0].X > -126.0 && Rivers[2].Pts.Last().X < 101.0, TEXT("W05 and keeps the part inside"));
			bool bFloor = true;
			for (const FHtsRiver& R : Rivers) for (const FVector4d& P : R.Pts) bFloor &= P.Z >= 40.0 - 0.05 * P.X - 6.5 && P.Z <= 40.0 + 0.5 * FMath::Abs(P.Y + 90.0) - 0.05 * P.X + 0.5;
			T.Expect(bFloor, TEXT("W05 the water is at most 6 m under the ground and not above it"));
		}
	}
	// ---- lakes
	{
		const FString E = WtWay(TEXT("\"natural\":\"water\",\"water\":\"lake\",\"name\":\"Big\""), WtSquare(0, 0, 50), Geo, true) + TEXT(",") +
			WtWay(TEXT("\"natural\":\"water\",\"name\":\"Small pond\""), WtSquare(80, 80, 4), Geo, true) + TEXT(",") + WtWay(TEXT("\"natural\":\"water\",\"water\":\"pond\""), WtSquare(-80, 80, 1.5), Geo, true) + TEXT(",") +
			WtWay(TEXT("\"natural\":\"water\",\"water\":\"river\",\"name\":\"Wide river\""), WtSquare(-80, -80, 20), Geo, true) + TEXT(",") + WtWay(TEXT("\"natural\":\"water\",\"name\":\"Open\""), WtSquare(60, -60, 20), Geo, false) + TEXT(",") +
			WtWay(TEXT("\"natural\":\"water\",\"name\":\"Beyond\""), WtSquare(124, 0, 30), Geo, true) + TEXT(",") + WtWay(TEXT("\"natural\":\"wood\",\"name\":\"Forest\""), WtSquare(0, 100, 10), Geo, true);
		TArray<FHtsRiver> Rivers;
		TArray<FHtsLake> Lakes;
		FString Err;
		T.Expect(Build(E, Rivers, Lakes, Err), TEXT("W06 lakes of a small water file"), Err);
		T.Expect(Lakes.Num() == 2, TEXT("W06 two lakes: the 0.3 ha pond, the river area, the open way, the lake beyond the border and the wood are not"), FString::Printf(TEXT("%d"), Lakes.Num()));
		if (Lakes.Num() == 2)
		{
			T.Expect(Lakes[0].Name == TEXT("Big") && Lakes[1].Name == TEXT("Small pond"), TEXT("W06 the largest lake comes first"));
			T.Near(Lakes[0].AreaHa, (100.0 * 19.0) * (100.0 * 19.0) / 1e4, 0.1, TEXT("W06 a 100 m game square is 361 ha real"));
			T.Expect(Lakes[0].Depth == 2.5 && Lakes[1].Depth == 1.5, TEXT("W06 depth 2.5 m from 10 ha, else 1.5 m"));
			double MinShore = 1e9, MedShore = 0.0;
			TArray<double> Shore;
			for (const FVector2d& P : Lakes[0].Pts) Shore.Add(40.0 + 0.5 * FMath::Abs(P.Y + 90.0) - 0.05 * P.X);
			Shore.Sort(); MinShore = Shore[0]; MedShore = Shore[Shore.Num() / 2];
			T.Expect(Lakes[0].Z >= MinShore - 0.2 - 0.6 && Lakes[0].Z <= MedShore, TEXT("W06 the water level is near the low end of the shore, never above its middle"), FString::Printf(TEXT("level %.2f, shore %.2f .. %.2f"), Lakes[0].Z, MinShore, MedShore));
			T.Expect(Lakes[0].Pts.Num() == 4, TEXT("W06 the ring is open: four corners of the square"), FString::Printf(TEXT("%d"), Lakes[0].Pts.Num()));
		}
	}
	// ---- the text of the files (the layout of json.dump)
	{
		TArray<FHtsRiver> Rivers;
		FHtsRiver R; R.Name = TEXT("Test"); R.Width = 20.0 / 3.0; R.Pts.Add(FVector4d(1.005, 2.5, -3.0, R.Width)); R.Pts.Add(FVector4d(10.126, 0.0, 41.557, R.Width));
		Rivers.Add(R);
		FHtsRiver R2; R2.Name = TEXT("Nadî"); R2.Width = 24.0; R2.Pts.Add(FVector4d(0, 0, 0, 24.0)); Rivers.Add(R2);
		FString Err, Text;
		const FString File = Work / TEXT("rivers_text.json");
		T.Expect(FHtsEnvGen::SaveRiversJson(Rivers, File, Err), TEXT("W07 rivers written"), Err);
		FFileHelper::LoadFileToString(Text, *File);
		T.Expect(Text == TEXT("{\"rivers\": [{\"name\": \"Test\", \"width\": 6.666666666666667, \"pts\": [[1.0, 2.5, -3.0, 6.666666666666667], [10.13, 0.0, 41.56, 6.666666666666667]]}, {\"name\": \"Nad\\u00ee\", \"width\": 24.0, \"pts\": [[0.0, 0.0, 0.0, 24.0]]}]}"), TEXT("W07 the river file has the text json.dump gives: 2 decimals, widths as repr, \\u escapes"), Text);
		TArray<FHtsLake> Lakes;
		FHtsLake L; L.Name = TEXT("Lake"); L.Z = 49.8; L.Depth = 2.5; L.AreaHa = 361.0; L.Pts = { FVector2d(1.0, 2.0), FVector2d(3.255, 4.5) };
		Lakes.Add(L);
		const FString File2 = Work / TEXT("lakes_text.json");
		T.Expect(FHtsEnvGen::SaveLakesJson(Lakes, File2, Err), TEXT("W07 lakes written"), Err);
		FFileHelper::LoadFileToString(Text, *File2);
		T.Expect(Text == TEXT("{\"lakes\": [{\"name\": \"Lake\", \"z\": 49.8, \"depth\": 2.5, \"area_ha\": 361.0, \"pts\": [[1.0, 2.0], [3.25, 4.5]]}]}"), TEXT("W07 the lake file has the text json.dump gives"), Text);
	}
	// ---- break attempts
	{
		TArray<FHtsRiver> Rivers;
		TArray<FHtsLake> Lakes;
		FString Err;
		T.Expect(!FHtsEnvGen::BuildRivers(Work / TEXT("no_water.json"), Geo, Base, Rivers, Err) && Err.Contains(TEXT("no_water")), TEXT("W08 missing water file: a clear message"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"x\":1}"), *(Work / TEXT("water_noel.json")));
		T.Expect(!FHtsEnvGen::BuildLakes(Work / TEXT("water_noel.json"), Geo, Base, Lakes, Err) && Err.Contains(TEXT("elements")), TEXT("W08 no elements: a clear message"), Err);
		TArray<float> Short = { 1.0f, 2.0f };
		T.Expect(!FHtsEnvGen::BuildRivers(Work / TEXT("water_noel.json"), Geo, Short, Rivers, Err) && Err.Contains(TEXT("natural heights")), TEXT("W08 heights of the wrong size: refused"), Err);
		const FString Odd = FString(TEXT("1,null,[],{},{\"type\":\"way\"},{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"}},{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"},\"geometry\":5},{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"},\"geometry\":[1,2]},")) +
			TEXT("{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"},\"geometry\":[{\"lat\":\"a\",\"lon\":1}]},{\"type\":\"way\",\"tags\":{\"waterway\":7},\"geometry\":[]},{\"type\":5,\"tags\":{\"natural\":\"water\"}},") +
			TEXT("{\"type\":\"way\",\"tags\":{\"natural\":\"water\"},\"geometry\":[{\"lat\":1,\"lon\":1},{\"lat\":1,\"lon\":2},{\"lat\":2,\"lon\":2},{\"lat\":1,\"lon\":1}]},{\"type\":\"way\",\"tags\":{\"natural\":\"water\"},\"geometry\":[]},") +
			TEXT("{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"},\"geometry\":[{\"lat\":1e300,\"lon\":1e300},{\"lat\":-1e300,\"lon\":1e300}]},{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"},\"geometry\":[{\"lat\":29.95,\"lon\":79.3}]},") +
			TEXT("{\"type\":\"way\",\"tags\":{\"waterway\":\"river\"},\"geometry\":[{\"lat\":29.95,\"lon\":79.3},{\"lat\":29.95,\"lon\":79.3},{\"lat\":29.95,\"lon\":79.3}]}");
		T.Expect(Build(Odd, Rivers, Lakes, Err), TEXT("W08 odd elements (numbers, nulls, no geometry, wrong types, far away, a single point, repeated points): no crash, no failure"), Err);
		T.Expect(Rivers.Num() == 0 && Lakes.Num() == 0, TEXT("W08 and no river or lake comes out of them"), FString::Printf(TEXT("%d rivers %d lakes"), Rivers.Num(), Lakes.Num()));
		FHtsGeoRef Tiny = Geo;
		Tiny.LandscapeVerts = 2;                                                                    // the smallest landscape: nothing fits, nothing crashes
		TArray<float> Two;
		Two.Init(1.0f, 4);
		T.Expect(FHtsEnvGen::BuildRivers(Work / TEXT("water_test.json"), Tiny, Two, Rivers, Err), TEXT("W08 a landscape of 2 x 2 vertices"), Err);
	}
}
