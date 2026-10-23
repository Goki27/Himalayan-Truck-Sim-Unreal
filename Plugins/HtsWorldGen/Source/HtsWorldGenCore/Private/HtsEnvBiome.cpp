#include "HtsEnvGen.h"

#include "HtsEnvCommon.h"
#include "HtsRoadClasses.h"
#include "Misc/FileHelper.h"

// the results must be the ones of numpy: every float operation rounds as written (the engine builds with /fp:fast, which reorders sums and fuses multiplications)
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

/** Biome and ground textures: C++ port of Tools/kumaon/build_biome.py and build_ground.py (same numbers, same order of the steps, float32 where numpy computes in float32). */
namespace
{
	using namespace HtsEnv;

	/** The landscape sampled to Res x Res: texel (r, c) takes the vertex (ii[r], ii[c]), as build_biome.py does (z in game metres, float32). */
	bool SampleGrid(const FHtsEnvTerrain& T, int32 Res, bool bNeedBase, TArray<float>& Z, TArray<float>& Zb, FString& Err)
	{
		const int32 Ls = T.Geo.LandscapeVerts;
		const int64 Need = static_cast<int64>(Ls) * Ls;
		if (Res < 8 || Res > 16384 || Ls < 2) { Err = FString::Printf(TEXT("a %d texel texture of a %d vertex landscape is not possible"), Res, Ls); return false; }
		if (T.Carved.Num() != Need) { Err = FString::Printf(TEXT("the carved heights have %d values, a %d x %d landscape needs %lld"), T.Carved.Num(), Ls, Ls, Need); return false; }
		if (bNeedBase && T.Base.Num() != Need) { Err = FString::Printf(TEXT("the natural heights have %d values, a %d x %d landscape needs %lld"), T.Base.Num(), Ls, Ls, Need); return false; }
		const double Step = (Ls - 1.0) / Res;
		TArray<int32> Ii;
		Ii.SetNumUninitialized(Res);
		for (int32 I = 0; I < Res; ++I) Ii[I] = FMath::Min(static_cast<int32>(I * Step + Step / 2.0), Ls - 1);
		Z.SetNumUninitialized(Res * Res);
		if (bNeedBase) Zb.SetNumUninitialized(Res * Res);
		for (int32 R = 0; R < Res; ++R)
		{
			for (int32 C = 0; C < Res; ++C)
			{
				const int64 Src = static_cast<int64>(Ii[R]) * Ls + Ii[C];
				Z[R * Res + C] = static_cast<float>(T.Z(T.Carved[Src]));
				if (bNeedBase) Zb[R * Res + C] = T.Base[Src];
			}
		}
		return true;
	}

	/** numpy.gradient(z, cell) of a float32 image: central differences inside, one sided at the edges; Gy along the rows, Gx along the columns. */
	void Gradient(const TArray<float>& Z, int32 N, double Cell, TArray<float>& Gy, TArray<float>& Gx)
	{
		Gy.SetNumUninitialized(N * N);
		Gx.SetNumUninitialized(N * N);
		const float C1 = static_cast<float>(Cell), C2 = static_cast<float>(2.0 * Cell);
		for (int32 R = 0; R < N; ++R)
		{
			for (int32 C = 0; C < N; ++C)
			{
				const int32 I = R * N + C;
				Gy[I] = R == 0 ? (Z[I + N] - Z[I]) / C1 : (R == N - 1 ? (Z[I] - Z[I - N]) / C1 : (Z[I + N] - Z[I - N]) / C2);
				Gx[I] = C == 0 ? (Z[I + 1] - Z[I]) / C1 : (C == N - 1 ? (Z[I] - Z[I - 1]) / C1 : (Z[I + 1] - Z[I - 1]) / C2);
			}
		}
	}

	inline float RampF(float X, float A, float B) { const float V = (X - A) / (B - A); return V < 0.0f ? 0.0f : (V > 1.0f ? 1.0f : V); }

	/** value_noise of build_biome.py: a lattice of Cells + 2 numpy random numbers (float32), smooth interpolation, float64. */
	void ValueNoise(int32 N, int32 Cells, uint32 Seed, TArray<double>& Out)
	{
		FPcg64 Rng(Seed);
		TArray<float> G;
		G.SetNumUninitialized((Cells + 2) * (Cells + 2));
		for (float& V : G) V = static_cast<float>(Rng.NextDouble());
		TArray<int32> I0;
		TArray<double> F;
		I0.SetNumUninitialized(N); F.SetNumUninitialized(N);
		for (int32 I = 0; I < N; ++I)
		{
			const float Idx = static_cast<float>(I) * static_cast<float>(Cells) / static_cast<float>(N);
			I0[I] = static_cast<int32>(Idx);
			double Fr = static_cast<double>(Idx) - I0[I];
			F[I] = Fr * Fr * (3.0 - 2.0 * Fr);
		}
		const int32 W = Cells + 2;
		Out.SetNumUninitialized(N * N);
		TArray<double> Row;
		Row.SetNumUninitialized(W);
		for (int32 R = 0; R < N; ++R)
		{
			for (int32 K = 0; K < W; ++K) Row[K] = static_cast<double>(G[I0[R] * W + K]) * (1.0 - F[R]) + static_cast<double>(G[(I0[R] + 1) * W + K]) * F[R];
			for (int32 C = 0; C < N; ++C) Out[R * N + C] = Row[I0[C]] * (1.0 - F[C]) + Row[I0[C] + 1] * F[C];
		}
	}

	/** Calls Fn(x, y) at the points of the polyline segments the way build_biome.py walks them: n + 1 samples per segment, n = int(length / Step). */
	template <typename Fn>
	void WalkSegments(const TArray<FVector3d>& P, double Step, bool bEndInclusive, Fn&& F)
	{
		for (int32 I = 0; I + 1 < P.Num(); ++I)
		{
			const FVector3d &A = P[I], &B = P[I + 1];
			if (!SaneSegment(A.X, A.Y, B.X, B.Y)) continue;
			const int32 N = FMath::Max(1, static_cast<int32>(std::hypot(B.X - A.X, B.Y - A.Y) / Step));
			const int32 Count = bEndInclusive ? N + 1 : N;
			for (int32 K = 0; K < Count; ++K)
			{
				const double T = (bEndInclusive && K == N) ? 1.0 : K * (1.0 / N);
				F(A.X + T * (B.X - A.X), A.Y + T * (B.Y - A.Y));
			}
		}
	}

	double MeanOf(const TArray<float>& A) { double S = 0.0; for (float V : A) S += V; return A.Num() ? S / A.Num() : 0.0; }
}

bool FHtsEnvGen::Biome(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, FHtsEnvImage& Out, FString& Report, FString& Err)
{
	const double T0 = FPlatformTime::Seconds();
	const int32 Res = L.Res;
	TArray<float> Z, Zb;
	if (!SampleGrid(T, Res, true, Z, Zb, Err)) return false;
	if (L.LandCover.Num() > 0 && L.LandCover.Num() != Res * Res) { Err = FString::Printf(TEXT("the land cover raster has %d texels, the biome %d x %d"), L.LandCover.Num(), Res, Res); return false; }
	const int32 NN = Res * Res;
	const double Corner = T.Geo.LandscapeCornerM();
	const double Cell = (T.Geo.LandscapeVerts - 1) * T.Geo.LandscapeQuadM / Res;
	const float VScale = static_cast<float>(T.Geo.VScale);
	TArray<float> Alt, Gy, Gx, Slope;
	Alt.SetNumUninitialized(NN);
	for (int32 I = 0; I < NN; ++I) Alt[I] = Z[I] * VScale;
	Gradient(Z, Res, Cell, Gy, Gx);
	Slope.SetNumUninitialized(NN);
	for (int32 I = 0; I < NN; ++I) Slope[I] = std::sqrt(Gx[I] * Gx[I] + Gy[I] * Gy[I]);

	// vegetation limits in slope (dz / dx, game metres): the forest holds to about 45 degrees real
	constexpr float SThin0 = 1.3f, SThin1 = 2.0f, SAllow = 2.1f, SUnder0 = 0.8f, SUnder1 = 1.4f;

	// clearings and patchiness
	TArray<double> Patch, Noise2;
	ValueNoise(Res, 64, 7, Patch);
	ValueNoise(Res, 256, 11, Noise2);
	TArray<double> Conifer, Broad;
	Conifer.SetNumUninitialized(NN); Broad.SetNumUninitialized(NN);
	for (int32 I = 0; I < NN; ++I)
	{
		const float A = Alt[I];
		const float Con = FMath::Max(RampF(A, 1600, 2000) * (1.0f - RampF(A, 3200, 3700)), 0.35f * RampF(A, 1000, 1150) * (1.0f - RampF(A, 1600, 2000)));
		const float Bro = RampF(A, 250, 350) * (1.0f - RampF(A, 1500, 1800)) * (0.35f + 0.65f * RampF(A, 350, 700));
		const double P = 0.55 * Patch[I] + 0.45 * Noise2[I];
		const double Clear = Clamp01((P - 0.30) / (0.45 - 0.30));
		const double Fac = Clear * static_cast<double>(1.0f - 0.5f * RampF(Slope[I], SThin0, SThin1));
		Conifer[I] = static_cast<double>(static_cast<float>(static_cast<double>(Con) * Fac));
		Broad[I] = static_cast<double>(static_cast<float>(static_cast<double>(Bro) * Fac));
	}
	Patch.Empty(); Noise2.Empty();
	// land cover of OpenStreetMap, where the region has it: mapped forest carries trees at full strength, fields, meadows, towns, bare rock and wetland none, scrub a third
	double LcForest = 0.0, LcScrub = 0.0, LcNone = 0.0;
	if (L.LandCover.Num() > 0)
	{
		for (int32 I = 0; I < NN; ++I)
		{
			const float A = Alt[I];
			const uint8 Lc = L.LandCover[I];
			const float Steep = 1.0f - 0.5f * RampF(Slope[I], SThin0, SThin1);
			if (Lc == 1)
			{
				const float AltC = FMath::Max(RampF(A, 1600, 2000) * (1.0f - RampF(A, 3200, 3700)), 0.35f * RampF(A, 1000, 1150) * (1.0f - RampF(A, 1600, 2000)));
				const float AltB = RampF(A, 250, 350) * (1.0f - RampF(A, 1500, 1800)) * (0.35f + 0.65f * RampF(A, 350, 700));
				Conifer[I] = FMath::Max(static_cast<double>(AltC), A > 1000.0f ? 0.45 : 0.0) * static_cast<double>(1.0f - RampF(A, 3700, 4000)) * static_cast<double>(Steep);
				Broad[I] = FMath::Max(static_cast<double>(AltB), A <= 1600.0f ? 0.55 : 0.0) * static_cast<double>(Steep);
				LcForest += 1.0;
			}
			else if (Lc == 2) { Conifer[I] *= 0.3; Broad[I] *= 0.3; LcScrub += 1.0; }
			else if (Lc >= 3 && Lc <= 7) { Conifer[I] = 0.0; Broad[I] = 0.0; LcNone += 1.0; }
		}
	}

	// exclusion: roads, pads, earthworks, cliffs, high ground, district centres
	TArray<float> Allow;
	Allow.Init(1.0f, NN);
	for (int32 I = 0; I < NN; ++I)
	{
		const float Dz = Z[I] - Zb[I];
		if (Dz < -2.5f || Dz > 6.0f) Allow[I] = 0.0f;                    // a cut deeper than 2.5 m or a fill higher than 6 m stays bare, the rest grows back
		if (Slope[I] > SAllow) Allow[I] = 0.0f;
		if (Alt[I] > 4000.0f) Allow[I] = 0.0f;
	}
	const double Extent = T.Geo.LandscapeExtentM();
	auto Stamp = [&](double X, double Y, double Rad)
	{
		if (!FMath::IsFinite(X) || !FMath::IsFinite(Y) || !FMath::IsFinite(Rad) || Rad < 0.0) return;
		Rad = FMath::Min(Rad, Extent);
		const int32 C = Trunc((X - Corner) / Cell), R = Trunc((Y - Corner) / Cell), K = Trunc(Rad / Cell) + 1;
		const int32 R0 = FMath::Max(0, R - K), R1 = FMath::Min(Res, R + K + 1), C0 = FMath::Max(0, C - K), C1 = FMath::Min(Res, C + K + 1);
		if (R1 <= R0 || C1 <= C0) return;
		const double Rr = (Rad / Cell) * (Rad / Cell);
		for (int32 Y2 = R0; Y2 < R1; ++Y2)
			for (int32 X2 = C0; X2 < C1; ++X2)
				if (static_cast<double>((X2 - C) * (X2 - C) + (Y2 - R) * (Y2 - R)) <= Rr) Allow[Y2 * Res + X2] = 0.0f;
	};
	for (const FHtsRoad& Road : L.Roads.Roads)
	{
		if (Road.bTunnel) continue;                                                  // under the hill: the forest keeps the ground above it
		const double Rad = Road.Width * 0.5 + 1.5 + 4.0;
		WalkSegments(Road.Pts, Cell * 0.75, true, [&](double X, double Y) { Stamp(X, Y, Rad); });
	}
	for (const FHtsJunction& J : L.Roads.Junctions) Stamp(J.X, J.Y, J.R + 1.5 + 4.0);
	for (const FHtsEnvPlace& P : L.Places)
	{
		if (P.bHq) Stamp(P.X, P.Y, 45.0);                                            // a town square keeps a small disc; houses and roads clear their own ground in the forest step
		else if (P.Importance <= 2) Stamp(P.X, P.Y, 25.0);
	}

	Out.Init(Res, Res, 4);
	double SumCon = 0.0, SumBro = 0.0, SumAllow = 0.0;
	for (int32 I = 0; I < NN; ++I)
	{
		const double Under = Clamp01(Conifer[I] + Broad[I]) * static_cast<double>(1.0f - RampF(Slope[I], SUnder0, SUnder1));
		const double V[4] = { Conifer[I], Broad[I], Under, static_cast<double>(Allow[I]) };
		for (int32 K = 0; K < 4; ++K) Out.Px[I * 4 + K] = static_cast<uint8>(FMath::Clamp(RoundEven(V[K] * 255.0), 0, 255));
		SumCon += Conifer[I]; SumBro += Broad[I]; SumAllow += Allow[I];
	}
	Report = FString::Printf(TEXT("biome %d^2 (%.2f m/texel): conifer %.3f, broadleaf %.3f, allowed %.3f; land cover forest %.3f scrub %.3f none %.3f; %.0f s"), Res, Cell, SumCon / NN, SumBro / NN, SumAllow / NN,
		LcForest / NN, LcScrub / NN, LcNone / NN, FPlatformTime::Seconds() - T0);
	return true;
}

bool FHtsEnvGen::Ground(const FHtsEnvTerrain& T, const FHtsEnvLayers& L, FHtsEnvImage& Out, FString& Report, FString& Err)
{
	const double T0 = FPlatformTime::Seconds();
	const int32 Res = L.Res;
	TArray<float> Z, Zb;
	if (!SampleGrid(T, Res, true, Z, Zb, Err)) return false;
	if (L.LandCover.Num() > 0 && L.LandCover.Num() != Res * Res) { Err = FString::Printf(TEXT("the land cover raster has %d texels, the ground texture %d x %d"), L.LandCover.Num(), Res, Res); return false; }
	const int32 NN = Res * Res;
	const double Corner = T.Geo.LandscapeCornerM();
	const double Cell = (T.Geo.LandscapeVerts - 1) * T.Geo.LandscapeQuadM / Res;
	constexpr double SdfMin = -4.0, SdfMax = 28.0, SpacingM = 2.0;

	TArray<float> Cut;
	Cut.SetNumUninitialized(NN);
	for (int32 I = 0; I < NN; ++I) Cut[I] = FMath::Clamp((Zb[I] - Z[I] - 0.5f) / 2.0f, 0.0f, 1.0f);       // 0 at 0.5 m of cut, 1 from 2.5 m

	// the distance from the edge of the nearest road surface, as the minimum over discs stamped along every road
	TArray<float> Dist;
	Dist.Init(static_cast<float>(SdfMax), NN);
	const double Extent = T.Geo.LandscapeExtentM();
	auto Stamp = [&](double X, double Y, double Hw)
	{
		if (!FMath::IsFinite(X) || !FMath::IsFinite(Y) || !FMath::IsFinite(Hw)) return;
		Hw = FMath::Clamp(Hw, -Extent, Extent);
		const double Cf = (X - Corner) / Cell - 0.5, Rf = (Y - Corner) / Cell - 0.5;
		const int32 K = Trunc((Hw + SdfMax) / Cell) + 1;
		const int32 C0 = FMath::Max(0, Trunc(Cf) - K), C1 = FMath::Min(Res, Trunc(Cf) + K + 2), R0 = FMath::Max(0, Trunc(Rf) - K), R1 = FMath::Min(Res, Trunc(Rf) + K + 2);
		if (C1 <= C0 || R1 <= R0) return;
		for (int32 Y2 = R0; Y2 < R1; ++Y2)
		{
			for (int32 X2 = C0; X2 < C1; ++X2)
			{
				const double D = std::hypot((X2 - Cf) * Cell, (Y2 - Rf) * Cell) - Hw;
				float& W = Dist[Y2 * Res + X2];
				if (D < static_cast<double>(W)) W = static_cast<float>(D);
			}
		}
	};
	int64 NPts = 0;
	for (const FHtsRoad& Road : L.Roads.Roads)
	{
		if (Road.bTunnel || Road.Pts.Num() == 0) continue;                           // under the hill: nothing on the surface changes
		const double Hw = Road.Width * 0.5 + FHtsRoadClasses::Get(Road.Cls).Shoulder;     // the edge of the road SURFACE (carriageway + shoulder), as the mesh has it
		WalkSegments(Road.Pts, SpacingM, false, [&](double X, double Y) { Stamp(X, Y, Hw); ++NPts; });
		Stamp(Road.Pts.Last().X, Road.Pts.Last().Y, Hw);
	}
	for (const FHtsJunction& J : L.Roads.Junctions) Stamp(J.X, J.Y, J.R);

	TArray<float> Farm, Built, Bare;
	Farm.Init(0.0f, NN); Built.Init(0.0f, NN); Bare.SetNumUninitialized(NN);
	for (int32 I = 0; I < NN; ++I)
	{
		const uint8 Lc = L.LandCover.Num() ? L.LandCover[I] : 0;
		Farm[I] = Lc == 4 ? 1.0f : 0.0f;
		Built[I] = Lc == 5 ? 1.0f : 0.0f;
		Bare[I] = FMath::Max(Lc == 6 ? 1.0f : 0.0f, Cut[I]);
	}
	auto Soften = [Res, NN](TArray<float>& A)                                      // one softening pass: the polygons are hard edged (np.roll: the edges wrap round)
	{
		TArray<float> B;
		B.SetNumUninitialized(NN);
		for (int32 R = 0; R < Res; ++R)
		{
			const int32 Rm = (R + Res - 1) % Res, Rp = (R + 1) % Res;
			for (int32 C = 0; C < Res; ++C)
			{
				const int32 Cm = (C + Res - 1) % Res, Cp = (C + 1) % Res;
				B[R * Res + C] = (A[R * Res + C] + A[Rm * Res + C] + A[Rp * Res + C] + A[R * Res + Cm] + A[R * Res + Cp]) / 5.0f;
			}
		}
		A = MoveTemp(B);
	};
	Soften(Farm); Soften(Built); Soften(Bare);

	Out.Init(Res, Res, 4);
	int64 Near = 0;
	for (int32 I = 0; I < NN; ++I)
	{
		const float Cl = FMath::Clamp(Dist[I], static_cast<float>(SdfMin), static_cast<float>(SdfMax));
		const float RoadV = FMath::Clamp((Cl - static_cast<float>(SdfMin)) / static_cast<float>(SdfMax - SdfMin), 0.0f, 1.0f);
		const float V[4] = { RoadV, Farm[I], Built[I], Bare[I] };
		for (int32 K = 0; K < 4; ++K) Out.Px[I * 4 + K] = static_cast<uint8>(FMath::Clamp(RoundEven(static_cast<double>(FMath::Clamp(V[K], 0.0f, 1.0f) * 255.0f)), 0, 255));
		if (Dist[I] < 3.0f) ++Near;
	}
	Report = FString::Printf(TEXT("ground %d^2 (%.2f m/texel) from %lld road points: within 3 m of a road edge %.3f, farmland %.3f, built-up %.3f, bare (incl. cuts) %.3f of the landscape; %.0f s"), Res, Cell, NPts,
		static_cast<double>(Near) / NN, MeanOf(Farm), MeanOf(Built), MeanOf(Bare), FPlatformTime::Seconds() - T0);
	return true;
}
