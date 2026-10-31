#include "HtsFurniture.h"

#include "Async/ParallelFor.h"
#include "HtsDrivability.h"
#include "HtsMath.h"
#include "HtsNetworkOps.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

namespace
{
	struct FProfPt { double Lat, Up; };
	typedef TArray<FProfPt> FProf;

	double Dot2(const FVector2d& A, const FVector2d& B) { return A.X * B.X + A.Y * B.Y; }

	/** Sweeps the cross-section Prof (lateral, up; a convex outline) along the footing line P with unit tangent T and outward lateral axis N. One quad strip per profile edge (own vertices, flat normals
	 *  across the face), end caps are fans. Same construction as barriers.py extrude(). Returns the triangle count. */
	int32 Extrude(FHtsMeshCells& Cells, const FIntPoint& Key, const TArray<FVector3d>& P, const TArray<FVector2d>& T, const TArray<FVector2d>& N, FProf Prof, int32 Slot, const FColor& Colour,
		const TArray<double>* Hs = nullptr, const TArray<double>* Lean = nullptr, bool bClosed = true, bool bCaps = true, double U0 = 0.0, bool bSkipBottom = false)
	{
		const int32 M = P.Num();
		if (M < 2) return 0;
		if (bClosed && (FMath::Abs(Prof[0].Lat - Prof.Last().Lat) > 1e-9 || FMath::Abs(Prof[0].Up - Prof.Last().Up) > 1e-9)) { const FProfPt First = Prof[0]; Prof.Add(First); }
		TArray<double> S;
		S.SetNum(M);
		S[0] = 0.0;
		for (int32 i = 1; i < M; ++i) S[i] = S[i - 1] + FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i - 1]));
		FVector2d Cen(0, 0);
		const int32 NC = bClosed ? Prof.Num() - 1 : Prof.Num();
		for (int32 k = 0; k < NC; ++k) { Cen.X += Prof[k].Lat; Cen.Y += Prof[k].Up; }
		Cen /= FMath::Max(NC, 1);
		double MinUp = Prof[0].Up;
		for (const FProfPt& Pp : Prof) MinUp = FMath::Min(MinUp, Pp.Up);
		auto At = [&](int32 i, double Lat, double Up) -> FVector3d
		{
			const double H = Hs ? (*Hs)[i] : 1.0, Ln = Lean ? (*Lean)[i] : 0.0;
			const double L = Lat + Ln * Up;
			return FVector3d(P[i].X + N[i].X * L, P[i].Y + N[i].Y * L, P[i].Z + Up * H);
		};
		int32 NTri = 0;
		for (int32 e = 0; e + 1 < Prof.Num(); ++e)
		{
			const FVector2d A(Prof[e].Lat, Prof[e].Up), B(Prof[e + 1].Lat, Prof[e + 1].Up);
			const FVector2d Edge = B - A;
			FVector2d Out(Edge.Y, -Edge.X);
			if (Dot2(Out, 0.5 * (A + B) - Cen) < 0.0) Out = -Out;
			if (bSkipBottom && Edge.Y == 0.0 && A.Y <= MinUp + 1e-9) continue;     // the underside lies in the ground: nobody sees it
			const bool bFlat = FMath::Abs(Edge.X) > FMath::Abs(Edge.Y);       // a top / bottom face: V runs across it, not up (else the texture smears into stripes)
			const float Va = static_cast<float>(bFlat ? A.X : A.Y), Vb = static_cast<float>(bFlat ? B.X : B.Y);
			FHtsMeshBatch Bt;
			Bt.P.Reserve(2 * M); Bt.N.Reserve(2 * M); Bt.UV.Reserve(2 * M); Bt.C.Reserve(2 * M);
			for (int32 i = 0; i < M; ++i)
			{
				const FVector3d Pa = At(i, A.X, A.Y), Pb = At(i, B.X, B.Y);
				FVector3d Nn(N[i].X * Out.X, N[i].Y * Out.X, Out.Y);
				Nn = Nn.GetSafeNormal();
				const FVector3f Nf(static_cast<float>(Nn.X), static_cast<float>(Nn.Y), static_cast<float>(Nn.Z));
				Bt.P.Add(Pa); Bt.P.Add(Pb); Bt.N.Add(Nf); Bt.N.Add(Nf);
				Bt.UV.Add(FVector2f(static_cast<float>(U0 + S[i]), Va)); Bt.UV.Add(FVector2f(static_cast<float>(U0 + S[i]), Vb));
				Bt.C.Add(Colour); Bt.C.Add(Colour);
			}
			for (int32 i = 0; i + 1 < M; ++i)
			{
				const int32 Q[4] = { 2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 3 };
				const int32 Tr[2][3] = { { Q[0], Q[1], Q[3] }, { Q[0], Q[3], Q[2] } };
				for (int32 t = 0; t < 2; ++t)
				{
					const FVector3d Cr = FVector3d::CrossProduct(Bt.P[Tr[t][1]] - Bt.P[Tr[t][0]], Bt.P[Tr[t][2]] - Bt.P[Tr[t][0]]);
					if (Cr.SizeSquared() < 1e-14) continue;
					const FVector3d W(Bt.N[Tr[t][0]].X, Bt.N[Tr[t][0]].Y, Bt.N[Tr[t][0]].Z);
					Bt.Tris.Add(FVector3d::DotProduct(Cr, W) >= 0.0 ? FIntVector(Tr[t][0], Tr[t][1], Tr[t][2]) : FIntVector(Tr[t][0], Tr[t][2], Tr[t][1]));
				}
			}
			if (Bt.Tris.Num() > 0) NTri += Cells.Add(Key, Bt, Slot);
		}
		if (bCaps && bClosed)
		{
			for (int32 End = 0; End < 2; ++End)
			{
				const int32 i = End == 0 ? 0 : M - 1;
				const double Sgn = End == 0 ? -1.0 : 1.0;
				FHtsMeshBatch Bt;
				FVector3d Ctr(0, 0, 0);
				for (int32 k = 0; k < NC; ++k)
				{
					const FVector3d Q = At(i, Prof[k].Lat, Prof[k].Up);
					Bt.P.Add(Q); Ctr += Q;
					Bt.UV.Add(FVector2f(static_cast<float>(Prof[k].Lat), static_cast<float>(Prof[k].Up)));
				}
				Ctr /= FMath::Max(NC, 1);
				Bt.P.Add(Ctr); Bt.UV.Add(FVector2f(0.f, 0.f));
				const FVector3d Nrm(T[i].X * Sgn, T[i].Y * Sgn, 0.0);
				const FVector3f Nf(static_cast<float>(Nrm.X), static_cast<float>(Nrm.Y), 0.f);
				for (int32 k = 0; k < Bt.P.Num(); ++k) { Bt.N.Add(Nf); Bt.C.Add(Colour); }
				for (int32 k = 0; k < NC; ++k)
				{
					const int32 A = k, B = (k + 1) % NC, C = NC;
					const FVector3d Cr = FVector3d::CrossProduct(Bt.P[B] - Bt.P[A], Bt.P[C] - Bt.P[A]);
					Bt.Tris.Add(FVector3d::DotProduct(Cr, Nrm) >= 0.0 ? FIntVector(A, B, C) : FIntVector(A, C, B));
				}
				NTri += Cells.Add(Key, Bt, Slot);
			}
		}
		return NTri;
	}

	/** A stone block / post: centre c (xyz at the foot), tangent t and outward axis n, tapering a little to the top, leaning by Lean (m per m). */
	int32 Box(FHtsMeshCells& Cells, const FIntPoint& Key, const FVector3d& C, const FVector2d& T, const FVector2d& N, double HalfT, double HalfN, double H, int32 Slot, const FColor& Colour,
		double Lean = 0.0, double TopShrink = 0.85, double Sink = 0.25)
	{
		TArray<FVector3d> P;
		P.Add(FVector3d(C.X - T.X * HalfT, C.Y - T.Y * HalfT, C.Z));
		P.Add(FVector3d(C.X + T.X * HalfT, C.Y + T.Y * HalfT, C.Z));
		TArray<FVector2d> Tv = { T, T }, Nv = { N, N };
		TArray<double> Ln = { Lean, Lean };
		FProf Prof = { { -HalfN, -Sink }, { -HalfN * TopShrink, H }, { HalfN * TopShrink, H }, { HalfN, -Sink } };
		return Extrude(Cells, Key, P, Tv, Nv, Prof, Slot, Colour, nullptr, &Ln, true, true);
	}

	void MovingAverage(TArray<double>& X, int32 K)
	{
		if (X.Num() < 3) return;
		TArray<double> Y;
		Y.SetNum(X.Num());
		const int32 N = X.Num();
		for (int32 i = 0; i < N; ++i)
		{
			double S = 0.0;
			for (int32 d = -K; d <= K; ++d) S += X[FMath::Clamp(i + d, 0, N - 1)];
			Y[i] = S / (2 * K + 1);
		}
		X = MoveTemp(Y);
	}

	/** Hysteresis runs of X >= On that continue while X >= Off, bridging gaps shorter than Gap metres; (first, last) sample pairs at least MinLen metres long. */
	void Runs(const TArray<double>& X, double On, double Off, const TArray<double>& S, double MinLen, double Gap, TArray<TPair<int32, int32>>& Out)
	{
		Out.Reset();
		const int32 N = X.Num();
		TArray<TPair<int32, int32>> Raw;
		int32 i = 0;
		while (i < N)
		{
			if (X[i] < On) { ++i; continue; }
			int32 j = i;
			while (j + 1 < N && X[j + 1] >= Off) ++j;
			Raw.Add(TPair<int32, int32>(i, j));
			i = j + 1;
		}
		TArray<TPair<int32, int32>> Merged;
		for (const TPair<int32, int32>& R : Raw)
		{
			if (Merged.Num() > 0 && S[R.Key] - S[Merged.Last().Value] <= Gap) Merged.Last().Value = R.Value;
			else Merged.Add(R);
		}
		for (const TPair<int32, int32>& R : Merged) { if (S[R.Value] - S[R.Key] >= MinLen) Out.Add(R); }
	}

	enum class EKind : uint8 { None, WBeam, Concrete, Parapet, Guard };

	/** Valley-side barrier type of a stretch and its paint style. */
	void PickStyle(FRandomStream& Rng, int32 Cls, double Drop, EKind& Kind, int32& Style, bool bNoNone = false)
	{
		struct FW { EKind K; double W; };
		TArray<FW> W;
		switch (FMath::Min(Cls, 4))
		{
		case 0: W = { { EKind::WBeam, 0.35 }, { EKind::Parapet, 0.45 }, { EKind::None, 0.20 } }; break;      // R2e (producer 31 Oct): no continuous concrete wall on a hill road; the Kumaon photos show parapet blocks, W-beam on the newer NH stretches, stretches with nothing
		case 1: W = { { EKind::Parapet, 0.50 }, { EKind::WBeam, 0.22 }, { EKind::Guard, 0.15 }, { EKind::None, 0.13 } }; break;
		case 2: W = { { EKind::Guard, 0.38 }, { EKind::Parapet, 0.34 }, { EKind::None, 0.28 } }; break;
		case 3: W = { { EKind::Guard, 0.42 }, { EKind::Parapet, 0.26 }, { EKind::None, 0.32 } }; break;
		default: W = { { EKind::Guard, 0.30 }, { EKind::Parapet, 0.08 }, { EKind::None, 0.62 } }; break;
		}
		if (Drop > 8.0 || bNoNone) { TArray<FW> NoNone; for (const FW& X : W) { if (X.K != EKind::None) NoNone.Add(X); } if (NoNone.Num() > 0) W = NoNone; }
		double Sum = 0.0;
		for (const FW& X : W) Sum += X.W;
		double Pick = Rng.FRand() * Sum;
		Kind = W.Last().K;
		for (const FW& X : W) { if (Pick < X.W) { Kind = X.K; break; } Pick -= X.W; }
		Style = 0;
		if (Kind == EKind::Parapet || Kind == EKind::Guard)
		{
			const double R = Rng.FRand();
			Style = R < 0.10 ? 0 : R < 0.65 ? 64 : 192;      // R2e: whitewash + black base (the photos' parapets), white-black blocks, a few plain; the BRO yellow-black scheme is the border roads', not Kumaon's
		}
	}

	/** One road, resampled every StepM metres from its swept strip: centre, tangent, left axis, the true edge of the surface on both sides (after the fold guard) and the height there. */
	struct FSamples
	{
		TArray<double> S;
		TArray<FVector3d> P;
		TArray<FVector2d> T, N;
		TArray<double> HalfL, HalfR;       // distance from the centre to the left / right edge of the surface
		TArray<double> ZL, ZR;             // surface height at those edges
		double Shoulder = 0.0;             // the road's own shoulder beyond the surface edge (FHtsRoad::ShoulderM when set: the 1:1 corridor's bare-carriageway strips); 0 when the strip carries it (the 19:1 maps)
		int32 Num() const { return S.Num(); }
	};

	bool Resample(const FHtsStrip& St, double Step, FSamples& Out)
	{
		const int32 NS = St.Stations(), NC = St.Columns();
		if (NS < 2 || NC < 3) return false;
		const double L = St.S.Last();
		if (L < 6.0) return false;
		// per station: the edge distances
		TArray<double> HL, HR, ZL, ZR;
		HL.SetNum(NS); HR.SetNum(NS); ZL.SetNum(NS); ZR.SetNum(NS);
		for (int32 j = 0; j < NS; ++j)
		{
			const FVector2d Nj(-St.T[j].Y, St.T[j].X);
			double Mx = -1e30, Mn = 1e30, Zx = St.P[j].Z, Zn = St.P[j].Z;
			for (int32 c = 0; c < NC; ++c)
			{
				const FVector3d& V = St.Vert(j, c);
				const double Lc = Dot2(HtsXy(V) - HtsXy(St.P[j]), Nj);
				if (Lc > Mx) { Mx = Lc; Zx = V.Z; }
				if (Lc < Mn) { Mn = Lc; Zn = V.Z; }
			}
			HL[j] = FMath::Max(Mx, 0.5); HR[j] = FMath::Max(-Mn, 0.5); ZL[j] = Zx; ZR[j] = Zn;
		}
		// the surface edge is not smooth (worn roads have crumbled edges, the fold guard pulls the inside of a bend in): the furniture keeps clear of the widest edge within 2 m
		{
			TArray<double> HL2 = HL, HR2 = HR;
			for (int32 j = 0; j < NS; ++j)
			{
				for (int32 k = j - 1; k >= 0 && St.S[j] - St.S[k] <= 2.0; --k) { HL2[j] = FMath::Max(HL2[j], HL[k]); HR2[j] = FMath::Max(HR2[j], HR[k]); }
				for (int32 k = j + 1; k < NS && St.S[k] - St.S[j] <= 2.0; ++k) { HL2[j] = FMath::Max(HL2[j], HL[k]); HR2[j] = FMath::Max(HR2[j], HR[k]); }
			}
			HL = MoveTemp(HL2); HR = MoveTemp(HR2);
		}
		const int32 N = FMath::FloorToInt(L / Step) + 1;
		Out.S.Reserve(N); Out.P.Reserve(N); Out.T.Reserve(N); Out.N.Reserve(N); Out.HalfL.Reserve(N); Out.HalfR.Reserve(N); Out.ZL.Reserve(N); Out.ZR.Reserve(N);
		int32 j = 0;
		for (int32 i = 0; i < N; ++i)
		{
			const double s = FMath::Min(i * Step, L);
			while (j + 2 < NS && St.S[j + 1] < s) ++j;
			const double Span = FMath::Max(St.S[j + 1] - St.S[j], 1e-9);
			const double F = FMath::Clamp((s - St.S[j]) / Span, 0.0, 1.0);
			const FVector3d Pc = FMath::Lerp(St.P[j], St.P[j + 1], F);
			FVector2d Tt = FMath::Lerp(St.T[j], St.T[j + 1], F);
			if (Tt.SizeSquared() < 1e-12) Tt = St.T[j];
			Tt = Tt.GetSafeNormal();
			Out.S.Add(s); Out.P.Add(Pc); Out.T.Add(Tt); Out.N.Add(FVector2d(-Tt.Y, Tt.X));
			Out.HalfL.Add(FMath::Lerp(HL[j], HL[j + 1], F)); Out.HalfR.Add(FMath::Lerp(HR[j], HR[j + 1], F));
			Out.ZL.Add(FMath::Lerp(ZL[j], ZL[j + 1], F)); Out.ZR.Add(FMath::Lerp(ZR[j], ZR[j + 1], F));
		}
		return Out.Num() >= 2;
	}

	struct FCtx
	{
		const FHtsHeightField* Ground = nullptr;
		const FHtsFurnitureOptions* Opt = nullptr;
		FHtsMeshCells* Cells = nullptr;
		FHtsFurnitureStats* Stats = nullptr;
	};

	/** The lateral position of the furniture line of sample i on `Side` (+1 left, -1 right) and the surface height there. */
	double LatOf(const FSamples& Sm, int32 i, double Side, double Beyond) { return (Side > 0 ? Sm.HalfL[i] : Sm.HalfR[i]) + Sm.Shoulder + Beyond; }
	double ZAt(const FSamples& Sm, int32 i, double Side, double Beyond) { return (Side > 0 ? Sm.ZL[i] : Sm.ZR[i]) - 0.04 * (Sm.Shoulder + Beyond); }
	FVector3d PointAt(const FSamples& Sm, int32 i, double Side, double Beyond)
	{
		const double L = LatOf(Sm, i, Side, Beyond);
		return FVector3d(Sm.P[i].X + Sm.N[i].X * Side * L, Sm.P[i].Y + Sm.N[i].Y * Side * L, ZAt(Sm, i, Side, Beyond));
	}

	FIntPoint KeyOfPoint(const FHtsMeshCells& Cells, const FVector3d& P) { return Cells.KeyOf(P.X, P.Y); }

	/** The footing line of a stretch [I0, I1] on one side, with its tangents and outward axes. */
	void Slice(const FSamples& Sm, int32 I0, int32 I1, double Side, double Beyond, TArray<FVector3d>& Q, TArray<FVector2d>& T2, TArray<FVector2d>& N2, TArray<double>& S2)
	{
		Q.Reset(); T2.Reset(); N2.Reset(); S2.Reset();
		for (int32 i = I0; i <= I1; ++i)
		{
			Q.Add(PointAt(Sm, i, Side, Beyond));
			T2.Add(Sm.T[i]);
			N2.Add(Sm.N[i] * Side);
			S2.Add(Sm.S[i]);
		}
	}

	/** R2e: the footing line between two stations S0 < S1 (metres along the road, between samples): the samples strictly inside, the ends interpolated between their neighbours. */
	void SliceAt(const FSamples& Sm, double S0, double S1, double Side, double Beyond, TArray<FVector3d>& Q, TArray<FVector2d>& T2, TArray<FVector2d>& N2, TArray<double>& S2)
	{
		Q.Reset(); T2.Reset(); N2.Reset(); S2.Reset();
		const int32 N = Sm.Num();
		if (N < 2 || !(S1 > S0)) return;
		auto At = [&](double Sv)
		{
			int32 i = 1; while (i + 1 < N && Sm.S[i] < Sv) ++i;      // Sm.S[i - 1] <= Sv <= Sm.S[i]
			const double U = Sm.S[i] > Sm.S[i - 1] ? FMath::Clamp((Sv - Sm.S[i - 1]) / (Sm.S[i] - Sm.S[i - 1]), 0.0, 1.0) : 0.0;
			const FVector3d A = PointAt(Sm, i - 1, Side, Beyond), B = PointAt(Sm, i, Side, Beyond);
			Q.Add(A + (B - A) * U); T2.Add((Sm.T[i - 1] + (Sm.T[i] - Sm.T[i - 1]) * U).GetSafeNormal()); N2.Add((Sm.N[i - 1] + (Sm.N[i] - Sm.N[i - 1]) * U).GetSafeNormal() * Side); S2.Add(Sv);
		};
		At(S0);
		for (int32 i = 0; i < N; ++i) if (Sm.S[i] > S0 + 1e-6 && Sm.S[i] < S1 - 1e-6) { Q.Add(PointAt(Sm, i, Side, Beyond)); T2.Add(Sm.T[i]); N2.Add(Sm.N[i] * Side); S2.Add(Sm.S[i]); }
		At(S1);
	}

	void BuildValley(const FCtx& X, const FSamples& Sm, int32 I0, int32 I1, double Side, EKind Kind, int32 Style, FRandomStream& Rng)
	{
		FHtsMeshCells& Cells = *X.Cells;
		const double Beyond = X.Opt->OutsideM;
		const double StepM = X.Opt->StepM;
		const int32 Weather = Rng.RandRange(40, 199);
		TArray<FVector3d> Q; TArray<FVector2d> T2, N2; TArray<double> S2;
		if (Kind == EKind::Parapet)
		{
			// R2e (producer 31 Oct): masonry parapet BLOCKS with gaps: 2-4 m long, 0.6-1.0 m apart (IRC:SP:48-2023 cl. 2.7.4: "protective parapets with intermittent gaps"; the sizes from the
			// Kumaon photos: design values), 0.6 m high (the usual parapet size of IRC:52-2019 Table 6.2 note 5), 0.45-0.60 m thick; the dice as before (lean, a missing block's rubble)
			const double Thick = Rng.FRandRange(0.45, 0.60);
			const double HBase = Rng.FRandRange(0.57, 0.63);
			const double SEnd = Sm.S[I1];
			double S0 = Sm.S[I0];
			int32 SegI = 0;
			while (S0 < SEnd - 0.5)
			{
				const double Block = Rng.FRandRange(2.0, 4.0), Gap = Rng.FRandRange(0.6, 1.0);
				const double S1 = FMath::Min(S0 + Block, SEnd);
				const bool bFull = S1 - S0 >= Block - 1e-9;
				const bool bMissing = Rng.FRand() < 0.045;
				SliceAt(Sm, S0, S1, Side, Beyond, Q, T2, N2, S2);
				const double H = HBase + 0.02 * Rng.GetFraction() * (Rng.FRand() < 0.5 ? -1.0 : 1.0);
				if (!bMissing && Q.Num() >= 2)
				{
					const double Lean = 0.02 * (Rng.FRand() - 0.5) * 2.0;
					const FColor Col(static_cast<uint8>(Style), static_cast<uint8>(FMath::Clamp(Weather + Rng.RandRange(-25, 24), 0, 255)), static_cast<uint8>(Rng.RandRange(0, 255)), (SegI % 2) ? 255 : 0);
					TArray<double> Hs, Lns;
					for (int32 k = 0; k < Q.Num(); ++k) { Hs.Add(H * (1.0 + 0.01 * FMath::Sin(k * 2.3))); Lns.Add(Lean); }
					FProf Prof = { { -Thick / 2, -0.25 }, { -Thick / 2, 1.0 - 0.08 }, { -Thick / 2 + 0.04, 1.0 }, { Thick / 2 - 0.04, 1.0 }, { Thick / 2, 1.0 - 0.08 }, { Thick / 2, -0.25 } };
					X.Stats->Triangles += Extrude(Cells, KeyOfPoint(Cells, Q[0]), Q, T2, N2, Prof, HtsSlots::Parapet, Col, &Hs, &Lns, true, true, S2[0]);
				}
				else if (bMissing && Q.Num() >= 1)
				{
					const int32 Stones = Rng.RandRange(2, 5);
					for (int32 n = 0; n < Stones; ++n)
					{
						const int32 K = Rng.RandRange(0, Q.Num() - 1);
						const double Off = Rng.FRandRange(0.2, 1.0);
						FVector3d C = Q[K];
						C.X += N2[K].X * Off; C.Y += N2[K].Y * Off;
						X.Stats->Triangles += Box(Cells, KeyOfPoint(Cells, Q[0]), C, T2[K], N2[K], Rng.FRandRange(0.15, 0.3), Rng.FRandRange(0.12, 0.22), Rng.FRandRange(0.12, 0.3), HtsSlots::Rock,
							FColor(0, 120, static_cast<uint8>(Rng.RandRange(0, 255)), 0), 0.15 * (Rng.FRand() - 0.5) * 2.0, 0.8, 0.1);
					}
				}
				if (bFull)      // the report: the full blocks' lengths, the gaps after them, the heights, the styles seen
				{
					FHtsFurnitureStats& St = *X.Stats;
					if (St.PrpPieces == 0) { St.PrpLenMinM = St.PrpLenMaxM = S1 - S0; St.PrpGapMinM = St.PrpGapMaxM = Gap; St.PrpHMinM = St.PrpHMaxM = H; }
					St.PrpLenMinM = FMath::Min(St.PrpLenMinM, S1 - S0); St.PrpLenMaxM = FMath::Max(St.PrpLenMaxM, S1 - S0);
					St.PrpGapMinM = FMath::Min(St.PrpGapMinM, Gap); St.PrpGapMaxM = FMath::Max(St.PrpGapMaxM, Gap);
					St.PrpHMinM = FMath::Min(St.PrpHMinM, H); St.PrpHMaxM = FMath::Max(St.PrpHMaxM, H);
					St.PrpStyles |= Style == 0 ? 1 : Style == 64 ? 2 : Style == 128 ? 4 : 8;
					++St.PrpPieces;
				}
				S0 = S1 + Gap;
				++SegI;
			}
		}
		else if (Kind == EKind::Concrete)
		{
			const double Thick = Kind == EKind::Parapet ? Rng.FRandRange(0.42, 0.50) : 0.60;
			const double HBase = Kind == EKind::Parapet ? Rng.FRandRange(0.78, 0.98) : 0.80;
			int32 SegI = 0;
			int32 i = I0;
			while (i < I1)
			{
				const double Ln = Kind == EKind::Parapet ? Rng.FRandRange(1.8, 5.5) : 3.0;
				const int32 J = FMath::Min(I1, i + FMath::Max(2, FMath::RoundToInt(Ln / StepM)));
				double Gap = 0.02;
				if (Kind == EKind::Parapet)
				{
					const double R = Rng.FRand();
					Gap = R < 0.4 ? 0.0 : R < 0.6 ? 0.0 : R < 0.8 ? 0.06 : R < 0.95 ? 0.18 : 0.35;
				}
				const bool bMissing = Kind == EKind::Parapet && Rng.FRand() < 0.045;
				Slice(Sm, i, J, Side, Beyond, Q, T2, N2, S2);
				if (!bMissing && Q.Num() >= 2)
				{
					const double H = HBase + 0.05 * Rng.GetFraction() * (Rng.FRand() < 0.5 ? -1.0 : 1.0);
					const double Lean = 0.02 * (Rng.FRand() - 0.5) * 2.0;
					const FColor Col(static_cast<uint8>(Kind == EKind::Parapet ? Style : 0), static_cast<uint8>(FMath::Clamp(Weather + Rng.RandRange(-25, 24), 0, 255)), static_cast<uint8>(Rng.RandRange(0, 255)), (SegI % 2) ? 255 : 0);
					TArray<double> Hs, Lns;
					for (int32 k = 0; k < Q.Num(); ++k) { Hs.Add(H * (1.0 + 0.01 * FMath::Sin(k * 2.3))); Lns.Add(Lean); }
					FProf Prof;
					int32 Slot;
					if (Kind == EKind::Parapet)
					{
						Prof = { { -Thick / 2, -0.25 }, { -Thick / 2, 1.0 - 0.08 }, { -Thick / 2 + 0.04, 1.0 }, { Thick / 2 - 0.04, 1.0 }, { Thick / 2, 1.0 - 0.08 }, { Thick / 2, -0.25 } };
						Slot = HtsSlots::Parapet;
					}
					else
					{
						Prof = { { -0.30, -0.2 }, { -0.30, 0.06 }, { -0.17, 0.35 }, { -0.10, 1.0 }, { 0.10, 1.0 }, { 0.17, 0.35 }, { 0.30, 0.06 }, { 0.30, -0.2 } };
						Slot = HtsSlots::Concrete;
					}
					X.Stats->Triangles += Extrude(Cells, KeyOfPoint(Cells, Q[0]), Q, T2, N2, Prof, Slot, Col, &Hs, &Lns, true, true, S2[0]);
				}
				else if (bMissing)
				{
					const int32 Stones = Rng.RandRange(2, 5);
					for (int32 n = 0; n < Stones; ++n)
					{
						const int32 K = Rng.RandRange(0, Q.Num() - 1);
						const double Off = Rng.FRandRange(0.2, 1.0);
						FVector3d C = Q[K];
						C.X += N2[K].X * Off; C.Y += N2[K].Y * Off;
						X.Stats->Triangles += Box(Cells, KeyOfPoint(Cells, Q[0]), C, T2[K], N2[K], Rng.FRandRange(0.15, 0.3), Rng.FRandRange(0.12, 0.22), Rng.FRandRange(0.12, 0.3), HtsSlots::Rock,
							FColor(0, 120, static_cast<uint8>(Rng.RandRange(0, 255)), 0), 0.15 * (Rng.FRand() - 0.5) * 2.0, 0.8, 0.1);
					}
				}
				if (Gap >= StepM) i = J + 1; else i = J;
				++SegI;
				if (J >= I1) break;
			}
		}
		else if (Kind == EKind::Guard)
		{
			const double Spacing = Rng.FRandRange(2.2, 3.2);
			double SAcc = Sm.S[I0];
			while (SAcc <= Sm.S[I1])
			{
				int32 K = I0;
				while (K < I1 && Sm.S[K] < SAcc) ++K;
				if (Rng.FRand() > 0.06)
				{
					const FVector3d C = PointAt(Sm, K, Side, Beyond);
					const FColor Col(static_cast<uint8>((Style == 64 || Style == 192) ? Style : 64), static_cast<uint8>(FMath::Clamp(Weather + Rng.RandRange(-25, 24), 0, 255)), static_cast<uint8>(Rng.RandRange(0, 255)), 0);
					X.Stats->Triangles += Box(Cells, KeyOfPoint(Cells, C), C, Sm.T[K], Sm.N[K] * Side, 0.14 + 0.01 * (Rng.FRand() - 0.5) * 2.0, 0.14, 0.55 + 0.05 * (Rng.FRand() - 0.5) * 2.0, HtsSlots::Parapet, Col,
						0.05 * (Rng.FRand() - 0.5) * 2.0, 0.78, 0.25);
				}
				SAcc += Spacing + 0.45 * (Rng.FRand() - 0.5) * 2.0;
			}
		}
		else if (Kind == EKind::WBeam)
		{
			Slice(Sm, I0, I1, Side, Beyond, Q, T2, N2, S2);
			TArray<double> Bend;
			Bend.Init(0.0, Q.Num());
			const int32 NBend = FMath::Max(0, static_cast<int32>((Sm.S[I1] - Sm.S[I0]) / 90.0));
			for (int32 b = 0; b < NBend; ++b)
			{
				if (Rng.FRand() < 0.6)
				{
					const int32 C = Rng.RandRange(0, Q.Num() - 1), W = Rng.RandRange(2, 4);
					const double V = Rng.FRandRange(0.08, 0.30);
					for (int32 k = FMath::Max(0, C - W); k <= FMath::Min(Q.Num() - 1, C + W); ++k) Bend[k] = V;
				}
			}
			TArray<FVector3d> Qb = Q;
			for (int32 k = 0; k < Qb.Num(); ++k) { Qb[k].X += N2[k].X * Bend[k]; Qb[k].Y += N2[k].Y * Bend[k]; }
			const FProf Prof = { { -0.025, 0.55 }, { -0.025, 0.85 }, { 0.025, 0.85 }, { 0.025, 0.55 } };
			const FColor Col(0, static_cast<uint8>(Weather), static_cast<uint8>(Rng.RandRange(0, 255)), 0);
			const int32 Step = 12;
			for (int32 a = 0; a + 1 < Qb.Num(); a += Step)
			{
				const int32 b = FMath::Min(Qb.Num(), a + Step + 1);
				TArray<FVector3d> Pa; TArray<FVector2d> Ta, Na;
				for (int32 k = a; k < b; ++k) { Pa.Add(Qb[k]); Ta.Add(T2[k]); Na.Add(N2[k]); }
				if (Pa.Num() < 2) continue;
				X.Stats->Triangles += Extrude(Cells, KeyOfPoint(Cells, Pa[0]), Pa, Ta, Na, Prof, HtsSlots::Steel, Col, nullptr, nullptr, true, true, S2[a]);
			}
			double SAcc = Sm.S[I0];
			while (SAcc <= Sm.S[I1])
			{
				int32 K = I0;
				while (K < I1 && Sm.S[K] < SAcc) ++K;
				if (Rng.FRand() > 0.05)
				{
					const int32 Kk = FMath::Clamp(K - I0, 0, Qb.Num() - 1);
					FVector3d C = Qb[Kk];
					C.X += N2[Kk].X * 0.07; C.Y += N2[Kk].Y * 0.07;
					X.Stats->Triangles += Box(Cells, KeyOfPoint(Cells, C), C, Sm.T[K], Sm.N[K] * Side, 0.05, 0.09, 0.92, HtsSlots::Steel, FColor(0, static_cast<uint8>(Weather), 0, 0), 0.0, 1.0, 0.35);
				}
				SAcc += 4.0;
			}
		}
	}

	/** Rubble breast wall on the hill side: pieces 3-8 m long, 1.0-2.4 m high, battered (leaning back), coping on top. */
	void BuildBreast(const FCtx& X, const FSamples& Sm, int32 I0, int32 I1, double Side, const TArray<double>& Hill, FRandomStream& Rng)
	{
		const double StepM = X.Opt->StepM;
		int32 i = I0;
		TArray<FVector3d> Q; TArray<FVector2d> T2, N2; TArray<double> S2;
		while (i < I1)
		{
			const double Ln = Rng.FRandRange(3.0, 8.0);
			const int32 J = FMath::Min(I1, i + FMath::Max(2, FMath::RoundToInt(Ln / StepM)));
			if (Rng.FRand() < 0.06) { i = J; continue; }
			double Mean = 0.0;
			for (int32 k = i; k <= J; ++k) Mean += Hill[k];
			Mean /= (J - i + 1);
			const double H = FMath::Clamp(Mean - 0.3, 1.0, 2.4) + 0.1 * (Rng.FRand() - 0.5) * 2.0;
			Slice(Sm, i, J, Side, 0.25, Q, T2, N2, S2);
			const double Thick = 0.55;
			const FProf Prof = { { -0.12, -0.3 }, { 0.0, 1.0 }, { Thick - 0.05, 1.0 }, { Thick + 0.15, -0.3 } };
			const FColor Col(32, static_cast<uint8>(Rng.RandRange(60, 189)), static_cast<uint8>(Rng.RandRange(0, 255)), 0);
			TArray<double> Hs;
			Hs.Init(H, Q.Num());
			if (Q.Num() >= 2) X.Stats->Triangles += Extrude(*X.Cells, KeyOfPoint(*X.Cells, Q[0]), Q, T2, N2, Prof, HtsSlots::Rock, Col, &Hs, nullptr, true, true, S2[0]);
			i = J;
		}
	}

	/** A road-closed barrier across a free highway end or a closed road: a row of concrete blocks across the whole surface, BackM before the end of the road, painted yellow-black in turns. */
	bool BuildEnd(const FCtx& X, const FSamples& Sm, bool bEndAtLast, FRandomStream& Rng, double BackM)
	{
		const int32 N = Sm.Num();
		const int32 K = FMath::Max(1, FMath::RoundToInt(BackM / X.Opt->StepM));
		const int32 i = bEndAtLast ? N - 1 - K : K;
		if (i < 1 || i > N - 2) return false;
		const FVector2d Fwd = bEndAtLast ? Sm.T[i] : -Sm.T[i];
		const FVector2d Lat = Sm.N[i];
		const double SpanL = Sm.HalfL[i] - 0.30, SpanR = Sm.HalfR[i] - 0.30;
		if (SpanL + SpanR < 1.0) return false;
		TArray<FVector3d> Q;
		TArray<double> Ls;
		for (double L = -SpanR; L <= SpanL + 1e-6; L += 0.5)
		{
			const double F = (L + SpanR) / (SpanL + SpanR);
			const double Z = FMath::Lerp(Sm.ZR[i], Sm.ZL[i], F) * 1.0;
			Q.Add(FVector3d(Sm.P[i].X + Lat.X * L, Sm.P[i].Y + Lat.Y * L, FMath::Min(Z, FMath::Max(Sm.ZL[i], Sm.ZR[i]))));
			Ls.Add(L);
		}
		const int32 Weather = Rng.RandRange(40, 199);
		const FProf Prof = { { -0.30, -0.2 }, { -0.30, 0.06 }, { -0.17, 0.35 }, { -0.10, 1.0 }, { 0.10, 1.0 }, { 0.17, 0.35 }, { 0.30, 0.06 }, { 0.30, -0.2 } };
		const int32 Per = FMath::Max(2, FMath::RoundToInt(X.Opt->EndBlockM / 0.5));
		int32 Bi = 0;
		for (int32 a = 0; a + 1 < Q.Num(); a += Per, ++Bi)
		{
			const int32 b = FMath::Min(Q.Num(), a + Per + 1);
			TArray<FVector3d> Qb; TArray<FVector2d> Tb, Nb;
			for (int32 k = a; k < b; ++k) { Qb.Add(Q[k]); Tb.Add(Lat); Nb.Add(Fwd); }
			if (Qb.Num() < 2) continue;
			TArray<double> Hs;
			Hs.Init(0.8, Qb.Num());
			const FColor Col(128, static_cast<uint8>(FMath::Clamp(Weather + Rng.RandRange(-25, 24), 0, 255)), static_cast<uint8>(Rng.RandRange(0, 255)), (Bi % 2) ? 255 : 0);
			X.Stats->Triangles += Extrude(*X.Cells, KeyOfPoint(*X.Cells, Qb[0]), Qb, Tb, Nb, Prof, HtsSlots::Concrete, Col, &Hs, nullptr, true, true, Ls[a] + SpanR);
		}
		X.Stats->EndSpots.Add(FVector3d(Sm.P[i].X, Sm.P[i].Y, 0.5 * (Sm.HalfL[i] + Sm.HalfR[i]) + 4.0));
		return true;
	}
}

FString FHtsFurnitureStats::ToString() const
{
	return FString::Printf(TEXT("furniture: W-beam %.1f km, concrete %.1f km, parapet %.1f km, guard stones %.1f km, nothing %.1f km, breast walls %.1f km; %d road-closed barriers; %d roads, %d triangles, %.1f s; %d pieces inside a keep-out; route: %.2f km of road sides, %.2f km warranted on the valley side (%.0f %%), %.2f km with a barrier (%.0f %% of the sides); parapet blocks %d: %.2f-%.2f m long, gaps %.2f-%.2f m, %.2f-%.2f m high, styles %d"),
		KmWBeam, KmConcrete, KmParapet, KmGuard, KmNone, KmBreast, EndBarriers, Roads, Triangles, Seconds, InKeepOut,
		KmRouteSides, KmRouteWarranted, KmRouteSides > 0.0 ? 100.0 * KmRouteWarranted / KmRouteSides : 0.0, KmRouteBarrier, KmRouteSides > 0.0 ? 100.0 * KmRouteBarrier / KmRouteSides : 0.0, PrpPieces, PrpLenMinM, PrpLenMaxM, PrpGapMinM, PrpGapMaxM, PrpHMinM, PrpHMaxM, PrpStyles);
}

void FHtsFurniture::Build(const FHtsRoadNetwork& Net, const FHtsMeshedStrips& Strips, const FHtsHeightField& Ground, const FHtsFurnitureOptions& Opt, FHtsMeshCells& Out, FHtsFurnitureStats& Stats)
{
	const double T0 = FPlatformTime::Seconds();
	Stats = FHtsFurnitureStats();
	if (!Opt.bEnabled) return;
	FCtx X;
	X.Ground = &Ground; X.Opt = &Opt; X.Cells = &Out; X.Stats = &Stats;
	// junction surfaces: nothing stands within PadClearM of one
	const double GJ = 160.0;
	TMap<FIntPoint, TArray<int32>> JGrid;
	for (int32 j = 0; j < Net.Junctions.Num(); ++j) JGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(Net.Junctions[j].X / GJ), FMath::FloorToInt(Net.Junctions[j].Y / GJ))).Add(j);
	auto NearPad = [&](double Px, double Py) -> bool
	{
		const int32 Cx = FMath::FloorToInt(Px / GJ), Cy = FMath::FloorToInt(Py / GJ);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* L = JGrid.Find(FIntPoint(Cx + dx, Cy + dy));
			if (!L) continue;
			for (int32 j : *L) { const FHtsJunction& J = Net.Junctions[j]; if (FVector2d::Distance(FVector2d(J.X, J.Y), FVector2d(Px, Py)) <= J.R + Opt.PadClearM) return true; }
		}
		return false;
	};
	// the other roads: furniture beside one road must not stand on the surface of another that runs close by (two roads that meet at a shallow angle, a hairpin leg under the next one)
	struct FSeg { float X0, Y0, Z0, X1, Y1, Z1, Half, S0; int32 Road; };
	TArray<FSeg> Segs;
	const double GS = 16.0;
	TMap<FIntPoint, TArray<int32>> SegGrid;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		const double Half = 0.5 * R.Width + (R.ShoulderM >= 0.0 ? R.ShoulderM : FHtsRoadClasses::Get(R.Cls).Shoulder);      // the road's own shoulder when it has one (a 1:1 corridor), else the class's
		double Acc = 0.0;
		for (int32 k = 0; k + 1 < R.Pts.Num(); ++k)
		{
			const FVector3d &A = R.Pts[k], &B = R.Pts[k + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			FSeg Sg = { static_cast<float>(A.X), static_cast<float>(A.Y), static_cast<float>(A.Z), static_cast<float>(B.X), static_cast<float>(B.Y), static_cast<float>(B.Z), static_cast<float>(Half), static_cast<float>(Acc), r };
			const int32 Id = Segs.Add(Sg);
			for (int32 Gx = FMath::FloorToInt(FMath::Min(A.X, B.X) / GS); Gx <= FMath::FloorToInt(FMath::Max(A.X, B.X) / GS); ++Gx)
				for (int32 Gy = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / GS); Gy <= FMath::FloorToInt(FMath::Max(A.Y, B.Y) / GS); ++Gy) SegGrid.FindOrAdd(FIntPoint(Gx, Gy)).Add(Id);
			Acc += L;
		}
	}
	auto OnOtherRoad = [&](const FVector3d& Q, int32 Road, double S) -> bool
	{
		const int32 Cx = FMath::FloorToInt(Q.X / GS), Cy = FMath::FloorToInt(Q.Y / GS);
		for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
		{
			const TArray<int32>* L = SegGrid.Find(FIntPoint(Cx + dx, Cy + dy));
			if (!L) continue;
			for (int32 Id : *L)
			{
				const FSeg& Sg = Segs[Id];
				const bool bSame = Sg.Road == Road;
				if (bSame && FMath::Abs(Sg.S0 - S) < 4.0) continue;                           // the road itself, right where the sample stands
				const double Vx = Sg.X1 - Sg.X0, Vy = Sg.Y1 - Sg.Y0, L2 = Vx * Vx + Vy * Vy;
				const double T = L2 < 1e-9 ? 0.0 : FMath::Clamp(((Q.X - Sg.X0) * Vx + (Q.Y - Sg.Y0) * Vy) / L2, 0.0, 1.0);
				const double Px = Sg.X0 + T * Vx, Py = Sg.Y0 + T * Vy, Pz = Sg.Z0 + T * (Sg.Z1 - Sg.Z0);
				if (FMath::Square(Q.X - Px) + FMath::Square(Q.Y - Py) > FMath::Square(Sg.Half + (bSame ? 0.15 : 0.6))) continue;      // (a later stretch of the same road, round a tight bend, counts too)
				if (FMath::Abs(Q.Z - Pz) <= 1.0) return true;                                  // at the height of the other road (a road 2 m under or over it is another level)
			}
		}
		return false;
	};
	// the free highway ends: a road-closed barrier across them
	TSet<int64> FreeMain;
	{
		TArray<FHtsLostEnd> Ends;
		HtsNetworkOps::FindLostEnds(Net, nullptr, Ends, 1.5);
		for (const FHtsLostEnd& E : Ends) { if (E.Cls <= 2 && !E.bDeck) FreeMain.Add(static_cast<int64>(E.Uid) * 2 + E.Side); }
	}
	const int32 NR = FMath::Min(Net.Roads.Num(), Strips.Strips.Num());
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		if (R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) continue;
		FSamples Sm;
		if (!Resample(Strips.Strips[r], Opt.StepM, Sm)) continue;
		Sm.Shoulder = FMath::Max(R.ShoulderM, 0.0);
		++Stats.Roads;
		if (Opt.RouteWays.Num() && Opt.RouteWays.Contains(R.WayId)) Stats.KmRouteSides += 2.0 * (Sm.S.Last() - Sm.S[0]) / 1000.0;      // R2e: the route's road sides
		{
			// debugging aid: HTS_DEBUG_FURN=x,y,radius logs the samples of the roads near a spot (where the furniture line lies against the surface edge)
			static TArray<FString> Dbg;
			static bool bRead = false;
			if (!bRead) { FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_FURN")).ParseIntoArray(Dbg, TEXT(","), true); bRead = true; }
			if (Dbg.Num() == 3)
			{
				const FVector2d Spot(FCString::Atod(*Dbg[0]), FCString::Atod(*Dbg[1]));
				const double Rad = FCString::Atod(*Dbg[2]);
				for (int32 i = 0; i < Sm.Num(); ++i)
				{
					if (FVector2d::Distance(HtsXy(Sm.P[i]), Spot) > Rad) continue;
					{
						const FHtsStrip& Stp = Strips.Strips[r];
						int32 J = 0;
						for (int32 k = 0; k < Stp.Stations(); ++k) { if (FMath::Abs(Stp.S[k] - Sm.S[i]) < FMath::Abs(Stp.S[J] - Sm.S[i])) J = k; }
						UE_LOG(LogHtsWorldGen, Log, TEXT("FURNDBG   station %d s %.2f centre (%.2f, %.2f) col0 (%.2f, %.2f, %.2f) colLast (%.2f, %.2f, %.2f) col1 (%.2f, %.2f)"), J, Stp.S[J], Stp.P[J].X, Stp.P[J].Y,
							Stp.Vert(J, 0).X, Stp.Vert(J, 0).Y, Stp.Vert(J, 0).Z, Stp.Vert(J, Stp.Columns() - 1).X, Stp.Vert(J, Stp.Columns() - 1).Y, Stp.Vert(J, Stp.Columns() - 1).Z, Stp.Vert(J, 1).X, Stp.Vert(J, 1).Y);
					}
					UE_LOG(LogHtsWorldGen, Log, TEXT("FURNDBG road %d s %.1f centre (%.2f, %.2f, %.2f) tangent (%.3f, %.3f) halfL %.2f halfR %.2f zL %.2f zR %.2f | strip stations %d cols %d, road width %.1f cls %d"),
						R.Uid, Sm.S[i], Sm.P[i].X, Sm.P[i].Y, Sm.P[i].Z, Sm.T[i].X, Sm.T[i].Y, Sm.HalfL[i], Sm.HalfR[i], Sm.ZL[i], Sm.ZR[i], Strips.Strips[r].Stations(), Strips.Strips[r].Columns(), R.Width, R.Cls);
				}
			}
		}
		FRandomStream Rng(static_cast<int32>((static_cast<uint32>(R.Uid) * 2654435761u) ^ static_cast<uint32>(Opt.Seed)));
		const int32 N = Sm.Num();
		const double CutS = r < Strips.CutStart.Num() ? Strips.CutStart[r] : 0.0, CutE = r < Strips.CutEnd.Num() ? Strips.CutEnd[r] : 0.0;
		// where the ground lies beside the furniture line: valley depth and hill rise per side
		TArray<double> Drops[2], Rises[2];
		for (int32 sd = 0; sd < 2; ++sd)
		{
			const double Side = sd == 0 ? 1.0 : -1.0;
			Drops[sd].SetNum(N); Rises[sd].SetNum(N);
			for (int32 i = 0; i < N; ++i)
			{
				const double Lb = LatOf(Sm, i, Side, Opt.OutsideM);
				const double Zr = ZAt(Sm, i, Side, Opt.OutsideM);
				const double Zo = Ground.At(Sm.P[i].X + Sm.N[i].X * Side * (Lb + Opt.Out1M), Sm.P[i].Y + Sm.N[i].Y * Side * (Lb + Opt.Out1M));
				const double Zf = Ground.At(Sm.P[i].X + Sm.N[i].X * Side * (Lb + Opt.Out2M), Sm.P[i].Y + Sm.N[i].Y * Side * (Lb + Opt.Out2M));
				Drops[sd][i] = Zr - FMath::Min(Zo, Zf + Opt.FarProbeFudgeM);
				Rises[sd][i] = FMath::Max(Zo, Zf) - Zr;
			}
			MovingAverage(Drops[sd], 4);
			MovingAverage(Rises[sd], 4);
		}
		// inside a keep-out stretch of this way (a culvert headwall): a sample within the gap, plus half a sample step (its piece reaches that far) and 0.25 m (the audit measures a piece's chainage
		// by projecting it onto the strip's chord, up to that much off on a bend: the first template run with 2,398 gaps flagged 29 pieces at along 2.17-2.25 m of 2.5), so no piece ever stands
		// inside the gap the file asked for; the parapet ends up to a sample step + 0.25 m earlier than that
		// a gap with a known middle (At, the game frame) also clears the furniture of OTHER roads within its radius: a headwall at a junction (the third template run of 31 Oct found 14 parapet
		// posts of a side road inside such gaps)
		// a full-width gap (a culvert: headwalls on both sides) clears the keyed way by chainage across the road; a one-sided gap (env-gap's headwalls carry their side) cuts only by the disc
		// around its middle, through InKeepAt below, so the far side's run stays whole (the fifth template run of 31 Oct flagged 14 pieces of the far side)
		auto InKeep = [&](int32 i) { for (const FHtsFurnitureKeepOut& K : Opt.KeepOut) { const double Reach = K.HalfM + 0.5 * Opt.StepM + 0.25; if (K.bFullWidth && K.Way == R.WayId && FMath::Abs(R.WayOff + Sm.S[i] - K.S) <= Reach) return true; if (K.bFullWidth && K.bHasAt && FVector2d::Distance(FVector2d(Sm.P[i].X, Sm.P[i].Y), K.At) <= Reach) return true; } return false; };
		// the spatial gap where a piece will STAND: a neighbouring road's furniture facing the gap (the two legs of a hairpin) stands 4-5 m from its own centre line, so the sample test above misses it
		// (the fourth template run of 31 Oct: 239 such pieces inside gaps); tested per side on the furniture line point
		auto InKeepAt = [&](const FVector3d& Pt) { for (const FHtsFurnitureKeepOut& K : Opt.KeepOut) if (K.bHasAt && FVector2d::Distance(FVector2d(Pt.X, Pt.Y), K.At) <= K.HalfM + 0.5 * Opt.StepM + 0.25) return true; return false; };
		TArray<uint8> Clear;
		Clear.Init(1, N);
		for (int32 i = 0; i < N; ++i)
		{
			if (Sm.S[i] < 5.0 || Sm.S[i] > Sm.S.Last() - 5.0 || Sm.S[i] < CutS + Opt.PadClearM || Sm.S[i] > Sm.S.Last() - CutE - Opt.PadClearM || NearPad(Sm.P[i].X, Sm.P[i].Y) || InKeep(i)) Clear[i] = 0;
		}
		// the road-closed barrier across a free end stands EndBackM before the end (BuildEnd): inside a keep-out there (env-gap's spacing rule put 14 of 2,358 headwalls at road ends, 31 Oct 2026) it is left out
		auto EndInKeep = [&](bool bLast, double BackM) { const int32 Ke = FMath::Max(1, FMath::RoundToInt(BackM / Opt.StepM)); const int32 Ie = bLast ? N - 1 - Ke : Ke; return Ie >= 0 && Ie < N && InKeep(Ie); };
		for (int32 End = 0; End < 2; ++End)
		{
			if (Opt.bEndBarriers && FreeMain.Contains(static_cast<int64>(R.Uid) * 2 + End) && Sm.S.Last() >= 10.0 && !EndInKeep(End == 1, Opt.EndBackM))
			{
				if (BuildEnd(X, Sm, End == 1, Rng, Opt.EndBackM)) ++Stats.EndBarriers;
			}
		}
		if (R.Access & HtsRoadAccess::Closed)
		{
			// a road closed to vehicles (a made link too steep to climb): a road-closed barrier across each end, just outside the junction surface (the strip starts at its rim); one in the middle when the road is too
			// short for two
			const double L = Sm.S.Last();
			if (2.0 * Opt.EndBackM + Opt.EndBlockM < L) { Stats.EndBarriers += (!EndInKeep(false, Opt.EndBackM) && BuildEnd(X, Sm, false, Rng, Opt.EndBackM)) ? 1 : 0; Stats.EndBarriers += (!EndInKeep(true, Opt.EndBackM) && BuildEnd(X, Sm, true, Rng, Opt.EndBackM)) ? 1 : 0; }
			else Stats.EndBarriers += BuildEnd(X, Sm, false, Rng, 0.5 * L) ? 1 : 0;
		}
		// signed curvature of the road (positive: turns to the left): on the inside of a bend tighter than the furniture line is far from the centre the offset line folds over itself and lands in the road
		TArray<double> Kappa;
		Kappa.Init(0.0, N);
		for (int32 i = 1; i + 1 < N; ++i)
		{
			const double Cr = Sm.T[i - 1].X * Sm.T[i + 1].Y - Sm.T[i - 1].Y * Sm.T[i + 1].X, Dt = Dot2(Sm.T[i - 1], Sm.T[i + 1]);
			Kappa[i] = FMath::Atan2(Cr, Dt) / FMath::Max(Sm.S[i + 1] - Sm.S[i - 1], 1e-6);
		}
		TArray<double> Ksm = Kappa;                                                                               // the signed curvature smoothed over 17 m: the curve warrants read side and radius from it (the raw value wobbles between the chord vertices)
		MovingAverage(Ksm, 8);
		for (int32 sd = 0; sd < 2; ++sd)
		{
			const double Side = sd == 0 ? 1.0 : -1.0;
			TArray<double> Mask, Hill;
			TArray<uint8> Blocked;
			Mask.SetNum(N); Hill.SetNum(N); Blocked.Init(0, N);
			for (int32 i = 0; i < N; ++i)
			{
				const bool bFolds = Side * Kappa[i] > 1e-4 && 1.0 / FMath::Abs(Kappa[i]) < LatOf(Sm, i, Side, Opt.OutsideM) + 1.5;
				const bool bOk = Clear[i] && !bFolds && !InKeepAt(PointAt(Sm, i, Side, Opt.OutsideM)) && !OnOtherRoad(PointAt(Sm, i, Side, Opt.OutsideM), r, Sm.S[i]);
				Mask[i] = bOk ? Drops[sd][i] : 0.0; Hill[i] = bOk ? Rises[sd][i] : 0.0;
				Blocked[i] = bOk ? 0 : 1;
			}
			// the codes' curve warrants (the 1:1 corridor; off for the 19:1 maps): the outside of a curve of CurveMainRadiusM or tighter on a class 0-1 road, or of CurveSharpRadiusM or tighter on any road,
			// is a barrier run continued CurveMainExtendM / CurveSharpExtendM beyond the curve; never against a cut face (the hill side of a bend around a gully)
			if (Opt.CurveMainRadiusM > 0.0 || Opt.CurveSharpRadiusM > 0.0)
			{
				TArray<uint8> Want; Want.Init(0, N);
				for (int32 i = 0; i < N; ++i)
				{
					if (Side * Ksm[i] >= 0.0 || FMath::Abs(Ksm[i]) < 1e-9) continue;        // the inside of the bend, or straight
					const double Rk = 1.0 / FMath::Abs(Ksm[i]);
					double Ext = 0.0;
					if (Opt.CurveSharpRadiusM > 0.0 && Rk <= Opt.CurveSharpRadiusM) Ext = Opt.CurveSharpExtendM;
					else if (Opt.CurveMainRadiusM > 0.0 && R.Cls <= 1 && Rk <= Opt.CurveMainRadiusM) Ext = Opt.CurveMainExtendM;
					else continue;
					for (int32 k = i; k >= 0 && Sm.S[i] - Sm.S[k] <= Ext; --k) Want[k] = 1;
					for (int32 k = i; k < N && Sm.S[k] - Sm.S[i] <= Ext; ++k) Want[k] = 1;
				}
				for (int32 i = 0; i < N; ++i) if (Want[i] && !Blocked[i] && Rises[sd][i] < 1.0) Mask[i] = FMath::Max(Mask[i], Opt.ValleyDropM);
			}
			// a run bridges gaps of up to 14 m: the pieces are built only on the samples that are free (not on a pad, not inside a bend, not on another road)
			auto BuildFree = [&](int32 R0, int32 R1, TFunctionRef<void(int32, int32)> Fn)
			{
				int32 a = R0;
				while (a <= R1)
				{
					if (Blocked[a]) { ++a; continue; }
					int32 b = a;
					while (b + 1 <= R1 && !Blocked[b + 1]) ++b;
					if (Sm.S[b] - Sm.S[a] >= 4.0) Fn(a, b);
					a = b + 1;
				}
			};
			TArray<TPair<int32, int32>> Rs;
			Runs(Mask, Opt.ValleyDropM, Opt.ValleyDropM * 0.65, Sm.S, Opt.MinRunM, 14.0, Rs);
			if (Opt.MinBarrierM > 0.0 && Rs.Num() > 0)
			{
				// IRC:119-2015 cl. 4.9: a run shorter than the minimum barrier length grows at both ends to it; runs that then touch are one run
				for (TPair<int32, int32>& Run : Rs)
					while (Sm.S[Run.Value] - Sm.S[Run.Key] < Opt.MinBarrierM && (Run.Key > 0 || Run.Value + 1 < N))
					{
						if (Run.Key > 0) --Run.Key;
						if (Run.Value + 1 < N && Sm.S[Run.Value] - Sm.S[Run.Key] < Opt.MinBarrierM) ++Run.Value;
					}
				TArray<TPair<int32, int32>> Joined;
				for (const TPair<int32, int32>& Run : Rs) { if (Joined.Num() > 0 && Run.Key <= Joined.Last().Value + 1) Joined.Last().Value = FMath::Max(Joined.Last().Value, Run.Value); else Joined.Add(Run); }
				Rs = Joined;
			}
			for (const TPair<int32, int32>& Run : Rs)
			{
				double MaxDrop = 0.0;
				for (int32 k = Run.Key; k <= Run.Value; ++k) MaxDrop = FMath::Max(MaxDrop, Drops[sd][k]);
				EKind Kind; int32 Style;
				PickStyle(Rng, R.Cls, MaxDrop, Kind, Style, Opt.bNoGapsOnMain && R.Cls <= 1);
				const double Len = Sm.S[Run.Value] - Sm.S[Run.Key];
				if (Opt.RouteWays.Num() && Opt.RouteWays.Contains(R.WayId)) { Stats.KmRouteWarranted += Len / 1000.0; if (Kind != EKind::None) Stats.KmRouteBarrier += Len / 1000.0; }      // R2e: the route's sides
				switch (Kind)
				{
				case EKind::WBeam: Stats.KmWBeam += Len / 1000.0; break;
				case EKind::Concrete: Stats.KmConcrete += Len / 1000.0; break;
				case EKind::Parapet: Stats.KmParapet += Len / 1000.0; break;
				case EKind::Guard: Stats.KmGuard += Len / 1000.0; break;
				default: Stats.KmNone += Len / 1000.0; break;
				}
				if (Kind == EKind::None) continue;
				BuildFree(Run.Key, Run.Value, [&](int32 A, int32 B) { BuildValley(X, Sm, A, B, Side, Kind, Style, Rng); });
			}
			Runs(Hill, Opt.HillRiseM, Opt.HillRiseM * 0.7, Sm.S, 20.0, 10.0, Rs);
			for (const TPair<int32, int32>& Run : Rs)
			{
				if (Rng.FRand() < (R.Cls <= 1 ? 0.35 : R.Cls <= 3 ? 0.7 : 0.9)) continue;         // breast walls only on some of the high cuts
				Stats.KmBreast += (Sm.S[Run.Value] - Sm.S[Run.Key]) / 1000.0;
				BuildFree(Run.Key, Run.Value, [&](int32 A, int32 B) { BuildBreast(X, Sm, A, B, Side, Hill, Rng); });
			}
		}
	}
	// the keep-outs' audit: at each keep-out, the strip's nearest station gives a road frame; a valley or hill piece whose centroid lies within the half gap along the road and beside the
	// carriageway (from half a metre inside the edge out to the shoulder + the furniture line + 1.5 m) stands in the headwall: counted, 0 is the check (a piece of another road crossing there too)
	for (const FHtsFurnitureKeepOut& K : Opt.KeepOut)
	{
		for (int32 r = 0; r < Net.Roads.Num() && r < Strips.Strips.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			const FHtsStrip& St = Strips.Strips[r];
			if (St.Stations() < 2 || St.Columns() < 2) continue;
			if (R.WayId != K.Way || (!K.bFullWidth && K.bHasAt))
			{
				// another road, or a one-sided gap on its own road: counted by the disc around the gap's middle (when known), the pieces of the slots above, a quarter metre inside the radius
				if (!K.bHasAt) continue;
				bool bNear = false; for (int32 s = 0; s < St.Stations() && !bNear; ++s) bNear = FVector2d::Distance(FVector2d(St.P[s].X, St.P[s].Y), K.At) <= K.HalfM + 15.0;
				if (!bNear) continue;
				for (const auto& Cell : Out.All()) for (const auto& Sl : Cell.Value.TrisBySlot)
				{
					if (Sl.Key != HtsSlots::Parapet && Sl.Key != HtsSlots::Steel && Sl.Key != HtsSlots::Concrete && Sl.Key != HtsSlots::Rock) continue;
					for (int32 t = 0; t + 2 < Sl.Value.Num(); t += 3)
					{
						const FVector3d Cg = (Cell.Value.P[Sl.Value[t]] + Cell.Value.P[Sl.Value[t + 1]] + Cell.Value.P[Sl.Value[t + 2]]) / 3.0;
						if (FVector2d::Distance(FVector2d(Cg.X, Cg.Y), K.At) <= K.HalfM - 0.25 && ++Stats.InKeepOut <= 6)
							UE_LOG(LogHtsWorldGen, Log, TEXT("keep-out audit: way %lld s %.1f (half gap %.1f): a piece of slot %d of another road (way %lld, piece uid %d) %.2f m from the gap's middle"), K.Way, K.S, K.HalfM, static_cast<int32>(Sl.Key), R.WayId, R.Uid, FVector2d::Distance(FVector2d(Cg.X, Cg.Y), K.At));
					}
				}
				continue;
			}
			if (K.S < R.WayOff - 1.0 || K.S > R.WayOff + St.S.Last() + 1.0) continue;
			int32 k = 0;
			for (int32 s = 1; s < St.Stations(); ++s) if (FMath::Abs(R.WayOff + St.S[s] - K.S) < FMath::Abs(R.WayOff + St.S[k] - K.S)) k = s;
			// the stations within reach of the gap: a piece's offsets are measured from its NEAREST station (the chainage plus the residual along that station's tangent), not by a chord from
			// the middle station (which under-measures the arc in a hairpin and counted pieces that lie beyond the gap)
			int32 J0 = k, J1 = k;
			while (J0 > 0 && R.WayOff + St.S[J0] > K.S - K.HalfM - 15.0) --J0;
			while (J1 + 1 < St.Stations() && R.WayOff + St.S[J1] < K.S + K.HalfM + 15.0) ++J1;
			const double Hw = 0.5 * R.Width, LatMax = Hw + FMath::Max(R.ShoulderM, 0.0) + Opt.OutsideM + 1.5;
			for (const auto& Cell : Out.All()) for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				if (Sl.Key != HtsSlots::Parapet && Sl.Key != HtsSlots::Steel && Sl.Key != HtsSlots::Concrete && Sl.Key != HtsSlots::Rock) continue;
				for (int32 t = 0; t + 2 < Sl.Value.Num(); t += 3)
				{
					const FVector3d Cg = (Cell.Value.P[Sl.Value[t]] + Cell.Value.P[Sl.Value[t + 1]] + Cell.Value.P[Sl.Value[t + 2]]) / 3.0;
					int32 Jn = k; double Dn = 1e300;
					for (int32 j = J0; j <= J1; ++j) { const double Dd = FVector2d(Cg.X - St.P[j].X, Cg.Y - St.P[j].Y).SquaredLength(); if (Dd < Dn) { Dn = Dd; Jn = j; } }
					if (Dn > FMath::Square(LatMax + 1.0)) continue;
					const FVector3d& Pa = St.P[FMath::Max(Jn - 1, 0)]; const FVector3d& Pb = St.P[FMath::Min(Jn + 1, St.Stations() - 1)];
					FVector2d Tn(Pb.X - Pa.X, Pb.Y - Pa.Y); if (Tn.Size() < 1e-9) continue; Tn /= Tn.Size();
					const FVector2d D(Cg.X - St.P[Jn].X, Cg.Y - St.P[Jn].Y);
					const double Along = R.WayOff + St.S[Jn] + FVector2d::DotProduct(D, Tn) - K.S, Lat = FMath::Abs(FVector2d::DotProduct(D, FVector2d(-Tn.Y, Tn.X)));
					if (FMath::Abs(Along) <= K.HalfM - 0.25 && Lat >= Hw - 0.5 && Lat <= LatMax && ++Stats.InKeepOut <= 6)     /* a quarter metre inside the gap: a piece touching its edge is outside the headwall (the gap carries a 1.5 m margin), and the arc projection in a hairpin is that uncertain */ UE_LOG(LogHtsWorldGen, Log, TEXT("keep-out audit: way %lld s %.1f (half gap %.1f): a piece of slot %d at along %+.2f m, lateral %.2f m (road piece uid %d, station %d of %d at s %.1f, width %.1f, shoulder %.2f)"), K.Way, K.S, K.HalfM, Sl.Key, Along, Lat, R.Uid, Jn, St.Stations(), R.WayOff + St.S[Jn], R.Width, R.ShoulderM);
				}
			}
		}
	}
	Stats.Seconds = FPlatformTime::Seconds() - T0;
}

/** Counts the furniture triangles on a road surface; with `Flagged` also lists them (cell -> slot -> triangle numbers). */
static int32 ScanOnRoad(const FHtsMeshCells& Furniture, const FHtsMeshCells& Roads, const TArray<FVector3d>& EndSpots, TArray<FVector3d>& OutAt, int32 MaxReport, TMap<FIntPoint, TMap<int32, TArray<int32>>>* Flagged, const FHtsOnRoadRule& Rule)
{
	OutAt.Reset();
	auto IsSurface = [](int32 Slot) { return Slot <= HtsSlots::TRK || Slot == HtsSlots::Junction || (Slot >= HtsSlots::JunctionNH && Slot <= HtsSlots::JunctionTRK); };
	TArray<FIntPoint> Keys;
	Furniture.All().GetKeys(Keys);
	TArray<int32> Counts;
	Counts.Init(0, Keys.Num());
	TArray<TArray<FVector3d>> Found;
	Found.SetNum(Keys.Num());
	TArray<TArray<TPair<int32, int32>>> FlagList;
	FlagList.SetNum(Keys.Num());
	ParallelFor(Keys.Num(), [&](int32 ki)
	{
		const FHtsMeshCells::FCell& F = Furniture.All().FindChecked(Keys[ki]);
		// the road triangles around this cell (the furniture of a cell may reach into the next ones), in a local grid of 8 m
		struct FTri { FVector3d A, B, C; };
		TArray<FTri> Tris;
		double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
		for (const FVector3d& P : F.P) { X0 = FMath::Min(X0, P.X); Y0 = FMath::Min(Y0, P.Y); X1 = FMath::Max(X1, P.X); Y1 = FMath::Max(Y1, P.Y); }
		if (F.P.Num() == 0) return;
		const FIntPoint K0 = Roads.KeyOf(X0 - 8.0, Y0 - 8.0), K1 = Roads.KeyOf(X1 + 8.0, Y1 + 8.0);
		for (int32 Cx = K0.X; Cx <= K1.X; ++Cx) for (int32 Cy = K0.Y; Cy <= K1.Y; ++Cy)
		{
			const FHtsMeshCells::FCell* RC = Roads.All().Find(FIntPoint(Cx, Cy));
			if (!RC) continue;
			for (const TPair<int32, TArray<int32>>& S : RC->TrisBySlot)
			{
				if (!IsSurface(S.Key)) continue;
				for (int32 i = 0; i + 2 < S.Value.Num(); i += 3) Tris.Add({ RC->P[S.Value[i]], RC->P[S.Value[i + 1]], RC->P[S.Value[i + 2]] });
			}
		}
		if (Tris.Num() == 0) return;
		const double G = 8.0;
		TMap<FIntPoint, TArray<int32>> Grid;
		for (int32 t = 0; t < Tris.Num(); ++t)
		{
			const FTri& T = Tris[t];
			const int32 Gx0 = FMath::FloorToInt(FMath::Min3(T.A.X, T.B.X, T.C.X) / G), Gx1 = FMath::FloorToInt(FMath::Max3(T.A.X, T.B.X, T.C.X) / G);
			const int32 Gy0 = FMath::FloorToInt(FMath::Min3(T.A.Y, T.B.Y, T.C.Y) / G), Gy1 = FMath::FloorToInt(FMath::Max3(T.A.Y, T.B.Y, T.C.Y) / G);
			for (int32 Gx = Gx0; Gx <= Gx1; ++Gx) for (int32 Gy = Gy0; Gy <= Gy1; ++Gy) Grid.FindOrAdd(FIntPoint(Gx, Gy)).Add(t);
		}
		auto OnRoad = [&](const FVector3d& Q) -> bool
		{
			for (const FVector3d& E : EndSpots) { if (FVector2d::DistSquared(FVector2d(E.X, E.Y), FVector2d(Q.X, Q.Y)) <= E.Z * E.Z) return false; }
			const TArray<int32>* L = Grid.Find(FIntPoint(FMath::FloorToInt(Q.X / G), FMath::FloorToInt(Q.Y / G)));
			if (!L) return false;
			for (int32 t : *L)
			{
				const FTri& T = Tris[t];
				const FVector2d V0 = HtsXy(T.B) - HtsXy(T.A), V1 = HtsXy(T.C) - HtsXy(T.A), V2 = FVector2d(Q.X, Q.Y) - HtsXy(T.A);
				const double Den = V0.X * V1.Y - V0.Y * V1.X;
				if (FMath::Abs(Den) < 1e-9) continue;
				const double L1 = (V2.X * V1.Y - V2.Y * V1.X) / Den, L2 = (V0.X * V2.Y - V0.Y * V2.X) / Den, L0 = 1.0 - L1 - L2;
				if (L0 < 0.0 || L1 < 0.0 || L2 < 0.0) continue;
				// inside by 15 cm or more (distance to the nearest edge of the triangle): a piece that touches the edge, or the strip's own chord on a bend, is beside the road
				const double AbsDen = FMath::Abs(Den);
				const double H0 = AbsDen / FMath::Max(FVector2d::Distance(HtsXy(T.B), HtsXy(T.C)), 1e-6), H1 = AbsDen / FMath::Max(FVector2d::Distance(HtsXy(T.A), HtsXy(T.C)), 1e-6), H2 = AbsDen / FMath::Max(FVector2d::Distance(HtsXy(T.A), HtsXy(T.B)), 1e-6);
				if (FMath::Min3(L0 * H0, L1 * H1, L2 * H2) < Rule.MinDepthM) continue;
				const double Z = L0 * T.A.Z + L1 * T.B.Z + L2 * T.C.Z;
				if (Q.Z >= Z - Rule.ZBelowM && Q.Z <= Z + 0.4) return true;                  // on the surface (a footing is sunk 0.25 m); a road 1 m above or below it is another level
			}
			return false;
		};
		for (const TPair<int32, TArray<int32>>& S : F.TrisBySlot)
		{
			if (Rule.OnlySlot >= 0 && S.Key != Rule.OnlySlot) continue;
			for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
			{
				const FVector3d &A = F.P[S.Value[i]], &B = F.P[S.Value[i + 1]], &C = F.P[S.Value[i + 2]];
				if (Rule.OnlySlot >= 0 && FMath::Max3(A.Z, B.Z, C.Z) - FMath::Min3(A.Z, B.Z, C.Z) > Rule.MaxHeightM) continue;       // (structures: only the low pieces, walls and parapets, not piers or tunnel tubes)
				const FVector3d Pts[4] = { A, B, C, (A + B + C) / 3.0 };
				for (const FVector3d& Q : Pts)
				{
					if (OnRoad(Q)) { ++Counts[ki]; if (Found[ki].Num() < 8) Found[ki].Add(Q); if (Flagged) FlagList[ki].Add(TPair<int32, int32>(S.Key, i / 3)); break; }
				}
			}
		}
	});
	int32 Total = 0;
	for (int32 k = 0; k < Keys.Num(); ++k)
	{
		Total += Counts[k];
		if (Flagged) for (const TPair<int32, int32>& F : FlagList[k]) Flagged->FindOrAdd(Keys[k]).FindOrAdd(F.Key).Add(F.Value);
		for (const FVector3d& Q : Found[k])
		{
			if (OutAt.Num() >= MaxReport) break;
			bool bNear = false;
			for (const FVector3d& O : OutAt) { if (FVector2d::DistSquared(FVector2d(O.X, O.Y), FVector2d(Q.X, Q.Y)) < 9.0) { bNear = true; break; } }
			if (!bNear) OutAt.Add(Q);
		}
	}
	return Total;
}

int32 FHtsFurniture::AddWall(FHtsMeshCells& Cells, const TArray<FVector3d>& Footing, const TArray<FVector2d>& Normals, const TArray<double>& Heights, double Thick, uint32 Seed)
{
	const int32 M = Footing.Num();
	if (M < 2 || Normals.Num() != M || Heights.Num() != M) return 0;
	FRandomStream Rng(static_cast<int32>(Seed & 0x7fffffff));
	TArray<FVector2d> T2;
	T2.SetNum(M);
	for (int32 i = 0; i < M; ++i)
	{
		const int32 A = FMath::Max(0, i - 1), B = FMath::Min(M - 1, i + 1);
		FVector2d D(Footing[B].X - Footing[A].X, Footing[B].Y - Footing[A].Y);
		if (D.SizeSquared() < 1e-12) D = FVector2d(1.0, 0.0);
		D.Normalize();
		T2[i] = D;
	}
	TArray<double> S2;
	S2.SetNum(M);
	S2[0] = 0.0;
	for (int32 i = 1; i < M; ++i) S2[i] = S2[i - 1] + FVector2d::Distance(HtsXy(Footing[i]), HtsXy(Footing[i - 1]));
	const FProf Prof = { { -0.12, -0.3 }, { 0.0, 1.0 }, { Thick - 0.05, 1.0 }, { Thick + 0.15, -0.3 } };
	const FColor Col(32, static_cast<uint8>(Rng.RandRange(60, 189)), static_cast<uint8>(Rng.RandRange(0, 255)), 0);
	return Extrude(Cells, Cells.KeyOf(Footing[0].X, Footing[0].Y), Footing, T2, Normals, Prof, HtsSlots::Rock, Col, &Heights, nullptr, true, true, S2[0], true);
}

int32 FHtsFurniture::AuditOnRoad(const FHtsMeshCells& Furniture, const FHtsMeshCells& Roads, const TArray<FVector3d>& EndSpots, TArray<FVector3d>& OutAt, int32 MaxReport, const FHtsOnRoadRule& Rule)
{
	return ScanOnRoad(Furniture, Roads, EndSpots, OutAt, MaxReport, nullptr, Rule);
}

int32 FHtsFurniture::RemoveOnRoad(FHtsMeshCells& Furniture, const FHtsMeshCells& Roads, const TArray<FVector3d>& EndSpots, double PieceM, const FHtsOnRoadRule& Rule)
{
	TArray<FVector3d> At;
	TMap<FIntPoint, TMap<int32, TArray<int32>>> Flagged;
	if (ScanOnRoad(Furniture, Roads, EndSpots, At, 0, &Flagged, Rule) == 0) return 0;
	int32 Removed = 0;
	for (TPair<FIntPoint, TMap<int32, TArray<int32>>>& CP : Flagged)
	{
		FHtsMeshCells::FCell& F = Furniture.AllMutable().FindChecked(CP.Key);
		for (TPair<int32, TArray<int32>>& SP : CP.Value)
		{
			TArray<int32>& Idx = F.TrisBySlot.FindChecked(SP.Key);
			const int32 NT = Idx.Num() / 3;
			// pieces: triangles that share a vertex belong together
			TArray<int32> Parent;
			Parent.SetNum(F.P.Num());
			for (int32 v = 0; v < Parent.Num(); ++v) Parent[v] = v;
			auto Find = [&Parent](int32 X) { while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; } return X; };
			for (int32 t = 0; t < NT; ++t)
			{
				Parent[Find(Idx[3 * t + 1])] = Find(Idx[3 * t]);
				Parent[Find(Idx[3 * t + 2])] = Find(Idx[3 * t]);
			}
			TSet<int32> Hit(SP.Value);
			TSet<int32> PieceHit;
			for (int32 t : SP.Value) PieceHit.Add(Find(Idx[3 * t]));
			TMap<int32, FBox2d> Box;
			for (int32 t = 0; t < NT; ++t)
			{
				const int32 R = Find(Idx[3 * t]);
				if (!PieceHit.Contains(R)) continue;
				FBox2d& B = Box.FindOrAdd(R);
				for (int32 k = 0; k < 3; ++k) B += HtsXy(F.P[Idx[3 * t + k]]);
			}
			TArray<int32> Kept;
			Kept.Reserve(Idx.Num());
			for (int32 t = 0; t < NT; ++t)
			{
				const int32 R = Find(Idx[3 * t]);
				bool bDrop = Hit.Contains(t);
				if (!bDrop && Rule.OnlySlot < 0 && PieceHit.Contains(R)) { const FBox2d* B = Box.Find(R); bDrop = B && B->GetSize().Size() <= PieceM; }
				if (bDrop) { ++Removed; continue; }
				Kept.Add(Idx[3 * t]); Kept.Add(Idx[3 * t + 1]); Kept.Add(Idx[3 * t + 2]);
			}
			Idx = MoveTemp(Kept);
		}
	}
	return Removed;
}

// ======================================================================================================================================================================================
// The drivability audit (HtsDrivability.h)
// ======================================================================================================================================================================================
namespace
{
	/** One triangle that a vehicle must not meet inside a lane: a wall, barrier, rail or rock of the furniture, a parapet, pier or end wall of the structures. */
	struct FObsTri
	{
		FVector3d A, B, C;
		FIntPoint Cell;
		int32 Slot = 0;
		int32 Num = 0;
		bool bFurniture = false;
		float MinZ = 0.f, Height = 0.f;
	};

	struct FSurfTile
	{
		uint64 Mask = 0;
		float ZLo[64];
		float ZHi[64];
	};

	inline uint64 TileKey(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); }

	bool IsRoadSurfaceSlot(int32 Slot) { return Slot <= HtsSlots::TRK || Slot == HtsSlots::Junction || (Slot >= HtsSlots::JunctionNH && Slot <= HtsSlots::JunctionTRK); }

	/** The mesh height of the road surfaces on a 1 m raster (two layers per pixel: lowest and highest), to say whether there is road under a lane and how high. */
	struct FSurfaceRaster
	{
		TMap<uint64, FSurfTile> Tiles;

		void Put(TMap<uint64, FSurfTile>& Into, int32 Px, int32 Py, float Z) const
		{
			FSurfTile& T = Into.FindOrAdd(TileKey(FMath::FloorToInt(Px / 8.0), FMath::FloorToInt(Py / 8.0)));
			if (T.Mask == 0) { for (int32 i = 0; i < 64; ++i) { T.ZLo[i] = 1e9f; T.ZHi[i] = -1e9f; } }
			const int32 Lx = Px - 8 * FMath::FloorToInt(Px / 8.0), Ly = Py - 8 * FMath::FloorToInt(Py / 8.0);
			const int32 B = Ly * 8 + Lx;
			T.Mask |= (1ull << B);
			T.ZLo[B] = FMath::Min(T.ZLo[B], Z);
			T.ZHi[B] = FMath::Max(T.ZHi[B], Z);
		}

		void Rasterize(TMap<uint64, FSurfTile>& Into, const FVector3d& A, const FVector3d& B, const FVector3d& C) const
		{
			const int32 X0 = FMath::FloorToInt(FMath::Min3(A.X, B.X, C.X)), X1 = FMath::FloorToInt(FMath::Max3(A.X, B.X, C.X));
			const int32 Y0 = FMath::FloorToInt(FMath::Min3(A.Y, B.Y, C.Y)), Y1 = FMath::FloorToInt(FMath::Max3(A.Y, B.Y, C.Y));
			const double Den = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
			if (FMath::Abs(Den) < 1e-9) return;
			for (int32 Py = Y0; Py <= Y1; ++Py) for (int32 Px = X0; Px <= X1; ++Px)
			{
				const double Cx = Px + 0.5, Cy = Py + 0.5;
				const double L1 = ((Cx - A.X) * (C.Y - A.Y) - (Cy - A.Y) * (C.X - A.X)) / Den, L2 = ((B.X - A.X) * (Cy - A.Y) - (B.Y - A.Y) * (Cx - A.X)) / Den, L0 = 1.0 - L1 - L2;
				if (L0 < -0.3 || L1 < -0.3 || L2 < -0.3) continue;                    // a pixel whose centre is within 0.3 of the triangle's size counts: thin strips and seams must not leave holes
				Put(Into, Px, Py, static_cast<float>(L0 * A.Z + L1 * B.Z + L2 * C.Z));
			}
		}

		/** The surface height at (x, y) nearest to ZHint (within 1.5 m), looking at the pixel and its four neighbours; false when there is none. */
		bool Height(double X, double Y, double ZHint, double& OutZ) const
		{
			const int32 Px = FMath::FloorToInt(X), Py = FMath::FloorToInt(Y);
			double Best = 1e9;
			bool bFound = false;
			static const int32 Off[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
			for (int32 k = 0; k < 5; ++k)
			{
				const int32 Qx = Px + Off[k][0], Qy = Py + Off[k][1];
				const FSurfTile* T = Tiles.Find(TileKey(FMath::FloorToInt(Qx / 8.0), FMath::FloorToInt(Qy / 8.0)));
				if (!T) continue;
				const int32 B = (Qy - 8 * FMath::FloorToInt(Qy / 8.0)) * 8 + (Qx - 8 * FMath::FloorToInt(Qx / 8.0));
				if (!(T->Mask & (1ull << B))) continue;
				for (const float Z : { T->ZLo[B], T->ZHi[B] })
				{
					const double D = FMath::Abs(Z - ZHint);
					if (D < Best) { Best = D; OutZ = Z; bFound = true; }
				}
			}
			return bFound && Best <= 1.5;
		}
	};

	struct FObsGrid
	{
		TArray<FObsTri> Tris;
		TMap<uint64, TArray<int32>> Grid;
		static constexpr double G = 4.0;

		void Build()
		{
			Grid.Empty();
			for (int32 t = 0; t < Tris.Num(); ++t)
			{
				const FObsTri& T = Tris[t];
				const int32 X0 = FMath::FloorToInt(FMath::Min3(T.A.X, T.B.X, T.C.X) / G), X1 = FMath::FloorToInt(FMath::Max3(T.A.X, T.B.X, T.C.X) / G);
				const int32 Y0 = FMath::FloorToInt(FMath::Min3(T.A.Y, T.B.Y, T.C.Y) / G), Y1 = FMath::FloorToInt(FMath::Max3(T.A.Y, T.B.Y, T.C.Y) / G);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.FindOrAdd(TileKey(X, Y)).Add(t);
			}
		}
	};

	/** The obstacle triangles found inside the truck box at one sample (indices into FObsGrid::Tris). */
	void BoxHits(const FObsGrid& O, const FVector2d& P, const FVector2d& Fwd, double Z, const FHtsDriveOptions& Opt, TArray<int32>& Out)
	{
		const FVector2d Right(-Fwd.Y, Fwd.X);
		const double Reach = 0.5 * Opt.BoxLenM + Opt.HalfWidthM + 0.3;
		const int32 X0 = FMath::FloorToInt((P.X - Reach) / FObsGrid::G), X1 = FMath::FloorToInt((P.X + Reach) / FObsGrid::G);
		const int32 Y0 = FMath::FloorToInt((P.Y - Reach) / FObsGrid::G), Y1 = FMath::FloorToInt((P.Y + Reach) / FObsGrid::G);
		for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			const TArray<int32>* L = O.Grid.Find(TileKey(X, Y));
			if (!L) continue;
			for (const int32 Ti : *L)
			{
				const FObsTri& T = O.Tris[Ti];
				if (T.MinZ + T.Height < Z + Opt.ClearLowM || T.MinZ > Z + Opt.ClearHighM) continue;
				const double Edge = FMath::Max3(FVector3d::Distance(T.A, T.B), FVector3d::Distance(T.B, T.C), FVector3d::Distance(T.C, T.A));
				const int32 N = FMath::Clamp(FMath::CeilToInt(Edge / 0.5), 1, 14);
				bool bHit = false;
				for (int32 i = 0; i <= N && !bHit; ++i) for (int32 j = 0; i + j <= N && !bHit; ++j)
				{
					const double Wb = static_cast<double>(i) / N, Wc = static_cast<double>(j) / N, Wa = 1.0 - Wb - Wc;
					const FVector3d Q = T.A * Wa + T.B * Wb + T.C * Wc;
					const FVector2d D(Q.X - P.X, Q.Y - P.Y);
					const double U = D.X * Fwd.X + D.Y * Fwd.Y, V = D.X * Right.X + D.Y * Right.Y, W = Q.Z - Z;
					if (FMath::Abs(U) <= 0.5 * Opt.BoxLenM && FMath::Abs(V) <= Opt.HalfWidthM && W >= Opt.ClearLowM && W <= Opt.ClearHighM) bHit = true;
				}
				if (bHit) Out.AddUnique(Ti);
			}
		}
	}

	struct FLaneSample
	{
		FVector2d P, Fwd;
		double Z = 0.0;
		int32 Road = -1, Connector = -1;
	};

	void ApplyGone(FHtsMeshCells& Cells, TMap<FIntPoint, TMap<int32, TSet<int32>>>& Gone)
	{
		for (TPair<FIntPoint, TMap<int32, TSet<int32>>>& CG : Gone)
		{
			FHtsMeshCells::FCell* C = Cells.AllMutable().Find(CG.Key);
			if (!C) continue;
			for (TPair<int32, TSet<int32>>& SG : CG.Value)
			{
				TArray<int32>* Idx = C->TrisBySlot.Find(SG.Key);
				if (!Idx) continue;
				TArray<int32> Kept;
				Kept.Reserve(Idx->Num());
				for (int32 i = 0; i + 2 < Idx->Num(); i += 3) { if (!SG.Value.Contains(i / 3)) { Kept.Add((*Idx)[i]); Kept.Add((*Idx)[i + 1]); Kept.Add((*Idx)[i + 2]); } }
				*Idx = MoveTemp(Kept);
			}
		}
	}
}

void FHtsDrivability::Run(const FHtsRoadGraph& Graph, FHtsMeshCells& Roads, FHtsMeshCells* Furniture, const TArray<FVector3d>& EndSpots, const FHtsDriveOptions& Opt, TArray<FHtsDriveIssue>& OutIssues, FHtsDriveStats& OutStats, const FHtsHeightField* Ground)
{
	const double T0 = FPlatformTime::Seconds();
	OutIssues.Reset();
	OutStats = FHtsDriveStats();
	if (!Opt.bEnabled || Graph.Roads.Num() == 0) return;

	// ---- the road surface on a raster
	FSurfaceRaster Raster;
	{
		TArray<FIntPoint> Keys;
		Roads.All().GetKeys(Keys);
		TArray<TMap<uint64, FSurfTile>> Local;
		Local.SetNum(Keys.Num());
		ParallelFor(Keys.Num(), [&](int32 k)
		{
			const FHtsMeshCells::FCell& C = Roads.All().FindChecked(Keys[k]);
			for (const TPair<int32, TArray<int32>>& S : C.TrisBySlot)
			{
				if (!IsRoadSurfaceSlot(S.Key)) continue;
				for (int32 i = 0; i + 2 < S.Value.Num(); i += 3) Raster.Rasterize(Local[k], C.P[S.Value[i]], C.P[S.Value[i + 1]], C.P[S.Value[i + 2]]);
			}
		});
		for (TMap<uint64, FSurfTile>& L : Local)
		{
			for (TPair<uint64, FSurfTile>& KV : L)
			{
				FSurfTile* Dst = Raster.Tiles.Find(KV.Key);
				if (!Dst) { Raster.Tiles.Add(KV.Key, KV.Value); continue; }
				for (int32 b = 0; b < 64; ++b)
				{
					if (!(KV.Value.Mask & (1ull << b))) continue;
					if (!(Dst->Mask & (1ull << b))) { Dst->ZLo[b] = KV.Value.ZLo[b]; Dst->ZHi[b] = KV.Value.ZHi[b]; }
					else { Dst->ZLo[b] = FMath::Min(Dst->ZLo[b], KV.Value.ZLo[b]); Dst->ZHi[b] = FMath::Max(Dst->ZHi[b], KV.Value.ZHi[b]); }
				}
				Dst->Mask |= KV.Value.Mask;
			}
		}
	}

	// ---- the things that must not stand in a lane
	auto CollectObstacles = [&](FObsGrid& O)
	{
		O.Tris.Reset();
		auto Add = [&](const FHtsMeshCells& Cells, bool bFurn)
		{
			for (const TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Cells.All())
			{
				const FHtsMeshCells::FCell& C = KV.Value;
				for (const TPair<int32, TArray<int32>>& S : C.TrisBySlot)
				{
					if (!bFurn && S.Key != HtsSlots::Struct) continue;
					if (bFurn && (S.Key <= HtsSlots::TRK || IsRoadSurfaceSlot(S.Key) || S.Key == HtsSlots::Skirt)) continue;
					for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
					{
						FObsTri T;
						T.A = C.P[S.Value[i]]; T.B = C.P[S.Value[i + 1]]; T.C = C.P[S.Value[i + 2]];
						T.Cell = KV.Key; T.Slot = S.Key; T.Num = i / 3; T.bFurniture = bFurn;
						T.MinZ = static_cast<float>(FMath::Min3(T.A.Z, T.B.Z, T.C.Z));
						T.Height = static_cast<float>(FMath::Max3(T.A.Z, T.B.Z, T.C.Z)) - T.MinZ;
						O.Tris.Add(T);
					}
				}
			}
		};
		Add(Roads, false);
		if (Furniture) Add(*Furniture, true);
		O.Build();
	};
	FObsGrid Obs;
	CollectObstacles(Obs);

	// ---- every lane of every road and every connector, one sample every SampleM
	const int32 NR = Graph.Roads.Num(), NC = Graph.Connectors.Num();
	TArray<TArray<FLaneSample>> RoadSamples;
	RoadSamples.SetNum(NR + NC);
	ParallelFor(NR + NC, [&](int32 Idx)
	{
		TArray<FLaneSample>& Out = RoadSamples[Idx];
		if (Idx < NR)
		{
			const FHtsGraphRoad& R = Graph.Roads[Idx];
			const int32 NS = R.S.Num();
			if (NS < 2 || R.X.Num() != NS || R.Hw.Num() != NS) return;
			const double Len = R.S.Last();
			const int32 Lanes = FMath::Max(1, R.LanesFwd + R.LanesBwd);
			int32 K = 0;
			for (double S = 0.0; S <= Len; S += Opt.SampleM)
			{
				while (K + 2 < NS && R.S[K + 1] < S) ++K;
				const double Seg = FMath::Max(R.S[K + 1] - R.S[K], 1e-6);
				const double Tt = FMath::Clamp((S - R.S[K]) / Seg, 0.0, 1.0);
				const FVector2d P(FMath::Lerp(R.X[K], R.X[K + 1], Tt), FMath::Lerp(R.Y[K], R.Y[K + 1], Tt));
				FVector2d D(R.X[K + 1] - R.X[K], R.Y[K + 1] - R.Y[K]);
				if (D.SizeSquared() < 1e-12) continue;
				D.Normalize();
				const double Z = FMath::Lerp(R.Z[K], R.Z[K + 1], Tt);
				const double Hw = FMath::Max(1.0, FMath::Lerp(R.Hw[K], R.Hw[K + 1], Tt));
				if ((R.FromJ < 0 && S < Opt.EndSkipM) || (R.ToJ < 0 && S > Len - Opt.EndSkipM)) continue;
				const FVector2d N(-D.Y, D.X);
				if (Lanes <= 2)
				{
					// a road of one or two lanes: a truck drives its middle (the lane offsets of a narrow road put the box against the kerb and the parapet, where nothing blocks a truck that keeps to the road)
					FLaneSample Sm;
					Sm.P = P; Sm.Fwd = D; Sm.Z = Z; Sm.Road = R.Uid;
					Out.Add(Sm);
					continue;
				}
				const double Lw = 2.0 * Hw / Lanes;
				for (int32 L = 0; L < Lanes; ++L)
				{
					FLaneSample Sm;
					Sm.P = P + N * (-Hw + (L + 0.5) * Lw);
					Sm.Fwd = D; Sm.Z = Z; Sm.Road = R.Uid;
					Out.Add(Sm);
				}
			}
		}
		else
		{
			const FHtsGraphConnector& Cn = Graph.Connectors[Idx - NR];
			const int32 Ns = FMath::Max(2, FMath::CeilToInt(Cn.Len / Opt.SampleM));
			auto Bz = [&](double T, int32 Axis)
			{
				const double U = 1.0 - T;
				return U * U * U * Cn.Bez[Axis] + 3.0 * U * U * T * Cn.Bez[3 + Axis] + 3.0 * U * T * T * Cn.Bez[6 + Axis] + T * T * T * Cn.Bez[9 + Axis];
			};
			for (int32 k = 0; k <= Ns; ++k)
			{
				const double T = static_cast<double>(k) / Ns, T2 = FMath::Min(1.0, T + 0.02), T1 = FMath::Max(0.0, T - 0.02);
				FVector2d D(Bz(T2, 0) - Bz(T1, 0), Bz(T2, 1) - Bz(T1, 1));
				if (D.SizeSquared() < 1e-12) continue;
				D.Normalize();
				FLaneSample Sm;
				Sm.P = FVector2d(Bz(T, 0), Bz(T, 1)); Sm.Fwd = D; Sm.Z = Bz(T, 2); Sm.Connector = Idx - NR;
				Out.Add(Sm);
			}
		}
	});

	// ---- the exact road surface along the junction paths (the raster forgives a metre, a wheel does not): the surface triangles of every 4 m tile a path's wheels pass
	TArray<FVector3d> WheelTris;                       // three corners per triangle
	TMap<uint64, TArray<int32>> WheelGrid;
	if (Opt.WheelDropM > 0.0 && NC > 0)
	{
		const double G = 4.0, M = Opt.HalfWidthM + 1.0;
		TSet<uint64> Want;
		for (int32 c = NR; c < NR + NC; ++c)
		{
			for (const FLaneSample& L : RoadSamples[c])
			{
				for (int32 X = FMath::FloorToInt((L.P.X - M) / G); X <= FMath::FloorToInt((L.P.X + M) / G); ++X)
					for (int32 Y = FMath::FloorToInt((L.P.Y - M) / G); Y <= FMath::FloorToInt((L.P.Y + M) / G); ++Y) Want.Add(TileKey(X, Y));
			}
		}
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Roads.All())
		{
			const FHtsMeshCells::FCell& C = KV.Value;
			for (const TPair<int32, TArray<int32>>& S : C.TrisBySlot)
			{
				if (!IsRoadSurfaceSlot(S.Key)) continue;
				for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
				{
					const FVector3d &A = C.P[S.Value[i]], &B = C.P[S.Value[i + 1]], &Cc = C.P[S.Value[i + 2]];
					int32 Index = -1;
					for (int32 X = FMath::FloorToInt(FMath::Min3(A.X, B.X, Cc.X) / G); X <= FMath::FloorToInt(FMath::Max3(A.X, B.X, Cc.X) / G); ++X)
						for (int32 Y = FMath::FloorToInt(FMath::Min3(A.Y, B.Y, Cc.Y) / G); Y <= FMath::FloorToInt(FMath::Max3(A.Y, B.Y, Cc.Y) / G); ++Y)
						{
							if (!Want.Contains(TileKey(X, Y))) continue;
							if (Index < 0) { Index = WheelTris.Num() / 3; WheelTris.Add(A); WheelTris.Add(B); WheelTris.Add(Cc); }
							WheelGrid.FindOrAdd(TileKey(X, Y)).Add(Index);
						}
				}
			}
		}
	}
	// the highest road surface under a wheel's contact patch at (x, y) (the point and four points 0.15 m around it: a hairline seam between a strip's end row and its pad is no hole) that is not above
	// a wheel on the path (TopZ), else -1e9
	auto SurfaceUnder = [&](double X0, double Y0, double TopZ) -> double
	{
		double Best = -1e9;
		static const double Patch[5][2] = { { 0.0, 0.0 }, { 0.15, 0.0 }, { -0.15, 0.0 }, { 0.0, 0.15 }, { 0.0, -0.15 } };
		for (const auto& Off : Patch)
		{
			const double X = X0 + Off[0], Y = Y0 + Off[1];
			const TArray<int32>* L = WheelGrid.Find(TileKey(FMath::FloorToInt(X / 4.0), FMath::FloorToInt(Y / 4.0)));
			if (!L) continue;
			for (const int32 t : *L)
			{
				const FVector3d &A = WheelTris[3 * t], &B = WheelTris[3 * t + 1], &Cc = WheelTris[3 * t + 2];
				const double D = (B.X - A.X) * (Cc.Y - A.Y) - (Cc.X - A.X) * (B.Y - A.Y);
				if (FMath::Abs(D) < 1e-12) continue;
				const double U = ((B.X - X) * (Cc.Y - Y) - (Cc.X - X) * (B.Y - Y)) / D, V = ((Cc.X - X) * (A.Y - Y) - (A.X - X) * (Cc.Y - Y)) / D, W = 1.0 - U - V;
				if (U < -1e-6 || V < -1e-6 || W < -1e-6) continue;
				const double Z = U * A.Z + V * B.Z + W * Cc.Z;
				if (Z <= TopZ && Z > Best) Best = Z;
			}
		}
		return Best;
	};

	const bool bDebugWheel = FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_DRIVE")).Len() > 0;
	// how far a wheel track lies from a junction path: HalfWidthM, or less where an end road gives its lane less room to its edge (a 3 m village road with a lane each way: the graph's lane is 0.75 m
	// off the middle, a truck there has a wheel off the road on the road itself; the lanes of narrow roads are driven in the middle above for the same reason)
	TArray<double> TrackOff;
	TrackOff.Init(Opt.HalfWidthM, NC);
	for (int32 c = 0; c < NC; ++c)
	{
		const FHtsGraphConnector& Cn = Graph.Connectors[c];
		auto Room = [&](int32 Ri, int32 End, int32 Lane, bool bArrival)
		{
			if (!Graph.Roads.IsValidIndex(Ri)) return Opt.HalfWidthM;
			const FHtsGraphRoad& R = Graph.Roads[Ri];
			if (R.X.Num() < 2 || R.Y.Num() != R.X.Num() || R.Hw.Num() != R.X.Num()) return Opt.HalfWidthM;
			FVector3d P; FVector2d D;
			FHtsRoadGraphBuilder::LanePoint(R, End, Lane, bArrival, P, D);
			const int32 K = End == 0 ? 0 : R.X.Num() - 1;
			return R.Hw[K] - FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(R.X[K], R.Y[K]));
		};
		TrackOff[c] = FMath::Clamp(FMath::Min(Room(Cn.FromRoad, Cn.FromEnd, Cn.FromLane, true), Room(Cn.ToRoad, Cn.ToEnd, Cn.ToLane, false)), 0.0, Opt.HalfWidthM);
	}

	// ---- the test of every sample
	struct FFound { TArray<FHtsDriveIssue> Issues; TArray<int32> Hits; TArray<int32> BlockedSamples; int64 Samples = 0; };
	TArray<FFound> Found;
	Found.SetNum(NR + NC);
	ParallelFor(NR + NC, [&](int32 Idx)
	{
		const TArray<FLaneSample>& Sm = RoadSamples[Idx];
		FFound& F = Found[Idx];
		TArray<int32> Hits;
		double PrevZm = 0.0, PrevZd = 0.0;
		bool bPrev = false;
		for (int32 s = 0; s < Sm.Num(); ++s)
		{
			const FLaneSample& L = Sm[s];
			++F.Samples;
			bool bSpot = false;
			for (const FVector3d& E : EndSpots) { if (FVector2d::DistSquared(FVector2d(E.X, E.Y), L.P) <= FMath::Square(E.Z + 2.0)) { bSpot = true; break; } }
			if (bSpot) { bPrev = false; continue; }
			if (L.Connector >= 0 && Opt.WheelDropM > 0.0)
			{
				// the ground under the middle of a truck on the path and under its two wheel tracks: the road surface, else the landscape (a wheel ray meets whichever is higher). The tracks are measured
				// against the surface under the middle (a path may run up to 30 cm over its pad, T01h), the middle against the path where it has no surface
				const double TopZ = L.Z + 0.8;
				const double Mid = SurfaceUnder(L.P.X, L.P.Y, TopZ);
				const double Ref = Mid >= L.Z - 1.0 ? Mid : L.Z;
				const FVector2d Nrm(-L.Fwd.Y, L.Fwd.X);
				double Drop = 0.0;
				const double Tw = TrackOff[L.Connector];
				for (const double Off : { -Tw, 0.0, Tw })
				{
					const double X = L.P.X + Nrm.X * Off, Y = L.P.Y + Nrm.Y * Off;
					double Gz = Off == 0.0 ? Mid : SurfaceUnder(X, Y, TopZ);
					if (Ground && Ground->IsValid()) Gz = FMath::Max(Gz, Ground->At(X, Y));
					Drop = FMath::Max(Drop, Ref - Gz);
				}
				if (Drop > Opt.WheelDropM)
				{
					FHtsDriveIssue I; I.At = FVector3d(L.P.X, L.P.Y, L.Z); I.Kind = TEXT("wheel"); I.Value = FMath::Min(Drop, 99.0); I.Road = L.Road; I.Connector = L.Connector;
					F.Issues.Add(I);
					if (bDebugWheel)
					{
						const FHtsGraphConnector& Cn = Graph.Connectors[L.Connector];
						UE_LOG(LogHtsWorldGen, Log, TEXT("drive debug: WHEEL at (%.1f, %.1f, %.2f) connector %d junction %d road %d end %d lane %d -> road %d end %d lane %d kind %d, %.1f m: drop %.2f (middle surface %.2f)"), L.P.X, L.P.Y, L.Z, L.Connector, Cn.J, Cn.FromRoad, Cn.FromEnd, Cn.FromLane, Cn.ToRoad, Cn.ToEnd, Cn.ToLane, static_cast<int32>(Cn.Kind), Cn.Len, Drop, Mid);
					}
				}
			}
			double Zm = 0.0;
			const bool bSurf = Raster.Height(L.P.X, L.P.Y, L.Z, Zm);
			if (!bSurf)
			{
				FHtsDriveIssue I; I.At = FVector3d(L.P.X, L.P.Y, L.Z); I.Kind = TEXT("hole"); I.Road = L.Road; I.Connector = L.Connector;
				F.Issues.Add(I);
				bPrev = false;
			}
			else
			{
				if (bPrev && s > 0 && FVector2d::DistSquared(Sm[s - 1].P, L.P) < 9.0 * Opt.SampleM * Opt.SampleM)
				{
					const double Jump = FMath::Abs((Zm - PrevZm) - (L.Z - PrevZd));
					if (Jump > Opt.MaxGrade * Opt.SampleM)
					{
						FHtsDriveIssue I; I.At = FVector3d(L.P.X, L.P.Y, Zm); I.Kind = TEXT("step"); I.Value = Jump; I.Road = L.Road; I.Connector = L.Connector;
						F.Issues.Add(I);
					}
				}
				if (L.Connector >= 0 && Opt.MaxCrossSlope > 0.0)
				{
					// the twist of a pad under the wheel tracks of a truck: the surface HalfWidthM to the left and to the right of the path (the hero road: +7 %, -12 %, +11 %, +13 % along a turn of 180 degrees, the truck stood on two of six wheels)
					const FVector2d Nrm(-L.Fwd.Y, L.Fwd.X);
					double ZLeft = 0.0, ZRight = 0.0;
					if (Raster.Height(L.P.X + Nrm.X * Opt.HalfWidthM, L.P.Y + Nrm.Y * Opt.HalfWidthM, L.Z, ZLeft) && Raster.Height(L.P.X - Nrm.X * Opt.HalfWidthM, L.P.Y - Nrm.Y * Opt.HalfWidthM, L.Z, ZRight))
					{
						const double Cross = (ZLeft - ZRight) / (2.0 * Opt.HalfWidthM);
						if (FMath::Abs(Cross) > Opt.MaxCrossSlope)
						{
							FHtsDriveIssue I; I.At = FVector3d(L.P.X, L.P.Y, Zm); I.Kind = TEXT("twist"); I.Value = Cross; I.Road = L.Road; I.Connector = L.Connector;
							F.Issues.Add(I);
						}
					}
				}
				PrevZm = Zm; PrevZd = L.Z; bPrev = true;
			}
			Hits.Reset();
			BoxHits(Obs, L.P, L.Fwd, bSurf ? Zm : L.Z, Opt, Hits);
			if (Hits.Num() > 0)
			{
				FHtsDriveIssue I; I.At = FVector3d(L.P.X, L.P.Y, L.Z); I.Kind = TEXT("blocked"); I.Value = Hits.Num(); I.Road = L.Road; I.Connector = L.Connector; I.ObsTri = Hits[0]; I.ZMesh = bSurf ? Zm : L.Z;
				F.Issues.Add(I);
				F.BlockedSamples.Add(s);
				for (const int32 H : Hits) F.Hits.AddUnique(H);
			}
		}
	});

	// ---- removal: walls, barriers, rails and rocks (standing on the lane, not taller than a wall) leave; the rest is reported
	TArray<FHtsDriveIssue> All;
	TSet<int32> Remove;
	for (int32 i = 0; i < Found.Num(); ++i)
	{
		OutStats.Samples += Found[i].Samples;
		All.Append(Found[i].Issues);
		for (const int32 H : Found[i].Hits)
		{
			const FObsTri& T = Obs.Tris[H];
			double LaneZ = 0.0;
			// the lane height under the triangle: the lowest sample height of the samples it blocked is a good enough reference; use the road's design height at its first blocked sample
			bool bGround = false;
			for (const int32 S : Found[i].BlockedSamples) { LaneZ = RoadSamples[i][S].Z; if (T.MinZ <= LaneZ + 1.2) { bGround = true; break; } }
			if (bGround && T.Height <= Opt.WallMaxHeightM) Remove.Add(H);
		}
	}
	if (FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_DRIVE")).Len() > 0)
	{
		int32 Shown = 0;
		TMap<FString, int32> BySlot;
		for (const FHtsDriveIssue& I : All)
		{
			if (I.Kind != TEXT("blocked") || I.ObsTri < 0) continue;
			const FObsTri& T = Obs.Tris[I.ObsTri];
			BySlot.FindOrAdd(FString::Printf(TEXT("%s%s%s"), T.bFurniture ? TEXT("furniture ") : TEXT("struct "), I.Connector >= 0 ? TEXT("connector ") : TEXT("road "), T.Height > 2.5f ? TEXT("tall") : TEXT("low")))++;
			if (I.Connector < 0 && Shown < 40 && (Shown % 1) == 0)
			{
				UE_LOG(LogHtsWorldGen, Log, TEXT("drive debug: blocked at (%.1f, %.1f, %.1f) road %d by %s slot %d: tri z %.2f..%.2f, lane z %.2f, mesh z %.2f, tri xy (%.1f, %.1f) (%.1f, %.1f) (%.1f, %.1f)"), I.At.X, I.At.Y, I.At.Z, I.Road, T.bFurniture ? TEXT("furniture") : TEXT("struct"), T.Slot, T.MinZ, T.MinZ + T.Height, I.At.Z, I.ZMesh, T.A.X, T.A.Y, T.B.X, T.B.Y, T.C.X, T.C.Y);
				++Shown;
			}
		}
		for (const TPair<FString, int32>& KV : BySlot) UE_LOG(LogHtsWorldGen, Log, TEXT("drive debug: %s: %d samples"), *KV.Key, KV.Value);
	}

	int32 Blocked = 0, Holes = 0, Steps = 0;
	for (const FHtsDriveIssue& I : All)
	{
		const bool bConn = I.Connector >= 0;
		if (I.Kind == TEXT("blocked")) { ++Blocked; (bConn ? OutStats.BlockedOnConnectors : OutStats.BlockedOnRoads)++; }
		else if (I.Kind == TEXT("hole")) { ++Holes; (bConn ? OutStats.HolesOnConnectors : OutStats.HolesOnRoads)++; }
		else if (I.Kind == TEXT("twist")) ++OutStats.Twists;
		else if (I.Kind == TEXT("wheel")) ++OutStats.WheelHoles;
		else { ++Steps; if (!bConn) ++OutStats.StepsOnRoads; }
	}
	OutStats.Blocked = Blocked; OutStats.Holes = Holes; OutStats.Steps = Steps;

	if (Opt.bRemove && Remove.Num() > 0)
	{
		TMap<FIntPoint, TMap<int32, TSet<int32>>> GoneRoads, GoneFurn;
		for (const int32 H : Remove)
		{
			const FObsTri& T = Obs.Tris[H];
			(T.bFurniture ? GoneFurn : GoneRoads).FindOrAdd(T.Cell).FindOrAdd(T.Slot).Add(T.Num);
		}
		ApplyGone(Roads, GoneRoads);
		if (Furniture) ApplyGone(*Furniture, GoneFurn);
		OutStats.Removed = Remove.Num();
		for (const int32 H : Remove) { if (Obs.Tris[H].bFurniture) ++OutStats.RemovedFurniture; else ++OutStats.RemovedStruct; }
		// again, only where it was blocked
		CollectObstacles(Obs);
		const bool bDebugLeft = FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_DRIVE")).Len() > 0;
		FThreadSafeCounter LeftLogged;
		TArray<TArray<FVector3d>> Left;
		Left.SetNum(Found.Num());
		ParallelFor(Found.Num(), [&](int32 i)
		{
			TArray<int32> Hits;
			for (const int32 S : Found[i].BlockedSamples)
			{
				const FLaneSample& L = RoadSamples[i][S];
				double Zm = 0.0;
				const bool bSurf = Raster.Height(L.P.X, L.P.Y, L.Z, Zm);
				Hits.Reset();
				BoxHits(Obs, L.P, L.Fwd, bSurf ? Zm : L.Z, Opt, Hits);
				if (Hits.Num() > 0)
				{
					Left[i].Add(FVector3d(L.P.X, L.P.Y, L.Z));
					if (bDebugLeft && LeftLogged.Increment() <= 80)
					{
						const FObsTri& T = Obs.Tris[Hits[0]];
						UE_LOG(LogHtsWorldGen, Log, TEXT("drive debug: LEFT at (%.1f, %.1f, %.2f) %s %d by %s slot %d: tri z %.2f..%.2f (height %.2f), mesh z %.2f, %d hits"), L.P.X, L.P.Y, L.Z, L.Connector >= 0 ? TEXT("connector") : TEXT("road"), L.Connector >= 0 ? L.Connector : L.Road, T.bFurniture ? TEXT("furniture") : TEXT("struct"), T.Slot, T.MinZ, T.MinZ + T.Height, T.Height, bSurf ? Zm : L.Z, Hits.Num());
					}
				}
			}
		});
		for (const TArray<FVector3d>& N : Left) { OutStats.BlockedLeft += N.Num(); OutStats.LeftAt.Append(N); }
	}
	else
	{
		OutStats.BlockedLeft = Blocked;
		for (const FHtsDriveIssue& I : All) { if (I.Kind == TEXT("blocked")) OutStats.LeftAt.Add(I.At); }
	}

	// ---- the issues, merged within 6 m per kind
	TMap<FString, FHtsDriveIssue> Merged;
	for (const FHtsDriveIssue& I : All)
	{
		const FString Key = FString::Printf(TEXT("%s|%d|%d"), *I.Kind, FMath::FloorToInt(I.At.X / 6.0), FMath::FloorToInt(I.At.Y / 6.0));
		FHtsDriveIssue* M = Merged.Find(Key);
		if (!M) { Merged.Add(Key, I); continue; }
		M->Value = FMath::Max(M->Value, I.Value);
	}
	for (TPair<FString, FHtsDriveIssue>& KV : Merged) OutIssues.Add(KV.Value);
	OutIssues.Sort([](const FHtsDriveIssue& A, const FHtsDriveIssue& B) { return A.Kind == B.Kind ? A.Value > B.Value : A.Kind < B.Kind; });
	OutStats.Seconds = FPlatformTime::Seconds() - T0;
}
