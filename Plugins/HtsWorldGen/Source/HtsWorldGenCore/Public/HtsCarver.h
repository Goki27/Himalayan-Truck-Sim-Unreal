#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsRoadNetwork.h"

/**
 * Terrain carve (port of Tools/kumaon/carve.py): cuts and fills the landscape heightmap to the road network so the ground sits SinkM under every road surface, with daylighted cut / fill
 * faces, a flat verge, junction shelves, bridge-deck spans, lake and river beds and landmark terraces. Heights are game metres (float, row-major, row 0 = north, vertex (0, 0) at the
 * north-west corner), the same layout as the 16-bit landscape heightmap (see FHtsCarver::LoadR16 / ToU16).
 *
 * Every vertex of the result depends only on the ORDERED list of operations that touch it (stage order, then road order) and on `Base`, the natural ground the faces daylight against,
 * which is never modified. The carve therefore runs tile by tile in parallel and the result is the same for any number of threads.
 */

/** A lake (kumaon_lakes.json): the ground inside the shore polygon drops from the water level at the shore with a 1 : 2 underwater slope down to the lake depth. */
struct HTSWORLDGENCORE_API FHtsCarveLake
{
	FString Name;
	double Z = 0.0;                  // water level
	double Depth = 0.0;
	TArray<FVector2d> Pts;           // shore polygon, an open ring (game metres)
};

/** A river (kumaon_rivers.json): a flat bed under the water surface across the river width, banks rising 1 : 1.5. */
struct HTSWORLDGENCORE_API FHtsCarveRiver
{
	FString Name;
	double Width = 0.0;
	TArray<FVector3d> Pts;           // course with the water surface height as z (the file also carries a width per point, the carve does not use it)
	double DepthM = 0.0;             // water over the flat bed; 0 = the 19:1 maps' 1.2 m
	double HalfBedM = -1.0;          // half width of the flat bed; < 0 = the 19:1 maps' Width / 2 - 1.5 (at least 1 m)
	TArray<bool> ThroughFill;        // per point: the bed may be dug through a road's fill here (FHtsCarveOptions::bBedsThroughFill); empty = nowhere
};

/** A ribbon pad (pad_ribbons.json): the ribbon of a junction pad of the last mesh run, carved as a road of its own (only when the roads it joins still exist). */
struct HTSWORLDGENCORE_API FHtsCarveRibbon
{
	int32 Cls = 0;
	double Width = 0.0;
	TArray<FVector3d> Pts;
	TArray<int32> Uids;              // the roads it joins
};

/** The ground plan of a junction surface of the mesh run (convex, counter-clockwise) and its height: carved like a pad polygon of the Python (a flat shelf, a verge, daylighted faces). */
struct HTSWORLDGENCORE_API FHtsCarvePadHull
{
	TArray<FVector2d> Pts;
	double Z = 0.0;
	// the height of the junction surface on a grid over the box of the ground plan: the surface follows its arms, it is not flat, and the ground must follow the surface
	double GridX0 = 0.0, GridY0 = 0.0, GridStep = 2.0;
	int32 GridNx = 0, GridNy = 0;
	TArray<float> GridZ;
	bool bSpan = false;              // the pad spans over a lower road: the ground under it is cut where it is higher, never filled
};

/** A landmark terrace (landmark_placements.json): a flat disc at the landmark height with faces beyond it, like a junction. */
struct HTSWORLDGENCORE_API FHtsCarveLandmark
{
	FString Name;
	double X = 0.0, Y = 0.0, Z = 0.0, R = 0.0;
	bool bRoadPad = false;           // a disc of fuel_pads.json / infra_pads.json (forecourt, toll plaza, station): it belongs on or beside its road, so N44 leaves it out
};

/** A bridge way of OpenStreetMap (osm_bridges.json, Tools/roads/osm_bridges.py): where a real bridge is, in game space. HtsNetworkOps::MarkOsmBridges puts a deck on the road that lies nearest to it. */
struct HTSWORLDGENCORE_API FHtsOsmBridge
{
	int64 Id = 0;                    // OpenStreetMap way id
	int32 Cls = 0;                   // road class of the way, 0 NH ... 5 TRK
	int32 Layer = 0;
	double RealM = 0.0;              // real length of the way in metres
	FString Name;
	FString Ref;
	TArray<FVector2d> Pts;           // game metres, x east, y south
};

/** Everything the carve reads besides the road network. A missing file means none of that kind (like the Python). */
struct HTSWORLDGENCORE_API FHtsCarveInputs
{
	TArray<FHtsCarveLake> Lakes;
	TArray<FHtsCarveRiver> Rivers;
	TArray<FHtsOsmBridge> OsmBridges;                // osm_bridges.json: read for the road network stages (decks), not by the carve itself
	TArray<FHtsOsmBridge> OsmTunnels;                // osm_tunnels.json (written by -Task=OsmTunnels): the tunnel ways, same record, for HtsNetworkOps::MarkOsmTunnels
	TArray<FHtsCarveRibbon> Ribbons;
	TArray<FHtsCarveLandmark> Landmarks;
	TArray<FHtsCarvePadHull> PadHulls;               // from the mesher (FHtsRoadMesher::Build): the carve then needs no `ends` in the junction records

	/** Reads kumaon_lakes.json, kumaon_rivers.json, pad_ribbons.json and landmark_placements.json from a Data/Generated folder. Missing files are logged and skipped; a file that is
	 *  there but cannot be parsed is an error. */
	bool LoadDirectory(const FString& GeneratedDir, FString& OutError);

	/** The single files (a missing or unparsable file is an error here). */
	bool LoadLakes(const FString& File, FString& OutError);
	bool LoadRivers(const FString& File, FString& OutError);
	bool LoadRibbons(const FString& File, FString& OutError);
	bool LoadLandmarks(const FString& File, FString& OutError);
	bool LoadFuelPads(const FString& File, FString& OutError);           // adds the discs of fuel_pads.json to the landmarks
	bool LoadOsmBridges(const FString& File, FString& OutError);
	bool LoadOsmTunnels(const FString& File, FString& OutError);
};

struct HTSWORLDGENCORE_API FHtsCarveOptions
{
	/** Runs on the calling thread only (to prove that the result does not depend on the number of threads). */
	bool bForceSingleThread = false;

	/** Face softening (not in the Python): after the stages, before the bridge spans, the vertices that a cut / fill face moved - and that are not a flat band or a water bed - are smoothed with a 3 x 3
	 *  binomial filter this many times. The faces daylight against the natural ground, whose roughness (2-4 m features at the 1:19 / 1:10 scale) came through as teeth and stair steps along every
	 *  cut; 0 leaves the faces exactly as the Python makes them (the oracle comparison). */
	int32 SoftenPasses = 0;

	/** Anti-aliased carve (not in the Python): the whole carve runs on a grid SuperSample times finer (the same operations, the same rules, `Quad / S` between the vertices) and the result is
	 *  reduced to the landscape grid with a triangle filter 2 * S - 1 fine vertices wide. A crease (the edge of the road shelf, the line where a cut face meets the hill) that crosses the
	 *  coarse grid at an angle is then placed between the vertices instead of on them: the staircase of beads along every diagonal cut becomes a smooth line. The verge is widened by the
	 *  filter radius so that the vertices next to the road edge stay exactly at road level. 1 = off (the oracle comparison with the Python heightmap). */
	int32 SuperSample = 1;
	double DrainExtraM = 0.0;        // internal: widens the flat verge (set by the super sampled carve)
	double SoftenMaxM = 2.5;         // no vertex moves more than this from where the faces left it (a cliff keeps its height)

	/** Bridge span openings (not in the Python; register rows I46 and I55). The Python carves the first and last 6 m of every deck like a road, with the round cap of the carve reaching into the
	 *  span: under a deck shorter than about 40 m that fills the valley (97 % of the river decks of the Uttarakhand map had the channel filled, the deck lay on a dam). With the opening a deck's
	 *  abutment is OpeningEndsM long, the carve of the abutment does not reach into the span, and the last stage cuts the ground under the deck to OpeningClearM under the deck surface over the
	 *  deck width plus OpeningMarginM, with banks of OpeningBankSlope (m up per m out). Cut only: a river bed or a gorge that is deeper stays. 0 = off (the Python's span as it was). */
	double OpeningClearM = 3.5;      // ground under the deck surface at the middle of the deck; the pier rule of the mesher needs 3.4 m for a pier
	double OpeningEndsM = 2.0;       // length of the deck ends that are carved like a road (the Python: 6 m)
	double OpeningInsetM = 1.5;      // the opening starts this far in from each deck end ...
	double OpeningTaperM = 3.0;      // ... and reaches its full depth over this length
	double OpeningMarginM = 0.5;     // the opening is this much wider than the deck on each side
	double OpeningBankSlope = 1.0 / 1.5;
	bool bOpeningJoin = true;        // two decks that meet end to end at a node of two arms are one bridge: no abutment at the node, the span goes on through it; false: each deck has its abutments there (a dam across the valley in the middle of the bridge)
	/** The cross-section: carve.py's numbers by default (the 19:1 maps unchanged); the 1:1 corridor sets its own (HtsCorridorRoads::CarveOptions). */
	double SinkM = 0.45;             // the ground under the road surface and its flat band
	double VergeM = 2.2;             // the flat band beyond the shoulder, before the cut / fill faces
	double CutSlope = 1.0 / 0.8;     // cut face, metres up per metre out
	double FillSlope = 1.0 / 1.8;    // fill face, metres down per metre out
	double CutSlopeRock = 0.0;       // R2e: > 0: the cut face in rock (metres up per metre out) where the natural ground beyond the band rises at least RockCrossSlope per metre out (IRC:SP:48-2023 cl. 1.4.1(b): soft rock 1/4:1 to 1/8:1 H:V); 0 = CutSlope everywhere
	double RockCrossSlope = 0.60;    // ... the natural cross slope that reads as rock (IRC:52-2019 cl. 2.1: steep terrain; a geology proxy, design value)
	bool bBedsThroughFill = false;   // the river beds are dug a second time after the roads, through their fill faces (never through a flat band): the 19:1 maps leave it off, the corridor sets it
	bool bOpeningShield = true;      // the opening is not cut where another road or a junction surface holds the ground (a road 8 m beside a viaduct stays on its ground); false: the opening cuts under everything in its footprint
};

struct HTSWORLDGENCORE_API FHtsCarveStageTime
{
	FString Name;
	double Seconds = 0.0;
};

struct HTSWORLDGENCORE_API FHtsCarveStats
{
	int32 Lakes = 0;
	int32 Rivers = 0;
	int32 Roads = 0;                 // roads of the network that were carved
	int32 Ribbons = 0;               // ribbon pads carved as roads of their own
	int32 PadPolygons = 0;
	int32 Landmarks = 0;
	int32 RoadChunks = 0;            // (road, chunk of 24 segments) operations
	int32 SpanChunks = 0;
	int64 SpanVerticesCut = 0;       // ground vertices lowered at bridge decks (same count as the Python: one per vertex and chunk that lowered it)
	int32 OpeningDecks = 0;          // decks that got a span opening
	int64 OpeningVerticesCut = 0;    // ground vertices the openings lowered below what the Python's span cut leaves
	int64 OpeningVerticesShielded = 0;   // ground vertices an opening would have cut that another road or a junction surface holds (left as the Python's span cut leaves them)
	TArray<int32> ShieldedMiddleUids;    // decks (road uids) where such ground lies within 3 m of the middle of the deck: no gap under the middle there, by design (acceptance test G07 leaves them out)
	int64 VerticesMovedOver05 = 0;   // vertices that moved more than 0.5 m against the natural ground
	int64 VerticesSoftened = 0;      // face vertices the softening filter worked on
	double MaxMovedM = 0.0;
	double PrepareSeconds = 0.0;     // polygons, operation lists, tile bins
	double TotalSeconds = 0.0;
	TArray<FHtsCarveStageTime> Stages;
};

class HTSWORLDGENCORE_API FHtsCarver
{
public:
	/**
	 * Carves the natural ground `BaseZ` (N * N floats, N = Geo.LandscapeVerts) to the roads, pads, landmarks, lakes and rivers. Order of the stages as carve.py main(): lakes, rivers,
	 * roads 'slopes' (minor class first, highways last), pad polygons 'slopes', landmarks 'slopes', pad polygons 'verge', roads 'verge', pad polygons 'surface', roads 'surface',
	 * landmark 'flats', then the bridge-deck spans last. `CarvedZ` may not alias `BaseZ`.
	 */
	static bool Carve(const FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const TArray<float>& BaseZ, TArray<float>& CarvedZ, FHtsCarveStats& Stats,
		const FHtsGeoRef& Geo = FHtsGeoRef(), const FHtsCarveOptions& Options = FHtsCarveOptions());

	/** 16-bit landscape heights (little endian, row-major, row 0 = north) -> game metres. */
	static bool LoadR16(const FString& File, const FHtsGeoRef& Geo, TArray<float>& OutZ, FString& OutError);

	/** A numpy .npy file of float32 game heights (side x side, C order): the float heightmaps the Python pipeline keeps next to its R16 files (exact oracle without 16-bit rounding). */
	static bool LoadNpyFloat32(const FString& File, int32 Side, TArray<float>& OutZ, FString& OutError);

	/** Game metres -> landscape uint16: v = 32768 + (z - 400) * 100 * 128 / 160, rounded to nearest even and clamped, evaluated in float like Tools/kumaon/mapspec.py z_to_u16
	 *  (numpy keeps the float32 of the heightmap, so the oracle files carry that arithmetic). */
	static uint16 ToU16(float Z, const FHtsGeoRef& Geo);
	static void ToU16(const TArray<float>& Z, const FHtsGeoRef& Geo, TArray<uint16>& Out);

	/** Writes uint16 heights as a raw little endian file (the layout of the Unreal landscape import and of kumaon_*.r16). */
	static bool SaveR16(const FString& File, const TArray<uint16>& Data, FString& OutError);
};
