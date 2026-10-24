#include "HtsBuildingInputFiles.h"

#include "HtsEnvJson.h"
#include "HtsJsonText.h"
#include "HAL/FileManager.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <charconv>
#include <cmath>

// the distances are compared the way numpy does: every float operation rounds as written
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

namespace
{
	using HtsRoadBuildIoImpl::Put;

	uint16 U16(const TArray<uint8>& B, int64 At) { return static_cast<uint16>(B[At] | (B[At + 1] << 8)); }
	uint32 U32(const TArray<uint8>& B, int64 At) { return static_cast<uint32>(B[At]) | (static_cast<uint32>(B[At + 1]) << 8) | (static_cast<uint32>(B[At + 2]) << 16) | (static_cast<uint32>(B[At + 3]) << 24); }

	/** The text Python prints for a float (repr: the shortest digits that read back the same; fixed notation from 1e-4 up to 1e16, exponent form outside). */
	void PutPyFloat(TArray<char>& B, double V)
	{
		if (std::isnan(V)) { Put(B, "NaN"); return; }                                    // what json.dump writes
		if (std::isinf(V)) { Put(B, V > 0 ? "Infinity" : "-Infinity"); return; }
		char Buf[64];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), V, std::chars_format::scientific);
		const FString S(static_cast<int32>(R.ptr - Buf), Buf);                           // [-]d[.ddd]e[+-]XX
		int32 At = 0;
		const bool bNeg = S.StartsWith(TEXT("-"));
		if (bNeg) At = 1;
		const int32 EAt = S.Find(TEXT("e"));
		const int32 Exp = FCString::Atoi(*S.Mid(EAt + 1));
		FString Digits;
		for (int32 I = At; I < EAt; ++I) if (S[I] != TEXT('.')) Digits.AppendChar(S[I]);
		FString Out = bNeg ? TEXT("-") : TEXT("");
		const int32 Decpt = Exp + 1;
		if (Digits == TEXT("0")) Out += TEXT("0.0");
		else if (Decpt > -4 && Decpt <= 16)
		{
			if (Decpt <= 0) Out += TEXT("0.") + FString::ChrN(-Decpt, TEXT('0')) + Digits;
			else if (Decpt >= Digits.Len()) Out += Digits + FString::ChrN(Decpt - Digits.Len(), TEXT('0')) + TEXT(".0");
			else Out += Digits.Left(Decpt) + TEXT(".") + Digits.Mid(Decpt);
		}
		else
		{
			Out += Digits.Left(1);
			if (Digits.Len() > 1) Out += TEXT(".") + Digits.Mid(1);
			Out += FString::Printf(TEXT("e%c%02d"), Exp < 0 ? TEXT('-') : TEXT('+'), FMath::Abs(Exp));
		}
		Put(B, TCHAR_TO_UTF8(*Out));
	}

	/** A JSON string the way json.dump writes it with ensure_ascii: everything outside space .. tilde as \uXXXX (UTF-16 code units, so letters beyond the BMP become surrogate pairs like Python's). */
	void PutPyString(TArray<char>& B, const FString& S)
	{
		Put(B, "\"");
		for (const TCHAR C : S)
		{
			switch (C)
			{
			case TEXT('"'): Put(B, "\\\""); break;
			case TEXT('\\'): Put(B, "\\\\"); break;
			case TEXT('\n'): Put(B, "\\n"); break;
			case TEXT('\r'): Put(B, "\\r"); break;
			case TEXT('\t'): Put(B, "\\t"); break;
			case 8: Put(B, "\\b"); break;
			case 12: Put(B, "\\f"); break;
			default:
				if (C < 0x20 || C > 0x7e) Put(B, TCHAR_TO_UTF8(*FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(C))));
				else { const char One[2] = { static_cast<char>(C), 0 }; Put(B, One); }
			}
		}
		Put(B, "\"");
	}

	const rapidjson::Value* Member(const rapidjson::Value& V, const char* Key)
	{
		if (!V.IsObject()) return nullptr;
		const auto It = V.FindMember(Key);
		return It == V.MemberEnd() ? nullptr : &It->value;
	}

	bool NumberOf(const rapidjson::Value* V, double& Out)
	{
		if (!V || !V->IsNumber()) return false;
		Out = V->GetDouble();
		return true;
	}

	/** Points on a grid of 500 m cells: how many lie within a radius of a position (the cells that the circle touches are searched, the distance is exact). */
	class FGridCounter
	{
	public:
		FGridCounter(const TArray<double>& InX, const TArray<double>& InY, double InCell = 500.0) : X(InX), Y(InY), Cell(InCell)
		{
			TArray<TPair<int64, int32>> Keys;
			for (int32 I = 0; I < X.Num(); ++I) if (std::isfinite(X[I]) && std::isfinite(Y[I])) Keys.Emplace(KeyOf(std::floor(X[I] / Cell), std::floor(Y[I] / Cell)), I);
			Keys.StableSort([](const TPair<int64, int32>& A, const TPair<int64, int32>& B) { return A.Key < B.Key; });
			Order.Reserve(Keys.Num());
			for (int32 I = 0; I < Keys.Num(); ++I)
			{
				Order.Add(Keys[I].Value);
				if (I == 0 || Keys[I].Key != Keys[I - 1].Key) Slices.Add(Keys[I].Key, FIntPoint(I, I + 1));
				else Slices[Keys[I].Key].Y = I + 1;
			}
		}

		int32 Count(double Cx, double Cy, double R) const
		{
			int32 N = 0;
			const int64 X0 = static_cast<int64>(std::floor((Cx - R) / Cell)), X1 = static_cast<int64>(std::floor((Cx + R) / Cell));
			const int64 Y0 = static_cast<int64>(std::floor((Cy - R) / Cell)), Y1 = static_cast<int64>(std::floor((Cy + R) / Cell));
			if (X1 - X0 > 4000 || Y1 - Y0 > 4000) return 0;                              // a radius of thousands of cells is not a place
			for (int64 Gx = X0; Gx <= X1; ++Gx)
				for (int64 Gy = Y0; Gy <= Y1; ++Gy)
				{
					const FIntPoint* S = Slices.Find((Gx + 100000) * 200003 + (Gy + 100000));
					if (!S) continue;
					for (int32 K = S->X; K < S->Y; ++K)
					{
						const int32 I = Order[K];
						if ((X[I] - Cx) * (X[I] - Cx) + (Y[I] - Cy) * (Y[I] - Cy) <= R * R) ++N;
					}
				}
			return N;
		}

	private:
		const TArray<double>& X;
		const TArray<double>& Y;
		double Cell;
		TArray<int32> Order;
		TMap<int64, FIntPoint> Slices;

		static int64 KeyOf(double Fx, double Fy) { return (static_cast<int64>(Fx) + 100000) * 200003 + (static_cast<int64>(Fy) + 100000); }
	};

	double RealRadius(const FString& Type)
	{
		if (Type == TEXT("city")) return 3000.0;
		if (Type == TEXT("town")) return 1500.0;
		if (Type == TEXT("suburb")) return 800.0;
		if (Type == TEXT("village")) return 500.0;
		if (Type == TEXT("hamlet")) return 250.0;
		if (Type == TEXT("isolated_dwelling")) return 120.0;
		if (Type == TEXT("locality")) return 300.0;
		return 0.0;                                                                        // not a type of the buildings stage
	}

	bool IsCommercial(const FString& K)
	{
		static const TCHAR* Kinds[] = { TEXT("marketplace"), TEXT("restaurant"), TEXT("bank"), TEXT("hotel"), TEXT("fuel"), TEXT("cafe"), TEXT("bus_station"), TEXT("post_office"), TEXT("guest_house") };
		for (const TCHAR* S : Kinds) if (K == S) return true;
		return false;
	}

	FString TagOf(const rapidjson::Value& Tags, const char* Key)
	{
		const rapidjson::Value* V = Member(Tags, Key);
		return V && V->IsString() ? FString(UTF8_TO_TCHAR(V->GetString())) : FString();
	}
}

bool FHtsBuildingInputFiles::ReadNpzDoubles(const FString& File, const FString& MemberName, TArray<double>& Out, FString& Err)
{
	Out.Reset();
	TArray<uint8> Z;
	if (!FFileHelper::LoadFileToArray(Z, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	const FString Want = MemberName + TEXT(".npy");
	// the end of the central directory: the last 22 bytes, or further back behind a comment
	int64 End = -1;
	for (int64 I = static_cast<int64>(Z.Num()) - 22; I >= 0 && I >= static_cast<int64>(Z.Num()) - 22 - 65535; --I)
		if (Z[I] == 0x50 && Z[I + 1] == 0x4b && Z[I + 2] == 5 && Z[I + 3] == 6) { End = I; break; }
	if (End < 0) { Err = FString::Printf(TEXT("%s is not a zip file (an .npz)"), *File); return false; }
	const uint32 Entries = U16(Z, End + 10), CdOffset = U32(Z, End + 16);
	if (Entries == 0xFFFF || CdOffset == 0xFFFFFFFFu) { Err = FString::Printf(TEXT("%s is a zip64 file: not supported"), *File); return false; }
	int64 At = CdOffset;
	for (uint32 E = 0; E < Entries; ++E)
	{
		if (At + 46 > Z.Num() || U32(Z, At) != 0x02014b50u) { Err = FString::Printf(TEXT("%s: the zip directory is damaged"), *File); return false; }
		const uint16 Method = U16(Z, At + 10), NameLen = U16(Z, At + 28), ExtraLen = U16(Z, At + 30), CommentLen = U16(Z, At + 32);
		const uint32 Crc = U32(Z, At + 16), PackedSize = U32(Z, At + 20), Size = U32(Z, At + 24), Local = U32(Z, At + 42);
		if (At + 46 + NameLen > Z.Num()) { Err = FString::Printf(TEXT("%s: the zip directory is damaged"), *File); return false; }
		const FString Name = FString(NameLen, reinterpret_cast<const ANSICHAR*>(Z.GetData() + At + 46));
		At += 46 + NameLen + ExtraLen + CommentLen;
		if (Name != Want) continue;
		if (static_cast<int64>(Local) + 30 > Z.Num() || U32(Z, Local) != 0x04034b50u) { Err = FString::Printf(TEXT("%s: the local header of %s is damaged"), *File, *Name); return false; }
		const int64 Data = static_cast<int64>(Local) + 30 + U16(Z, Local + 26) + U16(Z, Local + 28);
		if (Data + PackedSize > Z.Num() || PackedSize == 0xFFFFFFFFu || Size == 0xFFFFFFFFu) { Err = FString::Printf(TEXT("%s: %s is cut off or too large"), *File, *Name); return false; }
		if (Size > 1500000000u) { Err = FString::Printf(TEXT("%s: %s is larger than 1.5 GB"), *File, *Name); return false; }
		TArray<uint8> Npy;
		Npy.SetNumUninitialized(Size);
		if (Method == 0)
		{
			if (PackedSize != Size) { Err = FString::Printf(TEXT("%s: %s is stored with two different sizes"), *File, *Name); return false; }
			FMemory::Memcpy(Npy.GetData(), Z.GetData() + Data, Size);
		}
		else if (Method == 8)
		{
			// the deflate stream of the zip as a gzip file (header, the stream, CRC and size from the directory): the engine inflates that and checks the CRC
			TArray<uint8> Gz;
			Gz.Reserve(PackedSize + 18);
			const uint8 Head[10] = { 0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff };
			Gz.Append(Head, 10);
			Gz.Append(Z.GetData() + Data, PackedSize);
			for (int32 I = 0; I < 4; ++I) Gz.Add(static_cast<uint8>((Crc >> (8 * I)) & 255));
			for (int32 I = 0; I < 4; ++I) Gz.Add(static_cast<uint8>((Size >> (8 * I)) & 255));
			if (!FCompression::UncompressMemory(NAME_Gzip, Npy.GetData(), static_cast<int32>(Size), Gz.GetData(), Gz.Num())) { Err = FString::Printf(TEXT("%s: %s cannot be inflated (damaged)"), *File, *Name); return false; }
		}
		else { Err = FString::Printf(TEXT("%s: %s uses zip method %d (only stored and deflated are read)"), *File, *Name, Method); return false; }
		static const uint8 Magic[6] = { 0x93, 'N', 'U', 'M', 'P', 'Y' };
		if (Npy.Num() < 12 || FMemory::Memcmp(Npy.GetData(), Magic, 6) != 0) { Err = FString::Printf(TEXT("%s: %s is not a .npy array"), *File, *Name); return false; }
		const int64 HeadStart = Npy[6] == 1 ? 10 : 12;
		const int64 HeadLen = Npy[6] == 1 ? U16(Npy, 8) : static_cast<int64>(U32(Npy, 8));
		if (Npy[6] > 3 || HeadStart + HeadLen > Npy.Num()) { Err = FString::Printf(TEXT("%s: %s has a bad header"), *File, *Name); return false; }
		const FString Header(static_cast<int32>(HeadLen), reinterpret_cast<const ANSICHAR*>(Npy.GetData() + HeadStart));
		if (!Header.Contains(TEXT("'<f8'")) || !Header.Contains(TEXT("'fortran_order': False"))) { Err = FString::Printf(TEXT("%s: %s must be a float64 array in C order; header is %s"), *File, *Name, *Header); return false; }
		const int32 ShapeAt = Header.Find(TEXT("'shape': ("));
		const int64 Count = ShapeAt < 0 ? -1 : FCString::Atoi64(*Header.Mid(ShapeAt + 10));
		if (Count < 0 || !Header.Mid(ShapeAt + 10).Contains(TEXT(",)"))) { Err = FString::Printf(TEXT("%s: %s must be a one dimensional array; header is %s"), *File, *Name, *Header); return false; }
		if (static_cast<int64>(Npy.Num()) - HeadStart - HeadLen != Count * 8) { Err = FString::Printf(TEXT("%s: %s holds %lld bytes of data, %lld values need %lld"), *File, *Name, static_cast<int64>(Npy.Num()) - HeadStart - HeadLen, Count, Count * 8); return false; }
		Out.SetNumUninitialized(Count);
		FMemory::Memcpy(Out.GetData(), Npy.GetData() + HeadStart + HeadLen, Count * 8);
		return true;
	}
	Err = FString::Printf(TEXT("%s has no array named %s"), *File, *MemberName);
	return false;
}

bool FHtsBuildingInputFiles::Build(const FString& PlacesFile, const FString& BuildingsNpz, const FString& PoisFile, const FString& KitsTemplate, const FHtsGeoRef& Geo, const FString& OutFolder, FString& Report, FString& Err)
{
	using namespace HtsEnv;
	const double T0 = FPlatformTime::Seconds();
	TArray<uint8> PlacesBytes, PoisBytes;
	rapidjson::Document Places, Pois;
	if (!ParseFile(PlacesFile, PlacesBytes, Places, Err) || !ParseFile(PoisFile, PoisBytes, Pois, Err)) return false;
	const rapidjson::Value* PlaceList = Member(Places, "places");
	const rapidjson::Value* Elements = Member(Pois, "elements");
	if (!PlaceList || !PlaceList->IsArray()) { Err = FString::Printf(TEXT("%s has no list \"places\""), *PlacesFile); return false; }
	if (!Elements || !Elements->IsArray()) { Err = FString::Printf(TEXT("%s has no list \"elements\""), *PoisFile); return false; }
	int32 Kits = 0;
	TArray<uint8> KitBytes;                                                              // the kit table is checked with the other inputs, before anything is written
	if (!KitsTemplate.IsEmpty())
	{
		if (!FFileHelper::LoadFileToArray(KitBytes, *KitsTemplate)) { Err = FString::Printf(TEXT("cannot read the kit table %s"), *KitsTemplate); return false; }
		TArray<uint8> Copy = KitBytes;
		Copy.Add(0);
		rapidjson::Document K;
		K.ParseInsitu(reinterpret_cast<char*>(Copy.GetData()));
		const rapidjson::Value* List = K.HasParseError() ? nullptr : Member(K, "kits");
		if (!List || !List->IsArray()) { Err = FString::Printf(TEXT("%s is not a kit table (a JSON object with \"kits\")"), *KitsTemplate); return false; }
		Kits = static_cast<int32>(List->Size());
	}
	TArray<double> Lat, Lon;
	if (!ReadNpzDoubles(BuildingsNpz, TEXT("lat"), Lat, Err) || !ReadNpzDoubles(BuildingsNpz, TEXT("lon"), Lon, Err)) return false;
	if (Lat.Num() != Lon.Num()) { Err = FString::Printf(TEXT("%s: lat has %d values, lon %d"), *BuildingsNpz, Lat.Num(), Lon.Num()); return false; }
	TArray<double> Bx, By;
	Bx.SetNumUninitialized(Lat.Num()); By.SetNumUninitialized(Lat.Num());
	for (int32 I = 0; I < Lat.Num(); ++I) { const FVector2d R = Geo.LatLonToReal(Lat[I], Lon[I]); Bx[I] = R.X; By[I] = R.Y; }
	const FGridCounter Buildings(Bx, By);
	TArray<double> Cx, Cy;                                                               // shops, banks, hotels ...: the commercial points
	TArray<TPair<FString, FVector2d>> Markets;                                            // marketplaces and bus stations: kind and position in real metres
	TArray<FString> MarketNames;
	for (const rapidjson::Value& E : Elements->GetArray())
	{
		double La = 0.0, Lo = 0.0;
		const rapidjson::Value* Tags = Member(E, "tags");
		if (!Tags || !NumberOf(Member(E, "lat"), La) || !NumberOf(Member(E, "lon"), Lo)) continue;
		FString Kind = TagOf(*Tags, "amenity");
		const FString Any = !Kind.IsEmpty() ? Kind : (!TagOf(*Tags, "tourism").IsEmpty() ? TagOf(*Tags, "tourism") : TagOf(*Tags, "shop"));
		const FVector2d R = Geo.LatLonToReal(La, Lo);
		if (IsCommercial(Any)) { Cx.Add(R.X); Cy.Add(R.Y); }
		if (Kind == TEXT("marketplace") || Kind == TEXT("bus_station")) { Markets.Emplace(Kind, R); MarketNames.Add(TagOf(*Tags, "name")); }
	}
	const FGridCounter Commerce(Cx, Cy);

	TArray<char> J;
	Put(J, "{\"places\":[");
	int32 Written = 0, WithBuildings = 0, WithShops = 0, Index = 0;
	TMap<FString, int32> PerType;
	TArray<TTuple<int32, FString, FString, int32>> Top;                                   // bld, name, type, com
	for (const rapidjson::Value& P : PlaceList->GetArray())
	{
		++Index;
		const rapidjson::Value* TypeV = Member(P, "type");
		if (!TypeV || !TypeV->IsString()) { Err = FString::Printf(TEXT("%s: place %d has no type"), *PlacesFile, Index); return false; }
		const FString Type = UTF8_TO_TCHAR(TypeV->GetString());
		const double Radius = RealRadius(Type);
		if (Radius == 0.0) continue;                                                       // streams, peaks and the like are not places of the buildings stage
		double La, Lo, X, Y, Z;
		if (!NumberOf(Member(P, "lat"), La) || !NumberOf(Member(P, "lon"), Lo) || !NumberOf(Member(P, "x"), X) || !NumberOf(Member(P, "y"), Y) || !NumberOf(Member(P, "z"), Z))
		{ Err = FString::Printf(TEXT("%s: place %d needs the numbers lat, lon, x, y, z"), *PlacesFile, Index); return false; }
		const rapidjson::Value* IdV = Member(P, "id");
		FString Id;
		if (IdV && IdV->IsString()) Id = UTF8_TO_TCHAR(IdV->GetString());
		else if (IdV && IdV->IsInt64()) Id = FString::Printf(TEXT("%lld"), IdV->GetInt64());
		else { Err = FString::Printf(TEXT("%s: place %d has no id"), *PlacesFile, Index); return false; }
		const rapidjson::Value* NameV = Member(P, "name");
		if (NameV && !NameV->IsString()) { Err = FString::Printf(TEXT("%s: the name of place %d is not a text"), *PlacesFile, Index); return false; }
		const FString Name = NameV ? FString(UTF8_TO_TCHAR(NameV->GetString())) : FString();
		double Importance = 4.0, Pop = 0.0;
		const rapidjson::Value* ImpV = Member(P, "importance");
		if (ImpV && !NumberOf(ImpV, Importance)) { Err = FString::Printf(TEXT("%s: the importance of place %d is not a number"), *PlacesFile, Index); return false; }
		const rapidjson::Value* PopV = Member(P, "population");
		if (PopV && !PopV->IsNull() && !NumberOf(PopV, Pop)) { Err = FString::Printf(TEXT("%s: the population of place %d is not a number"), *PlacesFile, Index); return false; }
		const FVector2d R = Geo.LatLonToReal(La, Lo);
		const int32 Bld = Buildings.Count(R.X, R.Y, Radius), Com = Commerce.Count(R.X, R.Y, Radius);
		if (Written++) Put(J, ",");
		Put(J, "{\"id\":"); PutPyString(J, Id);
		Put(J, ",\"name\":"); PutPyString(J, Name);
		Put(J, ",\"type\":"); PutPyString(J, Type);
		Put(J, ",\"importance\":"); if (ImpV && ImpV->IsInt64()) HtsRoadBuildIoImpl::PutInt(J, ImpV->GetInt64()); else if (ImpV) PutPyFloat(J, Importance); else Put(J, "4");
		Put(J, ",\"x\":"); if (Member(P, "x")->IsInt64()) HtsRoadBuildIoImpl::PutInt(J, Member(P, "x")->GetInt64()); else PutPyFloat(J, X);
		Put(J, ",\"y\":"); if (Member(P, "y")->IsInt64()) HtsRoadBuildIoImpl::PutInt(J, Member(P, "y")->GetInt64()); else PutPyFloat(J, Y);
		Put(J, ",\"z\":"); if (Member(P, "z")->IsInt64()) HtsRoadBuildIoImpl::PutInt(J, Member(P, "z")->GetInt64()); else PutPyFloat(J, Z);
		Put(J, ",\"population\":"); HtsRoadBuildIoImpl::PutInt(J, static_cast<int64>(Pop));          // int(): toward zero
		Put(J, ",\"bld\":"); HtsRoadBuildIoImpl::PutInt(J, Bld);
		Put(J, ",\"com\":"); HtsRoadBuildIoImpl::PutInt(J, Com);
		Put(J, "}");
		++PerType.FindOrAdd(Type);
		if (Bld > 0) ++WithBuildings;
		if (Com > 0) ++WithShops;
		Top.Emplace(Bld, Name, Type, Com);
	}
	Put(J, "],\"note\":\"kumaon_places.json with bld (OpenStreetMap buildings) and com (shops, banks, hotels ... ) counted within a real radius by place type, -Task=BuildBuildingInputs (HtsBuildingInputFiles.cpp)\"}");
	if (!WriteBytes(OutFolder / TEXT("building_places.json"), J, Err)) return false;

	TArray<char> M;
	Put(M, "{\"pois\":[");
	for (int32 I = 0; I < Markets.Num(); ++I)
	{
		if (I) Put(M, ",");
		Put(M, "{\"kind\":"); PutPyString(M, Markets[I].Key);
		Put(M, ",\"name\":"); PutPyString(M, MarketNames[I]);
		Put(M, ",\"x\":"); HtsRoadBuildIoImpl::PutDouble(M, Markets[I].Value.X, 2);
		Put(M, ",\"y\":"); HtsRoadBuildIoImpl::PutDouble(M, Markets[I].Value.Y, 2);
		Put(M, "}");
	}
	Put(M, "]}");
	if (!WriteBytes(OutFolder / TEXT("building_pois.json"), M, Err)) return false;

	if (!KitsTemplate.IsEmpty() && !FFileHelper::SaveArrayToFile(KitBytes, *(OutFolder / TEXT("building_kits.json")))) { Err = TEXT("cannot write ") + OutFolder / TEXT("building_kits.json"); return false; }

	Top.Sort([](const TTuple<int32, FString, FString, int32>& A, const TTuple<int32, FString, FString, int32>& B) { return A.Get<0>() > B.Get<0>(); });
	FString Counts, Best;
	TArray<FString> Types;
	PerType.GetKeys(Types);
	Types.Sort();
	for (const FString& T : Types) Counts += FString::Printf(TEXT("%s%s %d"), Counts.IsEmpty() ? TEXT("") : TEXT(", "), *T, PerType[T]);
	for (int32 I = 0; I < FMath::Min(5, Top.Num()); ++I) Best += FString::Printf(TEXT("%s%s (%s) %d buildings, %d shops"), I ? TEXT("; ") : TEXT(""), *Top[I].Get<1>(), *Top[I].Get<2>(), Top[I].Get<0>(), Top[I].Get<3>());
	Report = FString::Printf(TEXT("%d places (%s); %d marketplaces / bus stations; %d kits copied; %d mapped buildings, %d commercial points\nmost mapped buildings: %s\nplaces with mapped buildings: %d, with commercial points: %d (%.1f s)"),
		Written, *Counts, Markets.Num(), Kits, Lat.Num(), Cx.Num(), *Best, WithBuildings, WithShops, FPlatformTime::Seconds() - T0);
	return true;
}
