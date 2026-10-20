#include "HtsStructures.h"

namespace
{
	constexpr double PierSpacingM = 14.0;
	constexpr double RailH = 0.95;
	constexpr double RailT = 0.28;
	constexpr double TunnelWallH = 2.0;
	constexpr double TunnelArchH = 3.4;
	constexpr double PortalSideM = 3.2;
	constexpr double PortalTopM = 3.0;
	const FColor StructColor(110, 40, 0, 255);

	/** Quad mesh between neighbouring rows; every triangle is wound so that its geometric normal points where Toward(centroid) points (the importer flips all windings once more). */
	int32 Oriented(FHtsMeshCells& Cells, FIntPoint Key, const TArray<TArray<FVector3d>>& Rows, FColor Col, TFunctionRef<FVector3d(const FVector3d&)> Toward)
	{
		const int32 R = Rows.Num();
		if (R < 2) return 0;
		const int32 N = Rows[0].Num();
		FHtsMeshBatch B;
		for (int32 r = 0; r < R; ++r) for (int32 j = 0; j < N; ++j) { B.P.Add(Rows[r][j]); B.UV.Add(FVector2f(static_cast<float>(j), static_cast<float>(r * 2.0))); B.C.Add(Col); }
		B.N.Init(FVector3f(0, 0, 0), B.P.Num());
		for (int32 r = 0; r + 1 < R; ++r)
		{
			for (int32 j = 0; j + 1 < N; ++j)
			{
				const int32 A = r * N + j, Bb = (r + 1) * N + j;
				const int32 Tris[2][3] = { { A, Bb, Bb + 1 }, { A, Bb + 1, A + 1 } };
				for (const int32* T : Tris)
				{
					const FVector3d Nn = FVector3d::CrossProduct(B.P[T[1]] - B.P[T[0]], B.P[T[2]] - B.P[T[0]]);
					if (Nn.SizeSquared() < 1e-12) continue;
					const FVector3d Want = Toward((B.P[T[0]] + B.P[T[1]] + B.P[T[2]]) / 3.0);
					FIntVector Tri(T[0], T[1], T[2]);
					if (FVector3d::DotProduct(Nn, Want) < 0.0) Swap(Tri.Y, Tri.Z);
					B.Tris.Add(Tri);
					for (int32 v : { T[0], T[1], T[2] })
					{
						B.N[v] += FVector3f(static_cast<float>(Nn.X), static_cast<float>(Nn.Y), static_cast<float>(Nn.Z));
					}
				}
			}
		}
		if (B.Tris.Num() == 0) return 0;
		for (FVector3f& Nv : B.N)
		{
			const float L = Nv.Size();
			Nv = L > 1e-9f ? Nv / L : FVector3f(0, 0, 1);
		}
		return Cells.Add(Key, B, HtsSlots::Struct);
	}

	int32 Box(FHtsMeshCells& Cells, FIntPoint Key, double Cx, double Cy, double ZTop, double ZBot, double HalfA, double HalfL, const FVector2d& TDir, const FVector2d& LDir, FColor Col)
	{
		TArray<FVector3d> Bot, Top;
		const int32 Corners[5][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
		for (const int32* C : Corners)
		{
			const double X = Cx + TDir.X * C[0] * HalfA + LDir.X * C[1] * HalfL;
			const double Y = Cy + TDir.Y * C[0] * HalfA + LDir.Y * C[1] * HalfL;
			Bot.Add(FVector3d(X, Y, ZBot)); Top.Add(FVector3d(X, Y, ZTop));
		}
		return Oriented(Cells, Key, { Bot, Top }, Col, [Cx, Cy](const FVector3d& P) { return FVector3d(P.X - Cx, P.Y - Cy, 0.0); });
	}
}

void FHtsStructures::BuildPierBlock(const TArray<FHtsStrip>& Strips)
{
	PierHash.Reset();
	for (int32 i = 0; i < Strips.Num(); ++i)
	{
		const FHtsStrip& St = Strips[i];
		if (St.P.Num() < 2 || (St.Road && St.Road->bTunnel)) continue;
		for (double T = 0.0; T <= St.Length + 1e-6; T += 3.0)
		{
			int32 K = 1;
			while (K < St.S.Num() - 1 && St.S[K] < T) ++K;
			const double U = (T - St.S[K - 1]) / FMath::Max(St.S[K] - St.S[K - 1], 1e-9);
			const FVector3d P = St.P[K - 1] + (St.P[K] - St.P[K - 1]) * FMath::Clamp(U, 0.0, 1.0);
			PierHash.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / 24.0), FMath::FloorToInt(P.Y / 24.0))).Add({ i, P.X, P.Y, St.Half });
		}
	}
}

bool FHtsStructures::PierBlocked(int32 StripIndex, double X, double Y, double Margin) const
{
	const int32 Gi = FMath::FloorToInt(X / 24.0), Gj = FMath::FloorToInt(Y / 24.0);
	for (int32 di = -1; di <= 1; ++di) for (int32 dj = -1; dj <= 1; ++dj)
	{
		const TArray<FSample>* Cell = PierHash.Find(FIntPoint(Gi + di, Gj + dj));
		if (!Cell) continue;
		for (const FSample& S : *Cell) { if (S.Strip != StripIndex && FMath::Sqrt(FMath::Square(S.X - X) + FMath::Square(S.Y - Y)) < S.Half + Margin) return true; }
	}
	return false;
}

int32 FHtsStructures::AddBridge(FHtsMeshCells& Cells, const FHtsStrip& St, int32 StripIndex, const FHtsHeightField* Ground) const
{
	const int32 N = St.Stations();
	const int32 Nc = St.Columns();
	if (N < 2 || Nc < 3) return 0;
	const FIntPoint Key = Cells.KeyOf(St.P[N / 2].X, St.P[N / 2].Y);
	const double Fas = St.Skirt;
	int32 NTri = 0;
	auto NearestC = [&St](const FVector3d& Pt) -> const FVector3d&
	{
		int32 Best = 0; double BestD = 1e30;
		for (int32 k = 0; k < St.P.Num(); ++k) { const double D = FMath::Square(St.P[k].X - Pt.X) + FMath::Square(St.P[k].Y - Pt.Y); if (D < BestD) { BestD = D; Best = k; } }
		return St.P[Best];
	};
	const FVector3d Up(0, 0, 1), Down(0, 0, -1);
	// underside: left edge bottom -> centre -> right edge bottom, facing down
	{
		TArray<TArray<FVector3d>> Rows;
		for (int32 i = 0; i < N; ++i) Rows.Add({ St.Vert(i, 0) - FVector3d(0, 0, Fas), St.Vert(i, Nc / 2) - FVector3d(0, 0, Fas), St.Vert(i, Nc - 1) - FVector3d(0, 0, Fas) });
		NTri += Oriented(Cells, Key, Rows, StructColor, [&](const FVector3d&) { return Down; });
	}
	// parapet rails on both sides: inner face, top, outer face
	for (int32 Col : { 0, Nc - 1 })
	{
		TArray<TArray<FVector3d>> Inner, Top, Outer;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector3d E = St.Vert(i, Col), C = St.Vert(i, Nc / 2);
			FVector2d Lat(E.X - C.X, E.Y - C.Y);
			const FVector2d U = Lat / FMath::Max(Lat.Size(), 1e-9);
			const double Inset = 0.10;
			const FVector3d A(E.X - U.X * (RailT + Inset), E.Y - U.Y * (RailT + Inset), E.Z);
			const FVector3d Bq(A.X, A.Y, E.Z + RailH);
			const FVector3d C2(E.X - U.X * Inset, E.Y - U.Y * Inset, E.Z + RailH);
			const FVector3d D(C2.X, C2.Y, E.Z);
			Inner.Add({ A, Bq }); Top.Add({ Bq, C2 }); Outer.Add({ C2, D });
		}
		NTri += Oriented(Cells, Key, Inner, FColor(60, 30, 0, 255), [&](const FVector3d& Pt) { const FVector3d& C = NearestC(Pt); return FVector3d(C.X - Pt.X, C.Y - Pt.Y, 0.0); });
		NTri += Oriented(Cells, Key, Top, FColor(60, 20, 0, 255), [&](const FVector3d&) { return Up; });
		NTri += Oriented(Cells, Key, Outer, FColor(60, 30, 0, 255), [&](const FVector3d& Pt) { const FVector3d& C = NearestC(Pt); return FVector3d(Pt.X - C.X, Pt.Y - C.Y, 0.0); });
	}
	// piers and abutments
	const double L = St.Length;
	const double Width = FVector2d::Distance(FVector2d(St.Vert(0, Nc - 1).X, St.Vert(0, Nc - 1).Y), FVector2d(St.Vert(0, 0).X, St.Vert(0, 0).Y));
	auto AtS = [&St, N](double Sv, FVector3d& OutP, FVector2d& OutT)
	{
		int32 I = 1;
		while (I < N - 1 && St.S[I] < Sv) ++I;
		const double T = (Sv - St.S[I - 1]) / FMath::Max(St.S[I] - St.S[I - 1], 1e-9);
		OutP = St.P[I - 1] + (St.P[I] - St.P[I - 1]) * T;
		FVector2d Tt = St.T[I - 1] * (1.0 - T) + St.T[I] * T;
		OutT = Tt / FMath::Max(Tt.Size(), 1e-9);
	};
	const bool bGround = Ground && Ground->IsValid();
	for (double Sv = PierSpacingM; Sv < L - 4.0; Sv += PierSpacingM)
	{
		FVector3d P; FVector2d Tt;
		AtS(Sv, P, Tt);
		const double Zg = bGround ? Ground->At(P.X, P.Y) : P.Z - 20.0;
		const double Zb = P.Z - Fas;
		if (Zb - Zg < 2.5) continue;
		if (PierBlocked(StripIndex, P.X, P.Y)) continue;                         // a road runs under the deck here
		const FVector2d Ln(-Tt.Y, Tt.X);
		NTri += Box(Cells, Key, P.X, P.Y, Zb - 0.6, Zg - 0.4, 0.7, FMath::Min(Width * 0.35, 2.2), Tt, Ln, StructColor);                       // the column
		NTri += Box(Cells, Key, P.X, P.Y, Zb, Zb - 0.6, 0.9, Width * 0.5 + 0.2, Tt, Ln, FColor(130, 40, 0, 255));                           // the cap beam under the deck
	}
	for (const TPair<double, double>& End : { TPair<double, double>(0.0, 1.0), TPair<double, double>(L, -1.0) })
	{
		FVector3d P; FVector2d Tt;
		AtS(End.Key, P, Tt);
		const double Zg = bGround ? Ground->At(P.X, P.Y) : P.Z - 2.0;
		const double Zb = P.Z - Fas;
		const FVector2d Ln(-Tt.Y, Tt.X);
		NTri += Box(Cells, Key, P.X + Tt.X * End.Value * 0.7, P.Y + Tt.Y * End.Value * 0.7, Zb, FMath::Min(Zg, Zb - 0.8) - 0.5, 0.7, Width * 0.5 + 0.3, Tt, Ln, FColor(120, 40, 0, 255));
	}
	return NTri;
}

int32 FHtsStructures::AddTunnel(FHtsMeshCells& Cells, const FHtsStrip& St) const
{
	const int32 N = St.Stations();
	const int32 Nc = St.Columns();
	if (N < 2 || Nc < 3) return 0;
	const double W = St.Half + 0.5;                                              // half width of the tube
	int32 NTri = 0;
	TArray<double> Arch;
	for (int32 k = 0; k < 13; ++k) Arch.Add(PI * (1.0 - k / 12.0));
	auto Ring = [&](int32 I, double Grow) -> TArray<FVector3d>
	{
		const FVector3d C = St.Vert(I, Nc / 2);
		FVector2d L(St.Vert(I, Nc - 1).X - St.Vert(I, 0).X, St.Vert(I, Nc - 1).Y - St.Vert(I, 0).Y);
		L /= FMath::Max(L.Size(), 1e-9);
		TArray<TPair<double, double>> Pts;
		Pts.Add({ -(W + Grow), 0.0 }); Pts.Add({ -(W + Grow), TunnelWallH });
		for (int32 k = 1; k + 1 < Arch.Num(); ++k) Pts.Add({ FMath::Cos(Arch[k]) * (W + Grow), TunnelWallH + FMath::Sin(Arch[k]) * (TunnelArchH + Grow) });
		Pts.Add({ W + Grow, TunnelWallH }); Pts.Add({ W + Grow, 0.0 });
		TArray<FVector3d> Out;
		for (const TPair<double, double>& P : Pts) Out.Add(FVector3d(C.X + L.X * P.Key, C.Y + L.Y * P.Key, C.Z - 0.05 + P.Value));
		return Out;
	};
	TArray<TArray<FVector3d>> Rows;
	for (int32 i = 0; i < N; ++i) Rows.Add(Ring(i, 0.0));
	const FIntPoint Key = Cells.KeyOf(St.P[N / 2].X, St.P[N / 2].Y);
	auto TowardAxis = [&St](const FVector3d& Pt) -> FVector3d
	{
		int32 Best = 0; double BestD = 1e30;
		for (int32 k = 0; k < St.P.Num(); ++k) { const double D = FMath::Square(St.P[k].X - Pt.X) + FMath::Square(St.P[k].Y - Pt.Y); if (D < BestD) { BestD = D; Best = k; } }
		const FVector3d& C = St.P[Best];
		return FVector3d(C.X - Pt.X, C.Y - Pt.Y, C.Z + 2.2 - Pt.Z);
	};
	NTri += Oriented(Cells, Key, Rows, FColor(70, 60, 0, 255), TowardAxis);
	auto Headwall = [&](int32 I) -> TArray<FVector3d>
	{
		const FVector3d C = St.Vert(I, Nc / 2);
		FVector2d L(St.Vert(I, Nc - 1).X - St.Vert(I, 0).X, St.Vert(I, Nc - 1).Y - St.Vert(I, 0).Y);
		L /= FMath::Max(L.Size(), 1e-9);
		const double Wo = W + PortalSideM, Ho = TunnelWallH + TunnelArchH + PortalTopM, Hb = -0.9;
		TArray<TPair<double, double>> Pts;
		Pts.Add({ -W, 0.0 }); Pts.Add({ -W, TunnelWallH });
		for (int32 k = 1; k + 1 < Arch.Num(); ++k) Pts.Add({ FMath::Cos(Arch[k]) * W, TunnelWallH + FMath::Sin(Arch[k]) * TunnelArchH });
		Pts.Add({ W, TunnelWallH }); Pts.Add({ W, 0.0 });
		TArray<FVector3d> Out;
		for (const TPair<double, double>& P : Pts)
		{
			const double Du = P.Key, Dh = P.Value - TunnelWallH;
			double U = P.Key, H = P.Value;
			if (FMath::Abs(Du) >= 1e-6 || FMath::Abs(Dh) >= 1e-6)
			{
				double Ts = 1e30;
				if (Du > 1e-9) Ts = FMath::Min(Ts, Wo / Du);
				if (Du < -1e-9) Ts = FMath::Min(Ts, -Wo / Du);
				if (Dh > 1e-9) Ts = FMath::Min(Ts, (Ho - TunnelWallH) / Dh);
				if (Dh < -1e-9) Ts = FMath::Min(Ts, (Hb - TunnelWallH) / Dh);
				U = Du * Ts; H = TunnelWallH + Dh * Ts;
			}
			Out.Add(FVector3d(C.X + L.X * U, C.Y + L.Y * U, C.Z - 0.05 + H));
		}
		return Out;
	};
	for (const TPair<int32, double>& End : { TPair<int32, double>(0, -1.0), TPair<int32, double>(N - 1, 1.0) })
	{
		const FVector2d T = St.T[End.Key];
		const FVector3d Want(T.X * End.Value, T.Y * End.Value, 0.0);
		NTri += Oriented(Cells, Key, { Ring(End.Key, 0.0), Headwall(End.Key) }, FColor(140, 40, 0, 255), [Want](const FVector3d&) { return Want; });
	}
	return NTri;
}
