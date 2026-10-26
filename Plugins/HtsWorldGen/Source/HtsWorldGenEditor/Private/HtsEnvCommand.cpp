#include "HtsBuildingInputFiles.h"
#include "HtsCarver.h"
#include "HtsEnvGen.h"
#include "HtsOsmBridgeFile.h"
#include "HtsOsmLayerExtract.h"
#include "HtsRoadBuild.h"
#include "HtsTerrainGen.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenSettings.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

#include <cmath>

/**
 * -Task=BuildEnv -Roads=<kumaon_roads_prepared.json> -R16=<carved.r16> [-Steps=biome,ground,forest,rocks] [-Base=<kumaon_base_z.npy>] [-Gen=<Data/Generated/region>] [-Regions=<Data/Regions/region>]
 *                [-Villages=<villages_instances.json>] [-Out=<folder>] [-Conifer=190] [-Broadleaf=150] [-NoHimalayanTrees] [-Big=6] [-Small=34] [-Res=4096]
 * The environment data of a map in C++ (the producer's rule: no Python): Out/kumaon_biome.png, kumaon_ground.png, forest/forest_<i>_<j>.json, rocks/rocks_<big|small>_<i>_<j>.json and the reports.
 * Replaces r16_to_npy.py + build_biome.py + build_ground.py + build_forest.py + build_rocks.py of Tools/kumaon (the chain scratch/env_after_roads2.sh).
 * -Task=EnvSelfTest [-Work=<folder>]: the unit, integration and break tests on small synthetic landscapes.
 * -Task=EnvCompare -RefGen=<folder> -NewGen=<folder> [-RefForest=<folder> -NewForest=<folder>] [-RefRocks=<folder> -NewRocks=<folder>]: the output of this code against the output of the Python tools.
 */
namespace
{
	bool SavePng(const FHtsEnvImage& Img, const FString& File, FString& Err)
	{
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> W = Module.CreateImageWrapper(EImageFormat::PNG);
		if (!W.IsValid() || !W->SetRaw(Img.Px.GetData(), Img.Px.Num(), Img.W, Img.H, ERGBFormat::RGBA, 8)) { Err = TEXT("the PNG writer refused the image ") + File; return false; }
		const TArray64<uint8>& Data = W->GetCompressed(0);
		if (Data.Num() == 0) { Err = TEXT("the PNG writer made nothing for ") + File; return false; }
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveArrayToFile(Data, *File)) { Err = TEXT("cannot write ") + File; return false; }
		return true;
	}

	bool LoadPng(const FString& File, FHtsEnvImage& Img, FString& Err)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = TEXT("cannot read ") + File; return false; }
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> W = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!W.IsValid() || !W->SetCompressed(Bytes.GetData(), Bytes.Num()) || !W->GetRaw(ERGBFormat::RGBA, 8, Raw)) { Err = File + TEXT(" is not a PNG that can be read"); return false; }
		Img.W = W->GetWidth(); Img.H = W->GetHeight(); Img.C = 4;
		Img.Px.SetNumUninitialized(static_cast<int32>(Raw.Num()));
		FMemory::Memcpy(Img.Px.GetData(), Raw.GetData(), Raw.Num());
		return true;
	}

	/** Writes the blocks of a run as <Prefix><i>_<j>.json after the old files of that kind were removed. */
	bool WriteBlocks(const FHtsEnvInstances& In, const FString& Folder, const FString& Prefix, FString& Err)
	{
		IFileManager::Get().MakeDirectory(*Folder, true);
		TArray<FString> Old;
		IFileManager::Get().FindFiles(Old, *(Folder / (Prefix + TEXT("*.json"))), true, false);
		for (const FString& F : Old) IFileManager::Get().Delete(*(Folder / F));
		for (const TPair<FIntPoint, FHtsInstanceFile>& B : In.Blocks)
			if (!FHtsEnvGen::SaveBlock(B.Value, Folder / FString::Printf(TEXT("%s%d_%d.json"), *Prefix, B.Key.X, B.Key.Y), Err)) return false;
		return true;
	}

	FString PerMeshJson(const FHtsEnvInstances& In)
	{
		TArray<FString> Names;
		In.PerMesh.GetKeys(Names);
		Names.Sort();
		FString S;
		for (const FString& N : Names) S += FString::Printf(TEXT("%s\"%s\": %lld"), S.IsEmpty() ? TEXT("") : TEXT(", "), *N, In.PerMesh[N]);
		return S;
	}

	int32 BuildEnvMain(const FString& Params)
	{
		const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
		FString Gen = Settings ? Settings->GeneratedFolder() : FString(), Regions = Settings ? Settings->RegionsFolder() : FString();
		FString Roads, R16, Base, Villages, Out, Steps = TEXT("biome,ground,forest,rocks");
		FParse::Value(*Params, TEXT("Gen="), Gen);
		FParse::Value(*Params, TEXT("Regions="), Regions);
		FParse::Value(*Params, TEXT("Roads="), Roads);
		FParse::Value(*Params, TEXT("R16="), R16);
		FParse::Value(*Params, TEXT("Base="), Base);
		FParse::Value(*Params, TEXT("Villages="), Villages);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Steps="), Steps);
		if (Out.IsEmpty()) Out = Gen;
		if (Base.IsEmpty()) Base = Gen / TEXT("kumaon_base_z.npy");
		if (Villages.IsEmpty()) Villages = Regions / TEXT("villages_instances.json");
		if (Roads.IsEmpty()) Roads = Gen / TEXT("kumaon_roads_prepared.json");
		if (R16.IsEmpty()) R16 = Gen / TEXT("kumaon_carved.r16");
		FHtsForestOptions Forest;
		FHtsRockOptions Rocks;
		int32 Res = 4096;
		FParse::Value(*Params, TEXT("Conifer="), Forest.ConiferPerHa);
		FParse::Value(*Params, TEXT("Broadleaf="), Forest.BroadleafPerHa);
		if (FParse::Param(*Params, TEXT("NoHimalayanTrees"))) Forest.bHimalayanSpecies = false;          // the forest of 2026-10-24 tree for tree (no deodar, no hemlock)
		FParse::Value(*Params, TEXT("Big="), Rocks.BigPerHa);
		FParse::Value(*Params, TEXT("Small="), Rocks.SmallPerKm);
		FParse::Value(*Params, TEXT("Res="), Res);
		TArray<FString> Step;
		Steps.ParseIntoArray(Step, TEXT(","));
		const bool bBiome = Step.Contains(TEXT("biome")), bGround = Step.Contains(TEXT("ground")), bForest = Step.Contains(TEXT("forest")), bRocks = Step.Contains(TEXT("rocks"));
		if (!bBiome && !bGround && !bForest && !bRocks) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: -Steps=<biome,ground,forest,rocks> names no known step: %s"), *Steps); return 2; }

		const double T0 = FPlatformTime::Seconds();
		FString Err;
		FHtsEnvTerrain Terrain;
		if (!Terrain.Load(R16, (bBiome || bGround) ? Base : FString(), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: %s"), *Err); return 3; }
		FHtsEnvLayers Layers;
		Layers.Res = Res;
		if (!Layers.LoadAll(Roads, Gen, Villages, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: %s"), *Err); return 3; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("env: heights %s, %d roads, %d junctions, %d places, land cover %s, %d rivers, %d lakes, %d houses, %d landmarks (%.0f s)"), *R16, Layers.Roads.Roads.Num(), Layers.Roads.Junctions.Num(), Layers.Places.Num(),
			Layers.LandCover.Num() ? TEXT("yes") : TEXT("no"), Layers.Rivers.Num(), Layers.Lakes.Num(), Layers.Houses.Num(), Layers.Landmarks.Num(), FPlatformTime::Seconds() - T0);

		FHtsEnvImage Biome, Ground;
		FString Report;
		if (bBiome)
		{
			if (!FHtsEnvGen::Biome(Terrain, Layers, Biome, Report, Err) || !SavePng(Biome, Out / TEXT("kumaon_biome.png"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: biome: %s"), *Err); return 4; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("env: %s"), *Report);
		}
		if (bGround)
		{
			if (!FHtsEnvGen::Ground(Terrain, Layers, Ground, Report, Err) || !SavePng(Ground, Out / TEXT("kumaon_ground.png"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: ground: %s"), *Err); return 4; }
			UE_LOG(LogHtsWorldGen, Log, TEXT("env: %s"), *Report);
		}
		if (bForest)
		{
			if (!bBiome && !LoadPng(Out / TEXT("kumaon_biome.png"), Biome, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: forest needs the biome texture: %s"), *Err); return 4; }
			const double T1 = FPlatformTime::Seconds();
			FHtsEnvInstances Trees;
			if (!FHtsEnvGen::Forest(Terrain, Layers, Biome, Forest, Trees, Err) || !WriteBlocks(Trees, Out / TEXT("forest"), TEXT("forest_"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: forest: %s"), *Err); return 4; }
			int64 Con = 0, Bro = 0;
			for (const TPair<FString, int64>& P : Trees.PerMesh) (P.Key.StartsWith(TEXT("CO_")) ? Con : Bro) += P.Value;
			const double Half = Terrain.Geo.LandscapeExtentM() * 0.5, Texel = 2.0 * Half / Res;
			int64 Treed = 0;
			for (int32 I = 0; I < Trees.Hist.Num() / 2; ++I) Treed += (Trees.Hist[I * 2] + Trees.Hist[I * 2 + 1]) > 0 ? 1 : 0;
			FString J = FString::Printf(TEXT("{\n \"trees\": %lld,\n \"files\": %d,\n \"per_mesh\": {%s},\n \"cell_m\": %.1f,\n \"block_m\": %.1f,\n \"stems_per_ha_conifer_target\": %.1f,\n \"stems_per_ha_broadleaf_target\": %.1f,\n \"r16\": \"%s\",\n \"treed_16m_texels_ha\": %.0f,\n \"seconds\": %.0f\n}\n"),
				Trees.Total, Trees.Blocks.Num(), *PerMeshJson(Trees), Forest.CellM, Forest.BlockM, Forest.ConiferPerHa, Forest.BroadleafPerHa, *R16.Replace(TEXT("\\"), TEXT("/")), Treed * (4 * Texel) * (4 * Texel) / 10000.0, FPlatformTime::Seconds() - T1);
			FFileHelper::SaveStringToFile(J, *(Out / TEXT("forest_report.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			FHtsEnvImage Preview;
			const int32 HRes = Res / 4;
			Preview.Init(HRes, HRes, 4);
			for (int32 I = 0; I < HRes * HRes; ++I)
			{
				Preview.Px[I * 4] = static_cast<uint8>(FMath::Min(255, Trees.Hist[I * 2] * 40)); Preview.Px[I * 4 + 1] = static_cast<uint8>(FMath::Min(255, Trees.Hist[I * 2 + 1] * 40)); Preview.Px[I * 4 + 2] = 12; Preview.Px[I * 4 + 3] = 255;
			}
			SavePng(Preview, Out / TEXT("forest_preview.png"), Err);
			UE_LOG(LogHtsWorldGen, Log, TEXT("env: %lld trees in %d files (%lld conifer, %lld broadleaf), %.0f s"), Trees.Total, Trees.Blocks.Num(), Con, Bro, FPlatformTime::Seconds() - T1);
		}
		if (bRocks)
		{
			if (!bGround && !LoadPng(Out / TEXT("kumaon_ground.png"), Ground, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("env: rocks need the ground texture: %s"), *Err); return 4; }
			const double T1 = FPlatformTime::Seconds();
			FHtsEnvInstances Big, Small;
			if (!FHtsEnvGen::Rocks(Terrain, Layers, Ground, Rocks, Big, Small, Err) || !WriteBlocks(Big, Out / TEXT("rocks"), TEXT("rocks_big_"), Err) || !WriteBlocks(Small, Out / TEXT("rocks"), TEXT("rocks_small_"), Err))
			{ UE_LOG(LogHtsWorldGen, Error, TEXT("env: rocks: %s"), *Err); return 4; }
			FHtsEnvInstances All;
			All.PerMesh = Big.PerMesh;
			for (const TPair<FString, int64>& P : Small.PerMesh) All.PerMesh.FindOrAdd(P.Key) += P.Value;
			FString J = FString::Printf(TEXT("{\n \"rocks\": %lld,\n \"files\": %d,\n \"per_mesh\": {%s},\n \"seconds\": %.0f\n}\n"), Big.Total + Small.Total, Big.Blocks.Num() + Small.Blocks.Num(), *PerMeshJson(All), FPlatformTime::Seconds() - T1);
			FFileHelper::SaveStringToFile(J, *(Out / TEXT("rocks_report.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogHtsWorldGen, Log, TEXT("env: %lld rocks in %d files (%lld big, %lld small), %.0f s"), Big.Total + Small.Total, Big.Blocks.Num() + Small.Blocks.Num(), Big.Total, Small.Total, FPlatformTime::Seconds() - T1);
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("env: done in %.0f s"), FPlatformTime::Seconds() - T0);
		return 0;
	}

	int32 EnvSelfTestMain(const FString& Params)
	{
		FString Work;
		FParse::Value(*Params, TEXT("Work="), Work);
		if (Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsEnvSelfTest");
		FString Report;
		const bool bOk = HtsEnvTest::RunSelfTest(Work, Report);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
		return bOk ? 0 : 5;
	}

	// ---------------------------------------------------------------------------------------------------- the comparison with the Python output
	struct FDiff { int64 Same = 0, One = 0, More = 0, MaxD = 0; double SumAbs = 0.0; };

	bool ComparePng(const FString& Ref, const FString& New, const TCHAR* Name, int32& Exit)
	{
		FHtsEnvImage A, B;
		FString Err;
		if (!LoadPng(Ref, A, Err) || !LoadPng(New, B, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare %s: %s"), Name, *Err); Exit = 3; return false; }
		if (A.W != B.W || A.H != B.H) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare %s: sizes %d x %d and %d x %d differ"), Name, A.W, A.H, B.W, B.H); Exit = 5; return false; }
		const TCHAR* Ch[4] = { TEXT("R"), TEXT("G"), TEXT("B"), TEXT("A") };
		bool bOk = true;
		for (int32 C = 0; C < 4; ++C)
		{
			FDiff D;
			for (int32 I = 0; I < A.W * A.H; ++I)
			{
				const int32 Delta = FMath::Abs(static_cast<int32>(A.Px[I * 4 + C]) - static_cast<int32>(B.Px[I * 4 + C]));
				if (Delta == 0) ++D.Same; else if (Delta == 1) ++D.One; else ++D.More;
				D.MaxD = FMath::Max<int64>(D.MaxD, Delta);
				D.SumAbs += Delta;
			}
			const double N = static_cast<double>(A.W) * A.H;
			const bool bGood = (D.Same + D.One) / N >= 0.999;
			bOk &= bGood;
			UE_LOG(LogHtsWorldGen, Log, TEXT("compare %s %s: identical %.4f %%, off by one %.4f %%, more %.4f %% (max %lld), mean difference %.5f -> %s"), Name, Ch[C], 100.0 * D.Same / N, 100.0 * D.One / N, 100.0 * D.More / N, D.MaxD, D.SumAbs / N, bGood ? TEXT("same") : TEXT("DIFFERENT"));
		}
		if (!bOk) Exit = 5;
		return bOk;
	}

	/** Every instance of a folder of block files as "mesh x y" (two decimals) -> the rest of the numbers. */
	bool LoadAllInstances(const FString& Folder, const FString& Prefix, TMap<FString, TArray<double>>& Out, FString& Err)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Folder / (Prefix + TEXT("*.json"))), true, false);
		Files.Sort();
		if (Files.Num() == 0) { Err = FString::Printf(TEXT("no %s*.json in %s"), *Prefix, *Folder); return false; }
		for (const FString& F : Files)
		{
			FHtsInstanceFile I;
			if (!I.Load(Folder / F, Err)) return false;
			for (int32 M = 0; M < I.MeshCount(); ++M) if (I.Stride[M] < 5) { Err = FString::Printf(TEXT("%s: %s has %d numbers per instance, the block files of trees and rocks have 7"), *F, *I.Names[M], I.Stride[M]); return false; }
			for (int32 M = 0; M < I.MeshCount(); ++M)
				for (int32 K = 0; K + I.Stride[M] <= I.Data[M].Num(); K += I.Stride[M])
				{
					const double* P = &I.Data[M][K];
					Out.Add(FString::Printf(TEXT("%s %.2f %.2f"), *I.Names[M], P[0], P[1]), TArray<double>(P + 2, I.Stride[M] - 2));
				}
		}
		return true;
	}

	/** Species = mesh name prefixes that the new output may have instead of a pine or spruce of the reference at the same place (the Himalayan conifers: CO_Deodar_, CO_Hemlock_): each one must stand where a CO_Pine_ or CO_Spruce_ stood, at the same height and yaw; every other difference counts. */
	bool CompareInstances(const FString& RefDir, const FString& NewDir, const FString& Prefix, const TCHAR* Name, int32& Exit, const TArray<FString>& Species = TArray<FString>())
	{
		TMap<FString, TArray<double>> A, B;
		FString Err;
		if (!LoadAllInstances(RefDir, Prefix, A, Err) || !LoadAllInstances(NewDir, Prefix, B, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare %s: %s"), Name, *Err); Exit = 3; return false; }
		int64 Both = 0, OnlyA = 0, OnlyB = 0, ZOff = 0;
		double MaxZ = 0.0, MaxYaw = 0.0, MaxS = 0.0;
		for (const TPair<FString, TArray<double>>& P : A)
		{
			if (const TArray<double>* Q = B.Find(P.Key))
			{
				++Both;
				MaxZ = FMath::Max(MaxZ, FMath::Abs(P.Value[0] - (*Q)[0]));
				MaxYaw = FMath::Max(MaxYaw, FMath::Abs(P.Value[1] - (*Q)[1]));
				MaxS = FMath::Max(MaxS, FMath::Abs(P.Value[2] - (*Q)[2]));
				ZOff += FMath::Abs(P.Value[0] - (*Q)[0]) > 0.02 ? 1 : 0;
			}
			else ++OnlyA;
		}
		for (const TPair<FString, TArray<double>>& P : B) if (!A.Contains(P.Key)) ++OnlyB;
		int64 Swapped = 0;
		if (Species.Num() > 0)
		{
			TMap<FString, TPair<FString, const TArray<double>*>> RefByPlace;                 // place "x y" -> (mesh, numbers) of the reference trees that the new output does not have
			for (const TPair<FString, TArray<double>>& P : A)
				if (!B.Contains(P.Key)) { FString M, Rest; P.Key.Split(TEXT(" "), &M, &Rest); RefByPlace.Add(Rest, TPair<FString, const TArray<double>*>(M, &P.Value)); }
			for (const TPair<FString, TArray<double>>& P : B)
			{
				if (A.Contains(P.Key)) continue;
				FString M, Rest; P.Key.Split(TEXT(" "), &M, &Rest);
				bool bNew = false;
				for (const FString& S : Species) bNew |= M.StartsWith(S);
				const TPair<FString, const TArray<double>*>* R = bNew ? RefByPlace.Find(Rest) : nullptr;
				if (R && (R->Key.StartsWith(TEXT("CO_Pine_")) || R->Key.StartsWith(TEXT("CO_Spruce_"))) && FMath::Abs((*R->Value)[0] - P.Value[0]) <= 0.02 && FMath::Abs((*R->Value)[1] - P.Value[1]) <= 0.02) { ++Swapped; RefByPlace.Remove(Rest); }
			}
			OnlyA -= Swapped; OnlyB -= Swapped; Both += Swapped;          // a swapped tree counts as the same tree
		}
		const double Larger = FMath::Max<double>(A.Num(), B.Num());
		const bool bOk = Larger > 0 && Both / Larger >= 0.999;
		UE_LOG(LogHtsWorldGen, Log, TEXT("compare %s: reference %d, new %d, same mesh and place %lld (%.4f %%), only in reference %lld, only in new %lld; of the same: height differs by more than 2 cm in %lld (max %.3f m), yaw max %.2f, scale max %.2f -> %s"),
			Name, A.Num(), B.Num(), Both, 100.0 * Both / FMath::Max(1.0, Larger), OnlyA, OnlyB, ZOff, MaxZ, MaxYaw, MaxS, bOk ? TEXT("same") : TEXT("DIFFERENT"));
		if (Species.Num() > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("compare %s: %lld trees are a Himalayan conifer instead of the pine or spruce of the reference (same place, height, yaw); the %lld that remain only in one side are real differences"), Name, Swapped, OnlyA + OnlyB);
		if (!bOk) Exit = 5;
		return bOk;
	}

	int32 EnvCompareMain(const FString& Params)
	{
		FString RefGen, NewGen, RefForest, NewForest, RefRocks, NewRocks;
		FParse::Value(*Params, TEXT("RefGen="), RefGen);
		FParse::Value(*Params, TEXT("NewGen="), NewGen);
		FParse::Value(*Params, TEXT("RefForest="), RefForest);
		FParse::Value(*Params, TEXT("NewForest="), NewForest);
		FParse::Value(*Params, TEXT("RefRocks="), RefRocks);
		FParse::Value(*Params, TEXT("NewRocks="), NewRocks);
		int32 Exit = 0;
		if (!RefGen.IsEmpty() && !NewGen.IsEmpty())
		{
			if (FPaths::FileExists(RefGen / TEXT("kumaon_biome.png")) && FPaths::FileExists(NewGen / TEXT("kumaon_biome.png"))) ComparePng(RefGen / TEXT("kumaon_biome.png"), NewGen / TEXT("kumaon_biome.png"), TEXT("biome"), Exit);
			if (FPaths::FileExists(RefGen / TEXT("kumaon_ground.png")) && FPaths::FileExists(NewGen / TEXT("kumaon_ground.png"))) ComparePng(RefGen / TEXT("kumaon_ground.png"), NewGen / TEXT("kumaon_ground.png"), TEXT("ground"), Exit);
		}
		TArray<FString> Species;
		FString SpeciesText;
		if (FParse::Value(*Params, TEXT("Species="), SpeciesText)) SpeciesText.ParseIntoArray(Species, TEXT("+"));          // -Species=CO_Deodar_+CO_Hemlock_ (a comma ends an engine argument)
		if (!RefForest.IsEmpty() && !NewForest.IsEmpty()) CompareInstances(RefForest, NewForest, TEXT("forest_"), TEXT("forest"), Exit, Species);
		if (!RefRocks.IsEmpty() && !NewRocks.IsEmpty())
		{
			CompareInstances(RefRocks, NewRocks, TEXT("rocks_big_"), TEXT("rocks big"), Exit);
			CompareInstances(RefRocks, NewRocks, TEXT("rocks_small_"), TEXT("rocks small"), Exit);
		}
		return Exit;
	}

	/**
	 * -Task=BuildLandCover -Raw=<landcover.json of the OpenStreetMap extract> -Out=<Data/Generated/region> (-Regions=<regions.json> -Region=<id> | -Lat0=<> -Lon0=<>) [-Res=4096]
	 * The land cover raster (kumaon_landcover.npy and kumaon_landcover.json with the share of each class); replaces Tools/kumaon/build_landcover.py. The frame of the map has to be given: the Kumaon centre is
	 * not assumed (the first dev runs of a region used it by mistake, I113).
	 */
	int32 BuildLandCoverMain(const FString& Params)
	{
		FString Raw, Out, RegionsFile, Region;
		int32 Res = 4096;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Raw="), Raw);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		FParse::Value(*Params, TEXT("Res="), Res);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Raw.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())) || Res < 8)
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildLandCover -Raw=<landcover.json> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=) [-Res=4096]"));
			return 2;
		}
		const double T0 = FPlatformTime::Seconds();
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landcover: %s"), *Err); return 3; }
		Geo.Update();
		TArray<FHtsLandPoly> Polys;
		if (!FHtsEnvGen::LoadLandCover(Raw, Geo, Res, Polys, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landcover: %s"), *Err); return 3; }
		static const TCHAR* Names[8] = { TEXT("not mapped"), TEXT("forest"), TEXT("scrub"), TEXT("grass"), TEXT("farmland"), TEXT("built-up"), TEXT("bare"), TEXT("wetland") };
		int64 Count[8] = {};
		for (const FHtsLandPoly& P : Polys) ++Count[FMath::Clamp(P.Class, 0, 7)];
		UE_LOG(LogHtsWorldGen, Log, TEXT("landcover: %d polygons inside the landscape (%.0f s): forest %lld, scrub %lld, grass %lld, farmland %lld, built-up %lld, bare %lld, wetland %lld"), Polys.Num(), FPlatformTime::Seconds() - T0, Count[1], Count[2], Count[3], Count[4], Count[5], Count[6], Count[7]);
		TArray<uint8> Img;
		FHtsEnvGen::PaintLandCover(Polys, Res, Img);
		if (!FHtsEnvGen::SaveNpyU8(Out / TEXT("kumaon_landcover.npy"), Res, Img, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landcover: %s"), *Err); return 4; }
		int64 Cls[8] = {};
		for (uint8 V : Img) ++Cls[V & 7];
		FString J = TEXT("{\n");
		for (int32 C = 0; C < 8; ++C)
		{
			const double Share = std::nearbyint(static_cast<double>(Cls[C]) / Img.Num() * 10000.0) / 10000.0;
			FString Num = FString::Printf(TEXT("%.4f"), Share);
			while (Num.EndsWith(TEXT("0")) && !Num.EndsWith(TEXT(".0"))) Num.LeftChopInline(1);          // the way Python prints a rounded float
			J += FString::Printf(TEXT(" \"%s\": %s%s\n"), Names[C], *Num, C < 7 ? TEXT(",") : TEXT(""));
		}
		J += TEXT("}");
		FFileHelper::SaveStringToFile(J, *(Out / TEXT("kumaon_landcover.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogHtsWorldGen, Log, TEXT("landcover: raster %d^2 written to %s (%.0f s)"), Res, *Out, FPlatformTime::Seconds() - T0);
		return 0;
	}

	/**
	 * -Task=BuildWater -Raw=<water.json of the OpenStreetMap extract> -Base=<kumaon_base_z.npy> -Out=<Data/Generated/region> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)
	 * Rivers and lakes of the map (kumaon_rivers.json, kumaon_lakes.json); replaces Tools/kumaon/build_rivers.py and build_lakes.py. The frame of the map has to be given.
	 */
	int32 BuildWaterMain(const FString& Params)
	{
		FString Raw, Base, Out, RegionsFile, Region;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Raw="), Raw);
		FParse::Value(*Params, TEXT("Base="), Base);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Raw.IsEmpty() || Base.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildWater -Raw=<water.json> -Base=<kumaon_base_z.npy> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)"));
			return 2;
		}
		const double T0 = FPlatformTime::Seconds();
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("water: %s"), *Err); return 3; }
		Geo.Update();
		TArray<float> Z;
		if (!FHtsCarver::LoadNpyFloat32(Base, Geo.LandscapeVerts, Z, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("water: %s"), *Err); return 3; }
		TArray<FHtsRiver> Rivers;
		TArray<FHtsLake> Lakes;
		if (!FHtsEnvGen::BuildRivers(Raw, Geo, Z, Rivers, Err) || !FHtsEnvGen::BuildLakes(Raw, Geo, Z, Lakes, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("water: %s"), *Err); return 3; }
		if (!FHtsEnvGen::SaveRiversJson(Rivers, Out / TEXT("kumaon_rivers.json"), Err) || !FHtsEnvGen::SaveLakesJson(Lakes, Out / TEXT("kumaon_lakes.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("water: %s"), *Err); return 4; }
		double Km = 0.0;
		for (const FHtsRiver& R : Rivers) for (int32 I = 1; I < R.Pts.Num(); ++I) Km += std::hypot(R.Pts[I].X - R.Pts[I - 1].X, R.Pts[I].Y - R.Pts[I - 1].Y);
		FString Big;
		for (int32 I = 0; I < FMath::Min(8, Lakes.Num()); ++I) Big += FString::Printf(TEXT("%s%s %.0f ha"), I ? TEXT(", ") : TEXT(""), Lakes[I].Name.IsEmpty() ? TEXT("?") : *Lakes[I].Name, Lakes[I].AreaHa);
		UE_LOG(LogHtsWorldGen, Log, TEXT("water: %d river splines, %.1f km game; %d lakes; largest: %s (%.0f s)"), Rivers.Num(), Km / 1000.0, Lakes.Num(), *Big, FPlatformTime::Seconds() - T0);
		return 0;
	}

	/**
	 * -Task=BuildHeightmap -Dem=<Data/Raw/dem> -Out=<Data/Generated/region> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0= -Box=<latMin,latMax,lonMin,lonMax>) [-Box=...]
	 * The terrain of the map: SRTM tiles -> kumaon_base.r16, kumaon_base_z.npy, kumaon_base.json; replaces Tools/kumaon/build_heightmap.py (the preview picture is not made). The box of tiles comes from the
	 * download_bbox of the region unless -Box is given; without a region the frame has to be given (-Lat0 -Lon0 -Box), no map centre is assumed.
	 */
	int32 BuildHeightmapMain(const FString& Params)
	{
		FString Dem, Out, RegionsFile, Region, BoxText;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Dem="), Dem);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		FParse::Value(*Params, TEXT("Box="), BoxText, false);                                  // not stopping at the commas
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		const bool bRegion = !RegionsFile.IsEmpty() && !Region.IsEmpty();
		if (Dem.IsEmpty() || Out.IsEmpty() || (!bFrame && !bRegion) || (!bRegion && BoxText.IsEmpty()))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildHeightmap -Dem=<folder of N28E078.hgt.gz ...> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0= -Box=<latMin,latMax,lonMin,lonMax>) [-Box=...]"));
			return 2;
		}
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("heightmap: %s"), *Err); return 3; }
		Geo.Update();
		int32 LatMin = 0, LatMax = 0, LonMin = 0, LonMax = 0;
		if (!BoxText.IsEmpty())
		{
			TArray<FString> P;
			BoxText.ParseIntoArray(P, TEXT(","));
			if (P.Num() != 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("heightmap: -Box needs four whole degrees: latMin,latMax,lonMin,lonMax")); return 2; }
			LatMin = FCString::Atoi(*P[0]); LatMax = FCString::Atoi(*P[1]); LonMin = FCString::Atoi(*P[2]); LonMax = FCString::Atoi(*P[3]);
		}
		else if (!FHtsTerrainGen::LoadRegionBox(RegionsFile, Region, LatMin, LatMax, LonMin, LonMax, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("heightmap: %s"), *Err); return 3; }
		FString Report;
		const bool bOk = FHtsTerrainGen::Build(Dem, Out, Geo, LatMin, LatMax, LonMin, LonMax, Report, Err);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("heightmap: %s"), *L);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("heightmap: %s"), *Err); return 4; }
		return 0;
	}

	/**
	 * -Task=BuildOsmLayers -Out=<Data/Raw/osm/region> (-Regions=<regions.json> -Region=<id> [-PbfFolder=<Data/Raw/osm/geofabrik>] | -Pbf=<a.osm.pbf,b.osm.pbf> -Bbox=<S,W,N,E> [-Names=<a|b|c>]) [-Pbf= -Bbox= to override the region]
	 * The layers other than the roads (water.json, landcover.json, places.json, pois.json, buildings.npz, admin.json); replaces Tools/osm/pbf_extract.py --no-roads (ExtractOsm makes the roads).
	 */
	int32 BuildOsmLayersMain(const FString& Params)
	{
		FString Out, RegionsFile, Region, PbfFolder, PbfList, BoxText, NameList;
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		FParse::Value(*Params, TEXT("PbfFolder="), PbfFolder);
		FParse::Value(*Params, TEXT("Pbf="), PbfList, false);
		FParse::Value(*Params, TEXT("Bbox="), BoxText, false);
		FParse::Value(*Params, TEXT("Names="), NameList, false);
		const bool bRegion = !RegionsFile.IsEmpty() && !Region.IsEmpty();
		if (Out.IsEmpty() || (!bRegion && (PbfList.IsEmpty() || BoxText.IsEmpty())))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildOsmLayers -Out=<folder> (-Regions=<regions.json> -Region=<id> [-PbfFolder=<folder of the .osm.pbf files>] | -Pbf=<a,b> -Bbox=<S,W,N,E> [-Names=<a|b>]) [-Pbf= -Bbox= -Names= override the region]"));
			return 2;
		}
		FString Err;
		FHtsOsmLayerOptions O;
		O.OutFolder = Out;
		if (bRegion)
		{
			if (PbfFolder.IsEmpty() && PbfList.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm layers: -Region needs -PbfFolder=<folder of the .osm.pbf files> (or -Pbf=)")); return 2; }
			if (!FHtsOsmLayerExtractor::LoadRegion(RegionsFile, Region, PbfFolder, O, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm layers: %s"), *Err); return 3; }
		}
		if (!PbfList.IsEmpty()) PbfList.ParseIntoArray(O.PbfFiles, TEXT(","));
		if (!NameList.IsEmpty()) NameList.ParseIntoArray(O.AdminNames, TEXT("|"));
		if (!BoxText.IsEmpty())
		{
			TArray<FString> P;
			BoxText.ParseIntoArray(P, TEXT(","));
			if (P.Num() != 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm layers: -Bbox needs four numbers: south,west,north,east")); return 2; }
			O.South = FCString::Atod(*P[0]); O.West = FCString::Atod(*P[1]); O.North = FCString::Atod(*P[2]); O.East = FCString::Atod(*P[3]);
		}
		FHtsOsmLayerStats Stats;
		if (!FHtsOsmLayerExtractor::Run(O, Stats, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm layers: %s"), *Err); return 4; }
		return 0;
	}

	/**
	 * -Task=BuildBuildingInputs -Places=<kumaon_places.json> -Buildings=<buildings.npz> -Pois=<pois.json> -Out=<Data/Regions/region> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=) [-Kits=<building_kits.json to copy>]
	 * The inputs of the buildings stage (building_places.json with the counts of mapped buildings and shops around every place, building_pois.json, the kit table); replaces
	 * Tools/kumaon/export_building_inputs.py. The frame of the map has to be given.
	 */
	int32 BuildBuildingInputsMain(const FString& Params)
	{
		FString Places, Buildings, Pois, Out, Kits, RegionsFile, Region;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Places="), Places);
		FParse::Value(*Params, TEXT("Buildings="), Buildings);
		FParse::Value(*Params, TEXT("Pois="), Pois);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Kits="), Kits);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Places.IsEmpty() || Buildings.IsEmpty() || Pois.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildBuildingInputs -Places=<kumaon_places.json> -Buildings=<buildings.npz> -Pois=<pois.json> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=) [-Kits=<kit table>]"));
			return 2;
		}
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("building inputs: %s"), *Err); return 3; }
		Geo.Update();
		FString Report;
		const bool bOk = FHtsBuildingInputFiles::Build(Places, Buildings, Pois, Kits, Geo, Out, Report, Err);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("building inputs: %s"), *L);
		if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("building inputs: %s"), *Err); return 4; }
		return 0;
	}

	/**
	 * -Task=BuildOsmBridges -Roads=<roads.json of the OpenStreetMap extract> -Out=<Data/Generated/region> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0= -Name=<region id>)
	 * The bridge ways of the game classes in game metres (osm_bridges.json) for the bridge stage; replaces Tools/roads/osm_bridges.py. The frame of the map has to be given.
	 */
	int32 BuildOsmBridgesMain(const FString& Params)
	{
		FString Roads, Out, RegionsFile, Region, Name;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Roads="), Roads);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		FParse::Value(*Params, TEXT("Name="), Name);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Roads.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())) || (bFrame && Name.IsEmpty()))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildOsmBridges -Roads=<roads.json> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0= -Name=<region id>)"));
			return 2;
		}
		const double T0 = FPlatformTime::Seconds();
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm bridges: %s"), *Err); return 3; }
		Geo.Update();
		TArray<FHtsOsmBridgeWay> Bridges;
		TArray<FString> Skipped;
		if (!FHtsOsmBridgeFile::Extract(Roads, Geo, Bridges, Skipped, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm bridges: %s"), *Err); return 3; }
		if (!FHtsOsmBridgeFile::Write(Out / TEXT("osm_bridges.json"), bFrame ? Name : Region, Geo, Bridges, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("osm bridges: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("osm bridges: %d bridge ways of the game classes written to %s (%.0f s)"), Bridges.Num(), *(Out / TEXT("osm_bridges.json")), FPlatformTime::Seconds() - T0);
		for (const FString& S : Skipped) UE_LOG(LogHtsWorldGen, Log, TEXT("osm bridges:   left out, %s"), *S);
		return 0;
	}

	/**
	 * -Task=BuildLandmarks -Landmarks=<Data/Regions/region/landmarks.json> -Roads=<kumaon_roads_prepared.json> -Base=<kumaon_base_z.npy> -Out=<Data/Generated/region> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)
	 * landmark_sites.json, landmark_models.json and landmark_placements.json (what build_landmark_sites.py and place_landmarks.py wrote). Run it again after the roads changed: the terrace of a landmark must not cover a road.
	 */
	int32 BuildLandmarksMain(const FString& Params)
	{
		FString Landmarks, Roads, Base, Out, RegionsFile, Region;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Landmarks="), Landmarks);
		FParse::Value(*Params, TEXT("Roads="), Roads);
		FParse::Value(*Params, TEXT("Base="), Base);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Landmarks.IsEmpty() || Roads.IsEmpty() || Base.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildLandmarks -Landmarks=<landmarks.json> -Roads=<prepared roads> -Base=<kumaon_base_z.npy> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)"));
			return 2;
		}
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landmarks: %s"), *Err); return 3; }
		Geo.Update();
		TArray<TPair<FString, FVector2d>> Sites;
		TMap<FString, FString> Models;
		TArray<FString> Outside, Log;
		TArray<float> Z;
		FHtsRoadNetwork Net;
		TArray<FHtsLandmarkPlacement> Placed;
		if (!FHtsEnvGen::LoadLandmarkSites(Landmarks, Geo, Sites, Models, Outside, Err) || !FHtsCarver::LoadNpyFloat32(Base, Geo.LandscapeVerts, Z, Err) || !Net.LoadJson(Roads, Err)
			|| !FHtsEnvGen::PlaceLandmarks(Sites, Models, Net, Geo, Z, Placed, Log, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landmarks: %s"), *Err); return 3; }
		for (const FString& O : Outside) UE_LOG(LogHtsWorldGen, Warning, TEXT("landmarks: outside the landscape: %s"), *O);
		for (const FString& L : Log) UE_LOG(LogHtsWorldGen, Log, TEXT("landmarks: %s"), *L);
		if (!FHtsEnvGen::SaveLandmarkSites(Sites, Models, Out / TEXT("landmark_sites.json"), Out / TEXT("landmark_models.json"), Err) || !FHtsEnvGen::SaveLandmarkPlacements(Placed, Out / TEXT("landmark_placements.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landmarks: %s"), *Err); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("landmarks: %d sites, %d placed, %d outside the landscape"), Sites.Num(), Placed.Num(), Outside.Num());
		return 0;
	}

	/** -Task=LandmarkAudit -Placements=<landmark_placements.json> -Roads=<kumaon_roads_prepared.json>: the gap between the terrace of every landmark and the verge of the nearest road; exit 5 when a terrace covers a road or comes under 3 m. */
	int32 LandmarkAuditMain(const FString& Params)
	{
		FString Placements, Roads, Err;
		FParse::Value(*Params, TEXT("Placements="), Placements);
		FParse::Value(*Params, TEXT("Roads="), Roads);
		TArray<FHtsLandmarkPlacement> Placed;
		FHtsRoadNetwork Net;
		if (Placements.IsEmpty() || Roads.IsEmpty() || !FHtsEnvGen::LoadLandmarkPlacements(Placements, Placed, Err) || !Net.LoadJson(Roads, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("landmark audit: %s"), Err.IsEmpty() ? TEXT("usage: -Placements= -Roads=") : *Err); return 2; }
		int32 Bad = 0;
		TArray<FVector3d> Xyr;
		for (const FHtsLandmarkPlacement& P : Placed) Xyr.Add(FVector3d(P.X, P.Y, P.R));
		const TArray<double> Gaps = FHtsEnvGen::LandmarkClearances(Net, Xyr);
		for (int32 Li = 0; Li < Placed.Num(); ++Li)
		{
			const FHtsLandmarkPlacement& L = Placed[Li];
			const double Gap = Gaps[Li];
			const bool bBad = Gap < 3.0;
			Bad += bBad ? 1 : 0;
			UE_LOG(LogHtsWorldGen, Log, TEXT("landmark audit: %-22s at %8.1f %8.1f: gap to the nearest road verge %6.1f m %s"), *L.Name, L.X, L.Y, Gap, bBad ? TEXT("<-- TOO CLOSE") : TEXT(""));
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("landmark audit: %d landmarks, %d too close"), Placed.Num(), Bad);
		return Bad == 0 ? 0 : 5;
	}

	/**
	 * -Task=BuildPlaces -Raw=<places.json of the OpenStreetMap extract> -Ground=<kumaon_carved_z.npy | kumaon_base_z.npy | an r16> -Out=<Data/Generated/region> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)
	 * kumaon_places.json (replaces Tools/kumaon/build_places.py): the places of the map in game coordinates. The frame of the map has to be given.
	 */
	int32 BuildPlacesMain(const FString& Params)
	{
		FString Raw, Ground, Out, RegionsFile, Region;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Raw="), Raw);
		FParse::Value(*Params, TEXT("Ground="), Ground);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Raw.IsEmpty() || Ground.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildPlaces -Raw=<places.json> -Ground=<npy or r16> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)"));
			return 2;
		}
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("places: %s"), *Err); return 3; }
		Geo.Update();
		FHtsEnvTerrain T;
		T.Geo = Geo;
		TArray<float> Z;
		if (Ground.EndsWith(TEXT(".npy"), ESearchCase::IgnoreCase)) { if (!FHtsCarver::LoadNpyFloat32(Ground, Geo.LandscapeVerts, Z, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("places: %s"), *Err); return 3; } }
		else
		{
			if (!T.Load(Ground, FString(), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("places: %s"), *Err); return 3; }
			Z.SetNumUninitialized(T.Carved.Num());
			for (int32 I = 0; I < T.Carved.Num(); ++I) Z[I] = static_cast<float>(T.Z(T.Carved[I]));
		}
		TArray<FHtsPlace> Places;
		if (!FHtsEnvGen::BuildPlaces(Raw, Geo, Z, Places, Err) || !FHtsEnvGen::SavePlacesJson(Places, Out / TEXT("kumaon_places.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("places: %s"), *Err); return 4; }
		TMap<FString, int32> Count;
		FString Hq;
		for (const FHtsPlace& P : Places) { ++Count.FindOrAdd(P.Type); if (P.bHq) Hq += (Hq.IsEmpty() ? TEXT("") : TEXT(", ")) + P.Name; }
		FString Types;
		for (const TPair<FString, int32>& C : Count) Types += FString::Printf(TEXT("%s%s %d"), Types.IsEmpty() ? TEXT("") : TEXT(", "), *C.Key, C.Value);
		UE_LOG(LogHtsWorldGen, Log, TEXT("places: %d places (%s); HQ: %s"), Places.Num(), *Types, *Hq);
		return 0;
	}

	FHtsCommandRegistrar GBuildLandCover(TEXT("BuildLandCover"), &BuildLandCoverMain);
	FHtsCommandRegistrar GBuildEnv(TEXT("BuildEnv"), &BuildEnvMain);
	FHtsCommandRegistrar GBuildPlaces(TEXT("BuildPlaces"), &BuildPlacesMain);
	FHtsCommandRegistrar GBuildLandmarks(TEXT("BuildLandmarks"), &BuildLandmarksMain);
	FHtsCommandRegistrar GLandmarkAudit(TEXT("LandmarkAudit"), &LandmarkAuditMain);
	FHtsCommandRegistrar GBuildWater(TEXT("BuildWater"), &BuildWaterMain);
	FHtsCommandRegistrar GBuildHeightmap(TEXT("BuildHeightmap"), &BuildHeightmapMain);
	FHtsCommandRegistrar GBuildBuildingInputs(TEXT("BuildBuildingInputs"), &BuildBuildingInputsMain);
	FHtsCommandRegistrar GBuildOsmBridges(TEXT("BuildOsmBridges"), &BuildOsmBridgesMain);
	FHtsCommandRegistrar GBuildOsmLayers(TEXT("BuildOsmLayers"), &BuildOsmLayersMain);
	FHtsCommandRegistrar GEnvSelfTest(TEXT("EnvSelfTest"), &EnvSelfTestMain);
	FHtsCommandRegistrar GEnvCompare(TEXT("EnvCompare"), &EnvCompareMain);
}
