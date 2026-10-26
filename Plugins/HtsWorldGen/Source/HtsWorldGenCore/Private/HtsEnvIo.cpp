#include "HtsEnvGen.h"

#include "HtsCarver.h"
#include "HtsEnvJson.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

using namespace HtsEnv;

/** Reading the inputs of the environment generators: the r16 height files, the layer files of Data/Generated/<region>, the villages. */
namespace
{
	bool LoadR16(const FString& File, int32 Verts, TArray<uint16>& Out, FString& Err)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		const int64 Expected = static_cast<int64>(Verts) * Verts * 2;
		if (Bytes.Num() != Expected) { Err = FString::Printf(TEXT("%s has %d bytes, expected %lld (%d x %d x 2)"), *File, Bytes.Num(), Expected, Verts, Verts); return false; }
		Out.SetNumUninitialized(static_cast<int64>(Verts) * Verts);
		FMemory::Memcpy(Out.GetData(), Bytes.GetData(), Expected);                    // x86: little endian, as written by the plugin and Tools/kumaon/build_heightmap.py
		return true;
	}

	const rapidjson::Value* Member(const rapidjson::Value& V, const char* Key)
	{
		if (!V.IsObject()) return nullptr;
		const auto It = V.FindMember(Key);
		return It == V.MemberEnd() ? nullptr : &It->value;
	}

	double Num(const rapidjson::Value& V, const char* Key, double Default = 0.0)
	{
		const rapidjson::Value* M = Member(V, Key);
		return M && M->IsNumber() ? M->GetDouble() : Default;
	}

	/** An array of at least N numbers (a point of a river or a lake): the readers skip anything else instead of tripping the asserts of RapidJSON. */
	bool IsNums(const rapidjson::Value& Q, rapidjson::SizeType N)
	{
		if (!Q.IsArray() || Q.Size() < N) return false;
		for (rapidjson::SizeType I = 0; I < N; ++I) if (!Q[I].IsNumber()) return false;
		return true;
	}
}

bool FHtsEnvTerrain::Load(const FString& CarvedR16, const FString& BaseFile, FString& OutError)
{
	Carved.Reset(); Base.Reset();
	if (!LoadR16(CarvedR16, Geo.LandscapeVerts, Carved, OutError)) return false;
	if (BaseFile.IsEmpty()) return true;
	if (BaseFile.EndsWith(TEXT(".npy"), ESearchCase::IgnoreCase)) return FHtsCarver::LoadNpyFloat32(BaseFile, Geo.LandscapeVerts, Base, OutError);
	TArray<uint16> Raw;
	if (!LoadR16(BaseFile, Geo.LandscapeVerts, Raw, OutError)) return false;
	Base.SetNumUninitialized(Raw.Num());
	for (int32 I = 0; I < Raw.Num(); ++I) Base[I] = static_cast<float>(Z(Raw[I]));
	return true;
}

bool FHtsEnvLayers::LoadNpyU8(const FString& File, int32 Res, TArray<uint8>& Out, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	static const uint8 Magic[6] = { 0x93, 'N', 'U', 'M', 'P', 'Y' };
	if (Bytes.Num() < 12 || FMemory::Memcmp(Bytes.GetData(), Magic, 6) != 0) { OutError = FString::Printf(TEXT("%s is not a .npy file"), *File); return false; }
	const int32 Major = Bytes[6];
	const int64 HeaderStart = Major == 1 ? 10 : 12;
	const int64 HeaderLen = Major == 1 ? (Bytes[8] | (Bytes[9] << 8)) : (Bytes[8] | (Bytes[9] << 8) | (Bytes[10] << 16) | (static_cast<int64>(Bytes[11]) << 24));
	if (HeaderStart + HeaderLen > Bytes.Num()) { OutError = FString::Printf(TEXT("%s: bad .npy header"), *File); return false; }
	const FString Header(static_cast<int32>(HeaderLen), reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + HeaderStart));
	const FString Shape = FString::Printf(TEXT("(%d, %d)"), Res, Res);
	if (!(Header.Contains(TEXT("'|u1'")) || Header.Contains(TEXT("'<u1'"))) || !Header.Contains(TEXT("'fortran_order': False")) || !Header.Contains(Shape))
	{
		OutError = FString::Printf(TEXT("%s: expected uint8, C order, shape %s; header is %s"), *File, *Shape, *Header);          // the land cover of another size must not be read as if it fitted
		return false;
	}
	const int64 DataStart = HeaderStart + HeaderLen, Count = static_cast<int64>(Res) * Res;
	if (static_cast<int64>(Bytes.Num()) - DataStart != Count) { OutError = FString::Printf(TEXT("%s: data is %lld bytes, expected %lld"), *File, static_cast<int64>(Bytes.Num()) - DataStart, Count); return false; }
	Out.SetNumUninitialized(Count);
	FMemory::Memcpy(Out.GetData(), Bytes.GetData() + DataStart, Count);
	return true;
}

bool FHtsEnvLayers::LoadAll(const FString& RoadsFile, const FString& Gen, const FString& VillagesFile, FString& OutError)
{
	if (!Roads.LoadJson(RoadsFile, OutError)) return false;
	Places.Reset(); LandCover.Reset(); Rivers.Reset(); Lakes.Reset(); bHasLakes = false; Houses.Reset(); Landmarks.Reset();          // a second call replaces, it does not append
	TArray<uint8> Bytes;
	const FString PlacesFile = Gen / TEXT("kumaon_places.json");
	if (FPaths::FileExists(PlacesFile))
	{
		rapidjson::Document D;
		if (!ParseFile(PlacesFile, Bytes, D, OutError)) return false;
		if (const rapidjson::Value* P = Member(D, "places"); P && P->IsArray())
		{
			for (const rapidjson::Value& E : P->GetArray())
			{
				FHtsEnvPlace Pl;
				Pl.X = Num(E, "x"); Pl.Y = Num(E, "y"); Pl.Importance = static_cast<int32>(Num(E, "importance", 3.0));
				const rapidjson::Value* Hq = Member(E, "hq");
				Pl.bHq = Hq && Hq->IsBool() && Hq->GetBool();
				Places.Add(Pl);
			}
		}
	}
	const FString LandCoverFile = Gen / TEXT("kumaon_landcover.npy");
	if (FPaths::FileExists(LandCoverFile) && !LoadNpyU8(LandCoverFile, Res, LandCover, OutError)) return false;
	const FString RiversFile = Gen / TEXT("kumaon_rivers.json");
	if (FPaths::FileExists(RiversFile))
	{
		rapidjson::Document D;
		if (!ParseFile(RiversFile, Bytes, D, OutError)) return false;
		if (const rapidjson::Value* R = Member(D, "rivers"); R && R->IsArray())
		{
			for (const rapidjson::Value& E : R->GetArray())
			{
				const rapidjson::Value* Pts = Member(E, "pts");
				if (!Pts || !Pts->IsArray()) continue;
				TArray<FVector4d>& Line = Rivers.AddDefaulted_GetRef();
				for (const rapidjson::Value& Q : Pts->GetArray()) if (IsNums(Q, 4)) Line.Add(FVector4d(Q[0].GetDouble(), Q[1].GetDouble(), Q[2].GetDouble(), Q[3].GetDouble()));
			}
		}
	}
	const FString LakesFile = Gen / TEXT("kumaon_lakes.json");
	if (FPaths::FileExists(LakesFile))
	{
		rapidjson::Document D;
		if (!ParseFile(LakesFile, Bytes, D, OutError)) return false;
		bHasLakes = true;
		if (const rapidjson::Value* R = Member(D, "lakes"); R && R->IsArray())
		{
			for (const rapidjson::Value& E : R->GetArray())
			{
				const rapidjson::Value* Pts = Member(E, "pts");
				if (!Pts || !Pts->IsArray()) continue;
				TArray<FVector2d>& Poly = Lakes.AddDefaulted_GetRef();
				for (const rapidjson::Value& Q : Pts->GetArray()) if (IsNums(Q, 2)) Poly.Add(FVector2d(Q[0].GetDouble(), Q[1].GetDouble()));
			}
		}
	}
	const FString LandmarksFile = Gen / TEXT("landmark_placements.json");
	if (FPaths::FileExists(LandmarksFile))
	{
		rapidjson::Document D;
		if (!ParseFile(LandmarksFile, Bytes, D, OutError)) return false;
		if (!D.IsArray()) { OutError = FString::Printf(TEXT("%s is not a list of landmarks"), *LandmarksFile); return false; }
		{
			for (const rapidjson::Value& E : D.GetArray())
			{
				FHtsEnvLandmark M;
				M.X = Num(E, "x"); M.Y = Num(E, "y"); M.R = Num(E, "r");
				Landmarks.Add(M);
			}
		}
	}
	const FString FuelPadsFile = Gen / TEXT("fuel_pads.json");                 // the flat discs of the fuel station pads (BuildFuelStations): kept free of trees and rocks like a landmark
	if (FPaths::FileExists(FuelPadsFile))
	{
		rapidjson::Document D;
		if (!ParseFile(FuelPadsFile, Bytes, D, OutError)) return false;
		if (!D.IsArray()) { OutError = FString::Printf(TEXT("%s is not a list of pads"), *FuelPadsFile); return false; }
		for (const rapidjson::Value& E : D.GetArray())
		{
			FHtsEnvLandmark M;
			M.X = Num(E, "x"); M.Y = Num(E, "y"); M.R = Num(E, "r");
			Landmarks.Add(M);
		}
	}
	const FString InfraPadsFile = Gen / TEXT("infra_pads.json");                // the flat discs of the toll plazas and stations (-Task=Infra): kept free of trees and rocks like a landmark
	if (FPaths::FileExists(InfraPadsFile))
	{
		rapidjson::Document D;
		if (!ParseFile(InfraPadsFile, Bytes, D, OutError)) return false;
		if (!D.IsArray()) { OutError = FString::Printf(TEXT("%s is not a list of pads"), *InfraPadsFile); return false; }
		for (const rapidjson::Value& E : D.GetArray())
		{
			FHtsEnvLandmark M;
			M.X = Num(E, "x"); M.Y = Num(E, "y"); M.R = Num(E, "r");
			Landmarks.Add(M);
		}
	}
	if (!VillagesFile.IsEmpty() && FPaths::FileExists(VillagesFile))
	{
		FHtsInstanceFile V;
		if (!V.Load(VillagesFile, OutError)) return false;
		for (int32 M = 0; M < V.MeshCount(); ++M)
		{
			const int32 St = V.Stride[M];
			if (St < 2) continue;
			for (int32 I = 0; I + St <= V.Data[M].Num(); I += St) Houses.Add(FVector2d(V.Data[M][I], V.Data[M][I + 1]));
		}
	}
	return true;
}
