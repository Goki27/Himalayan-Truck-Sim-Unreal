#include "HtsWorldGenCommandlet.h"

#include "Async/ParallelFor.h"
#include "HtsCarver.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/**
 * -Task=Carve [-Network=<kumaon_roads.json>] [-Base=<kumaon_base.r16>] [-Inputs=<Data/Generated folder>] [-Out=<carved.r16>] [-Oracle=<kumaon_carved.r16>] [-Threads=1]
 *             [-BaseNpy=<float32 .npy>] [-OracleNpy=<float32 .npy>]
 * Loads the road network, the natural ground and the carve inputs (lakes, rivers, ribbon pads, landmarks), carves, writes the R16 and (with -Oracle) compares it with the
 * heightmap the Python carve wrote from the same inputs. -BaseNpy / -OracleNpy take the float32 heightmaps of the Python pipeline (kumaon_base_z.npy / kumaon_carved_z.npy):
 * with them the base carries no 16-bit rounding and the carved heights can be compared in metres, which separates the port from the quantisation of the base.
 * -Threads=1 runs on one thread (the result must be the same; the CRC in the log proves it).
 */
namespace HtsCarveCommandImpl
{
	constexpr int32 TileSize = 64;

	struct FWorst
	{
		int32 Diff = 0;
		int64 Index = -1;
	};

	/** Keeps the five largest differences (ties: the lower index) of a run of vertices. */
	struct FTop5
	{
		FWorst W[5];
		void Add(int32 Diff, int64 Index)
		{
			if (Diff <= W[4].Diff && W[4].Index >= 0) return;
			int32 Slot = 4;
			W[Slot].Diff = Diff; W[Slot].Index = Index;
			while (Slot > 0 && (W[Slot].Diff > W[Slot - 1].Diff || W[Slot - 1].Index < 0))
			{
				Swap(W[Slot], W[Slot - 1]);
				--Slot;
			}
		}
	};

	void LogWorst(const TCHAR* What, const FTop5& Top, const TArray<uint16>& Ours, const TArray<uint16>& Oracle, const FHtsGeoRef& Geo)
	{
		const int32 N = Geo.LandscapeVerts;
		const uint16* const O = Ours.GetData();
		const uint16* const R = Oracle.GetData();
		for (int32 k = 0; k < 5; ++k)
		{
			if (Top.W[k].Index < 0) break;
			const int64 Idx = Top.W[k].Index;
			const int32 I = static_cast<int32>(Idx % N), J = static_cast<int32>(Idx / N);
			const double X = Geo.LandscapeCornerM() + I * Geo.LandscapeQuadM, Y = Geo.LandscapeCornerM() + J * Geo.LandscapeQuadM;
			UE_LOG(LogHtsWorldGen, Log, TEXT("  %s #%d: game (%.1f, %.1f) vertex (%d, %d)  C++ %u (%.3f m)  oracle %u (%.3f m)  diff %d"), What, k + 1, X, Y, I, J,
				static_cast<uint32>(O[Idx]), Geo.U16ToGameZ(O[Idx]), static_cast<uint32>(R[Idx]), Geo.U16ToGameZ(R[Idx]), static_cast<int32>(O[Idx]) - static_cast<int32>(R[Idx]));
		}
	}

	/** Compares two 16-bit heightmaps: max / mean difference, vertices over 2 and 8 units, a histogram, tiles holding a difference over 2, the worst five. */
	void CompareR16(const TArray<uint16>& Ours, const TArray<uint16>& Oracle, const FHtsGeoRef& Geo)
	{
		const int32 N = Geo.LandscapeVerts;
		const int32 TilesPerSide = (N + TileSize - 1) / TileSize;
		struct FRow
		{
			int64 Sum = 0, Over2 = 0, Over8 = 0, Hist[5] = { 0, 0, 0, 0, 0 };
			FTop5 Top;
		};
		TArray<FRow> Rows;
		Rows.SetNum(N);
		TArray<uint8> RowTileHit;                                                 // [row][tile column]: the row holds a difference over 2 in that tile column
		RowTileHit.Init(0, N * TilesPerSide);
		const uint16* const O = Ours.GetData();
		const uint16* const R16 = Oracle.GetData();
		ParallelFor(TEXT("HtsCompare"), N, 8, [&](int32 J)
		{
			FRow& R = Rows[J];
			uint8* const Hit = RowTileHit.GetData() + static_cast<int64>(J) * TilesPerSide;
			const int64 Base0 = static_cast<int64>(J) * N;
			for (int32 I = 0; I < N; ++I)
			{
				const int32 D = FMath::Abs(static_cast<int32>(O[Base0 + I]) - static_cast<int32>(R16[Base0 + I]));
				R.Sum += D;
				R.Hist[D == 0 ? 0 : D == 1 ? 1 : D == 2 ? 2 : D <= 8 ? 3 : 4]++;
				if (D > 2)
				{
					R.Over2++;
					Hit[I / TileSize] = 1;
				}
				if (D > 8) R.Over8++;
				if (D > 0) R.Top.Add(D, Base0 + I);
			}
		});
		int64 Sum = 0, Over2 = 0, Over8 = 0, Hist[5] = { 0, 0, 0, 0, 0 };
		FTop5 Top;
		for (const FRow& R : Rows)
		{
			Sum += R.Sum; Over2 += R.Over2; Over8 += R.Over8;
			for (int32 k = 0; k < 5; ++k) Hist[k] += R.Hist[k];
			for (int32 k = 0; k < 5; ++k)
			{
				if (R.Top.W[k].Index >= 0) Top.Add(R.Top.W[k].Diff, R.Top.W[k].Index);
			}
		}
		TArray<uint8> TileHit;
		TileHit.Init(0, TilesPerSide * TilesPerSide);
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 TI = 0; TI < TilesPerSide; ++TI)
			{
				if (RowTileHit[J * TilesPerSide + TI]) TileHit[(J / TileSize) * TilesPerSide + TI] = 1;
			}
		}
		int32 HitTiles = 0;
		for (const uint8 H : TileHit) HitTiles += H;
		const int64 Count = static_cast<int64>(N) * N;
		UE_LOG(LogHtsWorldGen, Log, TEXT("oracle compare (R16 units, 1 unit = 1.25 cm): max |diff| %d, mean |diff| %.5f, vertices with diff > 2: %lld (%.4f %%), > 8: %lld"),
			Top.W[0].Index >= 0 ? Top.W[0].Diff : 0, static_cast<double>(Sum) / Count, Over2, 100.0 * Over2 / Count, Over8);
		UE_LOG(LogHtsWorldGen, Log, TEXT("  histogram: 0: %lld, 1: %lld, 2: %lld, 3-8: %lld, > 8: %lld; within 2 units: %.4f %%; %d of %d tiles of %d x %d hold a diff > 2"),
			Hist[0], Hist[1], Hist[2], Hist[3], Hist[4], 100.0 * (Hist[0] + Hist[1] + Hist[2]) / Count, HitTiles, TilesPerSide * TilesPerSide, TileSize, TileSize);
		LogWorst(TEXT("worst"), Top, Ours, Oracle, Geo);
	}

	/** Compares the carved float heights with a float oracle (metres). */
	void CompareFloat(const TArray<float>& Ours, const TArray<float>& Oracle, const FHtsGeoRef& Geo)
	{
		const int32 N = Geo.LandscapeVerts;
		struct FRow
		{
			double Sum = 0.0, Max = 0.0;
			int64 MaxIdx = -1, Over1mm = 0, Over1cm = 0, Over10cm = 0;
		};
		TArray<FRow> Rows;
		Rows.SetNum(N);
		const float* const O = Ours.GetData();
		const float* const Rf = Oracle.GetData();
		ParallelFor(TEXT("HtsCompareF"), N, 8, [&](int32 J)
		{
			FRow& R = Rows[J];
			const int64 Base0 = static_cast<int64>(J) * N;
			for (int32 I = 0; I < N; ++I)
			{
				const double D = FMath::Abs(static_cast<double>(O[Base0 + I]) - static_cast<double>(Rf[Base0 + I]));
				R.Sum += D;
				if (D > R.Max) { R.Max = D; R.MaxIdx = Base0 + I; }
				if (D > 0.001) R.Over1mm++;
				if (D > 0.01) R.Over1cm++;
				if (D > 0.1) R.Over10cm++;
			}
		});
		double Sum = 0.0, Max = 0.0;
		int64 MaxIdx = -1, Over1mm = 0, Over1cm = 0, Over10cm = 0;
		for (const FRow& R : Rows)
		{
			Sum += R.Sum; Over1mm += R.Over1mm; Over1cm += R.Over1cm; Over10cm += R.Over10cm;
			if (R.Max > Max) { Max = R.Max; MaxIdx = R.MaxIdx; }
		}
		const int64 Count = static_cast<int64>(N) * N;
		UE_LOG(LogHtsWorldGen, Log, TEXT("float oracle compare (metres): max |diff| %.6f m, mean %.8f m, > 1 mm: %lld, > 1 cm: %lld, > 10 cm: %lld"), Max, Sum / Count, Over1mm, Over1cm, Over10cm);
		if (MaxIdx >= 0)
		{
			const int32 I = static_cast<int32>(MaxIdx % N), J = static_cast<int32>(MaxIdx / N);
			UE_LOG(LogHtsWorldGen, Log, TEXT("  largest at game (%.1f, %.1f): C++ %.6f m, oracle %.6f m"), Geo.LandscapeCornerM() + I * Geo.LandscapeQuadM, Geo.LandscapeCornerM() + J * Geo.LandscapeQuadM, O[MaxIdx], Rf[MaxIdx]);
		}
	}

	FString PathParam(const FString& Params, const TCHAR* Key, const FString& Default)
	{
		FString V;
		if (!FParse::Value(*Params, Key, V)) V = Default;
		return V.IsEmpty() ? V : FPaths::ConvertRelativePathToFull(V);
	}

	int32 CarveMain(const FString& Params)
	{
		const double T0 = FPlatformTime::Seconds();
		const FString Generated = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
		const FString NetFile = PathParam(Params, TEXT("Network="), Generated / TEXT("kumaon_roads.json"));
		const FString BaseFile = PathParam(Params, TEXT("Base="), Generated / TEXT("kumaon_base.r16"));
		const FString BaseNpy = PathParam(Params, TEXT("BaseNpy="), FString());
		const FString InputsDir = PathParam(Params, TEXT("Inputs="), Generated);
		const FString OutFile = PathParam(Params, TEXT("Out="), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_cpp.r16")));
		const FString OracleFile = PathParam(Params, TEXT("Oracle="), FString());
		const FString OracleNpy = PathParam(Params, TEXT("OracleNpy="), FString());
		int32 Threads = 0;
		FParse::Value(*Params, TEXT("Threads="), Threads);

		// the oracle is the product of the Python pipeline: never write over it, nor over the base
		if (!OracleFile.IsEmpty() && FPaths::IsSamePath(OutFile, OracleFile))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("carve: -Out and -Oracle are the same file (%s); the oracle must stay as the Python made it"), *OutFile);
			return 2;
		}
		if (FPaths::IsSamePath(OutFile, BaseFile))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("carve: -Out is the base heightmap (%s)"), *OutFile);
			return 2;
		}

		const FHtsGeoRef Geo;
		FString Error;
		FHtsRoadNetwork Net;
		if (!Net.LoadJson(NetFile, Error))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("carve: %s"), *Error);
			return 3;
		}
		FHtsCarveInputs Inputs;
		if (!Inputs.LoadDirectory(InputsDir, Error))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("carve: %s"), *Error);
			return 3;
		}
		TArray<float> BaseZ;
		const bool bBaseOk = BaseNpy.IsEmpty() ? FHtsCarver::LoadR16(BaseFile, Geo, BaseZ, Error) : FHtsCarver::LoadNpyFloat32(BaseNpy, Geo.LandscapeVerts, BaseZ, Error);
		if (!bBaseOk)
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("carve: %s"), *Error);
			return 3;
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: inputs loaded in %.2f s (base %s)"), FPlatformTime::Seconds() - T0, BaseNpy.IsEmpty() ? *BaseFile : *BaseNpy);

		FHtsCarveOptions Options;
		Options.bForceSingleThread = Threads == 1;
		Options.OpeningClearM = FParse::Param(*Params, TEXT("Opening")) ? Options.OpeningClearM : 0.0;       // the comparison with the Python carve is made without the span openings (they are not in the Python); -Opening switches them on
		FParse::Value(*Params, TEXT("Soften="), Options.SoftenPasses);
		FParse::Value(*Params, TEXT("SoftenMax="), Options.SoftenMaxM);
		FParse::Value(*Params, TEXT("SuperSample="), Options.SuperSample);
		TArray<float> CarvedZ;
		FHtsCarveStats Stats;
		if (!FHtsCarver::Carve(Net, Inputs, BaseZ, CarvedZ, Stats, Geo, Options))
		{
			return 4;
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: timings (%s): prepare %.3f s"), Options.bForceSingleThread ? TEXT("1 thread") : TEXT("all cores"), Stats.PrepareSeconds);
		for (const FHtsCarveStageTime& St : Stats.Stages)
		{
			UE_LOG(LogHtsWorldGen, Log, TEXT("carve: timings   %-20s %7.3f s"), *St.Name, St.Seconds);
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: timings   %-20s %7.3f s"), TEXT("carve total"), Stats.TotalSeconds);

		const double TConv = FPlatformTime::Seconds();
		TArray<uint16> Ours;
		FHtsCarver::ToU16(CarvedZ, Geo, Ours);
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: result crc32 %08x (R16, %d values), converted in %.2f s"), FCrc::MemCrc32(Ours.GetData(), static_cast<int32>(FMath::Min<int64>(static_cast<int64>(Ours.Num()) * 2, MAX_int32))), Ours.Num(), FPlatformTime::Seconds() - TConv);
		if (!OutFile.IsEmpty())
		{
			if (!FHtsCarver::SaveR16(OutFile, Ours, Error))
			{
				UE_LOG(LogHtsWorldGen, Error, TEXT("carve: %s"), *Error);
				return 5;
			}
			UE_LOG(LogHtsWorldGen, Log, TEXT("carve: wrote %s"), *OutFile);
		}

		if (!OracleFile.IsEmpty())
		{
			TArray<uint8> Bytes;
			const int64 Expected = static_cast<int64>(Geo.LandscapeVerts) * Geo.LandscapeVerts * 2;
			if (!FFileHelper::LoadFileToArray(Bytes, *OracleFile) || static_cast<int64>(Bytes.Num()) != Expected)
			{
				UE_LOG(LogHtsWorldGen, Error, TEXT("carve: cannot read the oracle %s (or it is not %lld bytes)"), *OracleFile, Expected);
				return 6;
			}
			TArray<uint16> Oracle;
			Oracle.SetNumUninitialized(Bytes.Num() / 2);
			FMemory::Memcpy(Oracle.GetData(), Bytes.GetData(), Bytes.Num());
			CompareR16(Ours, Oracle, Geo);
		}
		if (!OracleNpy.IsEmpty())
		{
			TArray<float> OracleF;
			if (!FHtsCarver::LoadNpyFloat32(OracleNpy, Geo.LandscapeVerts, OracleF, Error))
			{
				UE_LOG(LogHtsWorldGen, Error, TEXT("carve: %s"), *Error);
				return 6;
			}
			CompareFloat(CarvedZ, OracleF, Geo);
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("carve: done in %.1f s"), FPlatformTime::Seconds() - T0);
		return 0;
	}
}

static FHtsCommandRegistrar GHtsCarveCommandRegistrar(TEXT("Carve"), &HtsCarveCommandImpl::CarveMain);
