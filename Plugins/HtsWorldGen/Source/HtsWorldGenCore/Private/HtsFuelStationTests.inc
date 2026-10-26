// Tests of the fuel stations (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun, MakeRoad and the helpers there). Rule of the producer: the test comes first.

void TestFuelStations(FRun& T, const FString& Work)
{
	IFileManager::Get().MakeDirectory(*Work, true);
	FHtsGeoRef Geo;
	Geo.LandscapeVerts = 513; Geo.LandscapeQuadM = 2.0;                        // 1024 m
	const int32 Ls = Geo.LandscapeVerts;
	const auto Heights = [&](TFunction<double(double, double)> H)
	{
		TArray<float> B; B.SetNumUninitialized(Ls * Ls);
		for (int32 J = 0; J < Ls; ++J) for (int32 I = 0; I < Ls; ++I) B[J * Ls + I] = static_cast<float>(H(Geo.LandscapeCornerM() + I * Geo.LandscapeQuadM, Geo.LandscapeCornerM() + J * Geo.LandscapeQuadM));
		return B;
	};
	const auto Flat = [&](double Z) { return Heights([Z](double, double) { return Z; }); };
	// a straight road along x at height Y0 with a point every 5 m; class 0 = NH, 7 m wide
	const auto Road = [](int32 Uid, int32 Cls, double Width, double Y0, double Z, double X0 = -400.0, double X1 = 400.0)
	{
		FHtsRoad R = MakeRoad(Uid, Cls, Width, {});
		for (double X = X0; X <= X1 + 1e-9; X += 5.0) R.Pts.Add(FVector3d(X, Y0, Z));
		return R;
	};
	FHtsFuelKit Kit;
	const auto AddVariant = [&Kit](const TCHAR* Name, const TCHAR* Kind, int32 Bays, double X0, double X1, double Rear, double Front)
	{
		FHtsFuelVariant V; V.Name = Name; V.Kind = Kind; V.Bays = Bays; V.XMin = X0; V.XMax = X1; V.Rear = Rear; V.Front = Front; Kit.Variants.Add(V.Name, V);
	};
	AddVariant(TEXT("town_2"), TEXT("town"), 2, -12, 12, -12, 12);
	AddVariant(TEXT("town_4"), TEXT("town"), 4, -18, 18, -12, 12);
	AddVariant(TEXT("hill_2"), TEXT("hill"), 2, -12, 12, -12, 12);
	AddVariant(TEXT("highway_4"), TEXT("highway"), 4, -18, 42, -18, 18);
	FString Err;
	TArray<FString> Log;

	// ---- sites from an OSM extract
	{
		const FVector2d In = Geo.GameToLatLon(FVector2d(100.0, -50.0)), Far = Geo.GameToLatLon(FVector2d(5000.0, 0.0)), Edge = Geo.GameToLatLon(FVector2d(-480.0, 0.0));
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"version\":0.6,\"elements\":[\n{\"type\":\"node\",\"id\":4001,\"lat\":%.9f,\"lon\":%.9f,\"tags\":{\"amenity\":\"fuel\"}},\n{\"type\":\"node\",\"id\":4002,\"lat\":%.9f,\"lon\":%.9f,\"tags\":{\"amenity\":\"fuel\"}},\n"
			"{\"type\":\"node\",\"id\":4003,\"lat\":%.9f,\"lon\":%.9f,\"tags\":{\"amenity\":\"restaurant\"}},\n{\"type\":\"way\",\"id\":4004,\"tags\":{\"amenity\":\"fuel\"}},\n{\"type\":\"node\",\"id\":4005,\"tags\":{\"amenity\":\"fuel\"}},\n"
			"{\"type\":\"node\",\"id\":4006,\"lat\":%.9f,\"lon\":%.9f,\"tags\":{\"amenity\":\"fuel\"}},7]}"), In.X, In.Y, Far.X, Far.Y, In.X, In.Y, Edge.X, Edge.Y), *(Work / TEXT("fuel_pois.json")));
		TArray<FHtsFuelSite> Sites; int32 Outside = 0;
		T.Expect(FHtsFuel::LoadSites(Work / TEXT("fuel_pois.json"), Geo, Sites, Outside, Err), TEXT("FU01 fuel sites are read"), Err);
		T.Expect(Sites.Num() == 1 && Outside == 2, TEXT("FU01 one node inside; one far away and one 44 m from the edge of the landscape are outside; a restaurant, a way, a node without a position and a number are skipped"),
			FString::Printf(TEXT("%d inside, %d outside"), Sites.Num(), Outside));
		if (Sites.Num() == 1) T.Expect(Sites[0].OsmId == 4001 && std::fabs(Sites[0].X - 100.0) < 0.01 && std::fabs(Sites[0].Y + 50.0) < 0.01, TEXT("FU01 the id and the game position (lat / lon to metres)"));
		FFileHelper::SaveStringToFile(TEXT("{\"x\":1}"), *(Work / TEXT("fuel_pois_bad.json")));
		T.Expect(!FHtsFuel::LoadSites(Work / TEXT("fuel_pois_bad.json"), Geo, Sites, Outside, Err) && Err.Contains(TEXT("elements")), TEXT("FU01 a file without elements: a clear message"), Err);
		T.Expect(!FHtsFuel::LoadSites(Work / TEXT("fuel_pois_missing.json"), Geo, Sites, Outside, Err), TEXT("FU01 a missing file: refused"), Err);
	}
	// ---- the kit
	{
		FFileHelper::SaveStringToFile(TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":4,\"x_min\":-18,\"x_max\":18,\"rear_m\":-12,\"front_m\":12,\"pieces\":[{\"piece\":\"FS_Island_6m\",\"x\":1.5,\"y\":0.0,\"z\":0.19,\"yaw\":90},{\"piece\":\"FS_Kerb_6m\",\"x\":-3,\"y\":13}]},\"b\":{\"kind\":\"highway\",\"bays\":6,\"x_min\":-18,\"x_max\":42,\"rear_m\":-18,\"front_m\":18}}}"), *(Work / TEXT("fuel_kit.json")));
		FHtsFuelKit K;
		T.Expect(FHtsFuel::LoadKit(Work / TEXT("fuel_kit.json"), K, Err) && K.Variants.Num() == 2, TEXT("FU02 the kit file is read"), Err);
		if (const FHtsFuelVariant* V = K.Variants.Find(TEXT("b"))) T.Expect(V->Bays == 6 && V->Kind == TEXT("highway") && V->XMax == 42.0 && V->Front == 18.0 && V->Rear == -18.0, TEXT("FU02 the extents of a variant"));
		else T.Expect(false, TEXT("FU02 variant b exists"));
		if (const FHtsFuelVariant* A = K.Variants.Find(TEXT("a"))) T.Expect(A->Pieces.Num() == 2 && A->Pieces[0].Piece == TEXT("FS_Island_6m") && A->Pieces[0].Z == 0.19 && A->Pieces[0].Yaw == 90.0 && A->Pieces[1].Y == 13.0 && A->Pieces[1].Yaw == 0.0, TEXT("FU02 the pieces of a variant (z and yaw optional)"));
		else T.Expect(false, TEXT("FU02 variant a exists"));
		const TCHAR* Bad[] = { TEXT("{}"), TEXT("{\"variants\":{}}"), TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":4,\"x_min\":-18,\"x_max\":18,\"rear_m\":-12}}}"),
			TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":0,\"x_min\":-18,\"x_max\":18,\"rear_m\":-12,\"front_m\":12}}}"), TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":4,\"x_min\":18,\"x_max\":-18,\"rear_m\":-12,\"front_m\":12}}}"),
			TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":4,\"x_min\":-18,\"x_max\":18,\"rear_m\":12,\"front_m\":-12}}}"), TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":4,\"x_min\":-18,\"x_max\":18,\"rear_m\":-12,\"front_m\":12,\"pieces\":[{\"piece\":\"../x\",\"x\":1,\"y\":2}]}}}"), TEXT("{\"variants\":{\"a\":{\"kind\":\"town\",\"bays\":4,\"x_min\":-18,\"x_max\":18,\"rear_m\":-12,\"front_m\":12,\"pieces\":[{\"piece\":\"P\",\"x\":\"1\",\"y\":2}]}}}"), TEXT("not json") };
		for (int32 I = 0; I < UE_ARRAY_COUNT(Bad); ++I)
		{
			FFileHelper::SaveStringToFile(Bad[I], *(Work / TEXT("fuel_kit_bad.json")));
			T.Expect(!FHtsFuel::LoadKit(Work / TEXT("fuel_kit_bad.json"), K, Err) && !Err.IsEmpty(), FString::Printf(TEXT("FU02 bad kit file %d refused"), I), Err);
		}
	}
	// ---- a station beside a straight highway
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 7.0, 0.0, 50.0));
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 4001, 0.0, 60.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		T.Expect(FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err), TEXT("FU03 placement beside a highway"), Err);
		T.Expect(Out.Num() == 1, TEXT("FU03 one station placed"), Log.Num() ? Log[0] : FString());
		if (Out.Num() == 1)
		{
			const FHtsFuelStation& S = Out[0];
			T.Expect(S.Id == TEXT("FS_4001") && S.OsmId == 4001, TEXT("FU03 the id is made of the OSM id"));
			T.Expect(S.Variant == TEXT("highway_4") && S.Kind == TEXT("highway"), TEXT("FU03 a national highway gets the truck variant"), S.Variant);
			T.Expect(S.Side == 1 && S.Y > 0.0, TEXT("FU03 on the side of the real site"), FString::Printf(TEXT("origin y %.1f"), S.Y));
			T.Near(S.Yaw, 0.0, 0.01, TEXT("FU03 facing the road (the engine -Y axis points at it)"));
			T.Expect(S.Z == 50.0, TEXT("FU03 level with the road"));
			const double FrontGap = S.Y - S.Front - (3.5 + 1.5 + 2.2);                  // origin to the verge, less the front of the pad
			T.Expect(FrontGap >= FHtsFuel::SetbackM - 1e-6, TEXT("FU03 the front edge of the pad is at least the set-back from the verge"), FString::Printf(TEXT("%.2f"), FrontGap));
			T.Expect(S.Gap >= 0.8 && std::fabs(S.Gap - FHtsFuel::PadClearance(Net, S)) < 1e-9, TEXT("FU03 every flat disc of the pad is clear of the road verge (recomputed gap equals the stored one)"), FString::Printf(TEXT("%.2f"), S.Gap));
			T.Expect(FHtsFuel::PadClearance(Net, S) > 0.0, TEXT("FU03 no lane is covered"));
			const FVector2d Front = FHtsFuel::ToWorld(S, 0.0, S.Front);
			T.Expect(Front.Y > 3.5 + 1.5 + 2.2, TEXT("FU03 the middle of the front edge is beside the road, not on it"), FString::Printf(TEXT("y %.1f"), Front.Y));
			T.Expect(std::fabs(S.PriceMultiplier - 1.0) < 0.2 && S.PriceMultiplier >= 1.0, TEXT("FU03 the price multiplier is near 1 on the plain"), FString::Printf(TEXT("%.3f"), S.PriceMultiplier));
			TArray<FVector2d> Discs;
			FHtsFuel::PadDiscs(S, Discs);
			T.Expect(Discs.Num() == 10 * 6, TEXT("FU03 the 60 x 36 m pad is covered by 10 x 6 discs on a 6 m grid"), FString::Printf(TEXT("%d"), Discs.Num()));
		}
		// the same input twice gives the same stations
		TArray<FHtsFuelStation> Again; TArray<FString> Log2;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Again, Log2, Err);
		T.Expect(Again.Num() == Out.Num() && (Out.Num() == 0 || (Again[0].X == Out[0].X && Again[0].Y == Out[0].Y && Again[0].Variant == Out[0].Variant)), TEXT("FU03 deterministic: the same stations twice"));
		// the other side of the road
		Sites[0].Y = -60.0;
		TArray<FHtsFuelStation> Other;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Other, Log2, Err);
		if (Other.Num() == 1) { T.Expect(Other[0].Side == -1 && Other[0].Y < 0.0, TEXT("FU03 a site south of the road gets a station south of it")); T.Near(std::fabs(Other[0].Yaw), 180.0, 0.01, TEXT("FU03 and it faces north: yaw 180 (or -180)")); }
		else T.Expect(false, TEXT("FU03 a station south of the road"));
	}
	// ---- smaller roads and the hills choose smaller variants
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 3, 3.75, 0.0, 50.0));
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 5001, 0.0, 40.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err);
		T.Expect(Out.Num() == 1 && Out[0].Variant == TEXT("town_2"), TEXT("FU04 a district road gets the two-bay town station"), Out.Num() ? Out[0].Variant : TEXT("none"));
		FHtsRoadNetwork High;
		High.Roads.Add(Road(1, 0, 7.0, 0.0, 200.0));                       // 2000 m real altitude (z x 10)
		High.Reindex();
		Out.Reset();
		FHtsFuel::Place(Sites, Kit, High, Geo, Flat(200.0), Out, Log, Err);
		T.Expect(Out.Num() == 1 && Out[0].Variant == TEXT("hill_2"), TEXT("FU04 above 1500 m real altitude: the hill station"), Out.Num() ? Out[0].Variant : TEXT("none"));
		if (Out.Num() == 1) T.Near(Out[0].PriceMultiplier, 1.06, 1e-9, TEXT("FU04 the price multiplier grows 3 % per 1000 m of real altitude"));
		if (Out.Num() == 1) T.Near(Out[0].RealAltM, 2000.0, 1e-6, TEXT("FU04 the real altitude is z x 10"));
	}
	// ---- no room: a grid of roads 40 m apart; the only variant is the 60 x 36 m truck stop
	{
		FHtsFuelKit Big;
		Big.Variants.Add(TEXT("highway_4"), Kit.Variants[TEXT("highway_4")]);
		FHtsRoadNetwork Net;
		int32 Uid = 1;
		for (double Y = -440.0; Y <= 440.0; Y += 40.0) Net.Roads.Add(Road(Uid++, 0, 7.0, Y, 50.0, -440.0, 440.0));
		for (double X = -440.0; X <= 440.0; X += 40.0)
		{
			FHtsRoad R = MakeRoad(Uid++, 0, 7.0, {});
			for (double Y = -440.0; Y <= 440.0 + 1e-9; Y += 5.0) R.Pts.Add(FVector3d(X, Y, 50.0));
			Net.Roads.Add(R);
		}
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 6001, 20.0, 20.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		T.Expect(FHtsFuel::Place(Sites, Big, Net, Geo, Flat(50.0), Out, Log, Err), TEXT("FU05 a site with no room is not an error"), Err);
		T.Expect(Out.Num() == 0, TEXT("FU05 a station that would cover a road is left out"), FString::Printf(TEXT("%d placed"), Out.Num()));
		T.Expect(Log.Num() == 1 && Log[0].Contains(TEXT("6001")), TEXT("FU05 the log says which site was left out"), Log.Num() ? Log[0] : FString());
	}
	// ---- two roads: whatever is placed never touches either
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 7.0, -15.0, 50.0));
		Net.Roads.Add(Road(2, 0, 7.0, 15.0, 50.0));
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 7001, 0.0, 0.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err);
		T.Expect(Out.Num() == 1 && FHtsFuel::PadClearance(Net, Out[0]) >= 0.8, TEXT("FU06 between two roads the station goes to the far side of one of them and covers neither"), Out.Num() ? FString::Printf(TEXT("gap %.2f at %.1f %.1f"), FHtsFuel::PadClearance(Net, Out[0]), Out[0].X, Out[0].Y) : TEXT("none"));
	}
	// ---- the ground: a steep slope is refused, a gentle one accepted
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 3, 3.75, 0.0, 50.0));
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 8001, 0.0, 40.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Heights([](double, double Y) { return 50.0 + 0.9 * std::fabs(Y); }), Out, Log, Err);                      // 42 degrees up from the road
		T.Expect(Out.Num() == 0 && Log.Num() == 1, TEXT("FU07 a very steep slope: no earthwork this big, the site is left out"), Out.Num() ? FString::Printf(TEXT("placed at %.1f"), Out[0].Y) : TEXT("none"));
		Out.Reset();
		FHtsFuel::Place(Sites, Kit, Net, Geo, Heights([](double, double Y) { return 50.0 + 0.05 * std::fabs(Y); }), Out, Log, Err);
		T.Expect(Out.Num() == 1, TEXT("FU07 a gentle slope (3 degrees): accepted"), Log.Num() ? Log[0] : FString());
	}
	// ---- the files
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 7.0, 0.0, 50.0));
		Net.Roads[0].Ref = TEXT("NH 109");
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 4001, 0.0, 60.0, 29.9, 79.3 }); Sites.Add({ 4002, 120.0, -70.0, 29.8, 79.4 });
		TArray<FHtsFuelStation> Out;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err);
		T.Expect(Out.Num() == 2, TEXT("FU08 two stations to write"));
		T.Expect(FHtsFuel::SaveStations(Out, Work / TEXT("fuel_stations.json"), Err), TEXT("FU08 the station records are written"), Err);
		TArray<FHtsFuelStation> Back;
		T.Expect(FHtsFuel::LoadStations(Work / TEXT("fuel_stations.json"), Back, Err) && Back.Num() == Out.Num(), TEXT("FU08 and read back"), Err);
		if (Back.Num() == 2 && Out.Num() == 2)
		{
			const FHtsFuelStation &A = Out[1], &B = Back[1];
			T.Expect(A.Id == B.Id && A.Variant == B.Variant && A.Kind == B.Kind && A.Bays == B.Bays && A.OsmId == B.OsmId && A.Road == B.Road && A.Side == B.Side, TEXT("FU08 the identity survives the file"));
			T.Expect(std::fabs(A.X - B.X) < 0.006 && std::fabs(A.Y - B.Y) < 0.006 && std::fabs(A.Z - B.Z) < 0.006 && std::fabs(A.Yaw - B.Yaw) < 0.06 && std::fabs(A.PriceMultiplier - B.PriceMultiplier) < 0.0006, TEXT("FU08 the numbers survive the file (2 decimals, yaw 1)"));
			T.Expect(std::fabs(A.Lat - B.Lat) < 1e-6 && std::fabs(A.Lon - B.Lon) < 1e-6 && std::fabs(A.Front - B.Front) < 1e-9 && std::fabs(A.XMax - B.XMax) < 1e-9, TEXT("FU08 the real position and the pad extents survive"));
		}
		T.Expect(FHtsFuel::SavePads(Out, Work / TEXT("fuel_pads.json"), Err), TEXT("FU08 the disc file is written"), Err);
		TArray<FHtsLandmarkPlacement> Pads;
		T.Expect(FHtsEnvGen::LoadLandmarkPlacements(Work / TEXT("fuel_pads.json"), Pads, Err), TEXT("FU08 the landmark reader reads the disc file (the carve and forest stages use it)"), Err);
		int32 Expected = 0;
		for (const FHtsFuelStation& S : Out) { TArray<FVector2d> D; FHtsFuel::PadDiscs(S, D); Expected += D.Num(); }
		T.Expect(Pads.Num() == Expected && Expected > 0, TEXT("FU08 one entry per disc"), FString::Printf(TEXT("%d of %d"), Pads.Num(), Expected));
		if (Pads.Num() > 0)
		{
			T.Expect(Pads[0].R == FHtsFuel::DiscR && Pads[0].Z == 50.0, TEXT("FU08 each disc: radius 2 m (flat 5.2 m with the carve extra), at the level of the road"));
			bool bAllClear = true;
			for (const FHtsLandmarkPlacement& P : Pads) bAllClear = bAllClear && FHtsEnvGen::LandmarkClearance(Net, P.X, P.Y, P.R) >= 0.8 - 1e-9;
			T.Expect(bAllClear, TEXT("FU08 every disc of the file is at least 0.8 m clear of the verge, measured with the landmark tool's own clearance"));
		}
		TArray<FHtsFuelStation> Dummy;
		FFileHelper::SaveStringToFile(TEXT("{\"stations\":[{\"id\":\"x\"}]}"), *(Work / TEXT("fuel_stations_bad.json")));
		T.Expect(!FHtsFuel::LoadStations(Work / TEXT("fuel_stations_bad.json"), Dummy, Err) && !Err.IsEmpty(), TEXT("FU08 a station record without its numbers is refused"), Err);
		T.Expect(!FHtsFuel::LoadStations(Work / TEXT("fuel_stations_missing.json"), Dummy, Err), TEXT("FU08 a missing file is refused"), Err);
	}
	// ---- breaks
	{
		FHtsRoadNetwork Empty;
		Empty.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 9001, 0.0, 0.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		T.Expect(!FHtsFuel::Place(Sites, Kit, Empty, Geo, Flat(50.0), Out, Log, Err) && Err.Contains(TEXT("road")), TEXT("FU09 a network without roads: refused with the reason"), Err);
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 7.0, 0.0, 50.0));
		Net.Reindex();
		TArray<float> Short; Short.Init(50.0f, 100);
		T.Expect(!FHtsFuel::Place(Sites, Kit, Net, Geo, Short, Out, Log, Err) && Err.Contains(TEXT("heights")), TEXT("FU09 a height field of the wrong size: refused"), Err);
		T.Expect(!FHtsFuel::Place(Sites, FHtsFuelKit(), Net, Geo, Flat(50.0), Out, Log, Err) && Err.Contains(TEXT("kit")), TEXT("FU09 an empty kit: refused"), Err);
		Sites.Reset();
		T.Expect(FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err) && Out.Num() == 0, TEXT("FU09 no sites: no stations, no error"), Err);
		Sites.Add({ 9002, 400.0, 0.0, 0.0, 0.0 }); Sites.Add({ 9002, 400.0, 0.0, 0.0, 0.0 });
		T.Expect(FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err) && Out.Num() == 1, TEXT("FU09 the same OSM node twice gives one station"), FString::Printf(TEXT("%d"), Out.Num()));
	}
	// ---- the carve and the forest stages read the discs next to the landmarks
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(Road(1, 0, 7.0, 0.0, 50.0));
		Net.Reindex();
		TArray<FHtsFuelSite> Sites; Sites.Add({ 4001, 0.0, 60.0, 0.0, 0.0 });
		TArray<FHtsFuelStation> Out;
		FHtsFuel::Place(Sites, Kit, Net, Geo, Flat(50.0), Out, Log, Err);
		const FString Gen = Work / TEXT("gen_fuel");
		IFileManager::Get().MakeDirectory(*Gen, true);
		T.Expect(Out.Num() == 1 && FHtsFuel::SavePads(Out, Gen / TEXT("fuel_pads.json"), Err), TEXT("FU10 a disc file to read"), Err);
		FFileHelper::SaveStringToFile(TEXT("[{\"name\":\"A\",\"model\":\"m\",\"x\":10.0,\"y\":20.0,\"z\":30.0,\"yaw\":0.0,\"r\":5.0},{\"name\":\"B\",\"model\":\"m\",\"x\":-10.0,\"y\":20.0,\"z\":30.0,\"yaw\":0.0,\"r\":5.0}]"), *(Gen / TEXT("landmark_placements.json")));
		int32 Expected = 2;
		if (Out.Num() == 1) { TArray<FVector2d> D; FHtsFuel::PadDiscs(Out[0], D); Expected += D.Num(); }
		FHtsCarveInputs In;
		T.Expect(In.LoadDirectory(Gen, Err), TEXT("FU10 the carve inputs of a folder with landmarks and fuel pads"), Err);
		T.Expect(In.Landmarks.Num() == Expected, TEXT("FU10 the carve stage flattens the landmarks AND the discs of the pads"), FString::Printf(TEXT("%d of %d"), In.Landmarks.Num(), Expected));
		if (In.Landmarks.Num() == Expected && Expected > 2) T.Expect(In.Landmarks[0].Name == TEXT("A") && In.Landmarks[2].Z == 50.0 && In.Landmarks[2].R == FHtsFuel::DiscR, TEXT("FU10 the landmarks first, then the discs at the level of the road"));
		FString RoadsFile = Gen / TEXT("roads.json");
		T.Expect(Net.SaveJson(RoadsFile, Err), TEXT("FU10 a road file for the forest layers"), Err);
		FHtsEnvLayers L;
		T.Expect(L.LoadAll(RoadsFile, Gen, FString(), Err), TEXT("FU10 the environment layers of the folder"), Err);
		T.Expect(L.Landmarks.Num() == Expected, TEXT("FU10 the forest stage keeps the discs of the pads free like the landmarks"), FString::Printf(TEXT("%d of %d"), L.Landmarks.Num(), Expected));
		IFileManager::Get().Delete(*(Gen / TEXT("fuel_pads.json")), false, true, true);
		FHtsCarveInputs In2;
		T.Expect(In2.LoadDirectory(Gen, Err) && In2.Landmarks.Num() == 2, TEXT("FU10 without a disc file only the landmarks are read: nothing changes for a map without fuel stations"), Err);
	}
}
