#pragma once

#include "CoreMinimal.h"
#include "HtsCondition.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsRoadNetwork.h"

/**
 * One road swept along its centre line (port of Strip in Tools/roads/gen_roads.py): the course is resampled through a Catmull-Rom spline (finer stations in bends and on poor road),
 * a cross-section (5 columns, or up to 13 on poor road with real potholes and crumbled edges) is swept along it, with crown, edge fall, a fold guard on the inside of tight bends,
 * vertex normals, material vertex data (wear / edge dirt / gravel blend) and world-metre UVs.
 */
/** What the surface of a strip does against the ground under it (edges only, bridges and tunnels excluded). */
struct HTSWORLDGENCORE_API FHtsGroundCheck
{
	double Edges = 0.0;              // metres of strip edge measured
	double BuriedM = 0.0;            // metres of edge where the ground is above the road surface (by more than 0.1 m)
	double FloatingM = 0.0;          // metres of edge where the surface is more than 3 m over the ground (the apron cannot reach it)
	double RaisedM = 0.0;            // metres of edge more than 0.5 m over the ground (what a vertical apron shows as a wall there)
	double WallM = 0.0;              // metres of edge whose apron shows a vertical face more than 0.5 m over the ground (with a verge band: only where the bank does not reach the ground)
	struct FSpot { FVector3d P; double Depth; int32 Road; bool bBuried; };
	TArray<FSpot> Worst;             // the worst spots (one per 10 m of road at most)
};

struct HTSWORLDGENCORE_API FHtsStrip
{
	const FHtsRoad* Road = nullptr;
	int32 Idx = 0;
	int32 Cls = 0;
	bool bBridge = false;
	double Skirt = 0.6;                     // apron depth under the outer edges (a bridge deck shows a girder fascia)
	double VergeBandM = 0.0;                // a level band beyond each outer edge before the apron goes down (the 1:1 corridor: the carve's flat verge); 0: the vertical apron of the 19:1 maps
	double VergeBankH = 0.0;                // ... then a bank down to the ground, metres out per metre down (the carve's fill slope)
	double Hw = 0.0, Half = 0.0, Crown = 0.0, Length = 0.0;
	bool bPoor = false;
	double PassM = 0.0;                     // the width two trucks need to pass (0: not measured): Build() records the stretches of this strip that the fold guard squeezes below it
	double NarrowM = 0.0, NarrowUseM = 1e30, NarrowS = 0.0, NarrowRadiusM = 0.0;   // metres squeezed, the least width left there, where (arclength) and the bend radius
	double TightM = 0.0, TightS = 0.0, TightRadiusM = 1e9;   // metres of this strip where the bend is tighter than its half width (the inner edge is pulled in), the arclength of the tightest station and its radius
	double PortalSkipStart = 0.0, PortalSkipEnd = 0.0;   // metres at the ends of a road that runs into a tunnel portal: the hill face leans over them, the ground check leaves them out
	int32 NCol = 5;
	bool bUseCondition = true;
	TSharedPtr<FHtsCondition> Cond;

	TArray<FVector3d> P;                    // station centres
	TArray<double> S;                       // arclength at every station
	TArray<FVector2d> T;                    // unit tangents
	TArray<double> Lat;                     // lateral offset of every column
	TArray<FVector3d> V;                    // positions, n * NCol, station-major
	TArray<FVector3f> N;
	TArray<FVector2f> UV;
	TArray<FColor> C;

	int32 Stations() const { return P.Num(); }
	int32 Columns() const { return Lat.Num(); }
	const FVector3d& Vert(int32 Station, int32 Col) const { return V[Station * Lat.Num() + Col]; }

	/** Resamples the road and decides the stations. `Course` is the (possibly trimmed) 3D course to sweep. */
	void Init(const FHtsRoad& InRoad, const TArray<FVector3d>& Course, int32 InIdx, bool bCondition);

	/** Takes the height of the road's end to ZTarget, fading out over BlendM (two roads that meet at a joint must agree on its height). */
	void PinZ(bool bAtStart, double ZTarget, double BlendM = 8.0);

	/** Two roads that join end to end share the cross-section direction at the joint; T = unit direction of increasing s at that end. */
	void SetEndTangent(bool bAtStart, FVector2d Dir);

	/** Builds the cross-section grid, normals, colours, UVs. Call after PinZ / SetEndTangent. */
	void Build();
	/** The u of the mesh at lateral offset L (metres from the centre line): the road material paints the lane lines at its class's cross-section, so the strip's carriageway is mapped onto the class's (centre on centre, edges on edges) and the shoulder goes on 1:1 beyond it. */
	double MarkU(double L) const;

	/** The strip's end row (5 points across: outer edge, lane edge, centre, lane edge, outer edge) and its centre colours; `bAtStart` selects the first or last station. */
	void EndRow(bool bAtStart, FVector3d OutRow[5], FColor OutColors[5]) const;

	/** Adds the surface and the aprons under the outer edges to the cells, split where the road crosses a cell border. Returns the triangle count. */
	int32 AddToCells(FHtsMeshCells& Cells, const FHtsHeightField* Ground, FHtsGroundCheck* Check = nullptr) const;
};

namespace HtsStripMath
{
	/** Catmull-Rom through the samples; finer stations where the line turns, coarser on straights. */
	HTSWORLDGENCORE_API void ResampleSpline(const TArray<FVector3d>& In, TArray<FVector3d>& Out);
	HTSWORLDGENCORE_API void CurvatureRadius(const TArray<FVector3d>& P, TArray<double>& OutR);
	/** Unit tangents; at the two ends the heading is taken over the first / last ~4 m. */
	HTSWORLDGENCORE_API void Tangents(const TArray<FVector3d>& P, TArray<FVector2d>& OutT);
	HTSWORLDGENCORE_API double SmoothStep(double A, double B, double X);
}
