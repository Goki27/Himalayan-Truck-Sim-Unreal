#include "HtsHairpins.h"

#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Algo/Reverse.h"

namespace HtsHairpinsImpl
{
	/** A course resampled at a fixed step; the network road of every sample. */
	struct FHpChain
	{
		TArray<FVector3d> P;
		TArray<int32> RoadIdx;
	};

	/** Resamples a polyline (with the road of every vertex) at Step metres of plan length. */
	void HpResample(const TArray<FVector3d>& In, const TArray<int32>& InRoad, double Step, FHpChain& Out)
	{
		Out.P.Reset(); Out.RoadIdx.Reset();
		if (In.Num() < 2) return;
		Out.P.Add(In[0]); Out.RoadIdx.Add(InRoad[0]);
		double Carry = 0.0;                            // plan metres since the last sample
		for (int32 i = 0; i + 1 < In.Num(); ++i)
		{
			const double L = FVector2d::Distance(HtsXy(In[i]), HtsXy(In[i + 1]));
			if (L < 1e-6) continue;
			double At = Step - Carry;
			while (At <= L + 1e-9)
			{
				Out.P.Add(In[i] + (In[i + 1] - In[i]) * (At / L));
				Out.RoadIdx.Add(InRoad[i]);
				At += Step;
			}
			Carry = L - (At - Step);
		}
		if (Carry > 0.25 * Step) { Out.P.Add(In.Last()); Out.RoadIdx.Add(InRoad.Last()); }
	}

	/** Finite points inside the map's reach and a finite width: anything else is left out (an infinite heading would never unwrap, a point 1e9 m away would be resampled for ever). */
	bool HpSane(const FHtsRoad& R)
	{
		if (R.Pts.Num() < 2 || !FMath::IsFinite(R.Width) || R.Width < 0.0) return false;
		for (const FVector3d& P : R.Pts) { if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z) || FMath::Abs(P.X) > 1e6 || FMath::Abs(P.Y) > 1e6) return false; }
		return true;
	}

	bool HpTruckRoad(const FHtsRoad& R, const FHtsHairpinOptions& O)
	{
		return R.Cls <= O.MaxCls && !R.bBridge && !R.bTunnel && R.Structure.IsEmpty() && !(R.Access & HtsRoadAccess::Closed) && HpSane(R);
	}

	double HpHalf(const FHtsRoad& R) { return 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	/** Every road's centre line every 2 m with its half width, in 16 m cells: the other roads beside an apex. */
	struct FHpObstacles
	{
		static constexpr double Cell = 16.0;
		struct FPt { FVector3d P; double Half; bool bDeck; int32 Road; };
		TMap<FIntPoint, TArray<FPt>> Grid;
		struct FPad { FVector3d P; double R; double Full; };   // flat core and the whole surface
		TMap<FIntPoint, TArray<FPad>> Pads;           // junction surfaces (two arms or more): paved room the truck may use at an apex
		explicit FHpObstacles(const FHtsRoadNetwork& Net)
		{
			for (int32 Ri = 0; Ri < Net.Roads.Num(); ++Ri)
			{
				const FHtsRoad& R = Net.Roads[Ri];
				if (!HpSane(R)) continue;
				TArray<int32> Idx; Idx.Init(Ri, R.Pts.Num());
				FHpChain C;
				HpResample(R.Pts, Idx, 2.0, C);
				const double H = HpHalf(R);
				const bool bDeck = R.bBridge || !R.Structure.IsEmpty();
				for (const FVector3d& P : C.P) Grid.FindOrAdd(FIntPoint(FMath::FloorToInt32(P.X / Cell), FMath::FloorToInt32(P.Y / Cell))).Add({ P, H, bDeck, Ri });
			}
			for (const FHtsJunction& J : Net.Junctions)
			{
				if (J.Arms.Num() < 2 || !FMath::IsFinite(J.X) || !FMath::IsFinite(J.Y) || !FMath::IsFinite(J.CoreR) || FMath::Abs(J.X) > 1e6 || FMath::Abs(J.Y) > 1e6) continue;
				Pads.FindOrAdd(FIntPoint(FMath::FloorToInt32(J.X / Cell), FMath::FloorToInt32(J.Y / Cell))).Add({ FVector3d(J.X, J.Y, J.Z), FMath::Clamp(J.CoreR, 0.0, 40.0), FMath::Clamp(FMath::IsFinite(J.R) ? J.R : 0.0, 0.0, 40.0) });
			}
		}
		/** How far beyond the outer edge (radius Outer round Centre) a junction surface under the apex reaches: its flat core as a disc. */
		double PadReach(const FVector3d& Apex, const FVector2d& Centre, double Outer) const
		{
			double Best = 0.0;
			const int32 Gi = FMath::FloorToInt32(Apex.X / Cell), Gj = FMath::FloorToInt32(Apex.Y / Cell);
			for (int32 di = -3; di <= 3; ++di)
				for (int32 dj = -3; dj <= 3; ++dj)
					if (const TArray<FPad>* L = Pads.Find(FIntPoint(Gi + di, Gj + dj)))
						for (const FPad& J : *L)
						{
							if (FMath::Abs(J.P.Z - Apex.Z) > 1.0 || FVector2d::Distance(HtsXy(J.P), HtsXy(Apex)) > J.R) continue;
							Best = FMath::Max(Best, FVector2d::Distance(HtsXy(J.P), Centre) + J.R - Outer);
						}
			return Best;
		}
	};

	void HpFindInChain(const FHtsRoadNetwork& Net, const FHpChain& C, const FHtsHairpinOptions& O, const FHpObstacles& Obs, TArray<FHtsHairpin>& Out)
	{
		const int32 N = C.P.Num();
		const double Step = O.SampleM;
		const int32 Hs = FMath::Max(1, FMath::RoundToInt32(0.5 * O.WithinM / Step));
		const int32 Ws = FMath::Max(2, FMath::RoundToInt32(O.WindowM / Step));
		const int32 LegS = FMath::Max(2, FMath::RoundToInt32(O.LegM / Step));
		if (N < 2 * Hs + 3) return;
		TArray<double> Th;                             // heading of every segment, unwrapped
		Th.SetNumUninitialized(N - 1);
		for (int32 k = 0; k + 1 < N; ++k)
		{
			double A = FMath::Atan2(C.P[k + 1].Y - C.P[k].Y, C.P[k + 1].X - C.P[k].X);
			if (k > 0) { while (A - Th[k - 1] > UE_DOUBLE_PI) A -= 2.0 * UE_DOUBLE_PI; while (A - Th[k - 1] < -UE_DOUBLE_PI) A += 2.0 * UE_DOUBLE_PI; }
			Th[k] = A;
		}
		const double MinTurn = FMath::DegreesToRadians(O.MinTurnDeg);
		int32 k = Hs;
		while (k + Hs < N - 1)
		{
			const double T = Th[k + Hs] - Th[k - Hs];
			if (FMath::Abs(T) < MinTurn) { ++k; continue; }
			const bool bLeft = T > 0.0;
			const int32 K0 = k;
			double MaxTurn = 0.0;                          // the largest turn within WithinM over the group (the net change from A to B is less where the road bends back after the hairpin)
			while (k + Hs < N - 1) { const double Tk = Th[k + Hs] - Th[k - Hs]; if (FMath::Abs(Tk) < MinTurn || (Tk > 0.0) != bLeft) break; MaxTurn = FMath::Max(MaxTurn, FMath::Abs(Tk)); ++k; }
			const int32 A = FMath::Max(0, K0 - Hs), B = FMath::Min(N - 2, k - 1 + Hs);
			double Rc = 1e9;
			int32 Mid = (A + B) / 2;
			FVector2d Ctr = HtsXy(C.P[Mid]);
			for (int32 j = A; j + Ws <= B + 1; ++j)
			{
				// the circle through the start, the middle and the end of a truck length (the heading of a resampled polyline jumps at the data's corners; the circle through its points does not)
				const FVector2d P0 = HtsXy(C.P[j]), P1 = HtsXy(C.P[j + Ws / 2]), P2 = HtsXy(C.P[j + Ws]);
				const double Cr = FMath::Abs((P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X));
				if (Cr < 1e-6)
				{
					// three points on a line: straight on, or folded back on itself (a cusp of the data: no radius at all, the centre at the fold)
					if (FVector2d::DotProduct(P0 - P1, P2 - P1) > 0.0) { const double R = 0.5 * FMath::Min(FVector2d::Distance(P0, P1), FVector2d::Distance(P1, P2)); if (R < Rc) { Rc = R; Mid = j + Ws / 2; Ctr = P1; } }
					continue;
				}
				const double R = FVector2d::Distance(P0, P1) * FVector2d::Distance(P1, P2) * FVector2d::Distance(P2, P0) / (2.0 * Cr);
				if (R < Rc)
				{
					Rc = R; Mid = j + Ws / 2;
					// its centre (circumcentre of the three points)
					const double D2 = 2.0 * ((P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X));
					const double B1 = (P1 - P0).SquaredLength(), B2 = (P2 - P0).SquaredLength();
					Ctr = P0 + FVector2d(((P2.Y - P0.Y) * B1 - (P1.Y - P0.Y) * B2) / D2, ((P1.X - P0.X) * B2 - (P2.X - P0.X) * B1) / D2);
				}
			}
			if (!(Rc < 1e4)) continue;                     // (a turn whose every window is straight: nothing to measure; never searched round with a radius of 1e9 m)
			int32 Hm = A;                                  // the middle of the turn: half of its heading change behind it
			while (Hm < B && FMath::Abs(Th[Hm] - Th[A]) < 0.5 * FMath::Abs(Th[B] - Th[A])) ++Hm;
			const FHtsRoad& Road = Net.Roads[C.RoadIdx[Mid]];
			FHtsHairpin H;
			H.Road = Road.Uid; H.Cls = Road.Cls; H.Ref = Road.Ref;
			H.Apex = C.P[Hm];
			H.Tight = C.P[Mid];
			H.TurnDeg = FMath::RadiansToDegrees(FMath::Max(MaxTurn, FMath::Abs(Th[B] - Th[A])));
			H.RadiusM = Rc;
			H.HalfM = HpHalf(Road);
			H.Centre = Ctr;
			H.NeedM = O.Truck.OuterNeed(Rc, H.HalfM);
			// the legs: LegM before and after the turn, which runs from where the heading leaves the entry heading to where it reaches the exit heading (within 20 degrees: the corners of the data
			// make the heading jump by up to 15 degrees)
			const double Near = FMath::DegreesToRadians(20.0);
			int32 La = Hm, Lb = Hm;
			while (La > A && FMath::Abs(Th[La] - Th[A]) > Near) --La;
			while (Lb < B && FMath::Abs(Th[Lb] - Th[B]) > Near) ++Lb;
			if (La - LegS >= 0 && Lb + 1 + LegS <= N - 1)
			{
				double Best = 1e18;
				for (int32 i = La - LegS; i <= La; ++i)
					for (int32 j = Lb + 1; j <= Lb + 1 + LegS; ++j)
					{
						const double D = FVector2d::Distance(HtsXy(C.P[i]), HtsXy(C.P[j]));
						if (D < Best) { Best = D; H.LegDzM = FMath::Abs(C.P[i].Z - C.P[j].Z); }
					}
				H.LegGapM = Best - 2.0 * H.HalfM;
			}
			// room beyond the outer edge: other roads at another level in the sector around the apex (a wall or a drop), other surfaces at the same level (not to be paved over)
			// the turn itself is not "another surface": a point of one of its roads within 1 m of the course from 5 m before to 5 m after the turn (the same road farther on, a switchback above or below or an S-bend beside, is)
			const int32 OwnA = FMath::Max(0, A - 5), OwnB = FMath::Min(N - 1, B + 6);                 // (the turn and 5 m; its legs leave the sector at 90 degrees)
			TSet<int32> OwnRoads;
			for (int32 i = OwnA; i <= OwnB; ++i) OwnRoads.Add(C.RoadIdx[i]);
			auto OnOwnCourse = [&](const FHpObstacles::FPt& Q) { if (!OwnRoads.Contains(Q.Road)) return false; for (int32 i = OwnA; i <= OwnB; ++i) if (FVector2d::DistSquared(HtsXy(C.P[i]), HtsXy(Q.P)) <= 1.0) return true; return false; };
			const FVector2d Out2 = (HtsXy(H.Apex) - H.Centre).GetSafeNormal();
			const double Reach = FMath::Min(Rc + H.HalfM + O.ApexCap(H.Cls) + O.WallM + 30.0, 200.0);   // (+30: the face run to a stacked leg up to about 15 m away in height)
			const double CosSector = FMath::Cos(FMath::DegreesToRadians(75.0));
			const int32 Gi0 = FMath::FloorToInt32((H.Centre.X - Reach) / FHpObstacles::Cell), Gi1 = FMath::FloorToInt32((H.Centre.X + Reach) / FHpObstacles::Cell);
			const int32 Gj0 = FMath::FloorToInt32((H.Centre.Y - Reach) / FHpObstacles::Cell), Gj1 = FMath::FloorToInt32((H.Centre.Y + Reach) / FHpObstacles::Cell);
			for (int32 gi = Gi0; gi <= Gi1; ++gi)
				for (int32 gj = Gj0; gj <= Gj1; ++gj)
				{
					const TArray<FHpObstacles::FPt>* Cell = Obs.Grid.Find(FIntPoint(gi, gj));
					if (!Cell) continue;
					for (const FHpObstacles::FPt& Q : *Cell)
					{
						if (Q.bDeck && Q.P.Z - H.Apex.Z >= 4.7) continue;                     // a deck high overhead: the truck passes under it
						const FVector2d V = HtsXy(Q.P) - H.Centre;
						const double D = V.Size();
						if (D < Rc || D > Reach + Q.Half || FVector2d::DotProduct(V, Out2) < CosSector * D) continue;
						if (FMath::Abs(Q.P.Z - H.Apex.Z) >= O.LevelDz) { const double Dz = Q.P.Z - H.Apex.Z; H.RoomM = FMath::Min(H.RoomM, D - Q.Half - (Rc + H.HalfM) - (Dz < 0.0 ? O.FillRun * -Dz : O.CutRun * Dz)); }
						else if (!OnOwnCourse(Q)) H.RoomSameM = FMath::Min(H.RoomSameM, D - Q.Half - (Rc + H.HalfM));
					}
				}
			// junction surfaces at the same level beside the apex (not the one it lies on: PadReach)
			for (int32 di = -3; di <= 3; ++di)
				for (int32 dj = -3; dj <= 3; ++dj)
					if (const TArray<FHpObstacles::FPad>* L = Obs.Pads.Find(FIntPoint(FMath::FloorToInt32(H.Centre.X / FHpObstacles::Cell) + di, FMath::FloorToInt32(H.Centre.Y / FHpObstacles::Cell) + dj)))
						for (const FHpObstacles::FPad& J : *L)
						{
							const FVector2d V = HtsXy(J.P) - H.Centre;
							const double D = V.Size();
							if (FMath::Abs(J.P.Z - H.Apex.Z) >= O.LevelDz || FVector2d::Distance(HtsXy(J.P), HtsXy(C.P[Mid])) <= J.R || D < Rc || FVector2d::DotProduct(V, Out2) < CosSector * D) continue;
							H.RoomSameM = FMath::Min(H.RoomSameM, D - J.Full - (Rc + H.HalfM));
						}
			// what the apex already has beyond the plain edge: its widening, or the junction surface it lies on (a sharp turn at a node of the data is a pad)
			H.WidenedM = FMath::Max(Net.Roads[C.RoadIdx[Mid]].ApexExtra(C.P[Mid], HpHalf(Net.Roads[C.RoadIdx[Mid]])), Obs.PadReach(C.P[Mid], H.Centre, Rc + H.HalfM));      // (at the tightest station, where the need is measured)
			if (H.NeedM <= H.WidenedM + 0.1) H.Verdict = EHtsHairpinVerdict::Fits;
			else if (H.NeedM > O.ApexCap(H.Cls)) H.Verdict = EHtsHairpinVerdict::TooTight;
			else if (H.NeedM > H.RoomM - O.WallM || H.NeedM > H.RoomSameM) H.Verdict = EHtsHairpinVerdict::Blocked;
			else H.Verdict = EHtsHairpinVerdict::Widen;
			Out.Add(H);
		}
	}

	/** The last (bTail) or first MaxM metres of a course. */
	void HpTrim(TArray<FVector3d>& P, double MaxM, bool bTail)
	{
		if (bTail) Algo::Reverse(P);
		double S = 0.0;
		int32 Keep = P.Num();
		for (int32 i = 1; i < P.Num(); ++i) { S += FVector2d::Distance(HtsXy(P[i - 1]), HtsXy(P[i])); if (S > MaxM) { Keep = i + 1; break; } }
		P.SetNum(Keep);
		if (bTail) Algo::Reverse(P);
	}
}

const TCHAR* HtsHairpins::VerdictName(EHtsHairpinVerdict V)
{
	switch (V)
	{
	case EHtsHairpinVerdict::Fits: return TEXT("fits");
	case EHtsHairpinVerdict::Widen: return TEXT("widen");
	case EHtsHairpinVerdict::Blocked: return TEXT("blocked");
	default: return TEXT("too_tight");
	}
}

TArray<FHtsHairpin> HtsHairpins::Find(const FHtsRoadNetwork& Net, const FHtsHairpinOptions& O)
{
	using namespace HtsHairpinsImpl;
	TArray<FHtsHairpin> Found;
	if (!(O.SampleM > 0.0) || !(O.WithinM > 0.0) || !(O.WindowM > 0.0)) return Found;
	const FHpObstacles Obs(Net);
	// every truck road on its own
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		if (!HpTruckRoad(R, O)) continue;
		TArray<int32> Ri; Ri.Init(r, R.Pts.Num());
		FHpChain C;
		HpResample(R.Pts, Ri, O.SampleM, C);
		HpFindInChain(Net, C, O, Obs, Found);
	}
	// the turn across a joint of two roads: the end of the one, the start of the other
	const double Span = O.WithinM + O.LegM + 10.0;
	for (const FHtsJunction& J : Net.Junctions)
	{
		if (J.Arms.Num() != 2 || J.bDeadEnd) continue;
		const int32 Ia = Net.FindRoad(J.Arms[0].Uid), Ib = Net.FindRoad(J.Arms[1].Uid);
		if (Ia == INDEX_NONE || Ib == INDEX_NONE || Ia == Ib || !HpTruckRoad(Net.Roads[Ia], O) || !HpTruckRoad(Net.Roads[Ib], O)) continue;
		TArray<FVector3d> Pa = Net.Roads[Ia].Pts, Pb = Net.Roads[Ib].Pts;
		if (J.Arms[0].Side == 0) Algo::Reverse(Pa);    // A runs to the node ...
		if (J.Arms[1].Side == 1) Algo::Reverse(Pb);    // ... B away from it
		HpTrim(Pa, Span, true);
		HpTrim(Pb, Span, false);
		TArray<FVector3d> P = Pa;
		TArray<int32> Ri; Ri.Init(Ia, Pa.Num());
		for (const FVector3d& V : Pb) { if (P.Num() && FVector3d::DistSquared(P.Last(), V) < 1e-6) continue; P.Add(V); Ri.Add(Ib); }
		FHpChain C;
		HpResample(P, Ri, O.SampleM, C);
		HpFindInChain(Net, C, O, Obs, Found);
	}
	// one record per hairpin: the same turn seen on a road and across its joint, the tightest kept
	Found.Sort([](const FHtsHairpin& A, const FHtsHairpin& B) { return A.RadiusM < B.RadiusM; });
	TArray<FHtsHairpin> Out;
	for (const FHtsHairpin& H : Found)
	{
		bool bDup = false;
		for (const FHtsHairpin& K : Out) { if (FVector2d::Distance(HtsXy(K.Apex), HtsXy(H.Apex)) < 0.5 * O.WithinM && FMath::Abs(K.Apex.Z - H.Apex.Z) < 2.0) { bDup = true; break; } }
		if (!bDup) Out.Add(H);
	}
	return Out;
}

int32 HtsHairpins::WidenApexes(FHtsRoadNetwork& Net, const FHtsHairpinOptions& O)
{
	using namespace HtsHairpinsImpl;
	for (FHtsRoad& R : Net.Roads) R.Apexes.Reset();
	const TArray<FHtsHairpin> Found = Find(Net, O);
	// debugging aid: HTS_DEBUG_HAIRPIN=x,y,radius logs every hairpin round that spot and what the stage did with it
	TArray<FString> Dbg;
	FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_DEBUG_HAIRPIN")).ParseIntoArray(Dbg, TEXT(","), true);
	const bool bDbg = Dbg.Num() == 3;
	const FVector2d DbgAt = bDbg ? FVector2d(FCString::Atod(*Dbg[0]), FCString::Atod(*Dbg[1])) : FVector2d::ZeroVector;
	const double DbgR = bDbg ? FCString::Atod(*Dbg[2]) : 0.0;
	constexpr double GridM = 32.0;                                     // the truck roads by cell: the roads through a turn
	TMap<FIntPoint, TArray<int32>> Cells;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		if (!HpTruckRoad(Net.Roads[r], O)) continue;
		for (const FVector3d& P : Net.Roads[r].Pts)
		{
			TArray<int32>& L = Cells.FindOrAdd(FIntPoint(FMath::FloorToInt32(P.X / GridM), FMath::FloorToInt32(P.Y / GridM)));
			if (L.Num() == 0 || L.Last() != r) L.AddUnique(r);
		}
	}
	int32 Widened = 0;
	for (const FHtsHairpin& H : Found)
	{
		if (bDbg && FVector2d::Distance(H.Centre, DbgAt) <= DbgR) UE_LOG(LogHtsWorldGen, Log, TEXT("HAIRPINDBG (%.1f, %.1f, %.1f) road %d class %d radius %.2f: %s, lacks %.2f, widened %.2f, room %.2f, same level %.2f"), H.Apex.X, H.Apex.Y, H.Apex.Z, H.Road, H.Cls, H.RadiusM, VerdictName(H.Verdict), H.NeedM, H.WidenedM, H.RoomM, H.RoomSameM);
		if (H.Verdict == EHtsHairpinVerdict::Fits) continue;                 // (also where a junction surface gives the room)
		if (H.Cls > 3) continue;                                             // village lanes (VIL, 3 m) are not widened: 726 of their 1,040 rb2 hairpins need more than 3 m anyway, and their aprons made most of the new overlaps (rb6: 69 of 115); they stay on N47's list
		const double E = FMath::Min(FMath::Min3(H.NeedM, O.ApexCap(H.Cls), H.RoomM - O.WallM), H.RoomSameM);   // (never over another surface at the same level: it would fight with it)
		if (E < 0.05) continue;                                         // no room at all beside it: the leg has to move (it stays on the list)
		const FVector2d Dir = (HtsXy(H.Apex) - H.Centre).GetSafeNormal();
		if (Dir.IsNearlyZero()) continue;
		FHtsApex A;
		A.X = H.Centre.X; A.Y = H.Centre.Y; A.Z = H.Apex.Z;
		A.OuterR = FMath::Max3(H.RadiusM, FVector2d::Distance(HtsXy(H.Tight), H.Centre), FVector2d::Distance(HtsXy(H.Apex), H.Centre)) + H.HalfM + E + 0.1;   // (+0.1, and the farther of the tightest and the middle station: the turn is no exact circle)
		A.DirX = Dir.X; A.DirY = Dir.Y;
		bool bAny = false;
		TArray<int32> Near;
		const double Look = A.OuterR + 10.0;
		for (int32 gi = FMath::FloorToInt32((A.X - Look) / GridM); gi <= FMath::FloorToInt32((A.X + Look) / GridM); ++gi)
			for (int32 gj = FMath::FloorToInt32((A.Y - Look) / GridM); gj <= FMath::FloorToInt32((A.Y + Look) / GridM); ++gj)
				if (const TArray<int32>* L = Cells.Find(FIntPoint(gi, gj))) for (const int32 r : *L) Near.AddUnique(r);
		for (const int32 r : Near)
		{
			FHtsRoad& R = Net.Roads[r];
			const double Reach = A.OuterR + HpHalf(R);
			bool bNear = false;
			for (const FVector3d& P : R.Pts) { if (FMath::Abs(P.Z - A.Z) <= 2.0 && FVector2d::Distance(HtsXy(P), H.Centre) <= Reach) { bNear = true; break; } }
			if (bNear) { R.Apexes.Add(A); bAny = true; }
		}
		Widened += bAny ? 1 : 0;
		if (bDbg && FVector2d::Distance(H.Centre, DbgAt) <= DbgR) UE_LOG(LogHtsWorldGen, Log, TEXT("HAIRPINDBG widened (%.1f, %.1f) road %d by %.2f m (outer radius %.2f), on a road: %s"), H.Apex.X, H.Apex.Y, H.Road, E, A.OuterR, bAny ? TEXT("yes") : TEXT("no"));
	}
	return Widened;
}

FString HtsHairpins::ToCsv(const TArray<FHtsHairpin>& Hairpins)
{
	FString S = TEXT("x,y,z,road,cls,ref,turn_deg,radius_m,half_m,need_m,widened_m,room_m,leg_gap_m,leg_dz_m,verdict,room_same_m\n");
	for (const FHtsHairpin& H : Hairpins)
	{
		S += FString::Printf(TEXT("%.1f,%.1f,%.1f,%d,%d,%s,%.0f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%s,%.2f\n"), H.Apex.X, H.Apex.Y, H.Apex.Z, H.Road, H.Cls, *H.Ref.Replace(TEXT(","), TEXT(" ")), H.TurnDeg, H.RadiusM, H.HalfM, H.NeedM, H.WidenedM,
			FMath::Min(H.RoomM, 999.0), FMath::Min(H.LegGapM, 999.0), H.LegDzM, VerdictName(H.Verdict), FMath::Min(H.RoomSameM, 999.0));
	}
	return S;
}
