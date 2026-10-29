#pragma once

#include "CoreMinimal.h"
#include "HtsAcceptance.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsQuality.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"
#include "HtsStrip.h"

/**
 * Stage N14 "road graph": the lanes the traffic drives on, drawn by the same generator that draws the roads (producer, 2026-10-21: traffic is its own runtime plugin, HtsTraffic; the two meet only in
 * road_graph.json, schema version 1, Docs/ROAD_GRAPH_SCHEMA.md and section 9 of Docs/TRAFFIC_SYSTEM.md). Units are game metres, x east, y south, z up. Traffic drives on the LEFT: a vehicle that travels in
 * the direction of increasing station keeps to the left of the reference line, a vehicle that travels the other way keeps to the left of its own direction, which is the right of the reference line.
 *
 * The stage runs after the second mesh (carved ground, final strips): the stations, edges and heights of a road are the strip's, the connectors lie on the junction surfaces (the pad height grids),
 * the sight distances and the verges are measured on the carved ground. Same input, same bytes: every parallel loop writes into slots that are fixed in advance.
 */
namespace HtsGraph
{
	enum class EStructure : uint8 { None = 0, Bridge, Tunnel, Viaduct, River, Ford };
	enum class EBeyond : uint8 { Open = 0, Wall = 1, Cut = 2, Drop = 3 };
	enum class EJunctionKind : uint8 { T = 0, X, Y, N, Roundabout, Merge, Joint, DeadEnd };
	enum class EControl : uint8 { Priority = 0, GiveWay, Stop, Signal, None };
	enum class EConnectorKind : uint8 { Straight = 0, Left, Right, UTurn, Merge, Diverge };
	enum class EConflictKind : uint8 { Cross = 0, Merge, Diverge };
	enum class EPlaceKind : uint8 { Passing = 0, BusStop, BusBay, Toll, Gate, Fuel, TurnArea, SpeedBump, Crossing, Checkpoint, Parking, LevelCrossing };
	/** The kinds of traffic control the extractor finds on OpenStreetMap nodes (controls.json, game metres). */
	enum class EControlKind : uint8 { Signals = 0, Stop, GiveWay, Crossing, Calming, Toll, Gate, LevelCrossing, Camera };

	HTSWORLDGENCORE_API const char* Name(EStructure V);
	HTSWORLDGENCORE_API const char* Name(EJunctionKind V);
	HTSWORLDGENCORE_API const char* Name(EControl V);
	HTSWORLDGENCORE_API const char* Name(EConnectorKind V);
	HTSWORLDGENCORE_API const char* Name(EConflictKind V);
	HTSWORLDGENCORE_API const char* Name(EPlaceKind V);
	HTSWORLDGENCORE_API const char* Name(EControlKind V);
	HTSWORLDGENCORE_API bool FromName(const char* S, EControlKind& Out);
	HTSWORLDGENCORE_API bool FromName(const char* S, EStructure& Out);
	HTSWORLDGENCORE_API bool FromName(const char* S, EJunctionKind& Out);
	HTSWORLDGENCORE_API bool FromName(const char* S, EControl& Out);
	HTSWORLDGENCORE_API bool FromName(const char* S, EConnectorKind& Out);
	HTSWORLDGENCORE_API bool FromName(const char* S, EConflictKind& Out);
	HTSWORLDGENCORE_API bool FromName(const char* S, EPlaceKind& Out);
}

/** One road of the graph: the reference line (the strip's centre line) with its cross-section, one entry per station. */
struct HTSWORLDGENCORE_API FHtsGraphRoad
{
	int32 Uid = -1;                              // uid in the prepared network (changes from run to run)
	FString Key;                                 // stable key: <ref or class>@<offset>
	FString Ref, Name;
	int32 Cls = 0;
	double Width = 0.0;                          // width of the through carriageway as built: the mean of 2 * hw over the stations (informative; the stations rule)
	HtsGraph::EStructure Structure = HtsGraph::EStructure::None;
	bool bDual = false, bRoundabout = false;
	int32 OneWay = 0;                            // 0 two-way, 1 only increasing s, -1 only decreasing s
	uint8 Access = 0;                            // HtsRoadAccess bits of the network road (written as "access" when not 0: schema 1.1, an additive optional key)
	int32 LanesFwd = 1, LanesBwd = 1;
	double SpeedKmh = 0.0;                       // lane speed limit, the flow target
	int32 FromJ = -1, ToJ = -1;                  // junction at s = 0 and at the end, -1 free end
	int32 Comp = -1;
	double PassGapM = 0.0;                       // the longest stretch without a passing place on a road narrower than 5.6 m, 0 for other roads (not written: the audit and the register work it out)

	// one entry per station. Hw: half width of the through carriageway, the lanes only, symmetric about the reference line (the lanes span d = -hw .. +hw, lanes_fwd + lanes_bwd lanes of equal
	// width from the left edge: forward lane k at d = hw - (k + 0.5) lw, backward lane k at d = -hw + (k + 0.5) lw). El / Er: edge of the DRIVABLE surface left / right of the direction of increasing s
	// (the lanes and the paved shoulders as built, at least hw). Vl / Vr: usable ground beyond that edge. Bl / Br / Dl / Dr: what lies beyond the verge and the height of a drop.
	TArray<double> S, X, Y, Z, Hdg, Curv, Grade, Hw, El, Er, Vl, Vr, Dl, Dr, Sf, Sb;
	TArray<uint8> Bl, Br;

	int32 NetIndex = -1;                         // index of the road in the prepared network (not written)
	double TrimStart = 0.0, TrimEnd = 0.0;       // metres of the strip left off at the start / end: the mitered stretch of a sharp joint (bTrimMiteredEnds; not written)

	int32 Stations() const { return S.Num(); }
	double Length() const { return S.Num() ? S.Last() : 0.0; }
	bool IsDeck() const { return Structure != HtsGraph::EStructure::None && Structure != HtsGraph::EStructure::Ford; }      // (a ford lies on the ground)
};

struct HTSWORLDGENCORE_API FHtsGraphArm
{
	int32 Road = -1;                             // index into the roads array
	int32 End = 0;                               // 0 start, 1 end
	double Width = 0.0;                          // carriageway width at this end
	int32 Rank = 0;                              // priority rank, 0 highest, equal ranks share
	HtsGraph::EControl Control = HtsGraph::EControl::Priority;
	double Hdg = 0.0;                            // heading of the direction INTO the junction
};

struct HTSWORLDGENCORE_API FHtsGraphJunction
{
	double X = 0.0, Y = 0.0, Z = 0.0, R = 0.0;
	HtsGraph::EJunctionKind Kind = HtsGraph::EJunctionKind::Joint;
	HtsGraph::EControl Control = HtsGraph::EControl::None;
	int32 Signal = -1;
	TArray<FVector2d> Outline;                   // pad outline, may be empty
	TArray<FHtsGraphArm> Arms;
	int32 NetJunction = -1;                      // index in the prepared network, -1 for a junction made here (joint, dead end); not written
	int32 Hull = -1;                             // index of its pad in the mesher's pad hulls (the pad height grid), -1 none; not written
	int32 FirstConnector = 0, NumConnectors = 0; // the connectors of this junction are contiguous; not written
	bool bThrough = false;                       // a joint (two arms) whose roads continue each other: a plain road, no junction logic needed (written as "through": true, an additive optional key)
};

struct HTSWORLDGENCORE_API FHtsGraphConflict
{
	int32 Other = -1;                            // connector index
	double S = 0.0;                              // arc length on this connector
	double So = 0.0;                             // arc length on the other one
	HtsGraph::EConflictKind Kind = HtsGraph::EConflictKind::Cross;
};

struct HTSWORLDGENCORE_API FHtsGraphConnector
{
	int32 J = -1;
	int32 FromRoad = -1, FromEnd = 0, FromLane = 0;
	int32 ToRoad = -1, ToEnd = 0, ToLane = 0;
	HtsGraph::EConnectorKind Kind = HtsGraph::EConnectorKind::Straight;
	double Bez[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	double Len = 0.0;
	double VmaxKmh = 0.0;
	int32 Rank = 0;
	TArray<FHtsGraphConflict> Conflicts;
};

struct HTSWORLDGENCORE_API FHtsGraphPlace
{
	HtsGraph::EPlaceKind Kind = HtsGraph::EPlaceKind::Passing;
	int32 Road = -1;
	double S = 0.0, Len = 0.0;
	char Side = 'L';                             // L, R (left or right of increasing s), B both; a place on the mouth of a junction (a pad, a turning area) is on both sides
	double Width = 0.0;                          // usable width beside the lanes: from the lane edge (hw) to the end of the ground a vehicle can stand on (paved shoulder + verge)
	double X = 0.0, Y = 0.0, Z = 0.0;
};

struct HTSWORLDGENCORE_API FHtsGraphSignalPhase
{
	double Start = 0.0, Green = 0.0, Amber = 0.0;
	TArray<int32> Connectors;
};

struct HTSWORLDGENCORE_API FHtsGraphSignal
{
	int32 Junction = -1;
	double Cycle = 0.0;
	TArray<FHtsGraphSignalPhase> Phases;
};

struct HTSWORLDGENCORE_API FHtsGraphComponent
{
	TArray<int32> Roads;
	double Length = 0.0;
	bool bSpawn = false;
};

/** One traffic control node of the map (OpenStreetMap: signals, stop, give way, crossing, toll booth, gate, level crossing, traffic calming), in game metres. */
struct HTSWORLDGENCORE_API FHtsRoadControl
{
	double X = 0.0, Y = 0.0;
	HtsGraph::EControlKind Kind = HtsGraph::EControlKind::Signals;
	int32 Dir = 0;                               // OpenStreetMap `direction`: 1 along the way, -1 against it, 0 both / not given (read, not used yet)
	TArray<int64> Ways;                          // ids of the ways that carry the node (may be empty)
	int64 Node = 0;                              // OpenStreetMap node id (for the report only)
};

/** What the stage did with one control (kept for the report and for test T18, not written to the file). */
struct HTSWORLDGENCORE_API FHtsGraphControlNote
{
	int32 Index = -1;                            // position in the input list
	HtsGraph::EControlKind Kind = HtsGraph::EControlKind::Signals;
	double X = 0.0, Y = 0.0;
	bool bPlaced = false;
	int32 Junction = -1, Arm = -1;               // a signal or an arm control: the junction and (stop, give way) its arm
	int32 Road = -1;                             // the road a place (crossing, calming, toll, gate, level crossing) was put on
	double DistM = 0.0;                          // from the node to the junction centre / to the road's centre line
	FString Why;                                 // when not placed
};

/** The numbers the stage reports (and the comparison with the offline estimate of the research session). */
struct HTSWORLDGENCORE_API FHtsRoadGraphStats
{
	int32 OneWayRoads = 0, RoadsWithSpeedLimit = 0, RoadsWithAccess = 0;
	int32 ControlsIn = 0, ControlsPlaced = 0, ControlsListed = 0, SignalsMade = 0;
	int32 Roads = 0, RoadsSkipped = 0, Stations = 0;
	int32 RoadsClosed = 0;                       // roads closed to vehicles (HtsRoadAccess::Closed) left out of the graph
	int32 Junctions = 0, JunctionsFromNet = 0, JointsMade = 0, DeadEnds = 0, FreeEnds = 0, ArmsDropped = 0;
	int32 Connectors = 0, Conflicts = 0, ConnectorsByKind[6] = { 0, 0, 0, 0, 0, 0 };
	int32 JunctionsByKind[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	int32 ArmPairs = 0;                          // ordered pairs of arms of every junction, each a movement the traffic can make
	int32 SightExtended = 0, ThroughJoints = 0, LoopRoads = 0;   // stations whose sight goes on through a junction, joints that are plain continuations, roads with both ends at one junction
	int32 Places = 0, PlacesByKind[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, NarrowRoadsWithoutPlace = 0;
	int32 Components = 0, SpawnComponents = 0;
	double RoadKm = 0.0, LaneKm = 0.0, SpawnKm = 0.0, NarrowKm = 0.0;
	int64 LaneStations = 0;
	double SecondsStations = 0.0, SecondsJunctions = 0.0, SecondsPlaces = 0.0, SecondsMisc = 0.0, SecondsTotal = 0.0;
	FString ToString() const;
};

struct HTSWORLDGENCORE_API FHtsRoadGraph
{
	FString Region, Run;
	FString DriveSide = TEXT("left");
	FString Hash;                                // 16 hex digits of the file text (filled by the writer)
	TArray<FHtsGraphRoad> Roads;
	TArray<FHtsGraphJunction> Junctions;
	TArray<FHtsGraphConnector> Connectors;
	TArray<FHtsGraphPlace> Places;
	TArray<FHtsGraphSignal> Signals;
	TArray<FHtsGraphComponent> Components;
	TArray<FHtsGraphControlNote> ControlNotes;   // one per control of the input (placed or listed); not written

	double BorderMin = -1.0e30, BorderMax = 1.0e30;   // the landscape square (a road end on it is a border exit); not written

	int32 FindRoadByUid(int32 Uid) const;
};

struct HTSWORLDGENCORE_API FHtsRoadGraphOptions
{
	// stations
	double StepM = 2.5;                          // spacing on a straight
	bool bTrimMiteredEnds = true;                // a road whose strip end is mitered into another one at a sharp joint stops where its rows turn away from its course: the connector turns the corner over that stretch (D82, acceptance T25)
	double MinStepM = 1.0;                       // spacing in the tightest bends
	double BendStepFactor = 0.25;                // spacing in a bend: this x the radius of the bend (between MinStepM and StepM)
	// sight
	double SightCapM = 300.0;
	double EyeM = 1.1;
	double ObjectM = 0.6;
	double SightChordStepM = 1.5;
	bool bSightThroughJunctions = true;          // at a road end the look goes on along the connector that turns least and onto the road it leads to (up to SightCapM, through at most SightHops junctions)
	int32 SightHops = 16;
	double SightGroupAngle = 0.003;              // ... plus this share of the distance (the ground is smooth at that scale)
	double SightGroupLateralM = 0.25;            // the long looks through junctions share the ground profile of one ray between the points that lie within this of it
	// verge and what lies beyond
	double VergeScanM = 6.0;                     // usable verge looked for up to this far beyond the carriageway edge
	double VergeSlope = 0.18;                    // steepest cross slope of ground a vehicle can stand on
	double VergeBandM = 0.8;                     // and the most it may differ from the level of the carved verge
	double SinkM = 0.45;                         // the carve puts the ground this far under the road surface
	double CutRiseM = 1.0;                       // ground that rises this much within 4 m of the verge: a rock cut
	double DropFallM = 1.5;                      // ground that falls this much within 10 m of the verge: a drop
	// speed limits (flow target, km/h) by class; hill = mean grade of the road above HillGrade
	double HillGrade = 0.03;
	double HillKmh[6] = { 50, 45, 40, 30, 25, 15 };
	double PlainKmh[6] = { 70, 60, 50, 40, 30, 20 };
	double BridgeCapKmh = 40.0, TunnelCapKmh = 50.0;
	double MinLimitKmh = 5.0, MaxLimitKmh = 200.0;   // a posted limit outside these is clamped (the reader of the traffic plugin refuses under 1 and over 200 km/h)
	// controls (traffic signals, stop and give-way signs, crossings, toll booths, gates, level crossings, traffic calming): the nodes the extractor found, in game metres
	TArray<FHtsRoadControl> Controls;
	double ControlPadM = 10.0;                   // a signal, stop or give-way node belongs to the junction whose centre is within the pad radius + this
	double ControlRoadM = 12.0;                  // a crossing, toll, gate, level crossing or calming node lies on a road when it is within this of its centre line
	bool bLevelCrossingPlaces = false;           // write level crossings as places of kind "levelcrossing" (a new value of the schema: only with the traffic plugin's yes, its reader refuses an unknown place kind)
	double SignalGreenS = 24.0, SignalAmberS = 3.0, SignalClearS = 3.0;    // every phase takes green + amber + all-red
	// connectors
	double StraightDeg = 20.0;                   // turns up to this are straight
	double ShallowDeg = 45.0;                    // turns up to this at a junction of three or more arms are a merge or a diverge
	double LateralAccel = 3.0;                   // m/s2 a driver accepts in a turn
	double MinTurnKmh = 6.0;
	double TurnWindowM = 4.0;                    // the bend of a connector is averaged over this length (the length of a vehicle) when its speed is worked out: the cubic's tightest point alone is no bend a vehicle drives
	double TurnMinPathM = 2.0;                   // a connector shorter than this (a joint whose road ends coincide) has no bend: the speed is the roads' limit
	double UTurnMaxKmh = 10.0;                   // a vehicle turning round does not carry speed
	double ThroughMaxTurnDeg = 35.0;             // a joint whose roads continue each other within this turn (lanes, one-way and roundabout flags agreeing) is "through"
	double UTurnPadM = 18.0;                     // a pad whose narrowest width is at least this lets vehicles turn round
	double ConflictSepM = 1.8;                   // two paths closer than this share the space (merge and diverge conflicts)
	int32 ConnectorSamples = 32;                 // segments of the polyline a connector is sampled into for the conflicts (the audit uses the same)
	double HairpinChordGrade = 0.25;             // a turn of more than HairpinTurnDeg between two arms whose mouths lie at heights that the chord between them would climb at more than this (the legs of a switchback that meet at one node: a left turn of 5 m over 3.6 m of rise) goes through the node, as the road does, not across the cliff between the mouths; 0 = never
	double HairpinTurnDeg = 100.0;
	double HairpinHandleMaxM = 14.0;             // the longest handle of such a path
	double PathGradeMax = 0.35;                  // test T24: no connector climbs more than this over any PathGradeWindowM of its path
	double PathGradeWindowM = 5.0;
	// components
	double SpawnMinLengthM = 3000.0;
	// what the acceptance tests do besides checking the graph against its sources
	bool bCheckDeterminism = true;               // T12: build the graph again on one thread and compare the file text
	bool bCheckRoundTrip = true;                 // T13: write, read back, compare, write again
	// passing places
	double PassMinLenM = 20.0, PassMaxLenM = 50.0;
	double PassCarM = 2.2, PassTruckM = 3.0;     // usable width beside the carriageway that a car / a lorry needs
	double PassBendCurv = 1.0 / 60.0;            // |curvature| above this is a bend
	double PassCrestDGrade = 0.04;               // a fall of the grade by this over 20 m is a crest
	double PassNarrowRoadM = 5.6;                // roads narrower than this want a place every PassSpacingM
	double PassSpacingM = 500.0;
	double PassSeeM = 30.0;                      // the place must be seen from this far before and after it
	double PassMinSightM = 40.0;
	bool bSingleThread = false;                  // (test of determinism)
	bool bSight = true;
};

/** Everything the stage reads from one generator pass. The pointers must stay valid while the builder (or the audit that re-runs it) works. */
struct HTSWORLDGENCORE_API FHtsRoadGraphInputs
{
	const FHtsRoadNetwork* Net = nullptr;                // the prepared network the final mesh was built from
	const FHtsMeshedStrips* Strips = nullptr;            // the strips of that mesh (index = road index of Net)
	const TArray<FHtsPadHull>* Hulls = nullptr;          // the junction surfaces of that mesh
	const FHtsHeightField* Ground = nullptr;             // the carved ground (sight, verge, drop)
	FHtsGeoRef Geo;
	FString Region, Run;
	FHtsRoadGraphOptions Options;
};

class HTSWORLDGENCORE_API FHtsRoadGraphBuilder
{
public:
	/** Builds the graph. Returns false (and says why in Stats' log lines) only when the inputs are missing. */
	static bool Build(const FHtsRoadGraphInputs& In, FHtsRoadGraph& Out, FHtsRoadGraphStats& Stats);

	/** Usable width of a pad: the narrowest width of its outline (rotating over the edge directions). 0 when there is no outline. */
	static double OutlineMinWidth(const TArray<FVector2d>& Outline);

	/** Position (xy), travel direction and height of the lane centre `Lane` of the vehicles that travel INTO the junction over `End` of the road (arrival) or OUT of it (departure). */
	static void LanePoint(const FHtsGraphRoad& R, int32 End, int32 Lane, bool bArrival, FVector3d& OutP, FVector2d& OutDir);

	/** Lanes of the vehicles that travel into / out of the junction at this end of the road. */
	static int32 LaneCount(const FHtsGraphRoad& R, int32 End, bool bArrival);

	/** Point of a connector's Bezier at t (x, y, z). */
	static FVector3d BezierAt(const double B[12], double T);
};

namespace HtsRoadGraphIo
{
	/** The file text of the graph (UTF-8, always the same key order and number format); the FNV-1a hash of the text (with the hash field taken as zeros) is written into the header and returned in OutHash. */
	HTSWORLDGENCORE_API void WriteJson(const FHtsRoadGraph& Graph, TArray<uint8>& OutBytes, FString* OutHash = nullptr);

	/** Writes the file and sets Graph.Hash. */
	HTSWORLDGENCORE_API bool SaveJson(FHtsRoadGraph& Graph, const FString& File, FString& OutError);

	/** Reads a graph file. The file is never trusted: every array length, index and number is checked, a file with faults returns false and a readable list of them. `Bytes` is modified (in-situ parse). */
	HTSWORLDGENCORE_API bool ParseJson(TArray<uint8>& Bytes, FHtsRoadGraph& Out, TArray<FString>& OutFaults);

	HTSWORLDGENCORE_API bool LoadJson(const FString& File, FHtsRoadGraph& Out, TArray<FString>& OutFaults);

	/** FNV-1a, 64 bit. */
	HTSWORLDGENCORE_API uint64 Fnv1a(const uint8* Data, int64 Num, uint64 Seed = 14695981039346656037ull);
}

namespace HtsRoadGraphAudit
{
	/** Acceptance tests T01-T20 of the road graph (group "graph"). Needs In.Graph and In.GraphInputs; adds the offenders of a failed test to the defect register when one is given. */
	HTSWORLDGENCORE_API void Run(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Defects);

	/** T18 (every control is placed within reach of its road or listed), T19 (one-way roads have no backward lane and no backward connector, and match the network), T20 (keys are unique and the same on a second build): called by Run. SecondKeys (the road keys of the build on one thread that T12 makes) may be null. */
	HTSWORLDGENCORE_API void RunTags(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Defects, const TArray<FString>* SecondKeys);

	/** Acceptance tests T21-T24 (connector speeds and shapes, loop roads, joints that are plain continuations, connector grades). */
	HTSWORLDGENCORE_API void RunFindings(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Defects);
}

/** Traffic controls (traffic signals, stop and give-way signs, crossings, toll booths, gates, level crossings, calming) snapped to the graph; the file format of controls.json (game metres). */
namespace HtsRoadGraphControls
{
	/** Reads controls.json: {"controls": [{"x", "y", "kind", "dir", "ways": [ids], "id"}, ...]} or a bare array of such objects. Kinds: signals, stop, give_way, crossing, calming, toll, gate, level_crossing, camera. Returns false (and says why) only when the file cannot be read or is no JSON; an entry with a kind or a position it cannot use is skipped and counted in OutSkipped. */
	HTSWORLDGENCORE_API bool Load(const FString& File, TArray<FHtsRoadControl>& Out, int32& OutSkipped, FString& OutError);

	/** Signals, stop and give-way: the junction and the arm. Called after the arms are made and before the connectors. */
	void AttachToJunctions(const FHtsRoadGraphInputs& In, FHtsRoadGraph& G, FHtsRoadGraphStats& Stats);

	/** The signal plans (phases of the connectors of every signalised junction). Called after the connectors are made. */
	void BuildSignals(const FHtsRoadGraphInputs& In, FHtsRoadGraph& G, FHtsRoadGraphStats& Stats);

	/** Crossings, calming, toll, gate, level crossing: places on the nearest road. Adds to the per-road place lists before they are sorted. */
	void AddPlaces(const FHtsRoadGraphInputs& In, FHtsRoadGraph& G, TArray<TArray<FHtsGraphPlace>>& PerRoad, FHtsRoadGraphStats& Stats);

	/** Second computation for T18: the junction (index) a signal, stop or give-way node belongs to, -1 none; the road (index) a place node lies on, -1 none. Brute force over every junction / road. */
	HTSWORLDGENCORE_API int32 NearestJunction(const FHtsRoadGraph& G, const FHtsRoadControl& C, double PadM, int32 MinArms, double* OutDistM = nullptr);
	HTSWORLDGENCORE_API int32 NearestRoad(const FHtsRoadGraph& G, const FHtsRoadControl& C, double ReachM, double* OutDistM = nullptr);
}
