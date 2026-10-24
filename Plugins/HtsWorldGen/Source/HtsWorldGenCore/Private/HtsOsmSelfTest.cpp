#include "HtsOsmExtract.h"

#include "HAL/FileManager.h"
#include "HtsBuildingInputFiles.h"
#include "HtsOsmLayerExtract.h"
#include "HtsWorldGenCore.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

/**
 * Self test of the .osm.pbf reader and the road / control extraction: small files of known content are written with a minimal protocol buffer encoder (dense nodes with offsets and a granularity other than 100,
 * ways, a zlib blob and a raw blob, an OSMHeader blob to skip, a second file with a duplicate way and nodes in descending order), read back with FHtsOsmExtractor, and every number is checked.
 */
namespace
{
	struct FEnc
	{
		TArray<uint8> B;
		void Varint(uint64 V) { while (V >= 0x80) { B.Add(static_cast<uint8>(V | 0x80)); V >>= 7; } B.Add(static_cast<uint8>(V)); }
		void Key(uint32 Field, uint32 Type) { Varint((static_cast<uint64>(Field) << 3) | Type); }
		void Uint(uint32 Field, uint64 V) { Key(Field, 0); Varint(V); }
		void Bytes(uint32 Field, const TArray<uint8>& D) { Key(Field, 2); Varint(D.Num()); B.Append(D); }
		void Text(uint32 Field, const FString& S) { FTCHARToUTF8 C(*S); Key(Field, 2); Varint(C.Length()); B.Append(reinterpret_cast<const uint8*>(C.Get()), C.Length()); }
		static uint64 Zig(int64 V) { return (static_cast<uint64>(V) << 1) ^ static_cast<uint64>(V >> 63); }
		void PackedSints(uint32 Field, const TArray<int64>& V) { FEnc P; for (int64 X : V) P.Varint(Zig(X)); Bytes(Field, P.B); }
		void PackedUints(uint32 Field, const TArray<uint64>& V) { FEnc P; for (uint64 X : V) P.Varint(X); Bytes(Field, P.B); }
	};

	using FTagList = TArray<TPair<FString, FString>>;

	struct FStrings
	{
		TArray<FString> S;
		FStrings() { S.Add(FString()); }                          // index 0 is the empty string
		int32 Add(const FString& V) { int32 I = S.IndexOfByPredicate([&V](const FString& X) { return X.Equals(V, ESearchCase::CaseSensitive); }); if (I == INDEX_NONE) I = S.Add(V); return I; }       // (FString == ignores the case: "Landuse" would become "landuse")
		TArray<uint8> Encode() const { FEnc E; for (const FString& V : S) E.Text(1, V); return E.B; }
	};

	struct FNodeDef { int64 Id; double Lat, Lon; FTagList Tags; };
	struct FWayDef { int64 Id; FTagList Tags; TArray<int64> Refs; };

	TArray<uint8> Block(const FStrings& St, const TArray<uint8>& Group, int64 Gran, int64 LatOff, int64 LonOff)
	{
		FEnc E;
		E.Bytes(1, St.Encode());
		E.Bytes(2, Group);
		if (Gran != 100) E.Uint(17, static_cast<uint64>(Gran));
		if (LatOff != 0) E.Uint(19, static_cast<uint64>(LatOff));
		if (LonOff != 0) E.Uint(20, static_cast<uint64>(LonOff));
		return E.B;
	}

	TArray<uint8> NodeBlock(const TArray<FNodeDef>& Nodes, int64 Gran, int64 LatOff, int64 LonOff)
	{
		FStrings St;
		TArray<int64> Ids, Lats, Lons;
		TArray<uint64> Kv;
		bool bTags = false;
		int64 PId = 0, PLa = 0, PLo = 0;
		for (const FNodeDef& N : Nodes)
		{
			const int64 La = FMath::RoundToInt64((N.Lat * 1.0e9 - static_cast<double>(LatOff)) / static_cast<double>(Gran));
			const int64 Lo = FMath::RoundToInt64((N.Lon * 1.0e9 - static_cast<double>(LonOff)) / static_cast<double>(Gran));
			Ids.Add(N.Id - PId); Lats.Add(La - PLa); Lons.Add(Lo - PLo);
			PId = N.Id; PLa = La; PLo = Lo;
			for (const TPair<FString, FString>& T : N.Tags) { Kv.Add(St.Add(T.Key)); Kv.Add(St.Add(T.Value)); bTags = true; }
			Kv.Add(0);
		}
		FEnc Dense;
		Dense.PackedSints(1, Ids); Dense.PackedSints(8, Lats); Dense.PackedSints(9, Lons);
		if (bTags) Dense.PackedUints(10, Kv);
		FEnc Group;
		Group.Bytes(2, Dense.B);
		return Block(St, Group.B, Gran, LatOff, LonOff);
	}

	TArray<uint8> WayBlock(const TArray<FWayDef>& Ways)
	{
		FStrings St;
		FEnc Group;
		for (const FWayDef& W : Ways)
		{
			TArray<uint64> K, V;
			for (const TPair<FString, FString>& T : W.Tags) { K.Add(St.Add(T.Key)); V.Add(St.Add(T.Value)); }
			TArray<int64> Deltas;
			int64 Prev = 0;
			for (int64 R : W.Refs) { Deltas.Add(R - Prev); Prev = R; }
			FEnc Way;
			Way.Uint(1, static_cast<uint64>(W.Id));
			if (K.Num()) { Way.PackedUints(2, K); Way.PackedUints(3, V); }
			Way.PackedSints(8, Deltas);
			Group.Bytes(3, Way.B);
		}
		return Block(St, Group.B, 100, 0, 0);
	}

	/** One blob (zlib or raw) with its header, as it stands in the file. */
	void AddBlob(TArray<uint8>& File, const TCHAR* Type, const TArray<uint8>& Payload, bool bZlib)
	{
		FEnc Blob;
		if (bZlib)
		{
			TArray<uint8> Z;
			int32 Size = FCompression::CompressMemoryBound(NAME_Zlib, Payload.Num());
			Z.SetNumUninitialized(Size);
			FCompression::CompressMemory(NAME_Zlib, Z.GetData(), Size, Payload.GetData(), Payload.Num());
			Z.SetNum(Size);
			Blob.Uint(2, Payload.Num());
			Blob.Bytes(3, Z);
		}
		else
		{
			Blob.Bytes(1, Payload);
		}
		FEnc Head;
		Head.Text(1, Type);
		Head.Uint(3, Blob.B.Num());
		const uint32 L = Head.B.Num();
		File.Add(static_cast<uint8>(L >> 24)); File.Add(static_cast<uint8>(L >> 16)); File.Add(static_cast<uint8>(L >> 8)); File.Add(static_cast<uint8>(L));
		File.Append(Head.B);
		File.Append(Blob.B);
	}

	FTagList T(std::initializer_list<TPair<const TCHAR*, const TCHAR*>> L)
	{
		FTagList Out;
		for (const auto& P : L) Out.Add(TPair<FString, FString>(P.Key, P.Value));
		return Out;
	}

	struct FCheck
	{
		TArray<FString> Fails;
		int32 N = 0;
		void Expect(bool bOk, const FString& What) { ++N; if (!bOk) Fails.Add(What); }
		void Expect(bool bOk, const FString& What, const FString& Detail) { Expect(bOk, bOk ? What : What + TEXT(": ") + Detail.Left(400)); }
	};

	bool ParseFile(const FString& Path, rapidjson::Document& Doc, TArray<uint8>& Bytes)
	{
		if (!FFileHelper::LoadFileToArray(Bytes, *Path)) return false;
		Bytes.Add(0);
		Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
		return !Doc.HasParseError();
	}

#include "HtsOsmLayerTests.inc"
}

bool HtsOsm::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	FCheck C;
	IFileManager::Get().MakeDirectory(*WorkFolder, true);
	const FString PathA = WorkFolder / TEXT("a.osm.pbf"), PathB = WorkFolder / TEXT("b.osm.pbf");

	// ---- file A: header, nodes (zlib), nodes with another granularity and offsets (raw), ways (zlib)
	{
		TArray<uint8> F;
		FEnc Hdr; Hdr.Text(4, TEXT("OsmSchema-V0.6"));
		AddBlob(F, TEXT("OSMHeader"), Hdr.B, false);
		TArray<FNodeDef> N1 = {
			{ 1, 29.10, 79.10, {} }, { 2, 29.20, 79.10, {} }, { 3, 29.30, 79.10, {} }, { 4, 29.40, 79.10, {} },
			{ 5, 29.50, 79.10, T({ { TEXT("highway"), TEXT("traffic_signals") } }) },
			{ 6, 29.60, 79.10, T({ { TEXT("highway"), TEXT("stop") }, { TEXT("direction"), TEXT("forward") } }) },
			{ 7, 29.70, 79.10, T({ { TEXT("barrier"), TEXT("toll_booth") } }) },
			{ 8, 31.50, 79.10, T({ { TEXT("highway"), TEXT("traffic_signals") } }) },                              // outside the box
			{ 9, 29.80, 79.10, T({ { TEXT("traffic_calming"), TEXT("bump") } }) },
			{ 10, 29.90, 79.10, T({ { TEXT("railway"), TEXT("level_crossing") } }) },
			{ 11, 29.95, 79.20, T({ { TEXT("highway"), TEXT("crossing") }, { TEXT("crossing"), TEXT("zebra") }, { TEXT("name"), TEXT("Café \"X\"") } }) },
			{ 12, 29.97, 79.30, T({ { TEXT("barrier"), TEXT("lift_gate") } }) },
			{ 13, 29.98, 79.30, T({ { TEXT("highway"), TEXT("speed_camera") } }) },
			{ 14, 29.99, 79.30, T({ { TEXT("highway"), TEXT("toll_gantry") } }) },
			{ 15, 29.50, 79.40, T({ { TEXT("highway"), TEXT("traffic_signals") }, { TEXT("traffic_signals:direction"), TEXT("backward") } }) },
		};
		AddBlob(F, TEXT("OSMData"), NodeBlock(N1, 100, 0, 0), true);
		TArray<FNodeDef> N2 = { { 20, 29.5, 79.5, {} }, { 21, 29.5, 79.6, {} } };
		AddBlob(F, TEXT("OSMData"), NodeBlock(N2, 1000, 29000000000ll, 79000000000ll), false);
		TArray<FWayDef> Ways = {
			{ 100, T({ { TEXT("highway"), TEXT("residential") }, { TEXT("name"), TEXT("Main \"St\"") }, { TEXT("maxspeed"), TEXT("50") }, { TEXT("oneway"), TEXT("yes") }, { TEXT("hgv"), TEXT("no") }, { TEXT("source"), TEXT("survey") } }), { 1, 2, 3, 4, 5, 6 } },
			{ 101, T({ { TEXT("highway"), TEXT("footway") } }), { 2, 3 } },
			{ 102, T({ { TEXT("highway"), TEXT("bus_guideway") } }), { 1, 2 } },
			{ 103, T({ { TEXT("building"), TEXT("yes") } }), { 1, 2, 3, 1 } },
			{ 104, T({ { TEXT("highway"), TEXT("primary") }, { TEXT("ref"), TEXT("NH9") } }), { 4, 8, 9 } },
			{ 105, T({ { TEXT("highway"), TEXT("track") } }), { 8 } },
			{ 106, T({ { TEXT("highway"), TEXT("service") } }), { 10, 11, 12, 13, 14 } },
			{ 107, T({ { TEXT("highway"), TEXT("tertiary") } }), { 15, 20, 21 } },
			{ 108, {}, { 1, 2 } },
		};
		AddBlob(F, TEXT("OSMData"), WayBlock(Ways), true);
		FFileHelper::SaveArrayToFile(F, *PathA);
	}
	// ---- file B: nodes in descending order, a way that A has too (first file wins), a new way
	{
		TArray<uint8> F;
		TArray<FNodeDef> N = { { 2, 29.20, 79.10, {} }, { 1, 29.10, 79.10, {} } };
		AddBlob(F, TEXT("OSMData"), NodeBlock(N, 100, 0, 0), true);
		TArray<FWayDef> Ways = { { 100, T({ { TEXT("highway"), TEXT("primary") } }), { 1, 2 } }, { 109, T({ { TEXT("highway"), TEXT("path") } }), { 1, 2 } } };
		AddBlob(F, TEXT("OSMData"), WayBlock(Ways), false);
		FFileHelper::SaveArrayToFile(F, *PathB);
	}

	FHtsOsmExtractOptions O;
	O.PbfFiles = { PathA, PathB };
	O.South = 29.0; O.West = 79.0; O.North = 30.0; O.East = 80.0;
	O.RoadsFile = WorkFolder / TEXT("roads.json");
	O.ControlsFile = WorkFolder / TEXT("controls.json");
	FHtsOsmExtractStats S;
	FString Err;
	const bool bRan = FHtsOsmExtractor::Run(O, S, Err);
	C.Expect(bRan, FString::Printf(TEXT("the extraction runs (%s)"), *Err));
	if (bRan)
	{
		C.Expect(S.BadBlobs == 0, FString::Printf(TEXT("no unreadable blob (%d)"), S.BadBlobs));
		C.Expect(S.NodesInBox == 14 + 2 + 2, FString::Printf(TEXT("nodes inside the box: 14 + 2 of file A and 2 of file B (%lld)"), S.NodesInBox));
		C.Expect(S.RoadWaysWritten == 6 && S.RoadWaysDuplicate == 1, FString::Printf(TEXT("six roads written, one duplicate (%lld, %lld)"), S.RoadWaysWritten, S.RoadWaysDuplicate));
		C.Expect(S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Signals)] == 2 && S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Toll)] == 2 && S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Stop)] == 1
			&& S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Crossing)] == 1 && S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Calming)] == 1 && S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Gate)] == 1
			&& S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::LevelCrossing)] == 1 && S.ControlsByKind[static_cast<int32>(HtsOsm::EControl::Camera)] == 1, TEXT("the control nodes by kind (the signal node outside the box is left out)"));
		rapidjson::Document Doc;
		TArray<uint8> Bytes;
		if (!ParseFile(O.RoadsFile, Doc, Bytes)) C.Expect(false, TEXT("roads.json is valid JSON"));
		else
		{
			const rapidjson::Value& El = Doc["elements"];
			TArray<int64> Ids;
			for (const rapidjson::Value& E : El.GetArray()) Ids.Add(E["id"].GetInt64());
			C.Expect(Ids == TArray<int64>({ 100, 101, 104, 106, 107, 109 }), TEXT("the roads written, in file order: 100, 101 (a footway: the Python extractor keeps it too), 104, 106, 107, 109"));
			auto Find = [&](int64 Id) -> const rapidjson::Value* { for (const rapidjson::Value& E : El.GetArray()) { if (E["id"].GetInt64() == Id) return &E; } return nullptr; };
			if (const rapidjson::Value* W = Find(100))
			{
				const rapidjson::Value& Tags = (*W)["tags"];
				TArray<FString> Keys;
				for (auto M = Tags.MemberBegin(); M != Tags.MemberEnd(); ++M) Keys.Add(UTF8_TO_TCHAR(M->name.GetString()));
				C.Expect(Keys == TArray<FString>({ TEXT("highway"), TEXT("name"), TEXT("maxspeed"), TEXT("oneway"), TEXT("hgv") }), TEXT("way 100 keeps the wanted tags in the order of the way (the tag 'source' is dropped)"));
				C.Expect(FString(UTF8_TO_TCHAR(Tags["name"].GetString())) == TEXT("Main \"St\""), TEXT("a quote in a tag value survives"));
				const rapidjson::Value& G = (*W)["geometry"];
				C.Expect(G.Size() == 6 && G[0]["lat"].GetDouble() == 29.1 && G[0]["lon"].GetDouble() == 79.1 && G[5]["lat"].GetDouble() == 29.6, TEXT("way 100: six nodes, the first at 29.1 / 79.1, the last at 29.6"));
			}
			else C.Expect(false, TEXT("way 100 is written"));
			if (const rapidjson::Value* W = Find(104))
			{
				const rapidjson::Value& G = (*W)["geometry"];
				C.Expect(G.Size() == 2 && G[0]["lat"].GetDouble() == 29.4 && G[1]["lat"].GetDouble() == 29.8, TEXT("way 104: the node outside the box is left out"));
			}
			if (const rapidjson::Value* W = Find(107))
			{
				const rapidjson::Value& G = (*W)["geometry"];
				C.Expect(G.Size() == 3 && G[1]["lat"].GetDouble() == 29.5 && G[1]["lon"].GetDouble() == 79.5 && G[2]["lon"].GetDouble() == 79.6, TEXT("way 107: nodes of a block with granularity 1000 and offsets are placed exactly"));
			}
			if (const rapidjson::Value* W = Find(100)) { (void)W; }
			if (const rapidjson::Value* W = Find(109)) C.Expect((*W)["geometry"].Size() == 2, TEXT("way 109 (file B, nodes in descending order) has two nodes"));
		}
		rapidjson::Document Cd;
		TArray<uint8> Cb;
		if (!ParseFile(O.ControlsFile, Cd, Cb)) C.Expect(false, TEXT("controls.json is valid JSON"));
		else
		{
			const rapidjson::Value& L = Cd["controls"];
			C.Expect(L.Size() == 10, FString::Printf(TEXT("ten control nodes (%d)"), static_cast<int32>(L.Size())));
			auto Ctl = [&](int64 Id) -> const rapidjson::Value* { for (const rapidjson::Value& E : L.GetArray()) { if (E["id"].GetInt64() == Id) return &E; } return nullptr; };
			auto WaysOf = [&](int64 Id) { TArray<int64> W; if (const rapidjson::Value* E = Ctl(Id)) { for (const rapidjson::Value& X : (*E)["ways"].GetArray()) W.Add(X.GetInt64()); } return W; };
			C.Expect(Ctl(8) == nullptr, TEXT("no control node outside the box"));
			C.Expect(Ctl(5) && FString((*Ctl(5))["kind"].GetString()) == TEXT("signals") && WaysOf(5) == TArray<int64>({ 100 }), TEXT("node 5: signals on way 100"));
			C.Expect(Ctl(6) && FString((*Ctl(6))["kind"].GetString()) == TEXT("stop") && FString((*Ctl(6))["dir"].GetString()) == TEXT("forward") && WaysOf(6) == TArray<int64>({ 100 }), TEXT("node 6: stop, direction forward, on way 100"));
			C.Expect(Ctl(7) && FString((*Ctl(7))["kind"].GetString()) == TEXT("toll") && WaysOf(7).Num() == 0, TEXT("node 7: toll booth on no road"));
			C.Expect(Ctl(9) && FString((*Ctl(9))["kind"].GetString()) == TEXT("calming") && WaysOf(9) == TArray<int64>({ 104 }), TEXT("node 9: calming on way 104"));
			C.Expect(Ctl(10) && FString((*Ctl(10))["kind"].GetString()) == TEXT("level_crossing") && WaysOf(10) == TArray<int64>({ 106 }), TEXT("node 10: level crossing on way 106"));
			C.Expect(Ctl(11) && FString((*Ctl(11))["kind"].GetString()) == TEXT("crossing") && FString(UTF8_TO_TCHAR((*Ctl(11))["tags"]["name"].GetString())) == TEXT("Café \"X\"") && FString((*Ctl(11))["tags"]["crossing"].GetString()) == TEXT("zebra"), TEXT("node 11: crossing with its name (non-ASCII, a quote) and type"));
			C.Expect(Ctl(12) && FString((*Ctl(12))["kind"].GetString()) == TEXT("gate"), TEXT("node 12: lift gate is a gate"));
			C.Expect(Ctl(13) && FString((*Ctl(13))["kind"].GetString()) == TEXT("camera"), TEXT("node 13: speed camera"));
			C.Expect(Ctl(14) && FString((*Ctl(14))["kind"].GetString()) == TEXT("toll"), TEXT("node 14: toll gantry is toll"));
			C.Expect(Ctl(15) && FString((*Ctl(15))["dir"].GetString()) == TEXT("backward") && WaysOf(15) == TArray<int64>({ 107 }), TEXT("node 15: signals with the direction of traffic_signals:direction, on way 107"));
		}
		// the same files again, the first block of each file only (the test of -MaxBlobs): file A's first block holds only nodes, so no road
		FHtsOsmExtractOptions O2 = O;
		O2.MaxBlobs = 1;
		O2.RoadsFile = WorkFolder / TEXT("roads_1blob.json");
		O2.ControlsFile = WorkFolder / TEXT("controls_1blob.json");
		FHtsOsmExtractStats S2;
		FString Err2;
		const bool bRan2 = FHtsOsmExtractor::Run(O2, S2, Err2);
		C.Expect(bRan2 && S2.RoadWaysWritten == 0 && S2.Blobs == 2 && S2.NodesInBox == 14 + 2, FString::Printf(TEXT("-MaxBlobs=1 reads one block of each file: no road, 16 nodes (%lld roads, %lld blobs, %lld nodes)"), S2.RoadWaysWritten, S2.Blobs, S2.NodesInBox));
		// the same run twice gives the same bytes
		FHtsOsmExtractOptions O3 = O;
		O3.RoadsFile = WorkFolder / TEXT("roads_again.json");
		O3.ControlsFile = WorkFolder / TEXT("controls_again.json");
		FHtsOsmExtractStats S3;
		FString Err3;
		TArray<uint8> R1, R2, K1, K2;
		const bool bRan3 = FHtsOsmExtractor::Run(O3, S3, Err3) && FFileHelper::LoadFileToArray(R1, *O.RoadsFile) && FFileHelper::LoadFileToArray(R2, *O3.RoadsFile) && FFileHelper::LoadFileToArray(K1, *O.ControlsFile) && FFileHelper::LoadFileToArray(K2, *O3.ControlsFile);
		C.Expect(bRan3 && R1 == R2 && K1 == K2, TEXT("two runs of the same input write the same bytes"));
	}
	TestLayers(C, WorkFolder);
	OutReport = FString::Printf(TEXT("%d checks, %d failed"), C.N, C.Fails.Num());
	for (const FString& F : C.Fails) OutReport += TEXT("\n  FAIL  ") + F;
	return C.Fails.Num() == 0;
}
