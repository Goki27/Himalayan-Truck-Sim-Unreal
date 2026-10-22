#include "HtsRoadAudit.h"

#include "Async/ParallelFor.h"
#include "CompGeom/PolygonTriangulation.h"
#include "HtsMath.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"

namespace
{
	bool IsSurfaceSlot(int32 Slot)
	{
		return Slot <= HtsSlots::TRK || Slot == HtsSlots::Junction || (Slot >= HtsSlots::JunctionNH && Slot <= HtsSlots::JunctionTRK);
	}

	/** Class (0 best) of a surface slot. */
	int32 SlotClass(int32 Slot)
	{
		if (Slot <= HtsSlots::TRK) return Slot;
		if (Slot == HtsSlots::Junction) return 0;
		return Slot - HtsSlots::JunctionNH;
	}

	/** Who keeps the ground where two surfaces cover it: strips before junction surfaces, then the better class. */
	int32 SlotPriority(int32 Slot)
	{
		const int32 Base = Slot <= HtsSlots::TRK ? 100 : 0;
		return Base + (10 - SlotClass(Slot));
	}

	uint64 EdgeKey(int32 A, int32 B) { return (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B)); }

	uint64 CellKey(int32 Cx, int32 Cy) { return (static_cast<uint64>(static_cast<uint32>(Cx + 200000)) << 32) | static_cast<uint32>(Cy + 200000); }

	double Cross2(const FVector2d& A, const FVector2d& B) { return A.X * B.Y - A.Y * B.X; }

	struct FEdgeRec
	{
		int32 Third = -1;
		int32 Tri = -1;
		uint8 Count = 0;
		uint8 Dirs = 0;           // bit 0: first triangle runs the edge from the smaller to the larger vertex id, bit 1: the second
	};

	struct FBEdge
	{
		int32 A = 0, B = 0;
		int32 Tri = -1;
		FVector2d N = FVector2d::ZeroVector;      // outward normal (away from the triangle that owns the edge)
	};

	struct FGridEntry
	{
		uint64 Key = 0;
		int32 Idx = 0;
	};

	/** Compressed grid: entries sorted by cell key; lookups by binary search. */
	struct FGrid
	{
		TArray<FGridEntry> E;
		void Sort() { E.Sort([](const FGridEntry& A, const FGridEntry& B) { return A.Key < B.Key || (A.Key == B.Key && A.Idx < B.Idx); }); }
		bool Range(uint64 Key, int32& OutBegin, int32& OutEnd) const
		{
			int32 Lo = 0, Hi = E.Num();
			while (Lo < Hi) { const int32 M = (Lo + Hi) / 2; if (E[M].Key < Key) Lo = M + 1; else Hi = M; }
			OutBegin = Lo;
			while (Lo < E.Num() && E[Lo].Key == Key) ++Lo;
			OutEnd = Lo;
			return OutEnd > OutBegin;
		}
	};

	/** The road surface of all cells, vertices welded by position. */
	struct FSurf
	{
		TArray<FVector3d> Pos;
		TArray<FColor> Col;
		TArray<FVector2f> Uv;
		TArray<FIntVector> Tri;
		TArray<FIntPoint> TriCell;
		TArray<int32> TriSlot;
		TArray<int32> TriNum;                    // triangle number inside TrisBySlot[slot] of its cell
		TArray<FIntVector> TriLocal;             // the three vertex indices inside the cell (attributes)

		void Build(const FHtsMeshCells& Cells)
		{
			TMap<FIntVector, int32> Weld;
			for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : Cells.All())
			{
				const FHtsMeshCells::FCell& C = CP.Value;
				TArray<int32> Map;
				Map.Init(-1, C.P.Num());
				for (const TPair<int32, TArray<int32>>& SP : C.TrisBySlot)
				{
					if (!IsSurfaceSlot(SP.Key)) continue;
					for (int32 i = 0; i + 2 < SP.Value.Num(); i += 3)
					{
						int32 Id[3];
						for (int32 k = 0; k < 3; ++k)
						{
							const int32 V = SP.Value[i + k];
							if (Map[V] < 0)
							{
								const FVector3d& P = C.P[V];
								const FIntVector Key(FMath::RoundToInt(P.X * 1e4), FMath::RoundToInt(P.Y * 1e4), FMath::RoundToInt(P.Z * 1e3));
								int32* Found = Weld.Find(Key);
								if (Found) Map[V] = *Found;
								else { Map[V] = Pos.Num(); Weld.Add(Key, Pos.Num()); Pos.Add(P); Col.Add(C.C[V]); Uv.Add(C.UV[V]); }
							}
							Id[k] = Map[V];
						}
						if (Id[0] == Id[1] || Id[1] == Id[2] || Id[0] == Id[2]) continue;
						Tri.Add(FIntVector(Id[0], Id[1], Id[2]));
						TriCell.Add(CP.Key);
						TriSlot.Add(SP.Key);
						TriNum.Add(i / 3);
						TriLocal.Add(FIntVector(SP.Value[i], SP.Value[i + 1], SP.Value[i + 2]));
					}
				}
			}
		}
	};

	/** Outline edges (one triangle); also reports non-manifold edges and triangles that run an edge the same way as their neighbour. */
	void BuildBoundary(const FSurf& S, TArray<FBEdge>& B, double& OutlineM, TFunctionRef<void(const TCHAR*, const FVector3d&, double, double)> Emit)
	{
		const int32 NT = S.Tri.Num();
		TMap<uint64, FEdgeRec> Edges;
		Edges.Reserve(NT * 3 / 2 + 16);
		for (int32 t = 0; t < NT; ++t)
		{
			const int32 V[3] = { S.Tri[t].X, S.Tri[t].Y, S.Tri[t].Z };
			for (int32 e = 0; e < 3; ++e)
			{
				const int32 A = V[e], Bv = V[(e + 1) % 3];
				FEdgeRec& R = Edges.FindOrAdd(EdgeKey(A, Bv));
				const uint8 Dir = A < Bv ? 1 : 0;
				if (R.Count == 0) { R.Third = V[(e + 2) % 3]; R.Tri = t; R.Dirs = Dir; }
				else if (R.Count == 1) R.Dirs |= static_cast<uint8>(Dir << 1);
				if (R.Count < 255) ++R.Count;
			}
		}
		B.Reset();
		OutlineM = 0.0;
		for (const TPair<uint64, FEdgeRec>& KV : Edges)
		{
			const int32 A = static_cast<int32>(KV.Key >> 32), Bv = static_cast<int32>(KV.Key & 0xFFFFFFFFu);
			const FEdgeRec& R = KV.Value;
			if (R.Count == 1)
			{
				FBEdge E;
				E.A = A; E.B = Bv; E.Tri = R.Tri;
				const FVector2d D = HtsXy(S.Pos[Bv]) - HtsXy(S.Pos[A]);
				const double L = D.Size();
				if (L < 1e-6) continue;
				FVector2d N(D.Y / L, -D.X / L);
				if (FVector2d::DotProduct(N, HtsXy(S.Pos[R.Third]) - HtsXy(S.Pos[A])) > 0.0) N = -N;
				E.N = N;
				B.Add(E);
				OutlineM += L;
			}
			else if (R.Count > 2) Emit(TEXT("nonmanifold"), 0.5 * (S.Pos[A] + S.Pos[Bv]), (HtsXy(S.Pos[Bv]) - HtsXy(S.Pos[A])).Size(), R.Count);
			else if (R.Count == 2 && ((R.Dirs & 1) == ((R.Dirs >> 1) & 1))) Emit(TEXT("flip"), 0.5 * (S.Pos[A] + S.Pos[Bv]), (HtsXy(S.Pos[Bv]) - HtsXy(S.Pos[A])).Size(), 0.0);
		}
	}

	/** Two outline edges that face each other across a narrow gap (or a seam that was never welded). */
	struct FFacing
	{
		int32 E = 0, F = 0;
		double Sep = 0.0, Dz = 0.0;
		FVector3d PE0, PE1, PF0, PF1;             // the overlapped stretch on both edges
		double Le0 = 0.0, Le1 = 0.0, Lf0 = 0.0, Lf1 = 0.0;      // the same stretch as distances along edge E and edge F
	};

	void FindFacing(const FSurf& S, const TArray<FBEdge>& B, double GapMax, TArray<FFacing>& Out)
	{
		const int32 NB = B.Num();
		const double Cell = 2.0;
		FGrid Grid;
		Grid.E.Reserve(NB * 3);
		for (int32 i = 0; i < NB; ++i)
		{
			const FVector2d P = HtsXy(S.Pos[B[i].A]), Q = HtsXy(S.Pos[B[i].B]);
			const int32 X0 = FMath::FloorToInt(FMath::Min(P.X, Q.X) / Cell), X1 = FMath::FloorToInt(FMath::Max(P.X, Q.X) / Cell);
			const int32 Y0 = FMath::FloorToInt(FMath::Min(P.Y, Q.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max(P.Y, Q.Y) / Cell);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.E.Add({ CellKey(X, Y), i });
		}
		Grid.Sort();
		const int32 Chunk = 4096;
		const int32 NChunk = FMath::DivideAndRoundUp(NB, Chunk);
		TArray<TArray<FFacing>> Local;
		Local.SetNum(NChunk);
		ParallelFor(NChunk, [&](int32 Ck)
		{
			TArray<int32, TInlineAllocator<64>> Seen;
			for (int32 i = Ck * Chunk; i < FMath::Min(NB, (Ck + 1) * Chunk); ++i)
			{
				const FBEdge& E = B[i];
				const FVector3d &PA = S.Pos[E.A], &PB = S.Pos[E.B];
				const FVector2d a = HtsXy(PA), b = HtsXy(PB);
				const double Le = (b - a).Size();
				const FVector2d u = (b - a) / Le;
				const double Pad = GapMax + 0.1;
				const int32 X0 = FMath::FloorToInt((FMath::Min(a.X, b.X) - Pad) / Cell), X1 = FMath::FloorToInt((FMath::Max(a.X, b.X) + Pad) / Cell);
				const int32 Y0 = FMath::FloorToInt((FMath::Min(a.Y, b.Y) - Pad) / Cell), Y1 = FMath::FloorToInt((FMath::Max(a.Y, b.Y) + Pad) / Cell);
				Seen.Reset();
				for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y)
				{
					int32 R0, R1;
					if (!Grid.Range(CellKey(X, Y), R0, R1)) continue;
					for (int32 r = R0; r < R1; ++r)
					{
						const int32 j = Grid.E[r].Idx;
						if (j <= i) continue;
						if (Seen.Contains(j)) continue;
						Seen.Add(j);
						const FBEdge& F = B[j];
						if (F.A == E.A || F.A == E.B || F.B == E.A || F.B == E.B) continue;         // welded neighbours
						const FVector3d &PC = S.Pos[F.A], &PD = S.Pos[F.B];
						const FVector2d c = HtsXy(PC), d = HtsXy(PD);
						const double Lf = (d - c).Size();
						const FVector2d v = (d - c) / Lf;
						if (FMath::Abs(Cross2(u, v)) > 0.57) continue;                           // more than about 35 degrees apart
						if (FVector2d::DotProduct(E.N, F.N) > -0.3) continue;                    // not facing each other
						const double Tc = FVector2d::DotProduct(c - a, u), Td = FVector2d::DotProduct(d - a, u);
						const double Lo = FMath::Max(0.0, FMath::Min(Tc, Td)), Hi = FMath::Min(Le, FMath::Max(Tc, Td));
						if (Hi - Lo < 0.15) continue;
						const double Mid = 0.5 * (Lo + Hi);
						const double Sf = FMath::Abs(Td - Tc) > 1e-6 ? FMath::Clamp((Mid - Tc) / (Td - Tc), 0.0, 1.0) : 0.5;
						const FVector2d me = a + u * Mid, mf = c + (d - c) * Sf;
						const double Sep = FVector2d::DotProduct(mf - me, E.N);
						if (Sep < -0.02 || Sep > GapMax) continue;
						if (FVector2d::DotProduct(me - mf, F.N) < -0.02) continue;
						const double Ze = PA.Z + (PB.Z - PA.Z) * (Mid / Le), Zf = PC.Z + (PD.Z - PC.Z) * Sf;
						FFacing P;
						P.E = i; P.F = j; P.Sep = Sep; P.Dz = FMath::Abs(Ze - Zf);
						auto OnE = [&](double T) { return FVector3d(a.X + u.X * T, a.Y + u.Y * T, PA.Z + (PB.Z - PA.Z) * (T / Le)); };
						auto OnF = [&](const FVector3d& Q)
						{
							const double Sx = FMath::Clamp(FVector2d::DotProduct(HtsXy(Q) - c, v), 0.0, Lf);
							return FVector3d(c.X + v.X * Sx, c.Y + v.Y * Sx, PC.Z + (PD.Z - PC.Z) * (Sx / Lf));
						};
						P.PE0 = OnE(Lo); P.PE1 = OnE(Hi);
						P.PF0 = OnF(P.PE0); P.PF1 = OnF(P.PE1);
						P.Le0 = Lo; P.Le1 = Hi;
						const double T0f = FVector2d::DotProduct(HtsXy(P.PF0) - c, v), T1f = FVector2d::DotProduct(HtsXy(P.PF1) - c, v);
						P.Lf0 = FMath::Min(T0f, T1f); P.Lf1 = FMath::Max(T0f, T1f);
						Local[Ck].Add(P);
					}
				}
			}
		});
		for (TArray<FFacing>& L : Local) Out.Append(L);
	}
	/** Squared distance to the nearest source pixel (F = 0 at the sources, a big number elsewhere), in place; separable exact transform (Felzenszwalb and Huttenlocher). */
	void Edt2D(TArray<float>& F, int32 W, int32 H)
	{
		const int32 N = FMath::Max(W, H);
		TArray<int32> V;
		TArray<float> Z, Col, Out;
		V.SetNumUninitialized(N + 1); Z.SetNumUninitialized(N + 2); Col.SetNumUninitialized(N); Out.SetNumUninitialized(N);
		auto Line = [&](const float* In, float* Dst, int32 Len)
		{
			int32 K = 0;
			V[0] = 0; Z[0] = -1e30f; Z[1] = 1e30f;
			for (int32 Q = 1; Q < Len; ++Q)
			{
				float S;
				while (true)
				{
					const int32 P = V[K];
					S = ((In[Q] + static_cast<float>(Q) * Q) - (In[P] + static_cast<float>(P) * P)) / (2.0f * Q - 2.0f * P);
					if (S <= Z[K] && K > 0) --K; else break;
				}
				if (S <= Z[K]) { V[K] = Q; continue; }
				++K; V[K] = Q; Z[K] = S; Z[K + 1] = 1e30f;
			}
			K = 0;
			for (int32 Q = 0; Q < Len; ++Q)
			{
				while (Z[K + 1] < static_cast<float>(Q)) ++K;
				const float Dq = static_cast<float>(Q - V[K]);
				Dst[Q] = Dq * Dq + In[V[K]];
			}
		};
		for (int32 X = 0; X < W; ++X)
		{
			for (int32 Y = 0; Y < H; ++Y) Col[Y] = F[Y * W + X];
			Line(Col.GetData(), Out.GetData(), H);
			for (int32 Y = 0; Y < H; ++Y) F[Y * W + X] = Out[Y];
		}
		for (int32 Y = 0; Y < H; ++Y)
		{
			Line(&F[Y * W], Out.GetData(), W);
			for (int32 X = 0; X < W; ++X) F[Y * W + X] = Out[X];
		}
	}

	/**
	 * Bare ground enclosed by road surface: per cell (plus a margin) the surfaces are rasterised and the connected areas of bare pixels that touch no edge of the raster are reported
	 * (a hole in a pad, a lens between two arms, the ground left inside a ring of roads). Open ground, however narrow the wedge between two roads, is not a hole.
	 */
	void FindPockets(const FSurf& S, const FHtsMeshCells& Cells, const FHtsAuditOptions& Opt, TArray<FHtsAuditIssue>& Out)
	{
		const double Px = Opt.PocketPixelM, Margin = 8.0, CellM = FHtsMeshCells::CellM, Corner = Cells.GetGeo().LandscapeCornerM(), BM = 32.0;
		const int32 W = FMath::CeilToInt((CellM + 2.0 * Margin) / Px), H = W;
		const int32 NT = S.Tri.Num();
		TMap<FIntPoint, TArray<int32>> Buckets;
		for (int32 t = 0; t < NT; ++t)
		{
			const FVector3d &A = S.Pos[S.Tri[t].X], &B = S.Pos[S.Tri[t].Y], &C = S.Pos[S.Tri[t].Z];
			const int32 X0 = FMath::FloorToInt(FMath::Min3(A.X, B.X, C.X) / BM), X1 = FMath::FloorToInt(FMath::Max3(A.X, B.X, C.X) / BM);
			const int32 Y0 = FMath::FloorToInt(FMath::Min3(A.Y, B.Y, C.Y) / BM), Y1 = FMath::FloorToInt(FMath::Max3(A.Y, B.Y, C.Y) / BM);
			for (int32 bx = X0; bx <= X1; ++bx) for (int32 by = Y0; by <= Y1; ++by) Buckets.FindOrAdd(FIntPoint(bx, by)).Add(t);
		}
		TArray<FIntPoint> Keys;
		Cells.All().GetKeys(Keys);
		TArray<TArray<FHtsAuditIssue>> Local;
		Local.SetNum(Keys.Num());
		ParallelFor(Keys.Num(), [&](int32 ki)
		{
			const double Ox = Corner + Keys[ki].X * CellM, Oy = Corner + Keys[ki].Y * CellM;
			const double X0 = Ox - Margin, Y0 = Oy - Margin;
			TArray<int32> Tris;
			for (int32 bx = FMath::FloorToInt(X0 / BM); bx <= FMath::FloorToInt((X0 + W * Px) / BM); ++bx)
				for (int32 by = FMath::FloorToInt(Y0 / BM); by <= FMath::FloorToInt((Y0 + H * Px) / BM); ++by)
					if (const TArray<int32>* L = Buckets.Find(FIntPoint(bx, by))) Tris.Append(*L);
			if (Tris.Num() == 0) return;
			TArray<uint8> Covered;
			TArray<float> Zs;
			Covered.Init(0, W * H);
			Zs.Init(0.f, W * H);
			for (int32 t : Tris)
			{
				const FVector3d &A = S.Pos[S.Tri[t].X], &B = S.Pos[S.Tri[t].Y], &C = S.Pos[S.Tri[t].Z];
				const double ax = (A.X - X0) / Px, ay = (A.Y - Y0) / Px, bx = (B.X - X0) / Px, by = (B.Y - Y0) / Px, cx = (C.X - X0) / Px, cy = (C.Y - Y0) / Px;
				const double Den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
				if (FMath::Abs(Den) < 1e-9) continue;
				const int32 I0 = FMath::Max(FMath::FloorToInt(FMath::Min3(ax, bx, cx)), 0), I1 = FMath::Min(FMath::FloorToInt(FMath::Max3(ax, bx, cx)), W - 1);
				const int32 J0 = FMath::Max(FMath::FloorToInt(FMath::Min3(ay, by, cy)), 0), J1 = FMath::Min(FMath::FloorToInt(FMath::Max3(ay, by, cy)), H - 1);
				for (int32 j = J0; j <= J1; ++j)
				{
					for (int32 i = I0; i <= I1; ++i)
					{
						const double px = i + 0.5, py = j + 0.5;
						const double w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / Den;
						const double w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / Den;
						const double w2 = 1.0 - w0 - w1;
						if (w0 < -0.03 || w1 < -0.03 || w2 < -0.03) continue;
						Covered[j * W + i] = 1;
						Zs[j * W + i] = static_cast<float>(w0 * A.Z + w1 * B.Z + w2 * C.Z);
					}
				}
			}
			TArray<float> D1;
			D1.SetNumUninitialized(W * H);
			for (int32 i = 0; i < W * H; ++i) D1[i] = Covered[i] ? 0.f : 1e9f;
			Edt2D(D1, W, H);                                           // distance to the nearest road pixel (the thickness of a hole)
			TArray<uint8> Seen;
			Seen.Init(0, W * H);
			TArray<int32> Stack;
			for (int32 j0 = 0; j0 < H; ++j0)
			{
				for (int32 i0 = 0; i0 < W; ++i0)
				{
					if (Covered[j0 * W + i0] || Seen[j0 * W + i0]) continue;
					Stack.Reset();
					Stack.Add(j0 * W + i0);
					Seen[j0 * W + i0] = 1;
					int64 N = 0;
					double Sx = 0.0, Sy = 0.0, Dmax = 0.0;
					bool bOpen = false;
					while (Stack.Num() > 0)
					{
						const int32 Cur = Stack.Pop();
						const int32 ci = Cur % W, cj = Cur / W;
						++N; Sx += ci + 0.5; Sy += cj + 0.5;
						Dmax = FMath::Max(Dmax, static_cast<double>(D1[Cur]));
						if (ci == 0 || cj == 0 || ci == W - 1 || cj == H - 1) bOpen = true;
						const int32 Nb[4] = { Cur - 1, Cur + 1, Cur - W, Cur + W };
						const bool Ok[4] = { ci > 0, ci < W - 1, cj > 0, cj < H - 1 };
						for (int32 k = 0; k < 4; ++k) { if (Ok[k] && !Covered[Nb[k]] && !Seen[Nb[k]]) { Seen[Nb[k]] = 1; Stack.Add(Nb[k]); } }
					}
					if (bOpen) continue;
					const double Area = N * Px * Px;
					const double Cx = X0 + Sx / N * Px, Cy = Y0 + Sy / N * Px;
					if (Area < Opt.PocketMinM2 || Area > Opt.PocketMaxM2) continue;
					if (Cx < Ox || Cx >= Ox + CellM || Cy < Oy || Cy >= Oy + CellM) continue;
					double Z = 0.0;
					{
						const int32 Ci = FMath::Clamp(static_cast<int32>(Sx / N), 0, W - 1), Cj = FMath::Clamp(static_cast<int32>(Sy / N), 0, H - 1);
						bool bFound = false;
						for (int32 R = 1; R < 24 && !bFound; ++R)
						{
							for (int32 dj = -R; dj <= R && !bFound; ++dj) for (int32 di = -R; di <= R && !bFound; ++di)
							{
								if (FMath::Max(FMath::Abs(di), FMath::Abs(dj)) != R) continue;
								const int32 I = Ci + di, J = Cj + dj;
								if (I < 0 || J < 0 || I >= W || J >= H || !Covered[J * W + I]) continue;
								Z = Zs[J * W + I]; bFound = true;
							}
						}
					}
					FHtsAuditIssue I;
					I.Kind = TEXT("pocket"); I.At = FVector3d(Cx, Cy, Z); I.Length = Area; I.Width = 2.0 * FMath::Sqrt(Dmax) * Px;
					Local[ki].Add(I);
				}
			}
		});
		for (TArray<FHtsAuditIssue>& L : Local) Out.Append(L);
	}
}

FString FHtsAuditReport::Summary() const
{
	FString S = FString::Printf(TEXT("audit: %lld surface triangles, %.0f m2, %lld outline edges (%.0f km) in %.1f s"), Triangles, AreaM2, BoundaryEdges, OutlineM / 1000.0, Seconds);
	for (const TCHAR* K : { TEXT("crack"), TEXT("lip"), TEXT("tjoin"), TEXT("gap"), TEXT("spike"), TEXT("overlap"), TEXT("steep"), TEXT("nonmanifold"), TEXT("flip"), TEXT("pocket") })
	{
		const int32* C = Count.Find(K);
		const double* L = Length.Find(K);
		S += FString::Printf(TEXT("\n  %-11s %6d findings, %9.1f %s"), K, C ? *C : 0, L ? *L : 0.0, (FCString::Strcmp(K, TEXT("overlap")) == 0 || FCString::Strcmp(K, TEXT("steep")) == 0 || FCString::Strcmp(K, TEXT("pocket")) == 0) ? TEXT("m2") : TEXT("m"));
	}
	return S;
}

bool FHtsAuditReport::WriteJson(const FString& File, int32 MaxPerKind) const
{
	TMap<FString, int32> Written;
	FString Out = FString::Printf(TEXT("{\"triangles\": %lld, \"area_m2\": %.1f, \"outline_edges\": %lld, \"issues\": [\n"), Triangles, AreaM2, BoundaryEdges);
	bool bFirst = true;
	for (const FHtsAuditIssue& I : Issues)
	{
		int32& W = Written.FindOrAdd(I.Kind);
		if (W >= MaxPerKind) continue;
		++W;
		if (!bFirst) Out += TEXT(",\n");
		bFirst = false;
		Out += FString::Printf(TEXT("{\"kind\": \"%s\", \"x\": %.2f, \"y\": %.2f, \"z\": %.2f, \"len\": %.3f, \"width\": %.3f, \"n\": %d, \"junction\": %d, \"detail\": \"%s\"}"), *I.Kind, I.At.X, I.At.Y, I.At.Z, I.Length, I.Width, I.Count, I.Junction, *I.Detail);
	}
	Out += TEXT("\n]}\n");
	return FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void FHtsRoadAudit::Run(const FHtsMeshCells& Cells, const FHtsRoadNetwork* Net, const FHtsAuditOptions& Opt, FHtsAuditReport& Out)
{
	const double T0 = FPlatformTime::Seconds();
	Out = FHtsAuditReport();
	FSurf S;
	S.Build(Cells);
	const TArray<FVector3d>& Pos = S.Pos;
	const TArray<FIntVector>& Tris = S.Tri;
	Out.Triangles = Tris.Num();
	Out.Vertices = Pos.Num();
	const int32 NT = Tris.Num();

	TArray<FHtsAuditIssue> Raw;
	auto Emit = [&Raw](const TCHAR* Kind, const FVector3d& At, double Len, double Width, const FString& Detail = FString())
	{
		FHtsAuditIssue I;
		I.Kind = Kind; I.At = At; I.Length = Len; I.Width = Width; I.Detail = Detail;
		Raw.Add(I);
	};
	auto Slots2 = [&S](int32 TriA, int32 TriB) { return FString::Printf(TEXT("%s|%s"), HtsSlots::Name(S.TriSlot[TriA]), HtsSlots::Name(S.TriSlot[TriB])); };

	// ---- area, steep triangles
	{
		TArray<double> Areas;
		Areas.SetNumZeroed(NT);
		ParallelFor(NT, [&](int32 t)
		{
			const FVector3d &A = Pos[Tris[t].X], &B = Pos[Tris[t].Y], &C = Pos[Tris[t].Z];
			Areas[t] = 0.5 * FMath::Abs(Cross2(HtsXy(B) - HtsXy(A), HtsXy(C) - HtsXy(A)));
		});
		for (int32 t = 0; t < NT; ++t)
		{
			Out.AreaM2 += Areas[t];
			if (Areas[t] < 0.05) continue;
			const FVector3d &A = Pos[Tris[t].X], &B = Pos[Tris[t].Y], &C = Pos[Tris[t].Z];
			FVector3d N = FVector3d::CrossProduct(B - A, C - A);
			const double L = N.Size();
			if (L < 1e-9) continue;
			const double Nz = FMath::Abs(N.Z) / L;
			if (Nz < Opt.SteepNormalZ) Emit(TEXT("steep"), (A + B + C) / 3.0, Areas[t], FMath::RadiansToDegrees(FMath::Acos(Nz)), HtsSlots::Name(S.TriSlot[t]));
		}
	}

	// ---- outline edges, non-manifold edges, flipped triangles
	TArray<FBEdge> B;
	BuildBoundary(S, B, Out.OutlineM, [&](const TCHAR* K, const FVector3d& At, double Len, double W) { Emit(K, At, Len, W); });
	const int32 NB = B.Num();
	Out.BoundaryEdges = NB;

	// ---- cracks, lips, gaps: outline edges that face each other without being welded
	{
		TArray<FFacing> Pairs;
		FindFacing(S, B, Opt.GapMaxM, Pairs);
		for (const FFacing& P : Pairs)
		{
			if (P.Dz > 0.5) continue;                                                  // different levels (bridge over road)
			const FVector3d At = 0.25 * (P.PE0 + P.PE1 + P.PF0 + P.PF1);
			const double Len = FVector2d::Distance(HtsXy(P.PE0), HtsXy(P.PE1));
			const FString Det = Slots2(B[P.E].Tri, B[P.F].Tri);
			if (P.Sep > Opt.CrackM) Emit(TEXT("gap"), At, Len, P.Sep, Det);
			else if (P.Dz > Opt.LipM) Emit(TEXT("lip"), At, Len, P.Dz, Det);
			else if (P.Sep > Opt.TJoinM || P.Dz > 0.002) Emit(TEXT("crack"), At, Len, P.Sep, Det);
			else Emit(TEXT("tjoin"), At, Len, P.Sep, Det);
		}
	}

	// ---- spikes and thin wedges: outline vertices with two outline edges at a very small angle
	{
		TArray<int32> E0, E1;
		TArray<uint8> Cnt;
		E0.Init(-1, Pos.Num()); E1.Init(-1, Pos.Num()); Cnt.Init(0, Pos.Num());
		for (int32 k = 0; k < NB; ++k)
		{
			for (const int32 V : { B[k].A, B[k].B })
			{
				if (Cnt[V] == 0) E0[V] = k; else if (Cnt[V] == 1) E1[V] = k;
				if (Cnt[V] < 3) ++Cnt[V];
			}
		}
		for (int32 V = 0; V < Pos.Num(); ++V)
		{
			if (Cnt[V] != 2) continue;
			const int32 Oa = B[E0[V]].A == V ? B[E0[V]].B : B[E0[V]].A, Ob = B[E1[V]].A == V ? B[E1[V]].B : B[E1[V]].A;
			const FVector2d P = HtsXy(Pos[V]), Q = HtsXy(Pos[Oa]) - P, R = HtsXy(Pos[Ob]) - P;
			const double Lq = Q.Size(), Lr = R.Size();
			if (FMath::Min(Lq, Lr) < 0.3) continue;
			const double Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(Q, R) / (Lq * Lr), -1.0, 1.0)));
			if (Ang < Opt.SpikeDeg) Emit(TEXT("spike"), Pos[V], FMath::Min(Lq, Lr), Ang, HtsSlots::Name(S.TriSlot[B[E0[V]].Tri]));
		}
	}

	// ---- doubly covered ground: the centre of a triangle lies inside another triangle at (nearly) the same height
	if (Opt.bOverlap)
	{
		const double Cell = 4.0;
		FGrid Grid;
		Grid.E.Reserve(NT * 3);
		for (int32 t = 0; t < NT; ++t)
		{
			const FVector2d P0 = HtsXy(Pos[Tris[t].X]), P1 = HtsXy(Pos[Tris[t].Y]), P2 = HtsXy(Pos[Tris[t].Z]);
			const int32 X0 = FMath::FloorToInt(FMath::Min3(P0.X, P1.X, P2.X) / Cell), X1 = FMath::FloorToInt(FMath::Max3(P0.X, P1.X, P2.X) / Cell);
			const int32 Y0 = FMath::FloorToInt(FMath::Min3(P0.Y, P1.Y, P2.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max3(P0.Y, P1.Y, P2.Y) / Cell);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.E.Add({ CellKey(X, Y), t });
		}
		Grid.Sort();
		const int32 Chunk = 8192;
		const int32 NChunk = FMath::DivideAndRoundUp(NT, Chunk);
		TArray<TArray<FHtsAuditIssue>> Local;
		Local.SetNum(NChunk);
		ParallelFor(NChunk, [&](int32 Ck)
		{
			for (int32 t = Ck * Chunk; t < FMath::Min(NT, (Ck + 1) * Chunk); ++t)
			{
				const FVector3d &A = Pos[Tris[t].X], &Bv = Pos[Tris[t].Y], &C = Pos[Tris[t].Z];
				const double Area = 0.5 * FMath::Abs(Cross2(HtsXy(Bv) - HtsXy(A), HtsXy(C) - HtsXy(A)));
				if (Area < 0.02) continue;
				const FVector3d Cen = (A + Bv + C) / 3.0;
				int32 R0, R1;
				if (!Grid.Range(CellKey(FMath::FloorToInt(Cen.X / Cell), FMath::FloorToInt(Cen.Y / Cell)), R0, R1)) continue;
				for (int32 r = R0; r < R1; ++r)
				{
					const int32 u = Grid.E[r].Idx;
					if (u == t) continue;
					const FVector3d &PA = Pos[Tris[u].X], &PB = Pos[Tris[u].Y], &PC = Pos[Tris[u].Z];
					const FVector2d V0 = HtsXy(PB) - HtsXy(PA), V1 = HtsXy(PC) - HtsXy(PA), V2 = HtsXy(Cen) - HtsXy(PA);
					const double Den = Cross2(V0, V1);
					if (FMath::Abs(Den) < 1e-9) continue;
					const double L1 = Cross2(V2, V1) / Den, L2 = Cross2(V0, V2) / Den, L0 = 1.0 - L1 - L2;
					if (L0 < 0.02 || L1 < 0.02 || L2 < 0.02) continue;
					const double Zu = L0 * PA.Z + L1 * PB.Z + L2 * PC.Z;
					if (FMath::Abs(Zu - Cen.Z) > 0.10) continue;
					FHtsAuditIssue I;
					I.Kind = TEXT("overlap"); I.At = Cen; I.Length = Area; I.Width = FMath::Abs(Zu - Cen.Z); I.Detail = FString::Printf(TEXT("%s|%s"), HtsSlots::Name(S.TriSlot[t]), HtsSlots::Name(S.TriSlot[u]));
					Local[Ck].Add(I);
					break;
				}
			}
		});
		for (TArray<FHtsAuditIssue>& L : Local) Raw.Append(L);
	}

	if (Opt.bPockets) FindPockets(S, Cells, Opt, Raw);

	// ---- merge pieces of the same kind within 3 m, name the nearest junction
	TMap<FString, FHtsAuditIssue> Merged;
	TMap<FString, double> Weight;
	for (const FHtsAuditIssue& I : Raw)
	{
		const FString Key = FString::Printf(TEXT("%s|%d|%d"), *I.Kind, FMath::FloorToInt(I.At.X / 3.0), FMath::FloorToInt(I.At.Y / 3.0));
		FHtsAuditIssue* M = Merged.Find(Key);
		if (!M) { FHtsAuditIssue N = I; N.At = I.At * FMath::Max(I.Length, 1e-6); Merged.Add(Key, N); Weight.Add(Key, FMath::Max(I.Length, 1e-6)); continue; }
		const double W = FMath::Max(I.Length, 1e-6);
		M->At += I.At * W; Weight[Key] += W;
		M->Length += I.Length; M->Width = FMath::Max(M->Width, I.Width); M->Count += I.Count;
	}
	TMap<FIntPoint, TArray<int32>> JGrid;
	if (Net) for (int32 j = 0; j < Net->Junctions.Num(); ++j) JGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(Net->Junctions[j].X / 40.0), FMath::FloorToInt(Net->Junctions[j].Y / 40.0))).Add(j);
	for (TPair<FString, FHtsAuditIssue>& KV : Merged)
	{
		FHtsAuditIssue I = KV.Value;
		I.At /= Weight[KV.Key];
		if (Net)
		{
			double Best = 40.0;
			const FIntPoint G(FMath::FloorToInt(I.At.X / 40.0), FMath::FloorToInt(I.At.Y / 40.0));
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = JGrid.Find(FIntPoint(G.X + dx, G.Y + dy));
				if (!L) continue;
				for (int32 j : *L) { const double D = FVector2d::Distance(FVector2d(Net->Junctions[j].X, Net->Junctions[j].Y), HtsXy(I.At)); if (D < Best) { Best = D; I.Junction = j; } }
			}
		}
		Out.Issues.Add(I);
		Out.Count.FindOrAdd(I.Kind)++;
		Out.Length.FindOrAdd(I.Kind) += I.Length;
	}
	Out.Issues.Sort([](const FHtsAuditIssue& A, const FHtsAuditIssue& Bi) { return A.Kind == Bi.Kind ? A.Length > Bi.Length : A.Kind < Bi.Kind; });
	Out.Seconds = FPlatformTime::Seconds() - T0;
}

/** Takes the flagged triangles of the welded surface S out of the cells; returns how many, adds their ground area to M2. */
static int32 RemoveTriangles(FHtsMeshCells& Cells, const FSurf& S, const TArray<uint8>& Remove, double& M2)
{
	TMap<FIntPoint, TMap<int32, TSet<int32>>> Gone;
	int32 Count = 0;
	for (int32 t = 0; t < S.Tri.Num(); ++t)
	{
		if (!Remove[t]) continue;
		Gone.FindOrAdd(S.TriCell[t]).FindOrAdd(S.TriSlot[t]).Add(S.TriNum[t]);
		++Count;
		M2 += 0.5 * FMath::Abs(Cross2(HtsXy(S.Pos[S.Tri[t].Y]) - HtsXy(S.Pos[S.Tri[t].X]), HtsXy(S.Pos[S.Tri[t].Z]) - HtsXy(S.Pos[S.Tri[t].X])));
	}
	for (TPair<FIntPoint, TMap<int32, TSet<int32>>>& CG : Gone)
	{
		FHtsMeshCells::FCell& C = Cells.AllMutable().FindChecked(CG.Key);
		for (TPair<int32, TSet<int32>>& SG : CG.Value)
		{
			TArray<int32>& Idx = C.TrisBySlot.FindChecked(SG.Key);
			TArray<int32> Kept;
			Kept.Reserve(Idx.Num());
			for (int32 i = 0; i + 2 < Idx.Num(); i += 3) { if (!SG.Value.Contains(i / 3)) { Kept.Add(Idx[i]); Kept.Add(Idx[i + 1]); Kept.Add(Idx[i + 2]); } }
			Idx = MoveTemp(Kept);
		}
	}
	return Count;
}

void FHtsRoadAudit::Heal(FHtsMeshCells& Cells, const FHtsHealOptions& Opt, FHtsHealStats& Stats)
{
	const double T0 = FPlatformTime::Seconds();
	Stats = FHtsHealStats();

	// ---- 0. every surface triangle faces up: a pad fan or a folded strip leaves triangles turned over (the audit's 'flip': two neighbours run an edge the same way)
	if (Opt.bOrient)
	{
		for (TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Cells.AllMutable())
		{
			FHtsMeshCells::FCell& C = KV.Value;
			for (TPair<int32, TArray<int32>>& Sl : C.TrisBySlot)
			{
				if (!IsSurfaceSlot(Sl.Key)) continue;
				TArray<int32>& Idx = Sl.Value;
				for (int32 i = 0; i + 2 < Idx.Num(); i += 3)
				{
					const FVector2d A = HtsXy(C.P[Idx[i]]), B = HtsXy(C.P[Idx[i + 1]]), D = HtsXy(C.P[Idx[i + 2]]);
					if (Cross2(B - A, D - A) < -1e-9) { Swap(Idx[i + 1], Idx[i + 2]); ++Stats.Oriented; }
				}
			}
		}
	}

	// ---- 0b. road strip triangles that lie wholly on a junction surface: where the nodes of a junction cluster (a squeezed interchange) are closer than the surfaces are wide, short roads end up
	// inside the surface of a neighbouring node; the junction surface is the road there, the strip piece only adds its lane paint and z-fights with it
	if (Opt.bCoverStrips)
	{
		FSurf S;
		S.Build(Cells);
		const int32 NT = S.Tri.Num();
		const double Cell = 4.0;
		FGrid Grid;
		for (int32 t = 0; t < NT; ++t)
		{
			if (S.TriSlot[t] <= HtsSlots::TRK) continue;                                  // the covers are junction surfaces
			const FVector2d P0 = HtsXy(S.Pos[S.Tri[t].X]), P1 = HtsXy(S.Pos[S.Tri[t].Y]), P2 = HtsXy(S.Pos[S.Tri[t].Z]);
			const int32 X0 = FMath::FloorToInt(FMath::Min3(P0.X, P1.X, P2.X) / Cell), X1 = FMath::FloorToInt(FMath::Max3(P0.X, P1.X, P2.X) / Cell);
			const int32 Y0 = FMath::FloorToInt(FMath::Min3(P0.Y, P1.Y, P2.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max3(P0.Y, P1.Y, P2.Y) / Cell);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.E.Add({ CellKey(X, Y), t });
		}
		Grid.Sort();
		if (Grid.E.Num() > 0)
		{
			TArray<uint8> Remove;
			Remove.Init(0, NT);
			const int32 N = FMath::Max(1, Opt.CoverSamples);
			ParallelFor(NT, [&](int32 t)
			{
				if (S.TriSlot[t] > Opt.CoverMaxClass) return;                              // only strips of the painted classes are taken out
				const FVector3d &A = S.Pos[S.Tri[t].X], &B = S.Pos[S.Tri[t].Y], &C = S.Pos[S.Tri[t].Z];
				if (0.5 * FMath::Abs(Cross2(HtsXy(B) - HtsXy(A), HtsXy(C) - HtsXy(A))) < 0.01) return;
				for (int32 i = 0; i <= N; ++i)
				{
					for (int32 j = 0; i + j <= N; ++j)
					{
						const double Wb = static_cast<double>(i) / N, Wc = static_cast<double>(j) / N, Wa = 1.0 - Wb - Wc;
						const FVector3d Q = A * Wa + B * Wb + C * Wc;
						int32 R0, R1;
						bool bCovered = false;
						if (Grid.Range(CellKey(FMath::FloorToInt(Q.X / Cell), FMath::FloorToInt(Q.Y / Cell)), R0, R1))
						{
							for (int32 r = R0; r < R1 && !bCovered; ++r)
							{
								const int32 u = Grid.E[r].Idx;
								const FVector3d &PA = S.Pos[S.Tri[u].X], &PB = S.Pos[S.Tri[u].Y], &PC = S.Pos[S.Tri[u].Z];
								const FVector2d V0 = HtsXy(PB) - HtsXy(PA), V1 = HtsXy(PC) - HtsXy(PA), V2 = HtsXy(Q) - HtsXy(PA);
								const double Den = Cross2(V0, V1);
								if (FMath::Abs(Den) < 1e-9) continue;
								const double L1 = Cross2(V2, V1) / Den, L2 = Cross2(V0, V2) / Den, L0 = 1.0 - L1 - L2;
								if (L0 < -1e-6 || L1 < -1e-6 || L2 < -1e-6) continue;
								if (FMath::Abs(L0 * PA.Z + L1 * PB.Z + L2 * PC.Z - Q.Z) <= Opt.OverlapZ) bCovered = true;
							}
						}
						if (!bCovered) return;
					}
				}
				Remove[t] = 1;
			});
			Stats.StripsCovered += RemoveTriangles(Cells, S, Remove, Stats.StripsCoveredM2);
		}
	}

	// ---- 1. ground that is covered twice stays with the surface of higher priority
	if (Opt.bOverlap)
	{
		FSurf S;
		S.Build(Cells);
		const int32 NT = S.Tri.Num();
		const double Cell = 4.0;
		FGrid Grid;
		Grid.E.Reserve(NT * 3);
		for (int32 t = 0; t < NT; ++t)
		{
			const FVector2d P0 = HtsXy(S.Pos[S.Tri[t].X]), P1 = HtsXy(S.Pos[S.Tri[t].Y]), P2 = HtsXy(S.Pos[S.Tri[t].Z]);
			const int32 X0 = FMath::FloorToInt(FMath::Min3(P0.X, P1.X, P2.X) / Cell), X1 = FMath::FloorToInt(FMath::Max3(P0.X, P1.X, P2.X) / Cell);
			const int32 Y0 = FMath::FloorToInt(FMath::Min3(P0.Y, P1.Y, P2.Y) / Cell), Y1 = FMath::FloorToInt(FMath::Max3(P0.Y, P1.Y, P2.Y) / Cell);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.E.Add({ CellKey(X, Y), t });
		}
		Grid.Sort();
		TArray<uint8> Remove;
		Remove.Init(0, NT);
		const double SampleW[4][3] = { { 1.0 / 3, 1.0 / 3, 1.0 / 3 }, { 0.6, 0.2, 0.2 }, { 0.2, 0.6, 0.2 }, { 0.2, 0.2, 0.6 } };
		ParallelFor(NT, [&](int32 t)
		{
			const FVector3d &A = S.Pos[S.Tri[t].X], &B = S.Pos[S.Tri[t].Y], &C = S.Pos[S.Tri[t].Z];
			const double Area = 0.5 * FMath::Abs(Cross2(HtsXy(B) - HtsXy(A), HtsXy(C) - HtsXy(A)));
			if (Area < 0.01) return;
			const int32 Pt = SlotPriority(S.TriSlot[t]);
			for (int32 k = 0; k < 4; ++k)
			{
				const FVector3d Q = A * SampleW[k][0] + B * SampleW[k][1] + C * SampleW[k][2];
				int32 R0, R1;
				bool bCovered = false;
				if (Grid.Range(CellKey(FMath::FloorToInt(Q.X / Cell), FMath::FloorToInt(Q.Y / Cell)), R0, R1))
				{
					for (int32 r = R0; r < R1 && !bCovered; ++r)
					{
						const int32 u = Grid.E[r].Idx;
						if (u == t) continue;
						const int32 Pu = SlotPriority(S.TriSlot[u]);
						if (Pu < Pt || (Pu == Pt && u > t)) continue;                      // the other one must win (higher priority, or the earlier of two equals)
						const FVector3d &PA = S.Pos[S.Tri[u].X], &PB = S.Pos[S.Tri[u].Y], &PC = S.Pos[S.Tri[u].Z];
						const FVector2d V0 = HtsXy(PB) - HtsXy(PA), V1 = HtsXy(PC) - HtsXy(PA), V2 = HtsXy(Q) - HtsXy(PA);
						const double Den = Cross2(V0, V1);
						if (FMath::Abs(Den) < 1e-9) continue;
						const double L1 = Cross2(V2, V1) / Den, L2 = Cross2(V0, V2) / Den, L0 = 1.0 - L1 - L2;
						if (L0 < -0.01 || L1 < -0.01 || L2 < -0.01) continue;
						const double Zu = L0 * PA.Z + L1 * PB.Z + L2 * PC.Z;
						if (FMath::Abs(Zu - Q.Z) <= Opt.OverlapZ) bCovered = true;
					}
				}
				if (!bCovered) return;
			}
			Remove[t] = 1;
		});
		Stats.Removed += RemoveTriangles(Cells, S, Remove, Stats.RemovedM2);
	}

	// ---- 2. seams that stayed open (hairline cracks, slivers, steps up to GapMaxM wide) are bridged with a strip of junction surface
	if (Opt.bSeal)
	{
		FSurf S;
		S.Build(Cells);
		TArray<FBEdge> B;
		double Outline = 0.0;
		BuildBoundary(S, B, Outline, [](const TCHAR*, const FVector3d&, double, double) {});
		TArray<FFacing> Pairs;
		FindFacing(S, B, Opt.GapMaxM, Pairs);
		Pairs.Sort([](const FFacing& A, const FFacing& Bp) { return A.Sep < Bp.Sep; });
		TMap<int32, TArray<TPair<double, double>>> Taken;                 // stretches of every outline edge that already have a seal
		auto Free = [&Taken](int32 Edge, double A, double Bx)
		{
			const TArray<TPair<double, double>>* L = Taken.Find(Edge);
			if (!L) return true;
			for (const TPair<double, double>& I : *L) { const double Ov = FMath::Min(I.Value, Bx) - FMath::Max(I.Key, A); if (Ov > FMath::Min(0.02, 0.25 * (Bx - A))) return false; }
			return true;
		};
		for (const FFacing& P : Pairs)
		{
			if (P.Dz > Opt.MaxDz) continue;
			if (!Free(P.E, P.Le0, P.Le1) || !Free(P.F, P.Lf0, P.Lf1)) continue;
			Taken.FindOrAdd(P.E).Add(TPair<double, double>(P.Le0, P.Le1));
			Taken.FindOrAdd(P.F).Add(TPair<double, double>(P.Lf0, P.Lf1));
			const FBEdge &E = B[P.E], &F = B[P.F];
			const double Len = FVector2d::Distance(HtsXy(P.PE0), HtsXy(P.PE1));
			if (Len < 0.05) continue;
			// the seam gets the junction surface of the better of the two classes
			const int32 Cls = FMath::Min(SlotClass(S.TriSlot[E.Tri]), SlotClass(S.TriSlot[F.Tri]));
			auto ColAt = [&](const FBEdge& Ed, const FVector3d& Q) -> FColor
			{
				const double L = FVector2d::Distance(HtsXy(S.Pos[Ed.A]), HtsXy(S.Pos[Ed.B]));
				const double T = L > 1e-9 ? FMath::Clamp(FVector2d::DotProduct(HtsXy(Q) - HtsXy(S.Pos[Ed.A]), HtsXy(S.Pos[Ed.B]) - HtsXy(S.Pos[Ed.A])) / (L * L), 0.0, 1.0) : 0.0;
				const FColor &Ca = S.Col[Ed.A], &Cb = S.Col[Ed.B];
				return FColor(static_cast<uint8>(Ca.R + (Cb.R - Ca.R) * T), static_cast<uint8>(Ca.G + (Cb.G - Ca.G) * T), static_cast<uint8>(Ca.B + (Cb.B - Ca.B) * T), 255);
			};
			FHtsMeshBatch Bt;
			Bt.P = { P.PE0, P.PE1, P.PF1, P.PF0 };
			for (int32 k = 0; k < 4; ++k)
			{
				Bt.N.Add(FVector3f(0, 0, 1));
				Bt.UV.Add(FVector2f(static_cast<float>(Bt.P[k].X - P.PE0.X), static_cast<float>(Bt.P[k].Y - P.PE0.Y)));
			}
			Bt.C = { ColAt(E, P.PE0), ColAt(E, P.PE1), ColAt(F, P.PF1), ColAt(F, P.PF0) };
			for (const FIntVector& Tri : { FIntVector(0, 1, 2), FIntVector(0, 2, 3) })
			{
				const FVector3d &A = Bt.P[Tri.X], &Bv = Bt.P[Tri.Y], &C = Bt.P[Tri.Z];
				const double Cr = Cross2(HtsXy(Bv) - HtsXy(A), HtsXy(C) - HtsXy(A));
				if (FMath::Abs(Cr) < 1e-7) continue;
				Bt.Tris.Add(Cr > 0.0 ? Tri : FIntVector(Tri.X, Tri.Z, Tri.Y));
			}
			if (Bt.Tris.Num() == 0) continue;
			const FVector3d Mid = 0.25 * (P.PE0 + P.PE1 + P.PF0 + P.PF1);
			Stats.SealTris += Cells.Add(Cells.KeyOf(Mid.X, Mid.Y), Bt, HtsSlots::JunctionOfClass(Cls));
			++Stats.SealPairs;
			Stats.SealedM += Len;
		}
	}
	// ---- 3. a bare hole that the road surface encloses on every side (the boundary of the surface runs around it) is paved over when it is small or thin: bites in pads, notches between two strips
	if (Opt.bFillHoles)
	{
		FSurf S;
		S.Build(Cells);
		TArray<FBEdge> B;
		double Outline = 0.0;
		BuildBoundary(S, B, Outline, [](const TCHAR*, const FVector3d&, double, double) {});
		// the outline edges run along the winding of the triangle that owns them: around a hole they run clockwise
		TMap<int32, TArray<int32>> Out;                                       // vertex -> the outline edges that leave it
		struct FDir { int32 From, To, Tri; };
		TArray<FDir> Dirs;
		Dirs.Reserve(B.Num());
		for (const FBEdge& E : B)
		{
			const FIntVector& T = S.Tri[E.Tri];
			int32 From = E.A, To = E.B;
			const bool bFwd = (T.X == E.A && T.Y == E.B) || (T.Y == E.A && T.Z == E.B) || (T.Z == E.A && T.X == E.B);
			if (!bFwd) Swap(From, To);
			Out.FindOrAdd(From).Add(Dirs.Num());
			Dirs.Add({ From, To, E.Tri });
		}
		TSet<int32> Used;
		for (int32 d0 = 0; d0 < Dirs.Num(); ++d0)
		{
			if (Used.Contains(d0)) continue;
			TArray<int32> Loop;                                                 // vertices
			TArray<int32> LoopTris;
			int32 d = d0;
			bool bClosed = false;
			while (true)
			{
				if (Used.Contains(d)) break;
				Used.Add(d);
				Loop.Add(Dirs[d].From);
				LoopTris.Add(Dirs[d].Tri);
				const TArray<int32>* Nx = Out.Find(Dirs[d].To);
				if (!Nx || Nx->Num() != 1) break;                               // open or pinched outline: not a clean hole
				d = (*Nx)[0];
				if (d == d0) { bClosed = true; break; }
				if (Loop.Num() > Opt.HoleMaxLoop) break;
			}
			if (!bClosed || Loop.Num() < 3) continue;
			double Area2 = 0.0, Perim = 0.0;
			for (int32 i = 0; i < Loop.Num(); ++i)
			{
				const FVector2d P = HtsXy(S.Pos[Loop[i]]), Q = HtsXy(S.Pos[Loop[(i + 1) % Loop.Num()]]);
				Area2 += Cross2(P, Q);
				Perim += FVector2d::Distance(P, Q);
			}
			const double Area = -0.5 * Area2;                                   // positive for a clockwise loop = a hole
			if (Area < 0.2 || Area > Opt.HoleMaxM2) continue;
			const double Thick = 2.0 * Area / FMath::Max(Perim, 1e-6);
			if (Area > Opt.HoleSmallM2 && Thick >= Opt.HoleThinM) continue;     // an island between roads
			if (Area > Opt.HoleSmallM2)
			{
				double Z0 = 1.0e30, Z1 = -1.0e30;
				for (int32 V : Loop) { Z0 = FMath::Min(Z0, S.Pos[V].Z); Z1 = FMath::Max(Z1, S.Pos[V].Z); }
				if (Z1 - Z0 > Opt.HoleMaxDzM) continue;                         // the road round it climbs: a loop round a hill, no gap between two roads
			}
			// the hole is paved with the junction surface of the best class around it
			TArray<FVector2d> Poly;
			for (int32 i = Loop.Num() - 1; i >= 0; --i) Poly.Add(HtsXy(S.Pos[Loop[i]]));       // counter-clockwise for the triangulation
			TArray<UE::Geometry::FIndex3i> Tris;
			PolygonTriangulation::TriangulateSimplePolygon(Poly, Tris, false);
			if (Tris.Num() == 0) continue;
			int32 Cls = 9;
			for (int32 t : LoopTris) Cls = FMath::Min(Cls, SlotClass(S.TriSlot[t]));
			FHtsMeshBatch Bt;
			FVector2d Mid = FVector2d::ZeroVector;
			for (int32 i = Loop.Num() - 1; i >= 0; --i)
			{
				const int32 V = Loop[i];
				Bt.P.Add(S.Pos[V]);
				Bt.N.Add(FVector3f(0, 0, 1));
				Bt.UV.Add(S.Uv[V]);
				Bt.C.Add(S.Col[V]);
				Mid += HtsXy(S.Pos[V]);
			}
			Mid /= Loop.Num();
			// one winding for all the triangles of the hole (a sliver of three nearly collinear points must not be turned over on its own: it would run the edge it shares with its neighbour the same way)
			double WindSum = 0.0;
			for (const UE::Geometry::FIndex3i& T : Tris) WindSum += Cross2(HtsXy(Bt.P[T.B]) - HtsXy(Bt.P[T.A]), HtsXy(Bt.P[T.C]) - HtsXy(Bt.P[T.A]));
			for (const UE::Geometry::FIndex3i& T : Tris)
			{
				const double Cr = Cross2(HtsXy(Bt.P[T.B]) - HtsXy(Bt.P[T.A]), HtsXy(Bt.P[T.C]) - HtsXy(Bt.P[T.A]));
				if (FMath::Abs(Cr) < 1e-12) continue;
				Bt.Tris.Add(WindSum > 0.0 ? FIntVector(T.A, T.B, T.C) : FIntVector(T.A, T.C, T.B));
			}
			if (Bt.Tris.Num() == 0) continue;
			Cells.Add(Cells.KeyOf(Mid.X, Mid.Y), Bt, HtsSlots::JunctionOfClass(Cls));
			++Stats.HolesFilled;
			Stats.HoleM2 += Area;
		}
	}
	Stats.Seconds = FPlatformTime::Seconds() - T0;
}
