#include "HtsNetworkOps.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

namespace
{
	double Cross2(const FVector2d& A, const FVector2d& B) { return A.X * B.Y - A.Y * B.X; }

	double Len2D(const TArray<FVector3d>& P)
	{
		double L = 0.0;
		for (int32 i = 0; i + 1 < P.Num(); ++i) L += FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i + 1]));
		return L;
	}

	TArray<FVector3d> Oriented(const FHtsRoad& R, bool bReverse)
	{
		TArray<FVector3d> P = R.Pts;
		if (bReverse) Algo::Reverse(P);
		return P;
	}

	/** Point at arclength D along P (clamped to the ends). */
	FVector3d PointAtDist(const TArray<FVector3d>& P, double D)
	{
		const int32 N = P.Num();
		if (N == 1) return P[0];
		double Acc = 0.0;
		int32 I = 0;
		for (; I + 1 < N; ++I)
		{
			const double L = FVector2d::Distance(HtsXy(P[I]), HtsXy(P[I + 1]));
			if (Acc + L >= D) break;
			Acc += L;
		}
		if (I + 1 >= N) return P.Last();
		const double L = FMath::Max(FVector2d::Distance(HtsXy(P[I]), HtsXy(P[I + 1])), 1e-9);
		const double T = FMath::Clamp((D - Acc) / L, 0.0, 1.0);
		return P[I] + (P[I + 1] - P[I]) * T;
	}

	/** Unit direction of the course over [From, To] (arclength). */
	FVector2d DirOver(const TArray<FVector3d>& P, double From, double To)
	{
		const FVector2d V = HtsXy(PointAtDist(P, To)) - HtsXy(PointAtDist(P, From));
		const double L = V.Size();
		return L > 1e-9 ? V / L : FVector2d(1.0, 0.0);
	}

	double HalfWidthOf(const FHtsRoad& R) { return 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	/**
	 * A ends at the node, B starts at it. Re-draws the last metres of A and the first metres of B as one smooth curve (cubic Hermite with the road directions at both ends).
	 * Returns false when the curve would turn the wrong way or tighter than the road is wide (such a node stays a junction pad).
	 */
	bool MakeBridge(const TArray<FVector3d>& A, double TailLen, const TArray<FVector3d>& B, double HeadLen, double Half, const FHtsMergeOptions& Opt, TArray<FVector3d>* Out)
	{
		if (A.Num() < 2 || B.Num() < 2) return false;
		const double LA = Len2D(A), LB = Len2D(B);
		const double Margin = FMath::Clamp(1.4 * Half + 2.0, Opt.MinMargin, Opt.MaxMargin);
		const double Ma = FMath::Min(Margin, FMath::Min(0.45 * TailLen, LA)), Mb = FMath::Min(Margin, FMath::Min(0.45 * HeadLen, LB));
		const double Sa = LA - Ma, Sb = Mb;
		const FVector3d T1 = PointAtDist(A, Sa), T2 = PointAtDist(B, Sb);
		const FVector2d D1 = DirOver(A, FMath::Max(0.0, Sa - 2.5), FMath::Min(LA, Sa + 2.5));
		const FVector2d D2 = DirOver(B, FMath::Max(0.0, Sb - 2.5), FMath::Min(LB, Sb + 2.5));
		const FVector2d C = HtsXy(T2) - HtsXy(T1);
		const double Lc = C.Size();
		if (Lc > 70.0) return false;
		TArray<FVector3d> Curve;
		Curve.Add(T1);
		if (Lc > 0.4)
		{
			const FVector2d Cn = C / Lc;
			if (FVector2d::DotProduct(D1, Cn) < 0.25 || FVector2d::DotProduct(D2, Cn) < 0.25) return false;
			const int32 N = FMath::Max(3, FMath::CeilToInt(Lc * 1.2 / 3.0));
			const double S = Opt.TangentScale * Lc;
			for (int32 k = 1; k < N; ++k)
			{
				const double t = static_cast<double>(k) / N, t2 = t * t, t3 = t2 * t;
				const double H00 = 2.0 * t3 - 3.0 * t2 + 1.0, H10 = t3 - 2.0 * t2 + t, H01 = -2.0 * t3 + 3.0 * t2, H11 = t3 - t2;
				const FVector2d P = H00 * HtsXy(T1) + (H10 * S) * D1 + H01 * HtsXy(T2) + (H11 * S) * D2;
				Curve.Add(FVector3d(P.X, P.Y, T1.Z + (T2.Z - T1.Z) * t));
			}
			Curve.Add(T2);
			for (int32 i = 1; i + 1 < Curve.Num(); ++i)
			{
				const FVector2d a = HtsXy(Curve[i - 1]), b = HtsXy(Curve[i]), c = HtsXy(Curve[i + 1]);
				const double Den = (b - a).Size() * (c - b).Size() * (c - a).Size();
				const double K = Den > 1e-9 ? 2.0 * FMath::Abs(Cross2(b - a, c - b)) / Den : 0.0;
				if (K > 1e-4 && 1.0 / K < Half) return false;
			}
		}
		if (Out)
		{
			Out->Reset();
			double Acc = 0.0;
			for (int32 i = 0; i < A.Num(); ++i)
			{
				if (i) Acc += FVector2d::Distance(HtsXy(A[i]), HtsXy(A[i - 1]));
				if (Acc < Sa - 0.3) Out->Add(A[i]); else break;
			}
			Out->Append(Curve);
			Acc = 0.0;
			for (int32 i = 0; i < B.Num(); ++i)
			{
				if (i) Acc += FVector2d::Distance(HtsXy(B[i]), HtsXy(B[i - 1]));
				if (Acc > Sb + 0.3) Out->Add(B[i]);
			}
		}
		return true;
	}

	/**
	 * A sharp corner (the two roads leave the node less than 90 degrees apart: a hairpin) as a rounded turn: both roads are cut back by the tangent length of a circle of radius R, and
	 * a cubic Hermite with the circle-fitting handle length joins the two cut points (their real tangents are kept, so the roads may bend near the node). Returns false when the legs are
	 * too short for a turn that keeps the full road width on its inside.
	 */
	bool MakeFillet(const TArray<FVector3d>& A, double TailLen, const TArray<FVector3d>& B, double HeadLen, double Half, const FHtsMergeOptions& Opt, TArray<FVector3d>* Out)
	{
		if (A.Num() < 2 || B.Num() < 2) return false;
		const double LA = Len2D(A), LB = Len2D(B);
		const FVector2d UA = -DirOver(A, FMath::Max(0.0, LA - 8.0), LA);
		const FVector2d UB = DirOver(B, 0.0, FMath::Min(LB, 8.0));
		const double Theta = FMath::Acos(FMath::Clamp(FVector2d::DotProduct(UA, UB), -1.0, 1.0));       // angle between the legs at the node
		const double Phi = PI - Theta;                                                                  // how far the road turns
		if (Theta < FMath::DegreesToRadians(8.0) || Phi < FMath::DegreesToRadians(20.0)) return false;
		const double RTarget = FMath::Max(Opt.FilletRadiusPerHalf * Half, Opt.FilletMinM);
		const double RMin = FMath::Max(Opt.FilletMinPerHalf * Half, 1.0);
		const double TanHalf = FMath::Tan(0.5 * Phi);
		const double TMax = 0.45 * FMath::Min(FMath::Min(TailLen, LA), FMath::Min(HeadLen, LB));
		const double R = FMath::Min(RTarget, TMax / FMath::Max(TanHalf, 1e-6));
		if (R < RMin) return false;
		const double T = R * TanHalf;
		const double Sa = LA - T, Sb = T;
		const FVector3d PA = PointAtDist(A, Sa), PB = PointAtDist(B, Sb);
		const FVector2d TA = DirOver(A, FMath::Max(0.0, Sa - 2.5), FMath::Min(LA, Sa + 2.5));
		const FVector2d TB = DirOver(B, FMath::Max(0.0, Sb - 2.5), FMath::Min(LB, Sb + 2.5));
		const double PhiReal = FMath::Acos(FMath::Clamp(FVector2d::DotProduct(TA, TB), -1.0, 1.0));
		const FVector2d C = HtsXy(PB) - HtsXy(PA);
		const double Lc = C.Size();
		if (PhiReal < FMath::DegreesToRadians(15.0) || PhiReal > FMath::DegreesToRadians(179.0) || Lc < 1.0) return false;
		const double RFit = Lc / (2.0 * FMath::Sin(0.5 * PhiReal));
		const double Scale = 4.0 * FMath::Tan(0.25 * PhiReal) * RFit;                                   // Hermite handle of a circular arc
		const int32 N = FMath::Max(6, FMath::CeilToInt(RFit * PhiReal / 2.0));
		TArray<FVector3d> Curve;
		Curve.Add(PA);
		for (int32 k = 1; k < N; ++k)
		{
			const double t = static_cast<double>(k) / N, t2 = t * t, t3 = t2 * t;
			const double H00 = 2.0 * t3 - 3.0 * t2 + 1.0, H10 = t3 - 2.0 * t2 + t, H01 = -2.0 * t3 + 3.0 * t2, H11 = t3 - t2;
			const FVector2d Q = H00 * HtsXy(PA) + (H10 * Scale) * TA + H01 * HtsXy(PB) + (H11 * Scale) * TB;
			Curve.Add(FVector3d(Q.X, Q.Y, PA.Z + (PB.Z - PA.Z) * t));
		}
		Curve.Add(PB);
		double MinRadius = 1e9;
		for (int32 i = 1; i + 1 < Curve.Num(); ++i)
		{
			const FVector2d a = HtsXy(Curve[i - 1]), b = HtsXy(Curve[i]), c = HtsXy(Curve[i + 1]);
			const double Den = (b - a).Size() * (c - b).Size() * (c - a).Size();
			const double K = Den > 1e-9 ? 2.0 * FMath::Abs(Cross2(b - a, c - b)) / Den : 0.0;
			if (K > 1e-4) MinRadius = FMath::Min(MinRadius, 1.0 / K);
		}
		if (MinRadius < 0.8 * RMin) return false;
		if (Out)
		{
			Out->Reset();
			double Acc = 0.0;
			for (int32 i = 0; i < A.Num(); ++i)
			{
				if (i) Acc += FVector2d::Distance(HtsXy(A[i]), HtsXy(A[i - 1]));
				if (Acc < Sa - 0.3) Out->Add(A[i]); else break;
			}
			Out->Append(Curve);
			Acc = 0.0;
			for (int32 i = 0; i < B.Num(); ++i)
			{
				if (i) Acc += FVector2d::Distance(HtsXy(B[i]), HtsXy(B[i - 1]));
				if (Acc > Sb + 0.3) Out->Add(B[i]);
			}
		}
		return true;
	}

	/** Turn angle of a join in degrees between the two roads' directions away from the node (180 = straight, 0 = a U turn). */
	double InteriorDeg(const TArray<FVector3d>& A, const TArray<FVector3d>& B)
	{
		const double LA = Len2D(A), LB = Len2D(B);
		const FVector2d UA = -DirOver(A, FMath::Max(0.0, LA - 8.0), LA);
		const FVector2d UB = DirOver(B, 0.0, FMath::Min(LB, 8.0));
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(UA, UB), -1.0, 1.0)));
	}

	/** The join of two roads that meet end to end: a gentle bridge, or a rounded turn when the corner is sharp. */
	bool MakeJoin(const TArray<FVector3d>& A, double TailLen, const TArray<FVector3d>& B, double HeadLen, double Half, const FHtsMergeOptions& Opt, TArray<FVector3d>* Out)
	{
		if (InteriorDeg(A, B) < Opt.MinInteriorDeg) return Opt.bFillets && MakeFillet(A, TailLen, B, HeadLen, Half, Opt, Out);
		return MakeBridge(A, TailLen, B, HeadLen, Half, Opt, Out);
	}

	struct FEndLink
	{
		int32 Road = -1;           // road index at the other side of the node
		int32 Side = 0;            // its end that is at the node
		int32 Junction = -1;
	};

	int32 FindRoot(TArray<int32>& Parent, int32 X)
	{
		while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; }
		return X;
	}
}

void HtsNetworkOps::CollapseShortConnectors(const FHtsRoadNetwork& In, const FHtsCollapseOptions& Opt, FHtsRoadNetwork& Out, FHtsCollapseStats& Stats)
{
	Stats = FHtsCollapseStats();
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NJ = In.Junctions.Num();
	TMap<int64, int32> ArmJ;
	for (int32 ji = 0; ji < NJ; ++ji) for (const FHtsJunctionArm& A : In.Junctions[ji].Arms) ArmJ.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);
	TArray<int32> Parent;
	Parent.SetNum(NJ);
	for (int32 i = 0; i < NJ; ++i) Parent[i] = i;
	TSet<int32> Dropped;
	for (const FHtsRoad& R : In.Roads)
	{
		if (R.Pts.Num() < 2 || R.Length() > Opt.MaxRoadM) continue;
		const int32* Ja = ArmJ.Find(static_cast<int64>(R.Uid) * 2);
		const int32* Jb = ArmJ.Find(static_cast<int64>(R.Uid) * 2 + 1);
		if (!Ja || !Jb || *Ja == *Jb) continue;
		const FHtsJunction &A = In.Junctions[*Ja], &B = In.Junctions[*Jb];
		if (FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)) > Opt.MaxNodeM) continue;
		Parent[FindRoot(Parent, *Ja)] = FindRoot(Parent, *Jb);
		Dropped.Add(R.Uid);
	}
	TMap<int32, TArray<int32>> Groups;
	for (int32 ji = 0; ji < NJ; ++ji) Groups.FindOrAdd(FindRoot(Parent, ji)).Add(ji);
	for (const FHtsRoad& R : In.Roads) if (!Dropped.Contains(R.Uid)) Out.Roads.Add(R);
	Out.Reindex();
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		const int32 Root = FindRoot(Parent, ji);
		const TArray<int32>& G = Groups[Root];
		if (G.Num() == 1) { Out.Junctions.Add(In.Junctions[ji]); continue; }
		if (G[0] != ji) continue;                                // the group is emitted once, at its first member
		FHtsJunction M;
		double Sx = 0.0, Sy = 0.0, Sz = 0.0, Rmax = 0.0;
		M.Cls = 99;
		bool bEnds = true;
		for (int32 g : G)
		{
			const FHtsJunction& J = In.Junctions[g];
			Sx += J.X; Sy += J.Y; Sz += J.Z;
			Rmax = FMath::Max(Rmax, J.R);
			M.CoreR = FMath::Max(M.CoreR, J.CoreR);
			M.W = FMath::Max(M.W, J.W);
			M.Cls = FMath::Min(M.Cls, J.Cls);
			if (J.Ends.Num() != J.Arms.Num()) bEnds = false;
			for (int32 k = 0; k < J.Arms.Num(); ++k)
			{
				if (Dropped.Contains(J.Arms[k].Uid)) continue;
				M.Arms.Add(J.Arms[k]);
				if (bEnds) M.Ends.Add(J.Ends[k]);
			}
			if (g != ji) ++Stats.Junctions;
		}
		M.X = Sx / G.Num(); M.Y = Sy / G.Num(); M.Z = Sz / G.Num();
		double Spread = 0.0;
		for (int32 g : G) Spread = FMath::Max(Spread, FVector2d::Distance(FVector2d(In.Junctions[g].X, In.Junctions[g].Y), FVector2d(M.X, M.Y)));
		M.R = Rmax + 0.6 * Spread;
		if (!bEnds) M.Ends.Reset();
		Out.Junctions.Add(MoveTemp(M));
	}
	Stats.Roads = Dropped.Num();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: collapse: %s"), *Stats.ToString());
}

void HtsNetworkOps::MergeThroughNodes(const FHtsRoadNetwork& In, const FHtsMergeOptions& Opt, FHtsRoadNetwork& Out, FHtsMergeStats& Stats)
{
	Stats = FHtsMergeStats();
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NR = In.Roads.Num(), NJ = In.Junctions.Num();
	TArray<FEndLink> Link;
	Link.Init(FEndLink(), NR * 2);
	TArray<uint8> JConsumed;
	JConsumed.Init(0, NJ);

	// ---- which two-arm nodes can become a through road
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		const FHtsJunction& J = In.Junctions[ji];
		if (J.Arms.Num() != 2) continue;
		++Stats.TwoArm;
		const int32 I0 = In.FindRoad(J.Arms[0].Uid), I1 = In.FindRoad(J.Arms[1].Uid);
		if (I0 == INDEX_NONE || I1 == INDEX_NONE || I0 == I1) { ++Stats.Other; continue; }
		const FHtsRoad &R0 = In.Roads[I0], &R1 = In.Roads[I1];
		const int32 S0 = J.Arms[0].Side, S1 = J.Arms[1].Side;
		if (R0.Pts.Num() < 2 || R1.Pts.Num() < 2) { ++Stats.Other; continue; }
		if (R0.Cls != R1.Cls) { ++Stats.OtherClass; continue; }
		if (R0.bBridge || R1.bBridge || R0.bTunnel || R1.bTunnel || !R0.Structure.IsEmpty() || !R1.Structure.IsEmpty()) { ++Stats.Structure; continue; }
		if (R0.bDual != R1.bDual || R0.bRoundabout || R1.bRoundabout || FMath::Abs(R0.Width - R1.Width) > Opt.MaxWidthDiff) { ++Stats.Other; continue; }
		if (Link[I0 * 2 + S0].Road >= 0 || Link[I1 * 2 + S1].Road >= 0) { ++Stats.Other; continue; }
		const TArray<FVector3d> A = Oriented(R0, S0 == 0);            // ends at the node
		const TArray<FVector3d> B = Oriented(R1, S1 == 1);            // starts at the node
		const double LA = Len2D(A), LB = Len2D(B);
		if (FVector2d::Distance(HtsXy(A.Last()), HtsXy(B[0])) > Opt.MaxGapM || FMath::Abs(A.Last().Z - B[0].Z) > Opt.MaxDz) { ++Stats.TooFar; continue; }
		const FVector2d UA = -DirOver(A, FMath::Max(0.0, LA - 8.0), LA);       // away from the node along A
		const FVector2d UB = DirOver(B, 0.0, FMath::Min(LB, 8.0));              // away from the node along B
		const double Interior = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(UA, UB), -1.0, 1.0)));
		const bool bSharp = Interior < Opt.MinInteriorDeg;
		if (bSharp && !Opt.bFillets) { ++Stats.TooSharp; continue; }
		if (!bSharp)
		{
			const FVector2d C = HtsXy(B[0]) - HtsXy(A.Last());
			const double Lc = C.Size();
			if (Lc > 0.5 && (FVector2d::DotProduct(-UA, C / Lc) < 0.2 || FVector2d::DotProduct(UB, C / Lc) < 0.2)) { ++Stats.Facing; continue; }
		}
		if (!MakeJoin(A, R0.Length(), B, R1.Length(), FMath::Max(HalfWidthOf(R0), HalfWidthOf(R1)), Opt, nullptr)) { if (bSharp) ++Stats.TooSharp; else ++Stats.Curve; continue; }
		if (bSharp) ++Stats.Fillets;
		Link[I0 * 2 + S0] = { I1, S1, ji };
		Link[I1 * 2 + S1] = { I0, S0, ji };
	}

	// ---- chains of linked roads (walk from an unlinked end; whatever is left is a ring)
	struct FChain { TArray<TPair<int32, int32>> Members; };          // (road index, end where the chain enters it)
	TArray<FChain> Chains;
	TArray<uint8> Used;
	Used.Init(0, NR);
	auto Walk = [&](int32 Start, int32 SIn)
	{
		FChain C;
		int32 R = Start, Enter = SIn;
		while (true)
		{
			Used[R] = 1;
			C.Members.Add(TPair<int32, int32>(R, Enter));
			const FEndLink& L = Link[R * 2 + (1 - Enter)];
			if (L.Road < 0 || Used[L.Road]) break;
			JConsumed[L.Junction] = 1;
			R = L.Road;
			Enter = L.Side;
		}
		if (C.Members.Num() >= 2) Chains.Add(MoveTemp(C));
	};
	for (int32 r = 0; r < NR; ++r)
	{
		if (Used[r]) continue;
		const bool L0 = Link[r * 2].Road >= 0, L1 = Link[r * 2 + 1].Road >= 0;
		if (L0 == L1) continue;
		Walk(r, L0 ? 1 : 0);
	}
	for (int32 r = 0; r < NR; ++r)
	{
		if (Used[r] || Link[r * 2].Road < 0 || Link[r * 2 + 1].Road < 0) continue;
		Walk(r, 0);
	}

	// ---- build the merged roads, remember where the old road ends went
	TMap<int32, int32> HeadChain;
	TSet<int32> Absorbed;
	TMap<int64, TPair<int32, int32>> EndMap;
	TArray<FHtsRoad> Merged;
	Merged.SetNum(Chains.Num());
	for (int32 c = 0; c < Chains.Num(); ++c)
	{
		const FChain& Ch = Chains[c];
		const int32 Head = Ch.Members[0].Key;
		HeadChain.Add(Head, c);
		for (int32 k = 1; k < Ch.Members.Num(); ++k) Absorbed.Add(Ch.Members[k].Key);
		FHtsRoad M = In.Roads[Head];
		TArray<FVector3d> Pts = Oriented(In.Roads[Head], Ch.Members[0].Value == 1);
		double Tail = In.Roads[Head].Length();
		for (int32 k = 1; k < Ch.Members.Num(); ++k)
		{
			const FHtsRoad& R = In.Roads[Ch.Members[k].Key];
			const TArray<FVector3d> B = Oriented(R, Ch.Members[k].Value == 1);
			TArray<FVector3d> Joined;
			if (MakeJoin(Pts, Tail, B, R.Length(), FMath::Max(HalfWidthOf(M), HalfWidthOf(R)), Opt, &Joined)) Pts = MoveTemp(Joined);
			else { Pts.Append(B); }                            // cannot happen after the check above; keeps the road whole if it does
			Tail = R.Length();
			M.RealMetres += R.RealMetres;
		}
		M.Pts = MoveTemp(Pts);
		EndMap.Add(static_cast<int64>(In.Roads[Head].Uid) * 2 + Ch.Members[0].Value, TPair<int32, int32>(M.Uid, 0));
		const TPair<int32, int32>& Last = Ch.Members.Last();
		EndMap.Add(static_cast<int64>(In.Roads[Last.Key].Uid) * 2 + (1 - Last.Value), TPair<int32, int32>(M.Uid, 1));
		Merged[c] = MoveTemp(M);
		Stats.Merged += Ch.Members.Num() - 1;
	}
	Stats.Chains = Chains.Num();
	for (int32 r = 0; r < NR; ++r)
	{
		if (Absorbed.Contains(r)) continue;
		if (const int32* C = HeadChain.Find(r)) Out.Roads.Add(Merged[*C]);
		else Out.Roads.Add(In.Roads[r]);
	}
	Out.Reindex();
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		if (JConsumed[ji]) continue;
		FHtsJunction J = In.Junctions[ji];
		for (FHtsJunctionArm& A : J.Arms)
		{
			if (const TPair<int32, int32>* M = EndMap.Find(static_cast<int64>(A.Uid) * 2 + A.Side)) { A.Uid = M->Key; A.Side = M->Value; }
		}
		Out.Junctions.Add(MoveTemp(J));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: merge bends: %s"), *Stats.ToString());
}

void HtsNetworkOps::RepairTopology(const FHtsRoadNetwork& In, const FHtsTopologyOptions& Opt, FHtsRoadNetwork& Out, FHtsTopologyStats& Stats)
{
	Stats = FHtsTopologyStats();
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NR = In.Roads.Num();
	TArray<uint8> Valid;
	Valid.Init(0, NR);
	for (int32 r = 0; r < NR; ++r) { Valid[r] = In.Roads[r].Pts.Num() >= 2 ? 1 : 0; if (!Valid[r]) ++Stats.Invalid; }
	auto EndPos = [&](int32 E) -> FVector3d { const FHtsRoad& R = In.Roads[E >> 1]; return (E & 1) ? R.Pts.Last() : R.Pts[0]; };
	TArray<int32> Parent;
	Parent.SetNum(NR * 2);
	for (int32 i = 0; i < NR * 2; ++i) Parent[i] = i;

	// the arms of one junction record are one node
	for (const FHtsJunction& J : In.Junctions)
	{
		int32 First = -1;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = In.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || !Valid[Ri]) continue;
			const int32 E = Ri * 2 + (A.Side == 0 ? 0 : 1);
			if (First < 0) First = E; else { const int32 X = FindRoot(Parent, First), Y = FindRoot(Parent, E); if (X != Y) Parent[X] = Y; }
		}
	}
	TMap<int32, TArray<int32>> Members;                               // node root -> road ends
	for (int32 e = 0; e < NR * 2; ++e) if (Valid[e >> 1]) Members.FindOrAdd(FindRoot(Parent, e)).Add(e);
	auto Diameter = [&](const TArray<int32>& A, const TArray<int32>* B)
	{
		double D = 0.0;
		TArray<FVector2d> P;
		for (int32 E : A) P.Add(HtsXy(EndPos(E)));
		if (B) for (int32 E : *B) P.Add(HtsXy(EndPos(E)));
		for (int32 i = 0; i < P.Num(); ++i) for (int32 j = i + 1; j < P.Num(); ++j) D = FMath::Max(D, FVector2d::Distance(P[i], P[j]));
		return D;
	};
	auto Join = [&](int32 A, int32 B)                                  // A, B are roots
	{
		TArray<int32> Joined = Members[A];
		Joined.Append(Members[B]);
		Parent[A] = B;
		Members.Remove(A);
		Members[B] = MoveTemp(Joined);
	};
	// road ends that lie within SnapM of each other are one node (closest pairs first, and a node stays narrow)
	{
		const double G = 8.0;
		TMap<FIntPoint, TArray<int32>> Grid;
		for (int32 r = 0; r < NR; ++r)
		{
			if (!Valid[r]) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const int32 E = r * 2 + k;
				const FVector3d P = EndPos(E);
				Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add(E);
			}
		}
		struct FPair { double D; int32 E, F; };
		TArray<FPair> Pairs;
		for (const TPair<FIntPoint, TArray<int32>>& KV : Grid)
		{
			for (int32 E : KV.Value)
			{
				const FVector2d P = HtsXy(EndPos(E));
				for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
				{
					const TArray<int32>* Cell = Grid.Find(FIntPoint(KV.Key.X + dx, KV.Key.Y + dy));
					if (!Cell) continue;
					for (int32 F : *Cell)
					{
						if (F <= E || (F >> 1) == (E >> 1)) continue;
						const double D = FVector2d::Distance(P, HtsXy(EndPos(F)));
						if (D <= Opt.SnapM) Pairs.Add({ D, E, F });
					}
				}
			}
		}
		Pairs.Sort([](const FPair& A, const FPair& B) { return A.D < B.D || (A.D == B.D && (A.E < B.E || (A.E == B.E && A.F < B.F))); });
		for (const FPair& P : Pairs)
		{
			const int32 A = FindRoot(Parent, P.E), B = FindRoot(Parent, P.F);
			if (A == B || Diameter(Members[A], &Members[B]) > Opt.SnapDiameterM) continue;
			Join(A, B);
			++Stats.Snapped;
		}
	}
	// micro roads inside a tight node are contracted (shortest first; the node must stay narrow so that a chain of small pieces is not swallowed)
	TSet<int32> Dropped;
	{
		TArray<TPair<double, int32>> Micro;
		for (int32 r = 0; r < NR; ++r) { if (Valid[r]) { const double L = In.Roads[r].Length(); if (L < Opt.MicroM) Micro.Add(TPair<double, int32>(L, r)); } }
		Micro.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
		for (const TPair<double, int32>& M : Micro)
		{
			const int32 R = M.Value;
			const int32 A = FindRoot(Parent, R * 2), B = FindRoot(Parent, R * 2 + 1);
			if (A == B)
			{
				if (Diameter(Members[A], nullptr) <= Opt.ContractMaxM) { Dropped.Add(In.Roads[R].Uid); ++Stats.Contracted; }
				continue;
			}
			if (Diameter(Members[A], &Members[B]) > Opt.ContractMaxM) continue;
			Join(A, B);
			Dropped.Add(In.Roads[R].Uid);
			++Stats.Contracted;
		}
	}
	// roads and nodes
	for (int32 r = 0; r < NR; ++r) if (Valid[r] && !Dropped.Contains(In.Roads[r].Uid)) Out.Roads.Add(In.Roads[r]);
	Out.Reindex();
	TMap<int32, TArray<int32>> Arms;                                  // node root -> road ends
	for (int32 r = 0; r < NR; ++r)
	{
		if (!Valid[r] || Dropped.Contains(In.Roads[r].Uid)) continue;
		for (int32 k = 0; k < 2; ++k) Arms.FindOrAdd(FindRoot(Parent, r * 2 + k)).Add(r * 2 + k);
	}
	TMap<int32, int32> BaseRecord;                                    // node root -> the pipeline's junction record with the most arms
	for (int32 ji = 0; ji < In.Junctions.Num(); ++ji)
	{
		const FHtsJunction& J = In.Junctions[ji];
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = In.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || !Valid[Ri] || Dropped.Contains(A.Uid)) continue;
			const int32 Root = FindRoot(Parent, Ri * 2 + (A.Side == 0 ? 0 : 1));
			int32* Cur = BaseRecord.Find(Root);
			if (!Cur || In.Junctions[*Cur].Arms.Num() < J.Arms.Num() || (In.Junctions[*Cur].Arms.Num() == J.Arms.Num() && In.Junctions[*Cur].R < J.R)) BaseRecord.Add(Root, ji);
			break;
		}
	}
	for (const TPair<int32, TArray<int32>>& KV : Arms)
	{
		if (KV.Value.Num() < 2) continue;
		FHtsJunction J;
		FVector3d Mean(0, 0, 0);
		double MaxD = 0.0;
		for (int32 E : KV.Value) Mean += EndPos(E);
		Mean /= KV.Value.Num();
		for (int32 E : KV.Value)
		{
			const FHtsRoad& R = In.Roads[E >> 1];
			J.Arms.Add({ R.Uid, E & 1 });
			J.W = FMath::Max(J.W, R.Width);
			J.Cls = J.Arms.Num() == 1 ? R.Cls : FMath::Min(J.Cls, R.Cls);
			MaxD = FMath::Max(MaxD, FVector2d::Distance(HtsXy(EndPos(E)), HtsXy(Mean)));
		}
		const int32* Base = BaseRecord.Find(KV.Key);
		if (Base && In.Junctions[*Base].Arms.Num() >= 3 && MaxD < 3.0 * FMath::Max(In.Junctions[*Base].R, 4.0))
		{
			const FHtsJunction& B = In.Junctions[*Base];
			J.X = B.X; J.Y = B.Y; J.Z = B.Z; J.R = B.R; J.CoreR = B.CoreR;
		}
		else
		{
			J.X = Mean.X; J.Y = Mean.Y; J.Z = Mean.Z;
			J.R = FMath::Clamp(MaxD + 1.0, 2.5, 25.0);
			J.CoreR = Base ? In.Junctions[*Base].CoreR : 3.0;
			if (!Base) ++Stats.Created;
		}
		++Stats.Nodes;
		if (KV.Value.Num() >= 5) ++Stats.BigNodes;
		Out.Junctions.Add(MoveTemp(J));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: topology: %s"), *Stats.ToString());
}

int32 HtsNetworkOps::DropDuplicateRoads(const FHtsRoadNetwork& In, const FHtsDuplicateOptions& Opt, FHtsRoadNetwork& Out)
{
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return 0; }
	const int32 NR = In.Roads.Num();
	const double Step = 1.5, G = 4.0;
	TArray<TArray<FVector2d>> Samples;
	TArray<double> Lens;
	Samples.SetNum(NR);
	Lens.Init(0.0, NR);
	TMap<FIntPoint, TArray<TPair<int32, int32>>> Grid;
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = In.Roads[r];
		if (R.Pts.Num() < 2) continue;
		const double L = Len2D(R.Pts);
		Lens[r] = L;
		const int32 N = FMath::Max(2, FMath::FloorToInt(L / Step) + 1);
		for (int32 k = 0; k < N; ++k)
		{
			const FVector3d P = PointAtDist(R.Pts, L * k / (N - 1));
			Samples[r].Add(HtsXy(P));
			Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add(TPair<int32, int32>(r, k));
		}
	}
	TArray<uint8> Drop;
	Drop.Init(0, NR);
	ParallelFor(NR, [&](int32 i)
	{
		if (Lens[i] < 1.0 || Samples[i].Num() == 0) return;
		TMap<int32, int32> Cnt;
		for (const FVector2d& Q : Samples[i])
		{
			TSet<int32> Seen;
			const int32 Gx = FMath::FloorToInt(Q.X / G), Gy = FMath::FloorToInt(Q.Y / G);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<TPair<int32, int32>>* C = Grid.Find(FIntPoint(Gx + dx, Gy + dy));
				if (!C) continue;
				for (const TPair<int32, int32>& E : *C)
				{
					if (E.Key == i || Seen.Contains(E.Key)) continue;
					if (FVector2d::Distance(Samples[E.Key][E.Value], Q) <= Opt.TolM) Seen.Add(E.Key);
				}
			}
			for (int32 j : Seen) ++Cnt.FindOrAdd(j);
		}
		int32 Best = -1, BestC = 0;
		for (const TPair<int32, int32>& KV : Cnt) if (KV.Value > BestC || (KV.Value == BestC && KV.Key < Best)) { Best = KV.Key; BestC = KV.Value; }
		if (Best < 0 || BestC < Opt.MinCover * Samples[i].Num()) return;
		const FHtsRoad &A = In.Roads[i], &B = In.Roads[Best];
		if (A.bBridge || A.bTunnel || B.Width < A.Width - 0.05 || B.Cls > A.Cls) return;
		if (FMath::Abs(B.Width - A.Width) < 0.05 && B.Cls == A.Cls && (Lens[Best] < Lens[i] || (FMath::IsNearlyEqual(Lens[Best], Lens[i], 1e-6) && Best > i))) return;     // of two equal roads one stays
		Drop[i] = 1;
	});
	int32 N = 0;
	TSet<int32> DroppedUid;
	for (int32 r = 0; r < NR; ++r) { if (Drop[r]) { ++N; DroppedUid.Add(In.Roads[r].Uid); } else Out.Roads.Add(In.Roads[r]); }
	Out.Reindex();
	for (const FHtsJunction& J : In.Junctions)
	{
		FHtsJunction K = J;
		K.Arms.Reset(); K.Ends.Reset();
		for (int32 a = 0; a < J.Arms.Num(); ++a) if (!DroppedUid.Contains(J.Arms[a].Uid)) K.Arms.Add(J.Arms[a]);
		Out.Junctions.Add(MoveTemp(K));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: duplicates: %d roads lie on a wider or equal road and are dropped"), N);
	return N;
}

namespace
{
	struct FFreeEnd
	{
		int32 Road = -1;
		int32 Side = 0;
		FVector3d P = FVector3d::ZeroVector;
		FVector2d Out = FVector2d(1, 0);          // unit direction leaving the road at this end
		int32 Cls = 0;
	};

	struct FSegRef { int32 Road; int32 Seg; };

	uint64 CellKey2(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); }

	FVector2d OutwardDir(const FHtsRoad& R, int32 Side)
	{
		const int32 N = R.Pts.Num();
		const FVector3d& E = Side == 0 ? R.Pts[0] : R.Pts.Last();
		double Acc = 0.0;
		FVector3d Prev = E;
		FVector3d Far = E;
		for (int32 q = 1; q < N && Acc < 6.0; ++q)
		{
			Far = Side == 0 ? R.Pts[q] : R.Pts[N - 1 - q];
			Acc += FVector2d::Distance(HtsXy(Far), HtsXy(Prev));
			Prev = Far;
		}
		const FVector2d V = HtsXy(E) - HtsXy(Far);
		const double L = V.Size();
		return L > 1e-9 ? V / L : FVector2d(1, 0);
	}

	bool IsDeck(const FHtsRoad& R) { return R.bBridge || R.bTunnel || !R.Structure.IsEmpty(); }

	/** Splits road `Idx` at 2D arclength S: the road keeps [0, S] and a new road gets [S, L]; arms of junction records that sat at the old last end move to the new road. Returns the split point (z from the road). */
	FVector3d SplitRoadAt(FHtsRoadNetwork& Net, int32 Idx, double S, int32& NextUid)
	{
		FHtsRoad Old = Net.Roads[Idx];
		const FVector3d F = PointAtDist(Old.Pts, S);
		TArray<FVector3d> A, B;
		A.Add(Old.Pts[0]);
		B.Add(F);
		double Acc = 0.0;
		for (int32 i = 1; i < Old.Pts.Num(); ++i)
		{
			Acc += FVector2d::Distance(HtsXy(Old.Pts[i]), HtsXy(Old.Pts[i - 1]));
			if (Acc < S - 0.05) A.Add(Old.Pts[i]);
			else if (Acc > S + 0.05) B.Add(Old.Pts[i]);
		}
		A.Add(F);
		const double L = FMath::Max(Acc, 1e-9);
		FHtsRoad Nr = Old;
		Nr.Uid = NextUid++;
		Nr.Pts = B;
		Nr.RealMetres = Old.RealMetres * (1.0 - S / L);
		Net.Roads[Idx].Pts = A;
		Net.Roads[Idx].RealMetres = Old.RealMetres * (S / L);
		for (FHtsJunction& J : Net.Junctions)
		{
			for (FHtsJunctionArm& Arm : J.Arms) { if (Arm.Uid == Old.Uid && Arm.Side == 1) Arm.Uid = Nr.Uid; }
		}
		Net.Roads.Add(Nr);
		return F;
	}
}

void HtsNetworkOps::ConnectFreeEnds(const FHtsRoadNetwork& In, const FHtsSnapOptions& Opt, FHtsRoadNetwork& Out, FHtsSnapStats& Stats)
{
	Stats = FHtsSnapStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled) return;
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);

	for (int32 Iter = 0; Iter < 6 && Opt.bSides; ++Iter)
	{
		// ---- free ends and the segment grid of the current network
		TSet<int64> Armed;
		for (const FHtsJunction& J : Out.Junctions) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side);
		const double GE = 8.0;
		TMap<FIntPoint, TArray<int32>> EndGrid;                       // all road ends (index = road * 2 + side)
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			if (Out.Roads[r].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector3d& P = k == 0 ? Out.Roads[r].Pts[0] : Out.Roads[r].Pts.Last();
				EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / GE), FMath::FloorToInt(P.Y / GE))).Add(r * 2 + k);
			}
		}
		TArray<FFreeEnd> Free;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Out.Roads[r];
			if (R.Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				if (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;
				const FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();
				bool bTouch = false;
				for (int32 dx = -1; dx <= 1 && !bTouch; ++dx) for (int32 dy = -1; dy <= 1 && !bTouch; ++dy)
				{
					const TArray<int32>* C = EndGrid.Find(FIntPoint(FMath::FloorToInt(P.X / GE) + dx, FMath::FloorToInt(P.Y / GE) + dy));
					if (!C) continue;
					for (int32 E : *C) { if ((E >> 1) != r && FVector2d::Distance(HtsXy(P), HtsXy((E & 1) ? Out.Roads[E >> 1].Pts.Last() : Out.Roads[E >> 1].Pts[0])) <= 3.5) { bTouch = true; break; } }
				}
				if (bTouch) continue;
				FFreeEnd F;
				F.Road = r; F.Side = k; F.P = P; F.Out = OutwardDir(R, k); F.Cls = R.Cls;
				Free.Add(F);
			}
		}
		if (Iter == 0) Stats.FreeEnds = Free.Num();
		if (Free.Num() == 0) break;
		const double GS = 16.0;
		TMap<uint64, TArray<FSegRef>> SegGrid;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Out.Roads[r];
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / GS), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / GS);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / GS), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / GS);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) SegGrid.FindOrAdd(CellKey2(X, Y)).Add({ r, i });
			}
		}

		// ---- candidates: free end -> the side of another road
		struct FCand { double Score; int32 Free; int32 Target; int32 Seg; double T; double D; };
		TArray<FCand> Cands;
		for (int32 f = 0; f < Free.Num(); ++f)
		{
			const FFreeEnd& E = Free[f];
			const double Reach = E.Cls <= 1 ? Opt.SideM * 1.5 : Opt.SideM;
			FCand Best{ 1e30, f, -1, -1, 0.0, 0.0 };
			const int32 Gx = FMath::FloorToInt(E.P.X / GS), Gy = FMath::FloorToInt(E.P.Y / GS), Span = FMath::CeilToInt(Reach / GS);
			for (int32 dx = -Span; dx <= Span; ++dx) for (int32 dy = -Span; dy <= Span; ++dy)
			{
				const TArray<FSegRef>* L = SegGrid.Find(CellKey2(Gx + dx, Gy + dy));
				if (!L) continue;
				for (const FSegRef& Sr : *L)
				{
					if (Sr.Road == E.Road) continue;
					const FHtsRoad& T = Out.Roads[Sr.Road];
					if (IsDeck(T)) continue;
					const FVector3d &A = T.Pts[Sr.Seg], &B = T.Pts[Sr.Seg + 1];
					const FVector2d AB = HtsXy(B) - HtsXy(A);
					const double L2 = AB.X * AB.X + AB.Y * AB.Y;
					if (L2 < 1e-9) continue;
					const double Tt = FMath::Clamp(FVector2d::DotProduct(HtsXy(E.P) - HtsXy(A), AB) / L2, 0.0, 1.0);
					const FVector2d Fp = HtsXy(A) + AB * Tt;
					const double D = FVector2d::Distance(Fp, HtsXy(E.P));
					if (D > Reach) continue;
					const double Zf = A.Z + (B.Z - A.Z) * Tt;
					if (FMath::Abs(Zf - E.P.Z) > Opt.MaxDz) continue;
					double Ang = 0.0;
					if (D > 0.8) Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(E.Out, (Fp - HtsXy(E.P)) / D), -1.0, 1.0)));
					if (D > Opt.OnRoadM && Ang > Opt.MaxAngleDeg) continue;
					const double Score = D + Ang * 0.05;
					if (Score < Best.Score) Best = { Score, f, Sr.Road, Sr.Seg, Tt, D };
				}
			}
			if (Best.Target >= 0) Cands.Add(Best);
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score < B.Score; });
		TSet<int32> UsedTarget, UsedFrom;
		int32 Applied = 0;
		for (const FCand& C : Cands)
		{
			const FFreeEnd& E = Free[C.Free];
			if (UsedTarget.Contains(C.Target) || UsedFrom.Contains(E.Road) || UsedTarget.Contains(E.Road) || UsedFrom.Contains(C.Target)) continue;
			FHtsRoad& T = Out.Roads[C.Target];
			// arclength of the foot point along the target
			double S = 0.0;
			for (int32 i = 0; i < C.Seg; ++i) S += FVector2d::Distance(HtsXy(T.Pts[i]), HtsXy(T.Pts[i + 1]));
			S += C.T * FVector2d::Distance(HtsXy(T.Pts[C.Seg]), HtsXy(T.Pts[C.Seg + 1]));
			const double TotalLen = Len2D(T.Pts);
			FVector3d Join;
			if (S < Opt.EndSnapM || S > TotalLen - Opt.EndSnapM)
			{
				Join = S < Opt.EndSnapM ? T.Pts[0] : T.Pts.Last();
				++Stats.EndSnapped;
			}
			else
			{
				Join = SplitRoadAt(Out, C.Target, S, NextUid);
				++Stats.Snapped;
			}
			FHtsRoad& From = Out.Roads[E.Road];
			if (E.Side == 1) From.Pts.Add(Join); else From.Pts.Insert(Join, 0);
			UsedTarget.Add(C.Target);
			UsedFrom.Add(E.Road);
			++Applied;
		}
		Out.Reindex();
		if (Applied == 0) break;
	}

	// ---- facing free ends: a new piece between them
	if (Opt.bFacing)
	{
		TSet<int64> Armed;
		for (const FHtsJunction& J : Out.Junctions) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side);
		const double GE = 8.0;
		TMap<FIntPoint, TArray<int32>> EndGrid;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			if (Out.Roads[r].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector3d& P = k == 0 ? Out.Roads[r].Pts[0] : Out.Roads[r].Pts.Last();
				EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / GE), FMath::FloorToInt(P.Y / GE))).Add(r * 2 + k);
			}
		}
		TArray<FFreeEnd> Free;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Out.Roads[r];
			if (R.Pts.Num() < 2 || IsDeck(R)) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				if (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;
				const FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();
				bool bTouch = false;
				for (int32 dx = -1; dx <= 1 && !bTouch; ++dx) for (int32 dy = -1; dy <= 1 && !bTouch; ++dy)
				{
					const TArray<int32>* C = EndGrid.Find(FIntPoint(FMath::FloorToInt(P.X / GE) + dx, FMath::FloorToInt(P.Y / GE) + dy));
					if (!C) continue;
					for (int32 E : *C) { if ((E >> 1) != r && FVector2d::Distance(HtsXy(P), HtsXy((E & 1) ? Out.Roads[E >> 1].Pts.Last() : Out.Roads[E >> 1].Pts[0])) <= 3.5) { bTouch = true; break; } }
				}
				if (bTouch) continue;
				FFreeEnd F;
				F.Road = r; F.Side = k; F.P = P; F.Out = OutwardDir(R, k); F.Cls = R.Cls;
				Free.Add(F);
			}
		}
		Stats.FacingFree = Free.Num();
		if (!FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_FACING")).IsEmpty())
		{
			struct FDbg { double D; int32 A, B; };
			TArray<FDbg> Dbg;
			for (int32 i = 0; i < Free.Num(); ++i) for (int32 j = i + 1; j < Free.Num(); ++j)
			{
				if (Free[i].Cls > 2 && Free[j].Cls > 2) continue;
				const double D = FVector2d::Distance(HtsXy(Free[i].P), HtsXy(Free[j].P));
				if (D <= 60.0) Dbg.Add({ D, i, j });
			}
			Dbg.Sort([](const FDbg& A, const FDbg& B) { return A.D < B.D; });
			for (int32 k = 0; k < FMath::Min(40, Dbg.Num()); ++k)
			{
				const FFreeEnd &A = Free[Dbg[k].A], &B = Free[Dbg[k].B];
				const FVector2d U = (HtsXy(B.P) - HtsXy(A.P)) / FMath::Max(Dbg[k].D, 1e-6);
				const double A1 = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(A.Out, U), -1.0, 1.0)));
				const double A2 = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(B.Out, -U), -1.0, 1.0)));
				UE_LOG(LogHtsWorldGen, Log, TEXT("FACINGDBG d %.1f angles %.0f / %.0f dz %.1f cls %d,%d roads %d (side %d, len %.0f), %d (side %d, len %.0f) at (%.0f, %.0f) same road %d"),
					Dbg[k].D, A1, A2, FMath::Abs(A.P.Z - B.P.Z), A.Cls, B.Cls, Out.Roads[A.Road].Uid, A.Side, Out.Roads[A.Road].Length(), Out.Roads[B.Road].Uid, B.Side, Out.Roads[B.Road].Length(), A.P.X, A.P.Y, A.Road == B.Road ? 1 : 0);
			}
		}
		struct FPair { double D; int32 A, B; };
		TArray<FPair> Pairs;
		for (int32 i = 0; i < Free.Num(); ++i) for (int32 j = i + 1; j < Free.Num(); ++j)
		{
			const FFreeEnd &A = Free[i], &B = Free[j];
			if (A.Road == B.Road) continue;
			const FVector2d V = HtsXy(B.P) - HtsXy(A.P);
			const double D = V.Size();
			const int32 Worst = FMath::Max(A.Cls, B.Cls);
			const double Lim = Worst <= 2 ? Opt.FacingMainM : (Worst == 3 ? Opt.FacingLaneM : Opt.FacingTrackM);
			if (D > Lim || D < 3.5) continue;
			const FVector2d U = V / D;
			const double A1 = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(A.Out, U), -1.0, 1.0)));
			const double A2 = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(B.Out, -U), -1.0, 1.0)));
			if (A1 > Opt.FacingDeg || A2 > Opt.FacingDeg || FMath::Abs(A.P.Z - B.P.Z) > Opt.FacingDz) continue;
			Pairs.Add({ D, i, j });
		}
		Stats.FacingCandidates = Pairs.Num();
		Pairs.Sort([](const FPair& A, const FPair& B) { return A.D < B.D; });
		TSet<int32> Used;
		for (const FPair& P : Pairs)
		{
			if (Used.Contains(P.A) || Used.Contains(P.B)) continue;
			const FFreeEnd &A = Free[P.A], &B = Free[P.B];
			const FHtsRoad &Ra = Out.Roads[A.Road], &Rb = Out.Roads[B.Road];
			const FHtsRoad& Better = (Ra.Cls < Rb.Cls || (Ra.Cls == Rb.Cls && Ra.Width >= Rb.Width)) ? Ra : Rb;
			// the connector must not cross another road
			TArray<FVector3d> Curve;
			const double Lc = P.D;
			const int32 N = FMath::Max(3, FMath::CeilToInt(Lc / 3.5));
			const FVector2d Ta = A.Out * (1.1 * Lc), Tb = -B.Out * (1.1 * Lc);
			for (int32 k = 0; k <= N; ++k)
			{
				const double t = static_cast<double>(k) / N, t2 = t * t, t3 = t2 * t;
				const double H00 = 2.0 * t3 - 3.0 * t2 + 1.0, H10 = t3 - 2.0 * t2 + t, H01 = -2.0 * t3 + 3.0 * t2, H11 = t3 - t2;
				const FVector2d Q = H00 * HtsXy(A.P) + H10 * Ta + H01 * HtsXy(B.P) + H11 * Tb;
				Curve.Add(FVector3d(Q.X, Q.Y, A.P.Z + (B.P.Z - A.P.Z) * t));
			}
			bool bCross = false;
			for (int32 r = 0; r < Out.Roads.Num() && !bCross; ++r)
			{
				if (r == A.Road || r == B.Road) continue;
				const FHtsRoad& R = Out.Roads[r];
				for (int32 i = 0; i + 1 < R.Pts.Num() && !bCross; ++i)
				{
					const FVector2d P0 = HtsXy(R.Pts[i]), P1 = HtsXy(R.Pts[i + 1]);
					if (FMath::Min(P0.X, P1.X) > FMath::Max(A.P.X, B.P.X) + 20.0 || FMath::Max(P0.X, P1.X) < FMath::Min(A.P.X, B.P.X) - 20.0) continue;
					if (FMath::Min(P0.Y, P1.Y) > FMath::Max(A.P.Y, B.P.Y) + 20.0 || FMath::Max(P0.Y, P1.Y) < FMath::Min(A.P.Y, B.P.Y) - 20.0) continue;
					for (int32 k = 0; k + 1 < Curve.Num(); ++k)
					{
						const FVector2d C0 = HtsXy(Curve[k]), C1 = HtsXy(Curve[k + 1]);
						const FVector2d D1 = P1 - P0, D2 = C1 - C0;
						const double Den = Cross2(D1, D2);
						if (FMath::Abs(Den) < 1e-9) continue;
						const double Ta2 = Cross2(C0 - P0, D2) / Den, Tb2 = Cross2(C0 - P0, D1) / Den;
						if (Ta2 > 0.0 && Ta2 < 1.0 && Tb2 > 0.0 && Tb2 < 1.0 && FMath::Abs(R.Pts[i].Z - Curve[k].Z) < 4.0) { bCross = true; break; }
					}
				}
			}
			if (bCross) { ++Stats.FacingCrossed; continue; }
			FHtsRoad C = Better;
			C.Uid = NextUid++;
			C.Pts = Curve;
			C.Structure.Reset(); C.bBridge = false; C.bTunnel = false;
			C.RealMetres = Lc * 19.0;
			Out.Roads.Add(C);
			Used.Add(P.A); Used.Add(P.B);
			++Stats.Bridged;
		}
		Out.Reindex();
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: connect free ends: %s"), *Stats.ToString());
}

void HtsNetworkOps::DropDeadEndStubs(const FHtsRoadNetwork& In, const FHtsStubOptions& Opt, FHtsRoadNetwork& Out, FHtsStubStats& Stats)
{
	Stats = FHtsStubStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled) return;
	for (int32 Pass = 0; Pass < Opt.Passes; ++Pass)
	{
		TSet<int64> Armed;
		for (const FHtsJunction& J : Out.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
		TSet<int32> Drop;
		for (const FHtsRoad& R : Out.Roads)
		{
			if (R.Pts.Num() < 2) continue;
			const bool bDeckRoad = R.bBridge || R.bTunnel || !R.Structure.IsEmpty();
			const bool F0 = !Armed.Contains(static_cast<int64>(R.Uid) * 2), F1 = !Armed.Contains(static_cast<int64>(R.Uid) * 2 + 1);
			if (!F0 && !F1) continue;
			const double L = R.Length();
			const double Lim = bDeckRoad ? Opt.MaxDeckM : Opt.MaxM[FMath::Clamp(R.Cls, 0, 5)];
			if ((F0 != F1 && L < Lim) || (F0 && F1 && L < (bDeckRoad ? Lim : Lim * Opt.IslandFactor))) Drop.Add(R.Uid);
		}
		if (Drop.Num() == 0) break;
		FHtsRoadNetwork Next;
		for (const FHtsRoad& R : Out.Roads)
		{
			if (Drop.Contains(R.Uid)) { ++Stats.Roads; Stats.Metres += R.Length(); }
			else Next.Roads.Add(R);
		}
		Next.Reindex();
		for (const FHtsJunction& J : Out.Junctions)
		{
			FHtsJunction K = J;
			K.Arms.Reset(); K.Ends.Reset();
			for (const FHtsJunctionArm& A : J.Arms) { if (!Drop.Contains(A.Uid)) K.Arms.Add(A); }
			if (K.Arms.Num() >= 2) Next.Junctions.Add(MoveTemp(K));
		}
		Out = MoveTemp(Next);
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: stubs: %s"), *Stats.ToString());
}

void HtsNetworkOps::LinkFreeEnds(const FHtsRoadNetwork& In, const FHtsLinkOptions& Opt, FHtsRoadNetwork& Out, FHtsLinkStats& Stats)
{
	Stats = FHtsLinkStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled) return;
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	for (int32 Pass = 0; Pass < Opt.Passes; ++Pass)
	{
		TSet<int64> Armed;
		for (const FHtsJunction& J : Out.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
		const double GE = 8.0;
		TMap<FIntPoint, TArray<int32>> EndGrid;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			if (Out.Roads[r].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector3d& P = k == 0 ? Out.Roads[r].Pts[0] : Out.Roads[r].Pts.Last();
				EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / GE), FMath::FloorToInt(P.Y / GE))).Add(r * 2 + k);
			}
		}
		TArray<FFreeEnd> Free;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Out.Roads[r];
			if (R.Pts.Num() < 2 || IsDeck(R)) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				if (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;
				const FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();
				bool bTouch = false;
				for (int32 dx = -1; dx <= 1 && !bTouch; ++dx) for (int32 dy = -1; dy <= 1 && !bTouch; ++dy)
				{
					const TArray<int32>* C = EndGrid.Find(FIntPoint(FMath::FloorToInt(P.X / GE) + dx, FMath::FloorToInt(P.Y / GE) + dy));
					if (!C) continue;
					for (int32 E : *C) { if ((E >> 1) != r && FVector2d::Distance(HtsXy(P), HtsXy((E & 1) ? Out.Roads[E >> 1].Pts.Last() : Out.Roads[E >> 1].Pts[0])) <= 3.5) { bTouch = true; break; } }
				}
				if (bTouch) continue;
				FFreeEnd F;
				F.Road = r; F.Side = k; F.P = P; F.Out = OutwardDir(R, k); F.Cls = R.Cls;
				Free.Add(F);
			}
		}
		if (Pass == 0) Stats.FreeEnds = Free.Num();
		if (Free.Num() == 0) break;
		const double GS = 16.0;
		TMap<uint64, TArray<FSegRef>> SegGrid;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Out.Roads[r];
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / GS), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / GS);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / GS), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / GS);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) SegGrid.FindOrAdd(CellKey2(X, Y)).Add({ r, i });
			}
		}
		struct FCand { double Score; int32 Free; int32 Target; int32 Seg; double T; double D; };
		TArray<FCand> Cands;
		for (int32 f = 0; f < Free.Num(); ++f)
		{
			const FFreeEnd& E = Free[f];
			const int32 Ci = FMath::Clamp(E.Cls, 0, 5);
			const double Reach = Opt.ReachM[Ci], MaxGrade = Opt.MaxGrade[Ci];
			FCand Best{ 1e30, f, -1, -1, 0.0, 0.0 };
			bool bSteep = false;
			const int32 Gx = FMath::FloorToInt(E.P.X / GS), Gy = FMath::FloorToInt(E.P.Y / GS), Span = FMath::CeilToInt(Reach / GS);
			for (int32 dx = -Span; dx <= Span; ++dx) for (int32 dy = -Span; dy <= Span; ++dy)
			{
				const TArray<FSegRef>* L = SegGrid.Find(CellKey2(Gx + dx, Gy + dy));
				if (!L) continue;
				for (const FSegRef& Sr : *L)
				{
					if (Sr.Road == E.Road) continue;
					const FHtsRoad& T = Out.Roads[Sr.Road];
					if (IsDeck(T)) continue;
					if (E.Cls <= 2 && T.Cls > E.Cls + 1) continue;                      // a main road ends on a road of its own kind, never on a lane
					const FVector3d &A = T.Pts[Sr.Seg], &B = T.Pts[Sr.Seg + 1];
					const FVector2d AB = HtsXy(B) - HtsXy(A);
					const double L2 = AB.X * AB.X + AB.Y * AB.Y;
					if (L2 < 1e-9) continue;
					const double Tt = FMath::Clamp(FVector2d::DotProduct(HtsXy(E.P) - HtsXy(A), AB) / L2, 0.0, 1.0);
					const FVector2d Fp = HtsXy(A) + AB * Tt;
					const double D = FVector2d::Distance(Fp, HtsXy(E.P));
					if (D > Reach) continue;
					const double Zf = A.Z + (B.Z - A.Z) * Tt;
					const double Grade = FMath::Abs(Zf - E.P.Z) / FMath::Max(D, 3.0);
					if (Grade > MaxGrade) { bSteep = true; continue; }
					double Ang = 0.0;
					if (D > 6.0) Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(E.Out, (Fp - HtsXy(E.P)) / D), -1.0, 1.0)));
					if (Ang > Opt.MaxAngleDeg) continue;
					const double Score = D + 0.12 * Ang + 150.0 * Grade;
					if (Score < Best.Score) Best = { Score, f, Sr.Road, Sr.Seg, Tt, D };
				}
			}
			if (Best.Target >= 0) Cands.Add(Best);
			else if (bSteep) ++Stats.TooSteep;
			else ++Stats.NoTarget;
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score < B.Score; });
		TSet<int32> UsedTarget, UsedFrom;
		int32 Applied = 0;
		for (const FCand& C : Cands)
		{
			const FFreeEnd& E = Free[C.Free];
			if (UsedTarget.Contains(C.Target) || UsedFrom.Contains(E.Road) || UsedTarget.Contains(E.Road) || UsedFrom.Contains(C.Target)) continue;
			const FHtsRoad& T = Out.Roads[C.Target];
			if (C.Seg + 1 >= T.Pts.Num()) continue;
			double S = 0.0;
			for (int32 i = 0; i < C.Seg; ++i) S += FVector2d::Distance(HtsXy(T.Pts[i]), HtsXy(T.Pts[i + 1]));
			S += C.T * FVector2d::Distance(HtsXy(T.Pts[C.Seg]), HtsXy(T.Pts[C.Seg + 1]));
			const double TotalLen = Len2D(T.Pts);
			const bool bEndJoin = S < Opt.EndSnapM || S > TotalLen - Opt.EndSnapM;
			FVector3d Foot = T.Pts[C.Seg] + (T.Pts[C.Seg + 1] - T.Pts[C.Seg]) * C.T;
			if (bEndJoin) Foot = S < Opt.EndSnapM ? T.Pts[0] : T.Pts.Last();
			const double Lc = FVector2d::Distance(HtsXy(E.P), HtsXy(Foot));
			if (Lc < 2.0) continue;
			// the link: cubic Hermite from the free end (leaving along the road) to the foot point
			TArray<FVector3d> Curve;
			const int32 N = FMath::Max(3, FMath::CeilToInt(Lc / 4.0));
			const FVector2d Chord = (HtsXy(Foot) - HtsXy(E.P)) / Lc;
			const FVector2d Ta = E.Out * (0.9 * Lc), Tb = Chord * (0.9 * Lc);
			for (int32 k = 0; k <= N; ++k)
			{
				const double t = static_cast<double>(k) / N, t2 = t * t, t3 = t2 * t;
				const double H00 = 2.0 * t3 - 3.0 * t2 + 1.0, H10 = t3 - 2.0 * t2 + t, H01 = -2.0 * t3 + 3.0 * t2, H11 = t3 - t2;
				const FVector2d Q = H00 * HtsXy(E.P) + H10 * Ta + H01 * HtsXy(Foot) + H11 * Tb;
				Curve.Add(FVector3d(Q.X, Q.Y, E.P.Z + (Foot.Z - E.P.Z) * t));
			}
			// the link must not cross another road (at about its height)
			bool bCross = false;
			for (int32 k = 0; k + 1 < Curve.Num() && !bCross; ++k)
			{
				const FVector2d C0 = HtsXy(Curve[k]), C1 = HtsXy(Curve[k + 1]);
				const int32 X0 = FMath::FloorToInt(FMath::Min(C0.X, C1.X) / GS), X1 = FMath::FloorToInt(FMath::Max(C0.X, C1.X) / GS);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(C0.Y, C1.Y) / GS), Y1 = FMath::FloorToInt(FMath::Max(C0.Y, C1.Y) / GS);
				for (int32 X = X0; X <= X1 && !bCross; ++X) for (int32 Y = Y0; Y <= Y1 && !bCross; ++Y)
				{
					const TArray<FSegRef>* L = SegGrid.Find(CellKey2(X, Y));
					if (!L) continue;
					for (const FSegRef& Sr : *L)
					{
						if (Sr.Road == E.Road || Sr.Road == C.Target) continue;
						const FHtsRoad& R = Out.Roads[Sr.Road];
						if (Sr.Seg + 1 >= R.Pts.Num()) continue;
						const FVector2d P0 = HtsXy(R.Pts[Sr.Seg]), P1 = HtsXy(R.Pts[Sr.Seg + 1]);
						const FVector2d D1 = P1 - P0, D2 = C1 - C0;
						const double Den = Cross2(D1, D2);
						if (FMath::Abs(Den) < 1e-9) continue;
						const double Ta2 = Cross2(C0 - P0, D2) / Den, Tb2 = Cross2(C0 - P0, D1) / Den;
						if (Ta2 > 0.0 && Ta2 < 1.0 && Tb2 > 0.0 && Tb2 < 1.0 && FMath::Abs(R.Pts[Sr.Seg].Z - Curve[k].Z) < 4.0) { bCross = true; break; }
					}
				}
			}
			if (bCross) { ++Stats.Crossed; continue; }
			FVector3d Join = Foot;
			if (!bEndJoin) Join = SplitRoadAt(Out, C.Target, S, NextUid);
			FHtsRoad& From = Out.Roads[E.Road];
			Curve.Last() = Join;
			if (E.Side == 1) { for (int32 k = 1; k <= N; ++k) From.Pts.Add(Curve[k]); }
			else { for (int32 k = 1; k <= N; ++k) From.Pts.Insert(Curve[k], 0); }
			From.RealMetres += Lc * 19.0;
			UsedTarget.Add(C.Target);
			UsedFrom.Add(E.Road);
			++Stats.Linked;
			Stats.Metres += Lc;
			++Applied;
		}
		Out.Reindex();
		if (Applied == 0) break;
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: link free ends: %s"), *Stats.ToString());
}

int32 HtsNetworkOps::WidenRoads(FHtsRoadNetwork& Net, const FHtsWidthOptions& Opt)
{
	int32 N = 0;
	if (!Opt.bEnabled) return 0;
	for (FHtsRoad& R : Net.Roads)
	{
		if (R.bDual) continue;                                              // a merged dual carriageway is already two roads wide
		const double Want = Opt.MinM[FMath::Clamp(R.Cls, 0, 5)];
		if (R.Width < Want - 1e-6) { R.Width = Want; ++N; }
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: widths: %d roads widened to the class minimum"), N);
	return N;
}

void HtsNetworkOps::MarkStackedLegs(const FHtsRoadNetwork& In, const FHtsStackOptions& Opt, FHtsRoadNetwork& Out, FHtsStackStats& Stats)
{
	Stats = FHtsStackStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled) return;
	struct FSample { float X, Y, Z, S; int32 Road; };
	TArray<FSample> Samples;
	TArray<TArray<int32>> RoadSamples;                                      // sample indices per road, in order along it
	RoadSamples.SetNum(Out.Roads.Num());
	for (int32 r = 0; r < Out.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Out.Roads[r];
		double Acc = 0.0, Next = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			while (Next <= Acc + L && L > 1e-6)
			{
				const double T = (Next - Acc) / L;
				const FVector3d Q = A + (B - A) * T;
				RoadSamples[r].Add(Samples.Num());
				Samples.Add({ static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Next), r });
				Next += 2.0;
			}
			Acc += L;
		}
	}
	const double GS = 12.0;
	TMap<uint64, TArray<int32>> Grid;
	for (int32 i = 0; i < Samples.Num(); ++i) Grid.FindOrAdd(CellKey2(FMath::FloorToInt(Samples[i].X / GS), FMath::FloorToInt(Samples[i].Y / GS))).Add(i);
	TMap<uint64, TArray<int32>> JGrid;
	for (int32 j = 0; j < Out.Junctions.Num(); ++j) JGrid.FindOrAdd(CellKey2(FMath::FloorToInt(Out.Junctions[j].X / 40.0), FMath::FloorToInt(Out.Junctions[j].Y / 40.0))).Add(j);
	auto NearJunction = [&](double X, double Y)
	{
		const int32 Gx = FMath::FloorToInt(X / 40.0), Gy = FMath::FloorToInt(Y / 40.0);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* L = JGrid.Find(CellKey2(Gx + dx, Gy + dy));
			if (!L) continue;
			for (int32 j : *L) { if (FVector2d::Distance(FVector2d(Out.Junctions[j].X, Out.Junctions[j].Y), FVector2d(X, Y)) < Opt.JunctionM + Out.Junctions[j].R * 0.5) return true; }
		}
		return false;
	};
	TArray<double> HalfOf;
	for (const FHtsRoad& R : Out.Roads) HalfOf.Add(HalfWidthOf(R));
	// the stretches of every road that lie over another road
	struct FRange { double S0, S1; };
	TArray<TArray<FRange>> Ranges;
	Ranges.SetNum(Out.Roads.Num());
	for (int32 r = 0; r < Out.Roads.Num(); ++r)
	{
		const FHtsRoad& A = Out.Roads[r];
		if (IsDeck(A) || RoadSamples[r].Num() < 3) continue;
		TArray<uint8> Flag;
		Flag.Init(0, RoadSamples[r].Num());
		for (int32 q = 0; q < RoadSamples[r].Num(); ++q)
		{
			const FSample& a = Samples[RoadSamples[r][q]];
			if (NearJunction(a.X, a.Y)) continue;
			const int32 Gx = FMath::FloorToInt(a.X / GS), Gy = FMath::FloorToInt(a.Y / GS);
			bool bOver = false;
			for (int32 dx = -3; dx <= 3 && !bOver; ++dx) for (int32 dy = -3; dy <= 3 && !bOver; ++dy)
			{
				const TArray<int32>* L = Grid.Find(CellKey2(Gx + dx, Gy + dy));
				if (!L) continue;
				for (int32 bi : *L)
				{
					const FSample& b = Samples[bi];
					if (b.Road == r && FMath::Abs(b.S - a.S) < Opt.SameRoadArcM) continue;
					const double Dz = a.Z - b.Z;
					if (Dz < Opt.MinDz) continue;
					const double D = FMath::Sqrt(FMath::Square(static_cast<double>(a.X - b.X)) + FMath::Square(static_cast<double>(a.Y - b.Y)));
					const double Need = HalfOf[r] + HalfOf[b.Road] + Opt.ClearM + Opt.PerMetreDz * (Dz - Opt.MinDz);
					if (D >= Need) continue;
					if (NearJunction(b.X, b.Y)) continue;
					bOver = true; break;
				}
			}
			Flag[q] = bOver ? 1 : 0;
		}
		const double Len = Len2D(A.Pts);
		TArray<FRange>& Rg = Ranges[r];
		int32 q = 0;
		while (q < Flag.Num())
		{
			if (!Flag[q]) { ++q; continue; }
			int32 q1 = q;
			while (q1 + 1 < Flag.Num() && Flag[q1 + 1]) ++q1;
			FRange Cur{ Samples[RoadSamples[r][q]].S, Samples[RoadSamples[r][q1]].S };
			if (Rg.Num() > 0 && Cur.S0 - Rg.Last().S1 < 2.0 * Opt.PadM + Opt.MergeGapM) Rg.Last().S1 = Cur.S1;
			else Rg.Add(Cur);
			q = q1 + 1;
		}
		for (FRange& X : Rg)
		{
			X.S0 = FMath::Max(0.0, X.S0 - Opt.PadM); X.S1 = FMath::Min(Len, X.S1 + Opt.PadM);
			if (X.S0 < 5.0) X.S0 = 0.0;
			if (X.S1 > Len - 5.0) X.S1 = Len;
		}
		Rg.RemoveAll([&](const FRange& X) { return X.S1 - X.S0 < Opt.MinDeckM; });
	}
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	const int32 NOld = Out.Roads.Num();
	for (int32 r = 0; r < NOld; ++r)
	{
		if (Ranges[r].Num() == 0) continue;
		++Stats.Flagged;
		for (int32 k = Ranges[r].Num() - 1; k >= 0; --k)                    // from the far end so that the arclengths of the earlier stretches stay valid
		{
			const FRange X = Ranges[r][k];
			const double Len = Len2D(Out.Roads[r].Pts);
			if (X.S1 < Len - 0.5) SplitRoadAt(Out, r, X.S1, NextUid);
			int32 DeckIdx = r;
			if (X.S0 > 0.5)
			{
				SplitRoadAt(Out, r, X.S0, NextUid);
				DeckIdx = Out.Roads.Num() - 1;
			}
			FHtsRoad& D = Out.Roads[DeckIdx];
			D.bBridge = true;
			D.Structure = TEXT("viaduct");
			++Stats.Decks;
			Stats.DeckMetres += X.S1 - X.S0;
		}
	}
	Out.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: stacked legs: %s"), *Stats.ToString());
}
