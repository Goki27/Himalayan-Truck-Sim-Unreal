#include "HtsSelfTest.h"
#include "HtsSwitchbacks.h"

/**
 * Switchbacks for highways too short for their drop (A4 of the known-issues scan, producer 2026-10-28, 10.webp: SH 10 above Haldwani drops 48 m in 220 m of road, the truck stops). The zigzag geometry, the stage on
 * hand-made networks (room, the roads it leaves alone), and a state highway straight down a 20 % slope through the generator: with the stage no sustained grade over 14 % is left (N46), without it N46 sees the road.
 */
using namespace HtsSelfTest;

namespace
{
	FHtsRoad SbRoad(int32 Uid, int32 Cls, double Width, const FVector3d& A, const FVector3d& B)
	{
		FHtsRoad R;
		R.Uid = Uid; R.Cls = Cls; R.Width = Width;
		const int32 N = FMath::Max(1, FMath::CeilToInt32(FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)) / 5.0));
		for (int32 k = 0; k <= N; ++k) R.Pts.Add(A + (B - A) * (static_cast<double>(k) / N));
		return R;
	}

	double SbLength(const TArray<FVector3d>& P) { double L = 0.0; for (int32 k = 1; k < P.Num(); ++k) L += FVector2d::Distance(FVector2d(P[k - 1].X, P[k - 1].Y), FVector2d(P[k].X, P[k].Y)); return L; }
}

HTS_SCENARIO(switchback_units)
{
	FScenario Sc(TEXT("switchback_units"), TEXT("switchback"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };   // (a lone road that ends in the open)
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult&)
	{
		const FString N = S.Name + TEXT(": ");
		// the zigzag: two hairpins of 14 m, legs reaching 26 m either side; the chord is 2 R (h + 1) = 84 m
		const double W = HtsSwitchbacks::ChordFor(2, 14.0);
		C.Expect(FMath::IsNearlyEqual(W, 84.0), N + TEXT("chord 84 m"), FString::Printf(TEXT("%.2f"), W));
		for (const bool bLeft : { true, false })
		{
			const FVector2d P0(10, 20), P1 = P0 + FVector2d(W * 0.6, W * 0.8);
			const TArray<FVector2d> Z = HtsSwitchbacks::Zigzag(P0, P1, 2, 26.0, 14.0, 2.0, bLeft);
			const FString Side = bLeft ? TEXT("left: ") : TEXT("right: ");
			C.Expect(Z.Num() > 50 && FVector2d::Distance(Z[0], P0) < 1e-6 && FVector2d::Distance(Z.Last(), P1) < 1e-3, N + Side + TEXT("starts and ends on the line"), Z.Num() ? FString::Printf(TEXT("%.4f m off at the end"), FVector2d::Distance(Z.Last(), P1)) : FString(TEXT("none")));
			if (Z.Num() < 3) continue;
			double L = 0.0, MaxStep = 0.0, MinR = 1e9, MaxV = 0.0;
			const FVector2d U = (P1 - P0).GetSafeNormal(), V(-U.Y, U.X);
			for (int32 k = 1; k < Z.Num(); ++k) { const double D = FVector2d::Distance(Z[k - 1], Z[k]); L += D; MaxStep = FMath::Max(MaxStep, D); }
			for (int32 k = 3; k + 3 < Z.Num(); ++k)
			{
				const FVector2d A = Z[k - 3], B = Z[k], Cc = Z[k + 3];
				const double Cr = FMath::Abs((B.X - A.X) * (Cc.Y - A.Y) - (B.Y - A.Y) * (Cc.X - A.X));
				if (Cr > 1e-6) MinR = FMath::Min(MinR, FVector2d::Distance(A, B) * FVector2d::Distance(B, Cc) * FVector2d::Distance(Cc, A) / (2.0 * Cr));
			}
			for (const FVector2d& Q : Z) MaxV = FMath::Max(MaxV, FMath::Abs(FVector2d::DotProduct(Q - P0, V)));
			const double Want = HtsSwitchbacks::LengthOf(2, 26.0, 14.0);
			C.Expect(FMath::Abs(L - Want) < 0.01 * Want, N + Side + TEXT("as long as LengthOf"), FString::Printf(TEXT("%.1f (want %.1f)"), L, Want));
			C.Expect(MaxStep <= 2.01, N + Side + TEXT("a point every 2 m at most"), FString::Printf(TEXT("%.2f"), MaxStep));
			C.Expect(MinR >= 13.5, N + Side + TEXT("no bend tighter than 14 m"), FString::Printf(TEXT("%.2f"), MinR));
			C.Expect(FMath::Abs(MaxV - 40.0) < 0.2, N + Side + TEXT("reaches 26 + 14 m off the line"), FString::Printf(TEXT("%.2f"), MaxV));
		}
		// one-sided: three hairpins (far, near, far), legs from 14 to 40 m off the line, all on one side; the near hairpin touches the line
		for (const bool bLeft : { true, false })
		{
			const double W3 = HtsSwitchbacks::ChordFor(3, 14.0);
			const TArray<FVector2d> Z = HtsSwitchbacks::Zigzag(FVector2d(0, 0), FVector2d(W3, 0), 3, 40.0, 14.0, 2.0, bLeft, true);
			const FString Side = bLeft ? TEXT("one-sided left: ") : TEXT("one-sided right: ");
			C.Expect(Z.Num() > 50 && Z[0].IsNearlyZero(1e-6) && FVector2d::Distance(Z.Last(), FVector2d(W3, 0)) < 1e-3, N + Side + TEXT("starts and ends on the line"));
			if (Z.Num() < 3) continue;
			double L = 0.0, Other = 0.0, Far = 0.0;
			for (int32 k = 1; k < Z.Num(); ++k) L += FVector2d::Distance(Z[k - 1], Z[k]);
			for (const FVector2d& Q : Z) { const double V = bLeft ? Q.Y : -Q.Y; Other = FMath::Min(Other, V); Far = FMath::Max(Far, V); }
			const double Want = HtsSwitchbacks::LengthOf(3, 40.0, 14.0, true);
			C.Expect(FMath::Abs(L - Want) < 0.01 * Want, N + Side + TEXT("as long as LengthOf"), FString::Printf(TEXT("%.1f (want %.1f)"), L, Want));
			C.Expect(Other >= -0.01, N + Side + TEXT("never on the other side of the line"), FString::Printf(TEXT("%.2f"), Other));
			C.Expect(FMath::Abs(Far - 54.0) < 0.2, N + Side + TEXT("reaches 40 + 14 m out"), FString::Printf(TEXT("%.2f"), Far));
		}
		C.Expect(HtsSwitchbacks::Zigzag(FVector2d(0, 0), FVector2d(84, 0), 2, 40.0, 14.0, 2.0, true, true).Num() == 0, N + TEXT("one-sided wants an odd number of hairpins"));
		C.Expect(HtsSwitchbacks::Zigzag(FVector2d(0, 0), FVector2d(84, 0), 0, 26.0, 14.0, 2.0, true).Num() == 0 && HtsSwitchbacks::Zigzag(FVector2d(0, 0), FVector2d(84, 0), 2, 10.0, 14.0, 2.0, true).Num() == 0
			&& HtsSwitchbacks::Zigzag(FVector2d(0, 0), FVector2d(0, 0), 2, 26.0, 14.0, 2.0, true).Num() == 0, N + TEXT("no zigzag for no hairpins, legs shorter than the radius, or no line"));

		// the stage: an SH of 300 m dropping 60 m (20 %) needs 60 - 8 = 52 m at 13 %: 400 m, 100 m more
		auto Run = [](TArray<FHtsRoad> Roads, FHtsSwitchbackStats& St) { FHtsRoadNetwork Net; Net.Roads = MoveTemp(Roads); Net.Reindex(); FHtsSwitchbackOptions O; HtsSwitchbacks::Lengthen(Net, O, St); return Net; };
		{
			FHtsSwitchbackStats St;
			const FHtsRoadNetwork Net = Run({ SbRoad(1, 1, 6.6, FVector3d(0, -150, 150), FVector3d(0, 150, 90)) }, St);
			const double L = SbLength(Net.Roads[0].Pts);
			C.Expect(St.Steep == 1 && St.Lengthened == 1 && St.Hairpins >= 1, N + TEXT("a steep SH gets its zigzag"), FString::Printf(TEXT("%d steep, %d lengthened, %d hairpins"), St.Steep, St.Lengthened, St.Hairpins));
			C.Expect(L >= (60.0 - 8.0) / 0.13 - 1.0, N + TEXT("long enough for 13 %"), FString::Printf(TEXT("%.0f m"), L));
			const TArray<FVector3d>& P = Net.Roads[0].Pts;
			C.Expect(FVector3d::Distance(P[0], FVector3d(0, -150, 150)) < 1e-6 && FVector3d::Distance(P.Last(), FVector3d(0, 150, 90)) < 1e-6, N + TEXT("its ends (the junctions) stay"));
			double G = 0.0;
			for (int32 k = 1; k < P.Num(); ++k) G = FMath::Max(G, FMath::Abs(P[k].Z - P[k - 1].Z) / FMath::Max(FVector2d::Distance(FVector2d(P[k].X, P[k].Y), FVector2d(P[k - 1].X, P[k - 1].Y)), 1e-6));
			C.Expect(G <= 60.0 / L + 0.005, N + TEXT("the heights run evenly"), FString::Printf(TEXT("%.1f %%"), 100.0 * G));
		}
		{
			// another road 12 m either side all along: no room, the road stays as it was
			FHtsSwitchbackStats St;
			const FHtsRoadNetwork Net = Run({ SbRoad(1, 1, 6.6, FVector3d(0, -150, 150), FVector3d(0, 150, 90)), SbRoad(2, 3, 5.6, FVector3d(12, -200, 120), FVector3d(12, 200, 120)), SbRoad(3, 3, 5.6, FVector3d(-12, -200, 120), FVector3d(-12, 200, 120)) }, St);
			C.Expect(St.Steep == 1 && St.Lengthened == 0 && St.NoRoom == 1 && Net.Roads[0].Pts.Num() == 61, N + TEXT("no room: counted, left alone"), FString::Printf(TEXT("%d lengthened, %d no room"), St.Lengthened, St.NoRoom));
		}
		{
			// another SH 15 m to the west all along (SH 10 and SH 11370 above Haldwani): the zigzag goes east, never west of the old road's corridor
			FHtsSwitchbackStats St;
			const FHtsRoadNetwork Net = Run({ SbRoad(1, 1, 6.6, FVector3d(0, -150, 150), FVector3d(0, 150, 90)), SbRoad(2, 1, 6.6, FVector3d(-15, -200, 120), FVector3d(-15, 200, 120)) }, St);
			double West = 0.0;
			for (const FVector3d& P : Net.Roads[0].Pts) West = FMath::Min(West, P.X);
			C.Expect(St.Lengthened == 1 && West >= -(4.8 + 1.0) - 0.01, N + TEXT("a neighbour 15 m to one side: lengthened on the other side"), FString::Printf(TEXT("%d lengthened, westmost %.1f m"), St.Lengthened, West));
		}
		{
			// a gentle SH, an ODR, a bridge and a closed link are not touched
			FHtsSwitchbackStats St;
			FHtsRoad Br = SbRoad(3, 1, 6.6, FVector3d(500, -150, 150), FVector3d(500, 150, 90)); Br.bBridge = true;
			FHtsRoad Cl = SbRoad(4, 1, 6.6, FVector3d(-500, -150, 150), FVector3d(-500, 150, 90)); Cl.Access = HtsRoadAccess::Closed;
			Run({ SbRoad(1, 1, 6.6, FVector3d(0, -150, 100), FVector3d(0, 150, 120)), SbRoad(2, 3, 5.6, FVector3d(250, -150, 150), FVector3d(250, 150, 90)), Br, Cl }, St);
			C.Expect(St.Steep == 0 && St.Lengthened == 0, N + TEXT("gentle roads, lower classes, bridges and closed links are left alone"), FString::Printf(TEXT("%d steep"), St.Steep));
		}
		{
			// two steep SH side by side 60 m apart: the second keeps clear of the first one's zigzag
			FHtsSwitchbackStats St;
			const FHtsRoadNetwork Net = Run({ SbRoad(1, 1, 6.6, FVector3d(0, -150, 150), FVector3d(0, 150, 90)), SbRoad(2, 1, 6.6, FVector3d(60, -150, 150), FVector3d(60, 150, 90)) }, St);
			double Gap = 1e9;
			for (const FVector3d& A : Net.Roads[0].Pts) for (const FVector3d& B : Net.Roads[1].Pts) Gap = FMath::Min(Gap, FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)));
			C.Expect(Gap >= 2.0 * 4.8 + 6.0 - 0.5, N + TEXT("two zigzags side by side keep their room"), FString::Printf(TEXT("%.1f m between the centre lines, %d lengthened"), Gap, St.Lengthened));
		}
		{
			// a steep SH on a gentle arc (300 m radius): a zigzag only where the road runs along its chord, never a corner at a joint (rb9: SH 10 got bends of 3.6 m where the zigzag met a bending road)
			FHtsRoad Arc3; Arc3.Uid = 1; Arc3.Cls = 1; Arc3.Width = 6.6;
			for (int32 k = 0; k <= 60; ++k) { const double T = -0.5 + k / 60.0; Arc3.Pts.Add(FVector3d(300.0 * FMath::Sin(T) , 300.0 * (1.0 - FMath::Cos(T)), 150.0 - 60.0 * k / 60.0)); }
			FHtsSwitchbackStats St;
			const FHtsRoadNetwork Net = Run({ Arc3 }, St);
			const TArray<FVector3d>& P = Net.Roads[0].Pts;
			double MinR = 1e9;
			for (int32 k = 2; k + 2 < P.Num(); ++k)
			{
				const FVector2d A(P[k - 2].X, P[k - 2].Y), B(P[k].X, P[k].Y), Cc(P[k + 2].X, P[k + 2].Y);
				const double Cr = FMath::Abs((B.X - A.X) * (Cc.Y - A.Y) - (B.Y - A.Y) * (Cc.X - A.X));
				if (Cr > 1e-6) MinR = FMath::Min(MinR, FVector2d::Distance(A, B) * FVector2d::Distance(B, Cc) * FVector2d::Distance(Cc, A) / (2.0 * Cr));
			}
			C.Expect(MinR >= 13.0, N + TEXT("a road on an arc: no corner where a zigzag meets it"), FString::Printf(TEXT("tightest %.1f m, %d lengthened"), MinR, St.Lengthened));
		}
		{
			// odd input: a road of NaN, a road of one point
			FHtsSwitchbackStats St;
			FHtsRoad Nan = SbRoad(1, 1, 6.6, FVector3d(0, -150, 150), FVector3d(0, 150, 90)); Nan.Pts[5].X = std::numeric_limits<double>::quiet_NaN();
			FHtsRoad One; One.Uid = 2; One.Cls = 1; One.Width = 6.6; One.Pts.Add(FVector3d(0, 0, 0));
			Run({ Nan, One }, St);
			C.Expect(St.Lengthened == 0, N + TEXT("odd roads are left alone"));
		}
	};
	return Sc;
}

namespace
{
	/** A state highway straight down a 20 % slope: 300 m, 60 m of drop, on the ground. */
	FScenario SbSlopeScenario(const TCHAR* Name)
	{
		FScenario Sc(Name, TEXT("switchback"));
		Sc.Ground = Slope(120.0, 0.0, -0.2);
		AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(0, -150), FVector2d(0, 150)));
		Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };   // (a lone road that ends in the open twice)
		Sc.bTransforms = false;
		return Sc;
	}
}

HTS_SCENARIO(switchback_steep_highway)
{
	FScenario Sc = SbSlopeScenario(TEXT("switchback_steep_highway"));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FString N = S.Name + TEXT(": ");
		const FHtsTestResult* N46 = FindTest(R.Acceptance, TEXT("N46"));
		C.Expect(N46 && N46->bPass, N + TEXT("N46: no sustained grade over 14 % left"), N46 ? FString::Printf(TEXT("%.0f m"), N46->Value) : FString(TEXT("test missing")));
		const FHtsTestResult* N47 = FindTest(R.Acceptance, TEXT("N47"));
		C.Expect(N47 && N47->bPass, N + TEXT("N47: the truck turns its hairpins"), N47 ? FString::Printf(TEXT("%.0f hairpins"), N47->Value) : FString(TEXT("test missing")));
		double L = 0.0;
		for (const FHtsRoad& Rd : R.Prepared.Roads) if (Rd.Cls == 1) L += SbLength(Rd.Pts);
		C.Expect(L >= 390.0, N + TEXT("the highway is long enough for its drop"), FString::Printf(TEXT("%.0f m"), L));
	};
	return Sc;
}

HTS_SCENARIO(switchback_off)
{
	FScenario Sc = SbSlopeScenario(TEXT("switchback_off"));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Switchbacks.bEnabled = false; };
	Sc.ExpectFail = { TEXT("N46"), TEXT("N10") };                                         // the detectors see the 20 % highway when nothing lengthens it
	return Sc;
}
