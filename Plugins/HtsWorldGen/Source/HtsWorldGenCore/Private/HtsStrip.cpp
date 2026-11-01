#include "HtsStrip.h"

#include "HtsMath.h"
#include "HtsRoadClasses.h"

namespace
{
	constexpr double TaperM = 6.0;              // surface damage fades out over this distance at the road ends, so the ends meet the junction pads exactly
	constexpr double MaxDamageDepthM = 0.20;    // the ground sits 0.45 m under the design surface: damage stays above it
	constexpr double BridgeFasciaM = 0.9;
	constexpr double SkirtM = 0.6;
	constexpr double SkirtMaxM = 8.0;
	constexpr double VergeFall = 0.04;         // K40: the verge band falls outward as the strip's shoulder does (Build: 4 %)
	constexpr double BankMaxM = 8.0;           // ... the bank reaches at most this far beyond the band (a 4 m gap at 2H:1V; two 4 m grid cells)
	constexpr double BankTuckM = 0.3;          // ... and goes on this far down into the ground where it meets it (no sliver of sky between the bank and the landscape's own triangles)
	constexpr double WallShowsM = 0.5;         // the ground check counts the edge metres whose face shows more than this over the ground
	constexpr double GuardWinM = 6.0;          // the fold guard averages the curvature over this distance along the road: a smooth inner edge

	double Interp(const TArray<double>& Xs, const TArray<double>& Ys, double X)
	{
		if (X <= Xs[0]) return Ys[0];
		if (X >= Xs.Last()) return Ys.Last();
		int32 Lo = 0, Hi = Xs.Num() - 1;
		while (Hi - Lo > 1)
		{
			const int32 Mid = (Lo + Hi) / 2;
			if (Xs[Mid] <= X) Lo = Mid; else Hi = Mid;
		}
		const double T = (X - Xs[Lo]) / FMath::Max(Xs[Hi] - Xs[Lo], 1e-12);
		return Ys[Lo] + (Ys[Hi] - Ys[Lo]) * T;
	}

	void Cumulative(const TArray<FVector3d>& P, TArray<double>& Out)
	{
		Out.SetNum(P.Num());
		double A = 0.0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (i) A += FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i - 1]));
			Out[i] = A;
		}
	}

	/** First index i with Xs[i] >= X (numpy searchsorted, side = left). */
	int32 SearchLeft(const TArray<double>& Xs, double X)
	{
		int32 Lo = 0, Hi = Xs.Num();
		while (Lo < Hi) { const int32 M = (Lo + Hi) / 2; if (Xs[M] < X) Lo = M + 1; else Hi = M; }
		return Lo;
	}

	/** First index i with Xs[i] > X (side = right). */
	int32 SearchRight(const TArray<double>& Xs, double X)
	{
		int32 Lo = 0, Hi = Xs.Num();
		while (Lo < Hi) { const int32 M = (Lo + Hi) / 2; if (Xs[M] <= X) Lo = M + 1; else Hi = M; }
		return Lo;
	}
}

double HtsStripMath::SmoothStep(double A, double B, double X)
{
	const double T = FMath::Clamp((X - A) / FMath::Max(B - A, 1e-9), 0.0, 1.0);
	return T * T * (3.0 - 2.0 * T);
}

void HtsStripMath::ResampleSpline(const TArray<FVector3d>& In, TArray<FVector3d>& Out)
{
	Out.Reset();
	const int32 N = In.Num();
	if (N < 3)
	{
		const double L = FVector2d::Distance(HtsXy(In[0]), HtsXy(In.Last()));
		const int32 K = FMath::Max(1, FMath::CeilToInt(L / 2.5));
		for (int32 i = 0; i <= K; ++i) Out.Add(In[0] + (In.Last() - In[0]) * (static_cast<double>(i) / K));
		return;
	}
	TArray<FVector2d> D;
	D.SetNum(N - 1);
	for (int32 i = 0; i + 1 < N; ++i) D[i] = HtsXy(In[i + 1]) - HtsXy(In[i]);
	TArray<double> Turn;
	Turn.SetNum(N - 2);
	for (int32 i = 0; i + 2 < N; ++i)
	{
		const double Cr = D[i + 1].X * D[i].Y - D[i + 1].Y * D[i].X;
		const double Dt = D[i + 1].X * D[i].X + D[i + 1].Y * D[i].Y;
		Turn[i] = FMath::Abs(FMath::Atan2(Cr, Dt));
	}
	auto Pp = [&In, N](int32 i) -> const FVector3d& { return In[FMath::Clamp(i - 1, 0, N - 1)]; };      // P = [p0] + p + [p_last]
	for (int32 i = 0; i + 1 < N; ++i)
	{
		const double Seg = D[i].Size();
		const double A0 = i > 0 ? Turn[i - 1] : 0.0;
		const double A1 = i < N - 2 ? Turn[i] : 0.0;
		const double A = FMath::Max(A0, A1);
		const double Step = A < 0.08 ? 2.5 : (A < 0.2 ? 1.6 : 0.9);
		const int32 K = FMath::Clamp(FMath::CeilToInt(Seg / Step), 1, 12);
		const FVector3d& P0 = Pp(i), &P1 = Pp(i + 1), &P2 = Pp(i + 2), &P3 = Pp(i + 3);
		for (int32 k = 0; k < K; ++k)
		{
			const double T = static_cast<double>(k) / K, T2 = T * T, T3 = T2 * T;
			Out.Add(0.5 * ((2.0 * P1) + (-P0 + P2) * T + (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3) * T2 + (-P0 + 3.0 * P1 - 3.0 * P2 + P3) * T3));
		}
	}
	Out.Add(In.Last());
}

void HtsStripMath::CurvatureRadius(const TArray<FVector3d>& P, TArray<double>& R)
{
	const int32 N = P.Num();
	R.Init(1e4, N);
	if (N < 3) return;
	for (int32 i = 1; i + 1 < N; ++i)
	{
		const FVector2d A = HtsXy(P[i - 1]), B = HtsXy(P[i]), C = HtsXy(P[i + 1]);
		const FVector2d AB = B - A, BC = C - B, AC = C - A;
		const double Cross = FMath::Abs(AB.X * BC.Y - AB.Y * BC.X);
		const double Den = AB.Size() * BC.Size() * AC.Size();
		const double K = 2.0 * Cross / FMath::Max(Den, 1e-9);
		R[i] = FMath::Min(1.0 / FMath::Max(K, 1e-4), 1e4);
	}
	R[0] = R[1];
	R[N - 1] = R[N - 2];
}

void HtsStripMath::Tangents(const TArray<FVector3d>& P, TArray<FVector2d>& T)
{
	const int32 N = P.Num();
	T.SetNum(N);
	for (int32 i = 1; i + 1 < N; ++i) T[i] = HtsXy(P[i + 1]) - HtsXy(P[i - 1]);
	TArray<double> S;
	Cumulative(P, S);
	const double L = S.Last();
	const double Reach = FMath::Min(4.0, 0.5 * L);
	const int32 K0 = FMath::Clamp(FMath::Max(SearchLeft(S, Reach), 1), 1, N - 1);
	const int32 K1 = FMath::Max(FMath::Min(SearchRight(S, L - Reach) - 1, N - 2), 0);
	T[0] = HtsXy(P[K0]) - HtsXy(P[0]);
	T[N - 1] = HtsXy(P[N - 1]) - HtsXy(P[K1]);
	for (int32 i = 0; i < N; ++i)
	{
		const double Nrm = FMath::Max(T[i].Size(), 1e-9);
		T[i] /= Nrm;
	}
}

void FHtsStrip::Init(const FHtsRoad& InRoad, const TArray<FVector3d>& Course, int32 InIdx, bool bCondition)
{
	Road = &InRoad;
	Idx = InIdx;
	Cls = InRoad.Cls;
	const FHtsRoadClass& Spec = FHtsRoadClasses::Get(Cls);
	TArray<FVector3d> Base;
	HtsStripMath::ResampleSpline(Course, Base);
	TArray<double> Bs;
	Cumulative(Base, Bs);
	Length = Bs.Last();
	Hw = InRoad.Width * 0.5;
	Half = Hw + (InRoad.ShoulderM >= 0.0 ? InRoad.ShoulderM : Spec.Shoulder);
	Crown = Spec.Crown;
	const uint64 Seed = (static_cast<uint64>(InRoad.Uid >= 0 ? InRoad.Uid : InIdx) * 7919ull + 104729ull) & 0xFFFFFFFFull;
	bBridge = InRoad.bBridge;
	Skirt = bBridge ? BridgeFasciaM : SkirtM;
	NCol = Spec.Cols;
	Cond = MakeShared<FHtsCondition>(Length, Cls, Hw, Seed, InRoad.Surface, FString(), Spec.MinStep, 2.0 * Hw / FMath::Max(NCol - 3, 1), Spec.MinStep);
	bUseCondition = bCondition;
	double MaxC = 0.0;
	for (int32 k = 0; k < 64; ++k) MaxC = FMath::Max(MaxC, Cond->At(Length * k / 63.0));
	bPoor = bCondition && !bBridge && MaxC > 0.30;
	TArray<double> Rb;
	HtsStripMath::CurvatureRadius(Base, Rb);
	S.Reset();
	S.Add(0.0);
	while (S.Last() < Length - 1e-6)
	{
		const double Cur = S.Last();
		double Step = FMath::Clamp(Interp(Bs, Rb, Cur) * 0.12, 0.9, 2.5);
		if (bPoor) Step = FMath::Min(Step, Cond->StationStep(Cur));
		Step = FMath::Max(Step, 0.5);
		// a last piece shorter than half a step is taken up by this step: a 2 cm segment at the end of a strip turns the end row (the tangent changes over no length) and the fold guard squeezes the road there to nothing
		double Next = Cur + Step;
		if (Length - Next < 0.5 * Step) Next = Length;
		S.Add(FMath::Min(Length, Next));
	}
	if (S.Num() < 2) { S.Reset(); S.Add(0.0); S.Add(Length); }
	TArray<double> Bx, By, Bz;
	for (const FVector3d& B : Base) { Bx.Add(B.X); By.Add(B.Y); Bz.Add(B.Z); }
	P.SetNum(S.Num());
	for (int32 i = 0; i < S.Num(); ++i) P[i] = FVector3d(Interp(Bs, Bx, S[i]), Interp(Bs, By, S[i]), Interp(Bs, Bz, S[i]));
	HtsStripMath::Tangents(P, T);
}

void FHtsStrip::PinZ(bool bAtStart, double ZTarget, double BlendM)
{
	const double ZEnd = bAtStart ? P[0].Z : P.Last().Z;
	for (int32 i = 0; i < P.Num(); ++i)
	{
		const double Dist = bAtStart ? S[i] : Length - S[i];
		const double W = 1.0 - HtsStripMath::SmoothStep(0.0, FMath::Min(BlendM, 0.6 * Length), Dist);
		P[i].Z += (ZTarget - ZEnd) * W;
	}
}

void FHtsStrip::SetEndTangent(bool bAtStart, FVector2d Dir)
{
	const FVector2d& Nat = bAtStart ? T[0] : T.Last();
	if (FVector2d::DotProduct(Dir, Nat) < 0.3) return;                  // a real corner, not a joint
	const double Blend = FMath::Max(1.0, FMath::Min(5.0, Length / 3.0));
	for (int32 i = 0; i < T.Num(); ++i)
	{
		const double W = HtsStripMath::SmoothStep(0.0, Blend, bAtStart ? S[i] : Length - S[i]);
		FVector2d Tn = Dir * (1.0 - W) + T[i] * W;
		T[i] = Tn / FMath::Max(Tn.Size(), 1e-9);
	}
}

void FHtsStrip::Build()
{
	const int32 NSt = P.Num();
	Lat.Reset();
	if (bPoor)
	{
		Lat.Add(-Half);
		for (int32 k = 0; k < NCol - 2; ++k) Lat.Add((-1.0 + 2.0 * k / FMath::Max(NCol - 3, 1)) * Hw);
		Lat.Add(Half);
	}
	else
	{
		Lat = { -Half, -Hw, 0.0, Hw, Half };
	}
	const int32 Nc = Lat.Num();
	TArray<double> DzCam;
	DzCam.SetNum(Nc);
	for (int32 j = 0; j < Nc; ++j)
	{
		const double A = FMath::Abs(Lat[j]);
		DzCam[j] = A <= Hw ? -Crown * A : -Crown * Hw - 0.04 * (A - Hw);
	}
	TArray<double> Dz;
	Dz.SetNumUninitialized(NSt * Nc);
	for (int32 i = 0; i < NSt; ++i) for (int32 j = 0; j < Nc; ++j) Dz[i * Nc + j] = DzCam[j];
	if (bPoor)
	{
		TArray<double> Dmg;
		Cond->Displace(S, Lat, Half, Hw, Dmg);
		for (int32 i = 0; i < NSt; ++i)
		{
			const double Taper = HtsStripMath::SmoothStep(0.0, TaperM, S[i]) * HtsStripMath::SmoothStep(0.0, TaperM, Length - S[i]);
			for (int32 j = 0; j < Nc; ++j) Dz[i * Nc + j] += FMath::Max(Dmg[i * Nc + j] * Taper, -MaxDamageDepthM);   // damage never digs below the ground the road was cut for
		}
	}
	// fold guard: on the inside of a bend the offset stays short of the centre of curvature (a hairpin squeezed 1:19 would turn the ribbon inside out); the road narrows there
	TArray<double> Lim;
	Lim.Init(1e30, NSt);
	TArray<double> Kst;
	Kst.Init(0.0, NSt);
	if (NSt >= 3)
	{
		TArray<double> Kap;
		Kap.SetNum(NSt - 1);
		for (int32 i = 0; i + 1 < NSt; ++i)
		{
			const double Cr = T[i].X * T[i + 1].Y - T[i].Y * T[i + 1].X;
			const double Dt = T[i].X * T[i + 1].X + T[i].Y * T[i + 1].Y;
			const double SegL = FMath::Max(FVector2d::Distance(HtsXy(P[i + 1]), HtsXy(P[i])), 0.05);
			Kap[i] = FMath::Atan2(Cr, Dt) / SegL;
		}
		for (int32 i = 1; i + 1 < NSt; ++i) Kst[i] = 0.5 * (Kap[i - 1] + Kap[i]);
		Kst[0] = Kap[0];
		Kst[NSt - 1] = Kap[NSt - 2];
		// the pull follows the bend, not every station: the limit comes from the curvature averaged over GuardWinM along the road (one station of jittery data pulled the inner edge, and the lines
		// the material paints from the columns, into a zigzag that ended in the lane: the hero road, shot_96); a station's own centre of curvature still stops the edge (offset past it folds the ribbon)
		for (int32 i = 0; i < NSt; ++i)
		{
			double Acc = Kst[i];
			int32 Cnt = 1;
			for (int32 j = i - 1; j >= 0 && S[i] - S[j] <= 0.5 * GuardWinM; --j) { Acc += Kst[j]; ++Cnt; }
			for (int32 j = i + 1; j < NSt && S[j] - S[i] <= 0.5 * GuardWinM; ++j) { Acc += Kst[j]; ++Cnt; }
			Lim[i] = FMath::Min(0.85 / FMath::Max(FMath::Abs(Acc / Cnt), 1e-6), 1.0 / FMath::Max(FMath::Abs(Kst[i]), 1e-6));
		}
		TightM = 0.0; TightS = 0.0; TightRadiusM = 1e9;
		for (int32 i = 1; i + 1 < NSt; ++i)
		{
			if (S[i] < 3.0 || S[i] > Length - 3.0 || 0.85 / FMath::Max(FMath::Abs(Kst[i]), 1e-6) >= Half) continue;      // (the bend of the data at the station, not the smoothed pull: acceptance N12 counts the data's bends)
			TightM += 0.5 * (S[i + 1] - S[i - 1]);
			const double Rad = 1.0 / FMath::Max(FMath::Abs(Kst[i]), 1e-6);
			if (Rad < TightRadiusM) { TightRadiusM = Rad; TightS = S[i]; }
		}
		// the width left for traffic (shoulders included) once the inner edge is pulled in, against what two trucks need; the first and last 6 m belong to the junction surfaces
		NarrowM = 0.0; NarrowUseM = 1e30; NarrowS = 0.0; NarrowRadiusM = 0.0;
		if (PassM > 0.0)
		{
			for (int32 i = 1; i + 1 < NSt; ++i)
			{
				if (S[i] < 6.0 || S[i] > Length - 6.0) continue;
				if (Lim[i] >= Half) continue;                                   // the bend does not pull the inner edge in here (a road that is narrow on its own is N18's business)
				const double Use = Half + Lim[i];
				if (Use >= PassM) continue;
				NarrowM += 0.5 * (S[i + 1] - S[i - 1]);
				if (Use < NarrowUseM) { NarrowUseM = Use; NarrowS = S[i]; NarrowRadiusM = 1.0 / FMath::Max(FMath::Abs(Kst[i]), 1e-6); }
			}
		}
	}
	V.SetNumUninitialized(NSt * Nc);
	// a widened hairpin apex (FHtsRoad::Apexes, D-HP1): the outer edge column on the side away from the turn's centre goes out by the widening; the lanes and their lines stay
	TArray<double> ExL, ExR;
	ExL.Init(0.0, NSt); ExR.Init(0.0, NSt);
	if (Road)
	{
		for (int32 i = 0; i < NSt; ++i)
			for (const FHtsApex& A : Road->Apexes)
			{
				const double E = A.ExtraAt(P[i], Half) * Road->ApexEndFade(P[i]);
				if (E <= 0.0) continue;
				double& Side = A.SideAt(P[i], T[i]) > 0 ? ExL[i] : ExR[i];
				Side = FMath::Max(Side, E);
			}
	}
	for (int32 i = 0; i < NSt; ++i)
	{
		const FVector2d N2(-T[i].Y, T[i].X);
		for (int32 j = 0; j < Nc; ++j)
		{
			double L = Lat[j];
			const bool bInner = (L * Kst[i]) > 0.0;
			if (bInner && FMath::Abs(L) > Lim[i]) L = (L > 0.0 ? 1.0 : -1.0) * Lim[i];
			if (j == 0) L -= ExR[i];
			else if (j == Nc - 1) L += ExL[i];
			V[i * Nc + j] = FVector3d(P[i].X + N2.X * L, P[i].Y + N2.Y * L, P[i].Z + Dz[i * Nc + j]);
		}
	}
	// vertex normals from the central differences along and across the road
	N.SetNumUninitialized(NSt * Nc);
	for (int32 i = 0; i < NSt; ++i)
	{
		for (int32 j = 0; j < Nc; ++j)
		{
			const FVector3d Ds = (i == 0) ? V[Nc + j] - V[j] : (i == NSt - 1 ? V[i * Nc + j] - V[(i - 1) * Nc + j] : V[(i + 1) * Nc + j] - V[(i - 1) * Nc + j]);
			const FVector3d Dl = (j == 0) ? V[i * Nc + 1] - V[i * Nc] : (j == Nc - 1 ? V[i * Nc + j] - V[i * Nc + j - 1] : V[i * Nc + j + 1] - V[i * Nc + j - 1]);
			FVector3d Nn = FVector3d::CrossProduct(Ds, Dl);
			if (Nn.Z < 0.0) Nn = -Nn;
			const double Len = Nn.Size();
			if (Len > 1e-6) Nn /= Len; else Nn = FVector3d(0, 0, 1);
			N[i * Nc + j] = FVector3f(static_cast<float>(Nn.X), static_cast<float>(Nn.Y), static_cast<float>(Nn.Z));
		}
	}
	C.SetNumUninitialized(NSt * Nc);
	UV.SetNumUninitialized(NSt * Nc);
	for (int32 i = 0; i < NSt; ++i)
	{
		for (int32 j = 0; j < Nc; ++j)
		{
			if (bUseCondition) C[i * Nc + j] = Cond->VertexData(S[i], Lat[j], Half);
			else if (Half - Hw > 1e-3) C[i * Nc + j] = FColor(60, static_cast<uint8>(FMath::Clamp(FMath::Pow(FMath::Abs(Lat[j]) / Half, 1.6), 0.0, 1.0) * 255.0), 0, 255);
			// no shoulder (the 1:1 corridor): the edge dirt ran across the whole carriageway and the material drew the road as gravel; no data says dirt, so none, and the gravel blend
			// only on an unpaved road (FHtsCondition's rule: an unpaved surface tag, or class TRK)
			else C[i * Nc + j] = FColor(60, 0, (Cond.IsValid() && Cond->IsUnpaved()) ? 255 : 0, 255);
			const double Lu = j == 0 ? Lat[j] - ExR[i] : (j == Nc - 1 ? Lat[j] + ExL[i] : Lat[j]);      // (the widened shoulder is not stretched: its u goes on 1:1)
			UV[i * Nc + j] = FVector2f(static_cast<float>(MarkU(Lu)), static_cast<float>(S[i]));
		}
	}
}

double FHtsStrip::MarkU(double L) const
{
	// (the material's HalfWidth and Half are the class width / 2 and that + the shoulder: Tools/roads/ue_road_material.py PARAMS; a strip widened to 6.6 m of an SH class of 5.5 m drew its centre
	// line 0.55 m off the centre and an edge line 1.4 m inside the lane, and the lines jumped at every joint with a road of another width)
	const FHtsRoadClass& Spec = FHtsRoadClasses::Get(Cls);
	const double CHw = 0.5 * Spec.Width, CHalf = CHw + Spec.Shoulder;
	const double A = FMath::Abs(L);
	const double M = A <= Hw ? A * CHw / FMath::Max(Hw, 1e-6) : CHw + (A - Hw);
	return CHalf + (L < 0.0 ? -M : M);
}

void FHtsStrip::EndRow(bool bAtStart, FVector3d OutRow[5], FColor OutColors[5]) const
{
	const int32 Nc = Lat.Num();
	const int32 St = bAtStart ? 0 : P.Num() - 1;
	const double Want[5] = { -Half, -Hw, 0.0, Hw, Half };
	for (int32 k = 0; k < 5; ++k)
	{
		int32 Best = 0;
		double BestD = 1e30;
		for (int32 j = 0; j < Nc; ++j)
		{
			const double D = FMath::Abs(Lat[j] - Want[k]);
			if (D < BestD) { BestD = D; Best = j; }
		}
		OutRow[k] = V[St * Nc + Best];
		OutColors[k] = C[St * Nc + Best];
	}
}

int32 FHtsStrip::AddToCells(FHtsMeshCells& Cells, const FHtsHeightField* Ground, FHtsGroundCheck* Check) const
{
	const int32 NSt = P.Num();
	const int32 Nc = Lat.Num();
	if (NSt < 2) return 0;
	int32 NTri = 0;
	// runs of stations whose segment midpoints fall into the same cell
	TArray<FIntPoint> Keys;
	Keys.SetNum(NSt - 1);
	for (int32 i = 0; i + 1 < NSt; ++i) Keys[i] = Cells.KeyOf(0.5 * (P[i].X + P[i + 1].X), 0.5 * (P[i].Y + P[i + 1].Y));
	int32 Run0 = 0;
	for (int32 i = 1; i <= NSt - 1; ++i)
	{
		if (i < NSt - 1 && Keys[i] == Keys[Run0]) continue;
		const int32 I0 = Run0, I1 = i;                          // stations I0 .. I1 (inclusive), segments I0 .. I1-1
		const int32 M = I1 - I0 + 1;
		FHtsMeshBatch B;
		B.P.SetNumUninitialized(M * Nc); B.N.SetNumUninitialized(M * Nc); B.UV.SetNumUninitialized(M * Nc); B.C.SetNumUninitialized(M * Nc);
		for (int32 q = 0; q < M; ++q)
		{
			for (int32 j = 0; j < Nc; ++j)
			{
				const int32 Src = (I0 + q) * Nc + j, Dst = q * Nc + j;
				B.P[Dst] = V[Src]; B.N[Dst] = N[Src]; B.UV[Dst] = UV[Src]; B.C[Dst] = C[Src];
			}
		}
		for (int32 q = 0; q < M - 1; ++q)
		{
			for (int32 j = 0; j < Nc - 1; ++j)
			{
				const int32 A = q * Nc + j, Bq = (q + 1) * Nc + j, Cq = (q + 1) * Nc + j + 1, D = q * Nc + j + 1;
				B.Tris.Add(FIntVector(A, Bq, Cq));
				B.Tris.Add(FIntVector(A, Cq, D));
			}
		}
		NTri += Cells.Add(Keys[Run0], B, HtsSlots::OfClass(Cls));
		// aprons under the two outer edges: a vertical face down to the ground (the 19:1 maps). With a verge band (K40, the 1:1 corridor) the edge goes on level over the band and down the bank
		// to the ground where the ground lies below the band; the vertical face stays where the ground stands above the band (buried, the hill side), and under a bank that ends in the air
		const bool bBank = !bBridge && VergeBandM > 0.0 && VergeBankH > 0.0 && Ground && Ground->IsValid();
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const int32 Col = Side < 0 ? 0 : Nc - 1;
			// three rows per station (edge, band end, bank foot); a run of this side with no bank anywhere keeps the plain face's two (edge, foot)
			TArray<FVector3d> Rows; Rows.SetNumUninitialized(3 * M);
			TArray<FVector3f> Nrm; Nrm.SetNumUninitialized(3 * M);
			bool bAnyBank = false;
			for (int32 q = 0; q < M; ++q)
			{
				const FVector3d Top = V[(I0 + q) * Nc + Col];
				const FVector2d N2 = FVector2d(-T[I0 + q].Y, T[I0 + q].X) * Side;
				double Depth = Skirt, Raw = 0.0;
				if (!bBridge && Ground && Ground->IsValid())
				{
					Raw = Top.Z - Ground->At(Top.X, Top.Y);
					Depth = FMath::Clamp(Raw + 0.05, SkirtM, SkirtMaxM);
				}
				const FVector3f Nn(static_cast<float>(N2.X), static_cast<float>(N2.Y), 0.f);
				FVector3d* Row = &Rows[3 * q];
				FVector3f* Nr = &Nrm[3 * q];
				for (int32 r = 0; r < 3; ++r) { Row[r] = Top - FVector3d(0, 0, r == 2 ? Depth : 0.5 * Depth * r); Nr[r] = Nn; }
				double Wall = FMath::Max(Raw, 0.0);         // the height of vertical face that shows over the ground
				if (bBank)
				{
					const FVector2d Out = N2.GetSafeNormal();
					const FVector3d Bv(Top.X + Out.X * VergeBandM, Top.Y + Out.Y * VergeBandM, Top.Z - VergeFall * VergeBandM);
					// the bank is the ground plus the band's height over it thinning by 1 / VergeBankH per metre out: the carve's own fill wedge (its face falls at the hillside's slope + the fill
					// slope, 2H:1V alone on flat ground), so it lands on the ground at Gap * VergeBankH whatever the hillside does, and runs on along its line BankTuckM into the ground. A drop the bank
					// cannot close within BankMaxM (over 4 m: a retaining wall's height, a bridge opening, a spike of the data) keeps the vertical face: a bank there fanned 8 m out over a
					// truss's abutment from a lane whose first point stood 7.6 m over the deck (look26, deck 357309433)
					const double Gap = Bv.Z - Ground->At(Bv.X, Bv.Y);
					if (Gap > 0.05 && Gap * VergeBankH <= BankMaxM)
					{
						bAnyBank = true;
						const double Dk = Gap * VergeBankH;
						const FVector3d Kv(Bv.X + Out.X * Dk, Bv.Y + Out.Y * Dk, Ground->At(Bv.X + Out.X * Dk, Bv.Y + Out.Y * Dk));
						const FVector3d Foot = Bv + (Kv - Bv) * (1.0 + BankTuckM / FMath::Max(Bv.Z - Kv.Z, 0.05));
						Row[1] = Bv; Row[2] = Foot;
						const FVector3d Up = FVector3d(Out.X * VergeFall, Out.Y * VergeFall, 1.0).GetSafeNormal();
						const double Fall = (Bv.Z - Foot.Z) / FMath::Max(FVector2d::Distance(HtsXy(Bv), HtsXy(Foot)), 1e-6);
						const FVector3d Bank = FVector3d(Out.X * Fall, Out.Y * Fall, 1.0).GetSafeNormal();
						Nr[0] = FVector3f(Up); Nr[1] = FVector3f((Up + Bank).GetSafeNormal()); Nr[2] = FVector3f(Bank);
						Wall = 0.0;
					}
				}
				if (Check && !bBridge && Ground && Ground->IsValid() && !(Road && Road->bTunnel) && q + 1 < M && S[I0 + q] >= PortalSkipStart && S[I0 + q] <= Length - PortalSkipEnd)
				{
					const double Seg = FVector2d::Distance(HtsXy(V[(I0 + q + 1) * Nc + Col]), HtsXy(Top));
					Check->Edges += Seg;
					const bool bBur = Raw < -0.10, bFlo = Raw > 3.0;
					if (bBur) Check->BuriedM += Seg;
					if (bFlo) Check->FloatingM += Seg;
					if (Raw > WallShowsM) Check->RaisedM += Seg;
					if (Wall > WallShowsM) Check->WallM += Seg;
					if ((bBur || bFlo) && (Check->Worst.Num() == 0 || Check->Worst.Last().Road != Idx || FVector2d::Distance(HtsXy(Check->Worst.Last().P), HtsXy(Top)) > 10.0))
						Check->Worst.Add({ Top, Raw, Idx, bBur });
				}
			}
			const int32 NRow = bAnyBank ? 3 : 2;
			FHtsMeshBatch Sk;
			Sk.P.SetNumUninitialized(NRow * M); Sk.N.SetNumUninitialized(NRow * M); Sk.UV.SetNumUninitialized(NRow * M); Sk.C.SetNumUninitialized(NRow * M);
			for (int32 q = 0; q < M; ++q)
			{
				const uint8 Wear = C[(I0 + q) * Nc + Col].R;
				double U = 0.0;
				for (int32 r = 0; r < NRow; ++r)
				{
					const int32 Src = 3 * q + (bAnyBank ? r : 2 * r);
					if (r) U += (Rows[Src] - Rows[Src - (bAnyBank ? 1 : 2)]).Size();
					Sk.P[r * M + q] = Rows[Src]; Sk.N[r * M + q] = Nrm[Src];
					Sk.UV[r * M + q] = FVector2f(static_cast<float>(U), static_cast<float>(S[I0 + q]));
					Sk.C[r * M + q] = FColor(Wear, 255, 255, 255);
				}
			}
			for (int32 r = 0; r + 1 < NRow; ++r)
			{
				for (int32 q = 0; q < M - 1; ++q)
				{
					const int32 A = r * M + q, Bn = (r + 1) * M + q;
					FIntVector T1(A, A + 1, Bn + 1), T2(A, Bn + 1, Bn);
					if (Side < 0) { Swap(T1.Y, T1.Z); Swap(T2.Y, T2.Z); }
					Sk.Tris.Add(T1); Sk.Tris.Add(T2);
				}
			}
			NTri += Cells.Add(Keys[Run0], Sk, HtsSlots::Skirt);
		}
		Run0 = i;
	}
	return NTri;
}
