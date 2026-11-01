#pragma once

#include "CoreMinimal.h"
#include "HtsCorridorOsm.h"
#include "HtsGeodesy.h"
#include "HtsRoadWidth.h"
#include "HtsTerrainGen.h"

/**
 * The real-scale corridor (producer directive of 2026-10-29, Phase 2): a bounded set of roads at 1:1 horizontally and vertically, from the OSM snapshot and the SRTM tile, with every
 * source value kept apart from what is derived from it.
 *
 *  grid       a ground grid (transverse Mercator, origin and central meridian at the corridor centre, scale 1 + h/R at the mean height): grid metres = ground metres within a few ppm;
 *             x east, y north, z = SRTM height (EGM96 orthometric), metres; no game scale anywhere.
 *  route      the shortest drivable path through the waypoints over the OSM graph (motor roads only).
 *  roads      every drivable OSM way with a node within BufferM of the route, whole (not cut at the buffer): none is dropped, none is merged, none is moved.
 *  processed  each road's centreline: every free OSM corner rounded by a circular arc (CornerRadii: tangents to the middle of the shorter neighbour segment, which on a mapped
 *             curve is the curve's own circle, and never more than PlanToleranceM, OSM's positional accuracy, from the node), ends and nodes shared with another road kept exactly;
 *             densified to at most StepM; heights from the DEM, then a Gaussian of SigmaZM along the road on the heights only (a road cannot follow the 30 m surface model's canopy steps).
 *  surface    the carriageway ribbon: half the record's final width either side of the processed centreline. Collision = the same vertices. Lane graph = the same centreline and the
 *             same width (two lanes of width/2 from 5.5 m, else one). Where the inside of a bend is tighter than the half-width, the ribbon would fold: that is reported, not hidden.
 */
namespace HtsCorridor
{
	struct FSpec
	{
		FString Name;
		TArray<FVector2d> Waypoints;      // (lat, lon) in order; the route passes them all
		double BufferM = 150.0;
		double StepM = 5.0;
		double SigmaZM = 30.0;
		double SquareM = 0.0;             // > 0: every drivable way in this square (the terrain's, centred on the route's extent) is a road, cut at its edge (producer 30 Oct: the whole network); 0 = the buffer of the route
		double SquareMarginM = 100.0;     // ... less this each side (the terrain square is centred on the processed route: a little off; the meshes stay on the terrain)
		FVector2d SquareCentre = FVector2d(NAN, NAN);   // R2a (region button): the square's centre (lat, lon) when given, a tile of a region at its grid position; else the route's extent
		FIntPoint Tile = FIntPoint(0, 0);   // R2c: with SquareCentre = the region's anchor, the square is tile (i, j): the anchor + (i, j) x SquareM in the grid (x east, y north), on the quad grid
		double GridHeightM = NAN;         // R2c: the ground grid's height (its scale 1 + h / R) when given: one frame for every tile of a region (regions.json grid_height_m); else the route's mean
		double ZScale = NAN;              // R2c: the region's landscape z scale (regions.json z_scale) when given: every tile quantises its heights on one lattice, so a shared vertex reads the same height on both tiles (BuildTerrain); else per square from its DEM range
		double PlanToleranceM = 6.0;      // corner fit: a node moves at most this far (OSM vs Ordnance Survey: 6 m mean offset, Haklay 2010, Env. Plan. B 37(4)); 0 = OSM polyline as mapped
		// the grade-limited profile (GL1, 31 Oct 2026): after the Gaussian, a road's grade is capped by the exceptional gradient of its terrain class (IRC:52-2019 Table 6.12: mountainous terrain 7 %, steep
		// terrain 8 %; cl. 2.1-2.2: steep = a cross slope over 60 %, mountainous 25-60 %; the table's "above 3,000 m" column takes the mountainous values), inside hairpin bends by cl. 6.10.1(e) (1 in 40 over
		// the bend and its transitions, cl. 6.10.1(d)), then rounded at the grade changes by the minimum vertical curve of Table 6.13 for the class's ruling design speed (Table 6.4). The DEM-anchored
		// profile read 60 of the NH's 180 km over 7 % and 30 km over 10 % (C19 after I1), which no built road has. Village roads 10 % and tracks 15 % are design values (no code text on disk; village
		// tracks are that steep); decks 5 % (the ruling gradient). The limiting gradient (6 %) and cl. 6.9.1.6's 100 m rule for exceptional stretches are reported by C19, not enforced.
		double GradeMaxMountain = 0.07;   // NH / SH / MDR in mountainous terrain (exceptional, Table 6.12)
		double GradeMaxSteep = 0.08;      // ... in steep terrain (a cross slope over SteepCrossSlope, below 3,000 m)
		double SteepCrossSlope = 0.60;    // cl. 2.1
		double GradeMaxMinor = 0.10;      // ODR / VR: design value
		double GradeMaxTrack = 0.15;      // track, service: design value
		double HairpinMaxGrade = 0.025;   // inside a hairpin bend on the numbered classes, cl. 6.10.1(e): 1 in 40 ...
		double HairpinTransitionM = 15.0; // ... over the bend plus its transition curves, cl. 6.10.1(d)
		double DeckMaxGrade = 0.05;       // bridge decks: the lower end is raised to this
		TSet<int64> LevelDeckWays;        // G14 (31 Oct): bridge ways whose deck is level by design (the register's masonry arches, HtsBridgeGlue::LevelDeckWays; the bridge-builder: an arch frame has no gradient):
		                                  // the profile over them is level at the higher end (LevelDeck), the approaches pinned to it (JoinHeights); bridge:structure=arch in the tags does the same
		double VerticalCurveMainM = 30.0; // Table 6.13 at 50 km/h (NH / SH ruling design speed in mountainous terrain, Table 6.4): a grade change is spread over at least this
		double VerticalCurveMdrM = 20.0;  // 40 km/h (MDR)
		double VerticalCurveMinorM = 15.0;// up to 35 km/h (ODR / VR); tracks none
	};

	/** A point feature of the corridor (street lamp, bus stop, crossing, barrier, place, ...): source tags + grid position. */
	struct FFeature
	{
		int64 NodeId = 0;
		FString Kind;                     // the classifying tag as "key=value"
		FVector2d LatLon = FVector2d::ZeroVector;
		FVector3d Grid = FVector3d::ZeroVector;
		const FHtsOsmNodeRec* Source = nullptr;
	};

	/**
	 * What lies beside a carriageway edge, from the DEM alone (graph v2, agreed with traffic 30 Oct 2026: DEM-derived and labelled, low confidence). The ground's slope from the edge
	 * out to EdgeReachM: wall = rises by EdgeSlope m/m or more (hillside, cut), drop = falls by that much (valley side, fill, cliff), open = in between. A 30 m surface model cannot
	 * see a parapet, a retaining wall or a 1 m ditch: "wall" is rising ground, not a built wall. Bridges and tunnels are "structure" (the DEM shows the valley or the hill).
	 */
	enum class EEdge : uint8 { Open, Wall, Drop, Structure, Unknown };
	constexpr double EdgeReachM = 10.0;
	constexpr double EdgeSlope = 0.35;    // design value (about 19 degrees): steeper than a vehicle leaves the road over and comes back
	constexpr double EdgeMinRunM = 10.0;  // shorter runs join a neighbour (the DEM's 30 m cells make shorter ones noise)
	struct FEdgeRun { double S0 = 0.0, S1 = 0.0; EEdge Kind = EEdge::Unknown; double Slope = 0.0; };   // s along the processed centreline; Slope = mean over the run, + rising away from the road
	HTSWORLDGENCORE_API const TCHAR* EdgeName(EEdge K);

	/** Both sides of a line (left = left of the direction of the points): runs that tile [0, length]. Ground(x, y) is the DEM in grid metres (NaN = no data). */
	HTSWORLDGENCORE_API void EdgeKinds(const TArray<FVector3d>& Centre, double HalfWidthM, bool bStructure, TFunctionRef<double(double, double)> Ground, TArray<FEdgeRun>& OutLeft, TArray<FEdgeRun>& OutRight);

	struct FRoad
	{
		// ---- source (as mapped)
		const FHtsOsmWayRec* Source = nullptr;
		TArray<int64> NodeIds;            // the way's nodes inside the snapshot, in order
		TArray<FVector2d> LatLon;
		bool bClipped = false;            // some of the way's nodes lie outside the snapshot box
		// ---- derived
		FString Highway;
		HtsRoadWidth::FRecord Width;
		TArray<FVector3d> OsmGrid;        // the OSM vertices on the grid, z = DEM
		TArray<double> CornerR;           // the arc radius at each OSM vertex (0 = kept as mapped: an end, a shared node, a straight); empty = none rounded
		FVector2d EndTangentStart = FVector2d::ZeroVector, EndTangentEnd = FVector2d::ZeroVector;   // R2e: the plan's tangent at an end that meets a bridge deck end to end (the deck's axis, into the deck): the last EndBlend*M are bent onto it (PlanOf); zero = none
		double EndBlendStartM = 0.0, EndBlendEndM = 0.0;
		TArray<FVector3d> Centre;         // processed centreline
		TArray<double> DemZ;              // DEM height at each processed point (before the height smoothing)
		TArray<double> DemSlope;          // the DEM's own slope (tan) at each processed point, central differences over +-15 m (the SRTM post spacing): C06's envelope
		TArray<double> DemEdgeL, DemEdgeR;    // the natural ground (DEM) at the left / right carriageway edge of each processed point: walls, parapets and W-beam key on it minus the road (graph v2 gl / gr)
		double GradeCap = 0.0;            // G14c: the grade cap GradeProfile graded this road with (the class / terrain cap times GradeRelax): the cone a pinned end is graded with
		double GradeRelax = 1.0;          // GL1: the factor the road's grade cap was relaxed by so that the profile stays inside the DEM's own envelope (1 = the class cap held)
		bool bOnRoute = false;
		bool bBridge = false, bTunnel = false, bOneway = false;
		bool bLevelDeck = false;          // G14c: a deck level by design (Spec.LevelDeckWays / bridge:structure=arch): LevelDeckHeight and the pinned approaches run after every profile
		bool bCappedDeck = false;         // G14p: DeckProfile raised this deck's lower end to the cap; its approaches are pinned to the ends like a level deck's
		int32 Lanes = 1;                  // graph lanes (both directions)
		TArray<FEdgeRun> EdgeL, EdgeR;    // EdgeKinds of the processed centreline
		HTSWORLDGENCORE_API double LengthM() const;   // 3D length of the processed centreline (exported: the tests read it)
	};

	struct FRouteLeg { int32 Road = INDEX_NONE; int32 From = 0, To = 0; };     // a stretch of a road between two of its node indices (From > To = driven against the way)

	struct FHairpin
	{
		int32 Road = INDEX_NONE;
		double AtM = 0.0;                 // along the processed centreline
		FVector3d Apex = FVector3d::ZeroVector;
		double TurnDeg = 0.0;             // heading change within WindowM
		double RadiusM = 0.0;             // smallest radius of the centreline at the apex (3-point fit over 10 m chords)
	};

	/** G14c: one approach of a level deck: the road, the shared node, the pin (dz = the level height minus the road's own height there), the road's own grade away from the node (+ = climbing
	 *  away), the cap it is graded with, and the blend the pin takes: |dz| / (cap + own grade when the pin raises the node, cap - own grade when it lowers it). */
	struct FDeckApproach { int64 Way = 0; int64 Node = 0; double OwnZ = 0.0, OwnGrade = 0.0, CapGrade = 0.0, DzM = 0.0, BlendM = 0.0; };
	/** G14c: a deck levelled by design (a masonry arch): its chord ends, the height chosen (LevelDeckHeight) and why, the approaches pinned to it. */
	struct FDeckLevel { int64 Way = 0; double Z0 = 0.0, Z1 = 0.0, HeightM = 0.0; FString Rule; TArray<FDeckApproach> Approaches; };

	/** R2c (31 Oct 2026): a road end on the square's boundary (the tile's edge): a synthetic node (Node < 0) where a way's segment crosses it, or a mapped node on the line. Its height is
	 *  pinned (HeightM: the way's DEM heights smoothed along the WHOLE way at that point, the same number on both tiles) and the road graded again from it (PinEndGrade, BlendM). */
	struct FEdgeEnd
	{
		int64 Way = 0;
		int64 Node = 0;
		int32 Road = INDEX_NONE;
		bool bAtStart = false;
		FVector3d P = FVector3d::ZeroVector;   // grid metres, z = the pinned height
		FVector2d Out = FVector2d(0, 0);       // the unit tangent out of the square
		double WidthM = 0.0;
		double HeightM = 0.0;
		double BlendM = 0.0;
	};

	struct FCorridor
	{
		FSpec Spec;
		HtsGeodesy::FTransverseMercator Grid;
		double MeanHeightM = 0.0;
		FString DemTiles;                 // which tiles were read
		TArray<FRoad> Roads;
		TArray<FRouteLeg> Route;
		TArray<FVector3d> RouteLine;      // processed route polyline (grid)
		TArray<FFeature> Features;
		TArray<int64> ExcludedWays;       // drivable ways of the snapshot near the route that were NOT taken, with reasons in ExcludedWhy
		TArray<FString> ExcludedWhy;
		int32 JoinPins = 0;               // JoinHeights: road passes through a shared node that were moved to another road's height there ...
		double JoinMaxM = 0.0;            // ... and the largest move
		double JoinMaxGrade = 0.0;        // ... and the steepest grade a correction adds (m/m)
		int32 DecksCapped = 0;             // GL1: bridge decks whose lower end was raised to DeckMaxGrade (the DEM averaged the gorge under it)
		int32 DecksLevelled = 0;           // G14: bridge decks levelled by design (Spec.LevelDeckWays or bridge:structure=arch)
		TArray<FDeckLevel> DeckLevels;     // G14c: ... each with its height, rule and pinned approaches (the Kosi report)
		FVector2d SquareCentreXY = FVector2d(NAN, NAN);   // R2c: the square's centre in the grid (square mode), SquareHalfM its half side less the margin: the cut lines
		double SquareHalfM = 0.0;
		TArray<FEdgeEnd> EdgeEnds;         // R2c: every road end on the square's boundary, pinned (corridor.json edge_ends; HtsCorridorTiles::CheckSeams)
	};

	/**
	 * Roads that share an OSM node meet at one height there (each road's heights are smoothed on their own, so two roads disagree by up to a few metres at their junction). Ranking:
	 * bridges and tunnels first (their straight line is kept), then the better class, the longer road, the lower index. Each road, in rank order, takes the height of the best-ranked
	 * road through each of its shared nodes (and a road that passes its own node twice takes its first pass's height); the correction fades along the road over max(JoinBlendM,
	 * 1.5 |dz| / JoinMaxAddedGrade), so it adds at most JoinMaxAddedGrade to the road's own grade (exact at every pinned node, linear between two pins closer than their two
	 * blend lengths) and is a straight line on a bridge or tunnel. The plan position is never touched. Returns JoinMaxM;
	 * Build calls it after the height smoothing.
	 */
	constexpr double JoinBlendM = 30.0;
	constexpr double JoinMaxAddedGrade = 0.05;    // design value: a junction height correction adds at most 5 % to the road's own grade
	HTSWORLDGENCORE_API double JoinHeights(FCorridor& C);

	/** Drivable by a motor vehicle (OSM highway value, _link included): motorway .. service, track, road. */
	HTSWORLDGENCORE_API bool IsDrivable(const FString& Highway);

	/** The DEM's stated accuracy, SRTM: 16 m absolute vertical at 90 % (the mission specification, LE90), and about 9 m absolute horizontal at 90 % (Eurasia 8.8 m, Rodriguez et al. 2006,
	 *  JPL D-31639, table from the paper's summary: to re-read). A horizontal error on a slope is a height error: the per-point envelope of C06 is Le90 + Horizontal x slope. */
	constexpr double DemLe90M = 16.0;
	constexpr double DemHorizontalM = 9.0;
	/** The sanity bound of C06 on every point: three times the LE90 (a normal error model puts 16 m at 1.645 sigma, so 48 m is 4.9 sigma: one point in 1.5 million; a profile further from the DEM
	 *  than that is a processing fault, not the DEM's uncertainty) plus the slope term. A design value; the 1 x envelope is reported as information. */
	constexpr double DemMaxFactor = 3.0;
	HTSWORLDGENCORE_API double DemToleranceM(double Slope);

	/** Bilinear SRTM height at (lat, lon) from a mosaic (pixel-is-point, row 0 = LatMax). NaN outside the mosaic. */
	HTSWORLDGENCORE_API double DemHeight(const FHtsDemMosaic& M, double Lat, double Lon);

	/** Densifies a polyline: the OSM vertices stay, points are added on the segments so that no step is longer than StepM. */
	HTSWORLDGENCORE_API void Densify(const TArray<FVector2d>& In, double StepM, TArray<FVector2d>& Out, TArray<int32>* OutVertexAt = nullptr);

	/** Corner fit: the radius of the arc at each vertex. The arc's tangent points lie at the middle of the shorter neighbour segment (an evenly mapped curve gives back its circle,
	 *  the one tangent to its chords), shrunk until the node lies at most ToleranceM from the arc. 0 at the ends, at Fixed vertices, on straights (under CornerMinTurnDeg) and at
	 *  reversals (over CornerMaxTurnDeg: a mapping spike, not a bend). ToleranceM <= 0: all 0. */
	constexpr double CornerMinTurnDeg = 0.1;
	constexpr double CornerMaxTurnDeg = 179.0;
	constexpr double ArcMaxStepDeg = 10.0;  // design value: an arc turns at most this much between two points (a 7 m hairpin arc gets 12 points, not 3)
	HTSWORLDGENCORE_API void CornerRadii(const TArray<FVector2d>& In, const TArray<bool>& Fixed, double ToleranceM, TArray<double>& OutR);

	/** The fitted plan: each vertex with a radius > 0 becomes its arc (points at most StepM and ArcMaxStepDeg apart), the straight pieces between are densified as Densify does.
	 *  OutVertexAt: the point of each vertex (the arc's middle point, the one nearest the node, for a rounded one). All radii 0 = Densify exactly. */
	HTSWORLDGENCORE_API void FitPlan(const TArray<FVector2d>& In, const TArray<double>& CornerR, double StepM, TArray<FVector2d>& Out, TArray<int32>* OutVertexAt = nullptr);

	/** A road's processed plan: FitPlan of its OSM vertices with its CornerR (Densify when it has none). Every reader of node stations goes through this. */
	HTSWORLDGENCORE_API void PlanOf(const FRoad& R, double StepM, TArray<FVector2d>& Out, TArray<int32>* OutVertexAt = nullptr);

	/** Gaussian of Sigma metres over the heights along the line (the plan position is not touched); the ends keep their weight (no pull toward zero). */
	HTSWORLDGENCORE_API void SmoothHeights(TArray<FVector3d>& Pts, double SigmaM);


	/** The grade cap of a road (FSpec::GradeMax*): the numbered classes by terrain class (the median DEM slope at the road: mountainous or steep, cl. 2.1-2.2; above 3,000 m the mountainous values), ODR / VR, tracks. */
	HTSWORLDGENCORE_API double GradeMaxOf(const FString& Highway, const FSpec& Spec, double TerrainSlope, double AltitudeM);

	/** The minimum vertical curve of a road's class (FSpec::VerticalCurve*, Table 6.13 by the ruling design speed of Table 6.4); 0 for tracks. */
	HTSWORLDGENCORE_API double VerticalCurveOf(const FString& Highway, const FSpec& Spec);

	/** Keeps the grade along the line within MaxGrade (m per m): the largest MaxGrade-limited profile under the heights and the smallest over them, their middle (the Lipschitz envelope, which
	 *  minimises the largest deviation). Where the heights already keep the grade nothing moves; a stretch steeper than the cap gets the cap and deviates by (its grade - cap) x half its length at
	 *  its ends; the ends of the line move too; the plan is not touched. The second form takes a cap per point (a segment's cap is the smaller of its ends'). */
	HTSWORLDGENCORE_API void GradeLimit(TArray<FVector3d>& Pts, double MaxGrade);
	HTSWORLDGENCORE_API void GradeLimit(TArray<FVector3d>& Pts, const TArray<double>& MaxGrade);

	/** The whole grade-limited profile of one road: its terrain class and cap, the hairpin bends' cap on the numbered classes, the envelope, then the vertical curves (a Gaussian of a third of the
	 *  minimum curve length). Reads DemSlope / DemEdgeL / DemEdgeR when they are there. */
	HTSWORLDGENCORE_API void GradeProfile(FRoad& R, const FSpec& Spec);

	/** A deck or a bore runs straight between its ends (the DEM shows the valley or the hill, not the structure); with MaxGrade > 0 a deck steeper than it has its lower end raised
	 *  to the cap (the DEM's posts average the gorge under that end): true when it did. */
	HTSWORLDGENCORE_API bool DeckProfile(TArray<FVector3d>& Pts, double MaxGrade);

	/** G14: a deck that is level by design (a masonry arch): every point at HeightM. */
	HTSWORLDGENCORE_API void LevelDeck(TArray<FVector3d>& Pts, double HeightM);

	/** G14c: the level height of such a deck (head 31 Oct): the MEAN of its two chord ends (each approach takes about half the DEM's step), the higher end and then the lower end only
	 *  when a mean-height approach could not take its pin within the limits: IRC:52-2019 Table 6.12 (mountainous terrain: ruling 5 %, exceptional 7 %) and cl. 6.9.1.6 (an exceptional
	 *  stretch at most 100 m), tried as ruling first (any blend), then exceptional (a blend of at most 100 m), per candidate; the approach's cap is its own class cap when that is lower.
	 *  Fills each approach's DzM and BlendM for the height chosen; OutRule names the candidate and the limit used ("mean, ruling 5 %" ...), with RISK when none fits. Design value until a
	 *  Kosi photo or survey (Docs/BRIDGE_KIT.md R1 / R2). */
	HTSWORLDGENCORE_API double LevelDeckHeight(double Z0, double Z1, TArray<FDeckApproach>& Approaches, FString& OutRule);

	/** G14c: an approach pinned to a deck BEFORE it is graded: its end set to HeightM, every point brought inside the cone |z - HeightM| <= MaxGrade x distance from that end, then the
	 *  Lipschitz envelope (GradeLimit) so the whole road stays within MaxGrade; the end stays exactly at HeightM (no step at the abutment). Returns the cone's reach |dz| / MaxGrade in metres. */
	HTSWORLDGENCORE_API double PinEndGrade(TArray<FVector3d>& Pts, bool bAtStart, double HeightM, double MaxGrade);

	/** The numbered classes (NH / SH / MDR: trunk, primary, secondary, tertiary and their links) and the tracks (track, service). */
	inline bool IsMainClass(const FString& Highway) { return Highway.StartsWith(TEXT("trunk")) || Highway.StartsWith(TEXT("primary")) || Highway.StartsWith(TEXT("secondary")) || Highway.StartsWith(TEXT("tertiary")); }
	inline bool IsTrackClass(const FString& Highway) { return Highway.StartsWith(TEXT("track")) || Highway == TEXT("service"); }

	/** Signed curvature radius at every point from the circle through the points ChordM before and after (along the line); +inf on a straight. */
	HTSWORLDGENCORE_API void Radii(const TArray<FVector3d>& Pts, double ChordM, TArray<double>& Out);

	/** Hairpins of a line: a heading change of at least MinTurnDeg within WindowM (the 19:1 generator's own definition: 120 degrees within 60 m). */
	HTSWORLDGENCORE_API void FindHairpins(const TArray<FVector3d>& Pts, double MinTurnDeg, double WindowM, TArray<FHairpin>& Out);

	/** Builds the corridor from a snapshot and the DEM folder. */
	HTSWORLDGENCORE_API bool Build(const FHtsCorridorOsm& Osm, const FString& DemFolder, const FSpec& Spec, FCorridor& Out, FString& OutError);

	// ---------------------------------------------------------------------------------------------------------------------------------------------------- the rigid truck
	/** Plan dimensions of a rigid truck (from Data/Vehicles/catalogue.json via ReadTruck). */
	struct FTruck
	{
		FString Id;
		double WheelbaseM = 0.0;          // steered axle to the middle of the rear tandem
		double FrontOverhangM = 0.0;      // steered axle to the front bumper
		double RearOverhangM = 0.0;       // tandem middle to the rear end
		double BodyWidthM = 0.0;          // widest body part (mirrors excluded)
		double MaxSteerDeg = 0.0;         // of the steered wheels (bicycle model)
	};

	/** Reads a truck's dimensions from the vehicle catalogue (axles, body box, cab box, size). */
	HTSWORLDGENCORE_API bool ReadTruck(const FString& CatalogueFile, const FString& VehicleId, FTruck& Out, FString& OutError);

	/** Low-speed steady turn with the front axle's centre on a circle of radius FrontPathR: the swept path (outer front corner minus inner rear body corner). */
	struct FSweep
	{
		bool bSteerable = false;          // the turn needs no more than MaxSteerDeg
		double RearAxleR = 0.0;           // radius of the rear tandem's middle
		double OuterR = 0.0, InnerR = 0.0;
		double SweptWidthM = 0.0;         // OuterR - InnerR
		double SteerDeg = 0.0;
	};
	HTSWORLDGENCORE_API FSweep Sweep(const FTruck& T, double FrontPathR);

	/**
	 * A bend of centreline radius Rc on a carriageway of WidthM: the driver may put the front axle anywhere across it; the best placement decides. NeedM = how far the swept path
	 * leaves the carriageway (0 = fits); bSteerable false = no placement is within the steering lock (the truck must reverse or shunt). Nothing is widened: this classifies.
	 */
	struct FHairpinFit { bool bSteerable = false; double NeedM = 0.0; double FrontPathR = 0.0; double SweptWidthM = 0.0; };
	HTSWORLDGENCORE_API FHairpinFit FitBend(const FTruck& T, double CentreRadiusM, double WidthM);

	// ---------------------------------------------------------------------------------------------------------------------------------------------------- reports
	/** Tag coverage of a set of ways: per highway class, the share of ways and of km that carry each key of the directive's list, plus the point features. Markdown text. */
	HTSWORLDGENCORE_API FString TagCoverage(const FHtsCorridorOsm& Osm, const TArray<const FHtsOsmWayRec*>& Ways, const TArray<const FHtsOsmNodeRec*>& Nodes, const FString& Title);

	/** One acceptance result. */
	struct FTest
	{
		FString Id, What;
		bool bPass = false;
		double Value = 0.0, Limit = 0.0;
		FString Unit, Detail;
	};

	/** The geography acceptance tests (directive Part 10.1) on a built corridor. */
	HTSWORLDGENCORE_API void Accept(const FCorridor& C, const FHtsCorridorOsm& Osm, const FHtsDemMosaic& Dem, const FTruck& Truck, TArray<FTest>& Out);

	/**
	 * A square landscape on the corridor grid at 1:1 (the first step of the corridor's own level): vertex (0, 0) at the north-west corner, columns east, rows south, QuadM apart,
	 * heights = the DEM at each vertex (through the grid's inverse), stored as Unreal landscape values: world z (cm) = ActorZM * 100 + (v - 32768) * ZScale / 128. ZScale is chosen
	 * from the data (the range plus 10 m either side fills the 16 bits), so no relief is clipped and nothing is scaled: a step is ZScale / 128 cm.
	 */
	struct FTerrain
	{
		int32 Verts = 0;
		double QuadM = 0.0;
		double X0 = 0.0, Y0 = 0.0;        // grid metres of vertex (0, 0): west and north edge
		double ActorZM = 0.0, ZScale = 0.0;
		double ZMin = 0.0, ZMax = 0.0;    // DEM heights inside the square
		TArray<uint16> R16;               // row-major, row 0 = north
		double HeightM(int32 Col, int32 Row) const { return ActorZM + (double(R16[int64(Row) * Verts + Col]) - 32768.0) * ZScale / 12800.0; }
	};

	/** Builds the square of Verts x Verts vertices centred on the route's extent. Refuses fewer than 2 or more than 46,340 vertices a side (int32 array limit) and a square that leaves the DEM. */
	HTSWORLDGENCORE_API bool BuildTerrain(const FCorridor& C, const FHtsDemMosaic& Dem, int32 Verts, double QuadM, FTerrain& Out, FString& OutError);

	/** Writes the .r16 (little-endian uint16, row 0 = north) and a JSON with the numbers an import needs (verts, quad, actor z, z scale, the grid, the DEM) and the route start
	 *  ("start": grid x, y, z of the first route point and the unit direction dx, dy toward the route 10 m on: the level's player start). */
	HTSWORLDGENCORE_API bool SaveTerrain(const FTerrain& T, const FCorridor& C, const FString& R16File, const FString& JsonFile, FString& OutError);

	/** R2c: reads a terrain.json (verts, quad_m, x0_m, y0_m, actor_z_m, z_scale) and the .r16 beside it back into an FTerrain. */
	HTSWORLDGENCORE_API bool LoadTerrain(const FString& JsonFile, FTerrain& Out, FString& OutError);

	/** R2c: the part of segment A-B inside the axis-aligned square (centre C, half side HalfM) as parameters OutT0 <= OutT1 of A + t (B - A); false when it misses (a touch at a
	 *  single point counts as a miss). Liang-Barsky. */
	HTSWORLDGENCORE_API bool ClipSegmentToSquare(const FVector2d& A, const FVector2d& B, const FVector2d& C, double HalfM, double& OutT0, double& OutT1);

	/**
	 * The corridor's lane-graph data, schema v2 (agreed with the traffic session on 30 Oct 2026): geometric facts only, no vehicle results (traffic decides per class from the
	 * catalogue envelope). Per road: OSM way, version, timestamp, all tags; the width record; lanes; bridge / tunnel; maxheight_m, maxweight_t, maxaxleload_t (null when not
	 * mapped or not parsable); hgv, access (raw or null); shoulder_l / shoulder_r the class shoulder in m per side (IRC:52 Table 6.2 via HtsCorridorRoads::ShoulderM, the same both sides); edge_l / edge_r as DEM runs (EdgeKinds);
	 * samples [s, x, y, z, hw, curv, ml, mr] (curv = 1/R, + = left, 0 on a straight; ml / mr = the road mesh's left / right edge offset from the centreline, from
	 * HtsCorridorRoads::MeshEdges, hw where no array of the road's sample count is given; traffic's lane limit = min(hw, ml / mr)); hairpins [s, radius_m, turn_deg]; OSM vertices [node, s]; passing_places: a separate list, empty without evidence.
	 * Junctions: the OSM nodes that two or more corridor roads share (or one road twice), with each road's s there.
	 */
	HTSWORLDGENCORE_API bool SaveGraphV2(const FCorridor& C, const FHtsCorridorOsm& Osm, const FString& File, FString& OutError, const TArray<TArray<FVector2d>>* MeshEdges = nullptr);

	/** The corridor as JSON: source and derived values per road, route, features, the width records. */
	HTSWORLDGENCORE_API bool SaveJson(const FCorridor& C, const FString& File, FString& OutError);

	/** The carriageway ribbons as a Wavefront OBJ (grid metres, z up) for a look in any viewer. */
	HTSWORLDGENCORE_API bool SaveObj(const FCorridor& C, const FString& File, FString& OutError);
}
