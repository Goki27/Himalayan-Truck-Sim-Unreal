// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests) after #include "HtsTreeCover.h"; call TreeCover(C, Work) from Main.
// 7 Dec 2026: the corridor's hills had no forest. F1 the GeoTIFF window of a tiled class map, F2 what is refused, F3 the cover of a square of the grid.

/** A small tiled GeoTIFF like the WorldCover tiles: 40 x 24 pixels of 0.01 deg from (lon 79, lat 30), tiles of 16, value (col + 7 row) % 200 + 1. */
struct FTifSpec
{
	uint16 Compression = 8, Predictor = 1, Bits = 8;
	bool bBigEndianMark = false, bBadDeflate = false;
	uint32 BreakOffset = 0, BreakCount = 0;      // the first tile's offset / byte count replaced by these when not 0
};

uint8 TifValue(int32 C, int32 R) { return uint8((C + 7 * R) % 200 + 1); }

bool WriteTif(const FString& Path, const FTifSpec& S)
{
	const int32 W = 40, H = 24, T = 16, Nx = 3, Ny = 2;
	TArray<uint8> F;
	auto U16 = [&F](uint16 V) { F.Append(reinterpret_cast<const uint8*>(&V), 2); };
	auto U32 = [&F](uint32 V) { F.Append(reinterpret_cast<const uint8*>(&V), 4); };
	auto F64 = [&F](double V) { F.Append(reinterpret_cast<const uint8*>(&V), 8); };
	F.Add(S.bBigEndianMark ? 'M' : 'I'); F.Add(S.bBigEndianMark ? 'M' : 'I'); U16(42); U32(0);
	TArray<uint32> Offs, Counts;
	for (int32 Ty = 0; Ty < Ny; ++Ty)
		for (int32 Tx = 0; Tx < Nx; ++Tx)
		{
			TArray<uint8> Raw; Raw.SetNumZeroed(T * T);
			for (int32 R = 0; R < T; ++R)
				for (int32 Cc = 0; Cc < T; ++Cc)
					if (Tx * T + Cc < W && Ty * T + R < H) Raw[R * T + Cc] = TifValue(Tx * T + Cc, Ty * T + R);
			TArray<uint8> Data = Raw;
			if (S.Compression == 8)
			{
				int32 N = FCompression::CompressMemoryBound(NAME_Zlib, Raw.Num());
				Data.SetNumUninitialized(N);
				if (!FCompression::CompressMemory(NAME_Zlib, Data.GetData(), N, Raw.GetData(), Raw.Num())) return false;
				Data.SetNum(N);
				if (S.bBadDeflate) for (uint8& B : Data) B = 0x5A;
			}
			Offs.Add(F.Num()); Counts.Add(Data.Num()); F.Append(Data);
		}
	if (S.BreakOffset) Offs[0] = S.BreakOffset;
	if (S.BreakCount) Counts[0] = S.BreakCount;
	const uint32 OffsAt = F.Num(); for (uint32 V : Offs) U32(V);
	const uint32 CountsAt = F.Num(); for (uint32 V : Counts) U32(V);
	const uint32 ScaleAt = F.Num(); F64(0.01); F64(0.01); F64(0.0);
	const uint32 TieAt = F.Num(); F64(0); F64(0); F64(0); F64(79.0); F64(30.0); F64(0);
	const uint32 Ifd = F.Num();
	FMemory::Memcpy(F.GetData() + 4, &Ifd, 4);
	U16(12);
	auto Tag = [&](uint16 Id, uint16 Type, uint32 Count, uint32 Value) { U16(Id); U16(Type); U32(Count); U32(Value); };
	Tag(256, 4, 1, W); Tag(257, 4, 1, H); Tag(258, 3, 1, S.Bits); Tag(259, 3, 1, S.Compression); Tag(277, 3, 1, 1); Tag(317, 3, 1, S.Predictor);
	Tag(322, 3, 1, T); Tag(323, 3, 1, T); Tag(324, 4, Offs.Num(), OffsAt); Tag(325, 4, Counts.Num(), CountsAt); Tag(33550, 12, 3, ScaleAt); Tag(33922, 12, 6, TieAt);
	U32(0);
	return FFileHelper::SaveArrayToFile(F, *Path);
}

void TreeCover(FChecks& C, const FString& Work)
{
	using namespace HtsTreeCover;
	const FString Tif = Work / TEXT("cover_test.tif");
	FClassMap M; FString Err;
	// F1 the window over four tiles, deflate and uncompressed
	for (uint16 Comp : { uint16(8), uint16(1) })
	{
		FTifSpec S; S.Compression = Comp;
		const bool bRead = WriteTif(Tif, S) && ReadGeoTiffWindow(Tif, 29.801, 29.879, 79.121, 79.219, M, Err);
		bool bSame = bRead;
		for (int32 R = 12; bRead && R < 20; ++R)
			for (int32 Cc = 12; Cc < 22; ++Cc)
			{
				uint8 V = 0;
				bSame &= M.At(30.0 - (R + 0.5) * 0.01, 79.0 + (Cc + 0.5) * 0.01, V) && V == TifValue(Cc, R);
			}
		C.Check(bSame, FString::Printf(TEXT("F1 compression %d: every pixel of the window across tiles reads its value (%s)"), Comp, *Err));
		C.Check(bRead && M.W <= 12 && M.H <= 10, FString::Printf(TEXT("F1 only the window is kept (%d x %d)"), M.W, M.H));
	}
	{
		uint8 V = 0;
		C.Check(!M.At(29.0, 79.15, V) && !M.At(29.85, 80.0, V), TEXT("F1 outside the window there is no class"));
		const bool bLast = ReadGeoTiffWindow(Tif, 29.761, 29.779, 79.381, 79.399, M, Err) && M.At(29.765, 79.395, V);
		C.Check(bLast && V == TifValue(39, 23), TEXT("F1 the last pixel of the file reads"));
	}
	// F2 refusals, each with a reason
	{
		auto Refused = [&](const FTifSpec& S, const TCHAR* What)
		{
			FString E;
			const bool bOk = WriteTif(Tif, S) && !ReadGeoTiffWindow(Tif, 29.80, 29.88, 79.12, 79.22, M, E);
			C.Check(bOk && !E.IsEmpty() && E != TEXT("not written"), FString::Printf(TEXT("F2 refused: %s"), What));
		};
		FTifSpec S;
		S = FTifSpec(); S.bBigEndianMark = true; Refused(S, TEXT("big-endian"));
		S = FTifSpec(); S.Compression = 5; Refused(S, TEXT("LZW"));
		S = FTifSpec(); S.Predictor = 2; Refused(S, TEXT("a predictor"));
		S = FTifSpec(); S.Bits = 16; Refused(S, TEXT("16 bits"));
		S = FTifSpec(); S.bBadDeflate = true; Refused(S, TEXT("a damaged tile"));
		S = FTifSpec(); S.BreakOffset = 0x7FFFFFF0u; Refused(S, TEXT("a tile past the end of the file"));
		S = FTifSpec(); S.BreakCount = 0xFFFFFFF0u; Refused(S, TEXT("a tile of 4 GB"));
		FString E;
		C.Check(WriteTif(Tif, FTifSpec()) && !ReadGeoTiffWindow(Tif, 29.80, 29.88, 78.90, 79.22, M, E) && E != TEXT("not written") && !E.IsEmpty(), TEXT("F2 refused: a box reaching outside the file"));
		C.Check(!ReadGeoTiffWindow(Tif, 29.88, 29.80, 79.12, 79.22, M, E) && E != TEXT("not written"), TEXT("F2 refused: an inverted box"));
		TArray<uint8> Bytes; FFileHelper::LoadFileToArray(Bytes, *Tif); Bytes.SetNum(Bytes.Num() / 2); FFileHelper::SaveArrayToFile(Bytes, *Tif);
		C.Check(!ReadGeoTiffWindow(Tif, 29.80, 29.88, 79.12, 79.22, M, E) && E != TEXT("not written"), TEXT("F2 refused: a file cut in half"));
		FFileHelper::SaveStringToFile(TEXT("not a tiff"), *Tif);
		C.Check(!ReadGeoTiffWindow(Tif, 29.80, 29.88, 79.12, 79.22, M, E) && E != TEXT("not written"), TEXT("F2 refused: not a TIFF"));
		IFileManager::Get().Delete(*Tif);
		C.Check(!ReadGeoTiffWindow(Tif, 29.80, 29.88, 79.12, 79.22, M, E) && E != TEXT("not written"), TEXT("F2 refused: no file"));
	}
	// F3 the cover of a 1 km square: trees in the west half, then in the north half
	{
		HtsGeodesy::FTransverseMercator G; G.Lat0Deg = 29.64; G.Lon0Deg = 79.55;
		FClassMap West; West.Lon0 = 79.54; West.Lat0 = 29.65; West.DegX = West.DegY = 0.0001; West.W = West.H = 200;
		West.Class.Init(40, 200 * 200);
		FClassMap North = West;
		for (int32 R = 0; R < 200; ++R)
			for (int32 Cc = 0; Cc < 200; ++Cc)
			{
				if (Cc < 100) West.Class[R * 200 + Cc] = 10;
				if (R < 100) North.Class[R * 200 + Cc] = 10;
			}
		TArray<uint8> Out;
		bool bOk = BuildCover(West, G, -500.0, 500.0, 1000.0, 4, 4, 10, Out, Err) && Out.Num() == 16;
		C.Check(bOk && Out[0] == 255 && Out[1] == 255 && Out[2] == 0 && Out[3] == 0 && Out[12] == 255 && Out[15] == 0, FString::Printf(TEXT("F3 west half full, east half empty (%s)"), *Err));
		bOk = BuildCover(West, G, -500.0, 500.0, 1000.0, 1, 8, 10, Out, Err) && Out.Num() == 1;
		C.Check(bOk && FMath::Abs(int32(Out[0]) - 128) <= 16, TEXT("F3 one texel over the edge holds half"));
		bOk = BuildCover(North, G, -500.0, 500.0, 1000.0, 2, 4, 10, Out, Err) && Out.Num() == 4;
		C.Check(bOk && Out[0] == 255 && Out[1] == 255 && Out[2] == 0 && Out[3] == 0, TEXT("F3 row 0 is north"));
		double A = 0, B = 0, Cx = 0, D = 0;
		SquareBox(G, -500.0, 500.0, 1000.0, A, B, Cx, D);
		const FVector2d Nw = G.Inverse(-500.0, 500.0), Se = G.Inverse(500.0, -500.0);
		C.Check(A <= Se.X && B >= Nw.X && Cx <= Nw.Y && D >= Se.Y && B - A < 0.01 && D - Cx < 0.012, TEXT("F3 the square's box holds its corners and is not much bigger"));
		C.Check(!BuildCover(West, G, 5000.0, 500.0, 1000.0, 4, 2, 10, Out, Err) && Err != TEXT("not written"), TEXT("F3 a square outside the map is refused"));
		C.Check(!BuildCover(West, G, -500.0, 500.0, 1000.0, 0, 2, 10, Out, Err) && !BuildCover(West, G, -500.0, 500.0, 1000.0, 100000, 2, 10, Out, Err) && !BuildCover(West, G, -500.0, 500.0, 1000.0, 4, 0, 10, Out, Err) && !BuildCover(West, G, -500.0, 500.0, 0.0, 4, 2, 10, Out, Err) && Err != TEXT("not written"), TEXT("F3 no texels, too many, no samples, no square: refused"));
		C.Check(!BuildCover(FClassMap(), G, -500.0, 500.0, 1000.0, 4, 2, 10, Out, Err) && Err != TEXT("not written"), TEXT("F3 an empty map is refused"));
	}
	// F4 the grid of a terrain.json
	{
		const FString J = Work / TEXT("grid_test.json");
		HtsGeodesy::FTransverseMercator G; FString E;
		auto Read = [&](const FString& Text) { E.Reset(); return FFileHelper::SaveStringToFile(Text, *J) && HtsCorridorLevel::ReadGrid(J, G, E); };
		const bool bOk = Read(TEXT("{\"grid\":{\"kind\":\"transverse_mercator_ground\",\"ellipsoid\":\"WGS84\",\"lat0\":29.5,\"lon0\":79.25,\"k0\":1.0002}}"));
		C.Check(bOk && G.Lat0Deg == 29.5 && G.Lon0Deg == 79.25 && G.K0 == 1.0002, FString::Printf(TEXT("F4 lat0, lon0, k0 are read (%s)"), *E));
		const TCHAR* Bad[] = { TEXT("{}"), TEXT("{\"grid\":{\"kind\":\"utm\",\"lat0\":29.5,\"lon0\":79.25,\"k0\":1}}"), TEXT("{\"grid\":{\"kind\":\"transverse_mercator_ground\",\"lon0\":79.25,\"k0\":1}}"),
			TEXT("{\"grid\":{\"kind\":\"transverse_mercator_ground\",\"lat0\":29.5,\"lon0\":79.25,\"k0\":0}}"), TEXT("{\"grid\":{\"kind\":\"transverse_mercator_ground\",\"lat0\":129.5,\"lon0\":79.25,\"k0\":1}}"), TEXT("{\"grid\":") };
		for (const TCHAR* B : Bad) C.Check(!Read(B) && !E.IsEmpty() && E != TEXT("not written"), FString::Printf(TEXT("F4 refused: %s"), B));
		IFileManager::Get().Delete(*J);
		C.Check(!HtsCorridorLevel::ReadGrid(J, G, E) && E != TEXT("not written"), TEXT("F4 refused: no file"));
	}
}
