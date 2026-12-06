#include "HtsGeodesy.h"
#include "HtsTerrainGen.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Async/ParallelFor.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "FileHelpers.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

// -Task=FarTerrain -Dem=<folder of N..E...hgt.gz> -Lat0=<deg> -Lon0=<deg> -K0=<scale> -Out=<far_terrain.bin> [-Half=80000] [-Quad=250]
// The coarse real-height grid round a corridor level (the level's frame: x east, y south, metres) that the game turns into the far terrain mesh (Source/HimalayanTruckSim/World/Core/HtsFarTerrain.h:
// the file format is written here by hand, "HFT1", int32 N, double QuadM, X0, Y0, int16 heights; the game's Test_FarTerrain parses the real file). The projection is the corridor's own (transverse
// Mercator ground grid), heights are SRTM GL1 as they are (EGM96 metres, 1:1 like the level).
namespace
{
	int32 FarTerrainMain(const FString& Params)
	{
		FString Dem, Out;
		double Lat0 = 0, Lon0 = 0, K0 = 1.0, Half = 80000.0, Quad = 250.0;
		if (!FParse::Value(*Params, TEXT("Dem="), Dem) || !FParse::Value(*Params, TEXT("Out="), Out) || !FParse::Value(*Params, TEXT("Lat0="), Lat0) || !FParse::Value(*Params, TEXT("Lon0="), Lon0))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=FarTerrain -Dem= -Lat0= -Lon0= [-K0=] -Out= [-Half=80000] [-Quad=250]"));
			return 1;
		}
		FParse::Value(*Params, TEXT("K0="), K0);
		FParse::Value(*Params, TEXT("Half="), Half);
		FParse::Value(*Params, TEXT("Quad="), Quad);
		const int32 N = static_cast<int32>(FMath::RoundToDouble(2.0 * Half / Quad)) + 1;
		if (!(Quad >= 10.0) || !(Half >= 1000.0) || N < 2 || N > 4096 || !FMath::IsFinite(K0) || K0 < 0.99 || K0 > 1.01) { UE_LOG(LogHtsWorldGen, Error, TEXT("far terrain: Half %.0f, Quad %.1f, K0 %.6f make no grid (N %d, at most 4096)"), Half, Quad, K0, N); return 1; }
		HtsGeodesy::FTransverseMercator Tm; Tm.Lat0Deg = Lat0; Tm.Lon0Deg = Lon0; Tm.K0 = K0;
		const double X0 = -Half, Y0 = -Half;                                   // level metres: x east, y south
		// the tiles of the box: the corners and the middle of the edges, with the grid convergence a degree of margin is plenty
		double LatLo = 1e9, LatHi = -1e9, LonLo = 1e9, LonHi = -1e9;
		for (const double Fx : { -1.0, 0.0, 1.0 }) for (const double Fy : { -1.0, 0.0, 1.0 })
		{
			const FVector2d LL = Tm.Inverse(Fx * Half, -Fy * Half);
			LatLo = FMath::Min(LatLo, LL.X); LatHi = FMath::Max(LatHi, LL.X); LonLo = FMath::Min(LonLo, LL.Y); LonHi = FMath::Max(LonHi, LL.Y);
		}
		FHtsDemMosaic M; FString Err;
		const int32 LatMin = FMath::FloorToInt32(LatLo), LatMax = FMath::CeilToInt32(LatHi), LonMin = FMath::FloorToInt32(LonLo), LonMax = FMath::CeilToInt32(LonHi);
		const double T0 = FPlatformTime::Seconds();
		if (!FHtsTerrainGen::LoadMosaic(Dem, LatMin, LatMax, LonMin, LonMax, M, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("far terrain: %s"), *Err); return 3; }
		TArray<int16> Z; Z.SetNumUninitialized(static_cast<int64>(N) * N);
		ParallelFor(N, [&](int32 R)
		{
			for (int32 C = 0; C < N; ++C)
			{
				const FVector2d LL = Tm.Inverse(X0 + C * Quad, -(Y0 + R * Quad));          // level y is south, the grid's y north
				const double Row = (M.LatMax - LL.X) * 3600.0, Col = (LL.Y - M.LonMin) * 3600.0;
				const double Rc = FMath::Clamp(Row, 0.0, M.Rows - 1.001), Cc = FMath::Clamp(Col, 0.0, M.Cols - 1.001);
				const int32 R0 = static_cast<int32>(Rc), C0 = static_cast<int32>(Cc);
				const double Fr = Rc - R0, Fc = Cc - C0;
				auto At = [&](int32 Rr, int32 Cx) { return static_cast<double>(M.Grid[static_cast<int64>(Rr) * M.Cols + Cx]); };
				const double H = (At(R0, C0) * (1 - Fc) + At(R0, C0 + 1) * Fc) * (1 - Fr) + (At(R0 + 1, C0) * (1 - Fc) + At(R0 + 1, C0 + 1) * Fc) * Fr;
				Z[static_cast<int64>(R) * N + C] = static_cast<int16>(FMath::Clamp(FMath::RoundToInt32(H), -500, 9000));
			}
		});
		TArray<uint8> B; B.SetNumUninitialized(32 + static_cast<int64>(Z.Num()) * 2);
		FMemory::Memcpy(B.GetData(), "HFT1", 4);
		const int32 N32 = N; FMemory::Memcpy(B.GetData() + 4, &N32, 4);
		FMemory::Memcpy(B.GetData() + 8, &Quad, 8); FMemory::Memcpy(B.GetData() + 16, &X0, 8); FMemory::Memcpy(B.GetData() + 24, &Y0, 8);
		FMemory::Memcpy(B.GetData() + 32, Z.GetData(), static_cast<int64>(Z.Num()) * 2);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Out), true);
		if (!FFileHelper::SaveArrayToFile(B, *Out)) { UE_LOG(LogHtsWorldGen, Error, TEXT("far terrain: cannot write %s"), *Out); return 4; }
		int16 Lo = MAX_int16, Hi = MIN_int16; for (const int16 V : Z) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); }
		UE_LOG(LogHtsWorldGen, Log, TEXT("far terrain: %d x %d at %.0f m (%.0f km a side), tiles N%d..%d E%d..%d, heights %d .. %d m, %.1f s -> %s"), N, N, Quad, 2.0 * Half / 1000.0, LatMin, LatMax, LonMin, LonMax, Lo, Hi, FPlatformTime::Seconds() - T0, *Out);
		return 0;
	}

	/** -Task=FarTerrainMaterial: /Game/HimalayanTruckSim/Materials/Far/M_HTS_FarTerrain, a lit material whose base colour is the mesh's vertex colour (rough, no specular). Made once, kept when it exists. */
	int32 FarTerrainMaterialMain(const FString&)
	{
		const FString Long = TEXT("/Game/HimalayanTruckSim/Materials/Far/M_HTS_FarTerrain");
		if (FPackageName::DoesPackageExist(Long)) { UE_LOG(LogHtsWorldGen, Log, TEXT("far terrain material: exists, kept")); return 0; }
		UPackage* Pkg = CreatePackage(*Long);
		UMaterial* M = NewObject<UMaterial>(Pkg, TEXT("M_HTS_FarTerrain"), RF_Public | RF_Standalone | RF_Transactional);
		UMaterialExpressionVertexColor* V = NewObject<UMaterialExpressionVertexColor>(M);
		UMaterialExpressionConstant* Rough = NewObject<UMaterialExpressionConstant>(M); Rough->R = 1.0f;
		UMaterialExpressionConstant* Spec = NewObject<UMaterialExpressionConstant>(M); Spec->R = 0.0f;
		M->GetExpressionCollection().AddExpression(V); M->GetExpressionCollection().AddExpression(Rough); M->GetExpressionCollection().AddExpression(Spec);
		UMaterialEditorOnlyData* E = M->GetEditorOnlyData();
		E->BaseColor.Connect(0, V); E->Roughness.Connect(0, Rough); E->Specular.Connect(0, Spec);
		M->TwoSided = true;                  // the winding is checked in game; two sided so a flipped triangle is still ground
		M->PreEditChange(nullptr); M->PostEditChange(); M->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(M);
		TArray<UPackage*> ToSave; ToSave.Add(Pkg);
		if (!UEditorLoadingAndSavingUtils::SavePackages(ToSave, false)) { UE_LOG(LogHtsWorldGen, Error, TEXT("far terrain material: cannot save")); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("far terrain material: made %s"), *Long);
		return 0;
	}

	FHtsCommandRegistrar GFarTerrain(TEXT("FarTerrain"), &FarTerrainMain);
	FHtsCommandRegistrar GFarTerrainMaterial(TEXT("FarTerrainMaterial"), &FarTerrainMaterialMain);
}
