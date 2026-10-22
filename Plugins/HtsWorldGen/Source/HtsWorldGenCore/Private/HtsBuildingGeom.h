#pragma once

#include "CoreMinimal.h"

/** Plane geometry of the buildings stage: oriented rectangles (footprints), distances to segments, separating axis test, and a grid of ids. Shared by the placer and the audit. */
namespace HtsBld
{
	/** An oriented rectangle: centre, angle (radians) and half extents along its own axes u = (cos, sin) and v = (-sin, cos). */
	struct FRect
	{
		double Cx = 0.0, Cy = 0.0, Ang = 0.0, Ca = 1.0, Sa = 0.0, Hu = 1.0, Hv = 1.0;

		FRect() {}
		FRect(double InCx, double InCy, double InAng, double InHu, double InHv)
			: Cx(InCx), Cy(InCy), Ang(InAng), Ca(FMath::Cos(InAng)), Sa(FMath::Sin(InAng)), Hu(InHu), Hv(InHv) {}

		void ToLocal(double X, double Y, double& OutU, double& OutV) const
		{
			const double Dx = X - Cx, Dy = Y - Cy;
			OutU = Dx * Ca + Dy * Sa;
			OutV = -Dx * Sa + Dy * Ca;
		}
		void ToWorld(double U, double V, double& OutX, double& OutY) const
		{
			OutX = Cx + U * Ca - V * Sa;
			OutY = Cy + U * Sa + V * Ca;
		}
		double Radius() const { return FMath::Sqrt(Hu * Hu + Hv * Hv); }
	};

	inline double PointBoxDistance(double U, double V, double Hu, double Hv)
	{
		const double Dx = FMath::Max(FMath::Abs(U) - Hu, 0.0);
		const double Dy = FMath::Max(FMath::Abs(V) - Hv, 0.0);
		return FMath::Sqrt(Dx * Dx + Dy * Dy);
	}

	/** Distance between the segment (Au, Av) - (Bu, Bv) and the box [-Hu, Hu] x [-Hv, Hv]; 0 when they touch or the segment crosses the box. */
	inline double SegmentBoxDistance(double Au, double Av, double Bu, double Bv, double Hu, double Hv)
	{
		const double Du = Bu - Au, Dv = Bv - Av;
		double T0 = 0.0, T1 = 1.0;
		bool bHit = true;
		const double P[2] = { Au, Av };
		const double D[2] = { Du, Dv };
		const double H[2] = { Hu, Hv };
		for (int32 Axis = 0; Axis < 2 && bHit; ++Axis)
		{
			if (FMath::Abs(D[Axis]) < 1e-12)
			{
				if (FMath::Abs(P[Axis]) > H[Axis]) bHit = false;
			}
			else
			{
				const double Ta = (-H[Axis] - P[Axis]) / D[Axis];
				const double Tb = (H[Axis] - P[Axis]) / D[Axis];
				T0 = FMath::Max(T0, FMath::Min(Ta, Tb));
				T1 = FMath::Min(T1, FMath::Max(Ta, Tb));
			}
		}
		if (bHit && T0 <= T1) return 0.0;
		double Best = FMath::Min(PointBoxDistance(Au, Av, Hu, Hv), PointBoxDistance(Bu, Bv, Hu, Hv));
		const double L2 = Du * Du + Dv * Dv;
		const double Corner[4][2] = { { -Hu, -Hv }, { Hu, -Hv }, { Hu, Hv }, { -Hu, Hv } };
		for (int32 C = 0; C < 4; ++C)
		{
			const double T = L2 > 1e-12 ? FMath::Clamp(((Corner[C][0] - Au) * Du + (Corner[C][1] - Av) * Dv) / L2, 0.0, 1.0) : 0.0;
			const double Ex = Au + Du * T - Corner[C][0];
			const double Ey = Av + Dv * T - Corner[C][1];
			Best = FMath::Min(Best, FMath::Sqrt(Ex * Ex + Ey * Ey));
		}
		return Best;
	}

	inline double SegmentRectDistance(const FRect& R, double Ax, double Ay, double Bx, double By)
	{
		double Au, Av, Bu, Bv;
		R.ToLocal(Ax, Ay, Au, Av);
		R.ToLocal(Bx, By, Bu, Bv);
		return SegmentBoxDistance(Au, Av, Bu, Bv, R.Hu, R.Hv);
	}

	inline double PointRectDistance(const FRect& R, double X, double Y)
	{
		double U, V;
		R.ToLocal(X, Y, U, V);
		return PointBoxDistance(U, V, R.Hu, R.Hv);
	}

	/** Separation of two rectangles along the best of their four edge directions: negative = they overlap (the depth along the best axis), positive = at least that far apart. */
	inline double RectGap(const FRect& A, const FRect& B)
	{
		const double Dx = B.Cx - A.Cx, Dy = B.Cy - A.Cy;
		double Best = -1e18;
		const FRect* Rs[2] = { &A, &B };
		for (int32 K = 0; K < 2; ++K)
		{
			for (int32 Which = 0; Which < 2; ++Which)
			{
				const double Ux = Which == 0 ? Rs[K]->Ca : -Rs[K]->Sa;
				const double Uy = Which == 0 ? Rs[K]->Sa : Rs[K]->Ca;
				const double ExtA = FMath::Abs(A.Ca * Ux + A.Sa * Uy) * A.Hu + FMath::Abs(-A.Sa * Ux + A.Ca * Uy) * A.Hv;
				const double ExtB = FMath::Abs(B.Ca * Ux + B.Sa * Uy) * B.Hu + FMath::Abs(-B.Sa * Ux + B.Ca * Uy) * B.Hv;
				Best = FMath::Max(Best, FMath::Abs(Dx * Ux + Dy * Uy) - ExtA - ExtB);
			}
		}
		return Best;
	}

	/** A uniform grid over a square of the world; items go into every cell their box touches (compressed rows: two passes, Count then Put). */
	class FCsrGrid
	{
	public:
		double Origin = 0.0;
		double Cell = 16.0;
		int32 N = 1;
		TArray<int32> Start;
		TArray<int32> Items;

		void Init(double InOrigin, double InExtent, double InCell)
		{
			Origin = InOrigin;
			Cell = InCell;
			N = FMath::Max(1, FMath::CeilToInt(InExtent / InCell) + 1);
			Start.Init(0, N * N + 1);
			Items.Reset();
			Fill.Reset();
		}

		int32 CellOf(double V) const { return FMath::Clamp(FMath::FloorToInt((V - Origin) / Cell), 0, N - 1); }

		template <typename FnType>
		void ForCells(double X0, double Y0, double X1, double Y1, FnType&& Fn) const
		{
			const int32 I0 = CellOf(X0), I1 = CellOf(X1), J0 = CellOf(Y0), J1 = CellOf(Y1);
			for (int32 J = J0; J <= J1; ++J)
			{
				for (int32 I = I0; I <= I1; ++I) Fn(J * N + I);
			}
		}

		void Count(double X0, double Y0, double X1, double Y1)
		{
			ForCells(X0, Y0, X1, Y1, [this](int32 C) { ++Start[C + 1]; });
		}

		void Prepare()
		{
			const int32 Cells = N * N;
			for (int32 C = 0; C < Cells; ++C) Start[C + 1] += Start[C];
			Items.SetNumUninitialized(Start[Cells]);
			Fill.SetNumUninitialized(Cells);
			for (int32 C = 0; C < Cells; ++C) Fill[C] = Start[C];
		}

		void Put(int32 Id, double X0, double Y0, double X1, double Y1)
		{
			ForCells(X0, Y0, X1, Y1, [this, Id](int32 C) { Items[Fill[C]++] = Id; });
		}

	private:
		TArray<int32> Fill;
	};
}
