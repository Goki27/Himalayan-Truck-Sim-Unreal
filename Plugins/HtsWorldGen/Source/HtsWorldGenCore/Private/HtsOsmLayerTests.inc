// Tests of the layer extraction (included into the anonymous namespace of HtsOsmSelfTest.cpp: uses its protocol buffer encoder, FCheck and the helpers there).

struct FMemberDef { int64 Id; int32 Type; FString Role; };
struct FRelDef { int64 Id; FTagList Tags; TArray<FMemberDef> Members; };

TArray<uint8> RelBlock(const TArray<FRelDef>& Rels)
{
	FStrings St;
	FEnc Group;
	for (const FRelDef& R : Rels)
	{
		TArray<uint64> K, V, Roles, Types;
		for (const TPair<FString, FString>& T : R.Tags) { K.Add(St.Add(T.Key)); V.Add(St.Add(T.Value)); }
		TArray<int64> Deltas;
		int64 Prev = 0;
		for (const FMemberDef& M : R.Members) { Deltas.Add(M.Id - Prev); Prev = M.Id; Roles.Add(St.Add(M.Role)); Types.Add(static_cast<uint64>(M.Type)); }
		FEnc Rel;
		Rel.Uint(1, static_cast<uint64>(R.Id));
		if (K.Num()) { Rel.PackedUints(2, K); Rel.PackedUints(3, V); }
		Rel.PackedUints(8, Roles); Rel.PackedSints(9, Deltas); Rel.PackedUints(10, Types);
		Group.Bytes(4, Rel.B);
	}
	return Block(St, Group.B, 100, 0, 0);
}

FString LayerText(const FString& File)
{
	FString S;
	FFileHelper::LoadFileToString(S, *File);
	return S;
}

/** The elements of a layer file as a parsed document (the bytes stay in Bytes). */
bool LayerDoc(const FString& File, rapidjson::Document& Doc, TArray<uint8>& Bytes) { return ParseFile(File, Doc, Bytes); }

TArray<int64> LayerIds(const FString& File)
{
	TArray<int64> Ids;
	rapidjson::Document D;
	TArray<uint8> B;
	if (LayerDoc(File, D, B) && D.IsObject() && D["elements"].IsArray()) for (const rapidjson::Value& E : D["elements"].GetArray()) Ids.Add(E["id"].GetInt64());
	return Ids;
}

void TestLayers(FCheck& C, const FString& Work)
{
	const FString Dir = Work / TEXT("layers");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString PathA = Dir / TEXT("a.osm.pbf"), PathB = Dir / TEXT("b.osm.pbf");
	auto Way = [](int64 Id, std::initializer_list<TPair<const TCHAR*, const TCHAR*>> Tags, std::initializer_list<int64> Refs) { FWayDef W; W.Id = Id; W.Tags = T(Tags); for (int64 R : Refs) W.Refs.Add(R); return W; };
	// ---- file A: nodes (with places and points of interest), ways, relations
	{
		TArray<uint8> F;
		FEnc Hdr; Hdr.Text(4, TEXT("OsmSchema-V0.6"));
		AddBlob(F, TEXT("OSMHeader"), Hdr.B, false);
		TArray<FNodeDef> N = {
			{ 1, 29.1000, 79.1000, {} }, { 2, 29.1000, 79.1001, {} }, { 3, 29.1001, 79.1001, {} }, { 4, 29.1001, 79.1000, {} },
			{ 5, 29.20, 79.20, {} }, { 6, 29.20, 79.21, {} }, { 7, 29.21, 79.21, {} }, { 8, 29.21, 79.20, {} },
			{ 9, 29.30, 79.30, {} }, { 10, 29.31, 79.30, {} },
			{ 11, 29.40, 79.40, {} }, { 12, 29.40, 79.42, {} }, { 13, 29.42, 79.42, {} }, { 14, 29.42, 79.40, {} },
			{ 15, 29.50, 79.50, {} }, { 16, 29.50, 79.55, {} }, { 17, 31.50, 79.52, {} }, { 18, 31.60, 79.60, {} },                           // 17 lies outside the box: a node of a boundary way, kept for its relation
			{ 20, 29.5, 79.60, T({ { TEXT("place"), TEXT("village") }, { TEXT("name"), TEXT("Gaon \"X\"") }, { TEXT("source"), TEXT("survey") } }) },
			{ 21, 29.6, 79.60, T({ { TEXT("natural"), TEXT("peak") }, { TEXT("ele"), TEXT("3000") } }) },
			{ 22, 29.7, 79.60, T({ { TEXT("amenity"), TEXT("fuel") } }) },
			{ 23, 29.8, 79.60, T({ { TEXT("amenity"), TEXT("school") }, { TEXT("name"), TEXT("Schöle") } }) },
			{ 24, 31.5, 79.60, T({ { TEXT("place"), TEXT("town") } }) },                                               // outside the box
			{ 25, 29.9, 79.60, T({ { TEXT("highway"), TEXT("bus_stop") }, { TEXT("source"), TEXT("x") } }) },
			{ 26, 29.95, 79.60, T({ { TEXT("mountain_pass"), TEXT("yes") } }) },
			{ 27, 29.96, 79.60, T({ { TEXT("shop"), TEXT("bakery") } }) },                                           // tagged but neither a place nor a point of interest
			{ 28, 29.97, 79.60, {} },
		};
		AddBlob(F, TEXT("OSMData"), NodeBlock(N, 100, 0, 0), true);
		TArray<FWayDef> Ways = {
			Way(100, { { TEXT("building"), TEXT("yes") }, { TEXT("name"), TEXT("Haus") } }, { 1, 2, 3, 4, 1 }),
			Way(101, { { TEXT("building"), TEXT("no") } }, { 1, 2, 3 }),
			Way(102, { { TEXT("landuse"), TEXT("forest") }, { TEXT("name"), TEXT("Wald") } }, { 5, 6, 7, 8, 5 }),
			Way(103, { { TEXT("landuse"), TEXT("forest") } }, { 5, 6, 7 }),
			Way(104, { { TEXT("waterway"), TEXT("river") }, { TEXT("name"), TEXT("Fluss") } }, { 9, 10 }),
			Way(105, { { TEXT("highway"), TEXT("residential") }, { TEXT("landuse"), TEXT("forest") } }, { 5, 6, 7, 8, 5 }),
			Way(107, { { TEXT("building"), TEXT("temple") } }, { 1, 2 }),
			Way(108, { { TEXT("building"), TEXT("hotel") } }, { 5, 6, 7, 8, 5 }),
			Way(109, { { TEXT("natural"), TEXT("water") }, { TEXT("water"), TEXT("pond") } }, { 5, 6, 7, 8, 5 }),
			Way(110, { { TEXT("natural"), TEXT("bare_rock") }, { TEXT("source"), TEXT("x") } }, { 9, 10, 9 }),             // too short a ring: three refs (not four)
			Way(111, { { TEXT("leisure"), TEXT("park") } }, { 18, 18, 18, 18 }),                                      // a ring whose nodes lie outside the box: no node inside, not written
			Way(112, { { TEXT("Landuse"), TEXT("forest") } }, { 5, 6, 7, 8, 5 }),                                  // OpenStreetMap keys and values are case sensitive: neither of these two is a forest
			Way(113, { { TEXT("landuse"), TEXT("Forest") } }, { 5, 6, 7, 8, 5 }),
			Way(11, {}, { 11, 12, 13 }), Way(12, {}, { 13, 14, 11 }),
			Way(13, {}, { 15, 16 }), Way(14, {}, { 16, 17, 15 }),
			Way(999, { { TEXT("landuse"), TEXT("forest") } }, { 98, 99, 98, 99 }),                                  // nodes that are in no file
		};
		AddBlob(F, TEXT("OSMData"), WayBlock(Ways), true);
		TArray<FRelDef> Rels = {
			{ 200, T({ { TEXT("natural"), TEXT("water") }, { TEXT("type"), TEXT("multipolygon") }, { TEXT("name"), TEXT("Test Lake") }, { TEXT("source"), TEXT("x") } }), { { 11, 1, TEXT("outer") }, { 12, 1, TEXT("") }, { 5, 0, TEXT("outer") } } },
			{ 201, T({ { TEXT("landuse"), TEXT("forest") }, { TEXT("type"), TEXT("multipolygon") } }), { { 102, 1, TEXT("outer") }, { 103, 1, TEXT("inner") } } },
			{ 202, T({ { TEXT("boundary"), TEXT("administrative") }, { TEXT("admin_level"), TEXT("5") }, { TEXT("name"), TEXT("Test district") }, { TEXT("type"), TEXT("boundary") } }), { { 13, 1, TEXT("outer") }, { 14, 1, TEXT("outer") } } },
			{ 203, T({ { TEXT("boundary"), TEXT("administrative") }, { TEXT("admin_level"), TEXT("5") }, { TEXT("name"), TEXT("Other") } }), { { 13, 1, TEXT("outer") } } },
			{ 204, T({ { TEXT("boundary"), TEXT("administrative") }, { TEXT("admin_level"), TEXT("8") }, { TEXT("name"), TEXT("Test") } }), { { 13, 1, TEXT("outer") } } },
			{ 205, T({ { TEXT("natural"), TEXT("water") }, { TEXT("type"), TEXT("multipolygon") } }), { { 11, 1, TEXT("outer") } } },                  // water without a name and not a lake: nothing
			{ 206, {}, { { 13, 1, TEXT("outer") } } },
		};
		AddBlob(F, TEXT("OSMData"), RelBlock(Rels), false);
		FFileHelper::SaveArrayToFile(F, *PathA);
	}
	// ---- file B: a way that A has too, a new way, nodes in descending order with a repeat, the lake and the district again with one more member
	{
		TArray<uint8> F;
		TArray<FNodeDef> N = { { 17, 31.5, 79.52, {} }, { 16, 29.50, 79.55, {} }, { 15, 29.50, 79.50, {} }, { 8, 29.21, 79.20, {} }, { 7, 29.21, 79.21, {} }, { 6, 29.20, 79.21, {} }, { 5, 29.20, 79.20, {} }, { 5, 10.0, 10.0, {} },
			{ 1, 29.1000, 79.1000, {} }, { 2, 29.1000, 79.1001, {} }, { 3, 29.1001, 79.1001, {} } };
		AddBlob(F, TEXT("OSMData"), NodeBlock(N, 100, 0, 0), true);
		TArray<FWayDef> Ways = { Way(100, { { TEXT("building"), TEXT("yes") } }, { 1, 2, 3 }), Way(300, { { TEXT("landuse"), TEXT("grass") } }, { 5, 6, 7, 8, 5 }), Way(15, {}, { 15, 17 }) };
		AddBlob(F, TEXT("OSMData"), WayBlock(Ways), false);
		TArray<FRelDef> Rels = {
			{ 200, T({ { TEXT("natural"), TEXT("water") }, { TEXT("type"), TEXT("multipolygon") }, { TEXT("name"), TEXT("Test Lake") } }), { { 11, 1, TEXT("outer") } } },
			{ 202, T({ { TEXT("boundary"), TEXT("administrative") }, { TEXT("admin_level"), TEXT("5") }, { TEXT("name"), TEXT("Test district") } }), { { 13, 1, TEXT("outer") }, { 15, 1, TEXT("outer") } } },
		};
		AddBlob(F, TEXT("OSMData"), RelBlock(Rels), true);
		FFileHelper::SaveArrayToFile(F, *PathB);
	}
	FHtsOsmLayerOptions O;
	O.PbfFiles = { PathA, PathB };
	O.South = 29.0; O.West = 79.0; O.North = 30.0; O.East = 80.0;
	O.AdminNames = { TEXT("Test") };
	O.OutFolder = Dir / TEXT("out");
	FHtsOsmLayerStats S;
	FString Err;
	const bool bRan = FHtsOsmLayerExtractor::Run(O, S, Err);
	C.Expect(bRan, FString::Printf(TEXT("L01 the layer extraction runs (%s)"), *Err));
	if (!bRan) return;
	C.Expect(S.BadBlobs == 0, FString::Printf(TEXT("L01 no unreadable blob (%lld)"), S.BadBlobs));
	// water.json: A's river, A's lake from the relation (its second file copy is dropped)
	C.Expect(LayerIds(O.OutFolder / TEXT("water.json")) == TArray<int64>({ 104, 109, -200 }), TEXT("L02 water.json: the river (104), the pond (109), the lake of relation 200 as way -200, once"));
	// landcover.json: the forest way, the forest ring of relation 201, the grass of file B; not the open ring 103, not the road 105, not the ring of three refs 110
	{
		const TArray<int64> Ids = LayerIds(O.OutFolder / TEXT("landcover.json"));
		C.Expect(Ids == TArray<int64>({ 102, -201, 300 }), TEXT("L03 landcover.json: forest 102, the ring of relation 201 (-201), grass 300; the open way 103, the road 105, the bare rock of three refs 110 and the park without nodes in the box are left out"));
	}
	// the places and the points of interest
	{
		C.Expect(LayerIds(O.OutFolder / TEXT("places.json")) == TArray<int64>({ 20, 21, 26 }), TEXT("L04 places.json: the village 20, the peak 21, the pass 26 (the town 24 is outside the box)"));
		C.Expect(LayerIds(O.OutFolder / TEXT("pois.json")) == TArray<int64>({ 22, 23, 25 }), TEXT("L04 pois.json: fuel 22, school 23, bus stop 25 (a bakery shop is neither)"));
		rapidjson::Document D;
		TArray<uint8> B;
		if (LayerDoc(O.OutFolder / TEXT("places.json"), D, B))
		{
			const rapidjson::Value& V = D["elements"][0];
			TArray<FString> Keys;
			for (auto M = V["tags"].MemberBegin(); M != V["tags"].MemberEnd(); ++M) Keys.Add(UTF8_TO_TCHAR(M->name.GetString()));
			C.Expect(Keys == TArray<FString>({ TEXT("place"), TEXT("name") }) && FString(UTF8_TO_TCHAR(V["tags"]["name"].GetString())) == TEXT("Gaon \"X\"") && V["lat"].GetDouble() == 29.5 && V["lon"].GetDouble() == 79.6 && FString(V["type"].GetString()) == TEXT("node"), TEXT("L04 a place keeps the wanted tags in order (source is dropped), a quote in the name, its position"));
		}
		const FString Pois = LayerText(O.OutFolder / TEXT("pois.json"));
		C.Expect(Pois.Contains(TEXT("\"name\":\"Schöle\"")) && !Pois.Contains(TEXT("\\u00")), TEXT("L04 non-ASCII text stays UTF-8 (ensure_ascii=False)"), Pois.Left(300));
	}
	// the buildings
	{
		TArray<uint8> Lat, Area, Kind;
		FString E1, E2, E3;
		const FString Npz = O.OutFolder / TEXT("buildings.npz");
		C.Expect(FHtsBuildingInputFiles::ReadNpzMember(Npz, TEXT("lat"), Lat, E1) && FHtsBuildingInputFiles::ReadNpzMember(Npz, TEXT("area"), Area, E2) && FHtsBuildingInputFiles::ReadNpzMember(Npz, TEXT("kind"), Kind, E3), TEXT("L05 buildings.npz holds lat, area and kind"), E1 + E2 + E3);
		TArray<double> LatV, LonV;
		C.Expect(FHtsBuildingInputFiles::ReadNpzDoubles(Npz, TEXT("lat"), LatV, E1) && FHtsBuildingInputFiles::ReadNpzDoubles(Npz, TEXT("lon"), LonV, E2) && LatV.Num() == 2 && LonV.Num() == 2, TEXT("L05 two buildings with data: the house 100 (once, the repeat of file B is dropped) and the hotel 108"), E1 + E2);
		if (LatV.Num() == 2)
		{
			C.Expect(LatV[0] > 29.1000 && LatV[0] < 29.1001 && LonV[0] > 79.1000 && LonV[0] < 79.1001, TEXT("L05 the position is the mean of the nodes"));
			const float A0 = *reinterpret_cast<const float*>(Area.GetData() + Area.Num() - 8), A1 = *reinterpret_cast<const float*>(Area.GetData() + Area.Num() - 4);
			C.Expect(A0 > 60.0f && A0 < 130.0f, FString::Printf(TEXT("L05 a 11 m x 10 m house has about 107 m2 (%.1f)"), A0));
			C.Expect(A1 > 1.0e6f && A1 < 1.3e6f, FString::Printf(TEXT("L05 the hotel (0.01 degree square) has about 1.07 km2 (%.0f)"), A1));
			C.Expect(Kind.Num() >= 2 && Kind[Kind.Num() - 2] == 0 && Kind[Kind.Num() - 1] == 1, TEXT("L05 kinds: house 0, hotel 1 (the temple 107 has only two nodes, so no data, and would be 2)"));
		}
		C.Expect(S.Buildings == 3, FString::Printf(TEXT("L05 three building ways counted: 100, 107 (two nodes) and 108 (%lld)"), S.Buildings));
	}
	// admin.json
	{
		rapidjson::Document D;
		TArray<uint8> B;
		if (LayerDoc(O.OutFolder / TEXT("admin.json"), D, B) && D["elements"].Size() == 1)
		{
			const rapidjson::Value& R = D["elements"][0];
			C.Expect(R["id"].GetInt64() == 202 && FString(R["type"].GetString()) == TEXT("relation"), TEXT("L06 one district: relation 202 (203 has another name, 204 is level 8, 206 has no tags)"));
			C.Expect(R["members"].Size() == 3 && R["members"][0]["ref"].GetInt64() == 13 && R["members"][1]["ref"].GetInt64() == 14 && R["members"][2]["ref"].GetInt64() == 15, TEXT("L06 members: 13, 14 of file A, then 15 of file B (the earlier members stay, the new one is added)"));
			C.Expect(R["members"][1]["geometry"].Size() == 3 && R["members"][1]["geometry"][1]["lat"].GetDouble() == 31.5, TEXT("L06 way 14 has all three nodes, also the one outside the box (a district is whole)"));
			C.Expect(FString(R["members"][0]["role"].GetString()) == TEXT("outer"), TEXT("L06 the role of a member"));
		}
		else C.Expect(false, TEXT("L06 admin.json has one relation"));
	}
	// two runs, same bytes
	{
		FHtsOsmLayerOptions O2 = O;
		O2.OutFolder = Dir / TEXT("out2");
		FHtsOsmLayerStats S2;
		FString Err2;
		bool bSame = FHtsOsmLayerExtractor::Run(O2, S2, Err2);
		for (const TCHAR* F : { TEXT("water.json"), TEXT("landcover.json"), TEXT("places.json"), TEXT("pois.json"), TEXT("admin.json"), TEXT("buildings.npz") })
		{
			TArray<uint8> A, B;
			bSame = bSame && FFileHelper::LoadFileToArray(A, *(O.OutFolder / F)) && FFileHelper::LoadFileToArray(B, *(O2.OutFolder / F)) && A == B;
		}
		C.Expect(bSame, TEXT("L07 two runs of the same input write the same bytes"), Err2);
	}
	// nothing inside the box: valid, empty files (a file without relations: the nodes of relation ways are kept wherever they lie, so file A would still give its ring ways)
	{
		{
			TArray<uint8> F;
			TArray<FNodeDef> N = { { 1, 29.1000, 79.1000, {} }, { 2, 29.1000, 79.1001, {} }, { 3, 29.1001, 79.1001, {} } };
			AddBlob(F, TEXT("OSMData"), NodeBlock(N, 100, 0, 0), true);
			AddBlob(F, TEXT("OSMData"), WayBlock({ Way(100, { { TEXT("building"), TEXT("yes") } }, { 1, 2, 3 }), Way(101, { { TEXT("landuse"), TEXT("forest") } }, { 1, 2, 3, 1 }) }), true);
			FFileHelper::SaveArrayToFile(F, *(Dir / TEXT("c.osm.pbf")));
		}
		FHtsOsmLayerOptions O3 = O;
		O3.PbfFiles = { Dir / TEXT("c.osm.pbf") };
		O3.South = 10.0; O3.North = 11.0; O3.West = 10.0; O3.East = 11.0;
		O3.AdminNames.Reset();
		O3.OutFolder = Dir / TEXT("out_empty");
		IFileManager::Get().MakeDirectory(*O3.OutFolder, true);
		FFileHelper::SaveStringToFile(TEXT("stale"), *(O3.OutFolder / TEXT("buildings.npz")));                     // the file of an earlier run must not stay next to the fresh layers
		O3.BatchBlobs = 0;                                                                                          // and a batch of 0 blobs is taken as 1
		FHtsOsmLayerStats S3;
		FString Err3 = TEXT("left over from an earlier call");
		C.Expect(FHtsOsmLayerExtractor::Run(O3, S3, Err3) && Err3.IsEmpty(), TEXT("L08 a box without a node is not an error, an Err left over from the caller does not fail the run"), Err3);
		C.Expect(LayerText(O3.OutFolder / TEXT("water.json")) == TEXT("{\n \"version\": 0.6,\n \"generator\": \"HtsWorldGen BuildOsmLayers\",\n \"elements\": [\n\n ]\n}\n") && LayerIds(O3.OutFolder / TEXT("admin.json")).Num() == 0 && !IFileManager::Get().FileExists(*(O3.OutFolder / TEXT("buildings.npz"))), TEXT("L08 empty element lists, no buildings.npz (Python writes it only for at least one building)"));
	}
	// the first block only
	{
		FHtsOsmLayerOptions O4 = O;
		O4.MaxBlobs = 1;
		O4.OutFolder = Dir / TEXT("out_one");
		FHtsOsmLayerStats S4;
		FString Err4;
		C.Expect(FHtsOsmLayerExtractor::Run(O4, S4, Err4) && S4.Water == 0 && S4.Land == 0 && S4.Places == 3, TEXT("L09 one block per file and scan: only the nodes of file A (3 places), no way, no relation"), Err4);
	}
	// breaks
	{
		FHtsOsmLayerOptions B1 = O;
		B1.PbfFiles = { Dir / TEXT("missing.osm.pbf") };
		B1.OutFolder = Dir / TEXT("out_bad");
		FHtsOsmLayerStats S1;
		FString E1;
		C.Expect(!FHtsOsmLayerExtractor::Run(B1, S1, E1) && E1.Contains(TEXT("missing.osm.pbf")), TEXT("L10 a missing pbf file is named"), E1);
		TArray<uint8> Whole;
		FFileHelper::LoadFileToArray(Whole, *PathA);
		TArray<uint8> Half;
		Half.Append(Whole.GetData(), Whole.Num() / 2);
		FFileHelper::SaveArrayToFile(Half, *(Dir / TEXT("half.osm.pbf")));
		B1.PbfFiles = { Dir / TEXT("half.osm.pbf") };
		FString E2;
		const bool bHalf = FHtsOsmLayerExtractor::Run(B1, S1, E2);
		C.Expect(!bHalf ? !E2.IsEmpty() : true, TEXT("L10 half a file is an error with a message or a run of the blocks that are whole, not a crash"), E2);
		FFileHelper::SaveStringToFile(TEXT("this is not a pbf file, it is text of some length for the reader to choke on"), *(Dir / TEXT("text.osm.pbf")));
		B1.PbfFiles = { Dir / TEXT("text.osm.pbf") };
		FString E3;
		const bool bText = FHtsOsmLayerExtractor::Run(B1, S1, E3);
		C.Expect(!bText ? !E3.IsEmpty() : true, TEXT("L10 a text file is an error with a message (or no blocks), not a crash"), E3);
		FFileHelper::SaveArrayToFile(TArray<uint8>(), *(Dir / TEXT("empty.osm.pbf")));
		B1.PbfFiles = { Dir / TEXT("empty.osm.pbf") };
		FString E4;
		C.Expect(FHtsOsmLayerExtractor::Run(B1, S1, E4), TEXT("L10 an empty file has no blocks: empty layers"), E4);
		B1.PbfFiles = { PathA };
		const FString Blocked = Dir / TEXT("blocked");
		FFileHelper::SaveStringToFile(TEXT("x"), *Blocked);
		B1.OutFolder = Blocked;
		FString E5;
		C.Expect(!FHtsOsmLayerExtractor::Run(B1, S1, E5) && !E5.IsEmpty(), TEXT("L10 an output folder that is a file is an error"), E5);
		// the regions file
		FFileHelper::SaveStringToFile(TEXT("{\"regions\":{\"uk\":{\"districts\":[\"Almora\",\"Bageshwar\"],\"states\":[\"Uttarakhand\"],\"pbf\":[\"central-zone\",\"nepal\"],\"download_bbox\":[28.4,77.55,31.5,81.1]},\"bad\":{\"download_bbox\":[1,2]},\"nobox\":{}}}"), *(Dir / TEXT("regions.json")));
		FHtsOsmLayerOptions R;
		FString E6;
		C.Expect(FHtsOsmLayerExtractor::LoadRegion(Dir / TEXT("regions.json"), TEXT("uk"), Dir / TEXT("pbf"), R, E6) && R.South == 28.4 && R.West == 77.55 && R.North == 31.5 && R.East == 81.1 && R.AdminNames.Num() == 3 && R.PbfFiles.Num() == 2 && R.PbfFiles[0].EndsWith(TEXT("central-zone.osm.pbf")), TEXT("L11 a region gives its box, its district and state names and its pbf files"), E6);
		C.Expect(!FHtsOsmLayerExtractor::LoadRegion(Dir / TEXT("regions.json"), TEXT("nope"), Dir, R, E6) && E6.Contains(TEXT("nope")), TEXT("L11 an unknown region is named"), E6);
		C.Expect(!FHtsOsmLayerExtractor::LoadRegion(Dir / TEXT("regions.json"), TEXT("bad"), Dir, R, E6) && E6.Contains(TEXT("download_bbox")), TEXT("L11 a box of two numbers is refused"), E6);
		C.Expect(!FHtsOsmLayerExtractor::LoadRegion(Dir / TEXT("regions.json"), TEXT("nobox"), Dir, R, E6), TEXT("L11 a region without a box is refused"), E6);
		FFileHelper::SaveStringToFile(TEXT("[1]"), *(Dir / TEXT("list.json")));
		C.Expect(!FHtsOsmLayerExtractor::LoadRegion(Dir / TEXT("list.json"), TEXT("uk"), Dir, R, E6), TEXT("L11 a regions file that is a list is refused, no crash"), E6);
		C.Expect(!FHtsOsmLayerExtractor::LoadRegion(Dir / TEXT("none.json"), TEXT("uk"), Dir, R, E6), TEXT("L11 a missing regions file is an error"), E6);
	}
}
