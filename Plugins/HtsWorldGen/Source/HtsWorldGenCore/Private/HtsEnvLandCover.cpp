#include "HtsEnvGen.h"

#include "Algo/StableSort.h"
#include "HtsEnvCommon.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

/** Land cover raster of a map from OpenStreetMap: C++ port of Tools/kumaon/build_landcover.py. */
namespace
{
	struct FTag { const char* Value; int32 Class; };

	const FTag GLanduse[] = { { "forest", 1 }, { "meadow", 3 }, { "grass", 3 }, { "village_green", 3 }, { "recreation_ground", 3 }, { "farmland", 4 }, { "orchard", 4 }, { "vineyard", 4 }, { "plant_nursery", 4 },
		{ "farmyard", 4 }, { "allotments", 4 }, { "flowerbed", 3 }, { "residential", 5 }, { "commercial", 5 }, { "industrial", 5 }, { "retail", 5 }, { "construction", 5 }, { "brownfield", 5 }, { "greenfield", 3 },
		{ "military", 5 }, { "religious", 5 }, { "cemetery", 5 }, { "landfill", 6 }, { "quarry", 6 }, { "reservoir", 0 }, { "basin", 0 } };
	const FTag GNatural[] = { { "wood", 1 }, { "scrub", 2 }, { "heath", 2 }, { "fell", 2 }, { "grassland", 3 }, { "bare_rock", 6 }, { "scree", 6 }, { "sand", 6 }, { "shingle", 6 }, { "beach", 6 }, { "rock", 6 }, { "wetland", 7 } };
	const FTag GLeisure[] = { { "park", 3 }, { "garden", 3 }, { "nature_reserve", 0 }, { "golf_course", 3 }, { "pitch", 3 }, { "stadium", 5 } };

	template <int32 N>
	int32 Lookup(const rapidjson::Value& Tags, const char* Key, const FTag (&Table)[N])
	{
		const auto It = Tags.FindMember(Key);
		if (It == Tags.MemberEnd() || !It->value.IsString()) return 0;
		const char* V = It->value.GetString();
		for (const FTag& T : Table) if (FCStringAnsi::Strcmp(T.Value, V) == 0) return T.Class;
		return 0;
	}

	/** The class of an element: landuse first, then natural, then leisure; a value that maps to 0 (a reservoir) does not stop the search. */
	int32 Klass(const rapidjson::Value& E)
	{
		const auto It = E.FindMember("tags");
		if (It == E.MemberEnd() || !It->value.IsObject()) return 0;
		if (const int32 C = Lookup(It->value, "landuse", GLanduse)) return C;
		if (const int32 C = Lookup(It->value, "natural", GNatural)) return C;
		return Lookup(It->value, "leisure", GLeisure);
	}

	/** Even-odd scanline fill of a polygon (texel coordinates) into the raster. */
	void Fill(TArray<uint8>& Img, int32 Res, const TArray<FVector2d>& P, uint8 Value)
	{
		const int32 N = P.Num();
		if (N < 3) return;
		double MinY = 1e300, MaxY = -1e300;
		for (const FVector2d& V : P) { MinY = FMath::Min(MinY, V.Y); MaxY = FMath::Max(MaxY, V.Y); }
		const int32 R0 = FMath::Max(HtsEnv::Trunc(std::floor(MinY)), 0), R1 = FMath::Min(HtsEnv::Trunc(std::ceil(MaxY)), Res - 1);
		TArray<double> Xc;
		for (int32 R = R0; R <= R1; ++R)
		{
			const double Y = R + 0.5;
			Xc.Reset();
			for (int32 K = 0; K < N; ++K)
			{
				const FVector2d &A = P[K], &B = P[(K + 1) % N];
				if ((A.Y > Y) != (B.Y > Y)) Xc.Add(A.X + (Y - A.Y) * (B.X - A.X) / (B.Y - A.Y));
			}
			Xc.Sort();
			for (int32 K = 0; K + 1 < Xc.Num(); K += 2)
			{
				const int32 C0 = FMath::Max(HtsEnv::Trunc(std::ceil(Xc[K] - 0.5)), 0), C1 = FMath::Min(HtsEnv::Trunc(std::floor(Xc[K + 1] - 0.5)), Res - 1);
				for (int32 C = C0; C <= C1; ++C) Img[R * Res + C] = Value;
			}
		}
	}
}

bool FHtsEnvGen::LoadLandCover(const FString& File, const FHtsGeoRef& Geo, int32 Res, TArray<FHtsLandPoly>& Out, FString& Err)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s (run the OpenStreetMap extract first)"), *File); return false; }
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset())); return false; }
	const auto El = Doc.FindMember("elements");
	if (El == Doc.MemberEnd() || !El->value.IsArray()) { Err = FString::Printf(TEXT("%s has no elements array"), *File); return false; }
	const double Extent = Geo.LandscapeExtentM(), Corner = Geo.LandscapeCornerM();
	Out.Reset();
	for (const rapidjson::Value& E : El->value.GetArray())
	{
		if (!E.IsObject()) continue;
		const int32 C = Klass(E);
		const auto G = E.FindMember("geometry");
		if (C == 0 || G == E.MemberEnd() || !G->value.IsArray() || G->value.Size() < 4) continue;
		FHtsLandPoly P;
		P.Class = C;
		double MinX = 1e300, MaxX = -1e300, MinY = 1e300, MaxY = -1e300;
		bool bBad = false;
		for (const rapidjson::Value& Q : G->value.GetArray())
		{
			if (!Q.IsObject()) { bBad = true; break; }
			const auto La = Q.FindMember("lat"), Lo = Q.FindMember("lon");
			if (La == Q.MemberEnd() || Lo == Q.MemberEnd() || !La->value.IsNumber() || !Lo->value.IsNumber()) { bBad = true; break; }
			const FVector2d Game = Geo.LatLonToGame(La->value.GetDouble(), Lo->value.GetDouble());
			const FVector2d Px((Game.X - Corner) / Extent * Res, (Game.Y - Corner) / Extent * Res);
			if (!FMath::IsFinite(Px.X) || !FMath::IsFinite(Px.Y)) { bBad = true; break; }
			P.Px.Add(Px);
			MinX = FMath::Min(MinX, Px.X); MaxX = FMath::Max(MaxX, Px.X); MinY = FMath::Min(MinY, Px.Y); MaxY = FMath::Max(MaxY, Px.Y);
		}
		if (bBad || MaxX < 0 || MaxY < 0 || MinX > Res || MinY > Res) continue;        // a point that is not a number, or a polygon outside the landscape
		Out.Add(MoveTemp(P));
	}
	return true;
}

void FHtsEnvGen::PaintLandCover(const TArray<FHtsLandPoly>& Polys, int32 Res, TArray<uint8>& Img)
{
	Img.Init(0, Res * Res);
	static const int32 Order[7] = { 3, 2, 4, 1, 7, 6, 5 };                              // first painted = lowest priority
	for (const int32 C : Order)
	{
		TArray<const FHtsLandPoly*> Of;
		for (const FHtsLandPoly& P : Polys) if (P.Class == C) Of.Add(&P);
		auto Area = [](const FHtsLandPoly* P)                                          // large polygons first inside a class, so that small ones inside them stay visible
		{
			double X0 = 1e300, X1 = -1e300, Y0 = 1e300, Y1 = -1e300;
			for (const FVector2d& V : P->Px) { X0 = FMath::Min(X0, V.X); X1 = FMath::Max(X1, V.X); Y0 = FMath::Min(Y0, V.Y); Y1 = FMath::Max(Y1, V.Y); }
			return (X1 - X0) * (Y1 - Y0);
		};
		TArray<double> Key;
		for (const FHtsLandPoly* P : Of) Key.Add(Area(P));
		TArray<int32> Idx;
		for (int32 I = 0; I < Of.Num(); ++I) Idx.Add(I);
		Algo::StableSort(Idx, [&Key](int32 A, int32 B) { return Key[A] > Key[B]; });
		for (const int32 I : Idx) Fill(Img, Res, Of[I]->Px, static_cast<uint8>(C));
	}
}

bool FHtsEnvGen::SaveNpyU8(const FString& File, int32 Res, const TArray<uint8>& Img, FString& Err)
{
	if (Img.Num() != Res * Res) { Err = FString::Printf(TEXT("the raster has %d values, %d x %d needed"), Img.Num(), Res, Res); return false; }
	return SaveNpy(File, TEXT("|u1"), Res, Res, Img.GetData(), Img.Num(), Err);
}

bool FHtsEnvGen::SaveNpy(const FString& File, const TCHAR* Descr, int32 Rows, int32 Cols, const void* Data, int64 Bytes, FString& Err)
{
	FString Dict = FString::Printf(TEXT("{'descr': '%s', 'fortran_order': False, 'shape': (%d, %d), }"), Descr, Rows, Cols);
	while ((10 + Dict.Len() + 1) % 64 != 0) Dict.AppendChar(' ');
	Dict.AppendChar('\n');
	TArray<uint8> Head;
	const uint8 Magic[8] = { 0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0 };
	Head.Append(Magic, 8);
	Head.Add(static_cast<uint8>(Dict.Len() & 255)); Head.Add(static_cast<uint8>(Dict.Len() >> 8));
	for (int32 I = 0; I < Dict.Len(); ++I) Head.Add(static_cast<uint8>(Dict[I]));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	const TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*File));        // header and data one after the other: a 260 MB array is not copied once more
	if (!Ar) { Err = TEXT("cannot write ") + File; return false; }
	Ar->Serialize(Head.GetData(), Head.Num());
	Ar->Serialize(const_cast<void*>(Data), Bytes);
	if (!Ar->Close()) { Err = TEXT("cannot write ") + File; return false; }
	return true;
}
