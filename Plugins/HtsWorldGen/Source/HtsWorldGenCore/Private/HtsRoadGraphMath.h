#pragma once

#include "CoreMinimal.h"

/** Small geometry helpers shared by the road graph builder and its audit (one definition for both translation units). */
namespace HtsRoadGraphMath
{
	FORCEINLINE double WrapPi(double A)
	{
		while (A > PI) A -= 2.0 * PI;
		while (A <= -PI) A += 2.0 * PI;
		return A;
	}

	/** Left of a direction (dx, dy) in the engine's frame (x east, y south): (dy, -dx). */
	FORCEINLINE FVector2d LeftOf(const FVector2d& D) { return FVector2d(D.Y, -D.X); }

	FORCEINLINE FVector2d Dir(double Heading) { return FVector2d(FMath::Cos(Heading), FMath::Sin(Heading)); }

	FORCEINLINE double Dist2(const FVector2d& A, const FVector2d& B) { return FVector2d::Distance(A, B); }

	/** The cubic Bezier of a connector (x0 y0 z0 x1 y1 z1 x2 y2 z2 x3 y3 z3) at t. */
	FORCEINLINE FVector3d Bezier(const double B[12], double T)
	{
		const double U = 1.0 - T;
		const double W0 = U * U * U, W1 = 3.0 * U * U * T, W2 = 3.0 * U * T * T, W3 = T * T * T;
		return FVector3d(W0 * B[0] + W1 * B[3] + W2 * B[6] + W3 * B[9], W0 * B[1] + W1 * B[4] + W2 * B[7] + W3 * B[10], W0 * B[2] + W1 * B[5] + W2 * B[8] + W3 * B[11]);
	}

	/** First and second derivative of the planar part of the Bezier. */
	FORCEINLINE void BezierDerivs(const double B[12], double T, FVector2d& D1, FVector2d& D2)
	{
		const double U = 1.0 - T;
		for (int32 c = 0; c < 2; ++c)
		{
			const double P0 = B[c], P1 = B[3 + c], P2 = B[6 + c], P3 = B[9 + c];
			const double D1c = 3.0 * (U * U * (P1 - P0) + 2.0 * U * T * (P2 - P1) + T * T * (P3 - P2));
			const double D2c = 6.0 * (U * (P2 - 2.0 * P1 + P0) + T * (P3 - 2.0 * P2 + P1));
			if (c == 0) { D1.X = D1c; D2.X = D2c; } else { D1.Y = D1c; D2.Y = D2c; }
		}
	}

	/** Proper crossing of the segments A0-A1 and B0-B1 (half open: parameters in [0, 1)); returns false for parallel segments. */
	FORCEINLINE bool SegmentCross(const FVector2d& A0, const FVector2d& A1, const FVector2d& B0, const FVector2d& B1, double& OutT, double& OutU)
	{
		const FVector2d R = A1 - A0, S = B1 - B0;
		const double Den = R.X * S.Y - R.Y * S.X;
		if (FMath::Abs(Den) < 1e-12) return false;
		const FVector2d Q = B0 - A0;
		const double T = (Q.X * S.Y - Q.Y * S.X) / Den;
		const double U = (Q.X * R.Y - Q.Y * R.X) / Den;
		if (T < 0.0 || T >= 1.0 || U < 0.0 || U >= 1.0) return false;
		OutT = T; OutU = U;
		return true;
	}

	/** Distance of a point to the segment A-B. */
	FORCEINLINE double PointSegment(const FVector2d& P, const FVector2d& A, const FVector2d& B)
	{
		const FVector2d E = B - A;
		const double L2 = E.X * E.X + E.Y * E.Y;
		const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(P - A, E) / L2, 0.0, 1.0);
		return FVector2d::Distance(P, A + E * T);
	}

	/** A connector sampled into a polyline: plan points, heights and the arc length (3D) at every point. */
	struct FPolyline
	{
		TArray<FVector2d> P;
		TArray<double> Z;
		TArray<double> S;
		double Length() const { return S.Num() ? S.Last() : 0.0; }
		void Build(const double B[12], int32 Segments)
		{
			P.Reset(); Z.Reset(); S.Reset();
			double Acc = 0.0;
			FVector3d Prev = Bezier(B, 0.0);
			for (int32 i = 0; i <= Segments; ++i)
			{
				const FVector3d Q = Bezier(B, static_cast<double>(i) / Segments);
				if (i) Acc += FVector3d::Distance(Q, Prev);
				P.Add(FVector2d(Q.X, Q.Y)); Z.Add(Q.Z); S.Add(Acc);
				Prev = Q;
			}
		}
		FVector2d At(int32 i) const { return P[i]; }
	};

	/** Distance of a point to a polyline. */
	FORCEINLINE double PointPolyline(const FVector2d& Q, const FPolyline& L)
	{
		double Best = 1e30;
		for (int32 i = 0; i + 1 < L.P.Num(); ++i) Best = FMath::Min(Best, PointSegment(Q, L.P[i], L.P[i + 1]));
		return Best;
	}

	/** The stretch of path P that runs within Tol of path Q the same way (headings within 25 degrees): its length and where it starts and ends on each of the two (arc positions; on Q the nearest point to the middle of the first / last segment). */
	struct FOverlap
	{
		double Length = 0.0;
		double FirstSp = 0.0, FirstSq = 0.0, LastSp = 0.0, LastSq = 0.0;
	};

	inline FOverlap SameWayOverlap(const FPolyline& P, const FPolyline& Q, double Tol)
	{
		FOverlap R;
		bool bFirst = true;
		for (int32 i = 0; i + 1 < P.P.Num(); ++i)
		{
			const FVector2d Mid = 0.5 * (P.P[i] + P.P[i + 1]);
			double Best = 1e30, BestT = 0.0;
			int32 BestK = 0;
			for (int32 k = 0; k + 1 < Q.P.Num(); ++k)
			{
				const FVector2d E = Q.P[k + 1] - Q.P[k];
				const double L2 = E.X * E.X + E.Y * E.Y;
				const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(Mid - Q.P[k], E) / L2, 0.0, 1.0);
				const double D = FVector2d::Distance(Mid, Q.P[k] + E * T);
				if (D < Best) { Best = D; BestK = k; BestT = T; }
			}
			const FVector2d Dp = P.P[i + 1] - P.P[i], Dq = Q.P[BestK + 1] - Q.P[BestK];
			if (Best < Tol && FVector2d::DotProduct(Dp, Dq) > 0.9 * Dp.Size() * Dq.Size())      // within 25 degrees of each other: a crossing at a wider angle is a crossing, not a shared stretch
			{
				const double Sq = Q.S[BestK] + BestT * (Q.S[BestK + 1] - Q.S[BestK]);
				R.Length += P.S[i + 1] - P.S[i];
				if (bFirst) { R.FirstSp = P.S[i]; R.FirstSq = Sq; bFirst = false; }
				R.LastSp = P.S[i + 1]; R.LastSq = Sq;
			}
		}
		return R;
	}
}
