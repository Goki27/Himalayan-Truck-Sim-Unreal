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

// ---------------------------------------------------------------- bends tighter than a truck can turn (FHtsBendOptions)
namespace
{
	/** Radius of the circle through three points (1e9 for a straight run or points that are too close together). */
	double Radius3(const FVector2d& A, const FVector2d& B, const FVector2d& C)
	{
		const double Ab = FVector2d::Distance(A, B), Bc = FVector2d::Distance(B, C), Ca = FVector2d::Distance(C, A);
		const double Cr = FMath::Abs((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
		if (Ab < 0.3 || Bc < 0.3) return 1e9;
		if (Cr < 1e-9) return FVector2d::DotProduct(A - B, C - B) > 0.0 ? 0.5 * FMath::Min(Ab, Bc) : 1e9;      // a spike (the road turns back on itself) is as tight as can be, a straight run is not tight
		return Ab * Bc * Ca / (2.0 * Cr);
	}

	/** Douglas-Peucker over the points [A, B]: marks the points to keep. */
	void Simplify(const TArray<FVector2d>& P, const TArray<double>& Z, int32 A, int32 B, double Eps, TArray<uint8>& Keep)
	{
		TArray<TPair<int32, int32>> Stack;
		Stack.Add(TPair<int32, int32>(A, B));
		while (Stack.Num() > 0)
		{
			const TPair<int32, int32> Seg = Stack.Pop();
			if (Seg.Value - Seg.Key < 2) continue;
			const FVector2d &S = P[Seg.Key], &E = P[Seg.Value];
			const FVector2d D = E - S;
			const double L = D.Size();
			double Worst = -1.0;
			int32 At = -1;
			for (int32 i = Seg.Key + 1; i < Seg.Value; ++i)
			{
				double Dist = L < 1e-9 ? FVector2d::Distance(P[i], S) : FMath::Abs(D.X * (P[i].Y - S.Y) - D.Y * (P[i].X - S.X)) / L;
				const double T = L < 1e-9 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(P[i] - S, D) / (L * L), 0.0, 1.0);
				Dist = FMath::Max(Dist, 0.5 * FMath::Abs(Z[i] - FMath::Lerp(Z[Seg.Key], Z[Seg.Value], T)));      // the height profile of the data stays too (a point where the grade changes is kept)
				if (Dist > Worst) { Worst = Dist; At = i; }
			}
			if (Worst > Eps)
			{
				Keep[At] = 1;
				Stack.Add(TPair<int32, int32>(Seg.Key, At));
				Stack.Add(TPair<int32, int32>(At, Seg.Value));
			}
		}
	}
}

int32 HtsNetworkOps::OpenBends(FHtsRoadNetwork& Net, const FHtsBendOptions& Opt, FHtsBendStats& Stats)
{
	Stats = FHtsBendStats();
	if (!Opt.bEnabled) return 0;
	int32 Changed = 0;

	// where the other roads run: a bend that is opened must not carry the road across another one
	const double Gs = 16.0;
	struct FSegRec { int32 Road; FVector2d A, B; };
	TMap<FIntPoint, TArray<FSegRec>> SegGrid;
	auto BuildGrid = [&]()
	{
		SegGrid.Empty();
		for (int32 ri = 0; ri < Net.Roads.Num(); ++ri)
		{
			const FHtsRoad& O = Net.Roads[ri];
			for (int32 i = 0; i + 1 < O.Pts.Num(); ++i)
			{
				const FVector2d A = HtsXy(O.Pts[i]), B = HtsXy(O.Pts[i + 1]);
				const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / Gs), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / Gs);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / Gs), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / Gs);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) SegGrid.FindOrAdd(FIntPoint(X, Y)).Add({ ri, A, B });
			}
		}
	};
	BuildGrid();
	TMap<int32, TArray<FVector3d>> Backup;                                  // the roads that were changed, as the data has them
	// the roads that a line crosses (proper intersections of segments); the stretch within EndSkip of the line's ends is the junction's business
	auto Partners = [&](int32 Self, const TArray<FVector2d>& L, const TArray<double>& Arc, double EndSkip, TSet<int32>& Out)
	{
		auto Side = [](const FVector2d& A, const FVector2d& B, const FVector2d& C) { return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); };
		for (int32 i = 0; i + 1 < L.Num(); ++i)
		{
			if (Arc[i] < EndSkip || Arc[i + 1] > Arc.Last() - EndSkip) continue;
			const FVector2d &A = L[i], &B = L[i + 1];
			const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / Gs), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / Gs);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / Gs), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / Gs);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				const TArray<FSegRec>* Cell = SegGrid.Find(FIntPoint(X, Y));
				if (!Cell) continue;
				for (const FSegRec& S : *Cell)
				{
					if (S.Road == Self) continue;
					if (Side(A, B, S.A) * Side(A, B, S.B) < 0.0 && Side(S.A, S.B, A) * Side(S.A, S.B, B) < 0.0) Out.Add(S.Road);
				}
			}
		}
	};
	auto LineOf = [](const TArray<FVector3d>& Pts, TArray<FVector2d>& L, TArray<double>& Arc)
	{
		L.Reset(); Arc.Reset();
		for (int32 i = 0; i < Pts.Num(); ++i) { L.Add(HtsXy(Pts[i])); Arc.Add(i ? Arc.Last() + FVector2d::Distance(L[i], L[i - 1]) : 0.0); }
	};
	auto PairKey = [](int32 A, int32 B) { return (static_cast<int64>(FMath::Min(A, B)) << 32) | static_cast<int64>(FMath::Max(A, B)); };
	// which roads cross which in the data: an opened bend may not make a pair that is not in this list
	TSet<int64> PairsBefore;
	{
		TArray<FVector2d> L;
		TArray<double> Arc;
		TSet<int32> Other;
		for (int32 ri = 0; ri < Net.Roads.Num(); ++ri)
		{
			if (Net.Roads[ri].Pts.Num() < 2) continue;
			LineOf(Net.Roads[ri].Pts, L, Arc);
			Other.Reset();
			Partners(ri, L, Arc, 1.5, Other);
			for (int32 o : Other) PairsBefore.Add(PairKey(ri, o));
		}
	}
	for (FHtsRoad& R : Net.Roads)
	{
		if (R.Pts.Num() < 3 || R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) continue;
		++Stats.Roads;
		const double Rmin = FMath::Max(Opt.MinRadiusM[FMath::Clamp(R.Cls, 0, 5)], Opt.PerHalf * (0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder));

		// the road resampled to a fixed spacing (every original point stays: the corners are what has to be found)
		TArray<FVector3d> Q;
		Q.Reserve(R.Pts.Num() * 2);
		Q.Add(R.Pts[0]);
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const int32 N = FMath::Max(1, FMath::CeilToInt(FVector2d::Distance(HtsXy(A), HtsXy(B)) / Opt.SpacingM));
			for (int32 k = 1; k <= N; ++k)
			{
				const FVector3d V = A + (B - A) * (static_cast<double>(k) / N);
				if (FVector2d::Distance(HtsXy(V), HtsXy(Q.Last())) < 0.05 && (k < N || i + 2 < R.Pts.Num())) continue;       // a doubled point is dropped (the last point of the road stays)
				Q.Add(V);
			}
		}
		const int32 M = Q.Num();
		if (M < 5) continue;
		TArray<double> Arc;
		Arc.SetNumUninitialized(M);
		Arc[0] = 0.0;
		for (int32 i = 1; i < M; ++i) Arc[i] = Arc[i - 1] + FVector2d::Distance(HtsXy(Q[i]), HtsXy(Q[i - 1]));
		TArray<uint8> Free;
		Free.Init(0, M);
		for (int32 i = 1; i + 1 < M; ++i) Free[i] = (Arc[i] >= Opt.EndKeepM && Arc[i] <= Arc[M - 1] - Opt.EndKeepM) ? 1 : 0;
		TArray<FVector2d> P, Orig;
		P.SetNumUninitialized(M);
		for (int32 i = 0; i < M; ++i) P[i] = HtsXy(Q[i]);
		Orig = P;
		bool bTight = false;
		for (int32 i = 1; i + 1 < M && !bTight; ++i) bTight = Free[i] && Radius3(P[i - 1], P[i], P[i + 1]) < Rmin * 0.98;
		if (!bTight) continue;
		++Stats.Tight;

		// curvature-limited smoothing: only the points whose circle is under the target move, halfway to the middle of their neighbours
		TArray<FVector2d> Next;
		bool bClamped = false;
		for (int32 Pass = 0; Pass < Opt.MaxPasses && !bClamped; ++Pass)
		{
			Next = P;
			bool bAny = false;
			for (int32 i = 1; i + 1 < M; ++i)
			{
				if (!Free[i] || Radius3(P[i - 1], P[i], P[i + 1]) >= Rmin) continue;
				FVector2d New = P[i] + 0.5 * (0.5 * (P[i - 1] + P[i + 1]) - P[i]);
				const FVector2d Off = New - Orig[i];
				const double Dist = Off.Size();
				if (Dist > Opt.MaxShiftM) { New = Orig[i] + Off * (Opt.MaxShiftM / Dist); bClamped = true; }
				if (FVector2d::DistSquared(New, P[i]) > 1e-8) { Next[i] = New; bAny = true; }
			}
			if (!bAny) break;
			P = Next;
		}

		{
			// never tighter than the data had it: smoothing a half circle between two fixed ends can leave a corner at the seam (a hairpin of 6 m radius came out with 2 m); the road then stays as it is
			double MinOrig = 1e9, MinNew = 1e9;
			for (int32 i = 1; i + 1 < M; ++i)
			{
				MinOrig = FMath::Min(MinOrig, Radius3(Orig[i - 1], Orig[i], Orig[i + 1]));
				MinNew = FMath::Min(MinNew, Radius3(P[i - 1], P[i], P[i + 1]));
			}
			if (MinNew < MinOrig - 0.05) { ++Stats.StillTight; continue; }
		}
		if (bClamped) { ++Stats.StillTight; continue; }         // the bend cannot be opened within the shift limit (a hairpin whose legs are too close): the road stays as the data has it, a clamped point would leave a kink
		bool bStill = false;
		for (int32 i = 1; i + 1 < M && !bStill; ++i) bStill = Free[i] && Radius3(P[i - 1], P[i], P[i + 1]) < Rmin * 0.9;
		if (bStill) ++Stats.StillTight; else ++Stats.Opened;
		double Shift = 0.0;
		for (int32 i = 0; i < M; ++i)
		{
			const double D = FVector2d::Distance(P[i], Orig[i]);
			Shift = FMath::Max(Shift, D);
			if (D > 0.05) ++Stats.Moved;
		}
		Stats.MaxShiftM = FMath::Max(Stats.MaxShiftM, Shift);


		// fewer points again where the line is straight
		TArray<uint8> Keep;
		Keep.Init(0, M);
		Keep[0] = 1; Keep[M - 1] = 1;
		TArray<double> Zs;
		Zs.SetNumUninitialized(M);
		for (int32 i = 0; i < M; ++i) Zs[i] = Q[i].Z;
		Simplify(P, Zs, 0, M - 1, Opt.SimplifyM, Keep);
		// never a long segment next to the dense points of a bend: the strip's spline would swing out there (a segment of 80 m beside 2 m ones gave radii of 0.2 m); at most MaxSegM between two points
		{
			double LastArc = 0.0;
			for (int32 i = 1; i < M; ++i)
			{
				if (Keep[i]) { LastArc = Arc[i]; continue; }
				if (Arc[i] - LastArc >= Opt.MaxSegM) { Keep[i] = 1; LastArc = Arc[i]; }
			}
		}
		TArray<FVector3d> Out;
		for (int32 i = 0; i < M; ++i) { if (Keep[i]) Out.Add(FVector3d(P[i].X, P[i].Y, Q[i].Z)); }
		Backup.Add(static_cast<int32>(&R - Net.Roads.GetData()), R.Pts);
		R.Pts = MoveTemp(Out);
		++Changed;
	}
	// the check against the final geometry of every road: a road that crosses one the data does not let it cross goes back to its original course (together with the other road when that was opened too)
	for (int32 Round = 0; Round < 4 && Backup.Num() > 0; ++Round)
	{
		BuildGrid();
		TArray<int32> Undo;
		TArray<FVector2d> L;
		TArray<double> Arc;
		TSet<int32> Other;
		for (const TPair<int32, TArray<FVector3d>>& B : Backup)
		{
			LineOf(Net.Roads[B.Key].Pts, L, Arc);
			Other.Reset();
			Partners(B.Key, L, Arc, 1.5, Other);
			for (int32 o : Other)
			{
				if (PairsBefore.Contains(PairKey(B.Key, o))) continue;
				Undo.AddUnique(B.Key);
				if (Backup.Contains(o)) Undo.AddUnique(o);
			}
		}
		if (Undo.Num() == 0) break;
		for (int32 ri : Undo)
		{
			Net.Roads[ri].Pts = Backup.FindChecked(ri);
			Backup.Remove(ri);
			++Stats.Reverted; --Stats.Opened; --Changed;
		}
	}
	return Changed;
}

int32 HtsNetworkOps::BridgeJointGaps(FHtsRoadNetwork& Net, const FHtsJointGapOptions& Opt)
{
	if (!Opt.bEnabled) return 0;
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	TArray<FHtsRoad> Added;
	TSet<int32> Drop;
	for (int32 ji = 0; ji < Net.Junctions.Num(); ++ji)
	{
		const FHtsJunction& J = Net.Junctions[ji];
		if (J.Arms.Num() != 2 || J.bDeadEnd) continue;
		const int32 Ia = Net.FindRoad(J.Arms[0].Uid), Ib = Net.FindRoad(J.Arms[1].Uid);
		if (Ia == INDEX_NONE || Ib == INDEX_NONE || Ia == Ib) continue;
		const FHtsRoad &A = Net.Roads[Ia], &B = Net.Roads[Ib];
		if (A.Pts.Num() < 2 || B.Pts.Num() < 2) continue;
		const FVector3d Ea = J.Arms[0].Side == 0 ? A.Pts[0] : A.Pts.Last();
		const FVector3d Eb = J.Arms[1].Side == 0 ? B.Pts[0] : B.Pts.Last();
		const double Gap = FVector2d::Distance(HtsXy(Ea), HtsXy(Eb));
		if (Gap < Opt.MinGapM || Gap > Opt.MaxGapM) continue;
		FHtsRoad C;
		C.Uid = NextUid++;
		C.Cls = FMath::Min(A.Cls, B.Cls);
		C.Width = FMath::Max(A.Width, B.Width);
		C.bDual = A.bDual && B.bDual;
		C.Lanes = A.Cls <= B.Cls ? A.Lanes : B.Lanes;
		C.Ref = A.Cls <= B.Cls ? A.Ref : B.Ref;
		const int32 N = FMath::Max(2, FMath::CeilToInt(Gap / Opt.SpacingM));
		for (int32 k = 0; k <= N; ++k) C.Pts.Add(Ea + (Eb - Ea) * (static_cast<double>(k) / N));
		C.RealMetres = Gap;
		Added.Add(C);
		Drop.Add(ji);
	}
	if (Added.Num() == 0) return 0;
	TArray<FHtsJunction> Kept;
	for (int32 ji = 0; ji < Net.Junctions.Num(); ++ji) { if (!Drop.Contains(ji)) Kept.Add(Net.Junctions[ji]); }
	Net.Junctions = MoveTemp(Kept);
	Net.Roads.Append(Added);
	Net.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: joint gaps: %d joints whose ends lie %.0f-%.0f m apart got a road of their own"), Added.Num(), Opt.MinGapM, Opt.MaxGapM);
	return Added.Num();
}

int32 HtsNetworkOps::RelaxGrades(FHtsRoadNetwork& Net, const FHtsGradeOptions& Opt, FHtsGradeStats& Stats)
{
	Stats = FHtsGradeStats();
	if (!Opt.bEnabled) return 0;
	int32 Changed = 0;
	for (FHtsRoad& R : Net.Roads)
	{
		const int32 N = R.Pts.Num();
		if (N < 3 || R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) continue;
		TArray<double> D;                                                     // segment lengths
		D.SetNumUninitialized(N - 1);
		bool bSteep = false;
		for (int32 i = 0; i + 1 < N; ++i)
		{
			D[i] = FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
			if (D[i] > 2.0 && FMath::Abs(R.Pts[i + 1].Z - R.Pts[i].Z) > Opt.TriggerGrade * D[i]) bSteep = true;
		}
		if (!bSteep) continue;
		++Stats.Candidates;
		TArray<double> Z;
		Z.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) Z[i] = R.Pts[i].Z;
		const TArray<double> Z0 = Z;
		// alternating projections onto "no segment steeper than the limit", ends fixed
		double Worst = 0.0;
		for (int32 Sweep = 0; Sweep < Opt.Sweeps; ++Sweep)
		{
			for (int32 i = 1; i + 1 < N; ++i) Z[i] = FMath::Clamp(Z[i], Z[i - 1] - Opt.LimitGrade * D[i - 1], Z[i - 1] + Opt.LimitGrade * D[i - 1]);
			for (int32 i = N - 2; i >= 1; --i) Z[i] = FMath::Clamp(Z[i], Z[i + 1] - Opt.LimitGrade * D[i], Z[i + 1] + Opt.LimitGrade * D[i]);
			Worst = 0.0;
			for (int32 i = 0; i + 1 < N; ++i) { if (D[i] > 1e-3) Worst = FMath::Max(Worst, FMath::Abs(Z[i + 1] - Z[i]) - Opt.LimitGrade * D[i]); }
			if (Worst < 0.01) break;
		}
		if (Worst >= 0.05) { ++Stats.TooSteep; continue; }                     // the climb between the ends is more than the limit allows
		double Delta = 0.0;
		for (int32 i = 0; i < N; ++i) Delta = FMath::Max(Delta, FMath::Abs(Z[i] - Z0[i]));
		if (Delta > Opt.MaxDeltaM) { ++Stats.TooFar; continue; }
		for (int32 i = 0; i < N; ++i) R.Pts[i].Z = Z[i];
		Stats.MaxDeltaM = FMath::Max(Stats.MaxDeltaM, Delta);
		++Stats.Relaxed;
		++Changed;
	}
	return Changed;
}
