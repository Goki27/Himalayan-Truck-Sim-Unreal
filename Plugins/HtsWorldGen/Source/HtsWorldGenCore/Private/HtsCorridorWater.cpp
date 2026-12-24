#include "HtsCorridorWater.h"
#include "HtsGeodesy.h"
#include "Misc/FileHelper.h"

namespace
{
	// class values per waterway kind: width and water depth, metres. Design values (no survey of the corridor's streams): the river width is the Kosi's own OSM width tag
	// (10 m on 3 of its ways in the box), the others are typical Kumaon gadhera / gul (irrigation channel) sizes; labelled "class" in water.json and in W05.
	struct FWtClass { const TCHAR* Kind; double WidthM, DepthM; };
	const FWtClass CwClasses[] = { { TEXT("river"), 10.0, 0.8 }, { TEXT("stream"), 2.0, 0.3 }, { TEXT("brook"), 1.0, 0.2 }, { TEXT("canal"), 3.0, 1.0 },
		{ TEXT("drain"), 1.5, 0.4 }, { TEXT("ditch"), 1.0, 0.3 } };
	constexpr double CwLakeDepthM = 2.0;          // design value
	constexpr double CwEdgeTolM = 0.05;           // W02: a bank may sit this much under the surface (the 16-bit terrain's rounding is 0.8 cm at the corridor's z scale)

	bool CwFlag(const FHtsOsmTagList& T, const TCHAR* Key) { const FString* V = T.Find(Key); return V && !V->Equals(TEXT("no"), ESearchCase::IgnoreCase); }
	FString CwTag(const FHtsOsmTagList& T, const TCHAR* Key) { const FString* V = T.Find(Key); return V ? *V : FString(); }
	bool CwSmall(const FString& Kind) { return Kind == TEXT("stream") || Kind == TEXT("brook") || Kind == TEXT("ditch") || Kind == TEXT("drain"); }
	FString CwName(const FHtsOsmTagList& T) { FString N = CwTag(T, TEXT("name:en")); return N.IsEmpty() ? CwTag(T, TEXT("name")) : N; }

	/** An area of flowing water (its shape gives a river's width), not a lake. */
	bool CwRiverArea(const FHtsOsmTagList& T)
	{
		const FString W = CwTag(T, TEXT("water"));
		return CwTag(T, TEXT("waterway")) == TEXT("riverbank") || W == TEXT("river") || W == TEXT("stream") || W == TEXT("canal") || W == TEXT("ditch") || W == TEXT("drain") || W == TEXT("rapids");
	}
	bool CwStillArea(const FHtsOsmTagList& T)
	{
		if (CwRiverArea(T)) return false;
		const FString L = CwTag(T, TEXT("landuse"));
		return CwTag(T, TEXT("natural")) == TEXT("water") || L == TEXT("reservoir") || L == TEXT("basin");
	}

	bool CwInside(const TArray<FVector2d>& Ring, const FVector2d& P)
	{
		bool bIn = false;
		for (int32 i = 0, j = Ring.Num() - 1; i < Ring.Num(); j = i++)
			if ((Ring[i].Y > P.Y) != (Ring[j].Y > P.Y) && P.X < (Ring[j].X - Ring[i].X) * (P.Y - Ring[i].Y) / (Ring[j].Y - Ring[i].Y) + Ring[i].X) bIn = !bIn;
		return bIn;
	}

	/** Distance from P along the unit direction D to the ring's boundary (the nearest crossing), or -1. */
	double CwRay(const TArray<FVector2d>& Ring, const FVector2d& P, const FVector2d& D)
	{
		double Best = -1.0;
		for (int32 i = 0, j = Ring.Num() - 1; i < Ring.Num(); j = i++)
		{
			const FVector2d E = Ring[i] - Ring[j];
			const double Den = D.X * E.Y - D.Y * E.X;
			if (FMath::Abs(Den) < 1e-12) continue;
			const FVector2d W = Ring[j] - P;
			const double T = (W.X * E.Y - W.Y * E.X) / Den, U = (W.X * D.Y - W.Y * D.X) / Den;
			if (T >= 0.0 && U >= 0.0 && U <= 1.0 && (Best < 0.0 || T < Best)) Best = T;
		}
		return Best;
	}

	/** Segment AB against CD: the parameters (t on AB, u on CD) of the crossing. */
	bool CwCross(const FVector2d& A, const FVector2d& B, const FVector2d& Cc, const FVector2d& D, double& T, double& U)
	{
		const FVector2d R = B - A, S = D - Cc;
		const double Den = R.X * S.Y - R.Y * S.X;
		if (FMath::Abs(Den) < 1e-12) return false;
		const FVector2d W = Cc - A;
		T = (W.X * S.Y - W.Y * S.X) / Den; U = (W.X * R.Y - W.Y * R.X) / Den;
		return T >= 0.0 && T <= 1.0 && U >= 0.0 && U <= 1.0;
	}

	FVector2d CwNormal(const TArray<FVector3d>& P, int32 i)
	{
		const FVector3d& A = P[FMath::Max(i - 1, 0)];
		const FVector3d& B = P[FMath::Min(i + 1, P.Num() - 1)];
		FVector2d D(B.X - A.X, B.Y - A.Y);
		const double L = D.Size();
		return L > 1e-9 ? FVector2d(-D.Y / L, D.X / L) : FVector2d(1, 0);
	}

	/** The way's nodes in grid metres, split where a node is missing from the snapshot. */
	void CwRuns(const FHtsCorridorOsm& Osm, const HtsGeodesy::FTransverseMercator& G, const TArray<int64>& Refs, TArray<TArray<FVector2d>>& Out)
	{
		Out.Reset();
		TArray<FVector2d>* Cur = nullptr;
		for (int64 Id : Refs)
		{
			const int32 N = Osm.FindNode(Id);
			if (N == INDEX_NONE) { Cur = nullptr; continue; }
			if (!Cur) Cur = &Out.AddDefaulted_GetRef();
			Cur->Add(G.Forward(Osm.Nodes[N].Lat, Osm.Nodes[N].Lon));
		}
	}

	/** Pieces of a line inside the box (x0..x1, y0..y1): each crossing of the edge becomes an end point. */
	void CwClip(const TArray<FVector2d>& L, double X0, double X1, double Y0, double Y1, TArray<TArray<FVector2d>>& Out)
	{
		auto In = [&](const FVector2d& P) { return P.X >= X0 && P.X <= X1 && P.Y >= Y0 && P.Y <= Y1; };
		auto Edge = [&](const FVector2d& A, const FVector2d& B)    // the box edge crossing between A (in) and B (out)
		{
			double T = 1.0;
			const FVector2d D = B - A;
			if (D.X > 0) T = FMath::Min(T, (X1 - A.X) / D.X); else if (D.X < 0) T = FMath::Min(T, (X0 - A.X) / D.X);
			if (D.Y > 0) T = FMath::Min(T, (Y1 - A.Y) / D.Y); else if (D.Y < 0) T = FMath::Min(T, (Y0 - A.Y) / D.Y);
			return A + D * FMath::Clamp(T, 0.0, 1.0);
		};
		TArray<FVector2d>* Cur = nullptr;
		for (int32 i = 0; i < L.Num(); ++i)
		{
			if (In(L[i]))
			{
				if (!Cur) { Cur = &Out.AddDefaulted_GetRef(); if (i > 0) Cur->Add(Edge(L[i], L[i - 1])); }
				Cur->Add(L[i]);
			}
			else if (Cur) { Cur->Add(Edge(L[i - 1], L[i])); Cur = nullptr; }
		}
	}

	/** Closed rings from the outer members of a multipolygon (ways joined end to end); OutOpen counts the chains that do not close. */
	void CwRings(const FHtsCorridorOsm& Osm, const HtsGeodesy::FTransverseMercator& G, const FHtsOsmRelRec& Rl, TArray<TArray<FVector2d>>& Out, int32& OutOpen)
	{
		TArray<TArray<int64>> Chains;
		for (int32 m = 0; m < Rl.Ways.Num(); ++m)
		{
			if (Rl.Roles[m] == TEXT("inner")) continue;
			const FHtsOsmWayRec* W = Osm.Ways.FindByPredicate([Id = Rl.Ways[m]](const FHtsOsmWayRec& X) { return X.Id == Id; });
			if (W && W->Refs.Num() > 1) Chains.Add(W->Refs);
		}
		while (Chains.Num())
		{
			TArray<int64> Ring = Chains.Pop();
			bool bGrew = true;
			while (Ring[0] != Ring.Last() && bGrew)
			{
				bGrew = false;
				for (int32 k = 0; k < Chains.Num() && !bGrew; ++k)
				{
					TArray<int64>& Q = Chains[k];
					if (Q[0] == Ring.Last()) { Ring.Append(Q.GetData() + 1, Q.Num() - 1); bGrew = true; }
					else if (Q.Last() == Ring.Last()) { for (int32 j = Q.Num() - 2; j >= 0; --j) Ring.Add(Q[j]); bGrew = true; }
					if (bGrew) Chains.RemoveAtSwap(k);
				}
			}
			if (Ring[0] != Ring.Last()) { ++OutOpen; continue; }
			TArray<TArray<FVector2d>> Runs;
			CwRuns(Osm, G, Ring, Runs);
			if (Runs.Num() != 1 || Runs[0].Num() < 4) { ++OutOpen; continue; }     // a node outside the box: not whole
			Runs[0].Pop();
			Out.Add(MoveTemp(Runs[0]));
		}
	}
}

bool HtsCorridorWater::ClassOf(const FString& Kind, double& OutWidthM, double& OutDepthM)
{
	for (const FWtClass& K : CwClasses) if (Kind == K.Kind) { OutWidthM = K.WidthM; OutDepthM = K.DepthM; return true; }
	return false;
}

double HtsCorridorWater::ParseWidthM(const FString& Value)
{
	FString V = Value.TrimStartAndEnd();
	if (V.EndsWith(TEXT("m"))) V = V.LeftChop(1).TrimEnd();
	if (V.IsEmpty() || !V.IsNumeric()) return -1.0;
	const double W = FCString::Atod(*V);
	return FMath::IsFinite(W) && W > 0.0 && W <= 2000.0 ? W : -1.0;
}

void HtsCorridorWater::Surface(const TArray<double>& Floor, TArray<double>& Out)
{
	// blocks of (mean, count); a block that is higher than the one before it breaks the order and is pooled with it, again until the order holds
	TArray<double> Mean; TArray<int32> Count;
	for (const double F : Floor)
	{
		Mean.Add(F); Count.Add(1);
		while (Mean.Num() > 1 && Mean.Last() > Mean[Mean.Num() - 2])
		{
			const int32 B = Mean.Num() - 1, A = B - 1;
			Mean[A] = (Mean[A] * Count[A] + Mean[B] * Count[B]) / (Count[A] + Count[B]);
			Count[A] += Count[B];
			Mean.Pop(); Count.Pop();
		}
	}
	Out.Reset(Floor.Num());
	for (int32 b = 0; b < Mean.Num(); ++b) for (int32 k = 0; k < Count[b]; ++k) Out.Add(Mean[b]);
}

void HtsCorridorWater::MarkCovered(FResult& W, const HtsCorridor::FCorridor& C, double MarginM)
{
	// the road segments that are not bridges in a grid of 64 m cells; each course point looks at its own cell and the eight around it (a segment is filed under every cell its box touches)
	constexpr double Cell = 64.0;
	struct FSeg { FVector2d A, B; double Reach; int32 Road; double S0; };
	TArray<FSeg> Segs;
	TMap<FIntPoint, TArray<int32>> Grid;
	for (int32 RoadIdx = 0; RoadIdx < C.Roads.Num(); ++RoadIdx)
	{
		const HtsCorridor::FRoad& Rd = C.Roads[RoadIdx];
		double Cum = 0.0;
		if (Rd.bBridge) continue;
		const double Reach = 0.5 * Rd.Width.FinalM + MarginM;
		for (int32 i = 0; i + 1 < Rd.Centre.Num(); ++i)
		{
			const FSeg S{ FVector2d(Rd.Centre[i]), FVector2d(Rd.Centre[i + 1]), Reach, RoadIdx, Cum };
			Cum += FVector2d(Rd.Centre[i + 1] - Rd.Centre[i]).Size();
			const int32 Id = Segs.Add(S);
			const FIntPoint Lo(FMath::FloorToInt(FMath::Min(S.A.X, S.B.X) / Cell), FMath::FloorToInt(FMath::Min(S.A.Y, S.B.Y) / Cell));
			const FIntPoint Hi(FMath::FloorToInt(FMath::Max(S.A.X, S.B.X) / Cell), FMath::FloorToInt(FMath::Max(S.A.Y, S.B.Y) / Cell));
			for (int32 x = Lo.X; x <= Hi.X; ++x) for (int32 y = Lo.Y; y <= Hi.Y; ++y) Grid.FindOrAdd(FIntPoint(x, y)).Add(Id);
		}
	}
	for (FRiver& R : W.Rivers)
	{
		R.Covered.Init(false, R.Pts.Num()); R.CoveredBy.Init(INDEX_NONE, R.Pts.Num()); R.CoveredS.Init(0.0, R.Pts.Num());
		for (int32 i = 0; i < R.Pts.Num(); ++i)
		{
			const FVector2d P(R.Pts[i]);
			const FIntPoint Pc(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell));
			for (int32 dx = -1; dx <= 1 && !R.Covered[i]; ++dx) for (int32 dy = -1; dy <= 1 && !R.Covered[i]; ++dy)
				if (const TArray<int32>* L = Grid.Find(FIntPoint(Pc.X + dx, Pc.Y + dy)))
					for (const int32 Id : *L)
					{
						const FSeg& S = Segs[Id];
						const FVector2d D = S.B - S.A;
						const double T = FMath::Clamp(D.SizeSquared() > 0.0 ? FVector2d::DotProduct(P - S.A, D) / D.SizeSquared() : 0.0, 0.0, 1.0);
						if ((P - (S.A + D * T)).Size() <= S.Reach) { R.Covered[i] = true; R.CoveredBy[i] = S.Road; R.CoveredS[i] = S.S0 + T * D.Size(); break; }
					}
		}
	}
}

double HtsCorridorWater::GroundAt(const HtsCorridor::FTerrain& T, double X, double Y)
{
	const double C = (X - T.X0) / T.QuadM, R = (T.Y0 - Y) / T.QuadM;
	if (!(C >= 0.0 && R >= 0.0 && C <= T.Verts - 1 && R <= T.Verts - 1)) return std::numeric_limits<double>::quiet_NaN();
	const int32 C0 = FMath::Min(static_cast<int32>(C), T.Verts - 2), R0 = FMath::Min(static_cast<int32>(R), T.Verts - 2);
	const double Fc = C - C0, Fr = R - R0;
	return FMath::Lerp(FMath::Lerp(T.HeightM(C0, R0), T.HeightM(C0 + 1, R0), Fc), FMath::Lerp(T.HeightM(C0, R0 + 1), T.HeightM(C0 + 1, R0 + 1), Fc), Fr);
}

bool HtsCorridorWater::Build(const FHtsCorridorOsm& Osm, const HtsGeodesy::FTransverseMercator& G, const HtsCorridor::FTerrain& T, const FSpec& S, FResult& Out, FString& OutError)
{
	Out = FResult();
	if (T.Verts < 2 || T.R16.Num() != int64(T.Verts) * T.Verts || !(T.QuadM > 0.0) || !(T.ZScale > 0.0)) { OutError = TEXT("water: empty or broken terrain"); return false; }
	if (!(S.StepM > 0.0) || !(S.SnapM >= 0.0) || !(S.MinLengthM >= 0.0)) { OutError = TEXT("water: bad spec"); return false; }
	const double X0 = T.X0, X1 = T.X0 + (T.Verts - 1) * T.QuadM, Y1 = T.Y0, Y0 = T.Y0 - (T.Verts - 1) * T.QuadM;
	// the areas first: river areas give widths, still water areas become lakes
	TArray<TArray<FVector2d>> RiverAreas;
	auto AddLake = [&](int64 Id, bool bRel, const FHtsOsmTagList& Tags, TArray<FVector2d>&& Ring)
	{
		for (const FVector2d& P : Ring) if (!(P.X >= X0 && P.X <= X1 && P.Y >= Y0 && P.Y <= Y1)) { ++Out.SkippedOutside; return; }
		FLake L; L.Id = Id; L.bRelation = bRel; L.Name = CwName(Tags); L.DepthM = CwLakeDepthM; L.Ring = MoveTemp(Ring);
		L.Z = 1e300;
		for (int32 i = 0; i < L.Ring.Num(); ++i)                // the lowest ground along the shore, edges sampled at the terrain's spacing: the level where it would spill
		{
			const FVector2d A = L.Ring[i], B = L.Ring[(i + 1) % L.Ring.Num()];
			const int32 N = FMath::Max(1, FMath::CeilToInt((B - A).Size() / T.QuadM));
			for (int32 k = 0; k < N; ++k) { const double Z = GroundAt(T, FMath::Lerp(A.X, B.X, double(k) / N), FMath::Lerp(A.Y, B.Y, double(k) / N)); if (FMath::IsFinite(Z)) L.Z = FMath::Min(L.Z, Z); }
		}
		if (L.Z < 1e299) Out.Lakes.Add(MoveTemp(L));
	};
	for (const FHtsOsmWayRec& W : Osm.Ways)
	{
		const bool bRiv = CwRiverArea(W.Tags), bStill = CwStillArea(W.Tags);
		if ((!bRiv && !bStill) || W.Refs.Num() < 4 || W.Refs[0] != W.Refs.Last()) continue;
		TArray<TArray<FVector2d>> Runs;
		CwRuns(Osm, G, W.Refs, Runs);
		if (Runs.Num() != 1 || Runs[0].Num() != W.Refs.Num()) { ++Out.SkippedOutside; continue; }
		Runs[0].Pop();
		if (bRiv) RiverAreas.Add(MoveTemp(Runs[0])); else AddLake(W.Id, false, W.Tags, MoveTemp(Runs[0]));
	}
	for (const FHtsOsmRelRec& Rl : Osm.Relations)
	{
		const bool bRiv = CwRiverArea(Rl.Tags), bStill = CwStillArea(Rl.Tags);
		if (!bRiv && !bStill) continue;
		TArray<TArray<FVector2d>> Rings;
		CwRings(Osm, G, Rl, Rings, Out.OpenRings);
		for (TArray<FVector2d>& Rg : Rings) { if (bRiv) RiverAreas.Add(MoveTemp(Rg)); else AddLake(Rl.Id, true, Rl.Tags, MoveTemp(Rg)); }
	}
	// the courses
	for (const FHtsOsmWayRec& W : Osm.Ways)
	{
		const FString Kind = CwTag(W.Tags, TEXT("waterway"));
		double ClassW = 0.0, ClassD = 0.0;
		if (Kind.IsEmpty() || !ClassOf(Kind, ClassW, ClassD)) continue;
		const double TagW = ParseWidthM(CwTag(W.Tags, TEXT("width")));
		TArray<TArray<FVector2d>> Runs, Pieces;
		CwRuns(Osm, G, W.Refs, Runs);
		for (const TArray<FVector2d>& Run : Runs) CwClip(Run, X0, X1, Y0, Y1, Pieces);
		if (Pieces.IsEmpty()) { ++Out.SkippedOutside; continue; }
		for (const TArray<FVector2d>& Pc : Pieces)
		{
			double Len = 0.0;
			for (int32 i = 1; i < Pc.Num(); ++i) Len += (Pc[i] - Pc[i - 1]).Size();
			if (Pc.Num() < 2 || Len < FMath::Max(S.MinLengthM, 1e-6)) { ++Out.SkippedShort; continue; }
			FRiver R;
			R.Way = W.Id; R.Name = CwName(W.Tags); R.Kind = Kind; R.DepthM = ClassD;
			const bool bSnap = CwSmall(Kind);        // hand-traced small courses move onto the DEM bottom; rivers and canals stay as mapped
			R.bSeasonal = CwFlag(W.Tags, TEXT("intermittent")) || CwFlag(W.Tags, TEXT("seasonal"));
			R.bCulvert = CwFlag(W.Tags, TEXT("tunnel"));
			for (int32 i = 0; i + 1 < Pc.Num(); ++i)
			{
				const int32 N = FMath::Max(1, FMath::CeilToInt((Pc[i + 1] - Pc[i]).Size() / S.StepM));
				for (int32 k = 0; k < N; ++k) { const FVector2d P = FMath::Lerp(Pc[i], Pc[i + 1], double(k) / N); R.Pts.Add(FVector3d(P.X, P.Y, 0.0)); }
			}
			R.Pts.Add(FVector3d(Pc.Last().X, Pc.Last().Y, 0.0));
			const int32 NP = R.Pts.Num();
			R.Width.SetNum(NP); R.From.SetNum(NP); R.FloorZ.SetNum(NP); R.Covered.Init(false, NP);
			TArray<double> Off; Off.Init(0.0, NP);
			for (int32 i = 0; i < NP; ++i)
			{
				const FVector2d P(R.Pts[i].X, R.Pts[i].Y), Nn = CwNormal(R.Pts, i);
				R.Width[i] = ClassW; R.From[i] = EWidthFrom::Class;
				if (TagW > 0.0) { R.Width[i] = TagW; R.From[i] = EWidthFrom::Tag; }
				else
					for (const TArray<FVector2d>& Ar : RiverAreas)
						if (CwInside(Ar, P))
						{
							const double A = CwRay(Ar, P, Nn), B = CwRay(Ar, P, -Nn);
							if (A >= 0.0 && B >= 0.0 && A + B > 0.0) { R.Width[i] = A + B; R.From[i] = EWidthFrom::Area; }
							break;
						}
				// the lowest ground across the line within SnapM: where the DEM has the valley bottom
				const int32 NS = FMath::Max(2, FMath::CeilToInt(2.0 * S.SnapM));       // 1 m steps
				double F = 1e300;
				if (bSnap) for (int32 k = 0; k <= NS; ++k) { const double O = -S.SnapM + 2.0 * S.SnapM * k / NS; const FVector2d Q = P + Nn * O; const double Z = GroundAt(T, Q.X, Q.Y); if (FMath::IsFinite(Z) && (Z < F - 1e-3 || (Z <= F + 1e-3 && FMath::Abs(O) < FMath::Abs(Off[i])))) { F = FMath::Min(F, Z); Off[i] = O; } }      // a tie keeps the smaller move
			}
			// the course moves onto that bottom, the moves smoothed over 3 points each way (no zigzag), along the normals of the line as mapped
			{
				TArray<FVector2d> Nrm; for (int32 i = 0; i < NP; ++i) Nrm.Add(CwNormal(R.Pts, i));
				for (int32 i = 0; i < NP; ++i)
				{
					double Sum = 0.0; int32 Cnt = 0;
					for (int32 j = FMath::Max(0, i - 3); j <= FMath::Min(NP - 1, i + 3); ++j) { Sum += Off[j]; ++Cnt; }
					const FVector2d Q = FVector2d(R.Pts[i]) + Nrm[i] * (Sum / Cnt);
					R.Pts[i].X = FMath::Clamp(Q.X, X0, X1); R.Pts[i].Y = FMath::Clamp(Q.Y, Y0, Y1);
				}
			}
			for (int32 i = 0; i < NP; ++i)                                                 // the section floor at the moved course: the lowest ground across its width
			{
				const FVector2d P(R.Pts[i].X, R.Pts[i].Y), Nn = CwNormal(R.Pts, i);
				const double Reach = FMath::Max(0.5 * R.Width[i], 0.5);
				const int32 NS = FMath::Max(2, FMath::CeilToInt(2.0 * Reach));
				double F = 1e300;
				for (int32 k = 0; k <= NS; ++k) { const FVector2d Q = P + Nn * (-Reach + 2.0 * Reach * k / NS); const double Z = GroundAt(T, Q.X, Q.Y); if (FMath::IsFinite(Z)) F = FMath::Min(F, Z); }
				R.FloorZ[i] = F < 1e299 ? F : GroundAt(T, P.X, P.Y);
			}
			if (R.FloorZ.Last() - R.FloorZ[0] > S.ReverseM)
			{
				Algo::Reverse(R.Pts); Algo::Reverse(R.Width); Algo::Reverse(R.From); Algo::Reverse(R.FloorZ);
				R.bReversed = true; ++Out.Reversed;
			}
			TArray<double> Z;
			Surface(R.FloorZ, Z);
			// the water cannot stand over the lower of its banks (the ground one terrain cell beyond each edge, where the ribbon ends): capped there, then made non-increasing again
			for (int32 i = 0; i < NP; ++i)
			{
				const FVector2d P(R.Pts[i].X, R.Pts[i].Y), Nn = CwNormal(R.Pts, i);
				for (double Sg : { -1.0, 1.0 })
				{
					const FVector2d E = P + Nn * (Sg * (0.5 * R.Width[i] + T.QuadM));
					const double G = GroundAt(T, E.X, E.Y);
					if (FMath::IsFinite(G)) Z[i] = FMath::Min(Z[i], G);
				}
				if (i) Z[i] = FMath::Min(Z[i], Z[i - 1]);
				R.Pts[i].Z = Z[i];
			}
			Out.Rivers.Add(MoveTemp(R));
		}
	}
	return true;
}

void HtsCorridorWater::AnchorBridges(FResult& W, const HtsCorridor::FCorridor& C, const FSpec& S)
{
	for (const HtsCorridor::FRoad& Rd : C.Roads)
	{
		if (!Rd.bBridge || Rd.Centre.Num() < 2) continue;
		for (FRiver& R : W.Rivers)
		{
			if (R.bCulvert) continue;
			for (int32 a = 0; a + 1 < Rd.Centre.Num(); ++a)
				for (int32 b = 0; b + 1 < R.Pts.Num(); ++b)
				{
					double Ta, Tb;
					if (!CwCross(FVector2d(Rd.Centre[a]), FVector2d(Rd.Centre[a + 1]), FVector2d(R.Pts[b]), FVector2d(R.Pts[b + 1]), Ta, Tb)) continue;
					const double Cap = FMath::Lerp(Rd.Centre[a].Z, Rd.Centre[a + 1].Z, Ta) - S.BridgeClearM;
					const double Was = FMath::Lerp(R.Pts[b].Z, R.Pts[b + 1].Z, Tb);
					if (Was <= Cap) continue;
					// the segment's both ends under the cap, then everything after it kept non-increasing (the water runs on downhill from the bridge)
					R.Pts[b].Z = FMath::Min(R.Pts[b].Z, Cap);
					for (int32 k = b + 1; k < R.Pts.Num(); ++k) R.Pts[k].Z = FMath::Min(R.Pts[k].Z, R.Pts[k - 1].Z);
					R.Pts[b + 1].Z = FMath::Min(R.Pts[b + 1].Z, Cap);
					for (int32 k = b + 2; k < R.Pts.Num(); ++k) R.Pts[k].Z = FMath::Min(R.Pts[k].Z, R.Pts[k - 1].Z);
					++W.BridgeAnchored;
					W.BridgeDropM = FMath::Max(W.BridgeDropM, Was - Cap);
				}
		}
	}
}

void HtsCorridorWater::Check(FResult& W, const HtsCorridor::FCorridor& C, const HtsCorridor::FTerrain& Natural, const HtsCorridor::FTerrain& T, const FSpec& S)
{
	// W01 the valley bottom: a small course lies on the lowest natural ground within SnapM across it (rivers are reported, they stay as mapped); the burn depth (the water under
	// the natural ground of its section: a stream on a slope the 30 m DEM cannot resolve is burnt in) is information
	{
		int64 N = 0, Off = 0, NR = 0, OffR = 0, Plane = 0; double Worst = 0.0; int64 WorstWay = 0;
		TArray<double> Burn;
		for (const FRiver& R : W.Rivers)
		{
			const bool bSmall = CwSmall(R.Kind);
			for (int32 i = 0; i < R.Pts.Num(); ++i)
			{
				Burn.Add(FMath::Max(0.0, R.FloorZ[i] - R.Pts[i].Z));
				const FVector2d P(R.Pts[i].X, R.Pts[i].Y), Nn = CwNormal(R.Pts, i);
				const double At = GroundAt(Natural, P.X, P.Y);
				if (!FMath::IsFinite(At)) continue;
				double Low = At, LowAt = 0.0;
				const int32 NS = FMath::Max(2, FMath::CeilToInt(2.0 * S.SnapM));
				for (int32 k = 0; k <= NS; ++k) { const FVector2d Q = P + Nn * (-S.SnapM + 2.0 * S.SnapM * k / NS); const double Z = GroundAt(Natural, Q.X, Q.Y); if (FMath::IsFinite(Z) && Z < Low - 1e-3) { Low = Z; LowAt = -S.SnapM + 2.0 * S.SnapM * k / NS; } }
				if (FMath::Abs(LowAt) >= S.SnapM - 1.5) { Plane += bSmall ? 1 : 0; continue; }      // the DEM shows only a slope here (lowest at the edge of the search): burnt in, not judged
				const bool bOff = At - Low > 1.0;
				if (bSmall) { ++N; Off += bOff ? 1 : 0; if (At - Low > Worst) { Worst = At - Low; WorstWay = R.Way; } }
				else { ++NR; OffR += bOff ? 1 : 0; }
			}
		}
		Burn.Sort();
		auto Pct = [&Burn](double Q) { return Burn.IsEmpty() ? 0.0 : Burn[FMath::Min(Burn.Num() - 1, static_cast<int32>(Q * Burn.Num()))]; };
		const double Share = N ? double(Off) / N : 0.0;
		FCheck& K = W.Checks.AddDefaulted_GetRef(); K.Id = TEXT("W01"); K.Text = TEXT("water follows the valley bottom (where the DEM has a trough within SnapM across a small course, 90 % of its points within 1 m of the trough's lowest ground)");
		K.bPass = Share <= 0.10;
		K.Detail = FString::Printf(TEXT("small courses: %lld points in a DEM trough, %.1f %% more than 1 m above its bottom, worst %.2f m (way %lld); %lld points on a plain DEM slope (burnt in); rivers as mapped: %.1f %% of %lld points; burn depth under the section's natural ground: p50 %.2f m, p90 %.2f m, max %.2f m"),
			N, 100.0 * Share, Worst, WorstWay, Plane, NR ? 100.0 * OffR / NR : 0.0, NR, Pct(0.5), Pct(0.9), Burn.IsEmpty() ? 0.0 : Burn.Last());
	}
	// W02 no water over its banks: the ground one terrain cell beyond each water edge (where the level's water ribbon ends, buried in the bank: a channel cannot be drawn finer than
	// the grid) and along a lake's shore is not under the surface. A spill is filed as at a confluence (another course within 15 m), at a road (within half its width + 10 m) or other.
	{
		constexpr double Cell = 32.0;
		TMap<FIntPoint, TArray<FIntPoint>> Pts;            // cell -> (river, point)
		for (int32 r = 0; r < W.Rivers.Num(); ++r) for (int32 i = 0; i < W.Rivers[r].Pts.Num(); ++i)
			Pts.FindOrAdd(FIntPoint(FMath::FloorToInt(W.Rivers[r].Pts[i].X / Cell), FMath::FloorToInt(W.Rivers[r].Pts[i].Y / Cell))).Add(FIntPoint(r, i));
		auto NearOther = [&](int32 r, const FVector2d& P)
		{
			const FIntPoint Pc(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell));
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
				if (const TArray<FIntPoint>* L = Pts.Find(FIntPoint(Pc.X + dx, Pc.Y + dy)))
					for (const FIntPoint& Q : *L) if (Q.X != r && (FVector2d(W.Rivers[Q.X].Pts[Q.Y]) - P).Size() < 15.0) return true;
			return false;
		};
		FResult Near; Near.Rivers = W.Rivers;
		MarkCovered(Near, C, T.QuadM + 10.0);              // "near a road" for the filing (bridges excluded as in MarkCovered)
		int64 N = 0, Fail = 0, AtConf = 0, AtRoad = 0; double Worst = 0.0; int64 WorstWay = 0;
		for (int32 r = 0; r < W.Rivers.Num(); ++r)
		{
			const FRiver& R = W.Rivers[r];
			if (R.bCulvert) continue;
			for (int32 i = 0; i < R.Pts.Num(); ++i)
			{
				if (R.Covered.IsValidIndex(i) && R.Covered[i]) continue;
				const FVector2d P(R.Pts[i].X, R.Pts[i].Y), Nn = CwNormal(R.Pts, i);
				for (double Sg : { -1.0, 1.0 })
				{
					const FVector2d E = P + Nn * (Sg * (0.5 * R.Width[i] + T.QuadM));
					const double G = GroundAt(T, E.X, E.Y);
					if (!FMath::IsFinite(G)) continue;
					++N;
					const double Under = R.Pts[i].Z - G;
					if (Under <= CwEdgeTolM) continue;
					++Fail;
					if (NearOther(r, P)) ++AtConf; else if (Near.Rivers[r].Covered[i]) ++AtRoad;
					if (Under > Worst) { Worst = Under; WorstWay = R.Way; }
				}
			}
		}
		for (const FLake& L : W.Lakes) for (const FVector2d& P : L.Ring)
		{
			const double G = GroundAt(T, P.X, P.Y);
			if (!FMath::IsFinite(G)) continue;
			++N;
			if (L.Z - G > CwEdgeTolM) { ++Fail; if (L.Z - G > Worst) { Worst = L.Z - G; WorstWay = L.Id; } }
		}
		FCheck& K = W.Checks.AddDefaulted_GetRef(); K.Id = TEXT("W02"); K.Text = TEXT("no water over its banks (bank ground one terrain cell beyond the water's edge, and at a lake's shore, not under the surface)");
		K.bPass = Fail == 0;
		K.Detail = FString::Printf(TEXT("%lld edge points, %lld under the surface by more than %.2f m (%lld at a confluence, %lld at a road, %lld other), worst %.2f m (way %lld); settled before: %d points lowered to their lip (largest %.2f m)"),
			N, Fail, CwEdgeTolM, AtConf, AtRoad, Fail - AtConf - AtRoad, Worst, WorstWay, W.SettleLowered, W.SettleDropM);
	}
	// W03 downhill
	{
		int64 Steps = 0; double Worst = 0.0; int64 WorstWay = 0;
		for (const FRiver& R : W.Rivers) for (int32 i = 1; i < R.Pts.Num(); ++i)
		{
			const double Up = R.Pts[i].Z - R.Pts[i - 1].Z;
			if (Up > 1e-6) { ++Steps; if (Up > Worst) { Worst = Up; WorstWay = R.Way; } }
		}
		FCheck& K = W.Checks.AddDefaulted_GetRef(); K.Id = TEXT("W03"); K.Text = TEXT("water flows downhill (no step up along a course)");
		K.bPass = Steps == 0;
		K.Detail = FString::Printf(TEXT("%d courses, %lld steps up, worst %.3f m (way %lld)"), W.Rivers.Num(), Steps, Worst, WorstWay);
	}
	// W04 bridges over water, from the crossings
	{
		TArray<FCrossing> Cul, Brg; TArray<int32> None;
		Crossings(W, C, Cul, Brg, None);
		TSet<int32> Over; double MinClear = 1e300; TArray<FString> Low, Dry; int32 DryOther = 0;
		for (const FCrossing& X : Brg)
		{
			Over.Add(X.Road); MinClear = FMath::Min(MinClear, X.ClearM);
			const int64 Id = C.Roads[X.Road].Source ? C.Roads[X.Road].Source->Id : 0;
			if (X.ClearM < S.BridgeClearM) Low.AddUnique(FString::Printf(TEXT("way %lld over %lld (%.1f m)"), Id, W.Rivers[X.Course].Way, X.ClearM));
		}
		for (int32 Rd : None) { if (C.Roads[Rd].bOnRoute) Dry.Add(FString::Printf(TEXT("way %lld"), C.Roads[Rd].Source ? C.Roads[Rd].Source->Id : 0ll)); else ++DryOther; }
		FCheck& K = W.Checks.AddDefaulted_GetRef(); K.Id = TEXT("W04"); K.Text = TEXT("bridges span water (every route bridge crosses a course, deck at least BridgeClearM over the surface)");
		K.bPass = Low.IsEmpty() && Dry.IsEmpty();
		K.Detail = FString::Printf(TEXT("%d bridges over water, lowest clearance %.1f m; low: %s; route bridges over no water: %s; other bridges over no mapped water: %d; water lowered under %d deck crossings (largest %.1f m); %d culvert sites"), Over.Num(), Over.Num() ? MinClear : 0.0,
			Low.IsEmpty() ? TEXT("none") : *FString::Join(Low, TEXT(", ")), Dry.IsEmpty() ? TEXT("none") : *FString::Join(Dry, TEXT(", ")), DryOther, W.BridgeAnchored, W.BridgeDropM, Cul.Num());
	}
	// W05 where the widths came from
	{
		int64 N[3] = { 0, 0, 0 };
		for (const FRiver& R : W.Rivers) for (EWidthFrom F : R.From) ++N[static_cast<int32>(F)];
		const double All = FMath::Max<double>(1.0, N[0] + N[1] + N[2]);
		FCheck& K = W.Checks.AddDefaulted_GetRef(); K.Id = TEXT("W05"); K.Text = TEXT("width sources (information)"); K.bInfo = true;
		K.Detail = FString::Printf(TEXT("tag %.1f %%, area %.1f %%, class %.1f %% of %lld points; %d lakes; %d skipped short, %d outside, %d reversed by the DEM, %d open rings"),
			100.0 * N[0] / All, 100.0 * N[1] / All, 100.0 * N[2] / All, N[0] + N[1] + N[2], W.Lakes.Num(), W.SkippedShort, W.SkippedOutside, W.Reversed, W.OpenRings);
	}
}

bool HtsCorridorWater::SaveJson(const FResult& W, const FString& File, FString& OutError)
{
	auto Esc = [](const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); };
	static const TCHAR* const FromName[] = { TEXT("tag"), TEXT("area"), TEXT("class") };
	FString O = TEXT("{\"frame\":\"grid metres x east, y north; z = water surface, EGM96 m\",\"points\":\"[x, y, z, width, width_from, covered (1 = under a road: no water drawn)]\",")
		TEXT("\"width_from\":\"tag = OSM width tag, area = across a mapped river area, class = class value (design)\",\n\"rivers\":[");
	for (int32 r = 0; r < W.Rivers.Num(); ++r)
	{
		const FRiver& R = W.Rivers[r];
		O += FString::Printf(TEXT("%s\n{\"way\":%lld,\"name\":\"%s\",\"kind\":\"%s\",\"seasonal\":%s,\"culvert\":%s,\"reversed\":%s,\"depth\":%.2f,\"depth_from\":\"class\",\"points\":["), r ? TEXT(",") : TEXT(""), R.Way,
			*Esc(R.Name), *Esc(R.Kind), R.bSeasonal ? TEXT("true") : TEXT("false"), R.bCulvert ? TEXT("true") : TEXT("false"), R.bReversed ? TEXT("true") : TEXT("false"), R.DepthM);
		for (int32 i = 0; i < R.Pts.Num(); ++i)
			O += FString::Printf(TEXT("%s[%.3f,%.3f,%.3f,%.2f,\"%s\",%d]"), i ? TEXT(",") : TEXT(""), R.Pts[i].X, R.Pts[i].Y, R.Pts[i].Z, R.Width[i], FromName[static_cast<int32>(R.From[i])], R.Covered.IsValidIndex(i) && R.Covered[i] ? 1 : 0);
		O += TEXT("]}");
	}
	O += TEXT("],\n\"lakes\":[");
	for (int32 l = 0; l < W.Lakes.Num(); ++l)
	{
		const FLake& L = W.Lakes[l];
		O += FString::Printf(TEXT("%s\n{\"id\":%lld,\"relation\":%s,\"name\":\"%s\",\"z\":%.3f,\"depth\":%.2f,\"depth_from\":\"class\",\"ring\":["), l ? TEXT(",") : TEXT(""), L.Id, L.bRelation ? TEXT("true") : TEXT("false"), *Esc(L.Name), L.Z, L.DepthM);
		for (int32 i = 0; i < L.Ring.Num(); ++i) O += FString::Printf(TEXT("%s[%.3f,%.3f]"), i ? TEXT(",") : TEXT(""), L.Ring[i].X, L.Ring[i].Y);
		O += TEXT("]}");
	}
	O += FString::Printf(TEXT("],\n\"skipped_short\":%d,\"skipped_outside\":%d,\"reversed\":%d,\"open_rings\":%d,\n\"checks\":["), W.SkippedShort, W.SkippedOutside, W.Reversed, W.OpenRings);
	for (int32 k = 0; k < W.Checks.Num(); ++k)
		O += FString::Printf(TEXT("%s\n{\"id\":\"%s\",\"pass\":%s,\"info\":%s,\"text\":\"%s\",\"detail\":\"%s\"}"), k ? TEXT(",") : TEXT(""), *W.Checks[k].Id, W.Checks[k].bPass ? TEXT("true") : TEXT("false"),
			W.Checks[k].bInfo ? TEXT("true") : TEXT("false"), *Esc(W.Checks[k].Text), *Esc(W.Checks[k].Detail));
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

int32 HtsCorridorWater::Settle(FResult& W, const HtsCorridor::FTerrain& T)
{
	int32 Lowered = 0;
	for (FRiver& R : W.Rivers)
	{
		if (R.bCulvert) continue;
		for (int32 i = 0; i < R.Pts.Num(); ++i)
		{
			const double Was = R.Pts[i].Z;
			double Z = i ? FMath::Min(Was, R.Pts[i - 1].Z) : Was;
			if (!(R.Covered.IsValidIndex(i) && R.Covered[i]))
			{
				const FVector2d P(R.Pts[i].X, R.Pts[i].Y), Nn = CwNormal(R.Pts, i);
				for (double Sg : { -1.0, 1.0 })
				{
					const FVector2d E = P + Nn * (Sg * (0.5 * R.Width[i] + T.QuadM));
					const double G = GroundAt(T, E.X, E.Y);
					if (FMath::IsFinite(G)) Z = FMath::Min(Z, G);
				}
			}
			if (Was - Z > 0.01) { ++Lowered; W.SettleDropM = FMath::Max(W.SettleDropM, Was - Z); }
			R.Pts[i].Z = Z;
		}
	}
	W.SettleLowered += Lowered;
	return Lowered;
}

bool HtsCorridorWater::SaveLevelFiles(const FResult& W, double RibbonMarginM, const FString& RiversFile, const FString& LakesFile, FString& OutError, int32* OutRibbons)
{
	auto Esc = [](const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); };
	FString O = TEXT("{\"rivers\":[");
	int32 Ribbons = 0;
	for (const FRiver& R : W.Rivers)
	{
		if (R.bCulvert) continue;
		int32 A = 0;
		while (A < R.Pts.Num())
		{
			while (A < R.Pts.Num() && R.Covered.IsValidIndex(A) && R.Covered[A]) ++A;
			int32 B = A;
			while (B + 1 < R.Pts.Num() && !(R.Covered.IsValidIndex(B + 1) && R.Covered[B + 1])) ++B;
			double Len = 0.0;
			for (int32 i = A + 1; i <= B && B < R.Pts.Num(); ++i) Len += FVector2d(R.Pts[i] - R.Pts[i - 1]).Size();
			if (A < R.Pts.Num() && B > A && Len >= 10.0)
			{
				O += FString::Printf(TEXT("%s\n{\"way\":%lld,\"name\":\"%s\",\"kind\":\"%s\",\"width\":%.2f,\"pts\":["), Ribbons ? TEXT(",") : TEXT(""), R.Way, *Esc(R.Name.IsEmpty() ? R.Kind : R.Name), *Esc(R.Kind), R.Width[A] + 2.0 * RibbonMarginM);
				for (int32 i = A; i <= B; ++i)
				{
					const FVector3d G(R.Pts[i].X, -R.Pts[i].Y, R.Pts[i].Z);
					O += FString::Printf(TEXT("%s[%.3f,%.3f,%.3f,%.2f]"), i > A ? TEXT(",") : TEXT(""), G.X, G.Y, G.Z, R.Width[i] + 2.0 * RibbonMarginM);
				}
				O += TEXT("]}");
				++Ribbons;
			}
			A = B + 1;
		}
	}
	O += TEXT("]}\n");
	FString L = TEXT("{\"lakes\":[");
	for (int32 l = 0; l < W.Lakes.Num(); ++l)
	{
		const FLake& K = W.Lakes[l];
		L += FString::Printf(TEXT("%s\n{\"name\":\"%s\",\"z\":%.3f,\"depth\":%.2f,\"pts\":["), l ? TEXT(",") : TEXT(""), *Esc(K.Name), K.Z, K.DepthM);
		for (int32 i = 0; i < K.Ring.Num(); ++i) L += FString::Printf(TEXT("%s[%.3f,%.3f]"), i ? TEXT(",") : TEXT(""), K.Ring[i].X, -K.Ring[i].Y);
		L += TEXT("]}");
	}
	L += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *RiversFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !FFileHelper::SaveStringToFile(L, *LakesFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("cannot write %s or %s"), *RiversFile, *LakesFile);
		return false;
	}
	if (OutRibbons) *OutRibbons = Ribbons;
	return true;
}

void HtsCorridorWater::Crossings(const FResult& W, const HtsCorridor::FCorridor& C, TArray<FCrossing>& OutCulverts, TArray<FCrossing>& OutBridges, TArray<int32>& OutNoCourse)
{
	OutCulverts.Reset(); OutBridges.Reset(); OutNoCourse.Reset();
	for (int32 r = 0; r < W.Rivers.Num(); ++r)
	{
		const FRiver& R = W.Rivers[r];
		if (R.CoveredBy.Num() != R.Pts.Num()) continue;
		int32 i = 0;
		while (i < R.Pts.Num())
		{
			if (R.CoveredBy[i] == INDEX_NONE) { ++i; continue; }
			int32 j = i;
			while (j + 1 < R.Pts.Num() && R.CoveredBy[j + 1] == R.CoveredBy[i]) ++j;
			const int32 m = (i + j) / 2;
			FCrossing X; X.Course = r; X.Road = R.CoveredBy[m]; X.At = R.Pts[m]; X.S = R.CoveredS[m];
			OutCulverts.Add(X);
			i = j + 1;
		}
	}
	for (int32 Rd = 0; Rd < C.Roads.Num(); ++Rd)
	{
		const HtsCorridor::FRoad& Road = C.Roads[Rd];
		if (!Road.bBridge || Road.Centre.Num() < 2) continue;
		const int32 Before = OutBridges.Num();
		double Cum = 0.0;
		for (int32 a = 0; a + 1 < Road.Centre.Num(); ++a)
		{
			const double SegL = FVector2d(Road.Centre[a + 1] - Road.Centre[a]).Size();
			for (int32 r = 0; r < W.Rivers.Num(); ++r)
			{
				const FRiver& R = W.Rivers[r];
				if (R.bCulvert) continue;
				for (int32 b = 0; b + 1 < R.Pts.Num(); ++b)
				{
					double Ta, Tb;
					if (!CwCross(FVector2d(Road.Centre[a]), FVector2d(Road.Centre[a + 1]), FVector2d(R.Pts[b]), FVector2d(R.Pts[b + 1]), Ta, Tb)) continue;
					FCrossing X; X.Course = r; X.Road = Rd; X.S = Cum + Ta * SegL;
					X.At = FMath::Lerp(R.Pts[b], R.Pts[b + 1], Tb);
					X.ClearM = FMath::Lerp(Road.Centre[a].Z, Road.Centre[a + 1].Z, Ta) - X.At.Z;
					OutBridges.Add(X);
				}
			}
			Cum += SegL;
		}
		if (OutBridges.Num() == Before) OutNoCourse.Add(Rd);
	}
}

bool HtsCorridorWater::SaveCrossingsJson(const FResult& W, const HtsCorridor::FCorridor& C, const TArray<FCrossing>& Culverts, const TArray<FCrossing>& Bridges, const TArray<int32>& NoCourse, const FString& File, FString& OutError)
{
	auto Esc = [](const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); };
	auto WayOf = [&](int32 Rd) -> int64 { return C.Roads.IsValidIndex(Rd) && C.Roads[Rd].Source ? C.Roads[Rd].Source->Id : 0; };
	auto Entry = [&](const FCrossing& X, bool bBridge)
	{
		const FRiver& R = W.Rivers[X.Course];
		int32 Near = 0; double Best = 1e300;
		for (int32 i = 0; i < R.Pts.Num(); ++i) { const double D = FVector2d(R.Pts[i] - X.At).SizeSquared(); if (D < Best) { Best = D; Near = i; } }
		FString O = FString::Printf(TEXT("{\"course\":%lld,\"kind\":\"%s\",\"name\":\"%s\",\"width_m\":%.2f,\"seasonal\":%s,\"at\":[%.3f,%.3f,%.3f],\"road\":%lld,\"highway\":\"%s\",\"s\":%.2f"),
			R.Way, *Esc(R.Kind), *Esc(R.Name), R.Width.IsValidIndex(Near) ? R.Width[Near] : 0.0, R.bSeasonal ? TEXT("true") : TEXT("false"), X.At.X, X.At.Y, X.At.Z, WayOf(X.Road), C.Roads.IsValidIndex(X.Road) ? *Esc(C.Roads[X.Road].Highway) : TEXT(""), X.S);
		if (bBridge) O += FString::Printf(TEXT(",\"clearance_m\":%.2f"), X.ClearM);
		return O + TEXT("}");
	};
	FString O = TEXT("{\"frame\":\"grid metres x east, y north; z = the water surface (EGM96 m)\",\"culverts_are\":\"one site per run of a course's points under a road that is not a bridge, at the run's middle\",\n\"culverts\":[");
	for (int32 i = 0; i < Culverts.Num(); ++i) O += (i ? TEXT(",\n") : TEXT("\n")) + Entry(Culverts[i], false);
	O += TEXT("],\n\"bridges\":[");
	for (int32 i = 0; i < Bridges.Num(); ++i) O += (i ? TEXT(",\n") : TEXT("\n")) + Entry(Bridges[i], true);
	O += TEXT("],\n\"bridges_without_course\":[");
	for (int32 i = 0; i < NoCourse.Num(); ++i) O += FString::Printf(TEXT("%s{\"road\":%lld,\"highway\":\"%s\",\"on_route\":%s}"), i ? TEXT(",") : TEXT(""), WayOf(NoCourse[i]), *Esc(C.Roads[NoCourse[i]].Highway), C.Roads[NoCourse[i]].bOnRoute ? TEXT("true") : TEXT("false"));
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

TArray<int64> HtsCorridorWater::LowerProbes(const TArray<uint16>& Before, const TArray<uint16>& After, int32 MinDrop)
{
	TArray<int64> Out;
	if (Before.Num() != After.Num()) return Out;
	int64 Seen = 0, Deep = 0;
	for (int64 i = 0; i < Before.Num(); ++i) Deep += int32(Before[i]) - int32(After[i]) >= MinDrop;
	const int64 Stride = FMath::Max<int64>(1, Deep / 400);
	for (int64 i = 0; i < Before.Num(); ++i) if (int32(Before[i]) - int32(After[i]) >= MinDrop && ++Seen % Stride == 0) Out.Add(i);
	return Out;
}

int64 HtsCorridorWater::LowerOnly(TArray<uint16>& InOut, const TArray<uint16>& Before, const TArray<uint16>& After, bool bAlsoRaise)
{
	if (InOut.Num() != Before.Num() || InOut.Num() != After.Num()) return -1;
	int64 N = 0;
	for (int32 i = 0; i < InOut.Num(); ++i)
		if (After[i] < Before[i] || (bAlsoRaise && After[i] > Before[i])) { InOut[i] = uint16(FMath::Clamp(int32(InOut[i]) - (int32(Before[i]) - int32(After[i])), 0, 65535)); ++N; }
	return N;
}
