// Tests of the OpenStreetMap bridges (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun and WtNode of the water tests).

FString ObWay(int64 Id, const FString& Tags, std::initializer_list<FVector2d> Game, const FHtsGeoRef& Geo, const TCHAR* Type = TEXT("way"))
{
	FString G;
	for (const FVector2d& P : Game) G += (G.IsEmpty() ? TEXT("") : TEXT(",")) + WtNode(P.X, P.Y, Geo);
	return FString::Printf(TEXT("{\"type\":\"%s\",\"id\":%lld,\"tags\":{%s},\"geometry\":[%s]}"), Type, Id, *Tags, *G);
}

void TestOsmBridges(FRun& T, const FString& Work)
{
	const FString Dir = Work / TEXT("osm_bridges");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	FHtsGeoRef Geo;
	Geo.Lat0 = 29.0; Geo.Lon0 = 79.0; Geo.LandscapeVerts = 129; Geo.Update();                 // the landscape: +- 128 m, the limit for the middle of a way 125 m
	auto Run = [&](const FString& Elements, TArray<FHtsOsmBridgeWay>& Out, TArray<FString>& Skipped, FString& Err)
	{
		const FString File = Dir / TEXT("roads.json");
		FFileHelper::SaveStringToFile(TEXT("{\"version\":0.6,\"elements\":[") + Elements + TEXT("]}"), *File);
		return FHtsOsmBridgeFile::Extract(File, Geo, Out, Skipped, Err);
	};
	// ---- one bridge, all its fields
	{
		TArray<FHtsOsmBridgeWay> B;
		TArray<FString> Skipped;
		FString Err;
		const bool bOk = Run(ObWay(77, TEXT("\"highway\":\"primary\",\"bridge\":\"yes\",\"name\":\"Pul\",\"name:en\":\"River bridge\",\"ref\":\"NH7\",\"layer\":\"1\""), { FVector2d(-50, 0), FVector2d(0, 0), FVector2d(50, 0) }, Geo), B, Skipped, Err);
		T.Expect(bOk && B.Num() == 1 && Skipped.Num() == 0, TEXT("OB01 one bridge way is read"), Err);
		if (B.Num() == 1)
		{
			T.Expect(B[0].Id == 77 && B[0].Cls == 1 && B[0].Highway == TEXT("primary") && B[0].Kind == TEXT("yes") && B[0].Ref == TEXT("NH7") && B[0].Layer == 1, TEXT("OB01 id, class (primary = 1), highway, kind, ref, layer"));
			T.Expect(B[0].Name == TEXT("River bridge"), TEXT("OB01 name:en comes before name"));
			T.Near(B[0].Real, 1900.0, 1e-3, TEXT("OB01 the real length: 100 game metres are 1900 real metres"));
			T.Expect(B[0].Pts.Num() == 3 && std::fabs(B[0].Pts[0].X + 50.0) < 1e-4 && std::fabs(B[0].Pts[2].X - 50.0) < 1e-4 && std::fabs(B[0].Pts[1].Y) < 1e-4, TEXT("OB01 the points in game metres (x east, y south)"));
		}
		const FString File = Dir / TEXT("osm_bridges.json");
		T.Expect(FHtsOsmBridgeFile::Write(File, TEXT("test"), Geo, B, Err), TEXT("OB02 the file is written"), Err);
		FString Json;
		FFileHelper::LoadFileToString(Json, *File);
		T.Expect(Json.StartsWith(TEXT("{\"region\":\"test\",\"h_scale\":19.0,\"count\":1,\"bridges\":[{\"id\":77,\"cls\":1,\"hw\":\"primary\",\"real\":1900.0,\"name\":\"River bridge\",\"ref\":\"NH7\",\"layer\":1,\"kind\":\"yes\",\"pts\":[[-50.0,")) && Json.EndsWith(TEXT("]}]}")) && !Json.Contains(TEXT(", ")) && !Json.Contains(TEXT(": ")) && !Json.Contains(TEXT("\n")), TEXT("OB02 compact JSON in the key order of the Python tool: separators without blanks, no newline"), Json.Left(220));
		rapidjson::Document D;
		D.Parse(TCHAR_TO_UTF8(*Json));
		T.Expect(!D.HasParseError() && D["bridges"].IsArray() && D["bridges"][0]["pts"].Size() == 3, TEXT("OB02 and it is valid JSON"));
		TArray<FHtsOsmBridgeWay> None;
		T.Expect(FHtsOsmBridgeFile::Write(Dir / TEXT("none.json"), TEXT("test"), Geo, None, Err), TEXT("OB02 no bridges can be written"), Err);
		FString NoneJson;
		FFileHelper::LoadFileToString(NoneJson, *(Dir / TEXT("none.json")));
		T.Expect(NoneJson == TEXT("{\"region\":\"test\",\"h_scale\":19.0,\"count\":0,\"bridges\":[]}"), TEXT("OB02 an empty file is count 0 and an empty list"), NoneJson);
	}
	// ---- what is left out, and why
	{
		const FString P = TEXT("\"highway\":\"secondary\",");
		const FString Elements = ObWay(1, P + TEXT("\"bridge\":\"no\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo)
			+ TEXT(",") + ObWay(2, TEXT("\"highway\":\"secondary\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo)
			+ TEXT(",") + ObWay(3, P + TEXT("\"bridge\":\"\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo)
			+ TEXT(",") + ObWay(4, TEXT("\"highway\":\"footway\",\"bridge\":\"yes\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo)
			+ TEXT(",") + ObWay(5, P + TEXT("\"bridge\":\"yes\""), { FVector2d(0, 0) }, Geo)
			+ TEXT(",") + ObWay(6, P + TEXT("\"bridge\":\"yes\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo)
			+ TEXT(",") + ObWay(6, P + TEXT("\"bridge\":\"yes\""), { FVector2d(0, 10), FVector2d(40, 10) }, Geo)
			+ TEXT(",") + ObWay(7, P + TEXT("\"bridge\":\"yes\""), { FVector2d(0, 0), FVector2d(0.01, 0) }, Geo)
			+ TEXT(",") + ObWay(8, P + TEXT("\"bridge\":\"yes\""), { FVector2d(300, 0), FVector2d(340, 0) }, Geo)
			+ TEXT(",") + ObWay(9, P + TEXT("\"bridge\":\"yes\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo, TEXT("relation"))
			+ TEXT(",") + ObWay(10, P + TEXT("\"bridge\":\"yes\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo, TEXT("node"))
			+ TEXT(",") + ObWay(11, TEXT("\"bridge\":\"yes\""), { FVector2d(0, 0), FVector2d(40, 0) }, Geo)
			+ TEXT(",") + ObWay(12, P + TEXT("\"bridge\":\"viaduct\""), { FVector2d(100, 0), FVector2d(120, 0), FVector2d(200, 0) }, Geo)
			+ TEXT(",") + ObWay(13, P + TEXT("\"bridge\":\"yes\""), { FVector2d(-140, 0), FVector2d(-120, 0), FVector2d(-100, 0) }, Geo)
			+ TEXT(",") + ObWay(14, P + TEXT("\"bridge\":\"No\""), { FVector2d(-20, 0), FVector2d(0, 0), FVector2d(20, 0) }, Geo)          // "No" is a kind of bridge, only "no" means none (Python compares exactly)
			+ TEXT(",") + ObWay(15, TEXT("\"highway\":\"Primary\",\"bridge\":\"yes\""), { FVector2d(-20, 0), FVector2d(0, 0), FVector2d(20, 0) }, Geo);          // a highway value in capitals is no road of the game
		TArray<FHtsOsmBridgeWay> B;
		TArray<FString> Skipped;
		FString Err;
		T.Expect(Run(Elements, B, Skipped, Err), TEXT("OB03 a file of 14 elements, most of them to be left out"), Err);
		TArray<int64> Ids;
		for (const FHtsOsmBridgeWay& X : B) Ids.Add(X.Id);
		T.Expect(Ids == TArray<int64>({ 6, 12, 13, 14 }), TEXT("OB03 kept: 6 (once: the repeat is dropped), 12 (its far end is outside, its middle at 120 m is inside: the middle point decides), 13 (middle -120), 14 (bridge = No in capitals is a kind)"), FString::Printf(TEXT("%d kept"), B.Num()));
		const FString All = FString::Join(Skipped, TEXT(" | "));
		T.Expect(All.Contains(TEXT("not a road of the game: 3")) && All.Contains(TEXT("no geometry or a repeat: 2")) && All.Contains(TEXT("shorter than 1 m: 1")) && All.Contains(TEXT("outside the landscape: 1")), TEXT("OB03 the reasons are counted: a footway and a way without highway tag, a one point way and a repeat, a way under 1 m, one outside"), All);
	}
	// ---- classes, layers, order, texts
	{
		auto Tag = [](const TCHAR* Hw, const TCHAR* Extra) { return FString::Printf(TEXT("\"highway\":\"%s\",\"bridge\":\"yes\"%s"), Hw, Extra); };
		const FString Elements = ObWay(30, Tag(TEXT("trunk_link"), TEXT("")), { FVector2d(0, 0), FVector2d(30, 0) }, Geo)
			+ TEXT(",") + ObWay(10, Tag(TEXT("track"), TEXT(",\"layer\":\"-1\"")), { FVector2d(0, 0), FVector2d(30, 0) }, Geo)
			+ TEXT(",") + ObWay(20, Tag(TEXT("residential"), TEXT(",\"layer\":\"1;2\"")), { FVector2d(0, 0), FVector2d(30, 0) }, Geo)
			+ TEXT(",") + ObWay(40, Tag(TEXT("road"), TEXT(",\"layer\":\" 3 \"")), { FVector2d(0, 0), FVector2d(30, 0) }, Geo)
			+ TEXT(",") + ObWay(50, Tag(TEXT("tertiary"), TEXT(",\"layer\":\"yes\",\"name\":\"R\\u0101m \\\"Setu\\\" \\u091f\"")), { FVector2d(0, 0), FVector2d(30, 0) }, Geo)
			+ TEXT(",") + ObWay(60, Tag(TEXT("motorway"), TEXT(",\"layer\":\"\"")), { FVector2d(0, 0), FVector2d(30, 0) }, Geo);
		TArray<FHtsOsmBridgeWay> B;
		TArray<FString> Skipped;
		FString Err;
		T.Expect(Run(Elements, B, Skipped, Err) && B.Num() == 6, TEXT("OB04 six bridges of six classes"), Err);
		if (B.Num() == 6)
		{
			T.Expect(B[0].Id == 10 && B[1].Id == 20 && B[2].Id == 30 && B[3].Id == 40 && B[4].Id == 50 && B[5].Id == 60, TEXT("OB04 sorted by way id"));
			T.Expect(B[0].Cls == 5 && B[1].Cls == 4 && B[2].Cls == 0 && B[3].Cls == 4 && B[4].Cls == 3 && B[5].Cls == 0, TEXT("OB04 track 5, residential 4, trunk_link 0, road 4, tertiary 3, motorway 0"));
			T.Expect(B[2].Highway == TEXT("trunk_link"), TEXT("OB04 the highway text keeps its _link"));
			T.Expect(B[0].Layer == -1 && B[1].Layer == 0 && B[3].Layer == 3 && B[4].Layer == 0 && B[5].Layer == 0 && B[2].Layer == 0, TEXT("OB04 layers: -1, '1;2' is 0 (not a number), ' 3 ' is 3, 'yes' 0, '' 0, none 0"));
			T.Expect(B[4].Name.Contains(TEXT("\"Setu\"")) && B[4].Name.StartsWith(TEXT("R")) && B[4].Name.Right(1)[0] == 0x091f && B[4].Name[1] == 0x0101, TEXT("OB04 the name with a quote, a macron a and Devanagari is read as it is"));
			FString Json;
			FHtsOsmBridgeFile::Write(Dir / TEXT("texts.json"), TEXT("test"), Geo, B, Err);
			FFileHelper::LoadFileToString(Json, *(Dir / TEXT("texts.json")));
			T.Expect(Json.Contains(TEXT("\"name\":\"R\\u0101m \\\"Setu\\\" \\u091f\"")), TEXT("OB04 and written in ASCII escapes like Python's json.dump"), Json);
		}
	}
	// ---- breaks
	{
		FString Err;
		TArray<FHtsOsmBridgeWay> B;
		TArray<FString> Skipped;
		T.Expect(!FHtsOsmBridgeFile::Extract(Dir / TEXT("missing.json"), Geo, B, Skipped, Err) && Err.Contains(TEXT("missing.json")) && B.Num() == 0, TEXT("OB05 a missing roads file is named"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"elements\":["), *(Dir / TEXT("cut.json")));
		T.Expect(!FHtsOsmBridgeFile::Extract(Dir / TEXT("cut.json"), Geo, B, Skipped, Err) && Err.Contains(TEXT("JSON")), TEXT("OB05 a file cut off in the middle is an error"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"version\":1}"), *(Dir / TEXT("noel.json")));
		T.Expect(!FHtsOsmBridgeFile::Extract(Dir / TEXT("noel.json"), Geo, B, Skipped, Err) && Err.Contains(TEXT("elements")), TEXT("OB05 a file without elements is an error"), Err);
		FFileHelper::SaveStringToFile(TEXT("[1,2]"), *(Dir / TEXT("list.json")));
		T.Expect(!FHtsOsmBridgeFile::Extract(Dir / TEXT("list.json"), Geo, B, Skipped, Err), TEXT("OB05 a roads file that is a list is an error, not a crash"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"elements\":5}"), *(Dir / TEXT("five.json")));
		T.Expect(!FHtsOsmBridgeFile::Extract(Dir / TEXT("five.json"), Geo, B, Skipped, Err), TEXT("OB05 elements that are a number are an error"), Err);
		const FString Odd = TEXT("1,\"a\",null,[],{},{\"type\":5},{\"type\":\"way\"},{\"type\":\"way\",\"tags\":[1]},{\"type\":\"way\",\"tags\":{\"bridge\":\"yes\",\"highway\":\"primary\"}},")
			TEXT("{\"type\":\"way\",\"id\":\"x\",\"tags\":{\"bridge\":\"yes\",\"highway\":\"primary\"},\"geometry\":[{\"lat\":29,\"lon\":79},{\"lat\":29,\"lon\":79.01}]},")
			TEXT("{\"type\":\"way\",\"id\":1,\"tags\":{\"bridge\":\"yes\",\"highway\":\"primary\"},\"geometry\":{\"lat\":1}},")
			TEXT("{\"type\":\"way\",\"id\":2,\"tags\":{\"bridge\":\"yes\",\"highway\":\"primary\"},\"geometry\":[{\"lat\":29},{\"lat\":29,\"lon\":79.01}]},")
			TEXT("{\"type\":\"way\",\"id\":3,\"tags\":{\"bridge\":7,\"highway\":\"primary\"},\"geometry\":[1,2]},")
			TEXT("{\"type\":\"way\",\"id\":4,\"tags\":{\"bridge\":\"yes\",\"highway\":5},\"geometry\":[{\"lat\":29,\"lon\":79},{\"lat\":29,\"lon\":79.0001}]}");
		T.Expect(Run(Odd, B, Skipped, Err) && B.Num() == 0, TEXT("OB05 numbers, texts, null, a list, tags that are a list, an id that is a text, geometry that is an object or has no lon, a bridge tag that is a number: nothing kept, no crash"), Err);
		T.Expect(Run(TEXT(""), B, Skipped, Err) && B.Num() == 0 && Skipped.Num() == 0, TEXT("OB05 no elements at all is an empty result"), Err);
		const FString Blocked = Dir / TEXT("blocked");
		FFileHelper::SaveStringToFile(TEXT("x"), *Blocked);
		T.Expect(!FHtsOsmBridgeFile::Write(Blocked / TEXT("osm_bridges.json"), TEXT("test"), Geo, B, Err) && !Err.IsEmpty(), TEXT("OB05 an output folder that is a file is an error"), Err);
		// a long way: ten thousand points
		FString Long = TEXT("{\"type\":\"way\",\"id\":5,\"tags\":{\"bridge\":\"yes\",\"highway\":\"primary\"},\"geometry\":[");
		for (int32 I = 0; I < 10000; ++I) Long += (I ? TEXT(",") : TEXT("")) + FString::Printf(TEXT("{\"lat\":%.9f,\"lon\":%.9f}"), 29.0 + 0.0000002 * I, 79.0 + 0.0000002 * I);
		Long += TEXT("]}");
		T.Expect(Run(Long, B, Skipped, Err) && B.Num() == 1 && B[0].Pts.Num() == 10000 && B[0].Real > 100.0, TEXT("OB05 a way of ten thousand points"), Err);
	}
}
