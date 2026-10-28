#pragma once

#include "CoreMinimal.h"
#include "HtsRoadNetwork.h"

/**
 * Hairpins the player's truck cannot turn (producer, 2026-10-28, "fix everything": a 6x4 stuck at 1 km/h in the apex of a Kathgodam - Nainital switchback, the lower road hard against the retaining wall of the upper one).
 * A hairpin is a stretch of road that turns by MinTurnDeg or more within WithinM, on one road or across a joint of two roads. Its radius is the tightest over a truck length (WindowM: heading change / length),
 * its centre lies that radius inside the tightest station. The truck's swept path at full lock (FHtsTruckSweep) has to lie inside the road surface (carriageway + shoulders) with a margin on both edges;
 * what it lacks on the outer edge is what the apex has to be widened by. Real practice widens the apex (IRC:52 hill roads: roadway at the apex of a hairpin wider than on the open road; the 1.5-3 m of the main chat's order).
 * Another road at another level (a retaining wall or a drop at its edge) beside the outer edge limits that widening: the room left there decides whether widening is enough or the leg has to move.
 */
struct HTSWORLDGENCORE_API FHtsTruckSweep
{
	double InnerRadiusM = 11.5;      // the inner rear wheel at full lock (the main chat, 2026-10-28, until the physics session gives the Tahr's own figures)
	double WidthM = 2.5;
	double FrontM = 6.2;             // front bumper to the centre of the tandem (8.5 m long, 2.3 m of it behind the tandem centre: design value)
	double MarginM = 0.3;            // kept free on both edges

	/** The outer front corner when the inner side runs on radius Inner. */
	double OuterAt(double Inner) const { return FMath::Sqrt(FMath::Square(Inner + WidthM) + FMath::Square(FrontM)); }
	/** Metres the outer edge of a bend of centre-line radius Rc and half width H (carriageway + shoulder) lacks for the truck (0: it fits). The truck runs as wide as the inner edge lets it, never tighter than its lock. */
	double OuterNeed(double Rc, double H) const
	{
		const double Inner = FMath::Max(InnerRadiusM, Rc - H + MarginM);
		return FMath::Max(0.0, OuterAt(Inner) + MarginM - (Rc + H));
	}
};

struct HTSWORLDGENCORE_API FHtsHairpinOptions
{
	double MinTurnDeg = 120.0;       // a hairpin turns at least this much ...
	double WithinM = 60.0;           // ... within this length of road
	double WindowM = 8.0;            // the radius is measured over this length (a truck length)
	double SampleM = 1.0;
	double LegM = 30.0;              // the legs: this much road before and after the turn
	double LevelDz = 1.0;            // another road this much above or below is at another level (a wall or a drop between)
	double WallM = 2.7;              // kept between the widened edge's earthwork and a road at another level: the verge of the apron (2.2 m, the carve's DrainM) and a wall (0.5 m) ...
	double FillRun = 1.8, CutRun = 0.8;  // ... beyond the run of the fill face down to a lower road (1.8 m per metre) or the cut face up to a higher one (0.8 m per metre): the carve's FillSlope / CutSlope (rb3 / rb4: aprons whose faces reached a stacked leg buried or lifted it)
	double MaxApexM = 3.0;           // the most an apex is widened (main chat 2026-10-28: 1.5-3 m, as on NH / SH) ...
	double MaxApexMainM = 9.0;       // ... and on a numbered road (NH / SH / MDR, class 0-2) a turning apron up to this where the room allows: a highway the truck cannot pass is worse (D-HP1: 66 of the 85 too tight main-road hairpins of rb2 had the room)
	double ApexCap(int32 Cls) const { return Cls <= 2 ? FMath::Max(MaxApexM, MaxApexMainM) : MaxApexM; }
	int32 MaxCls = 4;                // the roads a truck drives (tracks apart)
	FHtsTruckSweep Truck;
};

enum class EHtsHairpinVerdict : uint8
{
	Fits,                            // the truck turns it as it is
	Widen,                           // it fits once the apex is widened by Need (at most ApexCap, and the room beside it allows it)
	Blocked,                         // another road at another level stands closer to the outer edge than the widening needs: that leg has to move
	TooTight,                        // the apex would need more than ApexCap: the bend has to open
};

struct HTSWORLDGENCORE_API FHtsHairpin
{
	int32 Road = -1;                 // uid of the road at the tightest station
	int32 Cls = 0;
	FString Ref;
	FVector3d Apex = FVector3d::ZeroVector;   // the middle of the turn (half its heading change behind it)
	FVector3d Tight = FVector3d::ZeroVector;  // the tightest station (where the radius is measured)
	FVector2d Centre = FVector2d::ZeroVector;
	double TurnDeg = 0.0;
	double RadiusM = 0.0;            // centre line
	double HalfM = 0.0;              // carriageway + shoulder
	double NeedM = 0.0;              // the outer edge lacks this much for the truck (on the plain road)
	double WidenedM = 0.0;           // the apex widening already on the road there (FHtsRoad::Apexes): the verdict is about what is still lacking
	double RoomM = 1e9;              // plan room beyond the outer edge before the earthwork of a widening would reach another road at another level (its face run to that road's height taken off; 1e9: none near)
	double RoomSameM = 1e9;          // ... and before another road or junction surface at the same level (the apex is not laid over it: two surfaces would fight)
	double LegGapM = 1e9;            // plan gap between the surfaces of the two legs (1e9: not measured, a leg is too short)
	double LegDzM = 0.0;             // height difference of the legs where they are closest
	EHtsHairpinVerdict Verdict = EHtsHairpinVerdict::Fits;
};

namespace HtsHairpins
{
	HTSWORLDGENCORE_API const TCHAR* VerdictName(EHtsHairpinVerdict V);
	/** Every hairpin of the truck roads of the network, measured against the truck (one record per hairpin, also where a joint of two roads lies in the turn). */
	HTSWORLDGENCORE_API TArray<FHtsHairpin> Find(const FHtsRoadNetwork& Net, const FHtsHairpinOptions& Options = FHtsHairpinOptions());
	/**
	 * The stage: every hairpin the truck does not fit gets its apex widened on the outer side (FHtsApex on every road that runs through the turn) by what it lacks, at most the ApexCap of its class (3 m, 9 m on numbered roads) and never closer than WallM
	 * to another road at another level (a blocked or too tight hairpin is widened as far as that goes and stays on the list). Apexes set before are replaced. Returns the hairpins widened.
	 */
	HTSWORLDGENCORE_API int32 WidenApexes(FHtsRoadNetwork& Net, const FHtsHairpinOptions& Options = FHtsHairpinOptions());
	/** CSV, one line per hairpin. */
	HTSWORLDGENCORE_API FString ToCsv(const TArray<FHtsHairpin>& Hairpins);
}
