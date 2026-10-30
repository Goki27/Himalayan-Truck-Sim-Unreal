#include "HtsAcceptance.h"
#include "HtsEnvGen.h"
#include "HtsFurniture.h"
#include "HtsDrivability.h"

#include "HtsGeoRef.h"
#include "HtsGrades.h"
#include "HtsHairpins.h"
#include "HtsMath.h"
#include "HtsNetworkOps.h"
#include "HtsRoadClasses.h"
#include "HtsRoadGraph.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"

namespace
{
	int32 GMaxExamples = 25;

	uint64 Key2(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); }

	double Cross(const FVector2d& A, const FVector2d& B) { return A.X * B.Y - A.Y * B.X; }

	bool IsDeckRoad(const FHtsRoad& R) { return R.bBridge || R.bTunnel || !R.Structure.IsEmpty(); }

	/** The connected pieces of the network: roads that meet at a junction, or whose ends lie within TouchM of each other (the rule of N06). The piece (root road index) of every road. */
	TArray<int32> RoadComponents(const FHtsRoadNetwork& Net, double TouchM)
	{
		TArray<int32> P;
		P.SetNumUninitialized(Net.Roads.Num());
		for (int32 i = 0; i < P.Num(); ++i) P[i] = i;
		auto Find = [&P](int32 X) { while (P[X] != X) { P[X] = P[P[X]]; X = P[X]; } return X; };
		for (const FHtsJunction& J : Net.Junctions)
		{
			int32 First = INDEX_NONE;
			for (const FHtsJunctionArm& A : J.Arms)
			{
				const int32 r = Net.FindRoad(A.Uid);
				if (r == INDEX_NONE) continue;
				if (First == INDEX_NONE) First = r; else P[Find(r)] = Find(First);
			}
		}
		auto EndOf = [&Net](int32 r, int32 k) -> const FVector3d& { return k == 0 ? Net.Roads[r].Pts[0] : Net.Roads[r].Pts.Last(); };
		TMap<uint64, TArray<int32>> Grid;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			if (Net.Roads[r].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k) Grid.FindOrAdd(Key2(FMath::FloorToInt(EndOf(r, k).X / 8.0), FMath::FloorToInt(EndOf(r, k).Y / 8.0))).Add(r);
		}
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			if (Net.Roads[r].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector2d E = HtsXy(EndOf(r, k));
				for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
				{
					const TArray<int32>* L = Grid.Find(Key2(FMath::FloorToInt(E.X / 8.0) + dx, FMath::FloorToInt(E.Y / 8.0) + dy));
					if (!L) continue;
					for (int32 o : *L)
					{
						if (o != r && Find(o) != Find(r) && (FVector2d::Distance(E, HtsXy(EndOf(o, 0))) <= TouchM || FVector2d::Distance(E, HtsXy(EndOf(o, 1))) <= TouchM)) P[Find(o)] = Find(r);
					}
				}
			}
		}
		for (int32 i = 0; i < P.Num(); ++i) P[i] = Find(i);
		return P;
	}

	double HalfOfRoad(const FHtsRoad& R) { return 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	FString Esc(const FString& S)
	{
		FString R = S;
		R.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		R.ReplaceInline(TEXT("\""), TEXT("\\\""));
		R.ReplaceInline(TEXT("\n"), TEXT(" "));
		return R;
	}

	/** The offenders of one test: how many, and where (the first positions are kept). */
	struct FHits
	{
		int32 Count = 0;
		double Sum = 0.0;                       // metres or m2, when the test measures an extent
		TArray<FVector3d> At;
		TArray<FString> Text;
		TArray<int32> Road;
		void Hit(const FVector3d& P, const FString& T, int32 RoadUid = -1, double Extent = 0.0)
		{
			++Count; Sum += Extent;
			if (At.Num() < FMath::Max(40, GMaxExamples)) { At.Add(P); Text.Add(T); Road.Add(RoadUid); }
		}
	};

	void Finish(FHtsAcceptanceReport& Out, FHtsQualityReport* Q, const TCHAR* Id, const TCHAR* Group, const TCHAR* Name, double Value, double Limit, const TCHAR* Unit, bool bCritical, const FHits& H, int32 Severity, const TCHAR* Kind, bool bLowerIsBetter = true)
	{
		FHtsTestResult T;
		T.Id = Id; T.Group = Group; T.Name = Name; T.Value = Value; T.Limit = Limit; T.Unit = Unit; T.bCritical = bCritical;
		T.bPass = bLowerIsBetter ? Value <= Limit : Value >= Limit;
		for (int32 i = 0; i < FMath::Min(3, H.At.Num()); ++i) T.Examples += FString::Printf(TEXT("%s(%.0f, %.0f) "), i ? TEXT("; ") : TEXT(""), H.At[i].X, H.At[i].Y);
		Out.Tests.Add(T);
		if (!T.bPass && Q)
		{
			for (int32 i = 0; i < H.At.Num() && i < GMaxExamples; ++i)
				Q->Add(Kind, Severity, H.At[i], TEXT("test"), FString::Printf(TEXT("[%s] %s"), Id, *H.Text[i]), 0.0, H.Road[i]);
		}
	}

	/** P04: junction surface that lies over another junction surface no more than MaxDz above it (the upper layer of two pads that cover the same ground; within one pad no triangle covers another).
	 *  Pieces are summed per 3 m square; a square with at least MinM2 is one hit. */
	void AccPadOverPad(const FHtsMeshCells& Cells, double MaxDz, double MinM2, FHits& H)
	{
		struct FTri { FVector3d A, B, C; };
		TArray<FTri> T;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Cells.All())
		{
			for (const TPair<int32, TArray<int32>>& S : KV.Value.TrisBySlot)
			{
				if (S.Key != HtsSlots::Junction && !(S.Key >= HtsSlots::JunctionNH && S.Key <= HtsSlots::JunctionTRK)) continue;
				for (int32 i = 0; i + 2 < S.Value.Num(); i += 3) T.Add({ KV.Value.P[S.Value[i]], KV.Value.P[S.Value[i + 1]], KV.Value.P[S.Value[i + 2]] });
			}
		}
		const double Cell = 4.0;
		TArray<TPair<uint64, int32>> Grid;                       // (cell, triangle), sorted by cell
		for (int32 t = 0; t < T.Num(); ++t)
		{
			const FTri& Tr = T[t];
			const int32 X0 = FMath::FloorToInt(FMath::Min3(Tr.A.X, Tr.B.X, Tr.C.X) / Cell), X1 = FMath::FloorToInt(FMath::Max3(Tr.A.X, Tr.B.X, Tr.C.X) / Cell);
			const int32 Y0 = FMath::FloorToInt(FMath::Min3(Tr.A.Y, Tr.B.Y, Tr.C.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max3(Tr.A.Y, Tr.B.Y, Tr.C.Y) / Cell);
			if ((X1 - X0 + 1) * (Y1 - Y0 + 1) > 400) continue;    // (a broken giant triangle is M-test business)
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.Add({ Key2(X, Y), t });
		}
		Grid.Sort([](const TPair<uint64, int32>& A, const TPair<uint64, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
		struct FPiece { FVector3d At; double M2; double Dz; };
		const int32 Chunk = 4096, NChunk = FMath::DivideAndRoundUp(T.Num(), Chunk);
		TArray<TArray<FPiece>> Local;
		Local.SetNum(NChunk);
		ParallelFor(NChunk, [&](int32 Ck)
		{
			for (int32 t = Ck * Chunk; t < FMath::Min(T.Num(), (Ck + 1) * Chunk); ++t)
			{
				const FTri& Tr = T[t];
				const double Area = 0.5 * FMath::Abs(Cross(HtsXy(Tr.B) - HtsXy(Tr.A), HtsXy(Tr.C) - HtsXy(Tr.A)));
				if (Area < 0.01) continue;
				const FVector3d Cen = (Tr.A + Tr.B + Tr.C) / 3.0;
				const uint64 K = Key2(FMath::FloorToInt(Cen.X / Cell), FMath::FloorToInt(Cen.Y / Cell));
				int32 R = Algo::LowerBoundBy(Grid, K, [](const TPair<uint64, int32>& E) { return E.Key; });
				for (; R < Grid.Num() && Grid[R].Key == K; ++R)
				{
					const int32 u = Grid[R].Value;
					if (u == t) continue;
					const FTri& Uo = T[u];
					const FVector2d V0 = HtsXy(Uo.B) - HtsXy(Uo.A), V1 = HtsXy(Uo.C) - HtsXy(Uo.A), V2 = HtsXy(Cen) - HtsXy(Uo.A);
					const double Den = Cross(V0, V1);
					if (FMath::Abs(Den) < 1e-9) continue;
					const double L1 = Cross(V2, V1) / Den, L2 = Cross(V0, V2) / Den, L0 = 1.0 - L1 - L2;
					if (L0 < 0.02 || L1 < 0.02 || L2 < 0.02) continue;
					const double Dz = Cen.Z - (L0 * Uo.A.Z + L1 * Uo.B.Z + L2 * Uo.C.Z);
					if (Dz < 0.0 || Dz > MaxDz) continue;                // only the upper layer is counted
					Local[Ck].Add({ Cen, Area, Dz });
					break;
				}
			}
		});
		TMap<FIntPoint, FPiece> Spots;
		for (const TArray<FPiece>& L : Local)
		{
			for (const FPiece& P : L)
			{
				FPiece& S = Spots.FindOrAdd(FIntPoint(FMath::FloorToInt(P.At.X / 3.0), FMath::FloorToInt(P.At.Y / 3.0)), FPiece{ FVector3d::ZeroVector, 0.0, 0.0 });
				S.At += P.At * P.M2; S.M2 += P.M2; S.Dz = FMath::Max(S.Dz, P.Dz);
			}
		}
		TArray<FPiece> Hits;
		for (const TPair<FIntPoint, FPiece>& KV : Spots) { if (KV.Value.M2 >= MinM2) Hits.Add({ KV.Value.At / KV.Value.M2, KV.Value.M2, KV.Value.Dz }); }
		Hits.Sort([](const FPiece& A, const FPiece& B) { return A.M2 > B.M2 || (A.M2 == B.M2 && (A.At.X < B.At.X || (A.At.X == B.At.X && A.At.Y < B.At.Y))); });
		for (const FPiece& P : Hits) H.Hit(P.At, FString::Printf(TEXT("%.1f m2 of junction surface over another junction surface, up to %.2f m above it (two pads, or one folded pad, cover the same ground: a slab edge)"), P.M2, P.Dz), -1, P.M2);
	}
}

FString FHtsAcceptanceReport::Table() const
{
	FString S;
	for (const FHtsTestResult& T : Tests)
		S += FString::Printf(TEXT("%s %-4s %-8s %-62s %12.2f %s (limit %.2f)%s%s\n"), T.bPass ? TEXT("PASS") : (T.bCritical ? TEXT("FAIL!") : TEXT("FAIL ")), *T.Id, *T.Group, *T.Name, T.Value, *T.Unit, T.Limit, T.bPass || T.Examples.IsEmpty() ? TEXT("") : TEXT("  e.g. "), T.bPass ? TEXT("") : *T.Examples);
	S += FString::Printf(TEXT("%d tests, %d failed (%d critical)"), Tests.Num(), Failed(), CriticalFailed());
	return S;
}

bool FHtsAcceptanceReport::WriteJson(const FString& File) const
{
	FString Out = TEXT("{\"tests\": [\n");
	for (int32 i = 0; i < Tests.Num(); ++i)
	{
		const FHtsTestResult& T = Tests[i];
		Out += FString::Printf(TEXT("%s{\"id\": \"%s\", \"group\": \"%s\", \"name\": \"%s\", \"value\": %.4f, \"limit\": %.4f, \"unit\": \"%s\", \"pass\": %s, \"critical\": %s, \"examples\": \"%s\"}"),
			i ? TEXT(",\n") : TEXT(""), *T.Id, *T.Group, *Esc(T.Name), T.Value, T.Limit, *T.Unit, T.bPass ? TEXT("true") : TEXT("false"), T.bCritical ? TEXT("true") : TEXT("false"), *Esc(T.Examples));
	}
	Out += FString::Printf(TEXT("\n], \"failed\": %d, \"critical_failed\": %d}\n"), Failed(), CriticalFailed());
	return FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FHtsAcceptanceReport::WriteMarkdown(const FString& File) const
{
	FString M = TEXT("# Acceptance tests\n\n| result | id | group | test | value | limit | first offenders |\n|---|---|---|---|---|---|---|\n");
	for (const FHtsTestResult& T : Tests)
		M += FString::Printf(TEXT("| %s | %s | %s | %s | %.2f %s | %.2f | %s |\n"), T.bPass ? TEXT("PASS") : (T.bCritical ? TEXT("**FAIL (critical)**") : TEXT("FAIL")), *T.Id, *T.Group, *T.Name, T.Value, *T.Unit, T.Limit, *T.Examples);
	M += FString::Printf(TEXT("\n%d tests, %d failed, %d critical\n"), Tests.Num(), Failed(), CriticalFailed());
	return FFileHelper::SaveStringToFile(M, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void FHtsAcceptance::SetMaxExamples(int32 N) { GMaxExamples = FMath::Clamp(N, 1, 1000000); }

int32 FHtsAcceptance::GetMaxExamples() { return GMaxExamples; }

void FHtsAcceptance::Run(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Q)
{
	Out = FHtsAcceptanceReport();
	if (!In.Net) return;
	const FHtsRoadNetwork& Net = *In.Net;
	const FHtsGeoRef Geo = In.Cells ? In.Cells->GetGeo() : FHtsGeoRef();
	const double Lo = Geo.LandscapeCornerM(), Hi = Geo.LandscapeCornerM() + Geo.LandscapeExtentM();

	// ======================================================================================= network: data integrity
	{
		FHits H; TSet<int32> Seen;
		for (const FHtsRoad& R : Net.Roads) { if (Seen.Contains(R.Uid)) H.Hit(R.Pts.Num() ? R.Pts[0] : FVector3d::ZeroVector, FString::Printf(TEXT("road id %d occurs twice"), R.Uid), R.Uid); Seen.Add(R.Uid); }
		Finish(Out, Q, TEXT("N01"), TEXT("network"), TEXT("road ids are unique"), H.Count, 0, TEXT("duplicates"), true, H, 3, TEXT("data"));
	}
	{
		FHits H;
		for (const FHtsRoad& R : Net.Roads)
			for (const FVector3d& P : R.Pts) { if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z)) { H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("road %d has a coordinate that is not a number"), R.Uid), R.Uid); break; } }
		Finish(Out, Q, TEXT("N02"), TEXT("network"), TEXT("every coordinate is a finite number"), H.Count, 0, TEXT("roads"), true, H, 3, TEXT("data"));
	}
	{
		FHits H;
		for (const FHtsRoad& R : Net.Roads) { if (R.Pts.Num() < 2 || R.Length() < 1.0) H.Hit(R.Pts.Num() ? R.Pts[0] : FVector3d::ZeroVector, FString::Printf(TEXT("road %d has %d points and %.2f m"), R.Uid, R.Pts.Num(), R.Length()), R.Uid); }
		Finish(Out, Q, TEXT("N03"), TEXT("network"), TEXT("no road without a course or shorter than 1 m"), H.Count, 0, TEXT("roads"), true, H, 3, TEXT("data"));
	}
	{
		FHits H;
		for (const FHtsJunction& J : Net.Junctions)
			for (const FHtsJunctionArm& A : J.Arms) { if (Net.FindRoad(A.Uid) == INDEX_NONE) H.Hit(FVector3d(J.X, J.Y, J.Z), FString::Printf(TEXT("a junction arm names road %d that does not exist"), A.Uid), A.Uid); }
		Finish(Out, Q, TEXT("N04"), TEXT("network"), TEXT("every junction arm names an existing road"), H.Count, 0, TEXT("arms"), true, H, 3, TEXT("data"));
	}
	{
		FHits H;
		for (const FHtsJunction& J : Net.Junctions)
			for (const FHtsJunctionArm& A : J.Arms)
			{
				const int32 Ri = Net.FindRoad(A.Uid);
				if (Ri == INDEX_NONE || Net.Roads[Ri].Pts.Num() < 2) continue;
				const FVector3d& E = A.Side == 0 ? Net.Roads[Ri].Pts[0] : Net.Roads[Ri].Pts.Last();
				const double D = FVector2d::Distance(HtsXy(E), FVector2d(J.X, J.Y));
				if (D > 30.0 && !J.bDeadEnd) H.Hit(E, FString::Printf(TEXT("road %d ends %.0f m from the centre of the junction it belongs to (the pad only reaches arms within 30 m)"), A.Uid, D), A.Uid);
			}
		Finish(Out, Q, TEXT("N05"), TEXT("network"), TEXT("junction arms end within 30 m of the junction"), H.Count, 0, TEXT("arms"), false, H, 2, TEXT("arm_far"));
	}
	// free ends
	TSet<int64> Armed;
	for (const FHtsJunction& J : Net.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	{
		FHits Main, Deck;
		TMap<uint64, TArray<TPair<int32, int32>>> EndGrid;
		for (int32 r = 0; r < Net.Roads.Num(); ++r) { if (Net.Roads[r].Pts.Num() < 2) continue; for (int32 k = 0; k < 2; ++k) { const FVector3d& P = k == 0 ? Net.Roads[r].Pts[0] : Net.Roads[r].Pts.Last(); EndGrid.FindOrAdd(Key2(FMath::FloorToInt(P.X / 8.0), FMath::FloorToInt(P.Y / 8.0))).Add(TPair<int32, int32>(r, k)); } }
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (R.Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				if (Armed.Contains(static_cast<int64>(R.Uid) * 2 + k)) continue;
				const FVector3d& P = k == 0 ? R.Pts[0] : R.Pts.Last();
				bool bTouch = false;
				for (int32 dx = -1; dx <= 1 && !bTouch; ++dx) for (int32 dy = -1; dy <= 1 && !bTouch; ++dy)
				{
					const TArray<TPair<int32, int32>>* L = EndGrid.Find(Key2(FMath::FloorToInt(P.X / 8.0) + dx, FMath::FloorToInt(P.Y / 8.0) + dy));
					if (!L) continue;
					for (const TPair<int32, int32>& E : *L) { if (E.Key != r && FVector2d::Distance(HtsXy(P), HtsXy(Net.Roads[E.Key].Pts[E.Value == 0 ? 0 : Net.Roads[E.Key].Pts.Num() - 1])) < 1.5) { bTouch = true; break; } }
				}
				if (bTouch) continue;
				if (IsDeckRoad(R))
				{
					// a tunnel end under the hill (the ground covers the tube) is closed by an end wall: nothing ends in the open there
					if (R.bTunnel && In.Natural && In.Natural->IsValid() && In.Natural->At(P.X, P.Y) - P.Z >= 6.2) continue;
					Deck.Hit(P, FString::Printf(TEXT("%s road %d: a bridge or tunnel ends in the open"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid), R.Uid);
				}
				else if (R.Cls <= 2 && !(In.Destinations && In.Destinations->Contains(P.X, P.Y))) Main.Hit(P, FString::Printf(TEXT("%s road %d ends in the open (a main road should lead somewhere)"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid), R.Uid);
			}
		}
		Finish(Out, Q, TEXT("N06"), TEXT("network"), TEXT("no main road (class 0-2) ends in the open"), Main.Count, 0, TEXT("ends"), false, Main, 2, TEXT("free_end"));
		Finish(Out, Q, TEXT("N07"), TEXT("network"), TEXT("no bridge or tunnel ends in the open"), Deck.Count, 0, TEXT("ends"), false, Deck, 3, TEXT("deck_end"));
	}
	if (In.Destinations)
	{
		// a road of any class that runs out in the open, away from every place of the map and from the border of the landscape, leads nowhere
		FHits Lost;
		TArray<FHtsLostEnd> Ends;
		HtsNetworkOps::FindLostEnds(Net, In.Destinations, Ends);
		for (const FHtsLostEnd& E : Ends)
		{
			if (E.bDestination || E.bDeck) continue;
			Lost.Hit(E.P, FString::Printf(TEXT("%s road %d runs out in the open after %.0f m, no place of the map is near (it leads nowhere)"), *FHtsRoadClasses::Get(E.Cls).Name, E.Uid, E.RoadM), E.Uid);
		}
		Finish(Out, Q, TEXT("N21"), TEXT("network"), TEXT("no road of any class leads nowhere (an end in the open, away from every place of the map)"), Lost.Count, 0, TEXT("ends"), false, Lost, 2, TEXT("lost_end"));
	}
	if (In.Destinations || In.MustReach)                  // (a run on a map: the small synthetic networks of the bench have several roads that are not meant to meet)
	{
		// the main roads are one network (register row I112, Docs/ROAD_CONNECTIVITY.md): a driver can go from the lowlands to the high roads. Main = the connected piece with the most road; every numbered road (class 0-2)
		// belongs to it, except the pieces that run out of the landscape (the data of the next map starts there), and every place of the must-reach list lies on it
		const TArray<int32> Comp = RoadComponents(Net, 1.5);
		TMap<int32, double> LenOf, NumberedM;
		TMap<int32, int32> FirstNumbered;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const double L = Net.Roads[r].Length();
			LenOf.FindOrAdd(Comp[r]) += L;
			if (Net.Roads[r].Cls <= 2 && Net.Roads[r].Pts.Num() >= 2) { NumberedM.FindOrAdd(Comp[r]) += L; if (!FirstNumbered.Contains(Comp[r])) FirstNumbered.Add(Comp[r], r); }
		}
		int32 Main = INDEX_NONE;
		double MainM = -1.0;
		for (const TPair<int32, double>& KV : LenOf) { if (KV.Value > MainM || (KV.Value == MainM && KV.Key < Main)) { MainM = KV.Value; Main = KV.Key; } }
		const bool bEdge = In.Destinations && In.Destinations->EdgeLo > -1.0e29;
		const double BLo = bEdge ? In.Destinations->EdgeLo : Lo, BHi = bEdge ? In.Destinations->EdgeHi : Hi, BM = bEdge ? In.Destinations->EdgeM : 40.0;
		TSet<int32> AtBorder;
		if (BHi > BLo)
		{
			for (int32 r = 0; r < Net.Roads.Num(); ++r)
			{
				if (Net.Roads[r].Pts.Num() < 2) continue;
				for (const FVector3d* E : { &Net.Roads[r].Pts[0], &Net.Roads[r].Pts.Last() })
					if (E->X < BLo + BM || E->X > BHi - BM || E->Y < BLo + BM || E->Y > BHi - BM) AtBorder.Add(Comp[r]);
			}
		}
		FHits Cut;
		for (const TPair<int32, int32>& KV : FirstNumbered)
		{
			if (KV.Key == Main || AtBorder.Contains(KV.Key)) continue;
			const FHtsRoad& R = Net.Roads[KV.Value];
			Cut.Hit(R.Pts[R.Pts.Num() / 2], FString::Printf(TEXT("%s road %d (%s) and %.0f m of main road with it are cut off from the main network"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, *R.Ref, NumberedM[KV.Key]), R.Uid, NumberedM[KV.Key]);
		}
		Finish(Out, Q, TEXT("N29"), TEXT("network"), TEXT("every main road (class 0-2) belongs to the one connected network (pieces at the border of the landscape apart)"), Cut.Count, 0, TEXT("pieces"), false, Cut, 2, TEXT("main_island"));
		if (In.MustReach && In.MustReach->Num() > 0)
		{
			constexpr double ReachM = 150.0;
			FHits Far;
			for (const FHtsMustReachPlace& Pl : *In.MustReach)
			{
				const FVector2d Q2(Pl.X, Pl.Y);
				int32 Best = INDEX_NONE;
				double BestD = ReachM;
				for (int32 r = 0; r < Net.Roads.Num(); ++r)
				{
					const TArray<FVector3d>& P = Net.Roads[r].Pts;
					for (int32 i = 0; i + 1 < P.Num(); ++i)
					{
						const FVector2d A = HtsXy(P[i]), AB = HtsXy(P[i + 1]) - A;
						const double L2 = AB.X * AB.X + AB.Y * AB.Y;
						const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(Q2 - A, AB) / L2, 0.0, 1.0) : 0.0;
						const double D = FVector2d::Distance(Q2, A + AB * T);
						if (D < BestD) { BestD = D; Best = r; }
					}
				}
				if (Best == INDEX_NONE) Far.Hit(FVector3d(Pl.X, Pl.Y, 0.0), FString::Printf(TEXT("%s: no road within %.0f m"), *Pl.Name, ReachM));
				else if (Comp[Best] != Main) Far.Hit(FVector3d(Pl.X, Pl.Y, 0.0), FString::Printf(TEXT("%s: the road %d %.0f m away is not part of the main network"), *Pl.Name, Net.Roads[Best].Uid, BestD), Net.Roads[Best].Uid);
			}
			Finish(Out, Q, TEXT("N30"), TEXT("network"), TEXT("every place of the must-reach list lies on the main network (a road within 150 m)"), Far.Count, 0, TEXT("places"), false, Far, 2, TEXT("place_unreached"));
		}
	}
	if (In.Restore && In.Restore->bEnabled && In.Restore->Skeleton)
	{
		// the stage that takes the main roads back runs once more, on a copy of the finished network: what it would still add is a main road that a later step took away again, or a break it could not close
		FHtsRoadNetwork Copy = Net;
		FHtsRestoreOptions Opt = *In.Restore;
		const bool bEdge = In.Destinations && In.Destinations->EdgeLo > -1.0e29;
		Opt.EdgeLo = (bEdge ? In.Destinations->EdgeLo : Lo) + 1.0; Opt.EdgeHi = (bEdge ? In.Destinations->EdgeHi : Hi) - 1.0;
		FHtsRestoreStats St;
		HtsNetworkOps::RestoreMainRoads(Copy, Opt, St);
		FHits Left;
		for (int32 r = Net.Roads.Num(); r < Copy.Roads.Num(); ++r)
			Left.Hit(Copy.Roads[r].Pts[Copy.Roads[r].Pts.Num() / 2], FString::Printf(TEXT("%s (%s): %.0f m of the numbered road is missing here (the restoration would take it back)"), *FHtsRoadClasses::Get(Copy.Roads[r].Cls).Name, *Copy.Roads[r].Ref, Copy.Roads[r].Length()), -1, Copy.Roads[r].Length());
		Finish(Out, Q, TEXT("N31"), TEXT("network"), TEXT("the restoration of the main roads finds nothing left to take back (a dry run on the finished network)"), St.Links + St.Detours + St.EndStretches, 0, TEXT("stretches"), false, Left, 2, TEXT("restore_left"));
	}
	if (In.Furniture && In.Cells)
	{
		// nothing of the roadside furniture (guard stones, parapets, rails, walls) stands on the surface of a road: the check reads the finished furniture and the finished road cells, not the code that built them
		FHits H;
		TArray<FVector3d> At;
		static const TArray<FVector3d> NoEnds;
		const int32 N = FHtsFurniture::AuditOnRoad(*In.Furniture, *In.Cells, In.FurnitureEnds ? *In.FurnitureEnds : NoEnds, At, 100000);
		for (const FVector3d& P : At) H.Hit(P, TEXT("a piece of furniture stands on the surface of a road"), -1);
		H.Count = N;
		Finish(Out, Q, TEXT("F01"), TEXT("furniture"), TEXT("no piece of roadside furniture stands on a road surface (triangles)"), N, 0, TEXT("triangles"), false, H, 3, TEXT("furniture_on_road"));
	}
	if (In.Cells && In.Drive)
	{
		// no wall or parapet of a structure stands on the surface of a road (F01 for the structures): the inner wall of a stacked hairpin, a parapet across a junction pad
		FHits H;
		TArray<FVector3d> At;
		static const TArray<FVector3d> NoEnds2;
		FHtsOnRoadRule Rule;
		Rule.OnlySlot = HtsSlots::Struct; Rule.MinDepthM = 0.5; Rule.ZBelowM = 0.15;
		const int32 N = FHtsFurniture::AuditOnRoad(*In.Cells, *In.Cells, In.FurnitureEnds ? *In.FurnitureEnds : NoEnds2, At, 100000, Rule);
		for (const FVector3d& P : At) H.Hit(P, TEXT("a wall or parapet of a structure stands on the surface of a road"), -1);
		H.Count = N;
		Finish(Out, Q, TEXT("F02"), TEXT("furniture"), TEXT("no wall or parapet of a structure stands on a road surface (triangles)"), N, 0, TEXT("triangles"), false, H, 3, TEXT("struct_on_road"));
	}
	if (In.Drive && In.DriveIssues)
	{
		// a truck can drive every lane of every road and every turn through every junction: nothing solid in its box (wall, barrier, rail, rock, pier), road surface under it, no step in the surface
		FHits Hb, Hh, Hs;
		for (const FVector3d& P : In.Drive->LeftAt) Hb.Hit(P, TEXT("a solid object stands in a lane (a wall, barrier, rail, rock or pier a truck would hit)"), -1);
		Hb.Count = In.Drive->BlockedLeft;
		for (const FHtsDriveIssue& I : *In.DriveIssues)
		{
			if (I.Connector >= 0) continue;                                    // the paths through a junction are the traffic plugin's business (its pads and its curves are checked by T01-T20); here the lanes of the roads
			if (I.Kind == TEXT("hole")) Hh.Hit(I.At, TEXT("a lane runs over a place without road surface"), I.Road);
			else if (I.Kind == TEXT("step")) Hs.Hit(I.At, FString::Printf(TEXT("the surface jumps %.2f m within 2 m along a lane"), I.Value), I.Road);
		}
		Hh.Count = In.Drive->HolesOnRoads; Hs.Count = In.Drive->StepsOnRoads;
		Finish(Out, Q, TEXT("N23"), TEXT("drive"), TEXT("every lane and every junction path is free of solid objects (samples every 2 m, a 2.5 m x 3 m box up to 3.4 m)"), In.Drive->BlockedLeft, 0, TEXT("samples"), false, Hb, 2, TEXT("lane_blocked"));
		Finish(Out, Q, TEXT("N24"), TEXT("drive"), TEXT("every lane of every road has road surface under it (no hole)"), In.Drive->HolesOnRoads, 0, TEXT("samples"), false, Hh, 2, TEXT("lane_hole"));
		Finish(Out, Q, TEXT("N25"), TEXT("drive"), TEXT("no step in the road surface along a lane of a road (a jump of 0.9 m or more over 2 m beyond the design profile)"), In.Drive->StepsOnRoads, 0, TEXT("samples"), false, Hs, 2, TEXT("lane_step"));
		// the paths through a junction too: the pad surface between the mouths of two arms at different heights is a wall that the lane path of the graph crosses (the hero road, game 886, 3497: the surface 2.4 m under the path)
		FHits Hj;
		for (const FHtsDriveIssue& I : *In.DriveIssues)
		{
			if (I.Connector >= 0 && I.Kind == TEXT("step")) Hj.Hit(I.At, FString::Printf(TEXT("the surface jumps %.2f m within 2 m along a junction path"), I.Value), -1);
		}
		Finish(Out, Q, TEXT("N41"), TEXT("drive"), TEXT("no step in the road surface along a junction path (a jump of 0.9 m or more over 2 m: the pad surface between two arms at different heights)"), Hj.Count, 0, TEXT("places"), false, Hj, 2, TEXT("lane_step_junction"));
			// and no twist: the surface under the two wheel tracks of a truck on a junction path (1.25 m either side) must not differ by more than 6 % across the track (the hero road: +7 %, -12 %, +11 %, +13 % along the turn of 180 degrees at node 242)
			FHits Ht;
			for (const FHtsDriveIssue& I : *In.DriveIssues)
			{
				if (I.Connector >= 0 && I.Kind == TEXT("twist")) Ht.Hit(I.At, FString::Printf(TEXT("the surface slopes %.0f %% across the wheel tracks along a junction path"), 100.0 * I.Value), -1);
			}
			Finish(Out, Q, TEXT("N42"), TEXT("drive"), TEXT("no twist of the surface along a junction path (the surface under the two wheel tracks 1.25 m either side of the path differs by 6 % or less across the track)"), Ht.Count, 0, TEXT("places"), false, Ht, 2, TEXT("lane_twist_junction"));
			// and ground under every wheel: the middle and the two wheel tracks of a truck on a junction path find the road surface, or a landscape no more than a kerb below it (the hero road, game 1242, 3837:
			// the inner lane of the bend through a node ran 2 m past the edge of the pad, the bare ground 0.5 m lower, the truck stood on its left wheels down the edge and could not drive on)
			FHits Hw;
			for (const FHtsDriveIssue& I : *In.DriveIssues)
			{
				if (I.Kind == TEXT("wheel")) Hw.Hit(I.At, FString::Printf(TEXT("a wheel of a truck on the junction path finds no ground for %.2f m below the path (it leaves the pad)"), I.Value), -1);
			}
			Finish(Out, Q, TEXT("N45"), TEXT("drive"), TEXT("every wheel of a truck on a junction path has ground under it (the middle and the wheel tracks 1.25 m either side: road surface, else the landscape no more than 0.3 m below the path)"), Hw.Count, 0, TEXT("places"), false, Hw, 2, TEXT("wheel_off_pad"));
	}
	if (In.Cells)
	{
		// the two ends of every two-arm junction are joined by road surface: a strip that reaches across, or a junction surface that spans the gap. A joint whose ends lie apart and that got no surface
		// leaves a hole with a rounded dead end on each side (607 on the Uttarakhand map until 2026-10-22: deck ends and links, the rule that "the roads meet end to end" was wrong for them)
		FHits H;
		auto Covered = [&](double X, double Y, double Z) -> bool
		{
			const FIntPoint K = In.Cells->KeyOf(X, Y);
			for (int32 Cx = K.X - 1; Cx <= K.X + 1; ++Cx) for (int32 Cy = K.Y - 1; Cy <= K.Y + 1; ++Cy)
			{
				const FHtsMeshCells::FCell* C = In.Cells->All().Find(FIntPoint(Cx, Cy));
				if (!C) continue;
				for (const TPair<int32, TArray<int32>>& S : C->TrisBySlot)
				{
					if (!(S.Key <= HtsSlots::TRK || S.Key == HtsSlots::Junction || (S.Key >= HtsSlots::JunctionNH && S.Key <= HtsSlots::JunctionTRK))) continue;
					for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
					{
						const FVector3d &A = C->P[S.Value[i]], &B = C->P[S.Value[i + 1]], &D = C->P[S.Value[i + 2]];
						if (X < FMath::Min3(A.X, B.X, D.X) - 0.02 || X > FMath::Max3(A.X, B.X, D.X) + 0.02 || Y < FMath::Min3(A.Y, B.Y, D.Y) - 0.02 || Y > FMath::Max3(A.Y, B.Y, D.Y) + 0.02) continue;
						const double Den = (B.X - A.X) * (D.Y - A.Y) - (B.Y - A.Y) * (D.X - A.X);
						if (FMath::Abs(Den) < 1e-9) continue;
						const double L1 = ((X - A.X) * (D.Y - A.Y) - (Y - A.Y) * (D.X - A.X)) / Den, L2 = ((B.X - A.X) * (Y - A.Y) - (B.Y - A.Y) * (X - A.X)) / Den, L0 = 1.0 - L1 - L2;
						if (L0 < -0.02 || L1 < -0.02 || L2 < -0.02) continue;
						if (FMath::Abs(L0 * A.Z + L1 * B.Z + L2 * D.Z - Z) < 2.0) return true;
					}
				}
			}
			return false;
		};
		for (const FHtsJunction& J : Net.Junctions)
		{
			if (J.Arms.Num() != 2 || J.bDeadEnd) continue;
			const int32 Ia = Net.FindRoad(J.Arms[0].Uid), Ib = Net.FindRoad(J.Arms[1].Uid);
			if (Ia == INDEX_NONE || Ib == INDEX_NONE || Ia == Ib) continue;
			const FHtsRoad &A = Net.Roads[Ia], &B = Net.Roads[Ib];
			if (A.Pts.Num() < 2 || B.Pts.Num() < 2) continue;
			const FVector3d& Ea = J.Arms[0].Side == 0 ? A.Pts[0] : A.Pts.Last();
			const FVector3d& Eb = J.Arms[1].Side == 0 ? B.Pts[0] : B.Pts.Last();
			const double Gap = FVector2d::Distance(HtsXy(Ea), HtsXy(Eb));
			if (Gap <= 2.5) continue;
			bool bHole = false;
			for (const double T : { 0.2, 0.5, 0.8 })
			{
				const FVector3d Q3 = Ea + (Eb - Ea) * T;
				if (!Covered(Q3.X, Q3.Y, Q3.Z)) { bHole = true; break; }
			}
			if (bHole) H.Hit(FVector3d(J.X, J.Y, J.Z), FString::Printf(TEXT("the two roads of this joint (%d and %d) end %.1f m apart and no road surface lies between them (a hole with a dead end on each side)"), A.Uid, B.Uid, Gap), A.Uid, Gap);
		}
		Finish(Out, Q, TEXT("N22"), TEXT("network"), TEXT("the two road ends of every joint are joined by road surface (no hole between a deck end and the road)"), H.Count, 0, TEXT("joints"), false, H, 2, TEXT("joint_gap"));

		// a fork leaves a wedge of bare ground between two neighbouring arms. Where the ground in the wedge lies well below the road (the carve opens the ground under a deck, an embankment does not
		// reach into a narrow wedge) the wedge is a pit with vertical walls (producer, 2026-10-22, the bridge end at 1562 / 2306). N26 checks the forks of decks, N27 the other forks.
		if (In.Ground && In.Ground->IsValid())
		{
			FHits Hd, Ho;
			auto ArmAt = [&](const FHtsRoad& R, int32 Side, double Dist, FVector3d& OutP, FVector2d& OutT)
			{
				const int32 N = R.Pts.Num();
				double Acc = 0.0;
				OutP = Side == 0 ? R.Pts.Last() : R.Pts[0];
				OutT = FVector2d(1, 0);
				for (int32 k = 0; k + 1 < N; ++k)
				{
					const FVector3d& A = Side == 0 ? R.Pts[k] : R.Pts[N - 1 - k];
					const FVector3d& B = Side == 0 ? R.Pts[k + 1] : R.Pts[N - 2 - k];
					const double Len = FVector2d::Distance(HtsXy(A), HtsXy(B));
					if (Len < 1e-6) continue;
					OutT = (HtsXy(B) - HtsXy(A)) / Len;
					if (Acc + Len >= Dist) { OutP = A + (B - A) * ((Dist - Acc) / Len); return; }
					Acc += Len;
				}
			};
			struct FForkArm { double Ang; int32 Road; int32 Side; };
			for (const FHtsJunction& J : Net.Junctions)
			{
				if (J.Arms.Num() < 2 || J.bDeadEnd) continue;
				TArray<FForkArm> Arms;
				for (const FHtsJunctionArm& A : J.Arms)
				{
					const int32 Ri = Net.FindRoad(A.Uid);
					if (Ri == INDEX_NONE || Net.Roads[Ri].Pts.Num() < 2) continue;
					FVector3d P3; FVector2d T;
					ArmAt(Net.Roads[Ri], A.Side, 8.0, P3, T);
					Arms.Add({ FMath::Atan2(T.Y, T.X), Ri, A.Side });
				}
				Arms.Sort([](const FForkArm& X, const FForkArm& Y) { return X.Ang < Y.Ang; });
				const int32 NA = Arms.Num();
				for (int32 q = 0; q < NA && NA >= 2; ++q)
				{
					const FForkArm &A = Arms[q], &B = Arms[(q + 1) % NA];
					if (NA == 2 && q == 1) break;
					double Gap = B.Ang - A.Ang;
					if (Gap <= 0.0) Gap += 2.0 * PI;
					if (Gap > FMath::DegreesToRadians(100.0)) continue;
					const FHtsRoad &Ra = Net.Roads[A.Road], &Rb = Net.Roads[B.Road];
					const double Ha = HalfOfRoad(Ra), Hb = HalfOfRoad(Rb);
					bool bHit = false;
					double Wd = 0.0, Dp = 0.0;
					FVector3d At = FVector3d::ZeroVector;
					for (double D = 3.0; D <= 30.0 && !bHit; D += 1.5)
					{
						FVector3d Pa, Pb; FVector2d Ta, Tb;
						ArmAt(Ra, A.Side, D, Pa, Ta);
						ArmAt(Rb, B.Side, D, Pb, Tb);
						const FVector2d Ea = HtsXy(Pa) + FVector2d(-Ta.Y, Ta.X) * Ha, Eb = HtsXy(Pb) - FVector2d(-Tb.Y, Tb.X) * Hb;      // the outer edges that face each other
						const double W = FVector2d::Distance(Ea, Eb);
						if (W < 1.0 || W > 5.5) continue;
						const FVector2d M = 0.5 * (Ea + Eb);
						const double Zr = 0.5 * (Pa.Z + Pb.Z);
						const double Depth = Zr - In.Ground->At(M.X, M.Y);
						if (Depth < 1.2) continue;
						if (Covered(M.X, M.Y, Zr)) continue;
						bHit = true; Wd = W; Dp = Depth; At = FVector3d(M.X, M.Y, Zr);
					}
					if (!bHit) continue;
					const bool bDeck = Ra.bBridge || Rb.bBridge;
					(bDeck ? Hd : Ho).Hit(At, FString::Printf(TEXT("the wedge between roads %d and %d at this fork is %.1f m wide, bare, and %.1f m below the road (a pit with vertical walls)"), Ra.Uid, Rb.Uid, Wd, Dp), Ra.Uid, Wd);
				}
			}
			Finish(Out, Q, TEXT("N26"), TEXT("network"), TEXT("no bare wedge (under 5.5 m wide) beside a deck at a fork lies 1.2 m or more below the road"), Hd.Count, 0, TEXT("wedges"), false, Hd, 2, TEXT("gore_pit"));
			Finish(Out, Q, TEXT("N27"), TEXT("network"), TEXT("(note) no bare wedge (under 5.5 m wide) at any other fork lies 1.2 m or more below the road"), Ho.Count, 0, TEXT("wedges"), false, Ho, 1, TEXT("gore_pit_other"));
		}
	}
	if (In.Mesh)
	{
		FHits H;
		for (int32 i = 0; i < In.Mesh->TipSpots.Num(); ++i) H.Hit(In.Mesh->TipSpots[i], TEXT("a road ends in a tapered tip or a rounded cap (no turning area)"), In.Mesh->TipRoads.IsValidIndex(i) ? In.Mesh->TipRoads[i] : -1);
		H.Count = In.Mesh->Tips;
		Finish(Out, Q, TEXT("N08"), TEXT("network"), TEXT("no road end is a tapered tip or cap (every end has a turning area)"), In.Mesh->Tips, 0, TEXT("ends"), false, H, 1, TEXT("tip"));
	}
	if (In.Widths)
	{
		FHits H;
		for (const FHtsRoad& R : Net.Roads) { const double Want = In.Widths->WantM(R.Cls); if (!R.bDual && R.Width < Want - 0.01 && R.Pts.Num()) H.Hit(R.Pts[0], FString::Printf(TEXT("road %d is %.2f m wide, the class minimum is %.2f m"), R.Uid, R.Width, Want), R.Uid, R.Length()); }
		Finish(Out, Q, TEXT("N09"), TEXT("network"), TEXT("every carriageway has the width of its class (truck width)"), H.Count, 0, TEXT("roads"), false, H, 2, TEXT("width"));
		// two trucks must be able to pass each other on every road: carriageway and paved shoulders together (a very close pass is enough); this catches a table or a slider set too narrow
		FHits Narrow;
		const double Need = In.Widths->TwoTrucksM();
		for (const FHtsRoad& R : Net.Roads)
		{
			if (R.bDual || !R.Pts.Num() || R.Cls >= 5) continue;                      // (a track is one lane by design)
			const double Use = R.Width + 2.0 * FHtsRoadClasses::Get(R.Cls).Shoulder;
			if (Use < Need - 0.01) Narrow.Hit(R.Pts[0], FString::Printf(TEXT("road %d has %.2f m for traffic (carriageway %.2f m and shoulders), two trucks of %.2f m need %.2f m"), R.Uid, Use, R.Width, In.Widths->TruckM, Need), R.Uid, R.Length());
		}
		Finish(Out, Q, TEXT("N18"), TEXT("network"), TEXT("two trucks can pass each other on every road (carriageway + shoulders)"), Narrow.Count, 0, TEXT("roads"), false, Narrow, 2, TEXT("narrow"));
		if (In.Mesh)
		{
			// the width that is left after the fold guard of the strip: on the inside of a tight bend the road narrows
			FHits Squeezed;
			for (const FHtsMesherStats::FNarrowSpot& N : In.Mesh->NarrowSpots)
				Squeezed.Hit(N.P, FString::Printf(TEXT("road %d is squeezed to %.2f m for %.0f m by a bend of %.1f m radius (two trucks need %.2f m)"), N.RoadUid, N.UseM, N.LengthM, N.RadiusM, Need), N.RoadUid, N.LengthM);
			Finish(Out, Q, TEXT("N19"), TEXT("network"), TEXT("no stretch of road is squeezed under two truck widths by a tight bend (metres)"), Squeezed.Sum, 0.0, TEXT("m"), false, Squeezed, 2, TEXT("squeezed"));
		}
	}
	{
		FHits H; double Total = 0.0;
		for (const FHtsRoad& R : Net.Roads)
		{
			if (IsDeckRoad(R)) continue;
			const double Lim = FHtsRoadClasses::Get(R.Cls).Grade * 1.3;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const double D = FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
				Total += D;
				if (D < 0.5) continue;
				const double G = FMath::Abs(R.Pts[i + 1].Z - R.Pts[i].Z) / D;
				if (G > Lim && D > 2.0) H.Hit(R.Pts[i], FString::Printf(TEXT("%s road %d climbs %.0f %% over %.0f m (class limit %.0f %%)"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, 100.0 * G, D, 100.0 * FHtsRoadClasses::Get(R.Cls).Grade), R.Uid, D);
			}
		}
		Finish(Out, Q, TEXT("N10"), TEXT("network"), TEXT("road length steeper than 1.3 x the class grade (share of all road length)"), 100.0 * H.Sum / FMath::Max(Total, 1.0), 1.0, TEXT("% of length"), false, H, 2, TEXT("grade"));
		// what a truck feels: the sustained grade over 30 m of the national and state highways (studio head, 2026-10-26: no sustained grade over 14 % on NH and SH; the hero road had 21-27 % and the
		// unladen truck stopped in first gear; 14 % at the map's 1:19 / 1:10 scale is 7.4 % real, IRC:52's exceptional gradient for hill roads is 7 %)
		{
			const FHtsGradeHistogram G = HtsGrades::Histogram(Net, 30.0);
			UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *G.ToString(0.14));
			FHits Hg;
			double OverM = 0.0;
			for (int32 Cls = 0; Cls <= 1; ++Cls) for (int32 B = HtsGrades::BinOf(0.14); B < FHtsGradeHistogram::NumBins; ++B) OverM += G.Metres[Cls][B];
			for (const FHtsGradeSpot& W : G.Worst) { if (W.Cls <= 1) Hg.Hit(W.At, FString::Printf(TEXT("%s road %d climbs %.0f %% over 30 m"), W.Cls == 0 ? TEXT("NH") : TEXT("SH"), W.Road, 100.0 * W.Grade), W.Road); }
			Hg.Count = FMath::RoundToInt32(OverM);
			// the jolt a truck feels (A2 / A8 of the known-issues scan, 2026-10-28: drops of -39 % and -77 % on the hero legs): the grade over the 5 m before a point against the 5 m after it, along every
			// numbered road (class 0-2), decks included; a change of more than 20 points is a jolt (a vertical curve a truck takes at 30 km/h with a jump of the cab); one hit per stretch, at its worst point
			FHits Hj;
			for (const FHtsRoad& R : Net.Roads)
			{
				if (R.Cls > 2 || R.Pts.Num() < 3) continue;
				TArray<double> S;
				S.SetNumZeroed(R.Pts.Num());
				for (int32 k = 1; k < R.Pts.Num(); ++k) S[k] = S[k - 1] + FVector2d::Distance(HtsXy(R.Pts[k - 1]), HtsXy(R.Pts[k]));
				if (!FMath::IsFinite(S.Last()) || S.Last() > 1e5) continue;                // (a road with points that are not numbers, or one beyond the map: nothing to measure)
				// the height every metre along the road, in one pass
				TArray<double> Z1;
				TArray<FVector3d> P1;
				for (int32 k = 0, m = 0; m <= FMath::FloorToInt32(S.Last()); ++m)
				{
					while (k + 2 < S.Num() && S[k + 1] < m) ++k;
					const double T = FMath::Clamp((m - S[k]) / FMath::Max(S[k + 1] - S[k], 1e-9), 0.0, 1.0);
					P1.Add(FMath::Lerp(R.Pts[k], R.Pts[k + 1], T)); Z1.Add(P1.Last().Z);
				}
				bool bIn = false;
				double Worst = 0.0;
				int32 WorstM = 0;
				auto Flush = [&]() { if (bIn) Hj.Hit(P1[WorstM], FString::Printf(TEXT("%s road %d%s%s: the grade changes by %.0f points within 10 m (a jolt)"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, R.Ref.IsEmpty() ? TEXT("") : TEXT(" "), *R.Ref, 100.0 * Worst), R.Uid); bIn = false; Worst = 0.0; };
				for (int32 m = 5; m + 5 < Z1.Num(); ++m)
				{
					const double J = FMath::Abs((Z1[m + 5] - Z1[m]) / 5.0 - (Z1[m] - Z1[m - 5]) / 5.0);
					if (J > 0.20) { if (J > Worst) { Worst = J; WorstM = m; } bIn = true; }
					else Flush();
				}
				Flush();
			}
			Finish(Out, Q, TEXT("N48"), TEXT("network"), TEXT("no jolt on a numbered road: the grade over 5 m before and after a point differs by at most 20 points"), Hj.Count, 0, TEXT("jolts"), false, Hj, 2, TEXT("jolt"));
			Finish(Out, Q, TEXT("N46"), TEXT("network"), TEXT("no sustained grade (over 30 m) of an NH or SH road is steeper than 14 % (metres of road)"), OverM, 0.0, TEXT("m"), false, Hg, 2, TEXT("grade_sustained"));
		}
	}
	{
		FHits H;
		for (const FHtsRoad& R : Net.Roads)
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const double D = FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
				if (FMath::Abs(R.Pts[i + 1].Z - R.Pts[i].Z) > 2.0 + 0.3 * D) H.Hit(R.Pts[i], FString::Printf(TEXT("road %d steps %.1f m in height over %.1f m"), R.Uid, R.Pts[i + 1].Z - R.Pts[i].Z, D), R.Uid);
			}
		Finish(Out, Q, TEXT("N11"), TEXT("network"), TEXT("no step in a road's height profile (2 m + 30 % of the segment)"), H.Count, 0, TEXT("steps"), false, H, 2, TEXT("z_step"));
	}
	{
		FHits H;
		if (In.Mesh)
		{
			// measured on the course the strip is swept along (the resampled spline): the data keeps a point every 5 m, a bend of 2 m radius cannot be seen in it
			for (const FHtsMesherStats::FTightSpot& T : In.Mesh->TightSpots)
				H.Hit(T.P, FString::Printf(TEXT("road %d turns with a radius of %.1f m over %.0f m: tighter than its half width of %.1f m"), T.RoadUid, T.RadiusM, T.LengthM, T.HalfM), T.RoadUid, T.LengthM);
		}
		else
		{
			for (const FHtsRoad& R : Net.Roads)
			{
				if (IsDeckRoad(R) || R.bDual) continue;
				const double Hw = 0.5 * R.Width;
				for (int32 i = 1; i + 1 < R.Pts.Num(); ++i)
				{
					const FVector2d A = HtsXy(R.Pts[i - 1]), B = HtsXy(R.Pts[i]), C = HtsXy(R.Pts[i + 1]);
					const double Ab = FVector2d::Distance(A, B), Bc = FVector2d::Distance(B, C), Ac = FVector2d::Distance(A, C);
					if (Ab < 2.0 || Bc < 2.0) continue;
					const double Area2 = FMath::Abs(Cross(B - A, C - A));
					const double Rad = Area2 > 1e-9 ? Ab * Bc * Ac / (2.0 * Area2) : 1e9;
					if (Rad < FMath::Max(0.8 * Hw, 2.5)) H.Hit(R.Pts[i], FString::Printf(TEXT("road %d turns with a radius of %.1f m, less than its half width %.1f m (the cross-section folds)"), R.Uid, Rad, Hw), R.Uid);
				}
			}
		}
		Finish(Out, Q, TEXT("N12"), TEXT("network"), TEXT("no bend tighter than the half width of its road"), H.Count, 0, TEXT("bends"), false, H, 2, TEXT("tight_bend"));
	}
	// the target of the bend opener (FHtsBendOptions::MinRadiusM, the larger of the class radius and 1.25 half widths) measured on the finished network for the numbered roads (class 0-2): the heavy truck of the lane drive
	// (turning circle 7.7 m) went off the road at the bends of 5.9 m and less that the opener left; the opener's own limits: the first and the last 6 m of a road, no bridges or tunnels
	{
		FHits H;
		const FHtsBendOptions BO;
		auto Radius3 = [](const FVector2d& A, const FVector2d& B, const FVector2d& C)
		{
			const double Ab = FVector2d::Distance(A, B), Bc = FVector2d::Distance(B, C), Ca = FVector2d::Distance(C, A);
			const double Cr = FMath::Abs((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
			if (Ab < 0.3 || Bc < 0.3) return 1e9;
			if (Cr < 1e-9) return FVector2d::DotProduct(A - B, C - B) > 0.0 ? 0.5 * FMath::Min(Ab, Bc) : 1e9;
			return Ab * Bc * Ca / (2.0 * Cr);
		};
		for (const FHtsRoad& R : Net.Roads)
		{
			if (R.Cls > 2 || R.Pts.Num() < 3 || R.bBridge || R.bTunnel || !R.Structure.IsEmpty()) continue;
			const double Rmin = FMath::Max(BO.MinRadiusM[R.Cls], BO.PerHalf * (0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder));
			TArray<FVector2d> P;                                            // the road at a spacing of 2 m, like the opener
			TArray<double> Arc;
			P.Add(HtsXy(R.Pts[0])); Arc.Add(0.0);
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector2d A = HtsXy(R.Pts[i]), B = HtsXy(R.Pts[i + 1]);
				const int32 N = FMath::Max(1, FMath::CeilToInt(FVector2d::Distance(A, B) / BO.SpacingM));
				for (int32 k = 1; k <= N; ++k)
				{
					const FVector2d V = A + (B - A) * (static_cast<double>(k) / N);
					if (FVector2d::Distance(V, P.Last()) < 0.05) continue;
					Arc.Add(Arc.Last() + FVector2d::Distance(V, P.Last())); P.Add(V);
				}
			}
			bool bIn = false;
			double Worst = 1e9;
			FVector2d WorstP = P[0];
			auto Flush = [&]()
			{
				if (bIn) H.Hit(FVector3d(WorstP.X, WorstP.Y, R.Pts[0].Z), FString::Printf(TEXT("%s road %d (%s%s) has a bend of radius %.1f m where its class wants %.1f m"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, *R.Ref, R.Name == TEXT("RESTORED") ? TEXT(", restored") : TEXT(""), Worst, Rmin), R.Uid);
				bIn = false; Worst = 1e9;
			};
			for (int32 i = 1; i + 1 < P.Num(); ++i)
			{
				const bool bFree = Arc[i] >= BO.EndKeepM && Arc[i] <= Arc.Last() - BO.EndKeepM;
				const double Rad = bFree ? Radius3(P[i - 1], P[i], P[i + 1]) : 1e9;
				if (Rad < Rmin * 0.9) { if (Rad < Worst) { Worst = Rad; WorstP = P[i]; } bIn = true; }
				else Flush();
			}
			Flush();
		}
		Finish(Out, Q, TEXT("N43"), TEXT("network"), TEXT("no bend of a numbered road (class 0-2) tighter than 0.9 x the class radius of the bend opener (9 m NH / SH, 8.5 m MDR; the first and last 6 m of a road apart)"), H.Count, 0, TEXT("bends"), false, H, 2, TEXT("tight_bend_class"));
	}
	// the player's truck through every hairpin (producer, 2026-10-28: a 6x4 stuck in the apex of a switchback, the lower road against the retaining wall of the upper one): its swept path at full lock lies on the
	// surface, the widened apex included (HtsHairpins, D-HP1); what is left is a hairpin whose outer side another road at another level blocks, or one that would need more than 3 m of widening
	{
		FHits H;
		for (const FHtsHairpin& X : HtsHairpins::Find(Net))
		{
			if (X.Verdict == EHtsHairpinVerdict::Fits) continue;
			H.Hit(X.Apex, FString::Printf(TEXT("%s road %d%s%s: a hairpin of %.1f m (turns %.0f deg) lacks %.1f m on its outer edge for the truck (%.1f m widened, %.1f m of room before another road at another level, legs %.1f m apart): %s"),
				*FHtsRoadClasses::Get(X.Cls).Name, X.Road, X.Ref.IsEmpty() ? TEXT("") : TEXT(" "), *X.Ref, X.RadiusM, X.TurnDeg, X.NeedM - X.WidenedM, X.WidenedM, FMath::Min(X.RoomM, 999.0), FMath::Min(X.LegGapM, 999.0), HtsHairpins::VerdictName(X.Verdict)), X.Road);
		}
		Finish(Out, Q, TEXT("N47"), TEXT("network"), TEXT("the player's truck (inner rear wheel 11.5 m at full lock, 2.5 m wide) turns every hairpin of a truck road on its surface, widened apexes included"), H.Count, 0, TEXT("hairpins"), false, H, 2, TEXT("hairpin_truck"));
	}
	// crossings of two roads at the same height without a junction
	{
		FHits H;
		TMap<uint64, TArray<TPair<int32, int32>>> SegGrid;
		TMap<uint64, TArray<int32>> JGrid;
		for (int32 j = 0; j < Net.Junctions.Num(); ++j) JGrid.FindOrAdd(Key2(FMath::FloorToInt(Net.Junctions[j].X / 40.0), FMath::FloorToInt(Net.Junctions[j].Y / 40.0))).Add(j);
		auto NearJunction = [&](const FVector2d& P)
		{
			const int32 Gx = FMath::FloorToInt(P.X / 40.0), Gy = FMath::FloorToInt(P.Y / 40.0);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = JGrid.Find(Key2(Gx + dx, Gy + dy));
				if (!L) continue;
				for (int32 j : *L) { if (FVector2d::Distance(FVector2d(Net.Junctions[j].X, Net.Junctions[j].Y), P) < Net.Junctions[j].R + 14.0) return true; }
			}
			return false;
		};
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / 16.0), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / 16.0);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / 16.0), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / 16.0);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) SegGrid.FindOrAdd(Key2(X, Y)).Add(TPair<int32, int32>(r, i));
			}
		}
		TSet<uint64> Done;
		for (const TPair<uint64, TArray<TPair<int32, int32>>>& Cell : SegGrid)
		{
			const TArray<TPair<int32, int32>>& L = Cell.Value;
			for (int32 a = 0; a < L.Num(); ++a) for (int32 b = a + 1; b < L.Num(); ++b)
			{
				if (L[a].Key == L[b].Key) continue;
				const uint64 Pair = (static_cast<uint64>(L[a].Key) << 44) ^ (static_cast<uint64>(L[a].Value) << 32) ^ (static_cast<uint64>(L[b].Key) << 12) ^ static_cast<uint64>(L[b].Value);
				if (Done.Contains(Pair)) continue;
				Done.Add(Pair);
				const FHtsRoad &Ra = Net.Roads[L[a].Key], &Rb = Net.Roads[L[b].Key];
				const FVector3d &A0 = Ra.Pts[L[a].Value], &A1 = Ra.Pts[L[a].Value + 1], &B0 = Rb.Pts[L[b].Value], &B1 = Rb.Pts[L[b].Value + 1];
				const FVector2d D1 = HtsXy(A1) - HtsXy(A0), D2 = HtsXy(B1) - HtsXy(B0);
				const double Den = Cross(D1, D2);
				if (FMath::Abs(Den) < 1e-9) continue;
				const double Ta = Cross(HtsXy(B0) - HtsXy(A0), D2) / Den, Tb = Cross(HtsXy(B0) - HtsXy(A0), D1) / Den;
				if (Ta < -1e-9 || Ta >= 1.0 - 1e-9 || Tb < -1e-9 || Tb >= 1.0 - 1e-9) continue;          // half open: a crossing at a vertex of a road or of a river is found once, not never
				const double Za = A0.Z + (A1.Z - A0.Z) * Ta, Zb = B0.Z + (B1.Z - B0.Z) * Tb;
				const FVector2d P = HtsXy(A0) + D1 * Ta;
				if (FMath::Abs(Za - Zb) < 1.5 && !NearJunction(P)) H.Hit(FVector3d(P.X, P.Y, Za), FString::Printf(TEXT("road %d and road %d cross at the same height without a junction"), Ra.Uid, Rb.Uid), Ra.Uid);
			}
		}
		Finish(Out, Q, TEXT("N13"), TEXT("network"), TEXT("no two roads cross at the same height without a junction"), H.Count, 0, TEXT("crossings"), false, H, 3, TEXT("crossing"));
	}
	if (In.Stack)
	{
		FHtsRoadNetwork Dry;
		FHtsStackStats SS;
		HtsNetworkOps::MarkStackedLegs(Net, *In.Stack, Dry, SS);
		FHits H; H.Count = SS.Decks;
		for (const FHtsRoad& R : Dry.Roads) { if (R.bBridge && R.Structure == TEXT("viaduct")) { bool bWas = false; const int32 Wi = Net.FindRoad(R.Uid); if (Wi != INDEX_NONE && Net.Roads[Wi].bBridge) bWas = true; if (!bWas && R.Pts.Num()) H.Hit(R.Pts[R.Pts.Num() / 2], FString::Printf(TEXT("road %d still lies over another road"), R.Uid), R.Uid); } }
		H.Count = H.At.Num() > 0 ? FMath::Max(H.Count, H.At.Num()) : SS.Decks;
		Finish(Out, Q, TEXT("N14"), TEXT("network"), TEXT("no road leg lies over another one without a deck"), SS.Decks, 0, TEXT("stretches"), false, H, 3, TEXT("stacked"));
	}
	if (In.Clearance)
	{
		// a deck that runs over a road with less than a truck's height under it (N23 finds the lanes it blocks; this finds the decks on the network alone, in seconds)
		FHtsRoadNetwork Probe = Net;
		FHtsClearanceStats CS;
		HtsNetworkOps::LiftDecksOverRoads(Probe, *In.Clearance, CS, true);
		FHits H;
		for (int32 k = 0; k < CS.ShortAt.Num(); ++k) H.Hit(CS.ShortAt[k], FString::Printf(TEXT("road %d is a deck over a road with less than %.1f m between the two surfaces"), CS.ShortUid[k], In.Clearance->ClearM), CS.ShortUid[k]);
		Finish(Out, Q, TEXT("N28"), TEXT("network"), TEXT("a truck fits under every deck that runs over a road (surface 4.7 m above the road under it)"), H.Count, 0, TEXT("decks"), false, H, 2, TEXT("low_deck"));
	}
	// the baseline: the OSM extract when the run has it (directive 2026-10-29, register F-03: the input network is already thinned by the data step, so what the data step dropped was never "missing")
	const FHtsRoadNetwork* Base = (In.OsmSource && In.OsmSource->Roads.Num() > 0) ? In.OsmSource : In.Source;
	if (Base && Base->Roads.Num() > 0)
	{
		// producer, 2026-10-23, "keep all the roads, no need to remove anything": every road of the data is still on the map. Each road of the input is walked in steps of StepM; a sample that lies farther than CoverM
		// from every road of the prepared network is a stretch that was lost (a spur, an island, a road that led nowhere ...). Duplicates lie on the road that is kept, collapsed connectors and loops within a pad's reach of
		// it, the bend opener moves a line by 12 m at most. The test reads the two networks only (a whole map takes about a second).
		constexpr double CoverM = 24.0, StepM = 6.0, MinLostM = 12.0, CellM = 32.0;
		TMap<uint64, TArray<TPair<int32, int32>>> SegGrid;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const TArray<FVector3d>& P = Net.Roads[r].Pts;
			for (int32 i = 0; i + 1 < P.Num(); ++i)
			{
				const int32 X0 = FMath::FloorToInt(FMath::Min(P[i].X, P[i + 1].X) / CellM), X1 = FMath::FloorToInt(FMath::Max(P[i].X, P[i + 1].X) / CellM);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(P[i].Y, P[i + 1].Y) / CellM), Y1 = FMath::FloorToInt(FMath::Max(P[i].Y, P[i + 1].Y) / CellM);
				for (int32 cx = X0; cx <= X1; ++cx) for (int32 cy = Y0; cy <= Y1; ++cy) SegGrid.FindOrAdd(Key2(cx, cy)).Add(TPair<int32, int32>(r, i));
			}
		}
		auto OnMap = [&](const FVector2d& Pt) -> bool
		{
			const int32 Cx = FMath::FloorToInt(Pt.X / CellM), Cy = FMath::FloorToInt(Pt.Y / CellM);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<TPair<int32, int32>>* L = SegGrid.Find(Key2(Cx + dx, Cy + dy));
				if (!L) continue;
				for (const TPair<int32, int32>& S : *L)
				{
					const TArray<FVector3d>& P = Net.Roads[S.Key].Pts;
					const FVector2d A = HtsXy(P[S.Value]), AB = HtsXy(P[S.Value + 1]) - A;
					const double L2 = AB.X * AB.X + AB.Y * AB.Y;
					const double T = L2 > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(Pt - A, AB) / L2, 0.0, 1.0) : 0.0;
					if (FVector2d::DistSquared(Pt, A + AB * T) <= CoverM * CoverM) return true;
				}
			}
			return false;
		};
		FHits H;
		const bool bOsm = Base == In.OsmSource;
		double Sampled[6] = {}, Lost[6] = {};
		for (const FHtsRoad& R : Base->Roads)
		{
			double Run = 0.0, Carry = 0.0;
			FVector3d RunAt = FVector3d::ZeroVector;
			const int32 Cl = FMath::Clamp(R.Cls, 0, 5);
			auto Flush = [&]()
			{
				if (Run >= MinLostM)
				{
					Lost[Cl] += Run;
					if (bOsm) H.Hit(RunAt, FString::Printf(TEXT("%s OSM way %lld: %.0f m of it are not on the map"), *FHtsRoadClasses::Get(R.Cls).Name, R.WayId, Run), R.Uid, Run);
					else H.Hit(RunAt, FString::Printf(TEXT("%s road %d of the data: %.0f m of it are not on the map any more"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, Run), R.Uid, Run);
				}
				Run = 0.0;
			};
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector2d A = HtsXy(R.Pts[i]), B = HtsXy(R.Pts[i + 1]);
				const double L = FVector2d::Distance(A, B);
				if (!(L > 1e-6)) continue;
				double S = Carry;
				for (; S < L; S += StepM)
				{
					const FVector2d Pt = A + (B - A) * (S / L);
					const bool bInside = Pt.X >= In.SourceMinXY && Pt.X <= In.SourceMaxXY && Pt.Y >= In.SourceMinXY && Pt.Y <= In.SourceMaxXY;
					if (bInside) Sampled[Cl] += StepM;
					if (bInside && !OnMap(Pt)) { if (Run <= 0.0) RunAt = FVector3d(Pt.X, Pt.Y, R.Pts[i].Z); Run += StepM; }
					else Flush();
				}
				Carry = S - L;
			}
			Flush();
		}
		FString Cover;
		for (int32 c = 0; c < 6; ++c) if (Sampled[c] > 0.0) Cover += FString::Printf(TEXT("%s%s %.1f %%"), Cover.IsEmpty() ? TEXT("") : TEXT(", "), *FHtsRoadClasses::Get(c).Name, 100.0 * (1.0 - Lost[c] / Sampled[c]));
		UE_LOG(LogHtsWorldGen, Log, TEXT("acceptance N40: baseline %s, coverage per class (share of the baseline within 24 m of the map): %s"), bOsm ? TEXT("OpenStreetMap extract") : TEXT("input network (thinned by the data step)"), *Cover);
		if (bOsm) Finish(Out, Q, TEXT("N40"), TEXT("network"), *FString::Printf(TEXT("no drivable OpenStreetMap way is missing from the result (every 6 m of every OSM way lies within 24 m of a road of the prepared network); coverage %s"), *Cover), H.Sum, 0, TEXT("m"), false, H, 3, TEXT("road_lost"));
		else Finish(Out, Q, TEXT("N40"), TEXT("network"), TEXT("no road of the data is missing from the result (every 6 m of every input road lies within 24 m of a road of the prepared network; baseline: the input network, not OpenStreetMap)"), H.Sum, 0, TEXT("m"), false, H, 3, TEXT("road_lost"));
	}
	if (In.Carve)
	{
		FHits Lake, River;
		for (const FHtsRoad& R : Net.Roads)
		{
			if (IsDeckRoad(R)) continue;
			double Acc = 0.0, Next = 0.0;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
				while (Next <= Acc + L && L > 1e-6)
				{
					const FVector3d P = A + (B - A) * ((Next - Acc) / L);
					for (const FHtsCarveLake& Lk : In.Carve->Lakes)
					{
						if (Lk.Pts.Num() < 3) continue;
						bool bIn = false;
						for (int32 a = 0, b = Lk.Pts.Num() - 1; a < Lk.Pts.Num(); b = a++) { if ((Lk.Pts[a].Y > P.Y) != (Lk.Pts[b].Y > P.Y) && P.X < (Lk.Pts[b].X - Lk.Pts[a].X) * (P.Y - Lk.Pts[a].Y) / (Lk.Pts[b].Y - Lk.Pts[a].Y) + Lk.Pts[a].X) bIn = !bIn; }
						if (bIn && P.Z < Lk.Z + 2.0) Lake.Hit(P, FString::Printf(TEXT("road %d runs through lake %s (road %.1f m, water %.1f m)"), R.Uid, *Lk.Name, P.Z, Lk.Z), R.Uid, 5.0);
					}
					Next += 5.0;
				}
				Acc += L;
			}
		}
		Finish(Out, Q, TEXT("N15"), TEXT("network"), TEXT("no road runs through a lake (metres of road at or below the water level)"), Lake.Sum, 0, TEXT("m"), false, Lake, 3, TEXT("in_lake"));
		if (In.Carve && In.Carve->Landmarks.Num() > 0)
		{
			// the terrace of a landmark (temple) is flattened by the carve from landmark_placements.json: it must not cover a road or come within 3 m of a road verge. The file is placed on the roads of a run
			// (-Task=BuildLandmarks) and goes stale when the roads change: 5 of its 15 temples lay on a road of the fin6 network before it was set again (register row I120)
			// (the discs of fuel_pads.json / infra_pads.json share the record but lie on or beside their road by design: left out)
			FHits Lm;
			TArray<FVector3d> Xyr;
			TArray<int32> Terraces;
			for (int32 Li = 0; Li < In.Carve->Landmarks.Num(); ++Li)
			{
				const FHtsCarveLandmark& L = In.Carve->Landmarks[Li];
				if (L.bRoadPad) continue;
				Xyr.Add(FVector3d(L.X, L.Y, L.R));
				Terraces.Add(Li);
			}
			const TArray<double> Gaps = FHtsEnvGen::LandmarkClearances(Net, Xyr);          // the road grid is built once for all of them
			for (int32 Ti = 0; Ti < Gaps.Num(); ++Ti)
			{
				const FHtsCarveLandmark& L = In.Carve->Landmarks[Terraces[Ti]];
				const double Gap = Gaps[Ti];
				if (Gap < 3.0) Lm.Hit(FVector3d(L.X, L.Y, L.Z), FString::Printf(TEXT("landmark %s: its terrace is %.1f m from the verge of the nearest road (rule: 3 m or more)"), *L.Name, Gap), -1, 1.0);
			}
			Finish(Out, Q, TEXT("N44"), TEXT("network"), TEXT("no landmark terrace covers a road or comes within 3 m of a road verge (landmark_placements.json set on the final roads: -Task=BuildLandmarks)"), Lm.Count, 0, TEXT("landmarks"), false, Lm, 3, TEXT("landmark_on_road"));
		}
		TMap<uint64, TArray<TPair<int32, int32>>> RGrid;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (IsDeckRoad(R)) continue;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / 32.0);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) RGrid.FindOrAdd(Key2(X, Y)).Add(TPair<int32, int32>(r, i));
			}
		}
		for (const FHtsCarveRiver& Rv : In.Carve->Rivers)
		{
			for (int32 s = 0; s + 1 < Rv.Pts.Num(); ++s)
			{
				const FVector3d &P0 = Rv.Pts[s], &P1 = Rv.Pts[s + 1];
				const int32 X0 = FMath::FloorToInt(FMath::Min(P0.X, P1.X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(P0.X, P1.X) / 32.0);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(P0.Y, P1.Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(P0.Y, P1.Y) / 32.0);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
				{
					const TArray<TPair<int32, int32>>* L = RGrid.Find(Key2(X, Y));
					if (!L) continue;
					for (const TPair<int32, int32>& Sg : *L)
					{
						const FHtsRoad& R = Net.Roads[Sg.Key];
						const FVector3d &Q0 = R.Pts[Sg.Value], &Q1 = R.Pts[Sg.Value + 1];
						const FVector2d D1 = HtsXy(P1) - HtsXy(P0), D2 = HtsXy(Q1) - HtsXy(Q0);
						const double Den = Cross(D1, D2);
						if (FMath::Abs(Den) < 1e-9) continue;
						const double Ta = Cross(HtsXy(Q0) - HtsXy(P0), D2) / Den, Tb = Cross(HtsXy(Q0) - HtsXy(P0), D1) / Den;
						if (Ta < -1e-9 || Ta >= 1.0 - 1e-9 || Tb < -1e-9 || Tb >= 1.0 - 1e-9) continue;          // half open: a crossing at a vertex of a road or of a river is found once, not never
						const double Zr = Q0.Z + (Q1.Z - Q0.Z) * Tb, Zw = P0.Z + (P1.Z - P0.Z) * Ta;
						if (Zr < Zw + HtsWaterWindowUpM && Zr > Zw - 8.0) River.Hit(FVector3d(P0.X + D1.X * Ta, P0.Y + D1.Y * Ta, Zr), FString::Printf(TEXT("road %d crosses river %s without a bridge (road %.1f m, water %.1f m)"), R.Uid, *Rv.Name, Zr, Zw), R.Uid);
					}
				}
			}
		}
		Finish(Out, Q, TEXT("N16"), TEXT("network"), TEXT("no road crosses a river without a bridge deck"), River.Count, 0, TEXT("crossings"), false, River, 2, TEXT("river_crossing"));
	}
	{
		FHits H;
		for (const FHtsRoad& R : Net.Roads) for (const FVector3d& P : R.Pts) { if (P.X < Lo || P.X > Hi || P.Y < Lo || P.Y > Hi) { H.Hit(P, FString::Printf(TEXT("road %d leaves the landscape"), R.Uid), R.Uid); break; } }
		Finish(Out, Q, TEXT("N17"), TEXT("network"), TEXT("every road lies inside the landscape"), H.Count, 0, TEXT("roads"), true, H, 3, TEXT("outside"));
	}
	// ======================================================================================= network: the bridges OpenStreetMap knows
	if (In.Carve && In.OsmBridges && In.OsmBridges->bEnabled && In.Carve->OsmBridges.Num() > 0)
	{
		// N20: an OSM bridge of MinRealM real metres or more that lies on a road of the game (its middle within 2 m of a ground road of its class group that goes the way it goes) is a deck: the road there must not be
		// an ordinary road (register row I54). And a deck made for an OSM bridge is at least as long as the minimum of its class (a real 20 m bridge is 1 m at 1:19), unless the road it lies on ends at both of its
		// ends in a junction, a dead end or another structure (a piece of road that is shorter than the minimum is as long as it can be).
		const FHtsOsmBridgeOptions& Ob = *In.OsmBridges;
		auto Group = [](int32 Cls) { return Cls <= 1 ? FMath::Max(Cls, 0) : (Cls <= 3 ? 2 : 3); };
		const double TightM = 2.0, CosTurn = FMath::Cos(FMath::DegreesToRadians(Ob.MaxTurnDeg));
		FHits H;
		TMap<uint64, TArray<TPair<int32, int32>>> Ground;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (IsDeckRoad(R) || R.bRoundabout || R.Pts.Num() < 2) continue;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / 32.0);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Ground.FindOrAdd(Key2(X, Y)).Add(TPair<int32, int32>(r, i));
			}
		}
		// the decks of the network (every structure): a bridge with a deck near its middle is a bridge with a deck. Near = as far as the stage looks for a deck that is there already, or half a minimum deck and
		// 2 m (a deck on the other side of the node the bridge lies at starts at the bridge, half of it is on either side of the snap point)
		TMap<uint64, TArray<TPair<int32, int32>>> DeckSegs;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (!IsDeckRoad(R)) continue;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const int32 X0 = FMath::FloorToInt(FMath::Min(R.Pts[i].X, R.Pts[i + 1].X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(R.Pts[i].X, R.Pts[i + 1].X) / 32.0);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(R.Pts[i].Y, R.Pts[i + 1].Y) / 32.0);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) DeckSegs.FindOrAdd(Key2(X, Y)).Add(TPair<int32, int32>(r, i));
			}
		}
		auto DeckWithin = [&](const FVector2d& P, double Reach)
		{
			const int32 X0 = FMath::FloorToInt((P.X - Reach) / 32.0), X1 = FMath::FloorToInt((P.X + Reach) / 32.0), Y0 = FMath::FloorToInt((P.Y - Reach) / 32.0), Y1 = FMath::FloorToInt((P.Y + Reach) / 32.0);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				const TArray<TPair<int32, int32>>* Lst = DeckSegs.Find(Key2(X, Y));
				if (!Lst) continue;
				for (const TPair<int32, int32>& Sg : *Lst)
				{
					const FHtsRoad& R = Net.Roads[Sg.Key];
					const FVector2d A(R.Pts[Sg.Value].X, R.Pts[Sg.Value].Y), E(R.Pts[Sg.Value + 1].X, R.Pts[Sg.Value + 1].Y), AE = E - A;
					const double L2 = AE.X * AE.X + AE.Y * AE.Y;
					const double Tt = L2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(P - A, AE) / L2, 0.0, 1.0) : 0.0;
					if (FVector2d::Distance(P, A + AE * Tt) <= Reach) return true;
				}
			}
			return false;
		};
		// the ends of roads that belong to a junction of two arms or more (the roads end at the edge of the junction surface, not at its centre: the arms of the records tell); the other ends are free
		TSet<int64> JoinedEnds;
		TMap<int64, int32> EndJunction;
		for (int32 j = 0; j < Net.Junctions.Num(); ++j)
		{
			const FHtsJunction& J = Net.Junctions[j];
			if (J.Arms.Num() < 2 || J.bDeadEnd) continue;
			for (const FHtsJunctionArm& A : J.Arms) { JoinedEnds.Add(static_cast<int64>(A.Uid) * 2 + (A.Side == 0 ? 0 : 1)); EndJunction.Add(static_cast<int64>(A.Uid) * 2 + (A.Side == 0 ? 0 : 1), j); }
		}
		auto FreeEnd = [&](const FHtsRoad& R, int32 Side) { return !JoinedEnds.Contains(static_cast<int64>(R.Uid) * 2 + Side); };
		auto PointAt = [](const TArray<FVector2d>& P, double S)
		{
			double Acc = 0.0;
			for (int32 i = 0; i + 1 < P.Num(); ++i)
			{
				const double L = FVector2d::Distance(P[i], P[i + 1]);
				if (Acc + L >= S) return L > 1e-9 ? P[i] + (P[i + 1] - P[i]) * ((S - Acc) / L) : P[i];
				Acc += L;
			}
			return P.Last();
		};
		for (const FHtsOsmBridge& B : In.Carve->OsmBridges)
		{
			bool bUsable = B.Pts.Num() >= 2 && B.Cls >= 0 && B.Cls <= 5 && FMath::IsFinite(B.RealM);          // the records the stage can use (HtsNetworkOps::MarkOsmBridges)
			for (const FVector2d& P : B.Pts) { if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || FMath::Abs(P.X) > 1.0e7 || FMath::Abs(P.Y) > 1.0e7) { bUsable = false; break; } }
			if (!bUsable || B.RealM < Ob.MinRealM) continue;
			double L = 0.0;
			for (int32 i = 0; i + 1 < B.Pts.Num(); ++i) L += FVector2d::Distance(B.Pts[i], B.Pts[i + 1]);
			const FVector2d M = PointAt(B.Pts, 0.5 * L);
			const double Dl = FMath::Min(0.5 * L, 2.0);
			const FVector2d Way = PointAt(B.Pts, 0.5 * L + Dl) - PointAt(B.Pts, 0.5 * L - Dl);
			const bool bHaveWay = Way.Size() >= 0.1;
			const FVector2d T = bHaveWay ? Way / Way.Size() : FVector2d(1.0, 0.0);
			const int32 G0 = FMath::FloorToInt((M.X - TightM) / 32.0), G1 = FMath::FloorToInt((M.X + TightM) / 32.0), H0 = FMath::FloorToInt((M.Y - TightM) / 32.0), H1 = FMath::FloorToInt((M.Y + TightM) / 32.0);
			const FHtsRoad* On = nullptr;
			for (int32 X = G0; X <= G1 && !On; ++X) for (int32 Y = H0; Y <= H1 && !On; ++Y)
			{
				const TArray<TPair<int32, int32>>* Lst = Ground.Find(Key2(X, Y));
				if (!Lst) continue;
				for (const TPair<int32, int32>& Sg : *Lst)
				{
					const FHtsRoad& R = Net.Roads[Sg.Key];
					if (Group(R.Cls) != Group(B.Cls)) continue;
					const FVector2d A(R.Pts[Sg.Value].X, R.Pts[Sg.Value].Y), E(R.Pts[Sg.Value + 1].X, R.Pts[Sg.Value + 1].Y), AE = E - A;
					const double L2 = AE.X * AE.X + AE.Y * AE.Y;
					const double Tt = L2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(M - A, AE) / L2, 0.0, 1.0) : 0.0;
					if (FVector2d::Distance(M, A + AE * Tt) > TightM) continue;
					if (bHaveWay && L2 > 1e-12 && FMath::Abs(FVector2d::DotProduct(AE / FMath::Sqrt(L2), T)) < CosTurn) continue;
					double RoadLen = 0.0;
					for (int32 i = 0; i + 1 < R.Pts.Num(); ++i) RoadLen += FVector2d::Distance(FVector2d(R.Pts[i].X, R.Pts[i].Y), FVector2d(R.Pts[i + 1].X, R.Pts[i + 1].Y));
					if (RoadLen < Ob.MinPieceM) continue;                                      // a piece of road too short for a deck
					On = &R;
					break;
				}
			}
			if (On && DeckWithin(M, FMath::Max(Ob.KnownDeckM, 0.5 * Ob.MinDeckM[Group(B.Cls)] + 2.0))) On = nullptr;
			if (On)
			{
				// a bridge near the free end of its road: the deck would lead nowhere (the stage leaves it out)
				const double NearM = 0.5 * Ob.MinDeckM[Group(B.Cls)] + 2.0;
				if ((FVector2d::Distance(M, FVector2d(On->Pts[0].X, On->Pts[0].Y)) <= NearM && FreeEnd(*On, 0)) || (FVector2d::Distance(M, FVector2d(On->Pts.Last().X, On->Pts.Last().Y)) <= NearM && FreeEnd(*On, 1))) On = nullptr;
			}
			if (On) H.Hit(FVector3d(M.X, M.Y, 0.0), FString::Printf(TEXT("OSM bridge way %lld (%s, %.0f real m) lies on %s road %d and no deck is near it"), B.Id, *B.Name, B.RealM, *FHtsRoadClasses::Get(On->Cls).Name, On->Uid), On->Uid);
		}
		// is the road still going on beyond this end of a deck? (the end belongs to a junction of two arms where the other arm is a ground road; no junction: the end is free, the road does not go on)
		auto GoesOn = [&](const FHtsRoad& R, int32 Side)
		{
			const int32* Jp = EndJunction.Find(static_cast<int64>(R.Uid) * 2 + Side);
			if (!Jp) return false;
			const FHtsJunction& J = Net.Junctions[*Jp];
			if (J.Arms.Num() != 2) return false;
			for (const FHtsJunctionArm& A : J.Arms)
			{
				if (A.Uid == R.Uid) continue;
				const int32 Oi = Net.FindRoad(A.Uid);
				if (Oi != INDEX_NONE && !IsDeckRoad(Net.Roads[Oi]) && Group(Net.Roads[Oi].Cls) == Group(R.Cls)) return true;
			}
			return false;
		};
		for (const FHtsRoad& R : Net.Roads)
		{
			if (!R.bBridge || R.bTunnel || R.Structure != TEXT("osm") || R.Pts.Num() < 2) continue;
			double Len = 0.0;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i) Len += FVector2d::Distance(FVector2d(R.Pts[i].X, R.Pts[i].Y), FVector2d(R.Pts[i + 1].X, R.Pts[i + 1].Y));
			const double Want = Ob.MinDeckM[Group(R.Cls)];
			if (Len >= Want - 0.5) continue;
			if (!GoesOn(R, 0) && !GoesOn(R, 1)) continue;
			H.Hit(R.Pts[R.Pts.Num() / 2], FString::Printf(TEXT("%s road %d: the deck made for an OSM bridge is %.1f m long, the minimum of its class is %.0f m, and the road goes on at one end"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, Len, Want), R.Uid);
		}
		Finish(Out, Q, TEXT("N20"), TEXT("network"), TEXT("every OSM bridge of 20 real metres or more that lies on a road is a deck, at least as long as its class minimum"), H.Count, 0, TEXT("bridges"), false, H, 2, TEXT("osm_bridge"));
	}

	// ======================================================================================= ground: the road against the carved terrain
	if (In.Mesh)
	{
		const FHtsMesherStats& M = *In.Mesh;
		FHits H;
		Finish(Out, Q, TEXT("G01"), TEXT("ground"), TEXT("road edge buried under the ground (share of the measured edge)"), 100.0 * M.BuriedEdgeM / FMath::Max(M.EdgeM, 1.0), 0.10, TEXT("%"), false, H, 2, TEXT("buried"));
		Finish(Out, Q, TEXT("G02"), TEXT("ground"), TEXT("road edge floating over 3 m (share of the measured edge)"), 100.0 * M.FloatingEdgeM / FMath::Max(M.EdgeM, 1.0), 0.02, TEXT("%"), false, H, 2, TEXT("floating"));
		FHits Deep;
		for (const FHtsGroundCheck::FSpot& S : M.GroundSpots) { if (FMath::Abs(S.Depth) > 3.0) Deep.Hit(S.P, FString::Printf(TEXT("%s by %.1f m"), S.bBuried ? TEXT("buried") : TEXT("floating"), FMath::Abs(S.Depth)), Net.Roads.IsValidIndex(S.Road) ? Net.Roads[S.Road].Uid : -1); }
		Finish(Out, Q, TEXT("G03"), TEXT("ground"), TEXT("no spot where the road is buried or floating by more than 3 m"), Deep.Count, 0, TEXT("spots"), false, Deep, 3, TEXT("ground3m"));
		// the junction surface against the carved ground: terrain that pokes through a pad shows as jagged green holes in the road
		if (In.Cells && In.Ground && In.Ground->IsValid())
		{
			FHits Pb;
			double Area = 0.0, Buried = 0.0;
			for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : In.Cells->All())
			{
				const FHtsMeshCells::FCell& Cl = CP.Value;
				for (const TPair<int32, TArray<int32>>& SP : Cl.TrisBySlot)
				{
					if (!(SP.Key == HtsSlots::Junction || (SP.Key >= HtsSlots::JunctionNH && SP.Key <= HtsSlots::JunctionTRK))) continue;
					for (int32 k = 0; k + 2 < SP.Value.Num(); k += 3)
					{
						const FVector3d &A = Cl.P[SP.Value[k]], &B = Cl.P[SP.Value[k + 1]], &C = Cl.P[SP.Value[k + 2]];
						const double Ar = 0.5 * FMath::Abs((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
						const FVector3d Ce = (A + B + C) / 3.0;
						const double Gap = In.Ground->At(Ce.X, Ce.Y) - Ce.Z;
						Area += Ar;
						if (Gap > 0.15) { Buried += Ar; if (Gap > 1.0 && Ar > 0.3) Pb.Hit(Ce, FString::Printf(TEXT("junction surface %.1f m under the ground (%.1f m2 of it here)"), Gap, Ar), -1, Ar * Gap); }
					}
				}
			}
			Finish(Out, Q, TEXT("G06"), TEXT("ground"), TEXT("junction surface under the ground by more than 15 cm (share of all junction surface)"), 100.0 * Buried / FMath::Max(Area, 1.0), 0.05, TEXT("%"), false, Pb, 2, TEXT("pad_buried"));
		}
	}
	if (In.CarveStats)
	{
		FHits H;
		Finish(Out, Q, TEXT("G04"), TEXT("ground"), TEXT("the carve moves no ground vertex by more than 60 m"), In.CarveStats->MaxMovedM, 60.0, TEXT("m"), false, H, 2, TEXT("carve"));
	}
	if (In.Ground && In.Natural && In.Ground->IsValid() && In.Natural->IsValid())
	{
		FHits H;
		double MinN = 1e30, MaxN = -1e30;
		for (float Z : In.Natural->Raw()) { MinN = FMath::Min<double>(MinN, Z); MaxN = FMath::Max<double>(MaxN, Z); }
		int64 Bad = 0;
		for (float Z : In.Ground->Raw()) { if (!FMath::IsFinite(Z) || Z < MinN - 100.0 || Z > MaxN + 100.0) ++Bad; }
		H.Count = static_cast<int32>(Bad);
		Finish(Out, Q, TEXT("G05"), TEXT("ground"), TEXT("every carved height is a number inside the natural range +- 100 m"), static_cast<double>(Bad), 0, TEXT("vertices"), true, H, 3, TEXT("heights"));
	}

	// ======================================================================================= ground: the span under a bridge deck
	if (In.Ground && In.Ground->IsValid() && In.CarveOptions && In.CarveOptions->OpeningClearM > 0.0)
	{
		// G07: the span of a bridge is open (register rows I46 and I55). A deck that stands on the ground reads as a road with two walls and dams the river: under the middle of every deck the carved ground lies
		// as far under the deck surface as the carve was asked to leave it (less 1.0 m for the filter of the anti-aliased carve), and where a river crosses the deck the ground is at the river bed (0.4 m of play).
		// Left out: a spot that another road or a junction surface holds (the carve leaves the ground under what other roads stand on; the carve reports the decks where that is at the middle, and a road within
		// 4.5 m of the spot plus its own half width counts as holding it): a road beside a bridge, the road that joins it at an acute angle, the junction surface at its end.
		const FHtsCarveOptions& CO = *In.CarveOptions;
		const double BedDepthM = 1.2;                                    // FHtsCarver: RiverDepthM, the flat bed under the water surface of a river spline
		FHits Closed;
		TArray<double> DeckLen;
		DeckLen.Init(0.0, Net.Roads.Num());
		TMap<uint64, TArray<TPair<int32, int32>>> DGrid;
		int32 NChecked = 0;
		// another road under the middle of the deck (a village road in the gully under a highway bridge, an underpass): the opening does not cut under it, the deck stands as high over it as the roads are apart. The grid of
		// all the road segments is made when the first deck fails the plain test.
		TMap<uint64, TArray<TPair<int32, int32>>> AllGrid;
		bool bAllGrid = false;
		auto OtherRoadUnder = [&](int32 DeckIdx, const FVector3d& P, double Within)
		{
			if (!bAllGrid)
			{
				bAllGrid = true;
				for (int32 q = 0; q < Net.Roads.Num(); ++q)
				{
					const FHtsRoad& Rq = Net.Roads[q];
					for (int32 i = 0; i + 1 < Rq.Pts.Num(); ++i)
					{
						const int32 X0 = FMath::FloorToInt(FMath::Min(Rq.Pts[i].X, Rq.Pts[i + 1].X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(Rq.Pts[i].X, Rq.Pts[i + 1].X) / 32.0);
						const int32 Y0 = FMath::FloorToInt(FMath::Min(Rq.Pts[i].Y, Rq.Pts[i + 1].Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(Rq.Pts[i].Y, Rq.Pts[i + 1].Y) / 32.0);
						for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) AllGrid.FindOrAdd(Key2(X, Y)).Add(TPair<int32, int32>(q, i));
					}
				}
			}
			const int32 Cx = FMath::FloorToInt(P.X / 32.0), Cy = FMath::FloorToInt(P.Y / 32.0);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<TPair<int32, int32>>* Lst = AllGrid.Find(Key2(Cx + dx, Cy + dy));
				if (!Lst) continue;
				for (const TPair<int32, int32>& Sg : *Lst)
				{
					if (Sg.Key == DeckIdx) continue;
					const FHtsRoad& Ro = Net.Roads[Sg.Key];
					const FVector2d A(Ro.Pts[Sg.Value].X, Ro.Pts[Sg.Value].Y), E(Ro.Pts[Sg.Value + 1].X, Ro.Pts[Sg.Value + 1].Y), AE = E - A;
					const double L2 = AE.X * AE.X + AE.Y * AE.Y;
					const double Tt = L2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(FVector2d(P.X, P.Y) - A, AE) / L2, 0.0, 1.0) : 0.0;
					if (FVector2d::Distance(FVector2d(P.X, P.Y), A + AE * Tt) <= Within + HalfOfRoad(Ro)) return true;
				}
			}
			return false;
		};
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (!R.bBridge || R.bTunnel || R.Pts.Num() < 2) continue;
			double Len = 0.0;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i) Len += FVector2d::Distance(FVector2d(R.Pts[i].X, R.Pts[i].Y), FVector2d(R.Pts[i + 1].X, R.Pts[i + 1].Y));
			DeckLen[r] = Len;
			if (Len < 2.0 * CO.OpeningInsetM + 2.0) continue;
			// the middle of the deck
			double Acc = 0.0;
			FVector3d Mid = R.Pts.Last();
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const double L = FVector2d::Distance(FVector2d(R.Pts[i].X, R.Pts[i].Y), FVector2d(R.Pts[i + 1].X, R.Pts[i + 1].Y));
				if (Acc + L >= 0.5 * Len) { Mid = R.Pts[i] + (R.Pts[i + 1] - R.Pts[i]) * ((0.5 * Len - Acc) / FMath::Max(L, 1e-9)); break; }
				Acc += L;
			}
			const double U = FMath::Clamp((0.5 * Len - CO.OpeningInsetM) / FMath::Max(CO.OpeningTaperM, 0.5), 0.0, 1.0);
			const double Want = 0.45 + (CO.OpeningClearM - 0.45) * (U * U * (3.0 - 2.0 * U));
			if (Want >= 1.0)
			{
				++NChecked;
				const double Gap = Mid.Z - In.Ground->At(Mid.X, Mid.Y);
				if (Gap < Want - 1.0 && !OtherRoadUnder(r, Mid, 4.5) && !(In.CarveStats && In.CarveStats->ShieldedMiddleUids.Contains(R.Uid))) Closed.Hit(Mid, FString::Printf(TEXT("%s road %d (%s): the ground under the middle of the %.0f m deck is only %.1f m under the deck surface (wanted %.1f m)"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, *R.Structure, Len, Gap, Want), R.Uid);
			}
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const int32 X0 = FMath::FloorToInt(FMath::Min(A.X, B.X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(A.X, B.X) / 32.0);
				const int32 Y0 = FMath::FloorToInt(FMath::Min(A.Y, B.Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(A.Y, B.Y) / 32.0);
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) DGrid.FindOrAdd(Key2(X, Y)).Add(TPair<int32, int32>(r, i));
			}
		}
		if (In.Carve)
		{
			for (const FHtsCarveRiver& Rv : In.Carve->Rivers)
			{
				for (int32 s = 0; s + 1 < Rv.Pts.Num(); ++s)
				{
					const FVector3d &P0 = Rv.Pts[s], &P1 = Rv.Pts[s + 1];
					const int32 X0 = FMath::FloorToInt(FMath::Min(P0.X, P1.X) / 32.0), X1 = FMath::FloorToInt(FMath::Max(P0.X, P1.X) / 32.0);
					const int32 Y0 = FMath::FloorToInt(FMath::Min(P0.Y, P1.Y) / 32.0), Y1 = FMath::FloorToInt(FMath::Max(P0.Y, P1.Y) / 32.0);
					for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
					{
						const TArray<TPair<int32, int32>>* L = DGrid.Find(Key2(X, Y));
						if (!L) continue;
						for (const TPair<int32, int32>& Sg : *L)
						{
							const FHtsRoad& R = Net.Roads[Sg.Key];
							const FVector3d &Q0 = R.Pts[Sg.Value], &Q1 = R.Pts[Sg.Value + 1];
							const FVector2d D1(P1.X - P0.X, P1.Y - P0.Y), D2(Q1.X - Q0.X, Q1.Y - Q0.Y);
							const double Den = D1.X * D2.Y - D1.Y * D2.X;
							if (FMath::Abs(Den) < 1e-9) continue;
							const FVector2d W(Q0.X - P0.X, Q0.Y - P0.Y);
							const double Ta = (W.X * D2.Y - W.Y * D2.X) / Den, Tb = (W.X * D1.Y - W.Y * D1.X) / Den;
							if (Ta < -1e-9 || Ta >= 1.0 - 1e-9 || Tb < -1e-9 || Tb >= 1.0 - 1e-9) continue;
							double Along = 0.0;                                                            // plan distance of the crossing from the start of the deck
							for (int32 i = 0; i < Sg.Value; ++i) Along += FVector2d::Distance(FVector2d(R.Pts[i].X, R.Pts[i].Y), FVector2d(R.Pts[i + 1].X, R.Pts[i + 1].Y));
							Along += Tb * FVector2d::Distance(FVector2d(Q0.X, Q0.Y), FVector2d(Q1.X, Q1.Y));
							const double Len = DeckLen[Sg.Key];
							if (Len < 2.0 * CO.OpeningInsetM + 2.0 || FMath::Min(Along, Len - Along) < CO.OpeningInsetM + 1.5) continue;       // the ends of a deck are carved like a road
							const double Zw = P0.Z + (P1.Z - P0.Z) * Ta;
							const FVector3d At(P0.X + D1.X * Ta, P0.Y + D1.Y * Ta, Zw);
							const double G = In.Ground->At(At.X, At.Y);
							if (G > Zw - BedDepthM + 0.4 && !OtherRoadUnder(Sg.Key, At, 4.5)) Closed.Hit(At, FString::Printf(TEXT("%s road %d (%s): the river %s crosses under the deck but the ground there is %.1f m over its bed"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, *R.Structure, *Rv.Name, G - (Zw - BedDepthM)), R.Uid);
						}
					}
				}
			}
		}
		Finish(Out, Q, TEXT("G07"), TEXT("ground"), TEXT("the span under a bridge deck is open (clearance under the middle, the river bed where a river crosses)"), Closed.Count, 0, TEXT("spans"), false, Closed, 2, TEXT("span_closed"));
	}

	// ======================================================================================= mesh
	if (In.Audit)
	{
		auto Count = [&](const TCHAR* Kind, double MinMeasure, bool bByWidth) { FHits H; for (const FHtsAuditIssue& I : In.Audit->Issues) { if (I.Kind != Kind) continue; const double Mv = bByWidth ? I.Width : I.Length; if (Mv >= MinMeasure) H.Hit(I.At, FString::Printf(TEXT("%s %s (%.2f)"), Kind, *I.Detail, Mv), -1, I.Length); } return H; };
		{ FHits H = Count(TEXT("crack"), 0.0, false); Finish(Out, Q, TEXT("M01"), TEXT("mesh"), TEXT("hairline cracks between surfaces"), H.Count, 300, TEXT("findings"), false, H, 1, TEXT("crack")); }
		{ FHits H = Count(TEXT("gap"), 0.5, true); Finish(Out, Q, TEXT("M02"), TEXT("mesh"), TEXT("gaps of 0.5 m or more between pieces that should meet"), H.Count, 0, TEXT("findings"), false, H, 2, TEXT("gap")); }
		{ FHits H = Count(TEXT("lip"), 0.12, true); Finish(Out, Q, TEXT("M03"), TEXT("mesh"), TEXT("height steps of 12 cm or more at a seam"), H.Count, 0, TEXT("findings"), false, H, 2, TEXT("lip")); }
		{ FHits H = Count(TEXT("overlap"), 4.0, false); Finish(Out, Q, TEXT("M04"), TEXT("mesh"), TEXT("ground covered twice over 4 m2 or more (z-fighting)"), H.Count, 0, TEXT("findings"), false, H, 2, TEXT("overlap")); }
		{
			// a bare area enclosed by road surface is an island between roads (diverging roads that join again, a roundabout, a median) when it is wide; only a thin one is a slit in the surface
			FHits H;
			for (const FHtsAuditIssue& I : In.Audit->Issues) { if (I.Kind == TEXT("pocket") && I.Length >= 1.0 && I.Width < 3.0) H.Hit(I.At, FString::Printf(TEXT("bare slit of %.1f m2, %.1f m wide, enclosed by road surface"), I.Length, I.Width), -1, I.Length); }
			Finish(Out, Q, TEXT("M05"), TEXT("mesh"), TEXT("bare slits (under 3 m wide) of 1 m2 or more enclosed by road surface (wider enclosed ground is an island between roads)"), H.Count, 0, TEXT("findings"), false, H, 2, TEXT("pocket"));
		}
		{ FHits H = Count(TEXT("flip"), 0.0, false); Finish(Out, Q, TEXT("M06"), TEXT("mesh"), TEXT("triangles turned upside down (a folded strip)"), H.Count, 0, TEXT("findings"), false, H, 3, TEXT("flip")); }
		{ FHits H = Count(TEXT("nonmanifold"), 0.0, false); Finish(Out, Q, TEXT("M07"), TEXT("mesh"), TEXT("edges shared by three triangles or more"), H.Count, 0, TEXT("findings"), false, H, 3, TEXT("nonmanifold")); }
		{
			FHits H;
			double SteepM2 = 0.0;
			for (const FHtsAuditIssue& I : In.Audit->Issues) { if (I.Kind != TEXT("steep") || I.Width < 50.0) continue; SteepM2 += I.Length; if (I.Length >= 2.0) H.Hit(I.At, FString::Printf(TEXT("%.1f m2 of road surface steeper than %.0f degrees"), I.Length, I.Width), -1, I.Length); }
			Finish(Out, Q, TEXT("M08"), TEXT("mesh"), TEXT("road surface steeper than 50 degrees (share of the whole road surface)"), 100.0 * SteepM2 / FMath::Max(In.Audit->AreaM2, 1.0), 0.02, TEXT("%"), false, H, 2, TEXT("steep"));
		}
	}
	if (In.Cells)
	{
		FHits Nan, Heavy;
		int64 Total = 0; int32 MaxCell = 0;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : In.Cells->All())
		{
			int32 N = 0;
			for (const TPair<int32, TArray<int32>>& S : CP.Value.TrisBySlot) N += S.Value.Num() / 3;
			Total += N; MaxCell = FMath::Max(MaxCell, N);
			for (const FVector3d& P : CP.Value.P) { if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z)) { Nan.Hit(FVector3d(In.Cells->GetGeo().LandscapeCornerM() + CP.Key.X * FHtsMeshCells::CellM, In.Cells->GetGeo().LandscapeCornerM() + CP.Key.Y * FHtsMeshCells::CellM, 0.0), FString::Printf(TEXT("cell %d_%d has a vertex that is not a number"), CP.Key.X, CP.Key.Y)); break; } }
			if (N > 1500000) Heavy.Hit(FVector3d(In.Cells->GetGeo().LandscapeCornerM() + CP.Key.X * FHtsMeshCells::CellM, In.Cells->GetGeo().LandscapeCornerM() + CP.Key.Y * FHtsMeshCells::CellM, 0.0), FString::Printf(TEXT("cell %d_%d has %d triangles"), CP.Key.X, CP.Key.Y, N));
		}
		Finish(Out, Q, TEXT("M09"), TEXT("mesh"), TEXT("every vertex of every cell is a finite number"), Nan.Count, 0, TEXT("cells"), true, Nan, 3, TEXT("nan"));
		FHits Budget;
		Finish(Out, Q, TEXT("M10"), TEXT("mesh"), TEXT("triangles in the busiest cell"), MaxCell, 1500000, TEXT("triangles"), false, Heavy, 2, TEXT("budget"));
		// the budget grows with the road: 4 million and 18,000 triangles per km (Kumaon, 610 km: 15 million; the Uttarakhand map, 1,600 km: 33 million)
		Finish(Out, Q, TEXT("M11"), TEXT("mesh"), TEXT("triangles of all cells (millions, budget 4 + 0.018 per km of road)"), Total / 1.0e6, 4.0 + 0.018 * Net.TotalKm(), TEXT("million"), false, Budget, 1, TEXT("budget"));
	}

	// ======================================================================================= structures
	if (In.Cells)
	{
		// M12: the wing walls of the tunnel portals never stand in a road (the centre line of every road with its carriageway and shoulder)
		if (In.Mesh && In.Mesh->Tunnel.WingLines.Num() > 0)
		{
			struct FBox { double X0, Y0, X1, Y1, Half; };
			TArray<FBox> Boxes;
			Boxes.SetNum(Net.Roads.Num());
			for (int32 Ri = 0; Ri < Net.Roads.Num(); ++Ri)
			{
				const FHtsRoad& R = Net.Roads[Ri];
				FBox& B = Boxes[Ri];
				B.Half = HalfOfRoad(R) + 0.2;
				B.X0 = B.Y0 = 1e18; B.X1 = B.Y1 = -1e18;
				for (const FVector3d& Q3 : R.Pts) { B.X0 = FMath::Min(B.X0, Q3.X); B.Y0 = FMath::Min(B.Y0, Q3.Y); B.X1 = FMath::Max(B.X1, Q3.X); B.Y1 = FMath::Max(B.Y1, Q3.Y); }
				B.X0 -= B.Half; B.Y0 -= B.Half; B.X1 += B.Half; B.Y1 += B.Half;
			}
			FHits H;
			for (const TArray<FVector3d>& Line : In.Mesh->Tunnel.WingLines)
			{
				for (const FVector3d& P : Line)
				{
					bool bIn = false;
					for (int32 Ri = 0; Ri < Net.Roads.Num() && !bIn; ++Ri)
					{
						const FBox& B = Boxes[Ri];
						if (P.X < B.X0 || P.X > B.X1 || P.Y < B.Y0 || P.Y > B.Y1) continue;
						const TArray<FVector3d>& Pts = Net.Roads[Ri].Pts;
						for (int32 k = 0; k + 1 < Pts.Num(); ++k)
						{
							const double Dx = Pts[k + 1].X - Pts[k].X, Dy = Pts[k + 1].Y - Pts[k].Y;
							const double L2 = Dx * Dx + Dy * Dy;
							const double T = L2 > 1e-12 ? FMath::Clamp(((P.X - Pts[k].X) * Dx + (P.Y - Pts[k].Y) * Dy) / L2, 0.0, 1.0) : 0.0;
							if (FMath::Sqrt(FMath::Square(Pts[k].X + Dx * T - P.X) + FMath::Square(Pts[k].Y + Dy * T - P.Y)) < B.Half) { bIn = true; break; }
						}
					}
					if (bIn) { H.Hit(P, TEXT("a wing wall of a tunnel portal stands in a road"), -1); break; }
				}
			}
			Finish(Out, Q, TEXT("M12"), TEXT("mesh"), TEXT("wing walls of tunnel portals keep out of every road"), H.Count, 0, TEXT("wing walls"), false, H, 3, TEXT("wing_in_road"));
		}
		// M13: the normals of bridges and tunnels agree with their winding: a triangle whose normal looks the other way is lit from the wrong side (black)
		{
			FHits H;
			int64 NStruct = 0;
			for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : In.Cells->All())
			{
				const TArray<int32>* Tr = CP.Value.TrisBySlot.Find(HtsSlots::Struct);
				if (!Tr || CP.Value.N.Num() != CP.Value.P.Num()) continue;
				NStruct += Tr->Num() / 3;
				for (int32 k = 0; k + 2 < Tr->Num(); k += 3)
				{
					const int32 A = (*Tr)[k], B = (*Tr)[k + 1], C = (*Tr)[k + 2];
					const FVector3d Ng = FVector3d::CrossProduct(CP.Value.P[B] - CP.Value.P[A], CP.Value.P[C] - CP.Value.P[A]);
					const FVector3f Nv3 = CP.Value.N[A] + CP.Value.N[B] + CP.Value.N[C];
					if (Ng.SizeSquared() > 1e-10 && FVector3d(Nv3.X, Nv3.Y, Nv3.Z).Dot(Ng) < 0.0) H.Hit(CP.Value.P[A], TEXT("a bridge or tunnel triangle whose normal looks away from its face"));
				}
			}
			// before the fix 70 % of the structure triangles had a normal against their winding; a few sliver triangles at the tube ends (0.03 %) are folded and cannot agree with anything
			Finish(Out, Q, TEXT("M13"), TEXT("mesh"), TEXT("normals of bridges and tunnels agree with their faces (share of structure triangles lit from the wrong side)"), 100.0 * H.Count / FMath::Max<int64>(NStruct, 1), 0.1, TEXT("%"), false, H, 2, TEXT("normal_flip"));
		}
	}

	// ======================================================================================= structures: the hill over the tunnels
	if (In.Natural && In.Natural->IsValid())
	{
		// S01: the hill stays over every tunnel: past the 10 m of each portal the natural ground lies at least the height of the tube over the road (clear height 5.2 m plus the lining).
		// A tube that pokes out of the slope is a tunnel in the open: the stretch is no tunnel, or the road has to be lower there.
		FHits H;
		constexpr double RoofM = 6.2;
		for (const FHtsRoad& R : Net.Roads)
		{
			if (!R.bTunnel || R.Pts.Num() < 2) continue;
			double Len = 0.0;
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i) Len += FVector2d::Distance(HtsXy(R.Pts[i]), HtsXy(R.Pts[i + 1]));
			double Acc = 0.0, Next = 10.0, Open = 0.0, Worst = 1e30;
			FVector3d WorstAt = R.Pts[0];
			for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
			{
				const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
				const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
				while (Next <= Acc + L && Next <= Len - 10.0 && L > 1e-6)
				{
					const FVector3d P = A + (B - A) * ((Next - Acc) / L);
					const double Cover = In.Natural->At(P.X, P.Y) - P.Z;
					if (Cover < RoofM) { Open += 4.0; if (Cover < Worst) { Worst = Cover; WorstAt = P; } }
					Next += 4.0;
				}
				Acc += L;
			}
			if (Open >= 8.0) H.Hit(WorstAt, FString::Printf(TEXT("tunnel road %d: the tube is in the open over %.0f m (the hill is only %.1f m over the road at the worst spot, the tube needs %.1f m)"), R.Uid, Open, Worst, RoofM), R.Uid, Open);
		}
		Finish(Out, Q, TEXT("S01"), TEXT("structure"), TEXT("the hill stays over every tunnel (no tube pokes out of the slope)"), H.Count, 0, TEXT("tunnels"), false, H, 3, TEXT("tunnel_open"));
	}

	// ======================================================================================= pads
	if (In.Mesh)
	{
		FHits Failed, Repaired;
		for (const FHtsPadNote& P : In.Mesh->PadNotes) { if (P.Why >= 3 && P.Why != 8 && P.Why != 9) Failed.Hit(FVector3d(P.At.X, P.At.Y, 0.0), FString::Printf(TEXT("no junction surface at this %d-arm junction: code %d"), P.Arms, P.Why)); }
		Finish(Out, Q, TEXT("P01"), TEXT("pad"), TEXT("no junction surface failed to build (union, close, triangulation)"), Failed.Count, 0, TEXT("pads"), true, Failed, 3, TEXT("pad_failed"));
		FHits NoPad;
		for (const FHtsPadNote& P : In.Mesh->PadNotes) { if (P.Why == 1 && P.bDeadEnd) NoPad.Hit(FVector3d(P.At.X, P.At.Y, 0.0), TEXT("a dead end without a turning area")); }
		Finish(Out, Q, TEXT("P02"), TEXT("pad"), TEXT("every dead end has its turning area"), NoPad.Count, 0, TEXT("ends"), false, NoPad, 2, TEXT("no_turnaround"));
		FHits Mode;
		Mode.Count = In.Mesh->PadsRetried + In.Mesh->PadsEarClipped;
		Finish(Out, Q, TEXT("P03"), TEXT("pad"), TEXT("junction outlines that needed a fallback to be triangulated"), Mode.Count, 0, TEXT("pads"), false, Mode, 2, TEXT("pad_fallback"));
	}
	if (In.Cells)
	{
		// two junctions closer than their pads are wide (the gap stage leaves them for its width limit): both pads paved the same ground, one a little higher, and its edge stood up as a slab where the
		// truck stuck and traffic sank in (known issue A5, Haldwani 1163 / 4284). Up to 3 m apart in height: higher than that one surface is a deck over the other (N28 checks the room under it)
		FHits Over;
		AccPadOverPad(*In.Cells, 3.0, 1.0, Over);
		Finish(Out, Q, TEXT("P04"), TEXT("pad"), TEXT("no junction surface lies over another one (spots of 1 m2 or more where two pads cover the same ground up to 3 m apart in height)"), Over.Count, 0, TEXT("spots"), false, Over, 2, TEXT("pad_over_pad"));
	}

	// ======================================================================================= road graph (stage N14): T01-T17
	if (In.Graph) HtsRoadGraphAudit::Run(In, Out, Q);
}
