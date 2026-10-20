#include "HtsAcceptance.h"

#include "HtsGeoRef.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"

namespace
{
	int32 GMaxExamples = 25;

	uint64 Key2(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); }

	double Cross(const FVector2d& A, const FVector2d& B) { return A.X * B.Y - A.Y * B.X; }

	bool IsDeckRoad(const FHtsRoad& R) { return R.bBridge || R.bTunnel || !R.Structure.IsEmpty(); }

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
				if (IsDeckRoad(R)) Deck.Hit(P, FString::Printf(TEXT("%s road %d: a bridge or tunnel ends in the open"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid), R.Uid);
				else if (R.Cls <= 2) Main.Hit(P, FString::Printf(TEXT("%s road %d ends in the open (a main road should lead somewhere)"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid), R.Uid);
			}
		}
		Finish(Out, Q, TEXT("N06"), TEXT("network"), TEXT("no main road (class 0-2) ends in the open"), Main.Count, 0, TEXT("ends"), false, Main, 2, TEXT("free_end"));
		Finish(Out, Q, TEXT("N07"), TEXT("network"), TEXT("no bridge or tunnel ends in the open"), Deck.Count, 0, TEXT("ends"), false, Deck, 3, TEXT("deck_end"));
	}
	if (In.Mesh)
	{
		FHits H;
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
						if (Zr < Zw + 3.0 && Zr > Zw - 8.0) River.Hit(FVector3d(P0.X + D1.X * Ta, P0.Y + D1.Y * Ta, Zr), FString::Printf(TEXT("road %d crosses river %s without a bridge (road %.1f m, water %.1f m)"), R.Uid, *Rv.Name, Zr, Zw), R.Uid);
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

	// ======================================================================================= pads
	if (In.Mesh)
	{
		FHits Failed, Repaired;
		for (const FHtsPadNote& P : In.Mesh->PadNotes) { if (P.Why >= 3 && P.Why != 8) Failed.Hit(FVector3d(P.At.X, P.At.Y, 0.0), FString::Printf(TEXT("no junction surface at this %d-arm junction: code %d"), P.Arms, P.Why)); }
		Finish(Out, Q, TEXT("P01"), TEXT("pad"), TEXT("no junction surface failed to build (union, close, triangulation)"), Failed.Count, 0, TEXT("pads"), true, Failed, 3, TEXT("pad_failed"));
		FHits NoPad;
		for (const FHtsPadNote& P : In.Mesh->PadNotes) { if (P.Why == 1 && P.bDeadEnd) NoPad.Hit(FVector3d(P.At.X, P.At.Y, 0.0), TEXT("a dead end without a turning area")); }
		Finish(Out, Q, TEXT("P02"), TEXT("pad"), TEXT("every dead end has its turning area"), NoPad.Count, 0, TEXT("ends"), false, NoPad, 2, TEXT("no_turnaround"));
		FHits Mode;
		Mode.Count = In.Mesh->PadsRetried + In.Mesh->PadsEarClipped;
		Finish(Out, Q, TEXT("P03"), TEXT("pad"), TEXT("junction outlines that needed a fallback to be triangulated"), Mode.Count, 0, TEXT("pads"), false, Mode, 2, TEXT("pad_fallback"));
	}
}
