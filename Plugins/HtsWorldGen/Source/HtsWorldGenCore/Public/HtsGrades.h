// The grades a truck feels on the roads of the network: the sustained grade over a window along each road (not one segment), counted per road class in bins.
// Producer / studio head, 2026-10-26 (playtest round 3): the hero road had 21-27 % where real hill highways keep 6-10 % and hairpin approaches 4-8 %; the map squeezes 1:10 vertically against
// 1:19 horizontally, which doubles real grades. Target of the game: no sustained grade over 14 % on NH and SH, junction approaches under 8 %.
#pragma once

#include "CoreMinimal.h"
#include "HtsRoadNetwork.h"

struct HTSWORLDGENCORE_API FHtsGradeSpot
{
	FVector3d At = FVector3d::ZeroVector;
	double Grade = 0.0;              // sustained grade there (rise over run, 0.14 = 14 %)
	int32 Road = -1;                 // uid
	int32 Cls = 0;
};

struct HTSWORLDGENCORE_API FHtsGradeHistogram
{
	static constexpr int32 NumBins = 9;          // [0, 4) [4, 8) [8, 10) [10, 12) [12, 14) [14, 16) [16, 20) [20, 25) [25, ...) per cent
	double Metres[6][NumBins] = {};              // per road class (0 NH .. 5 TRK)
	double Total[6] = {};
	double Max[6] = {};
	TArray<FHtsGradeSpot> Worst;                 // the steepest stretches, one per 20 m of road at most, steepest first (at most 200)
	/** One line per class: metres by bin and the share over the limit. */
	FString ToString(double LimitGrade = 0.14) const;
};

namespace HtsGrades
{
	/** The bin of a grade (rise over run). */
	HTSWORLDGENCORE_API int32 BinOf(double Grade);

	/** The sustained grade of every road, sampled every 2 m and taken over WindowM centred on the sample (a road shorter than the window: over its own length); only the samples inside Box when given.
	 *  Roads with a point that is not a finite number are left out. */
	HTSWORLDGENCORE_API FHtsGradeHistogram Histogram(const FHtsRoadNetwork& Net, double WindowM = 30.0, const FBox2D* Box = nullptr);
}

/**
 * The grade solve over the whole network (after the per-road RelaxGrades, before the meshes): every road point and every junction height may move up or down by MaxDeltaM (the carve follows), so that
 * no segment is steeper than its class allows and the last ApproachM of every arm of a node with three arms or more, or of a hairpin node, is at most ApproachGrade. A road alone with its two ends
 * fixed could not do it (the 27 % ramp between two switchback nodes below Nainital); solved together the neighbours take the climb. Bridges, tunnels and other structures do not move, nor do the
 * nodes and road ends tied to them. Alternating projections; what the limits cannot carry within MaxDeltaM is counted in Stats.Left, never forced.
 */
struct HTSWORLDGENCORE_API FHtsNetGradeOptions
{
	bool bEnabled = true;
	double MaxGrade[3] = { 0.14, 0.14, 0.155 };   // NH, SH (studio head, 2026-10-26: no sustained grade over 14 %), MDR (under the 15.6 % of acceptance N10)
	double FollowFactor = 1.3;       // a road below MDR follows its nodes up to this times its class grade (the limit of N10), or the grade it already has where that is steeper
	double ApproachGrade = 0.08;     // the last metres into a junction or a hairpin (real hairpin approaches keep 4-8 %)
	double ApproachM = 15.0;
	bool bApproachAtJunctions = true;  // also at every node of three arms or more (the hairpins always)
	double HairpinTurnDeg = 100.0;   // a two-arm node whose roads turn by more than this is a hairpin
	double MaxDeltaM = 8.0;          // no height moves farther (the cut / fill the carve can make)
	double FreezeM = 12.0;           // a road point this close in plan to a deck or a tunnel and more than FreezeDzM above or below it keeps its height (the clearance lift has already run: N28)
	double FreezeDzM = 2.0;
	int32 Sweeps = 3000;
	double TolM = 0.005;             // a constraint broken by less than this counts as kept
};

struct HTSWORLDGENCORE_API FHtsNetGradeStats
{
	int32 Points = 0;                // heights in the solve
	int32 Frozen = 0;                // road points kept because a deck or a tunnel passes over or under them
	int32 Moved = 0;                 // of them moved by more than 1 cm
	int32 Left = 0;                  // segments still over their limit (more than 1 cm over) when the solve ends
	double MaxDeltaM = 0.0;
	double WorstLeft = 0.0;          // the steepest of those (grade)
	FVector3d WorstAt = FVector3d::ZeroVector;
	int32 Sweeps = 0;
	FString ToString() const
	{
		return FString::Printf(TEXT("network grades: %d heights (%d kept beside decks and tunnels), %d moved (the most by %.1f m), %d segments still over their limit (the steepest %.1f %% at %.0f, %.0f) after %d sweeps"), Points, Frozen, Moved, MaxDeltaM, Left, 100.0 * WorstLeft, WorstAt.X, WorstAt.Y, Sweeps);
	}
};

namespace HtsGrades
{
	HTSWORLDGENCORE_API void SolveNetwork(FHtsRoadNetwork& Net, const FHtsNetGradeOptions& Options, FHtsNetGradeStats& Stats);
}

/** One sample of a driven route (a polyline in plan, as the playtest legs drive it) on the road network. */
struct HTSWORLDGENCORE_API FHtsRouteSample
{
	double S = 0.0;                  // along the route (plan metres)
	FVector3d P = FVector3d::ZeroVector;   // on the road under it (Z of the road)
	double Grade = 0.0;              // sustained grade over the window, signed (rise over run in the route's direction)
	double Radius = 1e9;             // of the route's bend there (circle through the points half a chord before and after)
	int32 Road = -1;                 // uid of the road under it, -1: no road within SnapM (the route leaves the road: a hole for the wheels)
};

struct HTSWORLDGENCORE_API FHtsRouteProfile
{
	TArray<FHtsRouteSample> Samples;
	double Length = 0.0;
	/** Metres of route whose sustained grade is Limit or steeper (either way). */
	double MetresOver(double Limit) const;
};

namespace HtsGrades
{
	/** The route resampled every StepM, each sample on the nearest road within SnapM (where roads lie over each other: the one nearest the height of the sample before), its sustained grade over WindowM
	 *  and the radius of the route's bend over a chord of ChordM. */
	HTSWORLDGENCORE_API FHtsRouteProfile RouteProfile(const FHtsRoadNetwork& Net, const TArray<FVector2d>& Route, double WindowM = 30.0, double SnapM = 6.0, double StepM = 2.0, double ChordM = 10.0);
}

/**
 * Links the generator made (FHtsRoad::bMade) that are still steeper than a laden truck can climb after the grade solve (NH 270744: 26 m down in 55 m, 47 %) are closed to vehicles (studio head
 * D-GRD1, 2026-10-27: lengthen them with switchbacks where the map allows, or close them). The road stays (its surface, the ground under it, N40) and gets HtsRoadAccess::Closed: the road graph
 * leaves it out (no traffic, no route) and the furniture puts a road-closed barrier across each end. A made deck or tunnel joined to a closed one at a node of two arms (the deck of the same link) closes with it;
 * a made road beyond it stays open and ends in a turning area at the barrier (TurnBeforeClosedLinks). Roads of the data are never closed here: their grades are reported (N46, GradeReport).
 */
struct HTSWORLDGENCORE_API FHtsLinkCloseOptions
{
	bool bEnabled = true;
	double MaxGrade = 0.25;          // the startability of a laden Indian hauler (Tata Signa 4825.TK 25-26 %, Ashok Leyland 4825 23.3 %: TRUCK_PHYSICS_REFERENCE.md); the hero road's bar is 16 %
	double WindowM = 30.0;           // sustained grade, as N46 and GradeReport measure it
};

struct HTSWORLDGENCORE_API FHtsClosedLink
{
	int32 Uid = -1;
	int32 Cls = 0;
	FVector3d A = FVector3d::ZeroVector, B = FVector3d::ZeroVector;   // its ends
	FVector3d At = FVector3d::ZeroVector;                             // where it is steepest
	double LengthM = 0.0;            // plan length
	double Grade = 0.0;              // steepest sustained grade (of the piece itself for a piece closed with its link)
	int32 Link = -1;                 // uid of the steep link a piece was closed with, -1 for the link itself
};

namespace HtsGrades
{
	/** The steepest sustained grade of one road over WindowM (a road shorter than the window: over its own length); OutAt where it is. */
	HTSWORLDGENCORE_API double SteepestSustained(const FHtsRoad& Road, double WindowM, FVector3d* OutAt = nullptr);

	/** Closes the made links over Options.MaxGrade (see above); returns how many roads it closed, Out lists them. */
	HTSWORLDGENCORE_API int32 CloseSteepLinks(FHtsRoadNetwork& Net, const FHtsLinkCloseOptions& Options, TArray<FHtsClosedLink>& Out);

	/** An open road that went on as a closed one now ends at the barrier: it gets the turning area every dead end gets (T06), a disc on the open road just before the node (centred on the node, half
	 *  of it would lie on the closed road's climb). A node of two arms becomes that dead end; two ends that touch without a junction record get a new one. Returns how many turning areas. */
	HTSWORLDGENCORE_API int32 TurnBeforeClosedLinks(FHtsRoadNetwork& Net);
}
