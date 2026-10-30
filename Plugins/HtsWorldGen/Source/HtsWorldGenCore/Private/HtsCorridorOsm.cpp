#include "HtsCorridorOsm.h"

#include "Algo/BinarySearch.h"
#include "Algo/Sort.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "HtsPbf.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"



const FString* FHtsOsmTagList::Find(const TCHAR* Key) const
{
	for (int32 i = 0; i < Keys.Num(); ++i) { if (Keys[i].Equals(Key, ESearchCase::CaseSensitive)) return &Values[i]; }
	return nullptr;
}

TMap<FString, FString> FHtsOsmTagList::ToMap() const
{
	TMap<FString, FString> M;
	for (int32 i = 0; i < Keys.Num(); ++i) M.Add(Keys[i], Values[i]);
	return M;
}

int32 FHtsCorridorOsm::FindNode(int64 Id) const
{
	const int32 I = Algo::LowerBoundBy(Nodes, Id, [](const FHtsOsmNodeRec& N) { return N.Id; });
	return (I < Nodes.Num() && Nodes[I].Id == Id) ? I : INDEX_NONE;
}

namespace
{
	/** The OSMHeader blob of a file (the first blob): replication timestamp and writing program. */
	bool OsmSnapReadHeader(const FString& Path, FHtsOsmFileMeta& Meta, FString& OutError)
	{
		TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
		if (!Ar.IsValid()) { OutError = FString::Printf(TEXT("cannot open %s"), *Path); return false; }
		Meta.Size = Ar->TotalSize();
		uint8 Len4[4];
		if (Meta.Size < 4) { OutError = FString::Printf(TEXT("%s: too short for a .osm.pbf"), *Path); return false; }
		Ar->Serialize(Len4, 4);
		const uint32 HL = (uint32(Len4[0]) << 24) | (uint32(Len4[1]) << 16) | (uint32(Len4[2]) << 8) | uint32(Len4[3]);
		if (HL == 0 || HL > 65536 || 4 + HL > Meta.Size) { OutError = FString::Printf(TEXT("%s: bad first blob header"), *Path); return false; }
		TArray<uint8> H; H.SetNumUninitialized(HL); Ar->Serialize(H.GetData(), HL);
		FString Type; uint64 DataSize = 0;
		{
			HtsPbf::FWire W(H.GetData(), H.Num()); uint32 F = 0, T = 0; uint64 V = 0; HtsPbf::FView B;
			while (W.Next(F, T, V, B)) { if (F == 1 && T == 2) Type = FString(B.N, reinterpret_cast<const ANSICHAR*>(B.P)); else if (F == 3 && T == 0) DataSize = V; }
		}
		if (Type != TEXT("OSMHeader")) return true;                       // no header: nothing to read
		if (DataSize == 0 || 4 + HL + DataSize > static_cast<uint64>(Meta.Size)) { OutError = FString::Printf(TEXT("%s: bad header blob"), *Path); return false; }
		HtsPbf::FRawBlob Raw; Raw.Data.SetNumUninitialized(static_cast<int32>(DataSize)); Ar->Serialize(Raw.Data.GetData(), DataSize);
		HtsPbf::FBlock Blk;
		HtsPbf::DecodeBlob(Raw, Blk);                                               // inflates; the parse as a data block is meaningless here, the bytes are what counts
		HtsPbf::FWire W(Blk.Bytes.GetData(), Blk.Bytes.Num()); uint32 F = 0, T = 0; uint64 V = 0; HtsPbf::FView B;
		while (W.Next(F, T, V, B))
		{
			if (F == 32 && T == 0) Meta.ReplicationTimestamp = static_cast<int64>(V);
			else if (F == 16 && T == 2) { FUTF8ToTCHAR C(reinterpret_cast<const ANSICHAR*>(B.P), B.N); Meta.WritingProgram = FString(C.Length(), C.Get()); }
		}
		return true;
	}

	/** The date granularity of a block (field 18, milliseconds; 1000 when absent). */
	int64 OsmSnapDateGranularity(const HtsPbf::FBlock& Blk)
	{
		HtsPbf::FWire W(Blk.Bytes.GetData(), Blk.Bytes.Num()); uint32 F = 0, T = 0; uint64 V = 0; HtsPbf::FView B;
		while (W.Next(F, T, V, B)) { if (F == 18 && T == 0) return static_cast<int64>(V); }
		return 1000;
	}

	struct FOsmSnapBlockOut
	{
		TArray<FHtsOsmNodeRec> Nodes;       // every node of the box (tags only where present)
		TArray<FHtsOsmWayRec> Ways;         // highway and water ways (box test later: needs all nodes)
		TArray<FHtsOsmRelRec> Rels;         // water multipolygons (box test later: needs their member ways)
	};

	/** Water: every waterway (lines and riverbank areas), any water=* (the kind of a water area), natural=water, landuse=reservoir / basin. */
	bool OsmSnapIsWater(const HtsPbf::FBlock& Blk, const TArray<uint64>& Keys, const TArray<uint64>& Vals, int32 NT)
	{
		for (int32 t = 0; t < NT; ++t)
		{
			const int32 K = static_cast<int32>(Keys[t]), V = static_cast<int32>(Vals[t]);
			if (Blk.StringIs(K, "waterway") || Blk.StringIs(K, "water")) return true;
			if (Blk.StringIs(K, "natural") && Blk.StringIs(V, "water")) return true;
			if (Blk.StringIs(K, "landuse") && (Blk.StringIs(V, "reservoir") || Blk.StringIs(V, "basin"))) return true;
		}
		return false;
	}

	/** A power line (line, minor_line, cable): the kit hangs its wires between the poles along the road. */
	bool OsmSnapIsPower(const HtsPbf::FBlock& Blk, const TArray<uint64>& Keys, const TArray<uint64>& Vals, int32 NT)
	{
		for (int32 t = 0; t < NT; ++t) if (Blk.StringIs(static_cast<int32>(Keys[t]), "power")) { const int32 V = static_cast<int32>(Vals[t]); return Blk.StringIs(V, "line") || Blk.StringIs(V, "minor_line") || Blk.StringIs(V, "cable"); }
		return false;
	}

	/** WantWays null: the box's nodes, highway and water ways, water multipolygons. WantWays set: only the ways with those ids (the untagged members of the water multipolygons). */
	void OsmSnapReadBlock(const HtsPbf::FBlock& Blk, double S, double W, double N, double E, FOsmSnapBlockOut& Out, const TSet<int64>* WantWays = nullptr)
	{
		const int64 Dg = OsmSnapDateGranularity(Blk);
		auto Ts = [Dg](int64 Raw) { return Raw * Dg / 1000; };
		TArray<int64> Ids, Lats, Lons, Vers, Tss; TArray<uint64> Kv, Keys, Vals; TArray<int64> Refs;
		for (const HtsPbf::FView& G : Blk.Groups)
		{
			HtsPbf::FWire Wg(G); uint32 F = 0, T = 0; uint64 V = 0; HtsPbf::FView B;
			while (Wg.Next(F, T, V, B))
			{
				if (F == 2 && T == 2 && !WantWays)                      // dense nodes
				{
					Ids.Reset(); Lats.Reset(); Lons.Reset(); Kv.Reset(); Vers.Reset(); Tss.Reset();
					HtsPbf::FWire D(B); uint32 F2 = 0, T2 = 0; uint64 V2 = 0; HtsPbf::FView B2;
					while (D.Next(F2, T2, V2, B2))
					{
						if (T2 != 2) continue;
						if (F2 == 1) HtsPbf::UnpackSints(B2, Ids);
						else if (F2 == 8) HtsPbf::UnpackSints(B2, Lats);
						else if (F2 == 9) HtsPbf::UnpackSints(B2, Lons);
						else if (F2 == 10) HtsPbf::UnpackVarints(B2, Kv);
						else if (F2 == 5)
						{
							HtsPbf::FWire I(B2); uint32 F3 = 0, T3 = 0; uint64 V3 = 0; HtsPbf::FView B3;
							while (I.Next(F3, T3, V3, B3))
							{
								if (F3 == 1 && T3 == 2) { TArray<uint64> U; HtsPbf::UnpackVarints(B3, U); for (uint64 X : U) Vers.Add(static_cast<int64>(X)); }
								else if (F3 == 2 && T3 == 2) HtsPbf::UnpackSints(B3, Tss);
							}
						}
					}
					const int32 Num = FMath::Min3(Ids.Num(), Lats.Num(), Lons.Num());
					int64 Id = 0, La = 0, Lo = 0, Tc = 0; int32 Kvi = 0;
					for (int32 i = 0; i < Num; ++i)
					{
						Id += Ids[i]; La += Lats[i]; Lo += Lons[i];
						if (Tss.IsValidIndex(i)) Tc += Tss[i];
						const int32 Begin = Kvi;
						if (Kv.Num() > 0) { while (Kvi < Kv.Num() && Kv[Kvi] != 0) Kvi += 2; }
						const int32 End = Kvi;
						if (Kvi < Kv.Num()) ++Kvi;
						const double Lat = Blk.LatDeg(La), Lon = Blk.LonDeg(Lo);
						if (!(Lat >= S && Lat <= N && Lon >= W && Lon <= E)) continue;
						FHtsOsmNodeRec& R = Out.Nodes.AddDefaulted_GetRef();
						R.Id = Id; R.Lat = Lat; R.Lon = Lon;
						R.Version = Vers.IsValidIndex(i) ? static_cast<int32>(Vers[i]) : 0;
						R.Timestamp = Tss.IsValidIndex(i) ? Ts(Tc) : 0;
						for (int32 p = Begin; p + 1 < End; p += 2) { R.Tags.Keys.Add(Blk.String(static_cast<int32>(Kv[p]))); R.Tags.Values.Add(Blk.String(static_cast<int32>(Kv[p + 1]))); }
					}
				}
				else if (F == 3 && T == 2)                              // a way
				{
					int64 WayId = 0; int32 Ver = 0; int64 Wts = 0; HtsPbf::FView KeysV, ValsV, RefsV;
					HtsPbf::FWire Y(B); uint32 F2 = 0, T2 = 0; uint64 V2 = 0; HtsPbf::FView B2;
					while (Y.Next(F2, T2, V2, B2))
					{
						if (F2 == 1 && T2 == 0) WayId = static_cast<int64>(V2);
						else if (F2 == 2 && T2 == 2) KeysV = B2;
						else if (F2 == 3 && T2 == 2) ValsV = B2;
						else if (F2 == 8 && T2 == 2) RefsV = B2;
						else if (F2 == 4 && T2 == 2)
						{
							HtsPbf::FWire I(B2); uint32 F3 = 0, T3 = 0; uint64 V3 = 0; HtsPbf::FView B3;
							while (I.Next(F3, T3, V3, B3)) { if (F3 == 1 && T3 == 0) Ver = static_cast<int32>(V3); else if (F3 == 2 && T3 == 0) Wts = Ts(static_cast<int64>(V3)); }
						}
					}
					if (!RefsV.P || (WantWays ? !WantWays->Contains(WayId) : !KeysV.P)) continue;
					Keys.Reset(); Vals.Reset();
					if (KeysV.P) { HtsPbf::UnpackVarints(KeysV, Keys); HtsPbf::UnpackVarints(ValsV, Vals); }
					const int32 NT = FMath::Min(Keys.Num(), Vals.Num());
					if (!WantWays)
					{
						bool bHighway = false;
						for (int32 t = 0; t < NT && !bHighway; ++t) bHighway = Blk.StringIs(static_cast<int32>(Keys[t]), "highway");
						if (!bHighway && !OsmSnapIsWater(Blk, Keys, Vals, NT) && !OsmSnapIsPower(Blk, Keys, Vals, NT)) continue;
					}
					FHtsOsmWayRec& R = Out.Ways.AddDefaulted_GetRef();
					R.Id = WayId; R.Version = Ver; R.Timestamp = Wts;
					for (int32 t = 0; t < NT; ++t) { R.Tags.Keys.Add(Blk.String(static_cast<int32>(Keys[t]))); R.Tags.Values.Add(Blk.String(static_cast<int32>(Vals[t]))); }
					HtsPbf::UnpackSints(RefsV, Refs);
					int64 Acc = 0;
					R.Refs.Reserve(Refs.Num());
					for (int64 X : Refs) { Acc += X; R.Refs.Add(Acc); }
				}
				else if (F == 4 && T == 2 && !WantWays)                 // a relation: water multipolygons only
				{
					int64 RelId = 0; int32 Ver = 0; int64 Rts = 0; HtsPbf::FView KeysV, ValsV, RolesV, MemV, TypesV;
					HtsPbf::FWire Y(B); uint32 F2 = 0, T2 = 0; uint64 V2 = 0; HtsPbf::FView B2;
					while (Y.Next(F2, T2, V2, B2))
					{
						if (F2 == 1 && T2 == 0) RelId = static_cast<int64>(V2);
						else if (F2 == 2 && T2 == 2) KeysV = B2;
						else if (F2 == 3 && T2 == 2) ValsV = B2;
						else if (F2 == 8 && T2 == 2) RolesV = B2;
						else if (F2 == 9 && T2 == 2) MemV = B2;
						else if (F2 == 10 && T2 == 2) TypesV = B2;
						else if (F2 == 4 && T2 == 2)
						{
							HtsPbf::FWire I(B2); uint32 F3 = 0, T3 = 0; uint64 V3 = 0; HtsPbf::FView B3;
							while (I.Next(F3, T3, V3, B3)) { if (F3 == 1 && T3 == 0) Ver = static_cast<int32>(V3); else if (F3 == 2 && T3 == 0) Rts = Ts(static_cast<int64>(V3)); }
						}
					}
					if (!KeysV.P || !MemV.P || !TypesV.P) continue;
					HtsPbf::UnpackVarints(KeysV, Keys); HtsPbf::UnpackVarints(ValsV, Vals);
					const int32 NT = FMath::Min(Keys.Num(), Vals.Num());
					bool bMulti = false;
					for (int32 t = 0; t < NT && !bMulti; ++t) bMulti = Blk.StringIs(static_cast<int32>(Keys[t]), "type") && Blk.StringIs(static_cast<int32>(Vals[t]), "multipolygon");
					if (!bMulti || !OsmSnapIsWater(Blk, Keys, Vals, NT)) continue;
					TArray<uint64> Roles, Types; TArray<int64> Mem;
					if (RolesV.P) HtsPbf::UnpackVarints(RolesV, Roles);
					HtsPbf::UnpackVarints(TypesV, Types); HtsPbf::UnpackSints(MemV, Mem);
					FHtsOsmRelRec R;
					R.Id = RelId; R.Version = Ver; R.Timestamp = Rts;
					int64 Acc = 0;
					for (int32 m = 0; m < FMath::Min(Mem.Num(), Types.Num()); ++m)
					{
						Acc += Mem[m];
						if (Types[m] != 1) continue;                    // 0 node, 1 way, 2 relation
						R.Ways.Add(Acc);
						R.Roles.Add(Roles.IsValidIndex(m) ? Blk.String(static_cast<int32>(Roles[m])) : FString());
					}
					if (R.Ways.IsEmpty()) continue;
					for (int32 t = 0; t < NT; ++t) { R.Tags.Keys.Add(Blk.String(static_cast<int32>(Keys[t]))); R.Tags.Values.Add(Blk.String(static_cast<int32>(Vals[t]))); }
					Out.Rels.Add(MoveTemp(R));
				}
			}
		}
	}

	// ---- JSON text
	void OsmSnapEsc(FString& O, const FString& S)
	{
		O += TEXT('"');
		for (TCHAR C : S)
		{
			if (C == TEXT('"')) O += TEXT("\\\"");
			else if (C == TEXT('\\')) O += TEXT("\\\\");
			else if (C < 0x20) O += FString::Printf(TEXT("\\u%04x"), static_cast<int32>(C));
			else O += C;
		}
		O += TEXT('"');
	}
	void OsmSnapTags(FString& O, const FHtsOsmTagList& T)
	{
		O += TEXT("{");
		for (int32 i = 0; i < T.Keys.Num(); ++i) { if (i) O += TEXT(","); OsmSnapEsc(O, T.Keys[i]); O += TEXT(":"); OsmSnapEsc(O, T.Values[i]); }
		O += TEXT("}");
	}
	FString OsmSnapNum(double V) { return FString::Printf(TEXT("%.17g"), V); }
	void OsmSnapReadTags(const rapidjson::Value& V, FHtsOsmTagList& T)
	{
		if (!V.IsObject()) return;
		for (auto It = V.MemberBegin(); It != V.MemberEnd(); ++It)
		{
			T.Keys.Add(FString(UTF8_TO_TCHAR(It->name.GetString())));
			T.Values.Add(It->value.IsString() ? FString(UTF8_TO_TCHAR(It->value.GetString())) : FString());
		}
	}
}

bool FHtsCorridorOsm::Extract(const TArray<FString>& PbfFiles, double South, double West, double North, double East, FHtsCorridorOsm& Out, FString& OutError)
{
	Out = FHtsCorridorOsm();
	if (!(South < North && West < East)) { OutError = TEXT("empty box"); return false; }
	Out.South = South; Out.West = West; Out.North = North; Out.East = East;
	TMap<int64, int32> NodeAt;                  // id -> index in AllNodes
	TArray<FHtsOsmNodeRec> AllNodes;
	TSet<int64> WaySeen, RelSeen;
	TArray<FHtsOsmWayRec> AllWays;
	TArray<FHtsOsmRelRec> AllRels;
	// pass 1: nodes, highway + water ways, water multipolygons; pass 2 (Want): the members of those multipolygons that carry no tag of their own
	auto ReadFiles = [&](const TSet<int64>* Want) -> bool
	{
		for (const FString& Path : PbfFiles)
		{
			if (!Want)
			{
				FHtsOsmFileMeta& Meta = Out.Files.AddDefaulted_GetRef();
				Meta.Path = Path;
				if (!IFileManager::Get().FileExists(*Path)) { OutError = FString::Printf(TEXT("file %s is missing"), *Path); return false; }
				Meta.Modified = IFileManager::Get().GetTimeStamp(*Path).ToIso8601();
				if (!OsmSnapReadHeader(Path, Meta, OutError)) return false;
			}
			HtsPbf::FFileReader Reader;
			if (!Reader.Open(Path, OutError)) return false;
			TArray<HtsPbf::FRawBlob> Raw;
			FString Err;
			while (Reader.NextBatch(64, Raw, Err))
			{
				TArray<FOsmSnapBlockOut> Outs; Outs.SetNum(Raw.Num());
				TArray<uint8> Bad; Bad.Init(0, Raw.Num());
				ParallelFor(Raw.Num(), [&](int32 i)
				{
					HtsPbf::FBlock Blk;
					if (!HtsPbf::DecodeBlob(Raw[i], Blk)) { Bad[i] = 1; return; }
					OsmSnapReadBlock(Blk, South, West, North, East, Outs[i], Want);
				});
				for (int32 i = 0; i < Outs.Num(); ++i)
				{
					Out.BadBlobs += Bad[i];
					for (FHtsOsmNodeRec& Nd : Outs[i].Nodes)
					{
						if (NodeAt.Contains(Nd.Id)) { ++Out.DuplicateNodes; continue; }
						NodeAt.Add(Nd.Id, AllNodes.Num());
						AllNodes.Add(MoveTemp(Nd));
					}
					for (FHtsOsmWayRec& Wy : Outs[i].Ways)
					{
						bool bInBox = false;
						for (int64 R : Wy.Refs) { if (NodeAt.Contains(R)) { bInBox = true; break; } }     // nodes come before ways in a sorted file
						if (!bInBox) continue;
						if (WaySeen.Contains(Wy.Id)) { if (!Want) ++Out.DuplicateWays; continue; }
						WaySeen.Add(Wy.Id);
						AllWays.Add(MoveTemp(Wy));
					}
					for (FHtsOsmRelRec& Rl : Outs[i].Rels) { if (!RelSeen.Contains(Rl.Id)) { RelSeen.Add(Rl.Id); AllRels.Add(MoveTemp(Rl)); } }
				}
			}
			if (!Err.IsEmpty()) { OutError = FString::Printf(TEXT("%s: %s"), *Path, *Err); return false; }
			if (Out.BadBlobs > 0) { OutError = FString::Printf(TEXT("%s: %lld blobs could not be decoded"), *Path, Out.BadBlobs); return false; }
		}
		return true;
	};
	if (!ReadFiles(nullptr)) return false;
	TSet<int64> Members;
	for (const FHtsOsmRelRec& Rl : AllRels) for (int64 Id : Rl.Ways) if (!WaySeen.Contains(Id)) Members.Add(Id);
	if (Members.Num() > 0 && !ReadFiles(&Members)) return false;
	for (FHtsOsmRelRec& Rl : AllRels)                       // a multipolygon is in the box when one of its ways is
	{
		bool bIn = false;
		for (int64 Id : Rl.Ways) bIn |= WaySeen.Contains(Id);
		if (bIn) Out.Relations.Add(MoveTemp(Rl));
	}
	Algo::SortBy(Out.Relations, [](const FHtsOsmRelRec& R) { return R.Id; });
	// keep the nodes that are tagged or carry a kept way
	TSet<int64> Used;
	for (const FHtsOsmWayRec& Wy : AllWays) for (int64 R : Wy.Refs) Used.Add(R);
	for (FHtsOsmNodeRec& Nd : AllNodes) { if (Nd.Tags.Num() > 0 || Used.Contains(Nd.Id)) Out.Nodes.Add(MoveTemp(Nd)); }
	Out.Ways = MoveTemp(AllWays);
	Algo::SortBy(Out.Nodes, [](const FHtsOsmNodeRec& N) { return N.Id; });
	Algo::SortBy(Out.Ways, [](const FHtsOsmWayRec& W) { return W.Id; });
	return true;
}

bool FHtsCorridorOsm::SaveJson(const FString& File, FString& OutError) const
{
	FString O;
	O.Reserve(64 * 1024 * 1024);
	O += FString::Printf(TEXT("{\"box\":[%s,%s,%s,%s],\n\"stats\":{\"duplicate_ways\":%lld,\"duplicate_nodes\":%lld,\"bad_blobs\":%lld},\n\"files\":["), *OsmSnapNum(South), *OsmSnapNum(West), *OsmSnapNum(North), *OsmSnapNum(East), DuplicateWays, DuplicateNodes, BadBlobs);
	for (int32 i = 0; i < Files.Num(); ++i)
	{
		const FHtsOsmFileMeta& F = Files[i];
		if (i) O += TEXT(",");
		O += TEXT("\n{\"path\":"); OsmSnapEsc(O, F.Path); O += FString::Printf(TEXT(",\"size\":%lld,\"modified\":"), F.Size); OsmSnapEsc(O, F.Modified);
		O += FString::Printf(TEXT(",\"replication_timestamp\":%lld,\"writing_program\":"), F.ReplicationTimestamp); OsmSnapEsc(O, F.WritingProgram); O += TEXT("}");
	}
	O += TEXT("],\n\"nodes\":[");
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		const FHtsOsmNodeRec& N = Nodes[i];
		if (i) O += TEXT(",");
		O += FString::Printf(TEXT("\n{\"id\":%lld,\"lat\":%s,\"lon\":%s,\"v\":%d,\"t\":%lld"), N.Id, *OsmSnapNum(N.Lat), *OsmSnapNum(N.Lon), N.Version, N.Timestamp);
		if (N.Tags.Num()) { O += TEXT(",\"tags\":"); OsmSnapTags(O, N.Tags); }
		O += TEXT("}");
	}
	O += TEXT("],\n\"ways\":[");
	for (int32 i = 0; i < Ways.Num(); ++i)
	{
		const FHtsOsmWayRec& W = Ways[i];
		if (i) O += TEXT(",");
		O += FString::Printf(TEXT("\n{\"id\":%lld,\"v\":%d,\"t\":%lld,\"refs\":["), W.Id, W.Version, W.Timestamp);
		for (int32 r = 0; r < W.Refs.Num(); ++r) { if (r) O += TEXT(","); O += FString::Printf(TEXT("%lld"), W.Refs[r]); }
		O += TEXT("],\"tags\":"); OsmSnapTags(O, W.Tags); O += TEXT("}");
	}
	O += TEXT("],\n\"relations\":[");
	for (int32 i = 0; i < Relations.Num(); ++i)
	{
		const FHtsOsmRelRec& R = Relations[i];
		if (i) O += TEXT(",");
		O += FString::Printf(TEXT("\n{\"id\":%lld,\"v\":%d,\"t\":%lld,\"members\":["), R.Id, R.Version, R.Timestamp);
		for (int32 m = 0; m < R.Ways.Num(); ++m) { if (m) O += TEXT(","); O += FString::Printf(TEXT("[%lld,"), R.Ways[m]); OsmSnapEsc(O, R.Roles[m]); O += TEXT("]"); }
		O += TEXT("],\"tags\":"); OsmSnapTags(O, R.Tags); O += TEXT("}");
	}
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

bool FHtsCorridorOsm::LoadJson(const FString& File, FHtsCorridorOsm& Out, FString& OutError)
{
	Out = FHtsCorridorOsm();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	Bytes.Add(0);
	rapidjson::Document D;
	D.ParseInsitu<rapidjson::kParseFullPrecisionFlag>(reinterpret_cast<char*>(Bytes.GetData()));
	if (D.HasParseError() || !D.IsObject() || !D.HasMember("box") || !D.HasMember("nodes") || !D.HasMember("ways")) { OutError = FString::Printf(TEXT("%s: not a corridor snapshot (JSON error at %d)"), *File, static_cast<int32>(D.GetErrorOffset())); return false; }
	const auto& Box = D["box"];
	if (!Box.IsArray() || Box.Size() != 4) { OutError = TEXT("bad box"); return false; }
	Out.South = Box[0].GetDouble(); Out.West = Box[1].GetDouble(); Out.North = Box[2].GetDouble(); Out.East = Box[3].GetDouble();
	if (D.HasMember("stats") && D["stats"].IsObject())
	{
		const auto& S = D["stats"];
		if (S.HasMember("duplicate_ways")) Out.DuplicateWays = S["duplicate_ways"].GetInt64();
		if (S.HasMember("duplicate_nodes")) Out.DuplicateNodes = S["duplicate_nodes"].GetInt64();
		if (S.HasMember("bad_blobs")) Out.BadBlobs = S["bad_blobs"].GetInt64();
	}
	if (D.HasMember("files") && D["files"].IsArray())
	{
		for (const auto& F : D["files"].GetArray())
		{
			FHtsOsmFileMeta& M = Out.Files.AddDefaulted_GetRef();
			M.Path = UTF8_TO_TCHAR(F["path"].GetString()); M.Size = F["size"].GetInt64(); M.Modified = UTF8_TO_TCHAR(F["modified"].GetString());
			M.ReplicationTimestamp = F["replication_timestamp"].GetInt64(); M.WritingProgram = UTF8_TO_TCHAR(F["writing_program"].GetString());
		}
	}
	for (const auto& N : D["nodes"].GetArray())
	{
		FHtsOsmNodeRec& R = Out.Nodes.AddDefaulted_GetRef();
		R.Id = N["id"].GetInt64(); R.Lat = N["lat"].GetDouble(); R.Lon = N["lon"].GetDouble(); R.Version = N["v"].GetInt(); R.Timestamp = N["t"].GetInt64();
		if (N.HasMember("tags")) OsmSnapReadTags(N["tags"], R.Tags);
	}
	for (const auto& W : D["ways"].GetArray())
	{
		FHtsOsmWayRec& R = Out.Ways.AddDefaulted_GetRef();
		R.Id = W["id"].GetInt64(); R.Version = W["v"].GetInt(); R.Timestamp = W["t"].GetInt64();
		for (const auto& X : W["refs"].GetArray()) R.Refs.Add(X.GetInt64());
		OsmSnapReadTags(W["tags"], R.Tags);
	}
	if (D.HasMember("relations") && D["relations"].IsArray())   // snapshots before 30 Oct have none
	{
		for (const auto& Rv : D["relations"].GetArray())
		{
			FHtsOsmRelRec& R = Out.Relations.AddDefaulted_GetRef();
			R.Id = Rv["id"].GetInt64(); R.Version = Rv["v"].GetInt(); R.Timestamp = Rv["t"].GetInt64();
			for (const auto& M : Rv["members"].GetArray())
			{
				if (!M.IsArray() || M.Size() != 2 || !M[0].IsInt64() || !M[1].IsString()) { OutError = FString::Printf(TEXT("%s: relation %lld: bad member"), *File, R.Id); return false; }
				R.Ways.Add(M[0].GetInt64()); R.Roles.Add(UTF8_TO_TCHAR(M[1].GetString()));
			}
			OsmSnapReadTags(Rv["tags"], R.Tags);
		}
	}
	return true;
}
