#include "HtsBuildings.h"

#include "HtsBuildingGeom.h"
#include "HtsFurniture.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Async/ParallelFor.h"
#include "HAL/PlatformTime.h"

using namespace HtsBld;

namespace
{
	/** A small deterministic random generator (SplitMix64): the same seed gives the same buildings on every machine. */
	struct FRng
	{
		uint64 State;
		explicit FRng(uint64 Seed) : State(Seed) {}
		uint64 NextU64()
		{
			State += 0x9E3779B97F4A7C15ull;
			uint64 Z = State;
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}
		double Next() { return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0); }   // [0, 1)
		double Range(double A, double B) { return A + (B - A) * Next(); }
		int32 Int(int32 N) { return N <= 1 ? 0 : static_cast<int32>(NextU64() % static_cast<uint64>(N)); }
	};

	/** A segment (or, with both ends equal, a disc) that keeps buildings away: the distance from the rectangle must stay at least Keep. */
	struct FSeg
	{
		double Ax = 0.0, Ay = 0.0, Bx = 0.0, By = 0.0, Keep = 0.0;
		int32 Id = 0;        // road index, river index, ...
		int32 Pt = 0;        // index of the first point of the segment in its road
	};

	class FSegIndex
	{
	public:
		TArray<FSeg> Segs;
		FCsrGrid Grid;
		double MaxKeep = 0.0;
		mutable TArray<uint32> Seen;
		mutable uint32 Tick = 0;

		void Add(double Ax, double Ay, double Bx, double By, double Keep, int32 Id, int32 Pt = 0)
		{
			FSeg S;
			S.Ax = Ax; S.Ay = Ay; S.Bx = Bx; S.By = By; S.Keep = Keep; S.Id = Id; S.Pt = Pt;
			Segs.Add(S);
			MaxKeep = FMath::Max(MaxKeep, Keep);
		}

		void Build(double Origin, double Extent, double CellM)
		{
			Grid.Init(Origin, Extent, CellM);
			for (const FSeg& S : Segs) Grid.Count(FMath::Min(S.Ax, S.Bx), FMath::Min(S.Ay, S.By), FMath::Max(S.Ax, S.Bx), FMath::Max(S.Ay, S.By));
			Grid.Prepare();
			for (int32 I = 0; I < Segs.Num(); ++I)
			{
				const FSeg& S = Segs[I];
				Grid.Put(I, FMath::Min(S.Ax, S.Bx), FMath::Min(S.Ay, S.By), FMath::Max(S.Ax, S.Bx), FMath::Max(S.Ay, S.By));
			}
			Seen.Init(0, Segs.Num());
			Tick = 0;
		}

		void NextTick() const
		{
			if (++Tick == 0) { Seen.Init(0, Segs.Num()); Tick = 1; }
		}

		/** The distance from a point to the nearest segment (centre line) within MaxR, MaxR + 1 when there is none. */
		double NearestDistance(double X, double Y, double MaxR) const
		{
			if (Segs.Num() == 0) return MaxR + 1.0;
			double Best = MaxR + 1.0;
			Grid.ForCells(X - MaxR, Y - MaxR, X + MaxR, Y + MaxR, [&](int32 C)
			{
				for (int32 K = Grid.Start[C]; K < Grid.Start[C + 1]; ++K)
				{
					const FSeg& S = Segs[Grid.Items[K]];
					const double Dx = S.Bx - S.Ax, Dy = S.By - S.Ay;
					const double L2 = Dx * Dx + Dy * Dy;
					const double T = L2 > 1e-12 ? FMath::Clamp(((X - S.Ax) * Dx + (Y - S.Ay) * Dy) / L2, 0.0, 1.0) : 0.0;
					Best = FMath::Min(Best, FMath::Sqrt(FMath::Square(S.Ax + Dx * T - X) + FMath::Square(S.Ay + Dy * T - Y)));
				}
			});
			return Best;
		}

		/** The first segment whose distance to the rectangle is below its Keep, INDEX_NONE when there is none. */
		int32 FirstViolation(const FRect& R, double Extra = 0.0) const
		{
			if (Segs.Num() == 0) return INDEX_NONE;
			NextTick();
			const double Reach = R.Radius() + MaxKeep + FMath::Max(Extra, 0.0);
			int32 Found = INDEX_NONE;
			Grid.ForCells(R.Cx - Reach, R.Cy - Reach, R.Cx + Reach, R.Cy + Reach, [&](int32 C)
			{
				for (int32 K = Grid.Start[C]; K < Grid.Start[C + 1] && Found == INDEX_NONE; ++K)
				{
					const int32 SegId = Grid.Items[K];
					if (Seen[SegId] == Tick) continue;
					Seen[SegId] = Tick;
					const FSeg& S = Segs[SegId];
					if (SegmentRectDistance(R, S.Ax, S.Ay, S.Bx, S.By) < S.Keep + Extra) Found = SegId;
				}
			});
			return Found;
		}
	};

	struct FLakePoly
	{
		double X0 = 0.0, Y0 = 0.0, X1 = 0.0, Y1 = 0.0;
		TArray<FVector2d> Pts;

		bool Contains(double X, double Y) const
		{
			if (X < X0 || X > X1 || Y < Y0 || Y > Y1) return false;
			bool bInside = false;
			for (int32 I = 0, J = Pts.Num() - 1; I < Pts.Num(); J = I++)
			{
				if ((Pts[I].Y > Y) != (Pts[J].Y > Y) && X < (Pts[J].X - Pts[I].X) * (Y - Pts[I].Y) / (Pts[J].Y - Pts[I].Y + 1e-12) + Pts[I].X) bInside = !bInside;
			}
			return bInside;
		}
	};

	/** What the placer keeps a building away from, in spatial indices. */
	struct FWorld
	{
		const FHtsBuildingInputs& In;
		const FHtsBuildingOptions& Opt;
		FSegIndex Roads;          // every road (hosts and obstacles); Keep = edge of the shoulder + the safety gap (more at a bridge or a tunnel)
		FSegIndex Pads;           // junction surfaces as discs
		FSegIndex Water;          // river centre lines (Keep = half width + gap) and lake shores
		FSegIndex Landmarks;
		TArray<FLakePoly> Lakes;
		double Origin = 0.0;
		double Extent = 0.0;

		FWorld(const FHtsBuildingInputs& InInputs, const FHtsBuildingOptions& InOpt) : In(InInputs), Opt(InOpt) {}

		static double RoadHalf(const FHtsRoad& Rd) { return Rd.Width * 0.5 + FHtsRoadClasses::Get(FMath::Clamp(Rd.Cls, 0, 5)).Shoulder; }

		void Build(double InOrigin, double InExtent)
		{
			Origin = InOrigin;
			Extent = InExtent;
			const FHtsRoadNetwork& Net = *In.Net;
			for (int32 Ri = 0; Ri < Net.Roads.Num(); ++Ri)
			{
				const FHtsRoad& Rd = Net.Roads[Ri];
				const bool bStruct = Rd.bBridge || Rd.bTunnel || !Rd.Structure.IsEmpty();
				const double Keep = RoadHalf(Rd) + (bStruct ? Opt.StructureGapM : Opt.RoadGapM);
				for (int32 P = 0; P + 1 < Rd.Pts.Num(); ++P) Roads.Add(Rd.Pts[P].X, Rd.Pts[P].Y, Rd.Pts[P + 1].X, Rd.Pts[P + 1].Y, Keep + FMath::Max(Rd.ApexExtra(Rd.Pts[P], RoadHalf(Rd)), Rd.ApexExtra(Rd.Pts[P + 1], RoadHalf(Rd))), Ri, P);   // (+ a widened hairpin apex)
			}
			for (const FHtsJunction& J : Net.Junctions)
			{
				if (J.Arms.Num() >= 2 || J.bDeadEnd) Pads.Add(J.X, J.Y, J.X, J.Y, J.R + Opt.PadGapM, 0);
			}
			if (In.Water)
			{
				for (int32 Ri = 0; Ri < In.Water->Rivers.Num(); ++Ri)
				{
					const FHtsCarveRiver& Rv = In.Water->Rivers[Ri];
					const double Keep = FMath::Max(Rv.Width, 2.0) * 0.5 + Opt.WaterGapM;
					for (int32 P = 0; P + 1 < Rv.Pts.Num(); ++P) Water.Add(Rv.Pts[P].X, Rv.Pts[P].Y, Rv.Pts[P + 1].X, Rv.Pts[P + 1].Y, Keep, Ri, P);
				}
				for (int32 Li = 0; Li < In.Water->Lakes.Num(); ++Li)
				{
					const FHtsCarveLake& Lk = In.Water->Lakes[Li];
					if (Lk.Pts.Num() < 3) continue;
					FLakePoly Poly;
					Poly.Pts = Lk.Pts;
					Poly.X0 = Poly.Y0 = 1e18; Poly.X1 = Poly.Y1 = -1e18;
					for (const FVector2d& Q : Lk.Pts) { Poly.X0 = FMath::Min(Poly.X0, Q.X); Poly.Y0 = FMath::Min(Poly.Y0, Q.Y); Poly.X1 = FMath::Max(Poly.X1, Q.X); Poly.Y1 = FMath::Max(Poly.Y1, Q.Y); }
					Lakes.Add(MoveTemp(Poly));
					for (int32 P = 0; P < Lk.Pts.Num(); ++P)
					{
						const FVector2d& A = Lk.Pts[P];
						const FVector2d& B = Lk.Pts[(P + 1) % Lk.Pts.Num()];
						Water.Add(A.X, A.Y, B.X, B.Y, Opt.WaterGapM, 1000000 + Li, P);
					}
				}
				for (int32 Mi = 0; Mi < In.Water->Landmarks.Num(); ++Mi)
				{
					const FHtsCarveLandmark& Lm = In.Water->Landmarks[Mi];
					Landmarks.Add(Lm.X, Lm.Y, Lm.X, Lm.Y, Lm.R + Opt.LandmarkGapM, Mi);
				}
			}
			Roads.Build(Origin, Extent, 16.0);
			Pads.Build(Origin, Extent, 32.0);
			Water.Build(Origin, Extent, 32.0);
			Landmarks.Build(Origin, Extent, 32.0);
		}

		bool InWater(const FRect& R, double Extra = 0.0) const
		{
			if (Water.FirstViolation(R, Extra) != INDEX_NONE) return true;
			double Px[5], Py[5];
			R.ToWorld(-R.Hu, -R.Hv, Px[0], Py[0]);
			R.ToWorld(R.Hu, -R.Hv, Px[1], Py[1]);
			R.ToWorld(R.Hu, R.Hv, Px[2], Py[2]);
			R.ToWorld(-R.Hu, R.Hv, Px[3], Py[3]);
			Px[4] = R.Cx; Py[4] = R.Cy;
			for (const FLakePoly& L : Lakes)
			{
				if (R.Cx < L.X0 - 40.0 || R.Cx > L.X1 + 40.0 || R.Cy < L.Y0 - 40.0 || R.Cy > L.Y1 + 40.0) continue;
				for (int32 K = 0; K < 5; ++K) { if (L.Contains(Px[K], Py[K])) return true; }
			}
			return false;
		}
	};

	/** A place on a road: where a building may stand. */
	struct FStation
	{
		double X = 0.0, Y = 0.0;      // on the centre line
		double Tx = 1.0, Ty = 0.0;    // unit tangent
		double Half = 3.0;            // distance from the centre line to the edge of the shoulder
		double Dc = 0.0;              // distance from the centre of the place
		double Key = 0.0;
		int32 Road = 0;               // index in the network
		int32 Cls = 5;
	};

	struct FRecentKits { int32 Last = INDEX_NONE; int32 Prev = INDEX_NONE; };

	struct FReject { int32 Overlap = 0, Road = 0, Pad = 0, Water = 0, Landmark = 0, Slope = 0, Carve = 0, Edge = 0, Couple = 0, Terraced = 0; int32 Tried = 0; };

	class FBuilder
	{
	public:
		FBuilder(const FHtsBuildingInputs& InInputs, const FHtsBuildingOptions& InOpt, FWorld& InWorld, FHtsBuildingResult& InOut)
			: In(InInputs), Opt(InOpt), W(InWorld), Out(InOut)
		{
			for (int32 K = 0; K < In.Kits.Num(); ++K) KindKits[static_cast<int32>(In.Kits[K].Kind)].Add(K);
			RecentTints.SetNum(In.Kits.Num());
			RecentHues.SetNum(In.Kits.Num());
			Limit = W.Origin + W.Extent - Opt.EdgeM;
			Low = W.Origin + Opt.EdgeM;
		}

		TArray<FVector3d> Markets;                         // x, y, radius

		bool InMarket(double X, double Y) const
		{
			for (const FVector3d& M : Markets) { if (FMath::Square(X - M.X) + FMath::Square(Y - M.Y) <= M.Z * M.Z) return true; }
			return false;
		}

		void Gather(const FHtsBuildingPlace& P, const FHtsSettlementSpec& Spec, TArray<FStation>& OutStations)
		{
			OutStations.Reset();
			const FHtsRoadNetwork& Net = *In.Net;
			const double R = Spec.RadiusM;
			W.Roads.NextTick();
			W.Roads.Grid.ForCells(P.X - R, P.Y - R, P.X + R, P.Y + R, [&](int32 C)
			{
				for (int32 K = W.Roads.Grid.Start[C]; K < W.Roads.Grid.Start[C + 1]; ++K)
				{
					const int32 SegId = W.Roads.Grid.Items[K];
					if (W.Roads.Seen[SegId] == W.Roads.Tick) continue;
					W.Roads.Seen[SegId] = W.Roads.Tick;
					const FSeg& Sg = W.Roads.Segs[SegId];
					const FHtsRoad& Rd = Net.Roads[Sg.Id];
					if (Rd.Cls > Spec.MaxClass || Rd.bBridge || Rd.bTunnel || !Rd.Structure.IsEmpty()) continue;
					const double Mx = 0.5 * (Sg.Ax + Sg.Bx), My = 0.5 * (Sg.Ay + Sg.By);
					const double Dc = FMath::Sqrt(FMath::Square(Mx - P.X) + FMath::Square(My - P.Y));
					if (Dc > R) continue;
					const int32 Np = Rd.Pts.Num();
					const FVector3d& Pa = Rd.Pts[FMath::Max(Sg.Pt - 1, 0)];
					const FVector3d& Pb = Rd.Pts[FMath::Min(Sg.Pt + 2, Np - 1)];
					double Tx = Pb.X - Pa.X, Ty = Pb.Y - Pa.Y;
					const double L = FMath::Sqrt(Tx * Tx + Ty * Ty);
					if (L < 1e-6) continue;
					FStation St;
					St.X = Mx; St.Y = My; St.Tx = Tx / L; St.Ty = Ty / L; St.Dc = Dc; St.Road = Sg.Id; St.Cls = Rd.Cls;
					St.Half = FWorld::RoadHalf(Rd);
					OutStations.Add(St);
				}
			});
		}

		int32 ChooseKit(EHtsBuildingKind Kind, bool bPlain, int32 RoadIdx, int32 Side, FRng& Rng)
		{
			const TArray<int32>* Pool = &KindKits[static_cast<int32>(Kind)];
			if (Pool->Num() == 0)
			{
				for (int32 Alt = 0; Alt < 3 && Pool->Num() == 0; ++Alt) Pool = &KindKits[Alt];
				if (Pool->Num() == 0) return INDEX_NONE;
			}
			const FRecentKits* Rec = RecentByRoadSide.Find(RoadIdx * 2 + (Side > 0 ? 1 : 0));
			TArray<double, TInlineAllocator<16>> Weights;
			double Total = 0.0;
			for (const int32 Ki : *Pool)
			{
				double Wt = bPlain ? In.Kits[Ki].WeightPlain : In.Kits[Ki].WeightHill;
				if (Rec && Ki == Rec->Last) Wt *= 0.12;
				else if (Rec && Ki == Rec->Prev) Wt *= 0.45;
				Weights.Add(FMath::Max(Wt, 0.0));
				Total += Weights.Last();
			}
			if (Total <= 0.0) return INDEX_NONE;
			double Pick = Rng.Next() * Total;
			for (int32 I = 0; I < Weights.Num(); ++I)
			{
				Pick -= Weights[I];
				if (Pick <= 0.0) return (*Pool)[I];
			}
			return Pool->Last();
		}

		/** The buildings next to the candidate: overlap (footprint gap below Gap) and the floor height its neighbours force on it. Buildings whose footprints are closer than CoupleDist share ground
		 *  (the landscape is a grid: a footprint reads the vertices round it), so their shelves must have the same height. */
		void Neighbours(const FRect& R, double Gap, double CoupleDist, bool& bOverlap, bool& bConflict, bool& bHave, double& OutZ) const
		{
			bOverlap = bConflict = bHave = false;
			OutZ = 0.0;
			const double Reach = R.Radius() + MaxRadius + FMath::Max(Gap, CoupleDist);
			const int32 I0 = CellOf(R.Cx - Reach), I1 = CellOf(R.Cx + Reach), J0 = CellOf(R.Cy - Reach), J1 = CellOf(R.Cy + Reach);
			for (int32 J = J0; J <= J1; ++J)
			{
				for (int32 I = I0; I <= I1; ++I)
				{
					const TArray<int32>* Cell = Occupied.Find(J * 100003 + I);
					if (!Cell) continue;
					for (const int32 Q : *Cell)
					{
						const FRect& O = Rects[Q];
						const double Reach2 = R.Radius() + O.Radius() + FMath::Max(Gap, CoupleDist);
						if (FMath::Square(O.Cx - R.Cx) + FMath::Square(O.Cy - R.Cy) > Reach2 * Reach2) continue;
						const double G = RectGap(R, O);
						if (G < Gap) { bOverlap = true; return; }
						if (G < CoupleDist && Opt.bTerraces)
						{
							if (!bHave) { OutZ = RectZ[Q]; bHave = true; }
							else if (FMath::Abs(RectZ[Q] - OutZ) > Opt.CoupleZTolM) bConflict = true;
						}
					}
				}
			}
		}

		/** Heights under the footprint on a 7 x 7 lattice (the lattice of the audit): lowest, highest and mean. */
		void SampleGround(const FRect& R, double& OutLo, double& OutHi, double& OutMean) const
		{
			double Lo = 1e18, Hi = -1e18, Sum = 0.0;
			for (int32 Iu = -3; Iu <= 3; ++Iu)
			{
				for (int32 Iv = -3; Iv <= 3; ++Iv)
				{
					double X, Y;
					R.ToWorld(R.Hu * Iu / 3.0, R.Hv * Iv / 3.0, X, Y);
					const double Z = In.Ground->At(X, Y);
					Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z); Sum += Z;
				}
			}
			OutLo = Lo; OutHi = Hi; OutMean = Sum / 49.0;
		}

		/** The road carve may not have changed the ground in the ring round the footprint (Ring metres wide: the shelf and its blend): no cut or fill faces of a road under a terrace. 5 x 5 lattice of the audit. */
		bool CarveRingOk(const FRect& R, double Ring) const
		{
			if (!In.Natural || !In.Natural->IsValid()) return true;
			for (int32 Iu = -2; Iu <= 2; ++Iu)
			{
				for (int32 Iv = -2; Iv <= 2; ++Iv)
				{
					double X, Y;
					R.ToWorld((R.Hu + Ring) * Iu * 0.5, (R.Hv + Ring) * Iv * 0.5, X, Y);
					if (FMath::Abs(In.Ground->At(X, Y) - In.Natural->At(X, Y)) > Opt.MaxCarveM) return false;
				}
			}
			return true;
		}

		void ChooseLook(int32 KitIdx, FRng& Rng, FHtsBuildingInstance& Inst)
		{
			const FHtsBuildingKit& K = In.Kits[KitIdx];
			if (K.Tints.Num() > 0)
			{
				TArray<int32>& Recent = RecentTints[KitIdx];
				int32 Pick = Rng.Int(K.Tints.Num());
				for (int32 Try = 0; Try < 8 && Recent.Contains(Pick); ++Try) Pick = Rng.Int(K.Tints.Num());
				Recent.Add(Pick);
				if (Recent.Num() > 3) Recent.RemoveAt(0);
				Inst.Tint = K.Tints[Pick];
			}
			if (K.HueShifts.Num() > 0)
			{
				TArray<int32>& Recent = RecentHues[KitIdx];
				int32 Pick = Rng.Int(K.HueShifts.Num());
				for (int32 Try = 0; Try < 8 && Recent.Contains(Pick); ++Try) Pick = Rng.Int(K.HueShifts.Num());
				Recent.Add(Pick);
				if (Recent.Num() > 2) Recent.RemoveAt(0);
				Inst.HueShift = K.HueShifts[Pick];
			}
			Inst.Bright = static_cast<float>(Rng.Range(0.93, 1.07));
			Inst.Age = static_cast<float>(FMath::Square(Rng.Next()));
		}

		/** What a candidate is: the kit with its scale and the rules it is judged by. */
		struct FCand
		{
			int32 KitIdx = 0;
			double Sx = 1.0, Sy = 1.0, Sz = 1.0, Hu = 1.0, Hv = 1.0, Yaw = 0.0;
			double Gap = 1.2, CoupleDist = 6.0, BaseExtra = 0.0, MaxCut = 3.0;
			bool bShelf = true;
			int32 RoadIdx = 0, Side = 1, Tier = 1, PlaceIdx = 0;
			double MaxRear = 0.0;                          // > 0: the building must stand within this of a road (row houses)
		};

		/** Judges one spot and sets the building down when it passes. 1 placed, 0 rejected, -1 the spot lies at the edge of the map (the caller stops looking along this line). */
		int32 TryAt(double Cx, double Cy, const FCand& C, FRng& Rng, FReject& Rej)
		{
			const FHtsBuildingKit& K = In.Kits[C.KitIdx];
			const double Radius = FMath::Sqrt(C.Hu * C.Hu + C.Hv * C.Hv);
			++Rej.Tried;
			if (Cx - Radius < Low || Cx + Radius > Limit || Cy - Radius < Low || Cy + Radius > Limit) { ++Rej.Edge; return -1; }
			const FRect R(Cx, Cy, C.Yaw, C.Hu, C.Hv);
			bool bOverlap = false, bConflict = false, bHave = false;
			double NeighbourZ = 0.0;
			Neighbours(R, C.Gap, C.CoupleDist, bOverlap, bConflict, bHave, NeighbourZ);
			if (bOverlap) { ++Rej.Overlap; return 0; }
			if (bConflict) { ++Rej.Couple; return 0; }
			if (W.Roads.FirstViolation(R, C.BaseExtra) != INDEX_NONE) { ++Rej.Road; return 0; }
			if (W.Pads.FirstViolation(R, C.BaseExtra) != INDEX_NONE) { ++Rej.Pad; return 0; }
			if (W.InWater(R, C.BaseExtra)) { ++Rej.Water; return 0; }
			if (W.Landmarks.FirstViolation(R) != INDEX_NONE) { ++Rej.Landmark; return 0; }
			if (C.MaxRear > 0.0 && W.Roads.NearestDistance(Cx, Cy, C.MaxRear) > C.MaxRear) { ++Rej.Road; return 0; }

			// the ground under the footprint: a shelf (flattened ground) or level ground
			double Lo = 0.0, Hi = 0.0, Mean = 0.0;
			SampleGround(R, Lo, Hi, Mean);
			double ShelfZ = Mean, BlendM = 0.0, Ring = 1.0, FloorZ = Lo - Opt.SinkM;
			if (C.bShelf)
			{
				if (bHave) ShelfZ = NeighbourZ;
				const double Delta = FMath::Max(Hi - ShelfZ, ShelfZ - Lo);
				if (Delta > C.MaxCut) { ++Rej.Slope; return 0; }
				BlendM = FMath::Clamp(Delta * 1.2 + Opt.BlendMinM, Opt.BlendMinM, Opt.BlendMaxM);
				// the slope the shelf blends into must keep clear of roads, junction surfaces, water and landmarks too
				if (W.Roads.FirstViolation(R, BlendM) != INDEX_NONE) { ++Rej.Road; return 0; }
				if (W.Pads.FirstViolation(R, BlendM) != INDEX_NONE) { ++Rej.Pad; return 0; }
				if (W.InWater(R, BlendM)) { ++Rej.Water; return 0; }
				if (W.Landmarks.FirstViolation(R, BlendM) != INDEX_NONE) { ++Rej.Landmark; return 0; }
				Ring = Opt.PadM + BlendM;
				FloorZ = ShelfZ - Opt.SinkM;
			}
			else
			{
				if (Hi - Lo > K.MaxRangeM) { ++Rej.Slope; return 0; }
				if (bHave && FMath::Abs(Mean - NeighbourZ) > Opt.CoupleZTolM) { ++Rej.Couple; return 0; }
			}
			if (!CarveRingOk(R, Ring)) { ++Rej.Carve; return 0; }

			FHtsBuildingInstance Inst;
			Inst.Kit = C.KitIdx;
			Inst.Place = C.PlaceIdx;
			Inst.Road = In.Net->Roads[C.RoadIdx].Uid;
			Inst.Tier = C.Tier;
			Inst.X = Cx; Inst.Y = Cy; Inst.Z = FloorZ;
			Inst.bTerrace = C.bShelf; Inst.ShelfZ = C.bShelf ? ShelfZ : Lo; Inst.BlendM = static_cast<float>(BlendM);
			Inst.YawDeg = FMath::UnwindDegrees(FMath::RadiansToDegrees(C.Yaw));
			Inst.Sx = C.Sx; Inst.Sy = C.Sy; Inst.Sz = C.Sz;
			ChooseLook(C.KitIdx, Rng, Inst);
			Out.Instances.Add(Inst);
			if (C.bShelf && FMath::Max(Hi - ShelfZ, ShelfZ - Lo) > 0.25) ++Rej.Terraced;
			const int32 Q = Rects.Add(R);
			RectZ.Add(C.bShelf ? ShelfZ : Mean);
			const int32 I0 = CellOf(Cx - Radius), I1 = CellOf(Cx + Radius), J0 = CellOf(Cy - Radius), J1 = CellOf(Cy + Radius);
			for (int32 J = J0; J <= J1; ++J) { for (int32 I = I0; I <= I1; ++I) Occupied.FindOrAdd(J * 100003 + I).Add(Q); }
			MaxRadius = FMath::Max(MaxRadius, Radius);
			return 1;
		}

		/** The mean fall of the ground within the place (rise over run, on a lattice of 5 x 5 points). */
		double PlaceSlope(const FHtsBuildingPlace& P, double RadiusM) const
		{
			const double Step = FMath::Max(RadiusM * 0.3, 6.0);
			double Sum = 0.0;
			int32 N = 0;
			for (int32 I = -2; I <= 2; ++I)
			{
				for (int32 J = -2; J <= 2; ++J)
				{
					const double X = P.X + I * Step, Y = P.Y + J * Step;
					if (X < Low || X > Limit || Y < Low || Y > Limit) continue;
					const double Gx = (In.Ground->At(X + 3.0, Y) - In.Ground->At(X - 3.0, Y)) / 6.0, Gy = (In.Ground->At(X, Y + 3.0) - In.Ground->At(X, Y - 3.0)) / 6.0;
					Sum += FMath::Sqrt(Gx * Gx + Gy * Gy);
					++N;
				}
			}
			return N > 0 ? Sum / N : 0.0;
		}

		/** A house kit with a smaller footprint than the kit given (a random one of the smaller ones), INDEX_NONE when this is the smallest. */
		int32 SmallerKit(int32 KitIdx, FRng& Rng) const
		{
			const FHtsBuildingKit& K = In.Kits[KitIdx];
			TArray<int32, TInlineAllocator<8>> Small;
			for (const int32 Q : KindKits[static_cast<int32>(EHtsBuildingKind::House)])
			{
				if (Q != KitIdx && In.Kits[Q].HalfY * In.Kits[Q].HalfX < 0.85 * K.HalfY * K.HalfX) Small.Add(Q);
			}
			return Small.Num() == 0 ? INDEX_NONE : Small[Rng.Int(Small.Num())];
		}

		/** The cut limit of a kit at this place: the hills allow deeper shelves (stepped terraces held by walls). */
		double CutLimit(const FHtsBuildingKit& K, bool bPlain) const { return bPlain ? K.MaxCutM : K.MaxCutM * FMath::Max(Opt.HillCutFactor, 1.0); }

		bool TryPlace(const FStation& S, int32 Side, int32 PlaceIdx, const FHtsBuildingPlace& P, const FHtsSettlementSpec& Spec, bool bPlain, bool bHilly, FRng& Rng, FReject& Rej)
		{
			const bool bMain = S.Cls <= 2;
			const bool bMarket = InMarket(S.X, S.Y);
			const double PShop = bMarket ? 0.9 : (bMain ? Spec.ShopShare : 0.04);
			EHtsBuildingKind Kind = EHtsBuildingKind::House;
			if (Rng.Next() < PShop) Kind = Rng.Next() < (bMarket ? 0.28 : 0.2) ? EHtsBuildingKind::Stall : EHtsBuildingKind::Shop;
			const int32 KitIdx = ChooseKit(Kind, bPlain, S.Road, Side, Rng);
			if (KitIdx == INDEX_NONE) return false;
			const FHtsBuildingKit& K = In.Kits[KitIdx];

			FCand C;
			C.KitIdx = KitIdx;
			const double Sc = Rng.Range(K.ScaleMin, K.ScaleMax);
			C.Sx = Sc * (1.0 + K.AspectJitter * (2.0 * Rng.Next() - 1.0));
			C.Sy = Sc * (1.0 + K.AspectJitter * (2.0 * Rng.Next() - 1.0));
			C.Sz = Sc * Rng.Range(0.97, 1.05);
			C.Hu = K.HalfX * C.Sx; C.Hv = K.HalfY * C.Sy;

			// the side of the road, the front of the building looks at the road
			const double Nx = -S.Ty * Side, Ny = S.Tx * Side;
			C.Yaw = FMath::Atan2(Nx, -Ny) + FMath::DegreesToRadians(K.FrontYawDeg + Rng.Range(-Opt.YawJitterDeg, Opt.YawJitterDeg));
			const bool bRow = bMarket && K.Kind != EHtsBuildingKind::House;
			C.Gap = bRow ? Opt.RowGapM : Opt.BuildingGapM;
			const double B0 = Opt.RoadGapM + Rng.Range(K.SetbackMinM, K.SetbackMaxM);
			const double BMax = Opt.RoadGapM + K.SetbackMaxM + K.MaxOffsetM;
			C.bShelf = K.bTerrace && Opt.bTerraces;
			C.CoupleDist = 2.0 * In.Geo.LandscapeQuadM * 1.4143 + 0.3;           // two quad diagonals: a footprint corner reads vertices that far away, so two shelves closer than this share vertices
			C.BaseExtra = C.bShelf ? 0.0 : -(Opt.RoadGapM - Opt.LightRoadGapM);       // a stall stands closer to the road than a house with its shelf
			C.MaxCut = CutLimit(K, !bHilly);
			C.RoadIdx = S.Road; C.Side = Side; C.PlaceIdx = PlaceIdx;
			C.Tier = K.Kind == EHtsBuildingKind::Stall ? 2 : ((bMarket || (bMain && S.Dc < 0.45 * Spec.RadiusM)) ? 0 : 1);

			for (double B = B0; B <= BMax; B += Opt.OffsetStepM)
			{
				const double Dist = S.Half + B + C.Hv;
				const int32 SlopeBefore = Rej.Slope;
				int32 Res = TryAt(S.X + Nx * Dist, S.Y + Ny * Dist, C, Rng, Rej);
				if (Res == 0 && bHilly && Rej.Slope > SlopeBefore && K.Kind == EHtsBuildingKind::House)
				{
					// too steep for this house: a smaller one may fit the same spot (the narrow houses of a hillside)
					const int32 Small = SmallerKit(KitIdx, Rng);
					if (Small != INDEX_NONE)
					{
						FCand C2 = C;
						const FHtsBuildingKit& K2 = In.Kits[Small];
						C2.KitIdx = Small;
						C2.Hu = K2.HalfX * C.Sx; C2.Hv = K2.HalfY * C.Sy;
						C2.MaxCut = CutLimit(K2, !bHilly);
						C2.Yaw = C.Yaw - FMath::DegreesToRadians(K.FrontYawDeg) + FMath::DegreesToRadians(K2.FrontYawDeg);
						C2.bShelf = K2.bTerrace && Opt.bTerraces;
						C2.BaseExtra = C2.bShelf ? 0.0 : -(Opt.RoadGapM - Opt.LightRoadGapM);
						const double Dist2 = S.Half + B + C2.Hv;
						Res = TryAt(S.X + Nx * Dist2, S.Y + Ny * Dist2, C2, Rng, Rej);
						if (Res > 0) { RecentByRoadSide.FindOrAdd(S.Road * 2 + (Side > 0 ? 1 : 0)).Last = Small; return true; }
					}
				}
				if (Res < 0) break;
				if (Res == 0) continue;
				FRecentKits& Rec = RecentByRoadSide.FindOrAdd(S.Road * 2 + (Side > 0 ? 1 : 0));
				Rec.Prev = Rec.Last; Rec.Last = KitIdx;
				return true;
			}
			return false;
		}

		/**
		 * The stepped terraces of a hill town: houses behind and beside the houses along the road, row on row up the slope. Every row stands on a shelf of its own at the height of the ground it is cut into;
		 * the rows keep a gap for steps, stay within MaxRearM of a road and have the front of their parent. Returns the buildings set.
		 */
		int32 FillRows(int32 FirstInst, int32 PlaceIdx, const FHtsSettlementSpec& Spec, bool bPlain, bool bHilly, int32 Missing, FRng& Rng, FReject& Rej)
		{
			(void)Spec;
			int32 Added = 0;
			TArray<int32> Queue, Lvl;
			for (int32 I = FirstInst; I < Out.Instances.Num(); ++I)
			{
				const FHtsBuildingKit& Kp = In.Kits[Out.Instances[I].Kit];
				if (Kp.Kind != EHtsBuildingKind::House) continue;
				Queue.Add(I); Lvl.Add(0);
			}
			for (int32 Q = 0; Q < Queue.Num() && Added < Missing; ++Q)
			{
				const FHtsBuildingInstance Par = Out.Instances[Queue[Q]];
				const FHtsBuildingKit& Kp = In.Kits[Par.Kit];
				double Pcx, Pcy, PAng, Phu, Phv;
				FHtsBuildingAudit::Footprint(Kp, Par, Pcx, Pcy, PAng, Phu, Phv);
				const double Ux = FMath::Cos(PAng), Uy = FMath::Sin(PAng);
				const double Vx = -FMath::Sin(PAng), Vy = FMath::Cos(PAng);           // the front of the parent looks along +v: the rows go the other way
				for (int32 Try = 0; Try < 5 && Added < Missing; ++Try)
				{
					// 0, 1: behind the parent (staggered), 2, 3: beside it, 4: behind again with the other stagger
					const bool bRear = Try == 0 || Try == 1 || Try == 4;
					if (bRear && Lvl[Q] >= Opt.MaxRows) continue;
					const int32 KitIdx = ChooseKit(EHtsBuildingKind::House, bPlain, Par.Road, 1 + (Try & 1), Rng);
					if (KitIdx == INDEX_NONE) break;
					const FHtsBuildingKit& K = In.Kits[KitIdx];
					FCand C;
					C.KitIdx = KitIdx;
					const double Sc = Rng.Range(K.ScaleMin, K.ScaleMax);
					C.Sx = Sc * (1.0 + K.AspectJitter * (2.0 * Rng.Next() - 1.0));
					C.Sy = Sc * (1.0 + K.AspectJitter * (2.0 * Rng.Next() - 1.0));
					C.Sz = Sc * Rng.Range(0.97, 1.05);
					C.Hu = K.HalfX * C.Sx; C.Hv = K.HalfY * C.Sy;
					C.Yaw = PAng - FMath::DegreesToRadians(Kp.FrontYawDeg) + FMath::DegreesToRadians(K.FrontYawDeg + Rng.Range(-Opt.YawJitterDeg, Opt.YawJitterDeg));
					C.Gap = Opt.BuildingGapM;
					C.bShelf = K.bTerrace && Opt.bTerraces;
					C.CoupleDist = 2.0 * In.Geo.LandscapeQuadM * 1.4143 + 0.3;
					C.BaseExtra = C.bShelf ? 0.0 : -(Opt.RoadGapM - Opt.LightRoadGapM);
					C.MaxCut = CutLimit(K, !bHilly);
					C.RoadIdx = In.Net->FindRoad(Par.Road); if (C.RoadIdx < 0) C.RoadIdx = 0;
					C.PlaceIdx = PlaceIdx;
					C.MaxRear = Opt.MaxRearM;
					const int32 NewLvl = bRear ? Lvl[Q] + 1 : Lvl[Q];
					C.Tier = NewLvl >= 2 ? 2 : 1;
					double Cx, Cy;
					if (bRear)
					{
						const double D = Phv + C.Hv + Opt.BuildingGapM + Opt.RowStepM + Rng.Range(0.0, 1.5);
						const double Stagger = (Try == 4 ? -1.0 : 1.0) * Rng.Range(0.0, 0.55) * (Phu + C.Hu);
						Cx = Pcx - Vx * D + Ux * Stagger; Cy = Pcy - Vy * D + Uy * Stagger;
					}
					else
					{
						const double Sg = Try == 2 ? 1.0 : -1.0;
						const double D = Phu + C.Hu + Opt.BuildingGapM + Rng.Range(0.0, 1.2);
						Cx = Pcx + Sg * Ux * D; Cy = Pcy + Sg * Uy * D;
					}
					const int32 First = Out.Instances.Num();
					const int32 SlopeBefore = Rej.Slope;
					int32 Res = TryAt(Cx, Cy, C, Rng, Rej);
					if (Res == 0 && Rej.Slope > SlopeBefore)
					{
						const int32 Small = SmallerKit(KitIdx, Rng);
						if (Small != INDEX_NONE)
						{
							const FHtsBuildingKit& K2 = In.Kits[Small];
							C.KitIdx = Small; C.Hu = K2.HalfX * C.Sx; C.Hv = K2.HalfY * C.Sy; C.MaxCut = CutLimit(K2, !bHilly);
							C.Yaw = C.Yaw - FMath::DegreesToRadians(K.FrontYawDeg) + FMath::DegreesToRadians(K2.FrontYawDeg);
							C.bShelf = K2.bTerrace && Opt.bTerraces;
							Res = TryAt(Cx, Cy, C, Rng, Rej);
						}
					}
					if (Res > 0)
					{
						++Added;
						Queue.Add(First); Lvl.Add(NewLvl);
					}
				}
			}
			return Added;
		}

		/**
		 * Stone retaining walls along the shelves: where the ground beside a shelf is higher than the shelf (a cut: the wall holds the hill back, its face looks at the building) or lower (a fill: the wall holds
		 * the platform up, its face looks down the slope). One wall per run of samples along a side of the shelf; samples near another building's shelf, a road, water or the edge of the map are left out.
		 */
		TSet<int32> HillyPlaces;                           // the places that got the hill rules (their shelves get walls)

		void BuildWalls(FHtsMeshCells& Walls)
		{
			if (!Out.FinalGround.IsValid()) return;
			const FHtsHeightField& Orig = *In.Ground;
			uint32 Seed = static_cast<uint32>(Opt.Seed) * 2654435761u;
			const double Off = Opt.PadM + 0.15;
			const FRect* Dummy = nullptr; (void)Dummy;
			for (int32 Bi = 0; Bi < Out.Instances.Num(); ++Bi)
			{
				const FHtsBuildingInstance& B = Out.Instances[Bi];
				if (!B.bTerrace || !Rects.IsValidIndex(Bi) || !HillyPlaces.Contains(B.Place)) continue;
				const FRect& R = Rects[Bi];
				// the four sides of the rectangle grown by Off; side k runs from corner k to corner k + 1, the outward normal is n
				const double Hu = R.Hu + Off, Hv = R.Hv + Off;
				const double Cu[4][2] = { { -Hu, -Hv }, { Hu, -Hv }, { Hu, Hv }, { -Hu, Hv } };
				const double Nu[4][2] = { { 0.0, -1.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, { -1.0, 0.0 } };
				for (int32 Side = 0; Side < 4; ++Side)
				{
					const double Len = FMath::Sqrt(FMath::Square(Cu[(Side + 1) % 4][0] - Cu[Side][0]) + FMath::Square(Cu[(Side + 1) % 4][1] - Cu[Side][1]));
					const int32 N = FMath::Max(2, FMath::CeilToInt(Len / 2.0));
					double Nwx, Nwy;
					{
						// outward normal in the world
						const double Nx = Nu[Side][0] * R.Ca - Nu[Side][1] * R.Sa, Ny = Nu[Side][0] * R.Sa + Nu[Side][1] * R.Ca;
						Nwx = Nx; Nwy = Ny;
					}
					int32 RunKind = 0;                             // 0 none, 1 cut, 2 fill
					TArray<FVector3d> Foot;
					TArray<FVector2d> Nrm;
					TArray<double> Hs;
					auto Flush = [&]()
					{
						if (RunKind != 0 && Foot.Num() >= 3)
						{
							const double RunLen = FVector2d::Distance(FVector2d(Foot[0].X, Foot[0].Y), FVector2d(Foot.Last().X, Foot.Last().Y));
							if (RunLen >= 3.0)
							{
								Out.Stats.WallM += RunLen;
								++Out.Stats.WallRuns;
								// the ground under a straight wall changes slowly: keep only the points where the foot or the top leaves the straight line by more than 15 cm (the walls were 4.2 M triangles)
								{
									const int32 Np = Foot.Num();
									TArray<int32> Keep;
									Keep.Add(0);
									int32 Anchor = 0;
									for (int32 End = 2; End < Np; ++End)
									{
										bool bFits = true;
										for (int32 Kk = Anchor + 1; Kk < End && bFits; ++Kk)
										{
											const double F = static_cast<double>(Kk - Anchor) / (End - Anchor);
											const double T0 = Foot[Anchor].Z + Hs[Anchor], T1 = Foot[End].Z + Hs[End];
											if (FMath::Abs(Foot[Kk].Z - FMath::Lerp(Foot[Anchor].Z, Foot[End].Z, F)) > 0.15 || FMath::Abs(Foot[Kk].Z + Hs[Kk] - FMath::Lerp(T0, T1, F)) > 0.15) bFits = false;
										}
										if (!bFits) { Keep.Add(End - 1); Anchor = End - 1; }
									}
									Keep.Add(Np - 1);
									if (Keep.Num() < Np)
									{
										TArray<FVector3d> F2; TArray<FVector2d> N2; TArray<double> H2;
										for (const int32 Kp : Keep) { F2.Add(Foot[Kp]); N2.Add(Nrm[Kp]); H2.Add(Hs[Kp]); }
										Foot = MoveTemp(F2); Nrm = MoveTemp(N2); Hs = MoveTemp(H2);
									}
								}
								FHtsFurniture::AddWall(Walls, Foot, Nrm, Hs, 0.55, Seed + static_cast<uint32>(Bi) * 7919u + static_cast<uint32>(Side));
							}
						}
						RunKind = 0; Foot.Reset(); Nrm.Reset(); Hs.Reset();
					};
					for (int32 K = 0; K <= N; ++K)
					{
						const double T = static_cast<double>(K) / N;
						const double U = FMath::Lerp(Cu[Side][0], Cu[(Side + 1) % 4][0], T), V = FMath::Lerp(Cu[Side][1], Cu[(Side + 1) % 4][1], T);
						double Px, Py;
						R.ToWorld(U, V, Px, Py);
						const FRect Tiny(Px, Py, 0.0, 0.3, 0.3);
						bool bOk = W.Roads.FirstViolation(Tiny, 0.4) == INDEX_NONE && W.Pads.FirstViolation(Tiny, 0.4) == INDEX_NONE && !W.InWater(Tiny, 0.4) && W.Landmarks.FirstViolation(Tiny) == INDEX_NONE
							&& Px > Low + 2.0 && Px < Limit - 2.0 && Py > Low + 2.0 && Py < Limit - 2.0;
						if (bOk)
						{
							// not inside the shelf of another building
							const int32 I0 = CellOf(Px - 12.0), I1 = CellOf(Px + 12.0), J0 = CellOf(Py - 12.0), J1 = CellOf(Py + 12.0);
							for (int32 J = J0; J <= J1 && bOk; ++J) for (int32 I = I0; I <= I1 && bOk; ++I)
							{
								const TArray<int32>* Cell = Occupied.Find(J * 100003 + I);
								if (!Cell) continue;
								for (const int32 Q : *Cell) { if (Q != Bi && PointRectDistance(Rects[Q], Px, Py) < Opt.PadM + 0.4) { bOk = false; break; } }
							}
						}
						int32 Kind = 0;
						double H = 0.0, FootZ = 0.0;
						if (bOk)
						{
							const double Dz = Orig.At(Px + Nwx * 1.4, Py + Nwy * 1.4) - B.ShelfZ;
							if (Dz >= Opt.WallMinM) { Kind = 1; FootZ = B.ShelfZ - 0.02; H = FMath::Min(Dz, Opt.WallMaxM); }
							else if (Dz <= -Opt.WallMinM)
							{
								Kind = 2;
								FootZ = FMath::Max(Orig.At(Px + Nwx * 0.9, Py + Nwy * 0.9), B.ShelfZ - Opt.WallMaxM);
								H = B.ShelfZ + 0.1 - FootZ;
							}
						}
						if (Kind != RunKind) Flush();
						if (Kind == 0) continue;
						RunKind = Kind;
						Foot.Add(FVector3d(Px, Py, FootZ));
						// the mass of a cut wall lies behind the face, uphill (outward); of a fill wall under the platform (inward)
						Nrm.Add(Kind == 1 ? FVector2d(Nwx, Nwy) : FVector2d(-Nwx, -Nwy));
						Hs.Add(FMath::Max(H, 0.4));
					}
					Flush();
				}
			}
		}

	private:
		int32 CellOf(double V) const { return FMath::FloorToInt((V - W.Origin) / 16.0); }

		const FHtsBuildingInputs& In;
		const FHtsBuildingOptions& Opt;
		FWorld& W;
		FHtsBuildingResult& Out;
		TArray<int32> KindKits[3];
		TArray<TArray<int32>> RecentTints;
		TArray<TArray<int32>> RecentHues;
		TMap<int32, FRecentKits> RecentByRoadSide;
		TArray<FRect> Rects;
		TArray<double> RectZ;                              // the shelf height of every placed building (level ground: its mean height)
		TMap<int32, TArray<int32>> Occupied;
		double MaxRadius = 0.0;
		double Limit = 0.0, Low = 0.0;
	};

	/** Flattens a shelf under every building with a terrace: the ground within PadM of the footprint takes the shelf height, then blends back to the original over BlendM. Every vertex belongs to the nearest
	 *  building (distance to its footprint), so neighbours never fight over a vertex and the result does not depend on the order of the buildings. Vertices are written tile by tile in parallel. */
	void ApplyTerraces(const FHtsBuildingInputs& In, const FHtsBuildingOptions& Opt, FHtsBuildingResult& Out)
	{
		struct FShelf { double Cx, Cy, Ca, Sa, Hu, Hv, Z, Pad, Blend; };
		TArray<FShelf> Shelves;
		for (const FHtsBuildingInstance& B : Out.Instances)
		{
			if (!B.bTerrace) continue;
			const FHtsBuildingKit& K = In.Kits[B.Kit];
			FShelf Sh;
			const double Ang = FMath::DegreesToRadians(B.YawDeg);
			Sh.Cx = B.X; Sh.Cy = B.Y; Sh.Ca = FMath::Cos(Ang); Sh.Sa = FMath::Sin(Ang);
			Sh.Hu = K.HalfX * B.Sx; Sh.Hv = K.HalfY * B.Sy; Sh.Z = B.ShelfZ; Sh.Pad = Opt.PadM; Sh.Blend = FMath::Max(static_cast<double>(B.BlendM), 0.05);
			Shelves.Add(Sh);
		}
		if (Shelves.Num() == 0) return;
		const int32 N = In.Geo.LandscapeVerts;
		const double Quad = In.Geo.LandscapeQuadM, Corner = In.Geo.LandscapeCornerM();
		TArray<float> Final = In.Ground->Raw();
		constexpr int32 Tile = 64;
		const int32 Tiles = (N + Tile - 1) / Tile;
		TMap<int32, TArray<int32>> ByTile;
		for (int32 K = 0; K < Shelves.Num(); ++K)
		{
			const FShelf& Sh = Shelves[K];
			const double Rad = FMath::Sqrt(Sh.Hu * Sh.Hu + Sh.Hv * Sh.Hv) + Sh.Pad + Sh.Blend + Quad;
			const int32 I0 = FMath::Clamp(FMath::FloorToInt((Sh.Cx - Rad - Corner) / Quad / Tile), 0, Tiles - 1), I1 = FMath::Clamp(FMath::FloorToInt((Sh.Cx + Rad - Corner) / Quad / Tile), 0, Tiles - 1);
			const int32 J0 = FMath::Clamp(FMath::FloorToInt((Sh.Cy - Rad - Corner) / Quad / Tile), 0, Tiles - 1), J1 = FMath::Clamp(FMath::FloorToInt((Sh.Cy + Rad - Corner) / Quad / Tile), 0, Tiles - 1);
			for (int32 J = J0; J <= J1; ++J) { for (int32 I = I0; I <= I1; ++I) ByTile.FindOrAdd(J * Tiles + I).Add(K); }
		}
		TArray<int32> Keys;
		ByTile.GetKeys(Keys);
		Keys.Sort();
		const FHtsHeightField& Orig = *In.Ground;
		ParallelFor(Keys.Num(), [&](int32 Ti)
		{
			const int32 Key = Keys[Ti];
			const int32 Ti0 = (Key % Tiles) * Tile, Tj0 = (Key / Tiles) * Tile;
			const int32 Ti1 = FMath::Min(Ti0 + Tile, N), Tj1 = FMath::Min(Tj0 + Tile, N);
			const int32 W = Ti1 - Ti0, H = Tj1 - Tj0;
			TArray<float> BestD;
			TArray<int32> BestK;
			BestD.Init(1e9f, W * H);
			BestK.Init(-1, W * H);
			for (const int32 K : ByTile[Key])
			{
				const FShelf& Sh = Shelves[K];
				const double Rad = FMath::Sqrt(Sh.Hu * Sh.Hu + Sh.Hv * Sh.Hv) + Sh.Pad + Sh.Blend + Quad;
				const int32 Vi0 = FMath::Max(Ti0, FMath::FloorToInt((Sh.Cx - Rad - Corner) / Quad)), Vi1 = FMath::Min(Ti1 - 1, FMath::CeilToInt((Sh.Cx + Rad - Corner) / Quad));
				const int32 Vj0 = FMath::Max(Tj0, FMath::FloorToInt((Sh.Cy - Rad - Corner) / Quad)), Vj1 = FMath::Min(Tj1 - 1, FMath::CeilToInt((Sh.Cy + Rad - Corner) / Quad));
				for (int32 Vj = Vj0; Vj <= Vj1; ++Vj)
				{
					for (int32 Vi = Vi0; Vi <= Vi1; ++Vi)
					{
						const double X = Corner + Vi * Quad - Sh.Cx, Y = Corner + Vj * Quad - Sh.Cy;
						const double U = X * Sh.Ca + Y * Sh.Sa, V = -X * Sh.Sa + Y * Sh.Ca;
						const double D = PointBoxDistance(U, V, Sh.Hu, Sh.Hv);
						if (D > Sh.Pad + Sh.Blend) continue;
						const int32 L = (Vj - Tj0) * W + (Vi - Ti0);
						if (D < BestD[L]) { BestD[L] = static_cast<float>(D); BestK[L] = K; }
					}
				}
			}
			for (int32 Lj = 0; Lj < H; ++Lj)
			{
				for (int32 Li = 0; Li < W; ++Li)
				{
					const int32 L = Lj * W + Li;
					if (BestK[L] < 0) continue;
					const FShelf& Sh = Shelves[BestK[L]];
					const double D = BestD[L];
					double Wt = 1.0;
					if (D > Sh.Pad) { const double T = FMath::Clamp((D - Sh.Pad) / Sh.Blend, 0.0, 1.0); Wt = 1.0 - T * T * (3.0 - 2.0 * T); }
					const int64 Idx = static_cast<int64>(Tj0 + Lj) * N + (Ti0 + Li);
					Final[Idx] = static_cast<float>(Orig.Raw()[Idx] * (1.0 - Wt) + Sh.Z * Wt);
				}
			}
		});
		Out.FinalGround = MakeShared<FHtsHeightField>(In.Geo, MoveTemp(Final));
		UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: %d shelves flattened in %d tiles"), Shelves.Num(), Keys.Num());
	}

	int32 WantOf(const FHtsBuildingPlace& P, const FHtsSettlementSpec& Spec, const FHtsBuildingOptions& Opt)
	{
		double Want = Spec.MinBuildings;
		const double Span = Spec.MaxBuildings - Spec.MinBuildings;
		if (P.Population > 0) Want = Spec.MinBuildings + Span * FMath::Clamp(FMath::LogX(10.0, static_cast<double>(FMath::Max(P.Population, 100))) / 5.5 - 0.35, 0.0, 1.0);
		if (P.OsmBuildings > 0) Want = FMath::Max(Want, Spec.MinBuildings + Span * FMath::Clamp(static_cast<double>(P.OsmBuildings) / FMath::Max(Spec.OsmFull, 1), 0.0, 1.0));
		return FMath::Clamp(FMath::RoundToInt(Want * Opt.Density), 1, Opt.MaxPerPlace);
	}
}

bool FHtsBuildingPlacer::Place(const FHtsBuildingInputs& In, const FHtsBuildingOptions& Opt, FHtsBuildingResult& Out, FString& OutError, TFunction<bool(double)> Progress)
{
	const double T0 = FPlatformTime::Seconds();
	Out = FHtsBuildingResult();
	if (!In.Net) { OutError = TEXT("buildings: no road network"); return false; }
	if (!In.Ground || !In.Ground->IsValid()) { OutError = TEXT("buildings: no ground"); return false; }
	if (In.Kits.Num() == 0) { OutError = TEXT("buildings: no kits"); return false; }

	FWorld W(In, Opt);
	W.Build(In.Geo.LandscapeCornerM(), In.Geo.LandscapeExtentM());
	FBuilder B(In, Opt, W, Out);
	FHtsBuildingStats& St = Out.Stats;
	St.PerKit.Init(0, In.Kits.Num());

	// market zones: the centres of towns and cities and the marketplaces of OpenStreetMap
	for (const FHtsBuildingPlace& P : In.Places)
	{
		const FHtsSettlementSpec* Spec = Opt.Settlement.Find(P.Type);
		if (Spec && Spec->MarketRadiusM > 0.0) B.Markets.Add(FVector3d(P.X, P.Y, Spec->MarketRadiusM));
	}
	for (const FHtsBuildingPoi& Poi : In.Pois)
	{
		if (Poi.Kind == TEXT("marketplace")) B.Markets.Add(FVector3d(Poi.X, Poi.Y, 30.0));
	}
	St.Markets = B.Markets.Num();

	TArray<int32> Order;
	for (int32 I = 0; I < In.Places.Num(); ++I) { if (Opt.Settlement.Contains(In.Places[I].Type)) Order.Add(I); }
	Order.Sort([&In](int32 A, int32 C)
	{
		const FHtsBuildingPlace& Pa = In.Places[A];
		const FHtsBuildingPlace& Pc = In.Places[C];
		if (Pa.Importance != Pc.Importance) return Pa.Importance < Pc.Importance;
		if (Pa.Population != Pc.Population) return Pa.Population > Pc.Population;
		return Pa.Id < Pc.Id;
	});

	int32 Notes = 0;
	TArray<FStation> Stations;
	for (int32 Oi = 0; Oi < Order.Num(); ++Oi)
	{
		if (Progress && (Oi % 200) == 0 && !Progress(static_cast<double>(Oi) / FMath::Max(Order.Num(), 1)))
		{
			OutError = TEXT("cancelled");
			return false;
		}
		const int32 Pi = Order[Oi];
		const FHtsBuildingPlace& P = In.Places[Pi];
		const FHtsSettlementSpec& Spec = *Opt.Settlement.Find(P.Type);
		++St.Places;
		FRng Rng(static_cast<uint64>(Opt.Seed) * 0x9E3779B97F4A7C15ull ^ (static_cast<uint64>(GetTypeHash(P.Id)) << 21) ^ static_cast<uint64>(Pi));
		B.Gather(P, Spec, Stations);
		if (Stations.Num() == 0)
		{
			if (P.Importance <= 3 && Notes < 400) { Out.Quality.Add(TEXT("building_noroad"), 0, FVector3d(P.X, P.Y, P.Z), TEXT("buildings"), FString::Printf(TEXT("%s (%s): no road within %.0f m, no buildings"), *P.Name, *P.Type, Spec.RadiusM)); ++Notes; }
			continue;
		}
		++St.PlacesWithRoad;
		const bool bPlain = P.Z * 10.0 < Opt.PlainAltitudeM;
		const bool bHilly = !bPlain || B.PlaceSlope(P, Spec.RadiusM) >= Opt.HillSlope;
		if (bHilly) B.HillyPlaces.Add(Pi);
		const int32 Want = FMath::Min(Opt.MaxPerPlace, FMath::RoundToInt(WantOf(P, Spec, Opt) * (bHilly ? FMath::Max(Opt.HillBoost, 0.1) : 1.0)));
		St.Wanted += Want;
		for (FStation& S : Stations) S.Key = S.Dc * Rng.Range(0.75, 1.3);
		Stations.Sort([](const FStation& A, const FStation& C) { return A.Key < C.Key; });
		FReject Rej;
		int32 Placed = 0;
		const int32 FirstInst = Out.Instances.Num();
		for (const FStation& S : Stations)
		{
			if (Placed >= Want) break;
			const int32 First = Rng.Int(2) ? 1 : -1;
			for (int32 Pass = 0; Pass < 2 && Placed < Want; ++Pass)
			{
				if (B.TryPlace(S, Pass == 0 ? First : -First, Pi, P, Spec, bPlain, bHilly, Rng, Rej)) ++Placed;
			}
		}
		if (bHilly && Opt.bRows && Opt.bTerraces && Placed < Want)
		{
			const int32 Rows = B.FillRows(FirstInst, Pi, Spec, bPlain, bHilly, Want - Placed, Rng, Rej);
			Placed += Rows;
			St.Rows += Rows;
		}
		St.Candidates += Rej.Tried;
		St.RejOverlap += Rej.Overlap; St.RejRoad += Rej.Road; St.RejPad += Rej.Pad; St.RejWater += Rej.Water; St.RejLandmark += Rej.Landmark; St.RejSlope += Rej.Slope; St.RejCarve += Rej.Carve; St.RejEdge += Rej.Edge; St.RejCouple += Rej.Couple; St.Terraced += Rej.Terraced;
		St.Placed += Placed;
		if (Placed > 0) ++St.PlacesWithBuildings;
		if (Placed * 2 < Want)
		{
			++St.PlacesShort;
			if ((P.Importance <= 3 || P.Population > 0) && Notes < 400)
			{
				Out.Quality.Add(TEXT("building_short"), 0, FVector3d(P.X, P.Y, P.Z), TEXT("buildings"),
					FString::Printf(TEXT("%s (%s): %d of %d buildings; %d spots tried, rejected: %d overlap, %d road, %d junction surface, %d water, %d landmark, %d too steep, %d on a carve face"),
						*P.Name, *P.Type, Placed, Want, Rej.Tried, Rej.Overlap, Rej.Road, Rej.Pad, Rej.Water, Rej.Landmark, Rej.Slope, Rej.Carve), static_cast<double>(Want - Placed));
				++Notes;
			}
		}
	}
	for (const FHtsBuildingInstance& I : Out.Instances) { if (St.PerKit.IsValidIndex(I.Kit)) ++St.PerKit[I.Kit]; }
	if (Opt.bTerraces) ApplyTerraces(In, Opt, Out);
	if (Opt.bTerraces && Opt.bWalls)
	{
		Out.Walls = MakeShared<FHtsMeshCells>(In.Geo);
		B.BuildWalls(*Out.Walls);
		if (Out.Walls->TriangleCount() == 0) Out.Walls.Reset();
	}
	St.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: %s"), *St.ToString());
	return true;
}
