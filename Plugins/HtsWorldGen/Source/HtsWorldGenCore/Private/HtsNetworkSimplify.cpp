#include "HtsNetworkOps.h"

#include "Algo/Reverse.h"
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
				const double MaxShift = R.Cls <= 2 ? Opt.MaxShiftMainM : Opt.MaxShiftM; if (Dist > MaxShift) { New = Orig[i] + Off * (MaxShift / Dist); bClamped = true; }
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
		C.bMade = true;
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

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Restoring the main roads (register row I112, Docs/ROAD_CONNECTIVITY.md): the stretches of the numbered-road skeleton that the data step cut out (FHtsRestoreOptions in HtsNetworkOps.h)
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
namespace
{
	struct FSkelPt { FVector3d P = FVector3d::ZeroVector; int32 Road = 0; };
	struct FSkelEdge { int32 To = 0; double Len = 0.0; double Cost = 0.0; };
	struct FHeapNode { double D = 0.0; int32 N = 0; };
	bool HeapBefore(const FHeapNode& A, const FHeapNode& B) { return A.D < B.D || (A.D == B.D && A.N < B.N); }

	/** A slip road of the skeleton file carries "|link" at the end of its surface text (the loader of the network has no other free field). */
	bool IsSlipRoad(const FHtsRoad& R) { return R.Surface.EndsWith(TEXT("|link")); }

	/** The skeleton as a graph of its points; roads that share an OpenStreetMap node end at the very same coordinates and are joined there by an edge of no length. */
	struct FSkeletonGraph
	{
		TArray<FSkelPt> Pts;
		TArray<TArray<FSkelEdge>> Adj;
		TMap<FIntPoint, TArray<int32>> Grid;               // 16 m cells over the points

		void Build(const FHtsRoadNetwork& S, double LinkCost, double JoinM)
		{
			TMap<FIntPoint, int32> EndAt;
			TArray<int32> Ends;
			for (int32 ri = 0; ri < S.Roads.Num(); ++ri)
			{
				const FHtsRoad& R = S.Roads[ri];
				if (R.Pts.Num() < 2) continue;
				const double Cost = IsSlipRoad(R) ? LinkCost : 1.0;
				int32 Prev = -1;
				for (int32 k = 0; k < R.Pts.Num(); ++k)
				{
					const int32 Id = Pts.Num();
					FSkelPt P;
					P.P = R.Pts[k]; P.Road = ri;
					Pts.Add(P);
					Adj.AddDefaulted();
					Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(R.Pts[k].X / 16.0), FMath::FloorToInt(R.Pts[k].Y / 16.0))).Add(Id);
					if (Prev >= 0)
					{
						const double L = FVector2d::Distance(HtsXy(R.Pts[k - 1]), HtsXy(R.Pts[k]));
						Adj[Prev].Add({ Id, L, L * Cost });
						Adj[Id].Add({ Prev, L, L * Cost });
					}
					Prev = Id;
					if (k == 0 || k == R.Pts.Num() - 1)
					{
						const FIntPoint Key(FMath::RoundToInt(R.Pts[k].X * 100.0), FMath::RoundToInt(R.Pts[k].Y * 100.0));
						if (const int32* Other = EndAt.Find(Key)) { Adj[Id].Add({ *Other, 0.0, 0.0 }); Adj[*Other].Add({ Id, 0.0, 0.0 }); }
						else { EndAt.Add(Key, Id); Ends.Add(Id); }
					}
				}
			}
			// the free ends of the skeleton (a way that ends where the data's other carriageway goes on: the one-way ways of a dual carriageway that the data step keeps alternate between the two sides, and the nodes of the
			// two sides are not the same): an end joins the nearest point of another road within JoinM by a short edge, like the data step's own gap closing
			for (int32 Id : Ends)
			{
				const FSkelPt& E = Pts[Id];
				const int32 Cx = FMath::FloorToInt(E.P.X / 16.0), Cy = FMath::FloorToInt(E.P.Y / 16.0);
				const int32 Rc = FMath::CeilToInt(JoinM / 16.0);                // (the cells that can hold a point within JoinM)
				int32 Best = -1;
				double BestD = JoinM;
				for (int32 dx = -Rc; dx <= Rc; ++dx) for (int32 dy = -Rc; dy <= Rc; ++dy)
				{
					const TArray<int32>* L = Grid.Find(FIntPoint(Cx + dx, Cy + dy));
					if (!L) continue;
					for (int32 j : *L)
					{
						if (Pts[j].Road == E.Road) continue;
						const double D = FVector2d::Distance(HtsXy(Pts[j].P), HtsXy(E.P));
						if (D < BestD - 1e-9 || (FMath::Abs(D - BestD) <= 1e-9 && Best >= 0 && j < Best)) { BestD = D; Best = j; }
					}
				}
				if (Best >= 0 && BestD > 0.02) { Adj[Id].Add({ Best, BestD, BestD * 1.5 }); Adj[Best].Add({ Id, BestD, BestD * 1.5 }); }
			}
		}
	};

	/** The segments of the network in 16 m cells: the nearest road of a class group to a point. */
	class FNetCover
	{
	public:
		explicit FNetCover(const FHtsRoadNetwork& InNet) : Net(InNet)
		{
			for (int32 r = 0; r < Net.Roads.Num(); ++r)
			{
				const FHtsRoad& R = Net.Roads[r];
				for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
				{
					const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
					const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / Cell), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / Cell);
					const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / Cell);
					for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.FindOrAdd(FIntPoint(X, Y)).Add(FIntPoint(r, i));
				}
			}
		}

		/** The nearest road of class MaxCls or better within MaxD (plan distance, at most 16 m) of (X, Y): its index and the foot point on it (with the height of the road there); a foot point within EndSnapM
		 *  of an end of the road (of 3 x EndSnapM when the road is a bridge or tunnel: those cannot be split) is the end itself. */
		bool Nearest(double X, double Y, double MaxD, int32 MaxCls, int32& OutRoad, FVector3d& OutFoot, int32& OutEndSide, double EndSnapM = 6.0) const
		{
			OutEndSide = -1;
			double Best = MaxD;
			bool bFound = false;
			int32 BestSeg = -1;
			double BestT = 0.0;
			const int32 Cx = FMath::FloorToInt(X / Cell), Cy = FMath::FloorToInt(Y / Cell);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<FIntPoint>* L = Grid.Find(FIntPoint(Cx + dx, Cy + dy));
				if (!L) continue;
				for (const FIntPoint& S : *L)
				{
					const FHtsRoad& R = Net.Roads[S.X];
					if (R.Cls > MaxCls) continue;
					const FVector3d &A = R.Pts[S.Y], &B = R.Pts[S.Y + 1];
					const FVector2d AB = HtsXy(B) - HtsXy(A);
					const double L2 = AB.X * AB.X + AB.Y * AB.Y;
					const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(FVector2d(X, Y) - HtsXy(A), AB) / L2, 0.0, 1.0) : 0.0;
					const double D = FVector2d::Distance(FVector2d(X, Y), HtsXy(A) + AB * T);
					if (D < Best) { Best = D; bFound = true; OutRoad = S.X; BestSeg = S.Y; BestT = T; OutFoot = A + (B - A) * T; }
				}
			}
			if (bFound)
			{
				const FHtsRoad& R = Net.Roads[OutRoad];
				double ToStart = BestT * FVector2d::Distance(HtsXy(R.Pts[BestSeg]), HtsXy(R.Pts[BestSeg + 1]));
				for (int32 i = 0; i < BestSeg; ++i) ToStart += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
				double ToEnd = (1.0 - BestT) * FVector2d::Distance(HtsXy(R.Pts[BestSeg]), HtsXy(R.Pts[BestSeg + 1]));
				for (int32 i = BestSeg + 1; i + 1 < R.Pts.Num(); ++i) ToEnd += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
				const double Snap = (R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) ? 3.0 * EndSnapM : EndSnapM;
				if (ToStart <= Snap && ToStart <= ToEnd) { OutFoot = R.Pts[0]; OutEndSide = 0; }
				else if (ToEnd <= Snap) { OutFoot = R.Pts.Last(); OutEndSide = 1; }
			}
			return bFound;
		}

	private:
		static constexpr double Cell = 16.0;
		const FHtsRoadNetwork& Net;
		TMap<FIntPoint, TArray<FIntPoint>> Grid;
	};

	/** The distance (plan) along the road from its start to the point of the road nearest to P. */
	double ArcOnRoad(const FHtsRoad& R, const FVector3d& P)
	{
		const FVector2d Q = HtsXy(P);
		double Best = 1.0e18, BestArc = 0.0, Cum = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector2d A = HtsXy(R.Pts[i]), AB = HtsXy(R.Pts[i + 1]) - A;
			const double L2 = AB.X * AB.X + AB.Y * AB.Y, L = FMath::Sqrt(L2);
			const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(Q - A, AB) / L2, 0.0, 1.0) : 0.0;
			const double D = FVector2d::Distance(Q, A + AB * T);
			if (D < Best) { Best = D; BestArc = Cum + T * L; }
			Cum += L;
		}
		return BestArc;
	}

	/** The roads of the network as a graph to ask how far it is to drive from one road to another: the junctions (and the free ends) are the nodes, the roads the edges, taken both ways (a detour is a detour in either direction).
	 *  shortcut: one-way roads and turn bans are ignored (a detour is judged on the lengths of the roads); upgrade: a directed graph from the lane graph when the restoration runs after it. */
	class FDriveGraph
	{
	public:
		explicit FDriveGraph(const FHtsRoadNetwork& Net)
		{
			EndNode.Init(-1, Net.Roads.Num() * 2);
			for (const FHtsJunction& J : Net.Junctions)
			{
				if (J.Arms.Num() < 2) continue;
				const int32 N = NewNode();
				for (const FHtsJunctionArm& A : J.Arms)
				{
					const int32 r = Net.FindRoad(A.Uid);
					if (r != INDEX_NONE && (A.Side == 0 || A.Side == 1)) EndNode[r * 2 + A.Side] = N;
				}
			}
			Len.SetNumZeroed(Net.Roads.Num());
			for (int32 r = 0; r < Net.Roads.Num(); ++r)
			{
				const TArray<FVector3d>& P = Net.Roads[r].Pts;
				for (int32 i = 0; i + 1 < P.Num(); ++i) Len[r] += FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i + 1]));
				const int32 A = End(r, 0), B = End(r, 1);
				Adj[A].Add({ B, Len[r] }); Adj[B].Add({ A, Len[r] });
			}
		}

		double Length(int32 Road) const { return Len[Road]; }

		/** The shortest drive from the point at ArcA on road Ra to the point at ArcB on road Rb; a number above Limit when it is longer than Limit (the search stops there). */
		double Drive(int32 Ra, double ArcA, int32 Rb, double ArcB, double Limit) const
		{
			if (Ra == Rb) return FMath::Abs(ArcA - ArcB);
			TMap<int32, double> Dist;
			TArray<FHeapNode> Heap;
			auto Seed = [&](int32 N, double D)
			{
				const double* Old = Dist.Find(N);
				if (!Old || D < *Old) { Dist.Add(N, D); Heap.HeapPush(FHeapNode{ D, N }, HeapBefore); }
			};
			Seed(EndNode[Ra * 2], ArcA);
			Seed(EndNode[Ra * 2 + 1], Len[Ra] - ArcA);
			const int32 Ta = EndNode[Rb * 2], Tb = EndNode[Rb * 2 + 1];
			double Best = 2.0 * Limit + 1.0;
			while (Heap.Num() > 0)
			{
				FHeapNode Top;
				Heap.HeapPop(Top, HeapBefore, EAllowShrinking::No);
				if (Top.D > Dist[Top.N]) continue;
				if (Top.D >= Best || Top.D > Limit) break;
				if (Top.N == Ta) Best = FMath::Min(Best, Top.D + ArcB);
				if (Top.N == Tb) Best = FMath::Min(Best, Top.D + Len[Rb] - ArcB);
				for (const FSkelEdge& E : Adj[Top.N]) Seed(E.To, Top.D + E.Len);
			}
			return Best;
		}

	private:
		int32 NewNode() { Adj.AddDefaulted(); return Adj.Num() - 1; }
		int32 End(int32 Road, int32 Side) { int32& N = EndNode[Road * 2 + Side]; if (N < 0) N = NewNode(); return N; }
		TArray<TArray<FSkelEdge>> Adj;                    // (FSkelEdge: To and Len are used here)
		TArray<int32> EndNode;                            // the node at the end Side of road Road: index Road * 2 + Side
		TArray<double> Len;
	};

	/** The steepest climb over any 10 m (plan) of a polyline, as a fraction. */
	double MaxGrade10(const TArray<FVector3d>& P)
	{
		TArray<double> Cum;
		Cum.Add(0.0);
		for (int32 i = 0; i + 1 < P.Num(); ++i) Cum.Add(Cum.Last() + FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i + 1])));
		double Worst = 0.0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			for (int32 j = i + 1; j < P.Num(); ++j)
			{
				const double Ds = Cum[j] - Cum[i];
				if (Ds < 10.0 && j + 1 < P.Num()) continue;
				if (Ds > 1.0) Worst = FMath::Max(Worst, FMath::Abs(P[j].Z - P[i].Z) / Ds);
				break;
			}
		}
		return Worst;
	}

	/** Presses the heights of a stretch down to Opt.MaxGrade with its two ends fixed (RelaxGrades on a network of this one road); false when the climb between the ends is more than the grade allows or a point would have to
	 *  move farther than Opt.MaxDeltaM: the two contacts of the stretch then lie at two levels of a stacked hairpin and the stretch is a ladder, not a road. */
	bool PressStretchGrade(TArray<FVector3d>& P, const FHtsRestoreOptions& Opt, bool bMust, double* OutDelta = nullptr, int32* OutWhy = nullptr)
	{
		if (Opt.MaxGrade <= 0.0) return true;
		double Limit = Opt.MaxGrade;
		if (bMust)                                                           // a link that nothing else replaces: the least steep road its two contacts allow
		{
			double Plan = 0.0;
			for (int32 i = 0; i + 1 < P.Num(); ++i) Plan += FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i + 1]));
			if (Plan > 1.0) Limit = FMath::Clamp(1.15 * FMath::Abs(P.Last().Z - P[0].Z) / Plan, Opt.MaxGrade, FMath::Max(Opt.MaxGrade, Opt.LinkGrade));
		}
		FHtsRoadNetwork One;
		FHtsRoad R;
		R.Pts = P;
		One.Roads.Add(R);
		FHtsGradeOptions Go;
		Go.TriggerGrade = Limit; Go.LimitGrade = Limit; Go.MaxDeltaM = bMust ? 2.0 * Opt.MaxDeltaM : Opt.MaxDeltaM;           // (the skeleton's own profile has a step of 20 m or more at some hairpins: a link that must be made may move farther)
		FHtsGradeStats St;
		HtsNetworkOps::RelaxGrades(One, Go, St);
		if (OutDelta) *OutDelta = St.MaxDeltaM;
		if (St.TooSteep > 0 || St.TooFar > 0) { if (OutWhy) *OutWhy = St.TooSteep > 0 ? 1 : 2; return false; }
		P = One.Roads[0].Pts;
		if (MaxGrade10(P) > Limit + 0.05) { if (OutWhy) *OutWhy = 3; return false; }
		return true;                    // (RelaxGrades looks at segments over 2 m of a road of three points or more: the window catches the short end segments)
	}

	int32 UfFind(TArray<int32>& Parent, int32 X)
	{
		while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; }
		return X;
	}

	/** One stretch of the skeleton as new roads: Pts runs from the start point to the end point, RoadOf names the skeleton road of every point; the roads are cut where the skeleton road changes. */
	int32 AddStretchRoads(TArray<FHtsRoad>& Out, const FHtsRoadNetwork& Skel, const TArray<FVector3d>& Pts, const TArray<int32>& RoadOf, const FHtsRestoreOptions& Opt, int32& NextUid)
	{
		int32 Added = 0;
		int32 From = 0;
		auto Flush = [&](int32 To)
		{
			if (To <= From) return;
			TArray<FVector3d> P;
			for (int32 k = From; k <= To; ++k)
			{
				if (P.Num() > 0 && FVector2d::Distance(HtsXy(P.Last()), HtsXy(Pts[k])) < 0.05) continue;
				P.Add(Pts[k]);
			}
			if (P.Num() < 2) return;
			double L = 0.0;
			for (int32 k = 0; k + 1 < P.Num(); ++k) L += FVector2d::Distance(HtsXy(P[k]), HtsXy(P[k + 1]));
			const FHtsRoad& S = Skel.Roads[RoadOf[From + 1 <= To ? From + 1 : From]];
			if (L < Opt.MinPieceM && Added > 0)
			{
				FHtsRoad& Prev = Out.Last();                           // a sliver between two skeleton roads goes with the piece before it
				for (int32 k = 1; k < P.Num(); ++k) Prev.Pts.Add(P[k]);
				Prev.RealMetres += L * 19.0;
				return;
			}
			FHtsRoad R;
			R.Uid = NextUid++;
			R.Cls = S.Cls; R.Width = S.Width; R.bDual = S.bDual; R.bRoundabout = S.bRoundabout;
			R.bMade = true;                                             // the course of the skeleton, the heights of the ground: no way of the data behind it (a closed link when too steep, D-GRD1)
			R.bBridge = S.bBridge && L >= 12.0; R.bTunnel = S.bTunnel && L >= 12.0;
			R.Ref = S.Ref; R.Name = S.Name; R.Lanes = S.Lanes;
			if (!FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_RESTORE_DIR")).IsEmpty()) R.Name = TEXT("RESTORED");        // debugging aid: the pictures of a run with the variable set show what was taken back
			R.Surface = S.Surface;
			if (R.Surface.EndsWith(TEXT("|link"))) R.Surface.LeftChopInline(5);
			R.RealMetres = L * 19.0;
			R.Pts = MoveTemp(P);
			Out.Add(MoveTemp(R));
			++Added;
		};
		for (int32 k = 1; k < Pts.Num(); ++k)
		{
			if (RoadOf[k] != RoadOf[k - 1] && k - 1 > From) { Flush(k - 1); From = k - 1; }
		}
		Flush(Pts.Num() - 1);
		return Added;
	}
}

void HtsNetworkOps::RestoreMainRoads(FHtsRoadNetwork& Net, const FHtsRestoreOptions& Opt, FHtsRestoreStats& Stats)
{
	Stats = FHtsRestoreStats();
	if (!Opt.bEnabled || !Opt.Skeleton || Opt.Skeleton->Roads.Num() == 0 || (!Opt.bConnect && !Opt.bEnds)) return;
	const FHtsRoadNetwork& Skel = *Opt.Skeleton;
	Net.Reindex();
	FSkeletonGraph G;
	G.Build(Skel, Opt.LinkCost, Opt.SkeletonJoinM);
	const int32 NP = G.Pts.Num();
	Stats.SkeletonRoads = Skel.Roads.Num();
	if (NP == 0) return;

	// components of the network: roads that share a junction (the topology repair has made the records of every node)
	TArray<int32> RoadComp;
	RoadComp.SetNumUninitialized(Net.Roads.Num());
	for (int32 r = 0; r < Net.Roads.Num(); ++r) RoadComp[r] = r;
	for (const FHtsJunction& J : Net.Junctions)
	{
		int32 First = INDEX_NONE;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 r = Net.FindRoad(A.Uid);
			if (r == INDEX_NONE) continue;
			if (First == INDEX_NONE) First = r; else RoadComp[UfFind(RoadComp, r)] = UfFind(RoadComp, First);
		}
	}
	for (int32 r = 0; r < Net.Roads.Num(); ++r) RoadComp[r] = UfFind(RoadComp, r);
	{
		TSet<int32> Roots;
		for (int32 c : RoadComp) Roots.Add(c);
		Stats.Components = Roots.Num();
	}

	// coverage: a skeleton point is covered when a road of the network lies within CoverM; a numbered point needs a numbered road, a lower road of the skeleton (a highway number on a lane) any road up to its class
	const FNetCover Cover(Net);
	TArray<uint8> Cov;
	TArray<int32> Lab;                                                           // component (root road index) of the covering road
	TArray<FVector3d> Foot;                                                      // the foot point on it
	TArray<int32> FootRoad, FootSide;                                            // the covering road, and which end of it the foot point is (-1: a point inside the road)
	Cov.Init(0, NP); Lab.Init(-1, NP); Foot.SetNumZeroed(NP); FootRoad.Init(-1, NP); FootSide.Init(-1, NP);
	int32 NCov = 0;
	for (int32 i = 0; i < NP; ++i)
	{
		int32 Ri = INDEX_NONE, Side = -1;
		FVector3d F = FVector3d::ZeroVector;
		const int32 MaxCls = FMath::Max(2, Skel.Roads[G.Pts[i].Road].Cls);
		if (Cover.Nearest(G.Pts[i].P.X, G.Pts[i].P.Y, Opt.CoverM, MaxCls, Ri, F, Side)) { Cov[i] = 1; Lab[i] = RoadComp[Ri]; Foot[i] = F; FootRoad[i] = Ri; FootSide[i] = Side; ++NCov; }
	}
	Stats.CoveredShare = static_cast<double>(NCov) / NP;

	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	TArray<FVector2d> Used;                                                      // the points of every stretch that was added (an end next to one is reached)
	TArray<FHtsRoad> Fresh;                                                      // the new roads (added to Net at the end: the cover above reads Net.Roads)
	struct FArmJob { int32 NetRoad = -1, NetSide = 0, NewUid = -1, NewSide = 0; };
	TArray<FArmJob> ArmJobs;                                                     // new road ends that lie on an end of a road of the network: they become arms of its junction (a node wider than the topology repair allows takes no further end by itself)
	struct FSplitJob { int32 Road = -1; FVector3d At = FVector3d::ZeroVector; };
	TArray<FSplitJob> SplitJobs;                                                 // new road ends that lie in the middle of a road of the network: the road is cut there at the end of the call

	// the road(s) of a stretch: Nodes = the skeleton points between two contacts with the network, StartPt / EndPt on the roads they join; the height runs from the one to the other
	auto Apply = [&](const TArray<int32>& Nodes, const FVector3d& StartPt, double ZsStart, int32 StartRoad, int32 StartSide, const FVector3d& EndPt, double ZsEnd, int32 EndRoad, int32 EndSide, const TCHAR* Kind, bool bSteepOk) -> double
	{
		TArray<FVector3d> Pts;
		TArray<int32> RoadOf;
		TArray<double> Arc;
		Pts.Add(StartPt); RoadOf.Add(G.Pts[Nodes[0]].Road); Arc.Add(0.0);
		double S = 0.0;
		FVector2d Prev = HtsXy(StartPt);
		for (int32 k = 0; k < Nodes.Num(); ++k)
		{
			const FVector3d& P = G.Pts[Nodes[k]].P;
			S += FVector2d::Distance(Prev, HtsXy(P)); Prev = HtsXy(P);
			Pts.Add(P); RoadOf.Add(G.Pts[Nodes[k]].Road); Arc.Add(S);
		}
		S += FVector2d::Distance(Prev, HtsXy(EndPt));
		Pts.Add(EndPt); RoadOf.Add(G.Pts[Nodes.Last()].Road); Arc.Add(S);
		// the heights follow the skeleton's profile, moved by a straight line from the offset at the one contact to the offset at the other (the heights of the two roads), then pressed down to the grade limit with both ends fixed
		// (PressStretchGrade). A contact is the road nearest in plan: at stacked hairpin legs it can be the other level (the contacts lie 10-22 m apart in height over a stretch of 20 m: a ladder, 28 pieces of the whole map
		// climbed over 40 %, acceptance N11); such a stretch is not made when anything drivable does the work, see the two passes below.
		// shortcut: the right level of such a hairpin has no road and the missing leg is not restored (two tries failed: a coverage that also asks for the height, a contact chosen by height among the roads within 6 m); a
		// stretch that must be made takes the least steep road the contacts allow (up to LinkGrade: 18 of the 418 stretches of the whole map are over 30 %, each one the only way or a drive round of 19 km or more); upgrade: restore the missing leg of the hairpin first
		const double E0 = StartPt.Z - ZsStart, E1 = EndPt.Z - ZsEnd;
		const bool bDebugStretch = !FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_RESTORE_DIR")).IsEmpty();
		double GSkel = 0.0;
		if (bDebugStretch) { TArray<FVector3d> Sk = Pts; Sk[0].Z = ZsStart; Sk.Last().Z = ZsEnd; GSkel = MaxGrade10(Sk); }
		for (int32 k = 1; k + 1 < Pts.Num(); ++k) Pts[k].Z += E0 + (E1 - E0) * (S > 1e-6 ? Arc[k] / S : 0.0);
		const double GBlend = bDebugStretch ? MaxGrade10(Pts) : 0.0;
		double Delta = 0.0; int32 Why = 0;
		const bool bDrivable = PressStretchGrade(Pts, Opt, bSteepOk, &Delta, &Why);
		if (bDebugStretch) UE_LOG(LogHtsWorldGen, Log, TEXT("restore debug: stretch %.0f m (%s) from (%.0f, %.0f) to (%.0f, %.0f): the roads are %.1f m and %.1f m off the heights of the skeleton at the two contacts, grade %.0f %% on the skeleton, %.0f %% blended, %.0f %% as made%s, the contacts lie at %.1f m and %.1f m, moved by %.1f m, why not %d"), S, Kind, StartPt.X, StartPt.Y, EndPt.X, EndPt.Y, E0, E1, GSkel * 100.0, GBlend * 100.0, MaxGrade10(Pts) * 100.0, bDrivable ? TEXT("") : TEXT(" (NOT MADE: too steep)"), StartPt.Z, EndPt.Z, Delta, Why);
		if (!bDrivable) return -1.0;
		for (const FVector3d& P : Pts) Used.Add(HtsXy(P));
		const int32 FreshBefore = Fresh.Num();
		Stats.RoadsAdded += AddStretchRoads(Fresh, Skel, Pts, RoadOf, Opt, NextUid);
		if (Fresh.Num() > FreshBefore)
		{
			if (StartRoad >= 0 && StartSide >= 0) ArmJobs.Add({ StartRoad, StartSide, Fresh[FreshBefore].Uid, 0 });
			if (EndRoad >= 0 && EndSide >= 0) ArmJobs.Add({ EndRoad, EndSide, Fresh.Last().Uid, 1 });
			if (StartRoad >= 0 && StartSide < 0) SplitJobs.Add({ StartRoad, StartPt });
			if (EndRoad >= 0 && EndSide < 0) SplitJobs.Add({ EndRoad, EndPt });
		}
		// what the stretch covers now is a road of the network: later stretches stop at it and reuse its points
		for (int32 k = 0; k < Nodes.Num(); ++k) { Cov[Nodes[k]] = 1; Foot[Nodes[k]] = Pts[k + 1]; }
		return S;
	};

	// ---- 1. connect the components: the shortest set of stretches of the skeleton that joins everything the skeleton can join, and the stretches whose gap the drive can only go round far
	if (Opt.bConnect)
	{
		const FDriveGraph Driving(Net);
		constexpr double Inf = 1.0e18;
		TArray<double> Dist;
		TArray<int32> Par, Src;                                                        // Src: the covered point a path starts from (the contact with the network)
		Dist.Init(Inf, NP); Par.Init(-1, NP); Src.Init(-1, NP);
		TArray<FHeapNode> Heap;
		for (int32 a = 0; a < NP; ++a)
		{
			if (!Cov[a]) continue;
			bool bEdge = false;
			for (const FSkelEdge& E : G.Adj[a]) { if (!Cov[E.To]) { bEdge = true; break; } }
			if (!bEdge) continue;
			Dist[a] = 0.0; Src[a] = a;
			Heap.HeapPush(FHeapNode{ 0.0, a }, HeapBefore);
		}
		// a candidate is the shortest way through the uncovered points between two contacts that lie next to each other (two paths of the search meet): the contacts on one road need none
		struct FCand { int32 Sa = 0, Sb = 0; double L = 0.0; int32 Na = 0, Nb = 0; };
		TMap<uint64, FCand> Cands;
		auto Offer = [&](int32 Sa, int32 Sb, double L, int32 Na, int32 Nb)
		{
			if (Sa == Sb || FootRoad[Sa] == FootRoad[Sb]) return;
			const int32 Lo = FMath::Min(Sa, Sb), Hi = FMath::Max(Sa, Sb);
			const uint64 Key = (static_cast<uint64>(Lo) << 32) | static_cast<uint64>(static_cast<uint32>(Hi));
			const FCand* C = Cands.Find(Key);
			if (!C || L < C->L - 1e-9 || (FMath::Abs(L - C->L) <= 1e-9 && Na < C->Na)) Cands.Add(Key, FCand{ Lo, Hi, L, Na, Nb });
		};
		while (Heap.Num() > 0)
		{
			FHeapNode Top;
			Heap.HeapPop(Top, HeapBefore, EAllowShrinking::No);
			const int32 a = Top.N;
			if (Top.D > Dist[a]) continue;
			for (const FSkelEdge& E : G.Adj[a])
			{
				const int32 b = E.To;
				if (Cov[b])
				{
					if (!Cov[a]) Offer(Src[a], b, Top.D + E.Cost, a, b);
					continue;
				}
				const double Nd = Top.D + E.Cost;
				if (Nd < Dist[b]) { Dist[b] = Nd; Par[b] = a; Src[b] = Src[a]; Heap.HeapPush(FHeapNode{ Nd, b }, HeapBefore); }
				else if (Src[b] >= 0 && Src[b] != Src[a]) Offer(Src[a], Src[b], Top.D + E.Cost + Dist[b], a, b);
			}
		}
		TArray<FCand> Sorted;
		for (const TPair<uint64, FCand>& KV : Cands) Sorted.Add(KV.Value);
		Sorted.Sort([](const FCand& X, const FCand& Y) { return X.L < Y.L || (X.L == Y.L && (X.Sa < Y.Sa || (X.Sa == Y.Sa && (X.Sb < Y.Sb || (X.Sb == Y.Sb && X.Na < Y.Na))))); });
		Stats.Candidates = Sorted.Num();
		TArray<int32> Uf;
		Uf.SetNumUninitialized(Net.Roads.Num());
		for (int32 r = 0; r < Net.Roads.Num(); ++r) Uf[r] = r;
		const bool bDebug = !FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_RESTORE_DIR")).IsEmpty();
		// where the contact lies on its road: the distance from the road's start
		auto ArcOf = [&](int32 Node) -> double
		{
			const int32 Ri = FootRoad[Node];
			return FootSide[Node] == 0 ? 0.0 : FootSide[Node] == 1 ? Driving.Length(Ri) : ArcOnRoad(Net.Roads[Ri], Foot[Node]);
		};
		// two passes over the candidates, the shortest first: the first takes only stretches that can be driven (MaxGrade between the heights of their two contacts); the second takes the ones it left out as too steep, by the
		// least steep road the contacts allow (up to LinkGrade), when they join two components that are still apart or close a drive round of more than SteepDetourM: the only way, after every drivable way has been tried
		TArray<int32> LeftOut;
		auto Order = [&](int32 Pass) -> TArray<int32>
		{
			TArray<int32> Out;
			if (Pass == 0) { for (int32 Ci = 0; Ci < Sorted.Num(); ++Ci) Out.Add(Ci); return Out; }
			Out = LeftOut;                                                                                  // the second pass: the least steep first, so that of several ways between two components the gentlest is taken, not the shortest
			auto Steepness = [&](int32 Ci) { return FMath::Abs(Foot[Sorted[Ci].Sa].Z - Foot[Sorted[Ci].Sb].Z) / FMath::Max(Sorted[Ci].L, 1.0); };
			Out.Sort([&](int32 X, int32 Y) { const double Gx = Steepness(X), Gy = Steepness(Y); return Gx < Gy || (Gx == Gy && X < Y); });
			return Out;
		};
		for (int32 Pass = 0; Pass < 2; ++Pass) for (const int32 Ci : Order(Pass))
		{
			const FCand& C = Sorted[Ci];
			if (UfFind(Uf, Lab[C.Sa]) == UfFind(Uf, Lab[C.Sb]) && !Opt.bDetours) { if (bDebug) UE_LOG(LogHtsWorldGen, Log, TEXT("restore debug: candidate %d - %d, %.0f m, near (%.0f, %.0f): already joined"), C.Sa, C.Sb, C.L, G.Pts[C.Na].P.X, G.Pts[C.Na].P.Y); continue; }
			// the path: contact of the one side, the uncovered points, contact of the other
			TArray<int32> Path;
			for (int32 n = C.Na; n != -1; n = Par[n]) Path.Add(n);
			Algo::Reverse(Path);
			if (Cov[C.Nb]) Path.Add(C.Nb);
			else { for (int32 n = C.Nb; n != -1; n = Par[n]) Path.Add(n); }
			// cut it into the runs that are still uncovered (an earlier stretch may have taken a part of it); a run is made when it joins two components, or, inside one component, when the drive round it is long
			int32 Runs = 0;
			double Metres = 0.0;
			int32 Start = -1;
			auto Sub = [&](int32 I0, int32 I1)        // Path[I0] and Path[I1] are covered, everything in between is not
			{
				if (I1 - I0 < 2) return;
				const int32 Ca = Lab[Path[I0]], Cb = Lab[Path[I1]];
				if (Ca < 0 || Cb < 0) return;
				double L = 0.0;
				for (int32 k = I0; k < I1; ++k) L += FVector2d::Distance(HtsXy(G.Pts[Path[k]].P), HtsXy(G.Pts[Path[k + 1]].P));
				if (L < Opt.MinStretchM) return;                                                    // (a gap of a few metres is a road too: the snapping does not always join ends that lie at other heights, so it is not counted as joined)
				const bool bJoined = UfFind(Uf, Ca) == UfFind(Uf, Cb);
				if (bJoined)
				{
					const int32 Ra = FootRoad[Path[I0]], Rb = FootRoad[Path[I1]];
					if (!Opt.bDetours || Ra < 0 || Rb < 0) return;                                  // (a contact on a stretch of this call: the next call sees it as a road)
					const double Limit = Pass == 1 ? FMath::Max(Opt.DetourFactor * L + Opt.DetourM, Opt.SteepDetourM) : Opt.DetourFactor * L + Opt.DetourM;
					if (Driving.Drive(Ra, ArcOf(Path[I0]), Rb, ArcOf(Path[I1]), Limit) <= Limit) return;
				}
				TArray<int32> Mid;
				for (int32 k = I0 + 1; k < I1; ++k) Mid.Add(Path[k]);
				const double S = Apply(Mid, Foot[Path[I0]], G.Pts[Path[I0]].P.Z, FootRoad[Path[I0]], FootSide[Path[I0]], Foot[Path[I1]], G.Pts[Path[I1]].P.Z, FootRoad[Path[I1]], FootSide[Path[I1]], bJoined ? TEXT("detour") : TEXT("link"), Pass == 1);
				if (S < 0.0) { if (Pass == 0) LeftOut.AddUnique(Ci); return; }                                // (too steep to drive: not made yet; the second pass takes it when nothing drivable did)
				if (bJoined) { ++Stats.Detours; Stats.DetourM += S; }
				else { Uf[UfFind(Uf, Ca)] = UfFind(Uf, Cb); ++Stats.Links; Stats.LinkM += S; }
				for (int32 k : Mid) Lab[k] = Ca;
				++Runs; Metres += S;
			};
			for (int32 k = 0; k < Path.Num(); ++k)
			{
				if (!Cov[Path[k]]) continue;
				if (Start >= 0) Sub(Start, k);
				Start = k;
			}
			if (Pass == 1 && Runs == 0) ++Stats.TooSteep;                                                   // (left out as too steep in the first pass, and the second pass did not need it)
			if (bDebug) UE_LOG(LogHtsWorldGen, Log, TEXT("restore debug: candidate %d - %d, %.0f m, from (%.0f, %.0f) to (%.0f, %.0f): %d runs, %.0f m"), C.Sa, C.Sb, C.L, G.Pts[Path[0]].P.X, G.Pts[Path[0]].P.Y, G.Pts[Path.Last()].P.X, G.Pts[Path.Last()].P.Y, Runs, Metres);
		}
	}

	// ---- 2. the numbered road ends that are still open: walk along the skeleton, away from the road, to the first numbered road met again
	if (Opt.bEnds)
	{
		TMap<int64, int32> ArmJ;
		for (int32 ji = 0; ji < Net.Junctions.Num(); ++ji) { if (Net.Junctions[ji].Arms.Num() < 2) continue; for (const FHtsJunctionArm& A : Net.Junctions[ji].Arms) ArmJ.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji); }
		struct FEnd { int32 Road = 0, Side = 0; FVector3d P = FVector3d::ZeroVector; };
		TArray<FEnd> Ends;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (R.Cls > 2 || R.Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				if (ArmJ.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;                          // a junction is there: the end is joined (a numbered road that ends at a junction of lanes only is a matter of the data, not an end in the open)
				FEnd E;
				E.Road = r; E.Side = k; E.P = k == 0 ? R.Pts[0] : R.Pts.Last();
				Ends.Add(E);
			}
		}
		Ends.Sort([&](const FEnd& A, const FEnd& B) { const int32 Ua = Net.Roads[A.Road].Uid, Ub = Net.Roads[B.Road].Uid; return Ua < Ub || (Ua == Ub && A.Side < B.Side); });
		Stats.Ends = Ends.Num();
		const bool bDebugEnds = !FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_RESTORE_DIR")).IsEmpty();
		auto Note = [&](const FEnd& E, const TCHAR* What, double Metres)
		{
			if (bDebugEnds) UE_LOG(LogHtsWorldGen, Log, TEXT("restore debug: end of road %d side %d (%s) at (%.0f, %.0f): %s %.0f m"), Net.Roads[E.Road].Uid, E.Side, *Net.Roads[E.Road].Ref, E.P.X, E.P.Y, What, Metres);
		};
		for (const FEnd& E : Ends)
		{
			if (E.P.X < Opt.EdgeLo + Opt.EdgeM || E.P.X > Opt.EdgeHi - Opt.EdgeM || E.P.Y < Opt.EdgeLo + Opt.EdgeM || E.P.Y > Opt.EdgeHi - Opt.EdgeM) { ++Stats.EndsBorder; Note(E, TEXT("border"), 0.0); continue; }
			bool bReached = false;
			for (const FVector2d& U : Used) { if (FVector2d::Distance(U, HtsXy(E.P)) <= 14.0) { bReached = true; break; } }
			if (bReached) { ++Stats.EndsReached; Note(E, TEXT("reached by a stretch already"), 0.0); continue; }
			// the skeleton point nearest to the end
			int32 S0 = -1;
			double Best = 12.0;
			const int32 Cx = FMath::FloorToInt(E.P.X / 16.0), Cy = FMath::FloorToInt(E.P.Y / 16.0);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = G.Grid.Find(FIntPoint(Cx + dx, Cy + dy));
				if (!L) continue;
				for (int32 i : *L) { const double D = FVector2d::Distance(HtsXy(G.Pts[i].P), HtsXy(E.P)); if (D < Best) { Best = D; S0 = i; } }
			}
			if (S0 < 0) { ++Stats.EndsNoWay; Note(E, TEXT("no skeleton at the end"), 0.0); continue; }
			const int32 MyComp = RoadComp[E.Road];
			TMap<int32, double> Dist;
			TMap<int32, int32> Par;
			TMap<int32, uint8> Gap;                                                // the walk has been through uncovered points
			TArray<FHeapNode> Heap;
			Dist.Add(S0, 0.0); Par.Add(S0, -1); Gap.Add(S0, Cov[S0] ? 0 : 1);
			Heap.HeapPush(FHeapNode{ 0.0, S0 }, HeapBefore);
			int32 Found = -1;
			while (Heap.Num() > 0)
			{
				FHeapNode Top;
				Heap.HeapPop(Top, HeapBefore, EAllowShrinking::No);
				const int32 a = Top.N;
				if (Top.D > Dist[a]) continue;
				if (Top.D > Opt.LoopMaxM + 60.0) break;
				if (Top.D >= Opt.DeadM && Cov[a])
				{
					if (Gap[a]) { Found = a; break; }
					continue;                                                      // covered and no gap walked through yet: the road behind the end, not a continuation
				}
				for (const FSkelEdge& Ed : G.Adj[a])
				{
					const double Nd = Top.D + Ed.Cost;
					const double* Old = Dist.Find(Ed.To);
					if (!Old || Nd < *Old) { Dist.Add(Ed.To, Nd); Par.Add(Ed.To, a); Gap.Add(Ed.To, (Gap[a] || !Cov[Ed.To]) ? 1 : 0); Heap.HeapPush(FHeapNode{ Nd, Ed.To }, HeapBefore); }
				}
			}
			if (Found < 0) { ++Stats.EndsNone; Note(E, TEXT("no continuation"), 0.0); continue; }
			TArray<int32> Path;
			for (int32 n = Found; n != -1; n = Par[n]) Path.Add(n);
			Algo::Reverse(Path);
			int32 First = -1, Last = -1;
			for (int32 k = 0; k < Path.Num(); ++k) { if (!Cov[Path[k]]) { if (First < 0) First = k; Last = k; } }
			if (First < 0) { ++Stats.EndsTouching; Note(E, TEXT("touching"), 0.0); continue; }
			double L = FVector2d::Distance(HtsXy(Foot[Found]), HtsXy(G.Pts[Path[Last]].P));
			for (int32 k = First; k < Last; ++k) L += FVector2d::Distance(HtsXy(G.Pts[Path[k]].P), HtsXy(G.Pts[Path[k + 1]].P));
			if (L > Opt.LoopMaxM) { ++Stats.EndsTooLong; Note(E, TEXT("too long"), L); continue; }
			TArray<int32> Mid;
			for (int32 k = First; k <= Last; ++k) Mid.Add(Path[k]);
			const double S = Apply(Mid, E.P, G.Pts[S0].P.Z, -1, -1, Foot[Found], G.Pts[Found].P.Z, FootRoad[Found], FootSide[Found], TEXT("end"), false);
			if (S < 0.0) { ++Stats.TooSteep; Note(E, TEXT("too steep to drive"), L); continue; }
			for (int32 k : Mid) Lab[k] = MyComp;
			++Stats.EndStretches;
			Stats.EndM += S;
			Note(E, TEXT("took a stretch of"), S);
		}
	}

	// a new end that lies in the middle of a road cuts the road there: the free-end snapping that follows takes no end that touches another new end, and a contact that two stretches share (the two carriageways of a
	// dual road) was left alone and became an island of its own; with the cut the topology repair finds the ends of both halves and of the new roads at one point and makes the node
	TMap<int32, int32> TailOf;                                                   // road index -> the part that holds its old last end
	{
		TMap<int32, TArray<double>> Cuts;
		for (const FSplitJob& J : SplitJobs)
		{
			const FHtsRoad& R = Net.Roads[J.Road];
			if (R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) continue;                          // (a deck cannot be cut)
			Cuts.FindOrAdd(J.Road).Add(ArcOnRoad(R, J.At));
		}
		for (TPair<int32, TArray<double>>& KV : Cuts)
		{
			TArray<double>& At = KV.Value;
			At.Sort([](double A, double B) { return A > B; });
			double Done = 1.0e18;
			for (double S : At)
			{
				if (Done - S < 1.5) continue;                                                          // (the ends of two stretches 1.5 m apart share one cut: the topology repair joins them)
				Done = S;
				SplitRoad(Net, KV.Key, S, NextUid);
				if (!TailOf.Contains(KV.Key)) TailOf.Add(KV.Key, Net.Roads.Num() - 1);
			}
		}
	}
	for (FArmJob& Jb : ArmJobs) { if (Jb.NetSide == 1) { if (const int32* Tail = TailOf.Find(Jb.NetRoad)) Jb.NetRoad = *Tail; } }

	// the new ends that lie on an end of a road that is an arm of a junction join that junction (the topology repair joins road ends that coincide and are free, and refuses a node that would grow wider than 14 m)
	{
		TMap<int64, int32> ArmOf;
		for (int32 ji = 0; ji < Net.Junctions.Num(); ++ji) for (const FHtsJunctionArm& A : Net.Junctions[ji].Arms) ArmOf.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);
		for (const FArmJob& Jb : ArmJobs)
		{
			const int32* Ji = ArmOf.Find(static_cast<int64>(Net.Roads[Jb.NetRoad].Uid) * 2 + Jb.NetSide);
			if (!Ji) continue;
			FHtsJunction& J = Net.Junctions[*Ji];
			const FHtsRoad* New = nullptr;
			for (const FHtsRoad& R : Fresh) { if (R.Uid == Jb.NewUid) { New = &R; break; } }
			if (!New) continue;
			const bool bEnds = J.Ends.Num() == J.Arms.Num();
			J.Arms.Add({ Jb.NewUid, Jb.NewSide });
			if (bEnds) { FHtsJunctionEnd E; const FVector3d& P = Jb.NewSide == 0 ? New->Pts[0] : New->Pts.Last(); E.X = P.X; E.Y = P.Y; E.Width = New->Width; E.Cls = New->Cls; J.Ends.Add(E); }
			J.Cls = FMath::Min(J.Cls, New->Cls);
			J.W = FMath::Max(J.W, New->Width);
			ArmOf.Add(static_cast<int64>(Jb.NewUid) * 2 + Jb.NewSide, *Ji);
		}
	}
	for (FHtsRoad& R : Fresh) Net.Roads.Add(MoveTemp(R));
	Net.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: restore main roads: %s"), *Stats.ToString());
}
