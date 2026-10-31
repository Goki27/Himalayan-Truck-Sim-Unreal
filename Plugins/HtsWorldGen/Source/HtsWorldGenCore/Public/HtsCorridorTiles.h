#pragma once

#include "CoreMinimal.h"
#include "HtsCorridor.h"

/**
 * R2c (31 Oct 2026, the region button): the seam between two tiles of a region. Each tile is a corridor square built in the region's one frame (HtsCorridor::FSpec::SquareCentre
 * = the anchor, Tile = (i, j), GridHeightM), its roads cut at the square's edge with a synthetic node whose height is pinned from the whole way (FEdgeEnd), so the neighbour cuts the
 * same way at the same point to the same height. CheckSeams reads two frozen tiles (corridor.json edge_ends + terrain.json / .r16), finds the edge they share from the terrain squares,
 * pairs the edge ends on it (within PlanTolM) and compares height, tangent and width, and compares the shared row / column of the two heightfields. A pair over DzTolM, an end without
 * a partner, or a terrain vertex over TerrainTolM fails the check (the names say which).
 */
namespace HtsCorridorTiles
{
	constexpr double PlanTolM = 0.01;        // the same cut point on both tiles (the floating-point residue is 1e-9 m)
	constexpr double DzTolM = 0.01;          // a step a truck cannot feel (the same 1 cm as the deck seams, head 31 Oct)
	constexpr double BendTolDeg = 0.5;       // the tangents across the seam (both ends lie on one OSM segment)
	constexpr double WidthTolM = 0.001;
	constexpr double TerrainTolM = 0.001;    // the shared column: the same DEM samples, then the same carve

	struct FSeamLine
	{
		int32 Axis = 0;                      // 0: the line x = At (A west of B), 1: the line y = At (A south of B)
		double At = 0.0;
		double Lo = 0.0, Hi = 0.0;           // the overlap along the line
		FString Text;
	};

	struct FSeamReport
	{
		FString Edge;
		int32 EndsA = 0, EndsB = 0;          // edge ends on the shared line, each tile
		int32 Pairs = 0, Unmatched = 0;
		double WorstDzM = 0.0, WorstPlanM = 0.0, WorstBendDeg = 0.0, WorstWidthM = 0.0;
		int32 TerrainVerts = 0;
		double TerrainWorstM = 0.0;
		TArray<FString> Names;               // every unmatched end and every pair over a limit
		bool bPass = false;
		HTSWORLDGENCORE_API FString Text() const;
		HTSWORLDGENCORE_API FString Json() const;
	};

	/** The edge the two squares share (they abut exactly: a common side on the quad grid), or false with the reason. */
	HTSWORLDGENCORE_API bool FindSeam(const HtsCorridor::FTerrain& A, const HtsCorridor::FTerrain& B, FSeamLine& Out, FString& OutError);
	/** The shared row / column of the two heightfields: TerrainVerts compared, TerrainWorstM the largest |difference|. Edge, bPass updated. */
	HTSWORLDGENCORE_API void CompareTerrainEdge(const HtsCorridor::FTerrain& A, const HtsCorridor::FTerrain& B, FSeamReport& R);
	/** The edge ends of both tiles on the seam line paired within PlanTolM; the worst differences and the names. */
	HTSWORLDGENCORE_API void MatchEnds(const TArray<HtsCorridor::FEdgeEnd>& A, const TArray<HtsCorridor::FEdgeEnd>& B, const FSeamLine& Seam, FSeamReport& R);
	/** The edge_ends of a corridor.json. */
	HTSWORLDGENCORE_API bool LoadEdgeEnds(const FString& CorridorJson, TArray<HtsCorridor::FEdgeEnd>& Out, FString& OutError);
	/** Two frozen tile folders (corridor.json, terrain.json, terrain.r16): the whole check. False only when the files cannot be read or the tiles do not abut. */
	HTSWORLDGENCORE_API bool CheckSeams(const FString& DirA, const FString& DirB, FSeamReport& R, FString& OutError);
}
