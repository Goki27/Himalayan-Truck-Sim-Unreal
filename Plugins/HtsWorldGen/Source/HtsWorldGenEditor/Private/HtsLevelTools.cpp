#include "HtsLevelTools.h"

#include "HtsBuildingLibrary.h"
#include "HtsCellImport.h"
#include "HtsGeoRef.h"
#include "HtsMeshCells.h"
#include "HtsVehicleAssets.h"
#include "HtsFuelStations.h"
#include "HtsWorldGenCore.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EditorAssetLibrary.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "Landscape.h"
#include "LandscapeBlueprintBrushBase.h"
#include "LandscapeProxy.h"
#include "LandscapeSettings.h"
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
#include "WaterRuntimeSettings.h"
#include "WaterZoneActor.h"
#include "WorldPartition/WorldPartitionBlueprintLibrary.h"

/**
 * The level refresh tools (see HtsLevelTools.h). Three things are shared by the functions: the result as one JSON text, a check that the Kumaon map is the open map, and a call of a
 * BlueprintCallable static of another module (the engine's World Partition library, the project's HtsMapBuildLibrary, the HtsRoads importer) by name, with the parameters in a struct that
 * mirrors the UFUNCTION (the parameter block is checked against the function's size): those libraries do not export their symbols, so the plugin cannot link against them.
 *
 * Rule of every tool (tests: HtsLevelToolsTests.inc, Hts.LevelTools.*): ALL input is checked BEFORE the first actor or asset is removed, so a bad file, a missing folder or a missing library
 * leaves the map as it was; a step that goes wrong in the middle answers {"ok": false, "error": ...} with its counts, and every step replaces what it made earlier, so running it again is the way back.
 */
namespace
{
	const TCHAR* const KumaonMap = TEXT("/Game/HimalayanTruckSim/Maps/Kumaon");
	const TCHAR* const FurnitureMaterialFolder = TEXT("/Game/HimalayanTruckSim/Roads/Furniture/");

	FString GMapOverride;                    // tests: package name of the world that counts as the Kumaon map
	bool bSkipSave = false;                  // tests: SaveDirtyPackages would ask where to save an unsaved test map

	/** Saves every dirty map and content package; false when one could not be saved (a file held open by another program, no disk space). */
	bool SavePackages() { return bSkipSave || UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true); }

	/** SavePackages as the error text of an answer (empty when it worked). */
	FString SaveProblem()
	{
		return SavePackages() ? FString() : FString(TEXT("the work is done in the open map but a package could not be saved (a file held open by another program? see the log): fix that, then call SaveAll"));
	}

	/** Engine code (the Water brush manager) inserts a landscape edit layer through a MODAL drag/drop dialog unless ULandscapeSettings::bShowDialogForAutomaticLayerCreation is off: in a tool call nobody clicks, so the
	 *  water step of the first real refresh (2026-10-24) stood at "Insert New Landscape Edit Layer" for ever. The setting is off for the length of the scope and put back afterwards. */
	struct FNoLayerDialog
	{
		ULandscapeSettings* Settings = GetMutableDefault<ULandscapeSettings>();
		bool bWas = Settings && Settings->bShowDialogForAutomaticLayerCreation;
		FNoLayerDialog() { if (Settings) Settings->bShowDialogForAutomaticLayerCreation = false; }
		~FNoLayerDialog() { if (Settings) Settings->bShowDialogForAutomaticLayerCreation = bWas; }
	};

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
		/** The answer: ok when Error is empty. A step that did its work but met a problem on the way (a failed file, a package that could not be saved) answers with its counts AND the error. */
		FString Done(const FString& Error = FString())
		{
			Json->SetBoolField(TEXT("ok"), Error.IsEmpty());
			if (!Error.IsEmpty())
			{
				UE_LOG(LogHtsWorldGen, Error, TEXT("level tools: %s"), *Error);
				Json->SetStringField(TEXT("error"), Error);
			}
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
		const FString Wanted = GMapOverride.IsEmpty() ? FString(KumaonMap) : GMapOverride;
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if ((!World || World->GetOutermost()->GetName() != Wanted) && bOpenIfNeeded && FPackageName::DoesPackageExist(Wanted))
		{
			UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: the open map is %s, loading %s"), World ? *World->GetOutermost()->GetName() : TEXT("none"), *Wanted);
			UEditorLoadingAndSavingUtils::LoadMap(Wanted);
			World = GEditor->GetEditorWorldContext().World();
		}
		if (!World || World->GetOutermost()->GetName() != Wanted)
		{
			Error = FString::Printf(TEXT("the Kumaon map is not open (open map: %s); refusing to edit another map"), World ? *World->GetOutermost()->GetName() : TEXT("none"));
			return nullptr;
		}
		return World;
	}

	/** Finds Class::Function: false with an error text when the class or the function is missing or the parameter block TParams is too small for it. */
	template <typename TParams>
	bool FindStatic(const TCHAR* ClassPath, const TCHAR* FunctionName, UClass*& Class, UFunction*& Function, FString& Error)
	{
		Class = FindObject<UClass>(nullptr, ClassPath);
		if (!Class) { Error = FString::Printf(TEXT("class %s not found (module not loaded?)"), ClassPath); return false; }
		Function = Class->FindFunctionByName(FunctionName);
		if (!Function) { Error = FString::Printf(TEXT("%s has no function %s"), ClassPath, FunctionName); return false; }
		if (Function->ParmsSize > static_cast<int32>(sizeof(TParams))) { Error = FString::Printf(TEXT("%s::%s: the parameter block is %d bytes, this code has %d"), ClassPath, FunctionName, Function->ParmsSize, static_cast<int32>(sizeof(TParams))); return false; }
		return true;
	}

	/** A tool checks the libraries it will call BEFORE it removes anything. */
	template <typename TParams>
	bool RequireStatic(const TCHAR* ClassPath, const TCHAR* FunctionName, FString& Error)
	{
		UClass* Class; UFunction* Function;
		return FindStatic<TParams>(ClassPath, FunctionName, Class, Function, Error);
	}

	/** Calls Class::Function with the parameter block P. */
	template <typename TParams>
	bool CallStatic(const TCHAR* ClassPath, const TCHAR* FunctionName, TParams& P, FString& Error)
	{
		UClass* Class; UFunction* Function;
		if (!FindStatic<TParams>(ClassPath, FunctionName, Class, Function, Error)) return false;
		Class->GetDefaultObject()->ProcessEvent(Function, &P);
		return true;
	}

	const TCHAR* const WorldPartitionLibrary = TEXT("/Script/Engine.WorldPartitionBlueprintLibrary");
	const TCHAR* GMapBuildLibrary = TEXT("/Script/HimalayanTruckSimEditor.HtsMapBuildLibrary");        // not const: the tests point these two at UHtsLevelToolsFake
	const TCHAR* GRoadImportLibrary = TEXT("/Script/HtsRoadsEditor.HtsRoadImportLibrary");

	struct FGetActorDescsParams { TArray<FActorDesc> Descs; bool bReturn = false; };
	struct FActorGuidsParams { TArray<FGuid> Guids; };

	bool GetActorDescs(TArray<FActorDesc>& Out, FString& Error, bool* bComplete = nullptr)
	{
		FGetActorDescsParams P;
		if (!CallStatic(WorldPartitionLibrary, TEXT("GetActorDescs"), P, Error)) return false;
		Out = MoveTemp(P.Descs);
		if (bComplete) *bComplete = P.bReturn;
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

	/** Loads every World Partition actor of the open map; returns the number of descriptors or -1. (A map without World Partition has all its actors loaded: 0.) */
	int32 LoadAllActors(FString& Error)
	{
		TArray<FActorDesc> Descs;
		bool bComplete = true;
		if (!GetActorDescs(Descs, Error, &bComplete)) return -1;
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!bComplete && World && World->GetWorldPartition()) UE_LOG(LogHtsWorldGen, Warning, TEXT("level tools: the actor descriptor list is incomplete (a child container did not load): %d descriptors"), Descs.Num());
		TArray<FGuid> Guids;
		for (const FActorDesc& D : Descs) Guids.Add(D.Guid);
		if (!LoadActors(Guids, Error)) return -1;
		return Descs.Num();
	}

	UEditorActorSubsystem* ActorSubsystem() { return GEditor ? GEditor->GetEditorSubsystem<UEditorActorSubsystem>() : nullptr; }

	/** The actor sits in the outliner folder Prefix or below (prefix match). Actors without a folder (their path is None, which reads "None") sit in no folder, and an empty prefix matches nothing. */
	bool InFolder(const AActor* Actor, const FString& Prefix)
	{
		const FName Path = Actor->GetFolderPath();
		return !Prefix.IsEmpty() && !Path.IsNone() && Path.ToString().StartsWith(Prefix);
	}

	/** The top-level outliner folder of an actor ("Forest/b_01_02" -> "Forest"; none -> "(none)"). */
	FString TopFolder(const AActor* Actor)
	{
		const FName Path = Actor->GetFolderPath();
		if (Path.IsNone()) return TEXT("(none)");
		const FString Folder = Path.ToString();
		int32 Slash;
		return Folder.FindChar(TEXT('/'), Slash) ? Folder.Left(Slash) : Folder;
	}

	/** Destroys the actors in chunks; returns how many of them are still alive afterwards. */
	int32 DestroyInChunks(TArray<AActor*>& Actors)
	{
		UEditorActorSubsystem* Subsystem = ActorSubsystem();
		for (int32 I = 0; I < Actors.Num(); I += 200)
		{
			TArray<AActor*> Chunk;
			for (int32 K = I; K < FMath::Min(I + 200, Actors.Num()); ++K) Chunk.Add(Actors[K]);
			Subsystem->DestroyActors(Chunk);
		}
		int32 Alive = 0;
		for (const AActor* Actor : Actors) if (IsValid(Actor)) ++Alive;
		return Alive;
	}

	/** Removes the landscape brushes (the Water plugin's WaterBrushManager, one per landscape) whose landscape is gone: every ReplaceLandscape left one behind, and every editor start
	 *  logged "Failed import for Landscape" for each (14 on 2026-10-28). Returns how many were removed, -1 when one of them could not be removed. */
	int32 RemoveOrphanBrushes()
	{
		TArray<AActor*> Orphans;
		for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
			if (const ALandscapeBlueprintBrushBase* Brush = Cast<ALandscapeBlueprintBrushBase>(Actor)) if (!IsValid(Brush->GetOwningLandscape())) Orphans.Add(Actor);
		const int32 N = Orphans.Num();
		return DestroyInChunks(Orphans) > 0 ? -1 : N;
	}

	bool ReadJsonFile(const FString& File, TSharedPtr<FJsonObject>& Out, FString& Error)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File)) { Error = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out) || !Out.IsValid()) { Error = FString::Printf(TEXT("%s is not a valid JSON object"), *File); return false; }
		return true;
	}

	/** A number field: the JSON value must BE a number (TryGetNumberField would also take the text "255"). */
	bool NumberField(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, double& Out)
	{
		const TSharedPtr<FJsonValue> Value = Object->TryGetField(Key);
		return Value.IsValid() && Value->Type == EJson::Number && Value->TryGetNumber(Out) && FMath::IsFinite(Out);
	}

	/** A region is a folder name under Data/Regions and Data/Generated: letters, digits, _ and - (no path separators, no ..). */
	bool ValidRegionName(const FString& Name)
	{
		if (Name.IsEmpty() || Name.Len() > 64) return false;
		for (const TCHAR C : Name) if (!((C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('_') || C == TEXT('-'))) return false;
		return true;
	}

	/** The region of a call: the argument, or "region" of RegionFile (Data/Generated/ue_region.json). */
	bool ResolveRegionFile(const FString& Region, const FString& RegionFile, FString& Out, FString& Error)
	{
		FString Name = Region;
		if (Name.IsEmpty())
		{
			TSharedPtr<FJsonObject> Json;
			if (!ReadJsonFile(RegionFile, Json, Error)) return false;
			const TSharedPtr<FJsonValue> Field = Json->TryGetField(TEXT("region"));        // the value must BE a string (TryGetStringField would also take the number 5)
			if (!Field.IsValid() || Field->Type != EJson::String || !Field->TryGetString(Name) || Name.IsEmpty()) { Error = FString::Printf(TEXT("%s has no \"region\""), *RegionFile); return false; }
		}
		if (!ValidRegionName(Name)) { Error = FString::Printf(TEXT("invalid region name \"%s\" (letters, digits, _ and - only)"), *Name); return false; }
		Out = Name;
		return true;
	}

	bool ResolveRegion(const FString& Region, FString& Out, FString& Error) { return ResolveRegionFile(Region, Root() / TEXT("Data/Generated/ue_region.json"), Out, Error); }

	/** The folders of a comma separated list: trimmed, empty names dropped. */
	TArray<FString> ParseFolders(const FString& Csv)
	{
		TArray<FString> Parts, Folders;
		Csv.ParseIntoArray(Parts, TEXT(","), true);
		for (FString& Part : Parts) { Part.TrimStartAndEndInline(); if (!Part.IsEmpty()) Folders.AddUnique(Part); }
		return Folders;
	}

	/** A cell number of a file name: ASCII digits only, 1 to 6 of them (no sign, no decimal point). */
	bool IsCellNumber(const FString& Text)
	{
		if (Text.IsEmpty() || Text.Len() > 6) return false;
		for (const TCHAR C : Text) if (C < TEXT('0') || C > TEXT('9')) return false;
		return true;
	}

	/** "<i>_<j>" of file names like forest_3_4.json / rocks_big_3_4.json (the last two numbers), false if the name does not fit. */
	bool CellOfFile(const FString& File, int32& I, int32& J)
	{
		TArray<FString> Parts;
		FPaths::GetBaseFilename(File).ParseIntoArray(Parts, TEXT("_"), true);
		if (Parts.Num() < 3 || !IsCellNumber(Parts.Last()) || !IsCellNumber(Parts[Parts.Num() - 2])) return false;
		I = FCString::Atoi(*Parts[Parts.Num() - 2]); J = FCString::Atoi(*Parts.Last());
		return true;
	}

	/** The files of a folder that carry a cell in their name (forest_3_4.json), sorted. */
	TArray<FString> CellFiles(const FString& Dir, const FString& Pattern)
	{
		TArray<FString> Found, Files;
		IFileManager::Get().FindFiles(Found, *(Dir / Pattern), true, false);
		Found.Sort();
		for (const FString& File : Found) { int32 I, J; if (CellOfFile(File, I, J)) Files.Add(File); }
		return Files;
	}

	/** An instance file {mesh: [[x, y, z, yaw, (sx, sy, sz, ...)], ...]} in game metres, read and CHECKED: every mesh has rows, every row is an array of numbers with at least four. */
	struct FInstanceFile
	{
		TSharedPtr<FJsonObject> Json;
		int32 Rows = 0;
		TArray<FString> Meshes;
	};

	bool ReadInstanceFile(const FString& File, FInstanceFile& Out, FString& Error)
	{
		if (!ReadJsonFile(File, Out.Json, Error)) return false;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Mesh : Out.Json->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			if (!Mesh.Value->TryGetArray(Rows)) { Error = FString::Printf(TEXT("%s: \"%s\" is not a list of rows"), *File, *Mesh.Key); return false; }
			for (int32 R = 0; R < Rows->Num(); ++R)
			{
				const TArray<TSharedPtr<FJsonValue>>* Cols = nullptr;
				bool bGood = (*Rows)[R]->TryGetArray(Cols) && Cols->Num() >= 4;
				for (int32 C = 0; bGood && C < FMath::Min(Cols->Num(), 7); ++C) bGood = (*Cols)[C]->Type == EJson::Number;
				if (!bGood) { Error = FString::Printf(TEXT("%s: mesh \"%s\", row %d is not [x, y, z, yaw, ...] numbers"), *File, *Mesh.Key, R); return false; }
			}
			if (Rows->IsEmpty()) continue;                    // real bake files list meshes without instances in a cell: fine
			Out.Rows += Rows->Num();
			Out.Meshes.Add(Mesh.Key);
		}
		return true;
	}

	/** The meshes that are not imported as assets in MeshFolder (comma separated; empty: all there). */
	FString MissingMeshes(const TArray<FString>& Meshes, const FString& MeshFolder)
	{
		TArray<FString> Missing;
		for (const FString& Mesh : Meshes) if (!UEditorAssetLibrary::DoesAssetExist(MeshFolder / Mesh)) Missing.Add(Mesh);
		return FString::Join(Missing, TEXT(", "));
	}

	/** manifest.json of a cell folder (road furniture, village walls), CHECKED: a non-empty "cells" list of objects with id, file, cx, cy and origin_m (two numbers), the fields the importer reads. */
	bool ReadCellManifest(const FString& File, TSet<FString>& Names, int32& Count, FString& Error)
	{
		TSharedPtr<FJsonObject> Manifest;
		if (!ReadJsonFile(File, Manifest, Error)) return false;
		const TArray<TSharedPtr<FJsonValue>>* Cells = nullptr;
		if (!Manifest->TryGetArrayField(TEXT("cells"), Cells) || Cells->IsEmpty()) { Error = FString::Printf(TEXT("%s has no \"cells\""), *File); return false; }
		for (int32 I = 0; I < Cells->Num(); ++I)
		{
			const TSharedPtr<FJsonObject>* Cell = nullptr;
			if (!(*Cells)[I]->TryGetObject(Cell)) { Error = FString::Printf(TEXT("%s: cell %d is not an object"), *File, I); return false; }
			double Cx, Cy;
			FString Id, CellFile;
			const TArray<TSharedPtr<FJsonValue>>* Origin = nullptr;
			if (!(*Cell)->TryGetStringField(TEXT("id"), Id) || !(*Cell)->TryGetStringField(TEXT("file"), CellFile)) { Error = FString::Printf(TEXT("%s: cell %d has no \"id\" and \"file\""), *File, I); return false; }
			if (!NumberField(*Cell, TEXT("cx"), Cx)) { Error = FString::Printf(TEXT("%s: cell %d: \"cx\" is not a number"), *File, I); return false; }
			if (!NumberField(*Cell, TEXT("cy"), Cy)) { Error = FString::Printf(TEXT("%s: cell %d: \"cy\" is not a number"), *File, I); return false; }
			if (!(*Cell)->TryGetArrayField(TEXT("origin_m"), Origin) || Origin->Num() < 2 || (*Origin)[0]->Type != EJson::Number || (*Origin)[1]->Type != EJson::Number) { Error = FString::Printf(TEXT("%s: cell %d: \"origin_m\" needs two numbers"), *File, I); return false; }
			Names.Add(FString::Printf(TEXT("SM_RoadCell_%d_%d"), static_cast<int32>(Cx), static_cast<int32>(Cy)));
		}
		Count = Cells->Num();
		return true;
	}

	/** An asset name: ASCII letters, digits and _, 1 to 128 (no path, no dot). */
	bool ValidAssetName(const FString& Name)
	{
		if (Name.IsEmpty() || Name.Len() > 128) return false;
		for (const TCHAR C : Name) if (!((C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('_'))) return false;
		return true;
	}

	/** One landmark of landmark_placements.json: metres and degrees. */
	struct FPlacement { FString Name; FString Model; double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0; };

	/** Half the side of the Kumaon landscape in metres (centred on the origin, mapspec.LS_CORNER = -8128 m): a placement outside it is a mistake of the data. */
	constexpr double MapHalfM = 8128.0;

	/** The array of landmark placements of a region, read and CHECKED: a non-empty list of objects with a name (once), a model that is an asset name, and x, y, z, yaw as numbers, x and y inside the map. */
	bool ReadPlacements(const FString& File, TArray<FPlacement>& Out, FString& Error)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File)) { Error = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		TArray<TSharedPtr<FJsonValue>> List;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List)) { Error = FString::Printf(TEXT("%s is not a valid JSON list"), *File); return false; }
		if (List.IsEmpty()) { Error = FString::Printf(TEXT("%s has no landmark (refusing to remove every temple)"), *File); return false; }
		TSet<FString> Names;
		for (int32 I = 0; I < List.Num(); ++I)
		{
			const TSharedPtr<FJsonObject>* Entry = nullptr;
			if (!List[I]->TryGetObject(Entry)) { Error = FString::Printf(TEXT("%s: entry %d is not an object"), *File, I); return false; }
			FPlacement P;
			if (!(*Entry)->TryGetStringField(TEXT("name"), P.Name) || P.Name.IsEmpty()) { Error = FString::Printf(TEXT("%s: entry %d has no name"), *File, I); return false; }
			if (!(*Entry)->TryGetStringField(TEXT("model"), P.Model) || !ValidAssetName(P.Model)) { Error = FString::Printf(TEXT("%s: landmark %s has no valid model (an asset name: letters, digits, _)"), *File, *P.Name); return false; }
			const TPair<const TCHAR*, double*> Fields[] = { { TEXT("x"), &P.X }, { TEXT("y"), &P.Y }, { TEXT("z"), &P.Z }, { TEXT("yaw"), &P.Yaw } };
			for (const TPair<const TCHAR*, double*>& Field : Fields)
				if (!NumberField(*Entry, Field.Key, *Field.Value)) { Error = FString::Printf(TEXT("%s: landmark %s: \"%s\" is missing or not a number"), *File, *P.Name, Field.Key); return false; }
			if (FMath::Abs(P.X) > MapHalfM || FMath::Abs(P.Y) > MapHalfM) { Error = FString::Printf(TEXT("%s: landmark %s at (%g, %g) m lies outside the map (+-%g m)"), *File, *P.Name, P.X, P.Y, MapHalfM); return false; }
			if (Names.Contains(P.Name)) { Error = FString::Printf(TEXT("%s: the name %s is used twice"), *File, *P.Name); return false; }
			Names.Add(P.Name);
			Out.Add(MoveTemp(P));
		}
		return true;
	}

	bool SetPropertyByName(UObject* Object, const TCHAR* Name, const void* Value)
	{
		FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
		if (!Property) return false;
		Object->Modify();                                       // marks its package as changed: SaveAll skips the others
		Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(Object), Value);
		return true;
	}

	struct FImportRoadCellsParams { FString CellFolder; FString AssetFolder; TMap<FString, FString> SlotMaterials; bool bFlipWinding = false; FString OnlyCell; int32 Return = 0; };
	struct FSpawnRoadCellActorsParams { FString CellFolder; FString AssetFolder; FString ActorFolder; FString OnlyCell; int32 Return = 0; };
	struct FSpawnInstancedParams { FString JsonFile; FString MeshFolder; FString Folder; float CellSizeM = 0.f; float CullStartM = 0.f; float CullEndM = 0.f; int32 Return = 0; };
	struct FCreateLandscapeParams { FString RawFile; int32 Size = 0; int32 QuadsPerSection = 0; int32 SectionsPerComponent = 0; FVector Scale; FVector CornerLocation; int32 GridSizeComponents = 0; UMaterialInterface* Material = nullptr; FString Return; };
	struct FRiversParams { FString JsonFile; float DepthM = 0.f; float VelocityMps = 0.f; FString Folder; int32 Return = 0; };
	struct FLakesParams { FString JsonFile; FString Folder; int32 Return = 0; };

	const FString SignKitFolder = TEXT("/Game/HimalayanTruckSim/Roads/Signs/Kit");

	/** The road-cell importer of the road furniture and of the village walls (they share it). Order: world, manifest, materials, libraries (all checked), then cells in, cell actors in (the library
	 *  replaces the actors of the folder), and only when both worked the stale cell meshes of older runs out; then the actors out of ray tracing. */
	FString ImportCellFolder(const FString& Dir, const FString& AssetFolder, const FString& ActorFolder, bool bCastShadow, const TCHAR* Label)
	{
		FReport R;
		FString Error;
		if (!KumaonWorld(false, Error)) return Fail(Error);
		const FString CellDir = FPaths::ConvertRelativePathToFull(Dir);
		TSet<FString> Keep;
		int32 CellCount = 0;
		if (!ReadCellManifest(CellDir / TEXT("manifest.json"), Keep, CellCount, Error)) return Fail(Error);
		TMap<FString, FString> Slots;
		Slots.Add(TEXT("PARAPET"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Stone"));
		Slots.Add(TEXT("CONCRETE"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Stone"));
		Slots.Add(TEXT("STEEL"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Steel"));
		Slots.Add(TEXT("ROCK"), FString(FurnitureMaterialFolder) + TEXT("M_HTS_Furn_Rock"));
		for (const TPair<FString, FString>& Slot : Slots)
			if (!UEditorAssetLibrary::DoesAssetExist(Slot.Value)) return Fail(FString::Printf(TEXT("missing material %s (Tools/roads/ue_furn_material.py has not been run)"), *Slot.Value));
		if (!RequireStatic<FImportRoadCellsParams>(GRoadImportLibrary, TEXT("ImportRoadCells"), Error) || !RequireStatic<FSpawnRoadCellActorsParams>(GRoadImportLibrary, TEXT("SpawnRoadCellActors"), Error)) return Fail(Error);

		UEditorAssetLibrary::MakeDirectory(AssetFolder);
		FImportRoadCellsParams Import; Import.CellFolder = CellDir; Import.AssetFolder = AssetFolder; Import.SlotMaterials = Slots; Import.bFlipWinding = true;
		if (!CallStatic(GRoadImportLibrary, TEXT("ImportRoadCells"), Import, Error)) return Fail(Error);
		if (Import.Return != CellCount) return Fail(FString::Printf(TEXT("%s: the importer made %d of %d cell meshes (see the log); nothing was removed"), Label, Import.Return, CellCount));
		FSpawnRoadCellActorsParams Spawn; Spawn.CellFolder = CellDir; Spawn.AssetFolder = AssetFolder; Spawn.ActorFolder = ActorFolder;
		if (!CallStatic(GRoadImportLibrary, TEXT("SpawnRoadCellActors"), Spawn, Error)) return Fail(Error);
		if (Spawn.Return != CellCount) return Fail(FString::Printf(TEXT("%s: %d of %d cell actors spawned (see the log); the old cell meshes were not removed"), Label, Spawn.Return, CellCount));

		int32 Stale = 0;                                              // only the cell meshes (SM_RoadCell_*) of cells that are not in this manifest
		for (const FString& Path : UEditorAssetLibrary::ListAssets(AssetFolder, false, false))
		{
			const FString Name = FPaths::GetBaseFilename(Path);
			if (Name.StartsWith(TEXT("SM_RoadCell_")) && !Keep.Contains(Name) && UEditorAssetLibrary::DeleteAsset(Path)) ++Stale;
		}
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
		const FString SaveError = SaveProblem();
		R.Json->SetStringField(TEXT("step"), Label);
		R.Json->SetNumberField(TEXT("stale_cell_assets_removed"), Stale);
		R.Json->SetNumberField(TEXT("cell_meshes"), Import.Return);
		R.Json->SetNumberField(TEXT("cell_actors"), Spawn.Return);
		R.Json->SetNumberField(TEXT("actors_out_of_ray_tracing"), RayTracingOff);
		R.Json->SetNumberField(TEXT("meshes_without_ray_tracing_support"), MeshesOff);
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: %s: %d meshes, %d actors in %s (%.0f s)"), Label, Import.Return, Spawn.Return, *ActorFolder, FPlatformTime::Seconds() - R.T0);
		return R.Done(SaveError);
	}

	/** One file of a forest / rocks bake: the file, the outliner folder of its cell, the culling. */
	struct FBakeJob { FString File; FString Folder; float CullStartM = 0.f; float CullEndM = 0.f; int32 Rows = 0; };

	bool ValidCull(float Start, float End) { return FMath::IsFinite(Start) && FMath::IsFinite(End) && Start >= 0.f && End > Start; }

	/** Everything a bake reads is checked before the first actor is touched: each file is valid and every mesh in it is an imported asset in MeshFolder. */
	bool PrepareBake(const FString& Dir, const FString& MeshFolder, TArray<FBakeJob>& Jobs, FString& Error)
	{
		TSet<FString> KnownMeshes;
		int32 Total = 0;
		for (FBakeJob& Job : Jobs)
		{
			FInstanceFile Instances;
			if (!ReadInstanceFile(Dir / Job.File, Instances, Error)) return false;
			for (const FString& Mesh : Instances.Meshes)
			{
				if (KnownMeshes.Contains(Mesh)) continue;
				if (!UEditorAssetLibrary::DoesAssetExist(MeshFolder / Mesh)) { Error = FString::Printf(TEXT("%s: mesh %s is not imported in %s"), *Job.File, *Mesh, *MeshFolder); return false; }
				KnownMeshes.Add(Mesh);
			}
			Job.Rows = Instances.Rows;
			Total += Instances.Rows;
		}
		if (Total == 0) { Error = FString::Printf(TEXT("all %d files in %s are empty (no instance at all)"), Jobs.Num(), *Dir); return false; }
		return true;
	}

	/** One library call per file. A file that does not spawn completely is noted and the others go on (every call replaces what it spawned before, so a rerun finishes the job). */
	bool RunBake(const FString& Dir, const FString& MeshFolder, float CellM, const TArray<FBakeJob>& Jobs, int32& Instances, int32& Done, TArray<FString>& Failed, FString& Error)
	{
		for (const FBakeJob& Job : Jobs)
		{
			FSpawnInstancedParams P;
			P.JsonFile = Dir / Job.File; P.MeshFolder = MeshFolder; P.Folder = Job.Folder; P.CellSizeM = CellM; P.CullStartM = Job.CullStartM; P.CullEndM = Job.CullEndM;
			if (!CallStatic(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return false;
			Instances += FMath::Max(P.Return, 0);
			if (P.Return == Job.Rows) ++Done;
			else
			{
				Failed.Add(FString::Printf(TEXT("%s (%d of %d)"), *Job.File, P.Return, Job.Rows));
				UE_LOG(LogHtsWorldGen, Warning, TEXT("level tools: bake: %s spawned %d of %d instances"), *Job.File, P.Return, Job.Rows);
			}
		}
		return true;
	}

	FString BakeFailure(const TCHAR* What, int32 Total, const TArray<FString>& Failed)
	{
		if (Failed.IsEmpty()) return FString();
		TArray<FString> First;
		for (int32 I = 0; I < FMath::Min(Failed.Num(), 5); ++I) First.Add(Failed[I]);
		return FString::Printf(TEXT("%d of %d %s files did not spawn completely: %s%s (run the step again after fixing it)"), Failed.Num(), Total, What, *FString::Join(First, TEXT(", ")), Failed.Num() > 5 ? TEXT(", ...") : TEXT(""));
	}

	/** Number of instance components of the folder's actors whose collision is switched off (hundreds of thousands of instances: no physics, the roads keep their own clearance). */
	int32 SwitchCollisionOff(const TCHAR* Folder)
	{
		int32 N = 0;
		for (AActor* Actor : ActorSubsystem()->GetAllLevelActors())
		{
			if (!InFolder(Actor, Folder)) continue;
			TArray<UInstancedStaticMeshComponent*> Components;
			Actor->GetComponents<UInstancedStaticMeshComponent>(Components);
			for (UInstancedStaticMeshComponent* Component : Components) { Component->SetCollisionEnabled(ECollisionEnabled::NoCollision); ++N; }
		}
		return N;
	}

	/** The numbers of a landscape import, read and CHECKED against the height map before anything is removed. */
	struct FLandscapePlan { int32 Size = 0; double Quad = 0.0, Corner = 0.0, ZScale = 0.0, ActorZ = 0.0; };

	bool ReadLandscapePlan(const FString& R16, const FString& MetaJson, FLandscapePlan& Plan, FString& Error)
	{
		if (!FPaths::FileExists(R16)) { Error = FString::Printf(TEXT("height map %s not found"), *R16); return false; }
		TSharedPtr<FJsonObject> Meta;
		if (!ReadJsonFile(MetaJson, Meta, Error)) return false;
		const auto Number = [&](const TCHAR* Key, double& Out)
		{
			if (NumberField(Meta, Key, Out)) return true;
			Error = FString::Printf(TEXT("%s: \"%s\" is missing or not a number"), *MetaJson, Key);
			return false;
		};
		double Size = 0.0;
		if (!Number(TEXT("size"), Size) || !Number(TEXT("quad_m"), Plan.Quad) || !Number(TEXT("corner_m"), Plan.Corner) || !Number(TEXT("zscale"), Plan.ZScale) || !Number(TEXT("actor_z_m"), Plan.ActorZ)) return false;
		constexpr double QuadsPerComponent = 127.0 * 2.0;              // the import below uses 127 quads per section and 2 sections per component
		if (Size < QuadsPerComponent + 1.0 || Size > 2.0e9 || Size != FMath::FloorToDouble(Size) || FMath::Fmod(Size - 1.0, QuadsPerComponent) != 0.0)
		{
			Error = FString::Printf(TEXT("%s: size %.0f is not a number of 254-quad components plus 1 (255, 509, ...)"), *MetaJson, Size);
			return false;
		}
		if (Plan.Quad <= 0.0) { Error = FString::Printf(TEXT("%s: \"quad_m\" must be above 0"), *MetaJson); return false; }
		if (Plan.ZScale <= 0.0) { Error = FString::Printf(TEXT("%s: \"zscale\" must be above 0"), *MetaJson); return false; }
		Plan.Size = static_cast<int32>(Size);
		const int64 Expected = static_cast<int64>(Plan.Size) * Plan.Size * 2;
		const int64 Actual = IFileManager::Get().FileSize(*R16);
		if (Actual != Expected) { Error = FString::Printf(TEXT("height map %s has %lld bytes, %lld bytes are needed for size %d (uint16 x size x size)"), *R16, Actual, Expected, Plan.Size); return false; }
		return true;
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
		int32 Alive = 0;
		for (TPair<FString, TArray<AActor*>>& S : Selected)
		{
			Alive += DestroyInChunks(S.Value);
			UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: clean folders: removed %d actors of %s (%.0f s)"), S.Value.Num(), *S.Key, FPlatformTime::Seconds() - R.T0);
		}
		const FString SaveError = SaveProblem();
		R.Json->SetNumberField(TEXT("descs_loaded"), Descs);
		R.Json->SetNumberField(TEXT("actors_before"), All.Num());
		R.Json->SetObjectField(TEXT("removed"), Removed);
		R.Json->SetNumberField(TEXT("actors_after"), ActorSubsystem()->GetAllLevelActors().Num());
		if (Alive > 0) return R.Done(FString::Printf(TEXT("%d actors could not be destroyed"), Alive));
		return R.Done(SaveError);
	}
}

FString UHtsLevelTools::CleanEnvActors()
{
	return CleanFoldersImpl({ TEXT("Villages"), TEXT("VillageWalls"), TEXT("Forest"), TEXT("Rocks"), TEXT("Roads_Furniture"), TEXT("Roads_Generated") });
}

FString UHtsLevelTools::CleanFolders(const FString& FoldersCsv)
{
	const TArray<FString> Folders = ParseFolders(FoldersCsv);
	if (Folders.IsEmpty()) return Fail(TEXT("no folder named (e.g. \"Villages,Forest\")"));
	return CleanFoldersImpl(Folders);
}

FString UHtsLevelTools::ImportSigns(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString File = Root() / TEXT("Data/Regions") / Region / TEXT("signs_instances.json");
	FInstanceFile Signs;
	if (!ReadInstanceFile(File, Signs, Error)) return Fail(Error);
	if (Signs.Rows == 0) return Fail(FString::Printf(TEXT("%s has no instances (refusing to empty the signs and spawn nothing)"), *File));
	const FString Missing = MissingMeshes(Signs.Meshes, SignKitFolder);
	if (!Missing.IsEmpty()) return Fail(FString::Printf(TEXT("sign meshes not imported in %s: %s (the kit import, Tools/roads/ue_sign_kit_import.py with import_meshes, is not ported)"), *SignKitFolder, *Missing));
	if (!RequireStatic<FSpawnInstancedParams>(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), Error)) return Fail(Error);
	FSpawnInstancedParams P;
	P.JsonFile = File; P.MeshFolder = SignKitFolder; P.Folder = TEXT("Roads/Signs"); P.CellSizeM = 1000.f; P.CullStartM = 500.f; P.CullEndM = 900.f;
	if (!CallStatic(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
	if (P.Return < 0) return Fail(FString::Printf(TEXT("the sign import failed for %s (see the log)"), *File));
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("instances_in_file"), Signs.Rows);
	R.Json->SetNumberField(TEXT("instances_spawned"), P.Return);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportSigns: %d of %d sign instances (%.0f s)"), P.Return, Signs.Rows, FPlatformTime::Seconds() - R.T0);
	if (P.Return != Signs.Rows) return R.Done(FString::Printf(TEXT("%d of %d sign instances spawned (see the log)"), P.Return, Signs.Rows));
	return R.Done(SaveError);
}

FString UHtsLevelTools::ImportGantries(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString KitDst = SignKitFolder, GantryDst = TEXT("/Game/HimalayanTruckSim/Roads/Signs/GantryKit");
	TSet<FString> GantryMeshes, KitMeshes;
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/GantryKit/*.fbx")), true, false);
	for (const FString& F : Files) GantryMeshes.Add(FPaths::GetBaseFilename(F));
	Files.Reset();
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/SignKit/*.fbx")), true, false);
	for (const FString& F : Files) KitMeshes.Add(FPaths::GetBaseFilename(F));
	FInstanceFile Gantries;
	if (!ReadInstanceFile(Root() / TEXT("Data/Regions") / Region / TEXT("gantry_instances.json"), Gantries, Error)) return Fail(Error + TEXT(" (Tools/roads/gen_gantries.py)"));
	if (Gantries.Rows == 0) return Fail(TEXT("gantry_instances.json has no instances (refusing to empty the gantries and spawn nothing)"));
	struct FGroup { FString Key; FString Folder; FString MeshFolder; float CullStart; float CullEnd; TSharedRef<FJsonObject> Meshes = MakeShared<FJsonObject>(); int32 Rows = 0; };
	TArray<FGroup> Groups;
	Groups.Add({ TEXT("structure"), TEXT("Roads/Gantries/Structure"), GantryDst, 1500.f, 2000.f });
	Groups.Add({ TEXT("plates"), TEXT("Roads/Gantries/Plates"), KitDst, 1500.f, 2000.f });
	Groups.Add({ TEXT("lettering_kit"), TEXT("Roads/Gantries/Lettering_Kit"), KitDst, 600.f, 900.f });
	Groups.Add({ TEXT("lettering_gantry"), TEXT("Roads/Gantries/Lettering_Gantry"), GantryDst, 600.f, 900.f });
	TArray<FString> Missing;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Mesh : Gantries.Json->Values)
	{
		if (Mesh.Value->AsArray().IsEmpty()) continue;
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
	if (!RequireStatic<FSpawnInstancedParams>(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), Error)) return Fail(Error);
	const FString Tmp = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsGantry");
	IFileManager::Get().MakeDirectory(*Tmp, true);
	int32 Spawned = 0, Wanted = 0;
	TSharedRef<FJsonObject> PerGroup = MakeShared<FJsonObject>();
	for (const FGroup& G : Groups)
	{
		if (G.Rows == 0) continue;
		const FString File = Tmp / FString::Printf(TEXT("%s_gantry_%s.json"), *Region, *G.Key);
		if (!FFileHelper::SaveStringToFile(FReport::Write(G.Meshes), *File)) return Fail(FString::Printf(TEXT("cannot write %s"), *File));
		FSpawnInstancedParams P;
		P.JsonFile = File; P.MeshFolder = G.MeshFolder; P.Folder = G.Folder; P.CellSizeM = 1000.f; P.CullStartM = G.CullStart; P.CullEndM = G.CullEnd;
		if (!CallStatic(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
		TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("in_file"), G.Rows); Entry->SetNumberField(TEXT("spawned"), P.Return);
		PerGroup->SetObjectField(G.Key, Entry);
		Spawned += FMath::Max(P.Return, 0); Wanted += G.Rows;
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportGantries: %s: %d of %d (%.0f s)"), *G.Key, P.Return, G.Rows, FPlatformTime::Seconds() - R.T0);
	}
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetObjectField(TEXT("groups"), PerGroup);
	R.Json->SetNumberField(TEXT("instances_in_file"), Wanted);
	R.Json->SetNumberField(TEXT("instances_spawned"), Spawned);
	if (Spawned != Wanted) return R.Done(FString::Printf(TEXT("%d of %d gantry instances spawned (see the log)"), Spawned, Wanted));
	return R.Done(SaveError);
}

FString UHtsLevelTools::ImportInfra(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString TollDst = TEXT("/Game/HimalayanTruckSim/Roads/Toll"), StationDst = TEXT("/Game/HimalayanTruckSim/Landmarks/Station");
	TSet<FString> TollMeshes, StationMeshes, GlyphMeshes;
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/TollKit/*.fbx")), true, false);
	for (const FString& F : Files) TollMeshes.Add(FPaths::GetBaseFilename(F));
	Files.Reset();
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/StationKit/*.fbx")), true, false);
	for (const FString& F : Files) StationMeshes.Add(FPaths::GetBaseFilename(F));
	Files.Reset();
	IFileManager::Get().FindFiles(Files, *(Root() / TEXT("Data/Furniture/SignKit/*.fbx")), true, false);
	for (const FString& F : Files) GlyphMeshes.Add(FPaths::GetBaseFilename(F));
	FInstanceFile Infra;
	if (!ReadInstanceFile(Root() / TEXT("Data/Regions") / Region / TEXT("infra_instances.json"), Infra, Error)) return Fail(Error + TEXT(" (-Task=Infra)"));
	if (Infra.Rows == 0) return Fail(TEXT("infra_instances.json has no instances (refusing to empty the plazas and stations and spawn nothing)"));
	struct FGroup { FString Key; FString Folder; FString MeshFolder; float CullStart; float CullEnd; TSharedRef<FJsonObject> Meshes = MakeShared<FJsonObject>(); int32 Rows = 0; };
	TArray<FGroup> Groups;
	Groups.Add({ TEXT("toll"), TEXT("Infra/Toll"), TollDst, 1200.f, 1800.f });
	Groups.Add({ TEXT("station"), TEXT("Infra/Station"), StationDst, 1500.f, 2200.f });
	Groups.Add({ TEXT("lettering"), TEXT("Infra/Lettering"), SignKitFolder, 400.f, 700.f });
	TArray<FString> Missing;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Mesh : Infra.Json->Values)
	{
		if (Mesh.Value->AsArray().IsEmpty()) continue;
		int32 Group;
		if (Mesh.Key.StartsWith(TEXT("SM_HTS_Toll_"))) { if (!TollMeshes.Contains(Mesh.Key)) return Fail(FString::Printf(TEXT("no toll kit FBX for mesh %s"), *Mesh.Key)); Group = 0; }
		else if (Mesh.Key.StartsWith(TEXT("SM_HTS_Stn_"))) { if (!StationMeshes.Contains(Mesh.Key)) return Fail(FString::Printf(TEXT("no station kit FBX for mesh %s"), *Mesh.Key)); Group = 1; }
		else { if (!GlyphMeshes.Contains(Mesh.Key)) return Fail(FString::Printf(TEXT("no FBX for mesh %s"), *Mesh.Key)); Group = 2; }
		if (!UEditorAssetLibrary::DoesAssetExist(Groups[Group].MeshFolder / Mesh.Key)) Missing.Add(Mesh.Key);
		Groups[Group].Meshes->SetField(Mesh.Key, Mesh.Value);
		Groups[Group].Rows += Mesh.Value->AsArray().Num();
	}
	if (!Missing.IsEmpty()) return Fail(FString::Printf(TEXT("%d meshes are not imported as assets (run the kit import: Docs/TOLL_AND_STATION.md): %s"), Missing.Num(), *FString::Join(Missing, TEXT(", "))));
	if (!RequireStatic<FSpawnInstancedParams>(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), Error)) return Fail(Error);
	const FString Tmp = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsInfra");
	IFileManager::Get().MakeDirectory(*Tmp, true);
	int32 Spawned = 0, Wanted = 0;
	TSharedRef<FJsonObject> PerGroup = MakeShared<FJsonObject>();
	for (const FGroup& G : Groups)
	{
		if (G.Rows == 0) continue;
		const FString File = Tmp / FString::Printf(TEXT("%s_infra_%s.json"), *Region, *G.Key);
		if (!FFileHelper::SaveStringToFile(FReport::Write(G.Meshes), *File)) return Fail(FString::Printf(TEXT("cannot write %s"), *File));
		FSpawnInstancedParams P;
		P.JsonFile = File; P.MeshFolder = G.MeshFolder; P.Folder = G.Folder; P.CellSizeM = 1000.f; P.CullStartM = G.CullStart; P.CullEndM = G.CullEnd;
		if (!CallStatic(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), P, Error)) return Fail(Error);
		TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("in_file"), G.Rows); Entry->SetNumberField(TEXT("spawned"), P.Return);
		PerGroup->SetObjectField(G.Key, Entry);
		Spawned += FMath::Max(P.Return, 0); Wanted += G.Rows;
		UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportInfra: %s: %d of %d (%.0f s)"), *G.Key, P.Return, G.Rows, FPlatformTime::Seconds() - R.T0);
	}
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetObjectField(TEXT("groups"), PerGroup);
	R.Json->SetNumberField(TEXT("instances_in_file"), Wanted);
	R.Json->SetNumberField(TEXT("instances_spawned"), Spawned);
	if (Spawned != Wanted) return R.Done(FString::Printf(TEXT("%d of %d infrastructure instances spawned (see the log)"), Spawned, Wanted));
	return R.Done(SaveError);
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
	if (Meshes <= 0) return Fail(FString::Printf(TEXT("import cells: no cell mesh was imported from %s (empty manifest?)"), *CellDir));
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
	FLandscapePlan Plan;
	if (!ReadLandscapePlan(R16, MetaJson, Plan, Error)) return Fail(Error);
	if (!RequireStatic<FCreateLandscapeParams>(GMapBuildLibrary, TEXT("CreateLandscapeFromRaw"), Error)) return Fail(Error);
	const FNoLayerDialog NoDialog;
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
	const int32 Alive = DestroyInChunks(Old);
	if (Alive > 0) return Fail(FString::Printf(TEXT("%d old landscape actors could not be removed; the open map is changed in memory: do not save it, reopen it"), Alive));
	FCreateLandscapeParams P;
	P.RawFile = R16; P.Size = Plan.Size; P.QuadsPerSection = 127; P.SectionsPerComponent = 2;
	P.Scale = FVector(Plan.Quad * 100.0, Plan.Quad * 100.0, Plan.ZScale);
	P.CornerLocation = FVector(Plan.Corner * 100.0, Plan.Corner * 100.0, Plan.ActorZ * 100.0);
	P.GridSizeComponents = 2; P.Material = Material;
	if (!CallStatic(GMapBuildLibrary, TEXT("CreateLandscapeFromRaw"), P, Error)) return Fail(Error);
	if (P.Return.StartsWith(TEXT("ERROR"))) return Fail(P.Return + TEXT(" (the old landscape is already removed in the open map: do not save it, reopen it)"));
	const int32 Brushes = RemoveOrphanBrushes();                 // the old landscape's brush manager (the water step makes one for the new landscape)
	const FString SaveError = SaveProblem();
	R.Json->SetNumberField(TEXT("descs_loaded"), Descs);
	R.Json->SetNumberField(TEXT("landscape_actors_removed"), Old.Num());
	R.Json->SetNumberField(TEXT("orphan_brushes_removed"), Brushes);
	if (Brushes < 0) return R.Done(TEXT("a brush manager of a removed landscape could not be removed"));
	R.Json->SetStringField(TEXT("landscape"), P.Return);
	R.Json->SetStringField(TEXT("r16"), R16);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ReplaceLandscape: %s from %s (%.0f s)"), *P.Return, *R16, FPlatformTime::Seconds() - R.T0);
	return R.Done(SaveError);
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
	FString Error, Region;
	UWorld* World = KumaonWorld(true, Error);
	if (!World) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString Gen = Root() / TEXT("Data/Generated") / Region;
	return BuildWaterBodiesFiles(World, Gen / TEXT("kumaon_rivers.json"), Gen / TEXT("kumaon_lakes.json"), 16256.0, Region);    // landscape 16.256 km, centred on the origin (mapspec.LS_CORNER = -8128 m)
}

FString UHtsLevelTools::BuildWaterBodiesFiles(UWorld* World, const FString& RiversFile, const FString& LakesFile, double ExtentM, const FString& Label)
{
	FReport R;
	FString Error;
	if (!World) return Fail(TEXT("no world"));
	if (!(ExtentM > 0.0)) return Fail(TEXT("the zone extent must be positive"));

	// everything is checked before the zone is touched and the old bodies are removed
	TSharedPtr<FJsonObject> RiverJson, LakeJson;
	const TArray<TSharedPtr<FJsonValue>>* RiverList = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* LakeList = nullptr;
	if (!ReadJsonFile(RiversFile, RiverJson, Error) || !ReadJsonFile(LakesFile, LakeJson, Error)) return Fail(Error);
	if (!RiverJson->TryGetArrayField(TEXT("rivers"), RiverList) || RiverList->IsEmpty()) return Fail(FString::Printf(TEXT("%s has no \"rivers\""), *RiversFile));
	if (!LakeJson->TryGetArrayField(TEXT("lakes"), LakeList)) return Fail(FString::Printf(TEXT("%s has no \"lakes\" list"), *LakesFile));
	if (!RequireStatic<FRiversParams>(GMapBuildLibrary, TEXT("SpawnRiversFromJson"), Error) || !RequireStatic<FLakesParams>(GMapBuildLibrary, TEXT("SpawnLakesFromJson"), Error)) return Fail(Error);
	// the Water plugin's materials and the zone binding: without them the bodies draw grey slabs and nothing renders (Docs/HTS_WORLDGEN_PLUGIN.md I30)
	const FString W = TEXT("/Water/Materials/WaterSurface/");
	const auto Load = [](const FString& Path) { return Cast<UMaterialInterface>(UEditorAssetLibrary::LoadAsset(Path)); };
	UMaterialInterface* Lake = Load(W + TEXT("Water_Material_Lake"));
	UMaterialInterface* LakeLod = Load(W + TEXT("LODs/Water_Material_Lake_LOD"));
	UMaterialInterface* UnderWater = Load(TEXT("/Water/Materials/PostProcessing/M_UnderWater_PostProcess_Volume"));
	UMaterialInterface* ToLake = Load(W + TEXT("Transitions/Water_Material_River_To_Lake_Transition")); UMaterialInterface* ToOcean = Load(W + TEXT("Transitions/Water_Material_River_To_Ocean_Transition"));
	// the rivers wear our own instances of the plugin's river material: its colour is a turquoise sea, the Kosi is dark grey-green (24 Dec 2026)
	const FString Own = TEXT("/Game/HimalayanTruckSim/Materials/Water/MI_HTS_River");
	const auto LoadOwn = [&Load](const FString& Path) { return UEditorAssetLibrary::DoesAssetExist(Path) ? Load(Path) : nullptr; };   // LoadAsset logs an error of its own for a missing asset
	UMaterialInterface* River = LoadOwn(Own); UMaterialInterface* RiverLod = LoadOwn(Own + TEXT("_LOD"));
	if (!River || !RiverLod) return Fail(FString::Printf(TEXT("%s or %s_LOD is missing"), *Own, *Own));
	UMaterialInterface* Info = GetDefault<UWaterRuntimeSettings>()->GetDefaultWaterInfoMaterial();   // writes a body's flow and height into the zone's map
	if (!Info || !Lake || !LakeLod || !UnderWater || !ToLake || !ToOcean) return Fail(TEXT("a Water plugin material is missing (is the Water plugin content available?)"));

	const FNoLayerDialog NoDialog;
	const int32 Descs = LoadAllActors(Error);
	if (Descs < 0) return Fail(Error);
	UEditorActorSubsystem* Subsystem = ActorSubsystem();
	AWaterZone* Zone = nullptr;
	for (AActor* Actor : Subsystem->GetAllLevelActors()) if (AWaterZone* Found = Cast<AWaterZone>(Actor)) { Zone = Found; break; }
	if (!Zone) Zone = World->SpawnActor<AWaterZone>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!Zone) return Fail(TEXT("cannot spawn the WaterZone"));
	const double ExtentCm = ExtentM * 100.0;
	Zone->SetZoneExtent(FVector2D(ExtentCm + 20000.0, ExtentCm + 20000.0));
	const bool bLocal = true;
	// The water is drawn in a 2 km window round the camera: 5-24 m rivers keep their shape, and little of it lies past the ground, which is loaded 512 m round the truck in blocks of 2 km (a river past it
	// hangs in the air; counted on 3,000 road points, 24 Dec 2026: seen from 8 % of them, 29 % with 4 km). r.Water.WaterMesh.LocalTessellation.UpdateMargin (DefaultEngine.ini) moves the window on in time
	const FVector Tessellation(200000.0, 200000.0, 200000.0);
	SetPropertyByName(Zone, TEXT("bEnableLocalOnlyTessellation"), &bLocal);
	SetPropertyByName(Zone, TEXT("LocalTessellationExtent"), &Tessellation);
	// 2 km / 2048 = 1 m per texel; the default 512 (4 m) loses the narrow courses
	const FIntPoint InfoTexels(2048, 2048);
	SetPropertyByName(Zone, TEXT("RenderTargetResolution"), &InfoTexels);
	// The engine sinks water that lies under the ground of its info texture. It draws that ground once, often before the fine terrain has streamed in, and coarse ground covers a narrow bed: patches
	// or no river, different on every run (found 23 Dec 2026). Our beds are carved, so the ground is not needed there.
	const bool bGroundInInfo = false;
	SetPropertyByName(Zone, TEXT("bAutoIncludeLandscapesAsTerrain"), &bGroundInInfo);
	Zone->SetActorLabel(TEXT("WaterZone_Map"));
	Zone->SetFolderPath(TEXT("Water"));
	Zone->SetIsSpatiallyLoaded(false);                          // the zone must be loaded everywhere; the rivers stream with their cells
	TArray<AActor*> Old;
	for (AActor* Actor : Subsystem->GetAllLevelActors())
	{
		const FString Class = Actor->GetClass()->GetName();
		if (Class == TEXT("WaterBodyRiver") || Class == TEXT("WaterBodyLake")) Old.Add(Actor);
	}
	const int32 Alive = DestroyInChunks(Old);
	if (Alive > 0) return Fail(FString::Printf(TEXT("%d old water bodies could not be removed; the open map is changed in memory"), Alive));
	const int32 Brushes = RemoveOrphanBrushes();
	if (Brushes < 0) return Fail(TEXT("a brush manager without a landscape could not be removed; the open map is changed in memory"));
	FRiversParams Rivers; Rivers.JsonFile = RiversFile; Rivers.DepthM = 1.2f; Rivers.VelocityMps = 1.5f; Rivers.Folder = TEXT("Water/Rivers");
	if (!CallStatic(GMapBuildLibrary, TEXT("SpawnRiversFromJson"), Rivers, Error)) return Fail(Error);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BuildWaterBodies: %d rivers (%.0f s)"), Rivers.Return, FPlatformTime::Seconds() - R.T0);
	FLakesParams Lakes; Lakes.JsonFile = LakesFile; Lakes.Folder = TEXT("Water/Lakes");
	if (!CallStatic(GMapBuildLibrary, TEXT("SpawnLakesFromJson"), Lakes, Error)) return Fail(Error);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BuildWaterBodies: %d lakes (%.0f s)"), Lakes.Return, FPlatformTime::Seconds() - R.T0);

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
		// what the editor's own actor factory sets on a body drawn by hand (UWaterBodyActorFactory::PostSpawnActor). Without the info material the zone's flow map stays 0, which reads as 1024 cm/s on both
		// axes: every river ran north-west at 14 m/s (found 24 Dec 2026). The factory's far mesh stays off: past the zone's window the coarse far hills lie lower than the bed, and the river hung in the air
		Component->SetWaterInfoMaterial(Info);
		Component->SetWaterZoneOverride(Zone);
		// the info mesh the zone draws is built only for a body that already has a water material (ShouldGenerateWaterMeshTile); the spawner built these bodies without one, so rebuild now or the saved river has no mesh and nothing renders (found 23 Dec 2026)
		Component->UpdateWaterBodyRenderData();   // UpdateAll does not build the info / static meshes: only this (what the editor's OnWaterBodyChanged calls) does
	}
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Label);
	R.Json->SetNumberField(TEXT("old_bodies_removed"), Old.Num());
	R.Json->SetNumberField(TEXT("orphan_brushes_removed"), Brushes);
	R.Json->SetNumberField(TEXT("rivers_spawned"), Rivers.Return);
	R.Json->SetNumberField(TEXT("lakes_spawned"), Lakes.Return);
	R.Json->SetNumberField(TEXT("rivers_with_materials"), RiverBodies);
	R.Json->SetNumberField(TEXT("lakes_with_materials"), LakeBodies);
	if (Rivers.Return != RiverList->Num()) return R.Done(FString::Printf(TEXT("%d of %d rivers spawned (see the log)"), Rivers.Return, RiverList->Num()));
	if (Lakes.Return != LakeList->Num()) return R.Done(FString::Printf(TEXT("%d of %d lakes spawned (see the log)"), Lakes.Return, LakeList->Num()));
	return R.Done(SaveError);
}

FString UHtsLevelTools::ImportVillages(const FString& RegionArg, float CellM)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	if (!FMath::IsFinite(CellM)) return Fail(TEXT("CellM is not a number"));
	if (!UEditorAssetLibrary::DoesAssetExist(TEXT("/Game/HimalayanTruckSim/Indian/Village/M_HTS_Village"))) return Fail(TEXT("M_HTS_Village is missing: Tools/kumaon/ue_village_material.py has not been run"));
	const FString Reg = Root() / TEXT("Data/Regions") / Region;
	FInstanceFile Villages;
	if (!ReadInstanceFile(Reg / TEXT("villages_instances.json"), Villages, Error)) return Fail(Error);
	if (Villages.Rows == 0) return Fail(TEXT("villages_instances.json has no instances (refusing to empty the villages and spawn nothing)"));
	const int32 Total = UHtsBuildingLibrary::ImportBuildings(Reg / TEXT("villages_instances.json"), Reg / TEXT("building_kits.json"), TEXT("Villages"), CellM > 0.f ? CellM : 500.f);
	if (Total < 0) return Fail(TEXT("the buildings import failed (see the log)"));
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("instances_in_file"), Villages.Rows);
	R.Json->SetNumberField(TEXT("building_instances"), Total);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportVillages: %d building instances (%.0f s)"), Total, FPlatformTime::Seconds() - R.T0);
	if (Total == 0) return R.Done(FString::Printf(TEXT("no building was spawned from %d instances (are the building kits imported? see the log)"), Villages.Rows));
	return R.Done(SaveError);
}

FString UHtsLevelTools::BakeForest(const FString& RegionArg, float CellM, float CullStartM, float CullEndM)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	if (!FMath::IsFinite(CellM)) return Fail(TEXT("CellM is not a number"));
	if (!ValidCull(CullStartM, CullEndM)) return Fail(FString::Printf(TEXT("cull distances %g to %g: need 0 <= start < end"), CullStartM, CullEndM));
	const FString Dir = Root() / TEXT("Data/Generated") / Region / TEXT("forest");
	const FString MeshFolder = TEXT("/Game/HimalayanTruckSim/Vegetation/Trees");
	TArray<FBakeJob> Jobs;
	for (const FString& File : CellFiles(Dir, TEXT("forest_*_*.json")))
	{
		int32 I, J;
		CellOfFile(File, I, J);
		Jobs.Add({ File, FString::Printf(TEXT("Forest/b_%02d_%02d"), I, J), CullStartM, CullEndM });
	}
	if (Jobs.IsEmpty()) return Fail(FString::Printf(TEXT("no forest_<i>_<j>.json in %s (the forest bake of the data step has not run?)"), *Dir));
	if (!PrepareBake(Dir, MeshFolder, Jobs, Error) || !RequireStatic<FSpawnInstancedParams>(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), Error)) return Fail(Error);

	UEditorActorSubsystem* Subsystem = ActorSubsystem();         // all checked: the PCG test volumes go, then the cells are spawned
	int32 Volumes = 0;
	for (AActor* Actor : Subsystem->GetAllLevelActors())
		if (Actor->GetClass()->GetName() == TEXT("PCGVolume") && Actor->GetActorLabel().StartsWith(TEXT("PCG_Forest"))) { Subsystem->DestroyActor(Actor); ++Volumes; }
	int32 Trees = 0, Done = 0;
	TArray<FString> Failed;
	if (!RunBake(Dir, MeshFolder, CellM > 0.f ? CellM : 500.f, Jobs, Trees, Done, Failed, Error)) return Fail(Error);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BakeForest: %d trees from %d files (%.0f s)"), Trees, Done, FPlatformTime::Seconds() - R.T0);
	const int32 NoCollision = SwitchCollisionOff(TEXT("Forest"));
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("pcg_volumes_removed"), Volumes);
	R.Json->SetNumberField(TEXT("files"), Done);
	R.Json->SetNumberField(TEXT("files_failed"), Failed.Num());
	R.Json->SetNumberField(TEXT("trees"), Trees);
	R.Json->SetNumberField(TEXT("components_collision_off"), NoCollision);
	const FString BakeError = BakeFailure(TEXT("forest"), Jobs.Num(), Failed);
	return R.Done(BakeError.IsEmpty() ? SaveError : BakeError);
}

FString UHtsLevelTools::BakeRocks(const FString& RegionArg, float CellM, float BigStartM, float BigEndM, float SmallStartM, float SmallEndM)
{
	FReport R;
	FString Error, Region;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	if (!FMath::IsFinite(CellM)) return Fail(TEXT("CellM is not a number"));
	if (!ValidCull(BigStartM, BigEndM) || !ValidCull(SmallStartM, SmallEndM)) return Fail(FString::Printf(TEXT("cull distances big %g to %g, small %g to %g: need 0 <= start < end"), BigStartM, BigEndM, SmallStartM, SmallEndM));
	const FString Dir = Root() / TEXT("Data/Generated") / Region / TEXT("rocks");
	const FString MeshFolder = TEXT("/Game/HimalayanTruckSim/Vegetation/Rocks");
	TArray<FBakeJob> Jobs;
	for (const TCHAR* Kind : { TEXT("big"), TEXT("small") })
	{
		const bool bBig = FString(Kind) == TEXT("big");
		for (const FString& File : CellFiles(Dir, FString::Printf(TEXT("rocks_%s_*_*.json"), Kind)))
		{
			int32 I, J;
			CellOfFile(File, I, J);
			Jobs.Add({ File, FString::Printf(TEXT("Rocks/%s/b_%02d_%02d"), Kind, I, J), bBig ? BigStartM : SmallStartM, bBig ? BigEndM : SmallEndM });
		}
	}
	if (Jobs.IsEmpty()) return Fail(FString::Printf(TEXT("no rocks_<big|small>_<i>_<j>.json in %s (the rocks bake of the data step has not run?)"), *Dir));
	if (!PrepareBake(Dir, MeshFolder, Jobs, Error) || !RequireStatic<FSpawnInstancedParams>(GMapBuildLibrary, TEXT("SpawnInstancedPerCell"), Error)) return Fail(Error);

	int32 Instances = 0, Done = 0;
	TArray<FString> Failed;
	if (!RunBake(Dir, MeshFolder, CellM > 0.f ? CellM : 500.f, Jobs, Instances, Done, Failed, Error)) return Fail(Error);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: BakeRocks: %d instances from %d files (%.0f s)"), Instances, Done, FPlatformTime::Seconds() - R.T0);
	const int32 NoCollision = SwitchCollisionOff(TEXT("Rocks"));
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("files"), Done);
	R.Json->SetNumberField(TEXT("files_failed"), Failed.Num());
	R.Json->SetNumberField(TEXT("instances"), Instances);
	R.Json->SetNumberField(TEXT("components_collision_off"), NoCollision);
	const FString BakeError = BakeFailure(TEXT("rocks"), Jobs.Num(), Failed);
	return R.Done(BakeError.IsEmpty() ? SaveError : BakeError);
}

FString UHtsLevelTools::PlaceLandmarks(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	UWorld* World = KumaonWorld(false, Error);
	if (!World) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString LandmarkFolder = TEXT("/Game/HimalayanTruckSim/Landmarks");
	TArray<FPlacement> Placements;
	if (!ReadPlacements(Root() / TEXT("Data/Generated") / Region / TEXT("landmark_placements.json"), Placements, Error)) return Fail(Error);
	TArray<UStaticMesh*> Meshes;
	TSet<FString> Missing;
	for (const FPlacement& P : Placements)
	{
		UStaticMesh* Mesh = UEditorAssetLibrary::DoesAssetExist(LandmarkFolder / P.Model / P.Model) ? Cast<UStaticMesh>(UEditorAssetLibrary::LoadAsset(LandmarkFolder / P.Model / P.Model)) : nullptr;
		if (!Mesh) Missing.Add(P.Model);
		Meshes.Add(Mesh);
	}
	if (!Missing.IsEmpty()) return Fail(FString::Printf(TEXT("landmark models not in the project as static meshes (%s/<model>/<model>): %s"), *LandmarkFolder, *FString::Join(Missing.Array(), TEXT(", "))));

	// the temples of an earlier run that lie outside the loaded window are not in the level until they are loaded: load the actors labelled "LM " first (no duplicates)
	TArray<FActorDesc> Descs;
	if (!GetActorDescs(Descs, Error)) return Fail(Error);
	TArray<FGuid> Labelled;
	for (const FActorDesc& D : Descs) if (D.Label.ToString().StartsWith(TEXT("LM "))) Labelled.Add(D.Guid);
	if (!LoadActors(Labelled, Error)) return Fail(Error);
	UEditorActorSubsystem* Subsystem = ActorSubsystem();
	TArray<AActor*> Old;
	for (AActor* Actor : Subsystem->GetAllLevelActors()) if (InFolder(Actor, TEXT("Landmarks"))) Old.Add(Actor);
	const int32 OldRemoved = Old.Num();
	const int32 Alive = DestroyInChunks(Old);
	if (Alive > 0) return Fail(FString::Printf(TEXT("%d old landmark actors could not be removed; the open map is changed in memory"), Alive));
	constexpr double SinkM = 0.45;                                  // the terrace is the road height minus 0.45 m
	int32 Placed = 0;
	for (int32 I = 0; I < Placements.Num(); ++I)
	{
		const FPlacement& P = Placements[I];
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FRotator(0.0, P.Yaw, 0.0), FVector(P.X * 100.0, P.Y * 100.0, (P.Z - SinkM) * 100.0)));
		if (!Actor) continue;
		Actor->GetStaticMeshComponent()->SetStaticMesh(Meshes[I]);
		Actor->SetActorLabel(FString::Printf(TEXT("LM %s"), *P.Name));
		Actor->SetFolderPath(TEXT("Landmarks"));
		++Placed;
	}
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("old_removed"), OldRemoved);
	R.Json->SetNumberField(TEXT("placed"), Placed);
	R.Json->SetNumberField(TEXT("in_file"), Placements.Num());
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: PlaceLandmarks: %d of %d landmarks placed, %d old actors removed (%.0f s)"), Placed, Placements.Num(), OldRemoved, FPlatformTime::Seconds() - R.T0);
	if (Placed != Placements.Num()) return R.Done(FString::Printf(TEXT("%d of %d landmarks placed (see the log)"), Placed, Placements.Num()));
	return R.Done(SaveError);
}

FString UHtsLevelTools::ShowRegion(float Cx, float Cy, float R)
{
	FReport Report;
	FString Error;
	if (!KumaonWorld(false, Error)) return Fail(Error);
	if (!FMath::IsFinite(Cx) || !FMath::IsFinite(Cy) || !FMath::IsFinite(R) || R <= 0.f) return Fail(FString::Printf(TEXT("ShowRegion(%g, %g, %g): the centre must be numbers and the radius above 0 (a radius of 0 would unload everything)"), Cx, Cy, R));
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

namespace
{
	// tests of CreateVehicleAssets (Hts.LevelTools.VehicleAssets): other classes / folders / catalogue file, and a save that fails at the n-th asset
	UClass* GVehicleSpecClass = nullptr; UClass* GVehicleDefClass = nullptr; UClass* GVehicleCatalogueClass = nullptr;
	FString GVehicleBase; FString GVehicleCatalogueFile; int32 GVehicleSaveFailAt = -1;
}

FString UHtsLevelTools::CreateVehicleAssets(bool Force, bool DryRun)
{
	FReport R;
	FHtsVehicleAssetClasses Classes;
	const auto Find = [](UClass* Override, const TCHAR* Name) -> UClass* { return Override ? Override : FindObject<UClass>(nullptr, Name); };
	Classes.Spec = Find(GVehicleSpecClass, TEXT("/Script/HimalayanTruckSim.HtsVehicleSpec"));
	Classes.Def = Find(GVehicleDefClass, TEXT("/Script/HimalayanTruckSim.HtsVehicleDef"));
	Classes.Catalogue = Find(GVehicleCatalogueClass, TEXT("/Script/HimalayanTruckSim.HtsVehicleCatalogue"));
	const FString File = GVehicleCatalogueFile.IsEmpty() ? Root() / TEXT("Data/Vehicles/catalogue.json") : GVehicleCatalogueFile;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) return Fail(FString::Printf(TEXT("cannot read %s (Tests/VehicleCore/run_vehicle_data.bat catalogue writes it)"), *File));

	int32 Saves = 0;
	FHtsVehicleAssetEnv Env;
	Env.Exists = [](const FString& Path) { return UEditorAssetLibrary::DoesAssetExist(Path); };
	Env.Load = [](const FString& Path) -> UObject* { return UEditorAssetLibrary::LoadAsset(Path); };
	Env.Create = [](const FString& Path, UClass* Class) -> UObject*
	{
		UPackage* Package = CreatePackage(*Path);
		UObject* Asset = Package ? NewObject<UObject>(Package, Class, *FPackageName::GetShortName(Path), RF_Public | RF_Standalone | RF_Transactional) : nullptr;
		if (Asset) { FAssetRegistryModule::AssetCreated(Asset); Package->MarkPackageDirty(); }
		return Asset;
	};
	Env.Save = [&Saves](UObject* Asset)
	{
		const int32 N = Saves++;
		return GVehicleSaveFailAt != N && (bSkipSave || UEditorAssetLibrary::SaveLoadedAsset(Asset, false));
	};
	FHtsVehicleAssetResult Out;
	HtsCreateVehicleAssets(Text, Classes, Env, GVehicleBase.IsEmpty() ? FString(TEXT("/Game/HimalayanTruckSim/Vehicles")) : GVehicleBase, Force, DryRun, Out);
	R.Json->SetBoolField(TEXT("dry_run"), DryRun);
	R.Json->SetNumberField(TEXT("vehicles"), Out.Vehicles);
	R.Json->SetNumberField(TEXT("specs_created"), Out.SpecsCreated); R.Json->SetNumberField(TEXT("specs_kept"), Out.SpecsKept); R.Json->SetNumberField(TEXT("specs_recreated"), Out.SpecsRecreated);
	R.Json->SetNumberField(TEXT("defs_created"), Out.DefsCreated); R.Json->SetNumberField(TEXT("defs_kept"), Out.DefsKept); R.Json->SetNumberField(TEXT("defs_recreated"), Out.DefsRecreated);
	R.Json->SetNumberField(TEXT("catalogue_entries"), Out.CatalogueEntries);
	R.Json->SetNumberField(TEXT("parts_skipped"), Out.PartsSkipped);
	R.Json->SetNumberField(TEXT("save_failures"), Out.SaveFailures);
	TArray<TSharedPtr<FJsonValue>> Made;
	for (const FString& Name : Out.Made) Made.Add(MakeShared<FJsonValueString>(Name));
	R.Json->SetArrayField(TEXT("made"), Made);
	return R.Done(Out.Error);
}

namespace
{
	// tests of ImportFuelStations (Hts.LevelTools.ImportFuelStations): another kit file and mesh folder
	FString GFuelKitFile, GFuelFolder;
}

FString UHtsLevelTools::ImportFuelStations(const FString& RegionArg)
{
	FReport R;
	FString Error, Region;
	UWorld* World = KumaonWorld(false, Error);
	if (!World) return Fail(Error);
	if (!ResolveRegion(RegionArg, Region, Error)) return Fail(Error);
	const FString MeshFolder = GFuelFolder.IsEmpty() ? FString(TEXT("/Game/HimalayanTruckSim/FuelStation")) : GFuelFolder;
	FHtsFuelKit Kit;
	TArray<FHtsFuelStation> Stations;
	if (!FHtsFuel::LoadKit(GFuelKitFile.IsEmpty() ? Root() / TEXT("Data/Fuel/fuel_kit.json") : GFuelKitFile, Kit, Error)) return Fail(Error);
	if (!FHtsFuel::LoadStations(Root() / TEXT("Data/Generated") / Region / TEXT("fuel_stations.json"), Stations, Error)) return Fail(Error);
	if (Stations.Num() == 0) return Fail(TEXT("fuel_stations.json lists no station: refusing to remove the stations of the level for an empty list"));

	// everything is checked before the first actor is removed: unique ids, the variants of the kit, their pieces, the meshes of the pieces
	TSet<FString> Ids, Missing;
	TMap<FString, UStaticMesh*> Meshes;
	for (const FHtsFuelStation& S : Stations)
	{
		if (Ids.Contains(S.Id)) return Fail(FString::Printf(TEXT("two stations are called %s"), *S.Id));
		Ids.Add(S.Id);
		const FHtsFuelVariant* V = Kit.Variants.Find(S.Variant);
		if (!V) return Fail(FString::Printf(TEXT("station %s names the variant '%s', which the kit does not have"), *S.Id, *S.Variant));
		if (V->Pieces.Num() == 0) return Fail(FString::Printf(TEXT("the variant '%s' of station %s has no pieces: run Tools/blender/make_fuel_station_kit.py"), *S.Variant, *S.Id));
		for (const FHtsFuelPiece& P : V->Pieces)
		{
			if (Meshes.Contains(P.Piece)) continue;
			const FString Path = MeshFolder / P.Piece;
			UStaticMesh* Mesh = UEditorAssetLibrary::DoesAssetExist(Path) ? Cast<UStaticMesh>(UEditorAssetLibrary::LoadAsset(Path)) : nullptr;
			Meshes.Add(P.Piece, Mesh);
			if (!Mesh) Missing.Add(P.Piece);
		}
	}
	if (!Missing.IsEmpty()) return Fail(FString::Printf(TEXT("kit pieces not in the project as static meshes (%s/<piece>): %s"), *MeshFolder, *FString::Join(Missing.Array(), TEXT(", "))));

	// the stations of an earlier run outside the loaded window are not in the level until they are loaded: load the actors labelled "FS " first (no duplicates)
	TArray<FActorDesc> Descs;
	if (!GetActorDescs(Descs, Error)) return Fail(Error);
	TArray<FGuid> Labelled;
	for (const FActorDesc& D : Descs) if (D.Label.ToString().StartsWith(TEXT("FS "))) Labelled.Add(D.Guid);
	if (!LoadActors(Labelled, Error)) return Fail(Error);
	TArray<AActor*> Old;
	for (AActor* Actor : ActorSubsystem()->GetAllLevelActors()) if (InFolder(Actor, TEXT("FuelStations"))) Old.Add(Actor);
	const int32 OldRemoved = Old.Num();
	const int32 Alive = DestroyInChunks(Old);
	if (Alive > 0) return Fail(FString::Printf(TEXT("%d old fuel station actors could not be removed; the open map is changed in memory"), Alive));

	int32 Placed = 0, Instances = 0;
	for (const FHtsFuelStation& S : Stations)
	{
		const FHtsFuelVariant& V = Kit.Variants[S.Variant];
		const FTransform Where(FRotator(0.0, S.Yaw, 0.0), FVector(S.X * 100.0, S.Y * 100.0, S.Z * 100.0));
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), Where);
		if (!Actor) continue;
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Root->SetMobility(EComponentMobility::Static);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorTransform(Where);
		TMap<FString, UInstancedStaticMeshComponent*> Components;
		for (const FHtsFuelPiece& P : V.Pieces)
		{
			UInstancedStaticMeshComponent*& C = Components.FindOrAdd(P.Piece);
			if (!C)
			{
				C = NewObject<UInstancedStaticMeshComponent>(Actor, FName(*P.Piece));
				C->SetStaticMesh(Meshes[P.Piece]);
				C->SetMobility(EComponentMobility::Static);
				C->SetupAttachment(Root);
				Actor->AddInstanceComponent(C);
				C->RegisterComponent();
			}
			// the kit frame is mirrored in y by the FBX import: engine local = (x, -y, z), the yaw follows
			C->AddInstance(FTransform(FRotator(0.0, -P.Yaw, 0.0), FVector(P.X * 100.0, -P.Y * 100.0, P.Z * 100.0)), false);
			++Instances;
		}
		Actor->SetActorLabel(FString::Printf(TEXT("FS %s"), *S.Id));
		Actor->SetFolderPath(TEXT("FuelStations"));
		++Placed;
	}
	const FString SaveError = SaveProblem();
	R.Json->SetStringField(TEXT("region"), Region);
	R.Json->SetNumberField(TEXT("old_removed"), OldRemoved);
	R.Json->SetNumberField(TEXT("placed"), Placed);
	R.Json->SetNumberField(TEXT("in_file"), Stations.Num());
	R.Json->SetNumberField(TEXT("instances"), Instances);
	UE_LOG(LogHtsWorldGen, Log, TEXT("level tools: ImportFuelStations: %d of %d stations placed (%d instances), %d old actors removed (%.0f s)"), Placed, Stations.Num(), Instances, OldRemoved, FPlatformTime::Seconds() - R.T0);
	if (Placed != Stations.Num()) return R.Done(FString::Printf(TEXT("%d of %d stations placed (see the log)"), Placed, Stations.Num()));
	return R.Done(SaveError);
}

FString UHtsLevelTools::SaveAll()
{
	FReport R;
	const FString SaveError = SaveProblem();
	R.Json->SetBoolField(TEXT("saved"), SaveError.IsEmpty());
	return R.Done(SaveError);
}

#include "HtsLevelToolsTests.inc"
