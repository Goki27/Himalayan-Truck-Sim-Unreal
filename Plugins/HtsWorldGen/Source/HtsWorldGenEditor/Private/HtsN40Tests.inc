// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests): N40 of the 19:1 generator measured against OpenStreetMap (directive 2026-10-29, Phase 2; register F-03).
// Before: N40 compared the prepared network with the network it was prepared from (already thinned by the data step), so a road the data step dropped was never "missing".

void N40Baseline(FChecks& C, const FString& Work)
{
	const FString File = Work / TEXT("n40_roads.json");
	// three OSM ways near the Kumaon origin: A tertiary (kept by the data step), B unclassified (dropped by the data step), F a footway (no road)
	const FString Json = TEXT("{\"version\":0.6,\"elements\":[")
		TEXT("{\"type\":\"way\",\"id\":11,\"tags\":{\"highway\":\"tertiary\"},\"geometry\":[{\"lat\":29.600,\"lon\":79.880},{\"lat\":29.600,\"lon\":79.890}]},")
		TEXT("{\"type\":\"way\",\"id\":3000000000,\"tags\":{\"highway\":\"unclassified\"},\"geometry\":[{\"lat\":29.610,\"lon\":79.880},{\"lat\":29.610,\"lon\":79.890}]},")
		TEXT("{\"type\":\"way\",\"id\":13,\"tags\":{\"highway\":\"footway\"},\"geometry\":[{\"lat\":29.620,\"lon\":79.880},{\"lat\":29.620,\"lon\":79.890}]}]}");
	FFileHelper::SaveStringToFile(Json, *File);
	const FHtsGeoRef Geo;                                         // Kumaon origin, 19:1
	FHtsRoadNetwork Osm; FString Err;
	const bool bLoaded = HtsLoadOsmBaseline(File, Geo, Osm, Err);
	C.Check(bLoaded && Osm.Roads.Num() == 2, FString::Printf(TEXT("N40-1 the OSM baseline holds the drivable ways only (%s, %d roads)"), *Err, Osm.Roads.Num()));
	if (!bLoaded || Osm.Roads.Num() != 2) return;
	const FVector2d Want = Geo.LatLonToGame(29.600, 79.880);
	C.Check(Osm.Roads[0].WayId == 11 && Osm.Roads[1].WayId == 3000000000ll && FVector2d(Osm.Roads[0].Pts[0].X - Want.X, Osm.Roads[0].Pts[0].Y - Want.Y).Size() < 1e-9, TEXT("N40-1 way ids (also above 2^31) and positions through the map's georef"));
	C.Check(Osm.Roads[0].Cls == FHtsRoadClasses::FromHighway(TEXT("tertiary")) && Osm.Roads[1].Cls == FHtsRoadClasses::FromHighway(TEXT("unclassified")), TEXT("N40-1 classes from the highway tag"));
	// the "prepared network" and the "input network" both hold A only: the data step had already dropped B
	FHtsRoadNetwork Kept; Kept.Roads.Add(Osm.Roads[0]); Kept.Reindex();
	auto N40Of = [](const FHtsAcceptanceReport& R) { for (const FHtsTestResult& T : R.Tests) if (T.Id == TEXT("N40")) return T; return FHtsTestResult(); };
	FHtsAcceptanceInputs Old; Old.Net = &Kept; Old.Source = &Kept;
	FHtsAcceptanceReport RO; FHtsAcceptance::Run(Old, RO, nullptr);
	const FHtsTestResult TO = N40Of(RO);
	C.Check(TO.Id == TEXT("N40") && TO.Value == 0.0, TEXT("N40-2 against the thinned input network the dropped road is invisible (the old baseline)"));
	FHtsAcceptanceInputs New = Old; New.OsmSource = &Osm;
	FHtsAcceptanceReport RN; FHtsAcceptance::Run(New, RN, nullptr);
	const FHtsTestResult TN = N40Of(RN);
	const double BLen = Osm.Roads[1].Length();
	C.Check(TN.Id == TEXT("N40") && !TN.bPass && FMath::Abs(TN.Value - BLen) <= 12.0, FString::Printf(TEXT("N40-3 against OSM the dropped way is missing: %.1f m of %.1f m"), TN.Value, BLen));
	C.Check(TN.Name.Contains(TEXT("OpenStreetMap")), FString::Printf(TEXT("N40-3 the test says which baseline it used (%s)"), *TN.Name));
	// break: a missing file, a file that is not an extract
	FHtsRoadNetwork X;
	C.Check(!HtsLoadOsmBaseline(Work / TEXT("nope.json"), Geo, X, Err), TEXT("N40-4 a missing baseline file is refused"));
	FFileHelper::SaveStringToFile(TEXT("{\"roads\":[]}"), *(Work / TEXT("n40_bad.json")));
	C.Check(!HtsLoadOsmBaseline(Work / TEXT("n40_bad.json"), Geo, X, Err), TEXT("N40-4 a file without elements is refused"));
}
