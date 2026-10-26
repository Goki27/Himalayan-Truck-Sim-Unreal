#include "HtsEnvGen.h"

#include "HtsEnvCommon.h"
#include "HtsEnvJson.h"
#include "Misc/FileHelper.h"

// the results must be the ones of numpy: every float operation rounds as written (the engine builds with /fp:fast, which reorders sums and fuses multiplications)
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

/** Forest and rocks: C++ port of Tools/kumaon/build_forest.py and build_rocks.py. Cells hash their own coordinates, so a re-run gives the same forest and the bands of a run join without seams. */

void HtsEnv::Thin(int32 Rows, int32 Cols, const TArray<uint8>& Acc, const TArray<double>& X, const TArray<double>& Y, const TArray<double>& Rad, const TArray<double>& Pri, TArray<uint8>& Kept)
{
	const int32 Nn = Rows * Cols;
	TArray<uint8> Alive = Acc, Win;
	Kept.Init(0, Nn);
	Win.SetNumUninitialized(Nn);
	auto Conflict = [&](int32 I, int32 N) { const double Dx = X[I] - X[N], Dy = Y[I] - Y[N], Rs = Rad[I] + Rad[N]; return Dx * Dx + Dy * Dy < Rs * Rs; };
	for (int32 Round = 0; Round < 40; ++Round)
	{
		bool bAny = false;
		for (int32 I = 0; I < Nn && !bAny; ++I) bAny = Alive[I] != 0;
		if (!bAny) break;
		for (int32 R = 0; R < Rows; ++R)                                              // a tree wins when no live neighbour of higher priority has a crown that touches its own
		{
			for (int32 C = 0; C < Cols; ++C)
			{
				const int32 I = R * Cols + C;
				Win[I] = 0;
				if (!Alive[I]) continue;
				bool bBeaten = false;
				for (int32 Dy = -1; Dy <= 1 && !bBeaten; ++Dy)
				{
					for (int32 Dx = -1; Dx <= 1; ++Dx)
					{
						const int32 R2 = R + Dy, C2 = C + Dx;
						if ((Dy == 0 && Dx == 0) || R2 < 0 || R2 >= Rows || C2 < 0 || C2 >= Cols) continue;
						const int32 N = R2 * Cols + C2;
						if (Alive[N] && Pri[N] > Pri[I] && Conflict(I, N)) { bBeaten = true; break; }
					}
				}
				Win[I] = bBeaten ? 0 : 1;
			}
		}
		TArray<uint8> Next = Alive;
		for (int32 R = 0; R < Rows; ++R)
		{
			for (int32 C = 0; C < Cols; ++C)
			{
				const int32 I = R * Cols + C;
				if (!Alive[I]) continue;
				if (Win[I]) { Kept[I] = 1; Next[I] = 0; continue; }
				for (int32 Dy = -1; Dy <= 1; ++Dy)                                    // a tree whose crown touches a winner is gone
				{
					for (int32 Dx = -1; Dx <= 1; ++Dx)
					{
						const int32 R2 = R + Dy, C2 = C + Dx;
						if ((Dy == 0 && Dx == 0) || R2 < 0 || R2 >= Rows || C2 < 0 || C2 >= Cols) continue;
						const int32 N = R2 * Cols + C2;
						if (Win[N] && Conflict(I, N)) Next[I] = 0;
					}
				}
			}
		}
		Alive = MoveTemp(Next);
	}
}

void FHtsEnvInstances::Add(const FString& Mesh, double X, double Y, double Z, double Yaw, double S, double BlockM, double Half)
{
	const FIntPoint Key(static_cast<int32>(std::floor((X + Half) / BlockM)), static_cast<int32>(std::floor((Y + Half) / BlockM)));
	FHtsInstanceFile& F = Blocks.FindOrAdd(Key);
	int32 M = F.Names.Find(Mesh);
	if (M == INDEX_NONE) { M = F.Names.Add(Mesh); F.Stride.Add(7); F.Data.AddDefaulted(); }
	auto R2 = [](double V) { return std::nearbyint(V * 100.0) / 100.0; };
	F.Data[M].Append({ R2(X), R2(Y), R2(Z), R2(Yaw), R2(S), R2(S), R2(S) });
	PerMesh.FindOrAdd(Mesh) += 1;
	++Total;
}

bool FHtsEnvGen::SaveBlock(const FHtsInstanceFile& File, const FString& Path, FString& OutError)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	Put(B, "{");
	for (int32 M = 0; M < File.Names.Num(); ++M)
	{
		if (M) Put(B, ",");
		PutString(B, File.Names[M]); Put(B, ":[");
		const int32 St = FMath::Max(1, File.Stride[M]);
		for (int32 I = 0; I + St <= File.Data[M].Num(); I += St)
		{
			if (I) Put(B, ",");
			Put(B, "[");
			for (int32 K = 0; K < St; ++K) { if (K) Put(B, ","); PutRounded(B, File.Data[M][I + K], 2); }
			Put(B, "]");
		}
		Put(B, "]");
	}
	Put(B, "}");
	return HtsEnv::WriteBytes(Path, B, OutError);
}

namespace
{
	using namespace HtsEnv;

	/** A species table: name, weight, scale min, scale max. */
	struct FTable
	{
		TArray<FString> Names;
		TArray<double> W, Smin, Smax;
		void Add(const FString& N, double Wt, double A, double B) { Names.Add(N); W.Add(Wt); Smin.Add(A); Smax.Add(B); }
		/** The index of the cumulative weights that a uniform number falls in (the last one at most). */
		int32 Pick(double U) const
		{
			double Total = 0.0;
			for (double V : W) Total += V;
			Total = FMath::Max(Total, 1e-9);
			double Cum = 0.0;
			int32 Count = 0;
			for (int32 K = 0; K < W.Num(); ++K) { Cum += W[K]; if (U > Cum / Total) ++Count; }
			return FMath::Min(Count, W.Num() - 1);
		}
	};

	const FTable& Spruce() { static FTable T; if (!T.Names.Num()) { T.Add(TEXT("CO_Spruce_Full_01"), 3.0, 1.3, 2.3); T.Add(TEXT("CO_Spruce_Full_02"), 3.0, 1.3, 2.3); T.Add(TEXT("CO_Spruce_Full_03"), 3.0, 1.3, 2.3); T.Add(TEXT("CO_Spruce_Half_01"), 0.5, 1.3, 2.0); T.Add(TEXT("CO_Spruce_Half_02"), 0.5, 1.3, 2.0); } return T; }
	const FTable& Pine() { static FTable T; if (!T.Names.Num()) for (int32 I = 1; I <= 5; ++I) T.Add(FString::Printf(TEXT("CO_Pine_%02d"), I), 1.0, 1.5, 2.3); return T; }
	const FTable& Broad() { static FTable T; if (!T.Names.Num()) for (int32 I = 1; I <= 10; ++I) T.Add(FString::Printf(TEXT("BL_%02d"), I), 1.0, 0.8, 1.15); return T; }
	// the Himalayan conifers (Docs/ASSET_INVENTORY.md): nominal heights 26, 29, 32, 35 m and 26, 23, 20 m (built in Blender, Tools: claude_temp/trees), the scale range gives 23-40 m and 18-31 m
	const FTable& Deodar() { static FTable T; if (!T.Names.Num()) for (int32 I = 1; I <= 4; ++I) T.Add(FString::Printf(TEXT("CO_Deodar_%02d"), I), 1.0, 0.9, 1.15); return T; }
	const FTable& Hemlock() { static FTable T; if (!T.Names.Num()) for (int32 I = 1; I <= 3; ++I) T.Add(FString::Printf(TEXT("CO_Hemlock_%02d"), I), 1.0, 0.9, 1.2); return T; }

	/** Rock tables: name, weight, scale min, max, radius (m) and height (m) at scale 1. */
	struct FRock { const TCHAR* Name; double W, Smin, Smax, Radius, Height; };
	const FRock GBig[] = { { TEXT("RK_Cliff_01"), 1.0, 0.9, 1.5, 3.2, 6.4 }, { TEXT("RK_Cliff_02"), 1.0, 0.8, 1.3, 5.0, 5.8 }, { TEXT("RK_Cliff_03"), 1.0, 0.9, 1.5, 3.5, 6.9 },
		{ TEXT("RK_Large_01"), 1.4, 0.9, 1.7, 3.5, 2.9 }, { TEXT("RK_Large_02"), 1.4, 0.9, 1.6, 4.5, 4.7 }, { TEXT("RK_Large_03"), 1.4, 1.0, 2.0, 2.0, 1.7 }, { TEXT("RK_Large_04"), 1.4, 1.0, 1.8, 3.5, 2.5 } };
	const FRock GSmall[] = { { TEXT("RK_Med_01"), 1.0, 0.8, 2.6, 0.7, 0.7 }, { TEXT("RK_Med_02"), 1.0, 0.8, 2.6, 0.7, 0.6 }, { TEXT("RK_Med_03"), 1.0, 0.8, 2.4, 0.8, 0.9 }, { TEXT("RK_Med_04"), 1.0, 0.8, 2.6, 0.7, 0.7 },
		{ TEXT("RK_Group_01"), 0.8, 1.0, 2.4, 0.4, 0.2 }, { TEXT("RK_Group_02"), 0.8, 1.0, 2.4, 0.3, 0.1 } };

	template <int32 N>
	int32 PickRock(const FRock (&Table)[N], double U)
	{
		double Total = 0.0;
		for (const FRock& R : Table) Total += R.W;
		double Cum = 0.0;
		int32 Count = 0;
		for (const FRock& R : Table) { Cum += R.W; if (U > Cum / Total) ++Count; }
		return FMath::Min(Count, N - 1);
	}

	constexpr double SinkM = 0.20;                // the trunk base goes a little into the ground (landscape triangles against the exact height)
	constexpr double EdgeM = 24.0;                // nothing grows this close to the landscape border
	constexpr double CrownConM = 2.6, CrownBroM = 3.4;
	constexpr double Floor = 0.22, Full = 0.50;   // biome density (x clustering noise) below Floor: no tree; full stem density from Full up
	constexpr double SinkFrac = 0.22;             // share of a rock's height that goes into the ground
	constexpr double BuryMaxFrac = 0.8;           // a rock whose downhill edge would need it this deep in the ground (share of its height, at its middle) gives way to a taller one
	constexpr double RoadMarginM = 2.5;

	struct FChannels { TArray<uint8> R, G, B, A; };
	void Split(const FHtsEnvImage& Img, FChannels& Out)
	{
		const int32 Nn = Img.W * Img.H;
		Out.R.SetNumUninitialized(Nn); Out.G.SetNumUninitialized(Nn); Out.B.SetNumUninitialized(Nn); Out.A.SetNumUninitialized(Nn);
		for (int32 I = 0; I < Nn; ++I) { Out.R[I] = Img.Px[I * 4]; Out.G[I] = Img.Px[I * 4 + 1]; Out.B[I] = Img.Px[I * 4 + 2]; Out.A[I] = Img.Px[I * 4 + 3]; }
	}

	bool CheckHeights(const FHtsEnvTerrain& T, FString& Err)
	{
		const int64 Need = static_cast<int64>(T.Geo.LandscapeVerts) * T.Geo.LandscapeVerts;
		if (T.Carved.Num() != Need) { Err = FString::Printf(TEXT("the carved heights have %d values, a %d x %d landscape needs %lld"), T.Carved.Num(), T.Geo.LandscapeVerts, T.Geo.LandscapeVerts, Need); return false; }
		return true;
	}

	/** Height and slope (dz / dx) of the carved landscape at a game position, the way build_forest.py reads them (float32 bilinear on the vertices, a 5 m span for the slope). */
	struct FGround { double Z, Slope, Northness; };       // Northness: +1 where the slope faces north (z rises towards +y = south), -1 facing south, 0 on level ground
	FGround ReadGround(const FHtsEnvTerrain& T, double X, double Y)
	{
		const int32 Ls = T.Geo.LandscapeVerts;
		const double Corner = T.Geo.LandscapeCornerM(), Quad = T.Geo.LandscapeQuadM;
		const double Gx = (X - Corner) / Quad, Gy = (Y - Corner) / Quad;
		const uint16* D = T.Carved.GetData();
		auto Zat = [&](double U, double V) { return T.Z(Bilinear(D, Ls, Ls, U, V)); };
		FGround G;
		G.Z = Zat(Gx, Gy);
		const double Dzx = (Zat(Gx + 1.25, Gy) - Zat(Gx - 1.25, Gy)) / 5.0, Dzy = (Zat(Gx, Gy + 1.25) - Zat(Gx, Gy - 1.25)) / 5.0;
		G.Slope = std::hypot(Dzx, Dzy);
		G.Northness = G.Slope > 1e-9 ? FMath::Clamp(Dzy / G.Slope, -1.0, 1.0) : 0.0;
		return G;
	}
}

namespace
{
	/** Marks the texels within R metres of (X, Y) in the mask. */
	void StampDisc(TArray<uint8>& Mask, int32 Res, double Half, double Texel, double X, double Y, double Rm)
	{
		if (!FMath::IsFinite(X) || !FMath::IsFinite(Y) || !FMath::IsFinite(Rm) || Rm < 0.0) return;
		Rm = FMath::Min(Rm, 4.0 * Half);
		const double Tx = (X + Half) / Texel, Ty = (Y + Half) / Texel, Rt = Rm / Texel;
		const int32 X0 = FMath::Max(0, Trunc(Tx - Rt - 1)), X1 = FMath::Min(Res, Trunc(Tx + Rt + 2)), Y0 = FMath::Max(0, Trunc(Ty - Rt - 1)), Y1 = FMath::Min(Res, Trunc(Ty + Rt + 2));
		if (X1 <= X0 || Y1 <= Y0) return;
		for (int32 Yy = Y0; Yy < Y1; ++Yy)
			for (int32 Xx = X0; Xx < X1; ++Xx)
			{
				const double Dx = Xx + 0.5 - Tx, Dy = Yy + 0.5 - Ty;
				if (Dx * Dx + Dy * Dy <= Rt * Rt) Mask[Yy * Res + Xx] = 1;
			}
	}

	/** Scanline fill of a polygon (game metres). */
	void FillPolygon(TArray<uint8>& Mask, int32 Res, double Half, double Texel, const TArray<FVector2d>& P)
	{
		const int32 N = P.Num();
		TArray<double> Tx, Ty;
		double MinY = 1e300, MaxY = -1e300;
		for (const FVector2d& V : P)
		{
			if (!FMath::IsFinite(V.X) || !FMath::IsFinite(V.Y)) return;                  // a polygon with a point that is not a number is skipped whole
			Tx.Add((V.X + Half) / Texel); Ty.Add((V.Y + Half) / Texel);
			MinY = FMath::Min(MinY, Ty.Last()); MaxY = FMath::Max(MaxY, Ty.Last());
		}
		const int32 RowA = FMath::Max(0, static_cast<int32>(FMath::Clamp(MinY, -1e9, 1e9))), RowB = FMath::Min(Res, static_cast<int32>(FMath::Clamp(MaxY, -1e9, 1e9)) + 1);
		TArray<double> Xi;
		for (int32 Row = RowA; Row < RowB; ++Row)
		{
			const double Yc = Row + 0.5;
			Xi.Reset();
			for (int32 K = 0; K < N; ++K)
			{
				const int32 K2 = (K + 1) % N;
				const double Y1 = Ty[K], Y2 = Ty[K2];
				if ((Y1 <= Yc && Y2 > Yc) || (Y2 <= Yc && Y1 > Yc)) Xi.Add(Tx[K] + (Yc - Y1) * (Tx[K2] - Tx[K]) / (Y2 - Y1));
			}
			Xi.Sort();
			for (int32 K = 0; K + 1 < Xi.Num(); K += 2)
			{
				const int32 A = FMath::Max(0, static_cast<int32>(FMath::Clamp(Xi[K], -1e9, 1e9))), B = FMath::Min(Res, static_cast<int32>(FMath::Clamp(Xi[K + 1], -1e9, 1e9)) + 1);
				for (int32 C = A; C < B; ++C) Mask[Row * Res + C] = 1;
			}
		}
	}
}

void FHtsEnvGen::BlockedMask(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, TArray<uint8>& Mask)
{
	const int32 Res = L.Res;
	const double Half = T.Geo.LandscapeExtentM() * 0.5, Texel = 2.0 * Half / Res;
	Mask.Init(0, Res * Res);
	for (const TArray<FVector4d>& Pts : L.Rivers)                                       // rivers with their banks
	{
		for (int32 I = 0; I + 1 < Pts.Num(); ++I)
		{
			const FVector4d &A = Pts[I], &B = Pts[I + 1];
			if (!SaneSegment(A.X, A.Y, B.X, B.Y)) continue;
			const int32 N = FMath::Max(1, Trunc(std::hypot(B.X - A.X, B.Y - A.Y) / (Texel * 0.8)));
			for (int32 K = 0; K < N; ++K)
			{
				const double Tt = K * (1.0 / N);
				StampDisc(Mask, Res, Half, Texel, A.X + Tt * (B.X - A.X), A.Y + Tt * (B.Y - A.Y), 0.5 * (A.W + Tt * (B.W - A.W)) + 3.5);
			}
		}
	}
	for (const TArray<FVector2d>& Lake : L.Lakes) if (Lake.Num() >= 3) FillPolygon(Mask, Res, Half, Texel, Lake);
	if (L.bHasLakes)                                                                    // the shore: one texel wider (np.roll: the edges wrap round)
	{
		TArray<uint8> Grown = Mask;
		for (int32 R = 0; R < Res; ++R)
			for (int32 C = 0; C < Res; ++C)
				if (Mask[R * Res + C])
				{
					Grown[((R + 1) % Res) * Res + C] = 1; Grown[((R + Res - 1) % Res) * Res + C] = 1;
					Grown[R * Res + (C + 1) % Res] = 1; Grown[R * Res + (C + Res - 1) % Res] = 1;
				}
		Mask = MoveTemp(Grown);
	}
	for (const FVector2d& H : L.Houses) StampDisc(Mask, Res, Half, Texel, H.X, H.Y, 7.0);
	for (const FHtsEnvLandmark& M : L.Landmarks) StampDisc(Mask, Res, Half, Texel, M.X, M.Y, M.R + 8.0);
}

bool FHtsEnvGen::Forest(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, const FHtsEnvImage& Biome, const FHtsForestOptions& Opt, FHtsEnvInstances& Out, FString& Err)
{
	const int32 Res = L.Res;
	if (!CheckHeights(T, Err)) return false;
	if (Biome.W != Res || Biome.H != Res || Biome.C != 4) { Err = FString::Printf(TEXT("the biome texture is %d x %d x %d, expected %d x %d x 4"), Biome.W, Biome.H, Biome.C, Res, Res); return false; }
	if (Res < 8 || Res > 16384) { Err = FString::Printf(TEXT("forest: a %d texel texture is outside 8 .. 16384"), Res); return false; }
	if (Opt.CellM < 1.0 || Opt.BandRows < 1 || Opt.BlockM < 1.0) { Err = TEXT("forest: the cell must be at least 1 m, a block at least 1 m and a band at least 1 row"); return false; }
	const double Half = T.Geo.LandscapeExtentM() * 0.5, Texel = 2.0 * Half / Res, S = Opt.CellM, Jit = 0.34;
	FChannels Bio;
	Split(Biome, Bio);
	TArray<uint8> Blocked;
	BlockedMask(T, L, Blocked);
	const int32 N = static_cast<int32>(std::ceil(2.0 * Half / S));
	const double PCon = Opt.ConiferPerHa * S * S / 10000.0 * 1.15, PBro = Opt.BroadleafPerHa * S * S / 10000.0 * 1.15;      // +15 %: the overlap thinning takes about that much back
	const int32 HRes = Res / 4;
	Out.Hist.Init(0, HRes * HRes * 2);
	for (int32 R0 = 0; R0 < N; R0 += Opt.BandRows)
	{
		const int32 R1 = FMath::Min(N, R0 + Opt.BandRows), RR0 = FMath::Max(0, R0 - 2), RR1 = FMath::Min(N, R1 + 2), Rows = RR1 - RR0, Nn = Rows * N;
		TArray<double> X, Y, Rad, Pri;
		TArray<uint8> Acc, IsCon, Kept;
		X.SetNumUninitialized(Nn); Y.SetNumUninitialized(Nn); Rad.SetNumUninitialized(Nn); Pri.SetNumUninitialized(Nn);
		Acc.Init(0, Nn); IsCon.Init(0, Nn);
		TArray<double> Ground, North;
		Ground.Init(0.0, Nn); North.Init(0.0, Nn);
		for (int32 J = RR0; J < RR1; ++J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const int32 K = (J - RR0) * N + I;
				X[K] = -Half + (I + 0.5 + (HRand(I, J, 1) - 0.5) * 2.0 * Jit) * S;
				Y[K] = -Half + (J + 0.5 + (HRand(I, J, 2) - 0.5) * 2.0 * Jit) * S;
				const bool bInside = FMath::Abs(X[K]) < Half - EdgeM && FMath::Abs(Y[K]) < Half - EdgeM;
				const double Tu = (X[K] + Half) / Texel - 0.5, Tv = (Y[K] + Half) / Texel - 0.5;
				const int32 Iu = FMath::Clamp(RoundEven(Tu), 0, Res - 1), Iv = FMath::Clamp(RoundEven(Tv), 0, Res - 1);
				const float A = Bilinear(Bio.A.GetData(), Res, Res, Tu, Tv) / 255.0f;
				const bool bOk = bInside && A > 0.85f && !Blocked[Iv * Res + Iu];
				const double H3 = HRand(I, J, 3), H4 = HRand(I, J, 4);
				bool bCon = false;
				double Val = 0.0;
				if (bOk)
				{
					const float Rv = Bilinear(Bio.R.GetData(), Res, Res, Tu, Tv) / 255.0f, Gv = Bilinear(Bio.G.GetData(), Res, Res, Tu, Tv) / 255.0f;
					const FGround Gr = ReadGround(T, X[K], Y[K]);
					Ground[K] = Gr.Z;
					North[K] = Gr.Northness;
					const double Noise = 0.6 * VNoise(X[K], Y[K], 90.0, 11) + 0.4 * VNoise(X[K], Y[K], 420.0, 12);        // glades and dense stands
					const double Mult = 0.55 + 0.7 * Noise;
					const double Fall = 1.0 - SmoothStep(Gr.Slope, 1.3, 2.2);
					const double Vc = static_cast<double>(Rv) * Mult * Fall, Vb = static_cast<double>(Gv) * Mult * Fall;
					bCon = Vc * (0.6 + 0.8 * H3) > Vb * (0.6 + 0.8 * H4);
					Val = bCon ? Vc : Vb;
					const double PAcc = (bCon ? PCon : PBro) * SmoothStep(Val, Floor, Full);
					Acc[K] = HRand(I, J, 5) < PAcc ? 1 : 0;
				}
				IsCon[K] = bCon ? 1 : 0;
				Rad[K] = bCon ? CrownConM : CrownBroM;
				Pri[K] = Rad[K] * 10.0 + HRand(I, J, 6);                                    // the bigger crown wins, then luck
			}
		}
		Thin(Rows, N, Acc, X, Y, Rad, Pri, Kept);
		for (int32 J = R0; J < R1; ++J)                                                     // the margin rows belong to the neighbouring band
		{
			for (int32 I = 0; I < N; ++I)
			{
				const int32 K = (J - RR0) * N + I;
				if (!Kept[K]) continue;
				const double Z = Ground[K] - SinkM, Alt = (Z + SinkM) * T.Geo.VScale;
				const double Yaw = HRand(I, J, 7) * 360.0;
				const FTable* Tab;
				if (IsCon[K]) Tab = HRand(I, J, 8) < 1.0 - SmoothStep(Alt, 1900.0, 2500.0) ? &Pine() : &Spruce();      // pines below about 2,200 m real, spruce above (mixed 1,900-2,500 m)
				else Tab = &Broad();
				if (IsCon[K] && Opt.bHimalayanSpecies)                                         // deodar and hemlock take a share of the pines and spruces (new hash salts 13 and 14: every other draw stays as it was)
				{
					if (HRand(I, J, 13) < DeodarShare(Alt, North[K])) Tab = &Deodar();
					else if (HRand(I, J, 14) < HemlockShare(Alt, North[K])) Tab = &Hemlock();
				}
				const int32 M = Tab->Pick(HRand(I, J, 9));
				const double Sc = Tab->Smin[M] + (Tab->Smax[M] - Tab->Smin[M]) * HRand(I, J, 10);
				Out.Add(Tab->Names[M], X[K], Y[K], Z, Yaw, Sc, Opt.BlockM, Half);
				const int32 Hx = FMath::Min(Trunc((X[K] + Half) / (4.0 * Texel)), HRes - 1), Hy = FMath::Min(Trunc((Y[K] + Half) / (4.0 * Texel)), HRes - 1);
				uint16& Cnt = Out.Hist[(Hy * HRes + Hx) * 2 + (IsCon[K] ? 0 : 1)];
				if (Cnt < 65535) ++Cnt;
			}
		}
	}
	return true;
}

bool FHtsEnvGen::Rocks(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, const FHtsEnvImage& Ground, const FHtsRockOptions& Opt, FHtsEnvInstances& Big, FHtsEnvInstances& Small, FString& Err)
{
	const int32 Res = L.Res;
	if (!CheckHeights(T, Err)) return false;
	if (Ground.W != Res || Ground.H != Res || Ground.C != 4) { Err = FString::Printf(TEXT("the ground texture is %d x %d x %d, expected %d x %d x 4"), Ground.W, Ground.H, Ground.C, Res, Res); return false; }
	if (Res < 8 || Res > 16384) { Err = FString::Printf(TEXT("rocks: a %d texel texture is outside 8 .. 16384"), Res); return false; }
	if (Opt.BlockM < 1.0) { Err = TEXT("rocks: a block must be at least 1 m"); return false; }
	const double Half = T.Geo.LandscapeExtentM() * 0.5, Texel = 2.0 * Half / Res;
	FChannels Gnd;
	Split(Ground, Gnd);
	TArray<uint8> Blocked;
	BlockedMask(T, L, Blocked);
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		const bool bBig = Kind == 0;
		const double S = bBig ? 11.0 : 6.0;
		const int32 N = static_cast<int32>(std::ceil(2.0 * Half / S));
		const double PCell = bBig ? Opt.BigPerHa * S * S / 10000.0 : Opt.SmallPerKm / 1000.0 * S * 2.0;      // small: per cell along the verge (2 sides)
		const int64 Salt = bBig ? 21 : 41;
		FHtsEnvInstances& Out = bBig ? Big : Small;
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const double X = -Half + (I + 0.5 + (HRand(I, J, Salt) - 0.5) * 0.8) * S, Y = -Half + (J + 0.5 + (HRand(I, J, Salt + 1) - 0.5) * 0.8) * S;
				if (!(FMath::Abs(X) < Half - EdgeM && FMath::Abs(Y) < Half - EdgeM)) continue;
				const double Tu = (X + Half) / Texel - 0.5, Tv = (Y + Half) / Texel - 0.5;
				if (Blocked[FMath::Clamp(RoundEven(Tv), 0, Res - 1) * Res + FMath::Clamp(RoundEven(Tu), 0, Res - 1)]) continue;
				const double RoadD = static_cast<double>(Bilinear(Gnd.R.GetData(), Res, Res, Tu, Tv) / 255.0f * 32.0f - 4.0f);      // metres from the road edge
				const double Cut = static_cast<double>(Bilinear(Gnd.A.GetData(), Res, Res, Tu, Tv) / 255.0f);
				const FGround Gr = ReadGround(T, X, Y);
				const double Alt = Gr.Z * T.Geo.VScale;
				const double Cluster = SmoothStep(VNoise(X, Y, 45.0, bBig ? 51 : 52) * 0.6 + VNoise(X, Y, 180.0, 53) * 0.4, 0.42, 0.70);
				double Prob, Rad, Sc, Height;
				int32 M;
				bool bOk;
				if (bBig)
				{
					const double Rocky = FMath::Max(SmoothStep(Gr.Slope, 0.8, 1.5), 0.9 * Cut) * (0.35 + 0.65 * SmoothStep(Alt, 300.0, 1800.0) + 0.0);
					Prob = PCell * Rocky * (0.25 + 0.75 * Cluster) * 6.0;
					M = PickRock(GBig, HRand(I, J, Salt + 3));
					Sc = GBig[M].Smin + (GBig[M].Smax - GBig[M].Smin) * HRand(I, J, Salt + 4);
					Rad = GBig[M].Radius * Sc; Height = GBig[M].Height;
					bOk = RoadD >= Rad + RoadMarginM && Gr.Slope < 3.2;
				}
				else
				{
					const double NearRoad = SmoothStep(20.0 - RoadD, 0.0, 12.0) * (RoadD > 0.0 ? 1.0 : 0.0);      // 1 at the verge, 0 at 20 m
					const double Rocky = FMath::Max(0.35 + 0.65 * SmoothStep(Gr.Slope, 0.3, 1.2), Cut);
					Prob = PCell * Rocky * (0.2 + 0.8 * Cluster) * (NearRoad * 3.0 + 0.15);
					M = PickRock(GSmall, HRand(I, J, Salt + 3));
					Sc = GSmall[M].Smin + (GSmall[M].Smax - GSmall[M].Smin) * HRand(I, J, Salt + 4);
					Rad = GSmall[M].Radius * Sc; Height = GSmall[M].Height;
					bOk = RoadD >= Rad + RoadMarginM && Gr.Slope < 2.4;
				}
				if (!bOk || !(HRand(I, J, Salt + 5) < FMath::Clamp(Prob, 0.0, 1.0))) continue;
				// the rock stands upright (yaw only), so on a slope its downhill edge goes down to the ground under its footprint (0.8 of its radius around the middle): sunk only at its middle, a slab of
				// 4.9 m radius hung 4 m over a 45 degree cut beside the hero road (shot_82). A rock that would have to go deeper than BuryMaxFrac of its height gives way to the other rocks of its table,
				// one of those that fit, by the table's weights (a steep slope carries cliff faces, not flat slabs); none that fits: no rock (skipping alone dropped 62 % of the map's rocks)
				const TArrayView<const FRock> Table = bBig ? TArrayView<const FRock>(GBig) : TArrayView<const FRock>(GSmall);
				TArray<double> Zs, Scs;
				Zs.Init(0.0, Table.Num()); Scs.Init(0.0, Table.Num());
				TArray<bool> bFits;
				bFits.Init(false, Table.Num());
				double FitW = 0.0;
				for (int32 K = 0; K < Table.Num(); ++K)
				{
					Scs[K] = K == M ? Sc : Table[K].Smin + (Table[K].Smax - Table[K].Smin) * HRand(I, J, Salt + 4);
					const double RadK = Table[K].Radius * Scs[K], HeightK = Table[K].Height * Scs[K];
					if (RoadD < RadK + RoadMarginM) continue;
					double Low = Gr.Z;
					for (int32 Q = 0; Q < 8; ++Q) Low = FMath::Min(Low, ReadGround(T, X + 0.8 * RadK * FMath::Cos(Q * PI / 4.0), Y + 0.8 * RadK * FMath::Sin(Q * PI / 4.0)).Z);
					Zs[K] = FMath::Min(Gr.Z - SinkFrac * HeightK, Low);
					bFits[K] = Gr.Z - Zs[K] <= BuryMaxFrac * HeightK;
					if (bFits[K]) FitW += Table[K].W;
				}
				int32 Pick = bFits[M] ? M : -1;                // the drawn rock where it fits, else one of those that fit, by the table's weights
				if (Pick < 0 && FitW > 0.0)
				{
					double U = HRand(I, J, Salt + 7) * FitW;
					for (int32 K = 0; K < Table.Num(); ++K) { if (!bFits[K]) continue; Pick = K; U -= Table[K].W; if (U < 0.0) break; }
				}
				if (Pick >= 0) Out.Add(Table[Pick].Name, X, Y, Zs[Pick], HRand(I, J, Salt + 6) * 360.0, Scs[Pick], Opt.BlockM, Half);
			}
		}
	}
	return true;
}

/** Deodar (Cedrus deodara): 1,100-2,700 m, up to 40 % of the conifers on the shaded side, 30 % level, 20 % on a south facing slope. A NaN or negative altitude gives 0. */
double FHtsEnvGen::DeodarShare(double AltM, double Northness)
{
	if (!FMath::IsFinite(AltM) || AltM <= 0.0) return 0.0;
	const double N = FMath::IsFinite(Northness) ? FMath::Clamp(Northness, -1.0, 1.0) : 0.0;
	return 0.40 * HtsEnv::SmoothStep(AltM, 1100.0, 1500.0) * (1.0 - HtsEnv::SmoothStep(AltM, 2300.0, 2700.0)) * (0.75 + 0.25 * N);
}

/** Himalayan hemlock (Tsuga dumosa): 2,100-3,500 m, up to 35 % of the conifers on cold north slopes, none facing south, hardly any on level ground. */
double FHtsEnvGen::HemlockShare(double AltM, double Northness)
{
	if (!FMath::IsFinite(AltM) || AltM <= 0.0) return 0.0;
	const double N = FMath::IsFinite(Northness) ? FMath::Clamp(Northness, -1.0, 1.0) : 0.0;
	return 0.35 * HtsEnv::SmoothStep(AltM, 2100.0, 2500.0) * (1.0 - HtsEnv::SmoothStep(AltM, 3100.0, 3500.0)) * HtsEnv::SmoothStep(N, -0.1, 0.5);
}
