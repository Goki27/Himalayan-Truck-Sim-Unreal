#include "HtsSelfTest.h"
#include "HtsGuard.h"
#include "HtsRoadClasses.h"
#include "Misc/Paths.h"

/**
 * The guard on a small map: a straight district road with trees and rocks on it, beside it and far from it, a house with a tree inside, a board with a house on it. What stands on the road, on a junction
 * surface, in a house or on a board has to go; everything else has to stay; the audit of the result reads zero.
 */
using namespace HtsSelfTest;

namespace
{
	FHtsInstanceFile Make(const TCHAR* Mesh, const TArray<FVector2d>& At, double Scale)
	{
		FHtsInstanceFile F;
		F.Names.Add(Mesh);
		F.Stride.Add(7);
		F.Data.AddDefaulted();
		for (const FVector2d& P : At) { F.Data[0].Append({ P.X, P.Y, 100.0, 0.0, Scale, Scale, Scale }); }
		return F;
	}
}

HTS_SCENARIO(guard_trees_rocks_houses)
{
	FScenario Sc(TEXT("guard_trees_rocks_houses"), TEXT("guard"));
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Sc.AllowFail = { TEXT("N06") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		// the half width of the road with its paved shoulder, read from the prepared network
		const FHtsRoad* Road = nullptr;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.Pts.Num() >= 2) { Road = &Rd; break; } }
		if (!Road) { C.Expect(false, FString::Printf(TEXT("%s: a road was built"), *S.Name)); return; }
		const double Half = 0.5 * Road->Width + FHtsRoadClasses::Get(Road->Cls).Shoulder;
		FHtsGuardOptions O;
		// trees: on the road, at the edge, just outside the gap, far away; one inside a house
		const double TreeGone = Half + O.TreeRoadGapM + O.TreeRadiusM;
		FHtsInstanceFile Trees = Make(TEXT("CO_Pine_01"), { FVector2d(0, 0), FVector2d(10, Half - 0.2), FVector2d(20, TreeGone - 0.3), FVector2d(30, TreeGone + 0.4), FVector2d(40, 60), FVector2d(80, 30), FVector2d(80.5, 30.5) }, 1.5);
		// rocks: a large one on the road edge, one that only touches the gap, one clear of it, a small group stone
		const double LargeR = FHtsGuard::RockRadius(TEXT("RK_Large_03"), 1.0, O);
		FHtsInstanceFile Rocks = Make(TEXT("RK_Large_03"), { FVector2d(-30, Half + LargeR + O.RockRoadGapM - 0.2), FVector2d(-40, Half + LargeR + O.RockRoadGapM + 0.5), FVector2d(-50, 40) }, 1.0);
		// a house 12 m beside the road (half extents 4 x 5) with the tree at (80, 30) inside it and a second house on a board
		TArray<FHtsBuildingKit> Kits;
		FHtsBuildingKit K; K.Mesh = TEXT("TestHouse"); K.HalfX = 4.0; K.HalfY = 5.0; Kits.Add(K);
		FHtsInstanceFile Villages;
		Villages.Names.Add(TEXT("TestHouse")); Villages.Stride.Add(14); Villages.Data.AddDefaulted();
		auto AddHouse = [&](double X, double Y) { Villages.Data[0].Append({ X, Y, 100.0, 0.0, 1.0, 1.0, 1.0, 1, 1, 1, 0, 1, 0, 1 }); };
		AddHouse(80, 30);
		AddHouse(120, 30);
		TArray<FHtsGuardRect> Fixed;
		FHtsGuardRect Board; Board.Cx = 120.5; Board.Cy = 30.5; Board.AngRad = 0.0; Board.Hu = 0.13; Board.Hv = 1.8; Fixed.Add(Board);
		FHtsGuardStats Gone;
		FHtsGuard::FilterHouses(Villages, Kits, Fixed, O, Gone);
		C.Expect(Gone.HousesRemoved == 1 && Villages.Count() == 1, FString::Printf(TEXT("%s: the house on the board goes, the other stays"), *S.Name), FString::Printf(TEXT("removed %lld, left %lld"), Gone.HousesRemoved, Villages.Count()));
		TArray<FHtsGuardRect> Houses;
		FHtsGuard::HouseRects(Villages, Kits, Houses);
		Houses.Append(Fixed);
		FHtsGuard Guard;
		Guard.Build(R.Prepared, Houses, O);
		FHtsGuardStats Removed;
		Guard.FilterFile(Trees, true, Removed);
		Guard.FilterFile(Rocks, false, Removed);
		C.Expect(Removed.TreesOnRoad == 3, FString::Printf(TEXT("%s: three trees stand on the road or inside its gap (centre, edge, just inside the gap)"), *S.Name), FString::Printf(TEXT("%lld"), Removed.TreesOnRoad));
		C.Expect(Removed.TreesInHouse == 2, FString::Printf(TEXT("%s: the two trees at the house go"), *S.Name), FString::Printf(TEXT("%lld"), Removed.TreesInHouse));
		C.Expect(Trees.Count() == 2, FString::Printf(TEXT("%s: the trees that are clear of everything stay"), *S.Name), FString::Printf(TEXT("%lld left"), Trees.Count()));
		C.Expect(Removed.RocksOnRoad == 1 && Rocks.Count() == 2, FString::Printf(TEXT("%s: the rock that reaches into the gap goes, the others stay"), *S.Name), FString::Printf(TEXT("%lld removed, %lld left"), Removed.RocksOnRoad, Rocks.Count()));
		FHtsGuardStats After;
		Guard.AuditFile(Trees, true, After);
		Guard.AuditFile(Rocks, false, After);
		C.Expect(After.TreesOnRoad + After.TreesInHouse + After.RocksOnRoad + After.RocksInHouse == 0, FString::Printf(TEXT("%s: the audit of the result reads zero"), *S.Name));
		// the file format: what is saved is read back the same
		FHtsInstanceFile Back;
		FString Err;
		const FString Tmp = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/guard_selftest.json");
		const bool bIo = Trees.Save(Tmp, Err) && Back.Load(Tmp, Err);
		C.Expect(bIo && Back.Count() == Trees.Count() && Back.Names == Trees.Names, FString::Printf(TEXT("%s: an instance file is read back as it was saved"), *S.Name), Err);
	};
	return Sc;
}
