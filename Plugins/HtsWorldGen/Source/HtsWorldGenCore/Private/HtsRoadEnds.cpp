#include "HtsRoadEnds.h"

namespace
{
	constexpr double TipLenM = 12.0;
	const double TipRows[5] = { 0.0, 0.18, 0.40, 0.66, 1.0 };       // row distances (share of the length)
	const double TipWidth[5] = { 1.0, 0.86, 0.64, 0.38, 0.0 };      // the share of the road's width left there (0 = the point)
	constexpr double SkirtM = 0.6;

	double SmoothStep(double A, double B, double X)
	{
		const double T = FMath::Clamp((X - A) / FMath::Max(B - A, 1e-9), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}
}

int32 HtsRoadEnds::AddTip(FHtsMeshCells& Cells, const FHtsStrip& St, bool bAtStart, const FHtsHeightField* Ground)
{
	const int32 Nc = St.Columns();
	if (Nc < 5 || St.Stations() < 2) return 0;
	const int32 Row = bAtStart ? 0 : St.Stations() - 1;
	const FVector2d T = bAtStart ? St.T[0] : St.T.Last();
	const FVector2d Out = bAtStart ? -T : T;
	const FVector2d N2(-T.Y, T.X);
	// five columns across: outer edge, lane edges, centre
	int32 Cols[5];
	for (int32 k = 0; k < 5; ++k) Cols[k] = FMath::Clamp(FMath::RoundToInt(k * (Nc - 1) / 4.0), 0, Nc - 1);
	const FVector3d Ctr = St.Vert(Row, Nc / 2);
	double Lat[5], G0[5], ZEnd[5];
	for (int32 k = 0; k < 5; ++k)
	{
		const FVector3d V = St.Vert(Row, Cols[k]);
		Lat[k] = (V.X - Ctr.X) * N2.X + (V.Y - Ctr.Y) * N2.Y;
		ZEnd[k] = V.Z;
		G0[k] = (Ground && Ground->IsValid()) ? Ground->At(V.X, V.Y) : Ctr.Z;
	}
	const int32 NR = 5, NCl = 5;
	FHtsMeshBatch B;
	B.P.SetNumUninitialized(NR * NCl); B.N.SetNumUninitialized(NR * NCl); B.UV.SetNumUninitialized(NR * NCl); B.C.SetNumUninitialized(NR * NCl);
	const double SEnd = bAtStart ? St.S[0] : St.S.Last();
	const double Sgn = bAtStart ? -1.0 : 1.0;
	for (int32 k = 0; k < NR; ++k)
	{
		const double Sr = TipRows[k] * TipLenM;
		const double Fade = SmoothStep(0.0, 6.0, Sr);
		for (int32 j = 0; j < NCl; ++j)
		{
			const double X = Ctr.X + Out.X * Sr + N2.X * (Lat[j] * TipWidth[k]);
			const double Y = Ctr.Y + Out.Y * Sr + N2.Y * (Lat[j] * TipWidth[k]);
			double Z;
			if (k == 0) Z = ZEnd[j];                                                                 // the first row IS the road's end row
			else
			{
				const double Gz = (Ground && Ground->IsValid()) ? Ground->At(X, Y) : Ctr.Z;
				Z = Gz + 0.03 + (ZEnd[j] - G0[j]) * (1.0 - Fade);
			}
			const int32 I = k * NCl + j;
			B.P[I] = FVector3d(X, Y, Z);
			B.N[I] = FVector3f(0, 0, 1);
			B.UV[I] = FVector2f(static_cast<float>(St.MarkU(Lat[j] * TipWidth[k])), static_cast<float>(SEnd + Sgn * Sr));
			const FColor Base = St.C[Row * Nc + Cols[j]];
			const double F = TipRows[k];
			B.C[I] = FColor(static_cast<uint8>(Base.R * (1.0 - F)), static_cast<uint8>(FMath::Min(255.0, Base.G + (210.0 - Base.G) * FMath::Min(1.0, 1.4 * F))),
				static_cast<uint8>(FMath::Min(255.0, Base.B + (200.0 - Base.B) * F)), 255);
		}
	}
	for (int32 k = 0; k + 1 < NR; ++k)
	{
		for (int32 j = 0; j + 1 < NCl; ++j)
		{
			const int32 A = k * NCl + j, Bq = k * NCl + j + 1, C = (k + 1) * NCl + j, D = (k + 1) * NCl + j + 1;
			for (const FIntVector& Tri : { FIntVector(A, Bq, D), FIntVector(A, D, C) })
			{
				const FVector3d &P0 = B.P[Tri.X], &P1 = B.P[Tri.Y], &P2 = B.P[Tri.Z];
				const double Cross = (P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X);
				if (FMath::Abs(Cross) < 1e-9) continue;                           // the point row collapses some triangles
				B.Tris.Add(Cross > 0.0 ? Tri : FIntVector(Tri.X, Tri.Z, Tri.Y));
			}
		}
	}
	const FIntPoint Key = Cells.KeyOf(Ctr.X + Out.X * 0.5 * TipLenM, Ctr.Y + Out.Y * 0.5 * TipLenM);
	return Cells.Add(Key, B, HtsSlots::OfClass(St.Cls));
}

int32 HtsRoadEnds::AddCap(FHtsMeshCells& Cells, const FHtsStrip& St, bool bAtStart, const FHtsHeightField* Ground)
{
	const int32 Nc = St.Columns();
	if (Nc < 3 || St.Stations() < 2) return 0;
	const int32 Row = bAtStart ? 0 : St.Stations() - 1;
	const FVector2d T = bAtStart ? St.T[0] : St.T.Last();
	const FVector2d Out = bAtStart ? -T : T;
	const FVector2d N2(-T.Y, T.X);
	const FVector3d Ctr = St.Vert(Row, Nc / 2);
	const double Ze = 0.5 * (St.Vert(Row, 0).Z + St.Vert(Row, Nc - 1).Z);
	const int32 NArc = 13;
	FHtsMeshBatch B;
	B.P.Add(Ctr);
	for (int32 i = 0; i < NArc; ++i)
	{
		const double Phi = PI * i / (NArc - 1);
		const FVector2d D = N2 * FMath::Cos(Phi) + Out * FMath::Sin(Phi);
		B.P.Add(FVector3d(Ctr.X + St.Half * D.X, Ctr.Y + St.Half * D.Y, Ze));
	}
	const int32 M = B.P.Num();
	const double SEnd = bAtStart ? St.S[0] : St.S.Last();
	const FColor Cend = St.C[Row * Nc + Nc / 2];
	for (int32 i = 0; i < M; ++i)
	{
		B.N.Add(FVector3f(0, 0, 1));
		const FVector2d Q(B.P[i].X - Ctr.X, B.P[i].Y - Ctr.Y);
		B.UV.Add(FVector2f(static_cast<float>(Q.X * N2.X + Q.Y * N2.Y + St.Half), static_cast<float>(SEnd + (Q.X * Out.X + Q.Y * Out.Y) * (bAtStart ? -1.0 : 1.0) * (bAtStart ? -1.0 : 1.0))));
		B.C.Add(i == 0 ? Cend : FColor(Cend.R, 255, Cend.B, 255));
	}
	for (int32 i = 1; i + 1 < M; ++i)
	{
		const FVector3d &A = B.P[0], &Bp = B.P[i], &C = B.P[i + 1];
		const double Cross = (Bp.X - A.X) * (C.Y - A.Y) - (Bp.Y - A.Y) * (C.X - A.X);
		B.Tris.Add(Cross > 0.0 ? FIntVector(0, i, i + 1) : FIntVector(0, i + 1, i));
	}
	int32 NTri = Cells.Add(Cells.KeyOf(Ctr.X, Ctr.Y), B, HtsSlots::OfClass(St.Cls));
	// skirt around the rim
	for (int32 i = 1; i + 1 < M; ++i)
	{
		const FVector3d &A = B.P[i], &Bp = B.P[i + 1];
		const FVector2d E(Bp.X - A.X, Bp.Y - A.Y);
		const double L = E.Size();
		if (L < 0.02) continue;
		const FVector2d Mid(0.5 * (A.X + Bp.X), 0.5 * (A.Y + Bp.Y));
		FVector2d O(Mid.X - Ctr.X, Mid.Y - Ctr.Y);
		O /= FMath::Max(O.Size(), 1e-9);
		FHtsMeshBatch Sk;
		Sk.P = { A, Bp, A - FVector3d(0, 0, SkirtM), Bp - FVector3d(0, 0, SkirtM) };
		for (int32 q = 0; q < 4; ++q) { Sk.N.Add(FVector3f(static_cast<float>(O.X), static_cast<float>(O.Y), 0.f)); Sk.C.Add(FColor(100, 255, 255, 255)); }
		Sk.UV = { FVector2f(0, 0), FVector2f(0, static_cast<float>(L)), FVector2f(SkirtM, 0), FVector2f(SkirtM, static_cast<float>(L)) };
		FIntVector T1(0, 1, 3), T2(0, 3, 2);
		const FVector3d Cr = FVector3d::CrossProduct(Bp - A, Sk.P[3] - A);
		if (Cr.X * O.X + Cr.Y * O.Y < 0.0) { Swap(T1.Y, T1.Z); Swap(T2.Y, T2.Z); }
		Sk.Tris = { T1, T2 };
		NTri += Cells.Add(Cells.KeyOf(Mid.X, Mid.Y), Sk, HtsSlots::Skirt);
	}
	return NTri;
}
