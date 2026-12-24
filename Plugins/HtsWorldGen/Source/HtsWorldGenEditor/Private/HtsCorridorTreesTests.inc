// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests) after #include "HtsCorridorTrees.h"; call CorridorTrees(C) from Main.
// T1..T3 (7 Dec 2026): a 1,016 m square, flat at 1,200 m, one road along game y = 0 (half width 4 m), a built-up patch, tree cover in the west and not in the south quarter.

void CorridorTrees(FChecks& C)
{
	using namespace HtsCorridorTrees;
	HtsCorridor::FTerrain T; T.Verts = 255; T.QuadM = 4.0; T.X0 = -508.0; T.Y0 = 512.0; T.ActorZM = 1200.0; T.ZScale = 100.0;
	TArray<uint16> H; H.Init(32768, 255 * 255);
	HtsCorridorRoads::FGroundUse G; G.Size = 256; G.TexelM = 1016.0 / 256.0; G.X0 = T.X0; G.Y0 = T.Y0;
	G.Rgba.Init(0, 256 * 256 * 4);
	for (int32 R = 0; R < 256; ++R)
		for (int32 Cc = 0; Cc < 256; ++Cc)
		{
			const double Gx = G.X0 + (Cc + 0.5) * G.TexelM, Gy = -G.Y0 + (R + 0.5) * G.TexelM;
			G.Rgba[(R * 256 + Cc) * 4] = uint8(FMath::Clamp((FMath::Abs(Gy) - 4.0 + 4.0) / 32.0 * 255.0, 0.0, 255.0));
			if (Gx > -200.0 && Gx < -100.0 && Gy > 50.0 && Gy < 150.0) G.Rgba[(R * 256 + Cc) * 4 + 2] = 255;
		}
	TArray<uint8> Cover; Cover.Init(0, 128 * 128);
	for (int32 R = 0; R < 96; ++R)
		for (int32 Cc = 0; Cc < 64; ++Cc) Cover[R * 128 + Cc] = 255;
	double D = 99.0;
	C.Check(RoadDistanceM(G, 100.0, 0.0, D) && FMath::Abs(D + 4.0) < 2.2, FString::Printf(TEXT("T1 the road centre is 4 m inside the carriageway (%.2f)"), D));
	C.Check(RoadDistanceM(G, 100.0, 14.0, D) && FMath::Abs(D - 10.0) < 0.5, FString::Printf(TEXT("T1 14 m from the centre is 10 m from the edge (%.2f)"), D));
	C.Check(!RoadDistanceM(G, 900.0, 0.0, D) && RoadDistanceM(G, 0.0, 0.0, D), TEXT("T1 outside the layer there is no distance"));

	const FBox2d Box(FVector2d(-300.0, -300.0), FVector2d(300.0, 300.0));
	FHtsEnvInstances Out; FString Err;
	const bool bOk = Place(T, H, Cover, 128, G, Box, {}, Out, Err);
	C.Check(bOk && Out.Total > 500, FString::Printf(TEXT("T2 trees are placed (%lld) %s"), Out.Total, *Err));
	int64 N = 0, OutBox = 0, NearRoad = 0, East = 0, South = 0, Built = 0, BadZ = 0, Con = 0, North = 0;
	for (const TPair<FIntPoint, FHtsInstanceFile>& B : Out.Blocks)
		for (int32 M = 0; M < B.Value.Names.Num(); ++M)
			for (int32 K = 0; K + 6 < B.Value.Data[M].Num(); K += 7)
			{
				const double X = B.Value.Data[M][K], Y = B.Value.Data[M][K + 1], Z = B.Value.Data[M][K + 2];
				++N;
				OutBox += !(X >= -300.0 && X <= 300.0 && Y >= -300.0 && Y <= 300.0);
				NearRoad += FMath::Abs(Y) - 4.0 < 4.5 - 0.5;
				East += X > 10.0;
				South += Y > 260.0;
				North += Y < -250.0;
				Built += X > -195.0 && X < -105.0 && Y > 55.0 && Y < 145.0;
				BadZ += FMath::Abs(Z - 1200.0) > 1.5;
				Con += B.Value.Names[M].StartsWith(TEXT("CO_"));
			}
	C.Check(N > 0 && N == Out.Total, TEXT("T2 the count is the instances"));
	C.Check(N > 0 && OutBox == 0, FString::Printf(TEXT("T2 none outside the box (%lld)"), OutBox));
	C.Check(N > 0 && NearRoad == 0, FString::Printf(TEXT("T2 no trunk within 4.5 m of the carriageway: low pine branches stay off the road (%lld)"), NearRoad));
	C.Check(N > 0 && East == 0 && South == 0 && North > 20, FString::Printf(TEXT("T2 only where the cover is, north is negative y (east %lld, south %lld, north %lld)"), East, South, North));
	C.Check(N > 0 && Built == 0, FString::Printf(TEXT("T2 none in the built-up patch (%lld)"), Built));
	C.Check(N > 0 && BadZ == 0, FString::Printf(TEXT("T2 on the ground (%lld off)"), BadZ));
	C.Check(Con > N / 2 && Con < N, FString::Printf(TEXT("T2 at 1,200 m mostly conifer (pine), some broadleaf (%lld of %lld)"), Con, N));
	FHtsEnvInstances Again; Place(T, H, Cover, 128, G, Box, {}, Again, Err);
	C.Check(bOk && Again.Total == Out.Total, TEXT("T2 the same run gives the same forest"));

	// T5: water keeps the trees out of river beds and lakes
	{
		const FString Rivers = TEXT("{\"rivers\":[{\"way\":1,\"kind\":\"river\",\"width\":10,\"pts\":[[-250,-150,1200,10],[-150,-150,1200,10]]}]}");
		const FString Lakes = TEXT("{\"lakes\":[{\"name\":\"\",\"z\":1200,\"depth\":2,\"pts\":[[-280,100],[-220,100],[-220,160],[-280,160]]}]}");
		TArray<FVector> Wet; FString We;
		const bool bWet = KeepOutFromWater(Rivers, Lakes, Wet, We);
		FHtsEnvInstances Dry; Place(T, H, Cover, 128, G, Box, Wet, Dry, Err);
		int64 InRiver = 0, InLake = 0, BareRiver = 0, BareLake = 0;
		auto Count = [](const FHtsEnvInstances& I, int64& River, int64& Lake)
		{
			for (const TPair<FIntPoint, FHtsInstanceFile>& B : I.Blocks)
				for (int32 M = 0; M < B.Value.Names.Num(); ++M)
					for (int32 K = 0; K + 6 < B.Value.Data[M].Num(); K += 7)
					{
						const double X = B.Value.Data[M][K], Y = B.Value.Data[M][K + 1];
						River += X > -250.0 && X < -150.0 && FMath::Abs(Y + 150.0) <= 5.0;   // the whole 10 m bed, also midway between points
						Lake += X > -280.0 && X < -220.0 && Y > 100.0 && Y < 160.0;
					}
		};
		Count(Out, BareRiver, BareLake); Count(Dry, InRiver, InLake);
		C.Check(bWet && BareRiver > 0 && BareLake > 0, FString::Printf(TEXT("T5 without water there are trees where the river and lake are (%lld, %lld) %s"), BareRiver, BareLake, *We));
		C.Check(bWet && InRiver == 0 && InLake == 0 && Dry.Total > Out.Total / 2, FString::Printf(TEXT("T5 no trunk in the bed or the lake, the forest stays (%lld, %lld, %lld of %lld)"), InRiver, InLake, Dry.Total, Out.Total));
		TArray<FVector> Bad; FString Be;
		C.Check(!KeepOutFromWater(TEXT("nope"), Lakes, Bad, Be) && !Be.IsEmpty() && Bad.IsEmpty(), TEXT("T5 break: a file that does not read is refused, nothing added"));
		C.Check(!KeepOutFromWater(TEXT("{\"rivers\":[{\"width\":10,\"pts\":[[1,2]]}]}"), TEXT("{}"), Bad, Be), TEXT("T5 break: a lake file without lakes is refused"));
		TArray<FVector> None; C.Check(KeepOutFromWater(TEXT("{\"rivers\":[]}"), TEXT("{\"lakes\":[]}"), None, Be) && None.IsEmpty(), TEXT("T5 no water, no circles"));
	}

	// T4: fixtures (bus shelters, fuel pads) keep their ground clear
	TArray<FVector> Keep; FString KeepErr;
	const bool bKeep = KeepOutFromSites(TEXT("{\"sites\":[{\"kind\":\"prop\",\"x\":-150,\"y\":-100},{\"kind\":\"fuel\",\"x\":-200,\"y\":-200,\"pad_m\":[24,24]}]}"), Keep, KeepErr);
	C.Check(bKeep && Keep.Num() == 2 && FMath::IsNearlyEqual(Keep[0].Z, 6.0, 0.01) && FMath::IsNearlyEqual(Keep[1].Z, 20.97, 0.05), FString::Printf(TEXT("T4 a prop keeps 6 m, a fuel pad its half diagonal and 4 m %s"), *KeepErr));
	auto Within = [](const FHtsEnvInstances& I, const FVector& K)
	{
		int64 Count = 0;
		for (const TPair<FIntPoint, FHtsInstanceFile>& B : I.Blocks)
			for (int32 M = 0; M < B.Value.Names.Num(); ++M)
				for (int32 J = 0; J + 6 < B.Value.Data[M].Num(); J += 7)
					Count += FVector2d::Distance(FVector2d(B.Value.Data[M][J], B.Value.Data[M][J + 1]), FVector2d(K.X, K.Y)) < K.Z;
		return Count;
	};
	const FVector Big(-150.0, -100.0, 40.0);
	FHtsEnvInstances Kept; Place(T, H, Cover, 128, G, Box, { Big }, Kept, Err);
	C.Check(Within(Out, Big) > 10 && Within(Kept, Big) == 0 && Kept.Total > 500, FString::Printf(TEXT("T4 no trunk in a keep-out circle (%lld before, %lld after)"), Within(Out, Big), Within(Kept, Big)));
	for (const TCHAR* Bad : { TEXT(""), TEXT("{"), TEXT("{}"), TEXT("{\"sites\":[{\"kind\":\"prop\",\"x\":1}]}"), TEXT("{\"sites\":[{\"kind\":\"fuel\",\"x\":1,\"y\":2}]}"), TEXT("{\"sites\":[3]}") })
	{
		TArray<FVector> O; FString E;
		C.Check(!KeepOutFromSites(Bad, O, E) && !E.IsEmpty() && E != TEXT("not written") && O.Num() == 0, FString::Printf(TEXT("T4 refused: fixtures '%s'"), Bad));
	}
	TArray<FVector> None; FString NoneErr;
	C.Check(KeepOutFromSites(TEXT("{\"sites\":[]}"), None, NoneErr) && None.Num() == 0, TEXT("T4 a map with no fixtures reads"));

	auto Refused = [&](const TArray<uint16>& Hh, const TArray<uint8>& Cv, int32 Cs, const HtsCorridorRoads::FGroundUse& Gu, const FBox2d& Bx, const TCHAR* What)
	{
		FHtsEnvInstances O; FString E;
		C.Check(!Place(T, Hh, Cv, Cs, Gu, Bx, {}, O, E) && !E.IsEmpty() && E != TEXT("not written") && O.Total == 0, FString::Printf(TEXT("T3 refused: %s"), What));
	};
	TArray<uint16> Short = H; Short.SetNum(100);
	Refused(Short, Cover, 128, G, Box, TEXT("short heights"));
	Refused(H, Cover, 64, G, Box, TEXT("a cover of another size"));
	Refused(H, Cover, 128, HtsCorridorRoads::FGroundUse(), Box, TEXT("no ground-use layer"));
	HtsCorridorRoads::FGroundUse Other = G; Other.X0 += 100.0;
	Refused(H, Cover, 128, Other, Box, TEXT("a ground-use layer of another square"));
	Refused(H, Cover, 128, G, FBox2d(FVector2d(10.0, 10.0), FVector2d(-10.0, -10.0)), TEXT("an inverted box"));
	Refused(H, Cover, 128, G, FBox2d(FVector2d(2000.0, 2000.0), FVector2d(3000.0, 3000.0)), TEXT("a box outside the square"));
}
