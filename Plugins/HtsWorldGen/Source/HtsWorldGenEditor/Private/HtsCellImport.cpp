#include "HtsCellImport.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshCompiler.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HtsWorldGenCore.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "WorldPartition/WorldPartitionHelpers.h"

bool HtsBuildStaticMeshNow(UStaticMesh* SM, FBoxSphereBounds& OutBounds)
{
	if (!SM) return false;
	SM->bDoFastBuild = false;
	UStaticMesh::FBuildParameters BP;
	BP.bInSilent = true;
	SM->Build(BP);
	// the editor compiles static meshes ASYNCHRONOUSLY (Editor.AsyncStaticMeshCompilation): Build() returns before the render data is final, and a bounds read right after it is a half-built number
	// for a mesh whose compile has not finished (31 Oct 2026: the Kumaon repair read 126 sound furniture cells as extents of 4e15; test L12). The compile is finished here first.
	if (SM->IsCompiling())
	{
		FStaticMeshCompilingManager::Get().FinishCompilation(MakeArrayView(&SM, 1));
		UE_LOG(LogHtsWorldGen, Verbose, TEXT("HtsBuildStaticMeshNow: finished the asynchronous compile of %s"), *SM->GetPathName());
	}
	OutBounds = SM->GetBounds();
	return !OutBounds.ContainsNaN() && FMath::IsFinite(OutBounds.SphereRadius) && OutBounds.BoxExtent.GetAbsMax() < 1.0e7 && OutBounds.SphereRadius > 0.0;
}

namespace
{
	FString CellName(int32 Cx, int32 Cy) { return FString::Printf(TEXT("SM_RoadCell_%d_%d"), Cx, Cy); }

	UMaterialInterface* LoadMaterial(const FString& Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + FPaths::GetBaseFilename(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** Material of a slot: our road instance if it exists, otherwise the placeholder the Python importer used. */
	UMaterialInterface* ResolveSlot(const FString& Prefix, const FString& Slot)
	{
		if (UMaterialInterface* M = LoadMaterial(Prefix + Slot)) return M;
		const FString A = TEXT("/Game/AsphaltMat/Materials/");
		FString Fallback;
		if (Slot == TEXT("NH") || Slot == TEXT("SH") || Slot == TEXT("JUNCTION_NH") || Slot == TEXT("JUNCTION_SH")) Fallback = A + TEXT("MI_AsphaltMat_Inst1");
		else if (Slot == TEXT("MDR") || Slot == TEXT("ODR") || Slot == TEXT("JUNCTION_MDR") || Slot == TEXT("JUNCTION_ODR")) Fallback = A + TEXT("MI_AsphaltMat_Inst2");      // 31 Oct (producer, visual review): Inst3 is the pack's terracotta worn asphalt; every secondary / tertiary road (the state highway half of the route) read as a brown dirt road beside the grey NH
		else if (Slot == TEXT("VIL") || Slot == TEXT("JUNCTION_VIL")) Fallback = A + TEXT("MI_AsphaltMat_Inst4");
		else if (Slot == TEXT("TRK") || Slot == TEXT("JUNCTION_TRK")) Fallback = TEXT("/Game/TileableForestRoad/Materials/SM_Forest_Path_Base_Mat");
		else if (Slot == TEXT("SKIRT") || Slot == TEXT("STRUCT")) Fallback = TEXT("/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Concrete");
		else Fallback = A + TEXT("MI_AsphaltMat_Inst2");
		return LoadMaterial(Fallback);
	}
}

int32 FHtsCellImporter::Import(const FHtsMeshCells& Cells, const FHtsImportSettings& S)
{
	const double T0 = FPlatformTime::Seconds();
	TMap<int32, UMaterialInterface*> Mats;
	for (int32 i = 0; i < HtsSlots::Count; ++i) Mats.Add(i, S.SlotMaterials.Contains(i) ? ResolveSlot(S.SlotMaterials[i], TEXT("")) : ResolveSlot(S.MaterialPrefix, HtsSlots::Name(i)));

	TArray<FIntPoint> Keys;
	Cells.All().GetKeys(Keys);
	Keys.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	int32 Count = 0;
	int32 StaleBefore = 0, MaterialsReset = 0, SectionsFixed = 0, FilesDeleted = 0, BadBounds = 0;   // BadBounds: cells whose full build gave bounds that are not finite (left out; 0 is the check)
	TMap<FString, UStaticMesh*> Built;
	TMap<FString, int32> BuiltTris;
	const bool bDiag = !FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_IMPORT_DIAG")).IsEmpty() || true;
	TArray<UPackage*> ToSave;
	for (const FIntPoint& Key : Keys)
	{
		const FHtsMeshCells::FCell& C = Cells.All().FindChecked(Key);
		const FString Name = CellName(Key.X, Key.Y);
		UPackage* Pkg = CreatePackage(*(S.AssetFolder / Name));
		UStaticMesh* SM = FindObject<UStaticMesh>(Pkg, *Name);
		const bool bNew = SM == nullptr;
		if (bNew)
		{
			// an old file of an earlier run must not take part in anything that follows: the new asset replaces it, nothing is merged
			const FString OldFile = FPackageName::LongPackageNameToFilename(S.AssetFolder / Name, FPackageName::GetAssetPackageExtension());
			if (IFileManager::Get().FileExists(*OldFile)) { IFileManager::Get().Delete(*OldFile, false, true, true); ++FilesDeleted; }
		}
		if (!SM) SM = NewObject<UStaticMesh>(Pkg, *Name, RF_Public | RF_Standalone);

		const double Ox = Cells.GetGeo().LandscapeCornerM() + Key.X * FHtsMeshCells::CellM;
		const double Oy = Cells.GetGeo().LandscapeCornerM() + Key.Y * FHtsMeshCells::CellM;
		FMeshDescription MD;
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(1);
		const int32 NV = C.P.Num();
		MD.ReserveNewVertices(NV);
		MD.ReserveNewVertexInstances(NV);
		TArray<FVertexInstanceID> VI;
		VI.SetNumUninitialized(NV);
		for (int32 v = 0; v < NV; ++v)
		{
			const FVertexID Vid = MD.CreateVertex();
			Positions[Vid] = FVector3f(static_cast<float>((C.P[v].X - Ox) * 100.0), static_cast<float>((C.P[v].Y - Oy) * 100.0), static_cast<float>(C.P[v].Z * 100.0));
			const FVertexInstanceID Iid = MD.CreateVertexInstance(Vid);
			Normals[Iid] = C.N[v];
			UVs.Set(Iid, 0, C.UV[v]);
			Colors[Iid] = FLinearColor::FromSRGBColor(C.C[v]);        // the mesh build encodes to sRGB bytes again: the material reads exactly the bytes the generator wrote
			VI[v] = Iid;
		}
		TArray<int32> SlotList;
		C.TrisBySlot.GetKeys(SlotList);
		SlotList.Sort();
		TArray<FStaticMaterial> Materials;
		int32 TotalTris = 0;
		for (int32 Sl : SlotList) TotalTris += C.TrisBySlot[Sl].Num() / 3;
		MD.ReserveNewPolygons(TotalTris);
		MD.ReserveNewPolygonGroups(SlotList.Num());
		for (int32 Sl : SlotList)
		{
			const FString SlotName = HtsSlots::Name(Sl);
			const FPolygonGroupID G = MD.CreatePolygonGroup();
			SlotNames[G] = FName(*SlotName);
			UMaterialInterface** M = Mats.Find(Sl);
			Materials.Add(FStaticMaterial(M ? *M : nullptr, FName(*SlotName), FName(*SlotName)));
			const TArray<int32>& I = C.TrisBySlot[Sl];
			for (int32 t = 0; t + 2 < I.Num(); t += 3)
			{
				if (I[t] >= NV || I[t + 1] >= NV || I[t + 2] >= NV) continue;
				TArray<FVertexInstanceID> Tri;
				Tri.Add(VI[I[t]]);
				Tri.Add(VI[S.bFlipWinding ? I[t + 2] : I[t + 1]]);
				Tri.Add(VI[S.bFlipWinding ? I[t + 1] : I[t + 2]]);
				MD.CreatePolygon(G, Tri);
			}
		}
		FStaticMeshOperations::ComputeTriangleTangentsAndNormals(MD, 0.0f);
		FStaticMeshOperations::ComputeTangentsAndNormals(MD, EComputeNTBsFlags::Tangents | EComputeNTBsFlags::IgnoreDegenerateTriangles);

		{
			bool bStale = SM->GetStaticMaterials().Num() != Materials.Num();
			for (int32 k = 0; !bStale && k < Materials.Num(); ++k) bStale = SM->GetStaticMaterials()[k].MaterialSlotName != Materials[k].MaterialSlotName;
			if (bStale && !bNew) ++StaleBefore;
		}
		SM->SetStaticMaterials(Materials);
		SM->SetNumSourceModels(1);
		FStaticMeshSourceModel& Src = SM->GetSourceModel(0);
		Src.BuildSettings.bRecomputeNormals = false;
		Src.BuildSettings.bRecomputeTangents = false;
		Src.BuildSettings.bUseMikkTSpace = false;
		Src.BuildSettings.bGenerateLightmapUVs = false;
		Src.BuildSettings.bRemoveDegenerates = false;
		Src.BuildSettings.bBuildReversedIndexBuffer = false;
		FMeshNaniteSettings Nanite = SM->GetNaniteSettings();
		Nanite.bEnabled = false;
		SM->SetNaniteSettings(Nanite);
		SM->bGenerateMeshDistanceField = false;
		SM->bAllowCPUAccess = true;                  // without it the complex collision (triangle mesh) cannot be built from the render data
		if (S.bNoRayTracing) SM->bSupportRayTracing = false;
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Params.bAllowCpuAccess = true;
		TArray<const FMeshDescription*> MDs;
		MDs.Add(&MD);
		if (!SM->BuildFromMeshDescriptions(MDs, Params))
		{
			UE_LOG(LogHtsWorldGen, Warning, TEXT("cell %d_%d: mesh build failed"), Key.X, Key.Y);
			continue;
		}
		{
			// every section of the render data has to point at a material slot of this mesh: the slots are the polygon groups in the order they were created
			bool bMatsOk = SM->GetStaticMaterials().Num() == Materials.Num();
			for (int32 k = 0; bMatsOk && k < Materials.Num(); ++k) bMatsOk = SM->GetStaticMaterials()[k].MaterialSlotName == Materials[k].MaterialSlotName;
			if (!bMatsOk)
			{
				++MaterialsReset;
				if (MaterialsReset <= 5) UE_LOG(LogHtsWorldGen, Warning, TEXT("cell %d_%d: the engine changed the material slots during the build (%d slots instead of %d): restored"), Key.X, Key.Y, SM->GetStaticMaterials().Num(), Materials.Num());
				SM->SetStaticMaterials(Materials);
			}
			if (FStaticMeshRenderData* RD = SM->GetRenderData())
			{
				if (RD->LODResources.Num() > 0)
				{
					FStaticMeshLODResources& Lod = RD->LODResources[0];
					int32 Sec = 0;
					for (int32 k = 0; k < SlotList.Num() && Sec < Lod.Sections.Num(); ++k)
					{
						if (C.TrisBySlot[SlotList[k]].Num() < 3) continue;
						if (Lod.Sections[Sec].MaterialIndex != k) { ++SectionsFixed; Lod.Sections[Sec].MaterialIndex = k; }
						FMeshSectionInfo Info = SM->GetSectionInfoMap().Get(0, Sec);
						Info.MaterialIndex = k;
						SM->GetSectionInfoMap().Set(0, Sec, Info);
						++Sec;
					}
				}
			}
		}
		// The fast build above gives the editor its render data at once, but it leaves UStaticMesh::bDoFastBuild set: every later full build (the cook, a PostEditChange) then took the fast path
		// again, and in a -nullrhi commandlet the asynchronous full build wrote garbage bounds and 0 Nanite clusters into the DDC (138 cells with NaN bounds in every cook; a synchronous Build()
		// of the same cell gives sane bounds: perf, STEP4_RESULTS.md 11.0, 31 Oct 2026). So the flag is cleared and the full build run synchronously here, and a cell whose bounds are not
		// finite is counted and left out (the level check counts NaN bounds too).
		{
			FBoxSphereBounds Bnd;
			const bool bFinite = HtsBuildStaticMeshNow(SM, Bnd);
			if (!bFinite)
			{
				++BadBounds;
				UE_LOG(LogHtsWorldGen, Error, TEXT("cell %d_%d: the full build gave bounds that are not finite (origin %s, extent %s, radius %g): left out"), Key.X, Key.Y, *Bnd.Origin.ToString(), *Bnd.BoxExtent.ToString(), Bnd.SphereRadius);
				continue;
			}
		}
		Built.Add(Name, SM);
		if (FStaticMeshRenderData* RD2 = SM->GetRenderData()) { if (RD2->LODResources.Num() > 0) BuiltTris.Add(Name, RD2->LODResources[0].GetNumTriangles()); }
		SM->CreateBodySetup();
		if (UBodySetup* BS = SM->GetBodySetup())
		{
			BS->CollisionTraceFlag = CTF_UseComplexAsSimple;
			BS->bDoubleSidedGeometry = true;
			BS->bGenerateMirroredCollision = false;
			BS->InvalidatePhysicsData();
			BS->CreatePhysicsMeshes();
		}
		SM->MarkPackageDirty();
		if (bNew) FAssetRegistryModule::AssetCreated(SM);
		ToSave.Add(Pkg);
		++Count;
		if (ToSave.Num() >= 40)
		{
			UEditorLoadingAndSavingUtils::SavePackages(ToSave, true);
			ToSave.Reset();
			UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d / %d cells, %.0f s"), Count, Keys.Num(), FPlatformTime::Seconds() - T0);
		}
	}
	if (ToSave.Num()) UEditorLoadingAndSavingUtils::SavePackages(ToSave, true);
	for (const TCHAR* Probe : { TEXT("SM_RoadCell_10_32"), TEXT("SM_RoadCell_9_35"), TEXT("SM_RoadCell_16_31") })
	{
		const FString PName = Probe;
		if (UStaticMesh** B = Built.Find(PName))
		{
			const FString File = FPackageName::LongPackageNameToFilename(S.AssetFolder / PName, FPackageName::GetAssetPackageExtension());
			UStaticMesh* Again = FindObject<UStaticMesh>(nullptr, *(S.AssetFolder / PName + TEXT(".") + PName));
			UE_LOG(LogHtsWorldGen, Log, TEXT("import probe %s: built %p (%d triangles in the render data, %d materials), in memory now %p (%d triangles), file %lld bytes, %d files deleted before"), Probe, *B, BuiltTris.FindRef(PName), (*B)->GetStaticMaterials().Num(),
				Again, (Again && Again->GetRenderData() && Again->GetRenderData()->LODResources.Num() > 0) ? Again->GetRenderData()->LODResources[0].GetNumTriangles() : -1, IFileManager::Get().FileSize(*File), FilesDeleted);
		}
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("import: material slots: %d meshes came in with a stale slot list, %d were changed by the build (restored), %d section material indices corrected, %d cells left out for bounds that are not finite"), StaleBefore, MaterialsReset, SectionsFixed, BadBounds);

	int32 Actors = 0;
	int32 Different = 0;
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (S.bSpawnActors && World)
	{
		// every cell actor of an earlier run goes, loaded or not: World Partition keeps the actors that are out of the loaded region as descriptors only, so they are loaded here (a reference per actor)
		// and a new run never leaves a second copy behind
		TArray<FWorldPartitionReference> Refs;
		if (UWorldPartition* WP = World->GetWorldPartition())
		{
			FWorldPartitionHelpers::ForEachActorDescInstance(WP, AStaticMeshActor::StaticClass(), [&](const FWorldPartitionActorDescInstance* D)
			{
				if (D->GetFolderPath().ToString().StartsWith(S.ActorFolder)) Refs.Emplace(const_cast<FWorldPartitionActorDescInstance*>(D));
				return true;
			});
		}
		TArray<AActor*> Old;
		for (FWorldPartitionReference& R : Refs) { if (AActor* A = R.GetActor()) Old.AddUnique(A); }
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			if (It->GetFolderPath().ToString().StartsWith(S.ActorFolder)) Old.AddUnique(*It);
		}
		for (AActor* A : Old) World->EditorDestroyActor(A, true);
		UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d earlier cell actors removed (%d of them were not loaded)"), Old.Num(), Refs.Num());
		for (const FIntPoint& Key : Keys)
		{
			const FString Name = CellName(Key.X, Key.Y);
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(S.AssetFolder / Name + TEXT(".") + Name));
			if (!Mesh) continue;
			if (UStaticMesh** B = Built.Find(Name)) { if (*B != Mesh) { ++Different; if (Different <= 5) UE_LOG(LogHtsWorldGen, Warning, TEXT("import: %s loaded as another object than the one that was built"), *Name); } }
			const FVector Origin((Cells.GetGeo().LandscapeCornerM() + Key.X * FHtsMeshCells::CellM + S.OriginOffsetM.X) * 100.0, (Cells.GetGeo().LandscapeCornerM() + Key.Y * FHtsMeshCells::CellM + S.OriginOffsetM.Y) * 100.0, 0.0);
			AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(Origin));
			if (!A) continue;
			UStaticMeshComponent* Comp = A->GetStaticMeshComponent();
			Comp->SetStaticMesh(Mesh);
			if (S.bNoRayTracing) { Comp->SetVisibleInRayTracing(false); }
			Comp->SetCastShadow(false);
			A->SetActorLabel(FString::Printf(TEXT("RoadCell_%d_%d"), Key.X, Key.Y));
			A->SetFolderPath(FName(*S.ActorFolder));
			++Actors;
		}
	}
	if (Actors > 0) UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);          // the cell actors live in their own packages (World Partition external actors)
	UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d cell meshes, %d cell actors in %.1f s (%d meshes were loaded as another object than the one built)"), Count, Actors, FPlatformTime::Seconds() - T0, Different);
	return Count;
}
