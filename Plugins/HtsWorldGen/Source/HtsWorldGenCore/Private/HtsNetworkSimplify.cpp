#include "HtsNetworkOps.h"

#include "Algo/Sort.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

/**
 * Two last clean-ups of the prepared network, both about pieces that the lane graph (stage N14) could not use (register rows I57 and I58):
 *   - stub loops: a road whose two ends are arms of ONE junction and that is shorter than the mesher's loop limit gets no strip from the mesher (a loop of the data: a village lane that leaves a street and comes
 *     back to it a few metres further on). The network used to keep it with its arms, so every later stage had a road without a surface and a junction arm without a road (1,097 roads and 2,293 arms on the Uttarakhand map);
 *   - short gaps: two junctions that a road joins, where the road between the two junction surfaces is shorter than a vehicle needs to wait in, become one junction (1,970 roads of under 6 m on the Uttarakhand map).
 *     CollapseShortConnectors already merges what lies within 20 m / 16 m of junction centres, but the centres sit 10 m or more behind the road ends of a crossing of three or more arms, so a 5 m road between two
 *     crossings is 20 to 28 m from centre to centre and was never merged.
 */
namespace
{
	bool IsStructureRoadSimplify(const FHtsRoad& R) { return R.bBridge || R.bTunnel || !R.Structure.IsEmpty(); }

	FVector2d ArmEnd(const FHtsRoad& R, int32 Side)
	{
		const FVector3d& P = Side == 0 ? R.Pts[0] : R.Pts.Last();
		return FVector2d(P.X, P.Y);
	}

	int32 FindGroup(TArray<int32>& Parent, int32 X)
	{
		while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; }
		return X;
	}
}

void HtsNetworkOps::DropStubLoops(const FHtsRoadNetwork& In, const FHtsLoopOptions& Opt, FHtsRoadNetwork& Out, FHtsLoopStats& Stats)
{
	Stats = FHtsLoopStats();
	if (!Opt.bEnabled) { Out = In; return; }
	// the junction of every road end exactly as the mesher reads it (the last record that names the end wins), so that this rule and the mesher's skip of a stub loop never disagree
	TMap<int64, int32> ArmJ;
	for (int32 ji = 0; ji < In.Junctions.Num(); ++ji) for (const FHtsJunctionArm& A : In.Junctions[ji].Arms) ArmJ.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);
	TSet<int32> Drop;
	for (const FHtsRoad& R : In.Roads)
	{
		if (R.Pts.Num() < 2) continue;
		const int32* Ja = ArmJ.Find(static_cast<int64>(R.Uid) * 2);
		const int32* Jb = ArmJ.Find(static_cast<int64>(R.Uid) * 2 + 1);
		if (!Ja || !Jb || *Ja != *Jb) continue;
		const double L = R.Length();
		if (L >= (R.Cls <= 2 ? Opt.MaxMainM : Opt.MaxM)) continue;
		Drop.Add(R.Uid);
		Stats.Roads++;
		Stats.Metres += L;
		if (IsStructureRoadSimplify(R)) Stats.Decks++;
	}
	if (Drop.Num() == 0) { Out = In; return; }
	Out = FHtsRoadNetwork();
	for (const FHtsRoad& R : In.Roads) { if (!Drop.Contains(R.Uid)) Out.Roads.Add(R); }
	Out.Reindex();
	for (const FHtsJunction& J : In.Junctions)
	{
		FHtsJunction K = J;
		K.Arms.Reset();
		K.Ends.Reset();
		const bool bEnds = J.Ends.Num() == J.Arms.Num();
		for (int32 k = 0; k < J.Arms.Num(); ++k)
		{
			if (Drop.Contains(J.Arms[k].Uid)) continue;
			K.Arms.Add(J.Arms[k]);
			if (bEnds) K.Ends.Add(J.Ends[k]);
		}
		if (K.Arms.Num() < 2) { if (J.Arms.Num() >= 2) ++Stats.Junctions; continue; }        // what is left of the junction is the end of a road: the mesher gives it a turning area like any dead end
		Out.Junctions.Add(MoveTemp(K));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: stub loops: %s"), *Stats.ToString());
}

void HtsNetworkOps::CollapseShortGaps(const FHtsRoadNetwork& In, const FHtsGapOptions& Opt, const TMap<TPair<int32, int32>, double>& Trims, FHtsRoadNetwork& Out, FHtsGapStats& Stats)
{
	Stats = FHtsGapStats();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NJ = In.Junctions.Num();
	TMap<int64, int32> ArmJ;
	for (int32 ji = 0; ji < NJ; ++ji) for (const FHtsJunctionArm& A : In.Junctions[ji].Arms) ArmJ.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);
	// a junction that a bridge or a tunnel runs into is the business of the structure stages (deck ends, portals, span pads): left as it is
	TArray<uint8> Structure;
	Structure.Init(0, NJ);
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		for (const FHtsJunctionArm& A : In.Junctions[ji].Arms)
		{
			const int32 Ri = In.FindRoad(A.Uid);
			if (Ri != INDEX_NONE && IsStructureRoadSimplify(In.Roads[Ri])) { Structure[ji] = 1; break; }
		}
	}
	// the road between the two pads, as the mesher will build it: the course minus the cut-back at both ends (a road that would be left with under 3 m is not cut at all, see TrimCourse)
	struct FCand { double Clear; int32 Uid; int32 Ja, Jb; };
	TArray<FCand> Cands;
	for (const FHtsRoad& R : In.Roads)
	{
		if (R.Pts.Num() < 2 || IsStructureRoadSimplify(R)) continue;
		const int32* Ja = ArmJ.Find(static_cast<int64>(R.Uid) * 2);
		const int32* Jb = ArmJ.Find(static_cast<int64>(R.Uid) * 2 + 1);
		if (!Ja || !Jb || *Ja == *Jb) continue;
		const double L = R.Length();
		const double* Ta = Trims.Find(TPair<int32, int32>(R.Uid, 0));
		const double* Tb = Trims.Find(TPair<int32, int32>(R.Uid, 1));
		const double Cs = FMath::Min(Ta ? *Ta : 0.0, 0.4 * L), Ce = FMath::Min(Tb ? *Tb : 0.0, 0.4 * L);
		const bool bCut = Cs + Ce >= 0.3 && L - Cs - Ce >= 3.0;
		const double Clear = bCut ? L - Cs - Ce : L;
		if (Clear >= Opt.MinClearM) continue;
		++Stats.Short;
		if (Opt.bSkipStructures && (Structure[*Ja] || Structure[*Jb])) { ++Stats.NearStructure; continue; }
		Cands.Add({ Clear, R.Uid, *Ja, *Jb });
	}
	if (Cands.Num() == 0) { Out = In; return; }
	Algo::Sort(Cands, [](const FCand& A, const FCand& B) { return A.Clear < B.Clear || (A.Clear == B.Clear && A.Uid < B.Uid); });

	// the groups the chosen roads would make, with the limits of a junction that is still one crossing: at most MaxArms arms, none of them ending farther than MaxFarM from the centre the merged junction gets
	TArray<int32> Parent;
	Parent.SetNum(NJ);
	TArray<int32> Arms;
	Arms.SetNum(NJ);
	TArray<TArray<int32>> Members;
	Members.SetNum(NJ);
	for (int32 i = 0; i < NJ; ++i) { Parent[i] = i; Arms[i] = In.Junctions[i].Arms.Num(); Members[i].Add(i); }
	TSet<int32> Chosen;
	auto FarOf = [&](const TArray<int32>& G, int32 ExtraUid) -> double
	{
		FVector2d C = FVector2d::ZeroVector;
		for (int32 g : G) C += FVector2d(In.Junctions[g].X, In.Junctions[g].Y);
		C /= static_cast<double>(G.Num());
		double Far = 0.0;
		for (int32 g : G)
		{
			for (const FHtsJunctionArm& A : In.Junctions[g].Arms)
			{
				if (A.Uid == ExtraUid || Chosen.Contains(A.Uid)) continue;
				const int32 Ri = In.FindRoad(A.Uid);
				if (Ri == INDEX_NONE || In.Roads[Ri].Pts.Num() < 2) continue;
				Far = FMath::Max(Far, FVector2d::Distance(ArmEnd(In.Roads[Ri], A.Side), C));
			}
		}
		return Far;
	};
	for (const FCand& C : Cands)
	{
		const int32 A = FindGroup(Parent, C.Ja), B = FindGroup(Parent, C.Jb);
		if (A == B) { Arms[A] -= 2; Chosen.Add(C.Uid); continue; }       // the two junctions are one already (another chosen road joins them): this road is a loop of the merged junction
		TArray<int32> Joined = Members[A];
		Joined.Append(Members[B]);
		if (Arms[A] + Arms[B] - 2 > Opt.MaxArms) { ++Stats.TooManyArms; continue; }
		if (FarOf(Joined, C.Uid) > Opt.MaxFarM) { ++Stats.TooWide; continue; }
		Parent[A] = B;
		Arms[B] = Arms[A] + Arms[B] - 2;
		Members[B] = MoveTemp(Joined);
		Chosen.Add(C.Uid);
	}
	Stats.Roads = Chosen.Num();
	if (Chosen.Num() == 0) { Out = In; return; }
	FHtsCollapseOptions CO;
	CO.bEnabled = true;
	CO.OnlyUids = &Chosen;
	FHtsCollapseStats CS;
	CollapseShortConnectors(In, CO, Out, CS);
	Stats.Junctions = CS.Junctions;
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: short gaps: %s"), *Stats.ToString());
}
