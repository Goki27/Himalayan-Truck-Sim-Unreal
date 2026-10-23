// Tests of the places builder (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun and the helpers there).

void TestPlaces(FRun& T, const FString& Work)
{
	IFileManager::Get().MakeDirectory(*Work, true);
	// ---- clean_name
	auto Clean = [](const TCHAR* S) { return FHtsEnvGen::CleanPlaceName(FString(S)); };
	T.Expect(Clean(TEXT("Kandikhal (002)")) == TEXT("Kandikhal") && Clean(TEXT("Pokhri(004)")) == TEXT("Pokhri") && Clean(TEXT("Y (002) ")) == TEXT("Y"), TEXT("PL01 a census code of 2 to 4 digits at the end goes"));
	T.Expect(Clean(TEXT("X (12345)")) == TEXT("X (12345)") && Clean(TEXT("X (1)")) == TEXT("X (1)") && Clean(TEXT("Hill (north)")) == TEXT("Hill (north)") && Clean(TEXT("(002)")).IsEmpty(), TEXT("PL01 other brackets stay, a name that is only a code is empty"));
	T.Expect(Clean(TEXT("Bāgeshwar")) == TEXT("Bageshwar") && Clean(TEXT("École à Nîmes")) == TEXT("Ecole a Nimes"), TEXT("PL02 diacritics of a Latin name are folded (macron, accents)"));
	T.Expect(Clean(TEXT("ṭhāṇā")) == TEXT("Thana"), TEXT("PL02 dots below and macrons go too, then the lower-case start is capitalised"));
	T.Expect(Clean(TEXT("naugaon")) == TEXT("Naugaon") && Clean(TEXT("badri khot")) == TEXT("Badri Khot") && Clean(TEXT("Badri khot")) == TEXT("Badri khot"), TEXT("PL03 an all-lower-case start is capitalised word by word, a capital start is left alone"));
	T.Expect(Clean(TEXT("बागेश्वर")) == TEXT("बागेश्वर"), TEXT("PL04 a name in Devanagari is not touched (folding would strip the virama)"));
	T.Expect(Clean(TEXT("Bāgeshwar बागेश्वर")) == TEXT("Bāgeshwar बागेश्वर"), TEXT("PL04 nor a name that has Devanagari beside the Latin letters"));
	T.Expect(Clean(TEXT("  spaced  ")) == TEXT("Spaced") && Clean(TEXT("")).IsEmpty() && Clean(TEXT("   ")).IsEmpty() && Clean(TEXT("ñ")) == TEXT("Ñ"), TEXT("PL05 white space is stripped, empty stays empty, a lone n with tilde has no ASCII letter and is only capitalised"));
	// ---- the builder on a small map
	FHtsGeoRef Geo;
	Geo.LandscapeVerts = 129; Geo.LandscapeQuadM = 2.0;                        // 256 m
	TArray<float> Ground;
	Ground.SetNumUninitialized(129 * 129);
	for (int32 R = 0; R < 129; ++R) for (int32 C = 0; C < 129; ++C) Ground[R * 129 + C] = 100.0f + C * 0.5f;       // z = 100 + 0.25 x + 64 ... rises with x
	auto Node = [&Geo](int64 Id, double X, double Y, const TCHAR* Tags)
	{
		const FVector2d L = Geo.GameToLatLon(FVector2d(X, Y));
		return FString::Printf(TEXT("{\"type\":\"node\",\"id\":%lld,\"lat\":%.9f,\"lon\":%.9f,\"tags\":{%s}}"), Id, L.X, L.Y, Tags);
	};
	const FString E = Node(1, 10.0, 20.0, TEXT("\"name\":\"Alpha (007)\",\"place\":\"village\"")) + TEXT(",") + Node(2, -30.0, 40.0, TEXT("\"name\":\"Big\",\"place\":\"town\",\"population\":\"1,50,000\"")) + TEXT(",") +
		Node(3, 50.0, -60.0, TEXT("\"name\":\"Mid\",\"place\":\"hamlet\",\"population\":\"6000\",\"name:en\":\"Middle\"")) + TEXT(",") + Node(4, 0.0, 0.0, TEXT("\"name\":\"Summit\",\"natural\":\"peak\",\"ele\":\"4500.5\"")) + TEXT(",") +
		Node(5, 20.0, 0.0, TEXT("\"name\":\"Gap\",\"mountain_pass\":\"yes\",\"ele\":\"4500 m\"")) + TEXT(",") + Node(6, -90.0, 90.0, TEXT("\"name\":\"Dehradun\",\"place\":\"city\"")) + TEXT(",") +
		Node(7, 90.0, 90.0, TEXT("\"name\":\"Dehradun\",\"place\":\"village\"")) + TEXT(",") + Node(8, 5.0, 5.0, TEXT("\"place\":\"village\"")) + TEXT(",") + Node(9, 6.0, 6.0, TEXT("\"name\":\"Farm\",\"place\":\"farm\"")) + TEXT(",") +
		Node(10, 500.0, 0.0, TEXT("\"name\":\"Far\",\"place\":\"village\"")) + TEXT(",") + Node(11, -50.0, -50.0, TEXT("\"name\":\"Saddle\",\"natural\":\"saddle\",\"ele\":\"-12\"")) + TEXT(",") + Node(12, -70.0, 10.0, TEXT("\"name\":\"naugaon\",\"place\":\"locality\""));
	FFileHelper::SaveStringToFile(TEXT("{\"version\":0.6,\"elements\":[") + E + TEXT("]}"), *(Work / TEXT("places_test.json")));
	TArray<FHtsPlace> Places;
	FString Err;
	T.Expect(FHtsEnvGen::BuildPlaces(Work / TEXT("places_test.json"), Geo, Ground, Places, Err), TEXT("PL06 places of a small file"), Err);
	auto Find = [&Places](const TCHAR* N) -> const FHtsPlace* { for (const FHtsPlace& P : Places) if (P.Name.Equals(N, ESearchCase::CaseSensitive)) return &P; return nullptr; };
	T.Expect(Places.Num() == 9, TEXT("PL06 nine places: the unnamed, the farm and the one outside the landscape are left out"), FString::Printf(TEXT("%d"), Places.Num()));
	const FHtsPlace *A = Find(TEXT("Alpha")), *Big = Find(TEXT("Big")), *Mid = Find(TEXT("Middle")), *Peak = Find(TEXT("Summit")), *Gap = Find(TEXT("Gap")), *Hq = Find(TEXT("Dehradun")), *Sad = Find(TEXT("Saddle")), *Nau = Find(TEXT("Naugaon"));
	T.Expect(A && A->Type == TEXT("village") && A->Importance == 3 && A->Id == TEXT("1") && std::fabs(A->X - 10.0) < 0.06 && std::fabs(A->Y - 20.0) < 0.06, TEXT("PL07 a village: type, importance 3, id, position in game metres (one decimal)"));
	T.Expect(A && std::fabs(A->Z - (100.0 + 0.5 * ((10.0 + 128.0) / 2.0))) < 0.8, TEXT("PL07 the height is the ground of the nearest vertex"), A ? FString::Printf(TEXT("%.2f"), A->Z) : FString());
	T.Expect(Big && Big->Importance == 1 && Big->Population == 150000, TEXT("PL08 a town over 100,000 people is importance 1 (the digits of '1,50,000' are read)"));
	T.Expect(Mid && Mid->Type == TEXT("hamlet") && Mid->Importance == 2, TEXT("PL08 a hamlet of 6,000 people is importance 2, and name:en comes before name"));
	T.Expect(Peak && Peak->Type == TEXT("peak") && Peak->Importance == 4 && std::fabs(Peak->AltM - 4500.5) < 1e-9 && Gap && Gap->Type == TEXT("pass") && Gap->AltM == FLT_MAX && Sad && Sad->Type == TEXT("pass") && Sad->AltM == -12.0, TEXT("PL09 peaks and passes (also a saddle), the height from ele when it is a number, none when it is not"));
	T.Expect(Hq && Hq->bHq && Hq->Type == TEXT("city"), TEXT("PL10 Dehradun the city is a district headquarters"));
	int32 HqCount = 0;
	for (const FHtsPlace& P : Places) HqCount += P.bHq ? 1 : 0;
	T.Expect(HqCount == 1, TEXT("PL10 and only that one: a village of the same name is not"), FString::Printf(TEXT("%d"), HqCount));
	T.Expect(Nau && Nau->Type == TEXT("locality") && Nau->Importance == 4, TEXT("PL11 a lower-case locality is capitalised"));
	// ---- the text of the file
	{
		TArray<FHtsPlace> Two;
		FHtsPlace P1; P1.Id = TEXT("245765897"); P1.Name = TEXT("Gulavthi"); P1.Type = TEXT("village"); P1.Importance = 3; P1.Lat = 28.588815; P1.Lon = 77.791813; P1.Population = 0; P1.X = -7656.44; P1.Y = 7921.66; P1.Z = 20.734; P1.bHq = false;
		FHtsPlace P2; P2.Id = TEXT("7"); P2.Name = TEXT("बा"); P2.Type = TEXT("peak"); P2.Importance = 4; P2.Lat = 30.0; P2.Lon = 79.5; P2.AltM = 4500.5; P2.Population = 12; P2.X = 1.0; P2.Y = -2.0; P2.Z = 3.0; P2.bHq = true;
		Two.Add(P1); Two.Add(P2);
		const FString File = Work / TEXT("places_text.json");
		T.Expect(FHtsEnvGen::SavePlacesJson(Two, File, Err), TEXT("PL12 places written"), Err);
		FString Text;
		FFileHelper::LoadFileToString(Text, *File);
		const FString Want = TEXT("{\n\"places\": [\n{\n\"id\": \"245765897\",\n\"name\": \"Gulavthi\",\n\"district\": \"\",\n\"type\": \"village\",\n\"importance\": 3,\n\"lat\": 28.588815,\n\"lon\": 77.791813,\n\"alt_m\": null,\n\"population\": 0,\n\"x\": -7656.4,\n\"y\": 7921.7,\n\"z\": 20.73,\n\"hq\": false\n},\n")
			TEXT("{\n\"id\": \"7\",\n\"name\": \"\\u092c\\u093e\",\n\"district\": \"\",\n\"type\": \"peak\",\n\"importance\": 4,\n\"lat\": 30.0,\n\"lon\": 79.5,\n\"alt_m\": 4500.5,\n\"population\": 12,\n\"x\": 1.0,\n\"y\": -2.0,\n\"z\": 3.0,\n\"hq\": true\n}\n],\n\"note\": \"game metres; x east, y south, z ground; from OpenStreetMap place nodes\"\n}");
		T.Expect(Text == Want, TEXT("PL12 the file has the text of json.dump(indent=0): keys in order, null, escaped Devanagari"), Text.Left(200));
		TArray<FHtsPlace> None;
		FHtsEnvGen::SavePlacesJson(None, File, Err);
		FFileHelper::LoadFileToString(Text, *File);
		T.Expect(Text.StartsWith(TEXT("{\n\"places\": [],")), TEXT("PL12 an empty list is []"), Text.Left(40));
	}
	// ---- break attempts
	{
		T.Expect(!FHtsEnvGen::BuildPlaces(Work / TEXT("no_places.json"), Geo, Ground, Places, Err) && Err.Contains(TEXT("no_places")), TEXT("PL13 missing file: a clear message"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"x\":1}"), *(Work / TEXT("places_noel.json")));
		T.Expect(!FHtsEnvGen::BuildPlaces(Work / TEXT("places_noel.json"), Geo, Ground, Places, Err) && Err.Contains(TEXT("elements")), TEXT("PL13 no elements: a clear message"), Err);
		TArray<float> Short = { 1.0f };
		T.Expect(!FHtsEnvGen::BuildPlaces(Work / TEXT("places_test.json"), Geo, Short, Places, Err) && Err.Contains(TEXT("ground")), TEXT("PL13 ground of the wrong size: refused"), Err);
		const FString Odd = TEXT("1,null,[],{},\"x\",{\"lat\":1},{\"lat\":\"a\",\"lon\":2,\"tags\":{\"name\":\"X\",\"place\":\"village\"}},{\"lat\":29.6,\"lon\":79.88,\"tags\":5},{\"lat\":29.6,\"lon\":79.88,\"tags\":{\"name\":7,\"place\":\"village\"}},")
			TEXT("{\"lat\":29.6,\"lon\":79.88,\"tags\":{\"name\":\"NoId\",\"place\":\"village\",\"population\":\"x\",\"ele\":\"-\"}},{\"id\":\"s\",\"lat\":1e300,\"lon\":-1e300,\"tags\":{\"name\":\"Far\",\"place\":\"village\"}},{\"id\":5.5,\"lat\":29.6,\"lon\":79.88,\"tags\":{\"name\":\"Float id\",\"place\":\"town\"}}");
		FFileHelper::SaveStringToFile(TEXT("{\"elements\":[") + Odd + TEXT("]}"), *(Work / TEXT("places_odd.json")));
		T.Expect(FHtsEnvGen::BuildPlaces(Work / TEXT("places_odd.json"), Geo, Ground, Places, Err), TEXT("PL13 odd elements (numbers, nulls, wrong types, no id, far away, odd ele and population): no crash"), Err);
		T.Expect(Places.Num() == 2 && Places[0].Name == TEXT("NoId") && Places[0].Id.IsEmpty() && Places[0].Population == 0 && Places[0].AltM == FLT_MAX, TEXT("PL13 only the two usable ones come out, the first without an id, population or height"), FString::Printf(TEXT("%d places"), Places.Num()));
	}
}
