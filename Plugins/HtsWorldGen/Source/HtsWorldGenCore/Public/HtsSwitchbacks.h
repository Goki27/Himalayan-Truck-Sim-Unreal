#pragma once

#include "CoreMinimal.h"
#include "HtsRoadNetwork.h"

/**
 * Switchbacks for highways too steep to drive (A4 of the known-issues scan, producer 2026-10-28: "here the truck is not going up, feels powerless", 10.webp on SH 10 at game 1306 / 3734; D-GRD1 left the
 * lengthening open). The map is squeezed 1:19 in plan and 1:10 in height: a real hill highway loses its height through hairpins, the prepared network (and the restore stage's stretches of the skeleton) runs
 * nearly straight down the slope, 22 % over 220 m on SH 10 above Haldwani. No height solve fixes a road that is too short for its drop; the road has to get longer.
 * A road of class MaxCls or better whose drop, less what the grade solve may still move at its two ends, needs more road than it has at MaxGrade gets a zigzag in its straightest stretch: a quarter turn off the
 * line, legs across the slope (the line runs down the fall line) joined by hairpins of RadiusM (a truck turns them: HtsHairpins), a quarter turn back onto the line. Only where the zigzag keeps ClearM from every
 * other road and junction surface and from the rest of the road itself; otherwise the road is counted (NoRoom) and stays as it was. Heights run evenly along the new course; the network grade solve that follows
 * decides them.
 */
struct HTSWORLDGENCORE_API FHtsSwitchbackOptions
{
	bool bEnabled = true;
	int32 MaxCls = 1;                // NH and SH (the routes of the jobs and the hero road); MDR and below keep their grades (N46 measures NH / SH)
	double MaxGrade = 0.13;          // the grade the lengthened road is laid out for (a hair under N46's 14 %)
	double SolveSlackM = 8.0;        // the drop the grade solve may still take off at the ends (FHtsNetGradeOptions::MaxDeltaM)
	double MinExtraM = 20.0;         // a road that lacks less than this is left to the grade solve
	double RadiusM = 14.0;           // centre-line radius of the hairpins and of the quarter turns (a 6x4 turns 7.8 m on an SH: HtsHairpins)
	double LegHalfM = 26.0;          // the legs reach this far either side of the old line (tried down to MinLegHalfM)
	double MinLegHalfM = 18.0;
	double ClearM = 6.0;             // free plan room between the edges of the zigzag and any other road or junction surface
	double EndKeepM = 20.0;          // the zigzag stays this far from both ends of the road (the junctions)
	double StepM = 2.0;              // spacing of the new points
	int32 MaxHairpins = 8;
	double EdgeLo = -1.0e30, EdgeHi = 1.0e30, EdgeM = 30.0;   // the landscape square: the zigzag stays EdgeM inside it
};

struct HTSWORLDGENCORE_API FHtsSwitchbackStats
{
	int32 Steep = 0;                 // roads that lack length for their drop
	int32 Lengthened = 0;
	int32 Hairpins = 0;
	double AddedM = 0.0;
	int32 NoRoom = 0;                // steep roads where no zigzag fits
	TArray<FVector3d> NoRoomAt;      // the middle of each of them, with its uid in NoRoomUid
	TArray<int32> NoRoomUid;
	FString ToString() const { return FString::Printf(TEXT("switchbacks: %d highways too short for their drop, %d lengthened (%d hairpins, %.0f m of road added), %d without room for a zigzag"), Steep, Lengthened, Hairpins, AddedM, NoRoom); }
};

namespace HtsSwitchbacks
{
	/**
	 * The zigzag from P0 to P1 in plan: quarter turn to the left (bFirstLeft) or right of the line, Hairpins legs across it reaching LegHalf to either side, a quarter turn back; every Step metres, both ends included.
	 * The chord P0 - P1 has to be ChordFor(Hairpins, Radius) long. bOneSided: every leg on the first side, between R and LegHalf off the line (an odd number of hairpins, far and near in turn; the near ones touch the line): for a road with a neighbour close on the other side (SH 10 runs 15 m beside SH 11370 above Haldwani).
	 */
	HTSWORLDGENCORE_API TArray<FVector2d> Zigzag(const FVector2d& P0, const FVector2d& P1, int32 Hairpins, double LegHalf, double Radius, double Step, bool bFirstLeft, bool bOneSided = false);
	HTSWORLDGENCORE_API double ChordFor(int32 Hairpins, double Radius);
	/** Plan length of that zigzag. */
	HTSWORLDGENCORE_API double LengthOf(int32 Hairpins, double LegHalf, double Radius, bool bOneSided = false);
	/** The stage. Returns the roads lengthened. */
	HTSWORLDGENCORE_API int32 Lengthen(FHtsRoadNetwork& Net, const FHtsSwitchbackOptions& Options, FHtsSwitchbackStats& Stats);
}
