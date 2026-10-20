#include "HtsPadBuilder.h"

#include "Async/ParallelFor.h"
#include "CompGeom/Delaunay2.h"
#include "Curve/GeneralPolygon2.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "Curve/PolygonOffsetUtils.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Polygon2.h"

using namespace UE::Geometry;

namespace
{
	constexpr double CM = 100.0;                // the polygon operations run in centimetres around the pad centre (the offset code works on an integer grid)
	constexpr double EdgeShare = 0.45;          // the most the edge colour of the arms is mixed into a pad vertex
	constexpr double SeamTol = 0.03;            // m: a vertex this close to a point of an end row IS that point of the row
	constexpr double RowTol = 0.03;
	constexpr double SpillM = 14.0;             // how far beyond its end row a road strip is kept clear of the pad polygon
	constexpr double GridM = 3.2;
	constexpr double GridMargin = 1.0;
	constexpr double CenterStep = 2.5;
	constexpr double SkirtMinM = 0.6, SkirtMaxM = 8.0;
	constexpr double HoleFillM2 = 60.0;         // holes of the pad outline smaller than this (m2) are filled

	struct FArm
	{
		int32 Road = -1;
		bool bAtStart = false;
		int32 Cls = 0;
		double Half = 0.0;
		FVector2d Dir = FVector2d(1, 0);                 // direction of travel into the pad
		FVector3d RowP[5];
		FColor RowC[5];
		TArray<FVector3d> Prof;                          // the untrimmed centre line from the pad end outwards (first ~60 m)
	};

	struct FPadResult
	{
		bool bOk = false;
		TArray<uint64> ArmKeys;
		int32 Why = 0;                // 0 not tried, 1 fewer than two arms in reach, 2 no stub polygons, 3 union failed, 4 nothing left after the close, 5 no rings, 6 triangulation failed, 7 no triangles
		FIntPoint Key;
		int32 Slot = HtsSlots::Junction;
		FHtsMeshBatch Pad;
		FHtsMeshBatch Skirt;
	};

	/** Nearest point of a polyline (xyz) to a point: distance and height there. */
	void NearestOnProfile(const TArray<FVector3d>& Prof, const FVector2d& X, double& OutDist, double& OutZ, int32* OutSeg = nullptr)
	{
		OutDist = 1e30; OutZ = 0.0;
		for (int32 i = 0; i + 1 < Prof.Num(); ++i)
		{
			const FVector2d A = HtsXy(Prof[i]), B = HtsXy(Prof[i + 1]);
			const FVector2d E = B - A;
			const double L2 = E.X * E.X + E.Y * E.Y;
			const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(X - A, E) / L2, 0.0, 1.0);
			const double D = FVector2d::Distance(X, A + E * T);
			if (D < OutDist) { OutDist = D; OutZ = Prof[i].Z + T * (Prof[i + 1].Z - Prof[i].Z); if (OutSeg) *OutSeg = i; }
		}
	}

	double SmoothStep(double A, double B, double X)
	{
		const double T = FMath::Clamp((X - A) / FMath::Max(B - A, 1e-9), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	/** Polygon list of an open path swept by HalfCm to each side (all in centimetres, local). */
	bool Band(const TArray<FVector2d>& PathCm, double HalfCm, EPolygonOffsetEndType End, EPolygonOffsetJoinType Join, TArray<FGeneralPolygon2d>& Out)
	{
		if (PathCm.Num() < 2) return false;
		FOffsetPolygon2d Off;
		TArray<FVector2d> Path = PathCm;
		Off.Polygons.Add(TArrayView<FVector2d>(Path.GetData(), Path.Num()));
		Off.Offset = HalfCm * 2.0;                 // for an open path the engine's offset is the TOTAL width (measured: offset 500 cm gives a band 5 m wide), so twice the half width
		Off.EndType = End;
		Off.JoinType = Join;
		Off.MiterLimit = 2.0;
		Off.MaxStepsPerRadian = 10.0;
		if (!Off.ComputeResult()) return false;
		Out.Append(Off.Result);
		return true;
	}

	/** Splits an arm's centre line at the row: (path from the row to the pad centre, path from the row outwards up to SpillM), local metres. */
	void SplitArm(const FArm& A, const FVector2d& C0, TArray<FVector2d>& Inward, TArray<FVector2d>& Outward)
	{
		const FVector2d Rc = HtsXy(A.RowP[2]);
		Inward.Reset(); Outward.Reset();
		if (A.Prof.Num() < 2)
		{
			Inward = { Rc, C0 };
			Outward = { Rc, Rc - A.Dir * SpillM };
			return;
		}
		double BestD = 1e30;
		int32 Bi = 0;
		for (int32 i = 0; i + 1 < A.Prof.Num(); ++i)
		{
			const FVector2d P0 = HtsXy(A.Prof[i]), P1 = HtsXy(A.Prof[i + 1]);
			const FVector2d E = P1 - P0;
			const double L2 = E.X * E.X + E.Y * E.Y;
			const double T = L2 < 1e-9 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(Rc - P0, E) / L2, 0.0, 1.0);
			const double D = FVector2d::Distance(Rc, P0 + E * T);
			if (D < BestD) { BestD = D; Bi = i; }
		}
		Inward.Add(Rc);
		for (int32 i = Bi; i >= 0; --i) Inward.Add(HtsXy(A.Prof[i]));
		Inward.Add(C0);
		Outward.Add(Rc);
		double Acc = 0.0;
		for (int32 i = Bi + 1; i < A.Prof.Num(); ++i)
		{
			Acc += FVector2d::Distance(HtsXy(A.Prof[i]), Outward.Last());
			Outward.Add(HtsXy(A.Prof[i]));
			if (Acc >= SpillM) break;
		}
		if (Outward.Num() < 2) Outward.Add(Rc - A.Dir * SpillM);
	}

	/** The road's end-row corners as (left, right) of the travel into the pad. */
	void RowCorners(const FArm& A, FVector2d& OutLeft, FVector2d& OutRight)
	{
		const FVector2d R0 = HtsXy(A.RowP[0]), R4 = HtsXy(A.RowP[4]);
		const FVector2d Left(-A.Dir.Y, A.Dir.X);
		if (FVector2d::DotProduct(R0 - HtsXy(A.RowP[2]), Left) > 0.0) { OutLeft = R0; OutRight = R4; }
		else { OutLeft = R4; OutRight = R0; }
	}

	void AddRing(const TArray<FVector2d>& RingCm, TArray<FGeneralPolygon2d>& Out)
	{
		if (RingCm.Num() < 3) return;
		FPolygon2d Poly(RingCm);
		if (Poly.IsClockwise()) Poly.Reverse();
		Out.Add(FGeneralPolygon2d(Poly));
	}

	/** The part of an arm inside the pad as a polygon whose first edge IS the strip's end row (exact seam): the swept band of the path, offset by Half to each side, starting at the row corners. */
	void StubRing(const FArm& A, const TArray<FVector2d>& Inward, const FVector2d& C0, TArray<FGeneralPolygon2d>& Out)
	{
		const int32 K = Inward.Num();
		if (K < 2) return;
		TArray<FVector2d> Dirs;
		Dirs.SetNum(K);
		for (int32 i = 0; i + 1 < K; ++i) { FVector2d D = Inward[i + 1] - Inward[i]; const double L = D.Size(); Dirs[i] = L > 1e-9 ? D / L : (i ? Dirs[i - 1] : A.Dir); }
		Dirs[K - 1] = Dirs[K - 2];
		TArray<FVector2d> Left, Right;
		for (int32 i = 0; i < K; ++i)
		{
			FVector2d N(-Dirs[i].Y, Dirs[i].X);
			double Scale = 1.0;
			if (i > 0 && i + 1 < K)
			{
				const FVector2d N0(-Dirs[i - 1].Y, Dirs[i - 1].X), N1(-Dirs[i].Y, Dirs[i].X);
				FVector2d M = N0 + N1;
				const double ML = M.Size();
				if (ML > 1e-6) { N = M / ML; Scale = FMath::Min(1.0 / FMath::Max(FVector2d::DotProduct(N, N1), 0.5), 2.0); }
			}
			Left.Add((Inward[i] + N * (A.Half * Scale) - C0) * CM);
			Right.Add((Inward[i] - N * (A.Half * Scale) - C0) * CM);
		}
		FVector2d RL, RR;
		RowCorners(A, RL, RR);
		Left[0] = (RL - C0) * CM;
		Right[0] = (RR - C0) * CM;
		TArray<FVector2d> Ring = Left;
		for (int32 i = K - 1; i >= 0; --i) Ring.Add(Right[i]);
		AddRing(Ring, Out);
	}

	/** Keep-out polygon: the strip beyond its end row (a quad from the row corners outwards along the strip's own direction), so the pad ends exactly on the row line. */
	void KeepOut(const FArm& A, const FVector2d& C0, TArray<FGeneralPolygon2d>& Out)
	{
		FVector2d RL, RR;
		RowCorners(A, RL, RR);
		const FVector2d O = -A.Dir;
		const double Len = 6.0;
		TArray<FVector2d> Ring = { (RL - C0) * CM, (RR - C0) * CM, (RR + O * Len - C0) * CM, (RL + O * Len - C0) * CM };
		AddRing(Ring, Out);
	}

	/** Inserts the inner points of every end row into the ring edges that lie along that row. */
	void InsertSeamPoints(const TArray<FVector2d>& Ring, const TArray<FArm>& Arms, TArray<FVector2d>& Out)
	{
		Out.Reset();
		const int32 N = Ring.Num();
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2d& A = Ring[i];
			const FVector2d& B = Ring[(i + 1) % N];
			Out.Add(A);
			const FVector2d E = B - A;
			const double L2 = E.X * E.X + E.Y * E.Y;
			if (L2 < 1e-8) continue;
			TArray<TPair<double, FVector2d>, TInlineAllocator<8>> Ins;
			for (const FArm& Arm : Arms)
			{
				const FVector2d R0 = HtsXy(Arm.RowP[0]), R4 = HtsXy(Arm.RowP[4]);
				FVector2d U = R4 - R0;
				const double RL = U.Size();
				if (RL < 1e-6) continue;
				U /= RL;
				auto Off = [&](const FVector2d& P) { return FMath::Abs((P.X - R0.X) * (-U.Y) + (P.Y - R0.Y) * U.X); };
				if (Off(A) > RowTol || Off(B) > RowTol) continue;
				for (int32 k = 1; k < 4; ++k)
				{
					const FVector2d Rk = HtsXy(Arm.RowP[k]);
					const double T = FVector2d::DotProduct(Rk - A, E) / L2;
					if (T > 0.0 && T < 1.0) Ins.Add(TPair<double, FVector2d>(T, Rk));
				}
			}
			Ins.Sort([](const TPair<double, FVector2d>& X, const TPair<double, FVector2d>& Y) { return X.Key < Y.Key; });
			for (const TPair<double, FVector2d>& P : Ins) Out.Add(P.Value);
		}
	}

	bool InsideRings(const TArray<TArray<FVector2d>>& Rings, double X, double Y)
	{
		bool C = false;
		for (const TArray<FVector2d>& R : Rings)
		{
			const int32 N = R.Num();
			for (int32 i = 0, j = N - 1; i < N; j = i++)
			{
				if ((R[i].Y > Y) != (R[j].Y > Y) && X < (R[j].X - R[i].X) * (Y - R[i].Y) / (R[j].Y - R[i].Y) + R[i].X) C = !C;
			}
		}
		return C;
	}

	double EdgeDistance(const TArray<TArray<FVector2d>>& Rings, double X, double Y)
	{
		double Best = 1e30;
		for (const TArray<FVector2d>& R : Rings)
		{
			const int32 N = R.Num();
			for (int32 i = 0; i < N; ++i)
			{
				const FVector2d A = R[i], B = R[(i + 1) % N];
				const FVector2d E = B - A;
				const double L2 = E.X * E.X + E.Y * E.Y;
				const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(((X - A.X) * E.X + (Y - A.Y) * E.Y) / L2, 0.0, 1.0);
				Best = FMath::Min(Best, FMath::Sqrt(FMath::Square(A.X + E.X * T - X) + FMath::Square(A.Y + E.Y * T - Y)));
			}
		}
		return Best;
	}

	/** One pad: arms -> outline (engine polygon tools) -> triangulation -> heights, colours, aprons. Returns false when no pad can be made. */
	double PolyArea(const TArray<FGeneralPolygon2d>& L)
	{
		double A = 0.0;
		for (const FGeneralPolygon2d& P : L) { A += FMath::Abs(P.GetOuter().Area()); for (const FPolygon2d& H : P.GetHoles()) A -= FMath::Abs(H.Area()); }
		return A / (CM * CM);
	}

	bool WantDebug(const FHtsJunction& J)
	{
		static bool bInit = false; static bool bOn = false; static FVector2d P;
		if (!bInit)
		{
			bInit = true;
			const FString E = FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_PAD_DEBUG"));
			FString A, B;
			if (E.Split(TEXT(","), &A, &B)) { bOn = true; P = FVector2d(FCString::Atod(*A), FCString::Atod(*B)); }
		}
		return bOn && FVector2d::Distance(P, FVector2d(J.X, J.Y)) < 1.5;
	}

	bool BuildPad(const FHtsJunction& J, const TArray<FArm>& Arms, const FHtsMesherOptions& Opt, const FHtsHeightField* Ground, const FHtsMeshCells& CellsRef, FPadResult& Out)
	{
		const bool bDbg = WantDebug(J);
		const FVector2d C0(J.X, J.Y);
		int32 BestCls = 99;
		TArray<double> Halves;
		for (const FArm& A : Arms) { BestCls = FMath::Min(BestCls, A.Cls); Halves.Add(A.Half); }
		Halves.Sort([](double A, double B) { return A > B; });
		const double Fillet = Opt.FilletM[FMath::Clamp(BestCls, 0, 5)];
		const double CoreR = Halves.Num() > 1 ? Halves[1] : Halves[0];

		TArray<FGeneralPolygon2d> Stubs, Spill;
		TArray<TArray<FVector2d>> Inwards;
		for (const FArm& A : Arms)
		{
			TArray<FVector2d> In, OutW;
			SplitArm(A, C0, In, OutW);
			auto Local = [&](const TArray<FVector2d>& P) { TArray<FVector2d> L; for (const FVector2d& Q : P) L.Add((Q - C0) * CM); return L; };
			if (bDbg)
			{
				UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG arm road %d atStart %d cls %d half %.2f dir (%.2f, %.2f) prof %d rowp0 (%.2f, %.2f) rowp2 (%.2f, %.2f) rowp4 (%.2f, %.2f) rowwidth %.2f inward %d pts first (%.2f, %.2f) last (%.2f, %.2f)"),
					A.Road, A.bAtStart, A.Cls, A.Half, A.Dir.X, A.Dir.Y, A.Prof.Num(), A.RowP[0].X, A.RowP[0].Y, A.RowP[2].X, A.RowP[2].Y, A.RowP[4].X, A.RowP[4].Y,
					FVector2d::Distance(HtsXy(A.RowP[0]), HtsXy(A.RowP[4])), In.Num(), In[0].X, In[0].Y, In.Last().X, In.Last().Y);
			}
			StubRing(A, In, C0, Stubs);
			KeepOut(A, C0, Spill);
			Inwards.Add(In);
		}
		Band({ FVector2d(0, 0), FVector2d(2.0, 0) }, CoreR * CM, EPolygonOffsetEndType::Round, EPolygonOffsetJoinType::Round, Stubs);
		if (Stubs.Num() == 0) { Out.Why = 2; return false; }
		TArray<FGeneralPolygon2d> Union, Closed, Final, SpillU;
		if (!PolygonsUnion(Stubs, Union, true)) { Out.Why = 3; return false; }
		PolygonsOffsets(Fillet * CM, -Fillet * CM, Union, Closed, true, 2.0, EPolygonOffsetJoinType::Round, EPolygonOffsetEndType::Polygon, 10.0, 1.0);
		if (Spill.Num() > 0 && PolygonsUnion(Spill, SpillU, true)) PolygonsDifference(Closed, SpillU, Final);
		else Final = Closed;
		if (bDbg) UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG areas m2: stubs %.1f union %.1f closed %.1f spill %.1f final %.1f (stub polygons %d, union %d, closed %d, final %d); fillet %.1f core %.2f"), PolyArea(Stubs), PolyArea(Union), PolyArea(Closed), PolyArea(SpillU), PolyArea(Final), Stubs.Num(), Union.Num(), Closed.Num(), Final.Num(), Fillet, CoreR);
		if (Final.Num() == 0) Final = Closed;                                     // the keep-out quads swallowed a very small pad: use the closed outline as it is
		if (Final.Num() == 0) { Out.Why = 4; return false; }

		// rings (outer + holes) in metres around the pad centre, with the inner points of the end rows inserted
		TArray<TArray<FVector2d>> Rings;
		for (const FGeneralPolygon2d& GP : Final)
		{
			auto Ring = [&](const FPolygon2d& P)
			{
				TArray<FVector2d> M;
				for (const FVector2d& V : P.GetVertices()) M.Add(C0 + V / CM);
				TArray<FVector2d> Seamed;
				InsertSeamPoints(M, Arms, Seamed);
				if (Seamed.Num() >= 3) Rings.Add(MoveTemp(Seamed));
			};
			Ring(GP.GetOuter());
			for (const FPolygon2d& H : GP.GetHoles())
			{
				if (FMath::Abs(H.Area()) / (CM * CM) < HoleFillM2) continue;                    // a small hole between the roads is paved over (a notch of bare ground inside a pad looked like a mistake)
				Ring(H);
			}
		}
		if (Rings.Num() == 0) { Out.Why = 5; return false; }

		TArray<FVector2d> Verts;
		TArray<FIndex2i> Edges;
		for (const TArray<FVector2d>& R : Rings)
		{
			const int32 Base = Verts.Num();
			Verts.Append(R);
			for (int32 i = 0; i < R.Num(); ++i) Edges.Add(FIndex2i(Base + i, Base + (i + 1) % R.Num()));
		}
		// interior points: along every arm's centre line (inside the pad) and on a coarse grid
		TArray<FVector2d> Keep;
		for (const TArray<FVector2d>& In : Inwards)
		{
			double Acc = 0.0, Next = 1.5;
			for (int32 i = 0; i + 1 < In.Num(); ++i)
			{
				const double L = FVector2d::Distance(In[i], In[i + 1]);
				while (Next <= Acc + L && L > 1e-6)
				{
					const double T = (Next - Acc) / L;
					const FVector2d Q = In[i] + (In[i + 1] - In[i]) * T;
					if (InsideRings(Rings, Q.X, Q.Y) && EdgeDistance(Rings, Q.X, Q.Y) >= 0.4)
					{
						bool bFar = true;
						for (const FVector2d& K : Keep) { if (FVector2d::Distance(Q, K) < 1.0) { bFar = false; break; } }
						if (bFar) Keep.Add(Q);
					}
					Next += CenterStep;
				}
				Acc += L;
			}
		}
		if (InsideRings(Rings, C0.X, C0.Y)) { bool bFar = true; for (const FVector2d& K : Keep) { if (FVector2d::Distance(C0, K) < 1.0) bFar = false; } if (bFar) Keep.Add(C0); }
		Verts.Append(Keep);
		double MinX = 1e30, MaxX = -1e30, MinY = 1e30, MaxY = -1e30;
		for (const TArray<FVector2d>& R : Rings) for (const FVector2d& V : R) { MinX = FMath::Min(MinX, V.X); MaxX = FMath::Max(MaxX, V.X); MinY = FMath::Min(MinY, V.Y); MaxY = FMath::Max(MaxY, V.Y); }
		for (double X = FMath::FloorToDouble(MinX / GridM) * GridM; X <= MaxX; X += GridM)
		{
			for (double Y = FMath::FloorToDouble(MinY / GridM) * GridM; Y <= MaxY; Y += GridM)
			{
				if (!InsideRings(Rings, X, Y) || EdgeDistance(Rings, X, Y) < GridMargin) continue;
				bool bFar = true;
				for (const FVector2d& K : Keep) { if (FVector2d::Distance(FVector2d(X, Y), K) < 1.8) { bFar = false; break; } }
				if (bFar) Verts.Add(FVector2d(X, Y));
			}
		}
		TArray<FVector2d> LocalV;
		LocalV.Reserve(Verts.Num());
		for (const FVector2d& V : Verts) LocalV.Add((V - C0) * CM);
		FDelaunay2 Del;
		Del.bValidateEdges = false;                                         // as Geometry Script does: a ring that touches itself must not stop the pad
		Del.bAutomaticallyFixEdgesToDuplicateVertices = true;
		TArray<FIndex3i> CdTris;
		if (!Del.Triangulate(TArrayView<const FVector2d>(LocalV), TArrayView<const FIndex2i>(Edges))) { Out.Why = 6; return false; }
		CdTris = Del.GetFilledTriangles(TArrayView<const FIndex2i>(Edges), FDelaunay2::EFillMode::OddWinding);
		if (CdTris.Num() == 0) { Out.Why = 6; return false; }

		// vertex data
		const int32 NV = Verts.Num();
		TArray<double> Z, Wsum;
		TArray<FVector4d> Col;
		Z.Init(0.0, NV); Wsum.Init(0.0, NV); Col.Init(FVector4d(0, 0, 0, 0), NV);
		FVector4d CenCol(0, 0, 0, 0);
		for (const FArm& A : Arms) CenCol += FVector4d(A.RowC[2].R, A.RowC[2].G, A.RowC[2].B, A.RowC[2].A);
		CenCol /= Arms.Num();
		for (const FArm& A : Arms)
		{
			double D0, Z0;
			NearestOnProfile(A.Prof, HtsXy(A.RowP[2]), D0, Z0);
			const double ZOff = A.Prof.Num() >= 2 ? A.RowP[2].Z - Z0 : 0.0;
			const FVector4d Cc(A.RowC[2].R, A.RowC[2].G, A.RowC[2].B, 255.0);
			const FVector4d Ce(0.5 * (A.RowC[0].R + A.RowC[4].R), 0.5 * (A.RowC[0].G + A.RowC[4].G), 0.5 * (A.RowC[0].B + A.RowC[4].B), 255.0);
			for (int32 v = 0; v < NV; ++v)
			{
				double D, Zp;
				if (A.Prof.Num() >= 2) { NearestOnProfile(A.Prof, Verts[v], D, Zp); Zp += ZOff; }
				else { D = FVector2d::Distance(Verts[v], HtsXy(A.RowP[2])); Zp = A.RowP[2].Z; }
				const double W = 1.0 / FMath::Square(D + 0.5);
				const double T = EdgeShare * SmoothStep(0.45, 1.0, D / FMath::Max(A.Half, 0.5));
				Z[v] += W * Zp;
				Col[v] += W * (Cc * (1.0 - T) + Ce * T);
				Wsum[v] += W;
			}
		}
		TArray<int32> Seam;
		Seam.Init(-1, NV);
		for (int32 v = 0; v < NV; ++v)
		{
			Z[v] /= Wsum[v]; Col[v] /= Wsum[v];
			for (int32 a = 0; a < Arms.Num(); ++a)
			{
				for (int32 k = 0; k < 5; ++k)
				{
					if (FVector2d::Distance(Verts[v], HtsXy(Arms[a].RowP[k])) < SeamTol)
					{
						Z[v] = Arms[a].RowP[k].Z;
						Col[v] = FVector4d(Arms[a].RowC[k].R, Arms[a].RowC[k].G, Arms[a].RowC[k].B, 255.0);
						Seam[v] = a;
					}
				}
			}
		}
		Out.Key = CellsRef.KeyOf(J.X, J.Y);
		Out.Slot = HtsSlots::JunctionOfClass(BestCls);
		FHtsMeshBatch& B = Out.Pad;
		B.P.SetNum(NV); B.N.SetNum(NV); B.UV.SetNum(NV); B.C.SetNum(NV);
		for (int32 v = 0; v < NV; ++v)
		{
			B.P[v] = FVector3d(Verts[v].X, Verts[v].Y, Z[v]);
			B.N[v] = FVector3f(0, 0, 1);
			B.UV[v] = FVector2f(static_cast<float>(Verts[v].X - C0.X), static_cast<float>(Verts[v].Y - C0.Y));
			B.C[v] = FColor(static_cast<uint8>(FMath::Clamp(Col[v].X, 0.0, 255.0) + 0.5), static_cast<uint8>(FMath::Clamp(Col[v].Y, 0.0, 255.0) + 0.5), static_cast<uint8>(FMath::Clamp(Col[v].Z, 0.0, 255.0) + 0.5), 255);
		}
		TMap<uint64, TArray<int32, TInlineAllocator<2>>> EdgeUse;           // directed edges per undirected key, remembering the third vertex
		auto Key = [](int32 A, int32 Bv) { return (static_cast<uint64>(FMath::Min(A, Bv)) << 32) | static_cast<uint32>(FMath::Max(A, Bv)); };
		for (const FIndex3i& T : CdTris)
		{
			FIntVector Tri(T.A, T.B, T.C);
			const FVector3d &P0 = B.P[Tri.X], &P1 = B.P[Tri.Y], &P2 = B.P[Tri.Z];
			const double Cross = (P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X);
			if (FMath::Abs(Cross) < 1e-6) continue;
			if (Cross < 0.0) Swap(Tri.Y, Tri.Z);                              // the geometric normal points up
			B.Tris.Add(Tri);
			EdgeUse.FindOrAdd(Key(Tri.X, Tri.Y)).Add(Tri.Z);
			EdgeUse.FindOrAdd(Key(Tri.Y, Tri.Z)).Add(Tri.X);
			EdgeUse.FindOrAdd(Key(Tri.Z, Tri.X)).Add(Tri.Y);
		}
		if (B.Tris.Num() == 0) { Out.Why = 7; return false; }
		// aprons under the boundary edges that are not a seam to a road strip
		FHtsMeshBatch& Sk = Out.Skirt;
		for (const TPair<uint64, TArray<int32, TInlineAllocator<2>>>& KV : EdgeUse)
		{
			if (KV.Value.Num() != 1) continue;
			const int32 I = static_cast<int32>(KV.Key >> 32), Jv = static_cast<int32>(KV.Key & 0xFFFFFFFFu);
			if (Seam[I] >= 0 && Seam[I] == Seam[Jv]) continue;
			const FVector3d &P0 = B.P[I], &P1 = B.P[Jv], &Pk = B.P[KV.Value[0]];
			FVector2d E = HtsXy(P1) - HtsXy(P0);
			const double L = E.Size();
			if (L < 0.02) continue;
			FVector2d O(E.Y / L, -E.X / L);
			const FVector2d Mid = 0.5 * (HtsXy(P0) + HtsXy(P1));
			if (FVector2d::DotProduct(O, Mid - HtsXy(Pk)) < 0.0) O = -O;
			const bool bGround = Ground && Ground->IsValid();
			const double D0 = bGround ? FMath::Clamp(P0.Z - Ground->At(P0.X, P0.Y) + 0.05, SkirtMinM, SkirtMaxM) : SkirtMinM;      // down to the carved ground
			const double D1 = bGround ? FMath::Clamp(P1.Z - Ground->At(P1.X, P1.Y) + 0.05, SkirtMinM, SkirtMaxM) : SkirtMinM;
			const int32 Base = Sk.P.Num();
			Sk.P.Add(P0); Sk.P.Add(P1); Sk.P.Add(P0 - FVector3d(0, 0, D0)); Sk.P.Add(P1 - FVector3d(0, 0, D1));
			for (int32 q = 0; q < 4; ++q) Sk.N.Add(FVector3f(static_cast<float>(O.X), static_cast<float>(O.Y), 0.f));
			Sk.UV.Add(FVector2f(0, 0)); Sk.UV.Add(FVector2f(0, static_cast<float>(L))); Sk.UV.Add(FVector2f(static_cast<float>(D0), 0)); Sk.UV.Add(FVector2f(static_cast<float>(D1), static_cast<float>(L)));
			for (int32 q = 0; q < 4; ++q) Sk.C.Add(FColor(100, 255, 255, 255));
			FIntVector T1(Base, Base + 1, Base + 3), T2(Base, Base + 3, Base + 2);
			const FVector3d Cr = FVector3d::CrossProduct(P1 - P0, (P1 - FVector3d(0, 0, D1)) - P0);
			if (Cr.X * O.X + Cr.Y * O.Y < 0.0) { Swap(T1.Y, T1.Z); Swap(T2.Y, T2.Z); }
			Sk.Tris.Add(T1); Sk.Tris.Add(T2);
		}
		for (const FArm& A : Arms) Out.ArmKeys.Add((static_cast<uint64>(A.Road) << 1) | (A.bAtStart ? 1u : 0u));
		Out.bOk = true;
		return true;
	}
}

void FHtsPadBuilder::BuildAll(const FHtsRoadNetwork& Net, const TArray<FHtsJunction>& Junctions, const FHtsGeoRef& Geo, const TArray<FHtsStrip>& Strips, const TArray<double>& CutStart, const TArray<double>& CutEnd,
	const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& Stats, TSet<uint64>& OutCovered)
{
	// hash of the strip ends (a pad also takes any end that lies inside it)
	const double G = 32.0;
	struct FEnd { int32 Road; bool bAtStart; FVector2d Pos; };
	TMap<FIntPoint, TArray<FEnd>> EndGrid;
	for (int32 i = 0; i < Strips.Num(); ++i)
	{
		if (Strips[i].P.Num() < 2) continue;
		for (int32 k = 0; k < 2; ++k)
		{
			const FVector3d& P = k == 0 ? Strips[i].P[0] : Strips[i].P.Last();
			EndGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add({ i, k == 0, HtsXy(P) });
		}
	}
	const int32 NJ = Junctions.Num();
	Stats.Pads += NJ;
	TArray<FPadResult> Results;
	Results.SetNum(NJ);
	ParallelFor(NJ, [&](int32 ji)
	{
		const FHtsJunction& J = Junctions[ji];
		TArray<FArm> Arms;
		TSet<uint64> Have;
		auto AddArm = [&](int32 Road, bool bAtStart)
		{
			const FHtsStrip& St = Strips[Road];
			if (St.P.Num() < 2 || St.Lat.Num() == 0) return;
			const uint64 Key = (static_cast<uint64>(Road) << 1) | (bAtStart ? 1u : 0u);
			if (Have.Contains(Key)) return;
			FArm A;
			A.Road = Road; A.bAtStart = bAtStart; A.Cls = St.Cls; A.Half = St.Half;
			St.EndRow(bAtStart, A.RowP, A.RowC);
			const double Extra = bAtStart ? CutStart[Road] : CutEnd[Road];
			const double Reach = FVector2d::Distance(HtsXy(A.RowP[2]), FVector2d(J.X, J.Y));
			if (Reach > FMath::Min(Options.PadMaxArmM + Options.ExtraMaxM, J.R + 8.0 + Extra)) return;              // a road that stops far from the centre is not paved over
			const FVector2d T2 = bAtStart ? St.T[0] : St.T.Last();
			A.Dir = bAtStart ? -T2 : T2;
			const FHtsRoad& R = Net.Roads[Road];
			double Acc = 0.0;
			const int32 NP = R.Pts.Num();
			for (int32 q = 0; q < NP; ++q)
			{
				const FVector3d& P = bAtStart ? R.Pts[q] : R.Pts[NP - 1 - q];
				if (q) Acc += FVector2d::Distance(HtsXy(P), HtsXy(A.Prof.Last()));
				if (Acc > 60.0) break;
				A.Prof.Add(P);
			}
			Have.Add(Key);
			Arms.Add(MoveTemp(A));
		};
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri != INDEX_NONE) AddArm(Ri, A.Side == 0);
		}
		const FIntPoint Gc(FMath::FloorToInt(J.X / G), FMath::FloorToInt(J.Y / G));
		for (int32 di = -1; di <= 1; ++di) for (int32 dj = -1; dj <= 1; ++dj)
		{
			const TArray<FEnd>* Cell = EndGrid.Find(FIntPoint(Gc.X + di, Gc.Y + dj));
			if (!Cell) continue;
			for (const FEnd& E : *Cell) { if (FVector2d::Distance(E.Pos, FVector2d(J.X, J.Y)) <= J.R + 1.0) AddArm(E.Road, E.bAtStart); }
		}
		if (Arms.Num() < 2) { Results[ji].Why = 1; return; }
		BuildPad(J, Arms, Options, Ground, OutCells, Results[ji]);
	});
	int32 Why[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (FPadResult& R : Results)
	{
		if (!R.bOk) { Why[FMath::Clamp(R.Why, 0, 7)]++; continue; }
		++Stats.PadsBuilt;
		for (uint64 K : R.ArmKeys) OutCovered.Add(K);
		Stats.PadTris += OutCells.Add(R.Key, R.Pad, R.Slot);
		if (R.Skirt.Tris.Num() > 0) Stats.PadTris += OutCells.Add(R.Key, R.Skirt, HtsSlots::Skirt);
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("pads not built: fewer than two arms in reach %d, no stubs %d, union failed %d, empty after close %d, no rings %d, triangulation failed %d, no triangles %d, not tried %d"), Why[1], Why[2], Why[3], Why[4], Why[5], Why[6], Why[7], Why[0]);
}
