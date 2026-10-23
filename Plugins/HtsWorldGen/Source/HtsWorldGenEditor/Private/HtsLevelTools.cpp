#include "HtsLevelTools.h"

#include "HtsBuildingLibrary.h"
#include "HtsCellImport.h"
#include "HtsGeoRef.h"
#include "HtsMeshCells.h"
#include "HtsWorldGenCore.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EditorAssetLibrary.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "Landscape.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterBodyRiverComponent.h"
#include "WaterZoneActor.h"
#include "WorldPartition/WorldPartitionBlueprintLibrary.h"

/**
 * The level refresh tools (see HtsLevelTools.h). Three things are shared by the functions: the result as one JSON text, a check that the Kumaon map is the open map, and a call of a
 * BlueprintCallable static of another module (the engine's World Partition library, the project's HtsMapBuildLibrary, the HtsRoads importer) by name, with the parameters in a struct that
 * mirrors the UFUNCTION (the parameter block is checked against the function's size): those libraries do not export their symbols, so the plugin cannot link against them.
 */
namespace
{
	const TCHAR* const KumaonMap = TEXT("/Game/HimalayanTruckSim/Maps/Kumaon");
	const TCHAR* const FurnitureMaterialFolder = TEXT("/Game/HimalayanTruckSim/Roads/Furniture/");

	struct FReport
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		double T0 = FPlatformTime::Seconds();

		static FString Write(const TSharedRef<FJsonObject>& Object)
		{
			FString Out;
			TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
			FJsonSerializer::Serialize(Object, Writer);
			return Out;
		}
		FString Done()
		{
			Json->SetBoolField(TEXT("ok"), true);
			Json->SetNumberField(TEXT("seconds"), FPlatformTime::Seconds() - T0);
			return Write(Json);
		}
	};

	FString Fail(const FString& Message)
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("level tools: %s"), *Message);
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetBoolField(TEXT("ok"), false);
		Json->SetStringField(TEXT("error"), Message);
		return FReport::Write(Json);
	}

	FString Root() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()); }

	/** The open map when it is the Kumaon map; bOpenIfNeeded opens it first (the old scripts did, via ue_load_all.py). */
	UWorld* KumaonWorld(bool bOpenIfNeeded, FString& Error)
	{
		if (!GEditor) { Error = TEXT("no editor"); return nullptr; }
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if ((!World || World->GetOutermost()->GetName() != KumaonMap) && bOpenIfNeeded)
		{
			UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: the open map is %s, loading %s"), World ? *World->GetOutermost()->GetName() : TEXT("none"), KumaonMap);
			UEditorLoadingAndSavingUtils::LoadMap(FString(KumaonMap));
			World = GEditor->GetEditorWorldContext().World();
		}
		if (!World || World->GetOutermost()->GetName() != KumaonMap)
		{
			Error = FString::Printf(TEXT("the Kumaon map is not open (open map: %s); refusing to edit another map"), World ? *World->GetOutermost()->GetName() : TEXT("none"));
			return nullptr;
		}
		return World;
	}

	/** Calls Class::Function with the parameter block P. False with an error text when the class or the function is missing or the block is too small. */
	template <typename TParams>
	bool CallStatic(const TCHAR* ClassPath, const TCHAR* FunctionName, TParams& P, FString& Error)
	{
		UClass* Class = FindObject<UClass>(nullptr, ClassPath);
		if (!Class) { Error = FString::Printf(TEXT("class %s not found (module not loaded?)"), ClassPath); return false; }
		UFunction* Function = Class->FindFunctionByName(FunctionName);
		if (!Function) { Error = FString::Printf(TEXT("%s has no function %s"), ClassPath, FunctionName); return false; }
		if (Function->ParmsSize > static_cast<int32>(sizeof(TParams))) { Error = FString::Printf(TEXT("%s::%s: the parameter block is %d bytes, this code has %d"), ClassPath, FunctionName, Function->ParmsSize, static_cast<int32>(sizeof(TParams))); return false; }
		Class->GetDefaultObject()->ProcessEvent(Function, &P);
		return true;
	}

	const TCHAR* const WorldPartitionLibrary = TEXT("/Script/Engine.WorldPartitionBlueprintLibrary");
	const TCHAR* const MapBuildLibrary = TEXT("/Script/HimalayanTruckSimEditor.HtsMapBuildLibrary");
	const TCHAR* const RoadImportLibrary = TEXT("/Script/HtsRoadsEditor.HtsRoadImportLibrary");

	struct FGetActorDescsParams { TArray<FActorDesc> Descs; bool bReturn = false; };
	struct FActorGuidsParams { TArray<FGuid> Guids; };

	bool GetActorDescs(TArray<FActorDesc>& Out, FString& Error)
	{
		FGetActorDescsParams P;
		if (!CallStatic(WorldPartitionLibrary, TEXT("GetActorDescs"), P, Error)) return false;
		Out = MoveTemp(P.Descs);
		return true;
	}

	bool LoadActors(const TArray<FGuid>& Guids, FString& Error)
	{
		FActorGuidsParams P; P.Guids = Guids;
		return CallStatic(WorldPartitionLibrary, TEXT("LoadActors"), P, Error);
	}

	bool UnloadActors(const TArray<FGuid>& Guids, FString& Error)
	{
		FActorGuidsParams P; P.Guids = Guids;
		return CallStatic(WorldPartitionLibrary, TEXT("UnloadActors"), P, Error);
	}

	/** Loads every World Partition actor of the open map; returns the number of descriptors or -1. */
	int32 LoadAllActors(FString& Error)
	{
		TArray<FActorDesc> Descs;
		if (!GetActorDescs(Descs, Error)) return -1;
		TArray<FGuid> Guids;
		for (const FActorDesc& D : Descs) Guids.Add(D.Guid);
		if (!LoadActors(Guids, Error)) return -1;
		return Descs.Num();
	}

	UEditorActorSubsystem* ActorSubsystem() { return GEditor ? GEditor->GetEditorSubsystem<UEditorActorSubsystem>() : nullptr; }

	bool InFolder(const AActor* Actor, const FString& Prefix) { return Actor->GetFolderPath().ToString().StartsWith(Prefix); }

	/** The top-level outliner folder of an actor ("Forest/b_01_02" -> "Forest"; none -> "(none)"). */
	FString TopFolder(const AActor* Actor)
	{
		FString Folder = Actor->GetFolderPath().ToString();
		if (Folder.IsEmpty()) return TEXT("(none)");
		int32 Slash;
		return Folder.FindChar(TEXT('/'), Slash) ? Folder.Left(Slash) : Folder;
	}

	void DestroyInChunks(TArray<AActor*>& Actors)
	{
		UEditorActorSubsystem* Subsystem = ActorSubsystem();
		for (int32 I = 0; I < Actors.Num(); I += 200)
		{
			TArray<AActor*> Chunk;
			for (int32 K = I; K < FMath::Min(I + 200, Actors.Num()); ++K) Chunk.Add(Actors[K]);
			Subsystem->DestroyActors(Chunk);
		}
	}

	bool ReadJsonFile(const FString& File, TSharedPtr<FJsonObject>& Out, FString& Error)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File)) { Error = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out) || !Out.IsValid()) { Error = FString::Printf(TEXT("%s is not valid JSON"), *File); return false; }
		return true;
	}

	/** The region of a call: the argument, or "region" of Data/Generated/ue_region.json. */
	bool ResolveRegion(const FString& Region, FString& Out, FString& Error)
	{
		if (!Region.IsEmpty()) { Out = Region; return true; }
		TSharedPtr<FJsonObject> Json;
		if (!ReadJsonFile(Root() / TEXT("Data/Generated/ue_region.json"), Json, Error)) return false;
		Out = Json->GetStringField(TEXT("region"));
		return !Out.IsEmpty();
	}

	/** "<i>_<j>" of file names like forest_3_4.json / rocks_big_3_4.json (the last two numbers), false if the name does not fit. */
	bool CellOfFile(const FString& File, int32& I, int32& J)
	{
		TArray<FString> Parts;
		FPaths::GetBaseFilename(File).ParseIntoArray(Parts, TEXT("_"), true);
		if (Parts.Num() < 3 || !Parts.Last().IsNumeric() || !Parts[Parts.Num() - 2].IsNumeric()) return false;
		I = FCString::Atoi(*Parts[Parts.Num() - 2]); J = FCString::Atoi(*Parts.Last());
		return true;
	}

	bool SetPropertyByName(UObject* Object, const TCHAR* Name, const void* Value)
	{
		FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
		if (!Property) return false;
		Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(Object), Value);
		return true;
	}

	struct FImportRoadCellsParams { FString CellFolder; FString AssetFolder; TMap<FString, FString> SlotMaterials; bool bFlipWinding = false; FString OnlyCell; int32 Return = 0; };
	struct FSpawnRoadCellActorsParams { FString CellFolder; FString AssetFolder; FString ActorFolder; FString OnlyCell; int32 Return = 0; };
	struct FSpawnInstancedParams { FString JsonFile; FString MeshFolder; FString Folder; float CellSizeM = 0.f; float CullStartM = 0.f; float CullEndM = 0.f; int32 Return = 0; };

	/** The road-cell importer of the road furniture and of the village walls (they share it): stale cell assets out, cells in, actors in the folder, ray tracing off. */
	FString ImportCellFolder(const FString& Dir, const FString& AssetFolder, const FString& ActorFolder, bool bCastShadow, const TCHAR* Label)
	{
		FReport R;
		FString Error;
		const FString CellDir = FPaths::ConvertRelativePathToFull(Dir);
		TMap<FString, FString> Slots;
		Slots.Add(TEXT("PARAPET"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Stone"));
		Slots.Add(TEXT("CONCRETE"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Stone"));
		Slots.Add(TEXT("STEEL"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Steel"));
		Slots.Add(TEXT("ROCK"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Rock"));
		for (const TPair<FString, FString>& Slot : Slots)
			if (!UEditorAssetLibrary::DoesAssetExist(Slot.Value)) return Fail(FString::Printf(TEXT("missing material %s (Tools/roads/ue_furn_material.py has not been run)"), *Slot.Value));
		if (!KumaonWorld(false, Error)) return Fail(Error);
		TSharedPtr<FJsonObject> Manifest;
		if (!ReadJsonFile(CellDir / TEXT("manifest.json"), Manifest, Error)) return Fail(Error);
		UEditorAssetLibrary::MakeDirectory(AssetFolder);
		TSet<FString> Keep;
		for (const TSharedPtr<FJsonValue>& Cell : Manifest->GetArrayField(TEXT("cells")))
			Keep.Add(FString::Printf(TEXT("SM_RoadCell_%d_%d"), static_cast<int32>(Cell->AsObject()->GetNumberField(TEXT("cx"))), static_cast<int32>(Cell->AsObject()->GetNumberField(TEXT("cy")))));
		int32 Stale = 0;
		for (const FString& Path : UEditorAssetLibrary::ListAssets(AssetFolder, false, false))
		{
			const FString Name = FPaths::GetBaseFilename(Path);
			if (!Keep.Contains(Name) && UEditorAssetLibrary::DeleteAsset(Path)) ++Stale;
		}
		FImportRoadCellsParams Import; Import.CellFolder = CellDir; Import.AssetFolder = AssetFolder; Import.SlotMaterials = Slots; Import.bFlipWinding = true;
		if (!CallStatic(RoadImportLibrary, TEXT("ImportRoadCells"), Import, Error)) return Fail(Error);
		FSpawnRoadCellActorsParams Spawn; Spawn.CellFolder = CellDir; Spawn.AssetFolder = AssetFolder; Spawn.ActorFolder = ActorFolder;
		if (!CallStatic(RoadImportLibrary, TEXT("SpawnRoadCellActors"), Spawn, Error)) return Fail(Error);
		int32 RayTracingOff = 0;
		for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
		{
			if (!InFolder(Actor, ActorFolder) || !Actor->IsA<AStaticMeshActor>()) continue;
			if (UStaticMeshComponent* Component = Actor->FindComponentByClass<UStaticMeshComponent>())
			{
				Component->SetVisibleInRayTracing(false);
				Component->SetCastShadow(bCastShadow);
				++RayTracingOff;
			}
		}
		int32 MeshesOff = 0;
		for (const FString& Path : UEditorAssetLibrary::ListAssets(AssetFolder, false, false))
		{
			UStaticMesh* Mesh = Cast<UStaticMesh>(UEditorAssetLibrary::LoadAsset(Path));
			if (!Mesh || !Mesh->bSupportRayTracing) continue;
			FProperty* Property = UStaticMesh::StaticClass()->FindPropertyByName(TEXT("bSupportRayTracing"));
			Mesh->PreEditChange(Property);
			Mesh->bSupportRayTracing = false;
			FPropertyChangedEvent Changed(Property);
			Mesh->PostEditChangeProperty(Changed);
			Mesh->MarkPackageDirty();
			++MeshesOff;
		}
		UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
		R.Json->SetStringField(TEXT("step"), Label);
		R.Json->SetNumberField(TEXT("stale_cell_assets_removed"), Stale);
		R.Json->SetNumberField(TEXT("cell_meshes"), Import.Return);
		R.Json->SetNumberField(TEXT("cell_actors"), Spawn.Return);
		R.Json->SetNumberField(TEXT("actors_out_of_ray_tracing"), RayTracingOff);
		R.Json->SetNumberField(TEXT("meshes_without_ray_tracing_support"), MeshesOff);
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: %s: %d meshes, %d actors in %s (%.0f s)"), Label, Import.Return, Spawn.Return, *ActorFolder, FPlatformTime::Seconds() - R.T0);
		return R.Done();
	}
}

FString UHtsLevelTools::ActorCounts(bool ForceLoadAll)
{
	FReport R;
	FString Error;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (ForceLoadAll)
	{
		const int32 Descs = LoadAllActors(Error);
		if (Descs < 0) return Fail(Error);
		R.Json->SetNumberField(TEXT("descs_loaded"), Descs);
	}
	TMap<FString, int32> Counts;
	const TArray<AActor*> All = ActorSubsystem()->GetAllLevelActors();
	for (const AActor* Actor : All) Counts.FindOrAdd(TopFolder(Actor))++;
	TSharedRef<FJsonObject> Folders = MakeShared<FJsonObject>();
	for (const TPair<FString, int32>& C : Counts) Folders->SetNumberField(C.Key, C.Value);
	R.Json->SetObjectField(TEXT("folders"), Folders);
	R.Json->SetNumberField(TEXT("actors"), All.Num());
	return R.Done();
}

namespace
{
	/** Loads every World Partition actor and destroys the actors of the outliner folders (prefix match: the importers only remove the actors that are LOADED when they run), then saves. */
	FString CleanFoldersImpl(const TArray<FString>& Folders)
	{
		FReport R;
		FString Error;
		if (!KumaonWorld(false, Error)) return Fail(Error);
		const int32 Descs = LoadAllActors(Error);
		if (Descs < 0) return Fail(Error);
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: clean folders: %d actor descriptors loaded (%.0f s)"), Descs, FPlatformTime::Seconds() - R.T0);
		const TArray<AActor*> All = ActorSubsystem()->GetAllLevelActors();
		TMap<FString, TArray<AActor*>> Selected;
		for (AActor* Actor : All)
			for (const FString& Folder : Folders)
				if (InFolder(Actor, Folder)) Selected.FindOrAdd(Folder).Add(Actor);
		TSharedRef<FJsonObject> Removed = MakeShared<FJsonObject>();
		for (const TPair<FString, TArray<AActor*>>& S : Selected) Removed->SetNumberField(S.Key, S.Value.Num());
		for (TPair<FString, TArray<AActor*>>& S : Selected)
		{
			DestroyInChunks(S.Value);
			UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: clean folders: removed %d actors of %s (%.0f s)"), S.Value.Num(), *S.Key, FPlatformTime::Seconds() - R.T0);
		}
		UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
		R.Json->SetNumberField(TEXT("descs_loaded"), Descs);
		R.Json->SetNumberField(TEXT("actors_before"), All.Num());
		R.Json->SetObjectField(TEXT("removed"), Removed);
		R.Json->SetNumberField(TEXT("actors_after"), ActorSubsystem()->GetAllLevelActors().Num());
		return R.Done();
	}

	/** Total number of instances in an instance file {mesh: [[x, y, z, ...], ...]}. */
	int32 CountInstances(const TSharedPtr<FJsonObject>& Json)
	{
		int32 N = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Mesh : Json->Values) N += Mesh.Value->AsArray().Num();
		return N;
	}
}

FString UHtsLevelTools::CleanEnvActors()
{
	return CleanFoldersImpl({ TEXT("Villages"), TEXT("VillageWalls"), TEXT("Forest"), TEXT("Rocks"), TEXT("Roads_Furniture"), TEXT("Roads_Generated") });
}

FString UHtsLevelTools::CleanFolders(const FString& FoldersCsv)
{
	TArray<FString> Folders;
	FoldersCsv.ParseIntoArray(Folders, TEXT(","), true);
	for (FString& Folder : Folders) Folder.TrimStartAndEndInline();
	if (Folders.IsEmpty()) return Fail(TEXT("no folders named"));
	return CleanFoldersImpl(Folders);
}

FString UHtsLevelTools::ImportSigns(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString File = Root() / TEXT("Data/Regions") / Region / TEXT("signs_instances.json");
	TSharedPtr<FJsonObject> Json;
	if (!ReadJsonFile(File, Json, Error)) return Fail(Error);
	FSpawnInstancedParams P;
	P.JsonFile = File; P.MeshFolder = TEXT("/Game/HimalayanTruckSim/Roads/Signs/Kit"); P.Folder = TEXT("Roads/Signs"); P.CellSizeM = 1000.f; P.CullStartM = 500.f; P.CullEndM = 900.f;
	if (!CallStatic(MapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
	if (P.Return < 0) return Fail(TEXT("the sign import failed (see the log): is the sign kit imported? (Tools/roads/ue_sign_kit_import.py with import_meshes)"));
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("instances_in_file"), CountInstances(Json));
	R.Json->SetNumberField(TEXT("instances_spawned"), P.Return);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportSigns: %d of %d sign instances (%.0f s)"), P.Return, CountInstances(Json), FPlatformTime::Seconds() - R.T0);
	return R.Done();
}

FString UHtsLevelTools::ImportGantries(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString KitDst = TEXT("/Game/HimalayanTruckSim/Roads/Signs/Kit"), GantryDst = TEXT("/Game/HimalayanTruckSim/Roads/Signs/GantryKit");
	TSet<FString> GantryMeshes, KitMeshes;
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/GantryKit/*.fbx")), true, false);
	for (const FString& F : Files) GantryMeshes.Add(FPaths::GetBaseFilename(F));
	Files.Reset();
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/SignKit/*.fbx")), true, false);
	for (const FString& F : Files) KitMeshes.Add(FPaths::GetBaseFilename(F));
	TSharedPtr<FJsonObject> Json;
	if (!ReadJsonFile(Root() / TEXT("Data/Regions") / Region / TEXT("gantry_instances.json"), Json, Error)) return Fail(Error + TEXT(" (Tools/roads/gen_gantries.py)"));
	struct FGroup { FString Key; FString Folder; FString MeshFolder; float CullStart; float CullEnd; TSharedRef<FJsonObject> Meshes = MakeShared<FJsonObject>(); int32 Rows = 0; };
	TArray<FGroup> Groups;
	Groups.Add({ TEXT("structure"), TEXT("Roads/Gantries/Structure"), GantryDst, 1500.f, 2000.f });
	Groups.Add({ TEXT("plates"), TEXT("Roads/Gantries/Plates"), KitDst, 1500.f, 2000.f });
	Groups.Add({ TEXT("lettering_kit"), TEXT("Roads/Gantries/Lettering_Kit"), KitDst, 600.f, 900.f });
	Groups.Add({ TEXT("lettering_gantry"), TEXT("Roads/Gantries/Lettering_Gantry"), GantryDst, 600.f, 900.f });
	TArray<FString> Missing;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Mesh : Json->Values)
	{
		const bool bGantry = GantryMeshes.Contains(Mesh.Key);
		if (!bGantry && !KitMeshes.Contains(Mesh.Key)) return Fail(FString::Printf(TEXT("no FBX for mesh %s"), *Mesh.Key));
		int32 Group;
		if (Mesh.Key.StartsWith(TEXT("SM_HTS_Gantry"))) { if (!bGantry) return Fail(FString::Printf(TEXT("no gantry FBX for mesh %s"), *Mesh.Key)); Group = 0; }
		else if (Mesh.Key.StartsWith(TEXT("SM_HTS_SignKit_Plate_"))) Group = 1;
		else Group = bGantry ? 3 : 2;
		if (!UEditorAssetLibrary::DoesAssetExist(Groups[Group].MeshFolder / Mesh.Key)) Missing.Add(Mesh.Key);
		Groups[Group].Meshes->SetField(Mesh.Key, Mesh.Value);
		Groups[Group].Rows += Mesh.Value->AsArray().Num();
	}
	if (!Missing.IsEmpty()) return Fail(FString::Printf(TEXT("%d meshes are not imported as assets (the kit import is not ported: run Tools/roads/ue_gantry_import.py once with import_meshes): %s"), Missing.Num(), *FString::Join(Missing, TEXT(", "))));
	const FString Tmp = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsGantry");
	IFileManager::Get().MakeDirectory(*Tmp, true);
	int32 Spawned = 0, Wanted = 0;
	TSharedRef<FJsonObject> PerGroup = MakeShared<FJsonObject>();
	for (const FGroup& G : Groups)
	{
		const FString File = Tmp / FString::Printf(TEXT("%s_gantry_%s.json"), *Region, *G.Key);
		FFileHelper::SaveStringToFile(FReport::Write(G.Meshes), *File);
		FSpawnInstancedParams P;
		P.JsonFile = File; P.MeshFolder = G.MeshFolder; P.Folder = G.Folder; P.CellSizeM = 1000.f; P.CullStartM = G.CullStart; P.CullEndM = G.CullEnd;
		if (!CallStatic(MapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
		TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("in_file"), G.Rows); Entry->SetNumberField(TEXT("spawned"), P.Return);
		PerGroup->SetObjectField(G.Key, Entry);
		Spawned += FMath::Max(P.Return, 0); Wanted += G.Rows;
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportGantries: %s: %d of %d (%.0f s)"), *G.Key, P.Return, G.Rows, FPlatformTime::Seconds() - R.T0);
	}
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetObjectField(TEXT("groups"), PerGroup);
	R.Json->SetNumberField(TEXT("instances_in_file"), Wanted);
	R.Json->SetNumberField(TEXT("instances_spawned"), Spawned);
	return R.Done();
}

FString UHtsLevelTools::ImportCells(const FString& Dir)
{
	FReport R;
	FString Error;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	const FString CellDir = FPaths::ConvertRelativePathToFull(Dir);
	const FHtsGeoRef Geo;
	FHtsMeshCells Cells(Geo);
	if (!Cells.ReadHrc(CellDir, Error)) return Fail(FString::Printf(TEXT("import cells: %s"), *Error));
	const int32 Meshes = FHtsCellImporter::Import(Cells, FHtsImportSettings());
	R.Json->SetStringField(TEXT("dir"), CellDir);
	R.Json->SetNumberField(TEXT("cell_meshes"), Meshes);
	R.Json->SetNumberField(TEXT("actors"), ActorSubsystem()->GetAllLevelActors().Num());
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportCells: %d meshes from %s (%.0f s)"), Meshes, *CellDir, FPlatformTime::Seconds() - R.T0);
	return R.Done();
}

FString UHtsLevelTools::ReplaceLandscape(const FString& R16, const FString& MetaJson)
{
	FReport R;
	FString Error;
	if (!KumaonWorld(true, Error)) return Fail(Error);
	if (!FPaths::FileExists(R16)) return Fail(FString::Printf(TEXT("height map %s not found"), *R16));
	TSharedPtr<FJsonObject> Meta;
	if (!ReadJsonFile(MetaJson, Meta, Error)) return Fail(Error);
	const int32 Descs = LoadAllActors(Error);
	if (Descs < 0) return Fail(Error);
	UMaterialInterface* Material = nullptr;
	TArray<AActor*> Old;
	for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
	{
		const FString Class = Actor->GetClass()->GetName();
		if (Class != TEXT("Landscape") && Class != TEXT("LandscapeStreamingProxy")) continue;
		Old.Add(Actor);
		if (Class == TEXT("Landscape")) if (const ALandscapeProxy* Proxy = Cast<ALandscapeProxy>(Actor)) Material = Proxy->GetLandscapeMaterial();
	}
	if (!Material) Material = Cast<UMaterialInterface>(UEditorAssetLibrary::LoadAsset(TEXT("/Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto")));
	if (!Material) UE_LOG(LogHtsWorldGen, Warning, TEXT("level tools: ReplaceLandscape: no landscape material found"));
	DestroyInChunks(Old);
	struct FCreateLandscapeParams { FString RawFile; int32 Size = 0; int32 QuadsPerSection = 0; int32 SectionsPerComponent = 0; FVector Scale; FVector CornerLocation; int32 GridSizeComponents = 0; UMaterialInterface* Material = nullptr; FString Return; };
	FCreateLandscapeParams P;
	const double Quad = Meta->GetNumberField(TEXT("quad_m")) * 100.0, Corner = Meta->GetNumberField(TEXT("corner_m")) * 100.0;
	P.RawFile = R16; P.Size = static_cast<int32>(Meta->GetNumberField(TEXT("size"))); P.QuadsPerSection = 127; P.SectionsPerComponent = 2;
	P.Scale = FVector(Quad, Quad, Meta->GetNumberField(TEXT("zscale")));
	P.CornerLocation = FVector(Corner, Corner, Meta->GetNumberField(TEXT("actor_z_m")) * 100.0);
	P.GridSizeComponents = 2; P.Material = Material;
	if (!CallStatic(MapBuildLibrary, TEXT("CreateLandscapeFromRaw"), P, Error)) return Fail(Error);
	if (P.Return.StartsWith(TEXT("ERROR"))) return Fail(P.Return);
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetNumberField(TEXT("descs_loaded"), Descs);
	R.Json->SetNumberField(TEXT("landscape_actors_removed"), Old.Num());
	R.Json->SetStringField(TEXT("landscape"), P.Return);
	R.Json->SetStringField(TEXT("r16"), R16);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ReplaceLandscape: %s from %s (%.0f s)"), *P.Return, *R16, FPlatformTime::Seconds() - R.T0);
	return R.Done();
}

FString UHtsLevelTools::ImportFurniture(const FString& Dir)
{
	return ImportCellFolder(Dir, TEXT("/Game/HimalayanTruckSim/Roads/FurnCells"), TEXT("Roads_Furniture"), false, TEXT("furniture"));
}

FString UHtsLevelTools::ImportVillageWalls(const FString& Dir)
{
	return ImportCellFolder(Dir, TEXT("/Game/HimalayanTruckSim/Roads/WallCells"), TEXT("VillageWalls"), true, TEXT("village walls"));
}

FString UHtsLevelTools::BuildWaterBodies(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	UWorld* World = KumaonWorld(true, Error);
	if (!World) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString Gen = Root() / TEXT("Data/Generated") / Region;
	const int32 Descs = LoadAllActors(Error);
	if (Descs < 0) return Fail(Error);
	UEditorActorSubsystem* Subsystem = ActorSubsystem();
	AWaterZone* Zone = nullptr;
	for (AActor* Actor : Subsystem->GetAllLevelActors()) if (AWaterZone* Found = Cast<AWaterZone>(Actor)) { Zone = Found; break; }
	if (!Zone) Zone = World->SpawnActor<AWaterZone>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!Zone) return Fail(TEXT("cannot spawn the WaterZone"));
	const double ExtentCm = 16256.0 * 100.0;                    // landscape 16.256 km, centred on the origin (mapspec.LS_CORNER = -8128 m)
	Zone->SetZoneExtent(FVector2D(ExtentCm + 20000.0, ExtentCm + 20000.0));
	const bool bLocal = true;
	const FVector Tessellation(400000.0, 400000.0, 200000.0);   // the water info texture covers a 4 km window around the camera: 5-24 m rivers keep their shape
	SetPropertyByName(Zone, TEXT("bEnableLocalOnlyTessellation"), &bLocal);
	SetPropertyByName(Zone, TEXT("LocalTessellationExtent"), &Tessellation);
	Zone->SetActorLabel(TEXT("WaterZone_Map"));
	Zone->SetFolderPath(TEXT("Water"));
	Zone->SetIsSpatiallyLoaded(false);                          // the zone must be loaded everywhere; the rivers stream with their cells
	TArray<AActor*> Old;
	for (AActor* Actor : Subsystem->GetAllLevelActors())
	{
		const FString Class = Actor->GetClass()->GetName();
		if (Class == TEXT("WaterBodyRiver") || Class == TEXT("WaterBodyLake")) Old.Add(Actor);
	}
	DestroyInChunks(Old);
	struct FRiversParams { FString JsonFile; float DepthM = 0.f; float VelocityMps = 0.f; FString Folder; int32 Return = 0; };
	struct FLakesParams { FString JsonFile; FString Folder; int32 Return = 0; };
	FRiversParams Rivers; Rivers.JsonFile = Gen / TEXT("kumaon_rivers.json"); Rivers.DepthM = 1.2f; Rivers.VelocityMps = 1.5f; Rivers.Folder = TEXT("Water/Rivers");
	if (!CallStatic(MapBuildLibrary, TEXT("SpawnRiversFromJson"), Rivers, Error)) return Fail(Error);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BuildWaterBodies: %d rivers (%.0f s)"), Rivers.Return, FPlatformTime::Seconds() - R.T0);
	FLakesParams Lakes; Lakes.JsonFile = Gen / TEXT("kumaon_lakes.json"); Lakes.Folder = TEXT("Water/Lakes");
	if (!CallStatic(MapBuildLibrary, TEXT("SpawnLakesFromJson"), Lakes, Error)) return Fail(Error);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BuildWaterBodies: %d lakes (%.0f s)"), Lakes.Return, FPlatformTime::Seconds() - R.T0);

	// the Water plugin's materials and the zone binding: without them the bodies draw grey slabs and nothing renders (Docs/HTS_WORLDGEN_PLUGIN.md I30)
	const FString W = TEXT("/Water/Materials/WaterSurface/");
	auto Load = [](const FString& Path) { return Cast<UMaterialInterface>(UEditorAssetLibrary::LoadAsset(Path)); };
	UMaterialInterface* River = Load(W + TEXT("Water_Material_River")); UMaterialInterface* Lake = Load(W + TEXT("Water_Material_Lake"));
	UMaterialInterface* RiverLod = Load(W + TEXT("LODs/Water_Material_River_LOD")); UMaterialInterface* LakeLod = Load(W + TEXT("LODs/Water_Material_Lake_LOD"));
	UMaterialInterface* UnderWater = Load(TEXT("/Water/Materials/PostProcessing/M_UnderWater_PostProcess_Volume"));
	UMaterialInterface* ToLake = Load(W + TEXT("Transitions/Water_Material_River_To_Lake_Transition")); UMaterialInterface* ToOcean = Load(W + TEXT("Transitions/Water_Material_River_To_Ocean_Transition"));
	if (!River || !Lake || !RiverLod || !LakeLod || !UnderWater || !ToLake || !ToOcean) return Fail(TEXT("a Water plugin material is missing (is the Water plugin content available?)"));
	int32 RiverBodies = 0, LakeBodies = 0;
	for (AActor* Actor : Subsystem->GetAllLevelActors())
	{
		AWaterBody* Body = Cast<AWaterBody>(Actor);
		if (!Body) continue;
		UWaterBodyComponent* Component = Body->GetWaterBodyComponent();
		const FString Class = Actor->GetClass()->GetName();
		if (!Component || (Class != TEXT("WaterBodyRiver") && Class != TEXT("WaterBodyLake"))) continue;
		if (Class == TEXT("WaterBodyRiver"))
		{
			Component->SetWaterMaterial(River);
			Component->SetWaterStaticMeshMaterial(RiverLod);
			if (UWaterBodyRiverComponent* RiverComponent = Cast<UWaterBodyRiverComponent>(Component)) { RiverComponent->SetLakeTransitionMaterial(ToLake); RiverComponent->SetOceanTransitionMaterial(ToOcean); }
			++RiverBodies;
		}
		else
		{
			Component->SetWaterMaterial(Lake);
			Component->SetWaterStaticMeshMaterial(LakeLod);
			++LakeBodies;
		}
		Component->SetUnderwaterPostProcessMaterial(UnderWater);
		Component->SetWaterZoneOverride(Zone);
	}
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("old_bodies_removed"), Old.Num());
	R.Json->SetNumberField(TEXT("rivers_spawned"), Rivers.Return);
	R.Json->SetNumberField(TEXT("lakes_spawned"), Lakes.Return);
	R.Json->SetNumberField(TEXT("rivers_with_materials"), RiverBodies);
	R.Json->SetNumberField(TEXT("lakes_with_materials"), LakeBodies);
	return R.Done();
}

FString UHtsLevelTools::ImportVillages(const FString& RegionArg, float CellM)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	if (!UEditorAssetLibrary::DoesAssetExist(TEXT("/Game/HimalayanTruckSim/Indian/Village/M_HTS_Village"))) return Fail(TEXT("M_HTS_Village is missing: Tools/kumaon/ue_village_material.py has not been run"));
	const FString Reg = Root() / TEXT("Data/Regions") / Region;
	const int32 Total = UHtsBuildingLibrary::ImportBuildings(Reg / TEXT("villages_instances.json"), Reg / TEXT("building_kits.json"), TEXT("Villages"), CellM > 0.f ? CellM : 500.f);
	if (Total < 0) return Fail(TEXT("the buildings import failed (see the log)"));
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("building_instances"), Total);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportVillages: %d building instances (%.0f s)"), Total, FPlatformTime::Seconds() - R.T0);
	return R.Done();
}

FString UHtsLevelTools::BakeForest(const FString& RegionArg, float CellM, float CullStartM, float CullEndM)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	UEditorActorSubsystem* Subsystem = ActorSubsystem();
	int32 Volumes = 0;
	for (AActor* Actor : Subsystem->GetAllLevelActors())
		if (Actor->GetClass()->GetName() == TEXT("PCGVolume") && Actor->GetActorLabel().StartsWith(TEXT("PCG_Forest"))) { Subsystem->DestroyActor(Actor); ++Volumes; }
	const FString Dir = Root() / TEXT("Data/Generated") / Region / TEXT("forest");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("forest_*_*.json")), true, false);
	Files.Sort();
	int32 Trees = 0, Failed = 0, Done = 0;
	for (const FString& File : Files)
	{
		int32 I, J;
		if (!CellOfFile(File, I, J)) continue;
		FSpawnInstancedParams P;
		P.JsonFile = Dir / File; P.MeshFolder = TEXT("/Game/HimalayanTruckSim/Vegetation/Trees"); P.Folder = FString::Printf(TEXT("Forest/b_%02d_%02d"), I, J);
		P.CellSizeM = CellM > 0.f ? CellM : 500.f; P.CullStartM = CullStartM; P.CullEndM = CullEndM;
		if (!CallStatic(MapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
		if (P.Return < 0) { ++Failed; UE_LOG(LogHtsWorldGen, Warning, TEXT("level tools: BakeForest: failed %s"), *File); }
		else { Trees += P.Return; ++Done; }
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BakeForest: %d trees from %d files (%.0f s)"), Trees, Done, FPlatformTime::Seconds() - R.T0);
	int32 NoCollision = 0;                                      // no physics for the trees (hundreds of thousands of instances): the roads keep their own clearance
	for (AActor* Actor : Subsystem->GetAllLevelActors())
	{
		if (!InFolder(Actor, TEXT("Forest"))) continue;
		TArray<UInstancedStaticMeshComponent*> Components;
		Actor->GetComponents<UInstancedStaticMeshComponent>(Components);
		for (UInstancedStaticMeshComponent* Component : Components) { Component->SetCollisionEnabled(ECollisionEnabled::NoCollision); ++NoCollision; }
	}
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("pcg_volumes_removed"), Volumes);
	R.Json->SetNumberField(TEXT("files"), Done);
	R.Json->SetNumberField(TEXT("files_failed"), Failed);
	R.Json->SetNumberField(TEXT("trees"), Trees);
	R.Json->SetNumberField(TEXT("components_collision_off"), NoCollision);
	return R.Done();
}

FString UHtsLevelTools::BakeRocks(const FString& RegionArg, float CellM, float BigStartM, float BigEndM, float SmallStartM, float SmallEndM)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString Dir = Root() / TEXT("Data/Generated") / Region / TEXT("rocks");
	int32 Instances = 0, Done = 0, Failed = 0;
	for (const TCHAR* Kind : { TEXT("big"), TEXT("small") })
	{
		const bool bBig = FString(Kind) == TEXT("big");
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Dir / FString::Printf(TEXT("rocks_%s_*_*.json"), Kind)), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			int32 I, J;
			if (!CellOfFile(File, I, J)) continue;
			FSpawnInstancedParams P;
			P.JsonFile = Dir / File; P.MeshFolder = TEXT("/Game/HimalayanTruckSim/Vegetation/Rocks"); P.Folder = FString::Printf(TEXT("Rocks/%s/b_%02d_%02d"), Kind, I, J);
			P.CellSizeM = CellM > 0.f ? CellM : 500.f; P.CullStartM = bBig ? BigStartM : SmallStartM; P.CullEndM = bBig ? BigEndM : SmallEndM;
			if (!CallStatic(MapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
			if (P.Return < 0) { ++Failed; UE_LOG(LogHtsWorldGen, Warning, TEXT("level tools: BakeRocks: failed %s"), *File); }
			else { Instances += P.Return; ++Done; }
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BakeRocks: %s done, %d files so far (%.0f s)"), Kind, Done, FPlatformTime::Seconds() - R.T0);
	}
	int32 NoCollision = 0;
	for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
	{
		if (!InFolder(Actor, TEXT("Rocks"))) continue;
		TArray<UInstancedStaticMeshComponent*> Components;
		Actor->GetComponents<UInstancedStaticMeshComponent>(Components);
		for (UInstancedStaticMeshComponent* Component : Components) { Component->SetCollisionEnabled(ECollisionEnabled::NoCollision); ++NoCollision; }
	}
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("files"), Done);
	R.Json->SetNumberField(TEXT("files_failed"), Failed);
	R.Json->SetNumberField(TEXT("instances"), Instances);
	R.Json->SetNumberField(TEXT("components_collision_off"), NoCollision);
	return R.Done();
}

FString UHtsLevelTools::ShowRegion(float Cx, float Cy, float R)
{
	FReport Report;
	FString Error;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	const double X = Cx * 100.0, Y = Cy * 100.0, Radius = R * 100.0;
	TArray<FActorDesc> Descs;
	if (!GetActorDescs(Descs, Error)) return Fail(Error);
	TArray<FGuid> Keep, Drop;
	for (const FActorDesc& D : Descs)
	{
		const double Nx = FMath::Clamp(X, D.Bounds.Min.X, D.Bounds.Max.X), Ny = FMath::Clamp(Y, D.Bounds.Min.Y, D.Bounds.Max.Y);
		const FString Native = D.NativeClass ? D.NativeClass->GetName() : FString();
		const bool bTerrain = Native == TEXT("Landscape") || Native == TEXT("LandscapeStreamingProxy");     // the whole terrain stays loaded: the far mountains and their snow are part of the view
		((bTerrain || FMath::Square(Nx - X) + FMath::Square(Ny - Y) <= Radius * Radius) ? Keep : Drop).Add(D.Guid);
	}
	if (!UnloadActors(Drop, Error) || !LoadActors(Keep, Error)) return Fail(Error);
	Report.Json->SetNumberField(TEXT("descriptors"), Descs.Num());
	Report.Json->SetNumberField(TEXT("kept_loaded"), Keep.Num());
	Report.Json->SetNumberField(TEXT("unloaded"), Drop.Num());
	Report.Json->SetNumberField(TEXT("actors_now_loaded"), ActorSubsystem()->GetAllLevelActors().Num());
	return Report.Done();
}

FString UHtsLevelTools::SaveAll()
{
	FReport R;
	const bool bSaved = UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	R.Json->SetBoolField(TEXT("saved"), bSaved);
	return R.Done();
}
