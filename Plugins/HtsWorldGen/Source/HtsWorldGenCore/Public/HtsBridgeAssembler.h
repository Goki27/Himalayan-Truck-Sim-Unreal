#pragma once

#include "CoreMinimal.h"
#include "HtsBridgeParams.h"

/**
 * The bridge kit's assembler: a validated parameter file + its derived values -> the kit-piece instances of one bridge, placed exactly as the six Geometry Nodes generators of
 * Tools/blender/bridges/bridge_gn.py do (with hts_gn.py's row / stack / fit rules and make_bridge_kit.apply_params' choice of piece variants): Docs/BRIDGE_KIT.md section 5 is the
 * spec, the golden lists Data/Bridges/golden/*.instances.json are the generators' own output and the test (HtsBridgeAssemblerTests.inc) matches them within 1 cm.
 * Pure C++: no UObjects, no meshes; the corridor turns the instances into ISM transforms.
 * Bridge frame: origin = road surface on the centre line at the bridge start, +X to the end, +Y left, Z up, metres; the bed is level at z = -deck_top_above_bed_m. The deck pieces
 * sit in the deck frame (the bridge frame turned up by atan(gradient) about Y); piers, abutments, walls and towers stay vertical. Rotations are Blender's XYZ Euler in degrees
 * (R = Rz Ry Rx, X applied first); after the FBX import's Y flip the UE mapping is Roll = X, Pitch = -Y, Yaw = -Z (BRIDGE_KIT.md section 5, golden lists).
 */
namespace HtsBridgeAssembler
{
	/** One placed piece: the fields of the golden lists. Piece = the FBX name, with _Old when the file's weathering is > 0.5 (env-gap's two SM_HTS_Rd_* pieces have one finish). */
	struct HTSWORLDGENCORE_API FInstance
	{
		FString Piece;
		FVector3d Loc = FVector3d::ZeroVector;          // bridge frame, metres
		FVector3d RotDeg = FVector3d::ZeroVector;       // Blender XYZ Euler, degrees
		FVector3d Scale = FVector3d(1.0, 1.0, 1.0);
	};

	/**
	 * The instances of one bridge. P must pass Validate (the Python driver refuses a bad file before it touches a generator: this does the same and gives the messages in OutError)
	 * and D must be Derive(P). The type picks the generator: rcc_girder / rcc_slab, masonry_arch, steel_truss (pratt / warren / lattice), bailey, jhula, causeway / box_culvert /
	 * pipe_culvert. The GN's instance caps are kept (4000 points per row, 400000 per stack row): a 60-span arch loses voussoirs there, as it does in Blender.
	 */
	HTSWORLDGENCORE_API bool Assemble(const HtsBridgeParams::FBridgeParams& P, const HtsBridgeParams::FDerived& D, TArray<FInstance>& Out, FString& OutError);

	/** A golden list (make_bridge_kit.golden: an object whose "instances" hold {piece, loc, rot_xyz_deg, scale}; a bare list of those is read too). False with the reason. */
	HTSWORLDGENCORE_API bool LoadGolden(const FString& File, TArray<FInstance>& Out, FString& OutError);

	/**
	 * Pairs the two lists as multisets, order free: same piece, locations within TolM on every axis, scales within TolScale, rotations within TolDeg (the angle of the rotation
	 * between the two Eulers, so 180 = -180 and a flipped triple is the same rotation). Gives the number of golden instances left unpaired; OutReport has both counts and the
	 * first few unpaired instances of each side.
	 */
	HTSWORLDGENCORE_API int32 MatchGolden(const TArray<FInstance>& Got, const TArray<FInstance>& Golden, double TolM, double TolDeg, double TolScale, FString& OutReport);
}
