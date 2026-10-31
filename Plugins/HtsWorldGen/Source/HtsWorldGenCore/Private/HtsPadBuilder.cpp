#include "HtsPadBuilder.h"

#include "Async/ParallelFor.h"
#include "CompGeom/Delaunay2.h"
#include "CompGeom/PolygonTriangulation.h"
#include "Curve/GeneralPolygon2.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "Curve/PolygonOffsetUtils.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsRoadGraph.h"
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
	constexpr double SkirtMinM = 0.6, SkirtMaxM = 40.0;       // (a pad above a drop that the carve does not fill - a span pad - needs a deep wall)
	constexpr double HoleFillM2 = 60.0;         // holes of the pad outline smaller than this (m2) are filled
	constexpr double SealM = 0.9;                // roads this close to a pad (m) are reached by it: no slit between them
	constexpr double PathMaxTurnDeg = 120.0, PathMaxGrade = 0.25, PathMinM2 = 0.5;    // the turning paths paved between two arms: at most this sharp a turn, at most this steep along the path, pieces of at least this area (m2)
	constexpr int32 PathHullMaxCls = 2;         // up to this class (NH, SH, MDR) a pad may reach as far as its paths do; lower classes stay inside the hull of their rows (village grids touched each other)
	constexpr double GoreMaxGapM = 6.0, GoreMaxLenM = 14.0, GoreMaxAngleDeg = 100.0, GoreMinDepthM = 1.2;     // the wedge between two arms is paved on while their outer edges are closer than this, up to this far from the rows, where the ground in it lies this far below the road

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
		int32 Plugged = 0;            // bare holes between the roads and the pad that were paved over
		bool bPortal = false;            // a junction of a tunnel and its approach road: no ground plan for the carve
		int32 Mode = 0;               // how the outline had to be triangulated: 0 as designed, 1 without the corner rounding, 2 the raw outline, 3 ear clipping (see BuildPad)
		FVector2d At = FVector2d(0, 0);
		int32 Why = 0;                // 0 not tried, 1 fewer than two arms in reach, 2 no stub polygons, 3 union failed, 4 nothing left after the close, 5 no rings, 6 triangulation failed, 7 no triangles
		FIntPoint Key;
		int32 Slot = HtsSlots::Junction;
		FHtsMeshBatch Pad;
		FHtsMeshBatch Skirt;
		int32 WallTris = 0;                   // triangles of the surface steeper than Opt.PadWallDeg that went to the skirt slot
		FHtsPadHull Hull;
		int32 Cls = 99;                       // best class of the arms (the rank of the pad when two pads cover the same ground)
		double ClipM2 = 0.0;                  // ground given up to pads of higher rank
	};

	/**
	 * Two pads that pave the same ground (known issue A5): the surfaces of the pads of higher rank that overlap this one, as the first pass built them. This pad leaves their ground to them (the outline
	 * is clipped by their triangles), keeps their outline exact (no corner rounding on it), and meets them at their heights: a vertex on the seam takes the height of their surface, the ground within
	 * PcFeatherM of the seam is blended into it (no step, no ramp steeper than the two surfaces already are).
	 */
	struct FPadClipInput
	{
		TArray<FVector2d> Tris;               // their triangles near this pad, three points each (world metres)
		TArray<FVector3d> Seam;               // the edges of their outline inside this pad's first surface, two points each (world metres, with height)
	};
	constexpr double PcFeatherM = 4.0;
	constexpr double PcMaxDzM = 3.0;              // two surfaces further apart in height than this are a deck over a road (N28's business), not one ground paved twice
	constexpr int32 PcSeamId = 200000;            // Seam[] of a vertex on the seam to a pad of higher rank (no apron along it)

	/** Nearest point of a list of 3D segments (pairs) to a point in plan: distance and the height there. */
	double PcNearestOnSeam(const TArray<FVector3d>& Segs, const FVector2d& P, double& OutZ)
	{
		double Best = 1e30;
		OutZ = 0.0;
		for (int32 i = 0; i + 1 < Segs.Num(); i += 2)
		{
			const FVector2d A = HtsXy(Segs[i]), E = HtsXy(Segs[i + 1]) - A;
			const double L2 = E.SquaredLength();
			const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(P - A, E) / L2, 0.0, 1.0);
			const double D = FVector2d::Distance(P, A + E * T);
			if (D < Best) { Best = D; OutZ = Segs[i].Z + (Segs[i + 1].Z - Segs[i].Z) * T; }
		}
		return Best;
	}

	/** Barycentric test with a margin (plan); OutZ is the height of the triangle there. */
	bool PcInsideTri(const FVector3d& A, const FVector3d& B, const FVector3d& C, const FVector2d& P, double Margin, double& OutZ)
	{
		const FVector2d V0 = HtsXy(B) - HtsXy(A), V1 = HtsXy(C) - HtsXy(A), V2 = P - HtsXy(A);
		const double Den = V0.X * V1.Y - V0.Y * V1.X;
		if (FMath::Abs(Den) < 1e-9) return false;
		const double L1 = (V2.X * V1.Y - V2.Y * V1.X) / Den, L2 = (V0.X * V2.Y - V0.Y * V2.X) / Den, L0 = 1.0 - L1 - L2;
		if (L0 < Margin || L1 < Margin || L2 < Margin) return false;
		OutZ = L0 * A.Z + L1 * B.Z + L2 * C.Z;
		return true;
	}

	/** The roads that arm a junction, and whether one of them is a deck (the hull then belongs to the end of a bridge). */
	void FillHullArms(FHtsPadHull& Hull, const FHtsJunction& J, const FHtsRoadNetwork& Net)
	{
		Hull.ArmUids.Reset();
		Hull.bDeckArm = false;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			Hull.ArmUids.Add(A.Uid);
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri != INDEX_NONE && (Net.Roads[Ri].bBridge || Net.Roads[Ri].bTunnel || !Net.Roads[Ri].Structure.IsEmpty())) Hull.bDeckArm = true;
		}
	}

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

	/** The ground a strip really covers near the pad, as quads between consecutive stations (outer edge to outer edge): robust against folded bends and exact where the pad has to stop at a road. Only strips at the pad's height count (a bridge over the junction does not cut it). */
	void FootprintQuads(const FHtsStrip& St, const FVector2d& C0, double Radius, double PadZ, TArray<FGeneralPolygon2d>& Out)
	{
		const int32 Ns = St.Stations(), Nc = St.Columns();
		if (Ns < 2 || Nc < 2) return;
		for (int32 i = 0; i + 1 < Ns; ++i)
		{
			const FVector3d &L0 = St.Vert(i, 0), &R0 = St.Vert(i, Nc - 1), &L1 = St.Vert(i + 1, 0), &R1 = St.Vert(i + 1, Nc - 1);
			const FVector2d M = 0.25 * (HtsXy(L0) + HtsXy(R0) + HtsXy(L1) + HtsXy(R1));
			if (FVector2d::Distance(M, C0) > Radius) continue;
			const double Zm = 0.25 * (L0.Z + R0.Z + L1.Z + R1.Z);
			if (FMath::Abs(Zm - PadZ) > 3.0) continue;
			auto Cr = [](const FVector2d& A, const FVector2d& B, const FVector2d& C) { return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); };
			const double T1 = Cr(HtsXy(L0), HtsXy(L1), HtsXy(R1)), T2 = Cr(HtsXy(L0), HtsXy(R1), HtsXy(R0));
			if (T1 * T2 <= 0.0 || FMath::Abs(T1) + FMath::Abs(T2) < 1e-4) continue;          // a twisted or collapsed quad covers no ground
			TArray<FVector2d> Ring = { (HtsXy(L0) - C0) * CM, (HtsXy(L1) - C0) * CM, (HtsXy(R1) - C0) * CM, (HtsXy(R0) - C0) * CM };
			AddRing(Ring, Out);
		}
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

	bool WantHoleLog()
	{
		static const bool bOn = !FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_PAD_HOLES")).IsEmpty();
		return bOn;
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

	/** Convex hull (Andrew's monotone chain), counter-clockwise. */
	void ConvexHull2D(TArray<FVector2d> P, TArray<FVector2d>& Out)
	{
		Out.Reset();
		if (P.Num() < 3) { Out = P; return; }
		P.Sort([](const FVector2d& A, const FVector2d& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		auto Cr = [](const FVector2d& O, const FVector2d& A, const FVector2d& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
		TArray<FVector2d> H;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			while (H.Num() >= 2 && Cr(H[H.Num() - 2], H.Last(), P[i]) <= 0.0) H.Pop();
			H.Add(P[i]);
		}
		const int32 Lower = H.Num() + 1;
		for (int32 i = P.Num() - 2; i >= 0; --i)
		{
			while (H.Num() >= Lower && Cr(H[H.Num() - 2], H.Last(), P[i]) <= 0.0) H.Pop();
			H.Add(P[i]);
		}
		H.Pop();
		Out = H;
	}

	/** Distance from P to the nearest of the segments (flat list: a0, b0, a1, b1 ...). */
	double DistToSegments(const TArray<FVector2d>& Segs, const FVector2d& P)
	{
		double Best = 1e30;
		for (int32 i = 0; i + 1 < Segs.Num(); i += 2)
		{
			const FVector2d &A = Segs[i], &B = Segs[i + 1];
			const FVector2d E = B - A;
			const double L2 = E.X * E.X + E.Y * E.Y;
			const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(P - A, E) / L2, 0.0, 1.0);
			Best = FMath::Min(Best, FVector2d::Distance(P, A + E * T));
		}
		return Best;
	}

	/**
	 * Rounds the sharp convex corners of a ring (the tip of a hairpin pad is an arrow): a corner whose interior angle is below MaxDeg is replaced by an arc of radius R tangent to both edges.
	 * Corners that lie on a protected segment (the end rows of the roads, the edges of the road strips that the pad has to meet exactly) stay as they are.
	 */
	void RoundConvexCorners(TArray<FVector2d>& Ring, const TArray<FVector2d>& Protect, double R, double MaxDeg, int32& OutRounded)
	{
		const int32 N = Ring.Num();
		if (N < 4 || R < 0.3) return;
		double Area2 = 0.0;
		for (int32 i = 0; i < N; ++i) { const FVector2d &A = Ring[i], &B = Ring[(i + 1) % N]; Area2 += A.X * B.Y - B.X * A.Y; }
		const double Orient = Area2 >= 0.0 ? 1.0 : -1.0;
		TArray<FVector2d> Out;
		Out.Reserve(N + 16);
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2d &P = Ring[(i + N - 1) % N], &V = Ring[i], &Nx = Ring[(i + 1) % N];
			const FVector2d E1 = P - V, E2 = Nx - V;
			const double L1 = E1.Size(), L2 = E2.Size();
			bool bRound = false;
			if (L1 > 0.4 && L2 > 0.4)
			{
				const FVector2d U1 = E1 / L1, U2 = E2 / L2;
				const double Cr = ((V.X - P.X) * (Nx.Y - V.Y) - (V.Y - P.Y) * (Nx.X - V.X)) * Orient;           // > 0: a convex corner
				const double Theta = FMath::Acos(FMath::Clamp(FVector2d::DotProduct(U1, U2), -1.0, 1.0));       // interior angle
				if (Cr > 1e-6 && Theta < FMath::DegreesToRadians(MaxDeg) && Theta > FMath::DegreesToRadians(8.0) && DistToSegments(Protect, V) > 0.12)
				{
					const double TanH = FMath::Tan(0.5 * Theta);
					double D = R / TanH;
					const double DMax = 0.45 * FMath::Min(L1, L2);
					double Rr = R;
					if (D > DMax) { D = DMax; Rr = D * TanH; }
					if (Rr >= 0.3)
					{
						const FVector2d T1 = V + U1 * D, T2 = V + U2 * D;
						FVector2d Bis = U1 + U2;
						const double BL = Bis.Size();
						if (BL > 1e-6)
						{
							Bis /= BL;
							const FVector2d C = V + Bis * (Rr / FMath::Sin(0.5 * Theta));
							const double A1 = FMath::Atan2(T1.Y - C.Y, T1.X - C.X);
							double Da = FMath::Atan2(T2.Y - C.Y, T2.X - C.X) - A1;
							while (Da > PI) Da -= 2.0 * PI;
							while (Da < -PI) Da += 2.0 * PI;
							const int32 Steps = FMath::Max(3, FMath::CeilToInt(FMath::Abs(Da) / 0.2));
							Out.Add(T1);
							for (int32 k = 1; k < Steps; ++k) { const double A = A1 + Da * k / Steps; Out.Add(C + FVector2d(FMath::Cos(A), FMath::Sin(A)) * Rr); }
							Out.Add(T2);
							bRound = true;
							++OutRounded;
						}
					}
				}
			}
			if (!bRound) Out.Add(V);
		}
		Ring = MoveTemp(Out);
	}

	double RingSignedArea(const TArray<FVector2d>& R)
	{
		double A = 0.0;
		for (int32 i = 0, n = R.Num(); i < n; ++i) { const FVector2d &P = R[i], &Q = R[(i + 1) % n]; A += P.X * Q.Y - Q.X * P.Y; }
		return 0.5 * A;
	}

	constexpr double RingEps = 0.012;          // m: points of an outline closer than this are one point
	constexpr double TouchEps = 0.008;         // m: a point this close to an edge of the outline lies on it

	/** Repeated points and zero-width spikes (the ring runs out and back along one line) out of one ring, until it is stable. */
	void CleanRing(TArray<FVector2d>& R)
	{
		const double E2 = RingEps * RingEps;
		bool bChanged = true;
		int32 Guard = 0;
		while (bChanged && R.Num() >= 3 && ++Guard < 400)
		{
			bChanged = false;
			for (int32 i = 0; i < R.Num() && R.Num() >= 3; )
			{
				const int32 j = (i + 1) % R.Num();
				if (FVector2d::DistSquared(R[i], R[j]) < E2) { R.RemoveAt(j); bChanged = true; if (j < i) --i; }
				else ++i;
			}
			for (int32 i = 0; i < R.Num() && R.Num() >= 3; )
			{
				const int32 n = R.Num();
				const FVector2d &P = R[(i + n - 1) % n], &V = R[i], &Nx = R[(i + 1) % n];
				const FVector2d A = V - P, B = Nx - V;
				const double LA = A.Size(), LB = B.Size();
				bool bSpike = true;
				if (LA > 1e-9 && LB > 1e-9)
				{
					const double Dt = (A.X * B.X + A.Y * B.Y) / (LA * LB);
					const double Cr = FMath::Abs(A.X * B.Y - A.Y * B.X) / (LA * LB);
					bSpike = Dt < 0.0 && Cr < 0.02;
				}
				if (bSpike) { R.RemoveAt(i); bChanged = true; if (i > 0) --i; }
				else ++i;
			}
		}
	}

	/**
	 * Makes the outline fit for the constrained triangulation: no repeated points, no zero-width spikes, a ring that touches itself at a point is split into loops (slivers are dropped),
	 * and an edge that passes through a point of the outline is split there (a constrained edge cannot pass through a vertex).
	 */
	void CleanRings(TArray<TArray<FVector2d>>& Rings)
	{
		const double E2 = RingEps * RingEps;
		for (TArray<FVector2d>& R : Rings) CleanRing(R);
		for (int32 ri = 0; ri < Rings.Num(); ++ri)
		{
			for (int32 Guard = 0; Guard < 64; ++Guard)
			{
				const int32 n = Rings[ri].Num();
				int32 Si = -1, Sj = -1;
				for (int32 i = 0; i < n && Si < 0; ++i)
					for (int32 j = i + 2; j < n; ++j)
					{
						if (i == 0 && j == n - 1) continue;
						if (FVector2d::DistSquared(Rings[ri][i], Rings[ri][j]) < E2) { Si = i; Sj = j; break; }
					}
				if (Si < 0) break;
				TArray<FVector2d> Loop, Rest;
				for (int32 k = Si; k < Sj; ++k) Loop.Add(Rings[ri][k]);
				for (int32 k = 0; k <= Si; ++k) Rest.Add(Rings[ri][k]);
				for (int32 k = Sj + 1; k < n; ++k) Rest.Add(Rings[ri][k]);
				Rings[ri] = MoveTemp(Rest);
				CleanRing(Rings[ri]);
				CleanRing(Loop);
				if (Loop.Num() >= 3 && FMath::Abs(RingSignedArea(Loop)) >= 0.02) Rings.Add(MoveTemp(Loop));
			}
		}
		Rings.RemoveAll([](const TArray<FVector2d>& R) { return R.Num() < 3 || FMath::Abs(RingSignedArea(R)) < 0.02; });
		struct FIns { int32 Ring; int32 Edge; double T; FVector2d P; };
		TArray<FIns> Ins;
		for (int32 a = 0; a < Rings.Num(); ++a)
		{
			for (int32 i = 0; i < Rings[a].Num(); ++i)
			{
				const FVector2d V = Rings[a][i];
				for (int32 b = 0; b < Rings.Num(); ++b)
				{
					const TArray<FVector2d>& Rb = Rings[b];
					const int32 m = Rb.Num();
					for (int32 j = 0; j < m; ++j)
					{
						if (a == b && (j == i || (j + 1) % m == i)) continue;
						const FVector2d &A = Rb[j], &B = Rb[(j + 1) % m];
						const FVector2d E = B - A;
						const double L2 = E.X * E.X + E.Y * E.Y;
						if (L2 < E2) continue;
						const double T = FVector2d::DotProduct(V - A, E) / L2;
						if (T <= 0.0 || T >= 1.0) continue;
						if (FVector2d::Distance(V, A + E * T) > TouchEps) continue;
						if (FVector2d::DistSquared(V, A) < E2 || FVector2d::DistSquared(V, B) < E2) continue;
						Ins.Add({ b, j, T, V });
					}
				}
			}
		}
		Ins.Sort([](const FIns& X, const FIns& Y) { if (X.Ring != Y.Ring) return X.Ring < Y.Ring; if (X.Edge != Y.Edge) return X.Edge > Y.Edge; return X.T > Y.T; });
		for (const FIns& I : Ins) Rings[I.Ring].Insert(I.P, I.Edge + 1);
	}

	/** A vertex of a road strip that the pad meets: the outer columns along the footprint and every column of the end rows (position, height, colour, which strip). */
	struct FStripV { FVector2d P; double Z; FColor C; int32 Strip; };

	struct FStripVGrid
	{
		TArray<FStripV> V;
		TMap<uint64, TArray<int32>> Cells;
		static constexpr double CellM = 0.5;
		static uint64 KeyOf(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 4000000)) << 32) | static_cast<uint32>(Y + 4000000); }
		void Add(const FStripV& X) { const int32 I = V.Add(X); Cells.FindOrAdd(KeyOf(FMath::FloorToInt(X.P.X / CellM), FMath::FloorToInt(X.P.Y / CellM))).Add(I); }
		int32 Nearest(const FVector2d& Q, double Tol) const
		{
			int32 Best = -1;
			double BestD = Tol * Tol;
			const int32 Cx = FMath::FloorToInt(Q.X / CellM), Cy = FMath::FloorToInt(Q.Y / CellM);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = Cells.Find(KeyOf(Cx + dx, Cy + dy));
				if (!L) continue;
				for (int32 I : *L) { const double D = FVector2d::DistSquared(V[I].P, Q); if (D <= BestD) { BestD = D; Best = I; } }
			}
			return Best;
		}
		void NearSegment(const FVector2d& A, const FVector2d& B, double Tol, TArray<int32>& Out) const
		{
			Out.Reset();
			const double L = FVector2d::Distance(A, B);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(L / (0.5 * CellM)));
			TSet<int32> Seen;
			for (int32 k = 0; k <= Steps; ++k)
			{
				const FVector2d P = A + (B - A) * (static_cast<double>(k) / Steps);
				const int32 Cx = FMath::FloorToInt(P.X / CellM), Cy = FMath::FloorToInt(P.Y / CellM);
				for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
				{
					const TArray<int32>* C = Cells.Find(KeyOf(Cx + dx, Cy + dy));
					if (!C) continue;
					for (int32 I : *C) { if (!Seen.Contains(I)) { Seen.Add(I); Out.Add(I); } }
				}
			}
		}
	};

	/** The outline meets the road strips exactly: a ring vertex within 2.5 cm of a strip vertex IS that vertex, and every strip vertex that lies on a ring edge becomes a vertex of the ring (no T junction, no crack, no step). */
	void SnapRingToStrips(TArray<FVector2d>& Ring, const FStripVGrid& G)
	{
		if (G.V.Num() == 0 || Ring.Num() < 3) return;
		for (FVector2d& Q : Ring) { const int32 I = G.Nearest(Q, 0.025); if (I >= 0) Q = G.V[I].P; }
		TArray<FVector2d> Out;
		const int32 N = Ring.Num();
		TArray<int32> Cand;
		for (int32 e = 0; e < N; ++e)
		{
			const FVector2d A = Ring[e], B = Ring[(e + 1) % N];
			Out.Add(A);
			const FVector2d E = B - A;
			const double L2 = E.X * E.X + E.Y * E.Y;
			if (L2 < 1e-4) continue;
			G.NearSegment(A, B, 0.015, Cand);
			TArray<TPair<double, FVector2d>> Ins;
			for (int32 Ci : Cand)
			{
				const FVector2d& Q = G.V[Ci].P;
				const double T = FVector2d::DotProduct(Q - A, E) / L2;
				if (T <= 0.0 || T >= 1.0) continue;
				if (FVector2d::DistSquared(Q, A) < 1e-4 || FVector2d::DistSquared(Q, B) < 1e-4) continue;
				if (FVector2d::Distance(Q, A + E * T) > 0.015) continue;
				Ins.Add(TPair<double, FVector2d>(T, Q));
			}
			Ins.Sort([](const TPair<double, FVector2d>& X, const TPair<double, FVector2d>& Y) { return X.Key < Y.Key; });
			for (const TPair<double, FVector2d>& P : Ins) { if (FVector2d::DistSquared(P.Value, Out.Last()) > 1e-8) Out.Add(P.Value); }
		}
		Ring = MoveTemp(Out);
	}

	/** The point at arc length S along an open path and the unit tangent there (the end of the path when S runs past it). */
	void PathAt(const TArray<FVector2d>& Path, double S, FVector2d& OutP, FVector2d& OutT)
	{
		OutP = Path.Num() ? Path.Last() : FVector2d(0, 0);
		OutT = FVector2d(1, 0);
		double Acc = 0.0;
		for (int32 i = 0; i + 1 < Path.Num(); ++i)
		{
			const FVector2d E = Path[i + 1] - Path[i];
			const double Len = E.Size();
			if (Len < 1e-9) continue;
			OutT = E / Len;
			if (Acc + Len >= S) { OutP = Path[i] + OutT * (S - Acc); return; }
			Acc += Len;
		}
	}

	/** True when no two edges of the ring (not neighbours) cross: the paving ring along two curved roads may fold over itself where they bend towards each other. */
	bool RingIsSimple(const TArray<FVector2d>& R)
	{
		const int32 N = R.Num();
		auto Cr = [](const FVector2d& A, const FVector2d& B, const FVector2d& C) { return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); };
		for (int32 i = 0; i < N; ++i)
		{
			for (int32 j = i + 2; j < N; ++j)
			{
				if (i == 0 && j == N - 1) continue;
				const FVector2d &A = R[i], &B = R[(i + 1) % N], &C = R[j], &D = R[(j + 1) % N];
				if (Cr(A, B, C) * Cr(A, B, D) < 0.0 && Cr(C, D, A) * Cr(C, D, B) < 0.0) return false;
			}
		}
		return true;
	}


	bool BuildPad(const FHtsJunction& J, const TArray<FArm>& Arms, const FHtsMesherOptions& Opt, const FHtsHeightField* Ground, const FHtsMeshCells& CellsRef, const TArray<FHtsStrip>& Strips, const TMap<FIntPoint, TArray<int32>>& StripGrid, const FPadClipInput* Clip, FPadResult& Out)
	{
		const bool bDbg = WantDebug(J);
		const FVector2d C0(J.X, J.Y);
		int32 BestCls = 99;
		TArray<double> Halves;
		for (const FArm& A : Arms) { BestCls = FMath::Min(BestCls, A.Cls); Halves.Add(A.Half); }
		Out.Cls = BestCls;
		Halves.Sort([](double A, double B) { return A > B; });
		const double Fillet = Opt.FilletM[FMath::Clamp(BestCls, 0, 5)];
		double CoreR = Halves.Num() > 1 ? Halves[1] : Halves[0];
		if (J.bDeadEnd) CoreR = FMath::Max(CoreR, J.CoreR);                          // the turning area of a dead end is a disc wider than the road

		TArray<FGeneralPolygon2d> Stubs, Spill;
		TArray<TArray<FVector2d>> Inwards, Outwards;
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
			Inwards.Add(In);
			Outwards.Add(OutW);
		}
		// the wedge between two neighbouring arms (node, the corner of one row, the corner of the next one) is paved up to the rows: no sliver of bare ground is left where two roads leave side by side
		{
			struct FDir { double Ang; int32 Idx; };
			TArray<FDir> Order;
			for (int32 i = 0; i < Arms.Num(); ++i) { const FVector2d V = HtsXy(Arms[i].RowP[2]) - C0; Order.Add({ FMath::Atan2(V.Y, V.X), i }); }
			Order.Sort([](const FDir& A, const FDir& B) { return A.Ang < B.Ang; });
			const int32 N = Order.Num();
			auto Corner = [&](const FArm& Ar, bool bCcw)
			{
				const FVector2d Rc = HtsXy(Ar.RowP[2]) - C0;
				const FVector2d P0 = HtsXy(Ar.RowP[0]), P4 = HtsXy(Ar.RowP[4]);
				const bool b0Ccw = (Rc.X * (P0.Y - C0.Y) - Rc.Y * (P0.X - C0.X)) > 0.0;
				return (b0Ccw == bCcw) ? P0 : P4;
			};
			for (int32 q = 0; q < N && N >= 2; ++q)
			{
				const FArm &A = Arms[Order[q].Idx], &B = Arms[Order[(q + 1) % N].Idx];
				double Gap = Order[(q + 1) % N].Ang - Order[q].Ang;
				if (Gap <= 0.0) Gap += 2.0 * PI;
				if (Gap >= FMath::DegreesToRadians(170.0)) continue;
				const FVector2d CA = Corner(A, true), CB = Corner(B, false);
				if (FVector2d::Distance(CA, CB) > 9.0) continue;
				TArray<FVector2d> Ring = { FVector2d(0, 0), (CA - C0) * CM, (CB - C0) * CM };
				AddRing(Ring, Stubs);
				// the wedge goes on along the two roads while their outer edges are closer than GoreMaxGapM, where the ground in it lies below the road: the bare wedge beside a fork was a pit with vertical walls
				// (acceptance N26 beside a deck, N27 elsewhere: 877 forks on the Uttarakhand map, producer 2026-10-22, the bridge end at 1562 / 2306)
				const int32 Ia = Order[q].Idx, Ib = Order[(q + 1) % N].Idx;
				if (Opt.bPadWedge && Gap <= FMath::DegreesToRadians(GoreMaxAngleDeg) && Ground && Ground->IsValid() && Outwards.IsValidIndex(Ia) && Outwards.IsValidIndex(Ib) && Outwards[Ia].Num() >= 2 && Outwards[Ib].Num() >= 2)
				{
					auto Sign = [&](const TArray<FVector2d>& Path, const FVector2d& Corner)
					{
						const FVector2d T0 = (Path[1] - Path[0]).GetSafeNormal();
						return FVector2d::DotProduct(Corner - Path[0], FVector2d(-T0.Y, T0.X)) >= 0.0 ? 1.0 : -1.0;
					};
					const double Sa = Sign(Outwards[Ia], CA), Sb = Sign(Outwards[Ib], CB);
					TArray<FVector2d> EdgeA, EdgeB;
					bool bPit = false;
					for (double S = 2.0; S <= GoreMaxLenM + 1e-6; S += 2.0)
					{
						FVector2d Pa, Ta, Pb, Tb;
						PathAt(Outwards[Ia], S, Pa, Ta);
						PathAt(Outwards[Ib], S, Pb, Tb);
						const FVector2d Ea = Pa + FVector2d(-Ta.Y, Ta.X) * (Sa * A.Half), Eb = Pb + FVector2d(-Tb.Y, Tb.X) * (Sb * B.Half);     // exactly on the outer edge of the roads: the footprints of the strips are cut out afterwards, and an inset left slivers of a few cm in the pad (a non-manifold edge at a five-arm node)
						EdgeA.Add(Ea); EdgeB.Add(Eb);
						const FVector2d Mid = 0.5 * (Ea + Eb);
						if (J.Z - Ground->At(Mid.X, Mid.Y) >= GoreMinDepthM) bPit = true;
						if (FVector2d::Distance(Ea, Eb) >= GoreMaxGapM) break;
					}
					if (bPit)
					{
						TArray<FVector2d> Gore = { FVector2d(0, 0), (CA - C0) * CM };
						for (const FVector2d& E : EdgeA) Gore.Add((E - C0) * CM);
						for (int32 k = EdgeB.Num() - 1; k >= 0; --k) Gore.Add((EdgeB[k] - C0) * CM);
						Gore.Add((CB - C0) * CM);
						if (RingIsSimple(Gore)) AddRing(Gore, Stubs);
					}
				}
			}
		}
		// the turning paths: the way from every arm into every other one is paved along the cubic the road graph's lanes take (row middle to row middle, handles along the roads, the graph's handle
		// length), as wide as the narrower road, so the wheels of a truck on any lane find the surface (acceptance N45; the hero road, game 1242, 3837: the inner lane of the bend through a node ran
		// 2 m past the pad's edge, the truck stood with its left wheels 0.5 m down it). Not for turns sharper than PathMaxTurnDeg (but the hairpin of a switchback, below) or paths too steep to drive (those stay N45 / T24 findings).
		if (Opt.bPadPaths)
		{
			TArray<FGeneralPolygon2d> PathBands;
			TArray<FVector2d> Corners = { FVector2d(0, 0) }, Hull;
			const FHtsRoadGraphOptions GraphRules;             // the graph's own hairpin rule, so the paving follows the path its lanes take
			for (int32 a = 0; a < Arms.Num(); ++a)
			{
				for (int32 b = a + 1; b < Arms.Num(); ++b)
				{
					const FArm &A = Arms[a], &B = Arms[b];
					const FVector2d P0 = HtsXy(A.RowP[2]), P3 = HtsXy(B.RowP[2]), D0 = A.Dir, D3 = -B.Dir;
					const double Chord = FVector2d::Distance(P0, P3), Dz = FMath::Abs(A.RowP[2].Z - B.RowP[2].Z);
					const double Theta = FMath::Abs(FMath::UnwindRadians(FMath::Atan2(D3.Y, D3.X) - FMath::Atan2(D0.Y, D0.X)));
					if (Chord < 0.5) continue;
					const double Handle = Chord * (1.0 / 3.0 + (1.0 / 3.0) * Theta / PI);
					double Handle0 = Handle, Handle3 = Handle;
					// the two legs of a switchback leave the node side by side at different heights: the graph's path reaches for the node and loops round it (game 774, 3490 and 766, 3461: the
					// loop ran out over bare ground, the truck pitched to -25 degrees); its grade is the height over the length of the loop, not over the short chord between the mouths
					const bool bHairpin = GraphRules.HairpinChordGrade > 0.0 && Theta > FMath::DegreesToRadians(GraphRules.HairpinTurnDeg) && Dz > GraphRules.HairpinChordGrade * Chord;
					if (bHairpin)
					{
						Handle0 = FMath::Max(Handle, FMath::Min(1.2 * FVector2d::DotProduct(C0 - P0, D0), GraphRules.HairpinHandleMaxM));
						Handle3 = FMath::Max(Handle, FMath::Min(1.2 * FVector2d::DotProduct(P3 - C0, D3), GraphRules.HairpinHandleMaxM));
					}
					else if (Theta > FMath::DegreesToRadians(PathMaxTurnDeg) && BestCls > PathHullMaxCls) continue;     // (a main road junction paves every turn its graph makes: game 936, 3545, a switchback node, looped 15 m out over bare ground)
					const FVector2d P1 = P0 + D0 * Handle0, P2 = P3 - D3 * Handle3;
					TArray<FVector2d> Path;
					double Len = 0.0;
					for (int32 k = 0; k <= 16; ++k)
					{
						const double T = k / 16.0, U = 1.0 - T;
						const FVector2d Q = U * U * U * P0 + 3.0 * U * U * T * P1 + 3.0 * U * T * T * P2 + T * T * T * P3;
						if (k) Len += FVector2d::Distance(Q, C0 + Path.Last() / CM);
						Path.Add((Q - C0) * CM);
					}
					if (Dz > PathMaxGrade * Len) continue;
					if (bHairpin || BestCls <= PathHullMaxCls) Corners.Append(Path);   // the loop round the node, and every path of a main road junction, is the junction's own ground (game 929, 3556: the S of a switchback node was clipped away)
					Band(Path, FMath::Min(A.Half, B.Half) * CM, EPolygonOffsetEndType::Butt, EPolygonOffsetJoinType::Round, PathBands);
				}
			}
			// only inside the hull of the rows (and the hairpin loops): the paths fill the junction's own inner corners and never reach a neighbouring pad (village grids: 1,143 new overlaps and
			// 568 non-manifold edges without it)
			for (const FArm& A : Arms) { Corners.Add((HtsXy(A.RowP[0]) - C0) * CM); Corners.Add((HtsXy(A.RowP[4]) - C0) * CM); }
			ConvexHull2D(Corners, Hull);
			TArray<FGeneralPolygon2d> HullPoly, Clipped;
			AddRing(Hull, HullPoly);
			// and only what they add: the bands minus the pad as it stands, pieces under PathMinM2 left out (a sliver along the outline gave the outline repeated and spiked points, and a hole under a path)
			TArray<FGeneralPolygon2d> Base, Extra;
			if (PathBands.Num() > 0 && HullPoly.Num() > 0 && PolygonsIntersection(PathBands, HullPoly, Clipped) && PolygonsUnion(Stubs, Base, true) && PolygonsDifference(Clipped, Base, Extra))
			{
				for (const FGeneralPolygon2d& P : Extra) { if (PolyArea({ P }) >= PathMinM2) Stubs.Add(P); }
			}
		}
		Band({ FVector2d(0, 0), FVector2d(2.0, 0) }, CoreR * CM, EPolygonOffsetEndType::Round, EPolygonOffsetJoinType::Round, Stubs);
		if (Stubs.Num() == 0) { Out.Why = 2; return false; }
		TArray<FGeneralPolygon2d> Union, Union1, Closed, Filled, Final, SpillU, Dil, Touch;
		if (!PolygonsUnion(Stubs, Union, true)) { Out.Why = 3; return false; }
		FStripVGrid SV;
		// the real footprints of the strips near the pad: the pad stops where a road is, and it reaches every road it touches
		{
			double Reach = J.R;
			for (const FArm& A : Arms) Reach = FMath::Max(Reach, FVector2d::Distance(HtsXy(A.RowP[2]), C0));
			const double Radius = FMath::Min(70.0, Reach + 16.0);
			TSet<int32> Near;
			const int32 Gx = FMath::FloorToInt(C0.X / 32.0), Gy = FMath::FloorToInt(C0.Y / 32.0), Span = FMath::CeilToInt(Radius / 32.0);
			for (int32 dx = -Span; dx <= Span; ++dx) for (int32 dy = -Span; dy <= Span; ++dy)
			{
				if (const TArray<int32>* L = StripGrid.Find(FIntPoint(Gx + dx, Gy + dy))) for (int32 Si : *L) Near.Add(Si);
			}
			TArray<FGeneralPolygon2d> Quads;
			for (int32 Si : Near) FootprintQuads(Strips[Si], C0, Radius, J.Z, Quads);
			if (Quads.Num() > 0) PolygonsUnion(Quads, SpillU, true);
			for (int32 Si : Near)
			{
				const FHtsStrip& St = Strips[Si];
				const int32 Ns = St.Stations(), Nc = St.Columns();
				if (Ns < 2 || Nc < 2) continue;
				for (int32 i = 0; i < Ns; ++i)
				{
					const int32 Step = (i == 0 || i == Ns - 1) ? 1 : Nc - 1;
					for (int32 Col = 0; Col < Nc; Col += Step)
					{
						const FVector3d V = St.Vert(i, Col);
						if (FVector2d::Distance(HtsXy(V), C0) > Radius + 2.0 || FMath::Abs(V.Z - J.Z) > 3.5) continue;
						SV.Add({ HtsXy(V), V.Z, St.C[i * Nc + Col], Si });
					}
				}
			}
		}
		// the parts of those roads within SealM of the pad body join it before the kerb returns are rounded off: no sliver of bare ground is left between the pad and a road beside it
		Union1 = Union;
		if (SpillU.Num() > 0 && PolygonsOffsets(SealM * CM, 0.0, Union, Dil, true, 2.0, EPolygonOffsetJoinType::Round, EPolygonOffsetEndType::Polygon, 10.0, 1.0) && PolygonsIntersection(SpillU, Dil, Touch) && Touch.Num() > 0)
		{
			TArray<FGeneralPolygon2d> Both = Union;
			Both.Append(Touch);
			if (!PolygonsUnion(Both, Union1, true)) Union1 = Union;
		}
		PolygonsOffsets(Fillet * CM, -Fillet * CM, Union1, Closed, true, 2.0, EPolygonOffsetJoinType::Round, EPolygonOffsetEndType::Polygon, 10.0, 1.0);
		if (Closed.Num() == 0) Closed = Union1;                                    // the close left nothing (a pad of a few square metres, a degenerate union): the unrounded outline is better than no pad
		// a small hole between the roads is paved over (a notch of bare ground inside a pad looked like a mistake); done before the roads are cut out so that their ground stays free
		for (const FGeneralPolygon2d& GP : Closed)
		{
			FGeneralPolygon2d G(GP.GetOuter());
			for (const FPolygon2d& H : GP.GetHoles()) { if (FMath::Abs(H.Area()) / (CM * CM) >= HoleFillM2) G.AddHole(H, false, false); }
			Filled.Add(G);
		}
		// ground left bare inside the pad and the roads that run into it (a lens between two lanes that meet at the pad, a gap between a lane and the kerb return) is paved over: a small island between roads looked like a hole in the surface
		if (SpillU.Num() > 0)
		{
			TArray<FGeneralPolygon2d> Both = Filled, Whole;
			Both.Append(SpillU);
			if (PolygonsUnion(Both, Whole, true))
			{
				TArray<FVector2d> PadEdges;                                    // the pad's own outline (flat list of segments, cm)
				for (const FGeneralPolygon2d& GP : Filled)
				{
					auto AddSegs = [&](const FPolygon2d& Pg) { const int32 Nv = Pg.VertexCount(); for (int32 v = 0; v < Nv; ++v) { PadEdges.Add(Pg[v]); PadEdges.Add(Pg[(v + 1) % Nv]); } };
					AddSegs(GP.GetOuter());
					for (const FPolygon2d& H : GP.GetHoles()) AddSegs(H);
				}
				TArray<FGeneralPolygon2d> Plugs;
				for (const FGeneralPolygon2d& GP : Whole)
				{
					for (const FPolygon2d& H : GP.GetHoles())
					{
						const double A = FMath::Abs(H.Area()) / (CM * CM);
						if (A < 0.05 || A > HoleFillM2) continue;
						// only a hole that lies against the pad's outline is the pad's business (holes between the roads alone are left)
						bool bAtPad = false;
						const int32 Nv = H.VertexCount();
						for (int32 v = 0; v < Nv && !bAtPad; ++v) { if (DistToSegments(PadEdges, H[v]) < 3.0) bAtPad = true; }
						if (!bAtPad) continue;
						TArray<FVector2d> Ring;
						for (int32 v = 0; v < Nv; ++v) Ring.Add(H[v]);
						AddRing(Ring, Plugs);
						++Out.Plugged;
					}
				}
				if (Plugs.Num() > 0)
				{
					Plugs.Append(Filled);
					TArray<FGeneralPolygon2d> Merged;
					if (PolygonsUnion(Plugs, Merged, true)) Filled = MoveTemp(Merged);
				}
			}
		}
		if (SpillU.Num() > 0) PolygonsDifference(Filled, SpillU, Final);
		else Final = Filled;
		// the ground that pads of higher rank pave already is theirs (known issue A5: two surfaces over each other, the upper one's edge a slab where the truck stuck)
		bool bClipped = false;
		if (Clip && Clip->Tris.Num() >= 3 && Final.Num() > 0)
		{
			TArray<FGeneralPolygon2d> Cut, Kept;
			for (int32 i = 0; i + 2 < Clip->Tris.Num(); i += 3) AddRing({ (Clip->Tris[i] - C0) * CM, (Clip->Tris[i + 1] - C0) * CM, (Clip->Tris[i + 2] - C0) * CM }, Cut);
			const double Before = PolyArea(Final);
			if (Cut.Num() > 0 && PolygonsDifference(Final, Cut, Kept))
			{
				Out.ClipM2 = FMath::Max(0.0, Before - PolyArea(Kept));
				bClipped = Out.ClipM2 > 0.01;
				if (bClipped) Final = MoveTemp(Kept);
			}
		}
		if (bDbg) UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG areas m2: stubs %.1f union %.1f closed %.1f spill %.1f final %.1f (stub polygons %d, union %d, closed %d, final %d); fillet %.1f core %.2f"), PolyArea(Stubs), PolyArea(Union), PolyArea(Closed), PolyArea(SpillU), PolyArea(Final), Stubs.Num(), Union.Num(), Closed.Num(), Final.Num(), Fillet, CoreR);
		if (bDbg)
		{
			auto RingText = [&](const FPolygon2d& Pg) { FString T; for (const FVector2d& V : Pg.GetVertices()) T += FString::Printf(TEXT("%.2f,%.2f "), C0.X + V.X / CM, C0.Y + V.Y / CM); return T; };
			for (const FGeneralPolygon2d& GP : Closed) UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG closed ring %s"), *RingText(GP.GetOuter()));
			for (const FGeneralPolygon2d& GP : SpillU) UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG spill ring %s"), *RingText(GP.GetOuter()));
			for (const FGeneralPolygon2d& GP : Final) UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG final ring %s"), *RingText(GP.GetOuter()));
		}
		if (bDbg)
		{
			for (const FGeneralPolygon2d& GP : Final)
			{
				const FVector2d Oc = C0 + GP.GetOuter().Bounds().Center() / CM;
				UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG final polygon: outer %.1f m2 at (%.1f, %.1f), %d holes"), FMath::Abs(GP.GetOuter().Area()) / (CM * CM), Oc.X, Oc.Y, GP.GetHoles().Num());
				for (const FPolygon2d& H : GP.GetHoles()) { const FVector2d Hc = C0 + H.Bounds().Center() / CM; UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG   hole %.2f m2 at (%.2f, %.2f), %d vertices"), FMath::Abs(H.Area()) / (CM * CM), Hc.X, Hc.Y, H.VertexCount()); }
			}
		}
		if (bDbg || WantHoleLog())
		{
			for (const FGeneralPolygon2d& GP : Final)
			{
				for (const FPolygon2d& H : GP.GetHoles())
				{
					const double A = FMath::Abs(H.Area()) / (CM * CM);
					if (A < 0.3) continue;
					const FVector2d Hc = C0 + H.Bounds().Center() / CM;
					UE_LOG(LogHtsWorldGen, Log, TEXT("PADHOLE pad (%.1f, %.1f) hole %.1f m2 at (%.1f, %.1f)"), J.X, J.Y, A, Hc.X, Hc.Y);
				}
			}
		}
		double UsableArea = 0.0;                                                  // only polygons of 0.3 m2 and more become a surface: slivers do not count as a pad
		for (const FGeneralPolygon2d& GP : Final) { const double Ap = FMath::Abs(GP.GetOuter().Area()) / (CM * CM); if (Ap >= 0.3) UsableArea += Ap; }
		if (bClipped && UsableArea < 0.3)
		{
			// all of its ground lies inside the pads of higher rank: they pave it (and give the carve its ground plan); the arms count as covered
			for (const FArm& A : Arms) Out.ArmKeys.Add((static_cast<uint64>(A.Road) << 1) | (A.bAtStart ? 1u : 0u));
			Out.Why = 9;
			return false;
		}
		if (Final.Num() > 0 && UsableArea < 0.3)
		{
			// the roads' own surfaces cover the whole junction area: no extra surface is needed, the arms count as covered and the carve still gets the ground plan of the junction
			TArray<FVector2d> All;
			for (const FGeneralPolygon2d& GP : Closed) for (const FVector2d& V : GP.GetOuter().GetVertices()) All.Add(C0 + V / CM);
			if (All.Num() >= 3) ConvexHull2D(All, Out.Hull.Pts);
			Out.Hull.Z = J.Z;
			for (const FArm& A : Arms) { if (Strips.IsValidIndex(A.Road) && Strips[A.Road].Road && Strips[A.Road].Road->bTunnel) Out.bPortal = true; }
			if (Arms.Num() > 2) Out.bPortal = false;
			for (const FArm& A : Arms) Out.ArmKeys.Add((static_cast<uint64>(A.Road) << 1) | (A.bAtStart ? 1u : 0u));
			Out.Why = 8;
			return false;
		}
		if (Final.Num() == 0) Final = Closed;                                     // the keep-out quads swallowed a very small pad: use the closed outline as it is
		if (Final.Num() == 0) { Out.Why = 4; return false; }

		// the pad's outline is kept exact where it meets a road: the end rows and the outlines of the strips' footprints are protected from the corner rounding
		TArray<FVector2d> Protect;
		for (const FArm& Arm : Arms) { Protect.Add(HtsXy(Arm.RowP[0])); Protect.Add(HtsXy(Arm.RowP[4])); }
		if (bClipped) for (const FVector3d& Q : Clip->Seam) Protect.Add(HtsXy(Q));        // (pairs: the seam to the pads of higher rank stays exact)
		for (const FGeneralPolygon2d& GP : SpillU)
		{
			auto AddRingSegs = [&](const FPolygon2d& Pg) { const int32 Nv = Pg.VertexCount(); for (int32 v = 0; v < Nv; ++v) { Protect.Add(C0 + Pg[v] / CM); Protect.Add(C0 + Pg[(v + 1) % Nv] / CM); } };
			AddRingSegs(GP.GetOuter());
			for (const FPolygon2d& H : GP.GetHoles()) AddRingSegs(H);
		}
		double RTip = 1e30;
		for (const FArm& A : Arms) RTip = FMath::Min(RTip, A.Half);
		RTip = FMath::Clamp(0.8 * RTip, 1.2, 6.0);

		TArray<TArray<FVector2d>> Rings;
		TArray<FVector2d> Verts;
		TArray<FIndex2i> Edges;
		TArray<FIndex3i> CdTris;
		int32 NRounded = 0;
		// outline -> rings -> constrained triangulation, checked. Mode 0: row points snapped to the roads' end rows and inserted, corners rounded; 1: the same without the rounding; 2: the outline as the polygon tools returned it.
		// A triangulation that lacks an edge of the outline, or whose boundary is not the outline, is refused: it would pave ground outside the pad and leave holes inside it.
		auto Attempt = [&](int32 Mode) -> bool
		{
			Rings.Reset(); Verts.Reset(); Edges.Reset(); CdTris.Reset();
			NRounded = 0;
			for (const FGeneralPolygon2d& GP : Final)
			{
				if (FMath::Abs(GP.GetOuter().Area()) / (CM * CM) < 0.3) continue;
				auto Ring = [&](const FPolygon2d& P, bool bOuter)
				{
					TArray<FVector2d> M;
					for (const FVector2d& V : P.GetVertices())
					{
						FVector2d Q = C0 + V / CM;
						if (Mode < 2) { for (const FArm& Arm : Arms) { for (int32 k = 0; k < 5; ++k) { const FVector2d Rk = HtsXy(Arm.RowP[k]); if (FVector2d::Distance(Q, Rk) < SeamTol) Q = Rk; } } }
						M.Add(Q);
					}
					TArray<FVector2d> Seamed;
					if (Mode < 2) InsertSeamPoints(M, Arms, Seamed); else Seamed = M;
					if (Mode < 2) SnapRingToStrips(Seamed, SV);
					if (bOuter && Mode == 0) RoundConvexCorners(Seamed, Protect, RTip, 100.0, NRounded);
					if (Seamed.Num() >= 3) Rings.Add(MoveTemp(Seamed));
				};
				Ring(GP.GetOuter(), true);
				for (const FPolygon2d& H : GP.GetHoles())
				{
					if (FMath::Abs(H.Area()) / (CM * CM) < 0.02) continue;                         // dust from the polygon operations
					Ring(H, false);
				}
			}
			static const bool bNoClean = !FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_PAD_NOCLEAN")).IsEmpty();
			if (!bNoClean) CleanRings(Rings);
			if (Rings.Num() == 0) return false;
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
			Del.bValidateEdges = false;                                         // a ring that touches itself must not stop the pad; the result is checked below instead
			Del.bAutomaticallyFixEdgesToDuplicateVertices = true;
			if (!Del.Triangulate(TArrayView<const FVector2d>(LocalV), TArrayView<const FIndex2i>(Edges))) return false;
			CdTris = Del.GetFilledTriangles(TArrayView<const FIndex2i>(Edges), FDelaunay2::EFillMode::OddWinding);
			if (CdTris.Num() == 0) return false;
			// the check: every edge of the outline is in the triangulation, and the boundary of the filled triangles is the outline (edges that occur an even number of times cancel)
			auto Key = [](int32 A, int32 B) { return (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B)); };
			TMap<uint64, int32> Parity, Use;
			for (const FIndex2i& E : Edges)
			{
				const int32 A = Del.RemapIfDuplicate(E.A), B = Del.RemapIfDuplicate(E.B);
				if (A == B) continue;
				if (!Del.HasEdge(FIndex2i(A, B), false)) return false;
				Parity.FindOrAdd(Key(A, B)) ^= 1;
			}
			for (const FIndex3i& T : CdTris)
			{
				const int32 A = Del.RemapIfDuplicate(T.A), B = Del.RemapIfDuplicate(T.B), C = Del.RemapIfDuplicate(T.C);
				if (A == B || B == C || C == A) continue;
				Use.FindOrAdd(Key(A, B))++; Use.FindOrAdd(Key(B, C))++; Use.FindOrAdd(Key(C, A))++;
			}
			for (const TPair<uint64, int32>& KV : Use)
			{
				const int32* Pr = Parity.Find(KV.Key);
				const bool bRing = Pr && *Pr == 1;
				if (KV.Value > 2 || ((KV.Value == 1) != bRing)) return false;
			}
			for (const TPair<uint64, int32>& KV : Parity) { if (KV.Value == 1 && !Use.Contains(KV.Key)) return false; }
			return true;
		};
		int32 UsedMode = -1;
		for (int32 M = 0; M < 3; ++M) { if (Attempt(M)) { UsedMode = M; break; } }
		if (UsedMode < 0)
		{
			// last resort: the biggest ring alone, ear clipping, no interior points (a hole, if there is one, is paved over)
			int32 Best = -1;
			double BestA = 0.0;
			for (int32 r = 0; r < Rings.Num(); ++r) { const double A = FMath::Abs(RingSignedArea(Rings[r])); if (A > BestA) { BestA = A; Best = r; } }
			if (Best < 0) { Out.Why = 6; return false; }
			Verts = Rings[Best];
			CdTris.Reset();
			PolygonTriangulation::TriangulateSimplePolygon(Verts, CdTris, false);
			if (CdTris.Num() == 0)
			{
				// the ring crosses itself: pave its convex hull as a fan (a surface a little too big is better than a hole in the road)
				TArray<FVector2d> Hull;
				ConvexHull2D(Rings[Best], Hull);
				if (Hull.Num() >= 3)
				{
					Verts = Hull;
					for (int32 i = 1; i + 1 < Hull.Num(); ++i) CdTris.Add(FIndex3i(0, i, i + 1));
				}
			}
			if (CdTris.Num() == 0) { Out.Why = 6; return false; }
			UsedMode = 3;
		}
		Out.Mode = UsedMode;
		Out.At = C0;

		if (bDbg)
		{
			double TriArea = 0.0;
			for (const FIndex3i& T : CdTris) { const FVector2d &P0 = Verts[T.A], &P1 = Verts[T.B], &P2 = Verts[T.C]; TriArea += 0.5 * FMath::Abs((P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X)); }
			FString RingInfo;
			for (const TArray<FVector2d>& R : Rings) RingInfo += FString::Printf(TEXT("%d "), R.Num());
			UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG triangulation (mode %d): %d vertices, %d edges, rings [%s], %d triangles, area %.1f m2 (polygon %.1f m2), %d corners rounded"), UsedMode, Verts.Num(), Edges.Num(), *RingInfo, CdTris.Num(), TriArea, PolyArea(Final), NRounded);
			for (int32 ri = 0; ri < Rings.Num(); ++ri) { FString Pts; for (const FVector2d& Q : Rings[ri]) Pts += FString::Printf(TEXT("(%.2f,%.2f) "), Q.X, Q.Y); UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG ring %d: %s"), ri, *Pts); }
		}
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
		for (int32 v = 0; v < NV; ++v)
		{
			if (Seam[v] >= 0) continue;
			const int32 Si = SV.Nearest(Verts[v], 0.006);
			if (Si < 0) continue;
			const FStripV& Q = SV.V[Si];
			Z[v] = Q.Z;
			Col[v] = FVector4d(Q.C.R, Q.C.G, Q.C.B, 255.0);
			Seam[v] = 100000 + Q.Strip;
		}
		// the seam to the pads of higher rank: their height on it, blended into this pad's own over PcFeatherM
		auto ClipFeather = [&](const FVector2d& P, double OwnZ) -> double
		{
			double Zs;
			const double D = PcNearestOnSeam(Clip->Seam, P, Zs);
			return D >= PcFeatherM ? OwnZ : Zs + (OwnZ - Zs) * SmoothStep(0.0, PcFeatherM, D);
		};
		if (bClipped && Clip->Seam.Num() >= 2)
		{
			for (int32 v = 0; v < NV; ++v)
			{
				if (Seam[v] >= 0) continue;                                              // (the rows of the arms and the strips' edges keep their heights)
				double Zs;
				if (PcNearestOnSeam(Clip->Seam, Verts[v], Zs) < 0.05) { Z[v] = Zs; Seam[v] = PcSeamId; }
				else Z[v] = ClipFeather(Verts[v], Z[v]);
			}
		}
		ConvexHull2D(Verts, Out.Hull.Pts);
		{
			// the height of the surface on a 2 m grid aligned to the landscape (the same blend of the arms' profiles that gives the vertices their height): the carve lowers the ground to it
			const FHtsGeoRef& Gg = CellsRef.GetGeo();
			const double Step = Gg.LandscapeQuadM, Cg = Gg.LandscapeCornerM();
			double Bx0 = 1e30, By0 = 1e30, Bx1 = -1e30, By1 = -1e30;
			for (const FVector2d& Q : Out.Hull.Pts) { Bx0 = FMath::Min(Bx0, Q.X); By0 = FMath::Min(By0, Q.Y); Bx1 = FMath::Max(Bx1, Q.X); By1 = FMath::Max(By1, Q.Y); }
			const int32 I0 = FMath::FloorToInt((Bx0 - Cg) / Step) - 1, I1 = FMath::CeilToInt((Bx1 - Cg) / Step) + 1, J0 = FMath::FloorToInt((By0 - Cg) / Step) - 1, J1 = FMath::CeilToInt((By1 - Cg) / Step) + 1;
			if (Out.Hull.Pts.Num() >= 3 && I1 - I0 < 80 && J1 - J0 < 80)
			{
				TArray<double> ZOffs;
				for (const FArm& A : Arms) { double D0, Z0; NearestOnProfile(A.Prof, HtsXy(A.RowP[2]), D0, Z0); ZOffs.Add(A.Prof.Num() >= 2 ? A.RowP[2].Z - Z0 : 0.0); }
				Out.Hull.GridX0 = Cg + I0 * Step; Out.Hull.GridY0 = Cg + J0 * Step; Out.Hull.GridStep = Step; Out.Hull.GridNx = I1 - I0 + 1; Out.Hull.GridNy = J1 - J0 + 1;
				Out.Hull.GridZ.SetNumUninitialized(Out.Hull.GridNx * Out.Hull.GridNy);
				for (int32 Gj = 0; Gj < Out.Hull.GridNy; ++Gj) for (int32 Gi = 0; Gi < Out.Hull.GridNx; ++Gi)
				{
					const FVector2d Q(Out.Hull.GridX0 + Gi * Step, Out.Hull.GridY0 + Gj * Step);
					double Zs = 0.0, Ws = 0.0;
					for (int32 ai = 0; ai < Arms.Num(); ++ai)
					{
						double D, Zp;
						if (Arms[ai].Prof.Num() >= 2) { NearestOnProfile(Arms[ai].Prof, Q, D, Zp); Zp += ZOffs[ai]; } else { D = FVector2d::Distance(Q, HtsXy(Arms[ai].RowP[2])); Zp = Arms[ai].RowP[2].Z; }
						const double W = 1.0 / FMath::Square(D + 0.5);
						Zs += W * Zp; Ws += W;
					}
					const double Zg = Zs / FMath::Max(Ws, 1e-9);
					Out.Hull.GridZ[Gj * Out.Hull.GridNx + Gi] = static_cast<float>(bClipped && Clip->Seam.Num() >= 2 ? ClipFeather(Q, Zg) : Zg);      // (the carve follows the blend at the seam too)
				}
			}
		}
		Out.Hull.Z = J.Z;
		for (const FArm& A : Arms) { if (Strips.IsValidIndex(A.Road) && Strips[A.Road].Road && Strips[A.Road].Road->bTunnel) Out.bPortal = true; }
		if (Arms.Num() > 2) Out.bPortal = false;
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
			// down to the lowest carved ground within 3 m outside the rim: the ground may fall away just beyond the pad edge, and a hem that stops at the ground under the rim hangs over a drop
			// (producer, 2026-10-23: the pale slab with the orange hem over a void, game 4826 / -845)
			auto Depth = [&](const FVector3d& P) -> double
			{
				if (!bGround) return SkirtMinM;
				double Low = Ground->At(P.X, P.Y);
				for (const double Outward : { 1.5, 3.0 }) Low = FMath::Min(Low, Ground->At(P.X + O.X * Outward, P.Y + O.Y * Outward));
				return FMath::Clamp(P.Z - Low + 0.05, SkirtMinM, SkirtMaxM);
			};
			const double D0 = Depth(P0), D1 = Depth(P1);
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
		// a triangle steeper than PadWallDeg is not a surface to drive on: a junction on a slope whose arms lie at very different heights (a viaduct arm and a road far below it) is draped between them, and the wedge between the two
		// arms became a wall of road surface (producer, 2026-10-23: the pale slab with the jagged hem, game 4826 / -845, 103 m2 steeper than 50 degrees): it is a retaining wall, so it gets the wall material (the skirt slot), the same geometry
		if (Opt.PadWallDeg > 0.0)
		{
			const double MinNz = FMath::Cos(FMath::DegreesToRadians(Opt.PadWallDeg));
			TArray<FIntVector> Keep, Wall;
			for (const FIntVector& Tr : B.Tris)
			{
				FVector3d Nr = FVector3d::CrossProduct(B.P[Tr.Y] - B.P[Tr.X], B.P[Tr.Z] - B.P[Tr.X]);
				const double Len = Nr.Size();
				if (Len > 1e-9 && Nr.Z / Len < MinNz && 0.5 * Len >= 1.0) Wall.Add(Tr); else Keep.Add(Tr);      // (only a triangle of a square metre or more: the shoulder falls and the crown at the edge of every pad are steeper than 45 degrees over a few centimetres and stay road)
			}
			if (Wall.Num() > 0 && Keep.Num() > 0)
			{
				for (const FIntVector& Tr : Wall)
				{
					const FVector3d &P0 = B.P[Tr.X], &P1 = B.P[Tr.Y], &P2 = B.P[Tr.Z];
					FVector3d Nr = FVector3d::CrossProduct(P1 - P0, P2 - P0);
					Nr.Normalize();
					const int32 Base = Sk.P.Num();
					for (const FVector3d* P : { &P0, &P1, &P2 })
					{
						Sk.P.Add(*P);
						Sk.N.Add(FVector3f(static_cast<float>(Nr.X), static_cast<float>(Nr.Y), static_cast<float>(Nr.Z)));
						Sk.UV.Add(FVector2f(static_cast<float>(P->Z), static_cast<float>(0.7 * (P->X + P->Y))));
						Sk.C.Add(FColor(100, 255, 255, 255));
					}
					Sk.Tris.Add(FIntVector(Base, Base + 1, Base + 2));
				}
				B.Tris = MoveTemp(Keep);
				Out.WallTris = Wall.Num();
			}
		}
		for (const FArm& A : Arms) Out.ArmKeys.Add((static_cast<uint64>(A.Road) << 1) | (A.bAtStart ? 1u : 0u));
		Out.bOk = true;
		return true;
	}
	/** G14d (corridor, bDeckLineJoints): a junction surface that touches a deck is cut on the deck's own start / end line, where the kit's abutment stands: the pad's triangles and its skirt
	 *  keep the side away from the deck (a cut edge interpolates position, normal and uv), and the outline (the carve's ground plan) is cut the same way. Off (the 19:1 maps): the pad is the end
	 *  of the deck as before. */
	void PadClipAtDeckLines(FPadResult& R, const FHtsJunction& J, const FHtsRoadNetwork& Net)
	{
		// every deck end within the pad's reach whose axis band holds the pad's centre (an arm of the junction, or an abutment a few metres from it): the line through that end
		struct FDeckEnd { FVector2d Node, Into; };
		TArray<FDeckEnd> Lines;
		const FVector2d Jc(J.X, J.Y);
		const double Reach = J.R + 0.5 * J.W + 6.0;
		for (const FHtsRoad& D : Net.Roads)
		{
			if (!D.bBridge || D.bTunnel || D.Pts.Num() < 2) continue;
			for (int32 e = 0; e < 2; ++e)
			{
				const FVector3d& P0 = e == 0 ? D.Pts[0] : D.Pts.Last();
				const FVector3d& P1 = e == 0 ? D.Pts[1] : D.Pts[D.Pts.Num() - 2];
				const FVector2d Node = HtsXy(P0);
				if (FVector2d::Distance(Node, Jc) > Reach) continue;
				const FVector2d Into = (HtsXy(P1) - Node).GetSafeNormal();
				if (Into.IsNearlyZero()) continue;
				const FVector2d Q = Jc - Node;
				if (FMath::Abs(Q.X * Into.Y - Q.Y * Into.X) > 0.5 * D.Width + J.R) continue;      // the pad's centre off the deck's axis band: beside the abutment, not over it
				Lines.Add({ Node, Into });
			}
		}
		for (const FDeckEnd& Ln : Lines)
		{
			const FVector2d Node = Ln.Node, Into = Ln.Into;
			auto Over = [&](const FVector2d& Q) { return FVector2d::DotProduct(Q - Node, Into); };      // > 0: over the deck. G14l-2 (31 Oct): exactly on the line, no 1 cm keep: the deck strip runs to the node since G14l, so a kept centimetre lay on the deck (template #14's gate: 5 pads by 0.01 m) and the pad ends square against the deck's first cross-section
			auto ClipBatch = [&](FHtsMeshBatch& B)
			{
				FHtsMeshBatch O;
				TMap<int32, int32> Keep;
				auto Take = [&](int32 i) -> int32
				{
					if (const int32* k = Keep.Find(i)) return *k;
					const int32 n = O.P.Num();
					O.P.Add(B.P[i]); if (B.N.IsValidIndex(i)) O.N.Add(B.N[i]); if (B.UV.IsValidIndex(i)) O.UV.Add(B.UV[i]); if (B.C.IsValidIndex(i)) O.C.Add(B.C[i]);
					Keep.Add(i, n); return n;
				};
				auto Cut = [&](int32 a, int32 b) -> int32
				{
					const double Da = Over(HtsXy(B.P[a])), Db = Over(HtsXy(B.P[b]));
					const double T = FMath::Clamp(Da / (Da - Db), 0.0, 1.0);
					const int32 n = O.P.Num();
					O.P.Add(FMath::Lerp(B.P[a], B.P[b], T));
					if (B.N.IsValidIndex(a) && B.N.IsValidIndex(b)) O.N.Add(FMath::Lerp(B.N[a], B.N[b], float(T)).GetSafeNormal());
					if (B.UV.IsValidIndex(a) && B.UV.IsValidIndex(b)) O.UV.Add(FMath::Lerp(B.UV[a], B.UV[b], float(T)));
					if (B.C.IsValidIndex(a) && B.C.IsValidIndex(b)) O.C.Add(T < 0.5 ? B.C[a] : B.C[b]);
					return n;
				};
				bool bAny = false;
				for (const FIntVector& Tr : B.Tris)
				{
					const int32 V[3] = { Tr.X, Tr.Y, Tr.Z };
					double Dd[3]; int32 In = 0;
					for (int32 k = 0; k < 3; ++k) { Dd[k] = Over(HtsXy(B.P[V[k]])); if (Dd[k] <= 0.0) ++In; }
					if (In == 3) { O.Tris.Add(FIntVector(Take(V[0]), Take(V[1]), Take(V[2]))); continue; }
					bAny = true;
					if (In == 0) continue;
					TArray<int32, TInlineAllocator<4>> Poly;      // Sutherland-Hodgman on the triangle: the kept side, 3 or 4 corners, fanned
					for (int32 k = 0; k < 3; ++k)
					{
						const int32 a = V[k], b = V[(k + 1) % 3];
						const bool bA = Dd[k] <= 0.0, bB = Dd[(k + 1) % 3] <= 0.0;
						if (bA) Poly.Add(Take(a));
						if (bA != bB) Poly.Add(Cut(a, b));
					}
					for (int32 k = 1; k + 1 < Poly.Num(); ++k) O.Tris.Add(FIntVector(Poly[0], Poly[k], Poly[k + 1]));
				}
				if (bAny) B = MoveTemp(O);
			};
			ClipBatch(R.Pad);
			ClipBatch(R.Skirt);
			TArray<FVector2d> Ring;
			const int32 n = R.Hull.Pts.Num();
			for (int32 i = 0; i < n; ++i)
			{
				const FVector2d& Pa = R.Hull.Pts[i]; const FVector2d& Pb = R.Hull.Pts[(i + 1) % n];
				const double Da = Over(Pa), Db = Over(Pb);
				if (Da <= 0.0) Ring.Add(Pa);
				if ((Da <= 0.0) != (Db <= 0.0)) Ring.Add(FMath::Lerp(Pa, Pb, FMath::Clamp(Da / (Da - Db), 0.0, 1.0)));
			}
			if (Ring.Num() >= 3) R.Hull.Pts = MoveTemp(Ring);
		}
	}
}

void FHtsPadBuilder::BuildAll(const FHtsRoadNetwork& Net, const TArray<FHtsJunction>& Junctions, const FHtsGeoRef& Geo, const TArray<FHtsStrip>& Strips, const TArray<double>& CutStart, const TArray<double>& CutEnd,
	const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& Stats, TSet<uint64>& OutCovered, TArray<FHtsPadHull>* OutHulls)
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
	TMap<FIntPoint, TArray<int32>> StripGrid;
	for (int32 i = 0; i < Strips.Num(); ++i)
	{
		const FHtsStrip& St = Strips[i];
		if (St.P.Num() < 2) continue;
		TSet<FIntPoint> Seen;
		for (const FVector3d& P : St.P)
		{
			const FIntPoint Gc(FMath::FloorToInt(P.X / 32.0), FMath::FloorToInt(P.Y / 32.0));
			if (!Seen.Contains(Gc)) { Seen.Add(Gc); StripGrid.FindOrAdd(Gc).Add(i); }
		}
	}
	const int32 NJ = Junctions.Num();
	Stats.Pads += NJ;
	TMap<uint64, int32> Claim;
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		for (const FHtsJunctionArm& A : Junctions[ji].Arms)
		{
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri != INDEX_NONE) Claim.Add((static_cast<uint64>(Ri) << 1) | (A.Side == 0 ? 1u : 0u), ji);
		}
	}
	TArray<FPadResult> Results;
	Results.SetNum(NJ);
	auto BuildJunction = [&](int32 ji, const FPadClipInput* Clip, FPadResult& Res)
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
			if (WantDebug(J))
			{
				const int32 Nc = St.Columns(), Ns = St.Stations();
				UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG strip road %d at %s: %d stations, %d columns, poor %d, half %.2f hw %.2f, cut %.2f m"), Road, bAtStart ? TEXT("start") : TEXT("end"), Ns, Nc, St.bPoor ? 1 : 0, St.Half, St.Hw, Extra);
				for (int32 k = 0; k < FMath::Min(8, Ns); ++k)
				{
					const int32 I = bAtStart ? k : Ns - 1 - k;
					const FVector3d &V0 = St.Vert(I, 0), &V1 = St.Vert(I, Nc - 1), &Vm = St.Vert(I, Nc / 2);
					UE_LOG(LogHtsWorldGen, Log, TEXT("PADDBG   st %d s %.2f P (%.2f, %.2f, %.2f) T (%.3f, %.3f) col0 (%.2f, %.2f) colM (%.2f, %.2f) colN (%.2f, %.2f) width %.2f"), I, St.S[I], St.P[I].X, St.P[I].Y, St.P[I].Z, St.T[I].X, St.T[I].Y, V0.X, V0.Y, Vm.X, Vm.Y, V1.X, V1.Y, FVector2d::Distance(HtsXy(V0), HtsXy(V1)));
				}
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
			for (const FEnd& E : *Cell) { if (FVector2d::Distance(E.Pos, FVector2d(J.X, J.Y)) > J.R + 1.0) continue; const int32* Owner = Claim.Find((static_cast<uint64>(E.Road) << 1) | (E.bAtStart ? 1u : 0u)); if (Owner && *Owner != ji) continue; AddArm(E.Road, E.bAtStart); }
		}
		if (Arms.Num() < 2 && !(J.bDeadEnd && Arms.Num() == 1)) { Res.Why = 1; return; }
		BuildPad(J, Arms, Options, Ground, OutCells, Strips, StripGrid, Clip, Res);
	};
	ParallelFor(NJ, [&](int32 ji) { BuildJunction(ji, nullptr, Results[ji]); });

	// second pass (known issue A5): two pads that pave the same ground at one level (up to PcMaxDzM apart in height). The pad of lower rank (worse best class, then the smaller surface,
	// then the later junction) is built again without the ground of the first-pass surfaces of all pads of higher rank that overlap it, and meets them at their heights. Clipping against the
	// first-pass surfaces of every pad of higher rank leaves each piece of ground to exactly one pad, also where three pads overlap.
	if (Options.bPadClip)
	{
		struct FPcBox { FVector2d Lo = FVector2d(1e30, 1e30), Hi = FVector2d(-1e30, -1e30); double Area = 0.0; bool bValid = false; };
		TArray<FPcBox> Box;
		Box.SetNum(NJ);
		TMap<FIntPoint, TArray<int32>> PcGrid;
		for (int32 ji = 0; ji < NJ; ++ji)
		{
			const FPadResult& R = Results[ji];
			if (!R.bOk || R.Pad.Tris.Num() == 0) continue;
			FPcBox& Bx = Box[ji];
			Bx.bValid = true;
			for (const FVector3d& P : R.Pad.P) { Bx.Lo = FVector2d(FMath::Min(Bx.Lo.X, P.X), FMath::Min(Bx.Lo.Y, P.Y)); Bx.Hi = FVector2d(FMath::Max(Bx.Hi.X, P.X), FMath::Max(Bx.Hi.Y, P.Y)); }
			for (const FIntVector& T : R.Pad.Tris) Bx.Area += 0.5 * FMath::Abs((R.Pad.P[T.Y].X - R.Pad.P[T.X].X) * (R.Pad.P[T.Z].Y - R.Pad.P[T.X].Y) - (R.Pad.P[T.Y].Y - R.Pad.P[T.X].Y) * (R.Pad.P[T.Z].X - R.Pad.P[T.X].X));
			for (int32 X = FMath::FloorToInt(Bx.Lo.X / G); X <= FMath::FloorToInt(Bx.Hi.X / G); ++X) for (int32 Y = FMath::FloorToInt(Bx.Lo.Y / G); Y <= FMath::FloorToInt(Bx.Hi.Y / G); ++Y) PcGrid.FindOrAdd(FIntPoint(X, Y)).Add(ji);
		}
		auto Outranks = [&](int32 A, int32 B)                 // A keeps the ground it shares with B
		{
			if (Results[A].Cls != Results[B].Cls) return Results[A].Cls < Results[B].Cls;
			if (Box[A].Area != Box[B].Area) return Box[A].Area > Box[B].Area;
			return A < B;
		};
		TSet<uint64> Seen;
		TArray<FIntPoint> Pairs;                              // (keeper, yielder) whose boxes overlap
		for (const TPair<FIntPoint, TArray<int32>>& KV : PcGrid)
		{
			const TArray<int32>& L = KV.Value;
			for (int32 a = 0; a < L.Num(); ++a) for (int32 b = a + 1; b < L.Num(); ++b)
			{
				const int32 I = FMath::Min(L[a], L[b]), K = FMath::Max(L[a], L[b]);
				if (Box[I].Lo.X > Box[K].Hi.X || Box[K].Lo.X > Box[I].Hi.X || Box[I].Lo.Y > Box[K].Hi.Y || Box[K].Lo.Y > Box[I].Hi.Y) continue;
				bool bKnown = false;
				Seen.Add((static_cast<uint64>(I) << 32) | static_cast<uint32>(K), &bKnown);
				if (!bKnown) Pairs.Add(Outranks(I, K) ? FIntPoint(I, K) : FIntPoint(K, I));
			}
		}
		Pairs.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y < B.Y || (A.Y == B.Y && A.X < B.X); });
		// do the two surfaces share ground at one level: a corner or the centre of a triangle of one strictly inside a triangle of the other, the two heights there within PcMaxDzM
		TArray<uint8> Shares;
		Shares.Init(0, Pairs.Num());
		ParallelFor(Pairs.Num(), [&](int32 q)
		{
			auto Probe = [](const FHtsMeshBatch& Of, const FHtsMeshBatch& In) -> bool
			{
				for (const FIntVector& T : Of.Tris)
				{
					const FVector3d Cen = (Of.P[T.X] + Of.P[T.Y] + Of.P[T.Z]) / 3.0;
					for (const FVector3d* Pt : { &Cen, &Of.P[T.X], &Of.P[T.Y], &Of.P[T.Z] })
					{
						for (const FIntVector& U : In.Tris)
						{
							double Zu;
							if (PcInsideTri(In.P[U.X], In.P[U.Y], In.P[U.Z], HtsXy(*Pt), 0.02, Zu) && FMath::Abs(Zu - Pt->Z) <= PcMaxDzM) return true;
						}
					}
				}
				return false;
			};
			const FHtsMeshBatch &Kp = Results[Pairs[q].X].Pad, &Yp = Results[Pairs[q].Y].Pad;
			Shares[q] = (Probe(Yp, Kp) || Probe(Kp, Yp)) ? 1 : 0;
		});
		// the clip of every pad that gives ground up: the triangles of its keepers near it, and the edges of their outlines that lie on or inside its first surface (the seam)
		TMap<int32, int32> ClipOf;
		TArray<int32> Yielders;
		TArray<FPadClipInput> Clips;
		TArray<TArray<int32>> KeepersOf;                      // (per clip)
		TMap<int32, TArray<FVector3d>> BoundaryOf;            // the outline edges of a keeper's first surface (pairs)
		int32 SharedPairs = 0;
		for (int32 q = 0; q < Pairs.Num(); ++q)
		{
			if (!Shares[q]) continue;
			++SharedPairs;
			const int32 Ki = Pairs[q].X, Yi = Pairs[q].Y;
			if (!ClipOf.Contains(Yi)) { ClipOf.Add(Yi, Clips.Num()); Yielders.Add(Yi); Clips.AddDefaulted(); KeepersOf.AddDefaulted(); }
			FPadClipInput& Cl = Clips[ClipOf[Yi]];
			KeepersOf[ClipOf[Yi]].Add(Ki);
			const FHtsMeshBatch &Kp = Results[Ki].Pad, &Yp = Results[Yi].Pad;
			const FVector2d Lo = Box[Yi].Lo - FVector2d(2.0, 2.0), Hi = Box[Yi].Hi + FVector2d(2.0, 2.0);
			for (const FIntVector& T : Kp.Tris)
			{
				const FVector3d &A = Kp.P[T.X], &B = Kp.P[T.Y], &C = Kp.P[T.Z];
				if (FMath::Max3(A.X, B.X, C.X) < Lo.X || FMath::Min3(A.X, B.X, C.X) > Hi.X || FMath::Max3(A.Y, B.Y, C.Y) < Lo.Y || FMath::Min3(A.Y, B.Y, C.Y) > Hi.Y) continue;
				Cl.Tris.Add(HtsXy(A)); Cl.Tris.Add(HtsXy(B)); Cl.Tris.Add(HtsXy(C));
			}
			if (!BoundaryOf.Contains(Ki))
			{
				TArray<FVector3d>& Bd = BoundaryOf.Add(Ki);
				TMap<uint64, int32> Use;
				auto EKey = [](int32 A, int32 B) { return (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B)); };
				for (const FIntVector& T : Kp.Tris) { Use.FindOrAdd(EKey(T.X, T.Y))++; Use.FindOrAdd(EKey(T.Y, T.Z))++; Use.FindOrAdd(EKey(T.Z, T.X))++; }
				for (const TPair<uint64, int32>& E : Use) { if (E.Value == 1) { Bd.Add(Kp.P[static_cast<int32>(E.Key >> 32)]); Bd.Add(Kp.P[static_cast<int32>(E.Key & 0xFFFFFFFFu)]); } }
			}
			const TArray<FVector3d>& Bd = BoundaryOf[Ki];
			for (int32 e = 0; e + 1 < Bd.Num(); e += 2)
			{
				const FVector3d &A = Bd[e], &B = Bd[e + 1];
				const FVector2d Mid = 0.5 * (HtsXy(A) + HtsXy(B));
				if (Mid.X < Lo.X || Mid.X > Hi.X || Mid.Y < Lo.Y || Mid.Y > Hi.Y) continue;
				for (const FIntVector& U : Yp.Tris)
				{
					double Zu;
					if (PcInsideTri(Yp.P[U.X], Yp.P[U.Y], Yp.P[U.Z], Mid, -0.02, Zu)) { Cl.Seam.Add(A); Cl.Seam.Add(B); break; }      // (on or inside the yielder's first surface)
				}
			}
		}
		TArray<FPadResult> Second;
		Second.SetNum(Yielders.Num());
		ParallelFor(Yielders.Num(), [&](int32 k) { BuildJunction(Yielders[k], &Clips[k], Second[k]); });
		int32 ClipFailed = 0;
		for (int32 k = 0; k < Yielders.Num(); ++k)
		{
			FPadResult& R = Second[k];
			if (!R.bOk && R.Why != 9) { ++ClipFailed; continue; }     // (the clipped outline did not triangulate: a surface over another one is better than a hole; P04 keeps it on the list)
			if (R.ClipM2 <= 0.01 && R.Why != 9) continue;            // (nothing was given up after all: the first surface stays)
			++Stats.PadsClipped;
			Stats.PadClipM2 += R.ClipM2;
			if (R.Why == 9) ++Stats.PadsInsidePads;
			// the road graph and the carve still need this junction's whole ground (a dead end's turning area, the mouths of the arms: with the clipped outline, or none, the end of a track lay
			// beyond the reach of its turning area and became a free end, rb14 T06 +10): its first outline, on the heights of what paves each spot now, its own clipped surface or a keeper's
			TArray<const FHtsMeshBatch*> Paving = { &R.Pad };
			for (int32 Ki : KeepersOf[k]) Paving.Add(&Results[Ki].Pad);
			R.Hull = MoveTemp(Results[Yielders[k]].Hull);
			FHtsPadHull& Hl = R.Hull;
			for (int32 g = 0; Hl.GridNx >= 2 && g < Hl.GridZ.Num(); ++g)
			{
				const FVector2d Q(Hl.GridX0 + (g % Hl.GridNx) * Hl.GridStep, Hl.GridY0 + (g / Hl.GridNx) * Hl.GridStep);
				bool bHit = false;
				for (int32 b = 0; b < Paving.Num() && !bHit; ++b)
				{
					const FHtsMeshBatch& Pv = *Paving[b];
					for (int32 t = 0; t < Pv.Tris.Num() && !bHit; ++t)
					{
						double Zk;
						const FIntVector& T = Pv.Tris[t];
						if (PcInsideTri(Pv.P[T.X], Pv.P[T.Y], Pv.P[T.Z], Q, -0.02, Zk) && FMath::Abs(Zk - Hl.GridZ[g]) <= PcMaxDzM) { Hl.GridZ[g] = static_cast<float>(Zk); bHit = true; }
					}
				}
			}
			Results[Yielders[k]] = MoveTemp(R);
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("pads: %d pairs of pads shared ground at one level: %d pads clipped by pads of higher rank (%.0f m2 given up), %d of them inside those pads altogether, %d kept whole (the clipped outline failed)"), SharedPairs, Stats.PadsClipped, Stats.PadClipM2, Stats.PadsInsidePads, ClipFailed);
	}
	int32 Why[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	int32 Reported = 0;
	for (int32 Ji = 0; Ji < NJ; ++Ji)
	{
		FPadResult& R = Results[Ji];
		if (!R.bOk)
		{
			Why[FMath::Clamp(R.Why, 0, 9)]++;
			if (R.Why == 8 || R.Why == 9)       // (9: inside the pads of higher rank, they pave its ground and its arms' ends)
			{
				for (uint64 K : R.ArmKeys) OutCovered.Add(K);
				if (Options.bDeckLineJoints) PadClipAtDeckLines(R, Junctions[Ji], Net);
		if (OutHulls && R.Hull.Pts.Num() >= 3 && !R.bPortal) { FillHullArms(R.Hull, Junctions[Ji], Net); OutHulls->Add(R.Hull); }
			}
			Stats.PadNotes.Add({ FVector2d(Junctions[Ji].X, Junctions[Ji].Y), R.Why, Junctions[Ji].Arms.Num(), Junctions[Ji].bDeadEnd });
			continue;
		}
		++Stats.PadsBuilt;
		if (R.Mode == 1 || R.Mode == 2) ++Stats.PadsRetried;
		if (R.Mode == 3) ++Stats.PadsEarClipped;
		Stats.PadHolesPlugged += R.Plugged;
		Stats.PadWallTris += R.WallTris;
		if (R.Mode > 0 && Reported < 30) { ++Reported; UE_LOG(LogHtsWorldGen, Log, TEXT("pad at (%.1f, %.1f): outline needed mode %d"), R.At.X, R.At.Y, R.Mode); }
		for (uint64 K : R.ArmKeys) OutCovered.Add(K);
		if (Options.bDeckLineJoints) PadClipAtDeckLines(R, Junctions[Ji], Net);
		if (OutHulls && R.Hull.Pts.Num() >= 3 && !R.bPortal) { FillHullArms(R.Hull, Junctions[Ji], Net); OutHulls->Add(R.Hull); }
		Stats.PadTris += OutCells.Add(R.Key, R.Pad, R.Slot);
		if (R.Skirt.Tris.Num() > 0) Stats.PadTris += OutCells.Add(R.Key, R.Skirt, HtsSlots::Skirt);
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("pads: %d triangles steeper than %.0f degrees became wall (skirt slot)"), Stats.PadWallTris, Options.PadWallDeg);
	UE_LOG(LogHtsWorldGen, Log, TEXT("pads not built: fewer than two arms in reach %d, no stubs %d, union failed %d, empty after close %d, no rings %d, triangulation failed %d, no triangles %d, covered by the roads themselves %d, inside pads of higher rank %d, not tried %d"), Why[1], Why[2], Why[3], Why[4], Why[5], Why[6], Why[7], Why[8], Why[9], Why[0]);
}
