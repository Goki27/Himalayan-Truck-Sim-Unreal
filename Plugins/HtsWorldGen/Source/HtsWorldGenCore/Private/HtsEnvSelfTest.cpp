#include "HtsEnvGen.h"
#include "HtsFuelStations.h"

#include "HtsBuildingInputFiles.h"
#include "HtsCarver.h"
#include "HtsEnvCommon.h"
#include "HtsEnvJson.h"
#include "HtsOsmBridgeFile.h"
#include "HtsRoadClasses.h"
#include "HtsTerrainGen.h"
#include "Misc/Compression.h"
#include "RapidJsonIncludes.h"

/**
 * Tests of the environment generators on small synthetic landscapes (producer's rules of 2026-10-24: unit tests, an integration test of the whole chain, and break attempts):
 *   unit         the random numbers of numpy (known values), the hash and the noise, the thinning, the blocked ground, the bands of the biome, the ground texture, the forest, the rocks
 *   integration  biome -> ground -> forest -> rocks on one landscape with a road, a river, a lake, a house: nothing solid in the road, the river, the lake, the house
 *   break        missing and wrong sized inputs, roads with no or one point, NaN and huge coordinates, an empty biome, tiny and huge cells, a landscape of one height
 * The real maps are compared with the output of the Python tools by -Task=EnvCompare.
 */
namespace
{
	using namespace HtsEnv;

	struct FRun
	{
		int32 Pass = 0, Fail = 0;
		TArray<FString> Lines;
		void Expect(bool bOk, const FString& Name, const FString& Detail = FString())
		{
			if (bOk) ++Pass; else { ++Fail; Lines.Add(FString::Printf(TEXT("FAIL %s %s"), *Name, *Detail)); }
		}
		void Near(double A, double B, double Tol, const FString& Name) { Expect(FMath::Abs(A - B) <= Tol, Name, FString::Printf(TEXT("%.17g vs %.17g"), A, B)); }
	};

	FHtsEnvTerrain MakeTerrain(int32 Verts, double Quad, TFunction<double(double, double)> CarvedZ, TFunction<double(double, double)> BaseZ)
	{
		FHtsEnvTerrain T;
		T.Geo.LandscapeVerts = Verts;
		T.Geo.LandscapeQuadM = Quad;
		const double Corner = T.Geo.LandscapeCornerM();
		auto ToU16 = [](double Z) { return static_cast<uint16>(FMath::Clamp(RoundEven(32768.0 + (Z - 400.0) * 100.0 * 128.0 / 160.0), 0, 65535)); };
		T.Carved.SetNumUninitialized(Verts * Verts);
		T.Base.SetNumUninitialized(Verts * Verts);
		for (int32 R = 0; R < Verts; ++R)
			for (int32 C = 0; C < Verts; ++C)
			{
				const double X = Corner + C * Quad, Y = Corner + R * Quad;
				T.Carved[R * Verts + C] = ToU16(CarvedZ(X, Y));
				T.Base[R * Verts + C] = static_cast<float>(BaseZ(X, Y));
			}
		return T;
	}

	FHtsRoad MakeRoad(int32 Uid, int32 Cls, double Width, std::initializer_list<FVector3d> Pts)
	{
		FHtsRoad R;
		R.Uid = Uid; R.Cls = Cls; R.Width = Width;
		for (const FVector3d& P : Pts) R.Pts.Add(P);
		return R;
	}

	uint8 Px(const FHtsEnvImage& I, double X, double Y, int32 Ch, double Half)
	{
		const int32 C = FMath::Clamp(static_cast<int32>((X + Half) / (2.0 * Half) * I.W), 0, I.W - 1), R = FMath::Clamp(static_cast<int32>((Y + Half) / (2.0 * Half) * I.H), 0, I.H - 1);
		return I.At(C, R, Ch);
	}

	double Mean(const FHtsEnvImage& I, int32 Ch, double X0, double X1, double Half)
	{
		double S = 0.0; int64 N = 0;
		for (int32 R = 0; R < I.H; ++R)
			for (int32 C = 0; C < I.W; ++C)
			{
				const double X = -Half + (C + 0.5) * 2.0 * Half / I.W;
				if (X >= X0 && X < X1) { S += I.At(C, R, Ch); ++N; }
			}
		return N ? S / N : 0.0;
	}

	double Dist2D(double Ax, double Ay, double Bx, double By) { return std::hypot(Ax - Bx, Ay - By); }

	/** All instances of a result as (mesh, x, y). */
	struct FInst { FString Mesh; double X, Y, Z; };
	TArray<FInst> Flat(const FHtsEnvInstances& In)
	{
		TArray<FInst> Out;
		for (const TPair<FIntPoint, FHtsInstanceFile>& B : In.Blocks)
			for (int32 M = 0; M < B.Value.MeshCount(); ++M)
				for (int32 I = 0; I + 7 <= B.Value.Data[M].Num(); I += 7) Out.Add({ B.Value.Names[M], B.Value.Data[M][I], B.Value.Data[M][I + 1], B.Value.Data[M][I + 2] });
		return Out;
	}

	// -------------------------------------------------------------------------------------------- unit: random numbers, hash, noise
	void TestRandom(FRun& T)
	{
		FPcg64 A(0), B(42);
		const double Z[5] = { 0.6369616873214543, 0.2697867137638703, 0.04097352393619469, 0.016527635528529094, 0.8132702392002724 };
		const double F[5] = { 0.7739560485559633, 0.4388784397520523, 0.8585979199113825, 0.6973680290593639, 0.09417734788764953 };
		for (int32 I = 0; I < 5; ++I) T.Near(A.NextDouble(), Z[I], 1e-15, FString::Printf(TEXT("E01 default_rng(0).random() #%d of numpy"), I));
		for (int32 I = 0; I < 5; ++I) T.Near(B.NextDouble(), F[I], 1e-15, FString::Printf(TEXT("E01 default_rng(42).random() #%d of numpy"), I));
		double Sum = 0.0, Sum2 = 0.0, Cross = 0.0;
		const int32 N = 100000;
		bool bRange = true;
		for (int32 I = 0; I < N; ++I)
		{
			const double V = HRand(I, I * 7 + 3, 5);
			bRange &= V >= 0.0 && V < 1.0;
			Sum += V; Sum2 += V * V;
			Cross += V * HRand(I + 1, I * 7 + 3, 5);
		}
		T.Expect(bRange, TEXT("E02 hrand stays in [0, 1)"));
		T.Near(Sum / N, 0.5, 0.01, TEXT("E02 hrand mean is one half"));
		T.Near(Sum2 / N, 1.0 / 3.0, 0.01, TEXT("E02 hrand second moment is one third"));
		T.Expect(FMath::Abs(Cross / N - 0.25) < 0.01, TEXT("E02 neighbouring cells are not correlated"));
		T.Expect(HRand(3, 4, 1) == HRand(3, 4, 1) && HRand(3, 4, 1) != HRand(3, 4, 2) && HRand(3, 4, 1) != HRand(4, 3, 1) && HRand(-3, 4, 1) != HRand(3, 4, 1), TEXT("E02 hrand is deterministic, and salt, order and sign matter"));
		T.Expect(VNoise(5 * 90.0, 7 * 90.0, 90.0, 11) == HRand(5, 7, 11), TEXT("E03 value noise at a lattice node is the hash of the node"));
		bool bSmooth = true;
		for (int32 I = 0; I < 2000; ++I) bSmooth &= FMath::Abs(VNoise(I * 0.37, 123.0, 90.0, 11) - VNoise(I * 0.37 + 0.01, 123.0, 90.0, 11)) < 0.01;
		T.Expect(bSmooth, TEXT("E03 value noise is continuous"));
		T.Expect(VNoise(-1234.5, -77.7, 420.0, 12) >= 0.0 && VNoise(-1234.5, -77.7, 420.0, 12) <= 1.0, TEXT("E03 value noise in the negative quadrant"));
	}

	// -------------------------------------------------------------------------------------------- unit: thinning
	void TestThin(FRun& T)
	{
		auto Run = [](std::initializer_list<double> Pri, double Spacing, double Radius, TArray<uint8>& Kept)
		{
			const int32 N = static_cast<int32>(Pri.size());
			TArray<double> X, Y, Rad, P;
			TArray<uint8> Acc;
			int32 I = 0;
			for (double V : Pri) { X.Add(I * Spacing); Y.Add(0.0); Rad.Add(Radius); P.Add(V); Acc.Add(1); ++I; }
			Thin(1, N, Acc, X, Y, Rad, P, Kept);
		};
		TArray<uint8> K;
		Run({ 2, 1, 3 }, 3.0, 2.0, K);
		T.Expect(K[0] && !K[1] && K[2], TEXT("E04 thin: the middle tree of three touching ones loses to its higher neighbour, the ends stay"));
		Run({ 1, 2, 1 }, 3.0, 2.0, K);
		T.Expect(!K[0] && K[1] && !K[2], TEXT("E04 thin: the highest tree stays, both neighbours go"));
		Run({ 3, 2, 1 }, 3.0, 2.0, K);
		T.Expect(K[0] && !K[1] && K[2], TEXT("E04 thin: a chain 3-2-1 keeps the first and the last (the last wins in the second round)"));
		Run({ 5, 4, 3 }, 10.0, 2.0, K);
		T.Expect(K[0] && K[1] && K[2], TEXT("E04 thin: trees whose crowns do not touch all stay"));
		{
			TArray<double> X = { 0.0 }, Y = { 0.0 }, Rad = { 1.0 }, P = { 1.0 };
			TArray<uint8> Acc = { 0 }, Kept;
			Thin(1, 1, Acc, X, Y, Rad, P, Kept);
			T.Expect(Kept.Num() == 1 && !Kept[0], TEXT("E04 thin: a cell that was not accepted is never kept"));
		}
		{   // a 2-D patch: no two kept trees touch, and every dropped tree touches a kept one (a maximal set)
			const int32 R = 30, C = 30;
			TArray<double> X, Y, Rad, P;
			TArray<uint8> Acc, Kept;
			for (int32 I = 0; I < R; ++I) for (int32 J = 0; J < C; ++J) { X.Add(J * 6.0 + (HRand(I, J, 1) - 0.5) * 4.0); Y.Add(I * 6.0 + (HRand(I, J, 2) - 0.5) * 4.0); Rad.Add(3.4); P.Add(34.0 + HRand(I, J, 3)); Acc.Add(HRand(I, J, 4) < 0.8 ? 1 : 0); }
			Thin(R, C, Acc, X, Y, Rad, P, Kept);
			bool bFree = true, bMaximal = true;
			for (int32 A = 0; A < R * C; ++A)
				for (int32 B = A + 1; B < R * C; ++B)
					if (Dist2D(X[A], Y[A], X[B], Y[B]) < 6.8 && Kept[A] && Kept[B]) bFree = false;
			for (int32 A = 0; A < R * C; ++A)
			{
				if (!Acc[A] || Kept[A]) continue;
				bool bTouches = false;
				for (int32 B = 0; B < R * C; ++B) if (Kept[B] && Dist2D(X[A], Y[A], X[B], Y[B]) < 6.8) bTouches = true;
				bMaximal &= bTouches;
			}
			T.Expect(bFree, TEXT("E04 thin: no two kept crowns touch (random patch)"));
			T.Expect(bMaximal, TEXT("E04 thin: every dropped tree has a kept tree beside it (random patch)"));
		}
	}

	// -------------------------------------------------------------------------------------------- synthetic landscapes
	const double PlainQuad = 2.0;
	const int32 PlainVerts = 129, PlainRes = 128;                           // 256 m, 2 m texels
	const double PlainHalf = (PlainVerts - 1) * PlainQuad * 0.5;
	double PlainZ(double, double) { return 95.0; }                          // 950 m real: the broadleaf belt at full strength, below the conifers (they start at 1,000 m)

	FHtsEnvLayers PlainLayers()
	{
		FHtsEnvLayers L;
		L.Res = PlainRes;
		FHtsRoad R = MakeRoad(1, 2, 6.0, { FVector3d(-120, 0, 40), FVector3d(-60, 0, 40), FVector3d(0, 0, 40), FVector3d(60, 0, 40), FVector3d(120, 0, 40) });
		L.Roads.Roads.Add(R);
		L.Roads.Reindex();
		return L;
	}

	// -------------------------------------------------------------------------------------------- unit: biome
	void TestBiome(FRun& T)
	{
		{   // altitude belts on a ramp: 50 m real at the west edge, 4500 m at the east edge (2 km landscape, slope 0.22)
			FHtsEnvTerrain Ramp = MakeTerrain(129, 16.0, [](double X, double) { return 5.0 + (X + 1024.0) / 2048.0 * 445.0; }, [](double X, double) { return 5.0 + (X + 1024.0) / 2048.0 * 445.0; });
			FHtsEnvLayers L;
			L.Res = 128;
			FHtsEnvImage Img;
			FString Rep, Err;
			T.Expect(FHtsEnvGen::Biome(Ramp, L, Img, Rep, Err), TEXT("E05 biome on a ramp"), Err);
			const double Half = 1024.0;                  // metres of x per real altitude metre; alt = 50 + (x + 1024) / 2048 * 4450
			auto XAt = [&](double Alt) { return -Half + (Alt - 50.0) / 4450.0 * 2048.0; };
			T.Expect(Mean(Img, 0, XAt(60), XAt(240), Half) == 0.0 && Mean(Img, 1, XAt(60), XAt(240), Half) == 0.0, TEXT("E05 no trees below 250 m real (the plains)"));
			T.Expect(Mean(Img, 0, XAt(400), XAt(900), Half) == 0.0 && Mean(Img, 1, XAt(400), XAt(900), Half) > 5.0, TEXT("E05 broadleaf only between 400 and 900 m"));
			T.Expect(Mean(Img, 0, XAt(2300), XAt(3000), Half) > 60.0, TEXT("E05 the conifer belt carries trees at 2,300-3,000 m"), FString::Printf(TEXT("mean %.1f"), Mean(Img, 0, XAt(2300), XAt(3000), Half)));
			T.Expect(Mean(Img, 1, XAt(1900), XAt(4400), Half) == 0.0, TEXT("E05 no broadleaf above 1,800 m"));
			T.Expect(Mean(Img, 0, XAt(3800), XAt(4400), Half) == 0.0, TEXT("E05 no conifer above the tree line (3,700 m)"));
			T.Expect(Mean(Img, 3, XAt(60), XAt(3900), Half) == 255.0, TEXT("E05 every texel up to 3,900 m is allowed (no road, gentle slope)"));
			T.Expect(Mean(Img, 3, XAt(4100), XAt(4400), Half) == 0.0, TEXT("E05 nothing is allowed above 4,000 m"));
			FHtsEnvImage Img2;
			FHtsEnvGen::Biome(Ramp, L, Img2, Rep, Err);
			T.Expect(Img.Px == Img2.Px, TEXT("E05 the biome is deterministic"));
		}
		{   // a road, a junction, a town, an earthwork and a cliff on the plain
			FHtsEnvTerrain Plain = MakeTerrain(PlainVerts, PlainQuad, [](double X, double Y) { return X > 40.0 && X < 60.0 && Y > 40.0 && Y < 60.0 ? PlainZ(0, 0) - 4.0 : PlainZ(0, 0); }, PlainZ);     // a cut of 4 m at (50, 50)
			FHtsEnvLayers L = PlainLayers();
			FHtsJunction J; J.X = 0.0; J.Y = -80.0; J.R = 6.0;
			L.Roads.Junctions.Add(J);
			FHtsEnvPlace Town; Town.X = -80.0; Town.Y = 80.0; Town.bHq = true;
			L.Places.Add(Town);
			FHtsEnvImage Img;
			FString Rep, Err;
			T.Expect(FHtsEnvGen::Biome(Plain, L, Img, Rep, Err), TEXT("E06 biome with a road"), Err);
			T.Expect(Px(Img, 0.0, 0.0, 3, PlainHalf) == 0 && Px(Img, 90.0, 0.0, 3, PlainHalf) == 0, TEXT("E06 nothing is allowed on the road"));
			T.Expect(Px(Img, 0.0, 8.0, 3, PlainHalf) == 0, TEXT("E06 nor on its verge (half width 3 + 1.5 + 4 = 8.5 m)"));
			T.Expect(Px(Img, 0.0, 14.0, 3, PlainHalf) == 255 && Px(Img, 0.0, -14.0, 3, PlainHalf) == 255, TEXT("E06 but 14 m from the road trees are allowed again"));
			T.Expect(Px(Img, 0.0, -80.0, 3, PlainHalf) == 0, TEXT("E06 nothing is allowed on a junction pad"));
			T.Expect(Px(Img, -80.0, 80.0, 3, PlainHalf) == 0 && Px(Img, -80.0, 40.0, 3, PlainHalf) == 0 && Px(Img, -80.0, 20.0, 3, PlainHalf) == 255, TEXT("E06 a district centre keeps a disc of 45 m free (40 m away: free of trees, 60 m away: allowed)"));
			T.Expect(Px(Img, 50.0, 50.0, 3, PlainHalf) == 0 && Px(Img, 50.0, 100.0, 3, PlainHalf) == 255, TEXT("E06 a cut deeper than 2.5 m stays bare"));
		}
		{   // land cover: farm and town carry no trees, scrub a third, mapped forest a floor
			FHtsEnvTerrain Plain = MakeTerrain(PlainVerts, PlainQuad, PlainZ, PlainZ);
			FHtsEnvLayers L;
			L.Res = PlainRes;
			L.LandCover.Init(0, PlainRes * PlainRes);
			for (int32 R = 0; R < PlainRes; ++R)
				for (int32 C = 0; C < PlainRes; ++C) L.LandCover[R * PlainRes + C] = C < 32 ? 4 : (C < 64 ? 1 : (C < 96 ? 2 : 0));
			FHtsEnvImage Img, Base;
			FString Rep, Err;
			FHtsEnvLayers NoLc;
			NoLc.Res = PlainRes;
			T.Expect(FHtsEnvGen::Biome(Plain, L, Img, Rep, Err) && FHtsEnvGen::Biome(Plain, NoLc, Base, Rep, Err), TEXT("E07 biome with a land cover"), Err);
			T.Expect(Mean(Img, 1, -PlainHalf, -PlainHalf + 60.0, PlainHalf) == 0.0, TEXT("E07 farmland carries no trees"));
			T.Expect(Mean(Img, 1, -PlainHalf + 64.0, 0.0, PlainHalf) > 100.0, TEXT("E07 mapped forest carries broadleaf at full strength (floor 0.55 where the belt says less)"), FString::Printf(TEXT("mean %.1f"), Mean(Img, 1, -PlainHalf + 64.0, 0.0, PlainHalf)));
			const double ScrubMean = Mean(Img, 1, 0.0 + 4.0, PlainHalf * 0.5 - 4.0, PlainHalf), OpenMean = Mean(Base, 1, 0.0 + 4.0, PlainHalf * 0.5 - 4.0, PlainHalf);
			T.Expect(OpenMean > 50.0 && ScrubMean <= 0.3 * OpenMean + 1.0, TEXT("E07 scrub carries at most a third of the strength of unmapped land"), FString::Printf(TEXT("scrub %.1f, unmapped %.1f"), ScrubMean, OpenMean));
			FHtsEnvLayers Wrong;
			Wrong.Res = PlainRes; Wrong.LandCover.Init(1, 100);
			T.Expect(!FHtsEnvGen::Biome(Plain, Wrong, Img, Rep, Err) && Err.Contains(TEXT("land cover")), TEXT("E07 a land cover raster of the wrong size is refused with a clear message"), Err);
		}
	}

	// -------------------------------------------------------------------------------------------- unit: ground
	void TestGround(FRun& T)
	{
		FHtsEnvTerrain Plain = MakeTerrain(PlainVerts, PlainQuad, [](double X, double Y) { return X > -30.0 && X < -5.0 && Y > -100.0 && Y < -70.0 ? PlainZ(0, 0) - 4.0 : PlainZ(0, 0); }, PlainZ);     // a cut of 4 m
		FHtsEnvLayers L = PlainLayers();
		L.LandCover.Init(0, PlainRes * PlainRes);                                // farm x, y in -112..-48; built-up x -112..-48, y 48..112; bare rock x, y 48..112
		for (int32 R = 0; R < PlainRes; ++R)
			for (int32 C = 0; C < PlainRes; ++C) L.LandCover[R * PlainRes + C] = (C >= 8 && C < 40 && R >= 8 && R < 40) ? 4 : ((C >= 8 && C < 40 && R >= 88 && R < 120) ? 5 : ((C >= 88 && C < 120 && R >= 88 && R < 120) ? 6 : 0));
		FHtsEnvImage G;
		FString Rep, Err;
		T.Expect(FHtsEnvGen::Ground(Plain, L, G, Rep, Err), TEXT("E08 ground texture"), Err);
		const double Hw = 3.0 + FHtsRoadClasses::Get(2).Shoulder;
		const double OnAxis = Px(G, 0.0, 0.5, 0, PlainHalf), At10 = Px(G, 0.0, 10.0, 0, PlainHalf), Far = Px(G, 0.0, 60.0, 0, PlainHalf);
		T.Expect(OnAxis < At10 && At10 < Far, TEXT("E08 the road distance grows with the distance from the road"), FString::Printf(TEXT("%d %d %d"), static_cast<int32>(OnAxis), static_cast<int32>(At10), static_cast<int32>(Far)));
		// the texel that holds (0, 0.5) has its centre at (1, 1) and the nearest stamped point of the road is (0, 0) or (2, 0): 1.41 m from the axis; the texel of (0, 10) is 11 m off
		T.Near(OnAxis, FMath::Clamp((FMath::Max(std::sqrt(2.0) - Hw, -4.0) + 4.0) / 32.0, 0.0, 1.0) * 255.0, 4.0, TEXT("E08 on the axis the distance is that of the texel centre minus the half width of the surface"));
		T.Near(At10, (std::sqrt(122.0) - Hw + 4.0) / 32.0 * 255.0, 4.0, TEXT("E08 10 m from the axis it is the distance of the texel centre minus the half width"));
		T.Expect(Far == 255, TEXT("E08 beyond 28 m the field saturates at 255"));
		T.Expect(Px(G, -80.0, -80.0, 1, PlainHalf) > 250 && Px(G, -80.0, 80.0, 1, PlainHalf) == 0, TEXT("E08 farmland (class 4) paints G"));
		T.Expect(Px(G, -80.0, 80.0, 2, PlainHalf) > 250 && Px(G, -80.0, -80.0, 2, PlainHalf) == 0, TEXT("E08 built-up land (class 5) paints B"));
		T.Expect(Px(G, 80.0, 80.0, 3, PlainHalf) > 250 && Px(G, 80.0, -80.0, 3, PlainHalf) == 0, TEXT("E08 bare rock (class 6) paints A"));
		T.Expect(Px(G, -17.0, -85.0, 3, PlainHalf) > 240 && Px(G, 60.0, -60.0, 3, PlainHalf) == 0, TEXT("E08 a cut of 4 m paints the bare channel A"));
		FHtsEnvImage G2;
		FHtsEnvGen::Ground(Plain, L, G2, Rep, Err);
		T.Expect(G.Px == G2.Px, TEXT("E08 the ground texture is deterministic"));
		// a tunnel changes nothing on the surface
		FHtsEnvLayers Tun = PlainLayers();
		Tun.Roads.Roads[0].bTunnel = true;
		FHtsEnvImage G3;
		FHtsEnvGen::Ground(Plain, Tun, G3, Rep, Err);
		T.Expect(Px(G3, 0.0, 0.5, 0, PlainHalf) == 255, TEXT("E08 a road in a tunnel leaves the surface alone"));
	}

	// -------------------------------------------------------------------------------------------- unit: blocked ground
	void TestBlocked(FRun& T)
	{
		FHtsEnvTerrain Plain = MakeTerrain(PlainVerts, PlainQuad, PlainZ, PlainZ);
		FHtsEnvLayers L;
		L.Res = PlainRes;
		TArray<FVector4d> River = { FVector4d(-100, -100, 40, 10), FVector4d(100, -100, 40, 10) };
		L.Rivers.Add(River);
		TArray<uint8> M;
		FHtsEnvGen::BlockedMask(Plain, L, M);
		auto At = [&](double X, double Y) { return M[FMath::Clamp(static_cast<int32>((Y + PlainHalf) / (2.0 * PlainHalf) * PlainRes), 0, PlainRes - 1) * PlainRes + FMath::Clamp(static_cast<int32>((X + PlainHalf) / (2.0 * PlainHalf) * PlainRes), 0, PlainRes - 1)]; };
		T.Expect(At(0, -100) && At(0, -107) && !At(0, -112) && !At(0, -80), TEXT("E09 a river of 10 m blocks its banks (5 m + 3.5 m)"));
		L.Rivers.Reset();
		TArray<FVector2d> Lake = { FVector2d(-40, -40), FVector2d(40, -40), FVector2d(40, 40), FVector2d(-40, 40) };
		L.Lakes.Add(Lake);
		L.bHasLakes = true;
		FHtsEnvGen::BlockedMask(Plain, L, M);
		int64 Count = 0;
		for (uint8 V : M) Count += V;
		T.Expect(At(0, 0) && At(39, 39) && !At(60, 0), TEXT("E09 a lake blocks its water"));
		T.Expect(Count >= 40 * 40 && Count <= 44 * 44, TEXT("E09 an 80 m square lake blocks about 1,600 texels of 2 m plus a shore of one texel"), FString::Printf(TEXT("%lld"), Count));
		L.Lakes.Reset();
		L.Houses.Add(FVector2d(70, 70));
		FHtsEnvLandmark Lm; Lm.X = -70; Lm.Y = 70; Lm.R = 4;
		L.Landmarks.Add(Lm);
		FHtsEnvGen::BlockedMask(Plain, L, M);
		T.Expect(At(70, 70) && At(75, 70) && !At(80, 70), TEXT("E09 a house keeps 7 m free"));
		T.Expect(At(-70, 70) && At(-70, 80) && !At(-70, 90), TEXT("E09 a landmark keeps its radius plus 8 m free"));
		L.bHasLakes = true;
		FHtsEnvGen::BlockedMask(Plain, L, M);
		T.Expect(At(70, 70) && At(-70, 70), TEXT("E09 the shore growth keeps what is blocked"));
		// a polygon and points outside the landscape or not numbers do no harm
		L.Lakes.Add({ FVector2d(1e12, 1e12), FVector2d(2e12, 1e12), FVector2d(2e12, 2e12) });
		L.Lakes.Add({ FVector2d(NAN, 0), FVector2d(1, 1), FVector2d(2, 5) });
		L.Houses.Add(FVector2d(NAN, NAN)); L.Houses.Add(FVector2d(1e15, -1e15));
		TArray<FVector4d> Bad = { FVector4d(NAN, 0, 0, 5), FVector4d(10, 10, 0, 5) };
		L.Rivers.Add(Bad);
		L.Rivers.Add({ FVector4d(1e13, 0, 0, 5), FVector4d(2e13, 0, 0, 5) });
		FHtsEnvGen::BlockedMask(Plain, L, M);
		T.Expect(M.Num() == PlainRes * PlainRes && At(70, 70), TEXT("E09 break: NaN and far away coordinates in the vector layers do no harm"));
	}

	// -------------------------------------------------------------------------------------------- unit + integration: forest and rocks
	void TestForestAndRocks(FRun& T)
	{
		FHtsEnvTerrain Hill = MakeTerrain(PlainVerts, PlainQuad, [](double X, double) { return PlainZ(0, 0) + FMath::Clamp(X - 20.0, 0.0, 30.0); }, PlainZ);                  // a ramp of slope 1.0 between x = 20 and 50, flat elsewhere
		FHtsEnvLayers L = PlainLayers();
		TArray<FVector4d> River = { FVector4d(-120, -70, 40, 8), FVector4d(0, -70, 40, 8) };
		L.Rivers.Add(River);
		L.Lakes.Add({ FVector2d(-100, 60), FVector2d(-60, 60), FVector2d(-60, 100), FVector2d(-100, 100) });
		L.bHasLakes = true;
		L.Houses.Add(FVector2d(-60, -30));
		FHtsEnvImage Biome, Ground;
		FString Rep, Err;
		T.Expect(FHtsEnvGen::Biome(Hill, L, Biome, Rep, Err) && FHtsEnvGen::Ground(Hill, L, Ground, Rep, Err), TEXT("E10 biome and ground for the forest"), Err);
		FHtsForestOptions Fo;
		FHtsEnvInstances F1;
		T.Expect(FHtsEnvGen::Forest(Hill, L, Biome, Fo, F1, Err), TEXT("E10 forest"), Err);
		const TArray<FInst> Trees = Flat(F1);
		T.Expect(Trees.Num() > 100, TEXT("E10 the plain grows a forest"), FString::Printf(TEXT("%d trees"), Trees.Num()));
		int32 Con = 0, OnRoad = 0, InRiver = 0, InLake = 0, InHouse = 0, Edge = 0;
		for (const FInst& I : Trees)
		{
			Con += I.Mesh.StartsWith(TEXT("CO_")) ? 1 : 0;
			OnRoad += FMath::Abs(I.Y) < 8.0 ? 1 : 0;
			InRiver += (I.X < 4.0 && FMath::Abs(I.Y + 70.0) < 7.0) ? 1 : 0;
			InLake += (I.X > -102.0 && I.X < -58.0 && I.Y > 58.0 && I.Y < 102.0) ? 1 : 0;
			InHouse += Dist2D(I.X, I.Y, -60, -30) < 6.0 ? 1 : 0;
			Edge += (FMath::Abs(I.X) > PlainHalf - 24.0 || FMath::Abs(I.Y) > PlainHalf - 24.0) ? 1 : 0;
		}
		T.Expect(Con == 0, TEXT("E10 only broadleaf trees at 400 m real"), FString::Printf(TEXT("%d conifers"), Con));
		T.Expect(OnRoad == 0 && InRiver == 0 && InLake == 0 && InHouse == 0 && Edge == 0, TEXT("E10 no tree in the road, the river, the lake, the house or at the landscape edge"), FString::Printf(TEXT("%d %d %d %d %d"), OnRoad, InRiver, InLake, InHouse, Edge));
		bool bSeparate = true;
		for (int32 A = 0; A < Trees.Num() && bSeparate; ++A)
			for (int32 B = A + 1; B < Trees.Num(); ++B)
				if (Dist2D(Trees[A].X, Trees[A].Y, Trees[B].X, Trees[B].Y) < 6.8 - 0.02) { bSeparate = false; break; }
		T.Expect(bSeparate, TEXT("E10 no two crowns overlap"));
		const double Ha = (PlainHalf * 2.0) * (PlainHalf * 2.0) / 10000.0;
		T.Expect(Trees.Num() / Ha > 20.0 && Trees.Num() / Ha < 170.0, TEXT("E10 a plausible stem density"), FString::Printf(TEXT("%.0f per ha"), Trees.Num() / Ha));
		FHtsEnvInstances F2;
		FHtsEnvGen::Forest(Hill, L, Biome, Fo, F2, Err);
		T.Expect(F2.Total == F1.Total && Flat(F2).Num() == Trees.Num(), TEXT("E10 the forest is deterministic"));
		FHtsForestOptions Fb = Fo;
		Fb.BandRows = 25;
		FHtsEnvInstances F3;
		FHtsEnvGen::Forest(Hill, L, Biome, Fb, F3, Err);
		T.Expect(FMath::Abs(F3.Total - F1.Total) <= F1.Total / 50 + 2, TEXT("E10 the bands join without seams (within 2 %)"), FString::Printf(TEXT("%lld vs %lld"), F3.Total, F1.Total));
		int64 Blocks = F1.Blocks.Num();
		T.Expect(Blocks == 1, TEXT("E10 a 256 m landscape is one block of 2 km"), FString::Printf(TEXT("%lld"), Blocks));

		FHtsRockOptions Ro;
		Ro.BigPerHa = 60.0; Ro.SmallPerKm = 200.0;
		FHtsEnvInstances Big, Small;
		T.Expect(FHtsEnvGen::Rocks(Hill, L, Ground, Ro, Big, Small, Err), TEXT("E11 rocks"), Err);
		const TArray<FInst> B = Flat(Big), S = Flat(Small);
		T.Expect(B.Num() > 3, TEXT("E11 the steep slope carries cliff faces and boulders"), FString::Printf(TEXT("%d"), B.Num()));
		T.Expect(S.Num() > 3, TEXT("E11 the verge of the road carries medium rocks"), FString::Printf(TEXT("%d"), S.Num()));
		int32 BigFlat = 0, RockInRoad = 0, RockWet = 0;
		for (const FInst& I : B) { BigFlat += (I.X < 14.0 && I.Y < 14.0) ? 1 : 0; }
		for (const FInst& I : B) { RockInRoad += FMath::Abs(I.Y) < 3.0 + 1.0 + 2.5 ? 1 : 0; RockWet += (I.X < 4.0 && FMath::Abs(I.Y + 70.0) < 7.0) ? 1 : 0; }
		for (const FInst& I : S) { RockInRoad += FMath::Abs(I.Y) < 3.0 + 1.0 + 2.5 ? 1 : 0; RockWet += (I.X < 4.0 && FMath::Abs(I.Y + 70.0) < 7.0) ? 1 : 0; }
		T.Expect(BigFlat == 0, TEXT("E11 no cliff faces on the flat plain"));
		T.Expect(RockInRoad == 0 && RockWet == 0, TEXT("E11 no rock on the road, its shoulder and the margin, none in the river"), FString::Printf(TEXT("%d %d"), RockInRoad, RockWet));
		bool bNames = true;
		for (const FInst& I : B) bNames &= I.Mesh.StartsWith(TEXT("RK_Cliff")) || I.Mesh.StartsWith(TEXT("RK_Large"));
		for (const FInst& I : S) bNames &= I.Mesh.StartsWith(TEXT("RK_Med")) || I.Mesh.StartsWith(TEXT("RK_Group"));
		T.Expect(bNames, TEXT("E11 big and small rocks come from their own tables"));
		// E12 a rock on a slope sits with its downhill edge on the ground: the smallest big rock reaches 1.6 m (0.8 x its radius of 2 m) from its middle, so its base lies no higher than the ramp there
		// (the hero road, shot_82: a slab of 4.9 m radius sunk by 22 % of its height at its middle hung 4 m over a 45 degree cut)
		int32 Hanging = 0;
		double Worst = 0.0;
		for (const FInst& I : B)
		{
			const double Downhill = PlainZ(0, 0) + FMath::Clamp(I.X - 1.6 - 20.0, 0.0, 30.0);
			if (I.Z > Downhill + 0.05) { ++Hanging; Worst = FMath::Max(Worst, I.Z - Downhill); }
		}
		T.Expect(Hanging == 0, TEXT("E12 no big rock hangs over the slope (its base no higher than the ground at its downhill edge)"), FString::Printf(TEXT("%d of %d rocks, worst %.2f m"), Hanging, B.Num(), Worst));
	}

	// -------------------------------------------------------------------------------------------- break attempts
	void TestBreak(FRun& T, const FString& Work)
	{
		FHtsEnvTerrain Plain = MakeTerrain(PlainVerts, PlainQuad, PlainZ, PlainZ);
		FHtsEnvImage Img;
		FString Rep, Err;
		{   // the inputs that are missing or the wrong size
			FHtsEnvTerrain NoBase = Plain; NoBase.Base.Reset();
			T.Expect(!FHtsEnvGen::Biome(NoBase, PlainLayers(), Img, Rep, Err) && Err.Contains(TEXT("natural")), TEXT("B01 no natural ground: refused, and the message says which"), Err);
			FHtsEnvTerrain Short = Plain; Short.Carved.SetNum(1000);
			T.Expect(!FHtsEnvGen::Biome(Short, PlainLayers(), Img, Rep, Err) && Err.Contains(TEXT("carved")), TEXT("B01 carved heights of the wrong size: refused"), Err);
			FHtsEnvLayers Tiny = PlainLayers(); Tiny.Res = 4;
			T.Expect(!FHtsEnvGen::Ground(Plain, Tiny, Img, Rep, Err), TEXT("B01 a texture of 4 texels: refused"), Err);
			FHtsEnvImage Wrong; Wrong.Init(10, 10, 4);
			FHtsEnvInstances Out;
			T.Expect(!FHtsEnvGen::Forest(Plain, PlainLayers(), Wrong, FHtsForestOptions(), Out, Err) && Err.Contains(TEXT("biome")), TEXT("B02 a biome texture of the wrong size: forest refused"), Err);
			FHtsEnvInstances B, S;
			T.Expect(!FHtsEnvGen::Rocks(Plain, PlainLayers(), Wrong, FHtsRockOptions(), B, S, Err) && Err.Contains(TEXT("ground")), TEXT("B02 a ground texture of the wrong size: rocks refused"), Err);
			FHtsForestOptions Bad; Bad.CellM = 0.1;
			T.Expect(!FHtsEnvGen::Forest(Plain, PlainLayers(), Wrong, Bad, Out, Err), TEXT("B02 a cell of 10 cm: refused"), Err);
			FHtsEnvLayers Giant = PlainLayers(); Giant.Res = 100000;
			T.Expect(!FHtsEnvGen::Biome(Plain, Giant, Img, Rep, Err) && !FHtsEnvGen::Ground(Plain, Giant, Img, Rep, Err) && !FHtsEnvGen::Forest(Plain, Giant, Wrong, FHtsForestOptions(), Out, Err), TEXT("B02 a texture of 100,000 texels: refused (Res * Res would overflow int32)"), Err);
			FHtsEnvLayers Missing;
			T.Expect(!Missing.LoadAll(Work / TEXT("does_not_exist.json"), Work, FString(), Err) && Err.Contains(TEXT("does_not_exist")), TEXT("B03 a missing road file: a clear message"), Err);
			FHtsEnvTerrain Loaded;
			T.Expect(!Loaded.Load(Work / TEXT("nope.r16"), FString(), Err) && Err.Contains(TEXT("nope.r16")), TEXT("B03 a missing r16: a clear message"), Err);
			TArray<uint8> Npy;
			T.Expect(!FHtsEnvLayers::LoadNpyU8(Work / TEXT("nope.npy"), 64, Npy, Err), TEXT("B03 a missing npy: refused"), Err);
		}
		{   // files on disk that are truncated or not what they say
			IFileManager::Get().MakeDirectory(*Work, true);
			TArray<uint8> Junk = { 1, 2, 3, 4, 5 };
			FFileHelper::SaveArrayToFile(Junk, *(Work / TEXT("short.r16")));
			FHtsEnvTerrain T2;
			T.Expect(!T2.Load(Work / TEXT("short.r16"), FString(), Err) && Err.Contains(TEXT("bytes")), TEXT("B04 a truncated r16: refused with the size"), Err);
			FFileHelper::SaveArrayToFile(Junk, *(Work / TEXT("junk.npy")));
			TArray<uint8> Npy;
			T.Expect(!FHtsEnvLayers::LoadNpyU8(Work / TEXT("junk.npy"), 64, Npy, Err) && Err.Contains(TEXT("not a .npy")), TEXT("B04 a file that is not a .npy: refused"), Err);
			FFileHelper::SaveStringToFile(TEXT("{\"roads\": [ {\"pts\": [[1,2"), *(Work / TEXT("cut.json")));
			FHtsEnvLayers L;
			T.Expect(!L.LoadAll(Work / TEXT("cut.json"), Work, FString(), Err), TEXT("B04 a cut off JSON file: refused"), Err);
		}
		{   // roads with nothing, one point, repeated points, NaN, far away
			FHtsEnvLayers L;
			L.Res = PlainRes;
			L.Roads.Roads.Add(MakeRoad(1, 2, 6.0, {}));
			L.Roads.Roads.Add(MakeRoad(2, 2, 6.0, { FVector3d(0, 0, 40) }));
			L.Roads.Roads.Add(MakeRoad(3, 2, 6.0, { FVector3d(10, 10, 40), FVector3d(10, 10, 40), FVector3d(10, 10, 40) }));
			L.Roads.Roads.Add(MakeRoad(4, 2, 6.0, { FVector3d(NAN, 0, 40), FVector3d(5, 5, 40) }));
			L.Roads.Roads.Add(MakeRoad(5, 2, 6.0, { FVector3d(1e12, 1e12, 40), FVector3d(-1e12, 5, 40) }));
			L.Roads.Roads.Add(MakeRoad(6, 99, -5.0, { FVector3d(0, 20, 40), FVector3d(40, 20, 40) }));
			FHtsJunction J; J.X = NAN; J.Y = 1e30; J.R = 1e30; L.Roads.Junctions.Add(J);
			FHtsEnvPlace P; P.X = NAN; P.Y = 0; P.bHq = true; L.Places.Add(P);
			L.Roads.Reindex();
			T.Expect(FHtsEnvGen::Biome(Plain, L, Img, Rep, Err), TEXT("B05 biome: roads with no, one, repeated, NaN and far away points"), Err);
			FHtsEnvImage G;
			T.Expect(FHtsEnvGen::Ground(Plain, L, G, Rep, Err), TEXT("B05 ground: the same"), Err);
			T.Expect(Img.Px.Num() == PlainRes * PlainRes * 4 && G.Px.Num() == PlainRes * PlainRes * 4, TEXT("B05 the textures keep their size"));
		}
		{   // an empty biome grows nothing; a landscape of one height has no slope; a landscape of the lowest and the highest value
			FHtsEnvImage Empty;
			Empty.Init(PlainRes, PlainRes, 4);
			FHtsEnvInstances F;
			T.Expect(FHtsEnvGen::Forest(Plain, PlainLayers(), Empty, FHtsForestOptions(), F, Err) && F.Total == 0, TEXT("B06 an empty biome: no trees, no failure"), Err);
			FHtsEnvTerrain Lo = Plain, Hi = Plain;
			for (uint16& V : Lo.Carved) V = 0;
			for (uint16& V : Hi.Carved) V = 65535;
			FHtsEnvLayers L = PlainLayers();
			FHtsEnvImage B1, B2;
			T.Expect(FHtsEnvGen::Biome(Lo, L, B1, Rep, Err) && FHtsEnvGen::Biome(Hi, L, B2, Rep, Err), TEXT("B06 biome on the lowest and the highest height values"), Err);
			T.Expect(FHtsEnvGen::Forest(Hi, L, B2, FHtsForestOptions(), F, Err), TEXT("B06 forest on the highest ground"), Err);
			FHtsEnvInstances F2, Rb, Rs;
			FHtsForestOptions Huge; Huge.CellM = 5000.0; Huge.BlockM = 10.0; Huge.BandRows = 100000;
			T.Expect(FHtsEnvGen::Forest(Plain, L, B1, Huge, F2, Err), TEXT("B07 a cell larger than the landscape, a block of 10 m, a band of 100,000 rows"), Err);
			FHtsRockOptions Ro; Ro.BlockM = 1.0; Ro.BigPerHa = 1e9; Ro.SmallPerKm = 1e9;
			FHtsEnvImage G;
			FHtsEnvGen::Ground(Plain, L, G, Rep, Err);
			T.Expect(FHtsEnvGen::Rocks(Plain, L, G, Ro, Rb, Rs, Err), TEXT("B07 rocks with absurd densities and blocks of 1 m"), Err);
			T.Expect(Rb.Total == 0 || Flat(Rb).Num() == Rb.Total, TEXT("B07 the counts agree with the instances"));
		}
		{   // writing: the block file reads back, a path that cannot be written is reported
			FHtsEnvInstances F;
			F.Add(TEXT("BL_01"), 10.123, -20.456, 30.0, 45.55, 1.0, 2000.0, 8128.0);
			F.Add(TEXT("BL_01"), -5.0, 7.0, 31.0, 90.0, 0.9, 2000.0, 8128.0);
			F.Add(TEXT("CO_Pine_01"), 5.0, 5.0, 3.0, 1.0, 2.0, 2000.0, 8128.0);
			T.Expect(F.Blocks.Num() == 1 && F.Total == 3 && F.PerMesh[TEXT("BL_01")] == 2, TEXT("B08 instances are counted per mesh and per block"));
			const FString File = Work / TEXT("block_test.json");
			T.Expect(FHtsEnvGen::SaveBlock(F.Blocks.CreateConstIterator().Value(), File, Err), TEXT("B08 the block is written"), Err);
			FHtsInstanceFile Back;
			T.Expect(Back.Load(File, Err) && Back.MeshCount() == 2 && Back.Count() == 3, TEXT("B08 and read back by the loader of the guard"), Err);
			FString Text;
			FFileHelper::LoadFileToString(Text, *File);
			T.Expect(Text.StartsWith(TEXT("{\"BL_01\":[[10.12,-20.46,30.0,45.55,1.0,1.0,1.0],")), TEXT("B08 two decimals, trailing zeros dropped, like the Python files"), Text.Left(80));
			FHtsEnvInstances Odd;
			const TCHAR Dq = 34, Bsl = 92;                                                                    // the mesh name holds a double quote and a backslash
			const FString OddName = FString::Printf(TEXT("Odd%cName%cx"), Dq, Bsl);
			Odd.Add(OddName, 1.0, 2.0, 3.0, 4.0, 1.0, 2000.0, 8128.0);
			T.Expect(FHtsEnvGen::SaveBlock(Odd.Blocks.CreateConstIterator().Value(), Work / TEXT("block_odd.json"), Err), TEXT("B08 a block with a quote and a backslash in a mesh name is written"), Err);
			FString OddText;
			FFileHelper::LoadFileToString(OddText, *(Work / TEXT("block_odd.json")));
			const FString WantName = FString::Printf(TEXT("{%cOdd%c%cName%c%cx%c:[["), Dq, Bsl, Dq, Bsl, Bsl, Dq);
			T.Expect(OddText.StartsWith(WantName), TEXT("B08 and the name is escaped like json.dump does"), OddText.Left(40));
		}
	}
	// -------------------------------------------------------------------------------------------- break: layer files with odd content
	void TestOddLayers(FRun& T, const FString& Work)
	{
		const FString Dir = Work / TEXT("odd_layers");
		IFileManager::Get().MakeDirectory(*Dir, true);
		auto Put = [&](const TCHAR* Name, const TCHAR* Text) { FFileHelper::SaveStringToFile(FString(Text), *(Dir / Name)); };
		Put(TEXT("roads.json"), TEXT("{\"roads\":[1,null,\"x\",{\"uid\":1,\"pts\":[[1,2,3],[\"a\",2,3],[1,2],5,null,[1,2,\"c\"]]},{\"uid\":2,\"cls\":99,\"width\":-3,\"pts\":5}],\"junctions\":[7,{\"x\":1,\"y\":2,\"arms\":[[1,0],[\"a\",1],5],\"ends\":[[1,2,3,4],[1,2,\"x\",4],7]}]}"));
		Put(TEXT("kumaon_places.json"), TEXT("{\"places\":[3,null,{\"x\":\"a\",\"y\":null,\"hq\":5,\"importance\":\"b\"},{\"x\":1,\"y\":2,\"hq\":true}]}"));
		Put(TEXT("kumaon_rivers.json"), TEXT("{\"rivers\":[5,{\"pts\":5},{\"pts\":[[1,2,3,4],[1,2,3],[\"a\",2,3,4],null,[1,2,3,\"w\"]]},{\"name\":\"no points\"}]}"));
		Put(TEXT("kumaon_lakes.json"), TEXT("{\"lakes\":[1,{\"pts\":\"x\"},{\"pts\":[[1,2],[3],[\"q\",1],[4,5],[6,7]]}]}"));
		Put(TEXT("landmark_placements.json"), TEXT("[1,null,{\"x\":\"a\"},{\"x\":1,\"y\":2,\"r\":3}]"));
		Put(TEXT("villages.json"), TEXT("{\"TestHouse\":[[1,2,3],[4,5,6]],\"Empty\":[],\"Short\":[[1]]}"));
		FHtsEnvLayers L;
		L.Res = 64;
		FString Err;
		T.Expect(L.LoadAll(Dir / TEXT("roads.json"), Dir, Dir / TEXT("villages.json"), Err), TEXT("B09 layer files full of odd entries are read without a crash"), Err);
		T.Expect(L.Roads.Roads.Num() >= 1 && L.Places.Num() >= 1 && L.Rivers.Num() >= 1 && L.Lakes.Num() >= 1 && L.Landmarks.Num() >= 1 && L.Houses.Num() == 2, TEXT("B09 and what is good in them is kept"),
			FString::Printf(TEXT("roads %d places %d rivers %d lakes %d landmarks %d houses %d"), L.Roads.Roads.Num(), L.Places.Num(), L.Rivers.Num(), L.Lakes.Num(), L.Landmarks.Num(), L.Houses.Num()));
		T.Expect(L.Roads.Roads[0].Pts.Num() == 1, TEXT("B09 of the road points only the one made of three numbers stays"), FString::Printf(TEXT("%d"), L.Roads.Roads[0].Pts.Num()));
		FFileHelper::SaveStringToFile(TEXT("[1,2,3]"), *(Dir / TEXT("array_roads.json")));
		FHtsEnvLayers L2;
		T.Expect(!L2.LoadAll(Dir / TEXT("array_roads.json"), Dir, FString(), Err), TEXT("B09 a road file that is an array: refused"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"landmarks\": []}"), *(Dir / TEXT("landmark_placements.json")));
		FHtsEnvLayers L3;
		T.Expect(!L3.LoadAll(Dir / TEXT("roads.json"), Dir, FString(), Err) && Err.Contains(TEXT("list of landmarks")), TEXT("B09 a landmark file that is not a list: refused with a message, not silently empty"), Err);
		FFileHelper::SaveStringToFile(TEXT("[{\"x\":1,\"y\":2,\"r\":3}]"), *(Dir / TEXT("landmark_placements.json")));
		T.Expect(L.LoadAll(Dir / TEXT("roads.json"), Dir, Dir / TEXT("villages.json"), Err) && L.Landmarks.Num() == 1 && L.Houses.Num() == 2, TEXT("B09 a second LoadAll on the same object replaces the layers, it does not append"), FString::Printf(TEXT("%d landmarks %d houses"), L.Landmarks.Num(), L.Houses.Num()));
	}

	// -------------------------------------------------------------------------------------------- land cover
	FString LcRing(double X0, double Y0, double X1, double Y1, const FHtsGeoRef& Geo)
	{
		const double Pts[5][2] = { { X0, Y0 }, { X1, Y0 }, { X1, Y1 }, { X0, Y1 }, { X0, Y0 } };
		FString S = TEXT("[");
		for (int32 I = 0; I < 5; ++I)
		{
			const FVector2d L = Geo.GameToLatLon(FVector2d(Pts[I][0], Pts[I][1]));
			S += FString::Printf(TEXT("%s{\"lat\":%.8f,\"lon\":%.8f}"), I ? TEXT(",") : TEXT(""), L.X, L.Y);
		}
		return S + TEXT("]");
	}

	FString LcEl(const TCHAR* Tags, double X0, double Y0, double X1, double Y1, const FHtsGeoRef& Geo)
	{
		return FString::Printf(TEXT("{\"type\":\"way\",\"tags\":{%s},\"geometry\":%s}"), Tags, *LcRing(X0, Y0, X1, Y1, Geo));
	}

	void TestLandCover(FRun& T, const FString& Work)
	{
		IFileManager::Get().MakeDirectory(*Work, true);
		FHtsGeoRef Geo;
		Geo.LandscapeVerts = 129; Geo.LandscapeQuadM = 2.0;                              // 256 m, 64 texels of 4 m
		const int32 Res = 64;
		auto Class = [&](const TArray<uint8>& Img, double X, double Y) { return static_cast<int32>(Img[FMath::Clamp(static_cast<int32>((Y + 128.0) / 4.0), 0, Res - 1) * Res + FMath::Clamp(static_cast<int32>((X + 128.0) / 4.0), 0, Res - 1)]); };
		auto Load = [&](const FString& Elements, TArray<FHtsLandPoly>& Out, FString& Err)
		{
			const FString File = Work / TEXT("landcover_test.json");
			FFileHelper::SaveStringToFile(TEXT("{\"version\":0.6,\"elements\":[") + Elements + TEXT("]}"), *File);
			return FHtsEnvGen::LoadLandCover(File, Geo, Res, Out, Err);
		};
		FString Err;
		TArray<FHtsLandPoly> Polys;
		TArray<uint8> Img;
		const FString E1 = LcEl(TEXT("\"landuse\":\"farmland\""), -100, -100, 20, 20, Geo) + TEXT(",") + LcEl(TEXT("\"landuse\":\"forest\""), -60, -60, 60, 60, Geo) + TEXT(",") +
			LcEl(TEXT("\"landuse\":\"residential\""), -20, -20, 20, 20, Geo) + TEXT(",") + LcEl(TEXT("\"natural\":\"bare_rock\""), 70, 70, 110, 110, Geo) + TEXT(",") +
			LcEl(TEXT("\"landuse\":\"reservoir\""), -120, 70, -80, 110, Geo) + TEXT(",") + LcEl(TEXT("\"landuse\":\"reservoir\",\"natural\":\"wood\""), 30, -110, 70, -70, Geo) + TEXT(",") +
			LcEl(TEXT("\"landuse\":\"residential\",\"natural\":\"wood\""), -120, 30, -80, 60, Geo) + TEXT(",") + LcEl(TEXT("\"leisure\":\"park\""), 80, -110, 120, -70, Geo) + TEXT(",") +
			LcEl(TEXT("\"natural\":\"scrub\""), -90, -90, -70, -70, Geo) + TEXT(",") + LcEl(TEXT("\"highway\":\"residential\""), 0, 100, 20, 120, Geo);
		T.Expect(Load(E1, Polys, Err), TEXT("L01 land cover file with ten elements"), Err);
		T.Expect(Polys.Num() == 8, TEXT("L01 eight polygons: the reservoir and the road are not land cover"), FString::Printf(TEXT("%d"), Polys.Num()));
		FHtsEnvGen::PaintLandCover(Polys, Res, Img);
		T.Expect(Class(Img, -90, -30) == 4 && Class(Img, 0, 40) == 1 && Class(Img, 0, 0) == 5 && Class(Img, 90, 90) == 6, TEXT("L02 farmland, forest, built-up and bare rock in their places, the built-up land and the rock on top"));
		T.Expect(Class(Img, -50, -50) == 1, TEXT("L02 forest paints over farmland"));
		T.Expect(Class(Img, -80, -80) == 4, TEXT("L02 farmland paints over scrub (the order is grass, scrub, farmland, forest, wetland, bare, built-up)"), FString::Printf(TEXT("%d"), Class(Img, -80, -80)));
		T.Expect(Class(Img, -100, 90) == 0, TEXT("L02 a reservoir is not land cover"));
		T.Expect(Class(Img, 50, -90) == 1, TEXT("L02 a reservoir that is also a wood falls through to the wood"));
		T.Expect(Class(Img, -100, 45) == 5, TEXT("L02 landuse comes before natural"));
		T.Expect(Class(Img, 100, -90) == 3 && Class(Img, 10, 110) == 0, TEXT("L02 a park is grass, a road is nothing"));
		TArray<uint8> Img2;
		FHtsEnvGen::PaintLandCover(Polys, Res, Img2);
		T.Expect(Img == Img2, TEXT("L02 painting is deterministic"));
		{   // a square of 40 x 40 texels paints 1,600 texels, whatever order the polygons of its class come in
			TArray<FHtsLandPoly> Two;
			FHtsLandPoly Small; Small.Class = 4; Small.Px = { FVector2d(30, 30), FVector2d(34, 30), FVector2d(34, 34), FVector2d(30, 34) };
			FHtsLandPoly Large; Large.Class = 4; Large.Px = { FVector2d(10, 10), FVector2d(50, 10), FVector2d(50, 50), FVector2d(10, 50) };
			Two.Add(Small); Two.Add(Large);
			TArray<uint8> I3;
			FHtsEnvGen::PaintLandCover(Two, Res, I3);
			int32 N = 0;
			for (uint8 V : I3) N += V == 4 ? 1 : 0;
			T.Expect(N == 40 * 40, TEXT("L03 a square of 40 x 40 texels paints 1,600 texels"), FString::Printf(TEXT("%d"), N));
		}
		{   // numpy file round trip
			const FString File = Work / TEXT("landcover_test.npy");
			T.Expect(FHtsEnvGen::SaveNpyU8(File, Res, Img, Err), TEXT("L04 .npy written"), Err);
			TArray<uint8> Back;
			T.Expect(FHtsEnvLayers::LoadNpyU8(File, Res, Back, Err) && Back == Img, TEXT("L04 and read back identical"), Err);
			TArray<uint8> Bytes;
			FFileHelper::LoadFileToArray(Bytes, *File);
			T.Expect((Bytes.Num() - Res * Res) % 64 == 0 && Bytes[0] == 0x93 && Bytes[Bytes.Num() - Res * Res - 1] == '\n', TEXT("L04 the header is a multiple of 64 bytes and ends in a line feed (as numpy writes it)"));
			TArray<uint8> Wrong;
			T.Expect(!FHtsEnvLayers::LoadNpyU8(File, 32, Wrong, Err) && Err.Contains(TEXT("shape")), TEXT("L04 a raster of another size is refused"), Err);
			T.Expect(!FHtsEnvGen::SaveNpyU8(File, Res, Wrong, Err), TEXT("L04 an image of the wrong size is not written"), Err);
		}
		{   // break attempts
			T.Expect(!FHtsEnvGen::LoadLandCover(Work / TEXT("none.json"), Geo, Res, Polys, Err) && Err.Contains(TEXT("none.json")), TEXT("L05 missing file: a clear message"), Err);
			FFileHelper::SaveStringToFile(TEXT("{\"version\":1}"), *(Work / TEXT("noelements.json")));
			T.Expect(!FHtsEnvGen::LoadLandCover(Work / TEXT("noelements.json"), Geo, Res, Polys, Err) && Err.Contains(TEXT("elements")), TEXT("L05 no elements array: a clear message"), Err);
			FFileHelper::SaveStringToFile(TEXT("{\"elements\":[{\"tags\":{\"landuse\":\"fo"), *(Work / TEXT("cut.json")));
			T.Expect(!FHtsEnvGen::LoadLandCover(Work / TEXT("cut.json"), Geo, Res, Polys, Err), TEXT("L05 a cut off file: refused"), Err);
			const FString Odd = FString(TEXT("1,null,\"x\",[],{},{\"tags\":5,\"geometry\":[]},{\"tags\":{\"landuse\":\"forest\"}},{\"tags\":{\"landuse\":\"forest\"},\"geometry\":5},{\"tags\":{\"landuse\":\"forest\"},\"geometry\":[1,2,3,4]},")) +
				TEXT("{\"tags\":{\"landuse\":\"forest\"},\"geometry\":[{\"lat\":\"a\",\"lon\":1},{\"lat\":1,\"lon\":1},{\"lat\":1,\"lon\":2},{\"lat\":2,\"lon\":2}]},{\"tags\":{\"landuse\":7},\"geometry\":[{\"lat\":1,\"lon\":1},{\"lat\":1,\"lon\":2},{\"lat\":2,\"lon\":2},{\"lat\":1,\"lon\":1}]},") +
				TEXT("{\"tags\":{\"landuse\":\"forest\"},\"geometry\":[{\"lat\":1e300,\"lon\":1e300},{\"lat\":1e300,\"lon\":-1e300},{\"lat\":-1e300,\"lon\":-1e300},{\"lat\":1e300,\"lon\":1e300}]},") +
				TEXT("{\"tags\":{\"landuse\":\"forest\"},\"geometry\":[{\"lat\":0,\"lon\":0},{\"lat\":0,\"lon\":0},{\"lat\":0,\"lon\":0},{\"lat\":0,\"lon\":0}]}");
			T.Expect(Load(Odd, Polys, Err), TEXT("L05 odd elements (numbers, nulls, wrong types, missing parts, far away, no area): no crash, no failure"), Err);
			FHtsEnvGen::PaintLandCover(Polys, Res, Img);
			T.Expect(Img.Num() == Res * Res, TEXT("L05 and the raster is painted"));
			FHtsLandPoly Huge; Huge.Class = 5; Huge.Px = { FVector2d(-1e12, -1e12), FVector2d(1e12, -1e12), FVector2d(1e12, 1e12), FVector2d(-1e12, 1e12) };
			TArray<FHtsLandPoly> One = { Huge };
			FHtsEnvGen::PaintLandCover(One, Res, Img);
			T.Expect(Img[0] == 5 && Img[Res * Res - 1] == 5, TEXT("L05 a polygon far larger than the landscape fills it"));
			FHtsLandPoly Flat; Flat.Class = 5; Flat.Px = { FVector2d(5, 5), FVector2d(9, 5), FVector2d(12, 5) };
			One = { Flat };
			FHtsEnvGen::PaintLandCover(One, Res, Img);
			int32 Painted = 0;
			for (uint8 V : Img) Painted += V ? 1 : 0;
			T.Expect(Painted == 0, TEXT("L05 a polygon without area paints nothing"));
		}
	}

#include "HtsEnvWaterTests.inc"
#include "HtsEnvLandmarkTests.inc"
#include "HtsEnvPlacesTests.inc"
#include "HtsTerrainTests.inc"
#include "HtsBuildingInputFilesTests.inc"
#include "HtsOsmBridgeFileTests.inc"
#include "HtsEnvSpeciesTests.inc"
#include "HtsFuelStationTests.inc"
}

bool HtsEnvTest::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	FRun T;
	const double T0 = FPlatformTime::Seconds();
	TestRandom(T);
	TestThin(T);
	TestBiome(T);
	TestGround(T);
	TestBlocked(T);
	TestForestAndRocks(T);
	TestHimalayanSpecies(T);
	TestBreak(T, WorkFolder);
	TestOddLayers(T, WorkFolder);
	TestLandCover(T, WorkFolder);
	TestWater(T, WorkFolder);
	TestLandmarks(T, WorkFolder);
	TestPlaces(T, WorkFolder);
	TestTerrain(T, WorkFolder);
	TestBuildingInputs(T, WorkFolder);
	TestOsmBridges(T, WorkFolder);
	TestFuelStations(T, WorkFolder);
	OutReport = FString::Printf(TEXT("environment generators self test: %d checks, %d failed, %.1f s"), T.Pass + T.Fail, T.Fail, FPlatformTime::Seconds() - T0);
	for (const FString& L : T.Lines) OutReport += TEXT("\n  ") + L;
	return T.Fail == 0;
}
