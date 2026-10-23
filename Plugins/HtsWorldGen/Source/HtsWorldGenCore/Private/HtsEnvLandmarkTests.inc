// Tests of the landmark placement (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun and the helpers there).

void TestLandmarks(FRun& T, const FString& Work)
{
	IFileManager::Get().MakeDirectory(*Work, true);
	FHtsGeoRef Geo;
	Geo.LandscapeVerts = 129; Geo.LandscapeQuadM = 2.0;                        // 256 m
	auto FlatBase = [](double Z) { TArray<float> B; B.Init(static_cast<float>(Z), 129 * 129); return B; };
	auto Road = [](int32 Uid, double Y0, double Y1, double X0, double X1) { return MakeRoad(Uid, 2, 7.0, { FVector3d(X0, Y0, 50), FVector3d((X0 + X1) * 0.5, (Y0 + Y1) * 0.5, 50), FVector3d(X1, Y1, 50) }); };
	FString Err;
	// ---- sites from lat / lon
	{
		FHtsGeoRef G = Geo;
		const FVector2d In = G.GameToLatLon(FVector2d(10.0, -20.0)), Far = G.GameToLatLon(FVector2d(120.0, 0.0));
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"_note\":\"x\",\"sites\":[{\"name\":\"A\",\"lat\":%.9f,\"lon\":%.9f,\"model\":\"LM_KainchiDham\"},{\"name\":\"Far\",\"lat\":%.9f,\"lon\":%.9f},5,{\"name\":\"NoLat\"},{\"name\":\"B\",\"lat\":%.9f,\"lon\":%.9f}]}"),
			In.X, In.Y, Far.X, Far.Y, In.X, In.Y), *(Work / TEXT("landmarks_test.json")));
		TArray<TPair<FString, FVector2d>> Sites;
		TMap<FString, FString> Models;
		TArray<FString> Outside;
		T.Expect(FHtsEnvGen::LoadLandmarkSites(Work / TEXT("landmarks_test.json"), G, Sites, Models, Outside, Err), TEXT("LM01 landmark sites are read"), Err);
		T.Expect(Sites.Num() == 2 && Outside.Num() == 1 && Outside[0] == TEXT("Far"), TEXT("LM01 two sites inside, one outside the landscape (60 m from the edge), odd entries skipped"), FString::Printf(TEXT("%d inside, %d outside"), Sites.Num(), Outside.Num()));
		T.Expect(Sites.Num() == 2 && std::fabs(Sites[0].Value.X - 10.0) < 0.01 && std::fabs(Sites[0].Value.Y + 20.0) < 0.01, TEXT("LM01 lat / lon become game metres, rounded to two decimals"));
		T.Expect(Models.Num() == 1 && Models[TEXT("A")] == TEXT("LM_KainchiDham"), TEXT("LM01 a site with a model is in the model list, one without is not"));
		FFileHelper::SaveStringToFile(TEXT("{\"x\":1}"), *(Work / TEXT("landmarks_nosites.json")));
		T.Expect(!FHtsEnvGen::LoadLandmarkSites(Work / TEXT("landmarks_nosites.json"), G, Sites, Models, Outside, Err) && Err.Contains(TEXT("sites")), TEXT("LM01 a file without sites: a clear message"), Err);
		T.Expect(!FHtsEnvGen::LoadLandmarkSites(Work / TEXT("nothing.json"), G, Sites, Models, Outside, Err), TEXT("LM01 a missing file: refused"), Err);
	}
	// ---- placement beside a straight road
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 0, -120, 120));
		Net.Reindex();
		TArray<TPair<FString, FVector2d>> Sites;
		Sites.Add(TPair<FString, FVector2d>(TEXT("Temple"), FVector2d(0.0, 40.0)));
		TArray<FHtsLandmarkPlacement> Out;
		TArray<FString> Log;
		T.Expect(FHtsEnvGen::PlaceLandmarks(Sites, TMap<FString, FString>(), Net, Geo, FlatBase(50.0), Out, Log, Err), TEXT("LM02 placement beside a road"), Err);
		T.Expect(Out.Num() == 1, TEXT("LM02 one landmark placed"), Log.Num() ? Log[0] : FString());
		if (Out.Num() == 1)
		{
			const FHtsLandmarkPlacement& L = Out[0];
			// the set-back is the verge (7.2 m), the terrace (16.5 + 3.2 m) and 4 m = 30.9 m, or 6, 14, 26 m more: the score 0.04 x distance from the real site + 0.02 x set-back is lowest at 30.9 + 6 = 36.9 m for a site 40 m from the road
			const double Back = 36.9;
			T.Expect(L.Model == TEXT("KIT_HinduTemple") && std::fabs(L.R - 16.5) < 1e-9, TEXT("LM02 the generic temple: radius 16.5 m"));
			T.Expect(std::fabs(L.Y - Back) < 0.5 && std::fabs(L.X) < 8.0, TEXT("LM02 it stands on the side of the site, set back as far as the score likes best"), FString::Printf(TEXT("at %.1f %.1f, expected y %.1f"), L.X, L.Y, Back));
			T.Near(L.Yaw, -90.0, 6.0, TEXT("LM02 it faces the road"));
			T.Expect(L.Z == 50.0, TEXT("LM02 at the height of the road"));
			T.Expect(FHtsEnvGen::LandmarkClearance(Net, L.X, L.Y, L.R) >= 3.0, TEXT("LM02 the terrace is at least 3 m clear of the verge"), FString::Printf(TEXT("%.2f"), FHtsEnvGen::LandmarkClearance(Net, L.X, L.Y, L.R)));
			T.Expect(FHtsEnvGen::LandmarkClearance(Net, 0.0, 0.0, 16.5) < 0.0, TEXT("LM02 a terrace on the road has a negative gap"));
			const TArray<double> Batch = FHtsEnvGen::LandmarkClearances(Net, { FVector3d(L.X, L.Y, L.R), FVector3d(0.0, 0.0, 16.5) });
			T.Expect(Batch.Num() == 2 && Batch[0] == FHtsEnvGen::LandmarkClearance(Net, L.X, L.Y, L.R) && Batch[1] < 0.0, TEXT("LM02 the batch call gives the same gaps as the single call"));
		}
	}
	// ---- no room between two roads
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, -20, -20, -120, 120));
		Net.Roads.Add(Road(2, 20, 20, -120, 120));
		Net.Reindex();
		TArray<TPair<FString, FVector2d>> Sites;
		Sites.Add(TPair<FString, FVector2d>(TEXT("Squeezed"), FVector2d(0.0, 0.0)));
		TArray<FHtsLandmarkPlacement> Out;
		TArray<FString> Log;
		T.Expect(FHtsEnvGen::PlaceLandmarks(Sites, TMap<FString, FString>(), Net, Geo, FlatBase(50.0), Out, Log, Err), TEXT("LM03 a site between two roads"), Err);
		T.Expect(Out.Num() == 1, TEXT("LM03 the terrace is set back beyond the roads (up to 26 m further): still placed"), Log.Num() ? Log[0] : FString());
		if (Out.Num() == 1) T.Expect(FHtsEnvGen::LandmarkClearance(Net, Out[0].X, Out[0].Y, Out[0].R) >= 3.0, TEXT("LM03 and clear of both"));
		FHtsRoadNetwork Tight;                                                                // a grid of roads every 30 m over the whole landscape: no terrace of 20 m radius fits anywhere
		auto Dense = [](int32 Uid, bool bHoriz, double At) { FHtsRoad R = MakeRoad(Uid, 2, 7.0, {}); for (int32 I = 0; I <= 48; ++I) R.Pts.Add(bHoriz ? FVector3d(-120.0 + 5.0 * I, At, 50.0) : FVector3d(At, -120.0 + 5.0 * I, 50.0)); return R; };
		for (int32 K = -4; K <= 4; ++K) { Tight.Roads.Add(Dense(100 + K, true, 30.0 * K)); Tight.Roads.Add(Dense(200 + K, false, 30.0 * K)); }
		Tight.Reindex();
		FHtsEnvGen::PlaceLandmarks(Sites, TMap<FString, FString>(), Tight, Geo, FlatBase(50.0), Out, Log, Err);
		T.Expect(Out.Num() == 0 && Log.Num() == 1 && Log[0].Contains(TEXT("left out")), TEXT("LM03 a site in a box of roads that is too small is left out, with a message"), Log.Num() ? Log[0] : FString(TEXT("no log")));
	}
	// ---- earthwork decides the side; models decide the size
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 0, -120, 120));
		Net.Reindex();
		TArray<float> Hill;
		Hill.SetNumUninitialized(129 * 129);
		for (int32 R = 0; R < 129; ++R) for (int32 C = 0; C < 129; ++C) Hill[R * 129 + C] = (-128.0 + R * 2.0) > 0.0 ? 62.0f : 50.0f;     // 12 m higher on the +y side
		TArray<TPair<FString, FVector2d>> Sites;
		Sites.Add(TPair<FString, FVector2d>(TEXT("Temple"), FVector2d(0.0, 40.0)));
		TArray<FHtsLandmarkPlacement> Out;
		TArray<FString> Log;
		FHtsEnvGen::PlaceLandmarks(Sites, TMap<FString, FString>(), Net, Geo, Hill, Out, Log, Err);
		T.Expect(Out.Num() == 1 && Out[0].Y < 0.0, TEXT("LM04 the site is on the high side, the terrace goes to the low side: less earthwork wins over distance"), Out.Num() ? FString::Printf(TEXT("y %.1f"), Out[0].Y) : FString(TEXT("none")));
		TMap<FString, FString> Models;
		Models.Add(TEXT("Own"), TEXT("LM_KainchiDham"));
		Models.Add(TEXT("Odd"), TEXT("SomethingElse"));
		Sites.Reset();
		Sites.Add(TPair<FString, FVector2d>(TEXT("LM_KainchiDham"), FVector2d(-60.0, 40.0)));
		Sites.Add(TPair<FString, FVector2d>(TEXT("Own"), FVector2d(0.0, 40.0)));
		Sites.Add(TPair<FString, FVector2d>(TEXT("Odd"), FVector2d(60.0, 40.0)));
		FHtsEnvGen::PlaceLandmarks(Sites, Models, Net, Geo, FlatBase(50.0), Out, Log, Err);
		T.Expect(Out.Num() == 3 && Out[0].R == 13.0 && Out[0].Model == TEXT("LM_KainchiDham") && Out[1].R == 13.0 && Out[1].Model == TEXT("LM_KainchiDham") && Out[2].R == 16.5 && Out[2].Model == TEXT("SomethingElse"),
			TEXT("LM04 Kainchi Dham has its own size (11 m + 2), a site that names that model gets it, an unknown model gets the size of the generic temple"));
	}
	// ---- the files
	{
		TArray<TPair<FString, FVector2d>> Sites;
		Sites.Add(TPair<FString, FVector2d>(TEXT("LM_KainchiDham"), FVector2d(1014.8, 2979.1)));
		Sites.Add(TPair<FString, FVector2d>(TEXT("Jageshwar"), FVector2d(2806.32, -1778.5)));
		TMap<FString, FString> Models;
		Models.Add(TEXT("LM_KainchiDham"), TEXT("LM_KainchiDham"));
		const FString A = Work / TEXT("sites_text.json"), B = Work / TEXT("models_text.json"), C = Work / TEXT("placements_text.json");
		T.Expect(FHtsEnvGen::SaveLandmarkSites(Sites, Models, A, B, Err), TEXT("LM05 sites written"), Err);
		FString Text;
		FFileHelper::LoadFileToString(Text, *A);
		T.Expect(Text == TEXT("{\n \"LM_KainchiDham\": [\n  1014.8,\n  2979.1\n ],\n \"Jageshwar\": [\n  2806.32,\n  -1778.5\n ]\n}"), TEXT("LM05 the sites file has the text of json.dump(indent=1)"), Text);
		FFileHelper::LoadFileToString(Text, *B);
		T.Expect(Text == TEXT("{\n \"LM_KainchiDham\": \"LM_KainchiDham\"\n}"), TEXT("LM05 the models file too"), Text);
		TArray<FHtsLandmarkPlacement> Placed;
		FHtsLandmarkPlacement L; L.Name = TEXT("LM_KainchiDham"); L.Model = TEXT("LM_KainchiDham"); L.X = 1001.934; L.Y = 3034.12; L.Z = 153.6; L.Yaw = -54.449; L.R = 13.0; L.Road = TEXT(""); L.RoadDist = 56.5;
		Placed.Add(L);
		T.Expect(FHtsEnvGen::SaveLandmarkPlacements(Placed, C, Err), TEXT("LM05 placements written"), Err);
		FFileHelper::LoadFileToString(Text, *C);
		T.Expect(Text == TEXT("[\n {\n  \"name\": \"LM_KainchiDham\",\n  \"model\": \"LM_KainchiDham\",\n  \"x\": 1001.93,\n  \"y\": 3034.12,\n  \"z\": 153.6,\n  \"yaw\": -54.4,\n  \"r\": 13.0,\n  \"road\": \"\",\n  \"road_dist\": 56.5\n }\n]"),
			TEXT("LM05 the placements file has the text of json.dump(indent=1)"), Text);
		TArray<FHtsLandmarkPlacement> Back;
		T.Expect(FHtsEnvGen::LoadLandmarkPlacements(C, Back, Err) && Back.Num() == 1 && Back[0].Name == TEXT("LM_KainchiDham") && Back[0].R == 13.0, TEXT("LM05 and read back"), Err);
		T.Expect(!FHtsEnvGen::LoadLandmarkPlacements(A, Back, Err), TEXT("LM05 a file that is not a list: refused"), Err);
		Placed.Reset();
		T.Expect(FHtsEnvGen::SaveLandmarkPlacements(Placed, C, Err), TEXT("LM05 an empty list is written"));
		FFileHelper::LoadFileToString(Text, *C);
		T.Expect(Text == TEXT("[]"), TEXT("LM05 as []"), Text);
	}
	// ---- break attempts
	{
		TArray<TPair<FString, FVector2d>> Sites;
		Sites.Add(TPair<FString, FVector2d>(TEXT("X"), FVector2d(0.0, 0.0)));
		TArray<FHtsLandmarkPlacement> Out;
		TArray<FString> Log;
		FHtsRoadNetwork Empty;
		T.Expect(!FHtsEnvGen::PlaceLandmarks(Sites, TMap<FString, FString>(), Empty, Geo, FlatBase(50.0), Out, Log, Err) && Err.Contains(TEXT("no points")), TEXT("LM06 no roads: refused with a message"), Err);
		T.Expect(FHtsEnvGen::PlaceLandmarks(TArray<TPair<FString, FVector2d>>(), TMap<FString, FString>(), Empty, Geo, FlatBase(50.0), Out, Log, Err) && Out.Num() == 0, TEXT("LM06 no sites: nothing to do, no failure"), Err);
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 0, -120, 120));
		Net.Roads.Add(MakeRoad(2, 2, 7.0, {}));
		Net.Roads.Add(MakeRoad(3, 2, 7.0, { FVector3d(5, 5, 50) }));
		Net.Roads.Add(MakeRoad(4, 2, 7.0, { FVector3d(5, 5, 50), FVector3d(5, 5, 50), FVector3d(5, 5, 50) }));
		Net.Reindex();
		T.Expect(!FHtsEnvGen::PlaceLandmarks(Sites, TMap<FString, FString>(), Net, Geo, TArray<float>(), Out, Log, Err) && Err.Contains(TEXT("natural heights")), TEXT("LM06 heights of the wrong size: refused"), Err);
		TArray<TPair<FString, FVector2d>> Odd;
		Odd.Add(TPair<FString, FVector2d>(TEXT("Far away"), FVector2d(1e9, -1e9)));
		Odd.Add(TPair<FString, FVector2d>(TEXT("On the road"), FVector2d(0.0, 0.0)));
		Odd.Add(TPair<FString, FVector2d>(TEXT("At the one point road"), FVector2d(5.0, 5.0)));
		T.Expect(FHtsEnvGen::PlaceLandmarks(Odd, TMap<FString, FString>(), Net, Geo, FlatBase(50.0), Out, Log, Err), TEXT("LM06 sites far away, on the road and at roads of no, one and repeated points: no crash"), Err);
		T.Expect(FHtsEnvGen::LandmarkClearance(Empty, 0.0, 0.0, 10.0) > 1e8, TEXT("LM06 with no road the gap is huge"));
	}
}
