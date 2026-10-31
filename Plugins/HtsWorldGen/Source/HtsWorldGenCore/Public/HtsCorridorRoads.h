#pragma once

#include "CoreMinimal.h"
#include "HtsCarver.h"
#include "HtsFurniture.h"
#include "HtsCorridor.h"
#include "HtsCorridorWater.h"
#include "HtsGeoRef.h"
#include "HtsMeshCells.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"

/**
 * The corridor's road meshes and carved terrain at 1:1 (S5-S7 of Docs/ROAD_SOURCE_FORENSICS.md section 10): the 19:1 generator's mesher (strips, junction surfaces, bridge decks) and
 * carve reused on the corridor's square, not rewritten. What the corridor changes: no preparation stage (nothing is moved, merged, widened or rounded), no shoulder (OSM maps none:
 * the strip's paved edge is the carriageway edge), no turning area, tip or cap at a free end (a road ends where its data ends), no paved paths or wedges inside a junction. What stays
 * from the 19:1 tools and is a design value: the kerb returns of a junction surface (FHtsMesherOptions::FilletM), the carve's flat verge (2.2 m, 0.45 m under the road surface) and its
 * cut / fill slopes (1 : 0.8, 1 : 1.8).
 *
 * The frame: the tools work in game metres (x east, y SOUTH) on a square centred on game (0, 0) (FHtsGeoRef). The corridor's square is not centred on its grid origin, so game =
 * grid shifted by the square's centre: game = (gx - OffX, -gy - OffY), and the level's metres (Unreal x east, y south) = game + (OffX, OffY). H and V scale are 1.
 */
namespace HtsCorridorRoads
{
	/** The shoulder beyond the carriageway edge, per side, by class (IRC:52-2019 Table 6.2: NH / SH 1.5 m; MDR 1.0 m and ODR 0.75 m design values, the cells did not survive the text extraction;
	 *  tracks 0.5 m design value): the mesh, the carve and the furniture use it, graph v2 publishes it as shoulder_l / shoulder_r (the same both sides: no asymmetric source). */
	HTSWORLDGENCORE_API double ShoulderM(double WidthM, const FString& Highway);

	/** Keep-outs from another session's file (env-gap's 2,358 cross-drain headwalls, 31 Oct 2026): {"headwalls": [{"way", "s", "x", "y", "along_m"}]} or a bare list of those; one gap per entry on
	 *  the way's chainage s (2D, as graph v2's samples and the furniture stations), HalfM = max(2.5, along_m / 2 + 0.7) (env-gap's rule: the headwall's length along the road + 0.7 m each side;
	 *  2.5 = the 5 m culvert gap). OutXY keeps the entries' grid positions in step with Out, for DropKeepOutsOffRoad. Entries without a numeric way or s are skipped and counted in OutMessages;
	 *  false (both outputs emptied) when the file cannot be read, is not JSON, or holds no list. */
	HTSWORLDGENCORE_API bool LoadKeepOutFile(const FString& File, TArray<FHtsFurnitureKeepOut>& Out, TArray<FVector2d>& OutXY, FString& OutMessages);

	/** Drops the keep-outs whose way is not in the corridor, whose (x, y) lies more than 15 m beside that way's centreline, or whose chainage at the nearest centreline point differs from s by more
	 *  than TolM (the file's chainage is another session's: a wrong s would cut the parapet in the wrong place; the (x, y) is the headwall's spot at the road edge, so the lateral offset is
	 *  not the test); XY is kept in step with KeepOut; gives the number dropped, the first few named in OutMessages. */
	HTSWORLDGENCORE_API int32 DropKeepOutsOffRoad(const HtsCorridor::FCorridor& C, TArray<FHtsFurnitureKeepOut>& KeepOut, TArray<FVector2d>& XY, double TolM, FString& OutMessages);

	struct FFrame
	{
		FHtsGeoRef Geo;
		double OffX = 0.0, OffY = 0.0;
		FVector3d GridToGame(const FVector3d& G) const { return FVector3d(G.X - OffX, -G.Y - OffY, G.Z); }
		FVector3d GameToGrid(const FVector3d& P) const { return FVector3d(P.X + OffX, -(P.Y + OffY), P.Z); }
	};

	/** The frame of a corridor terrain (its verts, quad, actor z and z scale). */
	HTSWORLDGENCORE_API FFrame MakeFrame(const HtsCorridor::FTerrain& T);

	/** G14e: a two-arm joint of a deck and a plain road (game frame): the node, the deck's direction into the deck, the road's direction away from the node, the bend between them, and
	 *  whether the joint got a junction surface (too sharp for the deck-line rule: FHtsRoadMesher::DeckLineMaxTurnDeg of the road piece). roads/deck_joints.json; the level check probes the seam. */
	struct FDeckJoint { int64 Node = 0, DeckWay = 0, RoadWay = 0; double BendDeg = 0.0; bool bPad = false; FVector2d At = FVector2d::ZeroVector, Into = FVector2d::ZeroVector, RoadOut = FVector2d::ZeroVector; };
	struct FNetStats { int32 Pieces = 0, Junctions = 0, Joints = 0, Skipped = 0; TArray<int32> RoadOf; TArray<int64> NodeA, NodeB;
	                   int32 Culverts = 0; TArray<int64> CulvertWays;
	                   TArray<FDeckJoint> DeckJoints; int32 DeckPads = 0; };      // G14e: every deck / road two-arm joint, and how many got a pad      // G14: bridge ways of a culvert span (HtsBridgeGlue::IsCulvertSpan) made plain road pieces (meshed, carved, seated), and which;    // per piece (index = road of the network): its corridor road and the OSM nodes at its two ends

	/**
	 * The corridor's roads as a mesher network (game frame): every OSM way cut at the nodes it shares with another corridor road (or with itself); width = the record's final width;
	 * shoulder 0; class from the highway value; bridge / tunnel from the tags; the way id and the offset along it kept. A node where three or more pieces end is a junction; where
	 * two end it is a joint (the mesher gives both the same cross-section). A road with fewer than two points is skipped and counted.
	 */
	HTSWORLDGENCORE_API void ToNetwork(const HtsCorridor::FCorridor& C, const FFrame& F, FHtsRoadNetwork& Out, FNetStats& Stats);

	/** The mesher options of the corridor (see the header comment). */
	HTSWORLDGENCORE_API FHtsMesherOptions MesherOptions();

	/** The corridor's cross-section for the carve (the 19:1 maps keep carve.py's numbers: FHtsCarveOptions defaults). */
	HTSWORLDGENCORE_API FHtsCarveOptions CarveOptions();

	/** The corridor's furniture thresholds at 1:1 (the generator's defaults were the 19:1 maps' game metres). */
	HTSWORLDGENCORE_API FHtsFurnitureOptions FurnitureOptions();

	constexpr double GuDistOffsetM = 4.0, GuDistRangeM = 32.0;     // FGroundUse R = (d + 4) / 32 (the encoding of build_ground.py)
	/** The ground-use layer of the square: the landscape material's GroundTex at 1:1, in the encoding of Kumaon's T_HTS_KumaonGround (build_ground.py, ue_landscape_material.py). Size x Size
	 *  RGBA8 texels over the terrain square (the power of two at or above the quads a side: 8,192 for the 32.5 km square, 3.97 m texels), row 0 = north, texel centres at X0 + (c + 0.5) TexelM.
	 *  R = (d + 4) / 32 with d the signed distance from the nearest carriageway edge or junction surface in metres (negative on the road, clamped to -4..28): the material's verge rule makes
	 *  d <= VergeBareM bare (no grass) and fades the grass in by VergeGrassM; it reads the texture bilinearly, and a distance field stays exact between texels (a mask would blur).
	 *  G farmland and B built-up are 0 (no land-cover layer on the corridor yet). A = 255 where the carve moved the ground 0.5 m or more outside the carriageway (a cut or fill face: bare). */
	struct HTSWORLDGENCORE_API FGroundUse
	{
		int32 Size = 0;
		double X0 = 0.0, Y0 = 0.0, TexelM = 0.0;       // grid metres: the west and north edge (the terrain's), the texel side
		TArray<uint8> Rgba;                            // Size * Size * 4, R G B A
		int64 RoadTexels = 0, BareTexels = 0;
		static uint8 Encode(double DistM) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((DistM + GuDistOffsetM) / GuDistRangeM * 255.0), 0, 255)); }
		static double Decode(double R255) { return R255 / 255.0 * GuDistRangeM - GuDistOffsetM; }
		/** The distance the material reads at a grid point: bilinear between texel centres, clamped at the square's edge (the material's shared wrap sampler differs only in the outermost half texel). */
		double DistAt(double X, double Y) const;
	};

	struct FResult
	{
		FFrame Frame;
		FHtsRoadNetwork Net;
		FNetStats NetStats;
		FHtsMesherStats Mesh;
		FHtsCarveStats Carve;
		TUniquePtr<FHtsMeshCells> Cells;
		FHtsMeshedStrips Strips;            // of the final mesh (index = road of Net)
		HtsCorridor::FTerrain Carved;       // the terrain with the roads cut in: same square, same encoding
		int32 Stations = 0;                 // strip stations measured
		double WidthWorstM = 0.0;           // largest |mesh carriageway width - record width|
		int32 NarrowedStations = 0;         // stations where the mesh is more than 1 mm narrower than the record
		double BuriedWorstM = 0.0;          // highest carved ground over a strip edge vertex (negative = every edge above the ground)
		double CarveMovedMaxM = 0.0;        // largest change of a terrain vertex
		int64 SeatLowered = 0;              // landscape vertices the seat lowered (a 4 m grid cannot hold a 3 m road: every cell under a road surface is brought under it)
		double SeatMaxM = 0.0;              // ... and the largest lowering
		TArray<FHtsPadHull> Pads;           // the junction surfaces (ground plans with their height grids and arm uids): SaveSurfaces, the carve
		int32 MouthsUnderPad = 0;           // strip stations (first and last 3 of each strip) that lie inside a junction surface: hidden under it by design (the pad is the union of its roads + kerb returns)
		double MouthAboveWorstM = 0.0;      // the highest such strip vertex ABOVE the pad surface there (a visible poke through the junction: the fault), negative when none
		double MouthBelowWorstM = 0.0;      // ... and the deepest under it (hidden)
		FVector3d MouthAboveAt = FVector3d::ZeroVector; int32 MouthAboveStrip = INDEX_NONE;   // where the worst vertex above a pad is (game frame) and which strip
		struct FMouthSpot { int32 Strip = INDEX_NONE; FVector3d At = FVector3d::ZeroVector; double AboveM = 0.0; };
		TArray<FMouthSpot> MouthSpots;      // mouth vertices more than 0.3 m above their pad, worst first (game frame)
		FHtsFurnitureStats FurnitureStats;   // the roadside furniture (HtsFurniture) built on the final strips: barriers on the valley side, breast walls on the hill side, merged into Cells under its own slots
		int32 FurnitureOnRoad = 0;          // furniture triangles the audit still finds on a road surface after RemoveOnRoad (0 is the check)
		int32 FurnitureInKeepOut = 0;      // furniture pieces inside a keep-out (the culvert headwalls) after the build (0 is the check)
		int32 FurnitureTriangles = 0;
		int32 DeckOverruns = 0;             // G14: (plain strip or pad, deck) pairs with a vertex inside a deck's straight footprint, past its start or end line by over 1 cm (the kit's abutment stands on that line; 0 is the check)
		double DeckOverrunWorstM = 0.0;     // ... the deepest reach past a deck end
		int32 DeckOverrunsSharp = 0;        // ... of them, at a joint whose bend is past FHtsRoadMesher::DeckLineMaxTurnDeg (the road turns onto the bridge at the abutment node: the 19:1 bisector mitre stays, the overrun is the data's corner; named, not a build fault)
		TArray<FString> DeckOverrunNames;   // ... "way A over deck B by d m" / "pad P over deck B by d m", worst first (at most 20)
		struct FSpot { int64 Way = 0; double S = 0.0; FVector3d Grid = FVector3d::ZeroVector; double Value = 0.0, Want = 0.0; };
		TArray<FSpot> NarrowSpots, BuriedSpots;    // the worst station of each strip that is narrowed / has ground over an edge, worst first
		FGroundUse GroundUse;               // the ground-use layer of the square (BuildGroundUse at the end of Build): the landscape material's GroundTex
	};

	/** G14: the vertices of plain strips and of junction surfaces that lie inside a bridge strip's straight footprint (start to end, the carriageway half width), beyond its start or end
	 *  line by more than 1 cm: the count of (strip or pad, deck) pairs, the deepest reach and the names, worst first. Build fills FResult with it after the final mesh. */
	HTSWORLDGENCORE_API int32 DeckOverruns(const FResult& R, double& OutWorstM, TArray<FString>& OutNames, int32& OutSharp);

	/** Network, a first mesh for the junction ground plans, the carve (with the water of Water when given: river beds and lakes, ToCarveWater), the final mesh on the carved ground, then the checks of FResult. Refuses an empty terrain, no roads, a NaN. */
	HTSWORLDGENCORE_API bool Build(const HtsCorridor::FCorridor& C, const HtsCorridor::FTerrain& T, FResult& Out, FString& OutError, const HtsCorridorWater::FResult* Water = nullptr, const TArray<FHtsFurnitureKeepOut>* FurnitureKeepOut = nullptr, bool bFurniture = true);
	// bFurniture: the generator's roadside furniture (HtsFurniture). OFF for the corridor since 31 Oct 2026 (head's decision via the visual review desk: env-gap's P2 is the one owner of the valley-side parapet blocks, W2 of the hill-side drain; the road build places no wall or parapet). The corridor command passes false; the generator and its tests keep the default.

	/** The ground-use layer (FGroundUse) from the corridor's roads, the junction surfaces and the carve (BaseZ, CarvedZ: game metres per terrain vertex). Build calls it; public for the tests and tools. */
	HTSWORLDGENCORE_API void BuildGroundUse(const HtsCorridor::FCorridor& C, const HtsCorridor::FTerrain& T, const TArray<float>& BaseZ, const TArray<float>& CarvedZ, const TArray<FHtsPadHull>& Pads, const FFrame& F, FGroundUse& Out);

	/** ground_use.rgba8 (the texels) and ground_use.json (size, texel, origin, the layout text) beside terrain.json; the level tool reads them into the corridor's texture. */
	HTSWORLDGENCORE_API bool SaveGroundUse(const FGroundUse& G, const FString& RawFile, const FString& JsonFile, FString& OutError);
	HTSWORLDGENCORE_API bool LoadGroundUse(const FString& JsonFile, FGroundUse& Out, FString& OutError);

	/** The carve inputs of the water: a river per run of similar width (a step of more than 2 m starts a new run; culverts are left out), its bed half width at least half a terrain cell
	 *  (shortcut: a course narrower than the grid shows about one cell wide; upgrade: a finer terrain or a stream-bed mesh), the class depth; a lake per water area. Game frame. */
	HTSWORLDGENCORE_API void ToCarveWater(const HtsCorridorWater::FResult& W, const FFrame& F, double QuadM, FHtsCarveInputs& Out);

	/** The mesh's edge offsets at every sample of every corridor road (index = road of C, then sample): (ml, mr) = how far the strip's left / right edge lies from the sample, measured
	 *  on the sample's own left / right normal in grid metres (sides by geometry: the game frame mirrors y), at the nearest station of the piece of that road; at most hw, hw
	 *  where the mesh is not narrower (1 mm), where no station lies within 3 m (under a junction surface) and for a road that has no mesh. */
	HTSWORLDGENCORE_API void MeshEdges(const HtsCorridor::FCorridor& C, const FResult& R, TArray<TArray<FVector2d>>& Out);

	/** The strip mouths against the junction surfaces: every vertex of the first and last 3 stations of each strip that lies inside a pad's ground plan, against the pad surface there (its height grid). */
	HTSWORLDGENCORE_API void MeasureMouths(const FHtsMeshedStrips& Strips, const TArray<int32>& StripUids, const TArray<FHtsPadHull>& Pads, int32& OutUnder, double& OutAboveWorstM, double& OutBelowWorstM, FVector3d* OutAboveAt = nullptr, int32* OutAboveStrip = nullptr, TArray<FResult::FMouthSpot>* OutSpots = nullptr);   // OutSpots: every vertex more than 0.3 m above its pad, worst first. OutAboveAt / OutAboveStrip: the worst vertex above a pad (game frame) and its strip. StripUids: the network road uid of each strip, by index (only a strip's own junctions count)

	/** roads/surfaces.json for the kit placement (env-gap): every junction surface as an outline of [x, y, z] (grid metres, z from the pad's height grid) with its arms as OSM way ids,
	 *  every bridge deck as the outline of its strip (left edge forward, right edge back) with its way id. */
	HTSWORLDGENCORE_API bool SaveSurfaces(const HtsCorridor::FCorridor& C, const FResult& R, const FString& File, FString& OutError);

	/** G14e: roads/deck_joints.json: every deck / road joint of the network (game metres) with its bend and pad flag, for the level check's seam probe. */
	HTSWORLDGENCORE_API bool SaveDeckJoints(const FResult& R, const FString& File, FString& OutError);

	/**
	 * The minimap's road file of the corridor, in the game's layout (Vehicle/Core/HtsVehMiniMap.h Serialize / Parse, "HMM1"): the roads cut at the nodes they share (the pieces of
	 * ToNetwork), each thinned by Douglas-Peucker to TolM, in world metres (x east, y south: the minimap reads the truck's location), with its class (0 NH ... 5 TRK), its width
	 * (rounded, 1-255 m), the junction ids of its two ends (one id per shared node, its own id per free end) and its length. The game picks it by the map's name.
	 */
	HTSWORLDGENCORE_API TArray<uint8> MinimapBytes(const HtsCorridor::FCorridor& C, double TolM);

	/** The numbers of a build as one JSON object. */
	HTSWORLDGENCORE_API FString Report(const FResult& R);
}
