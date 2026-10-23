#include "HtsStructures.h"

namespace
{
	constexpr double PierSpacingM = 14.0;
	constexpr double RailH = 0.95;
	constexpr double RailT = 0.28;
	constexpr double TunnelWallH = 2.0;
	constexpr double TunnelArchH = 3.4;
	constexpr double HeadSideM = 1.7;                     // the headwall reaches this far beside the tube
	constexpr double HeadTopM = 1.2;                      // ... and this far over the crown
	constexpr double HeadDepthM = 2.6;                    // it is this thick: it sits in the hill
	constexpr double FrameM = 0.6;                        // the frame round the opening
	constexpr double FrameProudM = 0.35;
	constexpr double WingLenM = 7.0;                      // wing walls along the cutting
	constexpr double WingThickM = 0.45;
	constexpr double PortalSearchM = 10.0;                // how far out the headwall is looked for: where the ground comes down to the road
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
					const bool bFlip = FVector3d::DotProduct(Nn, Want) < 0.0;
					if (bFlip) Swap(Tri.Y, Tri.Z);
					B.Tris.Add(Tri);
					const FVector3d Nf = bFlip ? -Nn : Nn;                          // the normal of the triangle as it is wound now: it looks where Want looks (a flipped triangle with its old normal was lit from the wrong side: black wing walls)
					for (int32 v : { T[0], T[1], T[2] })
					{
						B.N[v] += FVector3f(static_cast<float>(Nf.X), static_cast<float>(Nf.Y), static_cast<float>(Nf.Z));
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

int32 FHtsStructures::AddBridge(FHtsMeshCells& Cells, const FHtsStrip& St, int32 StripIndex, const FHtsHeightField* Ground, bool bContinuesAtStart, bool bContinuesAtEnd) const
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
		if (End.Key == 0.0 ? bContinuesAtStart : bContinuesAtEnd) continue;                  // the deck goes on over the road there: an abutment would stand in whatever lies under the node
		FVector3d P; FVector2d Tt;
		AtS(End.Key, P, Tt);
		const double Zg = bGround ? Ground->At(P.X, P.Y) : P.Z - 2.0;
		const double Zb = P.Z - Fas;
		const FVector2d Ln(-Tt.Y, Tt.X);
		NTri += Box(Cells, Key, P.X + Tt.X * End.Value * 0.7, P.Y + Tt.Y * End.Value * 0.7, Zb, FMath::Min(Zg, Zb - 0.8) - 0.5, 0.7, Width * 0.5 + 0.3, Tt, Ln, FColor(120, 40, 0, 255));
	}
	return NTri;
}

int32 FHtsStructures::AddTunnel(FHtsMeshCells& Cells, const FHtsStrip& St, int32 StripIndex, const FHtsHeightField* Ground, FHtsTunnelStats* Stats, bool bClosedStart, bool bClosedEnd) const
{
	const int32 N = St.Stations();
	const int32 Nc = St.Columns();
	if (N < 2 || Nc < 3) return 0;
	const double W = St.Half + 0.5;                                              // half width of the tube
	int32 NTri = 0;
	TArray<double> Arch;
	for (int32 k = 0; k < 13; ++k) Arch.Add(PI * (1.0 - k / 12.0));
	const FIntPoint Key = Cells.KeyOf(St.P[N / 2].X, St.P[N / 2].Y);

	// (lateral, height) of the tube section from the left foot over the arch to the right foot; a larger Half is the same section grown (the frame around the opening)
	auto Profile = [&](double Half) -> TArray<TPair<double, double>>
	{
		TArray<TPair<double, double>> Pts;
		Pts.Add({ -Half, 0.0 }); Pts.Add({ -Half, TunnelWallH });
		for (int32 k = 1; k + 1 < Arch.Num(); ++k) Pts.Add({ FMath::Cos(Arch[k]) * Half, TunnelWallH + FMath::Sin(Arch[k]) * (TunnelArchH + (Half - W)) });
		Pts.Add({ Half, TunnelWallH }); Pts.Add({ Half, 0.0 });
		return Pts;
	};
	auto RingAt = [&](const FVector3d& Ctr, const FVector2d& L) -> TArray<FVector3d>
	{
		TArray<FVector3d> Out;
		for (const TPair<double, double>& P : Profile(W)) Out.Add(FVector3d(Ctr.X + L.X * P.Key, Ctr.Y + L.Y * P.Key, Ctr.Z - 0.05 + P.Value));
		return Out;
	};
	auto LatAt = [&](int32 I) -> FVector2d
	{
		FVector2d L(St.Vert(I, Nc - 1).X - St.Vert(I, 0).X, St.Vert(I, Nc - 1).Y - St.Vert(I, 0).Y);
		return L / FMath::Max(L.Size(), 1e-9);
	};

	// the two portals: where the hill face is. The carve keeps the hill over the tunnel and the approach road cuts it back to the portal, so the face leans over the first metres
	// of the road; the headwall stands where the ground comes down to the road (the tube is extended out to it) so that it is never buried in the face.
	struct FEnd { FVector3d C; FVector2d L, Out; double Grade = 0.0, Off = 0.0; };
	FEnd Ends[2];
	for (int32 e = 0; e < 2; ++e)
	{
		FEnd& E = Ends[e];
		const int32 Row = e == 0 ? 0 : N - 1, Nx = e == 0 ? 1 : N - 2;
		E.C = St.Vert(Row, Nc / 2);
		E.L = LatAt(Row);
		E.Out = e == 0 ? -St.T[Row] : St.T[Row];
		const FVector3d Cn = St.Vert(Nx, Nc / 2);
		const double Dn = FMath::Max(FVector2d::Distance(FVector2d(E.C.X, E.C.Y), FVector2d(Cn.X, Cn.Y)), 0.1);
		E.Grade = FMath::Clamp((E.C.Z - Cn.Z) / Dn, -0.12, 0.12);                 // height gained per metre going out of the tunnel
		if (Ground && Ground->IsValid() && !(e == 0 ? bClosedStart : bClosedEnd))
		{
			for (double S = 0.0; S <= PortalSearchM + 1e-9; S += 0.5)
			{
				if (Ground->At(E.C.X + E.Out.X * S, E.C.Y + E.Out.Y * S) - (E.C.Z + E.Grade * S) <= 1.2) { E.Off = S + 0.4; break; }
			}
		}
	}

	// the tube: rows along the road, extended to the headwalls
	TArray<TArray<FVector3d>> Rows;
	{
		const FEnd& E = Ends[0];
		const int32 Seg = FMath::Max(1, FMath::CeilToInt(E.Off / 1.5));
		if (E.Off > 0.05) { for (int32 j = Seg; j >= 1; --j) { const double S = E.Off * j / Seg; Rows.Add(RingAt(FVector3d(E.C.X + E.Out.X * S, E.C.Y + E.Out.Y * S, E.C.Z + E.Grade * S), E.L)); } }
	}
	for (int32 i = 0; i < N; ++i) Rows.Add(RingAt(St.Vert(i, Nc / 2), LatAt(i)));
	{
		const FEnd& E = Ends[1];
		const int32 Seg = FMath::Max(1, FMath::CeilToInt(E.Off / 1.5));
		if (E.Off > 0.05) { for (int32 j = 1; j <= Seg; ++j) { const double S = E.Off * j / Seg; Rows.Add(RingAt(FVector3d(E.C.X + E.Out.X * S, E.C.Y + E.Out.Y * S, E.C.Z + E.Grade * S), E.L)); } }
	}
	auto TowardAxis = [&St](const FVector3d& Pt) -> FVector3d
	{
		int32 Best = 0; double BestD = 1e30;
		for (int32 k = 0; k < St.P.Num(); ++k) { const double D = FMath::Square(St.P[k].X - Pt.X) + FMath::Square(St.P[k].Y - Pt.Y); if (D < BestD) { BestD = D; Best = k; } }
		const FVector3d& C = St.P[Best];
		FVector3d V(C.X - Pt.X, C.Y - Pt.Y, C.Z + 2.2 - Pt.Z);
		const FVector3d Tn(St.T[Best].X, St.T[Best].Y, 0.0);
		V -= Tn * FVector3d::DotProduct(V, Tn);                                    // inward across the tube only: along the axis the nearest point jumps and two neighbouring triangles would look opposite ways
		return V;
	};
	NTri += Oriented(Cells, Key, Rows, FColor(70, 60, 0, 255), TowardAxis);

	// a closed end: no road leads out of it, so no portal stands in the open - the tube ends in a wall inside the hill (the carve keeps the hill over the whole end)
	for (int32 e = 0; e < 2; ++e)
	{
		if (!(e == 0 ? bClosedStart : bClosedEnd)) continue;
		const FEnd& E = Ends[e];
		const int32 Row = e == 0 ? 0 : N - 1;
		const TArray<FVector3d> Ring = RingAt(St.Vert(Row, Nc / 2), LatAt(Row));
		FVector3d Sum = FVector3d::ZeroVector;
		for (const FVector3d& P : Ring) Sum += P;
		TArray<FVector3d> Fan;
		Fan.Init(Sum / FMath::Max(Ring.Num(), 1), Ring.Num());
		const FVector3d Into(-E.Out.X, -E.Out.Y, 0.0);
		NTri += Oriented(Cells, Key, { Ring, Fan }, FColor(70, 60, 0, 255), [Into](const FVector3d&) { return Into; });
		if (Stats) ++Stats->ClosedEnds;
	}

	// the portals: a headwall with the arch opening, thick enough to sit in the hill, a frame round the opening, wing walls that follow the cutting
	const double Wo = W + HeadSideM, Ho = TunnelWallH + TunnelArchH + HeadTopM, Hb = -1.2;
	for (int32 e = 0; e < 2; ++e)
	{
		if (e == 0 ? bClosedStart : bClosedEnd) continue;                              // closed: the wall above is all there is
		const FEnd& E = Ends[e];
		const FVector3d Cp(E.C.X + E.Out.X * E.Off, E.C.Y + E.Out.Y * E.Off, E.C.Z + E.Grade * E.Off);
		const FVector3d Want(E.Out.X, E.Out.Y, 0.0);
		if (Stats) ++Stats->Portals;
		// the face stands square to the road: its lateral axis is the horizontal perpendicular of the direction out of the hill (the last row of the strip can be skewed by a junction next to it)
		FVector2d Lp(-E.Out.Y, E.Out.X);
		if (FVector2d::DotProduct(Lp, E.L) < 0.0) Lp = -Lp;
		Lp /= FMath::Max(Lp.Size(), 1e-9);
		// a point of the portal: lateral U, height H over the road, Back metres into the hill (negative: in front of the face)
		auto Pt = [&](double U, double H, double Back) -> FVector3d { return FVector3d(Cp.X + Lp.X * U - E.Out.X * Back, Cp.Y + Lp.Y * U - E.Out.Y * Back, Cp.Z - 0.05 + H); };
		const TArray<TPair<double, double>> Opening = Profile(W);
		TArray<FVector3d> InF, OutF, OutB;
		for (const TPair<double, double>& P : Opening)
		{
			const double Du = P.Key, Dh = P.Value - TunnelWallH;
			double U = P.Key, H = P.Value;
			if (FMath::Abs(Du) >= 1e-6 || FMath::Abs(Dh) >= 1e-6)
			{
				double Ts = 1e30;                                                    // the point pushed from the middle of the arch onto the box
				if (Du > 1e-9) Ts = FMath::Min(Ts, Wo / Du);
				if (Du < -1e-9) Ts = FMath::Min(Ts, -Wo / Du);
				if (Dh > 1e-9) Ts = FMath::Min(Ts, (Ho - TunnelWallH) / Dh);
				if (Dh < -1e-9) Ts = FMath::Min(Ts, (Hb - TunnelWallH) / Dh);
				U = Du * Ts; H = TunnelWallH + Dh * Ts;
			}
			InF.Add(Pt(P.Key, P.Value, 0.0)); OutF.Add(Pt(U, H, 0.0)); OutB.Add(Pt(U, H, HeadDepthM));
		}
		NTri += Oriented(Cells, Key, { InF, OutF }, FColor(140, 40, 0, 255), [Want](const FVector3d&) { return Want; });                         // the face
		const FVector3d Mid = Pt(0.0, TunnelWallH, 0.0);
		NTri += Oriented(Cells, Key, { OutF, OutB }, FColor(120, 40, 0, 255), [Mid](const FVector3d& Q) { return Q - Mid; });                     // its thickness: top and sides
		// the frame: a ring that stands proud of the face
		const TArray<TPair<double, double>> Grown = Profile(W + FrameM);
		TArray<FVector3d> FrIn, FrOut, FrBase;
		for (int32 k = 0; k < Opening.Num(); ++k)
		{
			FrIn.Add(Pt(Opening[k].Key, Opening[k].Value, -FrameProudM)); FrOut.Add(Pt(Grown[k].Key, Grown[k].Value, -FrameProudM)); FrBase.Add(Pt(Grown[k].Key, Grown[k].Value, 0.0));
		}
		NTri += Oriented(Cells, Key, { FrIn, FrOut }, FColor(150, 40, 0, 255), [Want](const FVector3d&) { return Want; });
		const FVector3d Centre = Pt(0.0, TunnelWallH, 0.0);
		NTri += Oriented(Cells, Key, { FrOut, FrBase }, FColor(130, 40, 0, 255), [Centre](const FVector3d& Q) { return Q - Centre; });
		// wing walls: retaining walls beside the headwall, flush with its sides, along the cutting. Their top never rises above the ground at their outer face (the wall only turns the foot of the
		// slope into a vertical face: no fins in the air), it only ever falls away from the headwall (no saw teeth), and a wall ends where the ground is down to the road or where the road beyond the
		// portal bends into its way (checked against the centre lines of every other road).
		for (const double Sgn : { -1.0, 1.0 })
		{
			const double Ui = Sgn * Wo, Uo = Sgn * (Wo + WingThickM);
			const int32 Steps = FMath::CeilToInt(WingLenM);
			TArray<FVector3d> PIn, POut;
			TArray<double> Zr, Hs;
			bool bBlocked = false;
			for (int32 j = 0; j <= Steps; ++j)
			{
				const double Along = WingLenM * j / Steps;
				const FVector3d Pi = Pt(Ui, 0.0, -Along), Po = Pt(Uo, 0.0, -Along);
				if (j > 0 && PierBlocked(StripIndex, Pi.X, Pi.Y, 0.5)) { bBlocked = true; break; }
				const double Z = Cp.Z + E.Grade * Along;
				PIn.Add(Pi); POut.Add(Po); Zr.Add(Z);
				Hs.Add(Ground && Ground->IsValid() ? FMath::Clamp(Ground->At(Po.X, Po.Y) - Z - 0.05, 0.0, Ho) : Ho * (1.0 - Along / WingLenM));
			}
			// smooth, then only ever falling; the wall stops where it is lower than 0.3 m
			TArray<double> Hm;
			double Prev = Ho;
			for (int32 j = 0; j < Hs.Num(); ++j)
			{
				const double A = Hs[FMath::Max(j - 1, 0)], B = Hs[j], C = Hs[FMath::Min(j + 1, Hs.Num() - 1)];
				Prev = FMath::Min(Prev, 0.25 * A + 0.5 * B + 0.25 * C);
				Hm.Add(Prev);
			}
			int32 Cnt = 0;
			while (Cnt < Hm.Num() && Hm[Cnt] >= 0.3) ++Cnt;
			if (Cnt < 2) { if (Stats) ++Stats->WingsDropped; continue; }
			if (Stats && (bBlocked || Cnt < Hm.Num())) ++Stats->WingsShortened;
			TArray<FVector3d> Bot, Top, BotO, TopO, Line;
			for (int32 j = 0; j < Cnt; ++j)
			{
				Bot.Add(FVector3d(PIn[j].X, PIn[j].Y, Zr[j] - 1.0)); Top.Add(FVector3d(PIn[j].X, PIn[j].Y, Zr[j] + Hm[j]));
				BotO.Add(FVector3d(POut[j].X, POut[j].Y, Zr[j] - 1.0)); TopO.Add(FVector3d(POut[j].X, POut[j].Y, Zr[j] + Hm[j]));
				Line.Add(FVector3d(PIn[j].X, PIn[j].Y, Zr[j]));
			}
			const FVector3d Side(Lp.X * Sgn, Lp.Y * Sgn, 0.0);
			NTri += Oriented(Cells, Key, { Bot, Top }, FColor(110, 40, 0, 255), [Side](const FVector3d&) { return -Side; });                       // the face toward the road
			NTri += Oriented(Cells, Key, { Top, TopO }, FColor(110, 40, 0, 255), [](const FVector3d&) { return FVector3d(0, 0, 1); });             // the top
			NTri += Oriented(Cells, Key, { { Bot[Cnt - 1], BotO[Cnt - 1] }, { Top[Cnt - 1], TopO[Cnt - 1] } }, FColor(110, 40, 0, 255), [Want](const FVector3d&) { return Want; });   // the end
			if (Stats) { ++Stats->WingWalls; Stats->WingLines.Add(MoveTemp(Line)); }
		}
	}
	return NTri;
}
