#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "HtsLevelToolsFake.generated.h"

class UMaterialInterface;

/**
 * Stand-in for the libraries the level tools call by name (HtsMapBuildLibrary, HtsRoadImportLibrary) in the automation tests of HtsLevelTools (Hts.LevelTools.*): the same function names,
 * the same parameters (a test checks that the parameter blocks of the tools match the real libraries and this class), but it only records the call and spawns marker actors in the folder it is
 * given, the way the real ones replace "the actors of that folder". The tests point the tools at this class, so they run in a blank map without the Kumaon assets and without the main project's
 * modules. Nothing in the game or the tools uses it outside the tests.
 */
UCLASS()
class UHtsLevelToolsFake : public UObject
{
	GENERATED_BODY()

public:
	/** One line per call: "Function(first arguments)". */
	static TArray<FString> Calls;
	/** A JsonFile / CellFolder containing one of these texts makes the call fail (-1 / "ERROR"). */
	static TArray<FString> FailFiles;
	/** >= 0: SpawnInstancedPerCell returns this instead of the number of rows of the file. */
	static int32 ForcedSpawnReturn;
	/** The landscape setting "show a modal dialog when an edit layer is created automatically" as it was when the last river / lake / landscape call ran (the real water step stood at that dialog for ever). */
	static bool bLayerDialogOnLastCall;

	static void Reset();

	UFUNCTION()
	static int32 SpawnInstancedPerCell(const FString& JsonFile, const FString& MeshFolder, const FString& Folder, float CellSizeM, float CullStartM, float CullEndM);

	UFUNCTION()
	static int32 SpawnRiversFromJson(const FString& JsonFile, float DepthM, float VelocityMps, const FString& Folder);

	UFUNCTION()
	static int32 SpawnLakesFromJson(const FString& JsonFile, const FString& Folder);

	UFUNCTION()
	static FString CreateLandscapeFromRaw(const FString& RawFile, int32 Size, int32 QuadsPerSection, int32 SectionsPerComponent, FVector Scale, FVector CornerLocation, int32 GridSizeComponents, UMaterialInterface* Material);

	UFUNCTION()
	static int32 ImportRoadCells(const FString& CellFolder, const FString& AssetFolder, const TMap<FString, FString>& SlotMaterials, bool bFlipWinding, const FString& OnlyCell);

	UFUNCTION()
	static int32 SpawnRoadCellActors(const FString& CellFolder, const FString& AssetFolder, const FString& ActorFolder, const FString& OnlyCell);
};
