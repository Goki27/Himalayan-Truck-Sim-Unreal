#include "HtsOsmExtract.h"

#include "Algo/BinarySearch.h"
#include "Algo/Sort.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "HtsPbf.h"
#include "HtsWorldGenCore.h"
#include "Misc/Paths.h"

using namespace HtsPbf;

// ============================================================================================================================================================ names
const char* HtsOsm::ControlName(EControl Kind)
{
	static const char* const Names[] = { "signals", "stop", "give_way", "crossing", "calming", "toll", "gate", "level_crossing", "camera" };
	return Names[static_cast<int32>(Kind)];
}

FString FHtsOsmExtractStats::ToString() const
{
	FString Kinds;
	for (int32 k = 0; k < static_cast<int32>(HtsOsm::EControl::Count); ++k) Kinds += FString::Printf(TEXT("%s%s %d"), k ? TEXT(", ") : TEXT(""), UTF8_TO_TCHAR(HtsOsm::ControlName(static_cast<HtsOsm::EControl>(k))), ControlsByKind[k]);
	return FString::Printf(TEXT("%lld blobs (%d unreadable), %lld nodes in the box; roads: %lld ways with a node in the box, %lld written (%lld already written from an earlier file), %lld points; controls: %s (%d with the roads that carry them, %d duplicates); %.1f s (nodes %.1f, ways %.1f)"),
		Blobs, BadBlobs, NodesInBox, RoadWays, RoadWaysWritten, RoadWaysDuplicate, RoadPoints, *Kinds, ControlsWithWays, ControlsDuplicate, SecondsTotal, SecondsNodes, SecondsWays);
}

// ============================================================================================================================================================ text out
namespace
{
	/** A growing byte buffer with the few things a JSON writer needs. */
	struct FOut
	{
		TArray<uint8> B;

		void Raw(const char* S) { B.Append(reinterpret_cast<const uint8*>(S), FCStringAnsi::Strlen(S)); }
		void Ch(char C) { B.Add(static_cast<uint8>(C)); }

		void Int(int64 V)
		{
			char Buf[24];
			int32 N = 0;
			const bool bNeg = V < 0;
			uint64 U = bNeg ? static_cast<uint64>(-(V + 1)) + 1ull : static_cast<uint64>(V);
			do { Buf[N++] = static_cast<char>('0' + (U % 10ull)); U /= 10ull; } while (U);
			if (bNeg) Ch('-');
			while (N) Ch(Buf[--N]);
		}

		/** A coordinate the way Python writes round(x, 6): six decimals, trailing zeros dropped, one decimal kept ("29.0"). */
		void Coord(double V)
		{
			char Buf[48];
			const int32 L = FCStringAnsi::Snprintf(Buf, sizeof(Buf), "%.6f", V);
			int32 E = L;
			while (E > 1 && Buf[E - 1] == '0' && Buf[E - 2] != '.') --E;
			B.Append(reinterpret_cast<const uint8*>(Buf), E);
		}

		/** A JSON string from raw UTF-8 bytes, escaped like Python's json.dumps(ensure_ascii=False); bytes that are no valid UTF-8 are replaced. */
		void Str(const uint8* P, int32 N)
		{
			bool bAscii = true;
			for (int32 i = 0; i < N; ++i) { if (P[i] >= 0x80) { bAscii = false; break; } }
			if (!bAscii && !ValidUtf8(P, N))
			{
				FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(P), N);
				FTCHARToUTF8 Back(Conv.Get(), Conv.Length());
				StrChecked(reinterpret_cast<const uint8*>(Back.Get()), Back.Length());
				return;
			}
			StrChecked(P, N);
		}

		void Str(const FString& S)
		{
			FTCHARToUTF8 Conv(*S, S.Len());
			Str(reinterpret_cast<const uint8*>(Conv.Get()), Conv.Length());
		}

	private:
		static bool ValidUtf8(const uint8* P, int32 N)
		{
			int32 i = 0;
			while (i < N)
			{
				const uint8 C = P[i];
				int32 Extra = 0;
				if (C < 0x80) { ++i; continue; }
				else if ((C & 0xE0) == 0xC0 && C >= 0xC2) Extra = 1;
				else if ((C & 0xF0) == 0xE0) Extra = 2;
				else if ((C & 0xF8) == 0xF0 && C <= 0xF4) Extra = 3;
				else return false;
				if (i + Extra >= N) return false;
				for (int32 k = 1; k <= Extra; ++k) { if ((P[i + k] & 0xC0) != 0x80) return false; }
				i += Extra + 1;
			}
			return true;
		}

		void StrChecked(const uint8* P, int32 N)
		{
			Ch('"');
			for (int32 i = 0; i < N; ++i)
			{
				const uint8 C = P[i];
				switch (C)
				{
				case '"': Raw("\\\""); break;
				case '\\': Raw("\\\\"); break;
				case '\n': Raw("\\n"); break;
				case '\r': Raw("\\r"); break;
				case '\t': Raw("\\t"); break;
				case 8: Raw("\\b"); break;
				case 12: Raw("\\f"); break;
				default:
					if (C < 0x20)
					{
						static const char Hex[] = "0123456789abcdef";
						Raw("\\u00");
						Ch(Hex[(C >> 4) & 15]); Ch(Hex[C & 15]);
					}
					else Ch(static_cast<char>(C));
					break;
				}
			}
			Ch('"');
		}
	};

	// ======================================================================================================================================================== keys and values of interest
	/** A fixed set of ASCII key names looked up by the bytes of a string-table entry. */
	struct FKeyTable
	{
		TArray<FString> Names;
		TMap<uint32, TArray<int32>> ByHash;

		static uint32 Hash(const uint8* P, int32 N)
		{
			uint32 H = 2166136261u;
			for (int32 i = 0; i < N; ++i) { H ^= P[i]; H *= 16777619u; }
			return H;
		}

		int32 Add(const char* Name)
		{
			const int32 Id = Names.Num();
			Names.Add(FString(UTF8_TO_TCHAR(Name)));
			ByHash.FindOrAdd(Hash(reinterpret_cast<const uint8*>(Name), FCStringAnsi::Strlen(Name))).Add(Id);
			return Id;
		}

		int32 Find(const uint8* P, int32 N) const
		{
			const TArray<int32>* L = ByHash.Find(Hash(P, N));
			if (!L) return -1;
			for (int32 Id : *L)
			{
				const FString& S = Names[Id];
				if (S.Len() != N) continue;
				bool bSame = true;
				for (int32 i = 0; i < N && bSame; ++i) bSame = static_cast<uint8>(S[i]) == P[i];
				if (bSame) return Id;
			}
			return -1;
		}
	};

	/** The tags of a road: the ones of the Python extractor's KEEP_TAGS, and the ones the lane graph needs on top of them. */
	struct FRoadKeys
	{
		FKeyTable Table;
		int32 Highway = -1;
		FRoadKeys()
		{
			static const char* const Keep[] = {
				"highway", "name", "name:en", "name:hi", "ref", "int_ref", "surface", "lanes", "width", "maxspeed", "oneway", "junction", "tunnel", "bridge", "layer", "tracktype", "smoothness", "access", "motor_vehicle", "vehicle", "service",
				"foot", "bicycle", "sac_scale", "trail_visibility", "mtb:scale", "waterway", "natural", "water", "place", "ele", "population", "admin_level", "boundary", "type", "official_name", "name:ne", "landuse", "leisure", "mountain_pass", "seasonal",
				"building", "amenity", "tourism", "shop", "railway", "man_made", "religion", "leaf_type", "leaf_cycle", "wood", "crop", "trees", "wetland", "protect_class",
				// new: what the lane graph needs
				"hgv", "goods", "motorcar", "bus", "psv", "toll", "maxweight", "maxheight", "maxwidth", "maxspeed:forward", "maxspeed:backward", "lanes:forward", "lanes:backward", "oneway:conditional", "direction", "traffic_signals",
				"traffic_signals:direction", "traffic_calming", "barrier", "crossing" };
			for (const char* K : Keep) Table.Add(K);
			Highway = Table.Find(reinterpret_cast<const uint8*>("highway"), 7);
		}
	};

	const FRoadKeys& RoadKeys()
	{
		static const FRoadKeys Keys;
		return Keys;
	}

	/** The keys of a control node. */
	struct FControlKeys
	{
		FKeyTable Table;
		int32 Highway, Railway, Barrier, Calming, Direction, SignalDirection, Crossing, Name;
		FControlKeys()
		{
			Highway = Table.Add("highway"); Railway = Table.Add("railway"); Barrier = Table.Add("barrier"); Calming = Table.Add("traffic_calming");
			Direction = Table.Add("direction"); SignalDirection = Table.Add("traffic_signals:direction"); Crossing = Table.Add("crossing"); Name = Table.Add("name");
		}
	};

	const FControlKeys& ControlKeys()
	{
		static const FControlKeys Keys;
		return Keys;
	}

	bool IsHighwayValue(const FBlock& Blk, int32 StringIndex)
	{
		static const char* const Values[] = { "motorway", "trunk", "primary", "secondary", "tertiary", "unclassified", "residential", "living_street", "service", "track", "road", "motorway_link", "trunk_link", "primary_link", "secondary_link",
			"tertiary_link", "path", "bridleway", "cycleway", "footway" };
		for (const char* V : Values) { if (Blk.StringIs(StringIndex, V)) return true; }
		return false;
	}

	// ======================================================================================================================================================== what one block gives
	struct FControlRec
	{
		int64 Id = 0;
		double Lat = 0.0, Lon = 0.0;
		uint8 Kind = 0;
		int8 Dir = 0;
		FString Crossing, Calming, Name;
	};

	struct FNodeBlock
	{
		TArray<int64> Id;
		TArray<double> Lat, Lon;
		TArray<FControlRec> Controls;
		int64 Plain = 0;
	};

	struct FWayBlock
	{
		TArray<int64> Ids;                       // roads written from this block, in file order
		TArray<int32> Starts;                    // offset of the text of each road in Text
		TArray<uint8> Text;
		TArray<TPair<int32, int64>> Members;     // (index in Ids, id of a control node on that road)
		int64 Points = 0;
	};

	int8 DirectionOf(const FBlock& Blk, int32 StringIndex)
	{
		if (Blk.StringIs(StringIndex, "forward")) return 1;
		if (Blk.StringIs(StringIndex, "backward")) return -1;
		return 0;
	}

	/** Dense nodes of one block: the nodes inside the box, and the control nodes among them. */
	void ReadNodes(const FBlock& Blk, const FHtsOsmExtractOptions& O, FNodeBlock& Out)
	{
		const FControlKeys& CK = ControlKeys();
		TArray<int16> KeyCache;
		KeyCache.Init(-2, Blk.Strings.Num());
		auto KeyOf = [&](int32 StringIndex) -> int32
		{
			if (!KeyCache.IsValidIndex(StringIndex)) return -1;
			if (KeyCache[StringIndex] == -2) KeyCache[StringIndex] = static_cast<int16>(CK.Table.Find(Blk.Strings[StringIndex].P, Blk.Strings[StringIndex].N));
			return KeyCache[StringIndex];
		};
		TArray<int64> Ids, Lats, Lons;
		TArray<uint64> Kv;
		for (const FView& G : Blk.Groups)
		{
			FWire W(G);
			uint32 Field = 0, Type = 0;
			uint64 V = 0;
			FView B;
			while (W.Next(Field, Type, V, B))
			{
				if (Field == 1 && Type == 2) { ++Out.Plain; continue; }
				if (Field != 2 || Type != 2) continue;
				Ids.Reset(); Lats.Reset(); Lons.Reset(); Kv.Reset();
				FWire D(B);
				uint32 F2 = 0, T2 = 0;
				uint64 V2 = 0;
				FView B2;
				while (D.Next(F2, T2, V2, B2))
				{
					if (T2 != 2) continue;
					if (F2 == 1) UnpackSints(B2, Ids);
					else if (F2 == 8) UnpackSints(B2, Lats);
					else if (F2 == 9) UnpackSints(B2, Lons);
					else if (F2 == 10) UnpackVarints(B2, Kv);
				}
				const int32 N = FMath::Min3(Ids.Num(), Lats.Num(), Lons.Num());
				int64 Id = 0, La = 0, Lo = 0;
				int32 Kvi = 0;
				for (int32 i = 0; i < N; ++i)
				{
					Id += Ids[i]; La += Lats[i]; Lo += Lons[i];
					const int32 Begin = Kvi;
					if (Kv.Num() > 0)
					{
						while (Kvi < Kv.Num() && Kv[Kvi] != 0) Kvi += 2;
					}
					const int32 End = Kvi;
					if (Kvi < Kv.Num()) ++Kvi;
					const double Lat = Blk.LatDeg(La), Lon = Blk.LonDeg(Lo);
					if (!(Lat >= O.South && Lat <= O.North && Lon >= O.West && Lon <= O.East)) continue;
					Out.Id.Add(Id); Out.Lat.Add(Lat); Out.Lon.Add(Lon);
					if (!O.bControls || End <= Begin) continue;
					// a control node: the tags that name one of the kinds of control
					int32 Highway = -1, Railway = -1, Barrier = -1, Calming = -1, Dir1 = -1, Dir2 = -1, Crossing = -1, Name = -1;
					for (int32 p = Begin; p + 1 < End; p += 2)
					{
						const int32 K = KeyOf(static_cast<int32>(Kv[p])), Val = static_cast<int32>(Kv[p + 1]);
						if (K < 0) continue;
						if (K == CK.Highway) Highway = Val; else if (K == CK.Railway) Railway = Val; else if (K == CK.Barrier) Barrier = Val; else if (K == CK.Calming) Calming = Val;
						else if (K == CK.Direction) Dir1 = Val; else if (K == CK.SignalDirection) Dir2 = Val; else if (K == CK.Crossing) Crossing = Val; else if (K == CK.Name) Name = Val;
					}
					int32 Kind = -1;
					if (Highway >= 0)
					{
						if (Blk.StringIs(Highway, "traffic_signals")) Kind = static_cast<int32>(HtsOsm::EControl::Signals);
						else if (Blk.StringIs(Highway, "stop")) Kind = static_cast<int32>(HtsOsm::EControl::Stop);
						else if (Blk.StringIs(Highway, "give_way")) Kind = static_cast<int32>(HtsOsm::EControl::GiveWay);
						else if (Blk.StringIs(Highway, "crossing")) Kind = static_cast<int32>(HtsOsm::EControl::Crossing);
						else if (Blk.StringIs(Highway, "speed_camera")) Kind = static_cast<int32>(HtsOsm::EControl::Camera);
						else if (Blk.StringIs(Highway, "toll_gantry")) Kind = static_cast<int32>(HtsOsm::EControl::Toll);
					}
					if (Kind < 0 && Barrier >= 0)
					{
						if (Blk.StringIs(Barrier, "toll_booth")) Kind = static_cast<int32>(HtsOsm::EControl::Toll);
						else if (Blk.StringIs(Barrier, "gate") || Blk.StringIs(Barrier, "lift_gate")) Kind = static_cast<int32>(HtsOsm::EControl::Gate);
					}
					if (Kind < 0 && Railway >= 0 && (Blk.StringIs(Railway, "level_crossing") || Blk.StringIs(Railway, "crossing"))) Kind = static_cast<int32>(HtsOsm::EControl::LevelCrossing);
					if (Kind < 0 && Calming >= 0) Kind = static_cast<int32>(HtsOsm::EControl::Calming);
					if (Kind < 0) continue;
					FControlRec& C = Out.Controls.AddDefaulted_GetRef();
					C.Id = Id; C.Lat = Lat; C.Lon = Lon; C.Kind = static_cast<uint8>(Kind);
					C.Dir = Dir1 >= 0 ? DirectionOf(Blk, Dir1) : (Dir2 >= 0 ? DirectionOf(Blk, Dir2) : 0);
					if (Crossing >= 0) C.Crossing = Blk.String(Crossing);
					if (Calming >= 0) C.Calming = Blk.String(Calming);
					if (Name >= 0) C.Name = Blk.String(Name);
				}
			}
		}
	}

	/** Ways of one block: the roads that have a node inside the box, as the text of their JSON element; the control nodes that lie on them. */
	void ReadWays(const FBlock& Blk, const TArray<int64>& NodeIds, const TArray<double>& NodeLat, const TArray<double>& NodeLon, const TArray<int64>& ControlIds, FWayBlock& Out)
	{
		const FRoadKeys& RK = RoadKeys();
		TArray<int16> KeyCache;
		KeyCache.Init(-2, Blk.Strings.Num());
		TArray<int8> HighwayCache;
		HighwayCache.Init(-1, Blk.Strings.Num());
		auto KeyOf = [&](int32 StringIndex) -> int32
		{
			if (!KeyCache.IsValidIndex(StringIndex)) return -1;
			if (KeyCache[StringIndex] == -2) KeyCache[StringIndex] = static_cast<int16>(RK.Table.Find(Blk.Strings[StringIndex].P, Blk.Strings[StringIndex].N));
			return KeyCache[StringIndex];
		};
		TArray<uint64> Keys, Vals;
		TArray<int64> Refs;
		FOut Tmp;
		for (const FView& G : Blk.Groups)
		{
			FWire W(G);
			uint32 Field = 0, Type = 0;
			uint64 V = 0;
			FView B;
			while (W.Next(Field, Type, V, B))
			{
				if (Field != 3 || Type != 2) continue;
				int64 WayId = 0;
				FView KeysV, ValsV, RefsV;
				FWire Y(B);
				uint32 F2 = 0, T2 = 0;
				uint64 V2 = 0;
				FView B2;
				while (Y.Next(F2, T2, V2, B2))
				{
					if (F2 == 1 && T2 == 0) WayId = static_cast<int64>(V2);
					else if (F2 == 2 && T2 == 2) KeysV = B2;
					else if (F2 == 3 && T2 == 2) ValsV = B2;
					else if (F2 == 8 && T2 == 2) RefsV = B2;
				}
				if (!RefsV.P || !KeysV.P || !ValsV.P) continue;
				UnpackVarints(KeysV, Keys);
				UnpackVarints(ValsV, Vals);
				const int32 NT = FMath::Min(Keys.Num(), Vals.Num());
				// is it a road?
				// (the Python extractor never sees the footway tag, its KEEP_TAGS does not hold it, so its rule against sidewalks and crossings never fires: footways are roads here too, the network builder leaves them out)
				int32 HighwayVal = -1;
				for (int32 t = 0; t < NT; ++t)
				{
					if (KeyOf(static_cast<int32>(Keys[t])) == RK.Highway) HighwayVal = static_cast<int32>(Vals[t]);
				}
				if (HighwayVal < 0 || !Blk.Strings.IsValidIndex(HighwayVal)) continue;
				if (HighwayCache[HighwayVal] < 0) HighwayCache[HighwayVal] = IsHighwayValue(Blk, HighwayVal) ? 1 : 0;
				if (!HighwayCache[HighwayVal]) continue;
				// its nodes inside the box
				UnpackSints(RefsV, Refs);
				if (NodeIds.Num() == 0) continue;
				Tmp.B.Reset();
				int32 Hits = 0;
				int64 R = 0;
				TArray<int64, TInlineAllocator<8>> OnControl;
				for (int32 i = 0; i < Refs.Num(); ++i)
				{
					R += Refs[i];
					const int32 Pos = Algo::LowerBound(NodeIds, R);
					if (Pos >= NodeIds.Num() || NodeIds[Pos] != R) continue;
					if (Hits) Tmp.Raw(",");
					Tmp.Raw("{\"lat\":"); Tmp.Coord(NodeLat[Pos]); Tmp.Raw(",\"lon\":"); Tmp.Coord(NodeLon[Pos]); Tmp.Raw("}");
					++Hits;
					if (ControlIds.Num() > 0)
					{
						const int32 Cp = Algo::LowerBound(ControlIds, R);
						if (Cp < ControlIds.Num() && ControlIds[Cp] == R) OnControl.AddUnique(R);
					}
				}
				if (Hits == 0) continue;
				const int32 Index = Out.Ids.Num();
				Out.Ids.Add(WayId);
				Out.Starts.Add(Out.Text.Num());
				FOut Head;
				Head.Raw("{\"type\":\"way\",\"id\":"); Head.Int(WayId); Head.Raw(",\"tags\":{");
				int32 NTags = 0;
				for (int32 t = 0; t < NT; ++t)
				{
					const int32 K = KeyOf(static_cast<int32>(Keys[t]));
					if (K < 0 || !Blk.Strings.IsValidIndex(static_cast<int32>(Vals[t]))) continue;
					if (NTags++) Head.Raw(",");
					Head.Str(Blk.Strings[static_cast<int32>(Keys[t])].P, Blk.Strings[static_cast<int32>(Keys[t])].N);
					Head.Raw(":");
					Head.Str(Blk.Strings[static_cast<int32>(Vals[t])].P, Blk.Strings[static_cast<int32>(Vals[t])].N);
				}
				Head.Raw("},\"geometry\":[");
				Out.Text.Append(Head.B);
				Out.Text.Append(Tmp.B);
				Out.Text.Append(reinterpret_cast<const uint8*>("]}"), 2);
				Out.Points += Hits;
				for (int64 Nid : OnControl) Out.Members.Add(TPair<int32, int64>(Index, Nid));
			}
		}
		Out.Starts.Add(Out.Text.Num());                  // one more, so that way i spans Starts[i] .. Starts[i + 1]
	}

	/** Writes through a file archive in chunks. */
	struct FFileOut
	{
		TUniquePtr<FArchive> Ar;
		bool Open(const FString& Path, FString& Err)
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
			Ar.Reset(IFileManager::Get().CreateFileWriter(*Path, 0));
			if (!Ar.IsValid()) { Err = FString::Printf(TEXT("cannot write %s"), *Path); return false; }
			return true;
		}
		void Write(const uint8* P, int64 N) { Ar->Serialize(const_cast<uint8*>(P), N); }
		void Write(const char* S) { Write(reinterpret_cast<const uint8*>(S), FCStringAnsi::Strlen(S)); }
		bool Close() { const bool bOk = !Ar->IsError(); Ar->Close(); return bOk; }
	};
}

// ============================================================================================================================================================ the run
bool FHtsOsmExtractor::Run(const FHtsOsmExtractOptions& O, FHtsOsmExtractStats& Stats, FString& OutError)
{
	Stats = FHtsOsmExtractStats();
	const double T0 = FPlatformTime::Seconds();
	FFileOut Roads;
	if (O.bRoads && !O.RoadsFile.IsEmpty())
	{
		if (!Roads.Open(O.RoadsFile, OutError)) return false;
		Roads.Write("{\n \"version\": 0.6,\n \"generator\": \"HtsWorldGen ExtractOsm\",\n \"elements\": [\n");
	}
	TSet<int64> SeenWays, SeenControls;
	TArray<FControlRec> Controls;
	TMap<int64, TArray<int64>> WaysOfControl;                           // control node id -> ids of the roads that carry it
	bool bFirstRoad = true;

	for (const FString& Path : O.PbfFiles)
	{
		UE_LOG(LogHtsWorldGen, Log, TEXT("extract: %s"), *Path);
		// ---- pass 1: the nodes inside the box (and the control nodes among them)
		TArray<int64> NodeIds;
		TArray<double> NodeLat, NodeLon;
		TArray<FControlRec> FileControls;
		const double Tn = FPlatformTime::Seconds();
		{
			FFileReader Reader;
			if (!Reader.Open(Path, OutError)) return false;
			TArray<FRawBlob> Batch;
			int32 Read = 0;
			while (Reader.NextBatch(O.MaxBlobs > 0 ? FMath::Min(O.BatchBlobs, O.MaxBlobs - Read) : O.BatchBlobs, Batch, OutError))
			{
				Read += Batch.Num();
				TArray<FNodeBlock> Out;
				Out.SetNum(Batch.Num());
				TArray<uint8> Bad;
				Bad.Init(0, Batch.Num());
				ParallelFor(Batch.Num(), [&](int32 b)
				{
					FBlock Blk;
					if (!DecodeBlob(Batch[b], Blk)) { Bad[b] = 1; return; }
					ReadNodes(Blk, O, Out[b]);
				});
				for (int32 b = 0; b < Batch.Num(); ++b)
				{
					++Stats.Blobs;
					if (Bad[b]) { ++Stats.BadBlobs; continue; }
					NodeIds.Append(Out[b].Id); NodeLat.Append(Out[b].Lat); NodeLon.Append(Out[b].Lon);
					FileControls.Append(MoveTemp(Out[b].Controls));
					Stats.PlainNodes += Out[b].Plain;
				}
				if (O.MaxBlobs > 0 && Read >= O.MaxBlobs) break;
			}
			if (!OutError.IsEmpty()) return false;
		}
		// a file sorted by id (every Geofabrik extract) is ready; otherwise sort by id and keep the first of equal ids, as the Python extractor does
		{
			bool bSorted = true;
			for (int32 i = 1; i < NodeIds.Num() && bSorted; ++i) bSorted = NodeIds[i - 1] < NodeIds[i];
			if (!bSorted)
			{
				TArray<int32> Order;
				Order.SetNumUninitialized(NodeIds.Num());
				for (int32 i = 0; i < Order.Num(); ++i) Order[i] = i;
				Algo::Sort(Order, [&](int32 A, int32 B) { return NodeIds[A] != NodeIds[B] ? NodeIds[A] < NodeIds[B] : A < B; });
				TArray<int64> Ids2; TArray<double> La2, Lo2;
				for (int32 i = 0; i < Order.Num(); ++i)
				{
					if (i > 0 && NodeIds[Order[i]] == NodeIds[Order[i - 1]]) continue;
					Ids2.Add(NodeIds[Order[i]]); La2.Add(NodeLat[Order[i]]); Lo2.Add(NodeLon[Order[i]]);
				}
				NodeIds = MoveTemp(Ids2); NodeLat = MoveTemp(La2); NodeLon = MoveTemp(Lo2);
			}
		}
		Stats.NodesInBox += NodeIds.Num();
		TArray<int64> ControlIds;
		for (const FControlRec& C : FileControls) ControlIds.Add(C.Id);
		ControlIds.Sort();
		Stats.SecondsNodes += FPlatformTime::Seconds() - Tn;
		UE_LOG(LogHtsWorldGen, Log, TEXT("extract:   %d nodes inside the box, %d control nodes (%.1f s)"), NodeIds.Num(), FileControls.Num(), FPlatformTime::Seconds() - Tn);

		// ---- pass 2: the roads
		const double Tw = FPlatformTime::Seconds();
		if (O.bRoads)
		{
			FFileReader Reader;
			if (!Reader.Open(Path, OutError)) return false;
			TArray<FRawBlob> Batch;
			int32 Read = 0;
			while (Reader.NextBatch(O.MaxBlobs > 0 ? FMath::Min(O.BatchBlobs, O.MaxBlobs - Read) : O.BatchBlobs, Batch, OutError))
			{
				Read += Batch.Num();
				TArray<FWayBlock> Out;
				Out.SetNum(Batch.Num());
				ParallelFor(Batch.Num(), [&](int32 b)
				{
					FBlock Blk;
					if (!DecodeBlob(Batch[b], Blk)) return;
					ReadWays(Blk, NodeIds, NodeLat, NodeLon, ControlIds, Out[b]);
				});
				for (int32 b = 0; b < Batch.Num(); ++b)
				{
					const FWayBlock& WB = Out[b];
					int32 Mi = 0;
					for (int32 i = 0; i < WB.Ids.Num(); ++i)
					{
						++Stats.RoadWays;
						const bool bNew = !SeenWays.Contains(WB.Ids[i]);
						if (bNew)
						{
							SeenWays.Add(WB.Ids[i]);
							if (Roads.Ar.IsValid())
							{
								if (!bFirstRoad) Roads.Write(",\n");
								bFirstRoad = false;
								Roads.Write(WB.Text.GetData() + WB.Starts[i], WB.Starts[i + 1] - WB.Starts[i]);
							}
							++Stats.RoadWaysWritten;
						}
						else ++Stats.RoadWaysDuplicate;
						while (Mi < WB.Members.Num() && WB.Members[Mi].Key == i)
						{
							if (bNew) WaysOfControl.FindOrAdd(WB.Members[Mi].Value).AddUnique(WB.Ids[i]);
							++Mi;
						}
					}
					Stats.RoadPoints += WB.Points;
				}
				if (O.MaxBlobs > 0 && Read >= O.MaxBlobs) break;
			}
			if (!OutError.IsEmpty()) return false;
		}
		Stats.SecondsWays += FPlatformTime::Seconds() - Tw;
		UE_LOG(LogHtsWorldGen, Log, TEXT("extract:   roads so far %lld written (%.1f s)"), Stats.RoadWaysWritten, FPlatformTime::Seconds() - Tw);
		for (FControlRec& C : FileControls)
		{
			if (SeenControls.Contains(C.Id)) { ++Stats.ControlsDuplicate; continue; }
			SeenControls.Add(C.Id);
			Controls.Add(MoveTemp(C));
		}
	}
	if (Roads.Ar.IsValid())
	{
		Roads.Write("\n ]\n}\n");
		if (!Roads.Close()) { OutError = FString::Printf(TEXT("error writing %s"), *O.RoadsFile); return false; }
	}

	// ---- the controls
	if (O.bControls)
	{
		for (const FControlRec& C : Controls)
		{
			++Stats.ControlsByKind[C.Kind];
			if (WaysOfControl.Contains(C.Id)) ++Stats.ControlsWithWays;
		}
		if (!O.ControlsFile.IsEmpty())
		{
			FFileOut Out;
			if (!Out.Open(O.ControlsFile, OutError)) return false;
			Out.Write("{\"controls\":[\n");
			FOut T;
			for (int32 i = 0; i < Controls.Num(); ++i)
			{
				const FControlRec& C = Controls[i];
				T.B.Reset();
				T.Raw("{\"id\":"); T.Int(C.Id);
				T.Raw(",\"lat\":"); T.Coord(C.Lat); T.Raw(",\"lon\":"); T.Coord(C.Lon);
				T.Raw(",\"kind\":\""); T.Raw(HtsOsm::ControlName(static_cast<HtsOsm::EControl>(C.Kind)));
				T.Raw("\",\"dir\":\""); T.Raw(C.Dir > 0 ? "forward" : (C.Dir < 0 ? "backward" : "both"));
				T.Raw("\",\"ways\":[");
				if (const TArray<int64>* Ws = WaysOfControl.Find(C.Id))
				{
					TArray<int64> Sorted = *Ws;
					Sorted.Sort();
					for (int32 k = 0; k < Sorted.Num(); ++k) { if (k) T.Ch(','); T.Int(Sorted[k]); }
				}
				T.Raw("]");
				if (!C.Crossing.IsEmpty() || !C.Calming.IsEmpty() || !C.Name.IsEmpty())
				{
					T.Raw(",\"tags\":{");
					int32 N = 0;
					if (!C.Crossing.IsEmpty()) { if (N++) T.Ch(','); T.Raw("\"crossing\":"); T.Str(C.Crossing); }
					if (!C.Calming.IsEmpty()) { if (N++) T.Ch(','); T.Raw("\"traffic_calming\":"); T.Str(C.Calming); }
					if (!C.Name.IsEmpty()) { if (N++) T.Ch(','); T.Raw("\"name\":"); T.Str(C.Name); }
					T.Raw("}");
				}
				T.Raw(i + 1 < Controls.Num() ? "},\n" : "}\n");
				Out.Write(T.B.GetData(), T.B.Num());
			}
			Out.Write("]}\n");
			if (!Out.Close()) { OutError = FString::Printf(TEXT("error writing %s"), *O.ControlsFile); return false; }
		}
	}
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("extract: %s"), *Stats.ToString());
	return true;
}
