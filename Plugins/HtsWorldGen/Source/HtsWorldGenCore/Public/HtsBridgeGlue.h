#pragma once

#include "CoreMinimal.h"
#include "HtsBridgeAssembler.h"
#include "HtsBridgeParams.h"
#include "HtsCorridor.h"
#include "HtsCorridorRoads.h"
#include "HtsCorridorWater.h"

/**
 * R6 step 3: the corridor's bridges (every road with bBridge; culverts belong to env-gap) as bridge-kit parameter sets (hts_bridge/1, HtsBridgeParams), validated and derived,
 * assembled into kit-piece instances (HtsBridgeAssembler) and transformed into the game frame for the level step. Two files: roads/bridges.json (the records, grid metres)
 * and roads/bridge_instances.json (the instances in UE centimetres and rotators).
 *
 * Where a bridge's numbers come from (FBridgeRecord::Source):
 *  - register: an OSM way id in the register table (RegisterFile; today the Kosi bridge only, Data/Bridges/kosi_357309432.json) loads its file as it is, except that the
 *    deck start / end, the gradient and the skew come from the corridor road (the file's start / end must lie within RegisterEndTolM of the road's, else a note); the
 *    register's structure (30.8 m span + abutments) is centred on the crossing point and the road mesh's deck strip covers the rest of the OSM deck.
 *  - tags: bridge:structure=arch (a masonry arch over the deck length, the kit's 3 m abutments) or =truss (a steel truss when the deck is in the truss range), start_date.
 *  - table: the type table by deck length and course kind (TypeOf): design values (IRC:SP:13 / IRC:5 practice; no register read yet), the span limits of the kit's validator.
 *
 * Geometry (grid metres, x east, y north, z EGM96): deck start / end = the road's first / last processed point; the bridge frame's origin = the start (a registered bridge:
 * the point that centres its structure on the crossing), +X = the unit vector start -> end in the horizontal plane, +Y = left of it ((-dy, dx)), Z up; gradient = dz over the
 * horizontal length (GL1 capped decks at 5 %); skew_deg = the signed angle from the deck axis to the perpendicular of the course at the crossing (the course polyline's
 * segment nearest the crossing point), + = anticlockwise seen from above, 0 without a course, clamped to the kit's +-45 deg with a note; deck_top_above_bed_m = start z - bed,
 * the bed = the water surface at the crossing minus the class depth (StreamDepthM / RiverDepthM, design values), or without a course the lowest DEM post under the deck, and
 * never under the type's own minimum (HtsBridgeParams::MinHeight: structure depth + clearance), with a note when it was raised.
 *
 * The game frame (item 6 of the brief; pinned by K36 on a barrier turned 180 deg on the right side of an east and of a north bridge, and on a tilted deck tile):
 *  - location: grid = origin + X_axis * loc.x + Y_axis * loc.y + (0, 0, loc.z) (the deck tilt is already in the instance), game = FFrame::GridToGame(grid) metres, UE = game * 100 cm.
 *  - rotation: R_b = the piece's Blender XYZ Euler as a matrix (R = Rz Ry Rx, X applied first); R_grid = Rz(yaw) * R_b with yaw = atan2(dy, dx) of the deck direction (the
 *    bridge frame turned into the grid; both frames are right-handed, z up); the grid -> game flip of Y is the mirror S = diag(1, -1, 1), and the FBX import flipped every
 *    kit mesh by the same S, so the matrix that places the imported mesh is R_ue = S * R_grid * S (BRIDGE_KIT.md section 11). Its columns are the piece's local axes in the
 *    game frame: column 0 = S * (R_grid column 0), column 2 = S * (R_grid column 2), column 1 = -S * (R_grid column 1). FGameInstance::Rows holds them (row k = local axis k,
 *    the layout of FMatrix: FMatrix(Rows[0], Rows[1], Rows[2], 0).Rotator() == Rot) and Rot is FRotationMatrix::MakeFromXZ(Rows[0], Rows[2]).Rotator(), the same call as
 *    the proven Python (ue_bridge_frames_core.ue_rotator: make_rot_from_xz of the mirrored X and Z axes), never built from the Euler angles.
 *    Checks: a piece turned 180 deg about Z on an east bridge has UE yaw 180; the same on a north bridge has UE yaw 90 (its +X points south = UE +Y); an unturned piece on a
 *    north bridge has yaw -90; a deck piece turned by (0, -atan(g), 0) on an east bridge has UE pitch +atan(g) (nose up along the rising deck).
 *  - scale: unchanged (the mirror maps every local axis onto itself up to sign).
 */
namespace HtsBridgeGlue
{
	/** The class water depth under a deck, start z - (water z - depth) = deck_top_above_bed_m: design values of the brief (R6 step 3, 31 Oct 2026). The water session's own carve
	 *  depths (HtsCorridorWater::ClassOf: river 0.8 m, stream 0.3 m) are shallower: a pier footing from these sits under the carved bed, never above it. */
	constexpr double StreamDepthM = 0.5;
	constexpr double RiverDepthM = 1.5;
	/** The deck length the type table takes as a culvert (IRC:5-2015 cl.101.6: a bridge is over 6 m, DIMS gen.bridge_min_len_m) and the slab / girder / truss limits of the table:
	 *  design values inside the validator's ranges (SP:13 Plate 9 solid slab 3-10 m; MoST T-beam 10-24 m: spans of at most GirderSpanMaxM; a truss from TrussFromM on a river or
	 *  over no mapped course: IRC:SP:48-2023 cl.2.10.6 prefers single spans in the hills). */
	constexpr double CulvertMaxM = 6.0;
	constexpr double SlabMaxM = 10.0;
	constexpr double GirderSpanMaxM = 20.0;
	constexpr double TrussFromM = 40.0;
	/** A box culvert's cell height (design value: IRC:SP:13-2004 cl.14.5 boxes from 2 x 2 m) and the least it is squeezed to under a low deck. */
	constexpr double BoxCellHM = 2.5;
	constexpr double BoxCellMinHM = 1.0;
	/** A deck shorter than this is a mapping artefact (a split way), no structure: design value. */
	constexpr double MinDeckM = 1.0;
	/** The year and weathering of a bridge whose tags carry no start_date: design values (the kit's _Old finish starts above 0.5). */
	constexpr int32 DesignYear = 1995;
	constexpr double DesignWeathering = 0.5;
	/** A registered bridge's file must put its start / end within this of the corridor road's (plan), else a note. */
	constexpr double RegisterEndTolM = 5.0;

	/** One bridge road of the corridor as the kit sees it. */
	struct HTSWORLDGENCORE_API FBridgeRecord
	{
		int64 Way = 0;                                   // OSM way id (0 for a road without a source record)
		int32 Road = INDEX_NONE;                         // index in FCorridor::Roads
		FString Highway;
		FString Type;                                    // hts_bridge/1 type (empty when the deck gave no parameter set)
		FString Source;                                  // "register: <file>", "tags: bridge:structure=...", "table: ..." (what decided the type and the numbers)
		FString RegisterFile;                            // the file a registered bridge was read from (relative to the data dir), empty for the others
		// the crossing
		int32 Course = INDEX_NONE;                       // index in HtsCorridorWater::FResult::Rivers, INDEX_NONE without a course
		int64 CourseWay = 0;
		FString CourseKind, CourseName;
		double CourseWidthM = 0.0;
		double WaterZ = NAN;                             // the water surface at the crossing
		double ClearM = NAN;                             // the crossing's deck surface minus water surface
		int32 Crossings = 0;                             // crossings the deck has (the widest course is taken; ties: the one nearest the deck middle)
		FVector3d At = FVector3d::ZeroVector;            // the crossing point (grid; z = water)
		bool bImageryCheck = false;                      // no mapped course under the deck: a dry gully, a causeway or an unmapped stream; check the imagery
		// the deck
		FVector3d Start = FVector3d::ZeroVector, End = FVector3d::ZeroVector;    // the road's first / last processed point (grid)
		double LengthM = 0.0;                            // horizontal length start -> end
		FVector2d Dir = FVector2d(1.0, 0.0);             // unit deck direction (bridge +X) in the grid's horizontal plane; left = (-Dir.Y, Dir.X)
		double Gradient = 0.0;                           // (end z - start z) / LengthM
		double SkewMeasuredDeg = 0.0, SkewDeg = 0.0;     // at the crossing, and the one given to the kit (clamped to +-gen.max_skew_deg)
		double BedZ = NAN;                               // the bed level used (grid z); a registered bridge: start z - its file's height
		double DeckAboveBedRawM = NAN;                   // start z - bed before the type's minimum height (a registered bridge: the corridor's own number beside the file's)
		FVector3d Origin = FVector3d::ZeroVector;        // the bridge frame's origin (grid): the start, or the point that centres a registered structure on the crossing
		double PlanBendM = 0.0;                          // how far the processed centreline leaves the start -> end chord (the structure is straight; the strip follows the road)
		// the kit
		HtsBridgeParams::FBridgeParams Params;
		TArray<FString> Errors;                          // the validator's messages (and the glue's refusals): non-empty = no instances
		TArray<FString> Notes;                           // the glue's notes: what was taken from where, what was raised, clamped or found inconsistent
		TArray<FString> Warnings;                        // Derive's warnings (skew over 30 deg, 1.5-lane width, gradient over 5 %)
		HtsBridgeParams::FDerived Derived;
		TArray<HtsBridgeAssembler::FInstance> Instances; // bridge frame, metres (Assemble's output); empty when refused
		bool bBuilt = false;                             // instances made
		// the frame in the game
		FVector3d OriginGame = FVector3d::ZeroVector;    // FFrame::GridToGame(Origin), metres
		double YawGameDeg = 0.0;                         // UE yaw of the deck direction in the game frame (y south): atan2(-Dir.Y, Dir.X)
	};

	struct HTSWORLDGENCORE_API FResult
	{
		TArray<FBridgeRecord> Bridges;                   // one per road with bBridge, in road order
		int32 WithCourse = 0, WithoutCourse = 0, Registered = 0, Built = 0, Refused = 0;
		int64 Instances = 0;
	};

	/** One instance in the game frame (see the header comment): the piece, UE location in cm, the rotator, the rotation matrix rows (local axes in the game frame), the scale. */
	struct HTSWORLDGENCORE_API FGameInstance
	{
		FString Piece;
		FVector3d LocCm = FVector3d::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		FVector3d Rows[3] = { FVector3d(1.0, 0.0, 0.0), FVector3d(0.0, 1.0, 0.0), FVector3d(0.0, 0.0, 1.0) };
		FVector3d Scale = FVector3d(1.0, 1.0, 1.0);
	};

	/** The register table: the parameter file (under the data dir) of an OSM way id, nullptr for a way the register has not been read for. Today: 357309432 -> kosi_357309432.json. */
	HTSWORLDGENCORE_API const TCHAR* RegisterFile(int64 Way);

	/**
	 * The type table (design values, labelled in the record's provenance): deck length L and the course kind. L <= CulvertMaxM: box_culvert, one cell of L; L <= SlabMaxM:
	 * rcc_slab, one span; L <= TrussFromM: rcc_girder, ceil(L / GirderSpanMaxM) equal spans; above: steel_truss, one span, when the course is a river or there is none (bCourse
	 * false), else rcc_girder spans again. OutSpans holds the clear spans; the sum is L.
	 */
	HTSWORLDGENCORE_API void TypeOf(double LengthM, const FString& CourseKind, bool bCourse, FString& OutType, TArray<double>& OutSpans);

	/** G14 (31 Oct): the table's first rule in one place: a deck of CulvertMaxM or less from start to end (or no finite length) is a culvert span (IRC:5-2015 cl. 101.6: a culvert is a
	 *  cross-drainage work with a total length of 6 m or less between the inner faces of the dirt walls; a bridge is longer). The road builder meshes, carves and seats
	 *  such a way as a road (the road surface continues over a culvert; the kit's box and headwalls sit under and beside it): only span bridges leave the ground to the carve. */
	HTSWORLDGENCORE_API bool IsCulvertSpan(double ChordM);

	/** G14: the OSM ways whose registered file (RegisterFile) types them masonry_arch: level by design (the arch frame has no gradient; bridge-builder 31 Oct), so the corridor levels
	 *  their profile (HtsCorridor::FSpec::LevelDeckWays). A file that cannot be read adds nothing and leaves a note. */
	HTSWORLDGENCORE_API void LevelDeckWays(const FString& DataDir, TSet<int64>& Out, TArray<FString>* OutNotes = nullptr);

	/** The skew in degrees: the signed angle from the deck direction to the perpendicular of the course direction, + anticlockwise seen from above, folded into (-90, 90] (the
	 *  course's sense does not matter). 0 when either vector has no length. */
	HTSWORLDGENCORE_API double SkewDeg(const FVector2d& DeckDir, const FVector2d& CourseDir);

	/** One bridge-frame instance into the game frame: Origin and Dir are the bridge frame in the grid (FBridgeRecord::Origin / Dir), F the corridor's frame. */
	HTSWORLDGENCORE_API FGameInstance ToGame(const HtsBridgeAssembler::FInstance& I, const FVector3d& Origin, const FVector2d& Dir, const HtsCorridorRoads::FFrame& F);

	/**
	 * Every bridge road of the corridor into a record (see the header comment). Water may be null (then no course kind or width is known: every crossing counts as a stream);
	 * Bridges = HtsCorridorWater::Crossings' bridge list, NoCourse its third list (checked against the crossings: a road in both gets a note); F the corridor's frame (the
	 * record's OriginGame / YawGameDeg); DataDir = .../Data/Bridges (a registered bridge whose file cannot be read gets a note and the type table). False only when a
	 * crossing names a road or course that is not there (the lists belong to another corridor).
	 */
	HTSWORLDGENCORE_API bool Build(const HtsCorridor::FCorridor& C, const HtsCorridorWater::FResult* Water, const TArray<HtsCorridorWater::FCrossing>& Bridges, const TArray<int32>& NoCourse,
		const HtsCorridorRoads::FFrame& F, const FString& DataDir, FResult& Out, FString& OutError);

	/** roads/bridges.json: the records (grid metres) with the parameter set as an hts_bridge/1 object (HtsBridgeParams::Parse reads it back), the messages, the derived values, the counts. */
	HTSWORLDGENCORE_API bool SaveBridgesJson(const FResult& R, const FString& File, FString& OutError);

	/** roads/bridge_instances.json: per bridge the way, type, origin and yaw in the game frame, then the instances {piece, loc_cm [x, y, z], rot_deg [roll, pitch, yaw] (UE), rot_rows [[..], [..], [..]], scale}. */
	HTSWORLDGENCORE_API bool SaveInstancesJson(const FResult& R, const HtsCorridorRoads::FFrame& F, const FString& File, FString& OutError);
}
