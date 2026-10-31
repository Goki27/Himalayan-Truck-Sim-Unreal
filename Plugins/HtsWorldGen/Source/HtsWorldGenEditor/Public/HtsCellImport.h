#pragma once
#include "Math/BoxSphereBounds.h"

#include "CoreMinimal.h"
#include "HtsMeshCells.h"

struct HTSWORLDGENEDITOR_API FHtsImportSettings
{
	FString AssetFolder = TEXT("/Game/HimalayanTruckSim/Roads/Cells");     // SM_RoadCell_<cx>_<cy> assets
	FString ActorFolder = TEXT("Roads_Generated");                          // outliner folder of the cell actors (replaced on every run)
	FString MaterialPrefix = TEXT("/Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_");
	TMap<int32, FString> SlotMaterials;                                      // slot -> full material path, used before the prefix rule (a corridor's furniture slots: PARAPET, STEEL, CONCRETE, ROCK)
	bool bFlipWinding = true;                                               // the engine's front face is the opposite of the generator's geometric normal
	bool bSpawnActors = true;
	bool bNoRayTracing = true;                                              // 10 M triangles of plain road must stay out of the ray tracing scene
	FVector2d OriginOffsetM = FVector2d::ZeroVector;                         // added to every cell actor's position (metres, x east, y south): the frame of a 1:1 corridor square (HtsCorridorRoads::FFrame)
};

/** Turns generated cells into static mesh assets (no Nanite, no distance field, complex collision used as simple so a wheel ray sees what is drawn) and cell actors. Editor only. */
class HTSWORLDGENEDITOR_API FHtsCellImporter
{
public:
	/** Creates or updates one static mesh per cell, spawns/refreshes the cell actors when an editor world with the Kumaon map is open. Returns the number of meshes. */
	static int32 Import(const FHtsMeshCells& Cells, const FHtsImportSettings& Settings);
};

/** The full build of a static mesh after its fast import (I2 / I2c, 31 Oct 2026): the fast-build flag cleared, UStaticMesh::Build run, and the bounds read; true when they are finite (NaN, absurd or
 *  empty bounds mean the mesh must not ship). OutBounds = the bounds read. Used by the cell importer and by -Task=MeshBounds -Repair; test L12. */
bool HtsBuildStaticMeshNow(class UStaticMesh* SM, FBoxSphereBounds& OutBounds);
