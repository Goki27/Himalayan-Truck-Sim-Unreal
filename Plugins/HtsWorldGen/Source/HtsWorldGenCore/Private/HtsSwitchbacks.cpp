#include "HtsSwitchbacks.h"

#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

namespace HtsSwitchbacksImpl
{
	double SbHalf(const FHtsRoad& R) { return 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	bool SbSane(const FHtsRoad& R)
	{
		if (R.Pts.Num() < 2 || !FMath::IsFinite(R.Width)) return false;
		for (const FVector3d& P : R.Pts) { if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z) || FMath::Abs(P.X) > 1e6 || FMath::Abs(P.Y) > 1e6) return false; }
		return true;
	}

	/** Plan arc length at every point. */
	TArray<double> SbArc(const TArray<FVector3d>& P)
	{
		TArray<double> S;
		S.SetNumZeroed(P.Num());
		for (int32 k = 1; k < P.Num(); ++k) S[k] = S[k - 1] + FVector2d::Distance(HtsXy(P[k - 1]), HtsXy(P[k]));
		return S;
	}

	FVector3d SbAt(const TArray<FVector3d>& P, const TArray<double>& S, double At)
	{
		int32 k = 0;
		while (k + 2 < P.Num() && S[k + 1] < At) ++k;
		const double T = FMath::Clamp((At - S[k]) / FMath::Max(S[k + 1] - S[k], 1e-9), 0.0, 1.0);
		return FMath::Lerp(P[k], P[k + 1], T);
	}

	/** Every road's centre line every 2 m (uid, arc along its own road, half width) and every junction surface, in 16 m cells. */
	struct FSbObstacles
	{
		static constexpr double Cell = 16.0;
		struct FPt { FVector2d P; double Half; int32 Road; double S; };
		TMap<FIntPoint, TArray<FPt>> Grid;
		explicit FSbObstacles(const FHtsRoadNetwork& Net)
		{
			for (int32 r = 0; r < Net.Roads.Num(); ++r)
			{
				const FHtsRoad& R = Net.Roads[r];
				if (!SbSane(R)) continue;
				const TArray<double> S = SbArc(R.Pts);
				const double H = SbHalf(R);
				for (double At = 0.0; At <= S.Last() + 1e-6; At += 2.0) Add(HtsXy(SbAt(R.Pts, S, At)), H, r, At);
				Add(HtsXy(R.Pts.Last()), H, r, S.Last());
			}
			for (const FHtsJunction& J : Net.Junctions)
			{
				if (FMath::IsFinite(J.X) && FMath::IsFinite(J.Y) && FMath::IsFinite(J.R) && FMath::Abs(J.X) < 1e6 && FMath::Abs(J.Y) < 1e6) Add(FVector2d(J.X, J.Y), FMath::Clamp(J.R, 0.0, 40.0), -1, 0.0);
			}
		}
		void Add(const FVector2d& P, double H, int32 Road, double S) { Grid.FindOrAdd(FIntPoint(FMath::FloorToInt32(P.X / Cell), FMath::FloorToInt32(P.Y / Cell))).Add({ P, H, Road, S }); }
	};
}

double HtsSwitchbacks::ChordFor(int32 Hairpins, double Radius) { return 2.0 * Radius * (Hairpins + 1); }

double HtsSwitchbacks::LengthOf(int32 Hairpins, double LegHalf, double Radius, bool bOneSided)
{
	if (bOneSided) return UE_DOUBLE_PI * Radius * (Hairpins + 1) + (Hairpins + 1) * (LegHalf - Radius);
	return UE_DOUBLE_PI * Radius * (Hairpins + 1) + 2.0 * (LegHalf - Radius) + 2.0 * LegHalf * (Hairpins - 1);
}

TArray<FVector2d> HtsSwitchbacks::Zigzag(const FVector2d& P0, const FVector2d& P1, int32 Hairpins, double LegHalf, double Radius, double Step, bool bFirstLeft, bool bOneSided)
{
	TArray<FVector2d> Out;
	if (Hairpins < 1 || !(Radius > 0.0) || !(LegHalf >= Radius) || !(Step > 0.0) || FVector2d::Distance(P0, P1) < 1e-6 || (bOneSided && Hairpins % 2 == 0)) return Out;
	const FVector2d U = (P1 - P0).GetSafeNormal(), V(-U.Y, U.X);
	const double Sg = bFirstLeft ? 1.0 : -1.0, R = Radius, A = LegHalf;
	TArray<FVector2d> L;                                                 // in the frame of the line (u along it, v to its left)
	auto Arc = [&](const FVector2d& C, double A0, double A1)            // the circle round C from angle A0 to A1 (radians, from +u towards +v)
	{
		const int32 N = FMath::Max(2, FMath::CeilToInt32(R * FMath::Abs(A1 - A0) / Step));
		for (int32 k = 0; k <= N; ++k) { const double T = A0 + (A1 - A0) * k / N; const FVector2d Q = C + R * FVector2d(FMath::Cos(T), FMath::Sin(T)); if (L.Num() == 0 || FVector2d::Distance(L.Last(), Q) > 1e-6) L.Add(Q); }
	};
	auto Line = [&](const FVector2d& B)
	{
		const FVector2d A0 = L.Last();
		const int32 N = FMath::Max(1, FMath::CeilToInt32(FVector2d::Distance(A0, B) / Step));
		for (int32 k = 1; k <= N; ++k) L.Add(FMath::Lerp(A0, B, static_cast<double>(k) / N));
	};
	// a quarter turn off the line: round (0, Sg R) from (0, 0) to (R, Sg R)
	Arc(FVector2d(0.0, Sg * R), -Sg * 0.5 * UE_DOUBLE_PI, 0.0);
	double Ui = R;
	double Side = Sg;                                                     // the side the current leg runs to
	for (int32 i = 0; i < Hairpins; ++i)
	{
		const double Vend = !bOneSided ? Side * A : (Side == Sg ? Sg * A : Sg * R);           // where the leg ends: across to the other side, or (one-sided) out to the far side and back to the near one
		Line(FVector2d(Ui, Vend));
		const FVector2d C(Ui + R, Vend);                                  // the hairpin: round (Ui + R, Vend), bulging on in the leg's direction
		Arc(C, UE_DOUBLE_PI, Side > 0.0 ? 0.0 : 2.0 * UE_DOUBLE_PI);
		Ui += 2.0 * R;
		Side = -Side;
	}
	// the last leg back towards the line, a quarter turn onto it: round (Ui + R, -Side... ) ending at (Ui + R, 0) heading along u
	const double D = Side;                                                // the last leg runs to this side
	Line(FVector2d(Ui, -D * R));
	Arc(FVector2d(Ui + R, -D * R), UE_DOUBLE_PI, D > 0.0 ? 0.5 * UE_DOUBLE_PI : 1.5 * UE_DOUBLE_PI);
	for (const FVector2d& Q : L) Out.Add(P0 + U * Q.X + V * Q.Y);
	return Out;
}

int32 HtsSwitchbacks::Lengthen(FHtsRoadNetwork& Net, const FHtsSwitchbackOptions& O, FHtsSwitchbackStats& Stats)
{
	using namespace HtsSwitchbacksImpl;
	if (!O.bEnabled || !(O.MaxGrade > 0.0) || !(O.RadiusM > 0.0) || !(O.StepM > 0.0)) return 0;
	FSbObstacles Obs(Net);                                              // (built again after every road that gets its zigzag: the next one keeps clear of it)
	int32 Done = 0;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		FHtsRoad& Rd = Net.Roads[r];
		if (Rd.Cls > O.MaxCls || Rd.bBridge || Rd.bTunnel || !Rd.Structure.IsEmpty() || (Rd.Access & HtsRoadAccess::Closed) || !SbSane(Rd) || Rd.Pts.Num() < 3) continue;
		const TArray<double> S = SbArc(Rd.Pts);
		const double L = S.Last();
		const double Drop = FMath::Abs(Rd.Pts.Last().Z - Rd.Pts[0].Z);
		const double Extra = FMath::Max(0.0, Drop - O.SolveSlackM) / O.MaxGrade - L;
		if (Extra < O.MinExtraM) continue;
		++Stats.Steep;
		// debugging aid: HTS_DEBUG_SWITCHBACK=<uid> logs every window tried on that road and what blocked it
		const bool bDbg = FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_SWITCHBACK")) == FString::FromInt(Rd.Uid);
		FString Blocker;
		if (bDbg) UE_LOG(LogHtsWorldGen, Log, TEXT("SWITCHBACKDBG road %d: %.0f m long, drop %.1f m, lacks %.0f m"), Rd.Uid, L, Drop, Extra);
		const double H = SbHalf(Rd);
		bool bDone = false;
		// the fewest hairpins with the widest legs first: a zigzag of h hairpins adds LengthOf - ChordFor
		for (int32 Hp = 1; Hp <= O.MaxHairpins && !bDone; ++Hp)
		{
			// the shapes in turn: legs across the line on both sides (widest first), then legs on one side only (an odd number of hairpins, legs reaching out to 2 LegHalfM: a road with a neighbour close on the other side)
			TArray<TPair<bool, double>> Shapes;
			for (double A = O.LegHalfM; A >= O.MinLegHalfM - 1e-6; A -= 4.0) Shapes.Add({ false, A });
			if (Hp % 2 == 1) for (double A = 2.0 * O.LegHalfM; A >= O.MinLegHalfM + O.RadiusM - 1e-6; A -= 8.0) Shapes.Add({ true, A });
			for (const TPair<bool, double>& Shape : Shapes)
			{
				if (bDone) break;
				const bool bOne = Shape.Key;
				const double A = Shape.Value;
				if (LengthOf(Hp, A, O.RadiusM, bOne) - ChordFor(Hp, O.RadiusM) < Extra) continue;
				const double W = ChordFor(Hp, O.RadiusM);
				if (L - 2.0 * O.EndKeepM < W) continue;
				// the window: from the middle of the road outwards, every 5 m; its far end is where the road is W away in a straight line, and the road between has to be nearly straight
				const double Mid = 0.5 * (L - W);
				for (int32 Try = 0; Try < 400 && !bDone; ++Try)
				{
					const double S0 = Mid + ((Try % 2) ? 1.0 : -1.0) * 5.0 * ((Try + 1) / 2);
					if (5.0 * ((Try + 1) / 2) > L) break;
					if (S0 < O.EndKeepM || S0 + W > L - O.EndKeepM) continue;
					const FVector3d A3 = SbAt(Rd.Pts, S, S0);
					double S1 = S0 + W;
					while (S1 < L - O.EndKeepM && FVector2d::Distance(HtsXy(SbAt(Rd.Pts, S, S1)), HtsXy(A3)) < W) S1 += 0.25;
					const FVector3d B3 = SbAt(Rd.Pts, S, S1);
					const double Chord = FVector2d::Distance(HtsXy(A3), HtsXy(B3));
					if (FMath::Abs(Chord - W) > 0.5 || S1 - S0 > 1.3 * W || S1 > L - O.EndKeepM) continue;          // (the road between is replaced: it may wind)
					// the road runs along the chord where the zigzag leaves and joins it (within 30 degrees over 6 m each side; the late bend opener rounds what is left of the joint): more and the joint would keep a corner (rb9: SH 10 at 1279, 3796)
					const FVector2d Cu = (HtsXy(B3) - HtsXy(A3)).GetSafeNormal();
					auto Along = [&](double At) { const FVector2d T = (HtsXy(SbAt(Rd.Pts, S, At + 6.0)) - HtsXy(SbAt(Rd.Pts, S, At - 6.0))).GetSafeNormal(); return FVector2d::DotProduct(T, Cu) >= FMath::Cos(FMath::DegreesToRadians(30.0)); };
					if (!Along(S0) || !Along(S1)) continue;
					for (const bool bLeft : { true, false })
					{
						const TArray<FVector2d> Z = Zigzag(HtsXy(A3), HtsXy(B3), Hp, A, O.RadiusM, O.StepM, bLeft, bOne);
						if (Z.Num() < 3) continue;
						// room: every other road and junction surface ClearM beyond both edges; the road itself too, away from the window; inside the landscape
						const double Keep = O.RadiusM + 2.0 * H + O.ClearM;
						bool bFree = true;
						for (const FVector2d& Q : Z)
						{
							if (FMath::Abs(FVector2d::DotProduct(Q - HtsXy(A3), FVector2d(-Cu.Y, Cu.X))) <= H + 1.0) continue;          // inside the old road's corridor: the road was already there (SH 10 runs 15 m beside SH 11370 above Haldwani)
							if (Q.X < O.EdgeLo + O.EdgeM || Q.X > O.EdgeHi - O.EdgeM || Q.Y < O.EdgeLo + O.EdgeM || Q.Y > O.EdgeHi - O.EdgeM) { bFree = false; if (bDbg) Blocker = TEXT("the landscape edge"); break; }
							const int32 Gi = FMath::FloorToInt32(Q.X / FSbObstacles::Cell), Gj = FMath::FloorToInt32(Q.Y / FSbObstacles::Cell);
							for (int32 di = -3; di <= 3 && bFree; ++di)
								for (int32 dj = -3; dj <= 3 && bFree; ++dj)
									if (const TArray<FSbObstacles::FPt>* Cell = Obs.Grid.Find(FIntPoint(Gi + di, Gj + dj)))
										for (const FSbObstacles::FPt& P : *Cell)
										{
											if (P.Road == r && P.S > S0 - Keep && P.S < S1 + Keep) continue;          // the stretch that is replaced and the road that joins it
											if (FVector2d::Distance(P.P, Q) < H + P.Half + O.ClearM) { bFree = false; if (bDbg) Blocker = P.Road >= 0 ? FString::Printf(TEXT("road %d (class %d) at (%.0f, %.0f)"), Net.Roads[P.Road].Uid, Net.Roads[P.Road].Cls, P.P.X, P.P.Y) : FString::Printf(TEXT("a junction surface at (%.0f, %.0f)"), P.P.X, P.P.Y); break; }
										}
							if (!bFree) break;
						}
						if (!bFree) { if (bDbg) UE_LOG(LogHtsWorldGen, Log, TEXT("SWITCHBACKDBG road %d: %d hairpins, legs %.0f m%s, window at s %.0f (chord %.0f m, road %.0f m), %s side: blocked by %s"), Rd.Uid, Hp, A, bOne ? TEXT(" (one side)") : TEXT(""), S0, W, S1 - S0, bLeft ? TEXT("left") : TEXT("right"), *Blocker); continue; }
						// the new course: the road up to the window, the zigzag, the road after it; the heights run evenly along the whole new course between the two ends
						TArray<FVector3d> NewPts;
						int32 k = 0;
						for (; k < Rd.Pts.Num() && S[k] < S0 - 0.05; ++k) NewPts.Add(Rd.Pts[k]);
						for (const FVector2d& Q : Z) NewPts.Add(FVector3d(Q.X, Q.Y, 0.0));
						while (k < Rd.Pts.Num() && S[k] <= S1 + 0.05) ++k;
						for (; k < Rd.Pts.Num(); ++k) NewPts.Add(Rd.Pts[k]);
						const double Z0 = Rd.Pts[0].Z, Z1 = Rd.Pts.Last().Z;
						const TArray<double> S2 = SbArc(NewPts);
						for (int32 i = 0; i < NewPts.Num(); ++i) NewPts[i].Z = Z0 + (Z1 - Z0) * S2[i] / FMath::Max(S2.Last(), 1e-9);
						Stats.AddedM += S2.Last() - L;
						Rd.Pts = MoveTemp(NewPts);
						Stats.Hairpins += Hp;
						++Stats.Lengthened;
						UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: switchbacks: road %d (class %d) lengthened by %.0f m with %d hairpins at (%.1f, %.1f)"), Rd.Uid, Rd.Cls, S2.Last() - L, Hp, 0.5 * (A3.X + B3.X), 0.5 * (A3.Y + B3.Y));
						++Done;
						Obs = FSbObstacles(Net);
						bDone = true;
						break;
					}
				}
			}
		}
		if (!bDone) { ++Stats.NoRoom; Stats.NoRoomAt.Add(SbAt(Rd.Pts, S, 0.5 * L)); Stats.NoRoomUid.Add(Rd.Uid); }
	}
	return Done;
}
