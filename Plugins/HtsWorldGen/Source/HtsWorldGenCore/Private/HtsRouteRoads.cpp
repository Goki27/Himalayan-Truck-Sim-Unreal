#include "HtsRouteRoads.h"

#include "HtsRoadBuildIo.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadBuildOcc.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_map>

using namespace HtsRoadBuildMath;
using namespace HtsRoadBuildOcc;

namespace HtsRouteImpl
{
	// ---- the numbers of Tools/kumaon/route_roads.py
	constexpr double Cell = 4.0;                         // game metres
	constexpr int32 NDir = 16;
	constexpr double StepM = 5.0;                        // build_roads.STEP_M
	constexpr double NeedsRouteCut = 8.0;                // re-route a road whose fitted profile needs more than this cut or fill (m)
	constexpr int32 MinRoutePts = 9;                     // roads shorter than 40 m cannot switch back: leave them
	const double Corridor[6] = { 120.0, 150.0, 150.0, 110.0, 90.0, 80.0 };      // game metres either side of the real alignment
	const double Comfort[6] = { 0.07, 0.08, 0.09, 0.10, 0.12, 0.14 };           // grade above this costs extra
	const double RouteRmin[6] = { 12.0, 11.0, 10.0, 9.0, 8.0, 8.0 };            // a road with a curve tighter than this (m) is laid again

	enum EWhy : uint8 { WhyOk = 0, WhyGridTooBig = 1, WhySearchLimit = 2, WhyNoPath = 3 };

	/** The nearest-neighbour pattern of every heading (knight moves for the odd ones): the same tie rules as the Python table. */
	struct FMove { int32 Di, Dj; double L; };

	const TArray<FMove>& Moves()
	{
		static const TArray<FMove> Table = []()
		{
			TArray<FMove> T;
			for (int32 k = 0; k < NDir; ++k)
			{
				const double Ang = 2.0 * UE_DOUBLE_PI * k / NDir;
				bool bHave = false;
				double BestErr = 0.0, BestL = 0.0;
				int32 BestDi = 0, BestDj = 0;
				for (int32 Di = -2; Di <= 2; ++Di)
				{
					for (int32 Dj = -2; Dj <= 2; ++Dj)
					{
						if (Di == 0 && Dj == 0) continue;
						const double L = std::hypot(static_cast<double>(Di), static_cast<double>(Dj));
						if (L > 2.3) continue;
						const double A = std::atan2(static_cast<double>(Dj), static_cast<double>(Di));
						const double Err = std::fabs(std::atan2(std::sin(A - Ang), std::cos(A - Ang)));
						if (!bHave || Err < BestErr - 1.0e-9 || (std::fabs(Err - BestErr) < 1.0e-9 && L < BestL))
						{
							bHave = true; BestErr = Err; BestL = L; BestDi = Di; BestDj = Dj;
						}
					}
				}
				T.Add(FMove{ BestDi, BestDj, BestL * Cell });
			}
			return T;
		}();
		return Table;
	}

	/** Python's round() to an integer: halves go to the even number. */
	int32 RoundHalfEven(double V) { return static_cast<int32>(std::nearbyint(V)); }

	struct FHeapItem
	{
		double F, G;
		int32 I, J, K;
		// heapq compares the tuples (f, g, i, j, k): the pop order is a total order, so any correct queue pops the same sequence
		bool operator>(const FHeapItem& O) const
		{
			if (F != O.F) return F > O.F;
			if (G != O.G) return G > O.G;
			if (I != O.I) return I > O.I;
			if (J != O.J) return J > O.J;
			return K > O.K;
		}
	};

	struct FState { double G; int64 Prev; };

	/** route_roads.route: the line laid again, or why not. Owner is the occupancy raster of the roads as they are now (null: nothing closed). */
	bool RoutePath(const FTerrain& Terrain, const TArray<FVector3d>& Pts, int32 Cls, int32 Rid, const FOccupancy* Owner, TArray<FVector2d>& OutQ, EWhy& Why)
	{
		const int32 Np = Pts.Num();
		const double Ax = Pts[0].X, Ay = Pts[0].Y, Bx = Pts[Np - 1].X, By = Pts[Np - 1].Y;
		const double Pad = Corridor[Cls] + 20.0;
		double MinX = Pts[0].X, MaxX = Pts[0].X, MinY = Pts[0].Y, MaxY = Pts[0].Y;
		for (int32 k = 1; k < Np; ++k) { MinX = FMath::Min(MinX, Pts[k].X); MaxX = FMath::Max(MaxX, Pts[k].X); MinY = FMath::Min(MinY, Pts[k].Y); MaxY = FMath::Max(MaxY, Pts[k].Y); }
		const double X0 = MinX - Pad, Y0 = MinY - Pad, X1 = MaxX + Pad, Y1 = MaxY + Pad;
		const int32 Nx = static_cast<int32>((X1 - X0) / Cell) + 1, Ny = static_cast<int32>((Y1 - Y0) / Cell) + 1;
		if (static_cast<int64>(Nx) * Ny > 2000000) { Why = WhyGridTooBig; return false; }
		const int64 Cells = static_cast<int64>(Nx) * Ny;
		TArray<double> Gx, Gy;
		Gx.SetNumUninitialized(Nx); Gy.SetNumUninitialized(Ny);
		for (int32 i = 0; i < Nx; ++i) Gx[i] = X0 + static_cast<double>(i) * Cell;
		for (int32 j = 0; j < Ny; ++j) Gy[j] = Y0 + static_cast<double>(j) * Cell;
		TArray<double> Z, Z2;
		Z.SetNumUninitialized(Cells); Z2.SetNumUninitialized(Cells);
		for (int32 j = 0; j < Ny; ++j) { for (int32 i = 0; i < Nx; ++i) Z[static_cast<int64>(j) * Nx + i] = Terrain.Sample(Gx[i], Gy[j]); }
		// the road may cut or fill a little: judge grades on the ground smoothed over ~12 m (two rounds of a 1-1-2-1-1 / 6 mean, edges repeated)
		for (int32 Round = 0; Round < 2; ++Round)
		{
			for (int32 j = 0; j < Ny; ++j)
			{
				const int32 Jm = FMath::Max(j - 1, 0), Jp = FMath::Min(j + 1, Ny - 1);
				for (int32 i = 0; i < Nx; ++i)
				{
					const int32 Im = FMath::Max(i - 1, 0), Ip = FMath::Min(i + 1, Nx - 1);
					const double A = Z[static_cast<int64>(Jm) * Nx + i], B = Z[static_cast<int64>(Jp) * Nx + i], C = Z[static_cast<int64>(j) * Nx + Im], D = Z[static_cast<int64>(j) * Nx + Ip], E = Z[static_cast<int64>(j) * Nx + i];
					Z2[static_cast<int64>(j) * Nx + i] = (A + B + C + D + 2.0 * E) / 6.0;
				}
			}
			Swap(Z, Z2);
		}
		// distance to the real alignment: only cells within the corridor matter, the rest stay closed
		const double Corr = Corridor[Cls];
		TArray<double> Dist;
		Dist.Init(std::numeric_limits<double>::infinity(), Cells);
		for (int32 k = 0; k < Np; ++k)
		{
			const double Cx = Pts[k].X, Cy = Pts[k].Y;
			const int32 I0 = FMath::Max(0, static_cast<int32>(std::floor((Cx - Corr - X0) / Cell)) - 1), I1 = FMath::Min(Nx - 1, static_cast<int32>(std::ceil((Cx + Corr - X0) / Cell)) + 1);
			const int32 J0 = FMath::Max(0, static_cast<int32>(std::floor((Cy - Corr - Y0) / Cell)) - 1), J1 = FMath::Min(Ny - 1, static_cast<int32>(std::ceil((Cy + Corr - Y0) / Cell)) + 1);
			for (int32 j = J0; j <= J1; ++j)
			{
				for (int32 i = I0; i <= I1; ++i)
				{
					const double Dd = std::hypot(Gx[i] - Cx, Gy[j] - Cy);
					double& Slot = Dist[static_cast<int64>(j) * Nx + i];
					if (Dd <= Corr && Dd < Slot) Slot = Dd;
				}
			}
		}
		TArray<uint8> Inside;
		Inside.SetNumUninitialized(Cells);
		for (int64 c = 0; c < Cells; ++c) Inside[c] = Dist[c] <= Corr;
		if (Owner)
		{
			// cells of other roads are closed, except near this road's own ends (that is where it joins them)
			const int32 On = Owner->Size();
			for (int32 j = 0; j < Ny; ++j)
			{
				for (int32 i = 0; i < Nx; ++i)
				{
					int32 Oj, Oi;
					Owner->Index(Gx[i], Gy[j], Oj, Oi);
					if (Oi < 0 || Oi >= On || Oj < 0 || Oj >= On) continue;
					const int32 Own = Owner->At(Oj, Oi);
					if (Own >= 0 && Own != Rid)
					{
						const bool bNearEnd = std::hypot(Gx[i] - Ax, Gy[j] - Ay) < 18.0 || std::hypot(Gx[i] - Bx, Gy[j] - By) < 18.0;
						if (!bNearEnd) Inside[static_cast<int64>(j) * Nx + i] = 0;
					}
				}
			}
		}
		const double Gmax = FHtsRoadClasses::Get(Cls).Grade, Gcom = Comfort[Cls];
		const TArray<FMove>& Mv = Moves();
		const int32 Si = RoundHalfEven((Ax - X0) / Cell), Sj = RoundHalfEven((Ay - Y0) / Cell);
		const int32 Ti = RoundHalfEven((Bx - X0) / Cell), Tj = RoundHalfEven((By - Y0) / Cell);
		for (int32 j = FMath::Max(0, Sj - 1); j < FMath::Min(Ny, Sj + 2); ++j) { for (int32 i = FMath::Max(0, Si - 1); i < FMath::Min(Nx, Si + 2); ++i) Inside[static_cast<int64>(j) * Nx + i] = 1; }      // the ends are always open
		for (int32 j = FMath::Max(0, Tj - 1); j < FMath::Min(Ny, Tj + 2); ++j) { for (int32 i = FMath::Max(0, Ti - 1); i < FMath::Min(Nx, Ti + 2); ++i) Inside[static_cast<int64>(j) * Nx + i] = 1; }
		const int32 Third = FMath::Min(3, Np - 1);
		int32 StartDir = RoundHalfEven(std::atan2(Pts[Third].Y - Ay, Pts[Third].X - Ax) / (2.0 * UE_DOUBLE_PI / NDir));
		StartDir = ((StartDir % NDir) + NDir) % NDir;

		std::unordered_map<int64, FState> Best;
		Best.reserve(4096);
		auto KeyOf = [Nx](int32 i, int32 j, int32 k) { return (static_cast<int64>(j) * Nx + i) * NDir + k; };
		std::priority_queue<FHeapItem, std::vector<FHeapItem>, std::greater<FHeapItem>> Heap;
		const double H0 = std::hypot(static_cast<double>(Ti - Si), static_cast<double>(Tj - Sj)) * Cell;
		Heap.push(FHeapItem{ H0, 0.0, Si, Sj, StartDir });
		Best[KeyOf(Si, Sj, StartDir)] = FState{ 0.0, -1 };
		int64 GoalKey = -1;
		int64 Expanded = 0;
		const int64 Limit = Cls <= 2 ? 2500000 : 900000;
		const double Inf = std::numeric_limits<double>::infinity();
		while (!Heap.empty())
		{
			const FHeapItem Top = Heap.top();
			Heap.pop();
			const int32 I = Top.I, J = Top.J, K = Top.K;
			const double G = Top.G;
			const auto Found = Best.find(KeyOf(I, J, K));
			if (G > (Found != Best.end() ? Found->second.G : Inf) + 1.0e-9) continue;
			++Expanded;
			if (Expanded > Limit) { Why = WhySearchLimit; return false; }
			if (std::abs(I - Ti) <= 1 && std::abs(J - Tj) <= 1) { GoalKey = KeyOf(I, J, K); break; }
			const double Zc = Z[static_cast<int64>(J) * Nx + I];
			for (int32 Dk = -1; Dk <= 1; ++Dk)
			{
				const int32 K2 = ((K + Dk) % NDir + NDir) % NDir;
				const FMove& M = Mv[K2];
				const int32 I2 = I + M.Di, J2 = J + M.Dj;
				if (!(I2 >= 0 && I2 < Nx && J2 >= 0 && J2 < Ny) || !Inside[static_cast<int64>(J2) * Nx + I2]) continue;
				const double Gr = std::fabs(Z[static_cast<int64>(J2) * Nx + I2] - Zc) / M.L;
				if (Gr > 0.6) continue;                                                // a cliff: never
				// over the comfortable grade costs more; over the limit means cut/fill (the profile fit flattens it) and costs a lot more
				const double Over = FMath::Max(0.0, Gr - Gcom), Hard = FMath::Max(0.0, Gr - Gmax);
				const double Cost = M.L * (1.0 + 4000.0 * Over * Over + 60.0 * Hard + 0.35 * std::abs(Dk) + 0.002 * Dist[static_cast<int64>(J2) * Nx + I2]);
				const double G2 = G + Cost;
				const int64 Key = KeyOf(I2, J2, K2);
				const auto It = Best.find(Key);
				if (G2 < (It != Best.end() ? It->second.G : Inf))
				{
					Best[Key] = FState{ G2, KeyOf(I, J, K) };
					Heap.push(FHeapItem{ G2 + std::hypot(static_cast<double>(Ti - I2), static_cast<double>(Tj - J2)) * Cell, G2, I2, J2, K2 });
				}
			}
		}
		if (GoalKey < 0) { Why = WhyNoPath; return false; }
		TArray<FVector2d> Path;
		for (int64 Node = GoalKey; ; )
		{
			const FState& S = Best.find(Node)->second;
			if (S.Prev < 0) break;                                                    // the start node is not in prev
			const int64 Cellk = Node / NDir;
			const int32 Ni = static_cast<int32>(Cellk % Nx), Nj = static_cast<int32>(Cellk / Nx);
			Path.Add(FVector2d(X0 + static_cast<double>(Ni) * Cell, Y0 + static_cast<double>(Nj) * Cell));
			Node = S.Prev;
		}
		Path.Add(FVector2d(Ax, Ay));
		Algo::Reverse(Path);
		Path.Last() = FVector2d(Bx, By);
		Chaikin(Path, 3);
		TArray<double> T;
		Resample(Path, StepM, OutQ, T);
		Why = WhyOk;
		return true;
	}

}

double HtsRoute::MinRadius(const TArray<FVector3d>& Pts)
{
	const int32 N = Pts.Num();
	if (N < 5) return 1.0e9;
	TArray<double> Rad;
	Rad.SetNumUninitialized(N - 2);
	for (int32 i = 0; i + 2 < N; ++i)
	{
		const double Abx = Pts[i + 1].X - Pts[i].X, Aby = Pts[i + 1].Y - Pts[i].Y;
		const double Bcx = Pts[i + 2].X - Pts[i + 1].X, Bcy = Pts[i + 2].Y - Pts[i + 1].Y;
		const double Acx = Pts[i + 2].X - Pts[i].X, Acy = Pts[i + 2].Y - Pts[i].Y;
		const double Cross = std::fabs(Abx * Bcy - Aby * Bcx);
		const double Den = std::hypot(Abx, Aby) * std::hypot(Bcx, Bcy) * std::hypot(Acx, Acy);
		Rad[i] = 1.0 / FMath::Max(2.0 * Cross / FMath::Max(Den, 1.0e-9), 1.0e-4);
	}
	if (Rad.Num() <= 2) return 1.0e9;
	double Min = Rad[1];
	for (int32 i = 1; i + 1 < Rad.Num(); ++i) Min = FMath::Min(Min, Rad[i]);
	return Min;
}

bool HtsRoute::NeedsRoute(FHtsBuiltRoad& R)
{
	using namespace HtsRouteImpl;
	if (R.Pts.Num() < MinRoutePts) return false;
	const FVector3d& P0 = R.Pts[0];
	const FVector3d& P1 = R.Pts.Last();
	if (R.Pts.Num() >= 12 && std::hypot(P1.X - P0.X, P1.Y - P0.Y) > 15.0 && MinRadius(R.Pts) < RouteRmin[R.Cls])
	{
		R.bTight = true;                                    // a hairpin the road is too wide for: lay it out again with a real radius
		return true;
	}
	return R.bNeedsSwitchbacks || R.MaxCut > NeedsRouteCut || R.MaxFill > NeedsRouteCut;
}

FString FHtsRouteStats::ToString() const
{
	FString S = FString::Printf(TEXT("%lld roads in, %lld need routing; routed %lld (%lld of them for a hairpin that was too tight), kept original %lld, failed %lld; final pass: %lld re-laid roads put back, %lld roads dropped; %lld roads out: cut p95 %.1f max %.1f, fill p95 %.1f max %.1f"),
		RoadsIn, NeedRoute, Routed, TightFixed, KeptOriginal, Failed, Reverted, Dropped, RoadsOut, CutP95, CutMax, FillP95, FillMax);
	static const TCHAR* const WhyNames[4] = { TEXT("ok"), TEXT("grid too big"), TEXT("search limit"), TEXT("no path") };
	S += TEXT("\nroute outcomes by class:");
	for (int32 c = 0; c < 6; ++c)
	{
		for (int32 w = 0; w < 4; ++w) { if (OutcomeByClass[c][w] > 0) S += FString::Printf(TEXT(" %s %s: %d,"), *FHtsRoadClasses::Get(c).Name, WhyNames[w], OutcomeByClass[c][w]); }
	}
	S += FString::Printf(TEXT("\nseconds: read %.1f, occupancy %.1f, route %.1f, final pass %.1f, write %.1f, total %.1f"), SecondsRead, SecondsOccupancy, SecondsRoute, SecondsFinal, SecondsWrite, SecondsTotal);
	return S;
}

namespace HtsRouteImpl
{
	double Percentile(TArray<double> V, double P)
	{
		if (V.Num() == 0) return 0.0;
		V.Sort();
		const double Pos = (V.Num() - 1) * P / 100.0;
		const int32 Lo = static_cast<int32>(std::floor(Pos));
		const int32 Hi = FMath::Min(Lo + 1, V.Num() - 1);
		return V[Lo] + (V[Hi] - V[Lo]) * (Pos - Lo);
	}

	struct FNodeKey
	{
		int64 A = 0, B = 0;
		bool operator==(const FNodeKey& O) const { return A == O.A && B == O.B; }
	};
	FORCEINLINE uint32 GetTypeHash(const FNodeKey& K) { return HashCombineFast(::GetTypeHash(K.A), ::GetTypeHash(K.B)); }
}

bool FHtsRouteRoads::Run(const FHtsRouteOptions& Options, FString& OutError)
{
	using namespace HtsRouteImpl;
	const double T0 = FPlatformTime::Seconds();
	Roads.Reset();
	Stats = FHtsRouteStats();
	const FHtsGeoRef Geo;                                          // the landscape numbers (8129 vertices, 2 m): the router needs no latitude
	const double Corner = Geo.LandscapeCornerM(), Extent = Geo.LandscapeExtentM();

	FTerrain Terrain;
	if (!Terrain.LoadNpy(Options.TerrainFile, Geo.LandscapeVerts, Corner, Geo.LandscapeQuadM, OutError)) return false;
	if (!HtsRoadBuildIo::ReadRawNetwork(Options.RoadsFile, Roads, OutError)) return false;
	Stats.RoadsIn = Roads.Num();
	Stats.SecondsRead = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("route roads: %d roads read (%.1f s)"), Roads.Num(), Stats.SecondsRead);

	// priority order: class, then length (the stable order of the Python sort)
	TArray<int32> Order;
	Order.SetNumUninitialized(Roads.Num());
	for (int32 i = 0; i < Order.Num(); ++i) Order[i] = i;
	std::stable_sort(Order.GetData(), Order.GetData() + Order.Num(), [&](int32 L, int32 R)
	{
		if (Roads[L].Cls != Roads[R].Cls) return Roads[L].Cls < Roads[R].Cls;
		return Roads[L].RealM > Roads[R].RealM;
	});

	// the owner raster of the roads as they are now: first painter wins
	const double TOcc = FPlatformTime::Seconds();
	FOccupancy Occ(Corner, Extent);
	{
		TArray<double> D, T, Px, Py;
		TArray<FVector2d> Q;
		for (const int32 Rid : Order)
		{
			const FHtsBuiltRoad& R = Roads[Rid];
			const int32 Np = R.Pts.Num();
			D.SetNumUninitialized(Np); Px.SetNumUninitialized(Np); Py.SetNumUninitialized(Np);
			double Acc = 0.0;
			D[0] = 0.0;
			for (int32 k = 0; k < Np; ++k)
			{
				Px[k] = R.Pts[k].X; Py[k] = R.Pts[k].Y;
				if (k > 0) { Acc += std::hypot(R.Pts[k].X - R.Pts[k - 1].X, R.Pts[k].Y - R.Pts[k - 1].Y); D[k] = Acc; }
			}
			const int32 N = FMath::Max(2, static_cast<int32>(D[Np - 1] / 2.5) + 1);
			NpLinspace(D[Np - 1], N, T);
			Q.SetNumUninitialized(N);
			for (int32 k = 0; k < N; ++k) Q[k] = FVector2d(NpInterp(T[k], D.GetData(), Px.GetData(), Np), NpInterp(T[k], D.GetData(), Py.GetData(), Np));
			const FHtsRoadClass& Spec = FHtsRoadClasses::Get(R.Cls);
			Occ.Paint(Q, R.Width * 0.5 + Spec.Shoulder + GapM[R.Cls], Rid);
		}
	}
	Stats.SecondsOccupancy = FPlatformTime::Seconds() - TOcc;

	// the roads that need routing, the worst first (class, then cut / fill)
	TArray<int32> Todo;
	for (int32 i = 0; i < Roads.Num(); ++i) { if (HtsRoute::NeedsRoute(Roads[i])) Todo.Add(i); }
	std::stable_sort(Todo.GetData(), Todo.GetData() + Todo.Num(), [&](int32 L, int32 R)
	{
		if (Roads[L].Cls != Roads[R].Cls) return Roads[L].Cls < Roads[R].Cls;
		return FMath::Max(Roads[L].MaxCut, Roads[L].MaxFill) > FMath::Max(Roads[R].MaxCut, Roads[R].MaxFill);
	});
	if (Options.Limit > 0 && Todo.Num() > Options.Limit) Todo.SetNum(Options.Limit);
	Stats.NeedRoute = Todo.Num();
	UE_LOG(LogHtsWorldGen, Log, TEXT("route roads: %d of %d roads need re-routing (%.1f s)"), Todo.Num(), Roads.Num(), FPlatformTime::Seconds() - T0);

	// route them all, on every core
	const double TRoute = FPlatformTime::Seconds();
	struct FJob { TArray<FVector2d> Q; EWhy Why = WhyNoPath; bool bOk = false; };
	TArray<FJob> Jobs;
	Jobs.SetNum(Todo.Num());
	ParallelFor(Todo.Num(), [&](int32 n)
	{
		const FHtsBuiltRoad& R = Roads[Todo[n]];
		Jobs[n].bOk = RoutePath(Terrain, R.Pts, R.Cls, Todo[n], &Occ, Jobs[n].Q, Jobs[n].Why);
	}, EParallelForFlags::Unbalanced);
	TMap<int32, TArray<FVector3d>> Pts0;                              // the line before routing, for the final pass
	for (int32 n = 0; n < Todo.Num(); ++n)
	{
		FHtsBuiltRoad& R = Roads[Todo[n]];
		const FJob& J = Jobs[n];
		Stats.OutcomeByClass[R.Cls][J.bOk ? 0 : static_cast<int32>(J.Why)]++;
		if (J.bOk && J.Q.Num() >= 2)
		{
			const int32 Nq = J.Q.Num();
			TArray<double> Zt, Zr;
			Zt.SetNumUninitialized(Nq);
			for (int32 k = 0; k < Nq; ++k) Zt[k] = Terrain.Sample(J.Q[k].X, J.Q[k].Y);
			FitProfile(Zt, StepM, FHtsRoadClasses::Get(R.Cls).Grade, R.Pts[0].Z, R.Pts.Last().Z, Zr);
			double MinDiff = 0.0, MaxDiff = 0.0;
			for (int32 k = 0; k < Nq; ++k)
			{
				const double Df = Zr[k] - Zt[k];
				if (k == 0 || Df < MinDiff) MinDiff = Df;
				if (k == 0 || Df > MaxDiff) MaxDiff = Df;
			}
			const double OldMax = FMath::Max(R.MaxCut, R.MaxFill);
			const double Earth = FMath::Max(-MinDiff, MaxDiff);
			if ((R.bTight && Earth <= OldMax * 1.5 + 2.0) || Earth < OldMax * 0.95)
			{
				Pts0.Add(Todo[n], R.Pts);
				R.Pts.SetNumUninitialized(Nq);
				for (int32 k = 0; k < Nq; ++k) R.Pts[k] = FVector3d(RoundPy(J.Q[k].X, 2), RoundPy(J.Q[k].Y, 2), RoundPy(Zr[k], 2));
				R.MaxCut = RoundPy(-MinDiff, 2); R.MaxFill = RoundPy(MaxDiff, 2);
				R.Routed = 1;
				++Stats.Routed;
				if (R.bTight) ++Stats.TightFixed;
			}
			else ++Stats.KeptOriginal;                              // the real alignment is still the better road: keep it
		}
		else ++Stats.Failed;
	}
	Jobs.Empty();
	Stats.SecondsRoute = FPlatformTime::Seconds() - TRoute;
	UE_LOG(LogHtsWorldGen, Log, TEXT("route roads: routed %lld, kept original %lld, failed %lld (%.1f s)"), Stats.Routed, Stats.KeptOriginal, Stats.Failed, Stats.SecondsRoute);

	// final pass: nothing may lie on top of a higher-priority road
	const double TFinal = FPlatformTime::Seconds();
	TMap<FNodeKey, TArray<int32, TInlineAllocator<4>>> NodeRoads;
	NodeRoads.Reserve(Roads.Num() * 2);
	for (int32 i = 0; i < Roads.Num(); ++i)
	{
		NodeRoads.FindOrAdd(FNodeKey{ Roads[i].KeyA[0], Roads[i].KeyA[1] }).AddUnique(i);
		NodeRoads.FindOrAdd(FNodeKey{ Roads[i].KeyB[0], Roads[i].KeyB[1] }).AddUnique(i);
	}
	FOccupancy Occ2(Corner, Extent);
	TArray<int32> Keep;
	TArray<double> D, T, Px, Py;
	TArray<FVector2d> Q;
	TArray<int32> Owner;
	for (const int32 Rid : Order)
	{
		FHtsBuiltRoad& R = Roads[Rid];
		const TArray<int32, TInlineAllocator<4>>* AdjA = NodeRoads.Find(FNodeKey{ R.KeyA[0], R.KeyA[1] });
		const TArray<int32, TInlineAllocator<4>>* AdjB = NodeRoads.Find(FNodeKey{ R.KeyB[0], R.KeyB[1] });
		auto InAdj = [&](const TArray<int32, TInlineAllocator<4>>* List, int32 Own) { if (!List) return false; for (int32 V : *List) { if (V != Rid && V == Own) return true; } return false; };
		auto Overlap = [&]() -> double
		{
			const int32 Np = R.Pts.Num();
			D.SetNumUninitialized(Np); Px.SetNumUninitialized(Np); Py.SetNumUninitialized(Np);
			double Acc = 0.0;
			D[0] = 0.0;
			for (int32 k = 0; k < Np; ++k)
			{
				Px[k] = R.Pts[k].X; Py[k] = R.Pts[k].Y;
				if (k > 0) { Acc += std::hypot(R.Pts[k].X - R.Pts[k - 1].X, R.Pts[k].Y - R.Pts[k - 1].Y); D[k] = Acc; }
			}
			const double L = D[Np - 1];
			const int32 N = FMath::Max(2, static_cast<int32>(L / 2.5) + 1);
			NpLinspace(L, N, T);
			Q.SetNumUninitialized(N);
			for (int32 k = 0; k < N; ++k) Q[k] = FVector2d(NpInterp(T[k], D.GetData(), Px.GetData(), Np), NpInterp(T[k], D.GetData(), Py.GetData(), Np));
			Occ2.Test(Q, Rid, Owner);
			int32 InnerCount = 0, ForeignCount = 0;
			for (int32 k = 0; k < N; ++k)
			{
				bool bInner = (T[k] > JoinExemptM) && (T[k] < L - JoinExemptM);
				if (bInner && T[k] < AdjExemptM && InAdj(AdjA, Owner[k])) bInner = false;
				if (bInner && T[k] > L - AdjExemptM && InAdj(AdjB, Owner[k])) bInner = false;
				if (bInner) { ++InnerCount; if (Owner[k] >= 0) ++ForeignCount; }
			}
			return InnerCount > 0 ? static_cast<double>(ForeignCount) / static_cast<double>(InnerCount) : 0.0;
		};
		double Bad = Overlap();
		if (Bad > DropFraction[R.Cls] && R.Routed == 1)
		{
			R.Pts = Pts0[Rid];                                      // the original line (its cut and fill stay those of the re-laid road, as in the Python router)
			R.Routed = 0;
			++Stats.Reverted;
			Bad = Overlap();
		}
		if (Bad > DropFull[R.Cls]) { ++Stats.Dropped; continue; }
		const FHtsRoadClass& Spec = FHtsRoadClasses::Get(R.Cls);
		Occ2.Paint(Q, R.Width * 0.5 + Spec.Shoulder + GapM[R.Cls], Rid);
		Keep.Add(Rid);
	}
	{
		TArray<FHtsBuiltRoad> Out;
		Out.Reserve(Keep.Num());
		for (const int32 Rid : Keep) Out.Add(MoveTemp(Roads[Rid]));
		Roads = MoveTemp(Out);
	}
	Stats.RoadsOut = Roads.Num();
	{
		TArray<double> Cut, Fill;
		for (const FHtsBuiltRoad& R : Roads) { Cut.Add(R.MaxCut); Fill.Add(R.MaxFill); }
		Stats.CutP95 = Percentile(Cut, 95.0); Stats.FillP95 = Percentile(Fill, 95.0);
		for (double V : Cut) Stats.CutMax = FMath::Max(Stats.CutMax, V);
		for (double V : Fill) Stats.FillMax = FMath::Max(Stats.FillMax, V);
	}
	Stats.SecondsFinal = FPlatformTime::Seconds() - TFinal;
	UE_LOG(LogHtsWorldGen, Log, TEXT("route roads: final pass: %lld put back, %lld dropped, %lld roads out (%.1f s)"), Stats.Reverted, Stats.Dropped, Stats.RoadsOut, Stats.SecondsFinal);

	const double TWrite = FPlatformTime::Seconds();
	if (Options.bWrite)
	{
		if (Options.OutFolder.IsEmpty()) { OutError = TEXT("no output folder"); return false; }
		IFileManager::Get().MakeDirectory(*Options.OutFolder, true);
		if (!HtsRoadBuildIo::WriteRawNetwork(Options.OutFolder / TEXT("kumaon_roads_raw.json"), Roads, true, StepM, OutError)) return false;
	}
	Stats.SecondsWrite = FPlatformTime::Seconds() - TWrite;
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	if (Options.bWrite) FFileHelper::SaveStringToFile(Stats.ToString() + TEXT("\n"), *(Options.OutFolder / TEXT("route_stats.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	return true;
}

#include "HtsRouteRoadsSelfTest.inl"
