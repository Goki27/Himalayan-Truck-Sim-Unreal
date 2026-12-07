#include "HtsTreeCover.h"

#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "Misc/Compression.h"
#include <atomic>

namespace
{
	/** Bounds-checked reads: the file is somebody else's data. */
	struct FTifReader
	{
		TUniquePtr<FArchive> Ar;
		int64 Size = 0;
		bool Read(int64 At, void* Dst, int64 N)
		{
			if (At < 0 || N < 0 || At > Size - N) return false;
			Ar->Seek(At);
			Ar->Serialize(Dst, N);
			return !Ar->IsError();
		}
	};

	struct FTifTag { uint16 Type = 0; uint32 Count = 0; uint8 Value[4] = {}; };

	/** The numbers of a SHORT (3), LONG (4) or DOUBLE (12) tag, inline or at the offset it holds. */
	bool TagNumbers(FTifReader& F, const TMap<uint16, FTifTag>& Tags, uint16 Id, uint32 MaxCount, TArray<double>& Out)
	{
		const FTifTag* T = Tags.Find(Id);
		const int32 Each = !T ? 0 : T->Type == 3 ? 2 : T->Type == 4 ? 4 : T->Type == 12 ? 8 : 0;
		if (!Each || T->Count == 0 || T->Count > MaxCount) return false;
		const int64 Bytes = int64(Each) * T->Count;
		TArray<uint8> Raw; Raw.SetNumUninitialized(int32(Bytes));
		if (Bytes <= 4) FMemory::Memcpy(Raw.GetData(), T->Value, Bytes);
		else { uint32 At = 0; FMemory::Memcpy(&At, T->Value, 4); if (!F.Read(At, Raw.GetData(), Bytes)) return false; }
		Out.SetNumUninitialized(T->Count);
		for (uint32 i = 0; i < T->Count; ++i)
		{
			if (Each == 2) { uint16 V; FMemory::Memcpy(&V, &Raw[i * 2], 2); Out[i] = V; }
			else if (Each == 4) { uint32 V; FMemory::Memcpy(&V, &Raw[i * 4], 4); Out[i] = V; }
			else { double V; FMemory::Memcpy(&V, &Raw[i * 8], 8); Out[i] = V; }
		}
		return true;
	}
}

bool HtsTreeCover::ReadGeoTiffWindow(const FString& Path, double LatMin, double LatMax, double LonMin, double LonMax, FClassMap& Out, FString& OutError)
{
	Out = FClassMap();
	auto Fail = [&OutError, &Path](const TCHAR* Why) { OutError = FString::Printf(TEXT("%s: %s"), *Path, Why); return false; };
	if (!(LatMax > LatMin && LonMax > LonMin)) return Fail(TEXT("the box is empty or inverted"));
	FTifReader F;
	F.Ar.Reset(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
	if (!F.Ar) return Fail(TEXT("the file does not open"));
	F.Size = F.Ar->TotalSize();
	uint8 Head[8] = {};
	if (!F.Read(0, Head, 8) || Head[0] != 'I' || Head[1] != 'I' || Head[2] != 42 || Head[3] != 0) return Fail(TEXT("not a little-endian classic TIFF"));
	uint32 Ifd = 0; FMemory::Memcpy(&Ifd, Head + 4, 4);
	uint16 NumTags = 0;
	if (!F.Read(Ifd, &NumTags, 2) || NumTags == 0 || NumTags > 512) return Fail(TEXT("no tag directory"));
	TMap<uint16, FTifTag> Tags;
	for (int32 i = 0; i < NumTags; ++i)
	{
		uint8 E[12];
		if (!F.Read(int64(Ifd) + 2 + 12 * i, E, 12)) return Fail(TEXT("the tag directory is cut off"));
		uint16 Id; FTifTag T;
		FMemory::Memcpy(&Id, E, 2); FMemory::Memcpy(&T.Type, E + 2, 2); FMemory::Memcpy(&T.Count, E + 4, 4); FMemory::Memcpy(T.Value, E + 8, 4);
		Tags.Add(Id, T);
	}
	auto One = [&F, &Tags](uint16 Id, double Default) { TArray<double> V; return TagNumbers(F, Tags, Id, 1, V) ? V[0] : Default; };
	const double Wd = One(256, 0), Hd = One(257, 0), Twd = One(322, 0), Thd = One(323, 0);
	const int32 Compression = int32(One(259, 1));
	if (One(258, 0) != 8 || One(277, 1) != 1) return Fail(TEXT("not one 8-bit band"));
	if (Compression != 1 && Compression != 8 && Compression != 32946) return Fail(TEXT("the compression is neither none nor deflate"));
	if (One(317, 1) != 1) return Fail(TEXT("a predictor is not supported"));
	if (!(Wd >= 1 && Hd >= 1 && Wd <= 200000 && Hd <= 200000 && Twd >= 16 && Thd >= 16 && Twd <= 4096 && Thd <= 4096)) return Fail(TEXT("the image or tile size is missing or out of range (a tiled TIFF is needed)"));
	const int32 W = int32(Wd), H = int32(Hd), Tw = int32(Twd), Th = int32(Thd), Nx = (W + Tw - 1) / Tw, Ny = (H + Th - 1) / Th;
	TArray<double> Offs, Counts, Scale, Tie;
	if (!TagNumbers(F, Tags, 324, 4000000, Offs) || !TagNumbers(F, Tags, 325, 4000000, Counts) || Offs.Num() != Nx * Ny || Counts.Num() != Nx * Ny) return Fail(TEXT("the tile table does not match the image"));
	if (!TagNumbers(F, Tags, 33550, 3, Scale) || !TagNumbers(F, Tags, 33922, 6, Tie) || Scale.Num() < 2 || Tie.Num() < 6 || !(Scale[0] > 0.0 && Scale[1] > 0.0)) return Fail(TEXT("no geographic position (pixel scale and tie point)"));
	const double Lon0 = Tie[3] - Tie[0] * Scale[0], Lat0 = Tie[4] + Tie[1] * Scale[1];
	const double C0d = FMath::FloorToDouble((LonMin - Lon0) / Scale[0]), C1d = FMath::CeilToDouble((LonMax - Lon0) / Scale[0]);
	const double R0d = FMath::FloorToDouble((Lat0 - LatMax) / Scale[1]), R1d = FMath::CeilToDouble((Lat0 - LatMin) / Scale[1]);
	if (!(C0d >= 0 && R0d >= 0 && C1d <= W && R1d <= H && C1d > C0d && R1d > R0d)) return Fail(TEXT("the box is not inside the file"));
	if ((C1d - C0d) * (R1d - R0d) > 4e8) return Fail(TEXT("the box is too large"));
	const int32 C0 = int32(C0d), R0 = int32(R0d), C1 = int32(C1d), R1 = int32(R1d);
	TArray<uint8> Window; Window.SetNumZeroed((C1 - C0) * (R1 - R0));
	TArray<uint8> Packed, Tile; Tile.SetNumUninitialized(Tw * Th);
	for (int32 Ty = R0 / Th; Ty <= (R1 - 1) / Th; ++Ty)
		for (int32 Tx = C0 / Tw; Tx <= (C1 - 1) / Tw; ++Tx)
		{
			const double Off = Offs[Ty * Nx + Tx], Count = Counts[Ty * Nx + Tx];
			if (!(Count > 0 && Count <= 2.0 * Tw * Th + 1024)) return Fail(TEXT("a tile has an impossible size"));
			Packed.SetNumUninitialized(int32(Count));
			if (!F.Read(int64(Off), Packed.GetData(), Packed.Num())) return Fail(TEXT("a tile lies past the end of the file"));
			if (Compression == 1)
			{
				if (Packed.Num() != Tile.Num()) return Fail(TEXT("an uncompressed tile has the wrong size"));
				Tile = Packed;
			}
			else if (!FCompression::UncompressMemory(NAME_Zlib, Tile.GetData(), Tile.Num(), Packed.GetData(), Packed.Num())) return Fail(TEXT("a tile does not unpack (damaged file)"));
			const int32 ColA = FMath::Max(C0, Tx * Tw), ColB = FMath::Min(C1, (Tx + 1) * Tw);
			for (int32 R = FMath::Max(R0, Ty * Th); R < FMath::Min(R1, (Ty + 1) * Th); ++R)
				FMemory::Memcpy(&Window[(R - R0) * (C1 - C0) + (ColA - C0)], &Tile[(R - Ty * Th) * Tw + (ColA - Tx * Tw)], ColB - ColA);
		}
	Out.Lon0 = Lon0 + C0 * Scale[0]; Out.Lat0 = Lat0 - R0 * Scale[1]; Out.DegX = Scale[0]; Out.DegY = Scale[1];
	Out.W = C1 - C0; Out.H = R1 - R0; Out.Class = MoveTemp(Window);
	return true;
}

void HtsTreeCover::SquareBox(const HtsGeodesy::FTransverseMercator& Grid, double X0, double Y0, double SideM, double& LatMin, double& LatMax, double& LonMin, double& LonMax)
{
	LatMin = LonMin = TNumericLimits<double>::Max();
	LatMax = LonMax = -TNumericLimits<double>::Max();
	for (int32 i = 0; i <= 8; ++i)       // the edges bow in lat / lon: corners alone are not enough
	{
		const double U = SideM * i / 8.0;
		for (const FVector2d& P : { FVector2d(X0 + U, Y0), FVector2d(X0 + U, Y0 - SideM), FVector2d(X0, Y0 - U), FVector2d(X0 + SideM, Y0 - U) })
		{
			const FVector2d Ll = Grid.Inverse(P.X, P.Y);
			LatMin = FMath::Min(LatMin, Ll.X); LatMax = FMath::Max(LatMax, Ll.X);
			LonMin = FMath::Min(LonMin, Ll.Y); LonMax = FMath::Max(LonMax, Ll.Y);
		}
	}
}

bool HtsTreeCover::BuildCover(const FClassMap& Map, const HtsGeodesy::FTransverseMercator& Grid, double X0, double Y0, double SideM, int32 Size, int32 Sub, uint8 TreeClass, TArray<uint8>& Out, FString& OutError)
{
	Out.Reset();
	if (Size < 1 || Size > 8192 || Sub < 1 || Sub > 8 || !(SideM > 0.0)) { OutError = TEXT("tree cover: 1..8192 texels, 1..8 samples and a square of positive side"); return false; }
	if (Map.W < 1 || Map.H < 1 || Map.Class.Num() != int64(Map.W) * Map.H || !(Map.DegX > 0.0 && Map.DegY > 0.0)) { OutError = TEXT("tree cover: the land-cover map is empty"); return false; }
	Out.SetNumZeroed(Size * Size);
	const double Texel = SideM / Size;
	std::atomic<bool> bOutside{ false };
	ParallelFor(Size, [&](int32 Row)
	{
		for (int32 Col = 0; Col < Size; ++Col)
		{
			int32 Trees = 0;
			for (int32 Sr = 0; Sr < Sub; ++Sr)
				for (int32 Sc = 0; Sc < Sub; ++Sc)
				{
					const FVector2d Ll = Grid.Inverse(X0 + (Col + (Sc + 0.5) / Sub) * Texel, Y0 - (Row + (Sr + 0.5) / Sub) * Texel);
					uint8 Class = 0;
					if (!Map.At(Ll.X, Ll.Y, Class)) { bOutside = true; return; }
					Trees += Class == TreeClass;
				}
			Out[Row * Size + Col] = uint8((Trees * 255 + Sub * Sub / 2) / (Sub * Sub));
		}
	});
	if (bOutside) { Out.Reset(); OutError = TEXT("tree cover: the square reaches outside the land-cover map"); return false; }
	return true;
}
