#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/** Material slots of the generated road meshes (index = section id in a cell). Same list and order as Tools/roads/gen_roads.py MAT_SLOTS, so the existing importer and materials keep working. */
namespace HtsSlots
{
	enum Type : int32
	{
		NH = 0, SH, MDR, ODR, VIL, TRK, Junction, Skirt, Struct, JunctionNH, JunctionSH, JunctionMDR, JunctionODR, JunctionVIL, JunctionTRK,
		Parapet, Steel, Concrete, Rock,          // roadside furniture (HtsFurniture): the same cell files, other materials
		Count
	};
	HTSWORLDGENCORE_API const TCHAR* Name(int32 Slot);
	/** Surface slot of a road class (0..5 = NH ... TRK). */
	inline int32 OfClass(int32 Cls) { return FMath::Clamp(Cls, 0, 5); }
	/** Junction slot of the best road class at a pad (no markings, the surface of that road). */
	inline int32 JunctionOfClass(int32 Cls) { return JunctionNH + FMath::Clamp(Cls, 0, 5); }
}

/** One batch of geometry added to a cell (positions in game metres, absolute). */
struct HTSWORLDGENCORE_API FHtsMeshBatch
{
	TArray<FVector3d> P;
	TArray<FVector3f> N;
	TArray<FVector2f> UV;
	TArray<FColor> C;
	TArray<FIntVector> Tris;     // indices into P (counter-clockwise seen from above when the face looks up)
};

/**
 * The generated meshes of the world split into square cells of CellM metres (one static mesh per cell, streams with World Partition). Geometry is added in game metres;
 * a cell collects vertices once and keeps triangles per material slot. Written as .hrc files (the format the existing importer reads) and later turned into static meshes directly.
 */
class HTSWORLDGENCORE_API FHtsMeshCells
{
public:
	static constexpr double CellM = 256.0;

	explicit FHtsMeshCells(const FHtsGeoRef& InGeo) : Geo(InGeo) {}

	struct FCell
	{
		TArray<FVector3d> P;
		TArray<FVector3f> N;
		TArray<FVector2f> UV;
		TArray<FColor> C;
		TMap<int32, TArray<int32>> TrisBySlot;     // slot -> flat triangle indices
	};

	const FHtsGeoRef& GetGeo() const { return Geo; }

	FIntPoint KeyOf(double X, double Y) const;

	/** Adds a batch to the cell `Key` under a material slot; indices are rebased onto the cell's vertex list. Returns the triangle count. */
	int32 Add(FIntPoint Key, const FHtsMeshBatch& Batch, int32 Slot);

	int32 TriangleCount() const;
	int32 CellCount() const { return Cells.Num(); }
	const TMap<FIntPoint, FCell>& All() const { return Cells; }
	TMap<FIntPoint, FCell>& AllMutable() { return Cells; }

	/** Writes RoadCell_<cx>_<cy>.hrc per cell and manifest.json into Folder (the format of Tools/roads/gen_roads.py). */
	bool WriteHrc(const FString& Folder, FString& OutError) const;

	/** Reads the cells of a folder written by WriteHrc (manifest.json + RoadCell_<cx>_<cy>.hrc) into this container (only the cells touching Window, game metres, when given); the editor imports them without running the generator. */
	bool ReadHrc(const FString& Folder, FString& OutError, const FBox2D* Window = nullptr);

private:
	FHtsGeoRef Geo;
	TMap<FIntPoint, FCell> Cells;
};
