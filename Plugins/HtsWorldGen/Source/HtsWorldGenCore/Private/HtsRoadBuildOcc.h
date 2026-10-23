#pragma once

#include "CoreMinimal.h"

#include <cmath>

namespace HtsRoadBuildOcc
{
	constexpr double CellM = 3.0;                 // occupancy raster cell (game metres)

	// the overlap rules of Tools/roads/network.py (the router's last pass uses the same ones)
	constexpr double JoinExemptM = 10.0;          // a road may overlap another within this distance of its own ends
	constexpr double AdjExemptM = 22.0;           // ... and within this distance of an end it shares with that very road
	constexpr double MinKeepM = 12.0;
	inline const double GapM[6] = { 0.8, 1.0, 1.0, 2.0, 3.5, 3.0 };
	inline const double DropFraction[6] = { 0.20, 0.15, 0.15, 0.15, 0.15, 0.15 };
	inline const double DropFull[6] = { 0.85, 0.85, 0.85, 0.70, 0.70, 0.70 };
	inline const double TrimMinLen[6] = { 0.0, 0.0, 0.0, 80.0, 80.0, 80.0 };      // classes 3-5 only

	/** The raster of the corridors of the roads accepted so far (Tools/roads/network.py Occupancy): owner road index of every cell, -1 free. Shared by the road builder and the router. */
	class FOccupancy
	{
	public:
		FOccupancy(double Corner, double Extent)
		{
			N = static_cast<int32>(std::ceil(Extent / CellM)) + 2;
			Owner.Init(-1, static_cast<int64>(N) * N);
			CornerM = Corner;
		}

		void Index(double X, double Y, int32& J, int32& I) const
		{
			J = static_cast<int32>((Y - CornerM) / CellM);        // truncation toward zero, as astype(int)
			I = static_cast<int32>((X - CornerM) / CellM);
		}

		/** Owner at each point (and its 8 neighbours): -1 when free, else the first foreign owner in the order dj, di = -1..1. */
		void Test(const TArray<FVector2d>& Pts, int32 SelfId, TArray<int32>& Out) const
		{
			Out.Init(-1, Pts.Num());
			for (int32 p = 0; p < Pts.Num(); ++p)
			{
				int32 J, I;
				Index(Pts[p].X, Pts[p].Y, J, I);
				if (!(I >= 1 && I < N - 1 && J >= 1 && J < N - 1)) continue;
				int32 Found = -1;
				for (int32 Dj = -1; Dj <= 1 && Found < 0; ++Dj)
				{
					for (int32 Di = -1; Di <= 1; ++Di)
					{
						const int32 V = Owner[static_cast<int64>(J + Dj) * N + (I + Di)];
						if (V >= 0 && V != SelfId) { Found = V; break; }
					}
				}
				Out[p] = Found;
			}
		}

		void Paint(const TArray<FVector2d>& Pts, double Radius, int32 Rid)
		{
			const int32 R = FMath::Max(1, static_cast<int32>(std::ceil(Radius / CellM)));
			for (int32 Dj = -R; Dj <= R; ++Dj)
			{
				for (int32 Di = -R; Di <= R; ++Di)
				{
					if (std::hypot(static_cast<double>(Dj), static_cast<double>(Di)) > R + 0.5) continue;
					for (const FVector2d& P : Pts)
					{
						int32 J, I;
						Index(P.X, P.Y, J, I);
						const int32 Jj = J + Dj, Ii = I + Di;
						if (Ii < 0 || Ii >= N || Jj < 0 || Jj >= N) continue;
						int32& Cell = Owner[static_cast<int64>(Jj) * N + Ii];
						if (Cell < 0) Cell = Rid;
					}
				}
			}
		}

		int32 Size() const { return N; }
		int32 At(int32 J, int32 I) const { return Owner[static_cast<int64>(J) * N + I]; }

	private:
		int32 N = 0;
		double CornerM = 0.0;
		TArray<int32> Owner;
	};

}
