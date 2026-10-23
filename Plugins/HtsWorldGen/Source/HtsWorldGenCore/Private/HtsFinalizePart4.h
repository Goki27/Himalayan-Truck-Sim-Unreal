#pragma once

#include "CoreMinimal.h"
#include "HtsFinalizeState.h"

/**
 * Part 4 of Tools/kumaon/finalize_roads.py main() (after the junction list): level clearance, overlap passes, stubs, late repair, dead branches, height merges, sideways nudge,
 * joints, loops at one pad, islands, collapsed roads, the output files. The functions work on State.Out / State.Junctions / State.Loss / State.Lost, as the Python code works on out / junctions / loss.
 */
/** The pieces of Tools/roads/bridge_gaps.py that the late repair and the T-joins share. */
namespace HtsBridgeGapsImpl
{
	using HtsFinalizeCommon::FRoadNode;

	/** bridge_gaps._heading: the unit direction out of the road at an end, measured over the last ~6 m. */
	FVector2d Heading(const TArray<FVector3d>& P, bool bAtStart, double Reach = 6.0);
	/** bridge_gaps._hermite: a cubic Hermite curve from end A leaving along Ha to end B arriving against Hb. */
	void Hermite(const FVector3d& Ea, const FVector3d& Eb, const FVector2d& Ha, const FVector2d& Hb, double D, int32 N, TArray<FVector2d>& Out);
	double MinRadius(const TArray<FVector2d>& Xy);
	/** REGRADE_M: how far a highway end is regraded to meet another at a different height. */
	double RegradeLength(int32 Cls);

	/** bridge_gaps._road_hash: samples of every road (3 m apart) in a hash of 32 m cells, and _covered_fraction over it. */
	struct FRoadHash
	{
		struct FSample { int32 Road; double X, Y, Rad; };
		TMap<int64, TArray<FSample>> Cells;
		void Build(const TArray<FHtsBuiltRoad>& Roads);
		double Covered(const TArray<FVector2d>& Xy, int32 SkipA, int32 SkipB, int32 Margin) const;
	};
	double RegradePair(TArray<FHtsBuiltRoad>& Roads, int32 Ra, int32 Sa, int32 Rb, int32 Sb, double Za, double Zb);
	void Invented(FHtsBuiltRoad& R, bool bPythonTags);
	FHtsBuiltRoad Link(const FHtsBuiltRoad& Base, const FVector3d& Ea, const FVector3d& Eb, const FRoadNode& KeyA, const FRoadNode& KeyB, int32 Uid, bool bPythonTags);
}

namespace HtsFinalizePart4
{
	using namespace HtsFinalizeState;
	using HtsFinalizeCommon::FRoadNode;

	/** The arguments of bridge_gaps.bridge / short_links / join_to_pads: Skip = (uid * 2 + side) of the pad arms that are no loose ends; UidBase < 0: the new roads get no number. */
	struct FBridgeOptions
	{
		int32 MaxCls = 3;
		bool bPythonTags = false;
		const TSet<int64>* Skip = nullptr;
		int32 UidBase = -1;
		bool bMainAny = false;
		bool bRegrade = false;
	};
	int64 BridgeGaps(TArray<FHtsBuiltRoad>& Roads, const FBridgeOptions& O);
	int64 ShortLinks(TArray<FHtsBuiltRoad>& Roads, const FBridgeOptions& O);
	int64 JoinToPads(TArray<FHtsBuiltRoad>& Roads, TArray<FJunction>& Juncs, const FBridgeOptions& O);

	/** tjoin.t_joins / extend_arms: the junctions are changed and appended to as the Python lists are. */
	int64 TJoins(FState& St, const TSet<int64>& Skip, int32 UidBase, bool bPythonTags);
	int64 ExtendArms(FState& St);

	/** mapspec.LS_*: the landscape of the game (the rasters of clearance and netutil.conflicts are laid over it, whatever terrain file the earlier parts were given). */
	constexpr int32 LsSize = 8129;
	constexpr double LsQuadM = 2.0;
	constexpr double LsCornerM = -(LsSize - 1) * LsQuadM * 0.5;

	/** netutil.footprint_radius: the half carriageway plus the shoulder. */
	double Footprint(const FHtsBuiltRoad& R);

	/** netutil.conflicts: for pairs of roads (a < b) the number of raster cells where their footprints overlap outside the pads, in the order the Python Counter holds them (first cell in row order). */
	struct FConflictPair { int32 A = 0, B = 0; int64 Count = 0; };
	void Conflicts(const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, TArray<FConflictPair>& OutPairs, int64& OutCells);
	/** netutil.stack_overlap: the overlap of two roads is a stack of two legs (a deck will be built); Pads = x, y, r of every pad. */
	bool StackOverlap(const FHtsBuiltRoad& Ra, const FHtsBuiltRoad& Rb, const TArray<FVector3d>& Pads, double BadShare = 0.15);

	/** clearance.apply (and find_conflicts): a road whose shelf overlaps the shelf of a road at another height gives way: its end is trimmed back or the road dropped. */
	struct FClearanceResult { int64 Conflicts = 0, Trimmed = 0, Dropped = 0, Left = 0; };
	FClearanceResult Clearance(FState& St);

	/** finalize_roads: pass 2 (five rounds of overlap removal), drop_stubs, drop_pad_loops. Return the number of roads dropped. */
	int64 OverlapPasses(FState& St, int64& OutStacksKept);
	int64 DropStubs(FState& St);
	int64 DropPadLoops(FState& St);

	/** The late repair of finalize_roads.py (bridge_gaps.bridge / short_links / join_to_pads, tjoin.t_joins x 2, tjoin.extend_arms). Returns the sum of the five counts, like the Python function. */
	struct FLateRepairResult { int64 Late = 0, Short = 0, Pad = 0, TJoins = 0, Extended = 0; int64 Sum() const { return Late + Short + Pad + TJoins + Extended; } };
	FLateRepairResult LateRepair(FState& St, bool bPythonTags);
	/** tjoin.drop_dead_branches. Returns the number of branches dropped. */
	int64 DropDeadBranches(FState& St, double MaxLen, int32 MaxCls);
	/** tjoin.merge_heights / nudge_apart / pin_joints. Return the number of pairs / roads / joints changed. */
	int64 MergeHeights(FState& St);
	int64 NudgeApart(FState& St);
	int64 PinJoints(FState& St);

	/** islands.island_roads + the drop of the islands, the roads collapsed to a point. */
	int64 DropIslands(FState& St, int64& OutIslands, double& OutKm);
	int64 DropCollapsed(FState& St);

	/** The text of a network file the way `json.dump` of the Python chain writes kumaon_roads_pre.json / kumaon_roads.json: roads (with their number, and the structure of the pieces of structures.py), pads with ends, core radius and curves. */
	bool WriteNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, FString& OutError);

	/** The last lines of main(): the arms of the pads that lost their roads go, the pads with less than two arms go, every pad gets the ends of its arms, its core radius and the connector curves. */
	void FinishJunctions(FState& St);

	struct FRunOptions
	{
		FString DumpPrefix;               // when not empty: <prefix>_<section>.txt after each of the six sections (the text format of the comparison with the Python states)
		FString OutFolder;                // when not empty: kumaon_roads_pre.json and kumaon_roads_lost.json
		bool bPythonTags = false;
	};
	struct FRunStats
	{
		int64 Roads = 0, Junctions = 0;
		double SecondsTotal = 0.0, SecondsWrite = 0.0;
	};
	/** Part 4 on the state part 3 leaves (State.Out / Junctions / Loss / Lost). */
	bool Run(FState& St, const FRunOptions& O, FRunStats& OutStats, FString& OutError);
}
