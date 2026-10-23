#pragma once

#include "CoreMinimal.h"
#include "HtsCarver.h"
#include "HtsHeightField.h"
#include "HtsRoadNetwork.h"

/**
 * Loose road ends: a road that stops a few metres short of the side of another road becomes a T junction on it (the other road is split there), and two main roads (or lanes) whose ends
 * face each other are joined by a new piece. Both are gaps of the data that the producer sees as "road goes nowhere / highway cut in two".
 */
struct HTSWORLDGENCORE_API FHtsSnapOptions
{
	bool bEnabled = true;
	bool bSides = true;              // a free end joins the side / end of the road it points at
	bool bFacing = true;             // two free ends that face each other get a connecting piece
	double SideM = 12.0;             // a free end this close to the side of another road joins it
	double OnRoadM = 1.5;            // ... whatever the angle when it lies this close
	double MaxAngleDeg = 55.0;       // the road has to head towards the other road
	double MaxDz = 3.0;              // and be at its level (a road passing over or under stays a crossing)
	double EndSnapM = 5.0;           // foot point this close to an end of the other road: join that end instead of splitting
	double FacingMainM = 45.0;       // free ends of two roads of class 0-2 that face each other closer than this are joined
	double FacingLaneM = 14.0;       // class 3
	double FacingTrackM = 8.0;       // class 4 and 5
	double FacingDeg = 40.0;
	double FacingDz = 3.5;
};

struct HTSWORLDGENCORE_API FHtsSnapStats
{
	int32 FreeEnds = 0;
	int32 Snapped = 0;               // joined to the side of another road (the road was split)
	int32 EndSnapped = 0;            // joined to an end of another road
	int32 Bridged = 0;               // facing ends joined by a new piece
	int32 FacingFree = 0, FacingCandidates = 0, FacingCrossed = 0;
	FString ToString() const { return FString::Printf(TEXT("%d free ends: %d joined to a road side, %d to a road end, %d facing pairs bridged (%d free ends in the facing step, %d candidate pairs, %d rejected because the piece would cross a road)"), FreeEnds, Snapped, EndSnapped, Bridged, FacingFree, FacingCandidates, FacingCrossed); }
};

/**
 * Where a road may end (producer, 2026-10-22: "many roads go till the end and then they go nowhere"): inside a place of the map (a village, a hamlet, a farm: the buildings stage sets houses down there)
 * or at the border of the landscape (the data stops there; the road ends in a barrier). A road end anywhere else leads nowhere.
 */
struct HTSWORLDGENCORE_API FHtsDestinations
{
	struct FItem { float X = 0.f, Y = 0.f, R = 0.f; };
	TArray<FItem> Items;
	double EdgeLo = -1.0e30, EdgeHi = 1.0e30;     // the landscape square; an end within EdgeM of its border is a destination
	double EdgeM = 40.0;
	/** Radius of the place type (city 450 m ... isolated dwelling 50 m). */
	static double RadiusOfType(const FString& Type);
	void Add(double X, double Y, double R) { FItem I; I.X = static_cast<float>(X); I.Y = static_cast<float>(Y); I.R = static_cast<float>(R); Items.Add(I); bBuilt = false; }
	void Build();
	bool Contains(double X, double Y) const;
	bool IsEmpty() const { return Items.Num() == 0 && EdgeLo < -1.0e29; }
private:
	bool bBuilt = false;
	double Cell = 256.0;
	TMap<FIntPoint, TArray<int32>> Grid;
	double MaxR = 0.0;
};

/**
 * Dead ends that are no roads: a piece that hangs on a node with a free end (a hook, a spur of a few metres, the rest of a cut road) is removed; so is a small island. Nothing that carries
 * a bridge or a tunnel is touched. Repeated, because removing a spur may leave a new one.
 */
struct HTSWORLDGENCORE_API FHtsStubOptions
{
	bool bEnabled = true;
	double MaxM[6] = { 40.0, 40.0, 40.0, 60.0, 60.0, 60.0 };      // longest spur that is removed, by road class
	double MaxDeckM = 220.0;         // a bridge or tunnel that hangs on a node with a free end (a bridge to nowhere) is removed when shorter than this
	double IslandFactor = 1.5;       // an island (both ends free) is removed when shorter than this times the limit
	int32 Passes = 4;
	bool bDecksOnly = false;         // the late pass after the decks are made: only bridges and tunnels that lead nowhere are removed ...
	bool bKeepMainDecks = false;     // true: the decks of trunk and state highways (class 0-1) stay and are reported (N07); default false: a deck in mid-air is the worse picture, the road ends before it
	// roads that lead nowhere: with Keep set, a road whose free end lies outside every destination is removed when it is shorter than LostMaxM (what hangs on it goes with it, pass by pass);
	// an end inside a destination is a real dead end (a turning area, for a highway also a barrier) and stays
	const FHtsDestinations* Keep = nullptr;
	double LostMaxM[6] = { 1200.0, 1200.0, 1200.0, 1200.0, 1200.0, 1200.0 };
	double LostIslandM = 3000.0;     // a road that is connected to nothing at both ends (no destination at either) is no road of the network, however long
	// producer, 2026-10-23: "keep all the roads, no need to remove anything". false (default): nothing is deleted - the pass only finds the spurs, islands, roads that lead nowhere and decks that hang at a free end
	// and counts them (FHtsStubStats::Kept*); they stay in the network, the late links try to join them and the mesher gives every free end its turning area. true: the old behaviour (the bench uses it to test the counting).
	bool bRemove = false;
};

struct HTSWORLDGENCORE_API FHtsStubStats
{
	int32 Roads = 0;
	double Metres = 0.0;
	int32 LostRoads = 0;             // ... of which led nowhere (outside every destination)
	double LostMetres = 0.0;
	int32 KeptRoads = 0;             // roads the pass would have removed and kept (bRemove = false): spurs, islands, roads that lead nowhere, decks at a free end
	double KeptMetres = 0.0;
	int32 KeptLostRoads = 0;         // ... of which lead nowhere (outside every destination)
	double KeptLostMetres = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d dead-end spurs and islands removed (%.0f m), %d of them led nowhere (%.0f m); kept: %d (%.0f m), %d of them lead nowhere (%.0f m)"), Roads, Metres, LostRoads, LostMetres, KeptRoads, KeptMetres, KeptLostRoads, KeptLostMetres); }
};

/**
 * A bridge that ends in the open (producer, 2026-10-23: "keep all the roads, no need to remove anything"): the road beyond it is missing in the data, or it was a spur that the old pass removed and a deck was left hanging
 * on it. The deck is not removed: it gets a road of its own beyond its end, ExtendM long in the direction the deck leaves, following the natural ground (grade limited) from the height of the deck end; the new
 * end gets its turning area like any dead end. Nothing is added where another road lies within ClearM of the new piece (the end stays and acceptance test N07 reports it). Tunnels are left alone (a tunnel end
 * under the hill is closed by its end wall).
 */
struct HTSWORLDGENCORE_API FHtsDeckEndOptions
{
	bool bEnabled = true;
	double ExtendM = 30.0;
	double ShortM = 16.0;            // when the long piece is blocked a shorter one is tried
	double StepM = 5.0;
	double MaxGrade = 0.12;          // the piece follows the ground but climbs or falls at most this much per metre
	double ClearM = 8.0;
	const FHtsHeightField* Ground = nullptr;   // natural ground (null: the piece stays at the height of the deck end)
};

struct HTSWORLDGENCORE_API FHtsDeckEndStats
{
	int32 FreeEnds = 0;
	int32 Extended = 0;
	int32 Blocked = 0;
	double Metres = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d deck ends without a road: %d got one (%.0f m), %d blocked by another road"), FreeEnds, Extended, Metres, Blocked); }
};

/** A road end that is free (no other road, no junction) and what it is: at a destination, or leading nowhere (with the length of the road that hangs on it). */
struct HTSWORLDGENCORE_API FHtsLostEnd
{
	int32 Uid = -1;
	int32 Side = 0;
	int32 Cls = 0;
	FVector3d P = FVector3d::ZeroVector;
	double RoadM = 0.0;
	bool bDestination = false;
	bool bDeck = false;
};

/** A road that lies (almost) completely on a wider or equal road of the same or a better class is a duplicate of the data (a single carriageway left next to the merged dual one): dropped. */
struct HTSWORLDGENCORE_API FHtsDuplicateOptions
{
	bool bEnabled = true;
	double TolM = 1.4;               // a sample of the road counts as covered when the other road is this close
	double MinCover = 0.8;           // share of the road that has to be covered
};

/**
 * Topology repair: the junction table of the pipeline does not cover every place where roads meet (micro roads of 1-3 m, class changes cut out of a highway, several road ends within a few metres
 * that have no record). Road ends that lie within SnapM of each other (and the arms of one pipeline junction) become one node; tiny roads between two ends of a tight node are contracted away;
 * every node with two or more arms gets a junction record (the pipeline's one when it has it).
 */
struct HTSWORLDGENCORE_API FHtsTopologyOptions
{
	bool bEnabled = true;
	double SnapM = 3.5;              // road ends closer than this are one node
	double SnapDiameterM = 14.0;     // ... as long as the node stays at most this wide (a chain of small pieces must not grow into one huge node)
	double MicroM = 6.0;             // roads shorter than this are contracted when their two ends are in one tight node
	double ContractMaxM = 14.0;      // ... and the node stays at most this wide
	bool bCoincidentEnds = false;    // opt-in (-CoincidentJoin): a road end that lies on an end of a node (within 0.5 m) joins that node whatever its width (it adds no width; the limit above is for chains of pieces). Off: it changes the whole map (register row I63)
};

struct HTSWORLDGENCORE_API FHtsTopologyStats
{
	int32 Nodes = 0;                 // nodes with two or more arms
	int32 Snapped = 0;               // road-end pairs joined by distance
	int32 Contracted = 0;            // micro roads removed
	int32 Invalid = 0;               // roads without a course
	int32 Created = 0;               // nodes that had no junction record
	int32 BigNodes = 0;              // nodes with five or more arms
	FString ToString() const
	{
		return FString::Printf(TEXT("%d nodes (%d without a record, %d with 5+ arms), %d road-end pairs snapped, %d micro roads contracted, %d roads without a course"), Nodes, Created, BigNodes, Snapped, Contracted, Invalid);
	}
};

/** A short road between two junctions that sit close together is no road: both junctions become one (the road is dropped). */
struct HTSWORLDGENCORE_API FHtsCollapseOptions
{
	bool bEnabled = true;
	double MaxRoadM = 20.0;          // longest connecting road that is swallowed
	double MaxNodeM = 16.0;          // farthest the two junction centres may be apart
	const TSet<int32>* OnlyUids = nullptr;   // set: collapse exactly these roads (the short-gap rule chose them) and none by the two limits above
};

struct HTSWORLDGENCORE_API FHtsCollapseStats
{
	int32 Roads = 0;                 // connector roads dropped
	int32 Junctions = 0;             // junctions that were merged into another one
	FString ToString() const { return FString::Printf(TEXT("%d connector roads dropped, %d junctions merged"), Roads, Junctions); }
};

/** A node where exactly two roads of the same kind meet at a gentle angle is not a junction: one road runs through it on a smooth curve. */
struct HTSWORLDGENCORE_API FHtsMergeOptions
{
	bool bEnabled = true;
	double MinInteriorDeg = 90.0;    // arms that leave the node at less than this angle to each other stay a junction pad (hairpins)
	double MaxWidthDiff = 0.6;
	double MaxGapM = 40.0;           // the two road ends are at most this far apart
	double MaxDz = 3.0;
	double MinMargin = 7.0;          // road on each side of the node that is re-drawn through the bend (more on wide roads)
	double MaxMargin = 14.0;
	double TangentScale = 1.1;       // Hermite tangent length / chord
	bool bFillets = true;            // a sharp corner between two roads of one kind becomes a rounded turn (hairpin) instead of a junction pad
	double FilletRadiusPerHalf = 1.6;   // target radius of the turn, in half road widths (kerb to kerb)
	double FilletMinPerHalf = 1.2;      // smallest radius that keeps the full width on the inside of the turn
	double FilletMinM = 4.5;            // ... and never tighter than this
};

/**
 * Bends tighter than a truck can turn. The real map is squeezed about 19 times into the game, the roads keep their real width: every real bend arrives as a corner of two or three metres radius.
 * The opener smooths the centre line only where its radius is under the target (the target is the larger of the class radius and PerHalf half widths), with a limit on how far a point may move;
 * the ends of a road (pads) stay, so every junction record stays valid. Roads that are fine are not touched at all.
 */
struct HTSWORLDGENCORE_API FHtsBendOptions
{
	bool bEnabled = true;
	double MinRadiusM[6] = { 9.0, 9.0, 8.5, 8.0, 7.0, 6.0 };   // the tightest bend of the centre line, by class (a 6x4 truck turns in about 8 m on the outer front wheel)
	double PerHalf = 1.25;           // ... and never tighter than this many half widths of the strip (carriageway and shoulder): the fold guard of the strip narrows the road below 1.18 of them (acceptance tests N12, N19)
	double SpacingM = 2.0;           // the road is resampled to this spacing while it is smoothed
	double EndKeepM = 6.0;           // the first and last metres of a road stay where they are (the junction surface lies there)
	double MaxShiftM = 12.0;         // no point moves farther than this from its place in the data (6 m left 171 hairpins, 12 m leaves 110)
	double MaxShiftMainM = 20.0;     // ... on the numbered roads (NH / SH / MDR): the heavy truck must pass every one of them, 202 roads were still tight at 12 m (driving's lane drive: 179 of 227 recoveries were bends under 9 m)
	int32 MaxPasses = 400;
	double SimplifyM = 0.03;         // afterwards points that lie within this of the line through their neighbours are dropped
	double MaxSegM = 6.0;            // ... but no segment gets longer than this (the strip's spline swings out beside a long segment)
};

struct HTSWORLDGENCORE_API FHtsBendStats
{
	int32 Roads = 0;                 // roads looked at (no bridges or tunnels)
	int32 Tight = 0;                 // of them with a bend under the target
	int32 Opened = 0;                // opened completely
	int32 StillTight = 0;            // moved as far as the limit allows and still under 0.9 x the target (hairpins whose legs are too close)
	int32 Reverted = 0;              // left as the data has it because the opened line would have crossed another road
	int64 Moved = 0;                 // points moved by more than 5 cm
	double MaxShiftM = 0.0;
	FString ToString() const
	{
		return FString::Printf(TEXT("bends: %d roads looked at, %d with a bend tighter than a truck turns, %d opened, %d still tight at the shift limit, %d left alone because they would have crossed a road; %lld points moved, the most by %.1f m"), Roads, Tight, Opened, StillTight, Reverted, Moved, MaxShiftM);
	}
};

/**
 * Joints whose two road ends lie far apart. A link or a collapsed short road makes a two-arm junction between ends that stay where they were (up to 76 m on the Uttarakhand map). A junction surface
 * covers up to about 20 m of that and looks like a floating slab beyond; a road of its own between the two ends is what the carve, the lane graph and the driver need. The op adds that road
 * (class of the better arm, width of the wider, straight, height interpolated) and drops the junction record; the topology repair that follows makes the two new nodes.
 */
struct HTSWORLDGENCORE_API FHtsJointGapOptions
{
	bool bEnabled = true;
	double MinGapM = 20.0;           // up to this the junction surface covers the gap
	double MaxGapM = 120.0;
	double SpacingM = 4.0;
};

/**
 * Climbs a truck cannot make. The height profile of the data (and of the links) has stretches of 30 % and more inside roads whose whole climb is modest (the autopilot drive of 2026-10-22 stopped a
 * 12.7 t KrAZ on NH 109 at 31-34 %). Inside every road that has a stretch steeper than TriggerGrade the profile is pressed down to LimitGrade, the two ends stay (they belong to the junctions),
 * and a road whose whole climb cannot be made within the limit, or that would have to move more than MaxDeltaM, is left as it is.
 */
struct HTSWORLDGENCORE_API FHtsGradeOptions
{
	bool bEnabled = true;
	double TriggerGrade = 0.22;      // a stretch steeper than this (over at least 2 m) makes the road a candidate
	double LimitGrade = 0.20;        // the profile is pressed down to this grade
	double MaxDeltaM = 8.0;          // no point moves farther than this in height
	int32 Sweeps = 400;
};

struct HTSWORLDGENCORE_API FHtsGradeStats
{
	int32 Candidates = 0;            // roads with a stretch over the trigger grade
	int32 Relaxed = 0;               // of them re-profiled
	int32 TooSteep = 0;              // left alone: the climb between the two ends is more than the limit allows
	int32 TooFar = 0;                // left alone: a point would move more than MaxDeltaM
	double MaxDeltaM = 0.0;
	FString ToString() const
	{
		return FString::Printf(TEXT("grades: %d roads with a stretch over the trigger grade, %d re-profiled (the most by %.1f m), %d left (the climb between their ends is too much), %d left (would move too far)"), Candidates, Relaxed, MaxDeltaM, TooSteep, TooFar);
	}
};

struct HTSWORLDGENCORE_API FHtsMergeStats
{
	int32 TwoArm = 0;                // junctions with exactly two arms
	int32 Merged = 0;                // of them turned into a through road
	int32 Chains = 0;                // roads that were built from two or more
	int32 Fillets = 0;               // sharp corners turned into rounded turns
	int32 OtherClass = 0, Structure = 0, TooSharp = 0, Facing = 0, TooFar = 0, Curve = 0, Other = 0;
	FString ToString() const
	{
		return FString::Printf(TEXT("%d two-arm nodes: %d merged into %d through roads; kept as pads: %d other class, %d bridge/tunnel, %d too sharp, %d facing away, %d too far/high, %d curve too tight, %d other"),
			TwoArm, Merged, Chains, OtherClass, Structure, TooSharp, Facing, TooFar, Curve, Other);
	}
};

struct FHtsDestinations;

/**
 * Road ends that lead nowhere (producer: "road ends at nowhere"): a free end joins the side of a road it can reach with a sane grade by a new piece of its own class and width.
 * What cannot be joined stays a dead end: a short one is removed (DropDeadEndStubs), the others get a turning area (a pad with one arm, built by the mesher).
 */
struct HTSWORLDGENCORE_API FHtsLinkOptions
{
	bool bEnabled = true;
	double ReachM[6] = { 200.0, 200.0, 140.0, 70.0, 50.0, 50.0 };   // how far a free end looks for a road to join, by class
	double MaxGrade[6] = { 0.16, 0.16, 0.16, 0.13, 0.14, 0.14 };      // steepest link (height difference over length): a highway that ends in the open is worse than a short steep link (50 of 141 main road ends were 'too steep' at 11 %)
	double MaxAngleDeg = 80.0;       // the link may turn away from the direction of the road by this much
	double EndSnapM = 5.0;           // a foot point this close to an end of the other road joins that end
	double RefReachM = 200.0;        // a free end of a highway (class 0-2 with a ref) looks this far for a road of its OWN ref ...
	double RefMaxGrade = 0.30;       // ... and takes a link this steep to it (the NH109 above Kathgodam needs 25 % over 120 m to reach its other half: a highway that ends in the open is worse than a steep one)
	bool bDeckEnds = true;           // a bridge or tunnel that ends in the open links to a road like any free end: the link is a new plain road that starts at the end of the deck (the deck is never lengthened)
	double DeckReachM = 70.0;        // a deck end looks at least this far (the road beyond a tunnel under a ridge is a few dozen metres off)
	bool bOnlyDecks = false;         // the late pass after the decks of the stacking, water and OSM steps: only bridge and tunnel ends are looked at
	bool bRefuseAnyCrossing = false; // ... and a link that crosses another road at ANY height is refused (the plain link leaves a crossing at another level to the stacking step, which has run already)
	const FHtsCarveInputs* Water = nullptr;   // ... and, with Water set, one that crosses a river or runs into a lake (the water crossings are decked already, nothing builds a deck for the link)
	int32 Passes = 3;
	const FHtsDestinations* SkipDestinations = nullptr;   // the late pass: an end inside a destination (a village lane that stops among the houses) is no dead end that leads nowhere, it is not joined
	const FHtsHeightField* Ground = nullptr;   // natural ground: a link keeps the height over the ground that the two roads it joins have at their ends (a straight ramp would cut through hills and float over valleys)
};

/**
 * Broken highways: two free ends of ONE highway (the same ref, class 0-2) that lie within reach of each other are joined by a piece of the highway, whatever the heading and a steeper grade than a link
 * to the side of a road may have. The 1:19 squeeze puts 1,700 real metres of switchbacks into 77 m where the router found no path, the data's pieces end up on two levels with a gap between them, and the
 * cleaning removes what is left as a remnant: the NH109 above Kathgodam (the road of the showcase) ended in the open twice. A highway that climbs 20-30 % for 80 m is a better road than one that ends.
 */
struct HTSWORLDGENCORE_API FHtsRefLinkOptions
{
	bool bEnabled = true;
	double ReachM = 170.0;           // how far apart two free ends of one highway may be
	double MaxGrade = 0.32;          // steepest link (height difference over plan distance)
	double MaxAngleDeg = 115.0;      // each end must point within this of the other end (a hairpin turns the road back on itself)
	double MaxLevelGapM = 8.0;       // the link is refused where it passes another road within 12 m at a height this different (the carve could not hold both)
	const FHtsHeightField* Ground = nullptr;   // natural ground: the link follows the lie of the land between the two end heights
};

struct HTSWORLDGENCORE_API FHtsRefLinkStats
{
	int32 FreeEnds = 0, Linked = 0, NoPartner = 0, TooSteep = 0, BadAngle = 0, LevelConflict = 0;
	double Metres = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d free highway ends, %d joined to the other end of their highway (%.0f m of new road); no partner in reach %d, too steep %d, pointing away %d, over another road %d"), FreeEnds, Linked, Metres, NoPartner, TooSteep, BadAngle, LevelConflict); }
};

/** A road end that is still free after the link step, and why it could not be joined. */
struct HTSWORLDGENCORE_API FHtsEndNote
{
	int32 Uid = -1;
	int32 Side = 0;
	FVector3d Pos = FVector3d::ZeroVector;
	int32 Cls = 0;
	FString Reason;
};

struct HTSWORLDGENCORE_API FHtsLinkStats
{
	int32 FreeEnds = 0, Linked = 0, RefLinked = 0, NoTarget = 0, TooSteep = 0, Crossed = 0, DeckLinked = 0;
	double Metres = 0.0;
	TArray<FHtsEndNote> Notes;
	FString ToString() const { return FString::Printf(TEXT("%d free ends, %d linked to a road (%.0f m of new road, %d of them to a road of their own ref beyond the plain reach or grade); attempts without a road in reach %d, too steep %d, would cross a road %d; bridge or tunnel ends linked %d"), FreeEnds, Linked, Metres, RefLinked, NoTarget, TooSteep, Crossed, DeckLinked); }
};

/**
 * Road widths for a truck (producer, 2026-10-20: "the brown roads are a little narrow for a truck", later "barely one truck can fit, we want at least two trucks to fit, at least very close, but not very wide roads,
 * and a slider to widen them"): the data carries the real widths of single-lane village roads (3.0 m), a KrAZ is 2.65 m wide.
 * The carriageway of every single road is at least WantM(class); the carve, the strips and the pads all read the width from the network, so one table moves all of them.
 * Scale is the slider: 1.0 = the table, 1.2 = every minimum 20 % wider. Two trucks pass when carriageway and paved shoulders together are TwoTrucksM() wide.
 */
struct HTSWORLDGENCORE_API FHtsWidthOptions
{
	bool bEnabled = true;
	double Scale = 1.0;                                               // the width slider: every minimum of the table times this
	double ExtraM = 0.0;                                              // ... plus this many metres on every carriageway
	double MinM[6] = { 7.2, 6.6, 6.0, 5.6, 5.4, 4.4 };               // carriageway by class (shoulders come on top); a track (class 5) is one lane wide
	double TruckM = 2.65;                                             // the widest truck on the roads (KrAZ)
	double PassGapM = 0.10;                                           // two trucks that meet pass with this much room in all: a very close pass

	double WantM(int32 Cls) const { return FMath::Max(MinM[FMath::Clamp(Cls, 0, 5)] * Scale + ExtraM, 2.0); }
	double TwoTrucksM() const { return 2.0 * TruckM + PassGapM; }
};

/**
 * Stacked road legs: where a road runs over another one (a hairpin whose legs the 1:19 squeeze put on top of each other, a crossing) the ground cannot carry both: the carve buries the lower
 * leg or leaves the upper one in the air. The upper leg becomes a viaduct deck over the stretch (padded by its abutments), the lower leg stays on the ground.
 */
struct HTSWORLDGENCORE_API FHtsStackOptions
{
	bool bEnabled = true;
	double MinDz = 2.0;              // the upper road is at least this much above the lower one
	double ClearM = 2.0;             // plan distance beyond the two half widths that still counts as a conflict
	double PerMetreDz = 0.6;         // ... grows with the height difference (the slopes need room)
	double JunctionM = 22.0;         // no conflict is looked for this close to a junction (pads blend the heights)
	double SameRoadArcM = 45.0;      // two parts of one road conflict only when they are this far apart along it
	double PadM = 10.0;              // the deck starts / ends this far beyond the conflict (abutments)
	double MergeGapM = 14.0;         // two conflict stretches this close become one deck
	double MinDeckM = 26.0;          // shorter decks are not made (and a deck is never shorter than the junction collapse limit)
};

struct HTSWORLDGENCORE_API FHtsStackStats
{
	int32 Widened = 0;               // roads made wider
	int32 Flagged = 0;               // roads that have a conflict stretch
	int32 Decks = 0;                 // decks made
	double DeckMetres = 0.0;
	int32 TailsCut = 0;              // dead-end minor roads whose free end lay over another road: the tail was cut off instead of bridging into the air
	FString ToString() const { return FString::Printf(TEXT("%d roads widened; %d roads lie over another one, %d viaduct decks made (%.0f m), %d dead-end tails cut"), Widened, Flagged, Decks, DeckMetres, TailsCut); }
};

/**
 * Clearance under decks (the producer's rule "nothing solid in a lane", acceptance N23): where a deck runs over another road or a junction surface with less than ClearM between its surface and the road below
 * (a truck is 3.4 m high, the deck 0.9 m thick: the stacked legs of a hairpin and the crossings of the data are often only 1 to 3 m apart in height, a truck would drive into the deck), the deck is lifted.
 * The lift fades out along the deck by at most MaxGrade; an end that meets other roads may keep EndLiftM of it (the roads follow: ReconcileStructureHeights); the decks of one viaduct that meet at a node keep one height.
 */
struct HTSWORLDGENCORE_API FHtsClearanceOptions
{
	bool bEnabled = false;            // OFF by default (register I98): on the Uttarakhand map it lifted 50 decks (up to 3.4 m), cleared 8 of the 182 blocked lane samples and made 20 new defects (steps of 3 to 4 m at the deck ends, 8 spots floating, 4 pads buried); the clearance test N28 measures without it (switch -Clearance turns it on)
	double ClearM = 4.7;             // the deck surface is at least this far above the road under it: 3.4 m truck + 0.9 m deck + 0.4 m margin
	double MinDz = 1.0;              // a deck less than this above another road is a crossing at one height (the crossing repair makes a junction of it), not an overpass
	double MaxLiftM = 4.0;           // the most a deck is raised
	double MaxGrade = 0.06;          // the lift fades out at most this steeply along the deck
	double EndLiftM = 2.0;           // the lift an end of a deck may keep where it meets ground roads
	double ReachM = 1.0;             // plan distance beyond the two half widths that still counts as "under" (the lane box of a truck is wider than the lane line)
	double SameRoadArcM = 45.0;      // two parts of one road conflict only when they are this far apart along it (a hairpin)
	double JunctionM = 22.0;         // two roads that meet at a junction this close to the place are not looked at (they join, they do not cross)
};

struct HTSWORLDGENCORE_API FHtsClearanceStats
{
	int32 Decks = 0;                 // decks lifted
	int32 Short = 0;                 // decks that could not be lifted as far as needed (an end too close to the crossing)
	double MaxLiftM = 0.0;
	double LiftedM = 0.0;            // metres of deck that were raised
	TArray<FVector3d> ShortAt;          // where a deck still lacks room (the worst sample of each), and the uid of its road
	TArray<int32> ShortUid;
	FString ToString() const { return FString::Printf(TEXT("%d decks lifted (up to %.1f m, %.0f m of deck), %d could not be lifted as far as needed"), Decks, MaxLiftM, LiftedM, Short); }
};

/**
 * Roads that do not lie on the carved ground: a stretch of road more than FloatM above the ground (a gorge the fill face cannot follow) becomes a viaduct deck (padded by its abutments); the floating tail of a dead end is cut
 * back to where the ground is. Needs the carved ground, so it runs after the first carve; the generator then carves again.
 */
struct HTSWORLDGENCORE_API FHtsGroundRepairOptions
{
	bool bEnabled = true;
	double FloatM = 4.0;             // the surface is this far above the carved ground
	double MinRunM = 10.0;           // shorter stretches are left (a bump)
	double MergeGapM = 8.0;
	double PadM = 8.0;               // the deck starts / ends this far beyond the floating stretch
	double MinDeckM = 26.0;
	double JunctionM = 14.0;         // a stretch this close to a junction is left (the pad blends the heights)
	double MinKeepM = 8.0;           // a road shorter than this after the cut is dropped
};

struct HTSWORLDGENCORE_API FHtsRepairNote
{
	int32 Uid = -1;
	FVector3d Pos = FVector3d::ZeroVector;
	FString What;                    // "viaduct", "tail cut", "left"
	FString Reason;
	double Metres = 0.0;
};

struct HTSWORLDGENCORE_API FHtsGroundRepairStats
{
	int32 Decks = 0, Trimmed = 0, Dropped = 0, Left = 0;
	double DeckMetres = 0.0, TrimmedMetres = 0.0;
	TArray<FHtsRepairNote> Notes;
	FString ToString() const { return FString::Printf(TEXT("%d viaduct decks over floating stretches (%.0f m), %d dead-end tails cut back (%.0f m), %d roads dropped, %d floating stretches left (near a junction)"), Decks, DeckMetres, Trimmed, TrimmedMetres, Dropped, Left); }
};

/**
 * Embankments that would bury a valley: a ground road that stands more than FillM above the natural ground for MinRunM or more becomes a viaduct deck (the ground stays, whatever lies in the valley - another road,
 * a river - is not buried). Needs the natural ground, so the generator runs it before the first carve. (Uttarakhand data: a highway crossing a 17 m gorge on a 20 m bridge with 17 m embankments at both ends buried the
 * district road below it.) Dead-end minor roads whose free end lies on such a fill are cut back instead (a bridge would end in the air).
 */
struct HTSWORLDGENCORE_API FHtsFillOptions
{
	bool bEnabled = true;
	double FillM = 8.0;              // main, state and district roads
	double FillMinorM = 10.0;        // village roads, lanes and tracks
	double MinRunM = 12.0;           // shorter fills are left (a bump)
	double MergeGapM = 16.0;         // two fills this close become one deck
	double PadM = 6.0;               // the deck starts / ends this far beyond the deep fill (abutments)
	double MinDeckM = 20.0;
	double MinKeepM = 12.0;          // a road shorter than this after a tail cut is dropped
};

struct HTSWORLDGENCORE_API FHtsFillStats
{
	int32 Roads = 0, Decks = 0, TailsCut = 0;
	double DeckMetres = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d roads stand on deep embankments, %d viaduct decks made (%.0f m), %d dead-end tails cut"), Roads, Decks, DeckMetres, TailsCut); }
};

/** What the generator found wrong in the data it was given, and what it did about it (the data is never trusted: producer, 2026-10-20: think from a customer, how will the plugin react). */
struct HTSWORLDGENCORE_API FHtsInputNote
{
	int32 Uid = -1;
	FVector3d Pos = FVector3d::ZeroVector;
	FString What;                    // "dropped", "repaired"
	FString Reason;
};

/** What the data is checked against: the landscape (a road that leaves it is cut at the border), the height profile (a point that jumps out of the course is a data error). */
struct HTSWORLDGENCORE_API FHtsSanitizeOptions
{
	double MinXY = -1.0e30, MaxXY = 1.0e30;   // the square of the landscape in game metres (a road outside is clipped or dropped)
	double MinKeepM = 6.0;                    // a road with less than this inside the landscape is dropped
	double SpikeM = 12.0;                     // a point that lies this far off the line between its two neighbours (which are not that far apart themselves) is a spike
};

struct HTSWORLDGENCORE_API FHtsSanitizeStats
{
	int32 NonFinite = 0, TooShort = 0, DuplicateIds = 0, BadArms = 0, BadFields = 0, Clipped = 0, Spikes = 0;
	TArray<FHtsInputNote> Notes;
	FString ToString() const { return FString::Printf(TEXT("%d roads with coordinates that are not numbers, %d roads without a course dropped, %d road ids that occurred twice, %d junction arms naming a missing road, %d bad class / width fields, %d roads cut at the border of the landscape, %d roads with a height spike"), NonFinite, TooShort, DuplicateIds, BadArms, BadFields, Clipped, Spikes); }
};

/** Two roads that cross at the same height without a node get one (the crossing becomes a junction); decks and crossings near a junction are left. */
struct HTSWORLDGENCORE_API FHtsCrossOptions
{
	bool bEnabled = true;
	double MaxDz = 1.5;              // heights closer than this are one level
	double JunctionM = 12.0;         // a crossing this close to the pad of a junction is left to it
	double EndM = 6.0;               // a crossing this close to a road end is left to the end snapping
};

/** How far over the water surface a road may cross a river or lake and still get a deck from MarkWaterCrossings; the acceptance test N16 looks through the same window (a road higher than this is a viaduct of the
 *  fill rule). It was 3 m: 73 roads crossed a river 3 to 13 m above the water on an embankment with no deck and no test saw them (register row I56). */
constexpr double HtsWaterWindowUpM = 15.0;

/**
 * Decks for the bridges OpenStreetMap knows (register row I54; producer, 2026-10-21: "I don't see much of the bridges"). The data stage kept an OSM bridge flag only for bridges of 228 real metres or more (12 game
 * metres at 1:19): 7 % of the 8,913 bridge ways of the Uttarakhand map ended as a deck. MarkOsmBridges takes every OSM bridge of MinRealM real metres or more (osm_bridges.json, FHtsCarveInputs::OsmBridges), looks for the
 * road of its class group that lies nearest to it (within SnapM, going the way the bridge goes; a road with the name or the ref of the bridge counts NameBonusM nearer) and gives that road a deck there: as long as the
 * bridge, at least the class minimum (a real 20 m bridge is 1 m long at 1:19, a deck must be seen: MinDeckM). The deck keeps the height of its road, straight between its ends; the carve cuts the opening under it
 * (FHtsCarveOptions::OpeningClearM). Structure value "osm". Bridges under MinRealM stay ordinary roads (culverts are the next slice).
 */
struct HTSWORLDGENCORE_API FHtsOsmBridgeOptions
{
	bool bEnabled = true;
	double MinRealM = 20.0;                          // an OSM bridge shorter than this (real metres) is a drain or a culvert: no deck
	double SnapM = 40.0;                             // the road lies at most this far (game metres) from the middle of the OSM bridge
	double NameBonusM = 15.0;                        // a road with the name or the ref of the bridge counts this much nearer
	double MaxTurnDeg = 55.0;                        // the road and the bridge may differ in direction by this much (a road that crosses under the bridge is not the bridge's road)
	double KnownDeckM = 12.0;                        // an OSM bridge with a deck of the network this close has its bridge already
	double MinDeckM[4] = { 28.0, 24.0, 20.0, 16.0 };    // game metres by class group: NH, SH, MDR + ODR, VIL + TRK
	double MinPieceM = 8.0;                          // a road piece shorter than this stays a road
	double MergeGapM = 8.0;                          // two decks on one road this close become one
	double EndSnapM = 5.0;                           // a deck that ends this close to the end of its road reaches the end (a piece of road that short cannot be built)
};

struct HTSWORLDGENCORE_API FHtsOsmBridgeStats
{
	int32 Ways = 0;                  // OSM bridges read
	int32 Bad = 0;                   // unusable records (a class outside 0 to 5, a coordinate or length that is not a number, a way of one point)
	int32 TooShort = 0;              // under MinRealM
	int32 KnownDeck = 0;             // the network had a deck at the bridge already
	int32 NoRoad = 0;                // no road of the class group within SnapM
	int32 WrongDirection = 0;        // roads within SnapM, none of them runs the way the bridge does
	int32 PieceTooShort = 0;         // the road piece is shorter than MinPieceM
	int32 DeadEnd = 0;               // the deck would run to the free end of its road: a bridge to nowhere (the stub rule would remove it)
	int32 NoHill = 0;                // (tunnels) no hill over the straight tunnel line: an underpass or a cutting, the road stays a road
	int32 Snapped = 0;               // bridges that found their road
	int32 ByName = 0;                // ... of which the road with the name or the ref won over a nearer one
	int32 Merged = 0;                // ... of which share a deck with another bridge
	int32 Decks = 0;                 // decks made
	int32 WholeRoad = 0;             // ... of which are a whole road piece
	int32 ByGroup[4] = { 0, 0, 0, 0 };   // decks by class group: NH, SH, MDR + ODR, VIL + TRK
	double DeckM = 0.0;              // game metres of deck made
	double MeanSnapM = 0.0, MaxSnapM = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d OSM bridges: %d unusable, %d under the minimum length, %d with a deck already, %d without a road in reach, %d with roads going another way, %d on a piece of road that is too short, %d at the free end of a road; %d snapped (%d by name or ref, mean %.1f m, farthest %.1f m), %d decks (%.0f m; NH %d, SH %d, MDR+ODR %d, VIL+TRK %d), %d of them a whole road piece"), Ways, Bad, TooShort, KnownDeck, NoRoad, WrongDirection, PieceTooShort, DeadEnd, Snapped, ByName, MeanSnapM, MaxSnapM, Decks, DeckM, ByGroup[0], ByGroup[1], ByGroup[2], ByGroup[3], WholeRoad); }
};

/**
 * The tunnels OpenStreetMap knows (register row I105; producer, 2026-10-23: "the tunnels are still not build"). structures.py dropped the tunnel flag of every OSM tunnel piece under 60 game metres (1,140 real
 * metres): none of the 32 real tunnels of 60 real metres or more on the Uttarakhand map was a tunnel in the game, the road climbed over the hill instead. MarkOsmTunnels does what MarkOsmBridges does for bridges
 * (osm_tunnels.json, FHtsCarveInputs::OsmTunnels): the road of the class group nearest to the tunnel, going the way it goes, becomes a tunnel over the length of the real tunnel, at least the class minimum
 * (a real 350 m tunnel is 18 m long at 1:19; a tunnel must be seen: MinDeckM), a straight tube between its portals. A tunnel needs a hill (HillM of natural ground over the straight line, 6.2 m of cover
 * beyond 10 m of each portal like acceptance test S01): an underpass in the plains stays a road. Structure value "tunnel".
 */
struct HTSWORLDGENCORE_API FHtsOsmTunnelOptions : FHtsOsmBridgeOptions
{
	double HillM = 8.0;              // the natural ground stands at least this high over the straight tunnel line somewhere along it
	double RoofM = 6.2;              // ... and at least this high everywhere beyond 10 m of each portal (acceptance S01); at most 8 m of the tube may lie in the open
	FHtsOsmTunnelOptions() { MinRealM = 60.0; SnapM = 30.0; MinDeckM[0] = 40.0; MinDeckM[1] = 40.0; MinDeckM[2] = 36.0; MinDeckM[3] = 32.0; }
};

/**
 * Tunnels where the terrain asks for them (producer, 2026-10-21: "a road builder has the tunnel and the bridge systems, all of them"): a cut deeper than EnterM at the centre line of a road would stand as a rock face
 * tens of metres high beside the road (the 1:19 squeeze puts 60 m cuts into the map). The stretch becomes a tunnel instead: from where the cut is only ExitM deep (the portal stands in a cutting of that depth) to the
 * same on the other side. It keeps clear of the ends of its road (junctions, dead ends) and of every other road, so a portal never meets a fork and a tunnel never runs under a road.
 */
struct HTSWORLDGENCORE_API FHtsTunnelPlanOptions
{
	bool bEnabled = true;
	int32 MaxCls = 2;                // NH, SH, MDR (the others keep their cuttings, as in Tools/roads/structures.py)
	double EnterM = 12.0;            // natural ground this far over the road centre wants a tunnel (15 m until 2026-10-23: 15 tunnels on the Uttarakhand map; producer: "the tunnels are still not build": 12 m, MinLenM 24, NodeGapM 14 give 42, 3.1 km) ...
	double ExitM = 10.0;             // ... which reaches out to where the ground is only this far over it (the portal's headwall stands about 9 m high)
	double MinLenM = 24.0;           // a shorter run stays a cutting
	double MaxLenM = 1500.0;
	double NodeGapM = 14.0;          // a portal keeps this far from the end of its road
	double RoadGapM = 14.0;          // the stretch (plus 8 m each side) keeps this far from every other road and from other legs of its own road
	double MergeGapM = 30.0;         // two runs this close merge when the ground between them still covers a tube (MergeCoverM)
	double MergeCoverM = 6.5;
	const FHtsHeightField* Ground = nullptr;   // natural ground
};

struct HTSWORLDGENCORE_API FHtsTunnelPlanStats
{
	int32 Runs = 0, Tunnels = 0, TooShort = 0, TooLong = 0, NearNode = 0, NearRoad = 0;
	double Metres = 0.0, DeepestM = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d deep cuts found, %d turned into tunnels (%.0f m, deepest cut %.0f m); left as cuttings: %d too short, %d too long, %d near the end of their road, %d near another road"), Runs, Tunnels, Metres, DeepestM, TooShort, TooLong, NearNode, NearRoad); }
};

/**
 * Stub loops (register row I57): a road whose two ends are arms of ONE junction and that is shorter than MaxM (MaxMainM for classes 0-2) is a loop of the data: a lane that leaves a street and comes back to it a few
 * metres further on. The mesher builds no strip for such a road (its limits LoopMaxM / LoopMainMaxM, copied into these two values by the preparation), so the network must not keep it: it is dropped with its two arms,
 * and a junction that is left with fewer than two arms is dropped too (the road end that remains gets a turning area like any dead end). Longer loops stay roads.
 */
struct HTSWORLDGENCORE_API FHtsLoopOptions
{
	bool bEnabled = true;
	double MaxM = 25.0;              // classes 3-5: a loop road shorter than this is dropped
	double MaxMainM = 8.0;           // classes 0-2
};

struct HTSWORLDGENCORE_API FHtsLoopStats
{
	int32 Roads = 0;                 // loop roads dropped
	int32 Decks = 0;                 // ... of which bridges or tunnels (a deck whose two ends lie in one pad)
	int32 Junctions = 0;             // junction records that were left with fewer than two arms
	double Metres = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d loop roads dropped (%.0f m, %d of them decks), %d junctions left with fewer than two arms"), Roads, Metres, Decks, Junctions); }
};

/**
 * Short gaps (register row I58): two junctions joined by a road whose clear length - the course minus the cut-back of both pads, as the mesher will build it - is under MinClearM become one junction (the road is
 * dropped). A vehicle needs about 6 m between two pads to wait in, and the lane graph has no room for stop lines on a road that is only a few metres long. The merged junction must stay one crossing: at most MaxArms arms,
 * no arm ending farther than MaxFarM from its centre (the mesher's pads reach 30 m); a group that would break these limits is left as it is (and counted). Roads that touch a bridge or a tunnel are left to the structure stages.
 */
struct HTSWORLDGENCORE_API FHtsGapOptions
{
	bool bEnabled = true;
	double MinClearM = 6.5;          // the road between the two pads is shorter than this: collapse (the lane graph's T14 asks for 6 m; the strip is a little longer or shorter than the course)
	int32 MaxArms = 10;              // arms of the merged junction
	double MaxFarM = 30.0;           // farthest arm end from the centre of the merged junction (the pad reaches arms up to 30 m, acceptance N05 looks at the same limit)
	int32 Passes = 3;                // a merged pad cuts its roads back further: the pass repeats until nothing new is short
	bool bSkipStructures = true;     // a road at a junction that a bridge or a tunnel runs into is left alone (-GapStructures: merge there too)
};

struct HTSWORLDGENCORE_API FHtsGapStats
{
	int32 Short = 0;                 // roads under MinClearM between two different junctions
	int32 NearStructure = 0;         // ... left because a bridge or a tunnel runs into one of the junctions
	int32 TooManyArms = 0;           // ... left because the merged junction would have more than MaxArms arms
	int32 TooWide = 0;               // ... left because an arm would end more than MaxFarM from its centre
	int32 Roads = 0;                 // roads collapsed
	int32 Junctions = 0;             // junctions merged into another one
	FString ToString() const { return FString::Printf(TEXT("%d roads under the clear length between two junctions: %d collapsed (%d junctions merged), left: %d at a bridge or tunnel, %d for the arm limit, %d for the width limit"), Short, Roads, Junctions, NearStructure, TooManyArms, TooWide); }
};

/**
 * Main roads that the data step cut out (register row I112, Docs/ROAD_CONNECTIVITY.md). The OpenStreetMap data holds one connected piece of trunk, primary and secondary ways that reaches every place of the map, but the
 * chain that makes the network (overlap removal, router, finalize_roads.py: stub cascades, pads that swallow the roads of a town, crowded pads, islands) cut 112 breaks into it, and the plugin's own links reach 300 m at
 * most and refuse where the carve cannot hold both roads. Straight links cannot bring a highway back through a town or around a hairpin; the road itself can: the SKELETON (Tools/roads/numbered_roads.py, one file
 * Data/Generated/<region>/kumaon_roads_numbered.json) is the main-road network of the data built like the chain's network builder builds it, without the overlap removal and without the lower classes.
 * Two steps, both only where the network has no numbered road within CoverM of a skeleton point:
 *   1. connect: the stretches of the skeleton that join the components of the network (multi-source Dijkstra over the uncovered points from the covered ones, Kruskal over the components: the shortest set that joins
 *      everything the data can join) are added as roads; and the stretches whose gap lies inside one component but can only be driven round far (the drive from the road on the one side of the gap to the road on the
 *      other is longer than DetourFactor times the gap plus DetourM: a highway cut where the rest of the map still joins both sides, 146 km round for the 24 km from Haridwar to Rishikesh);
 *   2. ends: a numbered road (class 0-2) that ends in the open, or at a junction that holds no other numbered road, walks along the skeleton away from its road to the first numbered road it meets again and takes
 *      the stretch (not longer than LoopMaxM). An end whose skeleton ends there too is a real end of the road and stays; an end at the border of the landscape stays.
 * The added roads start and end exactly on the roads they join; the snapping and the topology repair that follow make the junctions.
 */
struct HTSWORLDGENCORE_API FHtsRestoreOptions
{
	bool bEnabled = true;
	const FHtsRoadNetwork* Skeleton = nullptr;   // null: the stage does nothing
	bool bConnect = true;            // step 1
	bool bDetours = true;            // step 1 also takes back the stretches whose gap can only be driven round far (see above)
	bool bEnds = true;               // step 2
	double DetourFactor = 3.0;       // the drive round a gap may be this many times the gap ...
	double DetourM = 100.0;          // ... plus this much (plan metres: about 2 km of the real road at the map's scale)
	double CoverM = 6.0;             // a skeleton point is covered when a numbered road of the network lies this close (in plan)
	double DeadM = 20.0;             // a free end's walk may not stop this close to the end
	double LoopMaxM = 600.0;         // a free end takes the stretch to the road it meets again when it is not longer than this
	double MinStretchM = 2.0;        // a stretch of the skeleton shorter than this between two roads is not made a road (the two ends are as good as touching)
	double LinkCost = 3.0;           // a slip road costs this much more per metre than a carriageway when the way is searched
	double SkeletonJoinM = 60.0;     // a free end of the skeleton (a way that ends where the other carriageway of the data goes on: the dual-carriageway rule keeps one side, and the two sides do not begin at the same place, 35 m apart at the NH34 north of Haridwar) joins the nearest point of another road this close
	double EdgeLo = -1.0e30, EdgeHi = 1.0e30, EdgeM = 40.0;   // the landscape square: a road end within EdgeM of its border is the end of the data, not a break
	double MinPieceM = 1.0;          // a piece of a stretch shorter than this is not made a road of its own
	double MaxGrade = 0.20;          // the heights of a stretch (its two ends are the heights of the roads it joins) are pressed down to this grade; 0: not at all
	double MaxDeltaM = 15.0;         // a stretch that cannot be pressed down to MaxGrade, or would have to move a point farther than this (twice this when it is made steep, see LinkGrade), is not made: its two contacts lie at two levels of a stacked hairpin
	double LinkGrade = 0.50;         // a stretch that is too steep for MaxGrade is made as the least steep road its two contacts allow, up to this grade, when it joins two components that nothing drivable joins ...
	double SteepDetourM = 1000.0;    // ... or when the drive round it is longer than this (plan metres: about 19 km of the real road) and nothing drivable closes the gap
};

struct HTSWORLDGENCORE_API FHtsRestoreStats
{
	int32 SkeletonRoads = 0, Components = 0, Candidates = 0;
	int32 Links = 0;                 // step 1: stretches added that join two components
	double LinkM = 0.0;
	int32 Detours = 0;               // step 1: stretches added inside one component because the drive round the gap was long
	double DetourM = 0.0;
	int32 Ends = 0;                  // step 2: numbered road ends looked at
	int32 EndStretches = 0;          // ... that took a stretch of the skeleton
	double EndM = 0.0;
	int32 EndsBorder = 0, EndsNoWay = 0, EndsNone = 0, EndsTouching = 0, EndsReached = 0, EndsTooLong = 0;
	int32 RoadsAdded = 0;
	int32 TooSteep = 0;              // stretches not made: the heights of the two roads they would join lie too far apart for the grade limit
	double CoveredShare = 0.0;       // share of the skeleton points that a numbered road of the network covers
	/** Adds the numbers of a second call (the connect step and the ends step run as two calls with the topology repair between them). */
	void Add(const FHtsRestoreStats& O)
	{
		if (SkeletonRoads == 0) { SkeletonRoads = O.SkeletonRoads; Components = O.Components; CoveredShare = O.CoveredShare; }
		Candidates += O.Candidates; Links += O.Links; LinkM += O.LinkM; Detours += O.Detours; DetourM += O.DetourM; Ends += O.Ends; EndStretches += O.EndStretches; EndM += O.EndM;
		EndsBorder += O.EndsBorder; EndsNoWay += O.EndsNoWay; EndsNone += O.EndsNone; EndsTouching += O.EndsTouching; EndsReached += O.EndsReached; EndsTooLong += O.EndsTooLong;
		RoadsAdded += O.RoadsAdded; TooSteep += O.TooSteep;
	}
	FString ToString() const
	{
		return FString::Printf(TEXT("%d skeleton roads, %.0f %% covered, %d components; connect: %d candidates, %d stretches joined components (%.0f m), %d closed a long detour (%.0f m); ends: %d looked at, %d took a stretch (%.0f m), %d at the border, %d where the skeleton ends too, %d without a continuation, %d touching a road, %d reached by a stretch already, %d continuations too long; %d roads added, %d stretches left out as too steep"),
			SkeletonRoads, 100.0 * CoveredShare, Components, Candidates, Links, LinkM, Detours, DetourM, Ends, EndStretches, EndM, EndsBorder, EndsNoWay, EndsNone, EndsTouching, EndsReached, EndsTooLong, RoadsAdded, TooSteep);
	}
};

namespace HtsNetworkOps
{
	/** Splits road RoadIndex at the 2D arclength Arclength: the road keeps the first part, a new road (uid NextUid, counted up) gets the rest, junction arms at the old last end move to it; returns the point of the cut. Source: HtsNetworkOps.cpp. */
	HTSWORLDGENCORE_API FVector3d SplitRoad(FHtsRoadNetwork& Net, int32 RoadIndex, double Arclength, int32& NextUid);

	/** Takes back the stretches of the numbered-road skeleton that join the components of the network and that close its numbered road ends (FHtsRestoreOptions); changes Net in place, the nodes of the new roads are made by RepairTopology afterwards. Source: HtsNetworkSimplify.cpp. */
	HTSWORLDGENCORE_API void RestoreMainRoads(FHtsRoadNetwork& Net, const FHtsRestoreOptions& Options, FHtsRestoreStats& Stats);

	/** Makes the data safe to build from: points that are not numbers cut out, roads without a course dropped, road ids made unique, junction arms that name a missing road removed, class and width fields in range. Every change is a note. */
	HTSWORLDGENCORE_API void Sanitize(FHtsRoadNetwork& Net, FHtsSanitizeStats& Stats, const FHtsSanitizeOptions& Options = FHtsSanitizeOptions());
	/** Splits both roads where they cross at one level without a node (returns the number of crossings); RepairTopology then makes the node. */
	HTSWORLDGENCORE_API int32 SplitCrossings(FHtsRoadNetwork& Net, const FHtsCrossOptions& Options);
	/** Roads that run through a lake or cross a river at about the water level become decks over the stretch (lifted clear of the water); returns the number of decks. */
	HTSWORLDGENCORE_API int32 MarkWaterCrossings(FHtsRoadNetwork& Net, const FHtsCarveInputs& Water, double* OutMetres = nullptr);
	/** The OSM bridges of the inputs that no deck covers yet become decks on the roads nearest to them (FHtsOsmBridgeOptions); RepairTopology then makes the nodes. Returns the number of decks. */
	HTSWORLDGENCORE_API int32 MarkOsmBridges(FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const FHtsOsmBridgeOptions& Options, FHtsOsmBridgeStats& Stats);
	/** The OSM tunnels of the inputs become tunnels on the roads nearest to them where a hill stands over the road (FHtsOsmTunnelOptions); RepairTopology then makes the nodes. Returns the number of tunnels. */
	HTSWORLDGENCORE_API int32 MarkOsmTunnels(FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const FHtsHeightField* Natural, const FHtsOsmTunnelOptions& Options, FHtsOsmBridgeStats& Stats);
	/** The common part of MarkOsmBridges and MarkOsmTunnels. */
	HTSWORLDGENCORE_API int32 MarkOsmWays(FHtsRoadNetwork& Net, const TArray<FHtsOsmBridge>& Ways, const FHtsOsmBridgeOptions& Options, FHtsOsmBridgeStats& Stats, const FHtsOsmTunnelOptions* Tunnel, const FHtsHeightField* Natural);
	/** Stretches of a road where the natural ground lies far over the road (a deep cut) become tunnels (FHtsTunnelPlanOptions); RepairTopology then makes the nodes of the portals. Returns the number of tunnels. */
	HTSWORLDGENCORE_API int32 PlanTerrainTunnels(FHtsRoadNetwork& Net, const FHtsTunnelPlanOptions& Options, FHtsTunnelPlanStats& Stats);
	/** Where a bridge or a tunnel meets a road (a node of the network), the road takes the height of the structure's end over BlendM, so that the two surfaces meet without a step (data whose structures were drawn at
	 *  another height than the road leading to them). Steps larger than MaxStepM are left (not the same level at all). Returns the number of road ends changed. */
	HTSWORLDGENCORE_API int32 ReconcileStructureHeights(FHtsRoadNetwork& Net, double BlendM = 30.0, double MaxStepM = 8.0);
	/** Roads that end exactly where another one of the same kind starts, with nothing else there and a gentle turn between them (a street cut at every house), become one road. Returns the number of joints removed. */
	HTSWORLDGENCORE_API int32 WeldChains(FHtsRoadNetwork& Net, double JoinM = 0.3, double MaxTurnDeg = 45.0);
	/** Drops roads without a course or shorter than 1 m (and their junction arms); returns the number dropped. */
	HTSWORLDGENCORE_API int32 DropMicroRoads(FHtsRoadNetwork& Net);
	HTSWORLDGENCORE_API void BridgeDeepFills(const FHtsRoadNetwork& In, const FHtsHeightField& Natural, const FHtsFillOptions& Options, FHtsRoadNetwork& Out, FHtsFillStats& Stats);
	HTSWORLDGENCORE_API void RepairGroundConflicts(const FHtsRoadNetwork& In, const FHtsHeightField& Ground, const FHtsGroundRepairOptions& Options, FHtsRoadNetwork& Out, FHtsGroundRepairStats& Stats);
	/** In place: every single road gets at least the carriageway width of its class. Returns the number of roads widened. */
	HTSWORLDGENCORE_API int32 WidenRoads(FHtsRoadNetwork& Net, const FHtsWidthOptions& Options);
	HTSWORLDGENCORE_API void MarkStackedLegs(const FHtsRoadNetwork& In, const FHtsStackOptions& Options, FHtsRoadNetwork& Out, FHtsStackStats& Stats);
	/** In place: decks that run over another road or a junction with less than FHtsClearanceOptions::ClearM between them are lifted (see there); call it after all decks exist and before ReconcileStructureHeights. */
	/** With bMeasureOnly nothing is changed: Stats.Short / ShortAt list the decks that lack room now (acceptance N28). */
	HTSWORLDGENCORE_API void LiftDecksOverRoads(FHtsRoadNetwork& Net, const FHtsClearanceOptions& Options, FHtsClearanceStats& Stats, bool bMeasureOnly = false);
	HTSWORLDGENCORE_API void LinkFreeEnds(const FHtsRoadNetwork& In, const FHtsLinkOptions& Options, FHtsRoadNetwork& Out, FHtsLinkStats& Stats);

	/** Joins free ends of one highway (same ref, class 0-2) across the gap between them (FHtsRefLinkOptions). The link is appended to the first road, ending exactly at the end point of the other. */
	HTSWORLDGENCORE_API void LinkSameRefEnds(const FHtsRoadNetwork& In, const FHtsRefLinkOptions& Options, FHtsRoadNetwork& Out, FHtsRefLinkStats& Stats);
	HTSWORLDGENCORE_API void DropDeadEndStubs(const FHtsRoadNetwork& In, const FHtsStubOptions& Options, FHtsRoadNetwork& Out, FHtsStubStats& Stats);

	/** Gives every bridge that ends in the open a road beyond its end (FHtsDeckEndOptions); roads are appended to Net, the caller repairs the topology afterwards. Returns the roads added. */
	HTSWORLDGENCORE_API int32 ExtendDeckEnds(FHtsRoadNetwork& Net, const FHtsDeckEndOptions& Options, FHtsDeckEndStats& Stats);

	/** Every free road end (no junction with two arms, no other road end within TouchM) of the network: at a destination or leading nowhere. The rule of the acceptance tests N06 / N21 and of the pruning above. */
	HTSWORLDGENCORE_API void FindLostEnds(const FHtsRoadNetwork& Net, const FHtsDestinations* Destinations, TArray<FHtsLostEnd>& Out, double TouchM = 1.5);
	HTSWORLDGENCORE_API void ConnectFreeEnds(const FHtsRoadNetwork& In, const FHtsSnapOptions& Options, FHtsRoadNetwork& Out, FHtsSnapStats& Stats);
	HTSWORLDGENCORE_API int32 DropDuplicateRoads(const FHtsRoadNetwork& In, const FHtsDuplicateOptions& Options, FHtsRoadNetwork& Out);
	HTSWORLDGENCORE_API void RepairTopology(const FHtsRoadNetwork& In, const FHtsTopologyOptions& Options, FHtsRoadNetwork& Out, FHtsTopologyStats& Stats);
	HTSWORLDGENCORE_API void CollapseShortConnectors(const FHtsRoadNetwork& In, const FHtsCollapseOptions& Options, FHtsRoadNetwork& Out, FHtsCollapseStats& Stats);
	/** Rounds the bends that are tighter than a truck can turn (FHtsBendOptions); changes the roads in place, returns the roads changed. Source: HtsNetworkSimplify.cpp. */
	HTSWORLDGENCORE_API int32 OpenBends(FHtsRoadNetwork& Net, const FHtsBendOptions& Options, FHtsBendStats& Stats);
	/** Adds a road between the two ends of every two-arm joint whose ends are MinGapM to MaxGapM apart (FHtsJointGapOptions); returns the roads added. Source: HtsNetworkSimplify.cpp. */
	HTSWORLDGENCORE_API int32 BridgeJointGaps(FHtsRoadNetwork& Net, const FHtsJointGapOptions& Options);
	/** Presses the height profile of every road with a stretch steeper than FHtsGradeOptions::TriggerGrade down to LimitGrade (ends fixed); returns the roads changed. Source: HtsNetworkSimplify.cpp. */
	HTSWORLDGENCORE_API int32 RelaxGrades(FHtsRoadNetwork& Net, const FHtsGradeOptions& Options, FHtsGradeStats& Stats);
	HTSWORLDGENCORE_API void MergeThroughNodes(const FHtsRoadNetwork& In, const FHtsMergeOptions& Options, FHtsRoadNetwork& Out, FHtsMergeStats& Stats);
	/** Drops the roads whose two ends are arms of one junction and that are shorter than the mesher's loop limit, with their arms (FHtsLoopOptions). Source: HtsNetworkSimplify.cpp. */
	HTSWORLDGENCORE_API void DropStubLoops(const FHtsRoadNetwork& In, const FHtsLoopOptions& Options, FHtsRoadNetwork& Out, FHtsLoopStats& Stats);
	/** Merges the two junctions of every road whose clear length between the pads is under Options.MinClearM (FHtsGapOptions); Trims = FHtsRoadMesher::ComputeTrims of the same network. Source: HtsNetworkSimplify.cpp. */
	HTSWORLDGENCORE_API void CollapseShortGaps(const FHtsRoadNetwork& In, const FHtsGapOptions& Options, const TMap<TPair<int32, int32>, double>& Trims, FHtsRoadNetwork& Out, FHtsGapStats& Stats);
}
