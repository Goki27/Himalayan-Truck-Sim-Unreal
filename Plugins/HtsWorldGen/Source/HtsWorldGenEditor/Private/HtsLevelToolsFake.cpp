#include "HtsLevelToolsFake.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeSettings.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterBodyRiverActor.h"
#include "WaterSplineComponent.h"

TArray<FString> UHtsLevelToolsFake::Calls;
TArray<FString> UHtsLevelToolsFake::FailFiles;
int32 UHtsLevelToolsFake::ForcedSpawnReturn = -1;
bool UHtsLevelToolsFake::bLayerDialogOnLastCall = true;

namespace
{
	void NoteLayerDialog() { UHtsLevelToolsFake::bLayerDialogOnLastCall = GetDefault<ULandscapeSettings>()->bShowDialogForAutomaticLayerCreation; }

	UWorld* EditorWorld() { return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr; }

	bool Fails(const FString& Text)
	{
		for (const FString& Part : UHtsLevelToolsFake::FailFiles) if (Text.Contains(Part)) return true;
		return false;
	}

	/** The real libraries replace "the actors of the folder": same here. */
	void DestroyActorsInFolder(UWorld* World, const FString& Folder)
	{
		TArray<AActor*> Old;
		for (TActorIterator<AActor> It(World); It; ++It) if (It->GetFolderPath().ToString().StartsWith(Folder)) Old.Add(*It);
		for (AActor* Actor : Old) World->EditorDestroyActor(Actor, true);
	}

	bool ReadObject(const FString& File, TSharedPtr<FJsonObject>& Out)
	{
		FString Text;
		return FFileHelper::LoadFileToString(Text, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out) && Out.IsValid();
	}
}

void UHtsLevelToolsFake::Reset()
{
	Calls.Reset();
	FailFiles.Reset();
	ForcedSpawnReturn = -1;
	bLayerDialogOnLastCall = true;
}

int32 UHtsLevelToolsFake::SpawnInstancedPerCell(const FString& JsonFile, const FString& MeshFolder, const FString& Folder, float CellSizeM, float CullStartM, float CullEndM)
{
	Calls.Add(FString::Printf(TEXT("SpawnInstancedPerCell(%s, %s, %s, %.0f, %.0f, %.0f)"), *FPaths::GetCleanFilename(JsonFile), *MeshFolder, *Folder, CellSizeM, CullStartM, CullEndM));
	UWorld* World = EditorWorld();
	TSharedPtr<FJsonObject> Json;
	if (!World || Fails(JsonFile) || !ReadObject(JsonFile, Json)) return -1;
	DestroyActorsInFolder(World, Folder);
	int32 Rows = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Mesh : Json->Values)
	{
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (Mesh.Value->TryGetArray(Array)) Rows += Array->Num();
	}
	if (Rows > 0)
	{
		AActor* Cell = World->SpawnActor<AActor>();
		if (Cell) Cell->SetFolderPath(FName(*Folder));
	}
	return ForcedSpawnReturn >= 0 ? ForcedSpawnReturn : Rows;
}

int32 UHtsLevelToolsFake::SpawnRiversFromJson(const FString& JsonFile, float DepthM, float VelocityMps, const FString& Folder)
{
	NoteLayerDialog();
	Calls.Add(FString::Printf(TEXT("SpawnRiversFromJson(%s, %.1f, %.1f, %s)"), *FPaths::GetCleanFilename(JsonFile), DepthM, VelocityMps, *Folder));
	TSharedPtr<FJsonObject> Json;
	const TArray<TSharedPtr<FJsonValue>>* Rivers = nullptr;
	if (Fails(JsonFile) || !ReadObject(JsonFile, Json) || !Json->TryGetArrayField(TEXT("rivers"), Rivers)) return -1;
	// real bodies, left as the real spawner leaves them: shape updated, no water material yet
	UWorld* World = EditorWorld();
	for (int32 I = 0; World && I < Rivers->Num(); ++I)
	{
		AWaterBodyRiver* River = World->SpawnActor<AWaterBodyRiver>(FVector(0.0, I * 5000.0, 100.0), FRotator::ZeroRotator);
		if (!River) return -1;
		River->GetWaterBodyComponent()->GetWaterSpline()->ResetSpline({ FVector::ZeroVector, FVector(2000.0, 0.0, 0.0), FVector(4000.0, 500.0, 0.0) });
		FOnWaterBodyChangedParams Params;
		Params.bShapeOrPositionChanged = true;
		River->GetWaterBodyComponent()->UpdateAll(Params);
		River->SetFolderPath(FName(*Folder));
	}
	return Rivers->Num();
}

int32 UHtsLevelToolsFake::SpawnLakesFromJson(const FString& JsonFile, const FString& Folder)
{
	NoteLayerDialog();
	Calls.Add(FString::Printf(TEXT("SpawnLakesFromJson(%s, %s)"), *FPaths::GetCleanFilename(JsonFile), *Folder));
	TSharedPtr<FJsonObject> Json;
	const TArray<TSharedPtr<FJsonValue>>* Lakes = nullptr;
	if (Fails(JsonFile) || !ReadObject(JsonFile, Json) || !Json->TryGetArrayField(TEXT("lakes"), Lakes)) return -1;
	return Lakes->Num();
}

FString UHtsLevelToolsFake::CreateLandscapeFromRaw(const FString& RawFile, int32 Size, int32 QuadsPerSection, int32 SectionsPerComponent, FVector Scale, FVector CornerLocation, int32 GridSizeComponents, UMaterialInterface* Material)
{
	NoteLayerDialog();
	Calls.Add(FString::Printf(TEXT("CreateLandscapeFromRaw(%s, %d, %d, %d, %.0f %.0f %.0f, %.0f %.0f %.0f, %d)"), *FPaths::GetCleanFilename(RawFile), Size, QuadsPerSection, SectionsPerComponent,
		Scale.X, Scale.Y, Scale.Z, CornerLocation.X, CornerLocation.Y, CornerLocation.Z, GridSizeComponents));
	UWorld* World = EditorWorld();
	if (!World || Fails(RawFile)) return TEXT("ERROR fake landscape failure");
	ALandscape* Landscape = World->SpawnActor<ALandscape>(CornerLocation, FRotator::ZeroRotator);
	return Landscape ? Landscape->GetPathName() : FString(TEXT("ERROR spawn failed"));
}

int32 UHtsLevelToolsFake::ImportRoadCells(const FString& CellFolder, const FString& AssetFolder, const TMap<FString, FString>& SlotMaterials, bool bFlipWinding, const FString& OnlyCell)
{
	Calls.Add(FString::Printf(TEXT("ImportRoadCells(%s, %s, %d slots, %d)"), *FPaths::GetCleanFilename(CellFolder), *AssetFolder, SlotMaterials.Num(), bFlipWinding ? 1 : 0));
	TSharedPtr<FJsonObject> Json;
	const TArray<TSharedPtr<FJsonValue>>* Cells = nullptr;
	if (Fails(CellFolder) || !ReadObject(CellFolder / TEXT("manifest.json"), Json) || !Json->TryGetArrayField(TEXT("cells"), Cells)) return -1;
	return Cells->Num();
}

int32 UHtsLevelToolsFake::SpawnRoadCellActors(const FString& CellFolder, const FString& AssetFolder, const FString& ActorFolder, const FString& OnlyCell)
{
	Calls.Add(FString::Printf(TEXT("SpawnRoadCellActors(%s, %s, %s)"), *FPaths::GetCleanFilename(CellFolder), *AssetFolder, *ActorFolder));
	UWorld* World = EditorWorld();
	TSharedPtr<FJsonObject> Json;
	const TArray<TSharedPtr<FJsonValue>>* Cells = nullptr;
	if (!World || Fails(CellFolder) || !ReadObject(CellFolder / TEXT("manifest.json"), Json) || !Json->TryGetArrayField(TEXT("cells"), Cells)) return -1;
	TArray<AActor*> Old;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It) if (It->GetFolderPath().ToString().StartsWith(ActorFolder)) Old.Add(*It);
	for (AActor* Actor : Old) World->EditorDestroyActor(Actor, true);
	int32 Count = 0;
	for (int32 I = 0; I < Cells->Num(); ++I)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>();
		if (!Actor) continue;
		Actor->SetFolderPath(FName(*ActorFolder));
		++Count;
	}
	return Count;
}
