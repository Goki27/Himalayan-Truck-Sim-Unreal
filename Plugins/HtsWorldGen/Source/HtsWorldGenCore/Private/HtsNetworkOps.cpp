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
	bool IsStructureRoad(const FHtsRoad& R) { return R.bBridge || R.bTunnel || !R.Structure.IsEmpty(); }

	/** The direction a road leaves its end in (Side 0 = first point, 1 = last): from the end along the road for up to 6 m. */
	FVector2d ArmDirOut(const FHtsRoad& R, int32 Side)
	{
		const FVector3d& E = Side == 0 ? R.Pts[0] : R.Pts.Last();
		double Acc = 0.0;
		int32 K = Side == 0 ? 0 : R.Pts.Num() - 1;
		const int32 Step = Side == 0 ? 1 : -1;
		FVector2d Far = HtsXy(E);
		while (K + Step >= 0 && K + Step < R.Pts.Num() && Acc < 6.0) { K += Step; Acc += FVector2d::Distance(HtsXy(R.Pts[K]), Far); Far = HtsXy(R.Pts[K]); }
		FVector2d U = Far - HtsXy(E);
		const double L = U.Size();
		return L > 1e-6 ? U / L : FVector2d(1, 0);
	}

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
		const bool bChosen = Opt.OnlyUids && Opt.OnlyUids->Contains(R.Uid);      // the short-gap rule hands over the roads it chose: the two limits of this rule do not apply to them
		if (R.Pts.Num() < 2 || IsStructureRoad(R) || (Opt.OnlyUids ? !bChosen : R.Length() > Opt.MaxRoadM)) continue;
		const int32* Ja = ArmJ.Find(static_cast<int64>(R.Uid) * 2);
		const int32* Jb = ArmJ.Find(static_cast<int64>(R.Uid) * 2 + 1);
		if (!Ja || !Jb || *Ja == *Jb) continue;
		const FHtsJunction &A = In.Junctions[*Ja], &B = In.Junctions[*Jb];
		if (!bChosen && FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)) > Opt.MaxNodeM) continue;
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
		if (R0.OneWayDir * (S0 == 1 ? 1 : -1) != R1.OneWayDir * (S1 == 0 ? 1 : -1)) { ++Stats.Other; continue; }       // a one-way street is never merged with a two-way one, nor with one that flows the other way round the node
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
		if (Ch.Members[0].Value == 1) M.ReverseTags();                        // the head road is turned round into the order of the chain
		double LongestM = M.RealMetres;                                      // the merged road keeps the way of the head, the speed limit and access of the longest piece, and the most restrictive weight and height limit
		double Tail = In.Roads[Head].Length();
		for (int32 k = 1; k < Ch.Members.Num(); ++k)
		{
			const FHtsRoad& R = In.Roads[Ch.Members[k].Key];
			const TArray<FVector3d> B = Oriented(R, Ch.Members[k].Value == 1);
			TArray<FVector3d> Joined;
			if (MakeJoin(Pts, Tail, B, R.Length(), FMath::Max(HalfWidthOf(M), HalfWidthOf(R)), Opt, &Joined)) Pts = MoveTemp(Joined);
			else { Pts.Append(B); }                            // cannot happen after the check above; keeps the road whole if it does
			Tail = R.Length();
			if (R.RealMetres > LongestM) { LongestM = R.RealMetres; M.MaxKmh = R.MaxKmh; M.Access = R.Access; }
			M.bMade = M.bMade && R.bMade;                                      // a made piece merged into a road of the data is part of that road
			if (R.MaxWeightT > 0.0f && (M.MaxWeightT <= 0.0f || R.MaxWeightT < M.MaxWeightT)) M.MaxWeightT = R.MaxWeightT;
			if (R.MaxHeightM > 0.0f && (M.MaxHeightM <= 0.0f || R.MaxHeightM < M.MaxHeightM)) M.MaxHeightM = R.MaxHeightM;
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
			// (opt-in, bCoincidentEnds) a road end that lies on an end of a node (within 0.5 m) belongs to that node, however wide the node is: it adds no width. The diameter limit keeps chains of pieces from growing
			// into one huge node; it also leaves an end that lies exactly on an arm of a node wider than 14 m outside that node (on the Uttarakhand map about 150 such ends: register row I63)
			const bool bCoincident = Opt.bCoincidentEnds && P.D <= 0.5 && (Members[A].Num() == 1 || Members[B].Num() == 1);
			if (A == B || (!bCoincident && Diameter(Members[A], &Members[B]) > Opt.SnapDiameterM)) continue;
			Join(A, B);
			++Stats.Snapped;
		}
	}
	// micro roads inside a tight node are contracted (shortest first; the node must stay narrow so that a chain of small pieces is not swallowed)
	TSet<int32> Dropped;
	{
		TArray<TPair<double, int32>> Micro;
		for (int32 r = 0; r < NR; ++r) { if (Valid[r] && !IsStructureRoad(In.Roads[r])) { const double L = In.Roads[r].Length(); if (L < Opt.MicroM) Micro.Add(TPair<double, int32>(L, r)); } }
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
		FString Ref;                              // the ref of a highway end (class 0-2), spaces removed and upper case: it may join a road of its own ref by a steeper link
		bool bDeck = false;                       // the end of a bridge or tunnel: its link is a road of its own
	};

	struct FSegRef { int32 Road; int32 Seg; };

	uint64 CellKey2(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); }

	FString NormRefKey(const FString& Ref)
	{
		FString S = Ref;
		S.ReplaceInline(TEXT(" "), TEXT(""));
		S.ToUpperInline();
		return S;
	}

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
		if (Old.WayId != 0) Nr.WayOff = Old.WayOff + Old.WayDir * Old.RealMetres * (S / L);       // the new piece starts that far along the way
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

FVector3d HtsNetworkOps::SplitRoad(FHtsRoadNetwork& Net, int32 RoadIndex, double Arclength, int32& NextUid) { return SplitRoadAt(Net, RoadIndex, Arclength, NextUid); }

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
			C.WayId = 0; C.WayOff = 0.0; C.WayDir = 1; C.OneWayDir = 0; C.MaxWeightT = 0.0f; C.MaxHeightM = 0.0f; C.bMade = true;       // a piece made here between two roads: two-way, no way of its own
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
		TSet<int32> Drop, LostDrop;
		for (const FHtsRoad& R : Out.Roads)
		{
			if (R.Pts.Num() < 2) continue;
			const bool bDeckRoad = R.bBridge || R.bTunnel || !R.Structure.IsEmpty();
			if (Opt.bDecksOnly && (!bDeckRoad || (Opt.bKeepMainDecks && R.Cls <= 1))) continue;
			const bool F0 = !Armed.Contains(static_cast<int64>(R.Uid) * 2), F1 = !Armed.Contains(static_cast<int64>(R.Uid) * 2 + 1);
			if (!F0 && !F1) continue;
			const double L = R.Length();
			const double Lim = bDeckRoad ? Opt.MaxDeckM : Opt.MaxM[FMath::Clamp(R.Cls, 0, 5)];
			if ((F0 != F1 && L < Lim) || (F0 && F1 && L < (bDeckRoad ? Lim : Lim * Opt.IslandFactor))) { Drop.Add(R.Uid); continue; }
			if (Opt.Keep && !bDeckRoad && !Opt.bDecksOnly)
			{
				// leads nowhere: a free end outside every destination, on a road that is not long enough to be a road of its own
				const bool Lost0 = F0 && !Opt.Keep->Contains(R.Pts[0].X, R.Pts[0].Y), Lost1 = F1 && !Opt.Keep->Contains(R.Pts.Last().X, R.Pts.Last().Y);
				const double LimL = Opt.LostMaxM[FMath::Clamp(R.Cls, 0, 5)];
				if ((F0 != F1 && (Lost0 || Lost1) && L < LimL) || (F0 && F1 && ((Lost0 && Lost1 && L < FMath::Max(LimL * Opt.IslandFactor, Opt.LostIslandM)) || (Lost0 != Lost1 && L < LimL)))) { Drop.Add(R.Uid); LostDrop.Add(R.Uid); }       // (a road that is joined to nothing and has one end in the open is a dead end as well)
			}
		}
		if (Drop.Num() == 0) break;
		if (!Opt.bRemove)
		{
			// producer, 2026-10-23: no road is removed; count what would have gone (the first pass only: without a removal the next pass finds the same roads again)
			for (const FHtsRoad& R : Out.Roads)
			{
				if (!Drop.Contains(R.Uid)) continue;
				++Stats.KeptRoads; Stats.KeptMetres += R.Length();
				if (LostDrop.Contains(R.Uid)) { ++Stats.KeptLostRoads; Stats.KeptLostMetres += R.Length(); }
			}
			break;
		}
		FHtsRoadNetwork Next;
		for (const FHtsRoad& R : Out.Roads)
		{
			if (Drop.Contains(R.Uid)) { ++Stats.Roads; Stats.Metres += R.Length(); if (LostDrop.Contains(R.Uid)) { ++Stats.LostRoads; Stats.LostMetres += R.Length(); } }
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

int32 HtsNetworkOps::ExtendDeckEnds(FHtsRoadNetwork& Net, const FHtsDeckEndOptions& Opt, FHtsDeckEndStats& Stats)
{
	Stats = FHtsDeckEndStats();
	if (!Opt.bEnabled) return 0;
	Net.Reindex();
	TSet<int64> Armed;
	for (const FHtsJunction& J : Net.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	const double GE = 8.0, GS = 16.0;
	TMap<FIntPoint, TArray<int32>> EndGrid;                                       // road ends by cell (road * 2 + end)
	TMap<FIntPoint, TArray<TPair<int32, int32>>> SegGrid;                          // road segments by cell (road, segment)
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const TArray<FVector3d>& P = Net.Roads[r].Pts;
		if (P.Num() < 2) continue;
		for (int32 k = 0; k < 2; ++k) { const FVector3d& E = k == 0 ? P[0] : P.Last(); EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(E.X / GE), FMath::FloorToInt(E.Y / GE))).Add(r * 2 + k); }
		for (int32 i = 0; i + 1 < P.Num(); ++i)
		{
			const int32 X0 = FMath::FloorToInt(FMath::Min(P[i].X, P[i + 1].X) / GS), X1 = FMath::FloorToInt(FMath::Max(P[i].X, P[i + 1].X) / GS);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(P[i].Y, P[i + 1].Y) / GS), Y1 = FMath::FloorToInt(FMath::Max(P[i].Y, P[i + 1].Y) / GS);
			for (int32 cx = X0; cx <= X1; ++cx) for (int32 cy = Y0; cy <= Y1; ++cy) SegGrid.FindOrAdd(FIntPoint(cx, cy)).Add(TPair<int32, int32>(r, i));
		}
	}
	// a piece is blocked where another road lies within ClearM of it (the first 2 m next to the deck end are the deck's own ground)
	auto Blocked = [&](int32 Own, const TArray<FVector3d>& Piece) -> bool
	{
		for (int32 k = 1; k < Piece.Num(); ++k)
		{
			const FVector2d Q = HtsXy(Piece[k]);
			const int32 Cx = FMath::FloorToInt(Q.X / GS), Cy = FMath::FloorToInt(Q.Y / GS);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<TPair<int32, int32>>* L = SegGrid.Find(FIntPoint(Cx + dx, Cy + dy));
				if (!L) continue;
				for (const TPair<int32, int32>& S : *L)
				{
					if (S.Key == Own) continue;
					const TArray<FVector3d>& P = Net.Roads[S.Key].Pts;
					const FVector2d A = HtsXy(P[S.Value]), AB = HtsXy(P[S.Value + 1]) - A;
					const double L2 = AB.X * AB.X + AB.Y * AB.Y;
					const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(Q - A, AB) / L2, 0.0, 1.0) : 0.0;
					if (FVector2d::DistSquared(Q, A + AB * T) < Opt.ClearM * Opt.ClearM) return true;
				}
			}
		}
		return false;
	};
	TArray<FHtsRoad> Added;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		if (R.Pts.Num() < 2 || R.bTunnel || !(R.bBridge || !R.Structure.IsEmpty())) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			if (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;
			const FVector3d& E = k == 0 ? R.Pts[0] : R.Pts.Last();
			bool bTouch = false;
			for (int32 dx = -1; dx <= 1 && !bTouch; ++dx) for (int32 dy = -1; dy <= 1 && !bTouch; ++dy)
			{
				const TArray<int32>* L = EndGrid.Find(FIntPoint(FMath::FloorToInt(E.X / GE) + dx, FMath::FloorToInt(E.Y / GE) + dy));
				if (!L) continue;
				for (int32 X : *L) { if ((X >> 1) != r && FVector2d::Distance(HtsXy(E), HtsXy((X & 1) ? Net.Roads[X >> 1].Pts.Last() : Net.Roads[X >> 1].Pts[0])) < 1.5) { bTouch = true; break; } }
			}
			if (bTouch) continue;
			++Stats.FreeEnds;
			FVector2d Dir = FVector2d::ZeroVector;
			for (int32 j = 1; j < R.Pts.Num() && Dir.IsZero(); ++j)
			{
				const FVector3d& Q = k == 0 ? R.Pts[j] : R.Pts[R.Pts.Num() - 1 - j];
				const FVector2d D = HtsXy(E) - HtsXy(Q);
				if (D.Size() > 2.0) Dir = D / D.Size();
			}
			if (Dir.IsZero()) { ++Stats.Blocked; continue; }
			TArray<FVector3d> Piece;
			for (const double Len : { Opt.ExtendM, Opt.ShortM })
			{
				Piece.Reset();
				Piece.Add(E);
				double Z = E.Z;
				const int32 N = FMath::Max(2, FMath::RoundToInt(Len / Opt.StepM));
				for (int32 s = 1; s <= N; ++s)
				{
					const FVector2d P = HtsXy(E) + Dir * (s * Opt.StepM);
					const double Target = Opt.Ground && Opt.Ground->IsValid() ? Opt.Ground->At(P.X, P.Y) + 0.3 : Z;
					Z += FMath::Clamp(Target - Z, -Opt.MaxGrade * Opt.StepM, Opt.MaxGrade * Opt.StepM);
					Piece.Add(FVector3d(P.X, P.Y, Z));
				}
				if (!Blocked(r, Piece)) break;
				Piece.Reset();
			}
			if (Piece.Num() < 2) { ++Stats.Blocked; continue; }
			FHtsRoad C = R;                                                           // the class, the width and the name of the deck's road go on
			C.Uid = NextUid++;
			C.Pts = Piece;
			C.Structure.Reset(); C.bBridge = false; C.bTunnel = false; C.bRoundabout = false;
			C.RealMetres = (Piece.Num() - 1) * Opt.StepM * 19.0;
			C.WayId = 0; C.WayOff = 0.0; C.WayDir = 1; C.OneWayDir = 0; C.MaxWeightT = 0.0f; C.MaxHeightM = 0.0f; C.bMade = true;       // a piece made here: two-way, no way of its own
			Stats.Metres += (Piece.Num() - 1) * Opt.StepM;
			++Stats.Extended;
			Added.Add(MoveTemp(C));
		}
	}
	for (FHtsRoad& R : Added) Net.Roads.Add(MoveTemp(R));
	if (Added.Num() > 0) Net.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: deck ends: %s"), *Stats.ToString());
	return Stats.Extended;
}

double FHtsDestinations::RadiusOfType(const FString& Type)
{
	// the radius the buildings stage sets houses down in (FHtsBuildingOptions) plus 40 m: a road that ends among the houses of a place leads somewhere
	if (Type == TEXT("city")) return 360.0;
	if (Type == TEXT("town")) return 250.0;
	if (Type == TEXT("suburb")) return 160.0;
	if (Type == TEXT("village")) return 150.0;
	if (Type == TEXT("hamlet")) return 90.0;
	if (Type == TEXT("isolated_dwelling")) return 70.0;
	if (Type == TEXT("locality")) return 100.0;
	return 90.0;
}

void FHtsDestinations::Build()
{
	Grid.Reset();
	MaxR = 0.0;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		MaxR = FMath::Max(MaxR, static_cast<double>(Items[i].R));
		Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(Items[i].X / Cell), FMath::FloorToInt(Items[i].Y / Cell))).Add(i);
	}
	bBuilt = true;
}

bool FHtsDestinations::Contains(double X, double Y) const
{
	if (EdgeLo > -1.0e29 && (X < EdgeLo + EdgeM || X > EdgeHi - EdgeM || Y < EdgeLo + EdgeM || Y > EdgeHi - EdgeM)) return true;
	if (Items.Num() == 0) return false;
	check(bBuilt);
	const int32 Reach = FMath::CeilToInt(MaxR / Cell);
	const int32 Cx = FMath::FloorToInt(X / Cell), Cy = FMath::FloorToInt(Y / Cell);
	for (int32 dx = -Reach; dx <= Reach; ++dx) for (int32 dy = -Reach; dy <= Reach; ++dy)
	{
		const TArray<int32>* L = Grid.Find(FIntPoint(Cx + dx, Cy + dy));
		if (!L) continue;
		for (int32 i : *L) { const FItem& It = Items[i]; if (FMath::Square(X - It.X) + FMath::Square(Y - It.Y) <= FMath::Square(static_cast<double>(It.R))) return true; }
	}
	return false;
}

void HtsNetworkOps::FindLostEnds(const FHtsRoadNetwork& Net, const FHtsDestinations* Dest, TArray<FHtsLostEnd>& Out, double TouchM)
{
	Out.Reset();
	TSet<int64> Armed;
	for (const FHtsJunction& J : Net.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	const double GE = 8.0;
	TMap<FIntPoint, TArray<int32>> EndGrid;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		if (Net.Roads[r].Pts.Num() < 2) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			const FVector3d& P = k == 0 ? Net.Roads[r].Pts[0] : Net.Roads[r].Pts.Last();
			EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / GE), FMath::FloorToInt(P.Y / GE))).Add(r * 2 + k);
		}
	}
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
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
				for (int32 E : *C) { if ((E >> 1) != r && FVector2d::Distance(HtsXy(P), HtsXy((E & 1) ? Net.Roads[E >> 1].Pts.Last() : Net.Roads[E >> 1].Pts[0])) < TouchM) { bTouch = true; break; } }
			}
			if (bTouch) continue;
			FHtsLostEnd L;
			L.Uid = R.Uid; L.Side = k; L.Cls = R.Cls; L.P = P; L.RoadM = R.Length(); L.bDeck = IsDeck(R);
			L.bDestination = Dest && Dest->Contains(P.X, P.Y);
			Out.Add(L);
		}
	}
}

void HtsNetworkOps::LinkFreeEnds(const FHtsRoadNetwork& In, const FHtsLinkOptions& Opt, FHtsRoadNetwork& Out, FHtsLinkStats& Stats)
{
	Stats = FHtsLinkStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled) return;
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	TMap<int64, FHtsEndNote> NoteMap;                                       // why an end is still free, by (uid, side)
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
		TArray<FString> RefKeys;
		RefKeys.SetNum(Out.Roads.Num());
		for (int32 r = 0; r < Out.Roads.Num(); ++r) { if (Out.Roads[r].Cls <= 2) RefKeys[r] = NormRefKey(Out.Roads[r].Ref); }
		TArray<FFreeEnd> Free;
		for (int32 r = 0; r < Out.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Out.Roads[r];
			const bool bDeck = IsDeck(R);
			if (R.Pts.Num() < 2 || (bDeck && (!Opt.bDeckEnds || R.bDual || R.bRoundabout)) || (Opt.bOnlyDecks && !bDeck)) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				if (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;
				const FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();
				if (Opt.SkipDestinations && Opt.SkipDestinations->Contains(P.X, P.Y)) continue;
				bool bTouch = false;
				for (int32 dx = -1; dx <= 1 && !bTouch; ++dx) for (int32 dy = -1; dy <= 1 && !bTouch; ++dy)
				{
					const TArray<int32>* C = EndGrid.Find(FIntPoint(FMath::FloorToInt(P.X / GE) + dx, FMath::FloorToInt(P.Y / GE) + dy));
					if (!C) continue;
					for (int32 E : *C) { if ((E >> 1) != r && FVector2d::Distance(HtsXy(P), HtsXy((E & 1) ? Out.Roads[E >> 1].Pts.Last() : Out.Roads[E >> 1].Pts[0])) <= 3.5) { bTouch = true; break; } }
				}
				if (bTouch) continue;
				FFreeEnd F;
				F.Road = r; F.Side = k; F.P = P; F.Out = OutwardDir(R, k); F.Cls = R.Cls; F.Ref = RefKeys[r]; F.bDeck = bDeck;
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
		struct FCand { double Score; int32 Free; int32 Target; int32 Seg; double T; double D; double GradeLimit; bool bRelaxed; bool bSameRef; };
		TArray<FCand> Cands;
		for (int32 f = 0; f < Free.Num(); ++f)
		{
			const FFreeEnd& E = Free[f];
			const int32 Ci = FMath::Clamp(E.Cls, 0, 5);
			const double Reach = E.bDeck ? FMath::Max(Opt.ReachM[Ci], Opt.DeckReachM) : Opt.ReachM[Ci], MaxGrade = Opt.MaxGrade[Ci];
			const bool bRefEnd = !E.Ref.IsEmpty();
			const double ReachMax = bRefEnd ? FMath::Max(Reach, Opt.RefReachM) : Reach;
			FCand Best{ 1e30, f, -1, -1, 0.0, 0.0, 0.0, false, false };
			bool bSteep = false;
			double SteepGrade = 1e9, SteepDist = 0.0;
			const int32 Gx = FMath::FloorToInt(E.P.X / GS), Gy = FMath::FloorToInt(E.P.Y / GS), Span = FMath::CeilToInt(ReachMax / GS);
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
					const bool bSameRef = bRefEnd && RefKeys[Sr.Road] == E.Ref;                // a highway end looks further and takes a steeper link to a road of its own ref
					const double D = FVector2d::Distance(Fp, HtsXy(E.P));
					if (D > (bSameRef ? ReachMax : Reach)) continue;
					const double Zf = A.Z + (B.Z - A.Z) * Tt;
					const double Grade = FMath::Abs(Zf - E.P.Z) / FMath::Max(D, 3.0);
					const double GradeT = bSameRef ? FMath::Max(MaxGrade, Opt.RefMaxGrade) : MaxGrade;
					if (Grade > GradeT) { bSteep = true; if (Grade < SteepGrade) { SteepGrade = Grade; SteepDist = D; } continue; }
					double Ang = 0.0;
					if (D > 6.0) Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(E.Out, (Fp - HtsXy(E.P)) / D), -1.0, 1.0)));
					if (Ang > Opt.MaxAngleDeg) continue;
					const double Score = D + 0.12 * Ang + 150.0 * Grade;
					if (Score < Best.Score) Best = { Score, f, Sr.Road, Sr.Seg, Tt, D, GradeT, bSameRef && (D > Reach || Grade > MaxGrade), bSameRef };
				}
			}
			if (Best.Target >= 0) Cands.Add(Best);
			else
			{
				FHtsEndNote N;
				N.Uid = Out.Roads[E.Road].Uid; N.Side = E.Side; N.Pos = E.P; N.Cls = E.Cls;
				if (bSteep) { N.Reason = FString::Printf(TEXT("a road is %.0f m away but joining it needs %.0f %% grade (limit %.0f %%): too steep for a link"), SteepDist, 100.0 * SteepGrade, 100.0 * MaxGrade); ++Stats.TooSteep; }
				else { N.Reason = FString::Printf(TEXT("no road within %.0f m (reach of class %d)"), Reach, Ci); ++Stats.NoTarget; }
				NoteMap.Add(static_cast<int64>(N.Uid) * 2 + N.Side, N);
			}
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
			// the link follows the lie of the land: it keeps the height over the natural ground that the two roads it joins have at their ends, smoothed over about 24 m (the carve cuts the road in)
			if (Opt.Ground && Opt.Ground->IsValid() && N >= 3)
			{
				TArray<double> Gs;
				Gs.SetNum(N + 1);
				for (int32 k = 0; k <= N; ++k) Gs[k] = Opt.Ground->At(Curve[k].X, Curve[k].Y);
				const double G0 = Gs[0], G1 = Gs[N];
				for (int32 Sm = 0; Sm < 3; ++Sm)
				{
					TArray<double> Next2 = Gs;
					for (int32 k = 1; k < N; ++k) Next2[k] = 0.25 * Gs[k - 1] + 0.5 * Gs[k] + 0.25 * Gs[k + 1];
					Gs = MoveTemp(Next2);
				}
				const double Off0 = E.P.Z - G0, Off1 = Foot.Z - G1;
				TArray<FVector3d> Follow = Curve;
				double MaxG = 0.0;
				for (int32 k = 0; k <= N; ++k)
				{
					Follow[k].Z = Gs[k] + Off0 + (Off1 - Off0) * (static_cast<double>(k) / N);
					if (k > 0) MaxG = FMath::Max(MaxG, FMath::Abs(Follow[k].Z - Follow[k - 1].Z) / FMath::Max(FVector2d::Distance(HtsXy(Follow[k]), HtsXy(Follow[k - 1])), 0.5));
				}
				if (MaxG <= 1.25 * FMath::Max(C.GradeLimit, Opt.MaxGrade[FMath::Clamp(E.Cls, 0, 5)])) Curve = MoveTemp(Follow);          // too steep for its class: the straight ramp stays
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
						if (Ta2 > 0.0 && Ta2 < 1.0 && Tb2 > 0.0 && Tb2 < 1.0 && (Opt.bRefuseAnyCrossing || FMath::Abs(R.Pts[Sr.Seg].Z - Curve[k].Z) < 4.0)) { bCross = true; break; }
					}
				}
			}
			if (!bCross && Opt.bRefuseAnyCrossing && Opt.Water)
			{
				// the late pass: a link over a river or into a lake would need a deck of its own and the water step has run already
				double Lx0 = 1e30, Ly0 = 1e30, Lx1 = -1e30, Ly1 = -1e30;
				for (const FVector3d& Q : Curve) { Lx0 = FMath::Min(Lx0, Q.X); Ly0 = FMath::Min(Ly0, Q.Y); Lx1 = FMath::Max(Lx1, Q.X); Ly1 = FMath::Max(Ly1, Q.Y); }
				for (const FHtsCarveRiver& Rv : Opt.Water->Rivers)
				{
					const double Hw = 0.5 * Rv.Width + 2.0;
					for (int32 q = 0; q + 1 < Rv.Pts.Num() && !bCross; ++q)
					{
						const FVector3d &P0 = Rv.Pts[q], &P1 = Rv.Pts[q + 1];
						if (FMath::Max(P0.X, P1.X) + Hw < Lx0 || FMath::Min(P0.X, P1.X) - Hw > Lx1 || FMath::Max(P0.Y, P1.Y) + Hw < Ly0 || FMath::Min(P0.Y, P1.Y) - Hw > Ly1) continue;
						for (int32 k = 0; k + 1 < Curve.Num() && !bCross; ++k)
						{
							const FVector2d C0 = HtsXy(Curve[k]), C1 = HtsXy(Curve[k + 1]);
							const FVector2d D1 = HtsXy(P1) - HtsXy(P0), D2 = C1 - C0;
							const double Den = Cross2(D1, D2);
							if (FMath::Abs(Den) < 1e-9) continue;
							const double Ta2 = Cross2(C0 - HtsXy(P0), D2) / Den, Tb2 = Cross2(C0 - HtsXy(P0), D1) / Den;
							if (Ta2 > 0.0 && Ta2 < 1.0 && Tb2 > 0.0 && Tb2 < 1.0) bCross = true;
						}
						// a link that starts or runs inside the water (the end of a road whose deck was removed lies in the river margin) needs a deck as much as one that crosses it
						for (int32 k = 0; k < Curve.Num() && !bCross; ++k)
						{
							const FVector2d Qp = HtsXy(Curve[k]), Wa = HtsXy(P0), We = HtsXy(P1) - Wa;
							const double Wl2 = We.X * We.X + We.Y * We.Y;
							const double Wt = Wl2 < 1e-9 ? 0.0 : FMath::Clamp(((Qp.X - Wa.X) * We.X + (Qp.Y - Wa.Y) * We.Y) / Wl2, 0.0, 1.0);
							if (FVector2d::Distance(Qp, Wa + We * Wt) < 0.5 * Rv.Width) bCross = true;
						}
					}
					if (bCross) break;
				}
				for (const FHtsCarveLake& Lk : Opt.Water->Lakes)
				{
					if (bCross) break;
					if (Lk.Pts.Num() < 3) continue;
					double Mx0 = 1e30, My0 = 1e30, Mx1 = -1e30, My1 = -1e30;
					for (const FVector2d& Q : Lk.Pts) { Mx0 = FMath::Min(Mx0, Q.X); My0 = FMath::Min(My0, Q.Y); Mx1 = FMath::Max(Mx1, Q.X); My1 = FMath::Max(My1, Q.Y); }
					if (Mx1 < Lx0 || Mx0 > Lx1 || My1 < Ly0 || My0 > Ly1) continue;
					for (const FVector3d& Q : Curve)
					{
						bool bIn = false;
						for (int32 i = 0, j = Lk.Pts.Num() - 1; i < Lk.Pts.Num(); j = i++)
						{
							if (((Lk.Pts[i].Y > Q.Y) != (Lk.Pts[j].Y > Q.Y)) && (Q.X < (Lk.Pts[j].X - Lk.Pts[i].X) * (Q.Y - Lk.Pts[i].Y) / (Lk.Pts[j].Y - Lk.Pts[i].Y + 1e-12) + Lk.Pts[i].X)) bIn = !bIn;
						}
						if (bIn) { bCross = true; break; }
					}
				}
			}
			if (bCross)
			{
				++Stats.Crossed;
				FHtsEndNote Nt;
				Nt.Uid = Out.Roads[E.Road].Uid; Nt.Side = E.Side; Nt.Pos = E.P; Nt.Cls = E.Cls;
				Nt.Reason = FString::Printf(TEXT("the link to road %d (%.0f m) would cross another road"), Out.Roads[C.Target].Uid, Lc);
				NoteMap.Add(static_cast<int64>(Nt.Uid) * 2 + Nt.Side, Nt);
				continue;
			}
			// ... and it must not run over or beside another road with a height between them that the carve cannot hold (the fill face of the upper road needs about its height difference in plan)
			bool bClose = false;
			for (int32 k = 0; k <= N && !bClose; ++k)
			{
				const FVector3d& Cp = Curve[k];
				const int32 Gx = FMath::FloorToInt(Cp.X / GS), Gy = FMath::FloorToInt(Cp.Y / GS);
				for (int32 dx = -2; dx <= 2 && !bClose; ++dx) for (int32 dy = -2; dy <= 2 && !bClose; ++dy)
				{
					const TArray<FSegRef>* L = SegGrid.Find(CellKey2(Gx + dx, Gy + dy));
					if (!L) continue;
					for (const FSegRef& Sr : *L)
					{
						const FHtsRoad& R = Out.Roads[Sr.Road];
						if (Sr.Seg + 1 >= R.Pts.Num()) continue;
						if ((Sr.Road == E.Road && FVector2d::Distance(HtsXy(Cp), HtsXy(E.P)) < 14.0) || (Sr.Road == C.Target && FVector2d::Distance(HtsXy(Cp), HtsXy(Foot)) < 14.0)) continue;
						const FVector3d &A = R.Pts[Sr.Seg], &B = R.Pts[Sr.Seg + 1];
						const FVector2d AB = HtsXy(B) - HtsXy(A);
						const double L2 = AB.X * AB.X + AB.Y * AB.Y;
						const double Tt = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(HtsXy(Cp) - HtsXy(A), AB) / L2, 0.0, 1.0) : 0.0;
						const double D = FVector2d::Distance(HtsXy(A) + AB * Tt, HtsXy(Cp));
						const double Dz = FMath::Abs(Cp.Z - (A.Z + (B.Z - A.Z) * Tt));
						const double Soft = Sr.Road == C.Target ? (E.Cls <= 2 || C.bSameRef ? 0.5 : 0.8) : (E.Cls <= 2 || C.bSameRef ? 0.7 : 1.0);
						const double Need = (0.5 * R.Width + 0.5 * Out.Roads[E.Road].Width + 3.0 + FMath::Min(Dz, 15.0)) * Soft;        // the link of a highway may lie closer to another road than a link of a lane: a main road that ends in the open is worse than a carve that buries an edge here and there; a link that merges into the road it passes (the target) comes at a shallow angle by nature
						if (D < Need && Dz > 1.0) { bClose = true; FHtsEndNote Nt; Nt.Uid = Out.Roads[E.Road].Uid; Nt.Side = E.Side; Nt.Pos = E.P; Nt.Cls = E.Cls; Nt.Reason = FString::Printf(TEXT("the link to road %d (%.0f m) would lie %.0f m from road %d in plan and %.0f m above or under it: the carve cannot hold both"), Out.Roads[C.Target].Uid, Lc, D, R.Uid, Dz); NoteMap.Add(static_cast<int64>(Nt.Uid) * 2 + Nt.Side, Nt); break; }
					}
				}
			}
			if (bClose) { ++Stats.Crossed; continue; }
			FVector3d Join = Foot;
			if (!bEndJoin) Join = SplitRoadAt(Out, C.Target, S, NextUid);
			Curve.Last() = Join;
			if (E.bDeck)
			{
				// a bridge or tunnel is never lengthened: its link is a plain road of the same class that starts exactly at the end of the deck (the node of the two becomes the abutment or the portal)
				FHtsRoad Piece = Out.Roads[E.Road];
				NoteMap.Remove(static_cast<int64>(Piece.Uid) * 2 + E.Side);
				Piece.Uid = NextUid++;
				Piece.bBridge = false; Piece.bTunnel = false; Piece.bRoundabout = false; Piece.bDual = false;
				Piece.Structure.Reset();
				Piece.Pts = Curve;
				Piece.RealMetres = Lc * 19.0;
				Piece.OneWayDir = static_cast<int8>(Piece.OneWayDir * (E.Side == 1 ? 1 : -1));      // the link runs away from the deck end: with the deck's points at the last end, against them at the first
				Piece.WayId = 0; Piece.WayOff = 0.0; Piece.WayDir = 1; Piece.MaxWeightT = 0.0f; Piece.MaxHeightM = 0.0f; Piece.bMade = true;
				Out.Roads.Add(MoveTemp(Piece));
				++Stats.DeckLinked;
			}
			else
			{
				FHtsRoad& From = Out.Roads[E.Road];
				if (E.Side == 1) { for (int32 k = 1; k <= N; ++k) From.Pts.Add(Curve[k]); }
				else { for (int32 k = 1; k <= N; ++k) From.Pts.Insert(Curve[k], 0); }
				From.RealMetres += Lc * 19.0;
				NoteMap.Remove(static_cast<int64>(From.Uid) * 2 + E.Side);
			}
			UsedTarget.Add(C.Target);
			UsedFrom.Add(E.Road);
			if (C.bRelaxed) ++Stats.RefLinked;
			++Stats.Linked;
			Stats.Metres += Lc;
			++Applied;
		}
		Out.Reindex();
		if (Applied == 0) break;
	}
	Stats.Notes.Reset();
	for (const TPair<int64, FHtsEndNote>& KV : NoteMap) Stats.Notes.Add(KV.Value);
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: link free ends: %s"), *Stats.ToString());
}

void HtsNetworkOps::LinkSameRefEnds(const FHtsRoadNetwork& In, const FHtsRefLinkOptions& Opt, FHtsRoadNetwork& Out, FHtsRefLinkStats& Stats)
{
	Stats = FHtsRefLinkStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled) return;
	TSet<int64> Armed;
	for (const FHtsJunction& J : Out.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	const double GE = 8.0;
	TMap<FIntPoint, TArray<int32>> EndGrid;                                 // every road end: a free end that touches another end is no free end
	for (int32 r = 0; r < Out.Roads.Num(); ++r)
	{
		if (Out.Roads[r].Pts.Num() < 2) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			const FVector3d& P = k == 0 ? Out.Roads[r].Pts[0] : Out.Roads[r].Pts.Last();
			EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / GE), FMath::FloorToInt(P.Y / GE))).Add(r * 2 + k);
		}
	}
	struct FRefEnd { int32 Road; int32 Side; FVector3d P; FVector2d Dir; FString Ref; };
	TArray<FRefEnd> Ends;
	for (int32 r = 0; r < Out.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Out.Roads[r];
		if (R.Pts.Num() < 2 || IsDeck(R) || R.Cls > 2 || R.Ref.IsEmpty()) continue;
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
			Ends.Add({ r, k, P, OutwardDir(R, k), NormRefKey(R.Ref) });
		}
	}
	Stats.FreeEnds = Ends.Num();
	if (Ends.Num() < 2) return;
	const double GS = 64.0;
	TMap<uint64, TArray<int32>> Grid;
	for (int32 i = 0; i < Ends.Num(); ++i) Grid.FindOrAdd(CellKey2(FMath::FloorToInt(Ends[i].P.X / GS), FMath::FloorToInt(Ends[i].P.Y / GS))).Add(i);
	struct FPair { double Score; int32 A, B; };
	TArray<FPair> Pairs;
	TSet<int32> HadPartner;
	const int32 Span = FMath::CeilToInt(Opt.ReachM / GS);
	for (int32 i = 0; i < Ends.Num(); ++i)
	{
		const FRefEnd& A = Ends[i];
		for (int32 dx = -Span; dx <= Span; ++dx) for (int32 dy = -Span; dy <= Span; ++dy)
		{
			const TArray<int32>* L = Grid.Find(CellKey2(FMath::FloorToInt(A.P.X / GS) + dx, FMath::FloorToInt(A.P.Y / GS) + dy));
			if (!L) continue;
			for (int32 j : *L)
			{
				if (j <= i) continue;
				const FRefEnd& B = Ends[j];
				if (A.Road == B.Road || A.Ref != B.Ref) continue;
				const double D = FVector2d::Distance(HtsXy(A.P), HtsXy(B.P));
				if (D < 2.5 || D > Opt.ReachM) continue;
				HadPartner.Add(i); HadPartner.Add(j);
				const FVector2d V = (HtsXy(B.P) - HtsXy(A.P)) / D;
				const double AngA = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(A.Dir, V), -1.0, 1.0)));
				const double AngB = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(B.Dir, -V), -1.0, 1.0)));
				if (D > 8.0 && (AngA > Opt.MaxAngleDeg || AngB > Opt.MaxAngleDeg)) { ++Stats.BadAngle; continue; }
				const double Grade = FMath::Abs(A.P.Z - B.P.Z) / FMath::Max(D, 3.0);
				if (Grade > Opt.MaxGrade) { ++Stats.TooSteep; continue; }
				Pairs.Add({ D + 0.10 * (AngA + AngB) + 100.0 * Grade, i, j });
			}
		}
	}
	Stats.NoPartner = Ends.Num() - HadPartner.Num();
	Pairs.Sort([](const FPair& A, const FPair& B) { return A.Score < B.Score; });
	// segments of every road: a link that passes another road at a very different height is refused
	const double SG = 16.0;
	TMap<uint64, TArray<FSegRef>> SegGrid;
	for (int32 r = 0; r < Out.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Out.Roads[r];
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / SG), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / SG);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / SG), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / SG);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) SegGrid.FindOrAdd(CellKey2(X, Y)).Add({ r, i });
		}
	}
	TSet<int32> Used;
	for (const FPair& Pr : Pairs)
	{
		if (Used.Contains(Pr.A) || Used.Contains(Pr.B)) continue;
		const FRefEnd &A = Ends[Pr.A], &B = Ends[Pr.B];
		if (A.Road == B.Road) continue;
		const double Lc = FVector2d::Distance(HtsXy(A.P), HtsXy(B.P));
		TArray<FVector3d> Curve;
		const int32 N = FMath::Max(3, FMath::CeilToInt(Lc / 4.0));
		const FVector2d Ta = A.Dir * (0.9 * Lc), Tb = -B.Dir * (0.9 * Lc);
		for (int32 k = 0; k <= N; ++k)
		{
			const double t = static_cast<double>(k) / N, t2 = t * t, t3 = t2 * t;
			const double H00 = 2.0 * t3 - 3.0 * t2 + 1.0, H10 = t3 - 2.0 * t2 + t, H01 = -2.0 * t3 + 3.0 * t2, H11 = t3 - t2;
			const FVector2d Q = H00 * HtsXy(A.P) + H10 * Ta + H01 * HtsXy(B.P) + H11 * Tb;
			Curve.Add(FVector3d(Q.X, Q.Y, A.P.Z + (B.P.Z - A.P.Z) * t));
		}
		if (Opt.Ground && Opt.Ground->IsValid() && N >= 3)                        // follow the lie of the land between the two end heights (smoothed over about 24 m), as the side links do
		{
			TArray<double> Gs;
			Gs.SetNum(N + 1);
			for (int32 k = 0; k <= N; ++k) Gs[k] = Opt.Ground->At(Curve[k].X, Curve[k].Y);
			const double G0 = Gs[0], G1 = Gs[N];
			for (int32 Sm = 0; Sm < 3; ++Sm)
			{
				TArray<double> Next2 = Gs;
				for (int32 k = 1; k < N; ++k) Next2[k] = 0.25 * Gs[k - 1] + 0.5 * Gs[k] + 0.25 * Gs[k + 1];
				Gs = MoveTemp(Next2);
			}
			const double Off0 = A.P.Z - G0, Off1 = B.P.Z - G1;
			TArray<FVector3d> Follow = Curve;
			double MaxG = 0.0;
			for (int32 k = 0; k <= N; ++k)
			{
				Follow[k].Z = Gs[k] + Off0 + (Off1 - Off0) * (static_cast<double>(k) / N);
				if (k > 0) MaxG = FMath::Max(MaxG, FMath::Abs(Follow[k].Z - Follow[k - 1].Z) / FMath::Max(FVector2d::Distance(HtsXy(Follow[k]), HtsXy(Follow[k - 1])), 0.5));
			}
			if (MaxG <= 1.25 * Opt.MaxGrade) Curve = MoveTemp(Follow);
		}
		bool bConflict = false;
		for (int32 k = 1; k < N && !bConflict; ++k)
		{
			const FVector3d& Cp = Curve[k];
			const int32 Gx = FMath::FloorToInt(Cp.X / SG), Gy = FMath::FloorToInt(Cp.Y / SG);
			for (int32 dx = -1; dx <= 1 && !bConflict; ++dx) for (int32 dy = -1; dy <= 1 && !bConflict; ++dy)
			{
				const TArray<FSegRef>* L = SegGrid.Find(CellKey2(Gx + dx, Gy + dy));
				if (!L) continue;
				for (const FSegRef& Sr : *L)
				{
					if (Sr.Road == A.Road || Sr.Road == B.Road) continue;
					const FHtsRoad& R = Out.Roads[Sr.Road];
					if (Sr.Seg + 1 >= R.Pts.Num()) continue;
					const FVector3d &P0 = R.Pts[Sr.Seg], &P1 = R.Pts[Sr.Seg + 1];
					const FVector2d AB = HtsXy(P1) - HtsXy(P0);
					const double L2 = AB.X * AB.X + AB.Y * AB.Y;
					const double Tt = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(HtsXy(Cp) - HtsXy(P0), AB) / L2, 0.0, 1.0) : 0.0;
					const double D = FVector2d::Distance(HtsXy(P0) + AB * Tt, HtsXy(Cp));
					if (D < 0.5 * R.Width + 6.0 && FMath::Abs(Cp.Z - (P0.Z + (P1.Z - P0.Z) * Tt)) > Opt.MaxLevelGapM) { bConflict = true; break; }
				}
			}
		}
		if (bConflict) { ++Stats.LevelConflict; continue; }
		Curve.Last() = B.P;
		FHtsRoad& From = Out.Roads[A.Road];
		if (A.Side == 1) { for (int32 k = 1; k <= N; ++k) From.Pts.Add(Curve[k]); }
		else { for (int32 k = 1; k <= N; ++k) From.Pts.Insert(Curve[k], 0); }
		From.RealMetres += Lc * 19.0;
		Used.Add(Pr.A); Used.Add(Pr.B);
		++Stats.Linked;
		Stats.Metres += Lc;
	}
	Out.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: link broken highways: %s"), *Stats.ToString());
}

int32 HtsNetworkOps::WidenRoads(FHtsRoadNetwork& Net, const FHtsWidthOptions& Opt)
{
	int32 N = 0;
	if (!Opt.bEnabled) return 0;
	for (FHtsRoad& R : Net.Roads)
	{
		if (R.bDual) continue;                                              // a merged dual carriageway is already two roads wide
		const double Want = Opt.WantM(R.Cls);
		if (R.Width < Want - 1e-6) { R.Width = Want; ++N; }
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: widths: %d roads widened to the class minimum (slider %.2f, +%.2f m: %.2f / %.2f / %.2f / %.2f / %.2f / %.2f m)"), N, Opt.Scale, Opt.ExtraM, Opt.WantM(0), Opt.WantM(1), Opt.WantM(2), Opt.WantM(3), Opt.WantM(4), Opt.WantM(5));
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
	auto MeetAt = [&](int32 Ra, int32 Rb, double X, double Y)
	{
		const int32 UidA = Out.Roads[Ra].Uid, UidB = Out.Roads[Rb].Uid;
		const int32 Gx = FMath::FloorToInt(X / 40.0), Gy = FMath::FloorToInt(Y / 40.0);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* L = JGrid.Find(CellKey2(Gx + dx, Gy + dy));
			if (!L) continue;
			for (int32 j : *L)
			{
				const FHtsJunction& Jn = Out.Junctions[j];
				if (FVector2d::Distance(FVector2d(Jn.X, Jn.Y), FVector2d(X, Y)) >= Opt.JunctionM + Jn.R * 0.5) continue;
				bool bA = false, bB = false;
				for (const FHtsJunctionArm& Arm : Jn.Arms) { if (Arm.Uid == UidA) bA = true; if (Arm.Uid == UidB) bB = true; }
				if (bA && bB) return true;
			}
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
					if (MeetAt(r, b.Road, a.X, a.Y) || MeetAt(r, b.Road, b.X, b.Y)) continue;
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
		Rg.RemoveAll([&](const FRange& X) { const bool bWhole = X.S0 <= 0.5 && X.S1 >= Len - 0.5; return X.S1 - X.S0 < (bWhole ? 6.0 : Opt.MinDeckM); });
	}
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	const int32 NOld = Out.Roads.Num();
	TSet<int64> ArmedEnds;
	for (const FHtsJunction& J : Out.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) ArmedEnds.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	TSet<int32> DropUid;
	for (int32 r = 0; r < NOld; ++r)
	{
		if (Ranges[r].Num() == 0) continue;
		++Stats.Flagged;
		// a dead-end minor road whose free end lies over another road: a bridge would end in the air, so the tail is cut off (the road ends before the overpass and gets its turning area)
		if (Out.Roads[r].Cls >= 3 && Ranges[r].Num() == 1)
		{
			const FRange X = Ranges[r][0];
			const int32 Uid = Out.Roads[r].Uid;
			const double Len0 = Len2D(Out.Roads[r].Pts);
			const bool bStartFree = X.S0 <= 0.5 && !ArmedEnds.Contains(static_cast<int64>(Uid) * 2 + 0);
			const bool bEndFree = X.S1 >= Len0 - 0.5 && !ArmedEnds.Contains(static_cast<int64>(Uid) * 2 + 1);
			if (bStartFree || bEndFree)
			{
				const double Keep = (bStartFree && bEndFree) ? 0.0 : (bStartFree ? Len0 - X.S1 : X.S0);
				++Stats.TailsCut;
				if (Keep < 12.0) { DropUid.Add(Uid); continue; }
				if (bEndFree) { SplitRoadAt(Out, r, X.S0, NextUid); DropUid.Add(Out.Roads.Last().Uid); }      // the new piece is the tail
				else { SplitRoadAt(Out, r, X.S1, NextUid); DropUid.Add(Uid); }                                 // the old road is the tail, the new piece goes on
				continue;
			}
		}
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
	if (DropUid.Num() > 0)
	{
		TArray<FHtsRoad> KeepRoads;
		KeepRoads.Reserve(Out.Roads.Num());
		for (FHtsRoad& R : Out.Roads) { if (!DropUid.Contains(R.Uid)) KeepRoads.Add(MoveTemp(R)); }
		Out.Roads = MoveTemp(KeepRoads);
		TArray<FHtsJunction> Js;
		for (const FHtsJunction& J : Out.Junctions)
		{
			FHtsJunction K = J;
			K.Arms.Reset(); K.Ends.Reset();
			for (const FHtsJunctionArm& A : J.Arms) { if (!DropUid.Contains(A.Uid)) K.Arms.Add(A); }
			if (K.Arms.Num() >= 1) Js.Add(MoveTemp(K));
		}
		Out.Junctions = MoveTemp(Js);
	}
	Out.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: stacked legs: %s"), *Stats.ToString());
}

void HtsNetworkOps::BridgeDeepFills(const FHtsRoadNetwork& In, const FHtsHeightField& Natural, const FHtsFillOptions& Opt, FHtsRoadNetwork& Out, FHtsFillStats& Stats)
{
	Stats = FHtsFillStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled || !Natural.IsValid()) return;
	struct FRange { double S0, S1; };
	const int32 NOld = Out.Roads.Num();
	TSet<int64> ArmedEnds;
	for (const FHtsJunction& J : Out.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) ArmedEnds.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	TArray<TArray<FRange>> Ranges;
	Ranges.SetNum(NOld);
	for (int32 r = 0; r < NOld; ++r)
	{
		const FHtsRoad& R = Out.Roads[r];
		if (IsDeck(R) || R.Pts.Num() < 2) continue;
		const double Len = Len2D(R.Pts);
		if (Len < Opt.MinDeckM) continue;
		const double Limit = R.Cls >= 4 ? Opt.FillMinorM : Opt.FillM;
		TArray<double> S;
		TArray<uint8> Flag;
		double Acc = 0.0, Next = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			while (Next <= Acc + L && L > 1e-6)
			{
				const FVector3d Q = A + (B - A) * ((Next - Acc) / L);
				S.Add(Next);
				Flag.Add((Q.Z - Natural.At(Q.X, Q.Y)) > Limit ? 1 : 0);
				Next += 2.0;
			}
			Acc += L;
		}
		TArray<FRange>& Rg = Ranges[r];
		int32 q = 0;
		while (q < Flag.Num())
		{
			if (!Flag[q]) { ++q; continue; }
			int32 q1 = q;
			while (q1 + 1 < Flag.Num() && Flag[q1 + 1]) ++q1;
			const FRange Cur{ S[q], S[q1] };
			q = q1 + 1;
			if (Cur.S1 - Cur.S0 + 2.0 < Opt.MinRunM) continue;
			if (Rg.Num() > 0 && Cur.S0 - Rg.Last().S1 < 2.0 * Opt.PadM + Opt.MergeGapM) Rg.Last().S1 = Cur.S1;
			else Rg.Add(Cur);
		}
		for (FRange& X : Rg)
		{
			X.S0 = FMath::Max(0.0, X.S0 - Opt.PadM); X.S1 = FMath::Min(Len, X.S1 + Opt.PadM);
			if (X.S0 < 5.0) X.S0 = 0.0;
			if (X.S1 > Len - 5.0) X.S1 = Len;
			if (R.Cls < 3)       // a main road that ends in the open keeps its last 10 m on the ground (a bridge would end in the air)
			{
				if (X.S0 <= 0.5 && !ArmedEnds.Contains(static_cast<int64>(R.Uid) * 2 + 0)) X.S0 = 10.0;
				if (X.S1 >= Len - 0.5 && !ArmedEnds.Contains(static_cast<int64>(R.Uid) * 2 + 1)) X.S1 = Len - 10.0;
			}
		}
		Rg.RemoveAll([&](const FRange& X) { return X.S1 - X.S0 < Opt.MinDeckM; });
	}
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	TSet<int32> DropUid;
	for (int32 r = 0; r < NOld; ++r)
	{
		if (Ranges[r].Num() == 0) continue;
		++Stats.Roads;
		if (Out.Roads[r].Cls >= 3 && Ranges[r].Num() == 1)
		{
			const FRange X = Ranges[r][0];
			const int32 Uid = Out.Roads[r].Uid;
			const double Len0 = Len2D(Out.Roads[r].Pts);
			const bool bStartFree = X.S0 <= 0.5 && !ArmedEnds.Contains(static_cast<int64>(Uid) * 2 + 0);
			const bool bEndFree = X.S1 >= Len0 - 0.5 && !ArmedEnds.Contains(static_cast<int64>(Uid) * 2 + 1);
			if (bStartFree || bEndFree)
			{
				const double Keep = (bStartFree && bEndFree) ? 0.0 : (bStartFree ? Len0 - X.S1 : X.S0);
				++Stats.TailsCut;
				if (Keep < Opt.MinKeepM) { DropUid.Add(Uid); continue; }
				if (bEndFree) { SplitRoadAt(Out, r, X.S0, NextUid); DropUid.Add(Out.Roads.Last().Uid); }
				else { SplitRoadAt(Out, r, X.S1, NextUid); DropUid.Add(Uid); }
				continue;
			}
		}
		for (int32 k = Ranges[r].Num() - 1; k >= 0; --k)                    // from the far end so that the arclengths of the earlier stretches stay valid
		{
			const FRange X = Ranges[r][k];
			const double Len = Len2D(Out.Roads[r].Pts);
			if (X.S1 < Len - 0.5) SplitRoadAt(Out, r, X.S1, NextUid);
			int32 DeckIdx = r;
			if (X.S0 > 0.5) { SplitRoadAt(Out, r, X.S0, NextUid); DeckIdx = Out.Roads.Num() - 1; }
			FHtsRoad& D = Out.Roads[DeckIdx];
			D.bBridge = true;
			D.Structure = TEXT("viaduct");
			++Stats.Decks;
			Stats.DeckMetres += X.S1 - X.S0;
		}
	}
	if (DropUid.Num() > 0)
	{
		TArray<FHtsRoad> KeepRoads;
		KeepRoads.Reserve(Out.Roads.Num());
		for (FHtsRoad& R : Out.Roads) { if (!DropUid.Contains(R.Uid)) KeepRoads.Add(MoveTemp(R)); }
		Out.Roads = MoveTemp(KeepRoads);
		TArray<FHtsJunction> Js;
		for (const FHtsJunction& J : Out.Junctions)
		{
			FHtsJunction K = J;
			K.Arms.Reset(); K.Ends.Reset();
			for (const FHtsJunctionArm& A : J.Arms) { if (!DropUid.Contains(A.Uid)) K.Arms.Add(A); }
			if (K.Arms.Num() >= 1) Js.Add(MoveTemp(K));
		}
		Out.Junctions = MoveTemp(Js);
	}
	Out.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: deep embankments: %s"), *Stats.ToString());
}

void HtsNetworkOps::RepairGroundConflicts(const FHtsRoadNetwork& In, const FHtsHeightField& Ground, const FHtsGroundRepairOptions& Opt, FHtsRoadNetwork& Out, FHtsGroundRepairStats& Stats)
{
	Stats = FHtsGroundRepairStats();
	Out = In;
	Out.Reindex();
	if (!Opt.bEnabled || !Ground.IsValid()) return;
	TSet<int64> Armed;
	for (const FHtsJunction& J : Out.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	TMap<uint64, TArray<int32>> JGrid;
	for (int32 j = 0; j < Out.Junctions.Num(); ++j) JGrid.FindOrAdd(CellKey2(FMath::FloorToInt(Out.Junctions[j].X / 40.0), FMath::FloorToInt(Out.Junctions[j].Y / 40.0))).Add(j);
	auto NearJunction = [&](double X, double Y)
	{
		const int32 Gx = FMath::FloorToInt(X / 40.0), Gy = FMath::FloorToInt(Y / 40.0);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* L = JGrid.Find(CellKey2(Gx + dx, Gy + dy));
			if (!L) continue;
			for (int32 j : *L) { if (FVector2d::Distance(FVector2d(Out.Junctions[j].X, Out.Junctions[j].Y), FVector2d(X, Y)) < Opt.JunctionM + Out.Junctions[j].R) return true; }
		}
		return false;
	};
	struct FRange { double S0, S1; };
	const int32 NOld = Out.Roads.Num();
	TArray<TArray<FRange>> Decks;
	Decks.SetNum(NOld);
	TArray<double> CutFrom, CutTo;                                         // tail cuts: keep [CutFrom, CutTo] of the road (arclength), -1 = none
	CutFrom.Init(-1.0, NOld); CutTo.Init(-1.0, NOld);
	for (int32 r = 0; r < NOld; ++r)
	{
		const FHtsRoad& R = Out.Roads[r];
		if (IsDeck(R) || R.Pts.Num() < 2) continue;
		const double Len = Len2D(R.Pts);
		if (Len < 12.0) continue;
		TArray<double> S, Fl;
		TArray<FVector3d> Q;
		{
			double Acc = 0.0, Next = 0.0;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
				while (Next <= Acc + L && L > 1e-6)
				{
					const FVector3d P = A + (B - A) * ((Next - Acc) / L);
					S.Add(Next); Q.Add(P); Fl.Add(P.Z - Ground.At(P.X, P.Y));
					Next += 2.0;
				}
				Acc += L;
			}
		}
		const bool bFree0 = !Armed.Contains(static_cast<int64>(R.Uid) * 2), bFree1 = !Armed.Contains(static_cast<int64>(R.Uid) * 2 + 1);
		int32 q = 0;
		TArray<FRange> Runs;
		while (q < S.Num())
		{
			if (Fl[q] <= Opt.FloatM) { ++q; continue; }
			int32 q1 = q;
			while (q1 + 1 < S.Num() && Fl[q1 + 1] > Opt.FloatM) ++q1;
			FRange Cur{ S[q], S[q1] };
			if (Runs.Num() > 0 && Cur.S0 - Runs.Last().S1 < Opt.MergeGapM) Runs.Last().S1 = Cur.S1; else Runs.Add(Cur);
			q = q1 + 1;
		}
		for (const FRange& Run : Runs)
		{
			if (Run.S1 - Run.S0 < Opt.MinRunM) continue;
			bool bNear = false;
			for (int32 k = 0; k < S.Num() && !bNear; ++k) { if (S[k] >= Run.S0 && S[k] <= Run.S1 && NearJunction(Q[k].X, Q[k].Y)) bNear = true; }
			const FVector3d Mid = PointAtDist(R.Pts, 0.5 * (Run.S0 + Run.S1));
			const bool bTail0 = Run.S0 < 3.0, bTail1 = Run.S1 > Len - 3.0;
			FHtsRepairNote Note;
			Note.Uid = R.Uid; Note.Pos = Mid; Note.Metres = Run.S1 - Run.S0;
			if ((bTail0 && !bFree0) || (bTail1 && !bFree1) || bNear)
			{
				++Stats.Left;
				Note.What = TEXT("left");
				Note.Reason = bNear ? TEXT("floats near a junction: the junction surface blends the height there") : TEXT("floats at a road end that is a junction arm");
				Stats.Notes.Add(Note);
				continue;
			}
			if ((bTail0 && bFree0) || (bTail1 && bFree1))
			{
				// the floating tail of a dead end is cut back to where the ground is
				if (bTail0 && bTail1) continue;
				const double KeepFrom = bTail0 ? Run.S1 : 0.0, KeepTo = bTail1 ? Run.S0 : Len;
				if (KeepTo - KeepFrom < Opt.MinKeepM) { CutFrom[r] = 0.0; CutTo[r] = -2.0; }
				else { CutFrom[r] = KeepFrom; CutTo[r] = KeepTo; }
				Note.What = TEXT("tail cut");
				Note.Reason = FString::Printf(TEXT("dead end %.0f m over a drop (up to %.0f m above the ground): cut back to where the ground is"), Run.S1 - Run.S0, Ground.At(Mid.X, Mid.Y) > 0.0 ? Mid.Z - Ground.At(Mid.X, Mid.Y) : 0.0);
				Stats.Notes.Add(Note);
				continue;
			}
			double S0 = FMath::Max(0.0, Run.S0 - Opt.PadM), S1 = FMath::Min(Len, Run.S1 + Opt.PadM);
			if (S1 - S0 < Opt.MinDeckM)
			{
				const double Extra = 0.5 * (Opt.MinDeckM - (S1 - S0));
				S0 = FMath::Max(0.0, S0 - Extra); S1 = FMath::Min(Len, S1 + Extra);
			}
			if (S0 < 5.0) S0 = 0.0;
			if (S1 > Len - 5.0) S1 = Len;
			if (S1 - S0 < 12.0) continue;
			Decks[r].Add({ S0, S1 });
			Note.What = TEXT("viaduct");
			Note.Reason = FString::Printf(TEXT("%.0f m of road float up to %.0f m above the carved ground (the fill face cannot reach the natural slope): a viaduct deck of %.0f m"), Run.S1 - Run.S0, Mid.Z - Ground.At(Mid.X, Mid.Y), S1 - S0);
			Stats.Notes.Add(Note);
		}
	}
	// tail cuts first (they only shorten a road), then the decks
	TSet<int32> DropIdx;
	for (int32 r = 0; r < NOld; ++r)
	{
		if (CutTo[r] == -1.0 && CutFrom[r] == -1.0) continue;
		FHtsRoad& R = Out.Roads[r];
		if (CutTo[r] == -2.0) { DropIdx.Add(r); ++Stats.Dropped; continue; }
		const double Len = Len2D(R.Pts);
		TArray<FVector3d> P;
		P.Add(PointAtDist(R.Pts, CutFrom[r]));
		double Acc = 0.0;
		for (int32 i = 1; i < R.Pts.Num(); ++i)
		{
			Acc += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i - 1]));
			if (Acc > CutFrom[r] + 0.05 && Acc < CutTo[r] - 0.05) P.Add(R.Pts[i]);
		}
		P.Add(PointAtDist(R.Pts, CutTo[r]));
		Stats.TrimmedMetres += Len - (CutTo[r] - CutFrom[r]);
		if (R.WayId != 0) R.WayOff += R.WayDir * R.RealMetres * (CutFrom[r] / FMath::Max(Len, 1e-9));       // the road now starts this far further along its way
		R.RealMetres *= (CutTo[r] - CutFrom[r]) / FMath::Max(Len, 1e-9);
		R.Pts = P;
		++Stats.Trimmed;
	}
	int32 NextUid = 0;
	for (const FHtsRoad& R : Out.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	for (int32 r = 0; r < NOld; ++r)
	{
		if (Decks[r].Num() == 0 || DropIdx.Contains(r) || CutFrom[r] > -0.5) continue;           // a road that was cut is left alone this round
		for (int32 k = Decks[r].Num() - 1; k >= 0; --k)
		{
			const FRange X = Decks[r][k];
			const double Len = Len2D(Out.Roads[r].Pts);
			if (X.S1 < Len - 0.5) SplitRoadAt(Out, r, X.S1, NextUid);
			int32 DeckIdx = r;
			if (X.S0 > 0.5) { SplitRoadAt(Out, r, X.S0, NextUid); DeckIdx = Out.Roads.Num() - 1; }
			FHtsRoad& D = Out.Roads[DeckIdx];
			D.bBridge = true;
			D.Structure = TEXT("viaduct");
			++Stats.Decks;
			Stats.DeckMetres += X.S1 - X.S0;
		}
	}
	if (DropIdx.Num() > 0)
	{
		TSet<int32> DroppedUid;
		FHtsRoadNetwork Next;
		for (int32 r = 0; r < Out.Roads.Num(); ++r) { if (DropIdx.Contains(r)) DroppedUid.Add(Out.Roads[r].Uid); else Next.Roads.Add(Out.Roads[r]); }
		Next.Reindex();
		for (const FHtsJunction& J : Out.Junctions)
		{
			FHtsJunction K = J;
			K.Arms.Reset(); K.Ends.Reset();
			for (const FHtsJunctionArm& A : J.Arms) { if (!DroppedUid.Contains(A.Uid)) K.Arms.Add(A); }
			if (K.Arms.Num() >= 2) Next.Junctions.Add(MoveTemp(K));
		}
		Out = MoveTemp(Next);
	}
	Out.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: ground repair: %s"), *Stats.ToString());
}

namespace
{
	struct FWaterCross
	{
		double Sc = 0.0;                 // arclength of the crossing centre
		double Hw = 0.0;                 // half the water width
		double Zw = 0.0;                 // water level
	};

	/** Vertices every MaxStep metres at most (heights interpolated): a deck that is lifted over the water needs vertices where it bends. */
	void ResampleMax(TArray<FVector3d>& P, double MaxStep)
	{
		if (P.Num() < 2) return;
		TArray<FVector3d> Out;
		Out.Add(P[0]);
		for (int32 i = 1; i < P.Num(); ++i)
		{
			const double L = FVector2d::Distance(HtsXy(P[i - 1]), HtsXy(P[i]));
			const int32 N = FMath::Max(1, FMath::CeilToInt(L / MaxStep));
			for (int32 k = 1; k <= N; ++k) Out.Add(k == N ? P[i] : P[i - 1] + (P[i] - P[i - 1]) * (static_cast<double>(k) / N));
		}
		P = MoveTemp(Out);
	}

	bool InPolygon(const TArray<FVector2d>& Poly, double X, double Y)
	{
		bool bIn = false;
		for (int32 a = 0, b = Poly.Num() - 1; a < Poly.Num(); b = a++)
		{
			if ((Poly[a].Y > Y) != (Poly[b].Y > Y) && X < (Poly[b].X - Poly[a].X) * (Y - Poly[a].Y) / (Poly[b].Y - Poly[a].Y) + Poly[a].X) bIn = !bIn;
		}
		return bIn;
	}
}

int32 HtsNetworkOps::DropMicroRoads(FHtsRoadNetwork& Net)
{
	TSet<int32> Bad;
	for (const FHtsRoad& R : Net.Roads) { if (R.Pts.Num() < 2 || R.Length() < 1.0) Bad.Add(R.Uid); }
	if (Bad.Num() == 0) return 0;
	FHtsRoadNetwork Next;
	for (const FHtsRoad& R : Net.Roads) { if (!Bad.Contains(R.Uid)) Next.Roads.Add(R); }
	Next.Reindex();
	for (const FHtsJunction& J : Net.Junctions)
	{
		FHtsJunction K = J;
		K.Arms.Reset();
		K.Ends.Reset();
		for (const FHtsJunctionArm& A : J.Arms) { if (!Bad.Contains(A.Uid)) K.Arms.Add(A); }
		if (K.Arms.Num() >= 2 || (K.bDeadEnd && K.Arms.Num() >= 1)) Next.Junctions.Add(MoveTemp(K));
	}
	const int32 N = Bad.Num();
	Net = MoveTemp(Next);
	return N;
}

int32 HtsNetworkOps::MarkWaterCrossings(FHtsRoadNetwork& Net, const FHtsCarveInputs& Water, double* OutMetres)
{
	constexpr double MarginM = 12.0;       // deck beyond the water edge on each side
	const double WaterWindowUpM = HtsWaterWindowUpM;   // a road that crosses a river at most this far over the water gets a deck
	constexpr double ClearM = 1.5;         // the deck rides this high over the water
	constexpr double RampGrade = 0.12;     // the lift falls away with this grade beyond the water edge
	struct FRange { double S0, S1; };
	const int32 NOld = Net.Roads.Num();
	TArray<TArray<FWaterCross>> Cross;
	Cross.SetNum(NOld);
	TMap<uint64, TArray<TPair<int32, int32>>> RGrid;
	for (int32 r = 0; r < NOld; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		if (IsDeck(R)) continue;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / 32.0);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) RGrid.FindOrAdd(CellKey2(X, Y)).Add(TPair<int32, int32>(r, i));
		}
	}
	auto ArcAt = [&](int32 r, int32 Seg, double T)
	{
		const FHtsRoad& R = Net.Roads[r];
		double A = 0.0;
		for (int32 i = 0; i < Seg; ++i) A += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
		return A + T * FVector2d::Distance(HtsXy(R.Pts[Seg]), HtsXy(R.Pts[Seg + 1]));
	};
	// ---- rivers: where a road crosses the course of a river at about the water level
	for (const FHtsCarveRiver& Rv : Water.Rivers)
	{
		for (int32 s = 0; s + 1 < Rv.Pts.Num(); ++s)
		{
			const FVector3d &P0 = Rv.Pts[s], &P1 = Rv.Pts[s + 1];
			const int32 X0 = FMath::FloorToInt(FMath::Min(P0.X, P1.X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(P0.X, P1.X) / 32.0);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(P0.Y, P1.Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(P0.Y, P1.Y) / 32.0);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				const TArray<TPair<int32, int32>>* L = RGrid.Find(CellKey2(X, Y));
				if (!L) continue;
				for (const TPair<int32, int32>& Sg : *L)
				{
					const FHtsRoad& R = Net.Roads[Sg.Key];
					const FVector3d &Q0 = R.Pts[Sg.Value], &Q1 = R.Pts[Sg.Value + 1];
					const FVector2d D1 = HtsXy(P1) - HtsXy(P0), D2 = HtsXy(Q1) - HtsXy(Q0);
					const double Den = Cross2(D1, D2);
					if (FMath::Abs(Den) < 1e-9) continue;
					const double Ta = Cross2(HtsXy(Q0) - HtsXy(P0), D2) / Den, Tb = Cross2(HtsXy(Q0) - HtsXy(P0), D1) / Den;
					if (Ta < -1e-9 || Ta >= 1.0 - 1e-9 || Tb < -1e-9 || Tb >= 1.0 - 1e-9) continue;          // half open: a crossing at a vertex of a road or of a river is found once, not never
					const double Zr = Q0.Z + (Q1.Z - Q0.Z) * Tb, Zw = P0.Z + (P1.Z - P0.Z) * Ta;
					if (Zr > Zw + WaterWindowUpM || Zr < Zw - 8.0) continue;          // the window was 3 m over the water: 73 roads of the Uttarakhand map crossed a river 3 to 13 m above it on an embankment, no deck, the river ran into the road (register row I56)
					FWaterCross C;
					C.Sc = ArcAt(Sg.Key, Sg.Value, Tb);
					C.Hw = 0.5 * FMath::Max(Rv.Width, 4.0);
					C.Zw = Zw;
					Cross[Sg.Key].Add(C);
				}
			}
		}
	}
	// ---- lakes: the stretches of a road that lie inside the shore at or below the water level
	for (const FHtsCarveLake& Lk : Water.Lakes)
	{
		if (Lk.Pts.Num() < 3) continue;
		double MinX = 1e30, MaxX = -1e30, MinY = 1e30, MaxY = -1e30;
		for (const FVector2d& P : Lk.Pts) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
		for (int32 r = 0; r < NOld; ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (IsDeck(R) || R.Pts.Num() < 2) continue;
			double RMinX = 1e30, RMaxX = -1e30, RMinY = 1e30, RMaxY = -1e30;
			for (const FVector3d& P : R.Pts) { RMinX = FMath::Min(RMinX, P.X); RMaxX = FMath::Max(RMaxX, P.X); RMinY = FMath::Min(RMinY, P.Y); RMaxY = FMath::Max(RMaxY, P.Y); }
			if (RMaxX < MinX || RMinX > MaxX || RMaxY < MinY || RMinY > MaxY) continue;
			double Acc = 0.0, Next = 0.0, RunA = -1.0, RunB = -1.0;
			auto Close = [&]()
			{
				if (RunA >= 0.0) { FWaterCross C; C.Sc = 0.5 * (RunA + RunB); C.Hw = 0.5 * (RunB - RunA); C.Zw = Lk.Z; Cross[r].Add(C); }
				RunA = RunB = -1.0;
			};
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
				while (Next <= Acc + L && L > 1e-6)
				{
					const FVector3d P = A + (B - A) * ((Next - Acc) / L);
					if (P.X >= MinX && P.X <= MaxX && P.Y >= MinY && P.Y <= MaxY && P.Z < Lk.Z + 2.0 && InPolygon(Lk.Pts, P.X, P.Y))
					{
						if (RunA >= 0.0 && Next - RunB > 15.0) Close();
						if (RunA < 0.0) RunA = Next;
						RunB = Next;
					}
					else if (RunA >= 0.0 && Next - RunB > 15.0) Close();
					Next += 3.0;
				}
				Acc += L;
			}
			Close();
		}
	}
	// ---- a deck over every crossing (merged where they are close), lifted clear of the water
	int32 Decks = 0;
	double Metres = 0.0, MaxLift = 0.0;
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	for (int32 r = 0; r < NOld; ++r)
	{
		if (Cross[r].Num() == 0) continue;
		TArray<FWaterCross> Cs = Cross[r];
		Cs.Sort([](const FWaterCross& A, const FWaterCross& B) { return A.Sc < B.Sc; });
		TArray<FRange> M;
		TArray<TArray<FWaterCross>> Mine;
		for (const FWaterCross& C : Cs)
		{
			const FRange X{ C.Sc - C.Hw - MarginM, C.Sc + C.Hw + MarginM };
			if (M.Num() && X.S0 <= M.Last().S1 + 8.0) { M.Last().S1 = FMath::Max(M.Last().S1, X.S1); Mine.Last().Add(C); }
			else { M.Add(X); Mine.Add({ C }); }
		}
		const double Len = Len2D(Net.Roads[r].Pts);
		for (FRange& X : M) { X.S0 = FMath::Max(0.0, X.S0); X.S1 = FMath::Min(Len, X.S1); if (X.S0 < 5.0) X.S0 = 0.0; if (X.S1 > Len - 5.0) X.S1 = Len; }
		for (int32 k = M.Num() - 1; k >= 0; --k)                              // from the far end so that the arclengths of the earlier stretches stay valid
		{
			const FRange X = M[k];
			const bool bWholeRoad = X.S0 <= 0.0 && X.S1 >= Len;                  // a piece of road shorter than the deck minimum that lies wholly inside the crossing (a bridge on either side of it: 16 of them on the Uttarakhand map) is a deck too
			if (X.S1 - X.S0 < 12.0 && !bWholeRoad) continue;
			const double CurLen = Len2D(Net.Roads[r].Pts);
			if (X.S1 < CurLen - 0.5) SplitRoadAt(Net, r, X.S1, NextUid);
			int32 DeckIdx = r;
			double Base = 0.0;
			if (X.S0 > 0.5) { SplitRoadAt(Net, r, X.S0, NextUid); DeckIdx = Net.Roads.Num() - 1; Base = X.S0; }
			FHtsRoad& D = Net.Roads[DeckIdx];
			D.bBridge = true;
			D.Structure = TEXT("water");
			ResampleMax(D.Pts, 4.0);
			const int32 Np = D.Pts.Num();
			TArray<double> Sd;
			Sd.SetNum(Np);
			Sd[0] = 0.0;
			for (int32 i = 1; i < Np; ++i) Sd[i] = Sd[i - 1] + FVector2d::Distance(HtsXy(D.Pts[i - 1]), HtsXy(D.Pts[i]));
			const double DL = Sd.Last(), Z0 = D.Pts[0].Z, Z1 = D.Pts.Last().Z;
			for (int32 i = 1; i + 1 < Np; ++i)
			{
				const double S = Base + Sd[i];
				double Need = -1e9;
				for (const FWaterCross& C : Mine[k]) Need = FMath::Max(Need, C.Zw + ClearM - RampGrade * FMath::Max(0.0, FMath::Abs(S - C.Sc) - C.Hw));
				Need = FMath::Min(Need, FMath::Min(Z0 + RampGrade * Sd[i], Z1 + RampGrade * (DL - Sd[i])));
				if (Need > D.Pts[i].Z) { MaxLift = FMath::Max(MaxLift, Need - D.Pts[i].Z); D.Pts[i].Z = Need; }
			}
			++Decks;
			Metres += DL;
		}
	}
	Net.Reindex();
	if (OutMetres) *OutMetres = Metres;
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: water crossings: %d decks (%.0f m) over rivers and lakes, lifted by up to %.1f m"), Decks, Metres, MaxLift);
	return Decks;
}

namespace
{
	/** The class groups that share a minimum deck length and a snap: NH, SH, MDR + ODR, VIL + TRK. */
	int32 BridgeGroup(int32 Cls) { return Cls <= 1 ? FMath::Max(Cls, 0) : (Cls <= 3 ? 2 : 3); }

	/** The point of the segment A-B nearest to P: the distance, and where it lies on the segment (0 = A, 1 = B). */
	double NearestOnSegment(const FVector2d& P, const FVector2d& A, const FVector2d& B, double& OutT)
	{
		const FVector2d AB = B - A;
		const double L2 = AB.X * AB.X + AB.Y * AB.Y;
		OutT = L2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return FVector2d::Distance(P, A + AB * OutT);
	}

	/** The arclength of the vertex of P nearest to S if it lies within Tol (Dir < 0: only at or before S, Dir > 0: only at or after), else S itself: a split at a vertex leaves no tiny segment behind. */
	double SnapToVertex(const TArray<FVector3d>& P, double S, double Tol, int32 Dir)
	{
		double Acc = 0.0, Best = S, BestD = Tol + 1e-9;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (i > 0) Acc += FVector2d::Distance(HtsXy(P[i - 1]), HtsXy(P[i]));
			const double D = Acc - S;
			if (Acc > S + Tol + 1e-9) break;
			if ((Dir < 0 && D > 1e-9) || (Dir > 0 && D < -1e-9)) continue;
			if (FMath::Abs(D) < BestD) { BestD = FMath::Abs(D); Best = Acc; }
		}
		return Best;
	}

	/** The point at arclength S along a plan polyline (clamped to the ends). */
	FVector2d PointAtArc(const TArray<FVector2d>& P, double S)
	{
		double Acc = 0.0;
		for (int32 i = 0; i + 1 < P.Num(); ++i)
		{
			const double L = FVector2d::Distance(P[i], P[i + 1]);
			if (Acc + L >= S) return L > 1e-9 ? P[i] + (P[i + 1] - P[i]) * ((S - Acc) / L) : P[i];
			Acc += L;
		}
		return P.Last();
	}
}

int32 HtsNetworkOps::MarkOsmBridges(FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const FHtsOsmBridgeOptions& Opt, FHtsOsmBridgeStats& Stats)
{
	return MarkOsmWays(Net, Inputs.OsmBridges, Opt, Stats, nullptr, nullptr);
}

int32 HtsNetworkOps::MarkOsmTunnels(FHtsRoadNetwork& Net, const FHtsCarveInputs& Inputs, const FHtsHeightField* Natural, const FHtsOsmTunnelOptions& Opt, FHtsOsmBridgeStats& Stats)
{
	if (!Natural || !Natural->IsValid()) { Stats = FHtsOsmBridgeStats(); return 0; }                        // no ground, no hill to judge
	return MarkOsmWays(Net, Inputs.OsmTunnels, Opt, Stats, &Opt, Natural);
}

int32 HtsNetworkOps::MarkOsmWays(FHtsRoadNetwork& Net, const TArray<FHtsOsmBridge>& Ways, const FHtsOsmBridgeOptions& Opt, FHtsOsmBridgeStats& Stats, const FHtsOsmTunnelOptions* Tunnel, const FHtsHeightField* Natural)
{
	Stats = FHtsOsmBridgeStats();
	if (!Opt.bEnabled || Ways.Num() == 0) return 0;
	static const TCHAR* const ClassNames[6] = { TEXT("NH"), TEXT("SH"), TEXT("MDR"), TEXT("ODR"), TEXT("VIL"), TEXT("TRK") };
	constexpr double GridM = 32.0;
	const double SnapM = FMath::Clamp(Opt.SnapM, 1.0, 400.0);              // (a reach of kilometres would walk the grid for ever)
	const int32 NOld = Net.Roads.Num();
	// the segments of the ground roads (the candidates) and of the decks (a bridge that has one is done) in two grids
	TMap<uint64, TArray<FSegRef>> RoadGrid, DeckGrid;
	for (int32 r = 0; r < NOld; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		const bool bDeck = IsDeck(R);
		if (R.Pts.Num() < 2 || (R.bRoundabout && !bDeck)) continue;
		TMap<uint64, TArray<FSegRef>>& G = bDeck ? DeckGrid : RoadGrid;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / GridM), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / GridM);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / GridM), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / GridM);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) G.FindOrAdd(CellKey2(X, Y)).Add({ r, i });
		}
	}
	// the ends of the roads: an end is joined when a junction of two arms or more has it as an arm, else it is free (the road ends in the open there). The roads end at the edge of the junction surface of the data,
	// not at the centre of the junction, so the arms of the junction records tell, not the distance
	TArray<uint8> EndJoined;
	EndJoined.Init(0, NOld * 2);
	{
		TMap<int32, int32> IndexOfUid;
		for (int32 r = 0; r < NOld; ++r) IndexOfUid.Add(Net.Roads[r].Uid, r);
		for (const FHtsJunction& J : Net.Junctions)
		{
			if (J.Arms.Num() < 2) continue;
			for (const FHtsJunctionArm& A : J.Arms) { if (const int32* Ri = IndexOfUid.Find(A.Uid)) EndJoined[*Ri * 2 + (A.Side == 0 ? 0 : 1)] = 1; }
		}
	}
	auto FreeEnd = [&](int32 r, int32 Side) -> bool { return !EndJoined[r * 2 + Side]; };
	auto Near = [&](const TMap<uint64, TArray<FSegRef>>& G, const FVector2d& P, double Reach, const TFunctionRef<void(const FSegRef&)>& Visit)
	{
		const int32 X0 = FMath::FloorToInt((P.X - Reach) / GridM), X1 = FMath::FloorToInt((P.X + Reach) / GridM);
		const int32 Y0 = FMath::FloorToInt((P.Y - Reach) / GridM), Y1 = FMath::FloorToInt((P.Y + Reach) / GridM);
		for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			const TArray<FSegRef>* L = G.Find(CellKey2(X, Y));
			if (!L) continue;
			for (const FSegRef& S : *L) Visit(S);
		}
	};

	// ---- every bridge looks for its road (in the order of the OSM ids: the same data gives the same decks)
	TArray<int32> Order;
	for (int32 i = 0; i < Ways.Num(); ++i) Order.Add(i);
	Order.Sort([&](int32 A, int32 B) { return Ways[A].Id < Ways[B].Id; });
	struct FSnap { int32 Bridge = 0; int32 Road = 0; double Sc = 0.0; double Dist = 0.0; double DeckM = 0.0; bool bNamed = false; };
	TArray<FSnap> Snaps;
	const double CosTurn = FMath::Cos(FMath::DegreesToRadians(Opt.MaxTurnDeg));
	for (const int32 bi : Order)
	{
		const FHtsOsmBridge& B = Ways[bi];
		++Stats.Ways;
		bool bUsable = B.Pts.Num() >= 2 && B.Cls >= 0 && B.Cls <= 5 && FMath::IsFinite(B.RealM);
		for (const FVector2d& P : B.Pts) { if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || FMath::Abs(P.X) > 1.0e7 || FMath::Abs(P.Y) > 1.0e7) { bUsable = false; break; } }
		if (!bUsable) { ++Stats.Bad; continue; }
		if (B.RealM < Opt.MinRealM) { ++Stats.TooShort; continue; }
		double L = 0.0;
		for (int32 i = 0; i + 1 < B.Pts.Num(); ++i) L += FVector2d::Distance(B.Pts[i], B.Pts[i + 1]);
		// the middle of the bridge by arclength, and the way it goes there (over the middle metre or two: a 20 m bridge is 1 m long at 1:19, its direction comes from the whole of it)
		const FVector2d M = PointAtArc(B.Pts, 0.5 * L);
		const double Dl = FMath::Min(0.5 * L, 2.0);
		const FVector2d Way = PointAtArc(B.Pts, 0.5 * L + Dl) - PointAtArc(B.Pts, 0.5 * L - Dl);
		const bool bHaveWay = Way.Size() >= 0.1;
		const FVector2d T = bHaveWay ? Way / Way.Size() : FVector2d(1.0, 0.0);
		const int32 Group = BridgeGroup(B.Cls);

		bool bKnown = false;
		Near(DeckGrid, M, Opt.KnownDeckM, [&](const FSegRef& S)
		{
			if (bKnown) return;
			const FHtsRoad& R = Net.Roads[S.Road];
			double Tt;
			if (NearestOnSegment(M, HtsXy(R.Pts[S.Seg]), HtsXy(R.Pts[S.Seg + 1]), Tt) <= Opt.KnownDeckM) bKnown = true;
		});
		if (bKnown) { ++Stats.KnownDeck; continue; }

		bool bFound = false, bTurned = false, bBestNamed = false;
		double BestScore = 1e30, BestDist = 0.0, BestT = 0.0;
		FSegRef Best{ -1, 0 };
		Near(RoadGrid, M, SnapM, [&](const FSegRef& S)
		{
			const FHtsRoad& R = Net.Roads[S.Road];
			if (BridgeGroup(R.Cls) != Group) return;
			const FVector2d A = HtsXy(R.Pts[S.Seg]), E = HtsXy(R.Pts[S.Seg + 1]);
			double Tt;
			const double D = NearestOnSegment(M, A, E, Tt);
			if (D > SnapM) return;
			const FVector2d Dir = E - A;
			const double SegL = Dir.Size();
			if (bHaveWay && SegL > 1e-6 && FMath::Abs(FVector2d::DotProduct(Dir / SegL, T)) < CosTurn) { bTurned = true; return; }
			const bool bNamed = (!B.Ref.IsEmpty() && !R.Ref.IsEmpty() && NormRefKey(R.Ref) == NormRefKey(B.Ref)) || (!B.Name.IsEmpty() && !R.Name.IsEmpty() && R.Name.Equals(B.Name, ESearchCase::IgnoreCase));
			const double Score = D - (bNamed ? Opt.NameBonusM : 0.0);
			if (!bFound || Score < BestScore - 1e-9) { bFound = true; BestScore = Score; BestDist = D; BestT = Tt; Best = S; bBestNamed = bNamed; }
		});
		if (!bFound)
		{
			if (bTurned) ++Stats.WrongDirection; else ++Stats.NoRoad;
			if (Tunnel) UE_LOG(LogHtsWorldGen, Log, TEXT("osm tunnel without a road: way %lld (%s, %.0f real m) at (%.0f, %.0f): %s"), B.Id, ClassNames[FMath::Clamp(B.Cls, 0, 5)], B.RealM, M.X, M.Y, bTurned ? TEXT("the roads near it go another way") : TEXT("no road of its class group within reach"));
			continue;
		}
		const FHtsRoad& BR = Net.Roads[Best.Road];
		double Sc = 0.0;
		for (int32 i = 0; i < Best.Seg; ++i) Sc += FVector2d::Distance(HtsXy(BR.Pts[i]), HtsXy(BR.Pts[i + 1]));
		Sc += BestT * FVector2d::Distance(HtsXy(BR.Pts[Best.Seg]), HtsXy(BR.Pts[Best.Seg + 1]));
		FSnap Sn;
		Sn.Bridge = bi; Sn.Road = Best.Road; Sn.Sc = Sc; Sn.Dist = BestDist; Sn.bNamed = bBestNamed;
		Sn.DeckM = FMath::Max(Opt.MinDeckM[Group], L);
		Snaps.Add(Sn);
	}

	// ---- the snaps of one road become decks (merged where they are close), from the far end so that the arclengths of the earlier ones stay valid
	struct FIv { double S0 = 0.0, S1 = 0.0; TArray<int32> Snaps; };
	TMap<int32, TArray<int32>> ByRoad;
	for (int32 i = 0; i < Snaps.Num(); ++i) ByRoad.FindOrAdd(Snaps[i].Road).Add(i);
	TArray<int32> RoadKeys;
	ByRoad.GenerateKeyArray(RoadKeys);
	RoadKeys.Sort();
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	double SnapSum = 0.0;
	// the roads next to the structures of the data take the heights of those first (the call at the end of the preparation does the same and finds nothing left to do): a deck is cut from the settled profile.
	// Before that a short piece of road between a new deck and a structure of the data had to take the whole step that the settling spreads over the long road (a step of 3.9 m in 4 m on the Uttarakhand map)
	if (Snaps.Num() > 0) ReconcileStructureHeights(Net);
	for (const int32 r : RoadKeys)
	{
		TArray<int32>& Mine = ByRoad[r];
		Mine.Sort([&](int32 A, int32 B) { return Snaps[A].Sc != Snaps[B].Sc ? Snaps[A].Sc < Snaps[B].Sc : A < B; });
		const double Len = Len2D(Net.Roads[r].Pts);
		TArray<FIv> Ivs;
		for (const int32 si : Mine)
		{
			const FSnap& Sn = Snaps[si];
			double S0 = Sn.Sc - 0.5 * Sn.DeckM, S1 = Sn.Sc + 0.5 * Sn.DeckM;
			if (Len <= Sn.DeckM) { S0 = 0.0; S1 = Len; }                      // the piece of road is shorter than the deck: the whole piece
			else
			{
				if (S0 < 0.0) { S1 -= S0; S0 = 0.0; }                           // the deck keeps its length: it slides along the road instead of being cut at the end
				if (S1 > Len) { S0 -= S1 - Len; S1 = Len; }
			}
			if (S0 < Opt.EndSnapM) S0 = 0.0;
			if (S1 > Len - Opt.EndSnapM) S1 = Len;
			if (Ivs.Num() && S0 <= Ivs.Last().S1 + Opt.MergeGapM) { Ivs.Last().S1 = FMath::Max(Ivs.Last().S1, S1); Ivs.Last().Snaps.Add(si); }
			else { FIv X; X.S0 = S0; X.S1 = S1; X.Snaps.Add(si); Ivs.Add(MoveTemp(X)); }
		}
		for (int32 k = Ivs.Num() - 1; k >= 0; --k)
		{
			const FIv& X = Ivs[k];
			if (X.S1 - X.S0 < Opt.MinPieceM) { Stats.PieceTooShort += X.Snaps.Num(); continue; }
			if ((X.S1 >= Len - 1e-6 && FreeEnd(r, 1)) || (X.S0 <= 1e-6 && FreeEnd(r, 0))) { Stats.DeadEnd += X.Snaps.Num(); continue; }          // a deck that runs to the free end of its road leads nowhere: the stub rule would take it out again
			const double CurLen = Len2D(Net.Roads[r].Pts);
			double Cut0 = X.S0, Cut1 = X.S1;                                       // the deck is cut at a vertex where there is one within 1.5 m (outwards: the deck never gets shorter than it was asked to be)
			if (Cut1 < CurLen - 0.5) Cut1 = SnapToVertex(Net.Roads[r].Pts, Cut1, 1.5, 1);
			if (Cut0 > 0.5) Cut0 = SnapToVertex(Net.Roads[r].Pts, Cut0, 1.5, -1);
			if (Tunnel)
			{
				// a tunnel needs a hill: the natural ground stands HillM over the straight tube line somewhere, and RoofM over it beyond 10 m of each portal (acceptance S01); an underpass in the plains is no tunnel
				const FHtsRoad& Rr = Net.Roads[r];
				const double Span = Cut1 - Cut0;
				const FVector3d P0 = PointAtDist(Rr.Pts, Cut0), P1 = PointAtDist(Rr.Pts, Cut1);
				double Best = -1.0e30, Open = 0.0;
				const int32 Ns = FMath::Max(4, FMath::CeilToInt(Span / 2.0));
				for (int32 q = 0; q <= Ns; ++q)
				{
					const double T = static_cast<double>(q) / Ns;
					const double Sd = Span * T;
					const FVector3d P = PointAtDist(Rr.Pts, Cut0 + Sd);
					const double Cover = Natural->At(P.X, P.Y) - (P0.Z + (P1.Z - P0.Z) * T);
					Best = FMath::Max(Best, Cover);
					if (Sd >= 10.0 && Sd <= Span - 10.0 && Cover < Tunnel->RoofM) Open += Span / Ns;
				}
				if (Best < Tunnel->HillM || Open > 8.0)
				{
					Stats.NoHill += X.Snaps.Num();
					UE_LOG(LogHtsWorldGen, Log, TEXT("osm tunnel refused: road %d (%s) s %.0f to %.0f at (%.0f, %.0f): the hill over the straight tube is %.1f m high at most (needs %.1f), %.0f m of the tube would lie in the open (at most 8)"), Rr.Uid, ClassNames[FMath::Clamp(Rr.Cls, 0, 5)], Cut0, Cut1, P0.X, P0.Y, Best, Tunnel->HillM, Open);
					continue;
				}
			}
			if (Cut1 < CurLen - 0.5) SplitRoadAt(Net, r, Cut1, NextUid);
			int32 DeckIdx = r;
			if (Cut0 > 0.5) { SplitRoadAt(Net, r, Cut0, NextUid); DeckIdx = Net.Roads.Num() - 1; }
			FHtsRoad& D = Net.Roads[DeckIdx];
			if (Tunnel) { D.bTunnel = true; D.bBridge = false; D.Structure = TEXT("tunnel"); }
			else { D.bBridge = true; D.Structure = TEXT("osm"); }
			ResampleMax(D.Pts, 4.0);
			const int32 Np = D.Pts.Num();
			TArray<double> Sd;
			Sd.SetNum(Np);
			Sd[0] = 0.0;
			for (int32 i = 1; i < Np; ++i) Sd[i] = Sd[i - 1] + FVector2d::Distance(HtsXy(D.Pts[i - 1]), HtsXy(D.Pts[i]));
			const double DL = Sd.Last(), Z0 = D.Pts[0].Z, Z1 = D.Pts.Last().Z;
			if (DL > 1e-6) { for (int32 i = 1; i + 1 < Np; ++i) D.Pts[i].Z = Z0 + (Z1 - Z0) * Sd[i] / DL; }          // a deck is a straight beam between its abutments
			++Stats.Decks;
			Stats.DeckM += DL;
			++Stats.ByGroup[BridgeGroup(D.Cls)];
			if (X.S0 <= 0.0 && X.S1 >= Len) ++Stats.WholeRoad;
			Stats.Merged += X.Snaps.Num() - 1;
			for (const int32 si : X.Snaps)
			{
				const FSnap& Sn = Snaps[si];
				const FHtsOsmBridge& B = Ways[Sn.Bridge];
				++Stats.Snapped;
				if (Sn.bNamed) ++Stats.ByName;
				SnapSum += Sn.Dist;
				Stats.MaxSnapM = FMath::Max(Stats.MaxSnapM, Sn.Dist);
				UE_LOG(LogHtsWorldGen, Log, TEXT("osm bridge: way %lld (%s, %.0f real m, %.1f m) -> road %d, %.1f m from the middle of the way%s"), B.Id, ClassNames[FMath::Clamp(B.Cls, 0, 5)], B.RealM, Sn.DeckM, D.Uid, Sn.Dist, Sn.bNamed ? TEXT(", by name or ref") : TEXT(""));
			}
			UE_LOG(LogHtsWorldGen, Log, TEXT("osm deck: road %d (%s), %.1f m long, s %.1f to %.1f of %.1f, %d bridge ways"), D.Uid, ClassNames[FMath::Clamp(D.Cls, 0, 5)], DL, X.S0, X.S1, Len, X.Snaps.Num());
		}
	}
	Stats.MeanSnapM = Stats.Snapped > 0 ? SnapSum / Stats.Snapped : 0.0;
	Net.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: %s: %s"), Tunnel ? TEXT("OSM tunnels") : TEXT("OSM bridges"), *Stats.ToString());
	return Stats.Decks;
}

int32 HtsNetworkOps::PlanTerrainTunnels(FHtsRoadNetwork& Net, const FHtsTunnelPlanOptions& Opt, FHtsTunnelPlanStats& Stats)
{
	Stats = FHtsTunnelPlanStats();
	if (!Opt.bEnabled || !Opt.Ground || !Opt.Ground->IsValid()) return 0;
	const FHtsHeightField& Natural = *Opt.Ground;
	const int32 NOld = Net.Roads.Num();
	const double GS = 16.0;
	TMap<uint64, TArray<FSegRef>> Grid;
	for (int32 r = 0; r < NOld; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / GS), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / GS);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / GS), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / GS);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.FindOrAdd(CellKey2(X, Y)).Add({ r, i });
		}
	}
	struct FPlan { int32 Road; double S0, S1; };
	TArray<FPlan> Plans;
	const double Step = 3.0;
	for (int32 r = 0; r < NOld; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		if (R.Pts.Num() < 2 || IsDeck(R) || R.bDual || R.bRoundabout || R.Cls > Opt.MaxCls) continue;
		const double Len = Len2D(R.Pts);
		if (Len < Opt.MinLenM + 2.0 * Opt.NodeGapM) continue;
		TArray<double> Sv, Dv;
		TArray<double> Cum;                                          // arclength at every vertex
		Cum.SetNum(R.Pts.Num());
		Cum[0] = 0.0;
		double Acc = 0.0, Next = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			while (Next <= Acc + L && L > 1e-6)
			{
				const FVector3d P = A + (B - A) * ((Next - Acc) / L);
				Sv.Add(Next);
				Dv.Add(Natural.At(P.X, P.Y) - P.Z);
				Next += Step;
			}
			Acc += L;
			Cum[i + 1] = Acc;
		}
		const int32 Ns = Sv.Num();
		if (Ns < 4) continue;
		TArray<TPair<int32, int32>> Runs;
		for (int32 i = 0; i < Ns;)
		{
			if (Dv[i] <= Opt.EnterM) { ++i; continue; }
			int32 a = i, b = i;
			while (b + 1 < Ns && Dv[b + 1] > Opt.EnterM) ++b;
			while (a > 0 && Dv[a - 1] > Opt.ExitM) --a;
			while (b + 1 < Ns && Dv[b + 1] > Opt.ExitM) ++b;
			i = b + 1;
			if (Runs.Num() > 0 && (a - Runs.Last().Value - 1) * Step <= Opt.MergeGapM)
			{
				double MinCover = 1e30;
				for (int32 q = Runs.Last().Value + 1; q < a; ++q) MinCover = FMath::Min(MinCover, Dv[q]);
				if (a <= Runs.Last().Value + 1 || MinCover >= Opt.MergeCoverM) { Runs.Last().Value = FMath::Max(Runs.Last().Value, b); continue; }
			}
			Runs.Add(TPair<int32, int32>(a, b));
		}
		for (const TPair<int32, int32>& Rn : Runs)
		{
			++Stats.Runs;
			const double S0 = Sv[Rn.Key], S1 = FMath::Min(Len, Sv[Rn.Value] + Step);
			double Deep = 0.0;
			for (int32 q = Rn.Key; q <= Rn.Value; ++q) Deep = FMath::Max(Deep, Dv[q]);
			if (S0 < Opt.NodeGapM || S1 > Len - Opt.NodeGapM) { ++Stats.NearNode; continue; }
			if (S1 - S0 < Opt.MinLenM) { ++Stats.TooShort; continue; }
			if (S1 - S0 > Opt.MaxLenM) { ++Stats.TooLong; continue; }
			bool bNear = false;
			const double Margin = 8.0;
			for (double Sc = FMath::Max(0.0, S0 - Margin); Sc <= FMath::Min(Len, S1 + Margin) + 1e-6 && !bNear; Sc += 6.0)
			{
				const FVector3d Q = PointAtDist(R.Pts, Sc);
				const int32 Gx = FMath::FloorToInt(Q.X / GS), Gy = FMath::FloorToInt(Q.Y / GS);
				for (int32 dx = -1; dx <= 1 && !bNear; ++dx) for (int32 dy = -1; dy <= 1 && !bNear; ++dy)
				{
					const TArray<FSegRef>* L = Grid.Find(CellKey2(Gx + dx, Gy + dy));
					if (!L) continue;
					for (const FSegRef& Sr : *L)
					{
						const FHtsRoad& O = Net.Roads[Sr.Road];
						if (Sr.Road == r)
						{
							const double A0 = Cum[Sr.Seg], A1 = Cum[Sr.Seg + 1];
							const double Along = FMath::Max(FMath::Max(A0 - Sc, Sc - A1), 0.0);          // how far along its own road the segment lies from the sample
							if (Along <= Opt.RoadGapM + 12.0) continue;                                  // the same stretch of the same road: only another leg of it counts (a hairpin above the tunnel)
						}
						const FVector3d &A = O.Pts[Sr.Seg], &B = O.Pts[Sr.Seg + 1];
						const FVector2d AB = HtsXy(B) - HtsXy(A);
						const double L2 = AB.X * AB.X + AB.Y * AB.Y;
						const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(HtsXy(Q) - HtsXy(A), AB) / L2, 0.0, 1.0) : 0.0;
						if (FVector2d::Distance(HtsXy(A) + AB * T, HtsXy(Q)) < Opt.RoadGapM + 0.5 * O.Width) { bNear = true; break; }
					}
				}
			}
			if (bNear) { ++Stats.NearRoad; continue; }
			Plans.Add({ r, S0, S1 });
			Stats.DeepestM = FMath::Max(Stats.DeepestM, Deep);
		}
	}
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	Plans.Sort([](const FPlan& A, const FPlan& B) { return A.Road != B.Road ? A.Road < B.Road : A.S0 > B.S0; });          // the far stretch of a road first: the arclengths of the earlier ones stay valid
	for (const FPlan& P : Plans)
	{
		const double CurLen = Len2D(Net.Roads[P.Road].Pts);
		if (P.S1 < CurLen - 0.5) SplitRoadAt(Net, P.Road, P.S1, NextUid);
		SplitRoadAt(Net, P.Road, P.S0, NextUid);
		FHtsRoad& D = Net.Roads.Last();
		D.bTunnel = true;
		D.Structure = TEXT("tunnel");
		ResampleMax(D.Pts, 4.0);
		++Stats.Tunnels;
		Stats.Metres += P.S1 - P.S0;
	}
	Net.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: terrain tunnels: %s"), *Stats.ToString());
	return Stats.Tunnels;
}

void HtsNetworkOps::Sanitize(FHtsRoadNetwork& Net, FHtsSanitizeStats& Stats, const FHtsSanitizeOptions& Opt)
{
	Stats = FHtsSanitizeStats();
	auto Note = [&](int32 Uid, const FVector3d& P, const TCHAR* What, const FString& Reason) { FHtsInputNote N; N.Uid = Uid; N.Pos = P; N.What = What; N.Reason = Reason; Stats.Notes.Add(MoveTemp(N)); };
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	TSet<int32> Seen;
	TArray<FHtsRoad> Keep;
	Keep.Reserve(Net.Roads.Num());
	for (const FHtsRoad& In : Net.Roads)
	{
		FHtsRoad R = In;
		FVector3d Where = FVector3d::ZeroVector;
		for (const FVector3d& P : In.Pts) { if (FMath::IsFinite(P.X) && FMath::IsFinite(P.Y) && FMath::IsFinite(P.Z)) { Where = P; break; } }
		const int32 N0 = R.Pts.Num();
		R.Pts.RemoveAll([](const FVector3d& P) { return !FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z); });
		if (R.Pts.Num() != N0)
		{
			++Stats.NonFinite;
			Note(In.Uid, Where, TEXT("repaired"), FString::Printf(TEXT("%d of %d points of the course were not numbers and were cut out"), N0 - R.Pts.Num(), N0));
		}
		for (int32 i = R.Pts.Num() - 1; i > 0; --i) { if (FVector2d::DistSquared(HtsXy(R.Pts[i]), HtsXy(R.Pts[i - 1])) < 1e-8) R.Pts.RemoveAt(i); }
		if (R.Pts.Num() < 2)
		{
			++Stats.TooShort;
			Note(In.Uid, Where, TEXT("dropped"), FString::Printf(TEXT("the road has no course (%d usable points)"), R.Pts.Num()));
			continue;
		}
		if (R.Cls < 0 || R.Cls > 5)
		{
			++Stats.BadFields;
			Note(In.Uid, Where, TEXT("repaired"), FString::Printf(TEXT("class %d does not exist: built as class %d"), R.Cls, FMath::Clamp(R.Cls, 0, 5)));
			R.Cls = FMath::Clamp(R.Cls, 0, 5);
		}
		if (!FMath::IsFinite(R.Width) || R.Width <= 0.0)
		{
			++Stats.BadFields;
			R.Width = FHtsRoadClasses::Get(R.Cls).Width;
			Note(In.Uid, Where, TEXT("repaired"), FString::Printf(TEXT("the width is not a usable number: the class width of %.2f m is used"), R.Width));
		}
		// a point that jumps out of the height profile (a bad value in the data, not terrain: neighbours 5 m apart do not differ by 12 m) is put back on the line between its neighbours
		{
			int32 Fixed = 0;
			for (int32 i = 1; i + 1 < R.Pts.Num(); ++i)
			{
				const double Mid = 0.5 * (R.Pts[i - 1].Z + R.Pts[i + 1].Z);
				if (FMath::Abs(R.Pts[i].Z - Mid) > Opt.SpikeM && FMath::Abs(R.Pts[i - 1].Z - R.Pts[i + 1].Z) < 0.5 * Opt.SpikeM) { R.Pts[i].Z = Mid; ++Fixed; }
			}
			if (Fixed > 0)
			{
				++Stats.Spikes;
				Note(In.Uid, Where, TEXT("repaired"), FString::Printf(TEXT("%d points of the height profile jumped by more than %.0f m out of the line between their neighbours: put back on that line"), Fixed, Opt.SpikeM));
			}
		}
		// a road that leaves the landscape is cut at its border: the longest part inside is kept
		{
			auto Inside = [&Opt](const FVector3d& P) { return P.X >= Opt.MinXY && P.X <= Opt.MaxXY && P.Y >= Opt.MinXY && P.Y <= Opt.MaxXY; };
			bool bAll = true;
			for (const FVector3d& P : R.Pts) { if (!Inside(P)) { bAll = false; break; } }
			if (!bAll)
			{
				auto Cut = [&Opt](const FVector3d& A, const FVector3d& B, bool bLeaving) -> FVector3d
				{
					double TMin = 0.0, TMax = 1.0;
					const double Lo[2] = { Opt.MinXY, Opt.MinXY }, Hi[2] = { Opt.MaxXY, Opt.MaxXY };
					const double Pa[2] = { A.X, A.Y }, Pb[2] = { B.X, B.Y };
					for (int32 k = 0; k < 2; ++k)
					{
						const double D = Pb[k] - Pa[k];
						if (FMath::Abs(D) < 1e-12) continue;
						double T0 = (Lo[k] - Pa[k]) / D, T1 = (Hi[k] - Pa[k]) / D;
						if (T0 > T1) Swap(T0, T1);
						TMin = FMath::Max(TMin, T0); TMax = FMath::Min(TMax, T1);
					}
					return A + (B - A) * FMath::Clamp(bLeaving ? TMax : TMin, 0.0, 1.0);
				};
				TArray<FVector3d> Best, Cur;
				double BestLen = 0.0, CurLen = 0.0;
				auto Flush = [&]() { if (Cur.Num() >= 2 && CurLen > BestLen) { Best = Cur; BestLen = CurLen; } Cur.Reset(); CurLen = 0.0; };
				auto Push = [&](const FVector3d& P) { if (Cur.Num()) CurLen += FVector2d::Distance(HtsXy(Cur.Last()), HtsXy(P)); Cur.Add(P); };
				for (int32 i = 0; i < R.Pts.Num(); ++i)
				{
					const bool bIn = Inside(R.Pts[i]);
					if (i > 0)
					{
						const bool bPrev = Inside(R.Pts[i - 1]);
						if (bPrev && !bIn) { Push(Cut(R.Pts[i - 1], R.Pts[i], true)); Flush(); }
						else if (!bPrev && bIn) { Flush(); Cur.Add(Cut(R.Pts[i - 1], R.Pts[i], false)); CurLen = 0.0; }
					}
					if (bIn) Push(R.Pts[i]);
				}
				Flush();
				double Total = 0.0;
				for (int32 i = 0; i + 1 < R.Pts.Num(); ++i) Total += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
				if (BestLen < Opt.MinKeepM)
				{
					++Stats.TooShort;
					Note(In.Uid, Where, TEXT("dropped"), FString::Printf(TEXT("the road lies outside the landscape (%.0f m of %.0f m inside)"), BestLen, Total));
					continue;
				}
				R.Pts = Best;
				++Stats.Clipped;
				Note(In.Uid, Where, TEXT("repaired"), FString::Printf(TEXT("the road leaves the landscape: cut at its border, %.0f of %.0f m kept"), BestLen, Total));
			}
		}
		if (R.Uid < 0 || Seen.Contains(R.Uid))
		{
			++Stats.DuplicateIds;
			const int32 Old = R.Uid;
			R.Uid = NextUid++;
			Note(R.Uid, Where, TEXT("repaired"), FString::Printf(TEXT("road id %d occurs twice (or is negative): this road is now road %d"), Old, R.Uid));
		}
		Seen.Add(R.Uid);
		Keep.Add(MoveTemp(R));
	}
	Net.Roads = MoveTemp(Keep);
	Net.Reindex();
	TArray<FHtsJunction> Js;
	for (const FHtsJunction& J : Net.Junctions)
	{
		if (!FMath::IsFinite(J.X) || !FMath::IsFinite(J.Y) || !FMath::IsFinite(J.Z))
		{
			++Stats.BadArms;
			Note(-1, FVector3d::ZeroVector, TEXT("dropped"), TEXT("a junction record has a position that is not a number"));
			continue;
		}
		FHtsJunction K = J;
		K.Arms.Reset();
		bool bChanged = false;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			if (Net.FindRoad(A.Uid) != INDEX_NONE) { K.Arms.Add(A); continue; }
			bChanged = true;
			++Stats.BadArms;
			Note(A.Uid, FVector3d(J.X, J.Y, J.Z), TEXT("repaired"), FString::Printf(TEXT("a junction arm names road %d, which does not exist: the arm is removed"), A.Uid));
		}
		if (bChanged) K.Ends.Reset(); else K.Ends = J.Ends;
		if (K.Arms.Num() > 0) Js.Add(MoveTemp(K));
	}
	Net.Junctions = MoveTemp(Js);
	if (Stats.Notes.Num() > 0) UE_LOG(LogHtsWorldGen, Warning, TEXT("network ops: the input data needed repairs: %s"), *Stats.ToString());
}

int32 HtsNetworkOps::WeldChains(FHtsRoadNetwork& Net, double JoinM, double MaxTurnDeg)
{
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(MaxTurnDeg));
	int32 Total = 0;
	for (int32 Pass = 0; Pass < 200; ++Pass)
	{
		const int32 NR = Net.Roads.Num();
		TSet<int64> Armed;                                                    // ends that a junction record names are left to the topology step
		for (const FHtsJunction& J : Net.Junctions) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side);
		const double G = 4.0;
		TMap<FIntPoint, TArray<int32>> Grid;
		auto EndOf = [&](int32 E) -> const FVector3d& { const FHtsRoad& R = Net.Roads[E >> 1]; return (E & 1) ? R.Pts.Last() : R.Pts[0]; };
		for (int32 r = 0; r < NR; ++r)
		{
			if (Net.Roads[r].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k) { const FVector3d& P = EndOf(r * 2 + k); Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add(r * 2 + k); }
		}
		auto Near = [&](int32 E, double Radius, TArray<int32>& Out)
		{
			Out.Reset();
			const FVector3d& P = EndOf(E);
			const int32 Gx = FMath::FloorToInt(P.X / G), Gy = FMath::FloorToInt(P.Y / G);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = Grid.Find(FIntPoint(Gx + dx, Gy + dy));
				if (!L) continue;
				for (int32 F : *L) { if (F != E && FVector2d::Distance(HtsXy(P), HtsXy(EndOf(F))) <= Radius) Out.Add(F); }
			}
		};
		TArray<uint8> Used;
		Used.Init(0, NR);
		struct FJoin { int32 EA, EB; };
		TArray<FJoin> Joins;
		TArray<int32> Cand, Wide;
		for (int32 E = 0; E < NR * 2; ++E)
		{
			const int32 Ra = E >> 1;
			if (Net.Roads[Ra].Pts.Num() < 2 || Used[Ra]) continue;
			if (Armed.Contains(static_cast<int64>(Net.Roads[Ra].Uid) * 2 + (E & 1))) continue;
			Near(E, JoinM, Cand);
			if (Cand.Num() != 1) continue;
			const int32 F = Cand[0], Rb = F >> 1;
			if (Rb == Ra || Used[Rb] || F < E) continue;                      // each pair once
			if (Armed.Contains(static_cast<int64>(Net.Roads[Rb].Uid) * 2 + (F & 1))) continue;
			Near(E, FMath::Max(2.0 * JoinM, 0.6), Wide);                      // nothing else lands on the node: it is not a junction (the ends of the two roads themselves do not count; a piece is shorter than a junction is wide)
			Wide.RemoveAll([&](int32 X) { return (X >> 1) == Ra || (X >> 1) == Rb; });
			if (Wide.Num() != 0) continue;
			const FHtsRoad &A = Net.Roads[Ra], &B = Net.Roads[Rb];
			if (A.Cls != B.Cls || FMath::Abs(A.Width - B.Width) > 0.05 || A.bBridge != B.bBridge || A.bTunnel != B.bTunnel || A.bDual != B.bDual || A.bRoundabout != B.bRoundabout || A.Structure != B.Structure) continue;
			// a one-way street is never welded to a two-way one, nor to one that flows the other way round the joint; the posted speed limit has to agree
			if (A.MaxKmh != B.MaxKmh || A.OneWayDir * ((E & 1) == 0 ? -1 : 1) != B.OneWayDir * ((F & 1) == 1 ? -1 : 1)) continue;
			// the roads continue each other: the direction out of the node of one is about opposite to the direction out of the node of the other
			const FVector2d Da = ArmDirOut(A, E & 1), Db = ArmDirOut(B, F & 1);
			if (FVector2d::DotProduct(Da, Db) > -MinDot) continue;
			Used[Ra] = Used[Rb] = 1;
			Joins.Add({ E, F });
		}
		if (Joins.Num() == 0) break;
		TSet<int32> Gone;
		TMap<int32, TPair<int32, int32>> ArmMove;                              // road uid -> (uid, side) its junction arm has after the weld (only the far ends can be armed)
		for (const FJoin& J : Joins)
		{
			FHtsRoad& A = Net.Roads[J.EA >> 1];
			const FHtsRoad B = Net.Roads[J.EB >> 1];
			ArmMove.Add(A.Uid, { A.Uid, 0 });                                  // the far end of A is its first point whichever way it was turned
			ArmMove.Add(B.Uid, { A.Uid, 1 });                                  // the far end of B is the last point of the joined road
			TArray<FVector3d> Pa = A.Pts, Pb = B.Pts;
			if ((J.EA & 1) == 0) Algo::Reverse(Pa);                           // the joint at the end of A
			if ((J.EB & 1) == 1) Algo::Reverse(Pb);                           // ... and at the start of B
			if (FVector3d::Distance(Pa.Last(), Pb[0]) < 0.02) Pb.RemoveAt(0);
			Pa.Append(Pb);
			A.Pts = MoveTemp(Pa);
			if ((J.EA & 1) == 0) A.ReverseTags();                                  // A was turned round: its one-way direction and way offset follow (B's one-way direction is the same as A's now)
			if (B.MaxWeightT > 0.0f && (A.MaxWeightT <= 0.0f || B.MaxWeightT < A.MaxWeightT)) A.MaxWeightT = B.MaxWeightT;
			if (B.MaxHeightM > 0.0f && (A.MaxHeightM <= 0.0f || B.MaxHeightM < A.MaxHeightM)) A.MaxHeightM = B.MaxHeightM;
			A.RealMetres += B.RealMetres;
			if (A.Ref.IsEmpty()) A.Ref = B.Ref;
			if (A.Name.IsEmpty()) A.Name = B.Name;
			if (A.Surface.IsEmpty()) A.Surface = B.Surface;
			if (A.Lanes.IsEmpty()) A.Lanes = B.Lanes;
			Gone.Add(J.EB >> 1);
			++Total;
		}
		for (FHtsJunction& Jn : Net.Junctions)
		{
			for (FHtsJunctionArm& Arm : Jn.Arms)
			{
				if (const TPair<int32, int32>* Mv = ArmMove.Find(Arm.Uid)) { Arm.Uid = Mv->Key; Arm.Side = Mv->Value; }
			}
		}
		TArray<FHtsRoad> Keep;
		Keep.Reserve(NR);
		for (int32 r = 0; r < NR; ++r) { if (!Gone.Contains(r)) Keep.Add(MoveTemp(Net.Roads[r])); }
		Net.Roads = MoveTemp(Keep);
		Net.Reindex();
	}
	if (Total > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: weld: %d joints between pieces of one road removed"), Total);
	return Total;
}

void HtsNetworkOps::LiftDecksOverRoads(FHtsRoadNetwork& Net, const FHtsClearanceOptions& Opt, FHtsClearanceStats& Stats, bool bMeasureOnly)
{
	Stats = FHtsClearanceStats();
	if (!Opt.bEnabled && !bMeasureOnly) return;
	Net.Reindex();
	const int32 NR = Net.Roads.Num();
	const double G = FMath::Max(Opt.MaxGrade, 0.01);
	auto IsLiftDeck = [](const FHtsRoad& R) { return R.bBridge && !R.bTunnel && R.Pts.Num() >= 2; };
	// every road (decks pass under decks too) and every junction surface, sampled: the things a deck may lie over
	struct FSample { float X, Y, Z, S, Half; int32 Road, Junction; };
	TArray<FSample> Samples;
	TArray<TArray<int32>> RoadSamples;
	RoadSamples.SetNum(NR);
	TArray<double> LenOf;
	LenOf.Init(0.0, NR);
	TArray<double> HalfOf;
	for (const FHtsRoad& R : Net.Roads) HalfOf.Add(HalfWidthOf(R));
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		LenOf[r] = Len2D(R.Pts);
		if (R.bTunnel || R.Pts.Num() < 2) continue;
		double Acc = 0.0, Next = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			while (Next <= Acc + L && L > 1e-6)
			{
				const FVector3d Q = A + (B - A) * ((Next - Acc) / L);
				RoadSamples[r].Add(Samples.Num());
				Samples.Add({ static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Next), static_cast<float>(HalfOf[r]), r, -1 });
				Next += 2.0;
			}
			Acc += L;
		}
	}
	for (int32 j = 0; j < Net.Junctions.Num(); ++j)                                // the surface of every junction
	{
		const FHtsJunction& J = Net.Junctions[j];
		Samples.Add({ static_cast<float>(J.X), static_cast<float>(J.Y), static_cast<float>(J.Z), 0.0f, static_cast<float>(FMath::Max(0.6 * J.R, 3.0)), -1, j });
	}
	const double GS = 12.0;
	TMap<uint64, TArray<int32>> Grid;
	for (int32 i = 0; i < Samples.Num(); ++i) Grid.FindOrAdd(CellKey2(FMath::FloorToInt(Samples[i].X / GS), FMath::FloorToInt(Samples[i].Y / GS))).Add(i);
	TMap<uint64, TArray<int32>> JGrid;
	for (int32 j = 0; j < Net.Junctions.Num(); ++j) JGrid.FindOrAdd(CellKey2(FMath::FloorToInt(Net.Junctions[j].X / 40.0), FMath::FloorToInt(Net.Junctions[j].Y / 40.0))).Add(j);
	auto JoinedAt = [&](int32 Ra, int32 Rb, double X, double Y)                  // the two roads are arms of one junction near the place: they join there
	{
		const int32 UidA = Net.Roads[Ra].Uid, UidB = Net.Roads[Rb].Uid;
		const int32 Gx = FMath::FloorToInt(X / 40.0), Gy = FMath::FloorToInt(Y / 40.0);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* Lj = JGrid.Find(CellKey2(Gx + dx, Gy + dy));
			if (!Lj) continue;
			for (int32 j : *Lj)
			{
				const FHtsJunction& Jn = Net.Junctions[j];
				if (FVector2d::Distance(FVector2d(Jn.X, Jn.Y), FVector2d(X, Y)) >= Opt.JunctionM + Jn.R * 0.5) continue;
				bool bA = false, bB = false;
				for (const FHtsJunctionArm& Arm : Jn.Arms) { if (Arm.Uid == UidA) bA = true; if (Arm.Uid == UidB) bB = true; }
				if (bA && bB) return true;
			}
		}
		return false;
	};
	// the ends of the decks: where a deck meets a junction of other roads it may keep EndLiftM of its lift (they follow), at a tunnel it keeps none, a free end may keep all
	TMap<int64, int32> EndJunction;                                              // (uid, side) -> junction index
	TSet<int32> TunnelJunction;
	for (int32 j = 0; j < Net.Junctions.Num(); ++j)
	{
		const FHtsJunction& J = Net.Junctions[j];
		if (J.Arms.Num() < 2) continue;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			EndJunction.Add(static_cast<int64>(A.Uid) * 2 + A.Side, j);
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri != INDEX_NONE && Net.Roads[Ri].bTunnel) TunnelJunction.Add(j);
		}
	}
	auto EndCap = [&](int32 r, int32 Side)
	{
		const int32* Jp = EndJunction.Find(static_cast<int64>(Net.Roads[r].Uid) * 2 + Side);
		if (!Jp) return Opt.MaxLiftM;
		return TunnelJunction.Contains(*Jp) ? 0.0 : Opt.EndLiftM;
	};
	TArray<TArray<double>> Need, Lift;
	Need.SetNum(NR);
	Lift.SetNum(NR);
	TArray<double> EndOf0, EndOf1;                                               // the lift each deck ends with
	EndOf0.Init(0.0, NR);
	EndOf1.Init(0.0, NR);
	TSet<int32> LiftedRoads, ShortRoads;
	for (int32 Pass = 0; Pass < 2; ++Pass)                                        // a second pass sees the decks that the first one raised (three levels)
	{
		// 1. what every deck sample needs: the lift that puts it ClearM above the highest road under it
		bool bAnyNeed = false;
		for (int32 r = 0; r < NR; ++r)
		{
			Need[r].Reset();
			Lift[r].Reset();
			if (!IsLiftDeck(Net.Roads[r]) || RoadSamples[r].Num() < 2) continue;
			const TArray<int32>& Ix = RoadSamples[r];
			Need[r].Init(0.0, Ix.Num());
			for (int32 q = 0; q < Ix.Num(); ++q)
			{
				const FSample& a = Samples[Ix[q]];
				const int32 Gx = FMath::FloorToInt(a.X / GS), Gy = FMath::FloorToInt(a.Y / GS);
				for (int32 dx = -3; dx <= 3; ++dx) for (int32 dy = -3; dy <= 3; ++dy)
				{
					const TArray<int32>* Lc = Grid.Find(CellKey2(Gx + dx, Gy + dy));
					if (!Lc) continue;
					for (int32 bi : *Lc)
					{
						const FSample& b = Samples[bi];
						if (b.Road == r && FMath::Abs(b.S - a.S) < Opt.SameRoadArcM) continue;
						const double Dz = static_cast<double>(a.Z) - b.Z;
						if (Dz < Opt.MinDz || Dz >= Opt.ClearM) continue;
						const double D = FMath::Sqrt(FMath::Square(static_cast<double>(a.X - b.X)) + FMath::Square(static_cast<double>(a.Y - b.Y)));
						if (D >= a.Half + b.Half + Opt.ReachM) continue;
						if (b.Junction >= 0)
						{
							bool bArm = false;
							for (const FHtsJunctionArm& Arm : Net.Junctions[b.Junction].Arms) { if (Arm.Uid == Net.Roads[r].Uid) { bArm = true; break; } }
							if (bArm) continue;
						}
						else if (JoinedAt(r, b.Road, a.X, a.Y) || JoinedAt(r, b.Road, b.X, b.Y)) continue;
						Need[r][q] = FMath::Max(Need[r][q], FMath::Min(static_cast<double>(b.Z) + Opt.ClearM - a.Z, Opt.MaxLiftM));
						bAnyNeed = true;
					}
				}
			}
		}
		if (!bAnyNeed) break;
		if (bMeasureOnly)
		{
			for (int32 r = 0; r < NR; ++r)
			{
				int32 Worst = -1;
				for (int32 q = 0; q < Need[r].Num(); ++q) { if (Need[r][q] >= 0.2 && (Worst < 0 || Need[r][q] > Need[r][Worst])) Worst = q; }
				if (Worst < 0) continue;
				const FSample& W = Samples[RoadSamples[r][Worst]];
				++Stats.Short; Stats.ShortAt.Add(FVector3d(W.X, W.Y, W.Z)); Stats.ShortUid.Add(Net.Roads[r].Uid);
			}
			return;
		}
		// 2. the lift of every deck: the need, faded out at most MaxGrade, never more than the ends allow
		auto Shape = [&](int32 r, double E0, double E1)
		{
			const TArray<int32>& Ix = RoadSamples[r];
			const int32 Ns = Ix.Num();
			TArray<double>& Lf = Lift[r];
			Lf = Need[r];
			const double Len = LenOf[r];
			const double SLast = Samples[Ix.Last()].S;
			Lf[0] = FMath::Max(Lf[0], E0);
			Lf[Ns - 1] = FMath::Max(Lf[Ns - 1], E1 - G * (Len - SLast));
			for (int32 q = 1; q < Ns; ++q) Lf[q] = FMath::Max(Lf[q], Lf[q - 1] - G * (Samples[Ix[q]].S - Samples[Ix[q - 1]].S));
			for (int32 q = Ns - 2; q >= 0; --q) Lf[q] = FMath::Max(Lf[q], Lf[q + 1] - G * (Samples[Ix[q + 1]].S - Samples[Ix[q]].S));
			const double Cap0 = EndCap(r, 0), Cap1 = EndCap(r, 1);
			for (int32 q = 0; q < Ns; ++q)
			{
				const double S = Samples[Ix[q]].S;
				Lf[q] = FMath::Clamp(Lf[q], 0.0, FMath::Min(Cap0 + G * S, Cap1 + G * (Len - S)));
			}
			EndOf0[r] = Lf[0];
			EndOf1[r] = FMath::Clamp(FMath::Max(E1, Lf[Ns - 1] - G * (Len - SLast)), 0.0, Cap1);
		};
		for (int32 r = 0; r < NR; ++r) { if (Need[r].Num() > 0) Shape(r, 0.0, 0.0); }
		// the decks that meet at a node (one viaduct cut into pieces) end at one height
		for (int32 Round = 0; Round < 4; ++Round)
		{
			bool bChanged = false;
			for (const FHtsJunction& J : Net.Junctions)
			{
				if (J.Arms.Num() < 2) continue;
				TArray<TPair<int32, int32>, TInlineAllocator<8>> Decks;           // (road index, side)
				double E = 0.0;
				for (const FHtsJunctionArm& A : J.Arms)
				{
					const int32 Ri = Net.FindRoad(A.Uid);
					if (Ri == INDEX_NONE || Need[Ri].Num() == 0) continue;
					Decks.Add(TPair<int32, int32>(Ri, A.Side));
					E = FMath::Max(E, A.Side == 0 ? EndOf0[Ri] : EndOf1[Ri]);
				}
				if (Decks.Num() < 2 || E < 0.01) continue;
				for (const TPair<int32, int32>& D : Decks)
				{
					const double Have = D.Value == 0 ? EndOf0[D.Key] : EndOf1[D.Key];
					if (Have >= E - 0.01) continue;
					Shape(D.Key, D.Value == 0 ? E : EndOf0[D.Key], D.Value == 1 ? E : EndOf1[D.Key]);
					bChanged = true;
				}
			}
			if (!bChanged) break;
		}
		// 3. the lift is applied to the points of the deck (a deck with few points gets some, so that the lift can follow its shape)
		for (int32 r = 0; r < NR; ++r)
		{
			if (Lift[r].Num() == 0) continue;
			double Mx = 0.0;
			for (const double V : Lift[r]) Mx = FMath::Max(Mx, V);
			if (Mx < 0.02 && EndOf0[r] < 0.02 && EndOf1[r] < 0.02) continue;
			FHtsRoad& R = Net.Roads[r];
			TArray<FVector3d> Dense;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				Dense.Add(R.Pts[i]);
				const double L = FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
				const int32 Extra = FMath::Min(static_cast<int32>(L / 4.0), 40);
				for (int32 k = 1; k <= Extra; ++k) Dense.Add(R.Pts[i] + (R.Pts[i + 1] - R.Pts[i]) * (static_cast<double>(k) / (Extra + 1)));
			}
			Dense.Add(R.Pts.Last());
			const TArray<int32>& Ix = RoadSamples[r];
			const double SLast = Samples[Ix.Last()].S, Len = LenOf[r];
			double S = 0.0;
			for (int32 i = 0; i < Dense.Num(); ++i)
			{
				if (i > 0) S += FVector2d::Distance(HtsXy(Dense[i - 1]), HtsXy(Dense[i]));
				double V;
				if (S >= SLast)
				{
					const double T = Len - SLast > 1e-6 ? FMath::Clamp((S - SLast) / (Len - SLast), 0.0, 1.0) : 1.0;
					V = Lift[r].Last() + (EndOf1[r] - Lift[r].Last()) * T;
				}
				else
				{
					const int32 K = FMath::Clamp(static_cast<int32>(S / 2.0), 0, Ix.Num() - 2);
					const double T = (S - Samples[Ix[K]].S) / FMath::Max(Samples[Ix[K + 1]].S - Samples[Ix[K]].S, 1e-6);
					V = Ix.Num() >= 2 ? Lift[r][K] + (Lift[r][K + 1] - Lift[r][K]) * FMath::Clamp(T, 0.0, 1.0) : Lift[r][0];
				}
				Dense[i].Z += V;
			}
			R.Pts = MoveTemp(Dense);
			for (int32 q = 0; q < Ix.Num(); ++q) Samples[Ix[q]].Z = static_cast<float>(Samples[Ix[q]].Z + Lift[r][q]);          // the next pass sees the new heights
			if (!LiftedRoads.Contains(r)) { LiftedRoads.Add(r); ++Stats.Decks; Stats.LiftedM += Len; }
			Stats.MaxLiftM = FMath::Max(Stats.MaxLiftM, Mx);
			for (int32 q = 0; q < Ix.Num() && !ShortRoads.Contains(r); ++q) { if (Need[r][q] - Lift[r][q] > 0.2) { ShortRoads.Add(r); ++Stats.Short; const FSample& W = Samples[Ix[q]]; Stats.ShortAt.Add(FVector3d(W.X, W.Y, W.Z)); Stats.ShortUid.Add(Net.Roads[r].Uid); } }
		}
	}
	// the junctions at the ends of lifted decks take the height of the decks (the other roads follow in ReconcileStructureHeights)
	if (Stats.Decks > 0)
	{
		for (FHtsJunction& J : Net.Junctions)
		{
			double Zs = 0.0;
			int32 NS = 0;
			for (const FHtsJunctionArm& A : J.Arms)
			{
				const int32 Ri = Net.FindRoad(A.Uid);
				if (Ri == INDEX_NONE || !LiftedRoads.Contains(Ri)) continue;
				Zs += A.Side == 0 ? Net.Roads[Ri].Pts[0].Z : Net.Roads[Ri].Pts.Last().Z;
				++NS;
			}
			if (NS > 0 && FMath::Abs(Zs / NS - J.Z) > 0.02) J.Z = Zs / NS;
		}
		Net.Reindex();
	}
}

int32 HtsNetworkOps::ReconcileStructureHeights(FHtsRoadNetwork& Net, double BlendM, double MaxStepM)
{
	int32 Changed = 0;
	for (FHtsJunction& J : Net.Junctions)
	{
		double Zs = 0.0;
		int32 NS = 0;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || Net.Roads[Ri].Pts.Num() < 2 || !IsStructureRoad(Net.Roads[Ri])) continue;
			Zs += A.Side == 0 ? Net.Roads[Ri].Pts[0].Z : Net.Roads[Ri].Pts.Last().Z;
			++NS;
		}
		if (NS == 0) continue;
		const double Zt = Zs / NS;
		bool bAny = false;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || IsStructureRoad(Net.Roads[Ri])) continue;
			FHtsRoad& R = Net.Roads[Ri];
			if (R.Pts.Num() < 2) continue;
			const double ZEnd = A.Side == 0 ? R.Pts[0].Z : R.Pts.Last().Z;
			const double Delta = Zt - ZEnd;
			if (FMath::Abs(Delta) < 0.05 || FMath::Abs(Delta) > MaxStepM) continue;
			const double L = Len2D(R.Pts);
			const double Blend = FMath::Max(1.0, FMath::Min(BlendM, 0.6 * L));
			double S = 0.0;
			for (int32 k = 0; k < R.Pts.Num(); ++k)
			{
				const int32 I = A.Side == 0 ? k : R.Pts.Num() - 1 - k;
				if (k > 0) S += FVector2d::Distance(HtsXy(R.Pts[I]), HtsXy(R.Pts[A.Side == 0 ? I - 1 : I + 1]));
				if (S >= Blend) break;
				const double T = S / Blend;
				R.Pts[I].Z += Delta * (1.0 - T * T * (3.0 - 2.0 * T));
			}
			++Changed; bAny = true;
		}
		if (bAny) J.Z = Zt;
	}
	if (Changed > 0) UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: structure heights: %d road ends took the height of the bridge or tunnel they lead to"), Changed);
	return Changed;
}

int32 HtsNetworkOps::SplitCrossings(FHtsRoadNetwork& Net, const FHtsCrossOptions& Opt)
{
	if (!Opt.bEnabled) return 0;
	const double GS = 16.0;
	const int32 NR = Net.Roads.Num();
	TMap<uint64, TArray<FSegRef>> Grid;
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		if (IsDeck(R)) continue;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / GS), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / GS);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / GS), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / GS);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.FindOrAdd(CellKey2(X, Y)).Add({ r, i });
		}
	}
	TMap<uint64, TArray<int32>> JGrid;
	for (int32 j = 0; j < Net.Junctions.Num(); ++j) JGrid.FindOrAdd(CellKey2(FMath::FloorToInt(Net.Junctions[j].X / 40.0), FMath::FloorToInt(Net.Junctions[j].Y / 40.0))).Add(j);
	auto NearJunction = [&](const FVector2d& P)
	{
		const int32 Gx = FMath::FloorToInt(P.X / 40.0), Gy = FMath::FloorToInt(P.Y / 40.0);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* L = JGrid.Find(CellKey2(Gx + dx, Gy + dy));
			if (!L) continue;
			for (int32 j : *L) { if (FVector2d::Distance(FVector2d(Net.Junctions[j].X, Net.Junctions[j].Y), P) < Net.Junctions[j].R + Opt.JunctionM) return true; }
		}
		return false;
	};
	auto ArcAt = [&](int32 r, int32 Seg, double T)
	{
		const FHtsRoad& R = Net.Roads[r];
		double A = 0.0;
		for (int32 i = 0; i < Seg; ++i) A += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
		return A + T * FVector2d::Distance(HtsXy(R.Pts[Seg]), HtsXy(R.Pts[Seg + 1]));
	};
	TArray<TArray<double>> Cuts;
	Cuts.SetNum(NR);
	int32 Crossings = 0;
	for (const TPair<uint64, TArray<FSegRef>>& Cell : Grid)
	{
		const TArray<FSegRef>& L = Cell.Value;
		for (int32 a = 0; a < L.Num(); ++a) for (int32 b = a + 1; b < L.Num(); ++b)
		{
			const bool bSame = L[a].Road == L[b].Road;
			if (bSame && FMath::Abs(L[a].Seg - L[b].Seg) <= 2) continue;               // neighbouring segments of one road only touch
			const FHtsRoad &Ra = Net.Roads[L[a].Road], &Rb = Net.Roads[L[b].Road];
			const FVector3d &A0 = Ra.Pts[L[a].Seg], &A1 = Ra.Pts[L[a].Seg + 1], &B0 = Rb.Pts[L[b].Seg], &B1 = Rb.Pts[L[b].Seg + 1];
			const FVector2d D1 = HtsXy(A1) - HtsXy(A0), D2 = HtsXy(B1) - HtsXy(B0);
			const double Den = Cross2(D1, D2);
			if (FMath::Abs(Den) < 1e-9) continue;
			const double Ta = Cross2(HtsXy(B0) - HtsXy(A0), D2) / Den, Tb = Cross2(HtsXy(B0) - HtsXy(A0), D1) / Den;
			if (Ta < -1e-9 || Ta >= 1.0 - 1e-9 || Tb < -1e-9 || Tb >= 1.0 - 1e-9) continue;          // half open: a crossing at a vertex of a road or of a river is found once, not never
			const FVector2d P = HtsXy(A0) + D1 * Ta;
			if (CellKey2(FMath::FloorToInt(P.X / GS), FMath::FloorToInt(P.Y / GS)) != Cell.Key) continue;       // the cell that holds the crossing reports it, once
			const double Za = A0.Z + (A1.Z - A0.Z) * Ta, Zb = B0.Z + (B1.Z - B0.Z) * Tb;
			if (FMath::Abs(Za - Zb) >= Opt.MaxDz || NearJunction(P)) continue;
			const double Sa = ArcAt(L[a].Road, L[a].Seg, Ta), Sb = ArcAt(L[b].Road, L[b].Seg, Tb);
			if (bSame && FMath::Abs(Sa - Sb) < 12.0) continue;                          // a road that turns back on itself within 12 m is a hairpin, not a crossing
			Cuts[L[a].Road].Add(Sa);
			Cuts[L[b].Road].Add(Sb);
			++Crossings;
		}
	}
	if (Crossings == 0) return 0;
	int32 NextUid = 0;
	for (const FHtsRoad& R : Net.Roads) NextUid = FMath::Max(NextUid, R.Uid + 1);
	for (int32 r = 0; r < NR; ++r)
	{
		TArray<double>& C = Cuts[r];
		if (C.Num() == 0) continue;
		C.Sort();
		const double Len = Len2D(Net.Roads[r].Pts);
		TArray<double> Use;
		for (double S : C) { if (S < Opt.EndM || S > Len - Opt.EndM) continue; if (Use.Num() && S - Use.Last() < 3.0) continue; Use.Add(S); }
		for (int32 k = Use.Num() - 1; k >= 0; --k) SplitRoadAt(Net, r, Use[k], NextUid);               // from the far end so that the arclengths of the earlier cuts stay valid
	}
	Net.Reindex();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: crossings: %d places where two roads cross at one level without a node were split"), Crossings);
	return Crossings;
}
