// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests): the corridor OSM snapshot against small .osm.pbf files of known content, written here with a minimal encoder.

struct FPbfEnc
{
	TArray<uint8> B;
	void Varint(uint64 V) { while (V >= 0x80) { B.Add(static_cast<uint8>(V | 0x80)); V >>= 7; } B.Add(static_cast<uint8>(V)); }
	void Key(uint32 Field, uint32 Type) { Varint((static_cast<uint64>(Field) << 3) | Type); }
	void Uint(uint32 Field, uint64 V) { Key(Field, 0); Varint(V); }
	void Bytes(uint32 Field, const TArray<uint8>& D) { Key(Field, 2); Varint(D.Num()); B.Append(D); }
	void Text(uint32 Field, const FString& S) { FTCHARToUTF8 C(*S); Key(Field, 2); Varint(C.Length()); B.Append(reinterpret_cast<const uint8*>(C.Get()), C.Length()); }
	static uint64 Zig(int64 V) { return (static_cast<uint64>(V) << 1) ^ static_cast<uint64>(V >> 63); }
	void PackedSints(uint32 Field, const TArray<int64>& V) { FPbfEnc P; for (int64 X : V) P.Varint(Zig(X)); Bytes(Field, P.B); }
	void PackedUints(uint32 Field, const TArray<uint64>& V) { FPbfEnc P; for (uint64 X : V) P.Varint(X); Bytes(Field, P.B); }
};

struct FPbfNode { int64 Id; double Lat, Lon; int32 Ver; int64 Ts; TArray<TPair<FString, FString>> Tags; };
struct FPbfWay { int64 Id; int32 Ver; int64 Ts; TArray<int64> Refs; TArray<TPair<FString, FString>> Tags; };
struct FPbfRel { int64 Id; int32 Ver; int64 Ts; TArray<TPair<int64, FString>> WayMembers; TArray<TPair<FString, FString>> Tags; int64 NodeMember = 0; };   // NodeMember: one node member too when > 0

/** One .osm.pbf: an OSMHeader blob (replication timestamp when Ts > 0), one block of dense nodes, one block of ways, one block of relations (raw blobs, default granularities). */
TArray<uint8> WritePbf(const TArray<FPbfNode>& Nodes, const TArray<FPbfWay>& Ways, int64 HeaderTs, const FString& Program, const TArray<FPbfRel>& Rels = {})
{
	auto Frame = [](TArray<uint8>& File, const TCHAR* Type, const TArray<uint8>& Payload)
	{
		FPbfEnc Blob; Blob.Bytes(1, Payload); Blob.Uint(2, Payload.Num());
		FPbfEnc Hdr; Hdr.Text(1, Type); Hdr.Uint(3, Blob.B.Num());
		const uint32 L = Hdr.B.Num();
		File.Add(static_cast<uint8>(L >> 24)); File.Add(static_cast<uint8>(L >> 16)); File.Add(static_cast<uint8>(L >> 8)); File.Add(static_cast<uint8>(L));
		File.Append(Hdr.B); File.Append(Blob.B);
	};
	TArray<uint8> File;
	{
		FPbfEnc H; H.Text(4, TEXT("OsmSchema-V0.6")); H.Text(4, TEXT("DenseNodes")); H.Text(16, Program);
		if (HeaderTs > 0) H.Uint(32, static_cast<uint64>(HeaderTs));
		Frame(File, TEXT("OSMHeader"), H.B);
	}
	auto Block = [&](TFunctionRef<void(TArray<FString>&, FPbfEnc&)> Group)
	{
		TArray<FString> S; S.Add(FString());
		FPbfEnc G;
		Group(S, G);
		FPbfEnc St; for (const FString& X : S) St.Text(1, X);
		FPbfEnc Pb; Pb.Bytes(1, St.B); Pb.Bytes(2, G.B);
		Frame(File, TEXT("OSMData"), Pb.B);
	};
	auto Str = [](TArray<FString>& S, const FString& V) { int32 I = S.IndexOfByPredicate([&](const FString& X) { return X.Equals(V, ESearchCase::CaseSensitive); }); return I == INDEX_NONE ? S.Add(V) : I; };
	if (Nodes.Num())
	{
		Block([&](TArray<FString>& S, FPbfEnc& G)
		{
			TArray<int64> Ids, Lats, Lons, Vers, Tss; TArray<uint64> Kv;
			int64 PId = 0, PLa = 0, PLo = 0, PTs = 0;
			for (const FPbfNode& N : Nodes)
			{
				const int64 La = FMath::RoundToInt64(N.Lat * 1e7), Lo = FMath::RoundToInt64(N.Lon * 1e7);
				Ids.Add(N.Id - PId); Lats.Add(La - PLa); Lons.Add(Lo - PLo); Vers.Add(N.Ver); Tss.Add(N.Ts - PTs);
				PId = N.Id; PLa = La; PLo = Lo; PTs = N.Ts;
				for (const auto& T : N.Tags) { Kv.Add(Str(S, T.Key)); Kv.Add(Str(S, T.Value)); }
				Kv.Add(0);
			}
			FPbfEnc Info; { FPbfEnc V; for (int64 X : Vers) V.Varint(static_cast<uint64>(X)); Info.Bytes(1, V.B); } Info.PackedSints(2, Tss);
			FPbfEnc D; D.PackedSints(1, Ids); D.Bytes(5, Info.B); D.PackedSints(8, Lats); D.PackedSints(9, Lons); D.PackedUints(10, Kv);
			G.Bytes(2, D.B);
		});
	}
	if (Ways.Num())
	{
		Block([&](TArray<FString>& S, FPbfEnc& G)
		{
			for (const FPbfWay& W : Ways)
			{
				TArray<uint64> K, V; for (const auto& T : W.Tags) { K.Add(Str(S, T.Key)); V.Add(Str(S, T.Value)); }
				TArray<int64> R; int64 P = 0; for (int64 X : W.Refs) { R.Add(X - P); P = X; }
				FPbfEnc Info; Info.Uint(1, W.Ver); Info.Uint(2, static_cast<uint64>(W.Ts));
				FPbfEnc E; E.Uint(1, static_cast<uint64>(W.Id)); E.PackedUints(2, K); E.PackedUints(3, V); E.Bytes(4, Info.B); E.PackedSints(8, R);
				G.Bytes(3, E.B);
			}
		});
	}
	if (Rels.Num())
	{
		Block([&](TArray<FString>& S, FPbfEnc& G)
		{
			for (const FPbfRel& Rl : Rels)
			{
				TArray<uint64> K, V; for (const auto& T : Rl.Tags) { K.Add(Str(S, T.Key)); V.Add(Str(S, T.Value)); }
				TArray<uint64> Roles, Types; TArray<int64> Mem; int64 P = 0;
				if (Rl.NodeMember > 0) { Roles.Add(Str(S, TEXT("label"))); Types.Add(0); Mem.Add(Rl.NodeMember - P); P = Rl.NodeMember; }
				for (const auto& M : Rl.WayMembers) { Roles.Add(Str(S, M.Value)); Types.Add(1); Mem.Add(M.Key - P); P = M.Key; }
				FPbfEnc Info; Info.Uint(1, Rl.Ver); Info.Uint(2, static_cast<uint64>(Rl.Ts));
				FPbfEnc E; E.Uint(1, static_cast<uint64>(Rl.Id)); E.PackedUints(2, K); E.PackedUints(3, V); E.Bytes(4, Info.B); E.PackedUints(8, Roles); E.PackedSints(9, Mem); E.PackedUints(10, Types);
				G.Bytes(4, E.B);
			}
		});
	}
	return File;
}

void OsmWater(FChecks& C, const FString& Work);

void OsmSnapshot(FChecks& C, const FString& Work)
{
	using TP = TPair<FString, FString>;
	IFileManager::Get().MakeDirectory(*Work, true);
	const FString A = Work / TEXT("a.osm.pbf"), B = Work / TEXT("b.osm.pbf");
	{
		TArray<FPbfNode> N = {
			{ 1, 29.60, 79.60, 2, 1650000000, { TP(TEXT("highway"), TEXT("street_lamp")) } },
			{ 2, 29.61, 79.61, 7, 1700000000, {} },
			{ 3, 29.62, 79.62, 1, 1600000000, {} },
			{ 4, 30.50, 80.50, 1, 1600000000, {} },
			{ 5, 29.63, 79.63, 1, 1600000000, {} },
			{ 6, 29.64, 79.64, 4, 1690000000, { TP(TEXT("place"), TEXT("village")), TP(TEXT("name"), TEXT("Kosi")) } } };
		TArray<FPbfWay> W = {
			{ 10, 3, 1600000123, { 2, 3, 4 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.5")), TP(TEXT("lit"), TEXT("no")), TP(TEXT("incline"), TEXT("8%")), TP(TEXT("foo:bar"), TEXT("baz")) } },
			{ 11, 1, 1600000000, { 4 }, { TP(TEXT("highway"), TEXT("primary")) } },
			{ 12, 1, 1600000000, { 2, 3 }, { TP(TEXT("waterway"), TEXT("river")) } },
			{ 13, 2, 1600000000, { 3, 2 }, { TP(TEXT("highway"), TEXT("footway")), TP(TEXT("note"), TEXT("")) } } };
		FFileHelper::SaveArrayToFile(WritePbf(N, W, 1792000000, TEXT("corridor-test")), *A);
	}
	{
		TArray<FPbfNode> N = { { 2, 29.61, 79.61, 7, 1700000000, {} }, { 7, 29.65, 79.65, 1, 1600000000, {} } };
		TArray<FPbfWay> W = { { 10, 9, 1700000000, { 2, 3 }, { TP(TEXT("highway"), TEXT("primary")) } }, { 14, 1, 1600000000, { 7, 2 }, { TP(TEXT("highway"), TEXT("service")) } } };
		FFileHelper::SaveArrayToFile(WritePbf(N, W, 0, TEXT("corridor-test-b")), *B);
	}
	FHtsCorridorOsm O; FString Err;
	const bool bOk = FHtsCorridorOsm::Extract({ A, B }, 29.5, 79.5, 29.7, 79.7, O, Err);
	C.Check(bOk, FString::Printf(TEXT("E1 extract runs (%s)"), *Err));
	TArray<int64> NodeIds; for (const FHtsOsmNodeRec& N : O.Nodes) NodeIds.Add(N.Id);
	TArray<int64> WayIds; for (const FHtsOsmWayRec& W : O.Ways) WayIds.Add(W.Id);
	C.Check(NodeIds == TArray<int64>({ 1, 2, 3, 6, 7 }), FString::Printf(TEXT("E1 nodes kept = tagged + on kept ways, in the box (got %s)"), *FString::JoinBy(NodeIds, TEXT(","), [](int64 X) { return FString::Printf(TEXT("%lld"), X); })));
	C.Check(WayIds == TArray<int64>({ 10, 12, 13, 14 }), FString::Printf(TEXT("E1 ways kept = highway or waterway with a node in the box (got %s)"), *FString::JoinBy(WayIds, TEXT(","), [](int64 X) { return FString::Printf(TEXT("%lld"), X); })));
	C.Check(O.DuplicateWays == 1 && O.DuplicateNodes == 1, TEXT("E5 a way and a node in two files: the first file wins, counted"));
	if (O.Ways.Num() == 4)
	{
		const FHtsOsmWayRec& W = O.Ways[0];
		C.Check(W.Version == 3 && W.Timestamp == 1600000123 && W.Refs == TArray<int64>({ 2, 3, 4 }), TEXT("E3 way 10: version, timestamp, all refs (also the one outside the box)"));
		C.Check(W.Tags.Num() == 5 && W.Tags.Find(TEXT("foo:bar")) && *W.Tags.Find(TEXT("foo:bar")) == TEXT("baz") && W.Tags.Find(TEXT("incline")) && *W.Tags.Find(TEXT("incline")) == TEXT("8%"), TEXT("E2 every tag kept as mapped (no keep list)"));
		C.Check(W.Tags.Find(TEXT("highway")) && *W.Tags.Find(TEXT("highway")) == TEXT("tertiary"), TEXT("E5 first file's version of way 10"));
		const FString* Note = O.Ways[2].Tags.Find(TEXT("note"));
		C.Check(Note && Note->IsEmpty(), TEXT("E2 an empty tag value is kept"));
	}
	const int32 N2 = O.FindNode(2), N1 = O.FindNode(1), N4 = O.FindNode(4);
	C.Check(N2 != INDEX_NONE && O.Nodes[N2].Version == 7 && O.Nodes[N2].Timestamp == 1700000000 && FMath::Abs(O.Nodes[N2].Lat - 29.61) < 1e-9, TEXT("E3 node version, timestamp, position"));
	C.Check(N1 != INDEX_NONE && O.Nodes[N1].Tags.Find(TEXT("highway")) && *O.Nodes[N1].Tags.Find(TEXT("highway")) == TEXT("street_lamp"), TEXT("E4 a street lamp node is kept with its tags"));
	C.Check(N4 == INDEX_NONE, TEXT("E4 a node outside the box has no record"));
	C.Check(O.Files.Num() == 2 && O.Files[0].ReplicationTimestamp == 1792000000 && O.Files[0].WritingProgram == TEXT("corridor-test") && O.Files[1].ReplicationTimestamp == 0 && O.Files[0].Size > 0, TEXT("E6 header of each file: replication timestamp, program, size"));
	// round trip
	const FString J = Work / TEXT("snap.json");
	FHtsCorridorOsm L;
	const bool bSave = O.SaveJson(J, Err), bLoad = bSave && FHtsCorridorOsm::LoadJson(J, L, Err);
	C.Check(bSave && bLoad, FString::Printf(TEXT("E7 save + load (%s)"), *Err));
	bool bSame = L.Nodes.Num() == O.Nodes.Num() && L.Ways.Num() == O.Ways.Num() && L.Files.Num() == O.Files.Num() && L.South == O.South && L.East == O.East;
	for (int32 i = 0; bSame && i < O.Nodes.Num(); ++i) bSame = L.Nodes[i].Id == O.Nodes[i].Id && L.Nodes[i].Lat == O.Nodes[i].Lat && L.Nodes[i].Lon == O.Nodes[i].Lon && L.Nodes[i].Version == O.Nodes[i].Version && L.Nodes[i].Timestamp == O.Nodes[i].Timestamp && L.Nodes[i].Tags.Keys == O.Nodes[i].Tags.Keys && L.Nodes[i].Tags.Values == O.Nodes[i].Tags.Values;
	for (int32 i = 0; bSame && i < O.Ways.Num(); ++i) bSame = L.Ways[i].Id == O.Ways[i].Id && L.Ways[i].Refs == O.Ways[i].Refs && L.Ways[i].Tags.Keys == O.Ways[i].Tags.Keys && L.Ways[i].Tags.Values == O.Ways[i].Tags.Values && L.Ways[i].Timestamp == O.Ways[i].Timestamp;
	C.Check(bSame && L.Files.Num() == 2 && L.Files[0].ReplicationTimestamp == 1792000000, TEXT("E7 the loaded snapshot equals the saved one (positions to the bit)"));
	// break: a cut file, a missing file, a tag with quotes and a backslash
	{
		TArray<uint8> Bytes; FFileHelper::LoadFileToArray(Bytes, *A);
		Bytes.SetNum(Bytes.Num() - 7);
		const FString Cut = Work / TEXT("cut.osm.pbf");
		FFileHelper::SaveArrayToFile(Bytes, *Cut);
		FHtsCorridorOsm X; FString E2;
		C.Check(!FHtsCorridorOsm::Extract({ Cut }, 29.5, 79.5, 29.7, 79.7, X, E2) && !E2.IsEmpty(), TEXT("E8 a cut file fails with a message"));
		C.Check(!FHtsCorridorOsm::Extract({ Work / TEXT("missing.osm.pbf") }, 29.5, 79.5, 29.7, 79.7, X, E2) && E2.Contains(TEXT("missing")), TEXT("E8 a missing file fails with its name"));
		C.Check(!FHtsCorridorOsm::Extract({ A }, 29.7, 79.5, 29.5, 79.7, X, E2), TEXT("E8 an empty box (south > north) is refused"));
	}
	{
		TArray<FPbfNode> N = { { 2, 29.61, 79.61, 1, 1, {} }, { 3, 29.62, 79.62, 1, 1, {} } };
		TArray<FPbfWay> W = { { 20, 1, 1, { 2, 3 }, { TP(TEXT("highway"), TEXT("residential")), TP(TEXT("name"), TEXT("Lala \"Bazaar\" \\ Road \x0928")) } } };
		const FString Q = Work / TEXT("quote.osm.pbf");
		FFileHelper::SaveArrayToFile(WritePbf(N, W, 0, TEXT("q")), *Q);
		FHtsCorridorOsm X, Y; FString E3;
		const bool b1 = FHtsCorridorOsm::Extract({ Q }, 29.5, 79.5, 29.7, 79.7, X, E3) && X.SaveJson(Work / TEXT("quote.json"), E3) && FHtsCorridorOsm::LoadJson(Work / TEXT("quote.json"), Y, E3);
		C.Check(b1 && Y.Ways.Num() == 1 && Y.Ways[0].Tags.Values == X.Ways[0].Tags.Values, TEXT("E8 quotes, backslash and Devanagari survive the JSON round trip"));
	}
	OsmWater(C, Work);
}

/** E9: the water of the box (producer, 30 Oct: rivers are core). Waterway lines, water areas, and water multipolygons with their untagged member ways (read in a second pass:
 *  in a sorted file the ways come before the relation that names them). Other relations, members outside the box and untagged ways of no water relation stay out. */
void OsmWater(FChecks& C, const FString& Work)
{
	using TP = TPair<FString, FString>;
	using TM = TPair<int64, FString>;
	auto Ids = [](const auto& Arr) { TArray<int64> I; for (const auto& X : Arr) I.Add(X.Id); return I; };
	auto Txt = [](const TArray<int64>& I) { return FString::JoinBy(I, TEXT(","), [](int64 X) { return FString::Printf(TEXT("%lld"), X); }); };
	TArray<FPbfNode> N;
	for (int32 k = 0; k < 8; ++k) N.Add({ 40 + k, 29.60 + 0.001 * k, 79.60 + 0.001 * (k % 3), 1, 1, {} });
	N.Add({ 48, 30.50, 80.50, 1, 1, {} }); N.Add({ 49, 30.51, 80.51, 1, 1, {} });
	TArray<FPbfWay> W = {
		{ 20, 1, 1, { 40, 41 }, { TP(TEXT("waterway"), TEXT("stream")) } },
		{ 21, 1, 1, { 42, 43, 44, 42 }, { TP(TEXT("natural"), TEXT("water")) } },
		{ 22, 1, 1, { 40, 41 }, { TP(TEXT("building"), TEXT("yes")) } },
		{ 23, 1, 1, { 42, 44, 43, 42 }, { TP(TEXT("landuse"), TEXT("reservoir")) } },
		{ 30, 2, 5, { 45, 46, 47, 45 }, {} },
		{ 31, 1, 1, { 48, 49, 48 }, {} },
		{ 32, 1, 1, { 45, 46 }, {} },
		{ 33, 1, 1, { 40, 43 }, { TP(TEXT("power"), TEXT("minor_line")), TP(TEXT("voltage"), TEXT("11000")) } },
		{ 34, 1, 1, { 48, 49 }, { TP(TEXT("power"), TEXT("line")) } } };
	TArray<FPbfRel> R = {
		{ 100, 3, 7, { TM(30, TEXT("outer")) }, { TP(TEXT("type"), TEXT("multipolygon")), TP(TEXT("natural"), TEXT("water")), TP(TEXT("water"), TEXT("river")) }, 40 },
		{ 101, 1, 1, { TM(31, TEXT("outer")) }, { TP(TEXT("type"), TEXT("multipolygon")), TP(TEXT("natural"), TEXT("water")) } },
		{ 102, 1, 1, { TM(32, TEXT("")) }, { TP(TEXT("type"), TEXT("route")), TP(TEXT("route"), TEXT("bus")) } },
		{ 103, 1, 1, { TM(30, TEXT("outer")) }, { TP(TEXT("type"), TEXT("multipolygon")), TP(TEXT("building"), TEXT("yes")) } },
		{ 104, 1, 1, {}, { TP(TEXT("type"), TEXT("multipolygon")), TP(TEXT("natural"), TEXT("water")) }, 41 } };     // break: a water relation of a node only
	const FString F = Work / TEXT("water.osm.pbf");
	FFileHelper::SaveArrayToFile(WritePbf(N, W, 0, TEXT("w"), R), *F);
	FHtsCorridorOsm O; FString Err;
	C.Check(FHtsCorridorOsm::Extract({ F }, 29.5, 79.5, 29.7, 79.7, O, Err), FString::Printf(TEXT("E9 extract with relations runs (%s)"), *Err));
	C.Check(Ids(O.Ways) == TArray<int64>({ 20, 21, 23, 30, 33 }), FString::Printf(TEXT("E9 ways = stream, water area, reservoir, the untagged outer of a water multipolygon, a power line in the box (the kit hangs wires between its poles); not a building, a member or a power line outside the box, or a route's way (got %s)"), *Txt(Ids(O.Ways))));
	C.Check(Ids(O.Relations) == TArray<int64>({ 100 }), FString::Printf(TEXT("E9 relations = water multipolygons with a member in the box only (got %s)"), *Txt(Ids(O.Relations))));
	if (O.Relations.Num() == 1)
	{
		const FHtsOsmRelRec& Rl = O.Relations[0];
		C.Check(Rl.Ways == TArray<int64>({ 30 }) && Rl.Roles == TArray<FString>({ TEXT("outer") }), TEXT("E9 a relation keeps its way members and roles (node members dropped)"));
		C.Check(Rl.Version == 3 && Rl.Timestamp == 7 && Rl.Tags.Find(TEXT("water")) && *Rl.Tags.Find(TEXT("water")) == TEXT("river"), TEXT("E9 a relation keeps its version, timestamp and every tag"));
	}
	C.Check(O.FindNode(45) != INDEX_NONE && O.FindNode(47) != INDEX_NONE, TEXT("E9 the nodes of a member way are kept"));
	FHtsCorridorOsm L;
	const bool bRt = O.SaveJson(Work / TEXT("water.json"), Err) && FHtsCorridorOsm::LoadJson(Work / TEXT("water.json"), L, Err);
	C.Check(bRt && Ids(L.Relations) == Ids(O.Relations) && L.Relations.Num() == 1 && L.Relations[0].Ways == O.Relations[0].Ways && L.Relations[0].Roles == O.Relations[0].Roles && L.Relations[0].Tags.Values == O.Relations[0].Tags.Values && L.Relations[0].Version == 3,
		FString::Printf(TEXT("E9 relations survive the JSON round trip (%s)"), *Err));
	// break: a member that is not [id, "role"]
	const FString Bad = Work / TEXT("water_bad.json");
	FFileHelper::SaveStringToFile(TEXT("{\"box\":[29.5,79.5,29.7,79.7],\"nodes\":[],\"ways\":[],\"relations\":[{\"id\":5,\"v\":1,\"t\":1,\"members\":[[30]],\"tags\":{}}]}"), *Bad);
	FHtsCorridorOsm B; FString E2;
	C.Check(!FHtsCorridorOsm::LoadJson(Bad, B, E2) && E2.Contains(TEXT("bad member")), FString::Printf(TEXT("E9 break: a malformed relation member fails with a message (%s)"), *E2));
}
