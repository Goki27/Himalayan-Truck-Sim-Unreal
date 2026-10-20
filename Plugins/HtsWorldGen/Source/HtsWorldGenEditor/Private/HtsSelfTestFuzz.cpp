#include "HtsSelfTest.h"
#include "HtsRoadClasses.h"

/**
 * Random networks on rolling ground, made from a seed (the same seed always gives the same map). They plant no particular defect: they are the data nobody thought of. Only the critical tests have to
 * pass - the generator must finish, produce numbers, keep its ids and arms in order - and the run must stay inside its time and triangle budget. A failing seed is a bug report: run it alone with
 * `-Only=fuzz_07` and look at the register.
 */
namespace HtsSelfTest
{
	FScenario MakeFuzzScenario(int32 Seed)
	{
		FRandomStream Rng(Seed * 7919 + 13);
		FScenario S(*FString::Printf(TEXT("fuzz_%02d"), Seed), TEXT("fuzz"));
		S.bOnlyCritical = true;
		S.bTransforms = false;                      // random roads close to each other resolve differently when the map is turned: no promise of equal counts
		S.MaxSeconds = 60.0;
		S.Ground = Rolling(static_cast<uint32>(Seed * 31 + 7), 100.0, Rng.FRandRange(4.0, 22.0), Rng.FRandRange(60.0, 160.0));

		const int32 NRoads = Rng.RandRange(8, 26);
		for (int32 i = 0; i < NRoads; ++i)
		{
			FVector2d P(Rng.FRandRange(-190.0, 190.0), Rng.FRandRange(-190.0, 190.0));
			if (i > 0 && Rng.FRand() < 0.6)             // many roads start on another road: the network is connected the way real ones are
			{
				const FHtsRoad& Prev = S.Net.Roads[Rng.RandRange(0, S.Net.Roads.Num() - 1)];
				const FVector3d& Q = Prev.Pts[Rng.RandRange(0, Prev.Pts.Num() - 1)];
				P = FVector2d(Q.X, Q.Y) + FVector2d(Rng.FRandRange(-1.5, 1.5), Rng.FRandRange(-1.5, 1.5));
			}
			double Head = Rng.FRand() * 2.0 * PI, Turn = 0.0;
			TArray<FVector2d> Course;
			Course.Add(P);
			const int32 Steps = Rng.RandRange(8, 45);
			const double Wild = Rng.FRandRange(0.03, 0.14);
			for (int32 k = 0; k < Steps; ++k)
			{
				Turn = FMath::Clamp(Turn + Rng.FRandRange(-Wild, Wild), -0.4, 0.4);
				Head += Turn;
				const double Step = Rng.FRandRange(5.0, 9.0);
				P += FVector2d(FMath::Cos(Head), FMath::Sin(Head)) * Step;
				P.X = FMath::Clamp(P.X, -195.0, 195.0); P.Y = FMath::Clamp(P.Y, -195.0, 195.0);
				if (FVector2d::Distance(P, Course.Last()) > 1.0) Course.Add(P);
			}
			if (Course.Num() < 2) continue;
			const double Pick = Rng.FRand();
			const int32 Cls = Pick < 0.10 ? 0 : Pick < 0.25 ? 1 : Pick < 0.40 ? 2 : Pick < 0.65 ? 3 : 4;
			AddRoad(S, 100 + i, Cls, FHtsRoadClasses::Get(Cls).Width, Course);
		}
		if (Rng.FRand() < 0.5)                          // a lake: a blob at the lowest ground of a few samples
		{
			FHtsCarveLake Lk;
			Lk.Name = TEXT("fuzz lake");
			const FVector2d C(Rng.FRandRange(-120.0, 120.0), Rng.FRandRange(-120.0, 120.0));
			const double R0 = Rng.FRandRange(18.0, 42.0);
			const int32 N = Rng.RandRange(6, 9);
			for (int32 k = 0; k < N; ++k) { const double A = 2.0 * PI * k / N, R = R0 * Rng.FRandRange(0.7, 1.2); Lk.Pts.Add(C + FVector2d(R * FMath::Cos(A), R * FMath::Sin(A))); }
			Lk.Z = S.Ground(C.X, C.Y) - 0.5; Lk.Depth = 3.0;
			S.Inputs.Lakes.Add(Lk);
		}
		if (Rng.FRand() < 0.5)                          // a river across the map, following the ground
		{
			FHtsCarveRiver Rv;
			Rv.Name = TEXT("fuzz river"); Rv.Width = Rng.FRandRange(5.0, 14.0);
			const double X0 = Rng.FRandRange(-100.0, 100.0), Dx = Rng.FRandRange(-0.4, 0.4);
			for (double Y = -250.0; Y <= 250.0; Y += 20.0) { const double X = X0 + Dx * Y; Rv.Pts.Add(FVector3d(X, Y, S.Ground(X, Y) - 0.2)); }
			S.Inputs.Rivers.Add(Rv);
		}
		return S;
	}
}
