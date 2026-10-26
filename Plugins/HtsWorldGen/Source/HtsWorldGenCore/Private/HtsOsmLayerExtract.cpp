#include "HtsOsmLayerExtract.h"

#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "HtsEnvJson.h"
#include "HtsOsmOut.h"
#include "HtsPbf.h"
#include "HtsRoadBuildMath.h"
#include "HtsWorldGenCore.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <cmath>

// the means and areas are summed and rounded the way numpy does: every float operation rounds as written
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

using namespace HtsPbf;
using HtsOsmText::FOut;

/** Tools/osm/pbf_extract.py without the roads (water, land cover, places, points of interest, buildings, admin boundaries): the same rules, the same order of the elements, the same text. */
namespace
{
	// ======================================================================================================================================================= the sets of values
	template <int N> bool OneOf(const FBlock& Blk, int32 Index, const char* const (&List)[N])
	{
		for (const char* V : List) if (Blk.StringIs(Index, V)) return true;
		return false;
	}

	template <int N> bool OneOf(const FString& Value, const char* const (&List)[N])
	{
		for (const char* V : List) if (Value.Equals(UTF8_TO_TCHAR(V), ESearchCase::CaseSensitive)) return true;     // (FString == ignores the case, Python does not)
		return false;
	}

	const char* const Highways[] = { "motorway", "trunk", "primary", "secondary", "tertiary", "unclassified", "residential", "living_street", "service", "track", "road", "motorway_link", "trunk_link", "primary_link", "secondary_link", "tertiary_link", "path", "bridleway", "cycleway", "footway" };
	const char* const PlaceTypes[] = { "city", "town", "village", "hamlet", "suburb", "locality", "isolated_dwelling" };
	const char* const Landuse[] = { "forest", "farmland", "farmyard", "meadow", "grass", "orchard", "vineyard", "plant_nursery", "residential", "commercial", "industrial", "retail", "cemetery", "quarry", "landfill", "reservoir", "basin", "brownfield", "greenfield",
		"construction", "military", "religious", "recreation_ground", "village_green", "allotments", "flowerbed" };
	const char* const NaturalLand[] = { "wood", "scrub", "grassland", "heath", "bare_rock", "scree", "sand", "wetland", "fell", "shingle", "beach", "rock" };
	const char* const LeisureLand[] = { "park", "nature_reserve", "golf_course", "pitch", "stadium", "garden" };
	const char* const PoiAmenity[] = { "bus_station", "fuel", "hospital", "clinic", "school", "college", "university", "marketplace", "place_of_worship", "police", "fire_station", "townhall", "post_office", "bank", "restaurant", "cafe", "toilets", "drinking_water", "parking" };
	const char* const PoiTourism[] = { "hotel", "guest_house", "hostel", "viewpoint", "attraction", "information", "museum", "camp_site" };
	const char* const WaterWay[] = { "river", "canal" };
	const char* const WaterNatural[] = { "water", "glacier" };
	const char* const WaterWater[] = { "lake", "reservoir", "pond", "river" };
	const char* const Peak[] = { "peak", "saddle" };
	const char* const Station[] = { "station", "halt" };
	const char* const LakeWater[] = { "lake", "reservoir" };
	const char* const Religious[] = { "temple", "church", "mosque", "shrine", "religious", "chapel", "gurdwara" };
	const char* const Commercial[] = { "apartments", "commercial", "industrial", "retail", "warehouse", "hotel", "school", "hospital", "civic", "public" };
	const char* const KeepKeys[] = {
		"highway", "name", "name:en", "name:hi", "ref", "int_ref", "surface", "lanes", "width", "maxspeed", "oneway", "junction", "tunnel", "bridge", "layer", "tracktype", "smoothness", "access", "motor_vehicle", "vehicle", "service", "foot", "bicycle",
		"sac_scale", "trail_visibility", "mtb:scale", "waterway", "natural", "water", "place", "ele", "population", "admin_level", "boundary", "type", "official_name", "name:ne", "landuse", "leisure", "mountain_pass", "seasonal",
		"building", "amenity", "tourism", "shop", "railway", "man_made", "religion", "leaf_type", "leaf_cycle", "wood", "crop", "trees", "wetland", "protect_class" };

	/** The keys of interest as ids, found by the bytes of a string-table entry. */
	struct FKeys
	{
		TMap<FString, int32> Id;
		TArray<FString> Names;
		int32 Highway, Name, NameEn, NameHi, Type, Boundary, AdminLevel, Place, Natural, Water, Waterway, Building, Landuse, Leisure, MountainPass, Amenity, Tourism, Railway, ManMade;
		FKeys()
		{
			for (const char* K : KeepKeys) { const FString S = UTF8_TO_TCHAR(K); Id.Add(S, Names.Num()); Names.Add(S); }
			auto Of = [this](const TCHAR* K) { return Id[FString(K)]; };
			Highway = Of(TEXT("highway")); Name = Of(TEXT("name")); NameEn = Of(TEXT("name:en")); NameHi = Of(TEXT("name:hi")); Type = Of(TEXT("type")); Boundary = Of(TEXT("boundary")); AdminLevel = Of(TEXT("admin_level"));
			Place = Of(TEXT("place")); Natural = Of(TEXT("natural")); Water = Of(TEXT("water")); Waterway = Of(TEXT("waterway")); Building = Of(TEXT("building")); Landuse = Of(TEXT("landuse")); Leisure = Of(TEXT("leisure"));
			MountainPass = Of(TEXT("mountain_pass")); Amenity = Of(TEXT("amenity")); Tourism = Of(TEXT("tourism")); Railway = Of(TEXT("railway")); ManMade = Of(TEXT("man_made"));
		}
	};

	const FKeys& Keys() { static const FKeys K; return K; }

	/** The tags of one element that are in KEEP_TAGS, in the order of the element; a key that occurs twice keeps its first place and its last value (a Python dict). Values are string-table indices. */
	struct FTags
	{
		TArray<TPair<int32, int32>> Kv;          // key id, value string index
		int32 Value(int32 KeyId) const { for (const TPair<int32, int32>& P : Kv) if (P.Key == KeyId) return P.Value; return -1; }
	};

	/** Per block: the key id of every string-table entry that is a wanted key (-1: none), looked up once. */
	struct FKeyCache
	{
		const FBlock& Blk;
		TArray<int16> Id;
		explicit FKeyCache(const FBlock& InBlk) : Blk(InBlk) { Id.Init(-2, Blk.Strings.Num()); }
		int32 Of(int32 StringIndex)
		{
			if (!Id.IsValidIndex(StringIndex)) return -1;
			if (Id[StringIndex] == -2)
			{
				Id[StringIndex] = -1;
				const FView& V = Blk.Strings[StringIndex];
				if (V.N > 0 && V.N <= 24)
				{
					const FString S = FString(V.N, reinterpret_cast<const ANSICHAR*>(V.P));
					const int32* Found = Keys().Id.Find(S);                                              // (TMap<FString> ignores the case of the key: "Name" is not a wanted tag, "name" is)
					if (Found && Keys().Names[*Found].Equals(S, ESearchCase::CaseSensitive)) Id[StringIndex] = static_cast<int16>(*Found);
				}
			}
			return Id[StringIndex];
		}
	};

	void ReadTags(FKeyCache& KC, const TArray<uint64>& K, const TArray<uint64>& V, FTags& Out)
	{
		Out.Kv.Reset();
		const int32 N = FMath::Min(K.Num(), V.Num());
		for (int32 I = 0; I < N; ++I)
		{
			const int32 Id = KC.Of(static_cast<int32>(K[I]));
			if (Id < 0 || !KC.Blk.Strings.IsValidIndex(static_cast<int32>(V[I]))) continue;
			bool bFound = false;
			for (TPair<int32, int32>& P : Out.Kv) if (P.Key == Id) { P.Value = static_cast<int32>(V[I]); bFound = true; break; }
			if (!bFound) Out.Kv.Emplace(Id, static_cast<int32>(V[I]));
		}
	}

	using FTagList = TArray<TPair<FString, FString>>;

	bool Eq(const FString& A, const TCHAR* B) { return A.Equals(B, ESearchCase::CaseSensitive); }

	FString Get(const FTagList& T, const TCHAR* Key) { for (const TPair<FString, FString>& P : T) if (Eq(P.Key, Key)) return P.Value; return FString(); }
	bool Has(const FTagList& T, const TCHAR* Key) { for (const TPair<FString, FString>& P : T) if (Eq(P.Key, Key)) return true; return false; }

	FTagList TextTags(const FTags& T, const FBlock& Blk)
	{
		FTagList Out;
		for (const TPair<int32, int32>& P : T.Kv) Out.Emplace(Keys().Names[P.Key], Blk.String(P.Value));
		return Out;
	}

	void PutTags(FOut& O, const FTagList& T)
	{
		O.Raw("{");
		for (int32 I = 0; I < T.Num(); ++I) { if (I) O.Ch(','); O.Str(T[I].Key); O.Ch(':'); O.Str(T[I].Value); }
		O.Raw("}");
	}

	void PutTags(FOut& O, const FBlock& Blk, const FTags& T)
	{
		O.Raw("{");
		for (int32 I = 0; I < T.Kv.Num(); ++I)
		{
			if (I) O.Ch(',');
			O.Str(Keys().Names[T.Kv[I].Key]); O.Ch(':');
			O.Str(Blk.Strings[T.Kv[I].Value].P, Blk.Strings[T.Kv[I].Value].N);
		}
		O.Raw("}");
	}

	// ======================================================================================================================================================= relations
	enum class ERel : uint8 { Admin, Water, Land };

	struct FRel
	{
		int64 Id = 0;
		ERel Kind = ERel::Admin;
		FTagList Tags;
		TArray<TPair<int64, FString>> Members;                 // way id, role
	};

	void ReadRelations(const FBlock& Blk, const TArray<FString>& Names, TArray<FRel>& Out)
	{
		FKeyCache KC(Blk);
		TArray<uint64> Ks, Vs, Roles, Types;
		TArray<int64> Mem;
		FTags Tags;
		for (const FView& G : Blk.Groups)
		{
			FWire W(G);
			uint32 Field = 0, Type = 0;
			uint64 V = 0;
			FView B;
			while (W.Next(Field, Type, V, B))
			{
				if (Field != 4 || Type != 2) continue;
				int64 Rid = 0;
				FView KeysV, ValsV, RolesV, MemV, TypesV;
				FWire R(B);
				uint32 F2 = 0, T2 = 0;
				uint64 V2 = 0;
				FView B2;
				while (R.Next(F2, T2, V2, B2))
				{
					if (F2 == 1 && T2 == 0) Rid = static_cast<int64>(V2);
					else if (T2 == 2 && F2 == 2) KeysV = B2;
					else if (T2 == 2 && F2 == 3) ValsV = B2;
					else if (T2 == 2 && F2 == 8) RolesV = B2;
					else if (T2 == 2 && F2 == 9) MemV = B2;
					else if (T2 == 2 && F2 == 10) TypesV = B2;
				}
				if (!KeysV.P || !ValsV.P) continue;                                              // a relation without tags
				UnpackVarints(KeysV, Ks); UnpackVarints(ValsV, Vs);
				ReadTags(KC, Ks, Vs, Tags);
				const FTagList T = TextTags(Tags, Blk);
				ERel Kind;
				const bool bWater = Eq(Get(T, TEXT("natural")), TEXT("water")) && Eq(Get(T, TEXT("type")), TEXT("multipolygon")) && (!Get(T, TEXT("name")).IsEmpty() || OneOf(Get(T, TEXT("water")), LakeWater));
				const FString Landuse_ = Get(T, TEXT("landuse")), Natural_ = Get(T, TEXT("natural")), Leisure_ = Get(T, TEXT("leisure"));
				const bool bLand = !bWater && Eq(Get(T, TEXT("type")), TEXT("multipolygon")) && !Eq(Natural_, TEXT("water")) && (OneOf(Landuse_, Landuse) || OneOf(Natural_, NaturalLand) || OneOf(Leisure_, LeisureLand));
				if (bWater) Kind = ERel::Water;
				else if (bLand) Kind = ERel::Land;
				else
				{
					const FString Level = Get(T, TEXT("admin_level"));
					if (!Eq(Get(T, TEXT("boundary")), TEXT("administrative")) || !(Eq(Level, TEXT("4")) || Eq(Level, TEXT("5")) || Eq(Level, TEXT("6")))) continue;
					FString Nm = Get(T, TEXT("name:en"));
					if (Nm.IsEmpty()) Nm = Get(T, TEXT("name"));
					const FString Short = Nm.Replace(TEXT(" district"), TEXT(""), ESearchCase::CaseSensitive);
					bool bWanted = false;
					for (const FString& Wanted : Names) bWanted = bWanted || Wanted.Equals(Short, ESearchCase::CaseSensitive) || Wanted.Equals(Nm, ESearchCase::CaseSensitive);
					if (!bWanted) continue;
					Kind = ERel::Admin;
				}
				FRel Rel;
				Rel.Id = Rid; Rel.Kind = Kind; Rel.Tags = T;
				if (MemV.P && TypesV.P && RolesV.P)
				{
					UnpackSints(MemV, Mem); UnpackVarints(TypesV, Types); UnpackVarints(RolesV, Roles);
					const int32 N = FMath::Min3(Mem.Num(), Types.Num(), Roles.Num());
					int64 Run = 0;
					for (int32 I = 0; I < N; ++I)
					{
						Run += Mem[I];
						if (Types[I] != 1) continue;                                           // ways only
						const FString Role = Blk.String(static_cast<int32>(Roles[I]));
						if (Kind == ERel::Land) { if (Eq(Role, TEXT("outer")) || Role.IsEmpty()) Rel.Members.Emplace(Run, TEXT("outer")); }
						else Rel.Members.Emplace(Run, Role);
					}
				}
				Out.Add(MoveTemp(Rel));
			}
		}
	}

	// ======================================================================================================================================================= member ways, nodes
	struct FWayRefs { int64 Id; TArray<int64> Refs; };

	void ReadMemberWays(const FBlock& Blk, const TSet<int64>& Want, TArray<FWayRefs>& Out)
	{
		TArray<int64> Deltas;
		for (const FView& G : Blk.Groups)
		{
			FWire W(G);
			uint32 Field = 0, Type = 0;
			uint64 V = 0;
			FView B;
			while (W.Next(Field, Type, V, B))
			{
				if (Field != 3 || Type != 2) continue;
				int64 Id = 0;
				FView RefsV;
				FWire Y(B);
				uint32 F2 = 0, T2 = 0;
				uint64 V2 = 0;
				FView B2;
				while (Y.Next(F2, T2, V2, B2))
				{
					if (F2 == 1 && T2 == 0) Id = static_cast<int64>(V2);
					else if (F2 == 8 && T2 == 2) RefsV = B2;
				}
				if (!RefsV.P || !Want.Contains(Id)) continue;
				UnpackSints(RefsV, Deltas);
				FWayRefs& R = Out.AddDefaulted_GetRef();
				R.Id = Id;
				int64 Run = 0;
				for (int64 D : Deltas) { Run += D; R.Refs.Add(Run); }
			}
		}
	}

	struct FPlace
	{
		int64 Id = 0;
		double Lat = 0.0, Lon = 0.0;
		FTagList Tags;
	};

	struct FNodeBlock
	{
		TArray<int64> Id;
		TArray<double> Lat, Lon;
		TArray<FPlace> Places;
	};

	/** Dense nodes of one block: the ones inside the box or in Extra, and the points of interest inside the box. */
	void ReadNodes(const FBlock& Blk, const FHtsOsmLayerOptions& O, const TArray<int64>& Extra, FNodeBlock& Out)
	{
		FKeyCache KC(Blk);
		const FKeys& K = Keys();
		TArray<int64> Ids, Lats, Lons;
		TArray<uint64> Kv;
		FTags Tags;
		for (const FView& G : Blk.Groups)
		{
			FWire W(G);
			uint32 Field = 0, Type = 0;
			uint64 V = 0;
			FView B;
			while (W.Next(Field, Type, V, B))
			{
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
				for (int32 I = 0; I < N; ++I)
				{
					Id += Ids[I]; La += Lats[I]; Lo += Lons[I];
					const int32 Begin = Kvi;
					if (Kv.Num() > 0) while (Kvi < Kv.Num() && Kv[Kvi] != 0) Kvi += 2;
					const int32 End = Kvi;
					if (Kvi < Kv.Num()) ++Kvi;
					const double Lat = Blk.LatDeg(La), Lon = Blk.LonDeg(Lo);
					const bool bInside = Lat >= O.South && Lat <= O.North && Lon >= O.West && Lon <= O.East;
					if (bInside || (Extra.Num() > 0 && Algo::BinarySearch(Extra, Id) != INDEX_NONE))
					{
						Out.Id.Add(Id); Out.Lat.Add(Lat); Out.Lon.Add(Lon);
					}
					if (!bInside || End <= Begin) continue;
					// a tagged node inside the box: a place or a point of interest?
					TArray<uint64, TInlineAllocator<16>> Kk, Vv;
					for (int32 P = Begin; P + 1 < End; P += 2) { Kk.Add(Kv[P]); Vv.Add(Kv[P + 1]); }
					TArray<uint64> Ka(Kk), Va(Vv);
					ReadTags(KC, Ka, Va, Tags);
					if (Tags.Kv.Num() == 0) continue;
					auto Is = [&](int32 KeyId, const char* Ascii) { const int32 S = Tags.Value(KeyId); return S >= 0 && Blk.StringIs(S, Ascii); };
					auto In = [&](int32 KeyId, auto& List) { const int32 S = Tags.Value(KeyId); return S >= 0 && OneOf(Blk, S, List); };
					if (!(In(K.Place, PlaceTypes) || In(K.Natural, Peak) || Is(K.MountainPass, "yes") || Is(K.Highway, "bus_stop") || In(K.Amenity, PoiAmenity) || In(K.Tourism, PoiTourism) || In(K.Railway, Station) || Is(K.ManMade, "tower"))) continue;
					FPlace& P = Out.Places.AddDefaulted_GetRef();
					P.Id = Id; P.Lat = Lat; P.Lon = Lon; P.Tags = TextTags(Tags, Blk);
				}
			}
		}
	}

	// ======================================================================================================================================================= ways
	enum class EKind : uint8 { None, Roads, Water, Building, Land, Rail };

	EKind Classify(const FBlock& Blk, const FTags& T)
	{
		const FKeys& K = Keys();
		auto Is = [&](int32 KeyId, const char* Ascii) { const int32 S = T.Value(KeyId); return S >= 0 && Blk.StringIs(S, Ascii); };
		auto In = [&](int32 KeyId, auto& List) { const int32 S = T.Value(KeyId); return S >= 0 && OneOf(Blk, S, List); };
		if (In(K.Highway, Highways)) return EKind::Roads;                                // (the footway rule of the Python tool never fires: its KEEP_TAGS lack the tag)
		if (In(K.Waterway, WaterWay) || In(K.Natural, WaterNatural) || In(K.Water, WaterWater)) return EKind::Water;
		{
			const int32 S = T.Value(K.Building);
			if (S >= 0 && Blk.Strings[S].N > 0 && !Is(K.Building, "no")) return EKind::Building;
		}
		if (In(K.Landuse, Landuse) || In(K.Natural, NaturalLand) || In(K.Leisure, LeisureLand)) return EKind::Land;
		if (Is(K.Railway, "rail") || Is(K.Railway, "narrow_gauge")) return EKind::Rail;                 // the railway lines (rail.json: the infrastructure stage puts its stations along them)
		return EKind::None;
	}

	struct FWayRec
	{
		EKind Kind = EKind::None;
		int64 Id = 0;
		int32 TextStart = 0, TextEnd = 0;                      // the element text in the block's Text; empty for a way that only enters the seen set
		bool bBuildingData = false;                            // a building with at least three nodes: the numbers below are valid
		double Lat = 0.0, Lon = 0.0, Area = 0.0;
		uint8 BuildingKind = 0;
	};

	struct FWayBlock
	{
		TArray<FWayRec> Ways;
		TArray<uint8> Text;
		TArray<TPair<int64, TArray<FVector2d>>> Boundary;      // the nodes inside the box of the ways of the relations, in file order
	};

	void ReadWays(const FBlock& Blk, const TSet<int64>& Want, const TArray<int64>& NodeIds, const TArray<double>& NodeLat, const TArray<double>& NodeLon, FWayBlock& Out)
	{
		FKeyCache KC(Blk);
		const FKeys& K = Keys();
		TArray<uint64> Ks, Vs;
		TArray<int64> Deltas, Refs;
		FTags Tags;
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
				int64 Id = 0;
				FView KeysV, ValsV, RefsV;
				FWire Y(B);
				uint32 F2 = 0, T2 = 0;
				uint64 V2 = 0;
				FView B2;
				while (Y.Next(F2, T2, V2, B2))
				{
					if (F2 == 1 && T2 == 0) Id = static_cast<int64>(V2);
					else if (F2 == 2 && T2 == 2) KeysV = B2;
					else if (F2 == 3 && T2 == 2) ValsV = B2;
					else if (F2 == 8 && T2 == 2) RefsV = B2;
				}
				if (!RefsV.P) continue;
				EKind Kind = EKind::None;
				Tags.Kv.Reset();
				if (KeysV.P && ValsV.P)
				{
					UnpackVarints(KeysV, Ks); UnpackVarints(ValsV, Vs);
					ReadTags(KC, Ks, Vs, Tags);
					Kind = Classify(Blk, Tags);
				}
				const bool bBoundary = Want.Contains(Id);
				if (Kind == EKind::Roads && !bBoundary) continue;                          // roads are not written here
				if (Kind == EKind::None && !bBoundary) continue;
				if (NodeIds.Num() == 0) continue;
				UnpackSints(RefsV, Deltas);
				Refs.Reset();
				int64 Run = 0;
				for (int64 D : Deltas) { Run += D; Refs.Add(Run); }
				TArray<int32> Hits;                                                         // index in the node arrays of every ref that lies inside the box
				for (int32 I = 0; I < Refs.Num(); ++I)
				{
					const int32 Pos = Algo::LowerBound(NodeIds, Refs[I]);
					if (Pos < NodeIds.Num() && NodeIds[Pos] == Refs[I]) Hits.Add(Pos);
				}
				if (bBoundary)
				{
					TPair<int64, TArray<FVector2d>>& Bg = Out.Boundary.AddDefaulted_GetRef();
					Bg.Key = Id;
					for (int32 P : Hits) Bg.Value.Add(FVector2d(NodeLat[P], NodeLon[P]));
				}
				if (Kind == EKind::None || Kind == EKind::Roads || Hits.Num() == 0) continue;
				FWayRec Rec;
				Rec.Kind = Kind; Rec.Id = Id;
				if (Kind == EKind::Building)
				{
					if (Hits.Num() >= 3)
					{
						const int32 N = Hits.Num();
						TArray<double> La, Lo;
						for (int32 P : Hits) { La.Add(NodeLat[P]); Lo.Add(NodeLon[P]); }
						const double LaMean = HtsRoadBuildMath::NpSum(La.GetData(), N) / N, LoMean = HtsRoadBuildMath::NpSum(Lo.GetData(), N) / N;
						const double CosLat = std::cos(LaMean * 0.017453292519943295);
						TArray<double> X, Yv, Cross;
						for (int32 I = 0; I < N; ++I) { X.Add((Lo[I] - LoMean) * 111320.0 * CosLat); Yv.Add((La[I] - LaMean) * 110574.0); }
						for (int32 I = 0; I + 1 < N; ++I) Cross.Add(X[I] * Yv[I + 1] - X[I + 1] * Yv[I]);
						Rec.bBuildingData = true;
						Rec.Lat = LaMean; Rec.Lon = LoMean;
						Rec.Area = std::fabs(HtsRoadBuildMath::NpSum(Cross.GetData(), Cross.Num())) / 2.0;
						const int32 BKind = K.Building;
						const int32 S = Tags.Value(BKind);
						Rec.BuildingKind = (S >= 0 && OneOf(Blk, S, Religious)) ? 2 : ((S >= 0 && OneOf(Blk, S, Commercial)) ? 1 : 0);
					}
					Out.Ways.Add(Rec);
					continue;
				}
				if (Kind == EKind::Land && !(Refs.Num() >= 4 && Refs[0] == Refs.Last()))
				{
					Out.Ways.Add(Rec);                                                    // not a closed ring: counted as seen, not written
					continue;
				}
				Tmp.B.Reset();
				Tmp.Raw("{\"type\":\"way\",\"id\":"); Tmp.Int(Id); Tmp.Raw(",\"tags\":");
				PutTags(Tmp, Blk, Tags);
				Tmp.Raw(",\"geometry\":[");
				for (int32 I = 0; I < Hits.Num(); ++I)
				{
					if (I) Tmp.Ch(',');
					Tmp.Raw("{\"lat\":"); Tmp.Coord(NodeLat[Hits[I]]); Tmp.Raw(",\"lon\":"); Tmp.Coord(NodeLon[Hits[I]]); Tmp.Raw("}");
				}
				Tmp.Raw("]}");
				Rec.TextStart = Out.Text.Num();
				Out.Text.Append(Tmp.B);
				Rec.TextEnd = Out.Text.Num();
				Out.Ways.Add(Rec);
			}
		}
	}

	// ======================================================================================================================================================= rings
	using FRing = TArray<FVector2d>;

	bool Same(const FVector2d& A, const FVector2d& B) { return A.X == B.X && A.Y == B.Y; }

	/** Joins way coordinate lists (end to end, either direction) into rings: stitch() of the Python tool. */
	TArray<FRing> Stitch(const TArray<FRing>& In)
	{
		TArray<FRing> Ways;
		for (const FRing& W : In) if (W.Num() >= 2) Ways.Add(W);
		TArray<FRing> Rings;
		while (Ways.Num() > 0)
		{
			FRing Ring = Ways[0];
			Ways.RemoveAt(0);
			bool bChanged = true;
			while (bChanged && !Same(Ring[0], Ring.Last()))
			{
				bChanged = false;
				for (int32 I = 0; I < Ways.Num(); ++I)
				{
					const FRing& W = Ways[I];
					if (Same(W[0], Ring.Last())) { for (int32 K = 1; K < W.Num(); ++K) Ring.Add(W[K]); }
					else if (Same(W.Last(), Ring.Last())) { for (int32 K = W.Num() - 2; K >= 0; --K) Ring.Add(W[K]); }
					else if (Same(W.Last(), Ring[0])) { FRing N; for (int32 K = 0; K + 1 < W.Num(); ++K) N.Add(W[K]); N.Append(Ring); Ring = MoveTemp(N); }
					else if (Same(W[0], Ring[0])) { FRing N; for (int32 K = W.Num() - 1; K >= 1; --K) N.Add(W[K]); N.Append(Ring); Ring = MoveTemp(N); }
					else continue;
					Ways.RemoveAt(I);
					bChanged = true;
					break;
				}
			}
			Rings.Add(MoveTemp(Ring));
		}
		return Rings;
	}

	struct FLayerFile
	{
		FOut Buf;
		int64 N = 0;
		FLayerFile() { Buf.Raw("{\n \"version\": 0.6,\n \"generator\": \"HtsWorldGen BuildOsmLayers\",\n \"elements\": [\n"); }
		void Add(const uint8* P, int64 Len) { if (N++) Buf.Raw(",\n"); Buf.B.Append(P, Len); }
		void Add(const FOut& E) { Add(E.B.GetData(), E.B.Num()); }
		bool Save(const FString& File, FString& Err)
		{
			Buf.Raw("\n ]\n}\n");
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
			if (!FFileHelper::SaveArrayToFile(Buf.B, *File)) { Err = TEXT("cannot write ") + File; return false; }
			return true;
		}
	};

	void PutRing(FOut& O, int64 Id, const FTagList& Tags, const FRing& Ring)
	{
		O.Raw("{\"type\":\"way\",\"id\":"); O.Int(Id); O.Raw(",\"tags\":");
		PutTags(O, Tags);
		O.Raw(",\"geometry\":[");
		for (int32 I = 0; I < Ring.Num(); ++I)
		{
			if (I) O.Ch(',');
			O.Raw("{\"lat\":"); O.Coord(Ring[I].X); O.Raw(",\"lon\":"); O.Coord(Ring[I].Y); O.Raw("}");
		}
		O.Raw("]}");
	}

	bool AnyInBox(const FRing& Ring, const FHtsOsmLayerOptions& O)
	{
		for (const FVector2d& P : Ring) if (O.South <= P.X && P.X <= O.North && O.West <= P.Y && P.Y <= O.East) return true;
		return false;
	}

	// ======================================================================================================================================================= buildings.npz
	void AddNpy(TArray<uint8>& Out, const char* Descr, int64 Count, const uint8* Data, int64 Bytes)
	{
		FString Dict = FString::Printf(TEXT("{'descr': '%s', 'fortran_order': False, 'shape': (%lld,), }"), UTF8_TO_TCHAR(Descr), Count);
		while ((10 + Dict.Len() + 1) % 64 != 0) Dict.AppendChar(' ');
		Dict.AppendChar('\n');
		const uint8 Magic[8] = { 0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0 };
		Out.Append(Magic, 8);
		Out.Add(static_cast<uint8>(Dict.Len() & 255)); Out.Add(static_cast<uint8>(Dict.Len() >> 8));
		for (int32 I = 0; I < Dict.Len(); ++I) Out.Add(static_cast<uint8>(Dict[I]));
		Out.Append(Data, Bytes);
	}

	void Put16(TArray<uint8>& B, uint32 V) { B.Add(static_cast<uint8>(V & 255)); B.Add(static_cast<uint8>((V >> 8) & 255)); }
	void Put32(TArray<uint8>& B, uint32 V) { Put16(B, V & 0xffff); Put16(B, V >> 16); }

	/** A zip file of deflated members like numpy.savez_compressed writes (the deflate stream is taken out of the engine's gzip output, with its CRC). */
	bool WriteNpz(const FString& File, const TArray<TPair<FString, TArray<uint8>>>& Members, FString& Err)
	{
		TArray<uint8> Out, Central;
		for (const TPair<FString, TArray<uint8>>& M : Members)
		{
			const TArray<uint8>& Raw = M.Value;
			int32 GzSize = FCompression::CompressMemoryBound(NAME_Gzip, Raw.Num());
			TArray<uint8> Gz;
			Gz.SetNumUninitialized(GzSize);
			if (!FCompression::CompressMemory(NAME_Gzip, Gz.GetData(), GzSize, Raw.GetData(), Raw.Num()) || GzSize < 18) { Err = TEXT("cannot compress ") + M.Key; return false; }
			const uint32 Crc = static_cast<uint32>(Gz[GzSize - 8]) | (static_cast<uint32>(Gz[GzSize - 7]) << 8) | (static_cast<uint32>(Gz[GzSize - 6]) << 16) | (static_cast<uint32>(Gz[GzSize - 5]) << 24);
			const int32 Packed = GzSize - 18;                                              // the deflate stream between the 10 byte header and the 8 byte trailer
			const uint32 Offset = Out.Num();
			const FTCHARToUTF8 Name(*M.Key);
			Put32(Out, 0x04034b50u); Put16(Out, 20); Put16(Out, 0); Put16(Out, 8); Put16(Out, 0); Put16(Out, 0);
			Put32(Out, Crc); Put32(Out, Packed); Put32(Out, Raw.Num()); Put16(Out, Name.Length()); Put16(Out, 0);
			Out.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
			Out.Append(Gz.GetData() + 10, Packed);
			Put32(Central, 0x02014b50u); Put16(Central, 20); Put16(Central, 20); Put16(Central, 0); Put16(Central, 8); Put16(Central, 0); Put16(Central, 0);
			Put32(Central, Crc); Put32(Central, Packed); Put32(Central, Raw.Num()); Put16(Central, Name.Length()); Put16(Central, 0); Put16(Central, 0);
			Put16(Central, 0); Put16(Central, 0); Put32(Central, 0); Put32(Central, Offset);
			Central.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
		}
		const uint32 CdOffset = Out.Num();
		Out.Append(Central);
		Put32(Out, 0x06054b50u); Put16(Out, 0); Put16(Out, 0); Put16(Out, Members.Num()); Put16(Out, Members.Num()); Put32(Out, Central.Num()); Put32(Out, CdOffset); Put16(Out, 0);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveArrayToFile(Out, *File)) { Err = TEXT("cannot write ") + File; return false; }
		return true;
	}

	struct FBuilding { double Lat, Lon, Area; uint8 Kind; };
}

FString FHtsOsmLayerStats::ToString() const
{
	return FString::Printf(TEXT("%lld blobs (%lld unreadable); water: %lld ways + %lld lakes from relations; land cover: %lld ways + %lld rings from relations; %lld buildings; %lld places; %lld points of interest; %lld admin relations; %lld boundary ways, %lld nodes kept; %.1f s"),
		Blobs, BadBlobs, Water, WaterLakes, Land, LandRings, Buildings, Places, Pois, AdminRelations, BoundaryWays, NodesKept, Seconds);
}

bool FHtsOsmLayerExtractor::LoadRegion(const FString& RegionsFile, const FString& RegionId, const FString& PbfFolder, FHtsOsmLayerOptions& O, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document D;
	if (!HtsEnv::ParseFile(RegionsFile, Bytes, D, Err)) return false;
	if (!D.IsObject()) { Err = FString::Printf(TEXT("%s is not a regions file"), *RegionsFile); return false; }
	const auto Regions = D.FindMember("regions");
	if (Regions == D.MemberEnd() || !Regions->value.IsObject()) { Err = FString::Printf(TEXT("%s: no regions"), *RegionsFile); return false; }
	const FTCHARToUTF8 Id(*RegionId);
	const auto One = Regions->value.FindMember(Id.Get());
	if (One == Regions->value.MemberEnd() || !One->value.IsObject()) { Err = FString::Printf(TEXT("region '%s' not found in %s"), *RegionId, *RegionsFile); return false; }
	const rapidjson::Value& R = One->value;
	const auto Box = R.FindMember("download_bbox");
	if (Box == R.MemberEnd() || !Box->value.IsArray() || Box->value.Size() < 4) { Err = FString::Printf(TEXT("region '%s' has no download_bbox [south, west, north, east]"), *RegionId); return false; }
	for (int32 I = 0; I < 4; ++I) if (!Box->value[I].IsNumber()) { Err = FString::Printf(TEXT("region '%s': download_bbox must be four numbers"), *RegionId); return false; }
	O.South = Box->value[0].GetDouble(); O.West = Box->value[1].GetDouble(); O.North = Box->value[2].GetDouble(); O.East = Box->value[3].GetDouble();
	O.AdminNames.Reset();
	for (const char* Key : { "districts", "states" })
	{
		const auto L = R.FindMember(Key);
		if (L != R.MemberEnd() && L->value.IsArray()) for (const rapidjson::Value& N : L->value.GetArray()) if (N.IsString()) O.AdminNames.AddUnique(UTF8_TO_TCHAR(N.GetString()));
	}
	O.PbfFiles.Reset();
	const auto P = R.FindMember("pbf");
	if (P != R.MemberEnd() && P->value.IsArray()) { for (const rapidjson::Value& N : P->value.GetArray()) if (N.IsString()) O.PbfFiles.Add(PbfFolder / (FString(UTF8_TO_TCHAR(N.GetString())) + TEXT(".osm.pbf"))); }
	else { O.PbfFiles.Add(PbfFolder / TEXT("northern-zone.osm.pbf")); O.PbfFiles.Add(PbfFolder / TEXT("nepal.osm.pbf")); }
	return true;
}

bool FHtsOsmLayerExtractor::Run(const FHtsOsmLayerOptions& O, FHtsOsmLayerStats& Stats, FString& Err)
{
	Stats = FHtsOsmLayerStats();
	Err.Reset();                                                                                // (Pass() reports a failure by a non-empty Err)
	const int32 BatchBlobs = FMath::Max(1, O.BatchBlobs);
	const double T0 = FPlatformTime::Seconds();
	FLayerFile Water, Land, PlacesFile, PoisFile, AdminFile, Rail;
	TSet<int64> SeenWater, SeenLand, SeenBuilding, SeenRail;
	TSet<FString> SeenRelationRing;                                                         // ('water', -rid) and ('land', -rid, length, first point) as text keys
	TArray<FPlace> Places;
	TMap<int64, int32> PlaceIndex;
	TArray<FBuilding> Buildings;
	TArray<FRel> AdminOrder;                                                                // admin relations, merged across files, in the order of first appearance
	TMap<int64, int32> AdminIndex;
	TArray<TArray<TPair<int64, TArray<FVector2d>>>> AdminGeometry;                           // per admin relation: its members with geometry (ref, nodes)
	TArray<TArray<TPair<int64, FString>>> AdminMembers;

	auto Pass = [&](const FString& Path, bool bCountBad, auto&& Decode, auto&& Merge) -> bool
	{
		FFileReader Reader;
		if (!Reader.Open(Path, Err)) return false;
		TArray<FRawBlob> Batch;
		int32 Read = 0;
		while (Reader.NextBatch(O.MaxBlobs > 0 ? FMath::Min(BatchBlobs, O.MaxBlobs - Read) : BatchBlobs, Batch, Err))
		{
			Read += Batch.Num();
			TArray<uint8> Bad;
			Bad.Init(0, Batch.Num());
			ParallelFor(Batch.Num(), [&](int32 b)
			{
				FBlock Blk;
				if (!DecodeBlob(Batch[b], Blk)) { Bad[b] = 1; return; }
				Decode(b, Blk);
			});
			for (int32 b = 0; b < Batch.Num(); ++b) { if (Bad[b]) { if (bCountBad) ++Stats.BadBlobs; } else Merge(b); }
			if (O.MaxBlobs > 0 && Read >= O.MaxBlobs) break;
		}
		return Err.IsEmpty();
	};

	for (const FString& Path : O.PbfFiles)
	{
		UE_LOG(LogHtsWorldGen, Log, TEXT("osm layers: %s"), *Path);
		// ---- scan 1: the relations
		TArray<FRel> FileRels;
		TMap<int64, int32> RelIndex;
		{
			TArray<TArray<FRel>> Out;
			Out.SetNum(BatchBlobs);
			if (!Pass(Path, true, [&](int32 b, const FBlock& Blk) { Out[b].Reset(); ReadRelations(Blk, O.AdminNames, Out[b]); },
				[&](int32 b) { ++Stats.Blobs; for (FRel& R : Out[b]) { const int32 Key = static_cast<int32>(R.Kind); const int64 K2 = (R.Id << 2) | Key; if (const int32* At = RelIndex.Find(K2)) FileRels[*At] = MoveTemp(R); else { RelIndex.Add(K2, FileRels.Num()); FileRels.Add(MoveTemp(R)); } } })) return false;
		}
		// ---- scan 2: the nodes of the member ways
		TSet<int64> Want;
		for (const FRel& R : FileRels) for (const TPair<int64, FString>& M : R.Members) Want.Add(M.Key);
		TArray<int64> Extra;
		if (Want.Num() > 0)
		{
			TMap<int64, TArray<int64>> Refs;
			TArray<TArray<FWayRefs>> Out;
			Out.SetNum(BatchBlobs);
			if (!Pass(Path, false, [&](int32 b, const FBlock& Blk) { Out[b].Reset(); ReadMemberWays(Blk, Want, Out[b]); },
				[&](int32 b) { for (FWayRefs& R : Out[b]) Refs.Add(R.Id, MoveTemp(R.Refs)); })) return false;
			TSet<int64> Nodes;
			for (const TPair<int64, TArray<int64>>& R : Refs) for (int64 N : R.Value) Nodes.Add(N);
			Extra = Nodes.Array();
			Extra.Sort();
			Stats.BoundaryWays += Refs.Num();
		}
		// ---- scan 3: the nodes
		TArray<int64> NodeIds;
		TArray<double> NodeLat, NodeLon;
		{
			TArray<FNodeBlock> Out;
			Out.SetNum(BatchBlobs);
			if (!Pass(Path, false, [&](int32 b, const FBlock& Blk) { Out[b] = FNodeBlock(); ReadNodes(Blk, O, Extra, Out[b]); },
				[&](int32 b)
				{
					NodeIds.Append(Out[b].Id); NodeLat.Append(Out[b].Lat); NodeLon.Append(Out[b].Lon);
					for (FPlace& P : Out[b].Places) Places.Add(MoveTemp(P));
				})) return false;
			bool bSorted = true;
			for (int32 i = 1; i < NodeIds.Num() && bSorted; ++i) bSorted = NodeIds[i - 1] < NodeIds[i];
			if (!bSorted)                                                                  // sorted by id, the first of equal ids stays (a stable sort and a unique, as numpy)
			{
				TArray<int32> Order;
				Order.SetNumUninitialized(NodeIds.Num());
				for (int32 i = 0; i < Order.Num(); ++i) Order[i] = i;
				Order.Sort([&](int32 A, int32 B) { return NodeIds[A] != NodeIds[B] ? NodeIds[A] < NodeIds[B] : A < B; });
				TArray<int64> I2; TArray<double> La2, Lo2;
				for (int32 i = 0; i < Order.Num(); ++i)
				{
					if (i > 0 && NodeIds[Order[i]] == NodeIds[Order[i - 1]]) continue;
					I2.Add(NodeIds[Order[i]]); La2.Add(NodeLat[Order[i]]); Lo2.Add(NodeLon[Order[i]]);
				}
				NodeIds = MoveTemp(I2); NodeLat = MoveTemp(La2); NodeLon = MoveTemp(Lo2);
			}
			Stats.NodesKept += NodeIds.Num();
		}
		// ---- scan 4: the ways
		TMap<int64, TArray<FVector2d>> Boundary;
		{
			TArray<FWayBlock> Out;
			Out.SetNum(BatchBlobs);
			if (!Pass(Path, false, [&](int32 b, const FBlock& Blk) { Out[b] = FWayBlock(); ReadWays(Blk, Want, NodeIds, NodeLat, NodeLon, Out[b]); },
				[&](int32 b)
				{
					FWayBlock& WB = Out[b];
					for (TPair<int64, TArray<FVector2d>>& Bg : WB.Boundary) Boundary.Add(Bg.Key, MoveTemp(Bg.Value));
					for (const FWayRec& R : WB.Ways)
					{
						TSet<int64>& Seen = R.Kind == EKind::Water ? SeenWater : (R.Kind == EKind::Land ? SeenLand : (R.Kind == EKind::Rail ? SeenRail : SeenBuilding));
						if (Seen.Contains(R.Id)) continue;
						Seen.Add(R.Id);
						if (R.Kind == EKind::Building)
						{
							if (R.bBuildingData) Buildings.Add({ R.Lat, R.Lon, R.Area, R.BuildingKind });
							++Stats.Buildings;
							continue;
						}
						if (R.TextEnd <= R.TextStart) continue;                              // land that is not a closed ring
						(R.Kind == EKind::Water ? Water : (R.Kind == EKind::Rail ? Rail : Land)).Add(WB.Text.GetData() + R.TextStart, R.TextEnd - R.TextStart);
						if (R.Kind == EKind::Water) ++Stats.Water; else if (R.Kind == EKind::Rail) ++Stats.Rail; else ++Stats.Land;
					}
				})) return false;
		}
		// ---- the relations of this file
		for (const FRel& R : FileRels)
		{
			if (R.Kind == ERel::Admin)
			{
				TArray<TPair<int64, FString>> Members;
				TArray<TPair<int64, TArray<FVector2d>>> Geo;
				for (const TPair<int64, FString>& M : R.Members)
				{
					const TArray<FVector2d>* G = Boundary.Find(M.Key);
					if (G && G->Num() > 0) { Members.Add(M); Geo.Emplace(M.Key, *G); }
				}
				if (const int32* At = AdminIndex.Find(R.Id))
				{
					TSet<int64> Have;
					for (const TPair<int64, FString>& M : AdminMembers[*At]) Have.Add(M.Key);              // a relation in two files: the member ways of the earlier file stay
					for (int32 I = 0; I < Members.Num(); ++I) if (!Have.Contains(Members[I].Key)) { AdminMembers[*At].Add(Members[I]); AdminGeometry[*At].Add(Geo[I]); }
				}
				else
				{
					AdminIndex.Add(R.Id, AdminOrder.Num());
					AdminOrder.Add(R);
					AdminMembers.Add(Members);
					AdminGeometry.Add(Geo);
				}
			}
		}
		for (const FRel& R : FileRels)
		{
			if (R.Kind == ERel::Admin) continue;
			const bool bLake = R.Kind == ERel::Water;
			TArray<FRing> Outer;
			for (const TPair<int64, FString>& M : R.Members)
			{
				if (bLake && !(Eq(M.Value, TEXT("outer")) || M.Value.IsEmpty())) continue;
				const TArray<FVector2d>* G = Boundary.Find(M.Key);
				if (G && G->Num() > 0) Outer.Add(*G);
			}
			for (const FRing& Ring : Stitch(Outer))
			{
				if (Ring.Num() < 4 || !Same(Ring[0], Ring.Last())) continue;
				if (!AnyInBox(Ring, O)) continue;
				const FString Key = bLake ? FString::Printf(TEXT("w%lld"), -R.Id) : FString::Printf(TEXT("l%lld:%d:%.17g:%.17g"), -R.Id, Ring.Num(), Ring[0].X, Ring[0].Y);
				if (SeenRelationRing.Contains(Key)) continue;
				SeenRelationRing.Add(Key);
				FTagList Tt;
				static const TCHAR* const WaterKeep[] = { TEXT("name"), TEXT("name:en"), TEXT("name:hi"), TEXT("natural"), TEXT("water") };
				static const TCHAR* const LandKeep[] = { TEXT("name"), TEXT("name:en"), TEXT("landuse"), TEXT("natural"), TEXT("leisure"), TEXT("wood"), TEXT("leaf_type"), TEXT("leaf_cycle"), TEXT("crop") };
				for (const TPair<FString, FString>& P : R.Tags)
				{
					bool bKeep = false;
					if (bLake) { for (const TCHAR* K : WaterKeep) bKeep = bKeep || Eq(P.Key, K); }
					else { for (const TCHAR* K : LandKeep) bKeep = bKeep || Eq(P.Key, K); }
					if (bKeep) Tt.Add(P);
				}
				if (bLake && !Has(Tt, TEXT("water"))) Tt.Emplace(TEXT("water"), TEXT("reservoir"));
				FOut E;
				PutRing(E, -R.Id, Tt, Ring);
				(bLake ? Water : Land).Add(E);
				if (bLake) { ++Stats.WaterLakes; ++Stats.Water; } else { ++Stats.LandRings; ++Stats.Land; }
			}
		}
	}

	// ---- places and points of interest: one entry per node id, the last one wins, the first place in the order stays
	TArray<FPlace> Dedup;
	for (FPlace& P : Places)
	{
		if (const int32* At = PlaceIndex.Find(P.Id)) Dedup[*At] = MoveTemp(P);
		else { PlaceIndex.Add(P.Id, Dedup.Num()); Dedup.Add(MoveTemp(P)); }
	}
	for (const FPlace& P : Dedup)
	{
		FOut E;
		E.Raw("{\"type\":\"node\",\"id\":"); E.Int(P.Id); E.Raw(",\"lat\":"); E.Coord(P.Lat); E.Raw(",\"lon\":"); E.Coord(P.Lon); E.Raw(",\"tags\":");
		PutTags(E, P.Tags);
		E.Raw("}");
		const FString Place = Get(P.Tags, TEXT("place")), Natural = Get(P.Tags, TEXT("natural"));
		if (OneOf(Place, PlaceTypes) || OneOf(Natural, Peak) || Eq(Get(P.Tags, TEXT("mountain_pass")), TEXT("yes"))) { PlacesFile.Add(E); ++Stats.Places; }
		else { PoisFile.Add(E); ++Stats.Pois; }
	}
	for (int32 I = 0; I < AdminOrder.Num(); ++I)
	{
		FOut E;
		E.Raw("{\"type\":\"relation\",\"id\":"); E.Int(AdminOrder[I].Id); E.Raw(",\"tags\":");
		PutTags(E, AdminOrder[I].Tags);
		E.Raw(",\"members\":[");
		for (int32 M = 0; M < AdminMembers[I].Num(); ++M)
		{
			if (M) E.Ch(',');
			E.Raw("{\"type\":\"way\",\"ref\":"); E.Int(AdminMembers[I][M].Key); E.Raw(",\"role\":"); E.Str(AdminMembers[I][M].Value); E.Raw(",\"geometry\":[");
			const TArray<FVector2d>& G = AdminGeometry[I][M].Value;
			for (int32 K = 0; K < G.Num(); ++K) { if (K) E.Ch(','); E.Raw("{\"lat\":"); E.Coord(G[K].X); E.Raw(",\"lon\":"); E.Coord(G[K].Y); E.Raw("}"); }
			E.Raw("]}");
		}
		E.Raw("]}");
		AdminFile.Add(E);
		++Stats.AdminRelations;
	}
	if (!Water.Save(O.OutFolder / TEXT("water.json"), Err) || !Land.Save(O.OutFolder / TEXT("landcover.json"), Err) || !PlacesFile.Save(O.OutFolder / TEXT("places.json"), Err)
		|| !PoisFile.Save(O.OutFolder / TEXT("pois.json"), Err) || !AdminFile.Save(O.OutFolder / TEXT("admin.json"), Err) || !Rail.Save(O.OutFolder / TEXT("rail.json"), Err)) return false;
	if (Buildings.Num() == 0) IFileManager::Get().Delete(*(O.OutFolder / TEXT("buildings.npz")), false, true, true);          // a file of an earlier run would stay next to the fresh layers
	else
	{
		TArray<double> Lat, Lon;
		TArray<float> Area;
		TArray<uint8> Kind;
		for (const FBuilding& B : Buildings) { Lat.Add(B.Lat); Lon.Add(B.Lon); Area.Add(static_cast<float>(B.Area)); Kind.Add(B.Kind); }
		TArray<TPair<FString, TArray<uint8>>> Members;
		const int64 N = Buildings.Num();
		TArray<uint8> A, B2, C, D;
		AddNpy(A, "<f8", N, reinterpret_cast<const uint8*>(Lat.GetData()), N * 8);
		AddNpy(B2, "<f8", N, reinterpret_cast<const uint8*>(Lon.GetData()), N * 8);
		AddNpy(C, "<f4", N, reinterpret_cast<const uint8*>(Area.GetData()), N * 4);
		AddNpy(D, "|u1", N, Kind.GetData(), N);
		Members.Emplace(TEXT("lat.npy"), MoveTemp(A)); Members.Emplace(TEXT("lon.npy"), MoveTemp(B2)); Members.Emplace(TEXT("area.npy"), MoveTemp(C)); Members.Emplace(TEXT("kind.npy"), MoveTemp(D));
		if (!WriteNpz(O.OutFolder / TEXT("buildings.npz"), Members, Err)) return false;
	}
	Stats.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("osm layers: %s"), *Stats.ToString());
	return true;
}
