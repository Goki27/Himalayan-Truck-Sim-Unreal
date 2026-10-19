#include "HtsRoadImport.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsRoads, Log, All);

namespace
{
	FString CellName(int32 Cx, int32 Cy)
	{
		return FString::Printf(TEXT("SM_RoadCell_%d_%d"), Cx, Cy);
	}

	bool LoadManifest(const FString& CellFolder, TSharedPtr<FJsonObject>& Root)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(CellFolder / TEXT("manifest.json"))))
		{
			UE_LOG(LogHtsRoads, Error, TEXT("cannot read %s/manifest.json"), *CellFolder);
			return false;
		}
		return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid();
	}

	/** .hrc: 'HRC1', numVerts, numSections, 0 | per section: slot id, numTris | pos f32x3 (cm, cell-local) | normal f32x3 | uv f32x2 | colour u8x4 | indices u32 per section */
	struct FCellFile
	{
		TArray<FVector3f> Pos, Nrm;
		TArray<FVector2f> UV;
		TArray<FColor> Col;
		TArray<int32> SectionSlot;
		TArray<TArray<uint32>> SectionIdx;
	};

	bool ReadCell(const FString& File, FCellFile& Out)
	{
		TArray<uint8> B;
		if (!FFileHelper::LoadFileToArray(B, *File) || B.Num() < 16 || FMemory::Memcmp(B.GetData(), "HRC1", 4) != 0) return false;
		const uint8* D = B.GetData();
		const int64 Size = B.Num();
		const uint32 NV = *reinterpret_cast<const uint32*>(D + 4);
		const uint32 NS = *reinterpret_cast<const uint32*>(D + 8);
		int64 Pos = 16;
		TArray<uint32> SecTris;
		for (uint32 s = 0; s < NS; ++s)
		{
			if (Pos + 8 > Size) return false;
			Out.SectionSlot.Add(*reinterpret_cast<const uint32*>(D + Pos));
			SecTris.Add(*reinterpret_cast<const uint32*>(D + Pos + 4));
			Pos += 8;
		}
		const int64 Need = Pos + int64(NV) * (12 + 12 + 8 + 4);
		if (Need > Size) return false;
		Out.Pos.SetNumUninitialized(NV); Out.Nrm.SetNumUninitialized(NV); Out.UV.SetNumUninitialized(NV); Out.Col.SetNumUninitialized(NV);
		FMemory::Memcpy(Out.Pos.GetData(), D + Pos, int64(NV) * 12); Pos += int64(NV) * 12;
		FMemory::Memcpy(Out.Nrm.GetData(), D + Pos, int64(NV) * 12); Pos += int64(NV) * 12;
		FMemory::Memcpy(Out.UV.GetData(), D + Pos, int64(NV) * 8); Pos += int64(NV) * 8;
		for (uint32 v = 0; v < NV; ++v) { Out.Col[v] = FColor(D[Pos], D[Pos + 1], D[Pos + 2], D[Pos + 3]); Pos += 4; }
		for (uint32 s = 0; s < NS; ++s)
		{
			const int64 Bytes = int64(SecTris[s]) * 12;
			if (Pos + Bytes > Size) return false;
			TArray<uint32>& I = Out.SectionIdx.AddDefaulted_GetRef();
			I.SetNumUninitialized(SecTris[s] * 3);
			FMemory::Memcpy(I.GetData(), D + Pos, Bytes);
			Pos += Bytes;
		}
		return true;
	}
}

int32 UHtsRoadImportLibrary::ImportRoadCells(const FString& CellFolder, const FString& AssetFolder, const TMap<FString, FString>& SlotMaterials,
	bool bFlipWinding, const FString& OnlyCell)
{
	TSharedPtr<FJsonObject> Root;
	if (!LoadManifest(CellFolder, Root)) return -1;
	TArray<FString> Slots;
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("slots"))) Slots.Add(V->AsString());
	TMap<FString, UMaterialInterface*> Mats;
	for (const TPair<FString, FString>& KV : SlotMaterials)
	{
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *KV.Value);
		if (!M) UE_LOG(LogHtsRoads, Warning, TEXT("material for slot %s not found: %s"), *KV.Key, *KV.Value);
		Mats.Add(KV.Key, M);
	}

	const double T0 = FPlatformTime::Seconds();
	int32 Count = 0;
	TArray<UPackage*> ToSave;
	const TArray<TSharedPtr<FJsonValue>>& Cells = Root->GetArrayField(TEXT("cells"));
	for (const TSharedPtr<FJsonValue>& CV : Cells)
	{
		const TSharedPtr<FJsonObject> C = CV->AsObject();
		const FString Id = C->GetStringField(TEXT("id"));
		if (!OnlyCell.IsEmpty() && Id != OnlyCell) continue;
		FCellFile F;
		if (!ReadCell(CellFolder / C->GetStringField(TEXT("file")), F))
		{
			UE_LOG(LogHtsRoads, Warning, TEXT("cell %s: unreadable"), *Id);
			continue;
		}
		const FString Name = CellName((int32)C->GetNumberField(TEXT("cx")), (int32)C->GetNumberField(TEXT("cy")));
		const FString PackageName = AssetFolder / Name;
		UPackage* Pkg = CreatePackage(*PackageName);
		UStaticMesh* SM = FindObject<UStaticMesh>(Pkg, *Name);
		const bool bNew = SM == nullptr;
		if (!SM) SM = NewObject<UStaticMesh>(Pkg, *Name, RF_Public | RF_Standalone);

		FMeshDescription MD;
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colors = Attr.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(1);
		const int32 NV = F.Pos.Num();
		MD.ReserveNewVertices(NV);
		MD.ReserveNewVertexInstances(NV);
		TArray<FVertexInstanceID> VI;
		VI.SetNumUninitialized(NV);
		for (int32 v = 0; v < NV; ++v)
		{
			const FVertexID Vid = MD.CreateVertex();
			Positions[Vid] = F.Pos[v];
			const FVertexInstanceID Iid = MD.CreateVertexInstance(Vid);
			Normals[Iid] = F.Nrm[v];
			UVs.Set(Iid, 0, F.UV[v]);
			Colors[Iid] = FLinearColor::FromSRGBColor(F.Col[v]);      // the mesh build encodes to sRGB bytes again: the material then reads exactly the bytes the generator wrote
			VI[v] = Iid;
		}
		TArray<FStaticMaterial> Materials;
		int32 TotalTris = 0;
		for (int32 s = 0; s < F.SectionSlot.Num(); ++s) TotalTris += F.SectionIdx[s].Num() / 3;
		MD.ReserveNewPolygons(TotalTris);
		MD.ReserveNewPolygonGroups(F.SectionSlot.Num());
		for (int32 s = 0; s < F.SectionSlot.Num(); ++s)
		{
			const FString SlotName = Slots.IsValidIndex(F.SectionSlot[s]) ? Slots[F.SectionSlot[s]] : TEXT("NH");
			const FPolygonGroupID G = MD.CreatePolygonGroup();
			SlotNames[G] = FName(*SlotName);
			UMaterialInterface** M = Mats.Find(SlotName);
			Materials.Add(FStaticMaterial(M ? *M : nullptr, FName(*SlotName), FName(*SlotName)));
			const TArray<uint32>& I = F.SectionIdx[s];
			for (int32 t = 0; t + 2 < I.Num(); t += 3)
			{
				if (I[t] >= (uint32)NV || I[t + 1] >= (uint32)NV || I[t + 2] >= (uint32)NV) continue;
				TArray<FVertexInstanceID> Tri;
				Tri.Add(VI[I[t]]);
				Tri.Add(VI[bFlipWinding ? I[t + 2] : I[t + 1]]);
				Tri.Add(VI[bFlipWinding ? I[t + 1] : I[t + 2]]);
				MD.CreatePolygon(G, Tri);
			}
		}
		FStaticMeshOperations::ComputeTriangleTangentsAndNormals(MD, 0.0f);
		FStaticMeshOperations::ComputeTangentsAndNormals(MD, EComputeNTBsFlags::Tangents | EComputeNTBsFlags::IgnoreDegenerateTriangles);

		SM->GetStaticMaterials() = Materials;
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
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Params.bAllowCpuAccess = true;
		TArray<const FMeshDescription*> MDs;
		MDs.Add(&MD);
		if (!SM->BuildFromMeshDescriptions(MDs, Params))
		{
			UE_LOG(LogHtsRoads, Warning, TEXT("cell %s: mesh build failed"), *Id);
			continue;
		}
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
			UE_LOG(LogHtsRoads, Log, TEXT("ImportRoadCells: %d cells, %.0f s"), Count, FPlatformTime::Seconds() - T0);
		}
	}
	if (ToSave.Num()) UEditorLoadingAndSavingUtils::SavePackages(ToSave, true);
	UE_LOG(LogHtsRoads, Log, TEXT("ImportRoadCells: %d cells in %.1f s"), Count, FPlatformTime::Seconds() - T0);
	return Count;
}

int32 UHtsRoadImportLibrary::SpawnRoadCellActors(const FString& CellFolder, const FString& AssetFolder, const FString& ActorFolder, const FString& OnlyCell)
{
	if (!GEditor) return -1;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	TSharedPtr<FJsonObject> Root;
	if (!World || !LoadManifest(CellFolder, Root)) return -1;

	TArray<AActor*> Old;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		if (It->GetFolderPath().ToString().StartsWith(ActorFolder) && (OnlyCell.IsEmpty() || It->GetActorLabel().EndsWith(OnlyCell))) Old.Add(*It);
	for (AActor* A : Old) World->EditorDestroyActor(A, true);

	int32 Count = 0;
	for (const TSharedPtr<FJsonValue>& CV : Root->GetArrayField(TEXT("cells")))
	{
		const TSharedPtr<FJsonObject> C = CV->AsObject();
		const FString Id = C->GetStringField(TEXT("id"));
		if (!OnlyCell.IsEmpty() && Id != OnlyCell) continue;
		const FString Name = CellName((int32)C->GetNumberField(TEXT("cx")), (int32)C->GetNumberField(TEXT("cy")));
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(AssetFolder / Name + TEXT(".") + Name));
		if (!Mesh) { UE_LOG(LogHtsRoads, Warning, TEXT("no mesh %s"), *Name); continue; }
		const TArray<TSharedPtr<FJsonValue>>& O = C->GetArrayField(TEXT("origin_m"));
		const FVector Origin(O[0]->AsNumber() * 100.0, O[1]->AsNumber() * 100.0, 0.0);
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(Origin));
		if (!A) continue;
		A->GetStaticMeshComponent()->SetStaticMesh(Mesh);
		A->SetActorLabel(FString::Printf(TEXT("RoadCell_%s"), *Id));
		A->SetFolderPath(FName(*ActorFolder));
		++Count;
	}
	UE_LOG(LogHtsRoads, Log, TEXT("SpawnRoadCellActors: %d actors"), Count);
	return Count;
}
