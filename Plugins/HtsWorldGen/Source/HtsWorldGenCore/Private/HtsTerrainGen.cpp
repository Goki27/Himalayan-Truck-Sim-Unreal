#include "HtsTerrainGen.h"

#include "Async/ParallelFor.h"

#include "HtsEnvCommon.h"
#include "HtsEnvGen.h"
#include "HtsEnvJson.h"
#include "HAL/FileManager.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

// the results must be the ones of numpy: every float operation rounds as written (the engine builds with /fp:fast, which reorders sums and fuses multiplications)
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

/** Tools/kumaon/build_heightmap.py in C++: the same numbers, float32 where numpy computes in float32 (the files are compared byte for byte with the output of the Python tool). */
namespace
{
	using namespace HtsEnv;

#include "HtsZigguratTables.inc"

	struct FZiggurat
	{
		uint64 Ki[256];
		double Wi[256], Fi[256];
		FZiggurat()
		{
			FMemory::Memcpy(Ki, KiDoubleBits, sizeof(Ki));
			FMemory::Memcpy(Wi, WiDoubleBits, sizeof(Wi));
			FMemory::Memcpy(Fi, FiDoubleBits, sizeof(Fi));
		}
	};

	const FZiggurat& Zig() { static const FZiggurat Z; return Z; }

	/** numpy.random.default_rng(seed).standard_normal(): the 64 bit ziggurat of numpy (distributions.c, random_standard_normal) on the PCG64 stream. */
	class FNumpyNormal
	{
	public:
		explicit FNumpyNormal(uint32 Seed) : Rng(Seed), Z(Zig()) {}

		double Next()
		{
			constexpr double R = 3.6541528853610087963519472518, InvR = 0.27366123732975827203338247596;
			for (;;)
			{
				uint64 V = Rng.NextU64();
				const int32 Idx = static_cast<int32>(V & 0xff);
				V >>= 8;
				const bool bNeg = (V & 1) != 0;
				const uint64 Rabs = (V >> 1) & 0x000fffffffffffffull;
				double X = static_cast<double>(Rabs) * Z.Wi[Idx];
				if (bNeg) X = -X;
				if (Rabs < Z.Ki[Idx]) return X;                                                          // 99.3 % of the draws end here
				if (Idx == 0)
				{
					for (;;)
					{
						const double Xx = -InvR * std::log1p(-Rng.NextDouble());
						const double Yy = -std::log1p(-Rng.NextDouble());
						if (Yy + Yy > Xx * Xx) return ((Rabs >> 8) & 1) ? -(R + Xx) : R + Xx;
					}
				}
				if ((Z.Fi[Idx - 1] - Z.Fi[Idx]) * Rng.NextDouble() + Z.Fi[Idx] < std::exp(-0.5 * X * X)) return X;
			}
		}

	private:
		FPcg64 Rng;
		const FZiggurat& Z;
	};

	/** One scale of the detail: a coarse grid of random numbers (float32, Cells x Cells) and the source cell and fraction of every landscape row / column. */
	struct FDetailLayer
	{
		double Amp = 0.0;
		int32 Cells = 0;
		TArray<float> G;
		TArray<int32> I0;
		TArray<double> F;
		TArray<double> Row;
	};
}

void FHtsTerrainGen::StandardNormals(uint32 Seed, int32 Count, TArray<double>& Out)
{
	FNumpyNormal Normal(Seed);
	Out.SetNumUninitialized(FMath::Max(0, Count));
	for (double& V : Out) V = Normal.Next();
}

bool FHtsTerrainGen::LoadMosaic(const FString& DemFolder, int32 LatMin, int32 LatMax, int32 LonMin, int32 LonMax, FHtsDemMosaic& Out, FString& Err)
{
	Out = FHtsDemMosaic();
	if (LatMin < 0 || LonMin < 0 || LatMax <= LatMin || LonMax <= LonMin || LatMax > 89 || LonMax > 179)
	{
		Err = FString::Printf(TEXT("the tile box N%d-N%d E%d-E%d is not one of the northern, eastern hemisphere (tiles of other quarters are named S / W: not supported)"), LatMin, LatMax - 1, LonMin, LonMax - 1);
		return false;
	}
	if ((LatMax - LatMin) * (LonMax - LonMin) > 100) { Err = FString::Printf(TEXT("%d tiles are too many for one map (at most 100)"), (LatMax - LatMin) * (LonMax - LonMin)); return false; }
	Out.LatMin = LatMin; Out.LatMax = LatMax; Out.LonMin = LonMin; Out.LonMax = LonMax;
	Out.Rows = (LatMax - LatMin) * 3600 + 1;
	Out.Cols = (LonMax - LonMin) * 3600 + 1;
	Out.Grid.SetNumZeroed(Out.Rows * Out.Cols);
	const int32 RawBytes = TileSize * TileSize * 2;
	TArray<uint8> Packed, Raw;
	Raw.SetNumUninitialized(RawBytes);
	auto Fail = [&Out, &Err](const FString& Message) { Err = Message; Out = FHtsDemMosaic(); return false; };          // nothing half read is kept
	for (int32 Lat = LatMin; Lat < LatMax; ++Lat)
	{
		for (int32 Lon = LonMin; Lon < LonMax; ++Lon)
		{
			const FString Name = FString::Printf(TEXT("N%02dE%03d.hgt.gz"), Lat, Lon);
			if (!FFileHelper::LoadFileToArray(Packed, *(DemFolder / Name))) return Fail(FString::Printf(TEXT("height tile %s is missing in %s"), *Name, *DemFolder));
			// the gzip header and the size field at its end are read first: a text file or a tile of another size is named here, without the engine's error log of a failed inflate
			const bool bGzip = Packed.Num() > 18 && Packed[0] == 0x1f && Packed[1] == 0x8b;
			const uint32 Declared = bGzip ? (Packed[Packed.Num() - 4] | (Packed[Packed.Num() - 3] << 8) | (Packed[Packed.Num() - 2] << 16) | (static_cast<uint32>(Packed[Packed.Num() - 1]) << 24)) : 0;
			if (!bGzip || Declared != static_cast<uint32>(RawBytes) || !FCompression::UncompressMemory(NAME_Gzip, Raw.GetData(), RawBytes, Packed.GetData(), Packed.Num()))
				return Fail(FString::Printf(TEXT("%s is not a gzip file of a %d x %d tile (%d bytes of 16 bit heights)"), *Name, TileSize, TileSize, RawBytes));
			const int32 R0 = (LatMax - 1 - Lat) * 3600, C0 = (Lon - LonMin) * 3600;
			for (int32 R = 0; R < TileSize; ++R)
			{
				int16* Dst = Out.Grid.GetData() + static_cast<int64>(R0 + R) * Out.Cols + C0;
				const uint8* Src = Raw.GetData() + static_cast<int64>(R) * TileSize * 2;
				for (int32 C = 0; C < TileSize; ++C) Dst[C] = static_cast<int16>((Src[2 * C] << 8) | Src[2 * C + 1]);          // big endian
			}
		}
	}
	for (const int16 V : Out.Grid) if (V < -1000) ++Out.Voids;
	if (Out.Voids > 0)
	{
		// the nearest valid sample to the left along the row (the tiles are void filled already: a guard); a row that starts with a void takes its first sample
		for (int32 R = 0; R < Out.Rows; ++R)
		{
			int16* Row = Out.Grid.GetData() + static_cast<int64>(R) * Out.Cols;
			int32 Last = 0;
			for (int32 C = 0; C < Out.Cols; ++C) { if (Row[C] >= -1000) Last = C; else Row[C] = Row[Last]; }
		}
	}
	return true;
}

void FHtsTerrainGen::SampleLandscape(const FHtsDemMosaic& M, const FHtsGeoRef& Geo, TArray<float>& OutZ)
{
	const int32 N = Geo.LandscapeVerts;
	OutZ.SetNumUninitialized(static_cast<int64>(N) * N);
	if (M.Grid.Num() != static_cast<int64>(M.Rows) * M.Cols || M.Rows < 2 || M.Cols < 2) { for (float& V : OutZ) V = 0.0f; return; }
	const double Corner = Geo.LandscapeCornerM(), Quad = Geo.LandscapeQuadM;
	const float VScale = static_cast<float>(Geo.VScale);
	TArray<double> Col;
	Col.SetNumUninitialized(N);
	for (int32 I = 0; I < N; ++I) Col[I] = (Geo.GameToLatLon(FVector2d(Corner + I * Quad, 0.0)).Y - M.LonMin) * 3600.0;
	ParallelFor(N, [&](int32 R)                                                          // the rows are independent
	{
		const double Row = (M.LatMax - Geo.GameToLatLon(FVector2d(0.0, Corner + R * Quad)).X) * 3600.0;
		float* Dst = OutZ.GetData() + static_cast<int64>(R) * N;
		for (int32 C = 0; C < N; ++C) Dst[C] = Bilinear(M.Grid.GetData(), M.Cols, M.Rows, Col[C], Row) / VScale;
	});
}

void FHtsTerrainGen::AddDetail(const FHtsGeoRef& Geo, TArray<float>& Z, uint32 Seed)
{
	const int32 N = Geo.LandscapeVerts;
	if (N < 2 || Z.Num() != static_cast<int64>(N) * N) return;
	static constexpr double CellM[6] = { 256.0, 128.0, 64.0, 32.0, 16.0, 8.0 }, Amp[6] = { 3.0, 1.8, 1.0, 0.55, 0.3, 0.15 };
	FNumpyNormal Normal(Seed);
	FDetailLayer L[6];
	for (int32 K = 0; K < 6; ++K)                                                     // the random grids are drawn one after the other from the one generator, the coarsest first
	{
		const double Ratio = CellM[K] / Geo.LandscapeQuadM;                                  // (a quad of 0 or less: no division by zero, one coarse cell per vertex)
		const int32 Step = std::isfinite(Ratio) ? static_cast<int32>(FMath::Clamp(Ratio, 1.0, 1.0e6)) : 1;
		FDetailLayer& D = L[K];
		D.Amp = Amp[K];
		D.Cells = N / Step + 3;
		D.G.SetNumUninitialized(static_cast<int64>(D.Cells) * D.Cells);
		for (float& V : D.G) V = static_cast<float>(Normal.Next());
		D.I0.SetNumUninitialized(N); D.F.SetNumUninitialized(N);
		for (int32 I = 0; I < N; ++I)
		{
			const float Idx = static_cast<float>(I) / static_cast<float>(Step);
			D.I0[I] = static_cast<int32>(Idx);
			D.F[I] = static_cast<double>(Idx) - D.I0[I];
		}
		D.Row.SetNumUninitialized(D.Cells);
	}
	TArray<float> Gy, Gx;
	Gradient(Z, N, Geo.LandscapeQuadM, Gy, Gx);
	TArray<float> Detail;
	Detail.SetNumUninitialized(static_cast<int64>(N) * N);
	for (int32 R = 0; R < N; ++R)
	{
		for (FDetailLayer& D : L)                                                     // the coarse values of this landscape row, interpolated along the rows
		{
			const float* G0 = D.G.GetData() + static_cast<int64>(D.I0[R]) * D.Cells;
			const float* G1 = G0 + D.Cells;
			for (int32 K = 0; K < D.Cells; ++K) D.Row[K] = static_cast<double>(G0[K]) * (1.0 - D.F[R]) + static_cast<double>(G1[K]) * D.F[R];
		}
		for (int32 C = 0; C < N; ++C)
		{
			const int64 I = static_cast<int64>(R) * N + C;
			float Sum = 0.0f;
			for (const FDetailLayer& D : L)
			{
				const double Layer = D.Row[D.I0[C]] * (1.0 - D.F[C]) + D.Row[D.I0[C] + 1] * D.F[C];
				Sum = static_cast<float>(static_cast<double>(Sum) + ((1.0 - std::fabs(Layer)) - 0.5) * 2.0 * D.Amp);      // ridged: sharp crests, rounded troughs; float32 sum like numpy
			}
			const float Slope = std::sqrt(Gx[I] * Gx[I] + Gy[I] * Gy[I]);                          // rise over run
			float W = (Slope - 0.08f) / 0.6f;                                                    // 0 below about 5 degrees, 1 above about 35
			W = W < 0.0f ? 0.0f : (W > 1.0f ? 1.0f : W);
			Detail[I] = Sum * W;
		}
	}
	for (int64 I = 0; I < Detail.Num(); ++I) Z[I] += Detail[I];
}

void FHtsTerrainGen::ToU16(const FHtsGeoRef& Geo, const TArray<float>& Z, TArray<uint16>& Out, int64& Clipped)
{
	Out.SetNumUninitialized(Z.Num());
	Clipped = 0;
	const float ActorZ = static_cast<float>(Geo.LandscapeActorZM), ZScale = static_cast<float>(Geo.LandscapeZScale);
	for (int64 I = 0; I < Z.Num(); ++I)
	{
		// world z (cm) = actor z + (v - 32768) * scale.z / 128, solved for v; float32 like numpy
		const float V = 32768.0f + (Z[I] - ActorZ) * 100.0f * 128.0f / ZScale;
		const float Rounded = std::nearbyint(V);
		const uint16 U = !(Rounded == Rounded) ? 0 : (Rounded < 0.0f ? 0 : (Rounded > 65535.0f ? 65535 : static_cast<uint16>(Rounded)));
		Out[I] = U;
		if (U == 0 || U == 65535) ++Clipped;
	}
}

bool FHtsTerrainGen::LoadRegionBox(const FString& RegionsFile, const FString& RegionId, int32& LatMin, int32& LatMax, int32& LonMin, int32& LonMax, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(RegionsFile, Bytes, Doc, Err)) return false;
	const FTCHARToUTF8 Id(*RegionId);
	if (!Doc.IsObject()) { Err = FString::Printf(TEXT("%s is not a regions file (a JSON object with \"regions\")"), *RegionsFile); return false; }          // RapidJSON asserts on a wrong typed access
	const auto Regions = Doc.FindMember("regions");
	if (Regions == Doc.MemberEnd() || !Regions->value.IsObject()) { Err = FString::Printf(TEXT("%s: no regions"), *RegionsFile); return false; }
	const auto One = Regions->value.FindMember(Id.Get());
	if (One == Regions->value.MemberEnd() || !One->value.IsObject()) { Err = FString::Printf(TEXT("region '%s' not found in %s"), *RegionId, *RegionsFile); return false; }
	const auto Box = One->value.FindMember("download_bbox");
	if (Box == One->value.MemberEnd() || !Box->value.IsArray() || Box->value.Size() < 4) { Err = FString::Printf(TEXT("region '%s' has no download_bbox [south, west, north, east]"), *RegionId); return false; }
	for (int32 I = 0; I < 4; ++I) if (!Box->value[I].IsNumber()) { Err = FString::Printf(TEXT("region '%s': download_bbox must be four numbers"), *RegionId); return false; }
	auto Whole = [](double V, bool bUp) { return static_cast<int32>(FMath::Clamp(bUp ? std::ceil(V) : std::floor(V), -1.0e6, 1.0e6)); };          // a box of 1e300 is not an undefined cast, LoadMosaic refuses it
	LatMin = Whole(Box->value[0].GetDouble(), false); LonMin = Whole(Box->value[1].GetDouble(), false);
	LatMax = Whole(Box->value[2].GetDouble(), true); LonMax = Whole(Box->value[3].GetDouble(), true);
	return true;
}

bool FHtsTerrainGen::Build(const FString& DemFolder, const FString& OutFolder, const FHtsGeoRef& Geo, int32 LatMin, int32 LatMax, int32 LonMin, int32 LonMax, FString& Report, FString& Err)
{
	const double T0 = FPlatformTime::Seconds();
	FHtsDemMosaic Mosaic;
	if (!LoadMosaic(DemFolder, LatMin, LatMax, LonMin, LonMax, Mosaic, Err)) return false;
	int32 DemMin = MAX_int32, DemMax = MIN_int32;
	for (const int16 V : Mosaic.Grid) { DemMin = FMath::Min<int32>(DemMin, V); DemMax = FMath::Max<int32>(DemMax, V); }
	Report = FString::Printf(TEXT("mosaic %d x %d min %d max %d voids %d (%.0f s)"), Mosaic.Rows, Mosaic.Cols, DemMin, DemMax, Mosaic.Voids, FPlatformTime::Seconds() - T0);
	const int32 Voids = Mosaic.Voids;
	TArray<float> Z;
	SampleLandscape(Mosaic, Geo, Z);
	Mosaic = FHtsDemMosaic();
	float ZMin = MAX_flt, ZMax = -MAX_flt;
	for (const float V : Z) { ZMin = FMath::Min(ZMin, V); ZMax = FMath::Max(ZMax, V); }
	Report += FString::Printf(TEXT("\ngame heights: %.1f .. %.1f m (real %.0f .. %.0f m), %.0f s"), ZMin, ZMax, ZMin * Geo.VScale, ZMax * Geo.VScale, FPlatformTime::Seconds() - T0);
	AddDetail(Geo, Z);
	ZMin = MAX_flt; ZMax = -MAX_flt;
	for (const float V : Z) { ZMin = FMath::Min(ZMin, V); ZMax = FMath::Max(ZMax, V); }
	TArray<uint16> U16;
	int64 Clipped = 0;
	ToU16(Geo, Z, U16, Clipped);
	Report += FString::Printf(TEXT("\ndetail added; heights now %.1f .. %.1f m, %lld vertices at the ends of the height range (%.0f s)"), ZMin, ZMax, Clipped, FPlatformTime::Seconds() - T0);

	const int32 N = Geo.LandscapeVerts;
	IFileManager::Get().MakeDirectory(*OutFolder, true);
	{
		const FString File = OutFolder / TEXT("kumaon_base.r16");
		const TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*File));
		if (!Ar) { Err = TEXT("cannot write ") + File; return false; }
		Ar->Serialize(U16.GetData(), U16.Num() * 2);                                          // x86: little endian, as the Unreal landscape import wants it
		if (!Ar->Close()) { Err = TEXT("cannot write ") + File; return false; }
	}
	if (!FHtsEnvGen::SaveNpy(OutFolder / TEXT("kumaon_base_z.npy"), TEXT("<f4"), N, N, Z.GetData(), Z.Num() * 4, Err)) return false;
	TArray<char> J;
	// the lines end in CR LF: the Python tool wrote the file in text mode on Windows, and the files of the maps built so far are like that
	auto Key = [&J](const char* Name, bool bFirst = false) { HtsRoadBuildIoImpl::Put(J, bFirst ? "{\r\n \"" : ",\r\n \""); HtsRoadBuildIoImpl::Put(J, Name); HtsRoadBuildIoImpl::Put(J, "\": "); };
	Key("size", true); HtsRoadBuildIoImpl::PutInt(J, N);
	Key("quad_m"); PutRepr(J, Geo.LandscapeQuadM);
	Key("corner_m"); PutRepr(J, Geo.LandscapeCornerM());
	Key("actor_z_m"); PutRepr(J, Geo.LandscapeActorZM);
	Key("zscale"); PutRepr(J, Geo.LandscapeZScale);
	Key("h_scale"); PutRepr(J, Geo.HScale);
	Key("v_scale"); PutRepr(J, Geo.VScale);
	Key("lat0"); PutRepr(J, Geo.Lat0);
	Key("lon0"); PutRepr(J, Geo.Lon0);
	Key("z_min"); PutRepr(J, ZMin);
	Key("z_max"); PutRepr(J, ZMax);
	Key("clipped_vertices"); HtsRoadBuildIoImpl::PutInt(J, Clipped);
	Key("voids_filled"); HtsRoadBuildIoImpl::PutInt(J, Voids);
	Key("source");
	HtsRoadBuildIoImpl::Put(J, TCHAR_TO_UTF8(*FString::Printf(TEXT("\"SRTM-based 1 arcsec skadi tiles (AWS Open Data elevation-tiles-prod), N%02d-N%02d E%03d-E%03d\"\r\n}"), LatMin, LatMax - 1, LonMin, LonMax - 1)));
	if (!WriteBytes(OutFolder / TEXT("kumaon_base.json"), J, Err)) return false;
	Report += FString::Printf(TEXT("\nwritten to %s (%.0f s)"), *OutFolder, FPlatformTime::Seconds() - T0);
	return true;
}
