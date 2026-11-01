#pragma once

#include "CoreMinimal.h"
#include "HtsCarver.h"
#include "HtsGeoRef.h"
#include "HtsGrades.h"
#include "HtsHairpins.h"
#include "HtsSwitchbacks.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsNetworkOps.h"
#include "HtsRoadNetwork.h"
#include "HtsStrip.h"
#include "HtsStructures.h"

/** The ground plan of a built junction surface (convex hull of its outline) and its height: the carve shapes the terrain to it. */
struct HTSWORLDGENCORE_API FHtsPadHull
{
	TArray<FVector2d> Pts;           // counter-clockwise
	double Z = 0.0;                  // height of the pad (the junction's)
	// the height of the junction surface on a grid over the box of the ground plan: the surface follows its arms, it is not flat, and the ground must follow the surface
	double GridX0 = 0.0, GridY0 = 0.0, GridStep = 2.0;
	int32 GridNx = 0, GridNy = 0;
	TArray<float> GridZ;
	TArray<int32> ArmUids;           // the roads that run into this junction
	bool bDeckArm = false;           // one of them is a bridge / viaduct: the pad is the end of a deck
	bool bSpan = false;              // the pad lies above another road that is lower than it within the reach of its fill: the carve cuts under it but never fills (FlagSpanPads)
};

struct HTSWORLDGENCORE_API FHtsMesherOptions
{
	bool bSkipPreparation = false;           // the network is already prepared (duplicates, nodes, bends): mesh it as it is
	bool bCondition = true;                  // potholes, crumbled edges, wear (the poor stretches get a finer cross-section)
	bool bPads = true;                       // junction surfaces
	double PadMaxArmM = 30.0;                // an arm whose end row lies farther than this from the pad centre is not part of the pad
	bool bTrueArmAngle = true;               // the cut-back of an arm uses the direction the road really leaves the node in (false: the direction of the end from the node, which is 0 for every road that ends at it and cut back about half of the arms by the full ExtraMaxM)
	double ExtraMaxM = 24.0;                 // the most a road is cut back from its pad
	bool bForkBands = true;                  // two arms that leave a node at a small angle are cut back until their bands part, measured on the real directions of the roads beyond their ends (the chord model under-cuts bending arms: 3,174 junctions of the Uttarakhand map kept bands on top of each other)
	bool bPadPaths = true;                   // the way from every arm into every other one is paved along the cubic of the road graph's lanes, as wide as the narrower road (a truck's wheels on the inner lane of a bend through a node left the pad: acceptance N45)
	bool bPadClip = true;                    // two pads that pave the same ground (junctions closer than their pads are wide, left by the merge stages at their limits): the one of lower rank is clipped by the other and meets it at its heights (known issue A5, acceptance P04)
	bool bPadWedge = true;                   // the wedge between two neighbouring arms is paved on along the two roads where the ground in it lies well below the road (a pit with vertical walls: acceptance N26 beside a deck, N27 at other forks)
	double PadWallDeg = 0.0;                 // OFF (producer, 2026-10-23: the junction surface stays road, no wall instead of it; the apron to the lowest ground is the fix of the hem over a void). On (-PadWallDeg=45): a triangle of a junction surface of 1 m2 or more that is steeper than this is the gore between two arms that leave at very different heights: it goes to the skirt slot (the wall material) with the same geometry, nothing is removed; it makes bare slits (M05) next to it, which is why it is off
	double LoopMaxM = 25.0;                  // a road whose two ends are arms of one pad and that is shorter than this is a stub loop of the data: no mesh (main roads: LoopMainMaxM)
	double LoopMainMaxM = 8.0;
	bool bStructures = true;                 // bridge decks (piers, rails), tunnels
	double FilletM[6] = { 5.0, 5.0, 4.5, 3.5, 2.6, 2.6 };   // kerb return radius by the best class at a pad
	FHtsDuplicateOptions Duplicates;         // roads that lie on a wider road of the data are dropped
	FHtsStubOptions Stubs;                   // dead-end spurs and islands that are too short to be roads (since 2026-10-23 only counted: nothing is removed)
	FHtsDeckEndOptions DeckEnds;             // a bridge that ends in the open gets a road beyond its end
	FHtsLinkOptions Link;                    // free ends that can reach a road with a sane grade join it
	bool bLateLinks = true;                  // after all the decks are made: every free end that leads nowhere looks once more, farther and over a steeper link (no crossings, no water), then ...
	double LateReachM[6] = { 300.0, 300.0, 240.0, 120.0, 90.0, 90.0 };
	double LateGrade[6] = { 0.22, 0.22, 0.20, 0.16, 0.16, 0.16 };
	const FHtsDestinations* Destinations = nullptr;   // ... the roads that still lead nowhere (a free end outside every destination) are removed when shorter than FHtsStubOptions::LostMaxM; null: the pass is off
	FHtsRefLinkOptions RefLink;              // the free ends of one highway that lie within reach of each other are joined (steep and turning back included)
	FHtsWidthOptions Widen;                  // carriageway widths for a truck
	FHtsStackOptions Stack;                  // a road that runs over another one becomes a viaduct over the stretch
	FHtsClearanceOptions Clearance;         // a deck that runs over a road with less than a truck's height under it is lifted (-NoClearance)
	FHtsCrossOptions Cross;                  // roads that cross at one level without a node get one
	FHtsSanitizeOptions Sanity;               // the landscape and the profile limits the data is checked against (the generator sets the landscape)
	bool bSanitize = true;                   // the data is made safe first (points that are not numbers, duplicate ids, missing roads in junction arms)
	bool bDeadEnds = true;                   // a road that still ends in the open gets a turning area (pad with one arm) instead of a tapered tip
	bool bFreeEnds = true;                   // a free end (no pad, no other road end) gets a tip (lanes, tracks: narrowed to a point) or a cap (highways: a rounded bulb); false: the strip simply ends (the 1:1 corridor: a road ends where its data ends)
	bool bDeckLineJoints = false;            // G14 (corridor): a joint of a deck and a plain road cuts the road's end on the deck's own start line (perpendicular to the deck, where the kit's abutment
	                                         // stands), not on the bisector; the deck keeps its tangent: no road mesh over a deck's footprint. Off = the 19:1 mitre (Kumaon unchanged)
	double DeckLineMaxBendDeg = 70.0;        // ... for bends up to this, and only while the road's own end blend can turn that far without folding (DeckLineMaxTurnDeg); past it the bisector stays
	double VergeBandM = 0.0;                 // K40 (corridor): every strip edge goes on level for this width, then down a bank at VergeBankH (m out per m down) to the ground, instead of the vertical
	double VergeBankH = 0.0;                 // apron that showed as a brown wall over the 4 m landscape grid; 0 = the apron (the 19:1 maps unchanged)
	const FHtsCarveInputs* Water = nullptr;       // lakes and rivers: a road that crosses one becomes a deck (and the OSM bridges, FHtsCarveInputs::OsmBridges)
	FHtsOsmBridgeOptions OsmBridges;         // a road that an OSM bridge lies on becomes a deck over the stretch
	FHtsOsmTunnelOptions OsmTunnels;         // a road that an OSM tunnel lies on becomes a tunnel over the stretch where a hill stands over it (register row I105)
	FHtsSnapOptions Snap;                    // loose road ends join the side of another road or the end that faces them
	FHtsTopologyOptions Topology;            // road ends that meet become nodes, micro roads are contracted, every node gets a junction record
	FHtsCollapseOptions Collapse;            // two junctions joined by a short road become one junction
	FHtsGapOptions Gaps;                     // two junctions whose pads leave a road of under 6.5 m between them become one junction (register row I58)
	FHtsLoopOptions Loops;                   // a road whose two ends are arms of one junction and that is under LoopMaxM / LoopMainMaxM long is dropped (the mesher builds no strip for it, register row I57)
	FHtsMergeOptions Merge;                  // a node where two roads of one kind meet at a gentle angle becomes a smooth through road (no pad)
	FHtsJointGapOptions JointGaps;           // two-arm joints whose ends lie more than 20 m apart get a road of their own (a junction surface looks like a floating slab beyond about 20 m)
	FHtsGradeOptions Grades;                 // stretches steeper than 22 % are pressed down to 20 % inside their road (a truck cannot climb 30 %)
	FHtsNetGradeOptions NetGrades;           // then the whole network together: NH / SH 14 %, MDR 16 %, 8 % into junctions and hairpins, every height within 8 m (studio head, 2026-10-26; -NoNetGrades)
	FHtsLinkCloseOptions CloseLinks;         // then the links the generator made that are still steeper than a laden truck climbs are closed to vehicles (studio head D-GRD1, 2026-10-27; -NoCloseLinks)
	FHtsBendOptions Bends;                   // bends tighter than a truck can turn are rounded (the data's corners come out of the 19:1 squeeze with two metres radius)
	FHtsSwitchbackOptions Switchbacks;       // NH / SH roads too short for their drop get a zigzag of hairpins (A4 of the known-issues scan, 2026-10-28; -NoSwitchbacks)
	bool bApexes = true;                     // the hairpins the player's truck cannot turn get their apex widened on the outer side, last of the network stages (D-HP1, producer 2026-10-28; -NoApexes)
	FHtsHairpinOptions Hairpins;
	FHtsRestoreOptions Restore;              // the main roads that the data step cut out are taken back from the numbered-road skeleton (Restore.Skeleton; register row I112)
};

/** A junction whose surface could not be built, with the reason code of the pad builder. */
struct HTSWORLDGENCORE_API FHtsPadNote
{
	FVector2d At = FVector2d::ZeroVector;
	int32 Why = 0;                   // 1 fewer than two arms in reach, 2 no stub polygons, 3 union failed, 4 nothing left after the close, 5 no rings, 6 triangulation failed, 7 no triangles, 8 the roads' own surfaces cover the junction (nothing to pave)
	int32 Arms = 0;
	bool bDeadEnd = false;
};

struct HTSWORLDGENCORE_API FHtsMesherStats
{
	int32 Strips = 0;
	double EdgeM = 0.0;              // strip edge measured against the ground (bridges and tunnels excluded)
	double BuriedEdgeM = 0.0;        // ... of which the ground is above the road surface
	double FloatingEdgeM = 0.0;      // ... of which the road is more than 3 m above the ground
	double RaisedEdgeM = 0.0;        // ... of which the road is more than 0.5 m above the ground (a vertical apron's wall)
	double WallEdgeM = 0.0;          // ... of which the apron shows a vertical face over 0.5 m (K40: with the verge band, where the bank ends in the air)
	int32 PoorStrips = 0;
	int32 StripTris = 0;
	int32 Pads = 0;
	int32 PadsBuilt = 0;
	int32 PadTris = 0;
	int32 PadsRetried = 0;           // pads whose outline had to be simplified before the triangulation passed its check
	int32 PadsEarClipped = 0;        // pads that fell back to ear clipping
	int32 PadsClipped = 0;           // pads clipped by an overlapping pad of higher rank (bPadClip)
	double PadClipM2 = 0.0;          // ground they gave up
	int32 PadsInsidePads = 0;        // pads left with no surface of their own (their ground lies inside the pads of higher rank)
	int32 Linked = 0;                // free road ends joined to a road
	int32 Widened = 0;               // roads made wider
	int32 WaterDecks = 0;            // decks made where a road ran through a lake or crossed a river
	int32 OsmDecks = 0;              // decks made where an OpenStreetMap bridge lies on a road
	int32 OsmTunnelsMade = 0;        // tunnels made where an OpenStreetMap tunnel lies on a road under a hill
	FHtsOsmBridgeStats OsmTunnelStats;
	FHtsOsmBridgeStats Osm;          // what became of the OSM bridges
	int32 Crossings = 0;             // places where two roads crossed at one level without a node
	FHtsSanitizeStats Input;         // what was wrong in the data and was repaired
	int32 StackDecks = 0;            // viaduct decks made where a road ran over another one
	int32 ClearanceLifts = 0;           // decks lifted so that a truck fits under them
	int32 PadWallTris = 0;              // triangles of junction surfaces steeper than PadWallDeg that became wall (skirt slot)
	int32 DeadEndPads = 0;           // dead ends that were given a turning area
	int32 PadHolesPlugged = 0;       // small bare holes between a pad and the roads that run into it, paved over
	int32 Duplicates = 0;
	int32 StubsDropped = 0;
	int32 LateLinked = 0;            // free ends that found a road in the late pass
	int32 LostDropped = 0;           // roads that led nowhere and were removed (always 0 since 2026-10-23: no road is removed)
	double LostMetres = 0.0;
	int32 DeckEndsExtended = 0;      // bridges that ended in the open and got a road beyond the end
	int32 SwitchbacksMade = 0;       // roads lengthened with a zigzag (HtsSwitchbacks::Lengthen)
	int32 ApexesWidened = 0;         // hairpin apexes widened for the truck (HtsHairpins::WidenApexes)
	TArray<FHtsClosedLink> ClosedLinks;   // made links too steep for a laden truck, closed to vehicles (HtsGrades::CloseSteepLinks)
	int32 DeadEndsKept = 0;          // spurs, islands, roads that lead nowhere and decks at a free end that the old pass removed: all stay, every free end gets its turning area
	int32 LostKept = 0;              // ... of which lead nowhere (a free end outside every place of the map)
	double LostKeptMetres = 0.0;
	int32 Fillets = 0;
	int32 Snapped = 0;
	int32 Bridged = 0;
	int32 Collapsed = 0;
	int32 Contracted = 0;
	int32 Nodes = 0;
	int32 BendsMerged = 0;
	int32 Trimmed = 0;
	double TrimmedMetres = 0.0;
	int32 JointsSquared = 0;
	int32 Welded = 0;                // joints between pieces of one street that were removed before the nodes were made
	int32 StructureRamps = 0;        // road ends that took the height of the bridge or tunnel they lead to
	int32 StructureJoints = 0;       // nodes where a bridge or tunnel simply continues a road: no junction surface, the two strips meet end to end
	int32 CornerJoints = 0;
	int32 Tips = 0;
	int32 TipTris = 0;
	TArray<FVector3d> TipSpots;      // where the tips and caps are (x, y, z) and the road (in the Z of a second array would do: kept simple, the audit names them by position)
	TArray<int32> TipRoads;
	int32 Loops = 0;
	int32 LoopsDropped = 0;          // stub loops removed from the network by the preparation (the mesher then finds none to skip)
	int32 GapRoads = 0;              // roads collapsed because the road between their two pads was too short
	int32 Bridges = 0;
	int32 Tunnels = 0;
	int32 StructTris = 0;
	FHtsTunnelStats Tunnel;              // portals, wing walls (and where they were cut short)
	double Seconds = 0.0;
	TArray<FHtsGroundCheck::FSpot> GroundSpots;
	struct FNarrowSpot { FVector3d P; int32 RoadUid; double UseM; double LengthM; double RadiusM; };
	struct FTightSpot { FVector3d P; int32 RoadUid; double RadiusM; double LengthM; double HalfM; };
	TArray<FTightSpot> TightSpots;       // stretches whose bend is tighter than the half width of the road (the inner edge has to be pulled in)
	TArray<FNarrowSpot> NarrowSpots;     // stretches of road that a tight bend squeezes below the width two trucks need to pass
	TArray<FHtsPadNote> PadNotes;
	FHtsLinkStats Link;              // what the link step did and why the free ends that are left could not be joined
	FHtsRefLinkStats RefLink;        // what joining the broken highways did
	FHtsRestoreStats Restore;        // what the restoration of the main roads did (connect step and ends step added up)
	FString ToString() const;
};

/** The swept strips of a mesh run, handed to the road graph stage (N14): index = road index of the network the mesh was built from, a road without a strip has an empty one. `Road` pointers are cleared (use `Idx`). */
struct HTSWORLDGENCORE_API FHtsMeshedStrips
{
	TArray<FHtsStrip> Strips;
	TArray<double> CutStart, CutEnd;         // metres taken off the start / end of each road where a junction surface takes over
};

/**
 * Builds the road meshes of a network into cells (port of the strip and junction parts of Tools/roads/gen_roads.py, junction surfaces with the engine's polygon tools):
 * arms are cut back from every pad so that their mouths do not overlap, every road is swept (FHtsStrip), roads that meet end to end share their cross-section and height,
 * junction surfaces are the union of the roads that run in, rounded off (kerb returns) and triangulated (FHtsPadBuilder), free ends get a tip or a cap.
 */
class HTSWORLDGENCORE_API FHtsRoadMesher
{
public:
	/** Cut-back (m) of every pad arm, keyed by (road uid, side): see Tools/roads/gen_roads.py mouth_trims. bBands: the fork rule (Options.bForkBands) applies; the gap collapse leaves it out, it must not change the topology. */
	static void ComputeTrims(const FHtsRoadNetwork& Net, const FHtsMesherOptions& Options, TMap<TPair<int32, int32>, double>& OutTrims, bool bBands = true);

	/** The network as the mesher uses it: duplicates dropped, road ends turned into nodes (micro roads contracted), short connectors collapsed, plain bends merged into through roads. */
	static void PrepareNetwork(const FHtsRoadNetwork& In, const FHtsMesherOptions& Options, FHtsRoadNetwork& Out, FHtsMesherStats* Stats = nullptr);

	/** Marks the pads that are the end of a deck and lie above a lower road within the reach of their fill (the embankment would bury that road): they span instead. Returns how many. */
	static int32 FlagSpanPads(const FHtsRoadNetwork& Net, TArray<FHtsPadHull>& Hulls);

	/** G14b: the largest bend (degrees) at which a deck / plain-road joint cuts the road's end on the deck's own line: the road's end blend (SetEndTangent: 1-5 m by its length) must
	 *  turn the cross-sections by the whole bend without folding (Hw * turn <= 0.8 * blend), and never more than Options.DeckLineMaxBendDeg. */
	static double DeckLineMaxTurnDeg(const FHtsMesherOptions& Options, double LengthM, double Hw);
	static bool Build(const FHtsRoadNetwork& Net, const FHtsGeoRef& Geo, const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& OutStats, FHtsRoadNetwork* OutPrepared = nullptr, TArray<FHtsPadHull>* OutPadHulls = nullptr, FHtsMeshedStrips* OutStrips = nullptr);
};
